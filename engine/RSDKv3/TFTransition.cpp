#include "RetroEngine.hpp"

#if !RETRO_USE_ORIGINAL_CODE

#include <math.h>
#include <time.h>
#include <algorithm>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

// ---------------------------------------------------------------------------------------------------------------------
// TimeFlash visual transitions between time periods (issue #14)
//
// The gameplay swap is unchanged: physics and collision use the new period from the swap frame on. This file only changes
// what is drawn during the next tfTransFrames frames. A per-pixel mask says where the OLD period is still visible.
//
// Live mode (default): at the swap, before the new period is loaded, the old period's drawing data (tile layouts, parallax,
// 128x128 chunk visuals, tileset pixels, palettes) is copied into a "ghost" set. Every transition frame, DrawStageGFX
// calls TF_TransPreLayer(slot) before each tile-layer slot: the frame so far is copied into the ghost buffer and the old
// period's layer of that slot is drawn into it (the SW layer functions read their data through tfDraw). After the new
// period's layer is drawn, TF_TransPostLayer(slot) takes the ghost pixels where the mask says "old". Objects are drawn
// between the slots as usual, so the new period's sprites stay on top of both periods and the HUD is untouched.
//
// Frozen mode: the last pre-HUD frame of the old period is kept, moved with the camera, and composited before the HUD.
//
// Masks are anchored in world space (they move with the terrain while the camera scrolls). "Near Sonic" means the distance
// to the segment from Sonic's position at the swap to his current position, so the new period spreads from where he warped
// and follows him while he runs.
// ---------------------------------------------------------------------------------------------------------------------

int tfTransStyle   = TF_TRANS_TILES; // #43: tiles is the default again
char tfStartStageCfg[0x100] = "Title";
int tfTransFrames  = 40;
bool tfTransLive   = true;
char tfTransStyleCfg[0x100] = "tiles"; // #59
char tfTransRipDirCfg[0x100] = "motion";
enum { RIP_MOTION, RIP_REVERSE, RIP_LTR, RIP_RTL };
static int tfRipMode = RIP_MOTION;
int tfTransFramesCfg       = 40;
int tfTransSpeed           = TF_TSPEED_SLOW; // #31: slow is the default
char tfTransSpeedCfg[0x20] = "slow";
static const char *tfTransSpeedNames[TF_TSPEED_COUNT] = { "normal", "slow", "slower" };
// duration multiplier per speed: 40 -> 80 -> 120 frames at the default TransitionFrames (0.67 s, 1.33 s, 2 s)
static const int tfTransSpeedMul[TF_TSPEED_COUNT] = { 2, 4, 6 }; // halves

const char *TF_TransSpeedName(int speed) { return speed >= 0 && speed < TF_TSPEED_COUNT ? tfTransSpeedNames[speed] : "?"; }

static int TF_TransSpeedFromName(const char *n)
{
    for (int i = 0; i < TF_TSPEED_COUNT; ++i)
        if (n && !strcasecmp(n, tfTransSpeedNames[i]))
            return i;
    if (n && n[0] >= '0' && n[0] <= '2' && !n[1])
        return n[0] - '0';
    return -1;
}

int TF_TransFramesNow()
{
    int f = tfTransFrames * tfTransSpeedMul[tfTransSpeed] / 2;
    return f < 2 ? 2 : f > 1800 ? 1800 : f;
}
bool tfTransLiveCfg        = true;
bool tfTransWanted = false;

static TFDrawSet tfLiveSet = { stageLayouts,   activeTileLayers, &tLayerMidPoint, &hParallax, &vParallax, &tiles128x128,
                               tilesetGFXData, fullPalette,      fullPalette32,   &lastXSize, &lastYSize };
TFDrawSet *tfDraw          = &tfLiveSet;

// engine id order (TFTransStyle)
static const char *tfStyleNames[TF_TRANS_COUNT] = { "instant", "tiles", "sweep",  "wind",     "rip",
                                                    "radial",  "dither", "blinds", "anchored", "warpstrip" };
// cycle order (F6 / 9), also the order of the pool lists; after the singles comes "random" (the pool), when it has 2+ styles
static const int tfStyleCycle[TF_TRANS_COUNT] = { TF_TRANS_INSTANT, TF_TRANS_TILES,     TF_TRANS_ANCHORED, TF_TRANS_SWEEP,  TF_TRANS_WIND,
                                                  TF_TRANS_RIP,     TF_TRANS_WARPSTRIP, TF_TRANS_RADIAL,   TF_TRANS_DITHER, TF_TRANS_BLINDS };

// #44 random pool. tfTransStyle stays the single choice; with tfTransRandom every transition picks from tfTransPool with its own
// RNG (never rand(): gameplay and the harness traces must not change), seeded from RSDK_SEED under the test harness.
bool tfTransRandom      = false;
unsigned tfTransPool    = TF_TRANS_ALL_ANIMATED; // the pool the cycle offers when the start value was a single style
static unsigned long long tfPickRng = 0;
static int tfLastPick   = -1;

static int PopCount(unsigned m)
{
    int n = 0;
    for (; m; m &= m - 1) ++n;
    return n;
}

const char *TF_TransStyleName(int style) { return style >= 0 && style < TF_TRANS_COUNT ? tfStyleNames[style] : "?"; }

int TF_TransStyleFromName(const char *name)
{
    for (int i = 0; i < TF_TRANS_COUNT; ++i)
        if (!strcasecmp(name, tfStyleNames[i]))
            return i;
    if (!strcasecmp(name, "map") || !strcasecmp(name, "maptiles"))
        return TF_TRANS_ANCHORED;
    if (!strcasecmp(name, "warp"))
        return TF_TRANS_WARPSTRIP;
    if (name[0] >= '0' && name[0] <= '9')
        return atoi(name) % TF_TRANS_COUNT;
    return -1;
}

unsigned TF_TransParseChoice(const char *s)
{
    // one name, or names separated by commas / spaces / '+' / '|'; "random" (or "all") = every style except instant
    unsigned m = 0;
    char tok[0x40];
    while (s && *s) {
        while (*s == ',' || *s == ' ' || *s == '+' || *s == '|' || *s == '\t') ++s;
        int n = 0;
        while (*s && *s != ',' && *s != ' ' && *s != '+' && *s != '|' && *s != '\t') {
            if (n < (int)sizeof(tok) - 1)
                tok[n++] = *s;
            ++s;
        }
        tok[n] = 0;
        if (!n)
            continue;
        if (!strcasecmp(tok, "random") || !strcasecmp(tok, "all")) {
            m |= TF_TRANS_ALL_ANIMATED;
            continue;
        }
        int st = TF_TransStyleFromName(tok);
        if (st < 0)
            return 0; // a typo invalidates the whole value (the previous choice stays)
        m |= 1u << st;
    }
    return m;
}

static void TF_TransApplyChoice(unsigned m)
{
    m &= (1u << TF_TRANS_COUNT) - 1;
    if (!m)
        return;
    if (PopCount(m) >= 2) {
        tfTransPool   = m;
        tfTransRandom = true;
    }
    else {
        for (int i = 0; i < TF_TRANS_COUNT; ++i)
            if (m == 1u << i)
                tfTransStyle = i;
        tfTransRandom = false;
    }
}

const char *TF_TransChoiceName()
{
    static char buf[0x100];
    if (!tfTransRandom)
        return TF_TransStyleName(tfTransStyle);
    if (tfTransPool == TF_TRANS_ALL_ANIMATED)
        return "random";
    buf[0] = 0;
    for (int i = 0; i < TF_TRANS_COUNT; ++i) {
        int st = tfStyleCycle[i];
        if (tfTransPool & (1u << st)) {
            if (buf[0])
                StrAdd(buf, ",");
            StrAdd(buf, tfStyleNames[st]);
        }
    }
    return buf;
}

static unsigned PickNext()
{
    // xorshift64*
    tfPickRng ^= tfPickRng >> 12;
    tfPickRng ^= tfPickRng << 25;
    tfPickRng ^= tfPickRng >> 27;
    return (unsigned)((tfPickRng * 0x2545F4914F6CDD1DULL) >> 33);
}

// one style from the pool, never the previous pick when there is a choice
static int TF_TransPickRandom()
{
    unsigned m = tfTransPool;
    if (tfLastPick >= 0 && PopCount(m & ~(1u << tfLastPick)) >= 1)
        m &= ~(1u << tfLastPick);
    int n = PopCount(m), k = (int)(PickNext() % (unsigned)n);
    for (int i = 0; i < TF_TRANS_COUNT; ++i) {
        int st = tfStyleCycle[i];
        if (m & (1u << st)) {
            if (!k--) {
                tfLastPick = st;
                return st;
            }
        }
    }
    return TF_TRANS_TILES;
}

