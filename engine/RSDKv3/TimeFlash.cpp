#include "RetroEngine.hpp"

#if !RETRO_USE_ORIGINAL_CODE

#include <stdlib.h>
#include <vector>
#include <algorithm>

bool tfDebugSwap       = false;
bool tfDebugSwapConfig = false;
bool tfSwapPending     = false;
bool tfSwapLoading     = false;

static struct {
    int xScrollOffset, yScrollOffset, xScrollA, xScrollB, yScrollA, yScrollB, yScrollMove;
    int cameraShakeX, cameraShakeY, cameraAdjustY;
    int screenXPos, screenYPos, lookPos, trackScroll;
    int frameCounter;
    int lw, lh, yb2, nyb2, xb2;
    char folder[64];
} tfCarry;

static int FindGlobal(const char *name)
{
    for (int v = 0; v < globalVariablesCount; ++v)
        if (StrComp(name, globalVariableNames[v]))
            return v;
    return -1;
}

void TF_InitSettings()
{
    const char *rl = getenv("RSDK_SWAP_RELOAD");
    if (rl && atoi(rl))
        tfSnapEnabled = false;
    tfDebugSwap = tfDebugSwapConfig;
    const char *e = getenv("RSDK_DEBUG_SWAP");
    if (e)
        tfDebugSwap = atoi(e) != 0;
    if (tfDebugSwap)
        printf("TF: debug swap enabled (F1-F4 = Present/Past/Good Future/Bad Future)\n");
}

void TF_HotkeyRequest(int request)
{
    // only while a stage is running normally
    if (Engine.gameMode != ENGINE_MAINGAME || stageMode != STAGEMODE_NORMAL)
        return;
    int id = FindGlobal("TimeFlash.Request");
    if (id >= 0)
        globalVariables[id] = request;
}

void TF_OnLoadStage()
{
    int id = FindGlobal("TimeFlash.Active");
    if (id >= 0 && globalVariables[id] != 0 && Engine.gameMode == ENGINE_MAINGAME)
        tfSwapPending = true;
}

void TF_SaveCarryState()
{
    Player &p = playerList[0];
    tfCarry.xScrollOffset = xScrollOffset;
    tfCarry.yScrollOffset = yScrollOffset;
    tfCarry.xScrollA      = xScrollA;
    tfCarry.xScrollB      = xScrollB;
    tfCarry.yScrollA      = yScrollA;
    tfCarry.yScrollB      = yScrollB;
    tfCarry.yScrollMove   = yScrollMove;
    tfCarry.cameraShakeX  = cameraShakeX;
    tfCarry.cameraShakeY  = cameraShakeY;
    tfCarry.cameraAdjustY = cameraAdjustY;
    tfCarry.screenXPos    = p.screenXPos;
    tfCarry.screenYPos    = p.screenYPos;
    tfCarry.lookPos       = p.lookPos;
    tfCarry.trackScroll   = p.trackScroll;
    tfCarry.frameCounter  = frameCounter;
    tfCarry.lw = stageLayouts[0].xsize; tfCarry.lh = stageLayouts[0].ysize; tfCarry.yb2 = yBoundary2; tfCarry.nyb2 = newYBoundary2; tfCarry.xb2 = xBoundary2;
    StrCopy(tfCarry.folder, currentStageFolder);
}

void TF_RestoreCarryState()
{
    Player &p     = playerList[0];
    xScrollOffset = tfCarry.xScrollOffset;
    yScrollOffset = tfCarry.yScrollOffset;
    xScrollA      = tfCarry.xScrollA;
    xScrollB      = tfCarry.xScrollB;
    yScrollA      = tfCarry.yScrollA;
    yScrollB      = tfCarry.yScrollB;
    yScrollMove   = tfCarry.yScrollMove;
    cameraShakeX  = tfCarry.cameraShakeX;
    cameraShakeY  = tfCarry.cameraShakeY;
    cameraAdjustY = tfCarry.cameraAdjustY;
    p.screenXPos  = tfCarry.screenXPos;
    p.screenYPos  = tfCarry.screenYPos;
    p.lookPos     = tfCarry.lookPos;
    p.trackScroll = tfCarry.trackScroll;
    frameCounter  = tfCarry.frameCounter; // sub-second part of the stage timer
}

static inline double NowMs()
{
    return SDL_GetPerformanceCounter() * 1000.0 / SDL_GetPerformanceFrequency();
}

static struct {
    const char *name[48];
    double ms[48];
    int n;
    double last, start;
} tfProf;

void TF_ProfReset()
{
    tfProf.n     = 0;
    tfProf.start = tfProf.last = NowMs();
}

void TF_ProfMark(const char *name)
{
    double t = NowMs();
    int i;
    for (i = 0; i < tfProf.n; ++i)
        if (tfProf.name[i] == name || !strcmp(tfProf.name[i], name))
            break;
    if (i == tfProf.n && tfProf.n < 48) {
        tfProf.name[i] = name;
        tfProf.ms[i]   = 0;
        ++tfProf.n;
    }
    if (i < 48)
        tfProf.ms[i] += t - tfProf.last;
    tfProf.last = t;
}

void TF_ProfDump(const char *label)
{
    if (!tfDebugSwap)
        return;
    printf("TF: prof %s total=%.2f ms:", label, NowMs() - tfProf.start);
    for (int i = 0; i < tfProf.n; ++i)
        printf(" %s=%.2f", tfProf.name[i], tfProf.ms[i]);
    printf("\n");
    fflush(stdout);
}

bool tfFrameIsSwap = false;
static std::vector<float> tfFrameMs;
static std::vector<char> tfFrameSwap;
static double tfFrameT0;

void TF_FrameBegin()
{
    tfFrameIsSwap = false;
    tfFrameT0     = NowMs();
}

void TF_FrameEnd()
{
    if (!tfDebugSwap)
        return;
    tfFrameMs.push_back((float)(NowMs() - tfFrameT0));
    tfFrameSwap.push_back(tfFrameIsSwap);
}

