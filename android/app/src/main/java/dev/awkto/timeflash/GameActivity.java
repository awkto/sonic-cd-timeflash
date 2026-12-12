package dev.awkto.timeflash;

import android.content.Context;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.hardware.input.InputManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Process;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;

import org.libsdl.app.SDLActivity;

/**
 * The game: SDL2 + RSDKv3 (libRetroEngine.so) with the TimeFlash mod, in the ":game" process.
 * Portrait (default): the 4:3 game on top, the touch controls panel below. Landscape (setting): full screen, controls overlaid.
 * Orientation is fixed for the whole session (never auto-rotates).
 */
public class GameActivity extends SDLActivity implements InputManager.InputDeviceListener {
    private static final String TAG = "TimeFlash";

    // engine bridge, engine/RSDKv3/TFAndroid.cpp
    public static native void nativeSetTouchPad(int mask);
    public static native void nativeSetGameMode(int engineMode);
    public static native int nativeControlMode();                    // #58: TFGameMode, + 16 in the menus (TouchControlsView polls it)
    public static native void nativeSetTransition(int engineStyle);
    public static native void nativeSetTransitionPool(int styleBits); // #44: 1 bit = that style, 2+ = random from them
    public static native void nativeSetTransitionSpeed(int speed);   // #28: 0 normal, 1 slow, 2 slower
    public static native void nativeSetSoundtrack(int soundtrack);   // #28: 0 JP, 1 US
    public static native void nativeSetSpindash(int segaCd);         // #28: 0 Sonic 2 style, 1 Sega CD style
    public static native void nativeSetFullscreen(int on);           // #28: 1 immersive, 0 system bars visible
    public static native void nativeSetCameraStyle(int mania);       // #42: 0 classic, 1 mania
    public static native void nativeSetJumpVolume(int percent);       // #69, #77: percent, 1-100 (pick list 100, 50, 20)
    public static native void nativeSetJumpSound(int sound);         // #60: 0 Sonic CD, 1 Sonic 3 style, 2 hybrid
    public static native void nativeSetFastForwardSpeed(int speed);  // #33: 2 / 3 / 4 / 6 (TFFast.cpp; the >> button is a touch bit)
    public static native void nativeSetSkipActEnd(int on);           // #32: 1 Start skips the act end (#48)
    public static native int nativeSkipKind();                       // what an on-screen SKIP would skip now (TF_SKIP_*), 0 = nothing
    public static native void nativeSkip();                          // skip it (the game's own Start skip, or run through the title card)
    public static native void nativeSetZoom(int level);              // #52: 0 default, 1 (1.25x), 2 (1.5x); zones only
    public static native void nativeBackKey(boolean mayQuit);
    public static native void nativePauseInfo(int[] out);          // the game's pause menu: open, zone, act, period, stones, machine, hologram, state, button (TFPause.cpp)
    public static native void nativePauseSelect(int button);         // pick Continue (0) / Restart (1) / Exit (2) in the game's pause menu
    public static native void nativeSetPausePanel(int on);           // 0: the app draws the pause status itself (PauseOverlay)
    public static native void nativeCaptureRequest();                // a picture of the zone being played (ZonePics)
    public static native String nativeCaptureTake(int[] out);        // out = w, h, ARGB pixels; returns the stage folder, or null
    public static native void nativeQuit(); // end the run cleanly from the engine thread (saves the slot's play time), then SDL closes us       // Back: the title menus' back / quit on the title / settings in a stage

    /** set by the settings page ("Quit game" / "Restart game"); handled when the game comes back */
    static volatile boolean sQuitRequested = false;
    static volatile boolean sRunning = false;

    private boolean portrait = true;
    private TouchControlsView controls;
    private InputManager inputManager;
    private String appliedMode, appliedTransition, appliedSpeed, appliedSoundtrack, appliedSpindash, appliedCamera, appliedJump;
    public static native void nativeSetMusicVolume(int percent);     // 0-100, live (settings.ini BGMVolume is the start value)
    public static native void nativeSetSfxVolume(int percent);       // 0-100, live; the jump volume scales on top of it
    private int appliedJumpVolume, appliedMusic = -1, appliedSfx = -1;
    private int appliedFF, appliedZoom;
    private boolean appliedSkip;
    private boolean appliedFullscreen;

