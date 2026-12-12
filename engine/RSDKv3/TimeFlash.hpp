#ifndef TIMEFLASH_H
#define TIMEFLASH_H

// TimeFlash: realtime time-period swap support (see docs/how-it-works.md).
//
// Debug swap: with `[TimeFlash] DebugSwap=true` in settings.ini (or RSDK_DEBUG_SWAP=1), F1-F4 write 1..4
// (Present/Past/Good Future/Bad Future) into the script global `TimeFlash.Request` (added by the mod's
// Data/Game/game.xml). The mod scripts act on it and set `TimeFlash.Active` before calling LoadStage().
// When LoadStage() is called with `TimeFlash.Active` set, the engine runs the stage load and the first
// update/camera/draw of the new stage inside the same frame instead of leaving a blank load frame.

#if !RETRO_USE_ORIGINAL_CODE

extern bool tfDebugSwap;       // debug keys F1-F4 (web 1-4) on: DebugKeys (or the old DebugSwap/Mode=both), env RSDK_TF_DEBUGKEYS / RSDK_DEBUG_SWAP
extern bool tfSwapOn;          // swap machinery on (snapshots, logs): hotkeys or any play mode
extern bool tfGameplay;        // any play mode (classic/modern/free): time posts warp in place
extern int tfMode;             // legacy script value TimeFlash.Mode: 0 debug, 1 gameplay, 2 both (gameplay + keys)
extern char tfModeCfg[0x20];   // settings.ini values (written back unchanged)

