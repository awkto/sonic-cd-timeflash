package dev.awkto.timeflash;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/**
 * The menus' art, cut at runtime out of the player's own Data.rsdk (Sonic CD 2011, RSDKv3): sprites, the game's bitmap fonts and
 * animation strips. Nothing of the game is in the APK or the repository: the crop rectangles are the ones the game's own scripts use
 * (Data/Scripts/Menu, Title, Global, Secrets, TitleCards; animation frames from Data/Animations/*.ani), and the result is cached as
 * PNG files in the app's files folder ("cdart/"), cut again when Data.rsdk changes (its size and date are the key).
 * Crop + transparency only: never recoloured.
 */
final class CdArt {
    private static final String TAG = "TimeFlash";
    static final int VERSION = 2; // bump when the list below changes
    private static final Map<String, Bitmap> cache = new HashMap<>();
    private static final Map<String, Font> fonts = new HashMap<>();

    private CdArt() {}

    static File dir(Context c) { return new File(FrontHost.get().artDir(c), "cdart"); }

    private static String key(Context c) {
        File d = Prefs.dataFile(c);
        return VERSION + ":" + d.length() + ":" + d.lastModified();
    }

    /** the art of the current Data.rsdk is cut and cached */
    static boolean ready(Context c) {
        try {
            File k = new File(dir(c), "key");
            return k.isFile() && new String(Files.readAllBytes(k.toPath()), StandardCharsets.UTF_8).equals(key(c));
        } catch (IOException e) {
            return false;
        }
    }

    /** cut everything (a second or two); call off the UI thread. True when done. */
    static synchronized boolean extract(Context c) {
        if (ready(c)) return true;
        File out = dir(c);
        File[] old = out.listFiles();
        if (old != null) for (File f : old) f.delete();
        out.mkdirs();
        synchronized (cache) { cache.clear(); fonts.clear(); }
        try (Pack p = new Pack(Prefs.dataFile(c))) {
            new Cutter(p, out).run();
            Files.write(new File(out, "key").toPath(), key(c).getBytes(StandardCharsets.UTF_8));
            return true;
        } catch (Exception e) {
            Log.e(TAG, "art: cutting the menu art failed", e);
            return false;
        }
    }

    /** a cut sprite, or null (missing data) */
    static Bitmap get(Context c, String name) {
        synchronized (cache) {
            Bitmap b = cache.get(name);
            if (b == null && !cache.containsKey(name)) {
                File f = new File(dir(c), name + ".png");
                b = f.isFile() ? BitmapFactory.decodeFile(f.getPath()) : null;
                cache.put(name, b);
            }
            return b;
        }
    }

    /** one of the game's bitmap fonts: menu (white), sb / so / sc (blue / orange / cyan), card (title card yellow), grad (headings) */
    static Font font(Context c, String name) {
        synchronized (cache) {
            Font f = fonts.get(name);
            if (f == null) {
                f = Font.load(c, name);
                if (f != null) fonts.put(name, f);
            }
            return f;
        }
    }

    /** an animation strip: frame size and count (a-<name>.png holds the frames side by side, on one pivot) */
    static int[] strip(Context c, String name) {
        Bitmap b = get(c, "a-" + name);
        if (b == null) return null;
        try {
            String[] v = new String(Files.readAllBytes(new File(dir(c), "a-" + name + ".txt").toPath()), StandardCharsets.UTF_8).trim().split(" ");
            return new int[] { Integer.parseInt(v[0]), Integer.parseInt(v[1]), Integer.parseInt(v[2]) };
        } catch (Exception e) {
            return null;
        }
    }

    // ---------------------------------------------------------------- fonts
    static final class Font {
        Bitmap atlas;
        int h, adv, space;
        final int[] x = new int[128], w = new int[128];

        static Font load(Context c, String name) {
            Bitmap a = get(c, "font-" + name);
            File m = new File(dir(c), "font-" + name + ".txt");
            if (a == null || !m.isFile()) return null;
            try {
                Font f = new Font();
                f.atlas = a;
                String[] lines = new String(Files.readAllBytes(m.toPath()), StandardCharsets.UTF_8).split("\n");
                String[] head = lines[0].trim().split(" ");
                f.h = Integer.parseInt(head[0]);
                f.adv = Integer.parseInt(head[1]);
                f.space = Integer.parseInt(head[2]);
                for (int i = 0; i < 128; i++) f.w[i] = -1;
                for (int i = 1; i < lines.length; i++) {
                    String[] v = lines[i].trim().split(" ");
                    if (v.length < 3) continue;
                    int ch = Integer.parseInt(v[0]);
                    f.x[ch] = Integer.parseInt(v[1]);
                    f.w[ch] = Integer.parseInt(v[2]);
                }
                return f;
            } catch (Exception e) {
                return null;
            }
        }