void TF_TransInitSettings()
{
    TF_TransApplyChoice(TF_TransParseChoice(tfTransStyleCfg));
    tfTransFrames = tfTransFramesCfg;
    tfTransLive   = tfTransLiveCfg;
    const char *e = getenv("RSDK_TRANS_STYLE");
    if (e && *e)
        TF_TransApplyChoice(TF_TransParseChoice(e));
    {
        // the pick RNG: fixed under the harness (RSDK_SEED, or RSDK_TRANS_SEED to vary only the picks), else the clock
        const char *sd = getenv("RSDK_TRANS_SEED");
        if (!sd || !*sd)
            sd = getenv("RSDK_SEED");
        unsigned long long seed = sd && *sd ? (unsigned long long)strtoull(sd, NULL, 10) * 0x9E3779B97F4A7C15ULL + 0x7F4A7C15ULL
                                            : (unsigned long long)SDL_GetPerformanceCounter() ^ ((unsigned long long)time(NULL) << 20);
        tfPickRng  = seed ? seed : 0x9E3779B97F4A7C15ULL;
        tfLastPick = -1;
        for (int i = 0; i < 4; ++i) PickNext();
    }
    e = getenv("RSDK_TRANS_FRAMES");
    if (e && atoi(e) > 1)
        tfTransFrames = atoi(e);
    e = getenv("RSDK_TRANS_LIVE");
    if (e)
        tfTransLive = atoi(e) != 0;
    {
        int sp = TF_TransSpeedFromName(tfTransSpeedCfg);
        e      = getenv("RSDK_TRANS_SPEED");
        if (e && TF_TransSpeedFromName(e) >= 0)
            sp = TF_TransSpeedFromName(e);
        tfTransSpeed = sp >= 0 ? sp : TF_TSPEED_SLOW;
    }
    {
        const char *rd = getenv("RSDK_TRANS_RIPDIR");
        if (!rd || !*rd)
            rd = tfTransRipDirCfg;
        tfRipMode = !strcasecmp(rd, "reverse") ? RIP_REVERSE : !strcasecmp(rd, "ltr") ? RIP_LTR : !strcasecmp(rd, "rtl") ? RIP_RTL : RIP_MOTION;
    }
    if (tfTransFrames < 2)
        tfTransFrames = 2;
    if (tfTransFrames > 600)
        tfTransFrames = 600;
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.tfStyle) Module.tfStyle(UTF8ToString($0)); }, TF_TransChoiceName());
#endif
    if (tfSwapOn)
        printf("TF: transition style=%s frames=%d speed=%s %s (F1-F4 = time travel with this transition, F6 = next one, F7 = live/frozen)\n",
               TF_TransChoiceName(), TF_TransFramesNow(), TF_TransSpeedName(tfTransSpeed), tfTransLive ? "live" : "frozen");
}

static void TF_TransNotify()
{
    char buf[0x140];
    if (tfTransRandom)
        snprintf(buf, sizeof(buf), "TimeFlash transition: random (%s) (%s)", TF_TransChoiceName(), tfTransLive ? "live" : "frozen");
    else
        snprintf(buf, sizeof(buf), "TimeFlash transition: %s (%s)", TF_TransStyleName(tfTransStyle), tfTransLive ? "live" : "frozen");
    printf("TF: %s\n", buf);
#if RETRO_USING_SDL2
    if (Engine.window)
        SDL_SetWindowTitle(Engine.window, buf);
#endif
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.tfToast) Module.tfToast(UTF8ToString($0)); if (Module.tfStyle) Module.tfStyle(UTF8ToString($1)); }, buf,
           TF_TransChoiceName());
#endif
}

void TF_TransCycleStyle(int dir)
{
    // the singles in cycle order, then "random" (the pool) when it has 2+ styles
    int n = TF_TRANS_COUNT + (PopCount(tfTransPool) >= 2 ? 1 : 0), pos = 0;
    if (tfTransRandom)
        pos = TF_TRANS_COUNT;
    else
        for (int i = 0; i < TF_TRANS_COUNT; ++i)
            if (tfStyleCycle[i] == tfTransStyle)
                pos = i;
    pos = (pos + (dir < 0 ? n - 1 : 1)) % n;
    if (pos == TF_TRANS_COUNT)
        tfTransRandom = true;
    else {
        tfTransRandom = false;
        tfTransStyle  = tfStyleCycle[pos];
    }
    TF_TransNotify();
}

void TF_TransSetSpeed(int speed, bool notify)
{
    if (speed < 0 || speed >= TF_TSPEED_COUNT)
        return;
    tfTransSpeed = speed;
    StrCopy(tfTransSpeedCfg, tfTransSpeedNames[speed]);
    printf("TF: transition speed %s (%d frames)\n", tfTransSpeedNames[speed], TF_TransFramesNow());
    if (notify) {
        char buf[0x40];
        snprintf(buf, sizeof(buf), "TRANSITION SPEED: %s", speed == 0 ? "NORMAL" : speed == 1 ? "SLOW" : "SLOWER");
        TF_Notice(buf);
    }
}

void TF_TransSetStyle(int style)
{
    if (style < 0 || style >= TF_TRANS_COUNT)
        return;
    tfTransStyle  = style;
    tfTransRandom = false;
    TF_TransNotify();
}

void TF_TransSetPool(unsigned mask)
{
    mask &= (1u << TF_TRANS_COUNT) - 1;
    if (!mask)
        return;
    bool was = tfTransRandom;
    int ws = tfTransStyle;
    unsigned wp = tfTransPool;
    TF_TransApplyChoice(mask);
    if (was != tfTransRandom || (tfTransRandom ? wp != tfTransPool : ws != tfTransStyle))
        TF_TransNotify();
}

// web: the page sets Module.tfReq (1 = next transition, -1 = previous, 100 + mode = play mode, 200-202 transition speed, 210/211 soundtrack
// JP/US, 220/221 spindash S2/CD, 230/231 camera classic/mania, 240-242 zoom #52, 250-252 jump sound #60, 260-262 jump volume 100 / 50 / 20 % #69, 301-400 jump volume 300 + any percent #77, 500-503 rules 500 + bits #73, 10000 + list * 1000 + pos = restart at that stage,
// 20000 + style bits = transition choice / pool #44, 30000 + width = screen width #34);
// polled once per frame
void TF_TransWebPoll()
{
#ifdef __EMSCRIPTEN__
    int r = EM_ASM_INT({ var v = Module.tfReq | 0; Module.tfReq = 0; return v; });
    if (r >= 30000 && r <= 30000 + TF_SCREEN_XSIZE_MAX)
        TF_ResizeScreen(r - 30000); // #34 aspect ratio: 30000 + screen width (320-640)
    else if (r >= 500 && r <= 503)
        TF_RulesFromBits(r - 500, true); // #73 rules: 500 + (1 no boss, 2 no flight assist)
    else if (r >= 301 && r <= 400)
        TF_SetJumpVolume(r - 300); // #77 jump volume, any percent 1-100
    else if (r >= 260 && r < 260 + TF_JUMPVOL_COUNT)
        TF_SetJumpVolume(tfJumpVolumes[r - 260]); // #69 jump volume
    else if (r >= 250 && r < 250 + TF_JUMP_COUNT)
        TF_SetJumpSound(r - 250); // #60 jump sound: 250 Sonic CD, 251 Sonic 3 style, 252 hybrid
    else if (r >= 240 && r < 240 + TF_ZOOM_COUNT)
        TF_SetZoom(r - 240, true); // #52 zoom: 240 default, 241 zoom 1, 242 zoom 2
    else if (r >= 20000 && r < 20000 + (1 << TF_TRANS_COUNT))
        TF_TransSetPool((unsigned)(r - 20000)); // #44: the page's ticked styles (1 = that style, 2+ = random from them)
    else if (r >= 10000)
        TF_RestartAt((r - 10000) / 1000, r % 1000); // restart button: 10000 + list * 1000 + position
    else if (r >= 100 && r < 100 + TF_GM_COUNT)
        TF_SetGameMode(r - 100, true); // Mode dropdown while playing: 100 + mode (debug, classic, modern, free)
    else if (r >= 200 && r < 200 + TF_TSPEED_COUNT)
        TF_TransSetSpeed(r - 200, true); // #28 transition speed: 200 + normal / slow / slower
    else if (r == 210 || r == 211)
        TF_SetSoundtrack(r - 210); // #28 soundtrack: 210 JP, 211 US
    else if (r == 220 || r == 221)
        TF_SetSpindash(r - 220); // #28 spindash: 220 Sonic 2 style, 221 Sega CD style
    else if (r >= 230 && r < 230 + TF_CAM_COUNT)
        TF_SetCameraStyle(r - 230, true); // #42 camera: 230 classic, 231 mania
    else if (r)
        TF_TransCycleStyle(r);
#endif
}

void TF_TransToggleLive()
{
    tfTransLive ^= 1;
    TF_TransNotify();
}

