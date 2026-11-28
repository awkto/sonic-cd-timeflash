#include "RetroEngine.hpp"

#if !RETRO_USE_ORIGINAL_CODE

#include <math.h>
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

int tfTransStyle   = TF_TRANS_TILES;
int tfTransFrames  = 40;
bool tfTransLive   = true;
char tfTransStyleCfg[0x100] = "tiles";
char tfTransRipDirCfg[0x100] = "motion";
enum { RIP_MOTION, RIP_REVERSE, RIP_LTR, RIP_RTL };
static int tfRipMode = RIP_MOTION;
int tfTransFramesCfg       = 40;
bool tfTransLiveCfg        = true;
bool tfTransWanted = false;

static TFDrawSet tfLiveSet = { stageLayouts,   activeTileLayers, &tLayerMidPoint, &hParallax, &vParallax, &tiles128x128,
                               tilesetGFXData, fullPalette,      fullPalette32,   &lastXSize, &lastYSize };
TFDrawSet *tfDraw          = &tfLiveSet;

static const char *tfStyleNames[TF_TRANS_COUNT] = { "tiles", "dither", "radial", "blinds", "rip" };

const char *TF_TransStyleName(int style) { return style >= 0 && style < TF_TRANS_COUNT ? tfStyleNames[style] : "?"; }

int TF_TransStyleFromName(const char *name)
{
    for (int i = 0; i < TF_TRANS_COUNT; ++i)
        if (!strcasecmp(name, tfStyleNames[i]))
            return i;
    if (name[0] >= '0' && name[0] <= '9')
        return atoi(name) % TF_TRANS_COUNT;
    return -1;
}

void TF_TransInitSettings()
{
    int s = TF_TransStyleFromName(tfTransStyleCfg);
    if (s >= 0)
        tfTransStyle = s;
    tfTransFrames = tfTransFramesCfg;
    tfTransLive   = tfTransLiveCfg;
    const char *e = getenv("RSDK_TRANS_STYLE");
    if (e && TF_TransStyleFromName(e) >= 0)
        tfTransStyle = TF_TransStyleFromName(e);
    e = getenv("RSDK_TRANS_FRAMES");
    if (e && atoi(e) > 1)
        tfTransFrames = atoi(e);
    e = getenv("RSDK_TRANS_LIVE");
    if (e)
        tfTransLive = atoi(e) != 0;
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
    if (tfSwapOn)
        printf("TF: transition style=%s frames=%d %s (Shift+F1-F4 = transition swap, F6 = next style, F7 = live/frozen)\n",
               TF_TransStyleName(tfTransStyle), tfTransFrames, tfTransLive ? "live" : "frozen");
}

static void TF_TransNotify()
{
    char buf[0x80];
    snprintf(buf, sizeof(buf), "TimeFlash transition: %s (%s)", TF_TransStyleName(tfTransStyle), tfTransLive ? "live" : "frozen");
    printf("TF: %s\n", buf);
#if RETRO_USING_SDL2
    if (Engine.window)
        SDL_SetWindowTitle(Engine.window, buf);
#endif
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.tfToast) Module.tfToast(UTF8ToString($0)); }, buf);
#endif
}

void TF_TransCycleStyle()
{
    tfTransStyle = (tfTransStyle + 1) % TF_TRANS_COUNT;
    TF_TransNotify();
}

void TF_TransToggleLive()
{
    tfTransLive ^= 1;
    TF_TransNotify();
}

// ---- state ----
static struct {
    bool active;
    bool live;
    int style, frame, frames;
    int ripDir;  // rip style: +1 = the tear travels left to right on screen, -1 = right to left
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
static byte gLine[SCREEN_YSIZE]; // old period's per-scanline palette bank (gfxLineBuffer)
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
    if (!TF_TransSupported()) {
        tr.active = false;
        return;
    }
    double t0 = NowMs();
    TF_TransBuffers();
    tr.live   = tfTransLive;
    tr.style  = tfTransStyle;
    tr.frames = tfTransFrames;
    tr.frame  = 0;
    tr.ms = tr.msMax = 0;
    tr.costFrames    = 0;
    {
        // rip: travel direction on screen. motion = the way Sonic moves (X velocity, or his facing when almost still)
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
            if (tfRipMode == RIP_REVERSE)
                dir = -dir;
        }
        tr.ripDir = dir;
    }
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
           NowMs() - t0, tr.style == TF_TRANS_RIP ? (tr.ripDir > 0 ? " rip=ltr" : " rip=rtl") : "");
}

// ---- masks ----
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
    int nOld = 0, nFx = 0, nShade = 0;

    switch (tr.style) {
        default:
        case TF_TRANS_TILES: {
            // 16x16 world tiles flip in a hashed order, biased towards Sonic; a flipped tile flashes for a few frames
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
                    float d   = sqrtf(SegDist2(sg, (float)((tx << 4) + 8 - xs), (float)((ty << 4) + 8 - ys))) * invR;
                    if (d > 1) d = 1;
                    float thr = 0.42f * Hash01(tx, ty, 77) + 0.58f * d;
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
    tr.anyShade = tr.style == TF_TRANS_RIP && nShade > 0;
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
    if (tr.frame >= tr.frames) {
        printf("TF: transition end style=%s %s frames=%d cost avg=%.3f max=%.3f ms/frame\n", TF_TransStyleName(tr.style), tr.live ? "live" : "frozen",
               tr.frames, tr.costFrames ? tr.ms / tr.costFrames : 0.0, tr.msMax);
        tr.active = false;
        tfDraw    = &tfLiveSet;
        return;
    }
    double t0 = NowMs();
    gLastX = gLastY = -1;
    TF_BuildMask();
    for (int s = 0; s < 4; ++s) tr.ghostDrawn[s] = false;
    tr.msFrame = NowMs() - t0;
}

void TF_TransPreLayer(int slot)
{
    if (!tr.active || !tr.live || !tr.anyOld)
        return;
    double t0 = NowMs();
    byte g    = gActive[slot];
    if (g < LAYER_COUNT && gLayouts[g].type != LAYER_HSCROLL && gLayouts[g].type != LAYER_VSCROLL) {
        tr.ghostDrawn[slot] = false; // 3D layers: not drawn for the old period
        return;
    }
    if (g >= LAYER_COUNT && activeTileLayers[slot] >= LAYER_COUNT)
        return; // neither period draws this slot
    memcpy(tfGhostFB, Engine.frameBuffer, tfBufSize * sizeof(ushort));
    if (g < LAYER_COUNT) {
        ushort *fb             = Engine.frameBuffer;
        ushort *ap             = activePalette;
        PaletteEntry *ap32     = activePalette32;
        Engine.frameBuffer     = tfGhostFB;
        tfDraw                 = &tfGhostSet;
        // the layer functions pick each scanline's palette bank through gfxLineBuffer, which the NEW period's scripts have
        // changed (e.g. a bank that is empty in the old palettes): draw with the old period's line banks
        byte liveLine[SCREEN_YSIZE];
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
    if (!tr.active || !tr.live || !tr.ghostDrawn[slot])
        return;
    double t0 = NowMs();
    ushort *fb = Engine.frameBuffer;
    const ushort *g = tfGhostFB, *m = tfMask;
    for (int i = 0, n = tfBufSize; i < n; ++i) fb[i] ^= (fb[i] ^ g[i]) & m[i];
    tr.msFrame += NowMs() - t0;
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