        boolean has(char ch) { return ch < 128 && w[ch] >= 0; }

        /** width in font pixels of a string (upper case; unknown characters are skipped) */
        int width(String s) {
            int t = 0;
            for (char ch : s.toUpperCase(Locale.ROOT).toCharArray()) {
                if (ch == ' ') t += space;
                else if (has(ch)) t += w[ch] + adv;
            }
            return Math.max(0, t - adv);
        }
    }

    // ---------------------------------------------------------------- cutting
    private static final class Cutter {
        final Pack p;
        final File out;
        final Map<String, Sheet> sheets = new HashMap<>();

        Cutter(Pack p, File out) { this.p = p; this.out = out; }

        Sheet sheet(String name) throws IOException {
            Sheet s = sheets.get(name);
            if (s == null && !sheets.containsKey(name)) {
                byte[] b = p.read("Data/Sprites/" + name + ".gif");
                s = b == null ? null : Gif.decode(b);
                if (s == null) Log.w(TAG, "art: no " + name);
                sheets.put(name, s);
            }
            return s;
        }

        /** crop; bg = palette indices that are transparent (opaque: none); trim to the visible pixels */
        Bitmap cut(String sheet, int x, int y, int w, int h, boolean trim, boolean opaque, int... bg) throws IOException {
            Sheet s = sheet(sheet);
            if (s == null) return null;
            w = Math.min(w, s.w - x);
            h = Math.min(h, s.h - y);
            if (w <= 0 || h <= 0) return null;
            if (bg.length == 0 && !opaque) bg = new int[] { 0 };
            int[] px = new int[w * h];
            int x0 = w, y0 = h, x1 = -1, y1 = -1;
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++) {
                    int ix = s.idx[(y + j) * s.w + x + i] & 0xFF;
                    boolean clear = false;
                    if (!opaque) for (int b : bg) if (b == ix) clear = true;
                    if (clear) continue;
                    px[j * w + i] = 0xFF000000 | s.pal[ix];
                    if (i < x0) x0 = i;
                    if (i > x1) x1 = i;
                    if (j < y0) y0 = j;
                    if (j > y1) y1 = j;
                }
            Bitmap b = Bitmap.createBitmap(px, w, h, Bitmap.Config.ARGB_8888);
            if (!trim || opaque || x1 < 0) return b;
            return Bitmap.createBitmap(b, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
        }

        void save(String name, Bitmap b) throws IOException {
            if (b == null) return;
            try (FileOutputStream o = new FileOutputStream(new File(out, name + ".png"))) {
                b.compress(Bitmap.CompressFormat.PNG, 100, o);
            }
        }

        void crop(String sheet, String name, int x, int y, int w, int h, int... bg) throws IOException { save(name, cut(sheet, x, y, w, h, true, false, bg)); }
        void keep(String sheet, String name, int x, int y, int w, int h) throws IOException { save(name, cut(sheet, x, y, w, h, false, false)); }
        void opaque(String sheet, String name, int x, int y, int w, int h) throws IOException { save(name, cut(sheet, x, y, w, h, false, true)); }

