package dev.awkto.timeflash;

import android.content.Context;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Properties;

/**
 * App settings and the app-managed game folder.
 *
 * Settings are a small properties file read fresh on every access instead of SharedPreferences, because the launcher
 * (main process) and the game + gear page (":game" process) both change them and SharedPreferences caches per process.
 */
public final class Prefs {
    private Prefs() {}

    // ---- play modes, in front-screen order. Engine ids: TFGameMode in engine/RSDKv3/TimeFlash.hpp (0 original, 1 classic, 2 modern, 3 free, 4 rings, 5 future = Good Future only, 6 past, 7 present, 8 badfuture: one period only, #74 / #79)
    public static final String[] MODES = { "rings", "free", "modern", "classic", "future", "past", "present", "badfuture", "original" };
    public static final String[] MODE_TITLES = { "Rings", "Free", "Modern", "Classic", "Good Future", "Past", "Present", "Bad Future", "Original" };
    /** one line each (#30: only the selected mode's line is shown) */
    public static final String[] MODE_HINTS = {
        "X one period back, B one forward, 10 rings a trip",
        "X Past, Y Present, B Future, as often as you like",
        "Time posts give credits; X / B arm a trip, then run",
        "Original time post rules, instant warp, no cutscene",
        "Good Future only: every act in its Good Future, no time travel",
        "Past only: every act in its Past, no time travel",
        "Present only: every act in its Present, no time travel",
        "Bad Future only: every act in its Bad Future, no time travel",
        "The original game: time posts, warp cutscene and reload",
    };
    /** #30: the small caption on each mode card of the front screen / settings */
    public static final String[] MODE_CAPTIONS = { "10 rings", "no cost", "post credits", "instant warp", "Good Future", "Past", "Present", "Bad Future", "cutscene" };
    private static final int[] MODE_ENGINE = { 4, 3, 2, 1, 5, 6, 7, 8, 0 };

    // ---- transitions. Engine order (TFTransStyle): instant tiles sweep wind rip radial dither blinds anchored warpstrip
    public static final String[] TRANSITIONS_ENGINE = { "instant", "tiles", "sweep", "wind", "rip", "radial", "dither", "blinds", "anchored", "warpstrip" };
    /**
     * picker order: the default (tiles, #43) first. One flat list of ids + titles. The stored "transition" pref is one id or a
     * comma list of ids (#44): one = that style, several = a random one of them on every time travel (the engine's
     * TransitionStyle value, written as is into settings.ini).
     */
    public static final String[] TRANSITIONS = { "tiles", "anchored", "sweep", "wind", "rip", "warpstrip", "radial", "dither", "blinds", "instant" };
    public static final String DEFAULT_TRANSITION = "tiles"; // #59: tiles again (#50 had a random one of tiles / anchored / sweep)
    private static final String POOL_50 = "tiles,anchored,sweep";
    public static final String[] TRANSITION_TITLES = {
        "Tiles", "Anchored tiles", "Sweep", "Wind", "Rip", "Warp strip", "Radial", "Dither", "Blinds", "Instant (hard cut)",
    };
    /** one line per style for the settings page (same order as TRANSITIONS) */
    public static final String[] TRANSITION_HINTS = {
        "Tiles flip, nearest Sonic first", "Like tiles, but fixed to the map: they stay behind when you run",
        "A ragged column of tiles sweeps across", "Tiles blown away by a gust", "A torn-paper edge sweeps across",
        "A strip of the original time warp slides across", "A bubble grows from Sonic", "A dissolve spreading from Sonic",
        "Blinds open, near Sonic first", "The old hard cut",
    };

    /** the stored choice as ids in picker order (never empty) */
    static java.util.List<String> transitionList(String v) {
        java.util.List<String> out = new java.util.ArrayList<>();
        java.util.Set<String> want = new java.util.HashSet<>(java.util.Arrays.asList(v == null ? new String[0] : v.split("[,+| ]+")));
        for (String s : TRANSITIONS) if (want.contains(s)) out.add(s);
        if (out.isEmpty()) out.add(DEFAULT_TRANSITION);
        return out;
    }

    /** "Tiles" for one style, "Random (3)" for a pool (#44) */
    static String transitionLabel(String v) {
        java.util.List<String> l = transitionList(v);
        return l.size() > 1 ? "Random (" + l.size() + ")" : TRANSITION_TITLES[transitionIndex(l.get(0))];
    }