// ---- Play modes (issues #20-#22) ----
// GameMode=rings|free|modern|classic|debug. The names live in one table (TimeFlash.cpp tfGameModeNames) so they are easy to rename.
//   classic: vanilla time posts, the warp is the live in-place transition (the old Mode=gameplay)
//   modern:  every time post touched is one credit; pick Past/Future, the travel button arms it, it fires after
//            ModernRunFrames of top-speed running (a credit is spent on arrival)
//   free:    pick Past/Future, the travel button travels at once, any time; time posts are scenery
//   rings:   free, for RingCost rings per travel (shipped default)
//   debug:   vanilla time warp cutscene (with DebugKeys the F1-F4 keys)
// original = the unmodified game: a time post starts the Time Warp cutscene and reloads the stage (was "debug" up to 0.9.9)
//   future:  (#74) Good Future zones only: acts 1-2 load their Good Future, an act end goes on to the next act's Good Future, act 3 is
//            the Good one, time posts are scenery and there are no travel buttons (the save keeps the vanilla next Present position)
enum TFGameMode { TF_GM_ORIGINAL, TF_GM_CLASSIC, TF_GM_MODERN, TF_GM_FREE, TF_GM_RINGS, TF_GM_FUTURE, TF_GM_PAST, TF_GM_PRESENT, TF_GM_BADFUTURE, TF_GM_COUNT };
// #79: the single-period modes (FUTURE = the Good Future, "goodfuture" is an alias of the name "future"): one time period only, no travel at all.
// Their period (HUD.CurrentTimePeriod values): Present 0, Past 1, Good Future 2, Bad Future 3; -1 for the other modes (script global TimeFlash.Period).
inline bool TF_SinglePeriod(int m) { return m >= TF_GM_FUTURE && m < TF_GM_COUNT; }
inline int TF_ModePeriod(int m) { return m == TF_GM_FUTURE ? 2 : m == TF_GM_PAST ? 1 : m == TF_GM_PRESENT ? 0 : m == TF_GM_BADFUTURE ? 3 : -1; }
// Rules (#73): play rules that combine with every mode. Per save slot (TimeFlashSaves.ini [SlotN] NoBoss=1 / NoFlightAssist=1), and
// [TimeFlash] NoBoss / NoFlightAssist (env RSDK_TF_NOBOSS / RSDK_TF_NOFLIGHTASSIST) for quick play and as what a new game starts with.
// Script globals TimeFlash.NoBoss / TimeFlash.NoFlightAssist (#75: act 3 and its boss are skipped, the ending follows Metallic Madness 2;
// #76: an AI sidekick Tails does not fly or carry; none in Sonic CD).
extern bool tfNoBoss, tfNoFlightAssist, tfNoBossCfg, tfNoFlightAssistCfg;
extern bool tfNoBossNew, tfNoFlightAssistNew; // what a new save slot starts with: the ini value, the env override, or the last live change
void TF_SetRules(bool noBoss, bool noFlightAssist, bool notify); // live; a running save slot keeps its own (like the mode)
int TF_PeriodStage(int pos, int period);                // #79: a regular stage position -> the same act in that period (act 3: Good / Bad Future only)
int TF_FutureStage(int pos);                              // #74: a regular stage list position -> the Good Future of its act (zone * 10 + 2 / 6 / 8)
void TF_RulesFromBits(int bits, bool notify);             // bit 0 NoBoss, bit 1 NoFlightAssist (web Module.tfReq 500 + bits, harness tfset rules)
extern int tfGameMode;
extern char tfGameModeCfg[0x20]; // settings.ini GameMode ("" = derive from the old Mode key)
extern int tfDebugKeysCfg;       // settings.ini DebugKeys: -1 missing (use DebugSwap), 0, 1
extern int tfRingCost, tfRingCostCfg;
extern int tfModernRun, tfModernRunCfg;
// TimeFlash buttons (#27): X = Past, Y = Present, B = Future (keyboard A / S / D). What a press does depends on the mode:
// free = go to that period (B in a Future = the other Future), rings = X relative past / B relative future, modern = X / B arm.
enum { TF_BTN_PAST, TF_BTN_PRESENT, TF_BTN_FUTURE, TF_BTN_COUNT };
extern int tfKeyMap[TF_BTN_COUNT], tfPadMap[TF_BTN_COUNT];
// Rings, Present -> Future (hidden setting RingsFutureChoice): 0 vanilla (Good only if the Past machine was destroyed),
// 1 always Good, 2 toggle (Good first, B in a Future switches to the other one)
extern int tfRingsFuture;
extern char tfRingsFutureCfg[0x20];
const char *TF_GameModeName(int mode);
int TF_GameModeFromName(const char *name); // -1 if unknown
void TF_SetGameMode(int mode, bool notify); // switch live (F5 / web), pushes the script globals
void TF_CycleGameMode(int dir);             // F5 (web 5): classic -> modern -> free -> rings -> classic (debug -> classic)
void TF_ButtonsUpdate(bool past, bool present, bool future); // once per engine step from ProcessInput: held state -> press bits
bool TF_ButtonsOwnFace();                   // the TimeFlash buttons are live (modern/free/rings, in a running zone stage)
bool TF_PadOwned(int button);               // that controller button is a TimeFlash button right now (so it does not jump)
bool TF_KeyOwned(int scancode);             // the same for a keyboard key
// Soundtrack (#28): [Game] Soundtrack=jp|us|save (-1 = the save file / in-game menu decides), env RSDK_SOUNDTRACK
extern int tfSoundtrack, tfSoundtrackCfg;
void TF_ApplySoundtrackAtStart();           // after the globals and the save RAM are loaded
void TF_SetSoundtrack(int st);              // live (Android settings, web): switches the playing stage music too
// Jump sound (#60): [TimeFlash] JumpSound=cd|classic|hybrid, env RSDK_TF_JUMPSOUND (Audio.cpp)
enum TFJumpSound { TF_JUMP_CD, TF_JUMP_CLASSIC, TF_JUMP_HYBRID, TF_JUMP_COUNT };
extern int tfJumpSound, tfJumpSoundCfg;
const char *TF_JumpSoundName(int js);
int TF_JumpSoundFromName(const char *name); // -1 if unknown
void TF_JumpSoundInitSettings();            // after settings.ini
void TF_JumpSoundGlobalsLoaded();           // end of LoadGlobalSfx: find the jump's slot, load the picked sound into it
void TF_JumpSoundApply();                   // load the picked sound into the slot if it holds another one
void TF_SetJumpSound(int js);               // live (Android settings, web, harness `tfset jumpsound`)
// Jump volume (#69): [TimeFlash] JumpVolume=1-100, the pick lists offer 100 / 50 / 20 (percent of the SFX volume for the jump, any jump sound), env RSDK_TF_JUMPVOLUME
enum { TF_JUMPVOL_COUNT = 3 };
extern int tfJumpVolume, tfJumpVolumeCfg;
extern const int tfJumpVolumes[TF_JUMPVOL_COUNT]; // 100, 50, 20 (the pick list; any 1-100 is valid)
int TF_JumpVolumeIndex(int pct);                   // -1 if not one of them
void TF_SetJumpVolume(int pct, bool notice = true); // live (Android settings, web, harness `tfset jumpvolume`)
void TF_SetSpindash(int cd);                // live: [Game] OriginalControls 0 = Sonic 2 style, 1 = Sega CD style
void TF_KeyLatch(int scancode);             // SDL key-down of a TimeFlash key (short taps at low fps)
void TF_NoticeDraw();                       // short on-screen notice (mode change), SW renderer, end of DrawStageGFX
void TF_Notice(const char *text);
extern int tfRunFramesCfg;
extern bool tfDashOnlyCfg, tfWarpTransCfg;
extern int tfRunFrames;
extern bool tfDashOnly, tfWarpTrans;
int TF_FindGlobal(const char *name); // index into globalVariables, -1 if missing
int TF_GetGlobal(const char *name); // -1 if the global does not exist
extern bool tfPausePanelOff;           // TFPause.cpp: the host app draws its own pause panel
void TF_PauseState(int *out);          // 9 ints, see TFPause.cpp
bool TF_PauseSelect(int button);       // 0 continue, 1 restart, 2 exit
bool TF_PauseDrawHidden(int frame, int rectW, int rectH); // TFPause.cpp: a draw call of the hidden pause list
void TF_PauseFilterInput();            // TFPause.cpp: nothing drives the hidden pause list
void TF_PushGlobals();         // engine settings -> script globals (every stage load)
extern bool tfDebugSwapConfig; // value from settings.ini, written back unchanged
extern bool tfSnapEnabled;     // per-period snapshots (RSDK_SWAP_RELOAD=1 turns them off)
extern bool tfSwapLoading;     // ProcessStageLoad is running for a swap
extern bool tfSwapPending;     // a TimeFlash swap load was requested this frame

