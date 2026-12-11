// TimeFlash front end, phase 1 (issue #36): our own title, new game, load game with 8 save slots, extras, and the boot skip.
//
// Flow: whenever the game would load the original title or main menu (presentation stage list, position 0 Title or 1 Menu:
// boot, game over, the end of the credits, "exit" from the pause menu) and [TimeFlash] ClassicMenus is off, the stage load is
// replaced by this front end. While it is open the engine runs no stage: TF_FrontUpdate() takes the place of ProcessStage(),
// and the UI is drawn at present time into its own high resolution canvas (TFUI.cpp) over a blank frame buffer.
//
// Save slots: the game's own save slots in SData.bin are used, so the scripts' time stone / Good Future / ending logic is
// unchanged. Each slot is the 8 ints the scripts write (character, lives, score, stage list position + 1, time stones, special
// stage position, score bonus, Metal Sonic projectors << 16 | Good Future list). Slots 1-4 are the original SaveRAM slots 0-3
// (slot 1 is the one the 2011 title's New Game / Continue uses, so an existing save shows up there); slots 5-8 live at
// SaveRAM[4096..4127] (the mod scripts map Options.SaveSlot 4-7 there: Global/ActFinish, Global/DeathEvent,
// Special/StageFinish). TimeFlash-only fields (mode, play time, last period, last played) go to a small sidecar next to
// SData.bin, TimeFlashSaves.ini, written atomically (temp file + rename), like SData.bin itself now.
//
// StartStage (settings.ini [TimeFlash], the Android / web "Start at"): Title (default) boots into this front end; a stage
// folder (R11A, ...) is a quick play straight into that stage with no save slot, in the settings.ini GameMode, exactly as
// before. [Dev] StartingCategory / StartingScene (the test harness) win over both.

#include "RetroEngine.hpp"

#if !RETRO_USE_ORIGINAL_CODE

#include <math.h>
#include <time.h>
#include <string>
#if defined(_WIN32)
#include <windows.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

extern int viewOffsetX, viewOffsetY, viewWidth, viewHeight;

bool tfClassicMenus = false, tfClassicMenusCfg = false;
// Native front (the Android app): the platform draws the title and the save slots itself, so this front end is never shown.
// [TimeFlash] NativeStart says what one engine run does: "continue N", "new N <mode>", "level N <stage folder>" (a used slot from
// that act), "newlevel N <mode> <stage folder>" (both new forms may end with "tails" for a Tails game), "intro" (the original Sega logo and title, until it would go on), "video <name>"
// (videos/<name>.ogv, then quit), or empty
// (the original menus with ClassicMenus=true; otherwise nothing). Wherever this front end would open (game over, the pause
// menu's Exit, the end of the credits), the engine quits instead and the app shows its slot screen again.
bool tfNativeFront = false, tfNativeFrontCfg = false;
char tfNativeStartCfg[0x80] = "";
static char tfNativeStart[0x80] = "";
static bool tfNativeBooted = false, tfNativeIntro = false, tfNativeClassic = false, tfNativeVideo = false;

// ---- palette (web/index.html :root, Android Ui.java) ----
#define C_BG        TF_RGB(0x0d, 0x0f, 0x1e)
#define C_BG2       TF_RGB(0x11, 0x14, 0x2a)
#define C_SURFACE   TF_RGB(0x18, 0x1b, 0x32)
#define C_SURFACEHI TF_RGB(0x22, 0x26, 0x46)
#define C_LINE      TF_RGB(0x30, 0x35, 0x5c)
#define C_INK       TF_RGB(0xf0, 0xf1, 0xfa)
#define C_DIM       TF_RGB(0x96, 0x9b, 0xbe)
#define C_FAINT     TF_RGB(0x6c, 0x71, 0x99)
#define C_ACCENT    TF_RGB(0xff, 0xc4, 0x29)
#define C_ACCENTD   TF_RGB(0xff, 0x8c, 0x1a)
#define C_ONACCENT  TF_RGB(0x22, 0x16, 0x00)
#define C_BLUE      TF_RGB(0x4d, 0x8d, 0xff)
#define C_BAD       TF_RGB(0xff, 0x6b, 0x6b)
#define C_GOOD      TF_RGB(0x6b, 0xe2, 0x9a)

// ---- save slots ----
#define TF_SLOTS     (8)
#define TF_SLOT_HIGH (4096) // SaveRAM index of slot 5 (scripts: Options.SaveSlot << 3, + 4064 from slot 4 on)

struct TFSlotSide {
    int mode;        // TFGameMode, -1 = not set yet (a save made by the original menus)
    int noBoss;      // #73 rules of the slot: 1 = act 3 and its boss are skipped (#75)
    int noFlightAssist;    //                        1 = sidekick flight assist off (#76)
    int done;        // 1 = the ending was reached once in this slot (unlocks the level select of the Android app)
    int playSecs;    // play time
    int period;      // time period at the last save (0 Present, 1 Past, 2 Good Future, 3 Bad Future)
    long long saved; // unix time of the last save
};
static TFSlotSide tfSide[TF_SLOTS + 1];
static int tfLastSlot  = 0;
static bool tfSideRead = false;

static int tfActiveSlot = 0;   // 1..8 while a game started here is running
static int tfPlayFrames = 0;   // play frames not yet added to tfSide[active].playSecs
static bool tfOwnWrite  = false; // our own SData.bin writes (new game, delete) do not touch the sidecar

static int SlotBase(int slot) { return slot <= 4 ? (slot - 1) * 8 : TF_SLOT_HIGH + (slot - 5) * 8; }
static int *SlotRAM(int slot) { return &saveRAM[SlotBase(slot)]; }
static bool SlotUsed(int slot) { return slot >= 1 && slot <= TF_SLOTS && SlotRAM(slot)[3] > 0; }

static void SavePath(char *out, size_t n, const char *name)
{
#if !RETRO_USE_MOD_LOADER
    snprintf(out, n, "%s%s", gamePath, name);
#elif RETRO_PLATFORM == RETRO_OSX
    snprintf(out, n, "%s/%s%s", redirectSave ? modsPath : gamePath, savePath, name);
#elif RETRO_PLATFORM == RETRO_iOS
    snprintf(out, n, "%s/%s%s", redirectSave ? modsPath : getDocumentsPath(), savePath, name);
#elif RETRO_PLATFORM == RETRO_UWP
    if (!usingCWD)
        snprintf(out, n, "%s/%s%s", redirectSave ? modsPath : getResourcesPath(), savePath, name);
    else
        snprintf(out, n, "%s%s%s", redirectSave ? modsPath : gamePath, savePath, name);
#else
    snprintf(out, n, "%s%s%s", redirectSave ? modsPath : gamePath, savePath, name);
#endif
}

// replace `path` by `tmp` in one step (POSIX rename is atomic; Windows: MoveFileEx with replace)
bool TF_AtomicReplace(const char *tmp, const char *path)
{
#if defined(_WIN32)
    if (MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
#else
    if (rename(tmp, path) == 0)
        return true;
#endif
    printf("TF: could not replace %s\n", path);
    remove(tmp);
    return false;
}

static void SideDefaults()
{
    for (int s = 0; s <= TF_SLOTS; ++s) {
        tfSide[s].mode     = -1;
        tfSide[s].noBoss   = 0;
        tfSide[s].noFlightAssist = 0;
        tfSide[s].done     = 0;
        tfSide[s].playSecs = 0;
        tfSide[s].period   = 0;
        tfSide[s].saved    = 0;
    }
    tfLastSlot = 0;
}

static void SideRead()
{
    tfSideRead = true;
    SideDefaults();
    char path[0x200];
    SavePath(path, sizeof(path), "TimeFlashSaves.ini");
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char line[0x100];
    int sec = 0; // 0 [Front], 1..8 [SlotN]
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p == ';' || *p == '#' || *p == '\n' || *p == '\r' || !*p)
            continue;
        if (*p == '[') {
            int n = 0;
            sec   = sscanf(p, "[Slot%d]", &n) == 1 && n >= 1 && n <= TF_SLOTS ? n : 0;
            continue;
        }
        char key[0x40], val[0x80];
        if (sscanf(p, "%63[^=]=%127[^\r\n]", key, val) != 2)
            continue;
        if (!sec) {
            if (!strcmp(key, "LastSlot"))
                tfLastSlot = atoi(val);
            continue;
        }
        TFSlotSide &s = tfSide[sec];
        if (!strcmp(key, "Mode"))
            s.mode = TF_GameModeFromName(val);
        else if (!strcmp(key, "NoBoss"))
            s.noBoss = atoi(val) != 0;
        else if (!strcmp(key, "NoFlightAssist"))
            s.noFlightAssist = atoi(val) != 0;
        else if (!strcmp(key, "PlayTime"))
            s.playSecs = atoi(val);
        else if (!strcmp(key, "LastPeriod"))
            s.period = atoi(val);
        else if (!strcmp(key, "LastSaved"))
            s.saved = atoll(val);
        else if (!strcmp(key, "Completed"))
            s.done = atoi(val) != 0;
    }
    fclose(f);
    if (tfLastSlot < 0 || tfLastSlot > TF_SLOTS)
        tfLastSlot = 0;
}

static void SideWrite()
{
    char path[0x200], tmp[0x210];
    SavePath(path, sizeof(path), "TimeFlashSaves.ini");
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) {
        printf("TF: cannot write %s\n", tmp);
        return;
    }
    fprintf(f, "; TimeFlash save slots (#36): the TimeFlash fields of the game's own save slots in SData.bin.\n");
    fprintf(f, "; Mode = the play mode the save is locked to, PlayTime in seconds, LastPeriod 0 Present 1 Past 2 Good 3 Bad Future,\n");
    fprintf(f, "; Completed=1 once the ending was reached in the slot. NoBoss=1 / NoFlightAssist=1 (#73): the slot's rules (no act 3 boss, sidekick flight assist off).\n");
    fprintf(f, "[Front]\nLastSlot=%d\nVersion=1\n", tfLastSlot);
    for (int s = 1; s <= TF_SLOTS; ++s) {
        if (!SlotUsed(s))
            continue;
        TFSlotSide &d = tfSide[s];
        fprintf(f, "[Slot%d]\n", s);
        if (d.mode >= 0)
            fprintf(f, "Mode=%s\n", TF_GameModeName(d.mode));
        if (d.noBoss)
            fprintf(f, "NoBoss=1\n");
        if (d.noFlightAssist)
            fprintf(f, "NoFlightAssist=1\n");
        fprintf(f, "PlayTime=%d\nLastPeriod=%d\nLastSaved=%lld\n", d.playSecs, d.period, d.saved);
        if (d.done)
            fprintf(f, "Completed=1\n");
    }
    bool ok = fflush(f) == 0;
    fclose(f);
    if (ok)
        TF_AtomicReplace(tmp, path);
    else
        remove(tmp);
}

