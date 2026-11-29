#include "RetroEngine.hpp"

// TimeFlash level map (issue #26): the engine side of the in-game map overlay (web page and Android app) and of the standalone
// map page (web/map.html). Everything is drawn on the user's device from their own Data.rsdk, at runtime:
//  - tiles: 128x128 chunks of 16x16 tiles read straight from the layouts, chunk table, tileset and palette, with box-filtered
//    mip levels for zoomed-out views
//  - objects: each one drawn alone by its own ObjectDraw script into an offscreen screen (twice, on black and on white, so the
//    alpha can be recovered), cropped and deduplicated by pixel hash ("stamps")
//  - backdrop: the engine's own parallax / BG layer code for one still view
//  - time periods: the current period comes from the live state; the other periods of the act from the per-period snapshots
//    (TimeFlash.cpp, issue #8) and the object-continuity tables (#9), so any period can be shown without a stage load. To draw
//    another period's objects its script tables, sprite sheets and palettes are put in place for the batch and the live ones
//    are copied back right after.
// The map only reads the game: every engine variable a draw script can touch is saved before and restored after, sounds are
// not played and the scripts get private random numbers while the map draws (TF_MapSelfTest checks the state hash and the
// harness trace).
// Compiled on every platform (the native harness tests it); the C API is exported to JavaScript on the web and through JNI on
// Android (class dev.awkto.timeflash.MapNative).

#if !RETRO_USE_ORIGINAL_CODE

typedef unsigned int uint32;

#include <string>
#include <vector>
#include <unordered_map>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define TFMAP_API extern "C" EMSCRIPTEN_KEEPALIVE
#else
#define TFMAP_API extern "C"
#endif

bool tfMapPaused             = false;
bool tfMapCapturing          = false;
static volatile bool tfMapAck = false; // the main loop is parked (safe to read the game from another thread)
static bool tfMapParked      = false;
static bool tfMapSoundPaused = false;
static unsigned tfMapRandState = 1;
static int tfMapLoading        = 0, tfMapLoadFrames = 0;

static inline double MapNowMs() { return SDL_GetPerformanceCounter() * 1000.0 / SDL_GetPerformanceFrequency(); }

int TF_MapRand()
{
    tfMapRandState = tfMapRandState * 1103515245u + 12345u;
    return (tfMapRandState >> 16) & 0x7FFF;
}

void TF_MapParked()
{
    if (!tfMapParked) {
        tfMapParked      = true;
        tfMapSoundPaused = PauseSound();
    }
    tfMapAck = true;
}

void TF_MapUnparked()
{
    if (tfMapLoading)
        ++tfMapLoadFrames;
    if (!tfMapParked)
        return;
    tfMapParked = false;
    tfMapAck    = false;
    if (tfMapSoundPaused)
        ResumeSound();
    tfMapSoundPaused = false;
}

// ---------------------------------------------------------------------------------------------------------------- helpers

static std::string tfJson;

static void JStr(std::string &s, const char *v)
{
    s += '"';
    for (const char *c = v; *c; ++c) {
        if (*c == '"' || *c == '\\')
            s += '\\';
        if ((byte)*c >= 0x20)
            s += *c;
    }
    s += '"';
}
static void JInt(std::string &s, long long v) { s += std::to_string(v); }

static inline uint32 Rgba565(ushort c)
{
    uint32 r = ((c >> 11) & 0x1F) << 3, g = ((c >> 5) & 0x3F) << 2, b = (c & 0x1F) << 3;
    r |= r >> 5;
    g |= g >> 6;
    b |= b >> 5;
    return 0xFF000000u | (b << 16) | (g << 8) | r; // little-endian RGBA bytes
}

// "Past Post" == "PastPost" == "pastpost"
static bool NameEq(const char *a, const char *b)
{
    while (true) {
        while (*a == ' ') ++a;
        while (*b == ' ') ++b;
        char ca = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a, cb = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;
        if (ca != cb)
            return false;
        if (!ca)
            return true;
        ++a, ++b;
    }
}
static int TypeIdIn(const char (*names)[0x40], const char *name)
{
    for (int t = 1; t < OBJECT_COUNT; ++t)
        if (names[t][0] && NameEq(names[t], name))
            return t;
    return -1;
}

// ---------------------------------------------------------------------------------------------------------------- periods

static const char *PeriodLabel(const char *folder)
{
    size_t n = strlen(folder);
    switch (n ? folder[n - 1] : 0) {
        case 'A': return "Present";
        case 'B': return "Past";
        case 'C': return "Good Future";
        case 'D': return "Bad Future";
        default: return "";
    }
}

// the period the map shows
struct MapPeriod {
    int list = -1, pos = -1;
    bool live = false;     // the period being played (live engine state)
    bool drawable = false; // objects can be drawn
    TFMapSnapView snap;
    // tile data
    TileLayer *layers = NULL; // live: stageLayouts; else own copies (tiles from the snapshot or as left)
    std::vector<TileLayer> layerCopy;
    const Tiles128x128 *chunks = NULL;
    const byte *tileset        = NULL;
    const ushort *pal          = NULL; // bank 0 (RGB565)
    std::vector<ushort> palCopy;       // all banks (other periods)
    std::vector<PaletteEntry> pal32Copy;
    byte active[4], mid;
    LineScroll hpar, vpar;
    std::vector<uint32> tileAvg; // per tile: r | g << 8 | b << 16 | coverage (0..255) << 24
    std::vector<uint32> blockAvg; // per tile, 4x4 blocks of 4x4 px (same format), unflipped
    // objects
    std::vector<Entity> ents; // ENTITY_COUNT: the table the objects are drawn from
    const char (*names)[0x40] = NULL;
    std::vector<int> objs;     // entity slots on the map
    std::vector<int> objStamp; // per objs[i]: stamp id, -1 = draws nothing, -2 = not captured yet
};
static MapPeriod mp;
static bool tfMapOpen = false;

struct MapStamp {
    int ox, oy, w, h;
    std::vector<uint32> px;
};
static std::vector<MapStamp> stamps;
static std::unordered_map<unsigned long long, int> stampIndex;
static size_t stampsReported = 0;
static MapStamp playerStamp;
static bool playerStampOk = false;

static void FreePeriod()
{
    mp.layerCopy.clear();
    mp.layerCopy.shrink_to_fit();
    mp.palCopy.clear();
    mp.pal32Copy.clear();
    mp.ents.clear();
    mp.ents.shrink_to_fit();
    mp.objs.clear();
    mp.objStamp.clear();
    mp.tileAvg.clear();
    mp.blockAvg.clear();
    mp.layers = NULL;
    mp.pos    = -1;
    stamps.clear();
    stamps.shrink_to_fit();
    stampIndex.clear();
    stampsReported = 0;
}