// ---- state ----
#define TF_ANCH_HIST (1800) // anchored: longest transition (frames), the size of the front history
static struct {
    bool active;
    bool live;
    int style, frame, frames;
    int xs0;     // camera X at the swap (wind detach times are anchored to the world from here)
    int ys0;     // camera Y at the swap
    // anchored (#46): a flip front fixed in the world. Coordinates along Sonic's travel: g = adir * world x, so the new period is at
    // larger g (in front of him) and the old one at smaller g (behind him). The front g only ever decreases (the old side shrinks).
    int adir;     // +1 = he was moving / facing right at the swap, -1 = left
    int acap;     // safety cap: the transition never lasts longer than this (frames)
    int adis;     // the cap's dissolve starts here: every old tile left flips out by acap
    int akick;    // frames of the initial push into the screen
    bool adone;   // no old tile and no flash on screen: ends at the next frame
    float aband;  // width of the band of tiles in mid-flip (px)
    int width;   // warpstrip: strip width (px)
    bool gInit, anyFly;
    int ripDir;  // rip and wind styles: +1 = the tear travels left to right on screen, -1 = right to left
    bool anyShade;
    int x0, y0;  // Sonic's world position at the swap
    float rmax;  // distance (px) that counts as "far from Sonic"
    bool ghostDrawn[4];
    bool anyOld; // the mask has old pixels this frame
    bool anyFx;
    // cost (ms) of this transition
    double ms, msMax, msFrame;
    int costFrames;
} tr;

static int tfBufSize       = 0;
static ushort *tfGhostFB   = NULL; // ghost layers are drawn here
static ushort *tfMask      = NULL; // 0xFFFF = old period
static byte *tfFx          = NULL; // highlight intensity (0 = none)
static byte *tfShade       = NULL; // rip: shadow intensity (0 = none)
static ushort *tfFrozen    = NULL; // frozen mode: old frame
static ushort *tfCapture   = NULL; // frozen mode: pre-HUD copy of the last frame
static int tfCapX, tfCapY, tfFrozenX, tfFrozenY;
static bool tfCapValid = false;

// ghost (old period) drawing data
static TileLayer *gLayouts    = NULL;
static Tiles128x128 *gChunks  = NULL;
static byte *gTileset         = NULL;
static ushort (*gPal)[PALETTE_SIZE]         = NULL;
static PaletteEntry (*gPal32)[PALETTE_SIZE] = NULL;
static LineScroll gH, gV;
static byte gActive[4], gMid;
static byte gLine[SCREEN_YSIZE_MAX]; // old period's per-scanline palette bank (gfxLineBuffer)
static int gLastX, gLastY;
static TFDrawSet tfGhostSet;

static inline double NowMs() { return SDL_GetPerformanceCounter() * 1000.0 / SDL_GetPerformanceFrequency(); }

static bool TF_TransBuffers()
{
    int n = GFX_LINESIZE * SCREEN_YSIZE;
    if (n != tfBufSize) {
        delete[] tfGhostFB;
        delete[] tfMask;
        delete[] tfFx;
        delete[] tfShade;
        delete[] tfFrozen;
        delete[] tfCapture;
        tfGhostFB  = new ushort[n];
        tfMask     = new ushort[n];
        tfFx       = new byte[n];
        tfShade    = new byte[n];
        tfFrozen   = new ushort[n];
        tfCapture  = new ushort[n];
        tfBufSize  = n;
        tfCapValid = false;
    }
    if (!gLayouts) {
        gLayouts = new TileLayer[LAYER_COUNT];
        gChunks  = new Tiles128x128;
        gTileset = new byte[TILESET_SIZE];
        gPal     = new ushort[PALETTE_COUNT][PALETTE_SIZE];
        gPal32   = new PaletteEntry[PALETTE_COUNT][PALETTE_SIZE];
        tfGhostSet = { gLayouts, gActive, &gMid, &gH, &gV, gChunks, gTileset, gPal, gPal32, &gLastX, &gLastY };
    }
    return true;
}

bool TF_TransActive() { return tr.active; }

// ---- warpstrip (#45): the vanilla time-warp background, read from the player's own game data ----
// The vanilla cutscene (Scripts/Global/TimeWarp.txt, the Time Warp object) fills the screen with 32x32 cells from
// Global/Items3.gif: 14 animation frames (x 83 / 115, y 0..224), each cell starts on a random even frame, advances one
// frame every 2 game frames, has a random flip and the whole field scrolls down 4 px per frame. The sheet is decoded here
// at the first warpstrip transition into a private buffer (palette indices; drawn with the stage's live palette like the
// vanilla sprite). Nothing of it is stored outside the running game.
static byte *tfWarpPix = NULL;
static int tfWarpW = 0, tfWarpH = 0, tfWarpState = 0; // 0 = not tried yet, 1 = loaded, -1 = not found
static const char *tfWarpSheet = "Data/Sprites/Global/Items3.gif";

static bool TF_WarpTexLoad()
{
    if (tfWarpState)
        return tfWarpState > 0;
    tfWarpState = -1;
    if (const char *e = getenv("RSDK_TRANS_WARPSHEET")) // test aid: another sheet (a missing one tests the rip fallback)
        tfWarpSheet = e;
    FileInfo info;
    if (!LoadFile(tfWarpSheet, &info))
        return false;
    // the same header walk as LoadGIFFile (Sprite.cpp), into our own buffer
    byte b = 0, b2[2], clr[3];
    SetFilePosition(6);
    int w = 0, h = 0;
    FileRead(&b, 1); w = b;
    FileRead(&b, 1); w += b << 8;
    FileRead(&b, 1); h = b;
    FileRead(&b, 1); h += b << 8;
    FileRead(&b, 1);
    int palSize = 1 << ((b & 7) + 1);
    FileRead(&b, 1);
    FileRead(&b, 1);
    for (int c = 0; c < palSize; ++c) FileRead(clr, 3);
    int guard = 0;
    FileRead(&b, 1);
    while (b != ',' && ++guard < 0x10000) FileRead(&b, 1);
    for (int i = 0; i < 4; ++i) FileRead(b2, 2);
    FileRead(&b, 1);
    bool interlaced = (b & 0x40) >> 6;
    if (b >> 7 == 1)
        for (int c = 128; c < 256; ++c) FileRead(clr, 3);
    // the cells used: x 83..146, y 0..255
    if (guard >= 0x10000 || w < 147 || h < 256 || w > 1024 || h > 1024) {
        CloseFile();
        printf("TF: warpstrip: %s has an unexpected layout (%dx%d)\n", tfWarpSheet, w, h);
        return false;
    }
    tfWarpPix = new byte[w * h];
    memset(tfWarpPix, 0, w * h);
    ReadGifPictureData(w, h, interlaced, tfWarpPix, 0);
    CloseFile();
    tfWarpW = w;
    tfWarpH = h;
    int used = 0;
    for (int y = 0; y < 256; ++y)
        for (int x = 83; x < 147; ++x) used += tfWarpPix[y * w + x] != 0;
    if (used < 64 * 256 / 4) { // the cells are (almost) solid art; a blank area means another game's sheet
        printf("TF: warpstrip: %s has no time-warp cells (%d px)\n", tfWarpSheet, used);
        delete[] tfWarpPix;
        tfWarpPix = NULL;
        return false;
    }
    tfWarpState = 1;
    printf("TF: warpstrip: time-warp art loaded from the game data (%s %dx%d, cells %d%% opaque)\n", tfWarpSheet, w, h, used * 100 / (64 * 256));
    return true;
}

static bool TF_TransSupported() { return renderType == RENDER_SW && Engine.frameBuffer && !drawStageGFXHQ; }

void TF_TransCancel()
{
    if (tr.active)
        printf("TF: transition cancelled at frame %d\n", tr.frame);
    tr.active  = false;
    tfDraw     = &tfLiveSet;
    tfCapValid = false;
}