static void FlushPlayTime()
{
    if (tfActiveSlot && tfPlayFrames >= 60) {
        tfSide[tfActiveSlot].playSecs += tfPlayFrames / 60;
        tfPlayFrames %= 60;
    }
}

// WriteSaveRAMData succeeded (a script save point: act end, special stage end, game over; or the original menus)
void TF_FrontOnSaveWrite()
{
    if (tfOwnWrite)
        return;
    if (!tfSideRead)
        SideRead();
    int slot = tfActiveSlot;
    if (!slot && GetGlobalVariableByName("Options.GameMode") == 1) // a save made through the original menus (slots 1-4)
        slot = GetGlobalVariableByName("Options.SaveSlot") + 1;
    if (slot < 1 || slot > TF_SLOTS || !SlotUsed(slot))
        return;
    FlushPlayTime();
    TFSlotSide &d = tfSide[slot];
    if (d.mode < 0 || slot != tfActiveSlot)
        d.mode = tfGameMode;
    int p    = TF_GetGlobal("HUD.CurrentTimePeriod");
    d.period = p >= 0 && p < 4 ? p : 0;
    int pos  = SlotRAM(slot)[3] - 1;
    if ((pos >= 80 ? pos - 80 : pos) >= 70) // the ending was reached (the next stage is past Metallic Madness 3)
        d.done = 1;
    d.saved  = (long long)time(NULL);
    tfLastSlot = slot;
    SideWrite();
    printf("TF: save slot %d written (mode %s, %d s played)\n", slot, TF_GameModeName(d.mode), d.playSecs);
}

// one engine step of a running stage (play time)
void TF_FrontGameTick()
{
    if (tfActiveSlot && stageMode == STAGEMODE_NORMAL && Engine.gameMode == ENGINE_MAINGAME)
        ++tfPlayFrames;
}

bool TF_FrontSlotActive() { return tfActiveSlot != 0; }

// ---- slot summaries ----
static const char *tfZoneNames[7] = { "Palmtree Panic", "Collision Chaos", "Tidal Tempest", "Quartz Quadrant", "Wacky Workbench", "Stardust Speedway",
                                      "Metallic Madness" };

struct TFSlotView {
    bool used;
    int zone, act;     // zone 0-6, act 1-3; zone -1 = game complete
    bool special;      // a special stage comes first
    int stones;        // count of 7
    int stoneBits;
    int goodZones[7];  // 0 none, 1 one act, 2 both acts (the zone's Good Future)
    int goodCount;
    int lives, score, secs, mode;
    int noBoss, noFlightAssist;
};

static TFSlotView SlotView(int slot)
{
    TFSlotView v;
    memset(&v, 0, sizeof(v));
    v.mode = -1;
    if (!SlotUsed(slot))
        return v;
    int *r  = SlotRAM(slot);
    v.used  = true;
    int pos = r[3] - 1;
    if (pos >= 80) {
        v.special = true;
        pos -= 80;
    }
    if (pos < 0)
        pos = 0;
    if (pos >= 70) {
        v.zone = -1;
    }
    else {
        v.zone = pos / 10;
        v.act  = (pos % 10) / 4 + 1;
    }
    v.stoneBits = r[4] & 0x7F;
    for (int b = 0; b < 7; ++b) v.stones += (v.stoneBits >> b) & 1;
    int gf = r[7] & 0xFFFF;
    for (int z = 0; z < 7; ++z) {
        v.goodZones[z] = ((gf >> (z * 2)) & 1) + ((gf >> (z * 2 + 1)) & 1);
        if (v.goodZones[z] == 2)
            ++v.goodCount;
    }
    v.lives = r[1];
    v.score = r[2];
    v.secs  = tfSide[slot].playSecs;
    v.mode  = tfSide[slot].mode;
    v.noBoss   = tfSide[slot].noBoss;
    v.noFlightAssist = tfSide[slot].noFlightAssist;
    return v;
}

static void SlotTitle(const TFSlotView &v, char *out, size_t n)
{
    if (!v.used)
        snprintf(out, n, "Empty");
    else if (v.zone < 0)
        snprintf(out, n, "Game complete");
    else
        snprintf(out, n, "%s %d", tfZoneNames[v.zone], v.act);
}

static void FormatTime(int secs, char *out, size_t n)
{
    if (secs >= 3600)
        snprintf(out, n, "%d:%02d:%02d", secs / 3600, (secs / 60) % 60, secs % 60);
    else
        snprintf(out, n, "%d:%02d", secs / 60, secs % 60);
}

static void FormatScore(int sc, char *out, size_t n)
{
    char t[0x20];
    snprintf(t, sizeof(t), "%d", sc < 0 ? 0 : sc);
    int len = (int)strlen(t), o = 0;
    for (int i = 0; i < len && o < (int)n - 2; ++i) {
        if (i && (len - i) % 3 == 0)
            out[o++] = ',';
        out[o++] = t[i];
    }
    out[o] = 0;
}

// ---- modes offered (front-end order) ----
#define TF_MODE_CARDS 9
static const int tfModeOrder[TF_MODE_CARDS] = { TF_GM_RINGS, TF_GM_FREE, TF_GM_MODERN, TF_GM_CLASSIC, TF_GM_ORIGINAL, TF_GM_FUTURE, TF_GM_PAST, TF_GM_PRESENT, TF_GM_BADFUTURE };
static const char *ModeTitle(int m)
{
    switch (m) {
        case TF_GM_RINGS: return "Rings";
        case TF_GM_FREE: return "Free";
        case TF_GM_MODERN: return "Modern";
        case TF_GM_CLASSIC: return "Classic";
        case TF_GM_ORIGINAL: return "Original";
        case TF_GM_FUTURE: return "Good Future";
        case TF_GM_PAST: return "Past";
        case TF_GM_PRESENT: return "Present";
        case TF_GM_BADFUTURE: return "Bad Future";
        default: return "Not set";
    }
}
static void ModeHint(int m, char *out, size_t n)
{
    switch (m) {
        case TF_GM_RINGS: snprintf(out, n, "One period back or forward, any time, for %d rings a trip", tfRingCost); break;
        case TF_GM_FREE: snprintf(out, n, "Past, Present or Future whenever you like, no cost"); break;
        case TF_GM_MODERN: snprintf(out, n, "Time posts give credits: arm a trip, then keep running"); break;
        case TF_GM_CLASSIC: snprintf(out, n, "Original time post rules, instant warp, no cutscene"); break;
        case TF_GM_FUTURE: snprintf(out, n, "Good Future only, no time travel"); break;
        case TF_GM_PAST: snprintf(out, n, "Past only, no time travel"); break;
        case TF_GM_PRESENT: snprintf(out, n, "Present only, no time travel"); break;
        case TF_GM_BADFUTURE: snprintf(out, n, "Bad Future only, no time travel"); break;
        default: snprintf(out, n, "The original game: time posts, warp cutscene and reload"); break;
    }
}
static uint32_t ModeColor(int m)
{
    switch (m) {
        case TF_GM_RINGS: return C_ACCENT;
        case TF_GM_FREE: return C_GOOD;
        case TF_GM_MODERN: return C_BLUE;
        case TF_GM_CLASSIC: return TF_RGB(0xc8, 0x9c, 0xff);
        case TF_GM_ORIGINAL: return TF_RGB(0xf2, 0xa0, 0x7b);
        case TF_GM_FUTURE: return TF_RGB(0x4d, 0xe0, 0xd8);
        case TF_GM_PAST: return TF_RGB(0xd9, 0xb0, 0x6a);
        case TF_GM_PRESENT: return TF_RGB(0xe8, 0xec, 0xff);
        case TF_GM_BADFUTURE: return TF_RGB(0xff, 0x6b, 0x6b);
        default: return C_FAINT;
    }
}

// ---- front-end state ----
enum TFScreen { SC_TITLE, SC_SLOTS, SC_MODE, SC_EXTRAS, SC_SETTINGS };
enum TFPurpose { P_NEW, P_LOAD, P_CHANGE };
enum TFDialog { DLG_NONE, DLG_OVERWRITE, DLG_DELETE, DLG_SLOTMENU, DLG_CHANGEMODE, DLG_CLASSIC };

static bool tfFrontActive  = false;
static bool tfFrontBypass  = false; // "Original intro": the original title / menus run until a zone loads
static int tfScreen        = SC_TITLE;
static int tfPurpose       = P_NEW;
static int tfFocus         = 0;
static int tfFocusMem[8]   = {};    // last focus per screen
static int tfSlotSel       = 1;     // the slot a mode / dialog is about
static int tfModeSel       = -1;    // mode picked for a change (dialog)
static int tfDialog        = DLG_NONE;
static int tfDlgFocus      = 0;
static int tfAnim          = 0;     // frames since the screen changed (slide / fade in)
static int tfAnimDir       = 1;     // +1 forward, -1 back
static int tfDlgAnim       = 0;
static int tfFrameCount    = 0;
static int tfStarting      = 0;     // >0: fading out to start a game (frames left)
static int tfStartSlot     = 0, tfStartMode = 0;
static bool tfStartFresh   = false;
static int tfHoldFrames    = 0, tfHoldDir = -1;
static bool tfEscPressed   = false;
static int tfOpenFade      = 0;     // fade-in frames after opening
// pointer (game pixels)
static float tfPtrX = -1, tfPtrY = -1;
static bool tfPtrMoved = false, tfPtrDown = false, tfPtrTap = false;
static float tfPtrDownX = 0, tfPtrDownY = 0;

bool TF_FrontActive() { return tfFrontActive; }
bool TF_FrontVisible() { return tfFrontActive; }
float TF_FrontAlpha() { return 1.f; }

static float EaseOut(float t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return 1 - (1 - t) * (1 - t) * (1 - t);
}

static void Sfx(int id)
{
    if (id >= 0 && id < SFX_COUNT)
        PlaySfx(id, false);
}
#define SFX_MOVE   (23) // SFX_G_MENUBUTTON
#define SFX_SELECT (27) // SFX_G_SELECT

// ---- layout ----
struct TFItem {
    float x, y, w, h;
};

static float ContentW() { return fminf((float)SCREEN_XSIZE - 20, 520.f); }
static float ContentX() { return ((float)SCREEN_XSIZE - ContentW()) * 0.5f; }