static void BuildTileAvg()
{
    mp.tileAvg.assign(TILE_COUNT, 0);
    for (int t = 0; t < TILE_COUNT; ++t) {
        const byte *p = mp.tileset + (t << 8);
        uint32 r = 0, g = 0, b = 0, n = 0;
        for (int i = 0; i < TILE_DATASIZE; ++i) {
            if (!p[i])
                continue;
            uint32 c = Rgba565(mp.pal[p[i]]);
            r += c & 0xFF;
            g += (c >> 8) & 0xFF;
            b += (c >> 16) & 0xFF;
            ++n;
        }
        if (n)
            mp.tileAvg[t] = (r / n) | ((g / n) << 8) | ((b / n) << 16) | ((n * 255 / TILE_DATASIZE) << 24);
    }
    mp.blockAvg.assign(TILE_COUNT * 16, 0);
    for (int t = 0; t < TILE_COUNT; ++t) {
        if (!mp.tileAvg[t])
            continue;
        const byte *p = mp.tileset + (t << 8);
        for (int b = 0; b < 16; ++b) {
            uint32 r = 0, g = 0, bl = 0, n = 0;
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) {
                    byte i = p[((b >> 2) * 4 + y) * 16 + (b & 3) * 4 + x];
                    if (!i)
                        continue;
                    uint32 c = Rgba565(mp.pal[i]);
                    r += c & 0xFF, g += (c >> 8) & 0xFF, bl += (c >> 16) & 0xFF, ++n;
                }
            if (n)
                mp.blockAvg[t * 16 + b] = (r / n) | ((g / n) << 8) | ((bl / n) << 16) | ((n * 255 / 16) << 24);
        }
    }
}

static bool IsCurrent(int list, int pos) { return list == activeStageList && pos == stageListPosition; }

// select the period at stage list position `pos` (the current one or a snapshot of the act)
static bool SelectPeriod(int pos)
{
    FreePeriod();
    TFMapSnapView v;
    bool live = IsCurrent(activeStageList, pos);
    if (!live && !TF_MapSnap(pos, &v))
        return false;
    mp.list = activeStageList;
    mp.pos  = pos;
    mp.live = live;
    if (live) {
        mp.drawable = true;
        mp.layers   = stageLayouts;
        mp.chunks   = &tiles128x128;
        mp.tileset  = tilesetGFXData;
        mp.pal      = fullPalette[0];
        memcpy(mp.active, activeTileLayers, 4);
        mp.mid  = tLayerMidPoint;
        mp.hpar = hParallax;
        mp.vpar = vParallax;
        mp.ents.assign(objectEntityList, objectEntityList + ENTITY_COUNT);
        mp.names = typeNames;
    }
    else {
        mp.snap     = v;
        mp.drawable = v.drawable && v.pal16;
        mp.layerCopy.resize(LAYER_COUNT);
        for (int i = 0; i < LAYER_COUNT; ++i) {
            TileLayer &l = mp.layerCopy[i];
            memset(&l, 0, sizeof(l));
            memcpy(&l.parallaxFactor, v.layerHeader[i], v.layerHeaderSize);
            if (v.layerFull[i]) {
                memcpy(l.tiles, v.layerTiles[i], v.layerTilesSize[i]);
                memcpy(l.lineScroll, v.layerScroll[i], v.layerScrollSize[i]);
            }
        }
        if (v.worldFg && v.worldFgW == mp.layerCopy[0].xsize && v.worldFgH == mp.layerCopy[0].ysize)
            memcpy(mp.layerCopy[0].tiles, v.worldFg, (size_t)TILELAYER_CHUNK_W * v.worldFgH * sizeof(ushort));
        mp.layers  = mp.layerCopy.data();
        mp.chunks  = v.chunks;
        mp.tileset = v.tileset;
        if (v.pal16) {
            mp.palCopy.assign(v.pal16, v.pal16 + PALETTE_COUNT * PALETTE_SIZE);
            mp.pal32Copy.assign(v.pal32, v.pal32 + PALETTE_COUNT * PALETTE_SIZE);
        }
        else { // older snapshot without the post-startup palette: the live banks with the snapshot's bank 0 is the best guess
            mp.palCopy.assign(&fullPalette[0][0], &fullPalette[0][0] + PALETTE_COUNT * PALETTE_SIZE);
            mp.pal32Copy.assign(&fullPalette32[0][0], &fullPalette32[0][0] + PALETTE_COUNT * PALETTE_SIZE);
        }
        mp.pal = mp.palCopy.data();
        memcpy(mp.active, v.activeLayers, 4);
        mp.mid  = v.midPoint;
        mp.hpar = *v.hpar;
        mp.vpar = *v.vpar;
        mp.names = v.typeNames;
        // objects: as the player left the period, else the pristine table; slots 0-31 (player, HUD, ...) stay live
        mp.ents.assign(v.ents, v.ents + ENTITY_COUNT);
        if (v.worldEnts)
            memcpy(&mp.ents[32], v.worldEnts, (ENTITY_COUNT - 32) * sizeof(Entity));
        memcpy(&mp.ents[0], objectEntityList, 32 * sizeof(Entity));
        // rings / monitors collected in other periods are gone here too (ObjectContinuity=world, the rule of TF_WorldSwapIn)
        int gx[512], gy[512], gk[512];
        int ng = TF_MapGone(gx, gy, gk, 512);
        int ringT = TypeIdIn(mp.names, "Ring"), monT = TypeIdIn(mp.names, "Monitor"), brokenT = TypeIdIn(mp.names, "Broken Monitor");
        for (int e = 32; e < TEMPENTITY_START && ng; ++e) {
            Entity &en = mp.ents[e];
            int kind   = (ringT > 0 && en.type == ringT) ? 0 : (monT > 0 && en.type == monT && brokenT > 0) ? 1 : -1;
            if (kind < 0)
                continue;
            int x = en.XPos >> 16, y = en.YPos >> 16;
            for (int i = 0; i < ng; ++i)
                if (gk[i] == kind && abs(gx[i] - x) <= 8 && abs(gy[i] - y) <= 8) {
                    if (kind == 0)
                        en.type = OBJ_TYPE_BLANKOBJECT;
                    else
                        en.type = brokenT, en.state = 2;
                    break;
                }
        }
    }
    BuildTileAvg();
    int first = 32;
    for (int e = first; e < ENTITY_COUNT; ++e) {
        if (!mp.ents[e].type)
            continue;
        if (!mp.live && e >= TEMPENTITY_START)
            continue; // a period you are not in has no live effects
        mp.objs.push_back(e);
    }
    mp.objStamp.assign(mp.objs.size(), -2);
    return true;
}

// ---------------------------------------------------------------------------------------------------------------- state guard

// everything an ObjectDraw script (or the BG layer code) may change, saved before the map draws and put back after
struct MapGuard {
    std::vector<Entity> ents;
    int globals[GLOBALVAR_COUNT];
    ScriptEngine eng;
    Player players[PLAYER_COUNT];
    ushort pal[PALETTE_COUNT][PALETTE_SIZE];
    PaletteEntry pal32[PALETTE_COUNT][PALETTE_SIZE];
    byte line[SCREEN_YSIZE_MAX];
    std::vector<DrawListEntry> drawLists;
    ushort *activePal;
    PaletteEntry *activePal32;
    ushort *frameBuffer;
    int xScroll, yScroll, objLoop, actPlayer, curType, jsp, fsp, waterPos, lastX, lastY;
    int scrX, scrCenter, scrollL, scrollR, borderX2, lineSize, lineM1, lineD, fbSize, fbM1;
    int scrY, borderY2; // #52: the map draws at the default height whatever the zoom
    LineScroll h, v;
    std::vector<byte> layerHdr;
    TFDrawSet *draw;
};

