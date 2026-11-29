// TimeFlash zoom out (issue #52): [TimeFlash] Zoom=0|1|2 (0 = default, the game's own view)
//
// A zoom level renders a larger part of the world into a taller game screen (SCREEN_YSIZE 240 -> 300 / 360, the width grows by
// the same factor, so the aspect ratio is kept) and the platform layer scales that picture into the same window / canvas /
// Android surface. Everything that sizes itself from SCREEN_XSIZE / SCREEN_YSIZE follows: the camera (SCREEN_SCROLL_*), object
// activation (OBJECT_BORDER_X2 / Y2), tile layers, parallax and water, sprite clipping, the transitions' buffers, the scripts'
// Screen.XSize / YSize / CenterX / CenterY.
//
// Only zone stages (ENGINE_MAINGAME, STAGELIST_REGULAR, the front end not shown) are zoomed; special stages, the title, the menus,
// the dev menu, videos, the intro and the continue screen run at the default size. A change takes effect at once in a running
// zone (between engine steps, the camera keeps its centre), except while the game is paused (the paused stage does not redraw
// its tile layers), during a time travel transition or with the level map open: then it waits until that is over. A stage
// load picks the size of the stage being loaded before anything of it runs.
//
// Screen-space overlays drawn by the scripts were laid out for 240 lines. For a few object types the engine moves their
// screen-space draws while zoomed (only then; at the default level nothing changes):
//   - title cards, act results, the pause menu and the game over / time over text are centred vertically (y + (H - 240) / 2);
//     a rectangle that covers the whole 240-line height (fades, the pause menu's black bars) is stretched to the full height;
//   - the HUD's lower half (lives, the time travel signs, coins) is anchored to the bottom (y >= 120: y + H - 240); the score,
//     time and rings stay in the top left. Everything keeps its pixel size, so it is smaller on the screen than at the default
//     level (1 / 1.25 and 1 / 1.5).
// Deformation tables are periodic (256 lines); the scripts fill them up to 576 entries, which a 360-line screen can read past,
// so while zoomed the rest is extended with the same period before every draw.
//
// Determinism: the zoom level never touches the game state at the default level. Zoomed, the game runs the same code; what
// differs is what a bigger screen implies (more objects inside the activation range, a different camera clamp near the level
// edges), like a wider ScreenWidth does.

#include "RetroEngine.hpp"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#if !RETRO_USE_ORIGINAL_CODE

int tfZoomLevel  = 0;  // the wanted level (setting, toggle)
int tfZoomCfg    = 0;  // settings.ini [TimeFlash] Zoom
int tfZoomKey    = 25; // SDL scancode of the zoom toggle (25 = V); -1 = none
int tfZoomAnchor = 0;  // anchor of the object being drawn (TF_ZOOM_ANCHOR_*), only set while zoomed

static const int tfZoomH[TF_ZOOM_COUNT] = { SCREEN_YSIZE_BASE, 300, 360 }; // 1x, 1.25x, 1.5x
static int tfZoomApplied                = 0; // level of the current screen size
static int tfZoomBaseW                  = 0; // the unzoomed width while zoomed
static signed char tfAnchorCache[OBJECT_COUNT];
static bool tfAnchorCacheValid = false;

static const char *tfZoomNames[TF_ZOOM_COUNT] = { "ZOOM: DEFAULT", "ZOOM 1", "ZOOM 2" };

void TF_ZoomInitSettings()
{
    int z         = tfZoomCfg;
    const char *e = getenv("RSDK_TF_ZOOM");
    if (e && *e)
        z = atoi(e);
    tfZoomLevel = z < 0 ? 0 : z >= TF_ZOOM_COUNT ? TF_ZOOM_COUNT - 1 : z;
    tfZoomCfg   = tfZoomLevel;
    printf("TF: zoom level %d (%d lines in zones)\n", tfZoomLevel, tfZoomH[tfZoomLevel]);
}

bool TF_ZoomApplied() { return tfZoomApplied != 0; }
int TF_ZoomBaseWidth() { return tfZoomApplied ? tfZoomBaseW : SCREEN_XSIZE; }
int TF_ZoomHeight(int level) { return level >= 0 && level < TF_ZOOM_COUNT ? tfZoomH[level] : SCREEN_YSIZE_BASE; }

// the level the current game state should have
static int ZoomWanted()
{
    if (renderType != RENDER_SW || Engine.gameMode != ENGINE_MAINGAME || TF_FrontActive() || activeStageList != STAGELIST_REGULAR)
        return 0;
    return tfZoomLevel;
}

// screen size for `level`, `keepCentre` = a live change: the camera keeps the centre of the picture
static bool ZoomResize(int level, bool keepCentre)
{
    int baseW = TF_ZoomBaseWidth();
    int h     = tfZoomH[level];
    int w     = level ? ((baseW * h + SCREEN_YSIZE_BASE / 2) / SCREEN_YSIZE_BASE) & ~1 : baseW;
    if (w > TF_ZOOM_XSIZE_MAX)
        w = TF_ZOOM_XSIZE_MAX;
    int ow = SCREEN_XSIZE, oh = SCREEN_YSIZE;
    if (w != ow || h != oh) {
        if (!TF_ScreenSetSize(w, h)) {
            printf("TF: zoom: cannot resize the screen to %dx%d\n", w, h);
            return false;
        }
        if (keepCentre) {
            int dx = (SCREEN_XSIZE - ow) / 2, dy = (SCREEN_YSIZE - oh) / 2;
            xScrollOffset -= dx;
            yScrollOffset -= dy;
            xScrollA -= dx;
            xScrollB = xScrollA + SCREEN_XSIZE;
            yScrollA -= dy;
            yScrollB = yScrollA + SCREEN_YSIZE;
        }
        TF_CameraReset(); // the Mania camera starts again from the picture
        printf("TF: zoom %d: screen %dx%d (base width %d)\n", level, SCREEN_XSIZE, SCREEN_YSIZE, baseW);
    }
    tfZoomBaseW   = level ? baseW : 0;
    tfZoomApplied = level;
    return true;
}