static bool HasContinue() { return SlotUsed(tfLastSlot); }
static bool HasQuit()
{
#if defined(__EMSCRIPTEN__) || RETRO_PLATFORM == RETRO_ANDROID
    return false;
#else
    return true;
#endif
}

// title menu entries
enum { T_CONTINUE, T_NEW, T_LOAD, T_SETTINGS, T_EXTRAS, T_QUIT };
static int TitleEntries(int *ids)
{
    int n = 0;
    if (HasContinue())
        ids[n++] = T_CONTINUE;
    ids[n++] = T_NEW;
    ids[n++] = T_LOAD;
    ids[n++] = T_SETTINGS;
    ids[n++] = T_EXTRAS;
    if (HasQuit())
        ids[n++] = T_QUIT;
    return n;
}

static int Layout(int screen, TFItem *it)
{
    float W = (float)SCREEN_XSIZE;
    switch (screen) {
        case SC_TITLE: {
            int ids[8];
            int n    = TitleEntries(ids);
            float bw = 176, bh = 17, gap = 4;
            float y0 = 96 + (6 - n) * (bh + gap) * 0.5f;
            for (int i = 0; i < n; ++i) it[i] = { (W - bw) * 0.5f, y0 + i * (bh + gap), bw, bh };
            return n;
        }
        case SC_SLOTS: {
            float cw = ContentW(), cx = ContentX(), gap = 6;
            float w = (cw - gap) * 0.5f, h = 45, y0 = 38;
            for (int i = 0; i < TF_SLOTS; ++i) it[i] = { cx + (i & 1) * (w + gap), y0 + (i >> 1) * (h + 5), w, h };
            return TF_SLOTS;
        }
        case SC_MODE: {
            float w = fminf(ContentW(), 340.f), h = 19, gap = 1, y0 = 44;
            for (int i = 0; i < TF_MODE_CARDS; ++i) it[i] = { (W - w) * 0.5f, y0 + i * (h + gap), w, h };
            return TF_MODE_CARDS;
        }
        case SC_EXTRAS: {
            float w = fminf(ContentW(), 340.f), h = 38, gap = 7, y0 = 62;
            for (int i = 0; i < 2; ++i) it[i] = { (W - w) * 0.5f, y0 + i * (h + gap), w, h };
            return 2;
        }
        case SC_SETTINGS: {
            float w = 150, h = 18;
#if defined(__EMSCRIPTEN__) || RETRO_PLATFORM == RETRO_ANDROID
            it[0] = { (W - w) * 0.5f, 150, w, h }; // Open settings (the page's / the app's)
            it[1] = { (W - w) * 0.5f, 174, w, h }; // Back
            return 2;
#else
            it[0] = { (W - w) * 0.5f, 160, w, h }; // Back
            return 1;
#endif
        }
    }
    return 0;
}

// dialog buttons (vertical sheet for the slot menu, two side by side otherwise)
static int DialogButtons(TFItem *it, TFItem *box)
{
    float W = (float)SCREEN_XSIZE, H = (float)SCREEN_YSIZE;
    if (tfDialog == DLG_SLOTMENU) {
        float w = 200, h = 132;
        *box = { (W - w) * 0.5f, (H - h) * 0.5f, w, h };
        for (int i = 0; i < 4; ++i) it[i] = { box->x + 14, box->y + 34 + i * 23, w - 28, 19 };
        return 4;
    }
    float w = 260, h = 104;
    *box     = { (W - w) * 0.5f, (H - h) * 0.5f, w, h };
    float bw = (w - 14 * 2 - 8) * 0.5f;
    it[0]    = { box->x + 14, box->y + h - 30, bw, 19 };
    it[1]    = { box->x + 14 + bw + 8, box->y + h - 30, bw, 19 };
    return 2;
}

// ---- web: a canvas as sharp as the screen while the menus are up ----
// The page sizes the canvas with CSS; its backing store is the SDL window (SCREEN_XSIZE x 240 x WindowScale). While the menus are
// shown the backing store follows the CSS size x devicePixelRatio, so the UI layer is drawn at the real screen resolution; the
// game itself is unchanged (SDL scales its 424x240 picture into the logical size). The normal size comes back when a game starts.
static void WebCanvas(bool menu)
{
#ifdef __EMSCRIPTEN__
    int ww = 0, wh = 0;
    SDL_GetWindowSize(Engine.window, &ww, &wh);
    int nw = TF_ZoomBaseWidth() * Engine.windowScale, nh = SCREEN_YSIZE_BASE * Engine.windowScale; // #52: the unzoomed size
    int tw = nw, th = nh;
    if (menu) {
        double cw = EM_ASM_DOUBLE({ var c = Module.canvas; if (!c || !c.getBoundingClientRect) return 0; return c.getBoundingClientRect().width * (window.devicePixelRatio || 1); });
        double ch = EM_ASM_DOUBLE({ var c = Module.canvas; if (!c || !c.getBoundingClientRect) return 0; return c.getBoundingClientRect().height * (window.devicePixelRatio || 1); });
        if (cw > nw && ch > nh) {
            double k = fmin(fmin(2560.0 / cw, 1440.0 / ch), 1.0);
            tw = (int)(cw * k);
            th = (int)(ch * k);
        }
    }
    if (abs(tw - ww) > 2 || abs(th - wh) > 2) {
        SDL_SetWindowSize(Engine.window, tw, th);
        printf("TF: front end: canvas %dx%d\n", tw, th);
    }
#else
    (void)menu;
#endif
}

// ---- actions ----
static void GoScreen(int screen, int dir)
{
    tfFocusMem[tfScreen] = tfFocus;
    tfScreen             = screen;
    tfAnim               = 0;
    tfAnimDir            = dir;
    tfFocus              = dir < 0 ? tfFocusMem[screen] : 0;
    static const char *names[] = { "title", "slots", "mode", "extras", "settings" };
    static const char *purpose[] = { "new", "load", "change" };
    printf("TF: front end: screen %s (%s)\n", names[screen], purpose[tfPurpose]);
}

static void OpenDialog(int d, int focus)
{
    tfDialog   = d;
    tfDlgFocus = focus;
    tfDlgAnim  = 0;
}

static void PlayMenuMusic()
{
    char jp[] = "JP/SpecialStage.ogg", us[] = "US/SpecialStage.ogg"; // the 2011 main menu's music
    SetMusicTrack(jp, 0, true, 0);
    SetMusicTrack(us, 1, true, 270972);
    int st = GetGlobalVariableByName("Options.Soundtrack");
    PlayMusic(st == 1 ? 1 : 0);
}

static void NotifyClassic()
{
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.tfClassic) Module.tfClassic($0); }, tfClassicMenus ? 1 : 0);
#endif
#if RETRO_PLATFORM == RETRO_ANDROID
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject act = (jobject)SDL_AndroidGetActivity();
    if (env && act) {
        jclass cls = env->GetObjectClass(act);
        jmethodID m = env->GetMethodID(cls, "tfSetClassicMenus", "(Z)V");
        if (m)
            env->CallVoidMethod(act, m, (jboolean)tfClassicMenus);
        else
            env->ExceptionClear();
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(act);
    }
#endif
}

static void OpenPlatformSettings()
{
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (window.tfSettings) window.tfSettings(true); });
#endif
#if RETRO_PLATFORM == RETRO_ANDROID
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject act = (jobject)SDL_AndroidGetActivity();
    if (env && act) {
        jclass cls = env->GetObjectClass(act);
        jmethodID m = env->GetMethodID(cls, "tfOpenSettings", "()V");
        if (m)
            env->CallVoidMethod(act, m);
        else
            env->ExceptionClear();
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(act);
    }
#endif
}

// the original Sega logo -> opening video -> 2011 title and menus, once (until a zone loads)
static void RunOriginalFlow()
{
    WebCanvas(false);
    tfFrontActive = false;
    tfFrontBypass = true;
    StopMusic();
    activeStageList   = STAGELIST_PRESENTATION;
    stageListPosition = 0;
    stageMode         = STAGEMODE_LOAD;
    Engine.gameMode   = ENGINE_MAINGAME;
    printf("TF: front end: original title and menus\n");
}

