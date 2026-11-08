#ifndef TESTHARNESS_H
#define TESTHARNESS_H

// Deterministic headless test harness (TimeFlash). Everything here is driven by
// environment variables and does nothing when none are set.
//
//   RSDK_FIXED_FPS=N     pace the main loop at N frames/s (works without vsync, e.g. Xvfb)
//   RSDK_TURBO=1         no pacing at all; results only depend on the engine frame count
//   RSDK_EXIT_FRAME=N    exit cleanly after N engine frames
//   RSDK_INPUT=<file>    scripted input, lines: "<frame> <button> down|up" ('#' comments)
//                        button: up down left right A B C start, or any SDL scancode name (F1, Return, ...)
//   RSDK_SHOT_FRAMES=a,b RSDK_SHOT_DIR=dir   dump the rendered frame (software renderer) as PNG
//   RSDK_TRACE=1|<file>  one line per frame (stdout with "TRACE " prefix, or a file)
//   RSDK_SEED=N          rand() seed (default 1 whenever the harness is active)

#if !RETRO_USE_ORIGINAL_CODE

extern bool thActive; // any harness variable set

void TH_Init();
bool TH_Paced();                 // harness overrides the normal vsync/refresh pacing
bool TH_Pace();                  // true => skip this loop iteration (not time yet)
void TH_BeginFrame();            // apply scripted input for the current frame
void TH_EndFrame();              // trace + screenshot (call before FlipScreen)
bool TH_ShouldExit();            // call after the frame is done; advances the frame counter
void TH_Shutdown();
const byte *TH_KeyState(const byte *real, int length); // keyboard state with injected keys applied
unsigned TH_Seed();

extern int thFrame;

#endif
#endif
