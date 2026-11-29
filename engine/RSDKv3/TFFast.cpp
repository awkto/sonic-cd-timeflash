#include "RetroEngine.hpp"

// TimeFlash: fast-forward while held (#33) and the skippable act end (#32). See TimeFlash.hpp for the settings.
//
// Fast-forward runs whole engine steps (ProcessEvents, input, update, draw: the same as a normal frame) several times per
// displayed frame and shows only the last one (RetroEngine::Run). Nothing in the game logic knows about it, so the game state
// after N steps is the same at any speed, given the same input per step (tests/check_skip_ff.sh). Music keeps playing at its
// normal speed (the stream is clocked by the audio device, as in Sonic Mania's fast-forward); sound effects fire as often as
// the steps ask for them.

#if !RETRO_USE_ORIGINAL_CODE

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include <atomic>

#if RETRO_USING_SDL2
bool getControllerButton(byte buttonID); // Input.cpp
#endif

int tfFFSpeed = 4, tfFFSpeedCfg = 4;
int tfFFKey = 43;  // SDL_SCANCODE_TAB
int tfFFPad = -2;  // -2 right trigger, -3 left trigger, -1 none, else an SDL controller button
int tfSkipActEnd = 1, tfSkipActEndCfg = 1;

static std::atomic<int> tfReqFFSpeed(-1), tfReqSkip(-1);
static int tfWebFF = 0;      // web page hold button (Module.tfFF)
static bool tfFFWasOn = false;

static int TF_FastClamp(int s) { return s < 2 ? 2 : (s > 8 ? 8 : s); }

void TF_FastInitSettings()
{
    // env overrides are for this run only (the *Cfg values are what settings.ini gets back)
    tfFFSpeed    = TF_FastClamp(tfFFSpeedCfg);
    tfSkipActEnd = tfSkipActEndCfg ? 1 : 0;
    if (const char *e = getenv("RSDK_TF_FFSPEED"))
        tfFFSpeed = TF_FastClamp(atoi(e));
    if (const char *e = getenv("RSDK_TF_SKIPACTEND"))
        tfSkipActEnd = (!strcmp(e, "1") || !strcmp(e, "true")) ? 1 : 0;
    printf("TF: fast-forward %dx (key %d, pad %d), skip act end %s\n", tfFFSpeed, tfFFKey, tfFFPad, tfSkipActEnd ? "on" : "off");
}

static bool TF_FastHeld()
{
#if RETRO_USING_SDL2
    int length       = 0;
    const byte *keys = TH_KeyState(SDL_GetKeyboardState(&length), length); // the harness injects keys here
    if (tfFFKey > 0 && tfFFKey < length && keys[tfFFKey])
        return true;
    int pad = tfFFPad == -2 ? SDL_CONTROLLER_BUTTON_ZR : tfFFPad == -3 ? SDL_CONTROLLER_BUTTON_ZL : tfFFPad;
    if (pad >= 0 && getControllerButton(pad))
        return true;
#endif
    if (TF_TouchHeldRaw() & TF_TOUCH_FF)
        return true;
    return tfWebFF != 0;
}

int TF_FastSteps()
{
    // only while a game is running: not in the dev menu, a video, a script error screen or the stage select
    static int shown = 0, steps = 0;
    bool on = Engine.gameMode == ENGINE_MAINGAME && !Engine.masterPaused && !(Engine.focusState & 1) && TF_FastHeld();
    if (on != tfFFWasOn) {
        if (on)
            printf("TF: fast-forward on (%dx)\n", tfFFSpeed);
        else
            printf("TF: fast-forward off: %d engine frames in %d shown frames\n", steps, shown);
        shown = steps = 0;
        tfFFWasOn = on;
    }
    if (on) {
        ++shown;
        steps += tfFFSpeed;
    }
    return on ? tfFFSpeed : 1;
}