        void run() throws IOException {
            final String T = "Title/Title", M1 = "Menu/MenuGfx1_EN", M2 = "Menu/MenuGfx2_EN", P = "Global/Pause_EN", G = "Global/Display";
            // title (Title/Background.txt, Logo.txt, Start.txt); index 128 is the sky colour baked round the mountains
            crop(T, "t-sonic", 1, 1, 104, 120);
            crop(T, "t-wing", 381, 73, 130, 152);
            crop(T, "t-logo", 1, 122, 220, 80);
            crop(T, "t-planet", 257, 146, 120, 104);
            crop(T, "t-mtn-l", 256, 4, 176, 68, 0, 128);
            crop(T, "t-mtn-r", 256, 77, 124, 68, 0, 128);
            crop(T, "t-touch", 106, 91, 117, 11);
            opaque(T, "t-water", 0, 447, 512, 65);
            keep(T, "t-arm0", 210, 203, 45, 55);
            keep(T, "t-arm1", 223, 125, 32, 61);
            keep(T, "t-arm2", 230, 63, 25, 61);
            keep(T, "t-arm3", 225, 1, 30, 61);
            keep("Title/Clouds", "t-clouds", 0, 0, 256, 256);
            // menus (BGAnimation.txt, MenuHeading.txt, MenuButton.txt, LoadSaveMenu.txt, OptionsMenu.txt, SoundMenu.txt, ExtrasMenu.txt)
            keep(M1, "m-bg", 0, 0, 320, 224);
            opaque(M1, "m-cdbar", 1, 225, 191, 9);
            crop(M1, "m-emblem", 154, 235, 132, 113, 0, 31);
            crop(M2, "h-main", 1, 615, 160, 30);
            crop(M2, "h-save", 1, 646, 160, 30);
            crop(M2, "h-options", 71, 677, 90, 30);
            crop(M2, "h-extras", 1, 708, 160, 30);
            crop(M2, "btn-bar", 259, 71, 144, 21);
            int[][] gears = { { 389, 1 }, { 422, 1 }, { 455, 1 }, { 446, 34 } };
            for (int k = 0; k < 4; k++) crop(M2, "gear-" + (k + 1), gears[k][0], gears[k][1], 32, 32);
            crop(M2, "gear", 479, 34, 32, 32);
            crop(M2, "gear-lock", 479, 359, 32, 32);
            crop(M2, "mini-sonic", 259, 1, 40, 32);
            crop(M2, "mini-tails", 324, 1, 40, 32);
            crop(M2, "tri", 488, 1, 13, 13);
            crop(M2, "back", 404, 146, 64, 24);
            crop(M2, "b-yes", 404, 319, 64, 21);
            crop(M2, "b-no-hi", 404, 385, 64, 21);
            crop(M2, "b-delete", 404, 196, 64, 18);
            String[] lbl = { "newgame", "1", "startgame", "18", "extras", "103", "stagesel", "171", "settings", "205", "credits", "222", "exit", "581" };
            for (int i = 0; i < lbl.length; i += 2) {
                int y = Integer.parseInt(lbl[i + 1]);
                crop(M2, "l-" + lbl[i], 1, y, 128, 16);
                crop(M2, "l-" + lbl[i] + "-hi", 130, y, 128, 16);
            }
            crop(M2, "l-playersel", 1, 477, 224, 16);
            crop(M2, "l-delq", 1, 443, 224, 16);
            String[] zn = { "pp", "cc", "tt", "qq", "ww", "ss", "mm" };
            for (int k = 0; k < zn.length; k++) {
                crop(M2, "zn-" + zn[k], 259, 93 + 17 * k, 144, 16);
                crop(M2, "zn-" + zn[k] + "-hi", 259, 268 + 17 * k, 144, 16);
            }
            crop(M2, "ps-sonic", 26, 357, 32, 40);
            crop(M2, "ps-tails", 59, 365, 32, 32);
            crop(M2, "ps-tails-lock", 72, 332, 32, 32);
            crop(M2, "ps-border", 405, 88, 48, 48);
            crop(M2, "n-sonic", 454, 88, 27, 8);
            crop(M2, "n-sonic-hi", 454, 97, 27, 8);
            crop(M2, "n-tails", 482, 88, 24, 8);
            crop(M2, "n-tails-hi", 482, 97, 24, 8);
            crop(M2, "n-tails-lock", 92, 365, 24, 8);
            for (int k = 0; k < 7; k++) keep(M2, "ts-" + k, 404 + 9 * k, 137, 8, 8);
            keep(M2, "ts-off", 467, 137, 8, 8);
            keep(M2, "vol-min", 171, 324, 38, 20);
            keep(M2, "vol-full", 171, 345, 38, 20);
            crop(M2, "minus", 168, 366, 20, 20);
            crop(M2, "plus", 189, 366, 20, 20);
            crop(M2, "sd-s2", 210, 324, 48, 48);
            crop(M2, "sd-cd", 210, 373, 48, 48);
            crop(M2, "sd-s2-hi", 119, 324, 48, 48);
            crop(M2, "sd-cd-hi", 119, 373, 48, 48);
            crop(M2, "l-original", 259, 35, 88, 8);
            crop(M2, "l-genesis", 259, 44, 88, 8);
            crop(M2, "l-original-hi", 348, 35, 87, 8);
            crop(M2, "l-genesis-hi", 348, 44, 87, 8);
            crop(M2, "st-egg0", 259, 513, 40, 40);
            crop(M2, "st-egg1", 259, 554, 40, 40);
            crop(M2, "st-jp", 300, 513, 64, 21);
            crop(M2, "st-jp-hi", 300, 535, 64, 21);
            crop(M2, "st-us", 365, 513, 64, 21);
            crop(M2, "st-us-hi", 365, 535, 64, 21);
            crop(M2, "st-note0", 300, 557, 11, 19);
            crop(M2, "st-note1", 312, 557, 17, 16);
            String[] vids = { "opening", "106", "good", "285", "bad", "322" };
            for (int i = 0; i < vids.length; i += 2) crop(M2, "v-" + vids[i], 476, Integer.parseInt(vids[i + 1]), 36, 36);
            crop(M2, "vl-opening", 1, 496, 96, 8);
            crop(M2, "vl-good", 98, 496, 96, 8);
            crop(M2, "vl-bad", 98, 504, 96, 8);
            crop(M2, "egg-dj", 259, 513, 40, 40);
            // pause menu (Global/PauseMenu.txt), HUD and title card art (Global/Display.gif)
            crop(P, "p-heading", 0, 32, 128, 32);
            crop(P, "p-continue", 0, 69, 65, 11);
            crop(P, "p-restart", 0, 81, 55, 11);
            crop(P, "p-exit", 66, 69, 30, 11);
            for (int k = 0; k < 3; k++) keep(P, "p-sonic" + k, 1 + 17 * k, 103, 16, 24);
            for (int k = 0; k < 3; k++) crop(G, "act-" + (k + 1), 41 + 49 * k, 1, 48, 48);
            opaque(G, "sign-past", 90, 67, 32, 16);
            opaque(G, "sign-future", 123, 67, 32, 16);
            // the Past's machine (Transporter.txt: frame 0, and the wrecked top rows), the Metal Sonic projector and hologram
            crop("Global/Items3", "gen-ok", 175, 61, 80, 24);
            crop("Global/Items3", "gen-broken", 175, 1, 80, 28);
            crop("Global/Items3", "projector", 150, 86, 24, 24);
            crop("R7/Objects3", "metal-stand", 1, 1, 40, 40);
            opaque("Global/Items3", "warp-cells", 83, 0, 64, 256); // the Time Warp field (TimeWarp.txt #0-#13), for the warp strip preview
            // time stones (Special/ScoreScreen), Little Planet (DA Garden), decorations
            for (int k = 0; k < 7; k++) keep("Special/ScoreScreen", "stone-" + k, k * 17 + 1, 31, 16, 16);
            int[][] lp = { { 0, 0 }, { 256, 0 }, { 0, 256 } };
            for (int k = 0; k < 3; k++) crop("DAGarden/LittlePlanet", "lp-" + k, lp[k][0], lp[k][1], 256, 256);
            crop("Menu/MetalSonic", "metal", 5, 5, 118, 245, 0, 15);
            crop("Menu/MetalSonic", "post-past", 196, 52, 31, 64, 0, 15);
            crop("Menu/MetalSonic", "post-future", 196, 117, 32, 64, 0, 15);
            crop("Menu/SonicAmy", "sonic-amy", 0, 0, 256, 256);
            // time attack pictures (TAttack/TimeAttack.gif, 128 x 144): the zones, and two extra pictures
            int[][] ta = { { 0, 0 }, { 256, 0 }, { 384, 0 }, { 0, 144 }, { 128, 144 }, { 256, 144 }, { 384, 144 } };
            for (int k = 0; k < 7; k++) opaque("TAttack/TimeAttack", "ta-" + zn[k], ta[k][0], ta[k][1], 128, 144);
            opaque("TAttack/TimeAttack", "tx-3", 384, 288, 128, 144);
            opaque("TAttack/TimeAttack", "tx-7", 384, 432, 128, 144);
            // animation strips (Data/Animations/*.ani)
            strip("Sonic", "Spin Dash", "sonic-spindash", null);
            strip("Sonic", "Jumping", "sonic-ball", null);
            strip("Sonic", "Waiting", "sonic-wait", null);
            strip("Tails", "Running", "tails-run", new int[] { 0, 1, 2, 3 });
            fonts();
        }

