#include "RetroEngine.hpp"

#if !RETRO_USE_ORIGINAL_CODE

#include <stdlib.h>
#include <vector>
#include <algorithm>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

bool tfDebugSwap       = false;
bool tfDebugSwapConfig = false;
bool tfSwapOn          = false;
bool tfGameplay        = false;
int tfMode             = 0;
char tfModeCfg[0x20]   = "debug";
int tfRunFrames        = 204, tfRunFramesCfg = 204;
bool tfDashOnly        = false, tfDashOnlyCfg = false;
bool tfWarpTrans       = true, tfWarpTransCfg = true;
bool tfSwapPending     = false;
bool tfSwapLoading     = false;
int tfObjCont          = 2;
char tfObjContCfg[0x20] = "world";

static struct {
    int xScrollOffset, yScrollOffset, xScrollA, xScrollB, yScrollA, yScrollB, yScrollMove;
    int cameraShakeX, cameraShakeY, cameraAdjustY;
    int screenXPos, screenYPos, lookPos, trackScroll, controlLock;
    int frameCounter;
    int lw, lh, yb2, nyb2, xb2, water;
    bool hasWater; int waterObjY, newWater; // Tidal Tempest water object (Y of the entity) and Stage.NewWaterLevel
    int extraLife; // Ring.ExtraLife (next ring count that gives a life); StageSetup's startup resets it to 100
    int phys[10], airTimer, xvel, yvel, speed; byte inWater; bool waterEnt; int waterState, waterValues[4]; // Tidal Tempest underwater physics (#62)
    int mini, jumpOffset; // Metallic Madness shrink (#61): Mini_PlayerFlag (-1: no such global) and Player.JumpOffset (values[1])
    char folder[64];
} tfCarry;

static int FindGlobal(const char *name)
{
    for (int v = 0; v < globalVariablesCount; ++v)
        if (StrComp(name, globalVariableNames[v]))
            return v;
    return -1;
}

// Play mode names, in TFGameMode order. Rename here (and in the ini comments / web page) if the names change.
static const char *tfGameModeNames[TF_GM_COUNT] = { "original", "classic", "modern", "free", "rings", "future", "past", "present", "badfuture" };
bool tfNoBoss = false, tfNoFlightAssist = false, tfNoBossCfg = false, tfNoFlightAssistCfg = false, tfNoBossNew = false, tfNoFlightAssistNew = false;
int tfGameMode             = TF_GM_ORIGINAL;
char tfGameModeCfg[0x20]   = "";
int tfDebugKeysCfg         = -1;
int tfRingCost = 10, tfRingCostCfg = 10;
int tfModernRun = 90, tfModernRunCfg = 90;
// defaults (#27): keyboard A / S / D (SDL scancodes 4, 22, 7), gamepad X / Y / B (SDL_GameControllerButton 2, 3, 1) =
// Past / Present / Future, the same face buttons as the Android on-screen pad
int tfKeyMap[TF_BTN_COUNT] = { 4, 22, 7 };
int tfPadMap[TF_BTN_COUNT] = { 2, 3, 1 };
int tfRingsFuture          = 0;
char tfRingsFutureCfg[0x20] = "vanilla";
int tfSoundtrack = 0, tfSoundtrackCfg = 0;

const char *TF_GameModeName(int mode) { return mode >= 0 && mode < TF_GM_COUNT ? tfGameModeNames[mode] : "?"; }

int TF_GameModeFromName(const char *name)
{
    if (!name || !*name)
        return -1;
    for (int m = 0; m < TF_GM_COUNT; ++m)
        if (!strcasecmp(name, tfGameModeNames[m]))
            return m;
    // "debug" was the name of the original mode up to 0.9.9, "vanilla" an older alias
    if (!strcasecmp(name, "debug") || !strcasecmp(name, "vanilla"))
        return TF_GM_ORIGINAL;
    if (!strcasecmp(name, "goodfuture") || !strcasecmp(name, "good")) // #79: "future" (the beta name) is the Good Future
        return TF_GM_FUTURE;
    if (!strcasecmp(name, "bad"))
        return TF_GM_BADFUTURE;
    if (name[0] >= '0' && name[0] <= '9' && atoi(name) < TF_GM_COUNT)
        return atoi(name);
    return -1;
}

// the old Mode=debug|gameplay|both key (and RSDK_TF_MODE): gameplay = classic with the keys forced off, both = classic
// (keys as DebugKeys/DebugSwap say), debug = debug. Same behaviour as before #20.
static int TF_LegacyMode(const char *v, int *keys)
{
    if (!strcasecmp(v, "gameplay")) {
        *keys = 0;
        return TF_GM_CLASSIC;
    }
    if (!strcasecmp(v, "both"))
        return TF_GM_CLASSIC;
    int m = TF_GameModeFromName(v); // RSDK_TF_MODE=modern etc. also works
    return m >= 0 ? m : TF_GM_ORIGINAL;
}

static void TF_ApplyGameMode(int mode)
{
    tfGameMode = mode;
    tfGameplay = mode != TF_GM_ORIGINAL && !TF_SinglePeriod(mode); // single-period modes: posts are scenery, no travel at all (#74, #79)
    tfMode     = tfGameplay ? (tfDebugSwap ? 2 : 1) : 0;
}

void TF_InitSettings()
{
    const char *rl = getenv("RSDK_SWAP_RELOAD");
    if (rl && atoi(rl))
        tfSnapEnabled = false;
    // Play mode (#20). Precedence: env RSDK_TF_GAMEMODE, env RSDK_TF_MODE (old names), ini GameMode, ini Mode (old names).
    // Debug keys: env RSDK_TF_DEBUGKEYS wins; then the old Mode=gameplay forces them off; then env RSDK_DEBUG_SWAP,
    // ini DebugKeys, ini DebugSwap.
    int forcedKeys = -1;
    int mode       = TF_GameModeFromName(tfGameModeCfg);
    if (mode < 0)
        mode = TF_LegacyMode(tfModeCfg, &forcedKeys);
    if (const char *m = getenv("RSDK_TF_MODE")) {
        forcedKeys = -1;
        mode       = TF_LegacyMode(m, &forcedKeys);
    }
    if (const char *m = getenv("RSDK_TF_GAMEMODE")) {
        int gm = TF_GameModeFromName(m);
        if (gm >= 0) {
            mode       = gm;
            forcedKeys = -1;
        }
        else
            printf("TF: unknown RSDK_TF_GAMEMODE '%s'\n", m);
    }
    bool keys = tfDebugKeysCfg >= 0 ? tfDebugKeysCfg != 0 : tfDebugSwapConfig;
    if (const char *e = getenv("RSDK_DEBUG_SWAP"))
        keys = atoi(e) != 0;
    if (forcedKeys >= 0)
        keys = forcedKeys != 0;
    if (const char *e = getenv("RSDK_TF_DEBUGKEYS"))
        keys = atoi(e) != 0;
    tfDebugSwap   = keys;
    tfRunFrames   = tfRunFramesCfg;
    tfNoBoss      = tfNoBossCfg;
    tfNoFlightAssist    = tfNoFlightAssistCfg;
    if (const char *nb = getenv("RSDK_TF_NOBOSS"))
        tfNoBoss = atoi(nb) != 0 || !strcasecmp(nb, "true");
    if (const char *nf = getenv("RSDK_TF_NOFLIGHTASSIST"))
        tfNoFlightAssist = atoi(nf) != 0 || !strcasecmp(nf, "true");
    tfNoBossNew   = tfNoBoss;
    tfNoFlightAssistNew = tfNoFlightAssist;
    if (tfNoBoss || tfNoFlightAssist)
        printf("TF: rules: no boss %s, sidekick flight assist %s\n", tfNoBoss ? "on" : "off", tfNoFlightAssist ? "off" : "on");
    tfDashOnly    = tfDashOnlyCfg;
    tfWarpTrans   = tfWarpTransCfg;
    tfRingCost    = tfRingCostCfg;
    tfModernRun   = tfModernRunCfg;
    const char *e = getenv("RSDK_TF_RUNFRAMES");
    if (e && atoi(e) > 0)
        tfRunFrames = atoi(e);
    e = getenv("RSDK_TF_DASHONLY");
    if (e)
        tfDashOnly = atoi(e) != 0;
    e = getenv("RSDK_TF_WARPTRANS");
    if (e)
        tfWarpTrans = atoi(e) != 0;
    if ((e = getenv("RSDK_TF_RINGCOST")))
        tfRingCost = atoi(e);
    if ((e = getenv("RSDK_TF_MODERNRUN")) && atoi(e) > 0)
        tfModernRun = atoi(e);
    if (tfRunFrames < 10)
        tfRunFrames = 10;
    if (tfRunFrames > 1000)
        tfRunFrames = 1000;
    if (tfModernRun < 10)
        tfModernRun = 10;
    if (tfModernRun > 1000)
        tfModernRun = 1000;
    if (tfRingCost < 0)
        tfRingCost = 0;
    if (tfRingCost > 999)
        tfRingCost = 999;
    {
        const char *rf = getenv("RSDK_TF_RINGSFUTURE");
        if (!rf || !*rf)
            rf = tfRingsFutureCfg;
        tfRingsFuture = !strcasecmp(rf, "good") || !strcmp(rf, "1") ? 1 : !strcasecmp(rf, "toggle") || !strcmp(rf, "2") ? 2 : 0;
    }
    tfSoundtrack = tfSoundtrackCfg;
    if ((e = getenv("RSDK_SOUNDTRACK")) && *e) // test aid (also used before #28): jp|us|save
        tfSoundtrack = !strcasecmp(e, "us") || !strcmp(e, "1") ? 1 : !strcasecmp(e, "save") || !strcmp(e, "-1") ? -1 : 0;
    TF_ApplyGameMode(mode);
    tfSwapOn = tfDebugSwap || tfGameplay;
    printf("TF: game mode %s (debug keys %s)\n", TF_GameModeName(tfGameMode), tfDebugSwap ? "on" : "off");
    if (tfDebugSwap)
        printf("TF: debug swap enabled (F1-F4 = Present/Past/Good Future/Bad Future)\n");
    if (tfGameplay)
        printf("TF: gameplay warp enabled: mode=%s runframes=%d dashonly=%d transition=%d ringcost=%d modernrun=%d\n",
               tfMode == 1 ? "gameplay" : "both", tfRunFrames, tfDashOnly, tfWarpTrans, tfRingCost, tfModernRun);
    {
        const char *oc = getenv("RSDK_OBJ_CONT");
        const char *v  = oc ? oc : tfObjContCfg;
        tfObjCont      = (!strcasecmp(v, "off") || !strcmp(v, "0")) ? 0 : (!strcasecmp(v, "period") || !strcmp(v, "1")) ? 1 : 2;
        if (tfSwapOn)
            printf("TF: object continuity: %s\n", tfObjCont == 0 ? "off (pristine period on every swap)" : tfObjCont == 1 ? "period" : "world");
    }
    TF_TransInitSettings();
    TF_MusicInitSettings();
    TF_CameraInitSettings();
    TF_FastInitSettings(); // #32 / #33
    TF_ZoomInitSettings(); // #52
    TF_JumpSoundInitSettings(); // #60
}

// Script globals the player/post scripts read. Written at the start of every stage load (the globals are initialised from
// Game.xml at startup, so the engine values go in afterwards).
int TF_FindGlobal(const char *name) { return FindGlobal(name); }
static void TF_SetGlobal(const char *name, int v);

int TF_GetGlobal(const char *name)
{
    int id = FindGlobal(name);
    return id >= 0 ? globalVariables[id] : -1;
}

