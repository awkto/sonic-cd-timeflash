package dev.awkto.timeflash;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;

import java.io.File;
import java.io.FileOutputStream;

/**
 * Pictures of the zones in each time period for the save slot and level select cards. They come from the player's own game: while a
 * zone is played the app takes one frame of it (GameActivity, nativeCaptureTake) and keeps it here as zonepics/<stage folder>.png
 * (R11A = Palmtree Panic 1 Present, ...). A zone not played yet shows its time attack picture from Data.rsdk instead.
 */
final class ZonePics {
    static final String[] ZONE_IDS = { "pp", "cc", "tt", "qq", "ww", "ss", "mm" };
    static final String[] ZONE_NAMES = { "Palmtree Panic", "Collision Chaos", "Tidal Tempest", "Quartz Quadrant", "Wacky Workbench",
                                         "Stardust Speedway", "Metallic Madness" };
    static final String[] PERIOD_NAMES = { "Present", "Past", "Good Future", "Bad Future" };
    private static final String PERIOD_LETTERS = "ABCD"; // 0 Present, 1 Past, 2 Good Future, 3 Bad Future (stage folder letters)

    private ZonePics() {}

    static File dir(Context c) { return new File(FrontHost.get().artDir(c), "zonepics"); }

    /** the stage folder of a zone (0-6), act (1-3) and period (0-3): R11A .. R83D */
    static String folder(int zone, int act, int period) { return "R" + (zone == 0 ? 1 : zone + 2) + act + PERIOD_LETTERS.charAt(period); }

    /** zone 0-6, act, period of a stage folder, or null */
    static int[] parse(String f) {
        if (f == null || f.length() != 4 || f.charAt(0) != 'R') return null;
        int z = f.charAt(1) - '0', a = f.charAt(2) - '0', p = PERIOD_LETTERS.indexOf(f.charAt(3));
        if (z < 1 || z > 8 || z == 2 || a < 1 || a > 3 || p < 0) return null;
        return new int[] { z == 1 ? 0 : z - 2, a, p };
    }

    static void save(Context c, String folder, int[] argb, int w, int h) {
        if (parse(folder) == null) return;
        File d = dir(c);
        d.mkdirs();
        Bitmap b = Bitmap.createBitmap(argb, 2, w, w, h, Bitmap.Config.ARGB_8888);
        File tmp = new File(d, folder + ".tmp"), out = new File(d, folder + ".png");
        try (FileOutputStream o = new FileOutputStream(tmp)) {
            b.compress(Bitmap.CompressFormat.PNG, 100, o);
        } catch (Exception e) {
            return;
        }
        tmp.renameTo(out);
    }

    static boolean has(Context c, String folder) { return new File(dir(c), folder + ".png").isFile(); }

    /**
     * A picture of the zone in that period, framed for the cards (the HUD is left out; Sonic stands about 60 % down):
     * the frame played in that act, else another act of the zone in that period, else null.
     */
    static Bitmap picture(Context c, int zone, int act, int period) {
        File f = null;
        for (int a : new int[] { act, 1, 2, 3 }) {
            File t = new File(dir(c), folder(zone, a, period) + ".png");
            if (t.isFile()) {
                f = t;
                break;
            }
        }
        if (f == null) return null;
        Bitmap full = BitmapFactory.decodeFile(f.getPath());
        if (full == null) return null;
        int w = full.getWidth(), h = full.getHeight();
        // the camera keeps Sonic near the middle: a 200 x 150 window right of the HUD (Metallic Madness: lower, its HUD sits over him)
        int x0 = w / 2 - 40, y0 = h / 2 - 110;
        if (zone == 6) {
            x0 -= 30;
            y0 += 32;
        }
        x0 = Math.max(0, Math.min(w - 200, x0));
        y0 = Math.max(0, Math.min(h - 150, y0));
        return Bitmap.createBitmap(full, x0, y0, Math.min(200, w), Math.min(150, h));
    }

    /** the whole captured frame (transition previews), or null */
    static Bitmap frame(Context c, int zone, int act, int period) {
        File t = new File(dir(c), folder(zone, act, period) + ".png");
        return t.isFile() ? BitmapFactory.decodeFile(t.getPath()) : null;
    }

    /** the vertical framing point of a picture window: Sonic around 60 % down (Metallic Madness is cropped lower) */
    static float focusY(int zone) { return zone == 6 ? 0.05f : 0.6f; }
}
