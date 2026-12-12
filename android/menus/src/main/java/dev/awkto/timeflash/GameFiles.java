package dev.awkto.timeflash;

import android.content.Context;
import android.content.res.AssetManager;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Puts the engine's files into the game folder before each start:
 * - mods/TimeFlash + mods/modconfig.ini from the APK assets (copied again when the APK changes)
 * - settings.ini from the APK template (assets/game/settings.ini = tools/native/settings.native.ini with the Android
 *   values from tools/build-android.sh), with the slot screen's choice (NativeFront=true + NativeStart, see FrontActivity),
 *   the settings page's mode, transition and StartStage, the screen width for the orientation, and the settings page's transition speed, soundtrack, jump sound, spindash style, full screen, camera, fast-forward speed and act end skip.
 *   Volumes / language set in game are carried over.
 */
public final class GameFiles {
    private GameFiles() {}
    private static final String TAG = "TimeFlash";

    /** portrait: 4:3 (320x240) game above the controls; landscape: 424x240, the engine's PC default */
    public static int screenWidth(boolean portrait) { return portrait ? 320 : 424; }

    /** @param nativeStart what this engine run starts ([TimeFlash] NativeStart, TFFront.cpp) */
    public static void prepare(Context c, String nativeStart) {
        File dir = Prefs.gameDir(c);
        try {
            installMod(c, dir);
        } catch (Exception e) {
            Log.e(TAG, "mod install failed", e);
        }
        try {
            writeSettings(c, new File(dir, "settings.ini"), nativeStart);
        } catch (Exception e) {
            Log.e(TAG, "settings.ini failed", e);
        }
    }

    private static String stamp(Context c) {
        try {
            return FrontHost.get().versionCode() + "-" + c.getPackageManager().getPackageInfo(c.getPackageName(), 0).lastUpdateTime;
        } catch (Exception e) {
            return String.valueOf(FrontHost.get().versionCode());
        }
    }

    private static void installMod(Context c, File dir) throws Exception {
        File stampFile = new File(dir, ".timeflash-mod-version");
        String want = stamp(c);
        if (stampFile.isFile() && want.equals(readAll(new FileInputStream(stampFile)).trim()))
            return;
        File mod = new File(dir, "mods/TimeFlash");
        deleteTree(mod); // scripts removed in a newer version must not linger
        copyAssetTree(c.getAssets(), "game/mods", new File(dir, "mods"));
        try (OutputStream out = new FileOutputStream(stampFile)) {
            out.write(want.getBytes(StandardCharsets.UTF_8));
        }
        Log.i(TAG, "installed mod files (" + want + ")");
    }

    private static void copyAssetTree(AssetManager am, String path, File dest) throws Exception {
        String[] list = am.list(path);
        if (list == null || list.length == 0) {
            // a file (asset directories are never empty here)
            dest.getParentFile().mkdirs();
            try (InputStream in = am.open(path); OutputStream out = new FileOutputStream(dest)) {
                byte[] buf = new byte[64 * 1024];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            }
            return;
        }
        dest.mkdirs();
        for (String name : list)
            copyAssetTree(am, path + "/" + name, new File(dest, name));
    }

    private static void deleteTree(File f) {
        File[] kids = f.listFiles();
        if (kids != null)
            for (File k : kids) deleteTree(k);
        f.delete();
    }

    private static String readAll(InputStream in) throws Exception {
        StringBuilder sb = new StringBuilder();
        try (BufferedReader r = new BufferedReader(new InputStreamReader(in, StandardCharsets.UTF_8))) {
            char[] buf = new char[8192];
            int n;
            while ((n = r.read(buf)) > 0) sb.append(buf, 0, n);
        }
        return sb.toString();
    }

    /** replaces key=...; a key the template does not have goes at the top of [TimeFlash] */
    private static String setKey(String ini, String key, String value) {
        Matcher m = Pattern.compile("(?m)^" + Pattern.quote(key) + "=.*$").matcher(ini);
        if (m.find()) return m.replaceFirst(Matcher.quoteReplacement(key + "=" + value));
        Matcher sec = Pattern.compile("(?m)^\\[TimeFlash\\][^\\n]*\\n").matcher(ini);
        if (sec.find()) return ini.substring(0, sec.end()) + key + "=" + value + "\n" + ini.substring(sec.end());
        return ini + "\n[TimeFlash]\n" + key + "=" + value + "\n";
    }