    /** bit per engine style id (TFAndroid.cpp nativeSetTransitionPool) */
    public static int transitionMask(String v) {
        int m = 0;
        for (String s : transitionList(v)) m |= 1 << transitionEngineId(s);
        return m;
    }

    static int transitionIndex(String style) {
        for (int i = 0; i < TRANSITIONS.length; i++)
            if (TRANSITIONS[i].equals(style)) return i;
        return 0;
    }

    /** index in MODES, -1 = not a mode (unknown) */
    static int modeIndexOrNeg(String mode) {
        for (int i = 0; i < MODES.length; i++)
            if (MODES[i].equals(mode)) return i;
        return -1;
    }

    static int modeIndex(String mode) {
        for (int i = 0; i < MODES.length; i++)
            if (MODES[i].equals(mode)) return i;
        return 0;
    }

    // ---- #28: transition speed (engine 0 normal, 1 slow, 2 slower), soundtrack (0 JP, 1 US), spindash (0 Sonic 2, 1 Sega CD)
    public static final String[] SPEEDS = { "normal", "slow", "slower" };
    public static final String[] SPEED_TITLES = { "Normal", "Slow", "Slower" };
    /** #31: slow (x2, 1.33 s) is the default */
    public static final String DEFAULT_SPEED = "slow";

    public static int speedEngineId(String s) {
        for (int i = 0; i < SPEEDS.length; i++)
            if (SPEEDS[i].equals(s)) return i;
        return 1;
    }

    public static String transitionSpeed(Context c) {
        // #31: up to 0.2 the settings page stored "normal" as soon as it was opened (the spinner's first callback), so a
        // stored normal is not a choice; once, move it to the new default. A choice made from 0.3 on is kept.
        if (!"1".equals(get(c, "speedDefault31", "0"))) {
            set(c, "speedDefault31", "1");
            if ("normal".equals(get(c, "transitionSpeed", DEFAULT_SPEED))) set(c, "transitionSpeed", DEFAULT_SPEED);
        }
        String s = get(c, "transitionSpeed", DEFAULT_SPEED);
        return speedIndex(s) >= 0 ? s : DEFAULT_SPEED;
    }

    static int speedIndex(String s) {
        for (int i = 0; i < SPEEDS.length; i++)
            if (SPEEDS[i].equals(s)) return i;
        return -1;
    }
    /** jp | us */
    public static String soundtrack(Context c) { return "us".equals(get(c, "soundtrack", "jp")) ? "us" : "jp"; }
    /** modern (Sonic 2 style, default) | classic (Sega CD style) */
    public static String spindash(Context c) { return "classic".equals(get(c, "spindash", "modern")) ? "classic" : "modern"; }
    /** #60: jump sound, engine order: cd (Sonic CD's own, default) | classic (TimeFlash's Sonic 3 style) | hybrid (TimeFlash's) */
    public static final String[] JUMP_SOUNDS = { "cd", "classic", "hybrid" };
    public static final String[] JUMP_SOUND_TITLES = { "Sonic CD", "Sonic 3 style", "Hybrid" };
    public static String jumpSound(Context c) {
        String v = get(c, "jumpSound", "cd");
        return jumpSoundEngineId(v) > 0 ? v : "cd";
    }
    public static int jumpSoundEngineId(String s) {
        for (int i = 0; i < JUMP_SOUNDS.length; i++)
            if (JUMP_SOUNDS[i].equals(s)) return i;
        return 0;
    }
    /** #69: jump volume, percent of the sound effect volume (any jump sound): 100 (default), 50, 20 in the pick list; any 1-100 is valid (an older 70 stays 70, shown as the nearest) */
    public static final int[] JUMP_VOLUMES = { 100, 50, 20 };
    public static final String[] JUMP_VOLUME_TITLES = { "Full", "50%", "20%" };
    public static int jumpVolume(Context c) {
        int v;
        try { v = Integer.parseInt(get(c, "jumpVolume", "100")); } catch (NumberFormatException e) { v = 100; }
        return v >= 1 && v <= 100 ? v : 100;
    }
    public static int jumpVolumeIndex(int pct) {
        int best = 0;
        for (int i = 0; i < JUMP_VOLUMES.length; i++)
            if (Math.abs(JUMP_VOLUMES[i] - pct) < Math.abs(JUMP_VOLUMES[best] - pct)) best = i;
        return best;
    }
    /**
     * The game's Music / Sound FX volume (the pause screen's Sound page), percent 0-100 in steps of 10. Unset: what settings.ini
     * holds (the engine saves its own volume there), else full. Set: GameFiles writes it into settings.ini for the next start.
     */
    public static int musicVolume(Context c) { return audioVolume(c, "musicVolume", "BGMVolume"); }
    public static int sfxVolume(Context c) { return audioVolume(c, "sfxVolume", "SFXVolume"); }
    private static int audioVolume(Context c, String key, String iniKey) {
        String v = get(c, key, "");
        try {
            int pct = v.isEmpty() ? GameFiles.iniVolume(c, iniKey) : Integer.parseInt(v);
            return Math.max(0, Math.min(100, pct));
        } catch (NumberFormatException e) {
            return 100;
        }
    }
    /** #42: classic (Sonic CD camera, default) | mania (Sonic Mania vertical follow) */
    public static String camera(Context c) { return "mania".equals(get(c, "camera", "classic")) ? "mania" : "classic"; }
    /** #33: fast-forward speed while the >> button / RT / Tab is held: 2, 3, 4 (default) or 6 engine frames per shown frame */
    public static final int[] FF_SPEEDS = { 2, 3, 4, 6 };
    public static int ffSpeed(Context c) {
        try {
            int v = Integer.parseInt(get(c, "ffSpeed", "4"));
            for (int s : FF_SPEEDS) if (s == v) return v;
        } catch (Exception ignored) {}
        return 4;
    }
    /** #52 zoom out in zones: 0 default view, 1 = 1.25x more of the level, 2 = 1.5x */
    public static final String[] ZOOM_TITLES = { "Default", "Zoom 1", "Zoom 2" };
    public static int zoom(Context c) {
        try {
            int v = Integer.parseInt(get(c, "zoom", "0"));
            if (v >= 0 && v < ZOOM_TITLES.length) return v;
        } catch (Exception ignored) {}
        return 0;
    }
    /** #32: Start (#48) skips the sign post, capsule and results at the end of an act (default on) */
    public static boolean skipActEnd(Context c) { return !"false".equals(get(c, "skipActEnd", "true")); }
    /** immersive full screen (system bars hidden), default on */
    public static boolean fullscreen(Context c) { return !"false".equals(get(c, "fullscreen", "true")); }