void TF_PushGlobals()
{
    TF_CameraStageLoad(); // #42: a normal load starts the Mania camera afresh, a swap keeps it
    struct { const char *n; int v; } g[] = {
        { "TimeFlash.Mode", tfMode },
        { "TimeFlash.GameMode", tfGameMode },
        { "TimeFlash.RingCost", tfRingCost },
        { "TimeFlash.ModernRun", tfModernRun },
        // time posts (all modes); the player script switches RunFrames/MinFrames/LateFrames to the Modern values while
        // a button-armed warp is charging (TimeFlash.Armed) and back to these afterwards
        { "TimeFlash.PostRun", tfGameplay ? tfRunFrames : 204 },
        { "TimeFlash.PostMin", tfGameplay ? tfRunFrames * 99 / 204 : 99 },
        { "TimeFlash.PostLate", (tfGameplay ? tfRunFrames : 204) + 16 },
        { "TimeFlash.RunFrames", tfGameplay ? tfRunFrames : 204 },
        { "TimeFlash.MinFrames", tfGameplay ? tfRunFrames * 99 / 204 : 99 },
        { "TimeFlash.LateFrames", (tfGameplay ? tfRunFrames : 204) + 16 },
        { "TimeFlash.DashOnly", tfGameplay && tfDashOnly },
        { "TimeFlash.RingsFuture", tfRingsFuture },
        { "TimeFlash.WarpTrans", tfWarpTrans },
        { "TimeFlash.NoBoss", tfNoBoss }, // #73
        { "TimeFlash.Period", TF_ModePeriod(tfGameMode) }, // #79: -1, or the one period played (0 Present, 1 Past, 2 Good, 3 Bad Future)
        { "TimeFlash.NoFlightAssist", tfNoFlightAssist },
        { "TimeFlash.Travel", tfGameMode >= TF_GM_MODERN && tfGameMode <= TF_GM_RINGS }, // the modes with the time travel HUD (not Future)
    };
    for (auto &e : g) {
        int id = FindGlobal(e.n);
        if (id >= 0)
            globalVariables[id] = e.v;
    }
    TF_FastPushGlobals(); // #32: TimeFlash.SkipEnd
    // a normal stage load (death, restart, next act) drops the play mode selection and the Modern credits; a swap keeps them
    if (!tfSwapLoading) {
        TF_SetGlobal("TimeFlash.Select", 0);
        TF_SetGlobal("TimeFlash.Armed", 0);
        TF_SetGlobal("TimeFlash.Cost", 0);
        TF_SetGlobal("TimeFlash.Spend", 0);
        TF_SetGlobal("TimeFlash.Credits", 0); // Modern credits belong to the act (death reloads the act, the posts come back)
        TF_SetGlobal("TimeFlash.Flash", 0);
        TF_SetGlobal("TimeFlash.FlashDir", 0);
    }
    // soundtrack setting (#28): the setting wins on every load (the title screen re-reads it from the save RAM, see
    // TF_ApplySoundtrackAtStart), Soundtrack=save leaves it to the game
    if (tfSoundtrack >= 0)
        TF_SetGlobal("Options.Soundtrack", tfSoundtrack);
}

// ---- soundtrack / spindash style (#28) ----
void TF_ApplySoundtrackAtStart()
{
    if (tfSoundtrack < 0)
        return;
    saveRAM[38] = tfSoundtrack; // Title/Sega.txt and the save menus copy Options.Soundtrack from here
    TF_SetGlobal("Options.Soundtrack", tfSoundtrack);
    printf("TF: soundtrack %s\n", tfSoundtrack ? "US" : "JP/EU");
}

void TF_MusicSoundtrackSwap(int st); // Audio.cpp

void TF_SetSoundtrack(int st)
{
    if (st < -1 || st > 1)
        return;
    tfSoundtrack = tfSoundtrackCfg = st;
    if (st < 0)
        return;
    saveRAM[38] = st; // in memory only: the game writes its save file at its own save points
    TF_SetGlobal("Options.Soundtrack", st);
    TF_MusicSoundtrackSwap(st);
    TF_Notice(st ? "SOUNDTRACK: US" : "SOUNDTRACK: JP");
}

void TF_SetSpindash(int cd)
{
    if (cd < 0 || cd > 1)
        return;
    controlMode = cd;
    saveRAM[35] = cd;
    TF_SetGlobal("Options.OriginalControls", cd);
    TF_SetGlobal("TimeFlash.Controls", 1); // the player script re-binds its spindash / peel out actions at once
    printf("TF: spindash style %s\n", cd ? "Sega CD" : "Sonic 2");
    TF_Notice(cd ? "SPINDASH: CLASSIC (SEGA CD)" : "SPINDASH: MODERN (SONIC 2)");
}


// ---- boss arena detection ----
// Boss objects are the ones whose script type name contains "Boss", "Eggman" or "Metal Sonic". A fight counts as active when
// one of them is within a screen (+256 px) of the camera. Used to refuse swaps (the swap script only applies it in act 3).
static bool TF_NameIsBoss(const char *n)
{
    char l[0x40];
    int i = 0;
    for (; n[i] && i < 0x3F; ++i)
        l[i] = (n[i] >= 'A' && n[i] <= 'Z') ? n[i] + 32 : n[i];
    l[i] = 0;
    return strstr(l, "boss") || strstr(l, "eggman") || strstr(l, "metal sonic");
}

static const char *TF_BossNear()
{
    int cx = xScrollOffset + SCREEN_CENTERX, cy = yScrollOffset + SCREEN_CENTERY;
    for (int e = 0; e < ENTITY_COUNT; ++e) {
        Entity &en = objectEntityList[e];
        if (en.type == 0 || !TF_NameIsBoss(typeNames[en.type]))
            continue;
        if (abs((en.XPos >> 16) - cx) < SCREEN_CENTERX + 256 && abs((en.YPos >> 16) - cy) < SCREEN_CENTERY + 256)
            return typeNames[en.type];
    }
    return NULL;
}

void TF_HotkeyRequest(int request, bool transition)
{
    // only while a stage is running normally
    if (Engine.gameMode != ENGINE_MAINGAME || stageMode != STAGEMODE_NORMAL)
        return;
    if (TF_SinglePeriod(tfGameMode)) // #74, #79: one period only, no travel
        return;
    tfTransWanted = transition;
    int tid = FindGlobal("TimeFlash.Transition");
    if (tid >= 0)
        globalVariables[tid] = transition;
    int id = FindGlobal("TimeFlash.Request");
    if (id >= 0)
        globalVariables[id] = request;
    int bid = FindGlobal("TimeFlash.Boss");
    if (bid >= 0) {
        const char *b      = TF_BossNear();
        globalVariables[bid] = b != NULL;
        if (b)
            printf("TF: boss object near the camera: %s\n", b);
    }
}

// ---- play modes: live switch (F5 / web), TimeFlash buttons (#20-#22) ----
static void TF_SetGlobal(const char *name, int v)
{
    int id = FindGlobal(name);
    if (id >= 0)
        globalVariables[id] = v;
}

void TF_SetGameMode(int mode, bool notify)
{
    if (mode < 0 || mode >= TF_GM_COUNT)
        return;
    // #36: a save slot keeps the mode it was started in; the live switches (F5, the web page, the Android settings page) do not
    // change it while one is played (Load game > Change mode does, after asking)
    if (notify && mode != tfGameMode && TF_FrontSlotActive()) {
        printf("TF: game mode %s kept: this save slot is locked to it\n", TF_GameModeName(tfGameMode));
        TF_Notice("MODE IS LOCKED FOR THIS SAVE");
#ifdef __EMSCRIPTEN__
        EM_ASM({ if (Module.tfMode) Module.tfMode(UTF8ToString($0)); }, TF_GameModeName(tfGameMode));
#endif
        return;
    }
    if (mode != tfGameMode) {
        TF_ApplyGameMode(mode);
        tfSwapOn = tfSwapOn || tfGameplay; // snapshots are built from the next act start (until then a warp reloads)
        // a selection or a button-armed warp belongs to the mode it was made in
        if (TF_GetGlobal("TimeFlash.Armed") > 0) {
            TF_SetGlobal("Warp.Destination", 0);
            TF_SetGlobal("Warp.Timer", 0);
        }
        TF_SetGlobal("TimeFlash.Armed", 0);
        TF_SetGlobal("TimeFlash.Select", 0);
        TF_PushGlobals();
    }
    printf("TF: game mode %s\n", TF_GameModeName(tfGameMode));
    if (notify) {
        char buf[0x40];
        static const char *hint[TF_GM_COUNT] = { "WARP CUTSCENE", "TIME POSTS", "POSTS ARE CREDITS", "ANY TIME", "RINGS PER TRAVEL", "GOOD FUTURE ONLY", "PAST ONLY", "PRESENT ONLY", "BAD FUTURE ONLY" };
        snprintf(buf, sizeof(buf), "MODE: %s", TF_GameModeName(tfGameMode));
        for (char *c = buf; *c; ++c)
            if (*c >= 'a' && *c <= 'z')
                *c -= 32;
        if (*hint[tfGameMode]) {
            strncat(buf, " - ", sizeof(buf) - strlen(buf) - 1);
            strncat(buf, hint[tfGameMode], sizeof(buf) - strlen(buf) - 1);
        }
        TF_Notice(buf);
    }
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.tfMode) Module.tfMode(UTF8ToString($0)); }, TF_GameModeName(tfGameMode));
#endif
}

// ---- rules (#73) ----
void TF_SetRules(bool noBoss, bool noFlightAssist, bool notify)
{
    // a save slot keeps the rules it was started with, like its mode (Load game > Rules changes them)
    if (notify && (noBoss != tfNoBoss || noFlightAssist != tfNoFlightAssist) && TF_FrontSlotActive()) {
        printf("TF: rules kept: this save slot is locked to them\n");
        TF_Notice("RULES ARE LOCKED FOR THIS SAVE");
        return;
    }
    tfNoBoss   = noBoss;
    tfNoFlightAssist = noFlightAssist;
    if (notify) { // a live change of the setting (web, harness); a slot start only plays with its own rules
        tfNoBossCfg   = tfNoBossNew   = noBoss;
        tfNoFlightAssistCfg = tfNoFlightAssistNew = noFlightAssist;
    }
    TF_SetGlobal("TimeFlash.NoBoss", tfNoBoss);
    TF_SetGlobal("TimeFlash.NoFlightAssist", tfNoFlightAssist);
    printf("TF: rules: no boss %s, sidekick flight assist %s\n", tfNoBoss ? "on" : "off", tfNoFlightAssist ? "off" : "on");
    if (notify)
        TF_Notice(tfNoBoss ? (tfNoFlightAssist ? "RULES: NO BOSS, NO ASSIST" : "RULES: NO BOSS") : tfNoFlightAssist ? "RULES: NO FLIGHT ASSIST" : "RULES: ALL OFF");
}

// a regular stage position -> the same act in one period. Acts 1 and 2 have all four (zone * 10 + 0..3, + 4 for act 2); act 3 has the Good
// (zone * 10 + 8) and the Bad Future (+ 9) only: Good and Bad Future ask for theirs, Past and Present keep the act 3 the game chose (vanilla:
// the Good one only when both machines of the zone were destroyed, else the Bad one)
int TF_PeriodStage(int pos, int period)
{
    if (pos < 0 || pos >= 70 || period < 0 || period > 3)
        return pos;
    int n = pos / 10 * 10, r = pos % 10;
    if (r < 4)
        return n + period;
    if (r < 8)
        return n + 4 + period;
    return period == 2 ? n + 8 : period == 3 ? n + 9 : pos;
}

int TF_FutureStage(int pos) { return TF_PeriodStage(pos, 2); }

void TF_RulesFromBits(int bits, bool notify) { TF_SetRules((bits & 1) != 0, (bits & 2) != 0, notify); }

void TF_CycleGameMode(int dir)
{
    // original -> classic -> modern -> free -> rings -> original (#70: Original is a mode like the others now)
    // (Future is picked with the mode cards / settings, not by the cycle key)
    const int n = TF_GM_FUTURE; // the single-period modes are picked, not cycled
    int m = (tfGameMode % n + (dir < 0 ? n - 1 : 1)) % n;
    TF_SetGameMode(m, true);
}

// Key-down events of the TimeFlash keys since the last engine step: a tap shorter than one frame (slow browser, low fps) is
// gone from the polled keyboard state by the time ProcessInput runs, so the event latches it.
static int tfKeyLatch = 0;
void TF_KeyLatch(int scancode)
{
    for (int b = 0; b < TF_BTN_COUNT; ++b)
        if (tfKeyMap[b] > 0 && tfKeyMap[b] == scancode)
            tfKeyLatch |= 1 << b;
}

void TF_ButtonsUpdate(bool past, bool present, bool future)
{
    static bool held[TF_BTN_COUNT];
    bool now[TF_BTN_COUNT] = { past, present, future };
    int press = 0;
    for (int b = 0; b < TF_BTN_COUNT; ++b) {
        if ((now[b] && !held[b]) || (tfKeyLatch & (1 << b)))
            press |= 1 << b;
        held[b] = now[b];
    }
    tfKeyLatch = 0;
    if (Engine.gameMode != ENGINE_MAINGAME || stageMode != STAGEMODE_NORMAL || TF_SinglePeriod(tfGameMode))
        press = 0;
    // written every engine step (not OR-ed): the player script reads and clears it in ObjectMain, a press nobody reads
    // (pause, menus) is dropped. Bits: 1 Past (X), 2 Present (Y), 4 Future (B)
    TF_SetGlobal("TimeFlash.Buttons", press);
    if (press) { // every press can travel now (#27)
        int bid = FindGlobal("TimeFlash.Boss");
        if (bid >= 0)
            globalVariables[bid] = TF_BossNear() != NULL;
    }
}