static void GuardSave(MapGuard &g)
{
    g.ents.assign(objectEntityList, objectEntityList + ENTITY_COUNT);
    memcpy(g.globals, globalVariables, sizeof(g.globals));
    g.eng = scriptEng;
    memcpy(g.players, playerList, sizeof(g.players));
    memcpy(g.pal, fullPalette, sizeof(g.pal));
    memcpy(g.pal32, fullPalette32, sizeof(g.pal32));
    memcpy(g.line, gfxLineBuffer, sizeof(g.line));
    g.drawLists.assign(drawListEntries, drawListEntries + DRAWLAYER_COUNT);
    g.activePal   = activePalette;
    g.activePal32 = activePalette32;
    g.frameBuffer = Engine.frameBuffer;
    g.xScroll     = xScrollOffset;
    g.yScroll     = yScrollOffset;
    g.objLoop     = objectLoop;
    g.actPlayer   = activePlayer;
    g.curType     = curObjectType;
    g.jsp         = jumpTableStackPos;
    g.fsp         = functionStackPos;
    g.waterPos    = waterDrawPos;
    g.lastX       = lastXSize;
    g.lastY       = lastYSize;
    g.scrX        = SCREEN_XSIZE;
    g.scrCenter   = SCREEN_CENTERX;
    g.scrollL     = SCREEN_SCROLL_LEFT;
    g.scrollR     = SCREEN_SCROLL_RIGHT;
    g.borderX2    = OBJECT_BORDER_X2;
    g.scrY        = SCREEN_YSIZE;
    g.borderY2    = OBJECT_BORDER_Y2;
    g.lineSize    = GFX_LINESIZE;
    g.lineM1      = GFX_LINESIZE_MINUSONE;
    g.lineD       = GFX_LINESIZE_DOUBLE;
    g.fbSize      = GFX_FRAMEBUFFERSIZE;
    g.fbM1        = GFX_FBUFFERMINUSONE;
    g.h           = hParallax;
    g.v           = vParallax;
    size_t hdr    = sizeof(TileLayer) - offsetof(TileLayer, parallaxFactor);
    g.layerHdr.resize(hdr * LAYER_COUNT);
    for (int i = 0; i < LAYER_COUNT; ++i) memcpy(&g.layerHdr[hdr * i], &stageLayouts[i].parallaxFactor, hdr);
    g.draw = tfDraw;
}

static void GuardRestore(MapGuard &g)
{
    memcpy(objectEntityList, g.ents.data(), sizeof(objectEntityList));
    memcpy(globalVariables, g.globals, sizeof(g.globals));
    scriptEng = g.eng;
    memcpy(playerList, g.players, sizeof(g.players));
    memcpy(fullPalette, g.pal, sizeof(g.pal));
    memcpy(fullPalette32, g.pal32, sizeof(g.pal32));
    memcpy(gfxLineBuffer, g.line, sizeof(g.line));
    memcpy(drawListEntries, g.drawLists.data(), sizeof(drawListEntries));
    activePalette          = g.activePal;
    activePalette32        = g.activePal32;
    Engine.frameBuffer     = g.frameBuffer;
    xScrollOffset          = g.xScroll;
    yScrollOffset          = g.yScroll;
    objectLoop             = g.objLoop;
    activePlayer           = g.actPlayer;
    curObjectType          = g.curType;
    jumpTableStackPos      = g.jsp;
    functionStackPos       = g.fsp;
    waterDrawPos           = g.waterPos;
    lastXSize              = g.lastX;
    lastYSize              = g.lastY;
    SCREEN_XSIZE           = g.scrX;
    SCREEN_CENTERX         = g.scrCenter;
    SCREEN_SCROLL_LEFT     = g.scrollL;
    SCREEN_SCROLL_RIGHT    = g.scrollR;
    OBJECT_BORDER_X2       = g.borderX2;
    SCREEN_YSIZE           = g.scrY;
    OBJECT_BORDER_Y2       = g.borderY2;
    GFX_LINESIZE           = g.lineSize;
    GFX_LINESIZE_MINUSONE  = g.lineM1;
    GFX_LINESIZE_DOUBLE    = g.lineD;
    GFX_FRAMEBUFFERSIZE    = g.fbSize;
    GFX_FBUFFERMINUSONE    = g.fbM1;
    hParallax              = g.h;
    vParallax              = g.v;
    size_t hdr             = sizeof(TileLayer) - offsetof(TileLayer, parallaxFactor);
    for (int i = 0; i < LAYER_COUNT; ++i) memcpy(&stageLayouts[i].parallaxFactor, &g.layerHdr[hdr * i], hdr);
    tfDraw = g.draw;
}

// the script tables / sprite sheets of another period, put in place for a capture batch
struct MapInstall {
    bool on = false;
    std::vector<int> code, jumps;
    int codePos, jumpPos, codeOffset, jumpOffset, funcCount, frameCount, animFileCount, animCount, animFrameCount, hitboxCount, gfxPos;
    std::vector<byte> funcs, objScripts, names, frames, animFiles, anims, animFrames, hitboxes, surfaces, gfx;
};

template <class T> static void SaveArr(std::vector<byte> &b, const T &arr)
{
    b.resize(sizeof(arr));
    memcpy(b.data(), &arr, sizeof(arr));
}
template <class T> static void LoadArr(T &arr, const std::vector<byte> &b) { memcpy(&arr, b.data(), sizeof(arr)); }

static void InstallPeriod(MapInstall &in)
{
    const TFMapSnapView &v = mp.snap;
    in.on                  = true;
    int codeN              = scriptCodePos > v.codePos ? scriptCodePos : v.codePos;
    int jumpN              = jumpTablePos > v.jumpPos ? jumpTablePos : v.jumpPos;
    in.code.assign(scriptCode, scriptCode + codeN);
    in.jumps.assign(jumpTable, jumpTable + jumpN);
    in.codePos        = scriptCodePos;
    in.jumpPos        = jumpTablePos;
    in.codeOffset     = scriptCodeOffset;
    in.jumpOffset     = jumpTableOffset;
    in.funcCount      = scriptFunctionCount;
    in.frameCount     = scriptFrameCount;
    in.animFileCount  = animationFileCount;
    in.animCount      = animationCount;
    in.animFrameCount = animFrameCount;
    in.hitboxCount    = hitboxCount;
    in.gfxPos         = gfxDataPosition;
    SaveArr(in.funcs, scriptFunctionList);
    SaveArr(in.objScripts, objectScriptList);
    SaveArr(in.names, typeNames);
    SaveArr(in.frames, scriptFrames);
    SaveArr(in.animFiles, animationFileList);
    SaveArr(in.anims, animationList);
    SaveArr(in.animFrames, animFrames);
    SaveArr(in.hitboxes, hitboxList);
    SaveArr(in.surfaces, gfxSurface);
    int gfxN = gfxDataPosition > v.gfxPos ? gfxDataPosition : v.gfxPos;
    in.gfx.assign(graphicData, graphicData + gfxN);

    memcpy(scriptCode, v.code, v.codePos * sizeof(int));
    memcpy(jumpTable, v.jumps, v.jumpPos * sizeof(int));
    scriptCodePos       = v.codePos;
    jumpTablePos        = v.jumpPos;
    scriptFunctionCount = v.scriptFunctionCount;
    memcpy(scriptFunctionList, v.scriptFuncs, v.scriptFuncsSize < sizeof(scriptFunctionList) ? v.scriptFuncsSize : sizeof(scriptFunctionList));
    memcpy(objectScriptList, v.objScripts, sizeof(objectScriptList));
    memcpy(typeNames, v.typeNames, sizeof(typeNames));
    memcpy(scriptFrames, v.frames, v.frameCount * sizeof(SpriteFrame));
    scriptFrameCount = v.frameCount;
    memcpy(animationFileList, v.animFiles, v.animFileCount * sizeof(AnimationFile));
    animationFileCount = v.animFileCount;
    memcpy(animationList, v.anims, v.animCount * sizeof(SpriteAnimation));
    animationCount = v.animCount;
    memcpy(animFrames, v.animFrames, v.animFrameCount * sizeof(SpriteFrame));
    animFrameCount = v.animFrameCount;
    memcpy(hitboxList, v.hitboxes, v.hitboxCount * sizeof(Hitbox));
    hitboxCount = v.hitboxCount;
    memcpy(gfxSurface, v.surfaces, sizeof(gfxSurface));
    memcpy(graphicData, v.gfx, v.gfxPos);
    gfxDataPosition = v.gfxPos;
    memcpy(fullPalette, mp.palCopy.data(), sizeof(fullPalette));
    memcpy(fullPalette32, mp.pal32Copy.data(), sizeof(fullPalette32));
}