// the state the menus set before the first stage of a game (Menu/LoadSaveMenu.txt, Title/Select.txt), then LoadStage
static void StartGame(int slot, bool fresh, int mode, const char *folder = NULL, int player = 0)
{
    if (!tfSideRead)
        SideRead();
    int *r = SlotRAM(slot);
    if (fresh) {
        r[0] = player == 1 ? 1 : 0; // Sonic, or Tails (the app offers him once the game was finished)
        r[1] = 3;     // lives
        r[2] = 0;     // score
        r[3] = 1;     // stage list position + 1: Palmtree Panic 1 Present
        r[4] = 0;     // time stones
        r[5] = 0;     // special stage position
        r[6] = 50000; // score bonus (next extra life)
        r[7] = 0;     // Metal Sonic projectors / Good Future list
        tfSide[slot].mode     = mode;
        tfSide[slot].noBoss   = tfNoBossNew;   // #73: a new game starts with the rules the launch asked for (settings.ini / env / the app)
        tfSide[slot].noFlightAssist = tfNoFlightAssistNew;
        tfSide[slot].done     = 0;
        tfSide[slot].playSecs = 0;
        tfSide[slot].period   = 0;
        tfSide[slot].saved    = (long long)time(NULL);
        tfOwnWrite            = true;
        WriteSaveRAMData();
        tfOwnWrite = false;
    }
    else if (tfSide[slot].mode < 0) {
        tfSide[slot].mode = mode; // a save from the original menus: locked to the mode it is first played in here
    }
    tfLastSlot = slot;
    SideWrite();

    TF_TransCancel();
    TF_SetGameMode(tfSide[slot].mode, false);
    TF_SetRules(tfSide[slot].noBoss != 0, tfSide[slot].noFlightAssist != 0, false);

    SetGlobalVariableByName("Options.GameMode", 1); // MODE_SAVEGAME
    SetGlobalVariableByName("Options.SaveSlot", slot - 1);
    SetGlobalVariableByName("Player.Lives", r[1]);
    SetGlobalVariableByName("Player.Score", r[2]);
    SetGlobalVariableByName("Player.ScoreBonus", r[6]);
    int gfl = r[7] & 0xFFFF;
    SetGlobalVariableByName("Good_Future_List", gfl);
    SetGlobalVariableByName("Good_Future", 0);
    SetGlobalVariableByName("MetalSonic_List", (r[7] >> 16) & 0xFFFF);
    SetGlobalVariableByName("Transporter_Destroyed", 0);
    SetGlobalVariableByName("MetalSonic_Destroyed", 0);
    SetGlobalVariableByName("SpecialStage.TimeStones", r[4]);
    SetGlobalVariableByName("SpecialStage.ListPos", r[5]);
    SetGlobalVariableByName("LampPost.Check", 0);
    SetGlobalVariableByName("Warp.XPos", 0);
    int list = STAGELIST_REGULAR, pos = r[3] - 1;
    if (pos < 0) {
        pos = 0;
        SetGlobalVariableByName("Player.Lives", 3);
        SetGlobalVariableByName("Player.Score", 0);
    }
    int zonePos = pos;
    if (pos >= 80) { // a special stage first, then that zone
        zonePos = pos - 80;
        SetGlobalVariableByName("SpecialStage.NextZone", zonePos);
        list = STAGELIST_SPECIAL;
        pos  = r[5];
    }
    if (zonePos >= 70) // the ending was reached: replay Metallic Madness 3
        zonePos = pos = 68;
    if (folder && *folder) { // a level select (native front): that act of the regular list, with the slot's lives, stones and Good Futures
        for (int s = 0; s < stageListCount[STAGELIST_REGULAR]; ++s)
            if (!strcasecmp(stageList[STAGELIST_REGULAR][s].folder, folder)) {
                list    = STAGELIST_REGULAR;
                zonePos = pos = s;
                if (fresh) { // a new game from that act: the slot continues there too
                    r[3]       = s + 1;
                    tfOwnWrite = true;
                    WriteSaveRAMData();
                    tfOwnWrite = false;
                }
                break;
            }
    }
    if (TF_SinglePeriod(tfGameMode) && zonePos < 70) { // #74, #79: the save keeps the vanilla Present position, a single-period mode plays that act in its period
        zonePos = TF_PeriodStage(zonePos, TF_ModePeriod(tfGameMode));
        if (list == STAGELIST_SPECIAL)
            SetGlobalVariableByName("SpecialStage.NextZone", zonePos);
        else
            pos = zonePos;
    }
    int gfc = 0;
    if ((zonePos % 10) >> 2 == 1) // act 2: act 1's Good Future counts towards act 3's
        gfc = (gfl >> ((zonePos / 10) << 1)) & 1;
    SetGlobalVariableByName("Good_Future_Count", gfc);
    playerListPos = r[0] >= 0 && r[0] < 4 ? r[0] : 0;
    SetGlobalVariableByName("Stage.PlayerListPos", playerListPos);
    if (list == STAGELIST_SPECIAL && (pos < 0 || pos >= stageListCount[list]))
        pos = 0;
    if (pos >= stageListCount[list])
        pos = 0;

    WebCanvas(false);
    tfActiveSlot      = slot;
    tfPlayFrames      = 0;
    tfFrontActive     = false;
    tfFrontBypass     = false;
    StopMusic();
    activeStageList   = list;
    stageListPosition = pos;
    stageMode         = STAGEMODE_LOAD;
    Engine.gameMode   = ENGINE_MAINGAME;
    Engine.highResMode = false;
    printf("TF: front end: %s slot %d, mode %s -> stage list %d position %d (%s)\n", fresh ? "new game in" : "continue", slot,
           TF_GameModeName(tfSide[slot].mode), list, pos, stageList[list][pos].folder);
}

static void BeginStart(int slot, bool fresh, int mode)
{
    tfStartSlot  = slot;
    tfStartFresh = fresh;
    tfStartMode  = mode;
    tfStarting   = 14;
    tfDialog     = DLG_NONE;
    Sfx(SFX_SELECT);
}

static void DeleteSlot(int slot)
{
    int *r = SlotRAM(slot);
    r[0] = 0;
    r[1] = 3;
    for (int i = 2; i < 8; ++i) r[i] = 0;
    tfSide[slot].mode     = -1;
    tfSide[slot].noBoss   = 0;
    tfSide[slot].noFlightAssist = 0;
    tfSide[slot].done     = 0;
    tfSide[slot].playSecs = 0;
    tfSide[slot].period   = 0;
    tfSide[slot].saved    = 0;
    if (tfLastSlot == slot)
        tfLastSlot = 0;
    tfOwnWrite = true;
    WriteSaveRAMData();
    tfOwnWrite = false;
    SideWrite();
    printf("TF: front end: slot %d deleted\n", slot);
}

static int DefaultMode()
{
    // the mode picked on the web front screen, the Android settings page or settings.ini (GameMode), offered first for a new game
    for (int i = 0; i < TF_MODE_CARDS; ++i)
        if (tfModeOrder[i] == tfGameMode)
            return i;
    return 0;
}

static void Activate(int idx)
{
    switch (tfScreen) {
        case SC_TITLE: {
            int ids[8];
            int n = TitleEntries(ids);
            if (idx < 0 || idx >= n)
                return;
            switch (ids[idx]) {
                case T_CONTINUE: BeginStart(tfLastSlot, false, tfGameMode); break;
                case T_NEW:
                    Sfx(SFX_SELECT);
                    tfPurpose = P_NEW;
                    GoScreen(SC_SLOTS, 1);
                    for (int s = 1; s <= TF_SLOTS; ++s) // focus the first empty slot
                        if (!SlotUsed(s)) {
                            tfFocus = s - 1;
                            break;
                        }
                    break;
                case T_LOAD:
                    Sfx(SFX_SELECT);
                    tfPurpose = P_LOAD;
                    GoScreen(SC_SLOTS, 1);
                    tfFocus = SlotUsed(tfLastSlot) ? tfLastSlot - 1 : 0;
                    break;
                case T_SETTINGS:
                    Sfx(SFX_SELECT);
                    GoScreen(SC_SETTINGS, 1);
                    break;
                case T_EXTRAS:
                    Sfx(SFX_SELECT);
                    GoScreen(SC_EXTRAS, 1);
                    break;
                case T_QUIT: Engine.gameMode = ENGINE_EXITGAME; break;
            }
            break;
        }
        case SC_SLOTS: {
            int slot  = idx + 1;
            tfSlotSel = slot;
            if (tfPurpose == P_NEW) {
                if (SlotUsed(slot)) {
                    Sfx(SFX_SELECT);
                    OpenDialog(DLG_OVERWRITE, 0);
                }
                else {
                    Sfx(SFX_SELECT);
                    GoScreen(SC_MODE, 1);
                    tfFocus = DefaultMode();
                }
            }
            else {
                Sfx(SFX_SELECT);
                if (SlotUsed(slot)) {
                    OpenDialog(DLG_SLOTMENU, 0);
                }
                else { // empty slot in Load game: start a new game there
                    tfPurpose = P_NEW;
                    GoScreen(SC_MODE, 1);
                    tfFocus = DefaultMode();
                }
            }
            break;
        }
        case SC_MODE: {
            int mode = tfModeOrder[idx % TF_MODE_CARDS];
            if (tfPurpose == P_CHANGE) {
                if (mode == tfSide[tfSlotSel].mode) {
                    Sfx(SFX_MOVE);
                    tfPurpose = P_LOAD;
                    GoScreen(SC_SLOTS, -1);
                    return;
                }
                tfModeSel = mode;
                Sfx(SFX_SELECT);
                OpenDialog(DLG_CHANGEMODE, 0);
            }
            else {
                BeginStart(tfSlotSel, true, mode);
            }
            break;
        }
        case SC_EXTRAS:
            if (idx == 0) {
                Sfx(SFX_SELECT);
                RunOriginalFlow();
            }
            else {
                Sfx(SFX_SELECT);
                if (!tfClassicMenus)
                    OpenDialog(DLG_CLASSIC, 0);
            }
            break;
        case SC_SETTINGS: {
            TFItem it[4];
            int n = Layout(SC_SETTINGS, it);
            if (n == 2 && idx == 0) {
                Sfx(SFX_SELECT);
                OpenPlatformSettings();
            }
            else {
                Sfx(SFX_MOVE);
                GoScreen(SC_TITLE, -1);
            }
            break;
        }
    }
}

static void Back()
{
    if (tfDialog) {
        Sfx(SFX_MOVE);
        tfDialog = DLG_NONE;
        return;
    }
    switch (tfScreen) {
        case SC_TITLE: break;
        case SC_SLOTS:
            Sfx(SFX_MOVE);
            GoScreen(SC_TITLE, -1);
            break;
        case SC_MODE:
            Sfx(SFX_MOVE);
            if (tfPurpose == P_CHANGE)
                tfPurpose = P_LOAD;
            GoScreen(SC_SLOTS, -1);
            tfFocus = tfSlotSel - 1;
            break;
        default:
            Sfx(SFX_MOVE);
            GoScreen(SC_TITLE, -1);
            break;
    }
}

static void DialogActivate(int idx)
{
    int d = tfDialog;
    switch (d) {
        case DLG_SLOTMENU:
            if (idx == 0) {
                BeginStart(tfSlotSel, false, tfGameMode);
            }
            else if (idx == 1) {
                Sfx(SFX_SELECT);
                tfDialog  = DLG_NONE;
                tfPurpose = P_CHANGE;
                GoScreen(SC_MODE, 1);
                tfFocus = 0;
                for (int i = 0; i < TF_MODE_CARDS; ++i)
                    if (tfModeOrder[i] == tfSide[tfSlotSel].mode)
                        tfFocus = i;
            }
            else if (idx == 2) {
                Sfx(SFX_SELECT);
                OpenDialog(DLG_DELETE, 0);
            }
            else {
                Sfx(SFX_MOVE);
                tfDialog = DLG_NONE;
            }
            break;
        case DLG_OVERWRITE:
            if (idx == 1) {
                Sfx(SFX_SELECT);
                tfDialog = DLG_NONE;
                GoScreen(SC_MODE, 1);
                tfFocus = DefaultMode();
            }
            else {
                Sfx(SFX_MOVE);
                tfDialog = DLG_NONE;
            }
            break;
        case DLG_DELETE:
            if (idx == 1) {
                Sfx(SFX_SELECT);
                DeleteSlot(tfSlotSel);
            }
            else
                Sfx(SFX_MOVE);
            tfDialog = DLG_NONE;
            break;
        case DLG_CHANGEMODE:
            if (idx == 1) {
                Sfx(SFX_SELECT);
                tfSide[tfSlotSel].mode = tfModeSel;
                SideWrite();
                printf("TF: front end: slot %d is now %s\n", tfSlotSel, TF_GameModeName(tfModeSel));
                tfDialog  = DLG_NONE;
                tfPurpose = P_LOAD;
                GoScreen(SC_SLOTS, -1);
                tfFocus = tfSlotSel - 1;
            }
            else {
                Sfx(SFX_MOVE);
                tfDialog = DLG_NONE;
            }
            break;
        case DLG_CLASSIC:
            tfDialog = DLG_NONE;
            if (idx == 1) {
                Sfx(SFX_SELECT);
                tfClassicMenus = tfClassicMenusCfg = true;
                NotifyClassic();
                WriteSettings();
                RunOriginalFlow();
                tfFrontBypass = false; // classic menus from now on
            }
            else
                Sfx(SFX_MOVE);
            break;
    }
}

