package dev.awkto.timeflash;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.view.View;

import java.util.ArrayList;
import java.util.List;

/**
 * A live preview of one time travel transition: the engine's own masks (engine/RSDKv3/TFTransition.cpp, TF_BuildMask,
 * TF_BuildAnchored, TF_DrawFly, TF_DrawWarpStrip and the light / shade pass of TF_TransFrameEnd), with the same hash, noise, Bayer
 * matrix, 16 px tiles, thresholds, easing and frame counts, on a 320 x 240 screen. Old = a Past frame, new = the Good Future of the
 * same zone (the player's own captures, ZonePics), Sonic standing in the middle facing right: rip, wind, sweep and warp strip run
 * right to left (against his travel), anchored starts at the right edge. Two game frames per step (30 fps).
 */
final class TransitionPreview extends View {
    static final int W = 320, H = 240, S = 320;
    private static final int SX = 165, SY = 100, XS0 = 0, RIPDIR = -1, ADIR = 1;
    private static final float RMAX = rmax();
    private static final int[][] BAYER = { { 0, 32, 8, 40, 2, 34, 10, 42 }, { 48, 16, 56, 24, 50, 18, 58, 26 }, { 12, 44, 4, 36, 14, 46, 6, 38 },
                                           { 60, 28, 52, 20, 62, 30, 54, 22 }, { 3, 35, 11, 43, 1, 33, 9, 41 }, { 51, 19, 59, 27, 49, 17, 57, 25 },
                                           { 15, 47, 7, 39, 13, 45, 5, 37 }, { 63, 31, 55, 23, 61, 29, 53, 21 } };
    private static final int HOLD_OLD = 36, HOLD_NEW = 50;

    // the two frames and the warp cells, shared by every preview
    private static int[] OLD, NEW, WARP;

    private final String style;
    private int speed; // 0 normal, 1 slow, 2 slower
    private int F, t, hold, acap, adis, akick, wd;
    private boolean over, active;
    private int[] flip;
    private final byte[] mask = new byte[W * H];
    private final int[] fx = new int[W * H], shade = new int[W * H], lead = new int[H], out = new int[W * H];
    private final List<float[]> fly = new ArrayList<>();
    private final Bitmap bmp = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
    private final Paint paint = Px.pixelPaint();
    private final Rect src = new Rect(0, 0, W, H), dst = new Rect(), vis = new Rect();

    TransitionPreview(Context c, String style, int speed) {
        super(c);
        this.style = style;
        this.speed = speed;
        frames(c);
        reset();
        setContentDescription(style + " transition preview");
    }

    void setSpeed(int s) {
        if (s == speed) return;
        speed = s;
        reset();
    }

    private void reset() {
        F = "instant".equals(style) ? 1 : 40 * new int[] { 2, 4, 6 }[speed] / 2;
        t = -HOLD_OLD;
        hold = 0;
        over = false;
        active = false;
        if ("anchored".equals(style)) {
            int f = 40 * new int[] { 2, 4, 6 }[speed] / 2;
            acap = 180 + f * 3 / 2;
            adis = acap - 30;
            akick = Math.max(8, f / 2);
            flip = new int[20 * 15];
            java.util.Arrays.fill(flip, -1);
        }
    }

    @Override
    protected void onMeasure(int ws, int hs) {
        int w = MeasureSpec.getSize(ws);
        setMeasuredDimension(w, w * 3 / 4);
    }

    @Override
    protected void onDraw(Canvas cv) {
        if (OLD == null) {
            cv.drawColor(Color.BLACK);
            return;
        }
        boolean seen = isShown() && getGlobalVisibleRect(vis);
        if (seen) {
            step();
            compose();
            bmp.setPixels(out, 0, W, 0, 0, W, H);
        }
        dst.set(0, 0, getWidth(), getHeight());
        cv.drawBitmap(bmp, src, dst, paint);
        postInvalidateDelayed(seen ? 33 : 250); // off screen (scrolled away): no work, look again now and then
    }