    @Override
    protected String[] getLibraries() {
        // the last one is the library with SDL_main
        return new String[] { "c++_shared", "SDL2", "RetroEngine" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        if (!Prefs.hasData(this)) {
            // started without data (e.g. restored from recents after "clear data"): go through the launcher (data import)
            super.onCreate(savedInstanceState);
            startActivity(new Intent(this, FrontActivity.class));
            finish();
            return;
        }
        sQuitRequested = false;
        portrait = Prefs.portrait(this);
        // USER_PORTRAIT / USER_LANDSCAPE rather than PORTRAIT / LANDSCAPE: SDLSurface.surfaceChanged() drops a surface whose
        // shape does not match a PORTRAIT/LANDSCAPE request, and in portrait our game surface is a 4:3 landscape rectangle.
        setRequestedOrientation(portrait ? ActivityInfo.SCREEN_ORIENTATION_USER_PORTRAIT : ActivityInfo.SCREEN_ORIENTATION_USER_LANDSCAPE);
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            // portrait: keep the game below the camera cut-out; landscape: the 424x240 picture is pillarboxed anyway
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_NEVER;
            getWindow().setAttributes(lp);
        }

        // what to start (FrontActivity: continue / new game / level select in a slot, the intro, the classic menus). Started again
        // by the system after the process was killed (savedInstanceState), or by "Restart game now", a new game continues instead.
        String start = getIntent().getStringExtra(FrontActivity.EXTRA_START);
        if (start == null) start = Prefs.get(this, "lastStart", "");
        if (savedInstanceState != null) start = continueForm(start);
        Prefs.set(this, "lastStart", continueForm(start));
        GameFiles.prepare(this, start); // settings.ini (NativeStart, mode, transition, width) + the mod, before the engine starts
        harnessEnv();
        appliedMode = Prefs.mode(this);
        appliedTransition = Prefs.transition(this);
        appliedSpeed = Prefs.transitionSpeed(this);
        appliedSoundtrack = Prefs.soundtrack(this);
        appliedSpindash = Prefs.spindash(this);
        appliedCamera = Prefs.camera(this);
        appliedJump = Prefs.jumpSound(this);
        appliedJumpVolume = Prefs.jumpVolume(this);
        appliedFF = Prefs.ffSpeed(this);
        appliedZoom = Prefs.zoom(this); // the engine starts with [TimeFlash] Zoom from settings.ini (GameFiles)
        appliedSkip = Prefs.skipActEnd(this);
        appliedFullscreen = Prefs.fullscreen(this); // the engine starts with [Window] FullScreen from settings.ini (GameFiles)

        super.onCreate(savedInstanceState);
        if (SDLActivity.mBrokenLibraries)
            return;

        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        buildLayout();
        inputManager = (InputManager) getSystemService(Context.INPUT_SERVICE);
        inputManager.registerInputDeviceListener(this, null);
        sRunning = true;
        updateControls();
    }

    /** "new N mode" -> "continue N", "newlevel N mode folder" -> "level N folder": the same game again, without starting it over */
    static String continueForm(String start) {
        String[] p = start == null ? new String[0] : start.trim().split("\\s+");
        if (p.length >= 2 && p[0].equals("new")) return "continue " + p[1];
        if (p.length >= 4 && p[0].equals("newlevel")) return "level " + p[1] + " " + p[3];
        return start == null ? "" : start;
    }