// ---- open / close ----
static void SlotDump();

// the original title's first object (Title/Sega.txt) reads the save file; it does not run when we skip it, so do it here
static void ReadSaves()
{
    if (tfSideRead)
        return;
    if (ReadSaveRAMData()) {
        if (controlMode >= 0)
            saveRAM[35] = controlMode;
    }
    TF_ApplySoundtrackAtStart();
    SetGlobalVariableByName("Options.Soundtrack", saveRAM[38]);
    SideRead();
}

void TF_FrontOpen()
{
    ReadSaves();
    if (tfActiveSlot) { // back from a game (game over, the end, quit from the pause menu)
        FlushPlayTime();
        SideWrite();
        tfActiveSlot = 0;
    }
    TF_TransCancel();
    StopAllSfx();
    tfFrontActive  = true;
    tfFrontBypass  = false;
    tfScreen       = SC_TITLE;
    tfFocus        = 0;
    tfDialog       = DLG_NONE;
    tfAnim         = 0;
    tfAnimDir      = 1;
    tfStarting     = 0;
    tfOpenFade     = 0;
    Engine.highResMode = false;
    fadeMode       = 0;
    // a fresh "game" state, as the original title leaves it (no save slot until one is picked)
    SetGlobalVariableByName("Options.GameMode", 0);
    SetGlobalVariableByName("Warp.XPos", 0);
    SetGlobalVariableByName("LampPost.Check", 0);
    PlayMenuMusic();
    printf("TF: front end open (slots used:");
    for (int s = 1; s <= TF_SLOTS; ++s)
        if (SlotUsed(s))
            printf(" %d", s);
    printf(", last %d)\n", tfLastSlot);
}

void TF_FrontClose()
{
    tfFrontActive = false;
}

// The Android Back key (TFAndroid.cpp, on the engine thread): in the front end it is the menus' back, and on the title itself it
// quits the app, as Back does on an app's first screen (not when a gamepad sent it: some send Back for their B button).
// Anywhere else (a stage, the original menus) it opens the app's settings.
void TF_FrontBackKey(bool mayQuit)
{
    if (!tfFrontActive) {
        OpenPlatformSettings();
        return;
    }
    if (tfStarting > 0)
        return;
    if (tfScreen == SC_TITLE && !tfDialog) {
        if (!mayQuit)
            return;
        printf("TF: front end: Back on the title, quitting\n");
        Engine.gameMode = ENGINE_EXITGAME;
        return;
    }
    tfEscPressed = true;
}

void TF_FrontLeave()
{
    if (tfActiveSlot) {
        FlushPlayTime();
        SideWrite();
        tfActiveSlot = 0;
    }
    if (tfFrontActive)
        WebCanvas(false);
    tfFrontActive = false;
    tfFrontBypass = false;
}

// ---- native front (see the top of the file) ----
static void NativeQuit(const char *why)
{
    if (tfActiveSlot) {
        FlushPlayTime();
        SideWrite();
        tfActiveSlot = 0;
    }
    StopMusic();
    printf("TF: native front: %s, quitting to the app\n", why);
    Engine.gameMode = ENGINE_EXITGAME;
}

static bool NativeBoot()
{
    char verb[16] = "", a[0x40] = "", b[0x40] = "", c[0x10] = "";
    int slot = 0;
    if (!strncasecmp(tfNativeStart, "video ", 6)) {
        // "video <name>": play videos/<name>.ogv from the game folder (the Steam release's endings), then back to the app
        char name[0x40];
        snprintf(name, sizeof(name), "%s", tfNativeStart + 6);
        tfNativeVideo = true;
        printf("TF: native front: video %s\n", name);
        PlayVideoFile(name); // missing file: nothing plays and the next load quits
        return true;
    }
    int n = sscanf(tfNativeStart, "%15s %d %63s %63s %15s", verb, &slot, a, b, c);
    if (n >= 1 && !strcasecmp(verb, "intro")) {
        tfNativeIntro = true;
        tfFrontBypass = true;
        printf("TF: native front: original intro\n");
        return false; // the presentation stage loads as it is
    }
    if (n < 1 || !verb[0]) {
        if (tfClassicMenus) {
            tfNativeClassic = true;
            printf("TF: native front: classic menus\n");
            return false; // the original menus, as with ClassicMenus anywhere
        }
        NativeQuit("nothing to start");
        return true;
    }
    ReadSaves();
    SlotDump();
    if (slot < 1 || slot > TF_SLOTS) {
        NativeQuit("bad NativeStart slot");
        return true;
    }
    bool isNew = !strcasecmp(verb, "new") || !strcasecmp(verb, "newlevel");
    bool level = !strcasecmp(verb, "level") || !strcasecmp(verb, "newlevel");
    if (!isNew && strcasecmp(verb, "continue") && !level) {
        NativeQuit("unknown NativeStart");
        return true;
    }
    int mode = tfGameMode;
    if (isNew) {
        mode = TF_GameModeFromName(a);
        if (mode < 0)
            mode = tfGameMode;
    }
    if (!isNew && !SlotUsed(slot)) {
        NativeQuit("NativeStart slot is empty");
        return true;
    }
    const char *folder = level ? (isNew ? b : a) : NULL;
    // a new game may name its character last: "new N <mode> tails", "newlevel N <mode> <folder> tails"
    const char *who = !strcasecmp(verb, "new") ? b : !strcasecmp(verb, "newlevel") ? c : "";
    StartGame(slot, isNew, mode, folder, isNew && !strcasecmp(who, "tails") ? 1 : 0);
    return true;
}

// the native front's part of TF_FrontInterceptLoad: true = the load was replaced (a game started, or the engine quits)
static bool NativeIntercept()
{
    if (!tfNativeBooted) {
        tfNativeBooted = true;
        return NativeBoot();
    }
    if (tfNativeVideo) {
        NativeQuit("end of the video");
        return true;
    }
    if (tfNativeIntro) { // the intro wants to go on (Press Start -> the menu, or the title demo): back to the app
        NativeQuit("end of the intro");
        return true;
    }
    // the classic menus stay the classic menus; a slot game ends at its way back to a title even with ClassicMenus on
    if (activeStageList != STAGELIST_PRESENTATION || tfNativeClassic || (stageListPosition != 0 && stageListPosition != 1))
        return false;
    NativeQuit("back to the title"); // game over, the pause menu's Exit, the end of the credits
    return true;
}

// From ProcessStage, STAGEMODE_LOAD: the original title / main menu is about to load. True = the front end took over.
bool TF_FrontInterceptLoad()
{
    if (tfNativeFront)
        return NativeIntercept();
    if (activeStageList != STAGELIST_PRESENTATION) {
        tfFrontBypass = false; // a zone (or special stage): the next return to the title comes back here
        return false;
    }
    if (tfClassicMenus || tfFrontBypass || (stageListPosition != 0 && stageListPosition != 1))
        return false;
    TF_FrontOpen();
    return true;
}

void TF_FrontInitSettings()
{
    if (const char *e = getenv("RSDK_TF_CLASSICMENUS"))
        tfClassicMenus = atoi(e) != 0 || !strcasecmp(e, "true");
    else
        tfClassicMenus = tfClassicMenusCfg;
    if (const char *e = getenv("RSDK_TF_NATIVEFRONT"))
        tfNativeFront = atoi(e) != 0 || !strcasecmp(e, "true");
    else
        tfNativeFront = tfNativeFrontCfg;
    const char *st = getenv("RSDK_TF_NATIVESTART");
    snprintf(tfNativeStart, sizeof(tfNativeStart), "%s", st ? st : tfNativeStartCfg);
    if (tfNativeFront)
        printf("TF: native front: NativeStart=\"%s\"%s\n", tfNativeStart, tfClassicMenus ? " (classic menus)" : "");
}

// RSDK_SLOT_DUMP=1: one line per slot as the slot cards see it, in the format of the Android app's SaveSlots.dump (a test
// compares the two, tests/check_native.sh)
static void SlotDump()
{
    const char *e = getenv("RSDK_SLOT_DUMP");
    if (!e || !atoi(e))
        return;
    printf("TF: slots last=%d\n", tfLastSlot);
    for (int s = 1; s <= TF_SLOTS; ++s) {
        TFSlotView v = SlotView(s);
        if (!v.used) {
            printf("TF: slot %d empty\n", s);
            continue;
        }
        char good[8];
        for (int z = 0; z < 7; ++z) good[z] = (char)('0' + v.goodZones[z]);
        good[7] = 0;
        printf("TF: slot %d zone=%d act=%d special=%d stones=%d bits=%d good=%s goodCount=%d lives=%d score=%d secs=%d mode=%s done=%d noboss=%d noflightassist=%d\n", s, v.zone,
               v.act, v.special ? 1 : 0, v.stones, v.stoneBits, good, v.goodCount, v.lives, v.score, v.secs,
               v.mode >= 0 ? TF_GameModeName(v.mode) : "none", tfSide[s].done || v.zone < 0 ? 1 : 0, v.noBoss, v.noFlightAssist);
    }
}

// ---- input ----
static int HitTest(float x, float y)
{
    TFItem it[16];
    if (tfDialog) {
        TFItem box;
        int n = DialogButtons(it, &box);
        for (int i = 0; i < n; ++i)
            if (x >= it[i].x && x < it[i].x + it[i].w && y >= it[i].y && y < it[i].y + it[i].h)
                return i;
        return x >= box.x && x < box.x + box.w && y >= box.y && y < box.y + box.h ? -2 : -3; // -3 = outside: closes
    }
    int n = Layout(tfScreen, it);
    for (int i = 0; i < n; ++i)
        if (x >= it[i].x && x < it[i].x + it[i].w && y >= it[i].y && y < it[i].y + it[i].h)
            return i;
    // the back arrow at the top left of the sub screens
    if (tfScreen != SC_TITLE && x < 40 && y < 30)
        return -4;
    return -1;
}