void TF_TransBegin()
{
    int style = tfTransStyle;
    if (tfTransRandom) {
        // #44: one style from the pool for this time travel (own RNG, the same picks for the same seed)
        style = TF_TransPickRandom();
        printf("TF: random transition: %s (pool %s)\n", TF_TransStyleName(style), TF_TransChoiceName());
    }
    if (style == TF_TRANS_INSTANT) { // the hard cut
        tr.active = false;
        return;
    }
    if (!TF_TransSupported()) {
        tr.active = false;
        return;
    }
    double t0 = NowMs();
    TF_TransBuffers();
    if (style == TF_TRANS_WARPSTRIP && !TF_WarpTexLoad()) {
        printf("TF: warpstrip: no time-warp art in the game data (%s), using rip\n", tfWarpSheet);
        style = TF_TRANS_RIP;
    }
    tr.live   = tfTransLive;
    tr.style  = style;
    tr.width  = 40 + 16 * tfTransSpeed; // warpstrip: 40 / 56 / 72 px at normal / slow / slower
    tr.frames = TF_TransFramesNow(); // TransitionFrames x the speed (#28); every style is driven by frame / frames
    tr.frame  = 0;
    tr.ms = tr.msMax = 0;
    tr.costFrames    = 0;
    {
        // rip / wind: direction the tear or gust travels on screen. motion (default) = AGAINST Sonic's travel (X velocity, or his
        // facing when almost still), so running left sweeps left to right and the new period comes from in front of him;
        // reverse = with his travel; ltr / rtl = fixed.
        int dir = 1;
        if (tfRipMode == RIP_LTR)
            dir = 1;
        else if (tfRipMode == RIP_RTL)
            dir = -1;
        else {
            const Player &pl = playerList[0];
            if (pl.XVelocity > 0x10000)
                dir = 1;
            else if (pl.XVelocity < -0x10000)
                dir = -1;
            else if (pl.boundEntity)
                dir = (pl.boundEntity->direction & FLIP_X) ? -1 : 1;
            if (tfRipMode != RIP_REVERSE)
                dir = -dir;
        }
        tr.ripDir = dir;
    }
    if (style == TF_TRANS_ANCHORED) {
        // #46: Sonic's direction of travel (his X velocity, or his facing when almost still); the new period comes in from that side
        const Player &pl = playerList[0];
        int d = 1;
        if (pl.XVelocity > 0x10000)
            d = 1;
        else if (pl.XVelocity < -0x10000)
            d = -1;
        else if (pl.boundEntity)
            d = (pl.boundEntity->direction & FLIP_X) ? -1 : 1;
        tr.adir  = d;
        int f    = tr.frames; // 40 / 80 / 120 at normal / slow / slower
        tr.acap  = 180 + f * 3 / 2; // 4 / 5 / 6 s
        if (tr.acap > TF_ANCH_HIST)
            tr.acap = TF_ANCH_HIST;
        tr.adis  = tr.acap - 30;
        tr.akick = f / 2 < 8 ? 8 : f / 2;
        tr.aband = 48.0f;
        tr.adone = false;
        tr.frames = tr.acap; // the length now depends on how far he runs: this is only the upper bound
    }
    tr.xs0           = xScrollOffset;
    tr.ys0           = yScrollOffset;
    tr.x0            = playerList[0].XPos >> 16;
    tr.y0            = playerList[0].YPos >> 16;
    {
        // farthest screen corner from Sonic
        float sx = (float)(tr.x0 - xScrollOffset), sy = (float)(tr.y0 - yScrollOffset), m = 0;
        float cx[2] = { 0.0f, (float)SCREEN_XSIZE }, cy[2] = { 0.0f, (float)SCREEN_YSIZE };
        for (int a = 0; a < 2; ++a)
            for (int b = 0; b < 2; ++b) {
                float d = sqrtf((cx[a] - sx) * (cx[a] - sx) + (cy[b] - sy) * (cy[b] - sy));
                if (d > m)
                    m = d;
            }
        if (m < 160)
            m = 160;
        if (m > 520)
            m = 520;
        tr.rmax = m;
    }

    if (tr.live) {
        // the live globals are still the old period: copy what the layer draw functions read
        memcpy(gActive, activeTileLayers, sizeof(gActive));
        gMid = tLayerMidPoint;
        for (int s = 0; s < 4; ++s)
            if (gActive[s] < LAYER_COUNT)
                memcpy(&gLayouts[gActive[s]], &stageLayouts[gActive[s]], sizeof(TileLayer));
        memcpy(gLine, gfxLineBuffer, sizeof(gLine));
        gH = hParallax;
        gV = vParallax;
        memcpy(gChunks->gfxDataPos, tiles128x128.gfxDataPos, sizeof(tiles128x128.gfxDataPos));
        memcpy(gChunks->direction, tiles128x128.direction, sizeof(tiles128x128.direction));
        memcpy(gChunks->visualPlane, tiles128x128.visualPlane, sizeof(tiles128x128.visualPlane));
        memcpy(gTileset, tilesetGFXData, TILESET_SIZE);
        memcpy(gPal, fullPalette, sizeof(fullPalette));
        memcpy(gPal32, fullPalette32, sizeof(fullPalette32));
        tr.active = true;
    }
    else {
        if (!tfCapValid) {
            printf("TF: transition skipped (no frozen frame captured yet)\n");
            tr.active = false;
            return;
        }
        std::swap(tfFrozen, tfCapture);
        tfFrozenX  = tfCapX;
        tfFrozenY  = tfCapY;
        tfCapValid = false;
        tr.active  = true;
    }
    printf("TF: transition start style=%s %s frames=%d begin=%.3f ms%s\n", TF_TransStyleName(tr.style), tr.live ? "live" : "frozen", tr.frames,
           NowMs() - t0, tr.style == TF_TRANS_RIP ? (tr.ripDir > 0 ? " rip=ltr" : " rip=rtl") : tr.style == TF_TRANS_WIND ? (tr.ripDir > 0 ? " wind=ltr" : " wind=rtl") : tr.style == TF_TRANS_SWEEP ? (tr.ripDir > 0 ? " sweep=ltr" : " sweep=rtl") : tr.style == TF_TRANS_WARPSTRIP ? (tr.ripDir > 0 ? " warpstrip=ltr" : " warpstrip=rtl") : tr.style == TF_TRANS_ANCHORED ? (tr.adir > 0 ? " anchored=right" : " anchored=left") : "");
    if (tr.active && tr.style == TF_TRANS_WARPSTRIP) {
        // #47: the start of the vanilla time-warp sound, as long as the strip takes (0.5-1 s), the last 60% fading out
        int ms = tr.frames * 1000 / 60;
        ms     = ms < 500 ? 500 : ms > 1000 ? 1000 : ms;
        TF_WarpSoundPlay(ms, ms * 3 / 5);
    }
}

// ---- wind: detached tiles in flight ----
struct FlyTile {
    float x0, y0;     // the tile's source position on screen (its old picture is read from there)
    float cx, cy;     // where its centre is drawn now
    float cs, sn, sc; // rotation and scale
    float dens;       // fraction of its pixels still alive (it thins out)
};
static FlyTile tfFly[2048]; // 640 at the default size; #52 zoomed screens have more tiles
static int tfFlyCount = 0;

// ---- masks ----
static short tfStripLead[SCREEN_YSIZE_MAX]; // warpstrip: leading edge per row, in sweep coordinates (u = x for ltr, S - 1 - x for rtl)
static inline unsigned Hash2(int x, int y, unsigned seed = 0)
{
    unsigned h = (unsigned)x * 0x8DA6B343u ^ (unsigned)y * 0xD8163841u ^ seed * 0xCB1AB31Fu;
    h ^= h >> 13;
    h *= 0x5BD1E995u;
    h ^= h >> 15;
    return h;
}
static inline float Hash01(int x, int y, unsigned seed = 0) { return (Hash2(x, y, seed) & 0xFFFFFF) / 16777216.0f; }

static const byte bayer8[8][8] = { { 0, 32, 8, 40, 2, 34, 10, 42 },  { 48, 16, 56, 24, 50, 18, 58, 26 }, { 12, 44, 4, 36, 14, 46, 6, 38 },
                                   { 60, 28, 52, 20, 62, 30, 54, 22 }, { 3, 35, 11, 43, 1, 33, 9, 41 },   { 51, 19, 59, 27, 49, 17, 57, 25 },
                                   { 15, 47, 7, 39, 13, 45, 5, 37 },  { 63, 31, 55, 23, 61, 29, 53, 21 } };

// distance from screen pixel row y to the swap->Sonic segment, for a run of pixels: per-pixel distance squared
struct Seg {
    float ax, ay, dx, dy, inv;
};
static inline float SegDist2(const Seg &s, float px, float py)
{
    float t = ((px - s.ax) * s.dx + (py - s.ay) * s.dy) * s.inv;
    t       = t < 0 ? 0 : (t > 1 ? 1 : t);
    float qx = px - (s.ax + t * s.dx), qy = py - (s.ay + t * s.dy);
    return qx * qx + qy * qy;
}

// 1D value noise (smooth, deterministic), 0..1
static inline float VNoise(float t, unsigned seed)
{
    int i   = (int)floorf(t);
    float f = t - i;
    f       = f * f * (3 - 2 * f);
    float a = Hash01(i, 0, seed), b = Hash01(i + 1, 0, seed);
    return a + (b - a) * f;
}

static inline float Smooth(float x) { return x <= 0 ? 0 : (x >= 1 ? 1 : x * x * (3 - 2 * x)); }

// anchored (#46): the two fronts per frame (non-increasing front g, and the rear edge negated so it is non-increasing too)
static float tfAnchG[TF_ANCH_HIST + 1], tfAnchNA[TF_ANCH_HIST + 1];
static float tfAnchG0, tfAnchA0;
// first index in h[0..n) (non-increasing) with h[i] <= v, or n
static inline int FirstLE(const float *h, int n, float v)
{
    int lo = 0, hi = n;
    while (lo < hi) {
        int m = (lo + hi) >> 1;
        if (h[m] <= v)
            hi = m;
        else
            lo = m + 1;
    }
    return lo;
}