void TF_FrameReport()
{
    if (!tfDebugSwap || tfFrameMs.size() < 10)
        return;
    std::vector<float> normal;
    std::vector<char> near(tfFrameMs.size(), 0);
    for (size_t i = 0; i < tfFrameMs.size(); ++i)
        if (tfFrameSwap[i])
            for (int d = -3; d <= 3; ++d)
                if ((int)i + d >= 0 && i + d < tfFrameMs.size())
                    near[i + d] = 1;
    // skip the first 200 frames (boot + intro) when judging steady state
    for (size_t i = 200; i < tfFrameMs.size(); ++i)
        if (!near[i])
            normal.push_back(tfFrameMs[i]);
    std::sort(normal.begin(), normal.end());
    if (!normal.empty())
        printf("TF: frametime non-swap frames: n=%d median=%.2f p99=%.2f max=%.2f ms\n", (int)normal.size(), normal[normal.size() / 2],
               normal[normal.size() * 99 / 100], normal.back());
    for (size_t i = 0; i < tfFrameMs.size(); ++i) {
        if (!tfFrameSwap[i])
            continue;
        printf("TF: frametime swap frame %d = %.2f ms; neighbours:", (int)i, tfFrameMs[i]);
        for (int d = -3; d <= 3; ++d)
            if (d && (int)i + d >= 0 && i + d < tfFrameMs.size())
                printf(" %.2f", tfFrameMs[i + d]);
        printf("\n");
    }
    fflush(stdout);
}

void TF_LogLoad()
{
    if (!tfDebugSwap && !thActive)
        return;
    printf("TF: loaded %s list=%d pos=%d layout0=%dx%d (x128 px: %dx%d) start player=%d,%d\n", currentStageFolder, activeStageList, stageListPosition,
           stageLayouts[0].xsize, stageLayouts[0].ysize, stageLayouts[0].xsize * 128, stageLayouts[0].ysize * 128, playerList[0].XPos >> 16,
           playerList[0].YPos >> 16);
    fflush(stdout);
}

void TF_LogSwap(double ms)
{
    printf("TF: swap frame=%d list=%d pos=%d stage=%s load=%.2f ms\n", thFrame, activeStageList, stageListPosition, currentStageFolder, ms);
    printf("TF:   from %s: layout0 %dx%d, yBoundary2 %d newY2 %d xBoundary2 %d\n", tfCarry.folder, tfCarry.lw, tfCarry.lh, tfCarry.yb2, tfCarry.nyb2, tfCarry.xb2);
    printf("TF:   to layout0 %dx%d chunks, bounds x %d..%d y %d..%d (new %d..%d %d..%d), player %d,%d\n", stageLayouts[0].xsize, stageLayouts[0].ysize, xBoundary1, xBoundary2, yBoundary1,
           yBoundary2, newXBoundary1, newXBoundary2, newYBoundary1, newYBoundary2, playerList[0].XPos >> 16, playerList[0].YPos >> 16);
    fflush(stdout);
}


// ---------------------------------------------------------------------------------------------------------------------
// Per-period stage snapshots (issue #8)
//
// When a normal stage load starts for a zone act that has several time periods (folders R11A..R11D, R13C/D), every period
// of that act is loaded once through the normal slow path ("act start"), and the state that LoadStageFiles produces just
// before ProcessStartupObjects is copied out. A swap then restores that state with memcpy instead of reading Data.rsdk,
// parsing scripts and decoding GIFs. ProcessStartupObjects still runs live (it resets the per-object state), but its
// sprite sheets and animation files hit caches taken from the build run.
// ---------------------------------------------------------------------------------------------------------------------

bool tfSnapEnabled = true; // RSDK_SWAP_RELOAD=1 forces the old reload path

extern bool loadGlobalScripts;
extern int globalObjCount;

typedef std::vector<byte> Buf;

static void BufSet(Buf &b, const void *src, size_t n)
{
    b.resize(n);
    if (n)
        memcpy(b.data(), src, n);
}

struct TFAnimRec {
    char name[0x40];
    int animCount;
    std::vector<SpriteAnimation> anims;
    std::vector<int> animFrameRel;
    std::vector<SpriteFrame> frames;
    std::vector<Hitbox> hitboxes;
};

struct TFTextRec {
    char path[0x100];
    byte mapCode;
    int textDataPos;
    ushort rowCount;
    std::vector<ushort> textData;
    std::vector<int> entryStart, entrySize;
};

struct TFLayerSnap {
    bool full;
    Buf header; // everything after the big arrays
    Buf tiles;  // trimmed (zero tail dropped)
    Buf lineScroll;
};

struct TFSnap {
    bool loaded    = false; // stage state captured
    bool resources = false; // sprite sheets captured
    int pos        = -1;
    // scalars
    int stageSFXCount, scriptFunctionCount, scriptCodePos, scriptCodeOffset, jumpTablePos, jumpTableOffset, aliasCount, lineID;
    bool loadGlobal;
    int globalObjs;
    byte activeLayers[4], midPoint, word2;
    int bounds[9], actId;
    char cardText[0x100];
    // data
    Buf code, jumps, scriptFuncs, objScripts, typeNames, tileset, chunks, collision, hpar, vpar, pal16, pal32, entities, floor3d, sfxNames;
    TFLayerSnap layers[LAYER_COUNT];
    std::vector<SFXInfo> sfx;
    // resources
    Buf surfaces, gfx;
    int gfxPos;
    std::vector<TFAnimRec> anims;
    std::vector<TFTextRec> texts;
    size_t Bytes() const
    {
        size_t n = code.size() + jumps.size() + scriptFuncs.size() + objScripts.size() + typeNames.size() + tileset.size() + chunks.size()
                   + collision.size() + hpar.size() + vpar.size() + pal16.size() + pal32.size() + entities.size() + floor3d.size() + sfxNames.size()
                   + surfaces.size() + gfx.size();
        for (int i = 0; i < LAYER_COUNT; ++i)
            n += layers[i].header.size() + layers[i].tiles.size() + layers[i].lineScroll.size();
        for (size_t i = 0; i < anims.size(); ++i)
            n += sizeof(TFAnimRec) + anims[i].anims.size() * sizeof(SpriteAnimation) + anims[i].frames.size() * sizeof(SpriteFrame)
                 + anims[i].hitboxes.size() * sizeof(Hitbox);
        return n;
    }
};