void TF_FastFrameEnd(int steps)
{
    // ">>" in the top right corner while fast-forwarding (drawn after the steps, so harness screenshots never contain it)
    if (steps < 2 || renderType != RENDER_SW || Engine.gameMode != ENGINE_MAINGAME || stageMode != STAGEMODE_NORMAL)
        return;
    int x0 = SCREEN_XSIZE - 26, y0 = 6;
    DrawRectangle(x0 - 3, y0 - 3, 23, 15, 0x00, 0x00, 0x30, 160);
    for (int k = 0; k < 2; ++k)
        for (int r = 0; r < 9; ++r) {
            int w = r < 5 ? r + 1 : 9 - r;
            DrawRectangle(x0 + k * 8, y0 + r, w, 1, 0xFF, 0xD0, 0x40, 255);
        }
}

void TF_SetFastSpeed(int speed)
{
    tfFFSpeed = TF_FastClamp(speed); // live: this run only (Android / web write settings.ini themselves)
    printf("TF: fast-forward speed %dx\n", tfFFSpeed);
}

void TF_FastPushGlobals()
{
    int id = TF_FindGlobal("TimeFlash.SkipEnd");
    if (id >= 0)
        globalVariables[id] = tfSkipActEnd;
    // a skip ends with the next act / special stage load (a time travel keeps it, it cannot start during one anyway)
    if (!tfSwapLoading && (id = TF_FindGlobal("TimeFlash.Skipping")) >= 0)
        globalVariables[id] = 0;
    if (!tfSwapLoading && (id = TF_FindGlobal("TimeFlash.SkipOpen")) >= 0)
        globalVariables[id] = 0;
}

// #48: Start skips the act end. While the sign post spins / the capsule explodes the player still has control and Start
// would pause, so the scripts set TimeFlash.SkipOpen there and the pause is left to the skip.
bool TF_SkipOwnsStart()
{
    if (!tfSkipActEnd)
        return false;
    int id = TF_FindGlobal("TimeFlash.SkipOpen");
    return id >= 0 && globalVariables[id] != 0;
}

void TF_SetSkipActEnd(int on)
{
    tfSkipActEnd = on ? 1 : 0;
    TF_FastPushGlobals();
    printf("TF: skip act end %s\n", tfSkipActEnd ? "on" : "off");
}

void TF_FastPoll()
{
    int sp = tfReqFFSpeed.exchange(-1);
    if (sp > 0 && sp != tfFFSpeed)
        TF_SetFastSpeed(sp);
    int sk = tfReqSkip.exchange(-1);
    if (sk >= 0 && sk != tfSkipActEnd)
        TF_SetSkipActEnd(sk);
#ifdef __EMSCRIPTEN__
    // the page: Module.tfFF = 1 while its hold button is down, Module.tfFFSpeed = the speed dropdown, Module.tfSkip = 0 / 1
    tfWebFF = EM_ASM_INT({ return Module.tfFF ? 1 : 0; });
    int ws  = EM_ASM_INT({ var v = Module.tfFFSpeed | 0; Module.tfFFSpeed = 0; return v; });
    if (ws > 0 && ws != tfFFSpeed)
        TF_SetFastSpeed(ws);
    int wk = EM_ASM_INT({ var v = Module.tfSkip; Module.tfSkip = undefined; return v === 0 || v === 1 ? v : -1; });
    if (wk >= 0 && wk != tfSkipActEnd)
        TF_SetSkipActEnd(wk);
#endif
}

#if RETRO_PLATFORM == RETRO_ANDROID
extern "C" {
// #33: 2 / 3 / 4 / 6 (the >> button itself is TF_TOUCH_FF in the touch mask)
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetFastForwardSpeed(JNIEnv *, jclass, jint speed) { tfReqFFSpeed.store(speed); }
// #32: 1 on, 0 off
JNIEXPORT void JNICALL Java_dev_awkto_timeflash_GameActivity_nativeSetSkipActEnd(JNIEnv *, jclass, jint on) { tfReqSkip.store(on ? 1 : 0); }
}
#endif

#endif