// #46 anchored: tiles start flipping at the screen edge Sonic is moving towards and the flip front stays in the world, so he leaves it
// behind. g = adir * world x (the new period is at larger g). Old = between the rear edge A and the front G, where every tile has
// its own jittered threshold inside a band of aband px (plus a slow per-row wave), so the boundary is always a ragged band of tiles
// flipping one by one, never a line. Per frame:
//   G = G0 - kick - creep: G0 is the leading screen edge of the first transition frame; the kick pushes the band about 30% into the
//       screen over akick frames (so a standing Sonic sees it start), then it creeps on slowly, accelerating, and has crossed the
//       whole screen of the swap by adis. Running forward faster than that, the front simply scrolls off behind him.
//   A = the rear edge: just behind the screen of the swap. Terrain behind it was never shown as the old period, so when he turns
//       round, what scrolls in there is the new period; while that edge is on screen it creeps forward too.
//   From adis on, every old tile still left flips out in a hashed order (the safety cap: never longer than acap frames).
// A tile's flash runs from the frame its threshold was crossed (found by binary search in the front history), as in tiles.
// The transition ends as soon as there is no old tile and no flash left on screen.
static void TF_BuildAnchored(int &nOld, int &nFx)
{
    const int W = GFX_LINESIZE, H = SCREEN_YSIZE, S = SCREEN_XSIZE, xs = xScrollOffset, ys = yScrollOffset, t = tr.frame, dir = tr.adir;
    const float B = tr.aband, R = 20.0f, K = 0.30f * S;
    const int Lf = 10; // flash frames
    const int Tg = dir > 0 ? xs : -(xs + S); // the screen's trailing edge in g (the screen covers Tg .. Tg + S)
    if (t == 0) {
        tfAnchG0 = (float)(Tg + S);
        tfAnchA0 = (float)Tg - (B + R);
    }
    float k  = t >= tr.akick ? 1.0f : (float)t / tr.akick;
    float x  = t >= tr.adis ? 1.0f : (float)t / tr.adis;
    float G  = tfAnchG0 - K * (1 - (1 - k) * (1 - k)) - (S + B + R + 16 - K) * powf(x, 2.2f);
    float A  = t ? -tfAnchNA[t - 1] : tfAnchA0;
    if (t && (float)Tg < A + B + R)
        A += 1.5f; // the rear band is on screen (he turned round): it creeps forward
    if (t && G > tfAnchG[t - 1])
        G = tfAnchG[t - 1];
    tfAnchG[t]  = G;
    tfAnchNA[t] = -A;
    const int n = t + 1;
    int tx0 = xs >> 4, ty0 = ys >> 4, tx1 = (xs + W - 1) >> 4, ty1 = (ys + H - 1) >> 4;
    for (int ty = ty0; ty <= ty1; ++ty) {
        int y0 = (ty << 4) - ys, y1 = y0 + 16;
        if (y0 < 0) y0 = 0;
        if (y1 > H) y1 = H;
        float w1 = R * VNoise(ty * 0.35f, 61), w2 = R * VNoise(ty * 0.35f, 62); // slow wave down the rows
        for (int tx = tx0; tx <= tx1; ++tx) {
            int x0 = (tx << 4) - xs, x1 = x0 + 16;
            if (x0 < 0) x0 = 0;
            if (x1 > W) x1 = W;
            float gc   = (float)(dir * ((tx << 4) + 8));
            float thr1 = B * Hash01(tx, ty, 77) + w1, thr2 = B * Hash01(tx, ty, 78) + w2;
            // the frame each condition stopped holding (n = still holds)
            int f1 = FirstLE(tfAnchG, n, gc + thr1);       // front passed: G - gc <= thr1
            int f2 = FirstLE(tfAnchNA, n, -(gc - thr2));   // rear edge passed: gc - A <= thr2
            int f3 = tr.adis + (int)(Hash01(tx, ty, 91) * (tr.acap - tr.adis - Lf - 1)); // the cap's dissolve
            int ff = f1 < f2 ? f1 : f2;
            if (f3 < ff)
                ff = f3;
            ushort m = ff <= t ? 0 : 0xFFFF;
            byte fx  = 0;
            if (!m) {
                // flash after the flip; at frame 0 only the tiles that start the band (on the leading edge), not the terrain beyond it
                bool flipped = ff > 0 || (f1 == 0 && tfAnchG0 - gc >= 0 && gc - tfAnchA0 > thr2);
                int age      = t - ff;
                if (flipped && age < Lf) {
                    float a = (float)age / Lf;
                    fx      = (byte)(200 * (1 - a) * (1 - a));
                }
            }
            if (m) nOld++;
            if (fx) nFx++;
            for (int y = y0; y < y1; ++y) {
                ushort *mr = &tfMask[y * W];
                byte *fr   = &tfFx[y * W];
                for (int xx = x0; xx < x1; ++xx) {
                    mr[xx]  = m;
                    int bx = (xx + xs) & 15, by = (y + ys) & 15;
                    bool border = bx == 0 || by == 0 || bx == 15 || by == 15;
                    fr[xx] = !fx ? 0 : border ? (byte)(fx + 55 > 255 ? 255 : fx + 55) : (byte)(fx >> 1);
                }
            }
        }
    }
    if (t > 0 && !nOld && !nFx)
        tr.adone = true;
}