void TF_InitSettings();                // apply env override (call after settings.ini is read)
void TF_HotkeyRequest(int request, bool transition = false); // request 1..4, from F1-F4 (Shift: with a visual transition)
void TF_OnLoadStage();                 // from FUNC_LOADSTAGE: flags a same-frame swap if TimeFlash.Active is set

// Camera/timer state carried across a swap so the view does not recentre or snap
void TF_SaveCarryState();
void TF_RestoreCarryState();
void TF_LogSwap(double ms);
bool TF_FixSpawn();      // after a swap load: move the player to a safe spot; false = none found, roll the swap back
bool TF_CanRevert();
void TF_RevertPrepare(); // restore the pre-swap script globals and point the loader at the previous period
void TF_SetRefused();   // tell the scripts to play the 'refused' sound
void TF_LogLoad(); // one line per stage load (diagnostics)

// Phase profiling of stage loads (SDL_GetPerformanceCounter). TF_ProfReset() starts a load, TF_ProfMark(name) charges the
// time since the previous mark to `name`, TF_ProfDump(label) prints the breakdown (only when debug swap is enabled).
// Per-period snapshots: see TimeFlash.cpp
void TF_PrepareAct();                                   // before LoadStageFiles of a normal load: build all periods of the act
void TF_PostActLoad();                                  // after the load: log snapshot memory once per act
bool TF_SnapWantsCapture(int list, int pos);            // this load should be captured
void TF_SnapCaptureLoaded(int pos);                     // state just before ProcessStartupObjects
void TF_SnapCaptureResources();                         // sprite sheets after ProcessStartupObjects
void TF_SnapAbortCapture();
bool TF_SnapCanRestore(int pos);
void TF_SnapRestore(int pos);                           // replaces LoadStageFiles up to ProcessStartupObjects
void TF_SnapEndStartup();
bool TF_AnimReplay(const char *fileName);               // animation file served from the snapshot cache
struct TextMenu;
bool TF_TextReplay(TextMenu *menu, const char *filePath, byte mapCode); // static text file served from the snapshot cache
void TF_TextRecord(TextMenu *menu, const char *filePath, byte mapCode);
void TF_AnimRecordBegin();
void TF_AnimRecordEnd(const char *fileName, int fileIndex);
bool TF_SfxOwned(void *p);                              // stage SFX buffer owned by a snapshot (do not free)
void TF_StateHash(const char *label);                   // RSDK_SWAP_HASH=1 diagnostics