static const int TF_MAXSNAPS = 4;
static TFSnap tfSnaps[TF_MAXSNAPS];
static bool tfGroupActive = false;
static int tfGroupList    = -1;
static int tfGroupPos[TF_MAXSNAPS];
static int tfGroupCount = 0;
static char tfGroupKey[0x100];
static std::vector<void *> tfOwnedSfx; // stage SFX buffers owned by snapshots (never freed by ReleaseStageSfx)

static TFSnap *tfCap    = NULL; // snapshot being captured by the current load
static TFSnap *tfReplay = NULL; // snapshot whose animation cache serves the current ProcessStartupObjects

bool TF_SfxOwned(void *p)
{
    for (size_t i = 0; i < tfOwnedSfx.size(); ++i)
        if (tfOwnedSfx[i] == p)
            return true;
    return false;
}

// ---- music byte cache ----
struct TFMusic {
    char name[0x100];
    byte *data;
    size_t size;
    bool retired; // cache dropped while a stream still used it; freed when the stream releases it
};
static std::vector<TFMusic> tfMusic;
static size_t tfMusicBytes = 0;

byte *TF_MusicCached(const char *fileName, size_t *size)
{
    for (size_t i = 0; i < tfMusic.size(); ++i)
        if (!tfMusic[i].retired && !strcmp(tfMusic[i].name, fileName)) {
            *size = tfMusic[i].size;
            return tfMusic[i].data;
        }
    return NULL;
}

bool TF_MusicRelease(byte *p)
{
    for (size_t i = 0; i < tfMusic.size(); ++i)
        if (tfMusic[i].data == p) {
            if (tfMusic[i].retired) {
                free(p);
                tfMusic.erase(tfMusic.begin() + i);
            }
            return true;
        }
    return false;
}

static void MusicDrop()
{
    for (size_t i = 0; i < tfMusic.size();) {
        bool inUse = false;
        for (int k = 0; k < STREAMFILE_COUNT; ++k)
            if (streamFile[k].buffer == tfMusic[i].data)
                inUse = true;
        if (inUse) {
            tfMusic[i].retired = true;
            ++i;
        }
        else {
            free(tfMusic[i].data);
            tfMusic.erase(tfMusic.begin() + i);
        }
    }
    tfMusicBytes = 0;
}

// read every track the period registered (the startup scripts have just called SetMusicTrack)
static void MusicPrefetch()
{
    for (int t = 0; t < TRACK_COUNT; ++t) {
        const char *n = musicTracks[t].fileName;
        if (!n[0] || !strcmp(n, "Data/Music/"))
            continue;
        size_t sz;
        if (TF_MusicCached(n, &sz))
            continue;
        FileInfo info;
        if (!LoadFile(n, &info))
            continue;
        TFMusic m;
        snprintf(m.name, sizeof(m.name), "%s", n);
        m.size    = info.vFileSize;
        m.data    = (byte *)malloc(m.size);
        m.retired = false;
        FileRead(m.data, m.size);
        CloseFile();
        tfMusicBytes += m.size;
        tfMusic.push_back(m);
    }
}

static TFSnap *FindSnap(int pos)
{
    for (int i = 0; i < tfGroupCount; ++i)
        if (tfGroupPos[i] == pos)
            return &tfSnaps[i];
    return NULL;
}

// sibling periods of a stage: same list, same folder minus the last letter (A-D), same act id
static int GroupOf(int list, int pos, int *out, char *key)
{
    if (list < 0 || list >= STAGELIST_MAX || pos < 0 || pos >= stageListCount[list])
        return 0;
    const char *f = stageList[list][pos].folder;
    int len       = (int)strlen(f);
    if (len < 2 || f[len - 1] < 'A' || f[len - 1] > 'D')
        return 0;
    int n = 0;
    for (int p = 0; p < stageListCount[list] && n < TF_MAXSNAPS; ++p) {
        const char *g = stageList[list][p].folder;
        if ((int)strlen(g) == len && !strncmp(f, g, len - 1) && g[len - 1] >= 'A' && g[len - 1] <= 'D' && !strcmp(stageList[list][p].id, stageList[list][pos].id))
            out[n++] = p;
    }
    if (key)
        sprintf(key, "%d:%.*s:%s", list, len - 1, f, stageList[list][pos].id);
    return n >= 2 ? n : 0;
}

static void FreeSnaps()
{
    ReleaseStageSfx(); // owned buffers are only unlinked by this, not freed
    MusicDrop();
    for (size_t i = 0; i < tfOwnedSfx.size(); ++i)
        free(tfOwnedSfx[i]);
    tfOwnedSfx.clear();
    for (int i = 0; i < TF_MAXSNAPS; ++i)
        tfSnaps[i] = TFSnap();
    tfGroupActive = false;
    tfGroupCount  = 0;
    tfGroupList   = -1;
    tfGroupKey[0] = 0;
}

bool TF_SnapWantsCapture(int list, int pos)
{
    if (!tfSnapEnabled || !tfGroupActive || list != tfGroupList)
        return false;
    TFSnap *s = FindSnap(pos);
    return s && !(s->loaded && s->resources);
}