static void TF_BuildMask()
{
    const int W = GFX_LINESIZE, H = SCREEN_YSIZE, xs = xScrollOffset, ys = yScrollOffset;
    float p = (float)(tr.frame + 1) / tr.frames; // reaches 1 on the last frame
    Seg sg;
    // segment in screen space
    sg.ax = (float)(tr.x0 - xs);
    sg.ay = (float)(tr.y0 - ys);
    sg.dx = (float)((playerList[0].XPos >> 16) - tr.x0);
    sg.dy = (float)((playerList[0].YPos >> 16) - tr.y0);
    float l2 = sg.dx * sg.dx + sg.dy * sg.dy;
    sg.inv   = l2 > 0.5f ? 1.0f / l2 : 0.0f;
    const float invR = 1.0f / tr.rmax;
    int nOld = 0, nFx = 0, nShade = 0, nFly = 0;

    switch (tr.style) {
        default:
        case TF_TRANS_ANCHORED: TF_BuildAnchored(nOld, nFx); break;

        case TF_TRANS_SWEEP:
        case TF_TRANS_TILES: {
            // 16x16 world tiles flip in a hashed order, biased towards Sonic; a flipped tile flashes for a few frames.
            // sweep: the same flip, but ordered by a horizontal sweep in tr.ripDir (world-anchored from the camera at the swap,
            // so scrolling never flips a tile back) with per-tile jitter and a gentle wave down the rows
            float pe = p * 1.02f;
            int tx0 = xs >> 4, ty0 = ys >> 4, tx1 = (xs + W - 1) >> 4, ty1 = (ys + H - 1) >> 4;
            for (int ty = ty0; ty <= ty1; ++ty) {
                int y0 = (ty << 4) - ys, y1 = y0 + 16;
                if (y0 < 0) y0 = 0;
                if (y1 > H) y1 = H;
                for (int tx = tx0; tx <= tx1; ++tx) {
                    int x0 = (tx << 4) - xs, x1 = x0 + 16;
                    if (x0 < 0) x0 = 0;
                    if (x1 > W) x1 = W;
                    float thr;
                    if (tr.style == TF_TRANS_SWEEP) {
                        const int S = SCREEN_XSIZE;
                        float u = tr.ripDir > 0 ? (float)((tx << 4) + 8 - tr.xs0) : (float)(tr.xs0 + S - ((tx << 4) + 8));
                        float f = u / S;
                        f       = f < 0 ? 0 : (f > 1 ? 1 : f);
                        thr     = 0.68f * f + 0.20f * Hash01(tx, ty, 77) + 0.04f * sinf(ty * 0.55f);
                        if (thr < 0) thr = 0;
                    }
                    else {
                        float d = sqrtf(SegDist2(sg, (float)((tx << 4) + 8 - xs), (float)((ty << 4) + 8 - ys))) * invR;
                        if (d > 1) d = 1;
                        thr = 0.42f * Hash01(tx, ty, 77) + 0.58f * d;
                    }
                    ushort m  = pe > thr ? 0 : 0xFFFF;
                    byte fx   = 0;
                    if (!m) {
                        float a = (pe - thr) / 0.10f; // flash right after the flip
                        if (a < 1)
                            fx = (byte)(200 * (1 - a) * (1 - a));
                    }
                    if (m) nOld++;
                    if (fx) nFx++;
                    for (int y = y0; y < y1; ++y) {
                        ushort *mr = &tfMask[y * W];
                        byte *fr   = &tfFx[y * W];
                        for (int x = x0; x < x1; ++x) {
                            mr[x] = m;
                            // the flash is brighter on the tile border, so the grid of flipping tiles reads
                            int bx = (x + xs) & 15, by = (y + ys) & 15;
                            bool border = bx == 0 || by == 0 || bx == 15 || by == 15;
                            fr[x] = !fx ? 0 : border ? (byte)(fx + 55 > 255 ? 255 : fx + 55) : (byte)(fx >> 1);
                        }
                    }
                }
            }
            break;
        }

        case TF_TRANS_DITHER: {
            // ordered (Bayer 8x8) dissolve with a soft front spreading from Sonic; freshly switched pixels glow
            float pe = Smooth(p) * 1.02f;
            for (int y = 0; y < H; ++y) {
                ushort *mr = &tfMask[y * W];
                byte *fr   = &tfFx[y * W];
                int wy     = y + ys;
                float d    = 0;
                for (int x = 0; x < W; ++x) {
                    int wx  = x + xs;
                    // the distance field is smooth: evaluate it every 4th pixel
                    if (!(x & 3))
                        d = sqrtf(SegDist2(sg, (float)x, (float)y)) * invR;
                    float dd  = d > 1 ? 1 : d;
                    float b   = bayer8[(wy >> 1) & 7][(wx >> 1) & 7] / 64.0f; // 2x2 "pixels"
                    float thr = 0.50f * b + 0.50f * dd;
                    bool old  = pe <= thr;
                    mr[x]     = old ? 0xFFFF : 0;
                    float a   = (pe - thr) / 0.06f;
                    fr[x]     = (!old && a < 1) ? (byte)(150 * (1 - a)) : 0;
                    nOld += old;
                    nFx += fr[x] != 0;
                }
            }
            break;
        }

        case TF_TRANS_RADIAL: {
            // circle (capsule) around Sonic growing to the screen edges, with a bright, sparkling rim
            float pe   = p * (1.5f - 0.5f * p); // mild ease out
            float band = 14.0f;
            float R    = pe * (tr.rmax + band + 4);
            float Ri   = R - band > 0 ? R - band : 0;
            float R2 = R * R, Ri2 = Ri * Ri, Ro = R + 10, Ro2 = Ro * Ro;
            for (int y = 0; y < H; ++y) {
                ushort *mr = &tfMask[y * W];
                byte *fr   = &tfFx[y * W];
                int wy     = y + ys;
                for (int x = 0; x < W; ++x) {
                    float d2 = SegDist2(sg, (float)x, (float)y);
                    bool old = d2 >= R2;
                    mr[x]    = old ? 0xFFFF : 0;
                    byte fx  = 0;
                    if (d2 >= Ri2 && d2 < Ro2) {
                        float d = sqrtf(d2);
                        int wx  = x + xs;
                        if (!old) {
                            float a = 1 - (R - d) / band; // 0 inside .. 1 at the rim
                            fx      = (byte)(210 * a * a);
                        }
                        // sparkles: a few pixels twinkle each frame on both sides of the rim
                        unsigned h = Hash2(wx, wy, (unsigned)tr.frame >> 1);
                        float near = 1 - fabsf(d - R) / 10.0f;
                        if (near > 0 && (h & 1023) < (unsigned)(near * 70))
                            fx = 255;
                    }
                    fr[x] = fx;
                    nOld += old;
                    nFx += fx != 0;
                }
            }
            break;
        }

        case TF_TRANS_RIP: {
            // a torn-paper edge sweeps across the screen (screen space), eased in and out. New period behind the edge.
            // The edge is jagged (noise per row, a little of it re-rolled every 2 frames), has a white torn rim on the old
            // side, a bright glow on the new side, a dark curl shadow behind it on the old side and a few sparks.
            const int S = SCREEN_XSIZE, dir = tr.ripDir;
            const float margin = 34.0f;
            float pe    = Smooth(p);
            float front = -margin + pe * (S + 2 * margin);
            unsigned fs = (unsigned)tr.frame >> 1;
            memset(tfShade, 0, (size_t)W * H);
            for (int y = 0; y < H; ++y) {
                ushort *mr = &tfMask[y * W];
                byte *fr   = &tfFx[y * W];
                byte *sr   = &tfShade[y * W];
                float jag  = 13.0f * (VNoise(y * (1.0f / 14), 11) - 0.5f) + 7.0f * (VNoise(y * (1.0f / 5), 12) - 0.5f) +
                            3.0f * (Hash01(y, 13) - 0.5f) + 3.0f * (VNoise(y * (1.0f / 7), 14 + fs) - 0.5f) + 5.0f * sinf(y * 0.045f + 1.3f);
                float fy   = front + jag * (0.5f + 0.5f * (1 - fabsf(2 * pe - 1))); // calmer at both ends
                int fi     = (int)floorf(fy);
                for (int x = 0; x < W; ++x) {
                    int u = dir > 0 ? x : S - 1 - x; // distance along the sweep
                    int d = u - fi;                  // >= 0: still old
                    bool old = x < S && d >= 0;
                    mr[x]    = old ? 0xFFFF : 0;
                    byte fx = 0, sh = 0;
                    if (x < S && d > -16 && d < 14) {
                        if (d >= 0) {
                            if (d < 2)
                                fx = 255; // torn white rim
                            else if (d < 4)
                                fx = 90;
                            else if (d < 11)
                                sh = (byte)(170 - d * 14); // curl shadow
                        }
                        else if (d >= -5) {
                            float a = 1.0f + d / 6.0f; // glow just inside the new side
                            fx      = (byte)(190 * a * a);
                        }
                        // sparks / paper bits flying off the edge
                        unsigned h = Hash2(x, y, fs + 99);
                        if (d > -14 && d < 12 && (h & 511) < 6)
                            fx = 255;
                    }
                    fr[x] = fx;
                    sr[x] = sh;
                    nOld += old;
                    nFx += fx != 0;
                    nShade += sh != 0;
                }
            }
            break;
        }

        case TF_TRANS_WARPSTRIP: {
            // #45: a vertical strip of the time-warp background slides across the screen in tr.ripDir (screen space, eased in
            // and out, like rip). Ahead of its leading edge the old period, behind its trailing edge the new one. The strip
            // itself is drawn by TF_DrawWarpStrip before the HUD; here: the mask, a bright rim and glow on both edges, a soft
            // shadow just inside the strip, and a few sparks. Both edges bend with the same slow wave (a warp ripple).
            const int S = SCREEN_XSIZE, dir = tr.ripDir, Wd = tr.width;
            float pe    = Smooth(p);
            float lead0 = -14.0f + pe * (S + Wd + 28.0f);
            unsigned fs = (unsigned)tr.frame >> 1;
            memset(tfShade, 0, (size_t)W * H);
            for (int y = 0; y < H; ++y) {
                ushort *mr = &tfMask[y * W];
                byte *fr   = &tfFx[y * W];
                byte *sr   = &tfShade[y * W];
                float wav  = 4.0f * sinf(y * 0.045f + tr.frame * 0.21f) + 2.5f * sinf(y * 0.11f - tr.frame * 0.33f);
                int lead   = (int)floorf(lead0 + wav);
                tfStripLead[y] = (short)lead;
                for (int x = 0; x < W; ++x) {
                    int u    = dir > 0 ? x : S - 1 - x;
                    int d    = u - lead; // >= 0: old side; -Wd..-1: the strip; < -Wd: new side
                    bool old = x < S && d >= 0;
                    mr[x]    = old ? 0xFFFF : 0;
                    byte fx = 0, sh = 0;
                    if (x < S && d > -Wd - 8 && d < 8) {
                        int e = d + Wd; // trailing edge distance (>= 0 inside the strip)
                        if (d >= 0) {
                            if (d < 6) { float a = 1.0f - d / 6.0f; fx = (byte)(170 * a * a); } // glow on the old side
                        }
                        else if (e < 0) {
                            if (e >= -6) { float a = 1.0f + e / 6.0f; fx = (byte)(170 * a * a); } // glow on the new side
                        }
                        else {
                            int in = -d - 1 < e ? -d - 1 : e; // distance to the nearer edge, inside the strip
                            if (in < 2)
                                fx = 235; // bright rim
                            else if (in < 7)
                                sh = (byte)(110 - in * 14); // soft shadow under the rims (depth)
                        }
                        unsigned hh = Hash2(x, y, fs + 451);
                        if ((hh & 511) < 5)
                            fx = 255; // sparks
                    }
                    fr[x] = fx;
                    sr[x] = sh;
                    nOld += old;
                    nFx += fx != 0;
                    nShade += sh != 0;
                }
            }
            break;
        }

        case TF_TRANS_WIND: {
            // A gust sweeps across the screen in tr.ripDir and blows the old period's 16x16 tiles off. Tiles on the side the gust
            // comes from go first (with per-tile jitter in timing). Detach times are fixed per world tile (relative to the camera at
            // the swap), so a tile never "un-detaches" while the camera scrolls. The hole shows the new period; the tile itself is
            // drawn by TF_DrawFly: displaced downwind, accelerating, fluttering and tumbling, shrinking and thinning out.
            const int S = SCREEN_XSIZE, dir = tr.ripDir, F = tr.frames;
            int L       = (int)(F * 0.36f);
            if (L < 2) L = 2;
            float tdMax = (float)(F - L - 1);
            if (tdMax < 1) tdMax = 1;
            const float G = tdMax > 6 ? tdMax - 5 : tdMax * 0.5f;
            int tx0 = xs >> 4, ty0 = ys >> 4, tx1 = (xs + W - 1) >> 4, ty1 = (ys + H - 1) >> 4;
            for (int y = 0; y < H; ++y) memset(&tfFx[y * W], 0, W);
            for (int ty = ty0; ty <= ty1; ++ty) {
                int y0 = (ty << 4) - ys, y1 = y0 + 16;
                int sy0 = y0;
                if (y0 < 0) y0 = 0;
                if (y1 > H) y1 = H;
                float rowGust = 2.0f * Hash01(ty, 0, 32);
                for (int tx = tx0; tx <= tx1; ++tx) {
                    int x0 = (tx << 4) - xs, x1 = x0 + 16;
                    int sx0 = x0;
                    if (x0 < 0) x0 = 0;
                    if (x1 > W) x1 = W;
                    float u = dir > 0 ? (float)((tx << 4) + 8 - tr.xs0) : (float)(tr.xs0 + S - ((tx << 4) + 8));
                    float f = u / S;
                    f       = f < 0 ? 0 : (f > 1 ? 1 : f);
                    f       = 0.7f * f + 0.3f * f * f; // the gust picks up speed
                    float td = G * f + 3.0f * Hash01(tx, ty, 31) + rowGust;
                    td       = td < 0 ? 0 : (td > tdMax ? tdMax : td);
                    float t  = tr.frame - (float)(int)td; // frames since this tile let go
                    ushort m = t >= 0 ? 0 : 0xFFFF;
                    if (m) nOld++;
                    for (int y = y0; y < y1; ++y) {
                        ushort *mr = &tfMask[y * W];
                        for (int x = x0; x < x1; ++x) mr[x] = m;
                    }
                    if (t >= 0 && t < L && nFly < (SCREEN_YSIZE > SCREEN_YSIZE_BASE ? 2048 : 640)) {
                        float n   = t / L;
                        float h1 = Hash01(tx, ty, 41), h2 = Hash01(tx, ty, 42), h3 = Hash01(tx, ty, 43), h4 = Hash01(tx, ty, 44);
                        float sf  = 0.8f + 0.5f * h3;
                        float D   = dir * sf * (2.6f * t + 0.42f * t * t);
                        float Y   = (h2 - 0.5f) * 3.4f * t + (3.0f + 4.0f * h4) * sinf(t * 0.85f + h1 * 6.28f);
                        float th  = (h1 - 0.5f) * 0.8f * t * (1.0f + n);
                        FlyTile &ft = tfFly[nFly++];
                        ft.x0   = (float)sx0;
                        ft.y0   = (float)sy0;
                        ft.cx   = sx0 + 8.0f + D;
                        ft.cy   = sy0 + 8.0f + Y;
                        ft.cs   = cosf(th);
                        ft.sn   = sinf(th);
                        ft.sc   = 1.0f - 0.55f * n;
                        ft.dens = 1.0f - powf(n, 1.6f);
                    }
                }
            }
            // streaks of dust in the wind direction, riding the gust front
            {
                const int NP = 70 * (F > 40 ? F : 40) / 40; // the same density of streaks at the slow speeds (#28)
                for (int i = 0; i < NP; ++i) {
                    unsigned h  = Hash2(i, 7, 500);
                    int b       = (int)(h % (unsigned)(tdMax + 5));
                    int age     = tr.frame - b;
                    if (age < 0 || age > 9) continue;
                    float r1 = ((h >> 8) & 255) / 255.0f, r2 = ((h >> 16) & 255) / 255.0f;
                    int y    = (int)((h >> 3) % (unsigned)H);
                    float front = ((float)b / G) * S; // where the gust front is when the streak is born
                    float uh    = front - 24.0f * r1 + (7.0f + 8.0f * r2) * age;
                    int len     = 5 + (int)(r1 * 9);
                    byte *fr    = &tfFx[y * W];
                    for (int k = 0; k < len; ++k) {
                        int uu = (int)uh - k;
                        if (uu < 0 || uu >= S) continue;
                        int x = dir > 0 ? uu : S - 1 - uu;
                        int a = 235 - k * (200 / len) - age * 12;
                        if (a > fr[x] && a > 0) { if (!fr[x]) nFx++; fr[x] = (byte)a; }
                    }
                }
            }
            break;
        }

        case TF_TRANS_BLINDS: {
            // venetian blinds: 16 px world-aligned slats open from their middle; slats near Sonic open first
            float pe = p * 1.0f;
            for (int y = 0; y < H; ++y) {
                ushort *mr = &tfMask[y * W];
                byte *fr   = &tfFx[y * W];
                int wy     = y + ys;
                float r    = fabsf((float)(wy & 15) - 7.5f) + 0.5f; // 1..8 from the slat middle
                float d    = 0;
                for (int x = 0; x < W; ++x) {
                    if (!(x & 3))
                        d = sqrtf(SegDist2(sg, (float)x, (float)(((wy & ~15) + 8) - ys))) * invR;
                    float dd   = d > 1 ? 1 : d;
                    float fill = (pe - 0.55f * dd) / 0.45f;
                    fill       = fill < 0 ? 0 : (fill > 1 ? 1 : fill);
                    float edge = fill * 8.0f;
                    bool old   = r > edge;
                    mr[x]      = old ? 0xFFFF : 0;
                    byte fx    = 0;
                    if (fill > 0 && fill < 1 && r > edge - 1.0f && r <= edge)
                        fx = 110; // light slat edge
                    fr[x] = fx;
                    nOld += old;
                    nFx += fx != 0;
                }
            }
            break;
        }
    }
    tfFlyCount  = nFly;
    tr.anyFly   = nFly > 0;
    tr.anyShade = (tr.style == TF_TRANS_RIP || tr.style == TF_TRANS_WARPSTRIP) && nShade > 0;
    tr.anyOld = nOld > 0;
    tr.anyFx  = nFx > 0;
}