    private void step() {
        t += 2;
        if (t >= 0 && !over) {
            active = build(t);
            if (!active) {
                over = true;
                hold = 0;
            }
        } else if (over && (hold += 2) > HOLD_NEW) reset();
    }

    // ---------------------------------------------------------------- the engine's math
    static int hash2(int x, int y, int seed) {
        int h = x * 0x8DA6B343 ^ y * 0xD8163841 ^ seed * 0xCB1AB31F;
        h ^= h >>> 13;
        h *= 0x5BD1E995;
        h ^= h >>> 15;
        return h;
    }

    static float hash01(int x, int y, int seed) { return (hash2(x, y, seed) & 0xFFFFFF) / 16777216f; }

    static float vnoise(float t, int seed) {
        int i = (int) Math.floor(t);
        float f = t - i;
        f = f * f * (3 - 2 * f);
        float a = hash01(i, 0, seed), b = hash01(i + 1, 0, seed);
        return a + (b - a) * f;
    }

    static float smooth(float x) { return x <= 0 ? 0 : x >= 1 ? 1 : x * x * (3 - 2 * x); }

    private static float d2(float px, float py) {
        float dx = px - SX, dy = py - SY;
        return dx * dx + dy * dy;
    }

    private static float rmax() {
        float m = 0;
        int[][] cs = { { 0, 0 }, { S, 0 }, { 0, H }, { S, H } };
        for (int[] c : cs) m = Math.max(m, (float) Math.hypot(c[0] - SX, c[1] - SY));
        return Math.min(520, Math.max(160, m));
    }

    private void tile(int tx, int ty, boolean old, int f8) {
        for (int y = ty * 16; y < ty * 16 + 16; y++)
            for (int x = tx * 16; x < tx * 16 + 16; x++) {
                int i = y * W + x;
                mask[i] = (byte) (old ? 1 : 0);
                if (f8 != 0) {
                    int bx = x & 15, by = y & 15;
                    boolean bd = bx == 0 || by == 0 || bx == 15 || by == 15;
                    fx[i] = bd ? Math.min(255, f8 + 55) : f8 >> 1;
                }
            }
    }