static void UninstallPeriod(MapInstall &in)
{
    if (!in.on)
        return;
    memcpy(scriptCode, in.code.data(), in.code.size() * sizeof(int));
    memcpy(jumpTable, in.jumps.data(), in.jumps.size() * sizeof(int));
    scriptCodePos       = in.codePos;
    jumpTablePos        = in.jumpPos;
    scriptCodeOffset    = in.codeOffset;
    jumpTableOffset     = in.jumpOffset;
    scriptFunctionCount = in.funcCount;
    scriptFrameCount    = in.frameCount;
    animationFileCount  = in.animFileCount;
    animationCount      = in.animCount;
    animFrameCount      = in.animFrameCount;
    hitboxCount         = in.hitboxCount;
    gfxDataPosition     = in.gfxPos;
    LoadArr(scriptFunctionList, in.funcs);
    LoadArr(objectScriptList, in.objScripts);
    LoadArr(typeNames, in.names);
    LoadArr(scriptFrames, in.frames);
    LoadArr(animationFileList, in.animFiles);
    LoadArr(animationList, in.anims);
    LoadArr(animFrames, in.animFrames);
    LoadArr(hitboxList, in.hitboxes);
    LoadArr(gfxSurface, in.surfaces);
    memcpy(graphicData, in.gfx.data(), in.gfx.size());
    in.on = false;
}

// ---------------------------------------------------------------------------------------------------------------- object stamps

#define CAP_W (512)
#define CAP_H (SCREEN_YSIZE_BASE) // #52: also while the game is zoomed
static ushort *capFB[2] = { NULL, NULL };

static void ScreenSize(int w)
{
    SCREEN_XSIZE          = w;
    SCREEN_CENTERX        = w / 2;
    SCREEN_SCROLL_LEFT    = SCREEN_CENTERX - 8;
    SCREEN_SCROLL_RIGHT   = SCREEN_CENTERX + 8;
    OBJECT_BORDER_X2      = w + 0x80;
    SCREEN_YSIZE          = CAP_H;
    OBJECT_BORDER_Y2      = CAP_H + 0x100;
    GFX_LINESIZE          = w;
    GFX_LINESIZE_MINUSONE = w - 1;
    GFX_LINESIZE_DOUBLE   = 2 * w;
    GFX_FRAMEBUFFERSIZE   = SCREEN_YSIZE * w;
    GFX_FBUFFERMINUSONE   = SCREEN_YSIZE * w - 1;
}