    private static String getKey(String ini, String key) {
        Matcher m = Pattern.compile("(?m)^" + Pattern.quote(key) + "=(.*)$").matcher(ini);
        return m.find() ? m.group(1).trim() : null;
    }

    /** BGMVolume / SFXVolume of the game folder's settings.ini (0.0-1.0, the engine saves them) as a percent; 100 when missing */
    static int iniVolume(Context c, String key) {
        try {
            File f = new File(Prefs.gameDir(c), "settings.ini");
            String v = f.isFile() ? getKey(readAll(new FileInputStream(f)), key) : null;
            return v == null || v.isEmpty() ? 100 : Math.round(Float.parseFloat(v) * 100);
        } catch (Exception e) {
            return 100;
        }
    }

    static void writeSettings(Context c, File out, String nativeStart) throws Exception {
        String ini = readAll(c.getAssets().open("game/settings.ini"));
        if (out.isFile()) {
            String old = readAll(new FileInputStream(out));
            for (String k : new String[] { "BGMVolume", "SFXVolume", "Language" }) {
                String v = getKey(old, k);
                if (v != null && !v.isEmpty()) ini = setKey(ini, k, v);
            }
        }
        // the pause screen's Music / Sound FX volume, when it was set there
        if (!Prefs.get(c, "musicVolume", "").isEmpty()) ini = setKey(ini, "BGMVolume", String.format(java.util.Locale.ROOT, "%.2f", Prefs.musicVolume(c) / 100f));
        if (!Prefs.get(c, "sfxVolume", "").isEmpty()) ini = setKey(ini, "SFXVolume", String.format(java.util.Locale.ROOT, "%.2f", Prefs.sfxVolume(c) / 100f));
        Map<String, String> set = new LinkedHashMap<>();
        set.put("GameMode", Prefs.mode(c));
        set.put("TransitionStyle", Prefs.transition(c));
        set.put("StartStage", Prefs.startStage(c));
        set.put("ScreenWidth", String.valueOf(screenWidth(Prefs.portrait(c))));
        // #28: settings page values (also applied live while the game runs, GameActivity.onResume)
        set.put("TransitionSpeed", Prefs.transitionSpeed(c));
        set.put("Soundtrack", Prefs.soundtrack(c));
        set.put("OriginalControls", "classic".equals(Prefs.spindash(c)) ? "1" : "0");
        set.put("FullScreen", Prefs.fullscreen(c) ? "true" : "false");
        set.put("CameraStyle", Prefs.camera(c)); // #42
        set.put("JumpSound", Prefs.jumpSound(c)); // #60
        set.put("JumpVolume", String.valueOf(Prefs.jumpVolume(c))); // #69
        set.put("Zoom", String.valueOf(Prefs.zoom(c))); // #52
        set.put("FastForwardSpeed", String.valueOf(Prefs.ffSpeed(c))); // #33
        set.put("SkipActEnd", Prefs.skipActEnd(c) ? "true" : "false"); // #32
        set.put("NoBoss", Prefs.noBoss(c) ? "true" : "false"); // #73: what a new slot starts with
        set.put("NoFlightAssist", Prefs.noFlightAssist(c) ? "true" : "false");
        set.put("ClassicMenus", Prefs.classicMenus(c) ? "true" : "false"); // #36
        // the app's native slot screen: the engine never shows its own title, it starts what the screen picked and quits at its way back
        set.put("NativeFront", "true");
        set.put("NativeStart", nativeStart == null ? "" : nativeStart);
        for (Map.Entry<String, String> e : set.entrySet()) ini = setKey(ini, e.getKey(), e.getValue());
        File tmp = new File(out.getPath() + ".tmp");
        try (OutputStream o = new FileOutputStream(tmp)) {
            o.write(ini.getBytes(StandardCharsets.UTF_8));
        }
        if (!tmp.renameTo(out)) throw new Exception("rename failed");
    }
}