// ---- Object continuity between periods (issue #9, TimeFlash.cpp "Object continuity") ----
// ObjectContinuity=world|period|off (env RSDK_OBJ_CONT): period = each period's object table is kept while you are away
// (destroyed badniks, collected rings, broken monitors, platform phases stay as you left them); world = the same, plus rings
// and monitors collected in one period are gone at the same position in the other periods; off = pristine period (vanilla).
extern int tfObjCont;           // 0 off, 1 period, 2 world
extern char tfObjContCfg[0x20]; // settings.ini value (written back unchanged)
void TF_WorldLoadBegin();       // top of every ProcessStageLoad (live state is still the stage being left)
void TF_WorldPlacement();       // LoadStageFiles, just before ProcessStartupObjects: the period's pristine object placement
void TF_WorldLoadEnd();         // end of every ProcessStageLoad
void TF_WorldSwapOut();         // before a swap load: keep the period being left
void TF_WorldSwapIn();          // after a swap load (and after a rollback load): put the target period's objects back
// Period links (#37, #38): loop chunk swapper state and platform phases follow the period you left
void TF_LinkSwapOut();          // before a swap load, after TF_WorldSwapOut
void TF_LinkSwapIn();           // after TF_WorldSwapIn
extern bool tfLinkPlatformUnder; // the player stood on a platform that is linked into the new period (TF_FixSpawn)


// ---- Level map (issue #26, TFMap.cpp) ----
// Read-only view of one period's snapshot (TimeFlash.cpp) for the map. Pointers stay valid until the next stage load.
struct TFMapSnapView {
    int pos;
    bool drawable; // post-startup tables are there (objects can be drawn with this period's scripts)
    const int *code; int codePos; const int *jumps; int jumpPos;
    const void *scriptFuncs; size_t scriptFuncsSize; int scriptFunctionCount;
    const ObjectScript *objScripts; const char (*typeNames)[0x40];
    const SpriteFrame *frames; int frameCount;
    const AnimationFile *animFiles; int animFileCount;
    const SpriteAnimation *anims; int animCount;
    const SpriteFrame *animFrames; int animFrameCount;
    const Hitbox *hitboxes; int hitboxCount;
    const GFXSurface *surfaces; const byte *gfx; int gfxPos;
    const byte *tileset; const Tiles128x128 *chunks;
    const byte *layerHeader[LAYER_COUNT]; size_t layerHeaderSize;
    const byte *layerTiles[LAYER_COUNT]; size_t layerTilesSize[LAYER_COUNT];
    const byte *layerScroll[LAYER_COUNT]; size_t layerScrollSize[LAYER_COUNT];
    bool layerFull[LAYER_COUNT];
    const byte *activeLayers; byte midPoint;
    const LineScroll *hpar, *vpar;
    const ushort *pal16;          // PALETTE_COUNT banks after the startup scripts
    const PaletteEntry *pal32;
    const Entity *ents;           // ENTITY_COUNT, after the startup scripts (pristine)
    const Entity *worldEnts;      // slots 32..ENTITY_COUNT-1 as the player left this period (object continuity), or NULL
    const ushort *worldFg; int worldFgW, worldFgH; // foreground layout as left, or NULL
};
int TF_MapGroup(int *pos);                         // the act's periods that have snapshots (stage list positions), 0 = none
int TF_MapGroupList();                             // their stage list
bool TF_MapSnap(int pos, TFMapSnapView *v);        // false if that period has no complete snapshot
int TF_MapGone(int *x, int *y, int *kind, int max); // rings (kind 0) / monitors (1) collected anywhere in this act (ObjectContinuity=world)
extern bool tfMapPaused;                           // the map overlay is open: the main loop is parked
extern bool tfMapCapturing;                        // an object is being drawn for the map (no sounds, private random numbers, no additive ink)
void TF_MapParked();                               // main loop, every frame while parked
void TF_MapUnparked();                             // main loop, first frame after the map closed
int TF_MapRand();
void TF_MapSelfTest(const char *arg);              // harness `<frame> map`: open, every period, capture, render, close (timings + state hash)