// Draw the entity in `slot` alone with its ObjectDraw script into the capture screen (entity at the centre), twice (black / white
// background), and crop the result to out. Returns false if it drew nothing. Needs the capture setup (CaptureBegin).
static bool CaptureSlot(int slot, MapStamp &out)
{
    Entity *ent = &objectEntityList[slot];
    int type    = ent->type;
    if (!type)
        return false;
    ObjectScript &os = objectScriptList[type];
    if (scriptCode[os.subDraw.scriptCodePtr] <= 0)
        return false;
    Entity backup = *ent;
    // Monitor's draw advances its own frame counter and shows the static screen on frames 0-1 and 6-7, 12-13: show the item
    bool monitor = NameEq(typeNames[type], "Monitor");
    // players live in playerList (position) and draw at their screen position
    Player *pl = NULL;
    for (int p = 0; p < PLAYER_COUNT; ++p)
        if (playerList[p].boundEntity == ent)
            pl = &playerList[p];
    int cx = pl ? pl->XPos >> 16 : ent->XPos >> 16, cy = pl ? pl->YPos >> 16 : ent->YPos >> 16;
    for (int pass = 0; pass < 2; ++pass) {
        ushort fill = pass ? 0xFFFF : 0x0000;
        ushort *fb  = capFB[pass];
        for (int i = 0; i < CAP_W * CAP_H; ++i) fb[i] = fill;
        Engine.frameBuffer = fb;
        *ent               = backup;
        if (monitor)
            ent->frame = 2;
        xScrollOffset      = cx - CAP_W / 2;
        yScrollOffset      = cy - CAP_H / 2;
        if (pl) {
            pl->screenXPos = cx - xScrollOffset;
            pl->screenYPos = cy - yScrollOffset;
        }
        objectLoop         = slot;
        activePlayer       = 0;
        activePalette      = fullPalette[0];
        activePalette32    = fullPalette32[0];
        ProcessScript(os.subDraw.scriptCodePtr, os.subDraw.jumpTablePtr, SUB_DRAW);
    }
    *ent = backup;

    int x0 = CAP_W, y0 = CAP_H, x1 = -1, y1 = -1;
    for (int y = 0; y < CAP_H; ++y) {
        const unsigned long long *a = (const unsigned long long *)(capFB[0] + y * CAP_W), *b = (const unsigned long long *)(capFB[1] + y * CAP_W);
        int rx0 = -1, rx1 = -1;
        for (int k = 0; k < CAP_W / 4; ++k) {
            if (a[k] == 0 && b[k] == ~0ULL)
                continue;
            for (int j = 0; j < 4; ++j) {
                int x = k * 4 + j;
                if (capFB[0][y * CAP_W + x] == 0 && capFB[1][y * CAP_W + x] == 0xFFFF)
                    continue;
                if (rx0 < 0)
                    rx0 = x;
                rx1 = x;
            }
        }
        if (rx0 < 0)
            continue;
        if (rx0 < x0) x0 = rx0;
        if (rx1 > x1) x1 = rx1;
        if (y < y0) y0 = y;
        y1 = y;
    }
    if (x1 < 0)
        return false;
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    out.ox = x0 - CAP_W / 2;
    out.oy = y0 - CAP_H / 2;
    out.w  = w;
    out.h  = h;
    out.px.resize((size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int i     = (x0 + x) + (y0 + y) * CAP_W;
            ushort bk = capFB[0][i], wh = capFB[1][i];
            uint32 px;
            if (bk == wh)
                px = Rgba565(bk);
            else {
                int gb = (bk >> 5) & 0x3F, gw = (wh >> 5) & 0x3F;
                int a  = 255 - ((gw - gb) * 255) / 63;
                if (a <= 0)
                    px = 0;
                else {
                    if (a > 255)
                        a = 255;
                    int r = ((((bk >> 11) & 0x1F) << 3) * 255) / a, g = ((gb << 2) * 255) / a, bl = (((bk & 0x1F) << 3) * 255) / a;
                    px = ((uint32)a << 24) | ((uint32)(bl > 255 ? 255 : bl) << 16) | ((uint32)(g > 255 ? 255 : g) << 8) | (uint32)(r > 255 ? 255 : r);
                }
            }
            out.px[x + y * w] = px;
        }
    return true;
}

static void CaptureBegin(MapGuard &g)
{
    if (!capFB[0]) {
        capFB[0] = new ushort[CAP_W * CAP_H];
        capFB[1] = new ushort[CAP_W * CAP_H];
    }
    GuardSave(g);
    ScreenSize(CAP_W);
    memset(gfxLineBuffer, 0, sizeof(gfxLineBuffer));
    tfMapCapturing = true;
    tfMapRandState = 1;
}

static void CaptureEnd(MapGuard &g)
{
    tfMapCapturing = false;
    GuardRestore(g);
}

static int AddStamp(MapStamp &s)
{
    unsigned long long h = 1469598103934665603ULL;
    const byte *p        = (const byte *)s.px.data();
    for (size_t i = 0; i < s.px.size() * 4; ++i) h = (h ^ p[i]) * 1099511628211ULL;
    int meta[4] = { s.ox, s.oy, s.w, s.h };
    for (int i = 0; i < 4; ++i) h = (h ^ (unsigned)meta[i]) * 1099511628211ULL;
    auto it = stampIndex.find(h);
    if (it != stampIndex.end())
        return it->second;
    int id = (int)stamps.size();
    stamps.push_back(std::move(s));
    stampIndex[h] = id;
    return id;
}

// ---------------------------------------------------------------------------------------------------------------- tile rendering

static inline byte PixAt(const TileLayer &L, int wx, int wy)
{
    int cx = wx >> 7, cy = wy >> 7;
    if (wx < 0 || wy < 0 || cx >= L.xsize || cy >= L.ysize)
        return 0;
    ushort c = L.tiles[cx + (cy << 8)];
    if (c >= 0x200)
        return 0;
    int ti = (c << 6) + (((wy & 0x7F) >> 4) << 3) + ((wx & 0x7F) >> 4);
    int x = wx & 0xF, y = wy & 0xF;
    byte d = mp.chunks->direction[ti];
    if (d & FLIP_X)
        x = 15 - x;
    if (d & FLIP_Y)
        y = 15 - y;
    return mp.tileset[((mp.chunks->tileIndex[ti] & 0x3FF) << 8) + (y << 4) + x];
}

static inline int TileAt(const TileLayer &L, int wx, int wy) // tile index or -1
{
    int cx = wx >> 7, cy = wy >> 7;
    if (wx < 0 || wy < 0 || cx >= L.xsize || cy >= L.ysize)
        return -1;
    ushort c = L.tiles[cx + (cy << 8)];
    if (c >= 0x200)
        return -1;
    return mp.chunks->tileIndex[(c << 6) + (((wy & 0x7F) >> 4) << 3) + ((wx & 0x7F) >> 4)] & 0x3FF;
}

static inline uint32 BlockAt(const TileLayer &L, int wx, int wy) // 4x4 px block average (see BuildTileAvg), 0 = empty
{
    int cx = wx >> 7, cy = wy >> 7;
    if (wx < 0 || wy < 0 || cx >= L.xsize || cy >= L.ysize)
        return 0;
    ushort c = L.tiles[cx + (cy << 8)];
    if (c >= 0x200)
        return 0;
    int ti = (c << 6) + (((wy & 0x7F) >> 4) << 3) + ((wx & 0x7F) >> 4);
    int bx = (wx & 0xF) >> 2, by = (wy & 0xF) >> 2;
    byte d = mp.chunks->direction[ti];
    if (d & FLIP_X)
        bx = 3 - bx;
    if (d & FLIP_Y)
        by = 3 - by;
    return mp.blockAvg[((mp.chunks->tileIndex[ti] & 0x3FF) << 4) + (by << 2) + bx];
}

// ---------------------------------------------------------------------------------------------------------------- C API

extern "C" {

// engine booted and stage lists available
TFMAP_API int tf_map_ready() { return stageListCount[STAGELIST_REGULAR] > 0 && Engine.frameBuffer != NULL; }

// a zone stage is running (the map has something to show)
TFMAP_API int tf_map_in_stage()
{
    return Engine.gameMode == ENGINE_MAINGAME && activeStageList == STAGELIST_REGULAR && stageMode != STAGEMODE_LOAD && objectEntityList[0].type != 0
           && stageLayouts[0].xsize > 0;
}

// silence music and sound effects (standalone map page)
TFMAP_API void tf_map_mute()
{
    masterVolume = 0;
    bgmVolume    = 0;
    sfxVolume    = 0;
}

// Park / resume the main loop. Returns 1 once the loop is parked (map calls are then safe).
TFMAP_API int tf_map_pause(int on)
{
    if (on) {
        tfMapPaused = true;
#if RETRO_PLATFORM != RETRO_ANDROID
        TF_MapParked(); // same thread as the loop (web: between two frames; harness: inside a frame)
#endif
    }
    else {
        tfMapPaused = false;
#if RETRO_PLATFORM != RETRO_ANDROID
        TF_MapUnparked();
#endif
    }
    return tfMapAck;
}

// the regular stage list: [[name, folder, id], ...] (index = stage list position)
TFMAP_API const char *tf_map_stages()
{
    tfJson = "[";
    for (int i = 0; i < stageListCount[STAGELIST_REGULAR]; ++i) {
        SceneInfo &s = stageList[STAGELIST_REGULAR][i];
        if (i)
            tfJson += ',';
        tfJson += '[';
        JStr(tfJson, s.name);
        tfJson += ',';
        JStr(tfJson, s.folder);
        tfJson += ',';
        JStr(tfJson, s.id);
        tfJson += ']';
    }
    tfJson += ']';
    return tfJson.c_str();
}

// standalone page: load a stage (the act's other periods are built as snapshots by the normal act start)
TFMAP_API void tf_map_load(int list, int pos)
{
    if (list < 0 || list >= STAGELIST_MAX || pos < 0 || pos >= stageListCount[list])
        return;
    activeStageList   = list;
    stageListPosition = pos;
    stageMode         = STAGEMODE_LOAD;
    Engine.gameMode   = ENGINE_MAINGAME;
    tfMapLoading      = 1;
    tfMapLoadFrames   = 0;
    tf_map_pause(0);
}

// standalone page: 0 = loading, 1 = loaded and parked
TFMAP_API int tf_map_status()
{
    if (!tfMapLoading)
        return 1;
    if (Engine.gameMode != ENGINE_MAINGAME || stageMode == STAGEMODE_LOAD) {
        tfMapLoadFrames = 0;
        return 0;
    }
    if (tfMapLoadFrames < 8) // a few frames so the startup objects and palettes settle
        return 0;
    tfMapLoading = 0;
    tf_map_pause(1);
    return 1;
}

static void PeriodsJson(std::string &s)
{
    int grp[8];
    int n = TF_MapGroup(grp);
    bool inGroup = false;
    for (int i = 0; i < n; ++i) inGroup |= grp[i] == stageListPosition;
    if (TF_MapGroupList() != activeStageList || !inGroup)
        n = 0;
    if (!n)
        grp[n++] = stageListPosition;
    s += "\"periods\":[";
    for (int i = 0; i < n; ++i) {
        const char *f = stageList[activeStageList][grp[i]].folder;
        TFMapSnapView v;
        bool cur   = grp[i] == stageListPosition;
        bool avail = cur || TF_MapSnap(grp[i], &v);
        if (i)
            s += ',';
        s += "{\"pos\":";
        JInt(s, grp[i]);
        s += ",\"folder\":";
        JStr(s, f);
        s += ",\"label\":";
        JStr(s, PeriodLabel(f));
        s += ",\"current\":";
        s += cur ? "true" : "false";
        s += ",\"available\":";
        s += avail ? "true" : "false";
        s += ",\"visited\":";
        s += (!cur && avail && v.worldEnts) ? "true" : "false";
        s += '}';
    }
    s += ']';
}

// Open the map on the stage being played (the loop must be parked). JSON: stage, periods, player, Good Future flags.
TFMAP_API const char *tf_map_open()
{
    tfMapOpen = true;
    FreePeriod();
    SceneInfo &sc = stageList[activeStageList][stageListPosition];
    std::string &s = tfJson;
    s = "{\"list\":";
    JInt(s, activeStageList);
    s += ",\"pos\":";
    JInt(s, stageListPosition);
    s += ",\"name\":";
    JStr(s, sc.name);
    s += ",\"folder\":";
    JStr(s, sc.folder);
    s += ",\"act\":";
    JInt(s, actID);
    s += ",\"zone\":";
    JStr(s, stageList[activeStageList][stageListPosition].name);
    s += ',';
    PeriodsJson(s);
    // player 1 as the game draws him right now
    Entity &p = objectEntityList[0];
    int pX = playerList[0].boundEntity == &p ? playerList[0].XPos >> 16 : p.XPos >> 16;
    int pY = playerList[0].boundEntity == &p ? playerList[0].YPos >> 16 : p.YPos >> 16;
    playerStampOk = false;
    if (p.type && Engine.gameMode == ENGINE_MAINGAME) {
        MapGuard g;
        CaptureBegin(g);
        playerStampOk = CaptureSlot(0, playerStamp);
        CaptureEnd(g);
    }
    s += ",\"player\":{\"ok\":";
    s += p.type ? "true" : "false";
    s += ",\"x\":";
    JInt(s, pX);
    s += ",\"y\":";
    JInt(s, pY);
    s += ",\"dir\":";
    JInt(s, p.direction);
    if (playerStampOk) {
        s += ",\"stamp\":[";
        JInt(s, playerStamp.ox);
        s += ',';
        JInt(s, playerStamp.oy);
        s += ',';
        JInt(s, playerStamp.w);
        s += ',';
        JInt(s, playerStamp.h);
        s += ']';
    }
    s += "},\"flags\":{";
    const char *flags[] = { "Transporter_Destroyed", "MetalSonic_Destroyed", "Good_Future" };
    for (int i = 0; i < 3; ++i) {
        if (i)
            s += ',';
        JStr(s, flags[i]);
        s += ':';
        JInt(s, TF_GetGlobal(flags[i]));
    }
    s += "}}";
    return s.c_str();
}

TFMAP_API void tf_map_player_stamp(uint32 *out)
{
    if (playerStampOk)
        memcpy(out, playerStamp.px.data(), playerStamp.px.size() * 4);
}

// Show the period at stage list position `pos`. JSON: layers and objects (stamps come from tf_map_capture).
TFMAP_API const char *tf_map_period(int pos)
{
    std::string &s = tfJson;
    if (!SelectPeriod(pos)) {
        s = "{\"ok\":false}";
        return s.c_str();
    }
    s = "{\"ok\":true,\"pos\":";
    JInt(s, pos);
    s += ",\"live\":";
    s += mp.live ? "true" : "false";
    s += ",\"drawable\":";
    s += mp.drawable ? "true" : "false";
    s += ",\"layers\":[";
    bool first = true;
    for (int l = 0; l < LAYER_COUNT; ++l) {
        TileLayer &L = mp.layers[l];
        if (!L.xsize || !L.ysize)
            continue;
        int slot = -1;
        for (int k = 0; k < 4; ++k)
            if (mp.active[k] == l)
                slot = k;
        if (!first)
            s += ',';
        first = false;
        s += "{\"index\":";
        JInt(s, l);
        s += ",\"type\":";
        JInt(s, L.type);
        s += ",\"slot\":";
        JInt(s, slot);
        s += ",\"w\":";
        JInt(s, L.xsize * CHUNK_SIZE);
        s += ",\"h\":";
        JInt(s, L.ysize * CHUNK_SIZE);
        s += '}';
    }
    s += "],\"objects\":[";
    for (size_t i = 0; i < mp.objs.size(); ++i) {
        const Entity &e = mp.ents[mp.objs[i]];
        if (i)
            s += ',';
        s += '[';
        JStr(s, mp.names[e.type]);
        s += ',';
        JInt(s, e.XPos >> 16);
        s += ',';
        JInt(s, e.YPos >> 16);
        s += ',';
        JInt(s, mp.objs[i]);
        s += ',';
        JInt(s, e.propertyValue);
        s += ',';
        JInt(s, e.state);
        s += ',';
        JInt(s, e.drawOrder);
        s += ']';
    }
    s += "]}";
    return s.c_str();
}

// Draw objects [first, first + count) of the period's list. JSON: {"done":n,"objs":[[i,stamp],...],"stamps":[[id,ox,oy,w,h],...]}
// (stamp -1 = draws nothing; stamps lists the new ones, their pixels come from tf_map_stamp).
TFMAP_API const char *tf_map_capture(int first, int count)
{
    std::string &s = tfJson;
    s              = "{\"done\":";
    int n          = (int)mp.objs.size();
    if (first < 0)
        first = 0;
    int last = first + count < n ? first + count : n;
    if (mp.pos < 0 || first >= n) {
        s += "0,\"objs\":[],\"stamps\":[]}";
        return s.c_str();
    }
    if (!mp.drawable) {
        for (int i = first; i < last; ++i) mp.objStamp[i] = -1;
    }
    else {
        MapGuard g;
        MapInstall in;
        CaptureBegin(g);
        if (!mp.live)
            InstallPeriod(in);
        memcpy(objectEntityList, mp.ents.data(), sizeof(objectEntityList));
        MapStamp st;
        for (int i = first; i < last; ++i) mp.objStamp[i] = CaptureSlot(mp.objs[i], st) ? AddStamp(st) : -1;
        UninstallPeriod(in);
        CaptureEnd(g);
    }
    JInt(s, last - first);
    s += ",\"objs\":[";
    for (int i = first; i < last; ++i) {
        if (i > first)
            s += ',';
        s += '[';
        JInt(s, i);
        s += ',';
        JInt(s, mp.objStamp[i]);
        s += ']';
    }
    s += "],\"stamps\":[";
    for (size_t k = stampsReported; k < stamps.size(); ++k) {
        if (k > stampsReported)
            s += ',';
        s += '[';
        JInt(s, (long long)k);
        s += ',';
        JInt(s, stamps[k].ox);
        s += ',';
        JInt(s, stamps[k].oy);
        s += ',';
        JInt(s, stamps[k].w);
        s += ',';
        JInt(s, stamps[k].h);
        s += ']';
    }
    stampsReported = stamps.size();
    s += "]}";
    return s.c_str();
}

TFMAP_API void tf_map_stamp(int id, uint32 *out)
{
    if (id >= 0 && id < (int)stamps.size())
        memcpy(out, stamps[id].px.data(), stamps[id].px.size() * 4);
}

// Render a w x h texel region of a tile layer into out (RGBA8888, transparent = 0). Each texel covers (1 << shift)^2 world
// pixels starting at world px,py. shift 0 = exact; 1 = 2x2 box filter; 2-3 from 4x4 px block averages; 4-6 from tile averages.
TFMAP_API void tf_map_render(int layerID, int px, int py, int w, int h, int shift, uint32 *out)
{
    memset(out, 0, sizeof(uint32) * w * h);
    if (mp.pos < 0 || layerID < 0 || layerID >= LAYER_COUNT || shift < 0 || shift > 6)
        return;
    const TileLayer &L = mp.layers[layerID];
    if (!L.xsize || !L.ysize)
        return;
    const ushort *pal = mp.pal;
    if (shift == 0) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                byte i = PixAt(L, px + x, py + y);
                if (i)
                    out[x + y * w] = Rgba565(pal[i]);
            }
        return;
    }
    int n = 1 << shift;
    if (shift == 2 || shift == 3) { // from the 4x4 block averages: 1 or 2x2 blocks per texel
        int nb = shift == 2 ? 1 : 2;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uint32 r = 0, g = 0, b = 0, a = 0;
                int bx = px + (x << shift), by = py + (y << shift);
                for (int sy = 0; sy < nb; ++sy)
                    for (int sx = 0; sx < nb; ++sx) {
                        uint32 c = BlockAt(L, bx + (sx << 2), by + (sy << 2)), ca = c >> 24;
                        if (!ca)
                            continue;
                        r += (c & 0xFF) * ca, g += ((c >> 8) & 0xFF) * ca, b += ((c >> 16) & 0xFF) * ca, a += ca;
                    }
                if (a)
                    out[x + y * w] = ((a / (nb * nb)) << 24) | ((b / a) << 16) | ((g / a) << 8) | (r / a);
            }
        return;
    }
    if (shift <= 3) {
        int step = n > 4 ? n / 4 : 1, per = n / step;
        int full = per * per;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uint32 r = 0, g = 0, b = 0, cnt = 0;
                int bx = px + (x << shift), by = py + (y << shift);
                for (int sy = 0; sy < n; sy += step)
                    for (int sx = 0; sx < n; sx += step) {
                        byte i = PixAt(L, bx + sx, by + sy);
                        if (!i)
                            continue;
                        uint32 c = Rgba565(pal[i]);
                        r += c & 0xFF, g += (c >> 8) & 0xFF, b += (c >> 16) & 0xFF, ++cnt;
                    }
                if (cnt)
                    out[x + y * w] = ((cnt * 255 / full) << 24) | ((b / cnt) << 16) | ((g / cnt) << 8) | (r / cnt);
            }
        return;
    }
    int tiles = n >> 4; // tiles per texel side (1, 2, 4)
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32 r = 0, g = 0, b = 0, a = 0;
            int bx = px + (x << shift), by = py + (y << shift);
            for (int ty = 0; ty < tiles; ++ty)
                for (int tx = 0; tx < tiles; ++tx) {
                    int t = TileAt(L, bx + (tx << 4), by + (ty << 4));
                    if (t < 0)
                        continue;
                    uint32 c = mp.tileAvg[t], ca = c >> 24;
                    if (!ca)
                        continue;
                    r += (c & 0xFF) * ca, g += ((c >> 8) & 0xFF) * ca, b += ((c >> 16) & 0xFF) * ca, a += ca;
                }
            if (a)
                out[x + y * w] = ((a / (tiles * tiles)) << 24) | ((b / a) << 16) | ((g / a) << 8) | (r / a);
        }
}