    public static int modeEngineId(String mode) {
        for (int i = 0; i < MODES.length; i++)
            if (MODES[i].equals(mode)) return MODE_ENGINE[i];
        return 4;
    }

    public static int transitionEngineId(String style) {
        for (int i = 0; i < TRANSITIONS_ENGINE.length; i++)
            if (TRANSITIONS_ENGINE[i].equals(style)) return i;
        return 1; // tiles
    }

    // ---- start level: the same list as the web page's "Start at" (web/index.html). Present for acts 1-2, Good Future for act 3.
    // On Android the zones are the slot screen's level select (FrontActivity.levels).
    public static final class Stage {
        public final String folder, title;
        Stage(String folder, String title) { this.folder = folder; this.title = title; }
        @Override public String toString() { return title; }
    }

    public static List<Stage> stages() {
        String[][] zones = { { "Palmtree Panic", "R1" }, { "Collision Chaos", "R3" }, { "Tidal Tempest", "R4" }, { "Quartz Quadrant", "R5" },
                             { "Wacky Workbench", "R6" }, { "Stardust Speedway", "R7" }, { "Metallic Madness", "R8" } };
        List<Stage> out = new ArrayList<>();
        out.add(new Stage("Title", "Title (save slots)"));
        for (String[] z : zones)
            for (int act = 1; act <= 3; act++)
                out.add(new Stage(z[1] + act + (act == 3 ? "C" : "A"), z[0] + " " + act + (act == 3 ? " (Good Future)" : "")));
        return out;
    }

    // ---- storage
    private static File file(Context c) { return new File(c.getFilesDir(), FrontHost.get().prefsName()); }

    private static synchronized Properties load(Context c) {
        Properties p = new Properties();
        File f = file(c);
        if (f.isFile()) {
            try (InputStream in = new FileInputStream(f)) { p.load(in); } catch (Exception ignored) {}
        }
        return p;
    }

    public static String get(Context c, String key, String def) {
        return load(c).getProperty(key, def);
    }

