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
extern bool tfSwapPending;     // a TimeFlash swap load was requested this frame

void TF_InitSettings();                // apply env override (call after settings.ini is read)
void TF_HotkeyRequest(int request);    // request 1..4, from F1-F4
void TF_OnLoadStage();                 // from FUNC_LOADSTAGE: flags a same-frame swap if TimeFlash.Active is set

// Camera/timer state carried across a swap so the view does not recentre or snap
void TF_SaveCarryState();
void TF_RestoreCarryState();
void TF_LogSwap(double ms);
void TF_LogLoad(); // one line per stage load (diagnostics)

#endif
#endif