// Backdrop: the engine's own BG layer code (parallax included) draws every background layer of the period for one view with the
// camera at camX,camY into out (w <= CAP_W, h <= SCREEN_YSIZE, RGBA). All state it moves is put back.
TFMAP_API void tf_map_backdrop(int camX, int camY, int w, int h, uint32 *out)
{
    if (w > CAP_W)
        w = CAP_W;
    if (h > CAP_H)
        h = CAP_H;
    memset(out, 0, sizeof(uint32) * w * h);
    if (mp.pos < 0 || renderType != RENDER_SW)
        return;
    MapGuard g;
    CaptureBegin(g);
    ScreenSize(w);
    ushort *fb = capFB[0];
    memset(fb, 0, sizeof(ushort) * w * SCREEN_YSIZE);
    Engine.frameBuffer = fb;
    xScrollOffset      = camX;
    yScrollOffset      = camY;
    waterDrawPos       = SCREEN_YSIZE;
    static TFDrawSet set;
    static LineScroll h2, v2;
    static int lx, ly;
    h2 = mp.hpar;
    v2 = mp.vpar;
    std::vector<TileLayer> tmp;
    if (mp.live) {
        set = *g.draw;
        set.layouts = stageLayouts;
    }
    else {
        set.layouts      = mp.layers;
        set.activeLayers = mp.active;
        set.midPoint     = &mp.mid;
        set.hpar         = &h2;
        set.vpar         = &v2;
        set.chunks       = (Tiles128x128 *)mp.chunks;
        set.tileset      = (byte *)mp.tileset;
        set.pal          = (ushort(*)[PALETTE_SIZE])mp.palCopy.data();
        set.pal32        = (PaletteEntry(*)[PALETTE_SIZE])mp.pal32Copy.data();
        set.lastX        = &lx;
        set.lastY        = &ly;
    }
    tfDraw = &set;
    for (int slot = 0; slot < 4; ++slot) {
        int l = set.activeLayers[slot];
        if (l <= 0 || l >= LAYER_COUNT)
            continue; // FG (0) is the map itself; >= LAYER_COUNT = unused slot
        *set.lastX = -1;
        *set.lastY = -1;
        switch (set.layouts[l].type) {
            case LAYER_HSCROLL: DrawHLineScrollLayer(slot); break;
            case LAYER_VSCROLL: DrawVLineScrollLayer(slot); break;
            default: break; // 3D layers are effects
        }
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) out[x + y * w] = Rgba565(fb[x + y * w]);
    if (!mp.live) { // the copies scrolled: put their scroll back for the next view
        size_t hdr = sizeof(TileLayer) - offsetof(TileLayer, parallaxFactor);
        for (int i = 0; i < LAYER_COUNT; ++i) memcpy(&mp.layerCopy[i].parallaxFactor, mp.snap.layerHeader[i], hdr);
    }
    CaptureEnd(g);
}