void TF_ProfReset();
void TF_ProfMark(const char *name);
void TF_ProfDump(const char *label);

// Wall-clock frame time stats (frame start to end), printed at exit: swap frames vs neighbours vs the rest
void TF_FrameBegin();
void TF_FrameEnd();
void TF_FrameReport();
extern bool tfFrameIsSwap; // set while a swap runs in the current frame

// ---- Visual transition between periods (issue #14, TFTransition.cpp) ----
// The gameplay swap stays instant; for TransitionFrames frames after a transition swap the old period's terrain is
// shown through a time-varying mask. Live mode: the old period's tile layers are drawn every frame from a copy taken at
// the swap (TFDrawSet below) and composited slot by slot, so objects/sprites of the new period stay on top of both.
// Frozen mode: the last pre-HUD frame is moved with the camera and composited before the HUD. SW renderer only.
// engine ids (also the Android JNI ids and the TransitionPool bit numbers): new styles are appended, the cycle order
// (9 / F6) is tfStyleCycle in TFTransition.cpp; instant = the old hard cut
enum TFTransStyle {
    TF_TRANS_INSTANT,
    TF_TRANS_TILES,
    TF_TRANS_SWEEP,
    TF_TRANS_WIND,
    TF_TRANS_RIP,
    TF_TRANS_RADIAL,
    TF_TRANS_DITHER,
    TF_TRANS_BLINDS,
    TF_TRANS_ANCHORED,  // #43: tiles fixed to the map
    TF_TRANS_WARPSTRIP, // #45: a strip of the vanilla time-warp background slides across
    TF_TRANS_COUNT
};
#define TF_TRANS_ALL_ANIMATED (((1u << TF_TRANS_COUNT) - 1) & ~(1u << TF_TRANS_INSTANT))

// Data the SW tile-layer draw functions read. Normally points at the live globals; during a ghost draw it points at the
// old period's copy.
struct TFDrawSet {
    TileLayer *layouts;
    byte *activeLayers;
    byte *midPoint;
    LineScroll *hpar, *vpar;
    Tiles128x128 *chunks;
    byte *tileset;
    ushort (*pal)[PALETTE_SIZE];
    PaletteEntry (*pal32)[PALETTE_SIZE];
    int *lastX, *lastY;
};
extern TFDrawSet *tfDraw;