        // ------------------------------------------------------------ .ani strips (Animation.cpp LoadAnimationFile)
        void strip(String ani, String anim, String name, int[] pick) throws IOException {
            byte[] b = p.read("Data/Animations/" + ani + ".ani");
            if (b == null) return;
            int o = 0, n = b[o++] & 0xFF;
            String[] sheetNames = new String[n];
            for (int i = 0; i < n; i++) {
                int l = b[o++] & 0xFF;
                sheetNames[i] = new String(b, o, l, StandardCharsets.ISO_8859_1).replaceAll("\\.gif$", "");
                o += l;
            }
            int count = b[o++] & 0xFF;
            for (int a = 0; a < count; a++) {
                int l = b[o++] & 0xFF;
                String nm = new String(b, o, l, StandardCharsets.ISO_8859_1);
                o += l;
                int frames = b[o] & 0xFF;
                o += 4;
                if (!nm.equals(anim)) {
                    o += 8 * frames;
                    continue;
                }
                int[][] f = new int[frames][];
                for (int k = 0; k < frames; k++, o += 8)
                    f[k] = new int[] { Math.min(n - 1, b[o] & 0xFF), b[o + 2] & 0xFF, b[o + 3] & 0xFF, b[o + 4] & 0xFF, b[o + 5] & 0xFF, b[o + 6], b[o + 7] };
                if (pick != null) {
                    int[][] g = new int[pick.length][];
                    for (int k = 0; k < pick.length; k++) g[k] = f[pick[k]];
                    f = g;
                }
                int l0 = 999, t0 = 999, r0 = -999, b0 = -999, pad = 2;
                for (int[] q : f) {
                    l0 = Math.min(l0, q[5]);
                    t0 = Math.min(t0, q[6]);
                    r0 = Math.max(r0, q[5] + q[3]);
                    b0 = Math.max(b0, q[6] + q[4]);
                }
                int cw = r0 - l0 + pad * 2, ch = b0 - t0 + pad * 2;
                int[] px = new int[cw * f.length * ch];
                for (int k = 0; k < f.length; k++) {
                    Bitmap c = cut(sheetNames[f[k][0]], f[k][1], f[k][2], f[k][3], f[k][4], false, false);
                    if (c == null) continue;
                    int ox = k * cw + f[k][5] - l0 + pad, oy = f[k][6] - t0 + pad;
                    for (int y = 0; y < c.getHeight(); y++)
                        for (int x = 0; x < c.getWidth(); x++) {
                            int v = c.getPixel(x, y);
                            if ((v >>> 24) != 0) px[(oy + y) * cw * f.length + ox + x] = v;
                        }
                }
                save("a-" + name, Bitmap.createBitmap(px, cw * f.length, ch, Bitmap.Config.ARGB_8888));
                Files.write(new File(out, "a-" + name + ".txt").toPath(), (cw + " " + ch + " " + f.length).getBytes(StandardCharsets.UTF_8));
                return;
            }
        }

