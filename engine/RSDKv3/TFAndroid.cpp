#include "RetroEngine.hpp"

// TimeFlash Android app (issue #24): the bridge between the Java shell (android/, package dev.awkto.timeflash) and the engine.
// - on-screen controls: TouchControlsView sends a bitmask of held actions (TF_TOUCH_*), merged into ProcessInput
// - live settings: the gear page sets the play mode / transition; applied on the engine thread at the start of the next frame
// The Java side runs on the UI thread, the engine on SDL's thread, so everything crosses through atomics.
// Compiled on every platform (the state is just zero elsewhere); the JNI exports exist only on Android.

#if !RETRO_USE_ORIGINAL_CODE

#include <atomic>

static std::atomic<int> tfTouchMask(0);  // held now (UI thread)
static std::atomic<int> tfTouchLatch(0); // pressed since the last engine step: a tap shorter than a frame still counts once
static std::atomic<int> tfReqMode(-1);
static std::atomic<int> tfReqStyle(-1);
static int tfTouchStep = 0; // what this engine step sees

void TF_TouchStep() { tfTouchStep = tfTouchMask.load() | tfTouchLatch.exchange(0); }
int TF_TouchMask() { return tfTouchStep; }

bool TF_TouchHeld(int input)
{
    int m = TF_TouchMask();
    if (!m)
        return false;
    switch (input) {
        case INPUT_UP: return m & TF_TOUCH_UP;
        case INPUT_DOWN: return m & TF_TOUCH_DOWN;
        case INPUT_LEFT: return m & TF_TOUCH_LEFT;
        case INPUT_RIGHT: return m & TF_TOUCH_RIGHT;
        case INPUT_BUTTONA: return m & TF_TOUCH_JUMP;
        // the travel button has nothing to do in the menus (title, main menu, time attack, ... = the presentation stage list),
        // so there it is button B (back), which the on-screen pad otherwise has no room for
        case INPUT_BUTTONB: return (m & TF_TOUCH_TRAVEL) && activeStageList == STAGELIST_PRESENTATION;
        case INPUT_START: return m & TF_TOUCH_START;
        default: return false;
    }
}

void TF_AndroidPoll()
{
    int mode = tfReqMode.exchange(-1);
    if (mode >= 0 && mode < TF_GM_COUNT && mode != tfGameMode)
        TF_SetGameMode(mode, true);
    int style = tfReqStyle.exchange(-1);
    if (style >= 0 && style < TF_TRANS_COUNT && style != tfTransStyle)
        TF_TransSetStyle(style);
}

#if RETRO_PLATFORM == RETRO_ANDROID
extern "C" {
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetTouchPad(JNIEnv *, jclass, jint mask)
{
    int old = tfTouchMask.exchange(mask);
    tfTouchLatch.fetch_or(mask & ~old);
}
// engine order: 0 debug, 1 classic, 2 modern, 3 free, 4 rings (TFGameMode)
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetGameMode(JNIEnv *, jclass, jint mode) { tfReqMode.store(mode); }
// engine order: instant tiles sweep wind rip radial dither blinds (TFTransStyle)
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetTransition(JNIEnv *, jclass, jint style) { tfReqStyle.store(style); }
}
#endif

#endif
