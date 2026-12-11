package dev.awkto.timeflash;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.os.SystemClock;
import android.view.View;

import java.util.Locale;

/**
 * The menus' pixel art kit: everything is drawn from the art CdArt cut out of the player's Data.rsdk, at a whole number of screen
 * pixels per art pixel (U), with no filtering, so it looks like the game's own menus. The 2011 menu colours are taken from the
 * game's sheets (MenuGfx2: the slate buttons, the purple frames, the orange selection) and its BGAnimation script.
 */
final class Px {
    static final int SKY = Color.rgb(0, 0, 96);        // the title's sky (Title/Background.txt)
    static final int ORANGE = Color.rgb(224, 96, 0);    // menu selection (MenuGfx2 "orange alpha")
    static final int FRAME = Color.rgb(80, 64, 112);    // menu selection border
    static final int YELLOW = Color.rgb(224, 224, 0);
    static final int WHITE = Color.rgb(224, 224, 224);
    static final int DIM = Color.rgb(184, 176, 224);
    static final int CARD = Color.argb(210, 8, 0, 40);
    static final int[] PANELS = { Color.rgb(128, 224, 64), Color.rgb(224, 160, 96), Color.rgb(128, 128, 224) }; // BGAnimation.txt

    private Px() {}

    /** screen pixels per art pixel at "1x" (an art pixel is about one dp, rounded to a whole number) */
    static int U(Context c) { return Math.max(1, Math.round(c.getResources().getDisplayMetrics().density)); }

    static Paint pixelPaint() {
        Paint p = new Paint();
        p.setFilterBitmap(false);
        p.setAntiAlias(false);
        p.setDither(false);
        return p;
    }

    static GradientDrawable box(Context c, int fill, int stroke) {
        int u = U(c);
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(2 * u);
        if (stroke != 0) g.setStroke(2 * u, stroke);
        return g;
    }

    /** a card: dark, a 2 px purple frame; selected: the orange frame of the 2011 save select */
    static Drawable card(Context c, boolean sel) { return box(c, CARD, sel ? ORANGE : FRAME); }

    // ---------------------------------------------------------------- a sprite (one bitmap, flip frames, or an .ani strip)
    static class Spr extends View {
        private final Paint paint = pixelPaint();
        private Bitmap[] frames;
        private int frameMs = 200, stripW, stripN, stripMs;
        private Bitmap strip;
        private float scale;
        private final Rect src = new Rect(), dst = new Rect();
        private int fw, fh;

        Spr(Context c, String name, float scale) {
            super(c);
            this.scale = scale;
            Bitmap b = CdArt.get(c, name);
            frames = b == null ? new Bitmap[0] : new Bitmap[] { b };
            measureArt();
        }

        /** frames shown in turn, ms each */
        Spr(Context c, String[] names, float scale, int ms) {
            super(c);
            this.scale = scale;
            frameMs = ms;
            java.util.List<Bitmap> l = new java.util.ArrayList<>();
            for (String n : names) {
                Bitmap b = n.isEmpty() ? null : CdArt.get(c, n); // "" = a blank frame (blinking)
                if (b != null || n.isEmpty()) l.add(b);
            }
            frames = l.toArray(new Bitmap[0]);
            measureArt();
        }

        /** an animation strip (CdArt.strip), the whole cycle in ms */
        static Spr anim(Context c, String name, float scale, int cycleMs) {
            Spr s = new Spr(c, new String[0], scale, 0);
            int[] st = CdArt.strip(c, name);
            Bitmap b = CdArt.get(c, "a-" + name);
            if (st != null && b != null) {
                s.strip = b;
                s.stripW = st[0];
                s.stripN = st[2];
                s.stripMs = Math.max(16, cycleMs / st[2]);
                s.fw = st[0];
                s.fh = st[1];
            }
            return s;
        }

        void set(String name) {
            Bitmap b = CdArt.get(getContext(), name);
            frames = b == null ? new Bitmap[0] : new Bitmap[] { b };
            measureArt();
            requestLayout();
            invalidate();
        }

        private void measureArt() {
            fw = 0;
            fh = 0;
            for (Bitmap b : frames) {
                if (b == null) continue;
                fw = Math.max(fw, b.getWidth());
                fh = Math.max(fh, b.getHeight());
            }
        }

        int artW() { return fw; }

        @Override
        protected void onMeasure(int ws, int hs) {
            int u = U(getContext());
            setMeasuredDimension(resolveSize(Math.round(fw * scale * u), ws), resolveSize(Math.round(fh * scale * u), hs));
        }

        @Override
        protected void onDraw(Canvas cv) {
            long now = SystemClock.uptimeMillis();
            if (strip != null) {
                int f = (int) ((now / stripMs) % stripN);
                src.set(f * stripW, 0, f * stripW + stripW, strip.getHeight());
                int sw = Math.round(stripW * scale * U(getContext())), sh = Math.round(strip.getHeight() * scale * U(getContext()));
                int sx = (getWidth() - sw) / 2, sy = (getHeight() - sh) / 2;
                dst.set(sx, sy, sx + sw, sy + sh);
                cv.drawBitmap(strip, src, dst, paint);
                postInvalidateDelayed(stripMs);
                return;
            }
            if (frames.length == 0) return;
            Bitmap b = frames.length == 1 ? frames[0] : frames[(int) ((now / frameMs) % frames.length)];
            if (b == null) {
                postInvalidateDelayed(frameMs);
                return;
            }
            src.set(0, 0, b.getWidth(), b.getHeight());
            int u = U(getContext());
            int w = Math.round(b.getWidth() * scale * u), h = Math.round(b.getHeight() * scale * u);
            int x = (getWidth() - w) / 2, y = (getHeight() - h) / 2;
            dst.set(x, y, x + w, y + h);
            cv.drawBitmap(b, src, dst, paint);
            if (frames.length > 1) postInvalidateDelayed(frameMs);
        }
    }