// SDL event hook (ProcessEvents): pointer and Esc. True = consumed.
bool TF_FrontEvent(SDL_Event *e)
{
    if (!tfFrontActive)
        return false;
    float gx = 0, gy = 0;
    bool ptr = false;
    switch (e->type) {
        case SDL_KEYDOWN:
            if (e->key.keysym.sym == SDLK_ESCAPE || e->key.keysym.sym == SDLK_BACKSPACE || e->key.keysym.sym == SDLK_AC_BACK) {
                if (e->key.keysym.sym == SDLK_ESCAPE && tfScreen == SC_TITLE && !tfDialog)
                    return false; // the title: Esc keeps its dev-menu meaning
                if (!e->key.repeat)
                    tfEscPressed = true;
                return true;
            }
            return false;
        case SDL_MOUSEMOTION:
            gx  = (float)e->motion.x;
            gy  = (float)e->motion.y;
            ptr = true;
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (e->button.button != SDL_BUTTON_LEFT)
                return false;
            gx  = (float)e->button.x;
            gy  = (float)e->button.y;
            ptr = true;
            break;
        default: return false;
    }
    if (!ptr)
        return false;
#if RETRO_USING_OPENGL
    { // window points -> drawable pixels -> the game view
        int ww = 1, wh = 1, dw = 1, dh = 1;
        SDL_GetWindowSize(Engine.window, &ww, &wh);
        SDL_GL_GetDrawableSize(Engine.window, &dw, &dh);
        float px = gx * dw / (float)ww, py = gy * dh / (float)wh;
        gx = viewWidth > 0 ? (px - viewOffsetX) * SCREEN_XSIZE / (float)viewWidth : px;
        gy = viewHeight > 0 ? (py - viewOffsetY) * SCREEN_YSIZE / (float)viewHeight : py;
    }
#endif
    // SDL_Renderer: SDL has already turned the coordinates into the logical (game) size
    if (e->type == SDL_MOUSEMOTION) {
        if (fabsf(gx - tfPtrX) > 0.5f || fabsf(gy - tfPtrY) > 0.5f)
            tfPtrMoved = true;
        tfPtrX = gx;
        tfPtrY = gy;
    }
    else if (e->type == SDL_MOUSEBUTTONDOWN) {
        tfPtrDown  = true;
        tfPtrDownX = tfPtrX = gx;
        tfPtrDownY = tfPtrY = gy;
        tfPtrMoved = true;
    }
    else {
        if (tfPtrDown && fabsf(gx - tfPtrDownX) < 12 && fabsf(gy - tfPtrDownY) < 12)
            tfPtrTap = true;
        tfPtrDown = false;
        tfPtrX    = gx;
        tfPtrY    = gy;
    }
    return false;
}

static void MoveFocus(int dx, int dy)
{
    if (tfDialog) {
        TFItem it[8], box;
        int n = DialogButtons(it, &box);
        int d = tfDialog == DLG_SLOTMENU ? dy : dx;
        if (!d)
            d = tfDialog == DLG_SLOTMENU ? dx : dy;
        int f = tfDlgFocus + d;
        if (f >= 0 && f < n) {
            tfDlgFocus = f;
            Sfx(SFX_MOVE);
        }
        return;
    }
    TFItem it[16];
    int n = Layout(tfScreen, it);
    int f = tfFocus;
    if (tfScreen == SC_SLOTS) {
        if (dx)
            f = (f & ~1) | ((f & 1) + dx >= 0 && (f & 1) + dx <= 1 ? (f & 1) + dx : f & 1);
        if (dy)
            f += dy * 2;
    }
    else {
        f += dy ? dy : 0;
    }
    if (tfScreen == SC_EXTRAS && dx && tfFocus == 1 && !tfDialog) { // left / right on the switch
        if ((dx > 0) != tfClassicMenus)
            Activate(1);
        return;
    }
    if (f >= 0 && f < n && f != tfFocus) {
        tfFocus = f;
        Sfx(SFX_MOVE);
    }
}

void TF_FrontUpdate()
{
    if (!tfFrontActive)
        return;
    ++tfFrameCount;
    ++tfAnim;
    ++tfDlgAnim;
    ++tfOpenFade;
    Engine.dimTimer = 0; // the menus never dim
    if (tfFrameCount % 20 == 1)
        WebCanvas(true);

    // clear the frame buffer behind the UI (it is covered, but the dim / fade code and screenshots read it)
    if (Engine.frameBuffer)
        for (int y = 0; y < SCREEN_YSIZE; ++y) {
            ushort *row = &Engine.frameBuffer[y * GFX_LINESIZE];
            for (int x = 0; x < SCREEN_XSIZE; ++x) row[x] = 0x0843;
        }

    if (tfStarting > 0) {
        if (--tfStarting == 0)
            StartGame(tfStartSlot, tfStartFresh, tfStartMode);
        tfEscPressed = tfPtrTap = false;
        return;
    }

    bool up = inputDevice[INPUT_UP].press, down = inputDevice[INPUT_DOWN].press;
    bool left = inputDevice[INPUT_LEFT].press, right = inputDevice[INPUT_RIGHT].press;
    bool ok   = inputDevice[INPUT_BUTTONA].press || inputDevice[INPUT_START].press;
    bool back = inputDevice[INPUT_BUTTONB].press || tfEscPressed;
#if RETRO_PLATFORM == RETRO_ANDROID
    { // the on-screen pad: B (the Future button) is back in the menus
        static int prevTouch = 0;
        int m = TF_TouchMask();
        if ((m & TF_TOUCH_FUTURE) && !(prevTouch & TF_TOUCH_FUTURE))
            back = true;
        prevTouch = m;
    }
#endif
    tfEscPressed = false;
    // key repeat for up / down / left / right
    int held = inputDevice[INPUT_UP].hold ? 0 : inputDevice[INPUT_DOWN].hold ? 1 : inputDevice[INPUT_LEFT].hold ? 2 : inputDevice[INPUT_RIGHT].hold ? 3 : -1;
    if (held >= 0 && held == tfHoldDir) {
        if (++tfHoldFrames > 22 && (tfHoldFrames - 22) % 6 == 0) {
            up    = held == 0;
            down  = held == 1;
            left  = held == 2;
            right = held == 3;
        }
    }
    else {
        tfHoldDir    = held;
        tfHoldFrames = 0;
    }

    // pointer: hover moves the focus, a tap activates
    if (tfPtrMoved || tfPtrTap) {
        int h = HitTest(tfPtrX, tfPtrY);
        if (h >= 0) {
            if (tfDialog)
                tfDlgFocus = h;
            else
                tfFocus = h;
        }
        if (tfPtrTap) {
            if (h >= 0)
                ok = true;
            else if (h == -3 || h == -4)
                back = true;
        }
        tfPtrMoved = false;
        tfPtrTap   = false;
    }

    if (back) {
        Back();
        return;
    }
    if (up)
        MoveFocus(0, -1);
    if (down)
        MoveFocus(0, 1);
    if (left)
        MoveFocus(-1, 0);
    if (right)
        MoveFocus(1, 0);
    if (ok) {
        if (tfDialog)
            DialogActivate(tfDlgFocus);
        else
            Activate(tfFocus);
    }
    // C: delete shortcut on a used slot in Load game
    if (inputDevice[INPUT_BUTTONC].press && !tfDialog && tfScreen == SC_SLOTS && tfPurpose == P_LOAD && SlotUsed(tfFocus + 1)) {
        tfSlotSel = tfFocus + 1;
        Sfx(SFX_SELECT);
        OpenDialog(DLG_DELETE, 0);
    }
}

// ---- drawing ----
static void DrawBackground(TFCanvas *c)
{
    float W = c->vw, H = c->vh;
    TFUI_VGradient(c, 0, 0, W, H, C_BG2, C_BG, 1);
    // a soft gold glow behind the logo and a blue one low on the other side
    TFUI_Glow(c, W * 0.5f, 52, W * 0.55f, 70, C_ACCENTD, 0.10f);
    TFUI_Glow(c, W * 0.82f, H + 10, W * 0.5f, 110, C_BLUE, 0.10f);
    // a few fixed stars
    unsigned seed = 0x9e3779b9u;
    for (int i = 0; i < 46; ++i) {
        seed = seed * 1664525u + 1013904223u;
        float x = (seed >> 8) % 10000 / 10000.f * W;
        seed = seed * 1664525u + 1013904223u;
        float y = (seed >> 8) % 10000 / 10000.f * H;
        seed = seed * 1664525u + 1013904223u;
        float r = 0.35f + ((seed >> 8) % 100) / 100.f * 0.5f;
        float tw = 0.5f + 0.5f * sinf(tfFrameCount * 0.03f + i * 1.7f);
        TFUI_Circle(c, x, y, r, C_INK, 0.10f + 0.22f * tw);
    }
}

static void DrawLogo(TFCanvas *c, float cy, float a)
{
    float W = c->vw;
    TFUI_Text(c, TF_FONT_BOLD, 7.5f, W * 0.5f, cy - 30, "SONIC CD", C_BLUE, a, TF_ALIGN_CENTER, 0.55f);
    TFUI_TextGrad(c, TF_FONT_LOGO, 38, W * 0.5f, cy + 4, "TIMEFLASH", TF_RGB(0xff, 0xec, 0x8c), C_ACCENT, C_ACCENTD, a, TF_ALIGN_CENTER, 0.01f);
    TFUI_HGradient(c, W * 0.5f - 90, cy + 10, 90, 1.2f, C_BLUE, C_ACCENT, 0, a);
    TFUI_HGradient(c, W * 0.5f, cy + 10, 90, 1.2f, C_ACCENT, C_BLUE, a, 0);
    TFUI_Text(c, TF_FONT_BODY, 7, W * 0.5f, cy + 22, "Instant time travel for Sonic CD", C_DIM, a, TF_ALIGN_CENTER);
}

// a button-like row: fill, focus ring
static void DrawButton(TFCanvas *c, const TFItem &it, const char *label, const char *sub, bool focus, bool primary, float a)
{
    float r = it.h * 0.5f;
    if (primary) {
        TFUI_RoundRect(c, it.x, it.y, it.w, it.h, r, focus ? TF_RGB(0xff, 0xd2, 0x55) : C_ACCENT, a);
        TFUI_Text(c, TF_FONT_BOLD, 8, it.x + it.w * 0.5f, it.y + it.h * 0.5f + 2.9f, label, C_ONACCENT, a, TF_ALIGN_CENTER);
    }
    else {
        TFUI_RoundRect(c, it.x, it.y, it.w, it.h, r, focus ? C_SURFACEHI : C_SURFACE, a * (focus ? 1 : 0.92f));
        TFUI_RoundRect(c, it.x, it.y, it.w, it.h, r, focus ? C_ACCENT : C_LINE, a, focus ? 1.0f : 0.6f);
        TFUI_Text(c, TF_FONT_BOLD, 8, it.x + it.w * 0.5f, it.y + it.h * 0.5f + 2.9f, label, focus ? C_INK : TFUI_Mix(C_INK, C_DIM, 0.3f), a,
                  TF_ALIGN_CENTER);
    }
    (void)sub;
}