        // ------------------------------------------------------------ fonts: one-row atlases + a glyph table
        void fonts() throws IOException {
            // the 2011 menu font (MenuGfx1, 8x16 cells on a 9 px grid, DemoMenu.txt)
            Glyphs g = new Glyphs(16);
            String[][] rows = { { "366", "ABCDEFGHIJKLMN" }, { "383", "OPQRSTUVWXYZ.," }, { "400", "0123456789" } };
            for (String[] r : rows)
                for (int k = 0; k < r[1].length(); k++) g.add(r[1].charAt(k), tight(cut("Menu/MenuGfx1_EN", 154 + 9 * k, Integer.parseInt(r[0]), 8, 16, false, false)));
            g.write("menu", 1, 6);
            // the stage select / sound test font in blue, orange and cyan (Secrets/StageSelect.txt)
            String[] names = { "sb", "so", "sc" };
            int[] y0 = { 49, 100, 151 };
            String[] srows = { "0123ABCDEFGHIJK", "4567LMNOPQRSTUV", "89-.WXYZ" };
            for (int f = 0; f < 3; f++) {
                Glyphs s = new Glyphs(16);
                for (int r = 0; r < 3; r++)
                    for (int k = 0; k < srows[r].length(); k++)
                        s.add(srows[r].charAt(k), tight(cut("Secrets/SecretMenus", 1 + 9 * k, y0[f] + 17 * r, 8, 16, false, false)));
                s.write(names[f], 1, 6);
            }
            // the zone title card letters (Global/Display.gif, TitleCards/*.txt): two rows, letters split at empty columns
            Glyphs c = new Glyphs(23);
            segment(c, cut("Global/Display", 41, 84, 182, 23, false, false, 0, 31), "ABCDEFGHIJKLMNOP");
            segment(c, cut("Global/Display", 41, 108, 182, 23, false, false, 0, 31), "QRSTUVWXYZ");
            c.write("card", 1, 8);
            // the gradient heading letters, from the "SAVE SELECT" heading (MenuHeading.txt #6)
            Glyphs h = new Glyphs(30);
            segment(h, cut(M2(), 1, 646, 160, 30, false, false), "SAVESELECT");
            h.write("grad", 1, 10);
        }