extern int tfTransStyle;       // current single style (settings.ini TransitionStyle, cycled with F6 / 9)
// #44 random pool: TransitionStyle=a,b,c (2 or more styles) or random (every animated style) picks one per time travel
extern bool tfTransRandom;     // the current choice is "random from tfTransPool"
extern unsigned tfTransPool;   // bit per TFTransStyle
extern int tfTransFrames;      // duration in frames at the normal speed (TransitionFrames)
// TransitionSpeed=normal|slow|slower (#28): scales the duration, independent of the style (env RSDK_TRANS_SPEED)
enum { TF_TSPEED_NORMAL, TF_TSPEED_SLOW, TF_TSPEED_SLOWER, TF_TSPEED_COUNT };
extern int tfTransSpeed;
extern char tfTransSpeedCfg[0x20];
const char *TF_TransSpeedName(int speed);
void TF_TransSetSpeed(int speed, bool notify);
int TF_TransFramesNow();       // tfTransFrames scaled by the speed
extern bool tfTransLive;       // live dual render (TransitionLive), else frozen frame
extern char tfTransStyleCfg[0x100]; // settings.ini values (written back unchanged)
extern int tfTransFramesCfg;
extern char tfTransRipDirCfg[0x100]; // settings.ini TransitionRipDir: motion|reverse|ltr|rtl
extern bool tfTransLiveCfg;
extern bool tfTransWanted;     // the pending swap request came from a transition key
const char *TF_TransStyleName(int style);
int TF_TransStyleFromName(const char *name);
void TF_TransInitSettings();   // env overrides RSDK_TRANS_STYLE / RSDK_TRANS_FRAMES / RSDK_TRANS_LIVE
void TF_TransCycleStyle(int dir = 1); // F6 / 9: next style (dir -1 = previous)
void TF_TransSetStyle(int style);     // Android settings page: pick one directly
void TF_TransSetPool(unsigned mask);  // #44: 1 bit = that style, 2+ bits = random from them (Android, web)
// "tiles" or "tiles,anchored,wind" (the TransitionStyle value of the current choice)
const char *TF_TransChoiceName();
// parse a TransitionStyle value (one name, a comma list, or random); returns the style bits, 0 = invalid
unsigned TF_TransParseChoice(const char *s);
void TF_TransWebPoll();        // web: the page asked for a cycle (button)
// ---- Camera style (#42): [TimeFlash] CameraStyle=classic|mania (env RSDK_TF_CAMERA), TFCamera.cpp ----
// classic = the Sonic CD camera as it is; mania = Sonic Mania's vertical follow (32 px air window that eases shut on the
// ground, 24 px a frame, look up/down 96 px). CameraOffsetY (ini only, mania only, env RSDK_TF_CAMERA_OFFSETY): px the
// focus row sits below Mania's (0 = Mania exactly; positive = Sonic lower on the screen).
enum { TF_CAM_CLASSIC, TF_CAM_MANIA, TF_CAM_COUNT };
extern int tfCameraStyle;
extern char tfCameraStyleCfg[0x20];
extern int tfCameraOffsetY, tfCameraOffsetYCfg;
const char *TF_CameraStyleName(int style);
int TF_CameraStyleFromName(const char *name); // -1 if unknown
void TF_CameraInitSettings();
void TF_SetCameraStyle(int style, bool notify); // live (Android settings, web, harness `tfset camera`)
void TF_CameraStageLoad();                      // start of every stage load (a swap keeps the camera state)
struct Player;
bool TF_CameraManiaY(Player *player);           // the vertical camera for CameraStyle=mania; false = run the classic code
// ---- Zoom out (#52): [TimeFlash] Zoom=0|1|2 (env RSDK_TF_ZOOM), TFZoom.cpp ----
// 0 = the default view, 1 / 2 = a 1.25x / 1.5x larger screen (300 / 360 lines, same aspect ratio) scaled into the same window, zones only.
enum { TF_ZOOM_COUNT = 3 };
enum { TF_ZOOM_ANCHOR_NONE, TF_ZOOM_ANCHOR_CENTRE, TF_ZOOM_ANCHOR_HUD };
extern int tfZoomLevel, tfZoomCfg, tfZoomKey, tfZoomAnchor;
void TF_ZoomInitSettings();
void TF_SetZoom(int level, bool notify); // live (key, Android, web, harness `tfset zoom`)
void TF_ZoomCycle(int dir);              // the zoom key: Default -> Zoom 1 -> Zoom 2 (dir -1 = back)
bool TF_ZoomApplied();                   // the screen is zoomed now
int TF_ZoomBaseWidth();                  // the unzoomed screen width
int TF_ZoomHeight(int level);
void TF_ZoomBaseChanged(int width);      // #34 width change while zoomed
void TF_ZoomStep();                      // every engine step: live changes, leaving a zone
void TF_ZoomStageLoad();                 // start of a stage load
void TF_ZoomDrawObject(int type);        // DrawObjectList: the anchor of this object's screen-space draws
int TF_ZoomScreenY(int y);               // screen-space y of a 240-line layout for the object being drawn
void TF_ZoomScreenRect(int &y, int &h);
void TF_ZoomDrawBegin();                 // start of DrawStageGFX
extern int tfZoomWrapRows;               // #52: zoomed in a vertical wrap section: the loop's length (foreground rows past the end)
void TF_ZoomObjectRan(int type);         // #52: ProcessObjects, after an object's main
void TF_ZoomCameraBegin();               // #52: before the camera update: a vertical wrap section lets it go lower
void TF_ZoomCameraEnd();                 // #52: after the camera update
void TF_CameraReset();                   // TFCamera.cpp: the Mania camera starts again from the picture
extern char tfStartStageCfg[0x100]; // settings.ini [TimeFlash] StartStage (R11A, ... or Title)
void TF_RestartAt(int list, int pos); // web: restart at a stage from scratch
void TF_ResolveStartStage();   // StartStage -> starting stage list / position, with a clean new-game state
void TF_TransToggleLive();     // F7: live / frozen
void TF_TransBegin();          // at a swap, before the new period is loaded (live state is still the old period)
void TF_TransCancel();         // swap refused/rolled back, normal stage load, instant swap
bool TF_TransActive();
// DrawStageGFX hooks
void TF_TransFrameBegin();     // start of DrawStageGFX: advance, build the mask
void TF_TransPreLayer(int slot);
void TF_TransPostLayer(int slot);
void TF_TransPreHUD();         // before the top draw lists (HUD): frozen composite, edge effects, frozen capture