static void DrawHeader(TFCanvas *c, const char *title, const char *sub, float a)
{
    float x = ContentX();
    TFUI_Text(c, TF_FONT_BOLD, 12, x + 16, 22, "\xE2\x86\x90", C_DIM, a); // left arrow (back)
    TFUI_Text(c, TF_FONT_BOLD, 11, x + 32, 22, title, C_INK, a);
    if (sub)
        TFUI_Text(c, TF_FONT_BODY, 6.5f, x + ContentW(), 21, sub, C_FAINT, a, TF_ALIGN_RIGHT);
}

static void DrawChip(TFCanvas *c, float xr, float y, const char *text, uint32_t col, float a)
{
    float w = TFUI_TextWidth(TF_FONT_BOLD, 5.6f, text, 0.04f) + 8;
    TFUI_RoundRect(c, xr - w, y, w, 9, 4.5f, col, a * 0.16f);
    TFUI_RoundRect(c, xr - w, y, w, 9, 4.5f, col, a * 0.55f, 0.5f);
    TFUI_Text(c, TF_FONT_BOLD, 5.6f, xr - w * 0.5f, y + 6.6f, text, col, a, TF_ALIGN_CENTER, 0.04f);
}

static void DrawSlotCard(TFCanvas *c, int slot, const TFItem &it, bool focus, float a)
{
    TFSlotView v = SlotView(slot);
    bool news    = tfPurpose == P_NEW;
    TFUI_RoundRect(c, it.x, it.y, it.w, it.h, 7, focus ? C_SURFACEHI : C_SURFACE, a);
    TFUI_RoundRect(c, it.x, it.y, it.w, it.h, 7, focus ? C_ACCENT : C_LINE, a, focus ? 1.0f : 0.6f);
    // slot number badge
    float bx = it.x + 11, by = it.y + 11;
    TFUI_Circle(c, bx, by, 6, v.used ? (focus ? C_ACCENT : C_LINE) : (focus ? C_LINE : C_SURFACEHI), a);
    char num[4];
    snprintf(num, sizeof(num), "%d", slot);
    TFUI_Text(c, TF_FONT_BOLD, 6.5f, bx, by + 2.4f, num, v.used && focus ? C_ONACCENT : C_INK, a, TF_ALIGN_CENTER);
    char t[0x60];
    SlotTitle(v, t, sizeof(t));
    if (!v.used) {
        TFUI_Text(c, TF_FONT_BOLD, 8, it.x + 21, it.y + 14, "Empty slot", focus ? C_INK : C_DIM, a);
        TFUI_Text(c, TF_FONT_BODY, 6.2f, it.x + 21, it.y + 27, news || focus ? "Start a new game here" : "No save yet", C_FAINT, a);
        return;
    }
    TFUI_Clip(c, it.x, it.y, it.w - 40, it.h);
    TFUI_Text(c, TF_FONT_BOLD, 8, it.x + 21, it.y + 14, t, C_INK, a);
    TFUI_ClipReset(c);
    DrawChip(c, it.x + it.w - 6, it.y + 5, ModeTitle(v.mode), v.mode >= 0 ? ModeColor(v.mode) : C_FAINT, a);
    if (v.noBoss || v.noFlightAssist) // #73: the slot's rules
        DrawChip(c, it.x + it.w - 6, it.y + 15, v.noBoss && v.noFlightAssist ? "NO BOSS, NO ASSIST" : v.noBoss ? "NO BOSS" : "NO FLIGHT ASSIST", C_ACCENT, a);
    // time stones (7) and how many
    float sx = it.x + 13, sy = it.y + 26;
    static const uint32_t stoneCol[7] = { TF_RGB(0x5d, 0xa8, 0xff), TF_RGB(0x6b, 0xe2, 0x9a), TF_RGB(0xff, 0xe0, 0x4d), TF_RGB(0xff, 0x8c, 0x1a),
                                          TF_RGB(0xff, 0x6b, 0x9a), TF_RGB(0xc8, 0x9c, 0xff), TF_RGB(0xe8, 0xec, 0xff) };
    for (int i = 0; i < 7; ++i) {
        bool got = (v.stoneBits >> i) & 1;
        if (got)
            TFUI_Circle(c, sx + i * 7.5f, sy, 2.7f, stoneCol[i], a);
        else
            TFUI_Circle(c, sx + i * 7.5f, sy, 2.5f, C_FAINT, a * 0.8f, 0.55f);
    }
    char cnt[0x10];
    snprintf(cnt, sizeof(cnt), "%d/7", v.stones);
    TFUI_Text(c, TF_FONT_BOLD, 6, sx + 7 * 7.5f, sy + 2.2f, cnt, v.stones ? C_INK : C_FAINT, a);
    // Good Future zones: one pip per zone, half = one act's machine destroyed, full = the zone's Good Future
    float px0 = it.x + it.w - 8 - 7 * 6.0f + 2;
    TFUI_Text(c, TF_FONT_BOLD, 5.2f, px0 - 4, sy + 1.9f, "GOOD FUTURE", C_FAINT, a, TF_ALIGN_RIGHT, 0.06f);
    for (int z = 0; z < 7; ++z) {
        float px = px0 + z * 6.0f;
        TFUI_RoundRect(c, px, sy - 2.25f, 4.5f, 4.5f, 1.2f, C_FAINT, a * 0.8f, 0.55f);
        if (v.goodZones[z] == 2)
            TFUI_RoundRect(c, px, sy - 2.25f, 4.5f, 4.5f, 1.2f, C_GOOD, a);
        else if (v.goodZones[z] == 1)
            TFUI_RoundRect(c, px, sy, 4.5f, 2.25f, 0.8f, C_GOOD, a * 0.85f);
    }
    // lives and score on the left, play time on the right
    char sc[0x20], tm[0x20], line[0x80];
    FormatScore(v.score, sc, sizeof(sc));
    FormatTime(v.secs, tm, sizeof(tm));
    snprintf(line, sizeof(line), "Lives %d  \xC2\xB7  Score %s", v.lives, sc);
    TFUI_Text(c, TF_FONT_BODY, 6.3f, it.x + 10, it.y + 39, line, C_DIM, a);
    snprintf(line, sizeof(line), "%s%s", v.special ? "Special stage next  \xC2\xB7  " : "", tm);
    TFUI_Text(c, TF_FONT_BODY, 6.3f, it.x + it.w - 8, it.y + 39, line, v.special ? C_BLUE : C_DIM, a, TF_ALIGN_RIGHT);
}

static void DrawTitle(TFCanvas *c, float a, float off)
{
    DrawLogo(c, 50 + off * 0.3f, a);
    TFItem it[8];
    int ids[8];
    int n = TitleEntries(ids);
    Layout(SC_TITLE, it);
    for (int i = 0; i < n; ++i) {
        TFItem b = it[i];
        b.y += off;
        const char *label = "";
        char cont[0x80];
        switch (ids[i]) {
            case T_CONTINUE: {
                TFSlotView v = SlotView(tfLastSlot);
                char t[0x60];
                SlotTitle(v, t, sizeof(t));
                snprintf(cont, sizeof(cont), "Continue  \xC2\xB7  %s", t);
                label = cont;
                break;
            }
            case T_NEW: label = "New game"; break;
            case T_LOAD: label = "Load game"; break;
            case T_SETTINGS: label = "Settings"; break;
            case T_EXTRAS: label = "Extras"; break;
            case T_QUIT: label = "Quit"; break;
        }
        DrawButton(c, b, label, NULL, tfFocus == i && !tfDialog, ids[i] == T_CONTINUE || (ids[i] == T_NEW && !HasContinue()), a);
    }
    TFUI_Text(c, TF_FONT_BODY, 5.8f, c->vw * 0.5f, c->vh - 7, "\xE2\x86\x91 \xE2\x86\x93  choose     A / Enter  select     B / Esc  back", C_FAINT,
              a * 0.9f, TF_ALIGN_CENTER);
}

static void DrawSlots(TFCanvas *c, float a, float off)
{
    char sub[0x40];
    int used = 0;
    for (int s = 1; s <= TF_SLOTS; ++s) used += SlotUsed(s);
    snprintf(sub, sizeof(sub), tfPurpose == P_LOAD ? "%d of 8 slots used  \xC2\xB7  C delete" : "%d of 8 slots used", used);
    DrawHeader(c, tfPurpose == P_NEW ? "New game  \xC2\xB7  pick a slot" : "Load game", sub, a);
    TFItem it[TF_SLOTS];
    Layout(SC_SLOTS, it);
    for (int i = 0; i < TF_SLOTS; ++i) {
        TFItem b = it[i];
        b.x += off;
        DrawSlotCard(c, i + 1, b, tfFocus == i && !tfDialog, a);
    }
}

static void DrawModes(TFCanvas *c, float a, float off)
{
    char sub[0x40];
    snprintf(sub, sizeof(sub), "Slot %d", tfSlotSel);
    DrawHeader(c, tfPurpose == P_CHANGE ? "Change mode" : "New game  \xC2\xB7  pick a mode", sub, a);
    if (tfPurpose == P_CHANGE)
        TFUI_Text(c, TF_FONT_BODY, 6.5f, c->vw * 0.5f, 40, "A save keeps its mode. Switching re-marks the slot.", C_DIM, a, TF_ALIGN_CENTER);
    else
        TFUI_Text(c, TF_FONT_BODY, 6.5f, c->vw * 0.5f, 40, "The save keeps this mode. It starts at Palmtree Panic 1.", C_DIM, a, TF_ALIGN_CENTER);
    TFItem it[TF_MODE_CARDS];
    Layout(SC_MODE, it);
    for (int i = 0; i < TF_MODE_CARDS; ++i) {
        TFItem b  = it[i];
        b.x += off;
        int m     = tfModeOrder[i];
        bool f    = tfFocus == i && !tfDialog;
        uint32_t col = ModeColor(m);
        TFUI_RoundRect(c, b.x, b.y, b.w, b.h, 8, f ? C_SURFACEHI : C_SURFACE, a);
        TFUI_RoundRect(c, b.x, b.y, b.w, b.h, 8, f ? col : C_LINE, a, f ? 1.0f : 0.6f);
        TFUI_RoundRect(c, b.x + 8, b.y + 5, 3, b.h - 10, 1.5f, col, a * (f ? 1 : 0.6f));
        TFUI_Text(c, TF_FONT_BOLD, 8, b.x + 18, b.y + 8.5f, ModeTitle(m), C_INK, a);
        char h[0x80];
        ModeHint(m, h, sizeof(h));
        TFUI_Text(c, TF_FONT_BODY, 5.8f, b.x + 18, b.y + 16, h, C_DIM, a);
        if (tfPurpose == P_CHANGE && tfSide[tfSlotSel].mode == m)
            DrawChip(c, b.x + b.w - 8, b.y + 5, "CURRENT", col, a);
    }
}