    /** the mask of frame t (of F); false when the transition is over */
    private boolean build(int t) {
        float p = (float) (t + 1) / F;
        java.util.Arrays.fill(mask, (byte) 0);
        java.util.Arrays.fill(fx, 0);
        java.util.Arrays.fill(shade, 0);
        fly.clear();
        switch (style) {
            case "instant":
                return t < 1;
            case "tiles":
            case "sweep": {
                float pe = p * 1.02f;
                for (int ty = 0; ty < 15; ty++)
                    for (int tx = 0; tx < 20; tx++) {
                        float thr;
                        if (style.equals("sweep")) {
                            float u = RIPDIR > 0 ? tx * 16 + 8 - XS0 : XS0 + S - (tx * 16 + 8), f = Math.min(1, Math.max(0, u / S));
                            thr = Math.max(0, 0.68f * f + 0.20f * hash01(tx, ty, 77) + 0.04f * (float) Math.sin(ty * 0.55f));
                        } else thr = 0.42f * hash01(tx, ty, 77) + 0.58f * Math.min(1, (float) Math.sqrt(d2(tx * 16 + 8, ty * 16 + 8)) / RMAX);
                        boolean old = !(pe > thr);
                        int f8 = 0;
                        if (!old) {
                            float a = (pe - thr) / 0.10f;
                            if (a < 1) f8 = (int) (200 * (1 - a) * (1 - a));
                        }
                        tile(tx, ty, old, f8);
                    }
                return t < F;
            }
            case "anchored": {
                float B = 48, R = 20, K = 0.30f * S;
                int Lf = 10;
                float k = t >= akick ? 1 : (float) t / akick, xx = t >= adis ? 1 : (float) t / adis;
                float G = S - K * (1 - (1 - k) * (1 - k)) - (S + B + R + 16 - K) * (float) Math.pow(xx, 2.2);
                int nOld = 0, nFx = 0;
                for (int ty = 0; ty < 15; ty++) {
                    float w1 = R * vnoise(ty * 0.35f, 61);
                    for (int tx = 0; tx < 20; tx++) {
                        float gc = ADIR * (tx * 16 + 8), thr1 = B * hash01(tx, ty, 77) + w1;
                        int j = ty * 20 + tx;
                        int f3 = adis + (int) (hash01(tx, ty, 91) * (acap - adis - Lf - 1));
                        if (flip[j] < 0 && (G <= gc + thr1 || t >= f3)) flip[j] = t;
                        boolean o = flip[j] < 0;
                        int f9 = 0;
                        if (!o && t - flip[j] < Lf) {
                            float a = (float) (t - flip[j]) / Lf;
                            f9 = (int) (200 * (1 - a) * (1 - a));
                        }
                        if (o) nOld++;
                        if (f9 > 0) nFx++;
                        tile(tx, ty, o, f9);
                    }
                }
                return t == 0 || nOld > 0 || nFx > 0;
            }
            case "dither": {
                float pd = smooth(p) * 1.02f, dd = 0;
                for (int y = 0; y < H; y++)
                    for (int x = 0; x < W; x++) {
                        if ((x & 3) == 0) dd = Math.min(1, (float) Math.sqrt(d2(x, y)) / RMAX);
                        float th = 0.5f * BAYER[(y >> 1) & 7][(x >> 1) & 7] / 64f + 0.5f * dd;
                        boolean ol = pd <= th;
                        int i = y * W + x;
                        mask[i] = (byte) (ol ? 1 : 0);
                        float ad = (pd - th) / 0.06f;
                        fx[i] = !ol && ad < 1 ? (int) (150 * (1 - ad)) : 0;
                    }
                return t < F;
            }
            case "radial": {
                float pr = p * (1.5f - 0.5f * p), band = 14, Rr = pr * (RMAX + band + 4), Ri = Math.max(0, Rr - band);
                float R2 = Rr * Rr, Ri2 = Ri * Ri, Ro2 = (Rr + 10) * (Rr + 10);
                for (int y = 0; y < H; y++)
                    for (int x = 0; x < W; x++) {
                        float q = d2(x, y);
                        boolean olr = q >= R2;
                        int f1 = 0, i = y * W + x;
                        mask[i] = (byte) (olr ? 1 : 0);
                        if (q >= Ri2 && q < Ro2) {
                            float dq = (float) Math.sqrt(q);
                            if (!olr) {
                                float ar = 1 - (Rr - dq) / band;
                                f1 = (int) (210 * ar * ar);
                            }
                            float near = 1 - Math.abs(dq - Rr) / 10;
                            if (near > 0 && (hash2(x, y, t >> 1) & 1023) < (int) (near * 70)) f1 = 255;
                        }
                        fx[i] = f1;
                    }
                return t < F;
            }
            case "blinds": {
                float db = 0;
                for (int y = 0; y < H; y++) {
                    float r = Math.abs((y & 15) - 7.5f) + 0.5f;
                    for (int x = 0; x < W; x++) {
                        if ((x & 3) == 0) db = Math.min(1, (float) Math.sqrt(d2(x, (y & ~15) + 8)) / RMAX);
                        float fill = Math.min(1, Math.max(0, (p - 0.55f * db) / 0.45f)), edge = fill * 8;
                        boolean ob = r > edge;
                        int i = y * W + x;
                        mask[i] = (byte) (ob ? 1 : 0);
                        fx[i] = fill > 0 && fill < 1 && r > edge - 1 && r <= edge ? 110 : 0;
                    }
                }
                return t < F;
            }
            case "rip": {
                float margin = 34, pp = smooth(p), front = -margin + pp * (S + 2 * margin);
                int fs = t >> 1;
                for (int y = 0; y < H; y++) {
                    float jag = 13 * (vnoise(y / 14f, 11) - 0.5f) + 7 * (vnoise(y / 5f, 12) - 0.5f) + 3 * (hash01(y, 13, 0) - 0.5f)
                            + 3 * (vnoise(y / 7f, 14 + fs) - 0.5f) + 5 * (float) Math.sin(y * 0.045f + 1.3f);
                    int fi = (int) Math.floor(front + jag * (0.5f + 0.5f * (1 - Math.abs(2 * pp - 1))));
                    for (int x = 0; x < W; x++) {
                        int u = RIPDIR > 0 ? x : S - 1 - x, d = u - fi, fr = 0, sd = 0, i = y * W + x;
                        mask[i] = (byte) (d >= 0 ? 1 : 0);
                        if (d > -16 && d < 14) {
                            if (d >= 0) {
                                if (d < 2) fr = 255;
                                else if (d < 4) fr = 90;
                                else if (d < 11) sd = 170 - d * 14;
                            } else if (d >= -5) {
                                float ag = 1 + d / 6f;
                                fr = (int) (190 * ag * ag);
                            }
                            if (d > -14 && d < 12 && (hash2(x, y, fs + 99) & 511) < 6) fr = 255;
                        }
                        fx[i] = fr;
                        shade[i] = sd;
                    }
                }
                return t < F;
            }
            case "warpstrip": {
                wd = 40 + 16 * speed;
                float pw = smooth(p), lead0 = -14 + pw * (S + wd + 28);
                int fw = t >> 1;
                for (int y = 0; y < H; y++) {
                    float wav = 4 * (float) Math.sin(y * 0.045f + t * 0.21f) + 2.5f * (float) Math.sin(y * 0.11f - t * 0.33f);
                    int ld = (int) Math.floor(lead0 + wav);
                    lead[y] = ld;
                    for (int x = 0; x < W; x++) {
                        int u = RIPDIR > 0 ? x : S - 1 - x, dw = u - ld, fq = 0, sq = 0, i = y * W + x;
                        mask[i] = (byte) (dw >= 0 ? 1 : 0);
                        if (dw > -wd - 8 && dw < 8) {
                            int e = dw + wd;
                            if (dw >= 0) {
                                if (dw < 6) {
                                    float a1 = 1 - dw / 6f;
                                    fq = (int) (170 * a1 * a1);
                                }
                            } else if (e < 0) {
                                if (e >= -6) {
                                    float a2 = 1 + e / 6f;
                                    fq = (int) (170 * a2 * a2);
                                }
                            } else {
                                int in = Math.min(-dw - 1, e);
                                if (in < 2) fq = 235;
                                else if (in < 7) sq = 110 - in * 14;
                            }
                            if ((hash2(x, y, fw + 451) & 511) < 5) fq = 255;
                        }
                        fx[i] = fq;
                        shade[i] = sq;
                    }
                }
                return t < F;
            }
            case "wind": {
                int L = Math.max(2, (int) (F * 0.36f));
                float tdMax = Math.max(1, F - L - 1), Gw = tdMax > 6 ? tdMax - 5 : tdMax * 0.5f;
                for (int ty = 0; ty < 15; ty++) {
                    float rowGust = 2 * hash01(ty, 0, 32);
                    for (int tx = 0; tx < 20; tx++) {
                        float u = RIPDIR > 0 ? tx * 16 + 8 - XS0 : XS0 + S - (tx * 16 + 8), f4 = Math.min(1, Math.max(0, u / S));
                        f4 = 0.7f * f4 + 0.3f * f4 * f4;
                        float td = Math.min(tdMax, Math.max(0, Gw * f4 + 3 * hash01(tx, ty, 31) + rowGust));
                        int tt = t - (int) td;
                        tile(tx, ty, tt < 0, 0);
                        if (tt >= 0 && tt < L) {
                            float n = (float) tt / L, h1 = hash01(tx, ty, 41), h2 = hash01(tx, ty, 42), h3 = hash01(tx, ty, 43), h4 = hash01(tx, ty, 44);
                            float sf = 0.8f + 0.5f * h3, D = RIPDIR * sf * (2.6f * tt + 0.42f * tt * tt);
                            float Y = (h2 - 0.5f) * 3.4f * tt + (3 + 4 * h4) * (float) Math.sin(tt * 0.85f + h1 * 6.28f);
                            float th = (h1 - 0.5f) * 0.8f * tt * (1 + n);
                            fly.add(new float[] { tx * 16, ty * 16, tx * 16 + 8 + D, ty * 16 + 8 + Y, (float) Math.cos(th), (float) Math.sin(th),
                                                  1 - 0.55f * n, 1 - (float) Math.pow(n, 1.6) });
                        }
                    }
                }
                int NP = 70 * Math.max(F, 40) / 40, mod = (int) (tdMax + 5);
                for (int i = 0; i < NP; i++) {
                    int hh = hash2(i, 7, 500), b = (int) Integer.remainderUnsigned(hh, mod), age = t - b;
                    if (age < 0 || age > 9) continue;
                    float r1 = ((hh >>> 8) & 255) / 255f, r2 = ((hh >>> 16) & 255) / 255f;
                    int yy = (int) Integer.remainderUnsigned(hh >>> 3, H);
                    float uh = (b / Gw) * S - 24 * r1 + (7 + 8 * r2) * age;
                    int len = 5 + (int) (r1 * 9);
                    for (int kk = 0; kk < len; kk++) {
                        int u4 = (int) uh - kk;
                        if (u4 < 0 || u4 >= S) continue;
                        int x4 = RIPDIR > 0 ? u4 : S - 1 - u4, a4 = 235 - kk * (200 / len) - age * 12, j4 = yy * W + x4;
                        if (a4 > fx[j4] && a4 > 0) fx[j4] = a4;
                    }
                }
                return t < F;
            }
        }
        return false;
    }