void TF_TransFrameBegin()
{
    if (!tr.active)
        return;
    if (!TF_TransSupported()) {
        TF_TransCancel();
        return;
    }
    if (tr.frame >= tr.frames || (tr.style == TF_TRANS_ANCHORED && tr.adone)) {
        char extra[0x60] = "";
        if (tr.style == TF_TRANS_ANCHORED)
            snprintf(extra, sizeof(extra), " (%s, cap %d)", tr.adone ? "left behind" : "cap reached", tr.acap);
        printf("TF: transition end style=%s %s frames=%d%s cost avg=%.3f max=%.3f ms/frame\n", TF_TransStyleName(tr.style), tr.live ? "live" : "frozen",
               tr.frame, extra, tr.costFrames ? tr.ms / tr.costFrames : 0.0, tr.msMax);
        tr.active = false;
        tfDraw    = &tfLiveSet;
        return;
    }
    double t0 = NowMs();
    gLastX = gLastY = -1;
    TF_BuildMask();
    for (int s = 0; s < 4; ++s) tr.ghostDrawn[s] = false;
    tr.gInit = false;
    tr.msFrame = NowMs() - t0;
}

void TF_TransPreLayer(int slot)
{
    if (!tr.active || !tr.live || !(tr.anyOld || tr.anyFly))
        return;
    double t0 = NowMs();
    byte g    = gActive[slot];
    if (g < LAYER_COUNT && gLayouts[g].type != LAYER_HSCROLL && gLayouts[g].type != LAYER_VSCROLL) {
        tr.ghostDrawn[slot] = false; // 3D layers: not drawn for the old period
        return;
    }
    if (g >= LAYER_COUNT && activeTileLayers[slot] >= LAYER_COUNT)
        return; // neither period draws this slot
    if (tr.style == TF_TRANS_WIND && tr.gInit) {
        // wind: the ghost buffer keeps the old period's layers drawn so far where the tiles have detached (they are blown
        // away from there); where the old period is still shown it follows the frame so far, as in the other styles
        ushort *gp = tfGhostFB;
        const ushort *fp = Engine.frameBuffer, *mp = tfMask;
        for (int i = 0, n = tfBufSize; i < n; ++i) gp[i] ^= (gp[i] ^ fp[i]) & mp[i];
    }
    else
        memcpy(tfGhostFB, Engine.frameBuffer, tfBufSize * sizeof(ushort));
    tr.gInit = true;
    if (g < LAYER_COUNT) {
        ushort *fb             = Engine.frameBuffer;
        ushort *ap             = activePalette;
        PaletteEntry *ap32     = activePalette32;
        Engine.frameBuffer     = tfGhostFB;
        tfDraw                 = &tfGhostSet;
        // the layer functions pick each scanline's palette bank through gfxLineBuffer, which the NEW period's scripts have
        // changed (e.g. a bank that is empty in the old palettes): draw with the old period's line banks
        byte liveLine[SCREEN_YSIZE_MAX];
        memcpy(liveLine, gfxLineBuffer, sizeof(liveLine));
        memcpy(gfxLineBuffer, gLine, sizeof(liveLine));
        if (gLayouts[g].type == LAYER_HSCROLL)
            DrawHLineScrollLayer(slot);
        else
            DrawVLineScrollLayer(slot);
        memcpy(gfxLineBuffer, liveLine, sizeof(liveLine));
        tfDraw             = &tfLiveSet;
        Engine.frameBuffer = fb;
        activePalette      = ap;
        activePalette32    = ap32;
    }
    tr.ghostDrawn[slot] = true;
    tr.msFrame += NowMs() - t0;
}