// ---- Android app bridge (issue #24, TFAndroid.cpp) ----
// Held on-screen buttons, sent by the Java TouchControlsView (the action each on-screen button triggers is chosen there,
// android/app/src/main/assets/controls_layout.json). Keep in sync with TouchControlsView.java.
enum {
    TF_TOUCH_UP     = 1 << 0,
    TF_TOUCH_DOWN   = 1 << 1,
    TF_TOUCH_LEFT   = 1 << 2,
    TF_TOUCH_RIGHT  = 1 << 3,
    TF_TOUCH_JUMP   = 1 << 4, // engine button A
    TF_TOUCH_START  = 1 << 5,
    TF_TOUCH_PAST    = 1 << 6, // TimeFlash X: Past
    TF_TOUCH_FUTURE  = 1 << 7, // TimeFlash B: Future (in the menus: button B / back)
    TF_TOUCH_PRESENT = 1 << 8, // TimeFlash Y: Present
    TF_TOUCH_FF      = 1 << 9, // fast-forward while held (#33); not a game button
};
int TF_TouchHeldRaw();        // what the pad holds right now (UI thread value, not the per-step copy)
void TF_TouchStep();          // start of ProcessInput: held + latched taps for this step
int TF_TouchMask();
bool TF_TouchHeld(int input); // INPUT_UP .. INPUT_START
void TF_AndroidLogInit();     // Android: stdout / stderr -> logcat tag "TimeFlashEngine" (once, at start)
void TF_AndroidPoll();        // once per frame: apply a mode / transition / speed / soundtrack / spindash picked on the settings page

