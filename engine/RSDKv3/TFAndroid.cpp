#include "RetroEngine.hpp"

// TimeFlash Android app (issue #24): the bridge between the Java shell (android/, package dev.awkto.timeflash) and the engine.
// - on-screen controls: TouchControlsView sends a bitmask of held actions (TF_TOUCH_*), merged into ProcessInput
// - live settings: the gear page sets the play mode / transition / speed / soundtrack / spindash; applied on the engine thread at the start of the next frame
// The Java side runs on the UI thread, the engine on SDL's thread, so everything crosses through atomics.
// Compiled on every platform (the state is just zero elsewhere); the JNI exports exist only on Android.

#if !RETRO_USE_ORIGINAL_CODE

#include <atomic>
#if RETRO_PLATFORM == RETRO_ANDROID
#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#endif

static std::atomic<int> tfTouchMask(0);  // held now (UI thread)
static std::atomic<int> tfTouchLatch(0); // pressed since the last engine step: a tap shorter than a frame still counts once
static std::atomic<int> tfReqMode(-1);
static std::atomic<int> tfReqStyle(-1);
static std::atomic<int> tfReqPool(-1); // #44: style bits (1 = that style, 2+ = random from them)
static std::atomic<int> tfReqSpeed(-1);
static std::atomic<int> tfReqSoundtrack(-1);
static std::atomic<int> tfReqSpindash(-1);
static std::atomic<int> tfReqFullscreen(-1);
static std::atomic<int> tfReqCamera(-1);
static std::atomic<int> tfReqZoom(-1); // #52
static std::atomic<int> tfReqJump(-1); // #60
static std::atomic<int> tfReqJumpVol(-1); // #69
static std::atomic<int> tfReqMusicVol(-1), tfReqSfxVol(-1); // the host app's global Music / SFX sliders, 0-100
static std::atomic<int> tfReqQuit(0);  // the settings page's Quit game / Restart game now: end the run from the engine thread
static std::atomic<int> tfReqBack(0);  // a Back key press: 1 from a gamepad, 2 the system Back (TF_FrontBackKey decides what it does)
static int tfTouchStep = 0; // what this engine step sees

void TF_TouchStep() { tfTouchStep = tfTouchMask.load() | tfTouchLatch.exchange(0); }
int TF_TouchMask() { return tfTouchStep; }
int TF_TouchHeldRaw() { return tfTouchMask.load(); }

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
        // the TimeFlash buttons have nothing to do in the menus (title, main menu, time attack, ... = the presentation stage
        // list), so there the on-screen B (Future) is button B (back), which the pad otherwise has no room for. A is the only jump.
        case INPUT_BUTTONB: return (m & TF_TOUCH_FUTURE) && activeStageList == STAGELIST_PRESENTATION;
        case INPUT_START: return m & TF_TOUCH_START;
        default: return false;
    }
}

#if RETRO_PLATFORM == RETRO_ANDROID
// The engine and the TimeFlash code report with printf (swaps, music sync, settings); on Android stdout goes nowhere, so a pipe
// carries it to logcat line by line (adb logcat -s TimeFlashEngine). Useful for bug reports and the emulator tests.
static int tfLogPipe[2];
static void *TF_LogPump(void *)
{
    char buf[1024];
    size_t used = 0;
    ssize_t n;
    while ((n = read(tfLogPipe[0], buf + used, sizeof(buf) - 1 - used)) > 0) {
        used += n;
        buf[used] = 0;
        char *start = buf, *nl;
        while ((nl = strchr(start, '\n'))) {
            *nl = 0;
            __android_log_write(ANDROID_LOG_INFO, "TimeFlashEngine", start);
            start = nl + 1;
        }
        used -= start - buf;
        memmove(buf, start, used);
        if (used >= sizeof(buf) - 1) { // a very long line: flush it as it is
            buf[used] = 0;
            __android_log_write(ANDROID_LOG_INFO, "TimeFlashEngine", buf);
            used = 0;
        }
    }
    return NULL;
}
#endif

void TF_AndroidLogInit()
{
#if RETRO_PLATFORM == RETRO_ANDROID
    static bool done = false;
    if (done || pipe(tfLogPipe) != 0)
        return;
    done = true;
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    dup2(tfLogPipe[1], 1);
    dup2(tfLogPipe[1], 2);
    pthread_t t;
    if (pthread_create(&t, NULL, TF_LogPump, NULL) == 0)
        pthread_detach(t);
#endif
}