    private void compose() {
        boolean on = t >= 0 && !over;
        if (!on) {
            System.arraycopy(t < 0 ? OLD : NEW, 0, out, 0, W * H);
            return;
        }
        for (int i = 0; i < W * H; i++) out[i] = mask[i] != 0 ? OLD[i] : NEW[i];
        if ("warpstrip".equals(style) && WARP != null) {
            int scroll = 4 * t;
            for (int y = 0; y < H; y++) {
                int ld = lead[y], ua = Math.max(0, ld - wd), ub = Math.min(S, ld), vt = y - scroll, cv = vt >> 5, ly0 = vt & 31;
                for (int u = ua; u < ub; u++) {
                    int ut = ld - 1 - u, cu = ut >> 5, lx = ut & 31, ly = ly0, h = hash2(cu, cv, 0x7A3);
                    int spr = ((Integer.remainderUnsigned(h, 7) * 4 + t) % 28) >> 1;
                    if (((h >>> 8) & 1) != 0) lx = 31 - lx;
                    if (((h >>> 9) & 1) != 0) ly = 31 - ly;
                    int sx = (spr < 8 ? 0 : 32) + lx, sy = (spr < 8 ? spr : spr - 8) * 32 + ly;
                    out[y * W + (RIPDIR > 0 ? u : S - 1 - u)] = WARP[sy * 64 + sx];
                }
            }
        }
        for (float[] ft : fly) { // TF_DrawFly: the old tile, turned, shrunk and dithered out
            float half = 8 * 1.4143f * ft[6] + 1, inv = 1 / ft[6];
            int dd = (int) (ft[7] * 64);
            int xa = Math.max(0, (int) Math.floor(ft[2] - half)), xb = Math.min(S, (int) Math.ceil(ft[2] + half));
            int ya = Math.max(0, (int) Math.floor(ft[3] - half)), yb = Math.min(H, (int) Math.ceil(ft[3] + half));
            for (int yy = ya; yy < yb; yy++) {
                float vy = yy + 0.5f - ft[3];
                for (int xx = xa; xx < xb; xx++) {
                    if (BAYER[yy & 7][xx & 7] >= dd) continue;
                    float vx = xx + 0.5f - ft[2];
                    int lx = (int) Math.floor((vx * ft[4] + vy * ft[5]) * inv + 8), ly = (int) Math.floor((vy * ft[4] - vx * ft[5]) * inv + 8);
                    if (lx < 0 || lx > 15 || ly < 0 || ly > 15) continue;
                    out[yy * W + xx] = OLD[((int) ft[1] + ly) * W + (int) ft[0] + lx];
                }
            }
        }
        for (int i = 0; i < W * H; i++) {
            int a = fx[i], s = shade[i];
            if (a == 0 && s == 0) continue;
            int c = out[i], r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
            if (a != 0) { // towards the pale cyan-white of the time warp sparkle
                r += ((230 - r) * a) >> 8;
                g += ((255 - g) * a) >> 8;
                b += ((255 - b) * a) >> 8;
            }
            if (s != 0) {
                int k = 256 - s;
                r = (r * k) >> 8;
                g = (g * k) >> 8;
                b = (b * k) >> 8;
            }
            out[i] = 0xFF000000 | r << 16 | g << 8 | b;
        }
    }