static void CaptureLayer(TFLayerSnap &d, TileLayer &l, bool full)
{
    d.full = full;
    size_t hdr = sizeof(TileLayer) - offsetof(TileLayer, parallaxFactor);
    BufSet(d.header, &l.parallaxFactor, hdr);
    if (!full) {
        d.tiles.clear();
        d.lineScroll.clear();
        return;
    }
    size_t n = sizeof(l.tiles);
    const byte *t = (const byte *)l.tiles;
    while (n && !t[n - 1])
        --n;
    BufSet(d.tiles, t, n);
    n = sizeof(l.lineScroll);
    while (n && !l.lineScroll[n - 1])
        --n;
    BufSet(d.lineScroll, l.lineScroll, n);
}

static void RestoreLayer(TFLayerSnap &d, TileLayer &l)
{
    size_t hdr = sizeof(TileLayer) - offsetof(TileLayer, parallaxFactor);
    memcpy(&l.parallaxFactor, d.header.data(), hdr);
    if (!d.full)
        return;
    memset(l.tiles, 0, sizeof(l.tiles));
    if (!d.tiles.empty())
        memcpy(l.tiles, d.tiles.data(), d.tiles.size());
    memset(l.lineScroll, 0, 0x7FFF); // same extent the loader clears
    if (!d.lineScroll.empty())
        memcpy(l.lineScroll, d.lineScroll.data(), d.lineScroll.size());
}

// Called by LoadStageFiles after a full load, just before ProcessStartupObjects.
void TF_SnapCaptureLoaded(int pos)
{
    TFSnap *s = FindSnap(pos);
    if (!s)
        return;
    *s = TFSnap(); // drop stale partial data (its SFX buffers stay owned until FreeSnaps)
    s->pos                 = pos;
    s->stageSFXCount       = stageSFXCount;
    s->scriptFunctionCount = scriptFunctionCount;
    s->scriptCodePos       = scriptCodePos;
    s->scriptCodeOffset    = scriptCodeOffset;
    s->jumpTablePos        = jumpTablePos;
    s->jumpTableOffset     = jumpTableOffset;
    s->aliasCount          = aliasCount;
    s->lineID              = lineID;
    s->loadGlobal          = loadGlobalScripts;
    s->globalObjs          = globalObjCount;
    memcpy(s->activeLayers, activeTileLayers, 4);
    s->midPoint = tLayerMidPoint;
    s->word2    = titleCardWord2;
    int b[9]    = { xBoundary1, newXBoundary1, yBoundary1, newYBoundary1, xBoundary2, yBoundary2, waterLevel, newXBoundary2, newYBoundary2 };
    memcpy(s->bounds, b, sizeof(b));
    s->actId = actID;
    memcpy(s->cardText, titleCardText, sizeof(titleCardText));

    BufSet(s->code, scriptCode, scriptCodePos * sizeof(int));
    BufSet(s->jumps, jumpTable, jumpTablePos * sizeof(int));
    BufSet(s->scriptFuncs, scriptFunctionList, sizeof(scriptFunctionList));
    BufSet(s->objScripts, objectScriptList, sizeof(objectScriptList));
    BufSet(s->typeNames, typeNames, sizeof(typeNames));
    BufSet(s->tileset, tilesetGFXData, sizeof(tilesetGFXData));
    BufSet(s->chunks, &tiles128x128, sizeof(tiles128x128));
    BufSet(s->collision, collisionMasks, sizeof(collisionMasks));
    BufSet(s->hpar, &hParallax, sizeof(hParallax));
    BufSet(s->vpar, &vParallax, sizeof(vParallax));
    BufSet(s->pal16, fullPalette[0], sizeof(fullPalette[0]));
    BufSet(s->pal32, fullPalette32[0], sizeof(fullPalette32[0]));
    BufSet(s->entities, objectEntityList, sizeof(objectEntityList));
    BufSet(s->floor3d, tile3DFloorBuffer, sizeof(tile3DFloorBuffer));
    BufSet(s->sfxNames, stageSfxNames, stageSFXCount * sizeof(stageSfxNames[0]));
    // layers 0..N are used, where N is the last layer with a type or the highest active layer
    int lastUsed = 0;
    for (int i = 0; i < LAYER_COUNT; ++i)
        if (stageLayouts[i].type != LAYER_NOSCROLL || stageLayouts[i].xsize || stageLayouts[i].ysize)
            lastUsed = i;
    for (int i = 0; i < 4; ++i)
        if (activeTileLayers[i] < LAYER_COUNT && activeTileLayers[i] > lastUsed)
            lastUsed = activeTileLayers[i];
    for (int i = 0; i < LAYER_COUNT; ++i)
        CaptureLayer(s->layers[i], stageLayouts[i], i <= lastUsed);
    // adopt the stage SFX buffers: they become owned by the snapshot and are shared with the live slots
    for (int i = 0; i < stageSFXCount; ++i) {
        SFXInfo &sf = sfxList[globalSFXCount + i];
        s->sfx.push_back(sf);
        if (sf.loaded && sf.buffer && !TF_SfxOwned(sf.buffer))
            tfOwnedSfx.push_back(sf.buffer);
    }
    s->loaded = true;
    tfCap     = s;
}

// Called after ProcessStartupObjects of the same load
void TF_SnapCaptureResources()
{
    TFSnap *s = tfCap;
    tfCap     = NULL;
    if (!s)
        return;
    BufSet(s->surfaces, gfxSurface, sizeof(gfxSurface));
    BufSet(s->gfx, graphicData, gfxDataPosition);
    s->gfxPos    = gfxDataPosition;
    MusicPrefetch();
    s->resources = true;
}

void TF_SnapAbortCapture()
{
    if (tfCap) {
        tfCap->loaded = false;
        tfCap         = NULL;
    }
}

bool TF_SnapCanRestore(int pos)
{
    if (!tfSnapEnabled || !tfGroupActive)
        return false;
    TFSnap *s = FindSnap(pos);
    return s && s->loaded && s->resources;
}