        private String M2() { return "Menu/MenuGfx2_EN"; }

        void segment(Glyphs g, Bitmap row, String chars) {
            if (row == null) return;
            int w = row.getWidth(), h = row.getHeight(), k = 0, s = -1;
            for (int x = 0; x <= w && k < chars.length(); x++) {
                boolean on = false;
                if (x < w) for (int y = 0; y < h && !on; y++) on = (row.getPixel(x, y) >>> 24) != 0;
                if (on && s < 0) s = x;
                if (!on && s >= 0) {
                    if (x - s > 2) g.add(chars.charAt(k++), Bitmap.createBitmap(row, s, 0, x - s, h)); // (a stray 1 px column is not a letter)
                    s = -1;
                }
            }
        }

        static Bitmap tight(Bitmap b) {
            if (b == null) return null;
            int x0 = b.getWidth(), x1 = -1;
            for (int x = 0; x < b.getWidth(); x++)
                for (int y = 0; y < b.getHeight(); y++)
                    if ((b.getPixel(x, y) >>> 24) != 0) {
                        x0 = Math.min(x0, x);
                        x1 = Math.max(x1, x);
                    }
            return x1 < 0 ? b : Bitmap.createBitmap(b, x0, 0, x1 - x0 + 1, b.getHeight());
        }

        final class Glyphs {
            final int h;
            final java.util.List<Character> ch = new java.util.ArrayList<>();
            final java.util.List<Bitmap> im = new java.util.ArrayList<>();

            Glyphs(int h) { this.h = h; }

            void add(char c, Bitmap b) {
                if (b == null || ch.contains(c)) return;
                ch.add(c);
                im.add(b);
            }

            void write(String name, int adv, int space) throws IOException {
                if (im.isEmpty()) return;
                int w = 0;
                for (Bitmap b : im) w += b.getWidth() + 1;
                Bitmap atlas = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
                android.graphics.Canvas cv = new android.graphics.Canvas(atlas);
                StringBuilder t = new StringBuilder(h + " " + adv + " " + space + "\n");
                int x = 0;
                for (int i = 0; i < im.size(); i++) {
                    cv.drawBitmap(im.get(i), x, 0, null);
                    t.append((int) ch.get(i)).append(' ').append(x).append(' ').append(im.get(i).getWidth()).append('\n');
                    x += im.get(i).getWidth() + 1;
                }
                save("font-" + name, atlas);
                Files.write(new File(out, "font-" + name + ".txt").toPath(), t.toString().getBytes(StandardCharsets.UTF_8));
            }
        }
    }

    // ---------------------------------------------------------------- GIF (palette indices kept)
    static final class Sheet {
        int w, h;
        byte[] idx;
        int[] pal;
    }

