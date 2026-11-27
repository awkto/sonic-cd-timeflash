#ifndef TIMEFLASH_H
#define TIMEFLASH_H

// TimeFlash: realtime time-period swap support (see PLAN.md).
//
// Debug swap: with `[TimeFlash] DebugSwap=true` in settings.ini (or RSDK_DEBUG_SWAP=1), F1-F4 write 1..4
// (Present/Past/Good Future/Bad Future) into the script global `TimeFlash.Request` (added by the mod's
// Data/Game/game.xml). The mod scripts act on it and set `TimeFlash.Active` before calling LoadStage().
// When LoadStage() is called with `TimeFlash.Active` set, the engine runs the stage load and the first
// update/camera/draw of the new stage inside the same frame instead of leaving a blank load frame.

#if !RETRO_USE_ORIGINAL_CODE

extern bool tfDebugSwap;       // effective value (settings.ini, overridden by RSDK_DEBUG_SWAP)
extern bool tfDebugSwapConfig; // value from settings.ini, written back unchanged
extern bool tfSnapEnabled;     // per-period snapshots (RSDK_SWAP_RELOAD=1 turns them off)
extern bool tfSwapLoading;     // ProcessStageLoad is running for a swap
extern bool tfSwapPending;     // a TimeFlash swap load was requested this frame

void TF_InitSettings();                // apply env override (call after settings.ini is read)
void TF_HotkeyRequest(int request);    // request 1..4, from F1-F4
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

void TF_ProfReset();
void TF_ProfMark(const char *name);
void TF_ProfDump(const char *label);

// Wall-clock frame time stats (frame start to end), printed at exit: swap frames vs neighbours vs the rest
void TF_FrameBegin();
void TF_FrameEnd();
void TF_FrameReport();
extern bool tfFrameIsSwap; // set while a swap runs in the current frame

#endif
#endif