TFMAP_API void tf_map_close()
{
    FreePeriod();
    playerStamp.px.clear();
    playerStampOk = false;
    tfMapOpen     = false;
    delete[] capFB[0];
    delete[] capFB[1];
    capFB[0] = capFB[1] = NULL;
}

} // extern "C"

// ---------------------------------------------------------------------------------------------------------------- self test

static unsigned long long MapStateHash()
{
    unsigned long long h = 1469598103934665603ULL;
    auto H = [&](const void *d, size_t n) {
        const byte *p = (const byte *)d;
        for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ULL;
    };
    H(objectEntityList, sizeof(objectEntityList));
    H(globalVariables, sizeof(globalVariables));
    H(&scriptEng, sizeof(scriptEng));
    H(scriptCode, scriptCodePos * sizeof(int));
    H(jumpTable, jumpTablePos * sizeof(int));
    H(typeNames, sizeof(typeNames));
    H(scriptFrames, scriptFrameCount * sizeof(SpriteFrame));
    H(animFrames, animFrameCount * sizeof(SpriteFrame));
    H(animationList, animationCount * sizeof(SpriteAnimation));
    H(gfxSurface, sizeof(gfxSurface));
    H(graphicData, gfxDataPosition);
    H(fullPalette, sizeof(fullPalette));
    H(gfxLineBuffer, sizeof(gfxLineBuffer));
    for (int i = 0; i < LAYER_COUNT; ++i) {
        H(stageLayouts[i].tiles, sizeof(stageLayouts[i].tiles));
        H(&stageLayouts[i].parallaxFactor, sizeof(TileLayer) - offsetof(TileLayer, parallaxFactor));
    }
    H(&hParallax.scrollPos, sizeof(hParallax.scrollPos));
    H(&vParallax.scrollPos, sizeof(vParallax.scrollPos));
    int sc[] = { xScrollOffset, yScrollOffset, objectLoop, activePlayer, SCREEN_XSIZE, GFX_LINESIZE, scriptCodePos, jumpTablePos,
                 scriptFrameCount, gfxDataPosition, animationCount, animFrameCount, stageMode, waterDrawPos };
    H(sc, sizeof(sc));
    H(playerList, sizeof(playerList));
    // rand() is not hashed (reading it would move it); the harness trace covers it
    return h;
}