// #27: in Modern / Free / Rings, inside a zone stage that is running, the TimeFlash buttons are only TimeFlash buttons. RSDK
// maps A, B and C to jump and the default pad has B = button B and X = button C, so without this X and B would jump as well.
// Menus, the pause menu, special stages and the other modes keep the normal mapping (B = back etc.).
bool TF_ButtonsOwnFace()
{
    return tfGameMode >= TF_GM_MODERN && tfGameMode <= TF_GM_RINGS && Engine.gameMode == ENGINE_MAINGAME && stageMode == STAGEMODE_NORMAL
           && activeStageList == STAGELIST_REGULAR;
}

bool TF_PadOwned(int button)
{
    if (button < 0 || !TF_ButtonsOwnFace())
        return false;
    for (int b = 0; b < TF_BTN_COUNT; ++b)
        if (tfPadMap[b] == button)
            return true;
    return false;
}

bool TF_KeyOwned(int scancode)
{
    if (scancode <= 0 || !TF_ButtonsOwnFace())
        return false;
    for (int b = 0; b < TF_BTN_COUNT; ++b)
        if (tfKeyMap[b] == scancode)
            return true;
    return false;
}

// ---- on-screen notice: a few words in a built-in 5x7 pixel font (no game assets), SW renderer only ----
static char tfNoticeText[0x40];
static int tfNoticeTimer = 0;

void TF_Notice(const char *text)
{
    snprintf(tfNoticeText, sizeof(tfNoticeText), "%s", text);
    tfNoticeTimer = 120;
#if RETRO_USING_SDL2
    if (Engine.window) {
        char t[0x80];
        snprintf(t, sizeof(t), "TimeFlash - %s", text);
        SDL_SetWindowTitle(Engine.window, t);
    }
#endif
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.tfToast) Module.tfToast(UTF8ToString($0)); }, text);
#endif
}

static const unsigned char *TF_Glyph(char c)
{
    // 7 rows, 5 bits each (bit 4 = left column)
    static const unsigned char font[][7] = {
        { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 }, // A
        { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E }, // B
        { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E }, // C
        { 0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E }, // D
        { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F }, // E
        { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 }, // F
        { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F }, // G
        { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 }, // H
        { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E }, // I
        { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C }, // J
        { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 }, // K
        { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F }, // L
        { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 }, // M
        { 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 }, // N
        { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E }, // O
        { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 }, // P
        { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D }, // Q
        { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 }, // R
        { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E }, // S
        { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 }, // T
        { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E }, // U
        { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 }, // V
        { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A }, // W
        { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 }, // X
        { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 }, // Y
        { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F }, // Z
        { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E }, // 0
        { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E }, // 1
        { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F }, // 2
        { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E }, // 3
        { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 }, // 4
        { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E }, // 5
        { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E }, // 6
        { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 }, // 7
        { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E }, // 8
        { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C }, // 9
        { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00 }, // :
        { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 }, // -
        { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C }, // .
        { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x04, 0x08 }, // ,
    };
    if (c >= 'A' && c <= 'Z')
        return font[c - 'A'];
    if (c >= '0' && c <= '9')
        return font[26 + c - '0'];
    if (c == ':')
        return font[36];
    if (c == '-')
        return font[37];
    if (c == '.')
        return font[38];
    if (c == ',')
        return font[39];
    return NULL; // space and anything else: blank
}

void TF_NoticeDraw()
{
    if (tfNoticeTimer <= 0 || renderType != RENDER_SW || stageMode != STAGEMODE_NORMAL)
        return;
    --tfNoticeTimer;
    int len = (int)strlen(tfNoticeText);
    int w = len * 6 + 9, h = 15;
    int x0 = (SCREEN_XSIZE - w) / 2, y0 = 60;
    int a = tfNoticeTimer < 16 ? tfNoticeTimer * 12 : 192; // fade out in the last 16 frames
    DrawRectangle(x0, y0, w, h, 0x00, 0x00, 0x30, a);
    DrawRectangle(x0, y0, w, 1, 0xFF, 0xD0, 0x40, a);
    DrawRectangle(x0, y0 + h - 1, w, 1, 0xFF, 0xD0, 0x40, a);
    int ta = tfNoticeTimer < 16 ? tfNoticeTimer * 16 : 255;
    for (int i = 0; i < len; ++i) {
        const unsigned char *g = TF_Glyph(tfNoticeText[i]);
        if (!g)
            continue;
        for (int r = 0; r < 7; ++r)
            for (int c = 0; c < 5; ++c)
                if (g[r] & (0x10 >> c))
                    DrawRectangle(x0 + 5 + i * 6 + c, y0 + 4 + r, 1, 1, 0xFF, 0xFF, 0xFF, ta);
    }
}

static int tfGlobalsCopy[GLOBALVAR_COUNT];
static int tfFromPos = -1;

void TF_OnLoadStage()
{
    int id = FindGlobal("TimeFlash.Active");
    if (id >= 0 && globalVariables[id] != 0 && Engine.gameMode == ENGINE_MAINGAME) {
        tfSwapPending = true;
        // the script says whether this swap plays the visual transition (hotkeys write the same global)
        int tr = FindGlobal("TimeFlash.Transition");
        if (tr >= 0) {
            tfTransWanted = globalVariables[tr] != 0;
            globalVariables[tr] = 0;
        }
        // Keep every script global as the swap script left it (Warp.*, TimeFlash.*, Rec_*), so a swap that turns out to
        // have no safe landing spot can be rolled back to the exact pre-swap state (TF_FixSpawn / TF_RevertSwap).
        memcpy(tfGlobalsCopy, globalVariables, sizeof(int) * globalVariablesCount);
        int from = FindGlobal("TimeFlash.From");
        tfFromPos = from >= 0 ? globalVariables[from] : -1;
    }
}

// The Water object (Tidal Tempest) glides its Y towards the script global Stage.NewWaterLevel, and its startup resets both to
// the level's placement value. Carry both across a swap so the water does not jump to the start-of-stage level and slowly
// drift back; the new period's own level triggers still move it as usual.
static Entity *FindWaterEntity()
{
    for (int t = 1; t < OBJECT_COUNT; ++t)
        if (StrComp(typeNames[t], "Water")) {
            for (int e = 0; e < ENTITY_COUNT; ++e)
                if (objectEntityList[e].type == t)
                    return &objectEntityList[e];
            return NULL;
        }
    return NULL;
}

void TF_SaveCarryState()
{
    {
        Entity *w         = FindWaterEntity();
        int nw            = FindGlobal("Stage.NewWaterLevel");
        tfCarry.hasWater  = w && nw >= 0;
        tfCarry.waterObjY = w ? w->YPos : 0;
        tfCarry.newWater  = nw >= 0 ? globalVariables[nw] : 0;
        tfCarry.waterEnt  = w != NULL;
        if (w) {
            tfCarry.waterState = w->state;
            memcpy(tfCarry.waterValues, w->values, sizeof(tfCarry.waterValues));
        }
    }
    Player &p = playerList[0];
    {
        int ph[10] = { p.topSpeed, p.acceleration, p.deceleration, p.airAcceleration, p.airDeceleration,
                       p.gravityStrength, p.jumpStrength, p.jumpCap, p.rollingAcceleration, p.rollingDeceleration };
        memcpy(tfCarry.phys, ph, sizeof(ph));
        tfCarry.airTimer = TF_GetGlobal("Player.AirTimer"); // a script global, not Player.Timer
        tfCarry.inWater  = p.water;
        tfCarry.xvel     = p.XVelocity;
        tfCarry.yvel     = p.YVelocity;
        tfCarry.speed    = p.speed;
    }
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
    tfCarry.controlLock   = p.controlLock; // e.g. the 16-frame lock of a horizontal spring (#41)
    tfCarry.frameCounter  = frameCounter;
    tfCarry.lw = stageLayouts[0].xsize; tfCarry.lh = stageLayouts[0].ysize; tfCarry.yb2 = yBoundary2; tfCarry.nyb2 = newYBoundary2; tfCarry.xb2 = xBoundary2; tfCarry.water = waterLevel;
    tfCarry.extraLife = TF_GetGlobal("Ring.ExtraLife");
    tfCarry.mini       = TF_GetGlobal("Mini_PlayerFlag");
    tfCarry.jumpOffset = p.values[1];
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
    p.controlLock = tfCarry.controlLock;
    frameCounter  = tfCarry.frameCounter; // sub-second part of the stage timer
    // Without this every swap re-armed the 100-ring life: with 100+ rings, swap, collect one ring, 1-up, repeat (issue #9)
    int el = FindGlobal("Ring.ExtraLife");
    if (tfObjCont && el >= 0 && tfCarry.extraLife > 0)
        globalVariables[el] = tfCarry.extraLife;
    // Metallic Madness shrink laser (#61): the S G Laser startup clears Mini_PlayerFlag and the player script loads Sonic.Ani,
    // so after a swap he was full size again (stuck or crushed in the mini-only passages). Keep him small.
    int mf = FindGlobal("Mini_PlayerFlag");
    if (mf >= 0 && tfCarry.mini == 1 && globalVariables[mf] != 1) {
        globalVariables[mf] = 1;
        int type = objectEntityList[0].type;
        bool tails = playerListPos == 1; // PLAYER_TAILS_A
        AnimationFile *a = AddAnimationFile(tails ? "MiniTails.Ani" : "MiniSonic.Ani");
        if (a && type > 0) {
            objectScriptList[type].animFile = a;
            p.animationFile                 = a;
        }
        if (tails)
            objectEntityList[1].type = OBJ_TYPE_BLANKOBJECT; // Mini Tails's tails are in his own sprites
        p.values[1] = tfCarry.jumpOffset; // Player.JumpOffset (-1 when mini)
        printf("TF: carried the mini player size\n");
    }
    if (tfCarry.hasWater) {
        Entity *w = FindWaterEntity();
        int nw    = FindGlobal("Stage.NewWaterLevel");
        if (w && nw >= 0) {
            w->YPos            = tfCarry.waterObjY;
            globalVariables[nw] = tfCarry.newWater;
        }
        // #62: under water before the travel. The arrival gave him the land physics (player startup), and the Water object's
        // startup halved his speed again because he starts below the water line; its first update then took him for one just
        // jumping in (splash) and reset the air timer, so a travel gave fresh air (no drowning). Keep the underwater physics,
        // the speed, the air timer and the water object's countdown state as they were. If the new period's water is lower,
        // the Water object takes him out of it as usual; entering water by a travel is left to the Water startup.
        if (w && tfCarry.waterEnt && tfCarry.phys[5] != 0x3800) {
            const int *ph         = tfCarry.phys;
            p.topSpeed            = ph[0];
            p.acceleration        = ph[1];
            p.deceleration        = ph[2];
            p.airAcceleration     = ph[3];
            p.airDeceleration     = ph[4];
            p.gravityStrength     = ph[5];
            p.jumpStrength        = ph[6];
            p.jumpCap             = ph[7];
            p.rollingAcceleration = ph[8];
            p.rollingDeceleration = ph[9];
            p.XVelocity           = tfCarry.xvel;
            p.YVelocity           = tfCarry.yvel;
            p.speed               = tfCarry.speed;
            p.water               = tfCarry.inWater;
            int at = FindGlobal("Player.AirTimer");
            if (at >= 0)
                globalVariables[at] = tfCarry.airTimer;
            w->state = tfCarry.waterState;
            memcpy(w->values, tfCarry.waterValues, sizeof(tfCarry.waterValues));
        }
    }
}

// Roll back a swap whose landing spot is unsafe: put the script globals back and load the period we came from.
// Returns false if there is nothing to go back to.
bool TF_CanRevert() { return tfFromPos >= 0; }

void TF_RevertPrepare()
{
    memcpy(globalVariables, tfGlobalsCopy, sizeof(int) * globalVariablesCount);
    stageListPosition = tfFromPos;
    stageMode         = STAGEMODE_LOAD;
}