// Replaces everything LoadStageFiles does up to (not including) ProcessStartupObjects
void TF_SnapRestore(int pos)
{
    TFSnap *s = FindSnap(pos);
    int prevCodePos = scriptCodePos, prevJumpPos = jumpTablePos;

    ReleaseStageSfx(); // snapshot-owned buffers are unlinked, not freed
    stageSFXCount = s->stageSFXCount;
    for (int i = 0; i < s->stageSFXCount; ++i)
        sfxList[globalSFXCount + i] = s->sfx[i];
    memcpy(stageSfxNames, s->sfxNames.data(), s->sfxNames.size());

    // scripts
    memcpy(scriptCode, s->code.data(), s->code.size());
    if (prevCodePos * sizeof(int) > s->code.size())
        memset((byte *)scriptCode + s->code.size(), 0, prevCodePos * sizeof(int) - s->code.size());
    memcpy(jumpTable, s->jumps.data(), s->jumps.size());
    if (prevJumpPos * sizeof(int) > s->jumps.size())
        memset((byte *)jumpTable + s->jumps.size(), 0, prevJumpPos * sizeof(int) - s->jumps.size());
    scriptCodePos       = s->scriptCodePos;
    scriptCodeOffset    = s->scriptCodeOffset;
    jumpTablePos        = s->jumpTablePos;
    jumpTableOffset     = s->jumpTableOffset;
    scriptFunctionCount = s->scriptFunctionCount;
    aliasCount          = s->aliasCount;
    lineID              = s->lineID;
    scriptFrameCount    = 0;
    jumpTableStackPos   = 0;
    functionStackPos    = 0;
    memcpy(scriptFunctionList, s->scriptFuncs.data(), s->scriptFuncs.size());
    memcpy(objectScriptList, s->objScripts.data(), s->objScripts.size());
    memcpy(typeNames, s->typeNames.data(), s->typeNames.size());
    loadGlobalScripts = s->loadGlobal;
    globalObjCount    = s->globalObjs;
    for (int p = 0; p < PLAYER_COUNT; ++p) {
        playerList[p].animationFile = GetDefaultAnimationRef();
        playerList[p].boundEntity   = &objectEntityList[p];
    }
    for (int c = 0; c < COLSTORE_COUNT; c++) {
        collisionStorage[c].entityNo = -1;
        collisionStorage[c].type     = -1;
        collisionStorage[c].left     = 0;
        collisionStorage[c].top      = 0;
        collisionStorage[c].right    = 0;
        collisionStorage[c].bottom   = 0;
    }

    // palette bank 0 (master palette, stage entries 96-127, tileset entries 128-255)
    memcpy(fullPalette[0], s->pal16.data(), s->pal16.size());
    memcpy(fullPalette32[0], s->pal32.data(), s->pal32.size());

    // stage data
    memcpy(tilesetGFXData, s->tileset.data(), s->tileset.size());
    memcpy(collisionMasks, s->collision.data(), s->collision.size());
    memcpy(&hParallax, s->hpar.data(), s->hpar.size());
    memcpy(&vParallax, s->vpar.data(), s->vpar.size());
    for (int i = 0; i < LAYER_COUNT; ++i)
        RestoreLayer(s->layers[i], stageLayouts[i]);
    memcpy(&tiles128x128, s->chunks.data(), s->chunks.size());

    // layout, object placement, boundaries, title card text
    memcpy(activeTileLayers, s->activeLayers, 4);
    tLayerMidPoint = s->midPoint;
    titleCardWord2 = s->word2;
    memcpy(titleCardText, s->cardText, sizeof(titleCardText));
    xBoundary1    = s->bounds[0];
    newXBoundary1 = s->bounds[1];
    yBoundary1    = s->bounds[2];
    newYBoundary1 = s->bounds[3];
    xBoundary2    = s->bounds[4];
    yBoundary2    = s->bounds[5];
    waterLevel    = s->bounds[6];
    newXBoundary2 = s->bounds[7];
    newYBoundary2 = s->bounds[8];
    actID         = s->actId;
    memcpy(objectEntityList, s->entities.data(), s->entities.size());
    memcpy(tile3DFloorBuffer, s->floor3d.data(), s->floor3d.size());

    // sprite sheets: restoring the finished table makes the startup scripts' LoadSpriteSheet calls cache hits
    // Sprite sheet pixels are never written after loading, and a sheet's pixels depend only on its file, so a sheet that
    // sits at the same position with the same size and name in the live table does not need to be copied again.
    const GFXSurface *tg = (const GFXSurface *)s->surfaces.data();
    for (int i = 0; i < SURFACE_COUNT; ++i) {
        if (!tg[i].fileName[0])
            continue;
        const GFXSurface &lv = gfxSurface[i];
        if (lv.dataPosition == tg[i].dataPosition && lv.width == tg[i].width && lv.height == tg[i].height && !strcmp(lv.fileName, tg[i].fileName))
            continue;
        memcpy(graphicData + tg[i].dataPosition, s->gfx.data() + tg[i].dataPosition, (size_t)tg[i].width * tg[i].height);
    }
    memcpy(gfxSurface, s->surfaces.data(), s->surfaces.size());
    gfxDataPosition = s->gfxPos;
    tfReplay        = s;
}

void TF_SnapEndStartup()
{
    tfReplay = NULL;
}

// ---- animation file cache ----
bool TF_AnimReplay(const char *fileName)
{
    if (!tfReplay)
        return false;
    for (size_t i = 0; i < tfReplay->anims.size(); ++i) {
        TFAnimRec &r = tfReplay->anims[i];
        if (strcmp(r.name, fileName))
            continue;
        if (animationCount + (int)r.anims.size() > ANIMATION_COUNT || animFrameCount + (int)r.frames.size() > SPRITEFRAME_COUNT
            || hitboxCount + (int)r.hitboxes.size() > HITBOX_COUNT)
            return false;
        AnimationFile *af = &animationFileList[animationFileCount];
        af->animCount     = r.animCount;
        af->aniListOffset = animationCount;
        int frameBase     = animFrameCount;
        for (size_t a = 0; a < r.anims.size(); ++a) {
            SpriteAnimation &an = animationList[animationCount++];
            an                  = r.anims[a];
            an.frameListOffset  = frameBase + r.animFrameRel[a];
        }
        for (size_t f = 0; f < r.frames.size(); ++f)
            animFrames[animFrameCount++] = r.frames[f];
        af->hitboxListOffset = hitboxCount;
        for (size_t h = 0; h < r.hitboxes.size(); ++h)
            hitboxList[hitboxCount++] = r.hitboxes[h];
        return true;
    }
    return false;
}

