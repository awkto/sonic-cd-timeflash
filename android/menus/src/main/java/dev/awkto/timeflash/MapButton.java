package dev.awkto.timeflash;

import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;

/** The level map button (#26) in the touch panel, next to the gear: a round button with a folded map. */
final class MapButton {
    private MapButton() {}

    static void draw(Canvas c, float x, float y, float r, boolean on, Paint fill, Paint stroke, float opacity) {
        int base = on ? Color.rgb(140, 150, 230) : Color.rgb(62, 64, 84), edge = Color.rgb(205, 205, 225);
        fill.setColor(Color.argb((int) (255 * opacity), Color.red(base), Color.green(base), Color.blue(base)));
        c.drawCircle(x, y, r, fill);
        // three panels of a folded map
        float w = r * 1.15f, h = r * 0.9f, l = x - w / 2, t = y - h / 2;
        Path p = new Path();
        float[] xs = { l, l + w / 3, l + 2 * w / 3, l + w };
        float dy = h * 0.12f;
        p.moveTo(xs[0], t + dy);
        p.lineTo(xs[1], t);
        p.lineTo(xs[2], t + dy);
        p.lineTo(xs[3], t);
        p.lineTo(xs[3], t + h - dy);
        p.lineTo(xs[2], t + h);
        p.lineTo(xs[1], t + h - dy);
        p.lineTo(xs[0], t + h);
        p.close();
        fill.setColor(Color.argb((int) (235 * opacity), Color.red(edge), Color.green(edge), Color.blue(edge)));
        c.drawPath(p, fill);
        float sw = stroke.getStrokeWidth();
        stroke.setStrokeWidth(Math.max(1.5f, r * 0.06f));
        stroke.setColor(Color.argb((int) (255 * opacity), Color.red(base), Color.green(base), Color.blue(base)));
        c.drawLine(xs[1], t, xs[1], t + h - dy, stroke);
        c.drawLine(xs[2], t + dy, xs[2], t + h, stroke);
        stroke.setStrokeWidth(sw);
    }
}