    public static synchronized void set(Context c, String key, String value) {
        Properties p = load(c);
        p.setProperty(key, value);
        File f = file(c), tmp = new File(f.getPath() + ".tmp");
        try (OutputStream out = new FileOutputStream(tmp)) {
            p.store(out, "Sonic CD TimeFlash");
        } catch (Exception e) {
            return;
        }
        tmp.renameTo(f);
    }

    /** #73 rules, the defaults a new save slot starts with (the slot keeps its own, TimeFlashSaves.ini): no act 3 boss (#75), Sidekick flight assist off (#76) */
    public static boolean noBoss(Context c) { return "true".equals(get(c, "noBoss", "false")); }
    public static boolean noFlightAssist(Context c) { return "true".equals(get(c, "noFlightAssist", "false")); }

    public static String mode(Context c) {
        String m = get(c, "mode", "rings");
        if ("goodfuture".equals(m)) return "future"; // #79: "future" (the beta name) is the Good Future
        return "debug".equals(m) || "vanilla".equals(m) ? "original" : m; // the old name (#70)
    }
    public static String transition(Context c) {
        // #43: tiles is the default again. Up to 0.2 the front screen stored "sweep" (the old default) as soon as it was shown
        // (the spinner's first callback), so a stored sweep is not a choice: move it to tiles once; choices from 0.3 on are kept.
        if (!"1".equals(get(c, "styleDefault43", "0"))) {
            set(c, "styleDefault43", "1");
            if ("sweep".equals(get(c, "transition", DEFAULT_TRANSITION))) set(c, "transition", DEFAULT_TRANSITION);
        }
        // #50: the default is now the tiles / anchored / sweep pool; a stored "tiles" (the 0.3-0.6 default) moves to it once
        if (!"1".equals(get(c, "styleDefault50", "0"))) {
            set(c, "styleDefault50", "1");
            if ("tiles".equals(get(c, "transition", DEFAULT_TRANSITION))) set(c, "transition", POOL_50);
        }
        // #59: back to plain tiles; the #50 pool (the 0.6.1-0.9 default) moves to it once
        if (!"1".equals(get(c, "styleDefault59", "0"))) {
            set(c, "styleDefault59", "1");
            String cur = android.text.TextUtils.join(",", transitionList(get(c, "transition", DEFAULT_TRANSITION)));
            if (cur.equals(android.text.TextUtils.join(",", transitionList(POOL_50)))) set(c, "transition", DEFAULT_TRANSITION);
        }
        return android.text.TextUtils.join(",", transitionList(get(c, "transition", DEFAULT_TRANSITION)));
    }
    /**
     * #36: StartStage. "Title" (default) = no quick play: the app's slot screen picks what to start. Up to 0.8 the front
     * screen's "Start at" picker stored a zone here (R11A, ...), so such an install always skipped the save slots straight into a
     * new game: once, a stored zone moves back to "Title".
     */
    public static String startStage(Context c) {
        if (!"1".equals(get(c, "startStageTitle", "0"))) {
            set(c, "startStageTitle", "1");
            if (!"Title".equals(get(c, "startStage", "Title"))) set(c, "startStage", "Title");
        }
        String s = get(c, "startStage", "Title");
        for (Stage st : stages()) if (st.folder.equals(s)) return s;
        return "Title";
    }
    /** #36: boot into the original Sega logo, title and menus instead of the TimeFlash title (the game's Extras switch sets it too) */
    public static boolean classicMenus(Context c) { return "true".equals(get(c, "classicMenus", "false")); }
    public static boolean portrait(Context c) { return !"landscape".equals(get(c, "orientation", "portrait")); }
    /** auto (hide while a gamepad is connected) | on | off */
    public static String controls(Context c) { return get(c, "controls", "auto"); }
    /** landscape overlay opacity, percent */
    public static int opacity(Context c) {
        try { return Math.max(10, Math.min(100, Integer.parseInt(get(c, "opacity", "45")))); } catch (Exception e) { return 45; }
    }
    public static boolean haptics(Context c) { return !"false".equals(get(c, "haptics", "true")); }

    // ---- game folder: Android/data/dev.awkto.timeflash/files/game (visible over USB, no storage permission needed)
    public static File gameDir(Context c) {
        File dir = FrontHost.get().gameDir(c);
        if (!dir.exists()) dir.mkdirs();
        return dir;
    }

    public static File dataFile(Context c) { return new File(gameDir(c), "Data.rsdk"); }

    public static boolean hasData(Context c) {
        File f = dataFile(c);
        return f.isFile() && f.length() > 4L * 1024 * 1024;
    }
}