static int animRecA, animRecF, animRecH;
void TF_AnimRecordBegin()
{
    animRecA = animationCount;
    animRecF = animFrameCount;
    animRecH = hitboxCount;
}

void TF_AnimRecordEnd(const char *fileName, int fileIndex)
{
    if (!tfCap || animationCount == animRecA)
        return;
    tfCap->anims.push_back(TFAnimRec());
    TFAnimRec &r = tfCap->anims.back();
    snprintf(r.name, sizeof(r.name), "%s", fileName);
    r.animCount = animationFileList[fileIndex].animCount;
    for (int a = animRecA; a < animationCount; ++a) {
        r.anims.push_back(animationList[a]);
        r.animFrameRel.push_back(animationList[a].frameListOffset - animRecF);
    }
    for (int f = animRecF; f < animFrameCount; ++f)
        r.frames.push_back(animFrames[f]);
    for (int h = animRecH; h < hitboxCount; ++h)
        r.hitboxes.push_back(hitboxList[h]);
}

// ---- static text file cache (LoadTextFile) ----
bool TF_TextReplay(TextMenu *menu, const char *filePath, byte mapCode)
{
    if (!tfReplay)
        return false;
    for (size_t i = 0; i < tfReplay->texts.size(); ++i) {
        TFTextRec &r = tfReplay->texts[i];
        if (r.mapCode != mapCode || strcmp(r.path, filePath))
            continue;
        menu->textDataPos = r.textDataPos;
        menu->rowCount    = r.rowCount;
        memcpy(menu->textData, r.textData.data(), r.textData.size() * sizeof(ushort));
        memcpy(menu->entryStart, r.entryStart.data(), r.entryStart.size() * sizeof(int));
        memcpy(menu->entrySize, r.entrySize.data(), r.entrySize.size() * sizeof(int));
        return true;
    }
    return false;
}

void TF_TextRecord(TextMenu *menu, const char *filePath, byte mapCode)
{
    if (!tfCap || strlen(filePath) >= 0x100)
        return;
    for (size_t i = 0; i < tfCap->texts.size(); ++i)
        if (tfCap->texts[i].mapCode == mapCode && !strcmp(tfCap->texts[i].path, filePath))
            return;
    tfCap->texts.push_back(TFTextRec());
    TFTextRec &r = tfCap->texts.back();
    strcpy(r.path, filePath);
    r.mapCode     = mapCode;
    r.textDataPos = menu->textDataPos;
    r.rowCount    = menu->rowCount;
    int rows      = menu->rowCount + 1 > TEXTENTRY_COUNT ? TEXTENTRY_COUNT : menu->rowCount + 1;
    r.textData.assign(menu->textData, menu->textData + menu->textDataPos);
    r.entryStart.assign(menu->entryStart, menu->entryStart + rows);
    r.entrySize.assign(menu->entrySize, menu->entrySize + rows);
}

// ---- act start: build the snapshots of every period ----
struct TFGuard {
    std::vector<int> globals;
    std::vector<int> saveram;
    Buf players, pal16, pal32, tracks, line, cam;
};

#define TF_CAM_VARS(X)                                                                                                                              \
    X(cameraTarget) X(cameraStyle) X(cameraEnabled) X(cameraAdjustY) X(xScrollOffset) X(yScrollOffset) X(yScrollA) X(yScrollB) X(xScrollA)        \
        X(xScrollB) X(yScrollMove) X(cameraShakeX) X(cameraShakeY) X(cameraLag) X(cameraLagStyle) X(frameCounter) X(stageMilliseconds)            \
            X(stageSeconds) X(stageMinutes) X(fadeMode) X(paletteMode) X(activePlayer) X(activePlayerCount) X(stageMode)

static void GuardSave(TFGuard &g)
{
    g.globals.assign(globalVariables, globalVariables + GLOBALVAR_COUNT);
    g.saveram.assign(saveRAM, saveRAM + SAVEDATA_SIZE);
    BufSet(g.players, playerList, sizeof(playerList));
    BufSet(g.pal16, fullPalette, sizeof(fullPalette));
    BufSet(g.pal32, fullPalette32, sizeof(fullPalette32));
    BufSet(g.tracks, musicTracks, sizeof(musicTracks));
    BufSet(g.line, gfxLineBuffer, sizeof(gfxLineBuffer));
    int n = 0;
    int v[64];
#define X(a) v[n++] = a;
    TF_CAM_VARS(X)
#undef X
    BufSet(g.cam, v, n * sizeof(int));
}

static void GuardRestore(TFGuard &g)
{
    memcpy(globalVariables, g.globals.data(), GLOBALVAR_COUNT * sizeof(int));
    memcpy(saveRAM, g.saveram.data(), SAVEDATA_SIZE * sizeof(int));
    memcpy(playerList, g.players.data(), g.players.size());
    memcpy(fullPalette, g.pal16.data(), g.pal16.size());
    memcpy(fullPalette32, g.pal32.data(), g.pal32.size());
    memcpy(musicTracks, g.tracks.data(), g.tracks.size());
    memcpy(gfxLineBuffer, g.line.data(), g.line.size());
    SetActivePalette(0, 0, 0); // re-point activePalette at the restored line buffer
    const int *v = (const int *)g.cam.data();
    int n        = 0;
#define X(a) a = v[n++];
    TF_CAM_VARS(X)
#undef X
}