// #34 (web aspect ratio) while zoomed: the page's new width is the unzoomed one
void TF_ZoomBaseChanged(int width)
{
    tfZoomBaseW = width;
    ZoomResize(tfZoomApplied, true);
}

// every engine step, before the input / stage update: live changes and leaving a zone
void TF_ZoomStep()
{
    int want = ZoomWanted();
    if (want == tfZoomApplied)
        return;
    bool inZone = Engine.gameMode == ENGINE_MAINGAME && activeStageList == STAGELIST_REGULAR && !TF_FrontActive();
    if (inZone) {
        // a running zone: only between normal frames (a paused stage keeps its old tile picture; a transition or the level map
        // hold buffers of the current size; a pending load picks the size itself)
        if (stageMode != STAGEMODE_NORMAL || TF_TransActive() || tfMapPaused)
            return;
        ZoomResize(want, true);
        return;
    }
    ZoomResize(want, false); // out of the zones (front end, dev menu, video, special stage): at once
}

// start of every stage load (activeStageList / stageListPosition are the new stage's)
void TF_ZoomStageLoad()
{
    tfAnchorCacheValid = false;
    if (TF_TransActive())
        return; // a time travel within the zone: same size
    int want = ZoomWanted();
    if (want != tfZoomApplied)
        ZoomResize(want, false);
}

void TF_SetZoom(int level, bool notify)
{
    if (level < 0 || level >= TF_ZOOM_COUNT)
        return;
    tfZoomLevel = level;
    tfZoomCfg   = level;
    printf("TF: zoom level %d\n", level);
    if (notify)
        TF_Notice(tfZoomNames[level]);
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.tfZoom) Module.tfZoom($0); }, level); // the page's Zoom button / setting follow the V key
#endif
}

void TF_ZoomCycle(int dir)
{
    int n = tfZoomLevel + (dir < 0 ? -1 : 1);
    if (n < 0)
        n = TF_ZOOM_COUNT - 1;
    if (n >= TF_ZOOM_COUNT)
        n = 0;
    TF_SetZoom(n, true);
}

static bool NameHas(const char *name, const char *part)
{
    size_t n = strlen(part);
    for (const char *p = name; *p; ++p)
        if (!strncasecmp(p, part, n))
            return true;
    return false;
}

static int AnchorFor(int type)
{
    if (!tfAnchorCacheValid) {
        memset(tfAnchorCache, -1, sizeof(tfAnchorCache));
        tfAnchorCacheValid = true;
    }
    if (type <= 0 || type >= OBJECT_COUNT)
        return TF_ZOOM_ANCHOR_NONE;
    if (tfAnchorCache[type] < 0) {
        const char *n = typeNames[type];
        int a         = TF_ZOOM_ANCHOR_NONE;
        if (NameHas(n, "TitleCard") || NameHas(n, "ActFinish") || NameHas(n, "PauseMenu") || NameHas(n, "DeathEvent"))
            a = TF_ZOOM_ANCHOR_CENTRE;
        else if (!strcasecmp(n, "HUD"))
            a = TF_ZOOM_ANCHOR_HUD;
        tfAnchorCache[type] = (signed char)a;
        if (a)
            printf("TF: zoom: %s screen draws %s\n", n, a == TF_ZOOM_ANCHOR_CENTRE ? "centred" : "bottom half anchored");
    }
    return tfAnchorCache[type];
}

void TF_ZoomDrawObject(int type) { tfZoomAnchor = tfZoomApplied ? AnchorFor(type) : TF_ZOOM_ANCHOR_NONE; }

int TF_ZoomScreenY(int y)
{
    switch (tfZoomAnchor) {
        default: return y;
        case TF_ZOOM_ANCHOR_CENTRE: return y + (SCREEN_YSIZE - SCREEN_YSIZE_BASE) / 2;
        case TF_ZOOM_ANCHOR_HUD: return y >= SCREEN_YSIZE_BASE / 2 ? y + SCREEN_YSIZE - SCREEN_YSIZE_BASE : y;
    }
}

void TF_ZoomScreenRect(int &y, int &h)
{
    if (!tfZoomAnchor)
        return;
    if (y <= 0 && y + h >= SCREEN_YSIZE_BASE)
        h += SCREEN_YSIZE - SCREEN_YSIZE_BASE; // full height in the 240-line layout: full height now
    else
        y = TF_ZoomScreenY(y);
}

// start of DrawStageGFX
void TF_ZoomDrawBegin()
{
    if (!tfZoomApplied)
        return;
    const int from = DEFORM_STORE + DEFORM_SIZE_V3; // what the scripts and RSDKv3 fill
    int *tables[4] = { bgDeformationData0, bgDeformationData1, bgDeformationData2, bgDeformationData3 };
    for (int t = 0; t < 4; ++t)
        for (int i = from; i < DEFORM_COUNT; ++i) tables[t][i] = tables[t][i - DEFORM_STORE];
}

#endif