void TF_SetRefused()
{
    int id = FindGlobal("TimeFlash.Refused");
    if (id >= 0)
        globalVariables[id] = 1;
    // A refused swap keeps a time post armed: the reload of the old period reset Warp.Destination, so put the pre-swap value back.
    // Warp.Timer stays 0, the charge starts again as soon as he runs fast enough.
    // The same for the play mode state (#20-#22): a Modern button-armed warp stays armed, the Free / Modern selection stays.
    // (Free mode rings: the rollback load arrives back at TimeFlash.From and TimeFlash_Arrive does not charge them.)
    static const char *keep[] = { "Warp.Destination", "TimeFlash.Armed", "TimeFlash.Select" };
    for (const char *k : keep) {
        int d = FindGlobal(k);
        if (d >= 0)
            globalVariables[d] = tfGlobalsCopy[d];
    }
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
    if (!tfSwapOn)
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
    if (!tfSwapOn)
        return;
    tfFrameMs.push_back((float)(NowMs() - tfFrameT0));
    tfFrameSwap.push_back(tfFrameIsSwap);
}

void TF_FrameReport()
{
    if (!tfSwapOn || tfFrameMs.size() < 10)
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

// ---- solidity probing (spawn safety) ----
// True when pixel (x,y) of the live layout 0 is solid for the given collision plane. Out of the layout counts as empty here;
// callers check bounds separately. Top-only platforms are not solid (you can stand on them, which TF_Grounded handles).
static bool TF_SolidPx(int x, int y, int plane, bool topToo)
{
    if (x < 0 || y < 0 || x >= (stageLayouts[0].xsize << 7) || y >= (stageLayouts[0].ysize << 7))
        return false;
    int tile = (stageLayouts[0].tiles[(x >> 7) + ((y >> 7) << 8)] << 6) + ((x & 0x7F) >> 4) + (((y & 0x7F) >> 4) << 3);
    int fl   = tiles128x128.collisionFlags[plane][tile];
    if (fl == SOLID_NONE || (fl == SOLID_TOP && !topToo))
        return false;
    int dir = tiles128x128.direction[tile];
    int ti  = tiles128x128.tileIndex[tile];
    int col = ((dir & 1) ? 15 - (x & 15) : (x & 15)) + (ti << 4);
    int f   = collisionMasks[plane].floorMasks[col];
    if (f >= 0x40)
        return false;
    int row = (dir & 2) ? 15 - (y & 15) : (y & 15);
    return row >= f && row <= collisionMasks[plane].roofMasks[col];
}

static void TF_LayoutMap()
{
    // RSDK_LAYOUT_MAP=1: ASCII map of the layout, one char per 128x128 chunk (fraction of solid pixels sampled on a 16 px grid)
    const char *e = getenv("RSDK_LAYOUT_MAP");
    if (!e || !atoi(e))
        return;
    printf("TF: layout map %s %dx%d chunks ('.' empty, ':' <25%%, 'o' <60%%, '#' solid)\n", currentStageFolder, stageLayouts[0].xsize, stageLayouts[0].ysize);
    for (int cy = 0; cy < stageLayouts[0].ysize; ++cy) {
        char line[300];
        for (int cx = 0; cx < stageLayouts[0].xsize; ++cx) {
            int n = 0;
            for (int py = 0; py < 128; py += 16)
                for (int px = 0; px < 128; px += 16)
                    n += TF_SolidPx((cx << 7) + px + 8, (cy << 7) + py + 8, 0, true);
            line[cx] = n == 0 ? '.' : n < 16 ? ':' : n < 38 ? 'o' : '#';
        }
        line[stageLayouts[0].xsize] = 0;
        printf("TF: map %2d %s\n", cy, line);
    }
}


// ---- spawn safety ----
// After a swap the player keeps his absolute X/Y, but the target period's layout differs. This checks the landing spot in the
// freshly loaded layout and, if needed, moves him to the nearest safe one. Layout size mismatch: all periods of an act share
// their top-left origin (R11A's extra 8 chunk rows are an underground area below the shared 86x8 part), so positions are kept
// as they are (top aligned), then clamped into the target layout and boundaries, then searched vertically (up first) and sideways.
static bool TF_HitboxFree(int cx, int cy, const Hitbox &hb, int plane, int bx1, int bx2, int by1, int by2, bool needFloor = true)
{
    int x0 = cx + hb.left[0], x1 = cx + hb.right[0], y0 = cy + hb.top[0], y1 = cy + hb.bottom[0];
    if (x0 < bx1 || x1 >= bx2 || y0 < by1 || y1 >= by2)
        return false;
    // body must not overlap solid tiles (bottom 4 rows ignored so slopes under the feet are fine). The sides are inset by 2 px:
    // a player pushing a wall to his right has the wall's first solid pixel exactly at x + hitbox right (pushing left it sits
    // one px outside the hitbox), so the full box would count every right-hand wall push as "inside the wall" and the search
    // then climbed him to the top of the wall (#54). A px or two of side overlap is only contact; the engine's own wall
    // collision resolves it on the next frame.
    int ylim = y1 - 4, bx0 = x0 + (x1 - x0 > 8 ? 2 : 0), bxe = x1 - (x1 - x0 > 8 ? 2 : 0);
    for (int y = y0; y <= ylim; y += 4)
        for (int x = bx0; x <= bxe; x += (bxe - bx0 > 0 ? (bxe - bx0 + 1) / 2 : 1))
            if (TF_SolidPx(x, y, plane, true) || (y + 4 > ylim && TF_SolidPx(x, ylim, plane, true)))
                return false;
    // and there must be something to land on below (any solid, top-only platforms included), or he falls out of the level
    if (!needFloor)
        return true;
    for (int y = y1; y < by2; ++y)
        if (TF_SolidPx(cx, y, plane, true) || TF_SolidPx(x0, y, plane, true) || TF_SolidPx(x1, y, plane, true))
            return true;
    return false;
}

// Returns true if the player may stay (possibly moved), false if there is no safe spot.
bool TF_FixSpawn()
{
    Player &p = playerList[0];
    Hitbox hb = { { -8 }, { -20 }, { 8 }, { 19 } };
    if (p.animationFile && p.boundEntity) {
        int fr = animationList[p.animationFile->aniListOffset + p.boundEntity->animation].frameListOffset + p.boundEntity->frame;
        const Hitbox &h = hitboxList[animFrames[fr].hitboxID + p.animationFile->hitboxListOffset];
        if (h.right[0] > h.left[0] && h.bottom[0] > h.top[0])
            hb = h;
    }
    int lw = stageLayouts[0].xsize << 7, lh = stageLayouts[0].ysize << 7;
    int bx1 = std::max(0, std::min(xBoundary1, newXBoundary1)), bx2 = std::min(lw, std::max(xBoundary2, newXBoundary2));
    int by1 = std::max(0, std::min(yBoundary1, newYBoundary1)), by2 = std::min(lh, std::max(yBoundary2, newYBoundary2));
    int ox = p.XPos >> 16, oy = p.YPos >> 16, plane = p.collisionPlane;
    // clamp into the target layout first (R11A -> R11B: y 1898 becomes the bottom row of the shorter layout)
    int cx = std::min(std::max(ox, bx1 - hb.left[0]), bx2 - 1 - hb.right[0]);
    int cy = std::min(std::max(oy, by1 - hb.top[0]), by2 - 1 - hb.bottom[0]);

    static const int dxs[] = { 0, 16, -16, 32, -32, 48, -48, 64, -64 };
    const int step = 4, range = 400;
    int fx = 0, fy = 0;
    bool found = false;
    if (getenv("RSDK_SPAWN_DEBUG")) {
        printf("TF: spawn check %d,%d grav=%d hitbox x %d..%d y %d..%d; columns l/c/r from y %d (S solid, t top-only):\n", cx, cy, p.gravity, hb.left[0],
               hb.right[0], hb.top[0], hb.bottom[0], cy - 60);
        for (int c = 0; c < 3; ++c) {
            int x = c == 0 ? cx + hb.left[0] + 2 : c == 1 ? cx : cx + hb.right[0] - 2;
            printf("TF:   ");
            for (int y = cy - 60; y < cy + 100; ++y)
                printf("%c", TF_SolidPx(x, y, plane, false) ? 'S' : TF_SolidPx(x, y, plane, true) ? 't' : '.');
            printf("\n");
        }
        printf("TF:   rows x %d..%d (y -16, -8, 0, +8, +16; '|' = hitbox edges) free=%d:\n", cx - 24, cx + 24,
               TF_HitboxFree(cx, cy, hb, plane, bx1, bx2, by1, by2, false));
        for (int r = -16; r <= 16; r += 8) {
            printf("TF:   ");
            for (int x = cx - 24; x <= cx + 24; ++x)
                printf("%c", TF_SolidPx(x, cy + r, plane, false) ? 'S' : TF_SolidPx(x, cy + r, plane, true) ? 't' : (x == cx + hb.left[0] || x == cx + hb.right[0]) ? '|' : '.');
            printf("\n");
        }
    }
    // standing on a platform that is linked into this period (#37): it is under him, so the spot needs no floor tile
    if (tfLinkPlatformUnder && cx == ox && cy == oy && TF_HitboxFree(cx, cy, hb, plane, bx1, bx2, by1, by2, false)) {
        fx = cx, fy = cy, found = true;
        printf("TF: swap spawn on a linked platform at %d,%d\n", fx, fy);
    }
    // A grounded player stays grounded (#41): the new period's floor is often a few px higher or lower (or a jump-through ledge
    // where he ran on solid ground). Moving him into the air there would end his run: in the air the Classic controls cap the
    // speed at the top speed (Player_HandleAirFriction), and air drag applies while rising. So first look straight up and down
    // (up first; floor mode only, not on walls or in loops) for a free spot with a floor right under the feet; only then the
    // general search. A small sideways step (up to 16 px, away from the way he faces first) beats a big climb (#54: a wall that
    // reaches into him in the new period must not lift him onto its top), so: vertical up to 8 px, sideways up to 16 px, then
    // vertical up to 48 px.
    const int side = 16, away = (p.boundEntity && (p.boundEntity->direction & 1)) ? 1 : -1; // facing left: step right first
    auto floorUnder = [&](int tx, int ty) {
        int fb = ty + hb.bottom[0];
        for (int k = 0; k <= 2; ++k)
            if (TF_SolidPx(tx, fb + k, plane, true) || TF_SolidPx(tx + hb.left[0] + 2, fb + k, plane, true)
                || TF_SolidPx(tx + hb.right[0] - 2, fb + k, plane, true))
                return true;
        return false;
    };
    auto tryGround = [&](int tx, int ty) {
        if (!found && TF_HitboxFree(tx, ty, hb, plane, bx1, bx2, by1, by2) && floorUnder(tx, ty))
            fx = tx, fy = ty, found = true;
    };
    if (!found && p.gravity == 0 && p.collisionMode == CMODE_FLOOR) {
        for (int d = 0; d <= 8 && !found; ++d)
            for (int sgn = (d == 0 ? 1 : -1); sgn <= 1; sgn += 2)
                tryGround(cx, cy + sgn * d);
        for (int d = 1; d <= side && !found; ++d)
            tryGround(cx + away * d, cy), tryGround(cx - away * d, cy);
        for (int d = 9; d <= 48 && !found; ++d)
            tryGround(cx, cy - d), tryGround(cx, cy + d);
    }
    // general search: the spot itself, a small sideways step, then columns 16 px apart, each scanned up first, then down
    auto tryFree = [&](int tx, int ty) {
        if (!found && TF_HitboxFree(tx, ty, hb, plane, bx1, bx2, by1, by2))
            fx = tx, fy = ty, found = true;
    };
    tryFree(cx, cy);
    for (int d = 1; d <= side && !found; ++d)
        tryFree(cx + away * d, cy), tryFree(cx - away * d, cy);
    for (size_t i = 0; i < sizeof(dxs) / sizeof(dxs[0]) && !found; ++i) {
        for (int d = 0; d <= range && !found; d += step) {
            for (int sgn = (d == 0 ? 1 : -1); sgn <= 1 && !found; sgn += 2) { // up first, then down
                int tx = cx + dxs[i], ty = cy + sgn * d;
                if (TF_HitboxFree(tx, ty, hb, plane, bx1, bx2, by1, by2)) {
                    fx    = tx;
                    fy    = ty;
                    found = true;
                }
            }
        }
    }
    if (getenv("RSDK_SWAP_FAIL") && atoi(getenv("RSDK_SWAP_FAIL"))) // test hook: pretend no safe spot exists
        found = false;
    if (!found) {
        printf("TF: swap spawn REFUSED: no safe spot near %d,%d in %s\n", ox, oy, currentStageFolder);
        return false;
    }
    if (fx != ox || fy != oy) {
        bool grounded = false;
        for (int k = 0; k <= 2 && !grounded; ++k)
            grounded = TF_SolidPx(fx, fy + hb.bottom[0] + k, plane, true) || TF_SolidPx(fx + hb.left[0] + 2, fy + hb.bottom[0] + k, plane, true)
                       || TF_SolidPx(fx + hb.right[0] - 2, fy + hb.bottom[0] + k, plane, true);
        printf("TF: swap spawn moved %d,%d -> %d,%d in %s (%s)\n", ox, oy, fx, fy, currentStageFolder, grounded ? "on ground" : "airborne");
        if (getenv("RSDK_SPAWN_DEBUG")) {
            printf("TF: hitbox l%d t%d r%d b%d plane %d; column x=%d (S solid, t top-only, . empty), y from %d:\n", hb.left[0], hb.top[0], hb.right[0], hb.bottom[0], plane, fx, fy - 40);
            for (int y = fy - 40; y < fy + 40; ++y)
                printf("%c", TF_SolidPx(fx, y, plane, false) ? 'S' : TF_SolidPx(fx, y, plane, true) ? 't' : '.');
            printf("\n");
        }
        p.XPos = fx << 16;
        p.YPos = fy << 16;
        if (grounded && fy != oy) {
            if (p.YVelocity > 0)
                p.YVelocity = 0;
            p.angle         = 0;
            p.collisionMode = CMODE_FLOOR;
        }
    }
    return true;
}

void TF_LogLoad()
{
    if (!tfSwapOn && !thActive)
        return;
    printf("TF: loaded %s list=%d pos=%d layout0=%dx%d (x128 px: %dx%d) start player=%d,%d\n", currentStageFolder, activeStageList, stageListPosition,
           stageLayouts[0].xsize, stageLayouts[0].ysize, stageLayouts[0].xsize * 128, stageLayouts[0].ysize * 128, playerList[0].XPos >> 16,
           playerList[0].YPos >> 16);
    TF_LayoutMap();
    if (const char *ol = getenv("RSDK_OBJ_LIST")) { // list entities whose type name contains the given text (test tooling)
        for (int e = 0; e < ENTITY_COUNT; ++e) {
            Entity &en = objectEntityList[e];
            if (en.type && strstr(typeNames[en.type], ol))
                printf("TF: obj %s ent=%d x=%d y=%d prop=%d\n", typeNames[en.type], e, en.XPos >> 16, en.YPos >> 16, en.propertyValue);
        }
    }
    {
        char seen[0x100] = "";
        for (int t = 1; t < OBJECT_COUNT; ++t)
            if (typeNames[t][0] && TF_NameIsBoss(typeNames[t]) && strlen(seen) + strlen(typeNames[t]) < 0xF0)
                sprintf(seen + strlen(seen), "[%s]", typeNames[t]);
        if (seen[0])
            printf("TF:   boss-type objects in %s: %s\n", currentStageFolder, seen);
    }
    fflush(stdout);
}

void TF_LogSwap(double ms)
{
    printf("TF: swap frame=%d list=%d pos=%d stage=%s load=%.2f ms\n", thFrame, activeStageList, stageListPosition, currentStageFolder, ms);
    printf("TF:   from %s: layout0 %dx%d, yBoundary2 %d newY2 %d xBoundary2 %d\n", tfCarry.folder, tfCarry.lw, tfCarry.lh, tfCarry.yb2, tfCarry.nyb2, tfCarry.xb2);
    printf("TF:   to layout0 %dx%d chunks, bounds x %d..%d y %d..%d (new %d..%d %d..%d), player %d,%d\n", stageLayouts[0].xsize, stageLayouts[0].ysize, xBoundary1, xBoundary2, yBoundary1,
           yBoundary2, newXBoundary1, newXBoundary2, newYBoundary1, newYBoundary2, playerList[0].XPos >> 16, playerList[0].YPos >> 16);
    {
        Entity *w = FindWaterEntity();
        printf("TF:   water level %d -> %d (object y %d -> %d), camera y %d -> %d\n", tfCarry.water, waterLevel, tfCarry.hasWater ? tfCarry.waterObjY >> 16 : -1,
               w ? w->YPos >> 16 : -1, tfCarry.yScrollOffset, yScrollOffset);
    }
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
static bool tfBuildingAct = false; // TF_PrepareAct is loading the other periods (not a real stage load)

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
    // map (#26): what the startup scripts produced, so the map can draw this period's objects with its own scripts
    bool mapDraw = false;
    Buf mObjScripts, mFrames, mAnimFiles, mAnims, mAnimFrames, mHitboxes, mEnts, mPal16, mPal32;
    int mFrameCount = 0, mAnimFileCount = 0, mAnimCount = 0, mAnimFrameCount = 0, mHitboxCount = 0;
    size_t Bytes() const
    {
        size_t n = mObjScripts.size() + mFrames.size() + mAnimFiles.size() + mAnims.size() + mAnimFrames.size() + mHitboxes.size() + mEnts.size()
                   + mPal16.size() + mPal32.size() + code.size() + jumps.size() + scriptFuncs.size() + objScripts.size() + typeNames.size() + tileset.size() + chunks.size()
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
        if (const char *ex = getenv("RSDK_MUSIC_EXPORT")) { // analysis aid: write the ogg to <dir>/<US|JP>_<name> (never commit the output)
            char path[0x200];
            const char *tag = strstr(n, "/JP/") ? "JP_" : strstr(n, "/US/") ? "US_" : "";
            snprintf(path, sizeof(path), "%s/%s%s", ex, tag, strrchr(n, '/') + 1);
            if (FILE *f = fopen(path, "wb")) { fwrite(m.data, 1, m.size, f); fclose(f); }
        }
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
    // map (#26): post-startup script tables (sprite frames, sheets, animations), object table and palettes
    BufSet(s->mObjScripts, objectScriptList, sizeof(objectScriptList));
    BufSet(s->mFrames, scriptFrames, scriptFrameCount * sizeof(SpriteFrame));
    BufSet(s->mAnimFiles, animationFileList, animationFileCount * sizeof(AnimationFile));
    BufSet(s->mAnims, animationList, animationCount * sizeof(SpriteAnimation));
    BufSet(s->mAnimFrames, animFrames, animFrameCount * sizeof(SpriteFrame));
    BufSet(s->mHitboxes, hitboxList, hitboxCount * sizeof(Hitbox));
    BufSet(s->mEnts, objectEntityList, sizeof(objectEntityList));
    BufSet(s->mPal16, fullPalette, sizeof(fullPalette));
    BufSet(s->mPal32, fullPalette32, sizeof(fullPalette32));
    s->mFrameCount     = scriptFrameCount;
    s->mAnimFileCount  = animationFileCount;
    s->mAnimCount      = animationCount;
    s->mAnimFrameCount = animFrameCount;
    s->mHitboxCount    = hitboxCount;
    s->mapDraw         = true;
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
    if (!tfSnapEnabled || !tfSwapOn) // snapshots only exist for the time-swap feature; vanilla loads are untouched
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
    tfBuildingAct = true;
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
    tfBuildingAct = false;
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
    if (cnt == tfGroupCount && tfSwapOn) {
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


// ---- map (#26): read-only snapshot views ----
int TF_MapGroup(int *pos)
{
    if (!tfSnapEnabled || !tfGroupActive)
        return 0;
    for (int i = 0; i < tfGroupCount; ++i)
        pos[i] = tfGroupPos[i];
    return tfGroupCount;
}

int TF_MapGroupList() { return tfGroupActive ? tfGroupList : -1; }

static void TF_MapWorldView(int pos, TFMapSnapView *v);

bool TF_MapSnap(int pos, TFMapSnapView *v)
{
    memset(v, 0, sizeof(*v));
    if (!tfSnapEnabled || !tfGroupActive)
        return false;
    TFSnap *s = FindSnap(pos);
    if (!s || !s->loaded || !s->resources)
        return false;
    v->pos                 = pos;
    v->drawable            = s->mapDraw;
    v->code                = (const int *)s->code.data();
    v->codePos             = s->scriptCodePos;
    v->jumps               = (const int *)s->jumps.data();
    v->jumpPos             = s->jumpTablePos;
    v->scriptFuncs         = s->scriptFuncs.data();
    v->scriptFuncsSize     = s->scriptFuncs.size();
    v->scriptFunctionCount = s->scriptFunctionCount;
    v->objScripts          = (const ObjectScript *)(s->mapDraw ? s->mObjScripts.data() : s->objScripts.data());
    v->typeNames           = (const char(*)[0x40])s->typeNames.data();
    v->frames              = (const SpriteFrame *)s->mFrames.data();
    v->frameCount          = s->mFrameCount;
    v->animFiles           = (const AnimationFile *)s->mAnimFiles.data();
    v->animFileCount       = s->mAnimFileCount;
    v->anims               = (const SpriteAnimation *)s->mAnims.data();
    v->animCount           = s->mAnimCount;
    v->animFrames          = (const SpriteFrame *)s->mAnimFrames.data();
    v->animFrameCount      = s->mAnimFrameCount;
    v->hitboxes            = (const Hitbox *)s->mHitboxes.data();
    v->hitboxCount         = s->mHitboxCount;
    v->surfaces            = (const GFXSurface *)s->surfaces.data();
    v->gfx                 = s->gfx.data();
    v->gfxPos              = s->gfxPos;
    v->tileset             = s->tileset.data();
    v->chunks              = (const Tiles128x128 *)s->chunks.data();
    v->layerHeaderSize     = sizeof(TileLayer) - offsetof(TileLayer, parallaxFactor);
    for (int i = 0; i < LAYER_COUNT; ++i) {
        v->layerHeader[i]     = s->layers[i].header.data();
        v->layerTiles[i]      = s->layers[i].tiles.data();
        v->layerTilesSize[i]  = s->layers[i].tiles.size();
        v->layerScroll[i]     = s->layers[i].lineScroll.data();
        v->layerScrollSize[i] = s->layers[i].lineScroll.size();
        v->layerFull[i]       = s->layers[i].full;
    }
    v->activeLayers = s->activeLayers;
    v->midPoint     = s->midPoint;
    v->hpar         = (const LineScroll *)s->hpar.data();
    v->vpar         = (const LineScroll *)s->vpar.data();
    v->pal16        = (const ushort *)(s->mapDraw ? s->mPal16.data() : NULL);
    v->pal32        = (const PaletteEntry *)(s->mapDraw ? s->mPal32.data() : NULL);
    v->ents         = (const Entity *)(s->mapDraw ? s->mEnts.data() : s->entities.data());
    TF_MapWorldView(pos, v);
    return true;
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

// ---------------------------------------------------------------------------------------------------------------------
// Object continuity between periods (issue #9)
//
// Vanilla (Global/StageSetup.txt): StageSetup_SaveStageState / LoadStageState keep one SaveRAM word per layout slot
// (SaveRAM[7168 + slot - 32], slots 32..1055). Bit <period> is set when the slot is a Blank Object or a Broken Monitor
// (or a used Past/Future post), bit <period + 4> when it turned into a flower. Loading only acts on rings (blanked),
// monitors (made Broken Monitor, blank state), posts (used state) and flowers (blanked). A destroyed badnik turns into a
// Flower in its own slot (Player_BadnikBreak), so it stays gone but its flower vanishes; everything else restarts from the
// layout; a ring still sparkling at the swap (frozen while off-screen) counts as not collected and comes back; and the bits
// are per slot, which is not the same object in another period (R11A/B share 3 of ~330 slots by type+position).
// StageSetup's startup also resets Ring.ExtraLife to 100 (carried in TF_SaveCarryState now).
//
// TimeFlash keeps, per act (the A-D periods of one zone act), while the act is being played:
//  - the pristine placement of every period (type/position/property per layout slot, taken before its startup scripts);
//  - per period, the live object table (slots 32..ENTITY_COUNT-1) as it was when you left it. Swapping back restores it
//    over the freshly started period, so everything is exactly as you left it (time stands still in a period you are
//    not in). Slots 0..31 (players, shield, title card, StageSetup, HUD) and manager/player-bound types stay fresh;
//  - ("world" mode) a list of rings and monitors collected/broken anywhere, by position. Arriving in a period removes
//    the rings and breaks the monitors at those positions (within TF_GONE_TOL px), so the same ring or monitor cannot be
//    collected once per period. Badniks are per period only: their placement differs a lot between periods and the
//    vanilla Good/Bad Future rules (Transporter_Destroyed, Good_Future, flowers) already link them.
//  - per period, the foreground layout (layer 0) as you left it: the only layer scripts edit (loop chunk swappers, tile
//    swappers), so the objects that made the edits and the tiles they made stay consistent.
// Any non-swap stage load (death, restart, vanilla warp cutscene, next act) forgets it, like vanilla clears SaveRAM.
// Lamp posts: LampPost.Check is a slot index and StageSetup only respawns at it in the Present; lamp posts only exist in the
// Present (R1-R5 acts 1/2 checked), and a period's slots never move, so the respawn after swaps stays the lamp post.
// ---------------------------------------------------------------------------------------------------------------------

#define TF_WORLD_MAX 4
#define TF_GONE_TOL  8 // px

struct TFPlaceObj {
    byte type, prop;
    short x, y;
};

struct TFPeriodWorld {
    int pos = -1;
    std::vector<TFPlaceObj> place; // slots 32..TEMPENTITY_START-1
    bool saved = false;
    std::vector<Entity> ents; // slots 32..ENTITY_COUNT-1 as last left
    std::vector<ushort> fg;   // foreground layout (layer 0) rows 0..ysize-1 as last left (loop chunk swaps, broken floors, ...)
    int fgW = 0, fgH = 0;
    std::vector<std::pair<unsigned, unsigned> > chunkDiff; // 128x128 chunk definitions edited at runtime (word offset, value), #40
};

struct TFGone {
    byte kind; // 0 ring, 1 monitor
    short x, y;
    short pos; // period it was collected in
};

static TFPeriodWorld tfWorld[TF_WORLD_MAX];
static char tfWorldKey[0x100] = "";
static int tfWorldList        = -1;
static std::vector<TFGone> tfGone;
static int tfCurList = -1, tfCurPos = -1; // stage that is live (set at the end of every real load)

static bool TF_WorldOn() { return tfSwapOn && tfObjCont > 0; }

// type id by script name, ignoring spaces and case ("Broken Monitor" == "BrokenMonitor")
static int TF_TypeId(const char *name)
{
    for (int t = 0; t < OBJECT_COUNT; ++t) {
        const char *a = typeNames[t], *b = name;
        if (!a[0])
            continue;
        while (true) {
            while (*a == ' ') ++a;
            while (*b == ' ') ++b;
            char ca = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a, cb = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;
            if (ca != cb)
                break;
            if (!ca)
                return t;
            ++a, ++b;
        }
    }
    return -1;
}

static void TF_WorldReset(bool keepPlacement)
{
    for (int i = 0; i < TF_WORLD_MAX; ++i) {
        tfWorld[i].saved = false;
        tfWorld[i].ents.clear();
        tfWorld[i].fg.clear();
        tfWorld[i].chunkDiff.clear();
        if (!keepPlacement) {
            tfWorld[i].pos = -1;
            tfWorld[i].place.clear();
        }
    }
    tfGone.clear();
    if (!keepPlacement) {
        tfWorldKey[0] = 0;
        tfWorldList   = -1;
    }
}

static TFPeriodWorld *TF_WorldFor(int list, int pos, bool create)
{
    if (list != tfWorldList || !tfWorldKey[0])
        return NULL;
    for (int i = 0; i < TF_WORLD_MAX; ++i)
        if (tfWorld[i].pos == pos)
            return &tfWorld[i];
    if (!create)
        return NULL;
    for (int i = 0; i < TF_WORLD_MAX; ++i)
        if (tfWorld[i].pos < 0) {
            tfWorld[i].pos = pos;
            return &tfWorld[i];
        }
    return NULL;
}

// Types that must come from the fresh load, never from a saved table: player-bound, manager and transient warp objects.
static bool TF_WorldProtected(int type)
{
    if (type <= 0 || type >= OBJECT_COUNT)
        return false;
    static const char *names[] = { "playerobject", "tailsobject", "blueshield", "invincibility", "stagesetup", "hud", "titlecard",
                                   "timewarp", "warpstar", "warpsonic", "actfinish", "deathevent", "pausemenu", "debugmode",
                                   "touchcontrols", "losering", "dustpuff", "stagefinish", "fademusic", "specialsetup" };
    char l[0x40];
    int n = 0;
    for (const char *c = typeNames[type]; *c && n < 0x3F; ++c)
        if (*c != ' ')
            l[n++] = (*c >= 'A' && *c <= 'Z') ? *c + 32 : *c;
    l[n] = 0;
    if (strstr(l, "titlecard"))
        return true;
    for (const char *p : names)
        if (!strcmp(l, p))
            return true;
    return false;
}

void TF_WorldLoadBegin()
{
    if (!TF_WorldOn())
        return;
    if (!tfSwapLoading)
        TF_WorldReset(true); // death / restart / vanilla warp / new act: the act starts over, like vanilla clears SaveRAM
}

void TF_WorldPlacement()
{
    if (!TF_WorldOn())
        return;
    int grp[TF_MAXSNAPS];
    char key[0x100];
    if (!GroupOf(activeStageList, stageListPosition, grp, key)) {
        if (tfWorldKey[0])
            TF_WorldReset(false);
        return;
    }
    if (strcmp(key, tfWorldKey)) {
        TF_WorldReset(false);
        strcpy(tfWorldKey, key);
        tfWorldList = activeStageList;
    }
    TFPeriodWorld *w = TF_WorldFor(activeStageList, stageListPosition, true);
    if (!w)
        return;
    w->place.resize(TEMPENTITY_START - 32);
    for (int e = 32; e < TEMPENTITY_START; ++e) {
        const Entity &en = objectEntityList[e];
        TFPlaceObj &o    = w->place[e - 32];
        o.type           = en.type;
        o.prop           = en.propertyValue;
        o.x              = (short)(en.XPos >> 16);
        o.y              = (short)(en.YPos >> 16);
    }
}

void TF_WorldLoadEnd()
{
    if (!TF_WorldOn() || tfBuildingAct)
        return;
    tfCurList = activeStageList;
    tfCurPos  = stageListPosition;
}

static void TF_AddGone(byte kind, int x, int y, int pos)
{
    for (size_t i = 0; i < tfGone.size(); ++i)
        if (tfGone[i].kind == kind && abs(tfGone[i].x - x) <= TF_GONE_TOL && abs(tfGone[i].y - y) <= TF_GONE_TOL)
            return;
    TFGone g;
    g.kind = kind;
    g.x    = (short)x;
    g.y    = (short)y;
    g.pos  = (short)pos;
    tfGone.push_back(g);
}

void TF_WorldSwapOut()
{
    if (!TF_WorldOn())
        return;
    TFPeriodWorld *w = TF_WorldFor(tfCurList, tfCurPos, false);
    if (!w)
        return;
    double t0 = NowMs();
    w->ents.assign(objectEntityList + 32, objectEntityList + ENTITY_COUNT);
    w->fgW = stageLayouts[0].xsize;
    w->fgH = stageLayouts[0].ysize;
    w->fg.assign(stageLayouts[0].tiles, stageLayouts[0].tiles + TILELAYER_CHUNK_W * w->fgH);
    w->saved = true;
    // runtime edits of the chunk definitions (Set16x16TileInfo: Collision Chaos glass bumpers blank their tiles when broken, #40):
    // the snapshot restores the pristine definitions, so keep this period's difference to its snapshot and put it back on arrival
    w->chunkDiff.clear();
    if (TFSnap *sn = FindSnap(w->pos)) {
        if (sn->loaded && sn->chunks.size() == sizeof(tiles128x128) && memcmp(sn->chunks.data(), &tiles128x128, sizeof(tiles128x128))) {
            const unsigned *a = (const unsigned *)sn->chunks.data(), *b = (const unsigned *)&tiles128x128;
            for (unsigned i = 0; i < sizeof(tiles128x128) / 4; ++i)
                if (a[i] != b[i])
                    w->chunkDiff.push_back(std::make_pair(i, b[i]));
        }
    }
    int rings = 0, mons = 0;
    size_t before = tfGone.size();
    if (tfObjCont >= 2 && !w->place.empty()) {
        int ringT = TF_TypeId("Ring"), monT = TF_TypeId("Monitor");
        for (int e = 32; e < TEMPENTITY_START; ++e) {
            const TFPlaceObj &o = w->place[e - 32];
            int lt              = objectEntityList[e].type;
            if (ringT > 0 && o.type == ringT && lt != ringT)
                TF_AddGone(0, o.x, o.y, w->pos), ++rings;
            else if (monT > 0 && o.type == monT && lt != monT)
                TF_AddGone(1, o.x, o.y, w->pos), ++mons;
        }
    }
    printf("TF: objects: left pos %d (%d rings, %d monitors gone there; world list %d (+%d); %d chunk definition words edited) %.3f ms\n", w->pos,
           rings, mons, (int)tfGone.size(), (int)(tfGone.size() - before), (int)w->chunkDiff.size(), NowMs() - t0);
}

void TF_WorldSwapIn()
{
    if (!TF_WorldOn())
        return;
    TFPeriodWorld *w = TF_WorldFor(activeStageList, stageListPosition, false);
    if (!w)
        return;
    double t0    = NowMs();
    int restored = 0, fgDiff = 0;
    if (w->saved && (int)w->ents.size() == ENTITY_COUNT - 32) {
        for (int e = 32; e < ENTITY_COUNT; ++e) {
            Entity &live      = objectEntityList[e];
            const Entity &sav = w->ents[e - 32];
            if (TF_WorldProtected(live.type) || TF_WorldProtected(sav.type))
                continue; // keep what the fresh load put here
            live = sav;
            restored += sav.type != OBJ_TYPE_BLANKOBJECT;
        }
        // the objects that edit the foreground layout at runtime (loop chunk swappers, R6/R7 tile swaps) see it as they left it
        if (w->fgW == stageLayouts[0].xsize && w->fgH == stageLayouts[0].ysize && !w->fg.empty()) {
            for (size_t i = 0; i < w->fg.size(); ++i)
                fgDiff += stageLayouts[0].tiles[i] != w->fg[i];
            memcpy(stageLayouts[0].tiles, w->fg.data(), w->fg.size() * sizeof(ushort));
        }
        unsigned *cw = (unsigned *)&tiles128x128;
        for (size_t i = 0; i < w->chunkDiff.size(); ++i)
            cw[w->chunkDiff[i].first] = w->chunkDiff[i].second;
    }
    int rings = 0, mons = 0;
    if (tfObjCont >= 2 && !tfGone.empty()) {
        int ringT = TF_TypeId("Ring"), monT = TF_TypeId("Monitor"), brokenT = TF_TypeId("Broken Monitor");
        for (int e = 32; e < TEMPENTITY_START; ++e) {
            Entity &en = objectEntityList[e];
            int kind   = (ringT > 0 && en.type == ringT) ? 0 : (monT > 0 && en.type == monT && brokenT > 0) ? 1 : -1;
            if (kind < 0)
                continue;
            int x = en.XPos >> 16, y = en.YPos >> 16;
            for (size_t i = 0; i < tfGone.size(); ++i) {
                const TFGone &g = tfGone[i];
                if (g.kind != kind || abs(g.x - x) > TF_GONE_TOL || abs(g.y - y) > TF_GONE_TOL)
                    continue;
                if (kind == 0) { // same as StageSetup_LoadStageState for a collected ring
                    en.type = OBJ_TYPE_BLANKOBJECT;
                    ++rings;
                }
                else { // ... and for a broken monitor: Broken Monitor, BROKENMONITOR_BLANK
                    en.type  = brokenT;
                    en.state = 2;
                    ++mons;
                }
                break;
            }
        }
    }
    printf("TF: objects: arrived pos %d: %d objects restored as left (%d layout chunks differ from the pristine period, %d chunk definition "
           "words re-applied), %d rings + %d monitors removed (collected in other periods) %.3f ms\n",
           w->pos, restored, fgDiff, w->saved ? (int)w->chunkDiff.size() : 0, rings, mons, NowMs() - t0);
    static bool memLogged = false;
    if (!memLogged) {
        memLogged = true;
        size_t fgBytes = (size_t)TILELAYER_CHUNK_W * stageLayouts[0].ysize * sizeof(ushort);
        printf("TF: objects: world state %.0f KB per period (table %d x %d B + placement + %d KB foreground layout), %d periods max\n",
               ((ENTITY_COUNT - 32) * sizeof(Entity) + (TEMPENTITY_START - 32) * sizeof(TFPlaceObj) + fgBytes) / 1024.0, ENTITY_COUNT - 32,
               (int)sizeof(Entity), (int)(fgBytes / 1024), TF_WORLD_MAX);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Period links (issues #37, #38): state that must line up between the period you leave and the one you arrive in, at the
// same place in the world, so the arrival looks like the same moment in another time.
//  - Loop chunk swappers (#38). Sonic CD loops are not collision planes: R1's Tile Trigger L/V/H objects (and R7's setup
//    scripts) swap 2x2 blocks of layout chunks when Sonic passes, so the loop's exit side stops being a wall. The target
//    period's layout has its own (usually pre-loop) state, so after a travel he ran into the loop again. Each Tile Trigger of
//    the new period takes the state (startup / next chunk set) of the same trigger (same type within TF_LINK_TOL px) in the
//    period you left; in R7 the loop blocks (chunk ids 16..31, 2x2 aligned) take the old period's block of the same kind.
//  - Moving / swinging platforms (#37). Platforms driven by the global Oscillation were already in phase, but swinging and
//    rotating ones (R1 Swing Platform, R7 RPlatform, ...) and the R5 platforms keep their own timers, which restart at load
//    or (object continuity) stand still in a period you are not in. Every platform of the new period whose placement matches
//    one of the old period (same type name, same property value, within TF_LINK_TOL px) takes that platform's whole state
//    (position, values, state, timers), shifted by the placement difference, so a platform Sonic stands on is under him in
//    the new period too. Needs the placements of object continuity (ObjectContinuity=world|period).
// ---------------------------------------------------------------------------------------------------------------------

#define TF_LINK_TOL 8 // px

enum { TF_LINK_PLATFORM = 1, TF_LINK_TRIGGER = 2, TF_LINK_SPIKEPUZZLE = 3 };
// R8 Spike Puzzle (#64): one controller (PieceType 0) and its five falling pieces in the next five slots. The stack hangs
// 4-16 px higher or lower in the other periods, so it is matched within TF_LINK_TOL_SP and moved by the difference.
#define TF_LINK_TOL_SP 24 // px
#define TF_SP_PIECES 5

// Per-type link rules (#65, from a survey of every moving object in all acts). zone NULL = any zone. tol: match distance in px
// (default TF_LINK_TOL; never raise it globally: R8 crumble segments are 16 px apart). anyProp: the property value only picks a
// sprite / size, so match across it. xm / ym: values holding absolute X / Y positions (origins), moved by the placement
// difference like the position itself. keep: values the new period's startup sets for that period (speed, spike count, ...),
// kept from the new entity. special: 1 escalator (progress V0 rescaled by the ride length V3), 2 R7 spike ball (move timer
// V1 rescaled by the speed V2).
struct TFLinkType {
    const char *zone, *key;
    byte tol;
    bool anyProp;
    byte xm, ym, keep, special;
};
#define TFV(n) (1 << (n))
static const TFLinkType tfLinkTypes[] = {
    // platforms whose values hold their start / origin position
    { "R1", "fallplatform", 0, false, 0, TFV(5), 0, 0 },
    { "R1", "riseplatform", 0, false, 0, TFV(5), 0, 0 },
    { "R3", "fplatform", 0, false, 0, TFV(3), 0, 0 },
    { "R3", "rplatform", 0, false, 0, TFV(4), 0, 0 },
    { "R3", "movingblock", 0, false, TFV(1), 0, 0, 0 },
    { "R5", "fallingplatform", 32, true, 0, TFV(5), 0, 0 },
    { "R5", "dippingplatform", 16, true, 0, 0, 0, 0 },
    { "R5", "riseplatform", 0, false, 0, TFV(4), 0, 0 },
    { "R5", "riseplatform2", 0, false, 0, TFV(4), 0, 0 },
    { "R6", "movingblocks", 0, false, TFV(0) | TFV(2) | TFV(4) | TFV(6), TFV(1) | TFV(3) | TFV(5) | TFV(7), 0, 0 },
    { "R6", "bigplatform", 0, false, 0, TFV(1), 0, 0 },
    { "R8", "crushplatform", 0, false, 0, TFV(1), 0, 0 },
    { "R8", "twinwalker", 0, false, TFV(1) | TFV(6), TFV(2) | TFV(7), 0, 0 }, // #61: foot position and origin
    // moving hazards and gadgets on their own timers (not platforms by name)
    { NULL, "movingspikes", 0, false, 0, 0, 0, 0 },
    { "R3", "rotatingspikes", 0, false, 0, 0, TFV(2), 0 }, // V2 spike count is per period
    { "R6", "rotatingspikes", 0, false, 0, 0, TFV(2), 0 },
    { "R4", "rotatingspikes", 0, false, 0, 0, 0, 0 },
    { "R4", "rotatingspikes2", 0, false, 0, 0, 0, 0 },
    { "R3", "piston", 0, false, 0, 0, 0, 0 },
    { "R3", "rotatingdrum", 0, false, 0, TFV(3), 0, 0 },
    { "R4", "blockrowsa", 0, false, 0, 0, 0, 0 },
    { "R4", "blockrowsb", 0, false, 0, 0, 0, 0 },
    { "R4", "blockrowsc", 0, false, 0, 0, 0, 0 },
    { "R4", "crushblocks", 0, false, 0, 0, 0, 0 },
    { "R4", "escalator", 0, false, 0, 0, TFV(2) | TFV(3), 1 },
    { "R4", "fanelevator", 0, false, 0, TFV(1), 0, 0 },
    { "R5", "rotatinglog", 0, false, 0, 0, 0, 0 },
    { "R5", "cbswitch", 0, false, 0, 0, 0, 0 },
    { "R6", "climber", 0, false, 0, TFV(1), 0, 0 },
    { "R6", "tubetrapdoor", 0, false, 0, 0, 0, 0 },
    { "R7", "spikeball", 0, false, 0, 0, TFV(2) | TFV(4) | TFV(5) | TFV(6), 2 },
    { "R7", "spikelauncher", 0, false, 0, 0, 0, 0 },
    { "R8", "buzzsaw", 0, false, 0, 0, 0, 0 },
    { "R8", "bladepole", 0, false, 0, 0, 0, 0 },
    { "R8", "seesaw", 16, false, 0, TFV(3), 0, 0 },
    // bouncy bumpers (#66): R3 / R8 Bumper oscillate around V4 / V5 (origin), R3 props 1/2/5/6 follow R3Setup's V2 (slot 29);
    // the R3 FlatBumper slides on its own V0 counter
    { "R3", "bumper", 0, false, TFV(4), TFV(5), 0, 0 },
    { "R8", "bumper", 0, false, TFV(4), TFV(5), 0, 0 },
    { "R3", "flatbumper", 0, false, 0, 0, 0, 0 },
};
static const TFLinkType tfLinkDefault = { NULL, NULL, 0, false, 0, 0, 0, 0 };

static const TFLinkType *TF_LinkType(const char *key)
{
    for (const TFLinkType &t : tfLinkTypes)
        if (!strcmp(t.key, key) && (!t.zone || !strncmp(currentStageFolder, t.zone, 2)))
            return &t;
    return NULL;
}

struct TFLinkObj {
    byte kind;
    char name[0x40];
    int px, py; // placement (platforms) or position (triggers), px
    byte prop;
    sbyte trig; // triggers: 0 startup chunks, 1 next chunks, -1 neither
    Entity ent;
    Entity grp[TF_SP_PIECES]; // spike puzzle: the pieces after the controller
};

static std::vector<TFLinkObj> tfLinkOld;
static std::vector<char> tfLinkUsed;
static std::vector<ushort> tfLinkFg;
static int tfLinkFgH = 0;
static char tfLinkFolder[0x40];
static bool tfLinkOnObject = false; // the player stood on an object (not on tiles) when he left
// #65 zone state outside the linked entities: R8 setup rotation (slot 19, drives every Spinning Platform), the R3 drum timer
// (global, frozen in the Past) and the R5 conveyor belt direction (globals, cleared by the belt's startup)
static int tfLinkR3Osc[2] = { 0, 0 };
static bool tfLinkR3Has = false; // R3 setup (slot 29) V2/V3: the shared oscillation of the Collision Chaos bumpers (#66)
static int tfLinkR8Rot = -1, tfLinkDrum = -1, tfLinkBeltFlag = -1, tfLinkBeltFrame = -1, tfLinkPeriod = -1;
bool tfLinkPlatformUnder = false;   // ... and a linked platform is under him in the new period (TF_FixSpawn)

static void TF_LinkKey(const char *src, char *dst)
{
    int n = 0;
    for (const char *c = src; *c && n < 0x3F; ++c)
        if (*c != ' ')
            dst[n++] = (*c >= 'A' && *c <= 'Z') ? *c + 32 : *c;
    dst[n] = 0;
}

static int TF_LinkKind(const char *key)
{
    if (!strcmp(key, "tiletriggerl") || !strcmp(key, "tiletriggerv") || !strcmp(key, "tiletriggerh"))
        return TF_LINK_TRIGGER;
    if (!strcmp(key, "bossplatform")) // R5 / R6 boss arenas
        return 0;
    if (strstr(key, "platform") || strstr(key, "swingplat") || !strcmp(key, "movingblock") || !strcmp(key, "movingblocks")
        || TF_LinkType(key))
        return TF_LINK_PLATFORM;
    if (!strcmp(key, "spikepuzzle"))
        return TF_LINK_SPIKEPUZZLE;
    return 0;
}

static sbyte TF_TriggerState(const Entity &e)
{
    int cx = e.values[2], cy = e.values[3];
    if (cx < 0 || cy < 0 || cx >= TILELAYER_CHUNK_W || cy >= stageLayouts[0].ysize)
        return -1;
    int t = stageLayouts[0].tiles[cx + (cy << 8)];
    return t == e.values[7] ? 1 : t == e.values[6] ? 0 : -1;
}

void TF_LinkSwapOut()
{
    tfLinkOld.clear();
    tfLinkOnObject = false;
    if (!tfSwapOn)
        return;
    TFPeriodWorld *w = TF_WorldOn() ? TF_WorldFor(tfCurList, tfCurPos, false) : NULL;
    char key[0x40];
    for (int e = 32; e < TEMPENTITY_START; ++e) {
        const Entity &en = objectEntityList[e];
        if (!en.type)
            continue;
        TF_LinkKey(typeNames[en.type], key);
        int kind = TF_LinkKind(key);
        if (!kind)
            continue;
        TFLinkObj o;
        o.kind = kind;
        strcpy(o.name, key);
        o.prop = en.propertyValue;
        o.trig = -1;
        o.ent  = en;
        if (kind == TF_LINK_TRIGGER) {
            o.px   = en.XPos >> 16;
            o.py   = en.YPos >> 16;
            o.trig = TF_TriggerState(en);
        }
        else if (kind == TF_LINK_SPIKEPUZZLE) {
            if (en.values[2] != 0 || e + TF_SP_PIECES >= TEMPENTITY_START) // a piece, not the controller
                continue;
            o.px = en.XPos >> 16; // the controller never moves
            o.py = en.YPos >> 16;
            for (int k = 0; k < TF_SP_PIECES; ++k)
                o.grp[k] = objectEntityList[e + 1 + k];
        }
        else {
            if (!w || (int)w->place.size() != TEMPENTITY_START - 32 || w->place[e - 32].type != en.type)
                continue;
            o.px = w->place[e - 32].x;
            o.py = w->place[e - 32].y;
        }
        tfLinkOld.push_back(o);
    }
    tfLinkPeriod   = objectEntityList[24].propertyValue; // HUD.CurrentTimePeriod: 0 Present, 1 Past, 2/3 Futures
    tfLinkR8Rot    = !strncmp(currentStageFolder, "R8", 2) && StrComp(typeNames[objectEntityList[19].type], "R8Setup") ? objectEntityList[19].rotation : -1;
    tfLinkDrum     = TF_GetGlobal("RotatingDrum_Timer");
    tfLinkR3Has    = !strncmp(currentStageFolder, "R3", 2) && StrComp(typeNames[objectEntityList[29].type], "R3Setup");
    if (tfLinkR3Has) {
        tfLinkR3Osc[0] = objectEntityList[29].values[2];
        tfLinkR3Osc[1] = objectEntityList[29].values[3];
    }
    tfLinkBeltFlag = TF_GetGlobal("ConveyorBelt_Flag");
    tfLinkBeltFrame = TF_GetGlobal("ConveyorBelt_Frame");
    tfLinkFgH = stageLayouts[0].ysize;
    tfLinkFg.assign(stageLayouts[0].tiles, stageLayouts[0].tiles + TILELAYER_CHUNK_W * tfLinkFgH);
    StrCopy(tfLinkFolder, currentStageFolder);
    // standing on an object: grounded, but no solid tile right under the feet
    Player &p = playerList[0];
    if (!p.gravity && p.boundEntity) {
        int x = p.XPos >> 16, y = (p.YPos >> 16) + 20; // Sonic's standing hitbox bottom is +19/+20
        bool tile = false;
        for (int dy = 0; dy < 6 && !tile; ++dy)
            tile = TF_SolidPx(x - 8, y + dy, p.collisionPlane, true) || TF_SolidPx(x, y + dy, p.collisionPlane, true)
                   || TF_SolidPx(x + 8, y + dy, p.collisionPlane, true);
        tfLinkOnObject = !tile;
    }
}

static void TF_SetBlock(int cx, int cy, int base)
{
    if (cx < 0 || cy < 0 || cx + 1 >= TILELAYER_CHUNK_W || cy + 1 >= stageLayouts[0].ysize)
        return;
    ushort *t           = stageLayouts[0].tiles;
    t[cx + (cy << 8)]           = base;
    t[cx + 1 + (cy << 8)]       = base + 1;
    t[cx + ((cy + 1) << 8)]     = base + 2;
    t[cx + 1 + ((cy + 1) << 8)] = base + 3;
}

void TF_LinkSwapIn()
{
    tfLinkPlatformUnder = false;
    if (!tfSwapOn)
        return;
    double t0  = NowMs();
    int trigs = 0, blocks = 0, plats = 0;
    tfLinkUsed.assign(tfLinkOld.size(), 0);
    TFPeriodWorld *w = TF_WorldOn() ? TF_WorldFor(activeStageList, stageListPosition, false) : NULL;
    bool placeOk     = w && (int)w->place.size() == TEMPENTITY_START - 32;
    char key[0x40];
    int px = playerList[0].XPos >> 16, py = playerList[0].YPos >> 16;
    for (int e = 32; e < TEMPENTITY_START && !tfLinkOld.empty(); ++e) {
        Entity &en = objectEntityList[e];
        if (!en.type)
            continue;
        TF_LinkKey(typeNames[en.type], key);
        int kind = TF_LinkKind(key);
        if (!kind)
            continue;
        int x = en.XPos >> 16, y = en.YPos >> 16;
        if (kind == TF_LINK_PLATFORM) {
            if (!placeOk || w->place[e - 32].type != en.type)
                continue;
            x = w->place[e - 32].x;
            y = w->place[e - 32].y;
        }
        if (kind == TF_LINK_SPIKEPUZZLE && (en.values[2] != 0 || e + TF_SP_PIECES >= TEMPENTITY_START))
            continue;
        const TFLinkType *lt = kind == TF_LINK_PLATFORM ? TF_LinkType(key) : NULL;
        if (!lt)
            lt = &tfLinkDefault;
        int tol = kind == TF_LINK_SPIKEPUZZLE ? TF_LINK_TOL_SP : lt->tol ? lt->tol : TF_LINK_TOL;
        // One to one (#65): several objects can share one placement (R4 link platform chains, R8 conveyor wheels, R5 log rings).
        // Each old one is taken once, the first unused on a tie, so the k-th duplicate gets the k-th one's state; before, all of
        // them took the first one's and the chain collapsed into one platform.
        int best = -1, bd = 1 << 30;
        for (size_t i = 0; i < tfLinkOld.size(); ++i) {
            const TFLinkObj &o = tfLinkOld[i];
            if (tfLinkUsed[i] || o.kind != kind || strcmp(o.name, key) || abs(o.px - x) > tol || abs(o.py - y) > tol)
                continue;
            if (kind != TF_LINK_TRIGGER && !lt->anyProp && o.prop != en.propertyValue)
                continue;
            int d = abs(o.px - x) + abs(o.py - y);
            if (d < bd)
                bd = d, best = (int)i;
        }
        if (best < 0)
            continue;
        tfLinkUsed[best] = 1;
        const TFLinkObj *bo = &tfLinkOld[best];
        if (kind == TF_LINK_SPIKEPUZZLE) {
            int dx = (x - bo->px) << 16, dy = (y - bo->py) << 16;
            Entity keep = en;
            en          = bo->ent;
            en.type = keep.type; en.propertyValue = keep.propertyValue; en.XPos = keep.XPos; en.YPos = keep.YPos;
            for (int k = 0; k < TF_SP_PIECES; ++k) {
                Entity &pc = objectEntityList[e + 1 + k];
                pc         = bo->grp[k];
                pc.XPos += dx;
                pc.YPos += dy;
            }
            ++plats;
            continue;
        }
        if (kind == TF_LINK_TRIGGER) {
            sbyte now = TF_TriggerState(en);
            if (bo->trig >= 0 && now >= 0 && now != bo->trig) {
                TF_SetBlock(en.values[2], en.values[3], bo->trig ? en.values[7] : en.values[6]);
                ++trigs;
            }
        }
        else {
            Entity nw = en;
            en        = bo->ent;
            en.type   = nw.type;
            en.propertyValue = nw.propertyValue;
            int dx = (x - bo->px) << 16, dy = (y - bo->py) << 16;
            en.XPos += dx;
            en.YPos += dy;
            for (int v = 0; v < 8; ++v) {
                if (lt->xm & TFV(v))
                    en.values[v] += dx;
                if (lt->ym & TFV(v))
                    en.values[v] += dy;
                if (lt->keep & TFV(v))
                    en.values[v] = nw.values[v];
            }
            if (lt->special == 1 && bo->ent.values[3] > 0) // escalator: same share of the ride
                en.values[0] = (int)((long long)bo->ent.values[0] * nw.values[3] / bo->ent.values[3]);
            if (lt->special == 2 && nw.values[2] != 0) // R7 spike ball: same share of the move
                en.values[1] = (int)((long long)bo->ent.values[1] * bo->ent.values[2] / nw.values[2]);
            ++plats;
            if (tfLinkOnObject && abs((en.XPos >> 16) - px) < 96 && abs((en.YPos >> 16) - py) < 96)
                tfLinkPlatformUnder = true;
        }
    }
    // #65 zone state outside the linked entities
    bool sameZone = !strncmp(currentStageFolder, tfLinkFolder, 2);
    if (sameZone && tfLinkR8Rot >= 0 && StrComp(typeNames[objectEntityList[19].type], "R8Setup"))
        objectEntityList[19].rotation = tfLinkR8Rot; // every Spinning Platform copies it each frame
    if (sameZone && tfLinkR3Has && StrComp(typeNames[objectEntityList[29].type], "R3Setup")) {
        objectEntityList[29].values[2] = tfLinkR3Osc[0]; // the bumpers on props 1/2/5/6 read it every frame
        objectEntityList[29].values[3] = tfLinkR3Osc[1];
    }
    int g;
    int period = objectEntityList[24].propertyValue;
    if (sameZone && tfLinkDrum >= 0 && tfLinkPeriod != 1 && period != 1 && (g = FindGlobal("RotatingDrum_Timer")) >= 0)
        globalVariables[g] = tfLinkDrum; // the Past freezes the drums by design
    if (sameZone && tfLinkBeltFlag >= 0 && (g = FindGlobal("ConveyorBelt_Flag")) >= 0)
        globalVariables[g] = tfLinkBeltFlag;
    if (sameZone && tfLinkBeltFrame >= 0 && (g = FindGlobal("ConveyorBelt_Frame")) >= 0)
        globalVariables[g] = tfLinkBeltFrame;
    // R7 (Stardust Speedway): the setup scripts swap 2x2 blocks of chunks 16-19 <-> 20-23 (loops) and 24-27 <-> 28-31 (waves)
    if (!strncmp(currentStageFolder, "R7", 2) && !strncmp(tfLinkFolder, "R7", 2)) {
        int h = std::min(tfLinkFgH, (int)stageLayouts[0].ysize);
        ushort *t = stageLayouts[0].tiles;
        for (int cy = 0; cy + 1 < h; cy += 2)
            for (int cx = 0; cx + 1 < TILELAYER_CHUNK_W; cx += 2) {
                int o = tfLinkFg[cx + (cy << 8)], n = t[cx + (cy << 8)];
                if (o < 16 || o > 31 || n < 16 || n > 31 || (o & 3) || (n & 3) || o == n || ((o - 16) >> 3) != ((n - 16) >> 3))
                    continue;
                TF_SetBlock(cx, cy, o);
                ++blocks;
            }
    }
    printf("TF: links: %d loop triggers + %d R7 loop blocks set as in %s, %d platforms in phase%s %.3f ms\n", trigs, blocks, tfLinkFolder, plats,
           tfLinkPlatformUnder ? " (standing on one)" : "", NowMs() - t0);
}

// map (#26): the period's object table and foreground layout as the player left them
static void TF_MapWorldView(int pos, TFMapSnapView *v)
{
    v->worldEnts = NULL;
    v->worldFg   = NULL;
    if (!TF_WorldOn())
        return;
    TFPeriodWorld *w = TF_WorldFor(tfWorldList, pos, false);
    if (!w || !w->saved || (int)w->ents.size() != ENTITY_COUNT - 32)
        return;
    v->worldEnts = w->ents.data();
    if (!w->fg.empty()) {
        v->worldFg  = w->fg.data();
        v->worldFgW = w->fgW;
        v->worldFgH = w->fgH;
    }
}

int TF_MapGone(int *x, int *y, int *kind, int max)
{
    if (!TF_WorldOn() || tfObjCont < 2)
        return 0;
    int n = 0;
    for (size_t i = 0; i < tfGone.size() && n < max; ++i, ++n) {
        x[n]    = tfGone[i].x;
        y[n]    = tfGone[i].y;
        kind[n] = tfGone[i].kind;
    }
    return n;
}

#endif

// The new-game state the save-slot menu sets before LoadStage, with the save-slot mode off (Options.GameMode 0 = no saves are
// written, like the dev stage select): 3 lives, score 0, no lamp post, no time stones, Good/Bad Future flags clear, Sonic.
static void TF_NewGameState()
{
    SetGlobalVariableByName("Options.GameMode", 0);
    SetGlobalVariableByName("Options.SaveSlot", 0);
    SetGlobalVariableByName("Player.Lives", 3);
    SetGlobalVariableByName("Player.Score", 0);
    SetGlobalVariableByName("Player.ScoreBonus", 50000);
    SetGlobalVariableByName("LampPost.Check", 0);
    SetGlobalVariableByName("Warp.XPos", 0);
    SetGlobalVariableByName("SpecialStage.TimeStones", 0);
    SetGlobalVariableByName("SpecialStage.ListPos", 0);
    SetGlobalVariableByName("Transporter_Destroyed", 0);
    SetGlobalVariableByName("MetalSonic_Destroyed", 0);
    SetGlobalVariableByName("Good_Future", 0);
    playerListPos = 0; // Sonic
}

// [TimeFlash] StartStage=R11A (a stage folder from the stage lists) boots straight into that stage as Sonic: no title, menu or
// character select. It only applies when [Dev] StartingCategory/StartingScene are the default (title); "Title" or empty = normal.
void TF_ResolveStartStage()
{
    if (!tfStartStageCfg[0] || !strcasecmp(tfStartStageCfg, "title") || Engine.startList != 0 || Engine.startStage != 0)
        return;
    for (int c = 1; c < STAGELIST_MAX; ++c)
        for (int s = 0; s < stageListCount[c]; ++s)
            if (!strcasecmp(stageList[c][s].folder, tfStartStageCfg)) {
                Engine.startList = Engine.startList_Game = c;
                Engine.startStage = Engine.startStage_Game = s;
                TF_NewGameState();
                printf("TF: quick start: StartStage=%s -> stage list %d position %d (Sonic, 3 lives, no save slot)\n", tfStartStageCfg, c, s);
                return;
            }
    printf("TF: StartStage=%s is not in the stage lists, starting at the title screen\n", tfStartStageCfg);
}

// web "Restart at level" button: start stage list c, position s from scratch (new-game state) right now
void TF_RestartAt(int c, int s)
{
    if (c == 0 && s == 0) { // #36: back to the title (the front end, or the original title with ClassicMenus)
        TF_FrontLeave();
        TF_TransCancel();
        StopMusic();
        activeStageList   = 0;
        stageListPosition = 0;
        stageMode         = STAGEMODE_LOAD;
        Engine.gameMode   = ENGINE_MAINGAME;
        printf("TF: restart at the title\n");
        return;
    }
    if (c < 1 || c >= STAGELIST_MAX || s < 0 || s >= stageListCount[c])
        return;
    TF_FrontLeave(); // a quick play: no front end, no save slot
    TF_TransCancel();
    TF_NewGameState();
    activeStageList   = c;
    stageListPosition = s;
    stageMode         = STAGEMODE_LOAD;
    Engine.gameMode   = ENGINE_MAINGAME;
    if (Engine.highResMode)
        Engine.highResMode = false;
    printf("TF: restart at stage list %d position %d (%s)\n", c, s, stageList[c][s].folder);
}