void TF_PrepareAct()
{
    if (!tfSnapEnabled || !tfDebugSwap) // snapshots only exist for the time-swap feature; vanilla loads are untouched
        return;
    int grp[TF_MAXSNAPS];
    char key[0x100];
    int n = GroupOf(activeStageList, stageListPosition, grp, key);
    if (!n) {
        if (tfGroupActive)
            FreeSnaps();
        return;
    }
    if (tfGroupActive && !strcmp(key, tfGroupKey))
        return; // this act's snapshots exist (or are captured lazily by the load that follows)

    FreeSnaps();
    tfGroupActive = true;
    tfGroupList   = activeStageList;
    tfGroupCount  = n;
    for (int i = 0; i < n; ++i)
        tfGroupPos[i] = grp[i];
    strcpy(tfGroupKey, key);

    double t0 = NowMs();
    TFGuard guard;
    GuardSave(guard);
    int realPos = stageListPosition;
    for (int i = 0; i < n; ++i) {
        if (grp[i] == realPos)
            continue; // captured by the real load that follows
        stageListPosition = grp[i];
        ResetCurrentStageFolder(); // force the full load path
        double lt = NowMs();
        LoadStageFiles();
        TF_SnapAbortCapture();
        printf("TF: act-start built %s (%.1f ms)\n", stageList[activeStageList][grp[i]].folder, NowMs() - lt);
        if (Engine.gameMode != ENGINE_MAINGAME)
            break;
    }
    GuardRestore(guard);
    stageListPosition = realPos;
    ResetCurrentStageFolder();
    printf("TF: act-start snapshots for %s: %.1f ms for %d other periods\n", key, NowMs() - t0, n - 1);
}

void TF_PostActLoad()
{
    if (!tfGroupActive)
        return;
    size_t total = 0;
    int cnt      = 0;
    for (int i = 0; i < tfGroupCount; ++i) {
        if (tfSnaps[i].loaded && tfSnaps[i].resources) {
            total += tfSnaps[i].Bytes();
            ++cnt;
        }
    }
    size_t sfxBytes = 0;
    for (int i = 0; i < tfGroupCount; ++i)
        for (size_t k = 0; k < tfSnaps[i].sfx.size(); ++k)
            if (tfSnaps[i].sfx[k].loaded)
                sfxBytes += tfSnaps[i].sfx[k].length * sizeof(Sint16);
    if (cnt == tfGroupCount && tfDebugSwap) {
        static char lastKey[0x100];
        if (strcmp(lastKey, tfGroupKey)) {
            strcpy(lastKey, tfGroupKey);
            printf("TF: snapshots ready: %d periods, %.2f MB + %.2f MB stage SFX + %.2f MB music files (%d)\n", cnt, total / 1048576.0,
                   sfxBytes / 1048576.0, tfMusicBytes / 1048576.0, (int)tfMusic.size());
            for (int i = 0; i < tfGroupCount; ++i)
                printf("TF:   %s: %.2f MB (code %.0f KB, gfx %.0f KB, tileset+chunks+collision %.0f KB)\n",
                       stageList[tfGroupList][tfGroupPos[i]].folder, tfSnaps[i].Bytes() / 1048576.0, tfSnaps[i].code.size() / 1024.0,
                       tfSnaps[i].gfx.size() / 1024.0, (tfSnaps[i].tileset.size() + tfSnaps[i].chunks.size() + tfSnaps[i].collision.size()) / 1024.0);
            fflush(stdout);
        }
    }
}


// ---- state hashes (RSDK_SWAP_HASH=1): compare a restore swap against a reload swap field by field ----
static unsigned long long Fnv(const void *d, size_t n, unsigned long long h = 1469598103934665603ULL)
{
    const byte *p = (const byte *)d;
    for (size_t i = 0; i < n; ++i)
        h = (h ^ p[i]) * 1099511628211ULL;
    return h;
}

