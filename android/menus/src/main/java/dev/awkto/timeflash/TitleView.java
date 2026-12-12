package dev.awkto.timeflash;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Rect;
import android.os.SystemClock;
import android.view.View;

/**
 * The 2011 title screen, from the game's own title art (Title/Background.txt, Clouds.txt, Logo.txt, Start.txt), drawn at the game's
 * resolution and scaled up without filtering: the sky (0, 0, 96), the Little Planet bobbing, the cloud plane (Clouds.txt puts it at
 * world y +720, above the camera: a ceiling of clouds closing in on the horizon and coming towards you), the mountains from the
 * horizon (y 100 in the game) down to the sea, the sea in 4 px strips that scroll faster further down, then the wings, Sonic
 * wagging his finger, the logo and "TOUCH TO START!". A portrait screen is 320 wide and as tall as it needs; the horizon sits half
 * way down and the sky and the sea grow.
 */
final class TitleView extends View {
    private final Paint px = Px.pixelPaint();
    private final Bitmap planet, clouds, mtnL, mtnR, water, wing, sonic, logo, touch;
    private final Bitmap[] arm = new Bitmap[4];
    private final int[] cloudPx;
    private Bitmap frame, skyBmp;
    private int[] skyBuf;
    private int lw, lh;
    private final long t0 = SystemClock.uptimeMillis();
    private final Rect src = new Rect(), dst = new Rect();
    private final Matrix flip = new Matrix();

    TitleView(Context c) {
        super(c);
        planet = CdArt.get(c, "t-planet");
        clouds = CdArt.get(c, "t-clouds");
        mtnL = CdArt.get(c, "t-mtn-l");
        mtnR = CdArt.get(c, "t-mtn-r");
        water = CdArt.get(c, "t-water");
        wing = CdArt.get(c, "t-wing");
        sonic = CdArt.get(c, "t-sonic");
        logo = CdArt.get(c, "t-logo");
        touch = CdArt.get(c, "t-touch");
        for (int k = 0; k < 4; k++) arm[k] = CdArt.get(c, "t-arm" + k);
        if (clouds != null && clouds.getWidth() == 256 && clouds.getHeight() == 256) {
            cloudPx = new int[256 * 256];
            clouds.getPixels(cloudPx, 0, 256, 0, 0, 256, 256);
        } else cloudPx = null;
        setContentDescription("Sonic the Hedgehog CD. Touch to start");
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        boolean land = w > h;
        float s = land ? h / 240f : w / 320f;
        lw = Math.max(1, Math.round(w / s));
        lh = Math.max(1, Math.round(h / s));
        frame = Bitmap.createBitmap(lw, lh, Bitmap.Config.ARGB_8888);
    }

    @Override
    protected void onDraw(Canvas out) {
        if (frame == null) return;
        long ms = SystemClock.uptimeMillis() - t0;
        int f = (int) (ms * 60 / 1000); // game frames
        Canvas cv = new Canvas(frame);
        boolean land = getWidth() > getHeight();
        int w = lw, h = lh, cx = w / 2;
        int hz = land ? 100 : h / 2, sea = hz + 68, top = hz - 100;
        cv.drawColor(Px.SKY);
        // the Little Planet: Sin(LPlanetYOffset) >> 7, one step a frame (Background.txt)
        if (planet != null) {
            float bob = (float) Math.sin((f & 511) * Math.PI / 256) * 4 - 16;
            cv.drawBitmap(planet, w - 140, (land ? 0 : hz * 0.12f) + bob, px);
        }
        drawClouds(cv, w, hz, ms);
        if (mtnL != null) cv.drawBitmap(mtnL, 0, sea - mtnL.getHeight(), px);
        if (mtnR != null) cv.drawBitmap(mtnR, w - mtnR.getWidth(), sea - mtnR.getHeight(), px);
        drawSea(cv, w, h, sea, f);
        if (wing != null) {
            cv.drawBitmap(wing, cx - 130, top + 40, px);
            flip.setScale(-1, 1);
            flip.postTranslate(cx + 130, top + 40);
            cv.drawBitmap(wing, flip, px);
        }
        if (sonic != null) cv.drawBitmap(sonic, cx - 47, top + 24, px);
        Bitmap a = arm[new int[] { 0, 1, 2, 3, 2, 1 }[(int) ((ms / 110) % 6)]];
        if (a != null) cv.drawBitmap(a, cx + 24, top + 68, px);
        if (logo != null) cv.drawBitmap(logo, cx - 110, top + 135, px);
        if (touch != null && (ms / 550) % 2 == 0) cv.drawBitmap(touch, cx - touch.getWidth() / 2f, top + 222, px);
        src.set(0, 0, lw, lh);
        dst.set(0, 0, getWidth(), getHeight());
        out.drawBitmap(frame, src, dst, px);
        postInvalidateDelayed(33);
    }

    /** the cloud ceiling: a textured plane above the camera, rows closer to the horizon are further away (mode 7 style) */
    private void drawClouds(Canvas cv, int w, int hz, long ms) {
        if (cloudPx == null || hz <= 1) return;
        if (skyBuf == null || skyBuf.length != w * hz) skyBuf = new int[w * hz];
        float k = 0.42f * hz * hz; // texture pixels per screen pixel: 0.42 at the top row, 0 at the horizon
        float scroll = ms * 0.036f; // the plane comes towards you
        for (int y = 0; y < hz; y++) {
            int dy = hz - y;
            float z = k / dy;
            int v = ((int) (z + scroll)) & 255;
            float du = z / hz;
            float u = -w / 2f * du + 512;
            int row = y * w, tex = v * 256;
            for (int x = 0; x < w; x++, u += du) {
                int c = cloudPx[tex + (((int) u) & 255)];
                skyBuf[row + x] = (c >>> 24) != 0 ? c : 0;
            }
        }
        if (skyBmp == null || skyBmp.getWidth() != w || skyBmp.getHeight() != hz) skyBmp = Bitmap.createBitmap(w, hz, Bitmap.Config.ARGB_8888);
        skyBmp.setPixels(skyBuf, 0, w, 0, 0, w, hz);
        cv.drawBitmap(skyBmp, 0, 0, px);
    }

    /** the sea: 4 px strips of the water picture, each one faster than the one above (Background.txt) */
    private void drawSea(Canvas cv, int w, int h, int sea, int f) {
        if (water == null) return;
        int ww = water.getWidth(), wh = water.getHeight();
        for (int b = 0, y = sea; y < h; b++, y += 4) {
            int sy = (b * 4) % (wh - 4);
            float speed = 0.25f + 0.035f * b; // px per frame: 16, then + 0x2000 per strip (16.16) in the game, scaled to a taller sea
            int off = (int) (f * speed) % ww;
            for (int x = -off; x < w; x += ww) {
                src.set(0, sy, ww, sy + 4);
                dst.set(x, y, x + ww, y + 4);
                cv.drawBitmap(water, src, dst, px);
            }
        }
    }
}