    // ---------------------------------------------------------------- text in one of the game's bitmap fonts
    static class Txt extends View {
        private final Paint paint = pixelPaint();
        private CdArt.Font font;
        private String text;
        private final float scale;
        private final Rect src = new Rect(), dst = new Rect();

        Txt(Context c, String text, String font, float scale) {
            super(c);
            this.font = CdArt.font(c, font);
            this.text = text.toUpperCase(Locale.ROOT);
            this.scale = scale;
            setContentDescription(text);
        }

        void set(String text, String font) {
            this.text = text.toUpperCase(Locale.ROOT);
            this.font = CdArt.font(getContext(), font);
            setContentDescription(text);
            requestLayout();
            invalidate();
        }

        @Override
        protected void onMeasure(int ws, int hs) {
            int u = U(getContext());
            if (font == null) {
                setMeasuredDimension(0, 0);
                return;
            }
            setMeasuredDimension(Math.round(font.width(text) * scale * u), Math.round(font.h * scale * u));
        }

        @Override
        protected void onDraw(Canvas cv) {
            if (font == null) return;
            float k = scale * U(getContext());
            float x = 0;
            for (char ch : text.toCharArray()) {
                if (ch == ' ') {
                    x += font.space * k;
                    continue;
                }
                if (!font.has(ch)) continue;
                src.set(font.x[ch], 0, font.x[ch] + font.w[ch], font.h);
                dst.set(Math.round(x), 0, Math.round(x + font.w[ch] * k), Math.round(font.h * k));
                cv.drawBitmap(font.atlas, src, dst, paint);
                x += (font.w[ch] + font.adv) * k;
            }
        }
    }

    // ---------------------------------------------------------------- a picture window: the art at 1:1 (U), framed on a point
    static class Pic extends View {
        private final Paint paint = pixelPaint();
        private Bitmap bmp;
        private float fx, fy;
        private final Rect src = new Rect(), dst = new Rect();

        /** fx, fy: the art point (0..1 of the picture) that lands on the same place of the window */
        Pic(Context c, Bitmap b, float fx, float fy) {
            super(c);
            bmp = b;
            this.fx = fx;
            this.fy = fy;
        }

        void set(Bitmap b, float fx, float fy) {
            bmp = b;
            this.fx = fx;
            this.fy = fy;
            invalidate();
        }

        @Override
        protected void onDraw(Canvas cv) {
            cv.drawColor(Color.BLACK);
            if (bmp == null) return;
            int u = U(getContext());
            int bw = bmp.getWidth() * u, bh = bmp.getHeight() * u, W = getWidth(), H = getHeight();
            int x = Math.round((W - bw) * fx), y = Math.round((H - bh) * fy);
            src.set(0, 0, bmp.getWidth(), bmp.getHeight());
            dst.set(x, y, x + bw, y + bh);
            cv.drawBitmap(bmp, src, dst, paint);
        }
    }

    // ---------------------------------------------------------------- the 2011 menu backdrop (Menu/BGAnimation.txt)
    /** three half transparent panels (green, orange, blue) turning in 3D, the Sonic picture drawn twice at 50 %, 4 px apart */
    static class Backdrop extends View {
        private final Paint fill = new Paint(), pic = pixelPaint();
        private final Bitmap face;
        private final long t0 = SystemClock.uptimeMillis();
        private final RectF r = new RectF();
        private final Rect src = new Rect(), dst = new Rect();

        Backdrop(Context c) {
            super(c);
            face = CdArt.get(c, "m-bg");
            pic.setAlpha(128);
        }

        @Override
        protected void onDraw(Canvas cv) {
            cv.drawColor(Color.BLACK);
            float t = (SystemClock.uptimeMillis() - t0) / 1000f;
            float ang = (t / 34f) * 360f, z = 1f + 0.25f * (float) Math.sin(Math.toRadians(ang));
            int W = getWidth(), H = getHeight();
            float S = Math.max(W, H) * 1.8f;
            cv.save();
            cv.translate(W / 2f, H / 2f);
            cv.rotate(ang);
            cv.scale(z, z);
            // the panels' corners (BGAnimation.txt vertices, -0xC800..0xC800): green top left, orange below it, blue on the right
            float h = S / 2, xs = 0.06f * h, ys = -0.24f * h;
            fill.setColor(PANELS[0]);
            fill.setAlpha(128);
            r.set(-h, -h, xs, ys);
            cv.drawRect(r, fill);
            fill.setColor(PANELS[1]);
            fill.setAlpha(128);
            r.set(-h, ys, xs, h);
            cv.drawRect(r, fill);
            fill.setColor(PANELS[2]);
            fill.setAlpha(128);
            r.set(xs - 0.005f * h, -h, h, h);
            cv.drawRect(r, fill);
            cv.restore();
            if (face != null) {
                int u = U(getContext()) * 2, fw = face.getWidth() * u, fh = face.getHeight() * u;
                src.set(0, 0, face.getWidth(), face.getHeight());
                for (int k = -1; k <= 1; k += 2) {
                    int x = (W - fw) / 2 + k * 4 * u, y = (H - fh) / 2;
                    dst.set(x, y, x + fw, y + fh);
                    cv.drawBitmap(face, src, dst, pic);
                }
            }
            postInvalidateDelayed(33);
        }
    }
}