void TF_StateHash(const char *label)
{
    static int enabled = -1;
    if (enabled < 0) {
        const char *e = getenv("RSDK_SWAP_HASH");
        enabled       = e ? atoi(e) : 0;
    }
    if (!enabled || !tfSwapLoading)
        return;
#define H(name, ptr, size) printf("TF: hash %s %s=%016llx\n", label, name, Fnv(ptr, size))
    H("scriptCode", scriptCode, scriptCodePos * sizeof(int));
    H("scriptCodeTailZero", (byte *)scriptCode + scriptCodePos * sizeof(int), (SCRIPTDATA_COUNT - scriptCodePos) * sizeof(int));
    H("jumpTable", jumpTable, jumpTablePos * sizeof(int));
    { // semantic hashes: names up to the terminator, pointers as indices (they differ between processes), no stale tails
        unsigned long long h = 1469598103934665603ULL;
        for (int i = 0; i < FUNCTION_COUNT; ++i) {
            if (i < scriptFunctionCount)
                h = Fnv(scriptFunctionList[i].name, strlen(scriptFunctionList[i].name) + 1, h);
            h = Fnv(&scriptFunctionList[i].ptr, sizeof(ScriptPtr), h);
        }
        printf("TF: hash %s scriptFuncs=%016llx\n", label, h);
        h = 1469598103934665603ULL;
        for (int i = 0; i < OBJECT_COUNT; ++i)
            h = Fnv(typeNames[i], strlen(typeNames[i]) + 1, h);
        printf("TF: hash %s typeNames=%016llx\n", label, h);
        h = 1469598103934665603ULL;
        for (int i = 0; i < OBJECT_COUNT; ++i) {
            ObjectScript o = objectScriptList[i];
            long idx       = o.animFile ? (long)(o.animFile - animationFileList) : -1;
            o.animFile     = NULL;
            if (label[1] == 'r')
                o.frameCount = 0; // stale until startup recomputes it
            h              = Fnv(&o, sizeof(o), h);
            h              = Fnv(&idx, sizeof(idx), h);
        }
        printf("TF: hash %s objScripts=%016llx\n", label, h);
        h = 1469598103934665603ULL;
        for (int i = 0; i < PLAYER_COUNT; ++i) {
            Player pl = playerList[i];
            long a    = pl.animationFile ? (long)(pl.animationFile - animationFileList) : -1;
            long b    = pl.boundEntity ? (long)(pl.boundEntity - objectEntityList) : -1;
            pl.animationFile = NULL;
            pl.boundEntity   = NULL;
            h                = Fnv(&pl, sizeof(pl), h);
            h                = Fnv(&a, sizeof(a), Fnv(&b, sizeof(b), h));
        }
        printf("TF: hash %s players=%016llx\n", label, h);
        LineScroll *ls[2] = { &hParallax, &vParallax };
        for (int k = 0; k < 2; ++k) {
            h = Fnv(&ls[k]->entryCount, 1);
            for (int i = 0; i < ls[k]->entryCount; ++i) {
                h = Fnv(&ls[k]->parallaxFactor[i], 4, h);
                h = Fnv(&ls[k]->scrollSpeed[i], 4, h);
                h = Fnv(&ls[k]->scrollPos[i], 4, h);
                // linePos is per-frame scratch rewritten by DrawStageGFX before use, so it is not compared
                h = Fnv(&ls[k]->deform[i], 4, h);
            }
            printf("TF: hash %s %spar=%016llx\n", label, k ? "v" : "h", h);
        }
    }
    H("tileset", tilesetGFXData, sizeof(tilesetGFXData));
    H("chunks", &tiles128x128, sizeof(tiles128x128));
    H("collision", collisionMasks, sizeof(collisionMasks));
    for (int i = 0; i < LAYER_COUNT; ++i) {
        char n[32];
        sprintf(n, "layer%dtiles", i);
        H(n, stageLayouts[i].tiles, sizeof(stageLayouts[i].tiles));
        sprintf(n, "layer%dscroll", i);
        H(n, stageLayouts[i].lineScroll, sizeof(stageLayouts[i].lineScroll));
        sprintf(n, "layer%dhdr", i);
        H(n, &stageLayouts[i].parallaxFactor, sizeof(TileLayer) - offsetof(TileLayer, parallaxFactor));
    }
    H("palette", fullPalette, sizeof(fullPalette));
    H("palette32", fullPalette32, sizeof(fullPalette32));
    H("entities", objectEntityList, sizeof(objectEntityList));
    H("floor3d", tile3DFloorBuffer, sizeof(tile3DFloorBuffer));
    H("globals", globalVariables, sizeof(globalVariables));
    if (label[1] == 'o') // sprite sheets and animations are filled by the startup scripts: compared after them only
    H("surfaces", gfxSurface, sizeof(gfxSurface));
    if (label[1] == 'o') // sprite sheets and animations are filled by the startup scripts: compared after them only
    H("graphicData", graphicData, gfxDataPosition);
    if (label[1] == 'o') // sprite sheets and animations are filled by the startup scripts: compared after them only
    H("animFiles", animationFileList, sizeof(animationFileList));
    if (label[1] == 'o') // sprite sheets and animations are filled by the startup scripts: compared after them only
    H("animations", animationList, sizeof(animationList));
    if (label[1] == 'o') // sprite sheets and animations are filled by the startup scripts: compared after them only
    H("animFrames", animFrames, sizeof(animFrames));
    if (label[1] == 'o') // sprite sheets and animations are filled by the startup scripts: compared after them only
    H("scriptFrames", scriptFrames, sizeof(scriptFrames));
    if (label[1] == 'o') // sprite sheets and animations are filled by the startup scripts: compared after them only
    H("hitboxes", hitboxList, sizeof(hitboxList));
    H("musicTracks", musicTracks, sizeof(musicTracks));
    H("stageSfxNames", stageSfxNames, stageSFXCount * sizeof(stageSfxNames[0]));
    H("saveRAM", saveRAM, sizeof(saveRAM));
    unsigned long long sf = 1469598103934665603ULL;
    for (int i = 0; i < stageSFXCount; ++i) {
        SFXInfo &x = sfxList[globalSFXCount + i];
        sf         = Fnv(x.name, sizeof(x.name), sf);
        sf         = Fnv(&x.length, sizeof(x.length), sf);
        sf         = Fnv(&x.loaded, 1, sf);
        if (x.buffer)
            sf = Fnv(x.buffer, x.length * sizeof(Sint16), sf);
    }
    printf("TF: hash %s sfx=%016llx\n", label, sf);
    int sc[] = { stageSFXCount, scriptFunctionCount, scriptCodePos, scriptCodeOffset, jumpTablePos, jumpTableOffset, aliasCount, lineID, xBoundary1, newXBoundary1, yBoundary1, newYBoundary1,
                 xBoundary2, yBoundary2, waterLevel, newXBoundary2, newYBoundary2, actID, tLayerMidPoint, titleCardWord2, activeTileLayers[0],
                 activeTileLayers[1], activeTileLayers[2], activeTileLayers[3], (int)loadGlobalScripts, globalObjCount, activePlayer, activePlayerCount,
                 fadeMode, paletteMode, cameraTarget, cameraStyle, cameraEnabled, stageMode, (int)(activePalette - fullPalette[0]) };
    printf("TF: hash %s scalars=%016llx\n", label, Fnv(sc, sizeof(sc)));
    if (label[0] == 'p' && label[1] == 'o') { // resource counters only mean something once the startup scripts have run
        int rc[] = { gfxDataPosition, animationFileCount, animationCount, animFrameCount, hitboxCount, scriptFrameCount };
        printf("TF: hash %s resourceCounters=%016llx\n", label, Fnv(rc, sizeof(rc)));
    }
    printf("TF: hash %s titleCard=%016llx\n", label, Fnv(titleCardText, strlen(titleCardText) + 1));
#undef H
    fflush(stdout);
}

#endif