    // ---------------------------------------------------------------- the frames
    /**
     * Old and new: a Past and a Good Future capture of the same act (Palmtree Panic first), so the preview shows the player's own
     * game. Before any have been captured: the Little Planet of a bad future going to the one of a good future, on the title's sky.
     */
    private static synchronized void frames(Context c) {
        if (OLD != null) return;
        Bitmap a = null, b = null;
        outer:
        for (int z = 0; z < 7; z++)
            for (int act = 1; act <= 2; act++) {
                a = ZonePics.frame(c, z, act, 1);
                b = ZonePics.frame(c, z, act, 2);
                if (a != null && b != null) break outer;
                a = b = null;
            }
        if (a == null) {
            a = planet(c, "lp-2");
            b = planet(c, "lp-0");
        }
        if (a == null || b == null) return;
        OLD = fit(a);
        NEW = fit(b);
        Bitmap w = CdArt.get(c, "warp-cells");
        if (w != null && w.getWidth() == 64 && w.getHeight() == 256) {
            WARP = new int[64 * 256];
            w.getPixels(WARP, 0, 64, 0, 0, 64, 256);
        }
    }

    /** the frame's middle 320 x 240 (a zoomed or wide capture is cut down) */
    private static int[] fit(Bitmap b) {
        int[] px = new int[W * H];
        Bitmap s = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
        Canvas cv = new Canvas(s);
        cv.drawColor(Color.BLACK);
        cv.drawBitmap(b, (W - b.getWidth()) / 2f, (H - b.getHeight()) / 2f, null);
        s.getPixels(px, 0, W, 0, 0, W, H);
        return px;
    }

    private static Bitmap planet(Context c, String name) {
        Bitmap p = CdArt.get(c, name), water = CdArt.get(c, "t-water");
        if (p == null) return null;
        Bitmap s = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
        Canvas cv = new Canvas(s);
        cv.drawColor(Px.SKY);
        if (water != null) cv.drawBitmap(water, 0, H - water.getHeight(), null);
        cv.drawBitmap(p, (W - p.getWidth()) / 2f, (H - p.getHeight()) / 2f - 10, null);
        return s;
    }

    /** the frames changed (a new capture): the previews pick them up when they are made again */
    static synchronized void forget() { OLD = NEW = WARP = null; }
}