// ---- Fast-forward while held (#33) and skippable act end (#32), TFFast.cpp ----
// [TimeFlash] FastForwardSpeed=2|3|4|6 (default 4, env RSDK_TF_FFSPEED): engine steps per displayed frame while the fast-forward
// input is held: KeyFastForward (SDL scancode, default 43 Tab), PadFastForward (controller button, default ZR = right trigger),
// the Android >> button (TF_TOUCH_FF), the web page's hold button (Module.tfFF). Each step is a whole engine frame (input, update,
// draw), only the last one is shown, so the game state is exactly what normal speed gives with the same per-step input.
// [TimeFlash] SkipActEnd=true|false (default true, env RSDK_TF_SKIPACTEND): jump / Start during the sign post spin, the boss
// capsule run-out or the results tally adds the bonuses at once and goes on to the next act (scripts: TimeFlash.SkipEnd).
extern int tfFFSpeed, tfFFSpeedCfg, tfFFKey, tfFFPad;
extern int tfSkipActEnd, tfSkipActEndCfg;
void TF_FastInitSettings();      // env overrides, after settings.ini
int TF_FastSteps();              // once per displayed frame, after ProcessEvents: engine steps to run (1 = normal)
void TF_FastFrameEnd(int steps); // after the steps, before FlipScreen: the >> marker
void TF_SetFastSpeed(int speed); // live (Android settings, web)
bool TF_SkipOwnsStart();        // #48: Start is the act-end skip right now (no pause)
void TF_SetSkipActEnd(int on);   // live
void TF_FastPushGlobals();       // from TF_PushGlobals: TimeFlash.SkipEnd
void TF_FastPoll();              // once per frame: Android / web requests
// On-screen skip (TFFast.cpp): what a skip button would skip now and the skip, for hosts whose Start is their own pause
enum TFSkipKinds { TF_SKIP_NONE = 0, TF_SKIP_ACTEND = 1, TF_SKIP_TITLECARD = 2, TF_SKIP_VIDEO = 3, TF_SKIP_CREDITS = 4 };
#define TF_SKIP_HURRY (16)       // engine steps per shown frame while running through the title card
int TF_SkipKind();               // any thread: TF_SKIP_* as of the last engine step
void TF_SkipRequest();           // any thread: skip what is skippable at the next step (ignored when nothing is)
int TF_SkipInput();              // ProcessInput, every step: TF_TOUCH_START when this step presses the skip's Start
int TF_SkipHurrySteps();         // engine steps per shown frame while running through the title card, 0 = none
bool TF_SkipHurryOver();         // between those steps: the title card is gone, show this frame

// ---- Front end (#36, TFFront.cpp; UI toolkit TFUI.cpp) ----
// Our own title / new game / load game with 8 save slots, drawn by TFUI over the game picture. It replaces every load of the
// original title or main menu (presentation stages 0 / 1) unless [TimeFlash] ClassicMenus=true (env RSDK_TF_CLASSICMENUS).
extern bool tfClassicMenus, tfClassicMenusCfg;
extern bool tfNativeFront, tfNativeFrontCfg; // the Android app draws the title and slots itself (TFFront.cpp)
extern char tfNativeStartCfg[0x80];
void TF_FrontInitSettings();     // after settings.ini
bool TF_FrontInterceptLoad();    // ProcessStage, STAGEMODE_LOAD: true = the front end opened instead of the title / menu stage
bool TF_FrontActive();           // the front end runs instead of ProcessStage
bool TF_FrontVisible();          // its UI layer is shown
void TF_FrontUpdate();           // one engine step of the front end (input, animation)
void TF_FrontClose();
void TF_FrontLeave();            // a quick play / restart from outside the menus: close the front end, end the save slot game
bool TF_FrontEvent(SDL_Event *e); // ProcessEvents: pointer / Esc for the menus, true = consumed
void TF_FrontGameTick();         // one engine step of a running stage (play time of the save slot)
void TF_FrontOnSaveWrite();      // WriteSaveRAMData succeeded: the sidecar fields of the slot being played
bool TF_FrontSlotActive();       // a game started from a save slot is running (its mode is locked)
void TF_FrontBackKey(bool mayQuit); // the Android Back key: the menus' back, quit on the title, settings elsewhere
bool TF_AtomicReplace(const char *tmp, const char *path); // rename over (atomic save writes)

#endif
#endif