    /**
     * Test aid for emulator checks (#32): if the game folder has a harness.env, its RSDK_*=value lines go into the engine's
     * environment (the engine test harness, docs/testing.md; e.g. RSDK_INPUT=/sdcard/.../x.input with a teleport line).
     * The file never exists unless a tester puts it there over adb.
     */
    private void harnessEnv() {
        java.io.File f = new java.io.File(Prefs.gameDir(this), "harness.env");
        if (!f.isFile()) return;
        try (java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(f))) {
            String line;
            while ((line = r.readLine()) != null) {
                int eq = line.indexOf('=');
                if (!line.startsWith("RSDK_") || eq < 0) continue;
                android.system.Os.setenv(line.substring(0, eq).trim(), line.substring(eq + 1).trim(), true);
                Log.i(TAG, "harness.env: " + line.trim());
            }
        } catch (Exception e) {
            Log.e(TAG, "harness.env", e);
        }
    }

    /** FrameLayout that is width x width*3/4 (the 4:3 game), at most 62% of the screen height (tablets, foldables) */
    static class AspectFrame extends FrameLayout {
        AspectFrame(Context c) { super(c); }

        @Override
        protected void onMeasure(int ws, int hs) {
            int w = MeasureSpec.getSize(ws), maxH = MeasureSpec.getSize(hs);
            int h = w * 3 / 4;
            if (MeasureSpec.getMode(hs) != MeasureSpec.UNSPECIFIED && h > maxH * 62 / 100) h = maxH * 62 / 100;
            super.onMeasure(MeasureSpec.makeMeasureSpec(w, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(h, MeasureSpec.EXACTLY));
        }
    }

    private void buildLayout() {
        ViewGroup sdl = mLayout; // SDL's RelativeLayout with the SDLSurface (and its text-input helper)
        boolean libraryPause = FrontHost.get().usesLibraryPause();
        Runnable openSettings = this::openSettings;
        if (portrait) {
            LinearLayout root = new LinearLayout(this);
            root.setOrientation(LinearLayout.VERTICAL);
            root.setBackgroundColor(0xFF000000);
            setContentView(root); // detaches mLayout from the content frame SDL put it in
            AspectFrame game = new AspectFrame(this);
            game.addView(sdl, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            root.addView(game, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
            controls = new TouchControlsView(this, false, openSettings);
            // the pause screen takes the place of the controls while the game's pause menu is open
            FrameLayout below = new FrameLayout(this);
            below.addView(controls, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            if (libraryPause) below.addView(pause = new PauseOverlay(this, pauseActions()), new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            root.addView(below, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        } else {
            FrameLayout root = new FrameLayout(this);
            root.setBackgroundColor(0xFF000000);
            setContentView(root);
            root.addView(sdl, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            controls = new TouchControlsView(this, true, openSettings);
            root.addView(controls, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            // landscape: the pause screen on the left half, the game's own menu stays on the right
            if (libraryPause) root.addView(pause = new PauseOverlay(this, pauseActions()),
                    new FrameLayout.LayoutParams(landscapeWidth() * 52 / 100, ViewGroup.LayoutParams.MATCH_PARENT,
                    android.view.Gravity.START));
        }
        controls.setOpenMap(this::openMap);
        controls.setZoom(appliedZoom, this::cycleZoom);
        if (mSurface != null) mSurface.requestFocus();
    }

    /** the long side: right after the switch to landscape the display metrics can still be the portrait ones */
    private int landscapeWidth() {
        android.util.DisplayMetrics dm = getResources().getDisplayMetrics();
        return Math.max(dm.widthPixels, dm.heightPixels);
    }

    // ---- the app's pause screen and the zone pictures (TFPause.cpp / TFAndroid.cpp), polled on the UI thread
    private PauseOverlay pause;
    private final android.os.Handler poll = new android.os.Handler(android.os.Looper.getMainLooper());
    private final int[] pauseInfo = new int[9];
    private int[] capBuf;
    private String capFolder;
    private long capSince, lastCapAsk;
    private boolean capSaved, panelOff, mapAsked;

    private PauseOverlay.Actions pauseActions() {
        return new PauseOverlay.Actions() {
            public void pick(int b) {
                try {
                    nativePauseSelect(b);
                } catch (UnsatisfiedLinkError e) {
                    Log.e(TAG, "engine bridge missing", e);
                }
            }
            public boolean hasMap() {
                try {
                    return MapNative.nativeInStage();
                } catch (UnsatisfiedLinkError e) {
                    return false;
                }
            }
            public void map() { openMap(); }
            public void apply() { applyPrefs(); }
        };
    }

    private final Runnable poller = new Runnable() {
        @Override public void run() {
            try {
                if (!panelOff && pause != null) {
                    nativeSetPausePanel(0);
                    panelOff = true;
                }
                nativePauseInfo(pauseInfo);
                if (pause != null && mapOverlay == null) {
                    boolean was = pause.getVisibility() == View.VISIBLE;
                    pause.update(pauseInfo);
                    // closed: keys (Start, a keyboard, a gamepad) go to the game again
                    if (was && pause.getVisibility() != View.VISIBLE && mSurface != null) mSurface.requestFocus();
                }
                captureTick(pauseInfo[0] != 0);
                if (getIntent().getBooleanExtra(FrontActivity.EXTRA_OPEN_MAP, false) && !mapAsked && capFolder != null
                        && System.currentTimeMillis() - capSince > 2500 && MapNative.nativeInStage()) {
                    mapAsked = true; // Extras > Level map: open it once the zone runs (after its title card)
                    openMap();
                }
            } catch (UnsatisfiedLinkError e) {
                return;
            }
            poll.postDelayed(this, 100);
        }
    };

    /**
     * Zone pictures for the menus' cards: every 2 s a frame of the zone being played; the first one after 9 s in a stage (past its
     * title card) is kept as zonepics/<stage folder>.png, once per visit of that stage.
     */
    private void captureTick(boolean paused) {
        long now = System.currentTimeMillis();
        if (capBuf == null) capBuf = new int[2 + 512 * 288];
        String f = nativeCaptureTake(capBuf);
        if (f != null) {
            if (!f.equals(capFolder)) {
                capFolder = f;
                capSince = now;
                capSaved = false;
            } else if (!capSaved && now - capSince > 9000 && !paused && mapOverlay == null) {
                capSaved = true;
                final String folder = f;
                final int w = capBuf[0], h = capBuf[1];
                final int[] px = capBuf.clone();
                new Thread(() -> ZonePics.save(this, folder, px, w, h), "zonepic").start();
            }
        }
        if (!paused && now - lastCapAsk > 2000) {
            lastCapAsk = now;
            nativeCaptureRequest();
        }
    }

    // ---- level map overlay (#26, MapOverlayView): pauses the engine, Back / X returns to the game
    private MapOverlayView mapOverlay;

    private void openMap() {
        if (mapOverlay != null) return;
        if (!MapNative.nativeInStage()) return; // #51: only inside a zone (not a special stage, title, intro or continue screen)
        if (controls != null) controls.release();
        mapOverlay = new MapOverlayView(this, () -> {
            mapOverlay = null;
            if (mSurface != null) mSurface.requestFocus();
        });
        ((ViewGroup) getWindow().getDecorView()).addView(mapOverlay,
                new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        mapOverlay.requestFocus();
        mapOverlay.requestApplyInsets();
    }

    /** #52: the magnifier button next to the map button: Default -> Zoom 1 -> Zoom 2 -> Default, remembered like the settings page */
    private void cycleZoom() {
        int z = (Prefs.zoom(this) + 1) % Prefs.ZOOM_TITLES.length;
        Prefs.set(this, "zoom", String.valueOf(z));
        try {
            nativeSetZoom(z);
        } catch (UnsatisfiedLinkError e) {
            Log.e(TAG, "engine bridge missing", e);
        }
        appliedZoom = z;
        if (controls != null) controls.setZoom(z, this::cycleZoom);
    }

    /** the engine reads settings.ini, saves and the mods folder from here (Userdata.cpp, RETRO_ANDROID) */
    public String getBasePath() {
        return Prefs.gameDir(this).getAbsolutePath() + "/";
    }

    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        // the engine asks for landscape (SDL_HINT_ORIENTATIONS); the orientation is ours, set in onCreate
    }

    /** #36: the in-game title's Settings > Open settings (called from the engine thread through JNI, TFFront.cpp) */
    public void tfOpenSettings() {
        runOnUiThread(this::openSettings);
    }

    /** #36: the in-game Extras > Classic menus switch (engine thread, JNI): remembered, GameFiles writes it into settings.ini */
    public void tfSetClassicMenus(boolean on) {
        Prefs.set(this, "classicMenus", on ? "true" : "false");
    }

    private void openSettings() {
        if (controls != null) controls.release();
        startActivity(new Intent(this, SettingsActivity.class).putExtra(SettingsActivity.EXTRA_IN_GAME, true));
    }

    @Override
    public void onBackPressed() {
        backKey(true);
    }

    /**
     * The Back key. The engine decides at its next frame (TF_FrontBackKey): in the title's menus it goes back one screen, on the
     * title itself it quits the app (not from a gamepad, some send Back for B), in a stage it opens the settings (then
     * tfOpenSettings) so a game is never quit by accident; the settings page has "Quit game".
     */
    private void backKey(boolean mayQuit) {
        try {
            nativeBackKey(mayQuit);
        } catch (UnsatisfiedLinkError e) {
            openSettings();
        }
    }

    private static boolean fromGamepad(KeyEvent e) {
        int s = e.getSource();
        return (s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        // gamepad Select (Back/View) = the gear, the Back key = backKey. Handled here because SDLSurface's key listener consumes
        // every key (onBackPressed is never reached).
        int k = event.getKeyCode();
        if (mapOverlay != null) { // the map is open: Back / Select close it (or its menu), other keys never reach the game
            if ((k == KeyEvent.KEYCODE_BACK || k == KeyEvent.KEYCODE_BUTTON_SELECT || k == KeyEvent.KEYCODE_BUTTON_B) && event.getAction() == KeyEvent.ACTION_UP) {
                if (mapOverlay.isMenuOpen()) mapOverlay.closeMenu();
                else mapOverlay.close();
            }
            return true;
        }
        if (k == KeyEvent.KEYCODE_BUTTON_SELECT) {
            if (event.getAction() == KeyEvent.ACTION_UP) openSettings();
            return true;
        }
        if (k == KeyEvent.KEYCODE_BACK) {
            // the pause screen: one page back, on its first page resume
            if (event.getAction() == KeyEvent.ACTION_UP && !event.isCanceled() && !(pause != null && pause.back())) backKey(!fromGamepad(event));
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    protected void onPause() {
        poll.removeCallbacks(poller);
        if (controls != null) controls.release();
        super.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (SDLActivity.mBrokenLibraries || controls == null) return;
        if (sQuitRequested) {
            sQuitRequested = false;
            // the engine quits itself at its next frame (the slot's play time is written), SDL then finishes this activity;
            // if that does not happen soon, finish it the old way (SDLActivity.onDestroy sends SDL_QUIT)
            try {
                nativeQuit();
            } catch (UnsatisfiedLinkError e) {
                finish();
                return;
            }
            new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(() -> { if (!isFinishing()) finish(); }, 2000);
            return;
        }
        controls.reloadPrefs();
        updateControls();
        poll.removeCallbacks(poller);
        poll.postDelayed(poller, 100);
        if (pause != null) pause.refresh();
        applyPrefs();
    }

    /** the settings page or the pause screen may have changed these: apply them live (TFAndroid.cpp, on the engine thread at the next frame) */
    private void applyPrefs() {
        String m = Prefs.mode(this), t = Prefs.transition(this), sp = Prefs.transitionSpeed(this);
        String st = Prefs.soundtrack(this), sd = Prefs.spindash(this), cam = Prefs.camera(this);
        try {
            if (!m.equals(appliedMode)) nativeSetGameMode(Prefs.modeEngineId(m));
            if (!t.equals(appliedTransition)) nativeSetTransitionPool(Prefs.transitionMask(t));
            if (!sp.equals(appliedSpeed)) nativeSetTransitionSpeed(Prefs.speedEngineId(sp));
            if (!st.equals(appliedSoundtrack)) nativeSetSoundtrack("us".equals(st) ? 1 : 0);
            if (!sd.equals(appliedSpindash)) nativeSetSpindash("classic".equals(sd) ? 1 : 0);
            if (!cam.equals(appliedCamera)) nativeSetCameraStyle("mania".equals(cam) ? 1 : 0);
            String js = Prefs.jumpSound(this);
            if (!js.equals(appliedJump)) nativeSetJumpSound(Prefs.jumpSoundEngineId(js));
            appliedJump = js;
            int jv = Prefs.jumpVolume(this);
            if (jv != appliedJumpVolume) nativeSetJumpVolume(jv);
            appliedJumpVolume = jv;
            int mv = Prefs.musicVolume(this), sv = Prefs.sfxVolume(this);
            if (mv != appliedMusic) nativeSetMusicVolume(mv);
            if (sv != appliedSfx) nativeSetSfxVolume(sv);
            appliedMusic = mv;
            appliedSfx = sv;
            int ff = Prefs.ffSpeed(this);
            boolean skip = Prefs.skipActEnd(this);
            if (ff != appliedFF) nativeSetFastForwardSpeed(ff);
            int zoom = Prefs.zoom(this);
            if (zoom != appliedZoom) nativeSetZoom(zoom);
            appliedZoom = zoom;
            controls.setZoom(zoom, this::cycleZoom);
            if (skip != appliedSkip) nativeSetSkipActEnd(skip ? 1 : 0);
            appliedFF = ff;
            appliedSkip = skip;
            appliedMode = m;
            appliedTransition = t;
            appliedSpeed = sp;
            appliedSoundtrack = st;
            appliedSpindash = sd;
            appliedCamera = cam;
        } catch (UnsatisfiedLinkError e) {
            Log.e(TAG, "engine bridge missing", e);
        }
        // #28 full screen: on = immersive (SDL's own fullscreen style, system bars hidden), off = status / navigation bars stay
        // and the game + controls are laid out between them. Switched live by the engine (SDL_SetWindowFullscreen).
        boolean fs = Prefs.fullscreen(this);
        if (fs != appliedFullscreen) {
            try {
                nativeSetFullscreen(fs ? 1 : 0); // the engine switches SDL's window style (-> SDLActivity system UI)
            } catch (UnsatisfiedLinkError e) {
                Log.e(TAG, "engine bridge missing", e);
            }
            appliedFullscreen = fs;
        }
    }

    @Override
    protected void onDestroy() {
        if (inputManager != null) inputManager.unregisterInputDeviceListener(this);
        sRunning = false;
        // Every Play starts a fresh engine (it keeps static state), so the ":game" process ends with the game. SDL's
        // onDestroy waits for the engine thread, which can hang while the engine shuts SDL down (it calls back into this
        // UI thread), so a watchdog ends the process shortly after whatever happens; the launcher waits for that.
        if (isFinishing() && !SDLActivity.mBrokenLibraries) {
            Thread killer = new Thread(() -> {
                try { Thread.sleep(400); } catch (InterruptedException ignored) {}
                Process.killProcess(Process.myPid());
            });
            killer.setDaemon(true);
            killer.start();
        }
        super.onDestroy();
        if (isFinishing()) Process.killProcess(Process.myPid());
    }

    // ---- gamepads: on-screen controls auto-hide while one is connected (setting: auto | on | off)
    static boolean gamepadConnected() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null || d.isVirtual()) continue;
            int s = d.getSources();
            if ((s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK)
                return true;
        }
        return false;
    }

    private void updateControls() {
        if (controls == null) return;
        String mode = Prefs.controls(this);
        boolean pad = gamepadConnected();
        boolean hide = "off".equals(mode) || ("auto".equals(mode) && pad);
        String hint = !hide ? "" : pad ? "Gamepad connected: on-screen controls hidden" : "On-screen controls are off (gear = settings)";
        controls.setGamepadMode(hide, hint);
    }

    @Override public void onInputDeviceAdded(int id) { runOnUiThread(this::updateControls); }
    @Override public void onInputDeviceRemoved(int id) { runOnUiThread(this::updateControls); }
    @Override public void onInputDeviceChanged(int id) { runOnUiThread(this::updateControls); }
}