void TF_AndroidPoll()
{
    int mode = tfReqMode.exchange(-1);
    if (mode >= 0 && mode < TF_GM_COUNT && mode != tfGameMode)
        TF_SetGameMode(mode, true);
    int style = tfReqStyle.exchange(-1);
    if (style >= 0 && style < TF_TRANS_COUNT && style != tfTransStyle)
        TF_TransSetStyle(style);
    int pool = tfReqPool.exchange(-1);
    if (pool > 0)
        TF_TransSetPool((unsigned)pool);
    int speed = tfReqSpeed.exchange(-1);
    if (speed >= 0 && speed != tfTransSpeed)
        TF_TransSetSpeed(speed, true);
    int st = tfReqSoundtrack.exchange(-1);
    if (st >= 0 && st != tfSoundtrack)
        TF_SetSoundtrack(st);
    int sd = tfReqSpindash.exchange(-1);
    if (sd >= 0 && sd != controlMode)
        TF_SetSpindash(sd);
    int cam = tfReqCamera.exchange(-1);
    if (cam >= 0 && cam < TF_CAM_COUNT && cam != tfCameraStyle)
        TF_SetCameraStyle(cam, true);
    int zoom = tfReqZoom.exchange(-1);
    if (zoom >= 0 && zoom < TF_ZOOM_COUNT && zoom != tfZoomLevel)
        TF_SetZoom(zoom, true); // #52: applied by TF_ZoomStep (at once in a running zone)
    int js = tfReqJump.exchange(-1);
    if (js >= 0 && js < TF_JUMP_COUNT && js != tfJumpSound)
        TF_SetJumpSound(js); // #60: swaps the jump's sound slot here, on the engine thread
    int jv = tfReqJumpVol.exchange(-1);
    if (jv >= 1 && jv <= 100 && jv != tfJumpVolume)
        TF_SetJumpVolume(jv); // #69
    int mv = tfReqMusicVol.exchange(-1);
    if (mv >= 0 && mv <= 100)
        bgmVolume = mv * MAX_VOLUME / 100; // live; the jump volume still scales on top of the SFX volume
    int sv = tfReqSfxVol.exchange(-1);
    if (sv >= 0 && sv <= 100)
        sfxVolume = sv * MAX_VOLUME / 100;
    if (tfReqQuit.exchange(0) > 0 && Engine.gameMode != ENGINE_EXITGAME) {
        TF_FrontLeave(); // the slot's play time into the sidecar first
        printf("TF: quit requested by the app\n");
        Engine.gameMode = ENGINE_EXITGAME;
    }
    int back = tfReqBack.exchange(0);
    if (back > 0)
        TF_FrontBackKey(back == 2);
#if RETRO_USING_SDL2
    int fs = tfReqFullscreen.exchange(-1);
    if (fs >= 0 && Engine.window) {
        // #28: only the SDL window style; on Android SDL turns this into SDLActivity's immersive / normal system UI, and the
        // surface (and so the picture) follows the new size by itself
        SDL_SetWindowFullscreen(Engine.window, fs ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        Engine.isFullScreen = fs != 0;
        printf("TF: full screen %s\n", fs ? "on" : "off");
    }
#endif
}

#if RETRO_PLATFORM == RETRO_ANDROID
extern "C" {
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetTouchPad(JNIEnv *, jclass, jint mask)
{
    int old = tfTouchMask.exchange(mask);
    tfTouchLatch.fetch_or(mask & ~old);
}
// engine order: 0 original, 1 classic, 2 modern, 3 free, 4 rings (TFGameMode)
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetGameMode(JNIEnv *, jclass, jint mode) { tfReqMode.store(mode); }
// #58: what the on-screen face buttons do right now: the play mode (TFGameMode), + 16 in the menus (the presentation stage list,
// where B is back). Read from the UI thread a few times a second; plain ints, a stale value only means one late redraw.
JNIEXPORT jint JNICALL Java_dev_awkto_timeflash_GameActivity_nativeControlMode(JNIEnv *, jclass)
{
    return tfGameMode | (activeStageList == STAGELIST_PRESENTATION ? 16 : 0);
}
// engine order: instant tiles sweep wind rip radial dither blinds anchored warpstrip (TFTransStyle)
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetTransition(JNIEnv *, jclass, jint style) { tfReqStyle.store(style); }
// #44: bit per engine style id; one bit = that style, two or more = a random one of them on every time travel
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetTransitionPool(JNIEnv *, jclass, jint mask) { tfReqPool.store(mask); }
// #28: 0 normal, 1 slow, 2 slower
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetTransitionSpeed(JNIEnv *, jclass, jint speed) { tfReqSpeed.store(speed); }
// #28: 0 JP/EU, 1 US
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetSoundtrack(JNIEnv *, jclass, jint st) { tfReqSoundtrack.store(st); }
// #28: 0 Sonic 2 style (modern), 1 Sega CD style (classic)
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetSpindash(JNIEnv *, jclass, jint cd) { tfReqSpindash.store(cd); }
// #28: 1 immersive full screen, 0 system bars visible
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetFullscreen(JNIEnv *, jclass, jint fs) { tfReqFullscreen.store(fs); }
// #42: 0 classic, 1 mania
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetCameraStyle(JNIEnv *, jclass, jint cam) { tfReqCamera.store(cam); }
// #52: 0 default view, 1 zoom 1 (1.25x), 2 zoom 2 (1.5x)
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetZoom(JNIEnv *, jclass, jint level) { tfReqZoom.store(level); }
// #60: jump sound 0 Sonic CD, 1 Sonic 3 style (classic), 2 hybrid
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetJumpSound(JNIEnv *, jclass, jint js) { tfReqJump.store(js); }
// #69: jump volume, percent (any 1-100; the pick list is 100, 50, 20)
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetJumpVolume(JNIEnv *, jclass, jint pct) { tfReqJumpVol.store(pct); }
// Music / SFX volume, percent 0-100, live (the settings.ini BGMVolume / SFXVolume only set the start value)
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetMusicVolume(JNIEnv *, jclass, jint pct) { tfReqMusicVol.store(pct); }
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetSfxVolume(JNIEnv *, jclass, jint pct) { tfReqSfxVol.store(pct); }
// the Back key: back in the title menus, quit on the title itself (not from a gamepad), the settings page in a stage (next frame)
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeQuit(JNIEnv *, jclass) { tfReqQuit.store(1); }
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeBackKey(JNIEnv *, jclass, jboolean mayQuit) { tfReqBack.store(mayQuit ? 2 : 1); }
}
#endif

#endif