static void DrawSwitch(TFCanvas *c, float x, float y, bool on, float a)
{
    TFUI_RoundRect(c, x, y, 22, 12, 6, on ? C_ACCENT : C_SURFACEHI, a);
    TFUI_RoundRect(c, x, y, 22, 12, 6, on ? C_ACCENT : C_LINE, a, 0.6f);
    TFUI_Circle(c, on ? x + 16 : x + 6, y + 6, 4.4f, on ? C_ONACCENT : C_DIM, a);
}

static void DrawExtras(TFCanvas *c, float a, float off)
{
    DrawHeader(c, "Extras", NULL, a);
    TFItem it[2];
    Layout(SC_EXTRAS, it);
    const char *t[2] = { "Original intro", "Classic menus" };
    const char *s[2] = { "The Sega logo, the opening video and the 2011 title", "Boot into the original title and menus instead" };
    for (int i = 0; i < 2; ++i) {
        TFItem b = it[i];
        b.x += off;
        bool f = tfFocus == i && !tfDialog;
        TFUI_RoundRect(c, b.x, b.y, b.w, b.h, 8, f ? C_SURFACEHI : C_SURFACE, a);
        TFUI_RoundRect(c, b.x, b.y, b.w, b.h, 8, f ? C_ACCENT : C_LINE, a, f ? 1.0f : 0.6f);
        TFUI_Text(c, TF_FONT_BOLD, 9, b.x + 12, b.y + 16, t[i], C_INK, a);
        TFUI_Text(c, TF_FONT_BODY, 6.3f, b.x + 12, b.y + 28, s[i], C_DIM, a);
        if (i == 0)
            TFUI_Text(c, TF_FONT_BOLD, 10, b.x + b.w - 12, b.y + 22, "\xE2\x96\xB6", f ? C_ACCENT : C_FAINT, a, TF_ALIGN_RIGHT);
        else
            DrawSwitch(c, b.x + b.w - 34, b.y + 13, tfClassicMenus, a);
    }
}

static void DrawSettings(TFCanvas *c, float a, float off)
{
    DrawHeader(c, "Settings", NULL, a);
    float W = c->vw, cw = fminf(ContentW(), 340.f), x = (W - cw) * 0.5f + off;
    TFUI_RoundRect(c, x, 40, cw, 96, 9, C_SURFACE, a);
    TFUI_RoundRect(c, x, 40, cw, 96, 9, C_LINE, a, 0.6f);
    char lines[6][0x80];
    const char *msg;
#if defined(__EMSCRIPTEN__)
    msg = "The in-game settings pages come in the next update. Until then the page's settings panel has every option: mode, transition, "
          "camera, soundtrack, controls and the screen.";
#elif RETRO_PLATFORM == RETRO_ANDROID
    msg = "The in-game settings pages come in the next update. Until then the app's settings page has every option: mode, transition, "
          "camera, soundtrack, controls and the screen.";
#else
    msg = "The in-game settings pages come in the next update. Until then every option is in settings.ini in the game folder "
          "(the [TimeFlash] section has the TimeFlash ones), read when the game starts.";
#endif
    int n = TFUI_Wrap(TF_FONT_BODY, 7, msg, cw - 24, lines, 6);
    for (int i = 0; i < n; ++i) TFUI_Text(c, TF_FONT_BODY, 7, x + 12, 58 + i * 11, lines[i], C_DIM, a);
    char cur[0x80];
    snprintf(cur, sizeof(cur), "Default mode for new games: %s", ModeTitle(tfGameMode));
    TFUI_Text(c, TF_FONT_BOLD, 6.5f, x + 12, 58 + n * 11 + 4, cur, C_INK, a);
    TFItem it[4];
    int m = Layout(SC_SETTINGS, it);
    for (int i = 0; i < m; ++i) {
        TFItem b = it[i];
        b.x += off;
        DrawButton(c, b, m == 2 && i == 0 ? "Open settings" : "Back", NULL, tfFocus == i && !tfDialog, m == 2 && i == 0, a);
    }
}

static void DrawDialog(TFCanvas *c)
{
    float t = EaseOut(tfDlgAnim / 10.f);
    TFUI_Rect(c, 0, 0, c->vw, c->vh, TF_RGB(4, 5, 12), 0.62f * t);
    TFItem it[8], box;
    int n = DialogButtons(it, &box);
    float dy = (1 - t) * 10;
    box.y += dy;
    TFUI_RoundRect(c, box.x, box.y, box.w, box.h, 10, C_SURFACE, t);
    TFUI_RoundRect(c, box.x, box.y, box.w, box.h, 10, C_LINE, t, 0.6f);
    char title[0x80], body[0x100];
    const char *okLabel = "OK";
    bool danger         = false;
    TFSlotView v        = SlotView(tfSlotSel);
    char st[0x60];
    SlotTitle(v, st, sizeof(st));
    switch (tfDialog) {
        case DLG_OVERWRITE:
            snprintf(title, sizeof(title), "Overwrite slot %d?", tfSlotSel);
            snprintf(body, sizeof(body), "%s, %d time stone%s and %d Good Future%s will be lost.", st, v.stones, v.stones == 1 ? "" : "s", v.goodCount,
                     v.goodCount == 1 ? "" : "s");
            okLabel = "Overwrite";
            danger  = true;
            break;
        case DLG_DELETE:
            snprintf(title, sizeof(title), "Delete slot %d?", tfSlotSel);
            snprintf(body, sizeof(body), "%s, %d time stone%s and %d Good Future%s. This cannot be undone.", st, v.stones, v.stones == 1 ? "" : "s",
                     v.goodCount, v.goodCount == 1 ? "" : "s");
            okLabel = "Delete";
            danger  = true;
            break;
        case DLG_CHANGEMODE:
            snprintf(title, sizeof(title), "Switch slot %d to %s?", tfSlotSel, ModeTitle(tfModeSel));
            snprintf(body, sizeof(body), "This save is %s. From now on it plays as %s (you can switch back here).", ModeTitle(tfSide[tfSlotSel].mode),
                     ModeTitle(tfModeSel));
            okLabel = "Switch";
            break;
        case DLG_CLASSIC:
            snprintf(title, sizeof(title), "Use the classic menus?");
            snprintf(body, sizeof(body), "The game will boot into the original title and menus. To come back, turn Classic menus off in "
#if defined(__EMSCRIPTEN__)
                                         "the page's settings."
#elif RETRO_PLATFORM == RETRO_ANDROID
                                         "the app's settings."
#else
                                         "settings.ini (ClassicMenus=false)."
#endif
            );
            okLabel = "Use classic menus";
            break;
        case DLG_SLOTMENU: {
            snprintf(title, sizeof(title), "Slot %d  \xC2\xB7  %s", tfSlotSel, st);
            body[0] = 0;
            break;
        }
    }
    TFUI_Text(c, TF_FONT_BOLD, 9, box.x + 14, box.y + 20, title, C_INK, t);
    if (tfDialog == DLG_SLOTMENU) {
        const char *labels[4] = { "Continue", "Change mode", "Delete", "Cancel" };
        for (int i = 0; i < n; ++i) {
            TFItem b = it[i];
            b.y += dy;
            DrawButton(c, b, labels[i], NULL, tfDlgFocus == i, i == 0, t);
        }
        char m[0x40];
        snprintf(m, sizeof(m), "%s", ModeTitle(v.mode));
        DrawChip(c, box.x + box.w - 12, box.y + 12, m, v.mode >= 0 ? ModeColor(v.mode) : C_FAINT, t);
        return;
    }
    char lines[4][0x80];
    int ln = TFUI_Wrap(TF_FONT_BODY, 6.8f, body, box.w - 28, lines, 4);
    for (int i = 0; i < ln; ++i) TFUI_Text(c, TF_FONT_BODY, 6.8f, box.x + 14, box.y + 36 + i * 10, lines[i], C_DIM, t);
    for (int i = 0; i < 2; ++i) {
        TFItem b = it[i];
        b.y += dy;
        bool f = tfDlgFocus == i;
        if (i == 1 && danger) {
            TFUI_RoundRect(c, b.x, b.y, b.w, b.h, b.h * 0.5f, f ? C_BAD : TFUI_Mix(C_SURFACE, C_BAD, 0.25f), t);
            TFUI_RoundRect(c, b.x, b.y, b.w, b.h, b.h * 0.5f, C_BAD, t, 0.8f);
            TFUI_Text(c, TF_FONT_BOLD, 7.5f, b.x + b.w * 0.5f, b.y + b.h * 0.5f + 2.7f, okLabel, f ? TF_RGB(0x2a, 0x05, 0x05) : C_BAD, t, TF_ALIGN_CENTER);
        }
        else
            DrawButton(c, b, i == 0 ? "Cancel" : okLabel, NULL, f, i == 1 && f, t);
    }
}

void TF_FrontDraw(TFCanvas *c)
{
    DrawBackground(c);
    float t   = EaseOut(tfAnim / 14.f);
    float a   = t;
    float off = (1 - t) * 18 * tfAnimDir;
    switch (tfScreen) {
        case SC_TITLE: DrawTitle(c, a, tfAnimDir > 0 && tfOpenFade == tfAnim ? (1 - t) * 8 : off * 0.5f); break;
        case SC_SLOTS: DrawSlots(c, a, off); break;
        case SC_MODE: DrawModes(c, a, off); break;
        case SC_EXTRAS: DrawExtras(c, a, off); break;
        case SC_SETTINGS: DrawSettings(c, a, off); break;
    }
    if (tfDialog)
        DrawDialog(c);
    if (tfStarting > 0)
        TFUI_Rect(c, 0, 0, c->vw, c->vh, 0, 1 - tfStarting / 14.f);
    if (tfOpenFade < 16)
        TFUI_Rect(c, 0, 0, c->vw, c->vh, 0, 1 - tfOpenFade / 16.f);
}

#endif