void TF_TransPostLayer(int slot)
{
    if (!tr.active || !tr.live || !tr.ghostDrawn[slot] || !tr.anyOld)
        return;
    double t0 = NowMs();
    ushort *fb = Engine.frameBuffer;
    const ushort *g = tfGhostFB, *m = tfMask;
    for (int i = 0, n = tfBufSize; i < n; ++i) fb[i] ^= (fb[i] ^ g[i]) & m[i];
    tr.msFrame += NowMs() - t0;
}

// draw the tiles that were blown off: old picture, rotated / scaled / thinned, from the source buffer (live: the ghost buffer,
// frozen: the old frame, shifted by the camera movement)
static void TF_DrawFly(ushort *fb, const ushort *src, int offx, int offy)
{
    const int W = GFX_LINESIZE, H = SCREEN_YSIZE, S = SCREEN_XSIZE;
    for (int i = 0; i < tfFlyCount; ++i) {
        const FlyTile &t = tfFly[i];
        float half       = 8.0f * 1.4143f * t.sc + 1.0f;
        int xa = (int)floorf(t.cx - half), xb = (int)ceilf(t.cx + half), ya = (int)floorf(t.cy - half), yb = (int)ceilf(t.cy + half);
        if (xa < 0) xa = 0;
        if (ya < 0) ya = 0;
        if (xb > S) xb = S;
        if (yb > H) yb = H;
        float inv = 1.0f / t.sc;
        int sxo = (int)t.x0, syo = (int)t.y0;
        int dd  = (int)(t.dens * 64.0f);
        for (int y = ya; y < yb; ++y) {
            float vy = y + 0.5f - t.cy;
            ushort *row = &fb[y * W];
            for (int x = xa; x < xb; ++x) {
                if (bayer8[y & 7][x & 7] >= dd)
                    continue;
                float vx = x + 0.5f - t.cx;
                int lx   = (int)floorf((vx * t.cs + vy * t.sn) * inv + 8.0f);
                int ly   = (int)floorf((vy * t.cs - vx * t.sn) * inv + 8.0f);
                if ((unsigned)lx >= 16u || (unsigned)ly >= 16u)
                    continue;
                int px = sxo + lx + offx, py = syo + ly + offy;
                if ((unsigned)px >= (unsigned)S || (unsigned)py >= (unsigned)H)
                    continue;
                row[x] = src[py * W + px];
            }
        }
    }
}

// warpstrip: the time-warp cells inside the strip. The field moves with the strip (it is a band of the warp, not a window
// onto it), scrolls down 4 px per frame and every cell animates, as in the vanilla cutscene.
static void TF_DrawWarpStrip(ushort *fb)
{
    if (!tfWarpPix)
        return;
    const int W = GFX_LINESIZE, H = SCREEN_YSIZE, S = SCREEN_XSIZE, dir = tr.ripDir, Wd = tr.width, t = tr.frame;
    const int scroll = 4 * t;
    for (int y = 0; y < H; ++y) {
        int lead = tfStripLead[y];
        int ua = lead - Wd, ub = lead; // strip: ua <= u < ub
        if (ua < 0) ua = 0;
        if (ub > S) ub = S;
        if (ua >= ub)
            continue;
        ushort *row       = &fb[y * W];
        const ushort *pal = fullPalette[gfxLineBuffer[y]]; // the stage's palette, as the vanilla sprite
        int vt = y - scroll, cv = vt >> 5, ly0 = vt & 31;
        for (int u = ua; u < ub; ++u) {
            int ut = lead - 1 - u; // 0 at the leading edge, grows towards the trailing edge
            int cu = ut >> 5, lx = ut & 31, ly = ly0;
            unsigned h = Hash2(cu, cv, 0x7A3);
            int fr     = ((int)(h % 7u) * 4 + t) % 28; // vanilla: start frame (Rand(27) >> 2) << 2, one step per frame, 28 steps
            int spr    = fr >> 1;                      // 14 sprites, each shown for 2 frames
            if ((h >> 8) & 1)
                lx = 31 - lx; // FX_FLIP x
            if ((h >> 9) & 1)
                ly = 31 - ly; // FX_FLIP y
            int sx = (spr < 8 ? 83 : 115) + lx, sy = (spr < 8 ? spr : spr - 8) * 32 + ly;
            byte idx = tfWarpPix[sy * tfWarpW + sx];
            int x    = dir > 0 ? u : S - 1 - u;
            row[x]   = pal[idx];
        }
    }
}

void TF_TransPreHUD()
{
    if (!tr.active) {
        // frozen mode needs the previous frame without the HUD
        if (tfSwapOn && !tfTransLive && TF_TransSupported() && stageMode == STAGEMODE_NORMAL) {
            TF_TransBuffers();
            memcpy(tfCapture, Engine.frameBuffer, tfBufSize * sizeof(ushort));
            tfCapX     = xScrollOffset;
            tfCapY     = yScrollOffset;
            tfCapValid = true;
        }
        return;
    }
    double t0 = NowMs();
    const int W = GFX_LINESIZE, H = SCREEN_YSIZE;
    ushort *fb = Engine.frameBuffer;
    if (!tr.live && tr.anyOld) {
        // the old image moves with the world: screen (x,y) now shows world (x+xs, y+ys), which was at (x+dx, y+dy) then
        int dx = xScrollOffset - tfFrozenX, dy = yScrollOffset - tfFrozenY;
        for (int y = 0; y < H; ++y) {
            int sy = y + dy;
            if (sy < 0 || sy >= H)
                continue;
            ushort *row       = &fb[y * W];
            const ushort *m   = &tfMask[y * W];
            const ushort *src = &tfFrozen[sy * W];
            int xa = dx < 0 ? -dx : 0, xb = dx > 0 ? SCREEN_XSIZE - dx : SCREEN_XSIZE;
            for (int x = xa; x < xb; ++x) row[x] ^= (row[x] ^ src[x + dx]) & m[x];
        }
    }
    if (tr.style == TF_TRANS_WARPSTRIP)
        TF_DrawWarpStrip(fb);
    if (tr.anyFly) {
        if (tr.live) {
            if (tr.gInit)
                TF_DrawFly(fb, tfGhostFB, 0, 0);
        }
        else
            TF_DrawFly(fb, tfFrozen, xScrollOffset - tfFrozenX, yScrollOffset - tfFrozenY);
    }
    if (tr.anyFx) {
        // brighten towards a pale cyan-white (time-warp sparkle colour)
        for (int y = 0; y < H; ++y) {
            ushort *row   = &fb[y * W];
            const byte *f = &tfFx[y * W];
            for (int x = 0; x < SCREEN_XSIZE; ++x) {
                int a = f[x];
                if (!a)
                    continue;
                ushort c = row[x];
                int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
                r += ((28 - r) * a) >> 8;
                g += ((63 - g) * a) >> 8;
                b += ((31 - b) * a) >> 8;
                row[x] = (ushort)((r << 11) | (g << 5) | b);
            }
        }
    }
    if (tr.anyShade) {
        for (int y = 0; y < H; ++y) {
            ushort *row   = &fb[y * W];
            const byte *f = &tfShade[y * W];
            for (int x = 0; x < SCREEN_XSIZE; ++x) {
                int a = f[x];
                if (!a)
                    continue;
                ushort c = row[x];
                int k    = 256 - a;
                int r = (((c >> 11) & 31) * k) >> 8, g = (((c >> 5) & 63) * k) >> 8, b = ((c & 31) * k) >> 8;
                row[x] = (ushort)((r << 11) | (g << 5) | b);
            }
        }
    }
    tr.msFrame += NowMs() - t0;
    tr.ms += tr.msFrame;
    if (tr.msFrame > tr.msMax)
        tr.msMax = tr.msFrame;
    tr.costFrames++;
    tr.frame++;
}

#endif