static int MapCountCh(const char *s, char c)
{
    int n = 0;
    for (; *s; ++s) n += *s == c;
    return n;
}

void TF_MapSelfTest(const char *arg)
{
    (void)arg;
    unsigned long long h0 = MapStateHash();
    double t0             = MapNowMs();
    tf_map_pause(1);
    const char *open = tf_map_open();
    double tOpen     = MapNowMs() - t0;
    printf("TF: map open %.2f ms: %s\n", tOpen, open);
    int grp[8];
    int n = TF_MapGroup(grp);
    if (!n)
        grp[n++] = stageListPosition;
    std::vector<uint32> buf(256 * 256), back(424 * 240);
    for (int i = 0; i < n; ++i) {
        double ta      = MapNowMs();
        const char *pj = tf_map_period(grp[i]);
        double tSel    = MapNowMs() - ta;
        int objs       = MapCountCh(pj, '[') - 2;
        printf("TF: map period %s select %.2f ms (%d objects, ok=%d)\n", stageList[activeStageList][grp[i]].folder, tSel, objs, (int)(strstr(pj, "\"ok\":true") != NULL));
        if (!strstr(pj, "\"ok\":true"))
            continue;
        double tc = MapNowMs();
        int drawn = 0, done = 0;
        for (int f = 0; f < (int)mp.objs.size(); f += 64) {
            tf_map_capture(f, 64);
            done += 64;
        }
        for (size_t k = 0; k < mp.objStamp.size(); ++k) drawn += mp.objStamp[k] >= 0;
        double tCap = MapNowMs() - tc;
        size_t bytes = 0;
        for (auto &st : stamps) bytes += st.px.size() * 4;
        printf("TF: map period %s capture %.1f ms for %d objects (%.3f ms each), %d drawn, %d unique stamps (%.0f KB)\n",
               stageList[activeStageList][grp[i]].folder, tCap, (int)mp.objs.size(), mp.objs.empty() ? 0.0 : tCap / mp.objs.size(), drawn,
               (int)stamps.size(), bytes / 1024.0);
        for (int sh = 0; sh <= 6; ++sh) {
            double tr = MapNowMs();
            int reps  = 4;
            for (int r = 0; r < reps; ++r) tf_map_render(0, (r * 256) << sh, 0, 256, 256, sh, buf.data());
            printf("TF: map render chunk 256x256 shift %d: %.2f ms\n", sh, (MapNowMs() - tr) / reps);
        }
        double tb = MapNowMs();
        tf_map_backdrop(0, 0, 424, 240, back.data());
        printf("TF: map backdrop 424x240 %.2f ms\n", MapNowMs() - tb);
        if (const char *dir = getenv("RSDK_MAP_DUMP")) { // raw RGBA of the backdrop and the first chunk, for eyeballing (never commit)
            char path[0x200];
            snprintf(path, sizeof(path), "%s/%s_backdrop_424x240.rgba", dir, stageList[activeStageList][grp[i]].folder);
            if (FILE *f = fopen(path, "wb")) { fwrite(back.data(), 4, back.size(), f); fclose(f); }
        }
    }
    tf_map_close();
    tf_map_pause(0);
    unsigned long long h1 = MapStateHash();
    printf("TF: map selftest total %.1f ms, state hash before %016llx after %016llx %s\n", MapNowMs() - t0, h0, h1, h0 == h1 ? "SAME" : "DIFFERENT");
    fflush(stdout);
}

// ---------------------------------------------------------------------------------------------------------------- Android JNI

#if RETRO_PLATFORM == RETRO_ANDROID
extern "C" {
#define MAPJNI(ret, name) JNIEXPORT ret JNICALL Java_dev_awkto_timeflash_MapNative_##name
MAPJNI(jboolean, nativePause)(JNIEnv *, jclass, jboolean on) { return tf_map_pause(on) ? JNI_TRUE : JNI_FALSE; }
MAPJNI(jboolean, nativeInStage)(JNIEnv *, jclass) { return tf_map_in_stage() ? JNI_TRUE : JNI_FALSE; } // #51
MAPJNI(jstring, nativeOpen)(JNIEnv *env, jclass) { return env->NewStringUTF(tf_map_open()); }
MAPJNI(jstring, nativePeriod)(JNIEnv *env, jclass, jint pos) { return env->NewStringUTF(tf_map_period(pos)); }
MAPJNI(jstring, nativeCapture)(JNIEnv *env, jclass, jint first, jint count) { return env->NewStringUTF(tf_map_capture(first, count)); }
MAPJNI(void, nativeStamp)(JNIEnv *env, jclass, jint id, jintArray out)
{
    if (id < 0 || id >= (int)stamps.size() || env->GetArrayLength(out) < (jsize)stamps[id].px.size())
        return;
    // Android bitmaps want ARGB ints; the stamps are RGBA bytes
    std::vector<jint> tmp(stamps[id].px.size());
    for (size_t i = 0; i < tmp.size(); ++i) {
        uint32 c = stamps[id].px[i];
        tmp[i]   = (jint)((c & 0xFF00FF00u) | ((c & 0xFF) << 16) | ((c >> 16) & 0xFF));
    }
    env->SetIntArrayRegion(out, 0, (jsize)tmp.size(), tmp.data());
}
MAPJNI(void, nativePlayerStamp)(JNIEnv *env, jclass, jintArray out)
{
    if (!playerStampOk || env->GetArrayLength(out) < (jsize)playerStamp.px.size())
        return;
    std::vector<jint> tmp(playerStamp.px.size());
    for (size_t i = 0; i < tmp.size(); ++i) {
        uint32 c = playerStamp.px[i];
        tmp[i]   = (jint)((c & 0xFF00FF00u) | ((c & 0xFF) << 16) | ((c >> 16) & 0xFF));
    }
    env->SetIntArrayRegion(out, 0, (jsize)tmp.size(), tmp.data());
}
static void ToArgb(std::vector<uint32> &b)
{
    for (auto &c : b) c = (c & 0xFF00FF00u) | ((c & 0xFF) << 16) | ((c >> 16) & 0xFF);
}
MAPJNI(void, nativeRender)(JNIEnv *env, jclass, jint layer, jint px, jint py, jint w, jint h, jint shift, jintArray out)
{
    std::vector<uint32> b((size_t)w * h);
    tf_map_render(layer, px, py, w, h, shift, b.data());
    ToArgb(b);
    env->SetIntArrayRegion(out, 0, w * h, (const jint *)b.data());
}
MAPJNI(void, nativeBackdrop)(JNIEnv *env, jclass, jint camX, jint camY, jint w, jint h, jintArray out)
{
    std::vector<uint32> b((size_t)w * h);
    tf_map_backdrop(camX, camY, w, h, b.data());
    ToArgb(b);
    env->SetIntArrayRegion(out, 0, w * h, (const jint *)b.data());
}
MAPJNI(void, nativeClose)(JNIEnv *, jclass) { tf_map_close(); }
}
#endif

#endif