    static final class Gif {
        static Sheet decode(byte[] d) throws IOException {
            if (d.length < 13 || d[0] != 'G' || d[1] != 'I' || d[2] != 'F') throw new IOException("not a GIF");
            Sheet s = new Sheet();
            s.w = u16(d, 6);
            s.h = u16(d, 8);
            int flags = d[10] & 0xFF, p = 13;
            int[] global = null;
            if ((flags & 0x80) != 0) {
                int n = 2 << (flags & 7);
                global = palette(d, p, n);
                p += n * 3;
            }
            s.idx = new byte[s.w * s.h];
            while (p < d.length) {
                int b = d[p++] & 0xFF;
                if (b == 0x21) {
                    p++;
                    while (p < d.length && d[p] != 0) p += (d[p] & 0xFF) + 1;
                    p++;
                } else if (b == 0x2C) {
                    int ix = u16(d, p), iy = u16(d, p + 2), iw = u16(d, p + 4), ih = u16(d, p + 6), f = d[p + 8] & 0xFF;
                    p += 9;
                    int[] pal = global;
                    if ((f & 0x80) != 0) {
                        int n = 2 << (f & 7);
                        pal = palette(d, p, n);
                        p += n * 3;
                    }
                    s.pal = new int[256];
                    if (pal != null) System.arraycopy(pal, 0, s.pal, 0, Math.min(256, pal.length));
                    int min = d[p++] & 0xFF;
                    java.io.ByteArrayOutputStream data = new java.io.ByteArrayOutputStream();
                    while (p < d.length && d[p] != 0) {
                        int n = d[p] & 0xFF;
                        data.write(d, p + 1, Math.min(n, d.length - p - 1));
                        p += n + 1;
                    }
                    p++;
                    byte[] pix = lzw(data.toByteArray(), min, iw * ih);
                    boolean inter = (f & 0x40) != 0;
                    int[] rows = new int[ih];
                    if (inter) {
                        int r = 0;
                        for (int y = 0; y < ih; y += 8) rows[r++] = y;
                        for (int y = 4; y < ih; y += 8) rows[r++] = y;
                        for (int y = 2; y < ih; y += 4) rows[r++] = y;
                        for (int y = 1; y < ih; y += 2) rows[r++] = y;
                    } else for (int y = 0; y < ih; y++) rows[y] = y;
                    for (int r = 0; r < ih; r++) {
                        int ty = iy + rows[r];
                        if (ty < 0 || ty >= s.h) continue;
                        for (int x = 0; x < iw; x++) {
                            int tx = ix + x;
                            if (tx >= 0 && tx < s.w) s.idx[ty * s.w + tx] = pix[r * iw + x];
                        }
                    }
                    return s;
                } else break;
            }
            throw new IOException("GIF without an image");
        }

        private static int[] palette(byte[] d, int p, int n) {
            int[] pal = new int[n];
            for (int i = 0; i < n; i++) pal[i] = (d[p + i * 3] & 0xFF) << 16 | (d[p + i * 3 + 1] & 0xFF) << 8 | (d[p + i * 3 + 2] & 0xFF);
            return pal;
        }

        private static int u16(byte[] d, int o) { return (d[o] & 0xFF) | (d[o + 1] & 0xFF) << 8; }

        private static byte[] lzw(byte[] data, int minSize, int count) {
            byte[] out = new byte[count];
            int clear = 1 << minSize, end = clear + 1;
            int[] prefix = new int[4096];
            byte[] suffix = new byte[4096], stack = new byte[4097];
            int size = minSize + 1, mask = (1 << size) - 1, next = clear + 2, old = -1, first = 0;
            int bits = 0, acc = 0, pos = 0, o = 0;
            for (int i = 0; i < clear; i++) suffix[i] = (byte) i;
            while (o < count) {
                while (bits < size) {
                    if (pos >= data.length) return out;
                    acc |= (data[pos++] & 0xFF) << bits;
                    bits += 8;
                }
                int code = acc & mask;
                acc >>>= size;
                bits -= size;
                if (code == clear) {
                    size = minSize + 1;
                    mask = (1 << size) - 1;
                    next = clear + 2;
                    old = -1;
                    continue;
                }
                if (code == end) break;
                if (old == -1) {
                    out[o++] = suffix[code];
                    old = code;
                    first = code;
                    continue;
                }
                int in = code, sp = 0;
                if (code >= next) {
                    stack[sp++] = (byte) first;
                    code = old;
                }
                while (code >= clear) {
                    stack[sp++] = suffix[code];
                    code = prefix[code];
                }
                first = suffix[code] & 0xFF;
                stack[sp++] = (byte) first;
                if (next < 4096) {
                    prefix[next] = old;
                    suffix[next] = (byte) first;
                    next++;
                    if ((next & mask) == 0 && next < 4096) {
                        size++;
                        mask = (1 << size) - 1;
                    }
                }
                old = in;
                while (sp > 0 && o < count) out[o++] = stack[--sp];
            }
            return out;
        }
    }

    // ---------------------------------------------------------------- the RSDKv3 data pack (Reader.cpp)
    static final class Pack implements AutoCloseable {
        private static final byte[] KA = "4RaS9D7KaEbxcp2o5r6t\0".getBytes(StandardCharsets.ISO_8859_1);
        private static final byte[] KB = "3tRaUxLmEaSn\0".getBytes(StandardCharsets.ISO_8859_1);
        private final RandomAccessFile f;
        private final Map<String, long[]> files = new HashMap<>();

        Pack(File path) throws IOException {
            f = new RandomAccessFile(path, "r");
            long len = f.length();
            byte[] head = new byte[6];
            f.readFully(head);
            long hs = (head[0] & 0xFFL) | (head[1] & 0xFFL) << 8 | (head[2] & 0xFFL) << 16 | (head[3] & 0xFFL) << 24;
            int dc = (head[4] & 0xFF) | (head[5] & 0xFF) << 8;
            if (hs <= 0 || hs > len || dc <= 0 || dc > 4096) throw new IOException("not an RSDKv3 data pack");
            byte[] table = new byte[(int) hs - 6];
            f.readFully(table);
            String[] names = new String[dc];
            long[] offs = new long[dc];
            int p = 0;
            for (int i = 0; i < dc; i++) {
                int n = table[p++] & 0xFF;
                byte[] nb = new byte[n];
                for (int k = 0; k < n; k++) nb[k] = (byte) ((table[p + k] ^ (0xFF - n)) & 0xFF);
                p += n;
                names[i] = new String(nb, StandardCharsets.ISO_8859_1);
                offs[i] = (table[p] & 0xFFL) | (table[p + 1] & 0xFFL) << 8 | (table[p + 2] & 0xFFL) << 16 | (table[p + 3] & 0xFFL) << 24;
                p += 4;
            }
            byte[] hdr = new byte[256 + 4];
            for (int i = 0; i < dc; i++) {
                long q = offs[i] + hs, end = (i + 1 < dc ? offs[i + 1] : len - hs) + hs;
                while (q < end) {
                    f.seek(q);
                    int n = f.read();
                    if (n < 0) break;
                    f.readFully(hdr, 0, n + 4);
                    byte[] nb = new byte[n];
                    for (int k = 0; k < n; k++) nb[k] = (byte) (~hdr[k] & 0xFF);
                    long size = (hdr[n] & 0xFFL) | (hdr[n + 1] & 0xFFL) << 8 | (hdr[n + 2] & 0xFFL) << 16 | (hdr[n + 3] & 0xFFL) << 24;
                    long data = q + 1 + n + 4;
                    files.put((names[i] + new String(nb, StandardCharsets.ISO_8859_1)).toLowerCase(Locale.ROOT), new long[] { data, size });
                    q = data + size;
                }
            }
        }

        byte[] read(String name) throws IOException {
            long[] e = files.get(name.toLowerCase(Locale.ROOT));
            if (e == null) return null;
            byte[] b = new byte[(int) e[1]];
            f.seek(e[0]);
            f.readFully(b);
            return decrypt(b, b.length);
        }

        private static byte[] decrypt(byte[] buf, int size) {
            int no = (size & 0x1FC) >> 2, pb = (no % 9) + 1, pa = (no % pb) + 1;
            boolean sw = false;
            byte[] out = new byte[buf.length];
            for (int k = 0; k < buf.length; k++) {
                int d = (buf[k] & 0xFF) ^ (KB[pb] & 0xFF) ^ no;
                pb++;
                if (sw) d = ((d & 0xF) << 4) | (d >> 4);
                d ^= KA[pa] & 0xFF;
                pa++;
                out[k] = (byte) d;
                if (pa <= 19 || pb <= 11) {
                    if (pa > 19) { pa = 1; sw = !sw; }
                    if (pb > 11) { pb = 1; sw = !sw; }
                } else {
                    no = (no + 1) & 0x7F;
                    if (sw) { sw = false; pa = (no % 12) + 6; pb = (no % 5) + 4; }
                    else { sw = true; pa = (no % 15) + 3; pb = (no % 7) + 1; }
                }
            }
            return out;
        }

        @Override
        public void close() throws IOException { f.close(); }
    }
}
