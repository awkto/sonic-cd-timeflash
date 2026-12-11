package dev.awkto.timeflash;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.util.Log;
import android.util.SparseArray;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;

import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

/**
 * On-screen gamepad: d-pad, A B X Y, Start, the settings gear, the map and the fast-forward (>>, held) buttons, multitouch, slide
 * between buttons, haptics.
 * Layout and the action of each face button come from assets/controls_layout.json. Held actions go to the engine as a
 * bitmask (GameActivity.nativeSetTouchPad -> TFAndroid.cpp, merged into ProcessInput).
 *
 * The engine side is the TimeFlash RSDKv3 bridge (engine/RSDKv3/TFAndroid.cpp).
 */
public class TouchControlsView extends View {
    // engine action bits, must match TF_TOUCH_* in engine/RSDKv3/TimeFlash.hpp
    static final int UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, JUMP = 16, START = 32, PAST = 64, FUTURE = 128, PRESENT = 256;
    /** #33 fast-forward while held (TF_TOUCH_FF): sent to the engine like a button, it runs FastForwardSpeed frames per shown frame */
    static final int FF = 512;
    private static final int GEAR = 1 << 30; // UI only, never sent to the engine
    private static final int MAPBTN = 1 << 29; // UI only: level map (#26)
    private static final int ZOOMBTN = 1 << 28; // UI only: zoom out (#52)

    private static final int CTRL_NONE = 0, CTRL_DPAD = 1, CTRL_BUTTONS = 2;
    private static final String[] FACE = { "A", "B", "X", "Y" };

    private final boolean overlay;
    private final Runnable openSettings;
    private JSONObject cfg = new JSONObject();
    private final int[] cfgAction = { JUMP, FUTURE, PAST, PRESENT }; // A B X Y, from "actions" (#27): the Free mode layout
    private final String[] cfgLabel = { "JUMP", "FUTURE", "PAST", "PRESENT" };
    private final int[] faceAction = cfgAction.clone(); // what each face button does now (#58: depends on the play mode)
    private final String[] faceLabel = cfgLabel.clone();
    private final boolean[] faceShown = { true, true, true, true };
    // the layout pass over the face buttons (layoutFaces): whatever is hidden, the ones left are re-centred on the diamond's middle;
    // a single one left (JUMP in Classic, Original and the one-period modes) sits right in the middle and is 1.3x as big
    private float faceDX, faceDY;
    private int faceCount = 4;
    private int controlMode = -2; // last nativeControlMode() value, -2 = not read yet
    private boolean haptics = true;
    private boolean gamepadMode = false; // only the gear (a gamepad is connected or the controls are off)
    private String hint = "";

    // geometry in px
    private float dpadX, dpadY, dpadR, dpadDead;
    private float abxyX, abxyY, abxySpread, btnR;
    private float gearX, gearY, gearR;
    private float mapX, mapY, mapR;
    private float zoomX, zoomY, zoomR;
    private int zoomLevel = 0;
    private Runnable cycleZoom;
    private float ffX, ffY, ffR;
    private int ffSpeed = 4;
    private Runnable openMap;
    private final RectF startRect = new RectF();
    private float opacity = 1f;

    private final SparseArray<int[]> pointers = new SparseArray<>(); // pointer id -> {control, mask}
    private int mask = 0;

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();

    public TouchControlsView(Context ctx, boolean overlay, Runnable openSettings) {
        super(ctx);
        this.overlay = overlay;
        this.openSettings = openSettings;
        try (InputStream in = ctx.getAssets().open("controls_layout.json")) {
            ByteArrayOutputStream bo = new ByteArrayOutputStream();
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) > 0) bo.write(buf, 0, n);
            JSONObject root = new JSONObject(new String(bo.toByteArray(), StandardCharsets.UTF_8));
            cfg = root.getJSONObject(overlay ? "landscape" : "portrait");
            JSONObject actions = root.optJSONObject("actions");
            JSONObject labels = root.optJSONObject("labels");
            for (int i = 0; i < 4 && actions != null; i++) {
                String a = actions.optString(FACE[i], "");
                if (a.isEmpty()) continue;
                cfgAction[i] = actionBit(a);
                cfgLabel[i] = labels != null ? labels.optString(a, a.toUpperCase()) : a.toUpperCase();
            }
        } catch (Exception e) {
            Log.e("TimeFlash", "controls layout load failed", e);
        }
        stroke.setStyle(Paint.Style.STROKE);
        text.setTextAlign(Paint.Align.CENTER);
        text.setTypeface(Typeface.DEFAULT_BOLD);
        setHapticFeedbackEnabled(true);
        reloadPrefs();
        if (!overlay)
            setBackgroundColor(Color.rgb(18, 19, 28));
    }

    /**
     * #58: the face buttons follow the play mode (engine TFGameMode: 0 original, 1 classic, 2 modern, 3 free, 4 rings; + 16 in the
     * menus). Free: the layout from controls_layout.json (Past / Present / Future). Rings and Modern travel one period at a
     * time, so X is BACK, B is AHEAD and Y (Present) is gone. Classic and Original use the time posts: only A (jump). The menus:
     * A and B (back).
     */
    private void applyControlMode(int m) {
        if (m == controlMode) return;
        controlMode = m;
        int mode = m & 15;
        boolean menus = (m & 16) != 0;
        for (int i = 0; i < 4; i++) {
            faceAction[i] = cfgAction[i];
            faceLabel[i] = cfgLabel[i];
            faceShown[i] = true;
        }
        if (m < 0 || (mode == 3 && !menus)) { layoutFaces(); invalidate(); return; } // unknown (no engine yet) or Free: as configured
        for (int i = 0; i < 4; i++) {
            int a = cfgAction[i];
            if (menus) {
                if (a == JUMP) faceLabel[i] = "OK";
                else if (a == FUTURE) faceLabel[i] = "BACK";
                else faceShown[i] = false;
            } else if (a == PAST && (mode == 2 || mode == 4)) faceLabel[i] = "BACK";
            else if (a == FUTURE && (mode == 2 || mode == 4)) faceLabel[i] = "AHEAD";
            else if (a != JUMP && a != START) faceShown[i] = false;
            if (!faceShown[i]) { faceAction[i] = 0; faceLabel[i] = ""; }
        }
        layoutFaces();
        // a finger on a face button that just went away lets go of it; the d-pad and the other buttons stay held
        boolean dropped = false;
        for (int k = pointers.size() - 1; k >= 0; k--) {
            int[] pc = pointers.valueAt(k);
            if (pc[0] != CTRL_BUTTONS) continue;
            boolean still = false;
            for (int i = 0; i < 4; i++) still |= faceAction[i] != 0 && faceAction[i] == pc[1];
            if (!still) { pointers.removeAt(k); dropped = true; }
        }
        if (dropped) {
            mask = 0;
            for (int k = 0; k < pointers.size(); k++) mask |= pointers.valueAt(k)[1];
            send();
        }
        invalidate();
    }

    private final Runnable pollMode = new Runnable() {
        @Override
        public void run() {
            try {
                applyControlMode(GameActivity.nativeControlMode());
            } catch (UnsatisfiedLinkError e) {
                return; // no engine (layout preview): keep the configured buttons
            }
            postDelayed(this, 250);
        }
    };

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        removeCallbacks(pollMode);
        post(pollMode);
    }

    @Override
    protected void onDetachedFromWindow() {
        removeCallbacks(pollMode);
        super.onDetachedFromWindow();
    }

    static int actionBit(String a) {
        switch (a) {
            case "jump": return JUMP;
            case "past": return PAST;
            case "present": return PRESENT;
            case "future": return FUTURE;
            case "start": return START;
            default: return 0;
        }
    }

    private float f(String obj, String key, float def) {
        JSONObject o = cfg.optJSONObject(obj);
        return o == null ? def : (float) o.optDouble(key, def);
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        float u = Math.min(w, h);
        dpadX = f("dpad", "x", 0.25f) * w;
        dpadY = f("dpad", "y", 0.6f) * h;
        dpadR = f("dpad", "r", 0.2f) * u;
        dpadDead = f("dpad", "deadzone", 0.22f) * dpadR;
        abxyX = f("abxy", "x", 0.75f) * w;
        abxyY = f("abxy", "y", 0.6f) * h;
        abxySpread = f("abxy", "spread", 0.12f) * u;
        btnR = f("abxy", "r", 0.075f) * u;
        float cx = f("start", "x", 0.5f) * w, cy = f("start", "y", 0.1f) * h;
        float hw = f("start", "w", 0.18f) * u / 2, hh = f("start", "h", 0.06f) * u / 2;
        startRect.set(cx - hw, cy - hh, cx + hw, cy + hh);
        gearX = f("settings", "x", 0.08f) * w;
        gearY = f("settings", "y", 0.1f) * h;
        gearR = f("settings", "r", 0.05f) * u;
        mapX = f("map", "x", 0.2f) * w;
        mapY = f("map", "y", 0.1f) * h;
        mapR = f("map", "r", 0.05f) * u;
        zoomX = f("zoom", "x", overlay ? 0.18f : 0.32f) * w;
        zoomY = f("zoom", "y", overlay ? 0.09f : 0.1f) * h;
        zoomR = f("zoom", "r", 0.05f) * u;
        ffX = f("ff", "x", overlay ? 0.96f : 0.92f) * w;
        ffY = f("ff", "y", 0.1f) * h;
        ffR = f("ff", "r", 0.05f) * u;
        opacity = overlay ? Prefs.opacity(getContext()) / 100f : (float) cfg.optDouble("opacity", 1.0);
        stroke.setStrokeWidth(Math.max(2f, u * 0.006f));
    }

    public void reloadPrefs() {
        haptics = Prefs.haptics(getContext());
        ffSpeed = Prefs.ffSpeed(getContext());
        if (getWidth() > 0) onSizeChanged(getWidth(), getHeight(), 0, 0);
        invalidate();
    }

    /** level map button next to the gear (#26) */
    public void setOpenMap(Runnable r) {
        openMap = r;
        invalidate();
    }

    /** zoom button next to the map button (#52): shows the level, a tap cycles it */
    public void setZoom(int level, Runnable cycle) {
        zoomLevel = level;
        cycleZoom = cycle;
        invalidate();
    }

    /** true: draw and handle only the gear (gamepad connected / controls switched off) */
    public void setGamepadMode(boolean on, String hintText) {
        if (on == gamepadMode && hintText.equals(hint)) return;
        gamepadMode = on;
        hint = hintText;
        release();
    }

    // ---- hit testing
    private int dpadMask(float x, float y) {
        float dx = x - dpadX, dy = y - dpadY;
        if (dx * dx + dy * dy < dpadDead * dpadDead) return 0;
        double ang = Math.toDegrees(Math.atan2(-dy, dx)); // 0 = right, 90 = up
        if (ang < 0) ang += 360;
        int sector = (int) Math.floor(((ang + 22.5) % 360) / 45); // 8-way
        switch (sector) {
            case 0: return RIGHT;
            case 1: return RIGHT | UP;
            case 2: return UP;
            case 3: return UP | LEFT;
            case 4: return LEFT;
            case 5: return LEFT | DOWN;
            case 6: return DOWN;
            default: return DOWN | RIGHT;
        }
    }

    /** Xbox layout: A bottom, B right, X left, Y top */
    /** the diamond place of a face button, before re-centring (Xbox layout: A bottom, B right, X left, Y top), as -1..1 */
    private static final float[][] DIAMOND = { { 0, 1 }, { 1, 0 }, { -1, 0 }, { 0, -1 } };

    /**
     * The layout pass: the shown face buttons keep their diamond places relative to each other, and the group is moved so the
     * middle of its bounding box is the middle of the diamond (abxy). Runs when the mode changes the buttons and on a resize.
     */
    private void layoutFaces() {
        float x0 = 9, x1 = -9, y0 = 9, y1 = -9;
        faceCount = 0;
        for (int i = 0; i < 4; i++) {
            if (!faceShown[i]) continue;
            faceCount++;
            x0 = Math.min(x0, DIAMOND[i][0]);
            x1 = Math.max(x1, DIAMOND[i][0]);
            y0 = Math.min(y0, DIAMOND[i][1]);
            y1 = Math.max(y1, DIAMOND[i][1]);
        }
        faceDX = faceCount == 0 ? 0 : -(x0 + x1) / 2;
        faceDY = faceCount == 0 ? 0 : -(y0 + y1) / 2;
    }

    private float[] facePos(int i) {
        return new float[] { abxyX + (DIAMOND[i][0] + faceDX) * abxySpread, abxyY + (DIAMOND[i][1] + faceDY) * abxySpread };
    }

    private float faceR(int i) { return faceCount == 1 ? btnR * 1.3f : btnR; }

    private int faceMask(float x, float y) {
        int best = -1;
        float bestD = btnR * 1.45f; // generous, a thumb between two buttons still hits one
        for (int i = 0; i < 4; i++) {
            if (!faceShown[i]) continue;
            float[] p = facePos(i);
            float d = (float) Math.hypot(x - p[0], y - p[1]) * btnR / faceR(i);
            if (d < bestD) { bestD = d; best = i; }
        }
        return best < 0 ? 0 : faceAction[best];
    }

    private boolean inStart(float x, float y) {
        float pad = startRect.height() * 0.6f;
        return x >= startRect.left - pad && x <= startRect.right + pad && y >= startRect.top - pad && y <= startRect.bottom + pad;
    }

    private int[] capture(float x, float y) {
        if (Math.hypot(x - gearX, y - gearY) < gearR * 1.7f) return new int[] { CTRL_NONE, GEAR };
        if (openMap != null && Math.hypot(x - mapX, y - mapY) < mapR * 1.7f) return new int[] { CTRL_NONE, MAPBTN };
        if (cycleZoom != null && Math.hypot(x - zoomX, y - zoomY) < zoomR * 1.7f) return new int[] { CTRL_NONE, ZOOMBTN };
        if (Math.hypot(x - ffX, y - ffY) < ffR * 1.7f) return new int[] { CTRL_NONE, FF }; // held = fast-forward, also with a gamepad
        if (gamepadMode) return new int[] { CTRL_NONE, 0 };
        if (Math.hypot(x - dpadX, y - dpadY) < dpadR * 1.35f) return new int[] { CTRL_DPAD, dpadMask(x, y) };
        if (inStart(x, y)) return new int[] { CTRL_NONE, START };
        if (Math.hypot(x - abxyX, y - abxyY) < abxySpread + btnR * 1.6f) return new int[] { CTRL_BUTTONS, faceMask(x, y) };
        // loose fallback in the portrait panel: left half steers, right half jumps
        if (!overlay && x < getWidth() / 2f) return new int[] { CTRL_DPAD, dpadMask(x, y) };
        if (!overlay) return new int[] { CTRL_BUTTONS, JUMP };
        return new int[] { CTRL_NONE, 0 };
    }

    private void update(int[] p, float x, float y) {
        if (p[0] == CTRL_DPAD) p[1] = dpadMask(x, y);
        else if (p[0] == CTRL_BUTTONS) {
            int m = faceMask(x, y);
            if (m != 0) p[1] = m; // slide between face buttons, keep the last one when drifting off
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked();
        int idx = e.getActionIndex();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int[] p = capture(e.getX(idx), e.getY(idx));
                if (overlay && p[1] == 0 && p[0] == CTRL_NONE && pointers.size() == 0 && action == MotionEvent.ACTION_DOWN)
                    return false; // landscape: touches that hit nothing are not ours
                pointers.put(e.getPointerId(idx), p);
                break;
            }
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) {
                    int[] p = pointers.get(e.getPointerId(i));
                    if (p != null) update(p, e.getX(i), e.getY(i));
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                int[] p = pointers.get(e.getPointerId(idx));
                pointers.remove(e.getPointerId(idx));
                if (p != null && p[1] == GEAR && openSettings != null) openSettings.run();
                if (p != null && p[1] == MAPBTN && openMap != null) openMap.run();
                if (p != null && p[1] == ZOOMBTN && cycleZoom != null) cycleZoom.run();
                break;
            }
            case MotionEvent.ACTION_CANCEL:
                pointers.clear();
                break;
        }
        int newMask = 0;
        for (int i = 0; i < pointers.size(); i++) newMask |= pointers.valueAt(i)[1];
        if (newMask != mask) {
            if (haptics && (newMask & ~mask) != 0)
                performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP, HapticFeedbackConstants.FLAG_IGNORE_GLOBAL_SETTING);
            mask = newMask;
            send();
            invalidate();
        }
        return true;
    }

    private void send() {
        try {
            GameActivity.nativeSetTouchPad(mask & ~(GEAR | MAPBTN | ZOOMBTN));
        } catch (UnsatisfiedLinkError ignored) {
            // layout preview without the engine
        }
    }

    public void release() {
        pointers.clear();
        mask = 0;
        send();
        invalidate();
    }

    // ---- drawing
    private int col(int rgb, float a) {
        return Color.argb((int) (255 * a * opacity), Color.red(rgb), Color.green(rgb), Color.blue(rgb));
    }

    @Override
    protected void onDraw(Canvas c) {
        int base = Color.rgb(62, 64, 84), lit = Color.rgb(140, 150, 230), edge = Color.rgb(205, 205, 225);
        drawGear(c, (mask & GEAR) != 0, base, lit, edge);
        if (openMap != null) MapButton.draw(c, mapX, mapY, mapR, (mask & MAPBTN) != 0, fill, stroke, Math.max(opacity, 0.6f));
        if (cycleZoom != null) drawZoom(c, (mask & ZOOMBTN) != 0, base, lit, edge);
        drawFF(c, (mask & FF) != 0, base, lit, edge);
        if (gamepadMode) {
            if (!overlay && !hint.isEmpty()) {
                text.setTextSize(Math.min(getWidth(), getHeight()) * 0.042f);
                text.setColor(Color.rgb(150, 150, 175));
                c.drawText(hint, getWidth() / 2f, getHeight() * 0.5f, text);
            }
            return;
        }

        // d-pad: rounded cross, each arm lit separately
        float arm = dpadR * 0.36f;
        fill.setColor(col(Color.rgb(36, 38, 52), 0.9f));
        c.drawCircle(dpadX, dpadY, dpadR * 1.08f, fill);
        int[][] arms = { { UP, 0, -1 }, { DOWN, 0, 1 }, { LEFT, -1, 0 }, { RIGHT, 1, 0 } };
        for (int[] a : arms) {
            boolean on = (mask & a[0]) != 0;
            fill.setColor(col(on ? lit : base, 1f));
            float cx = dpadX + a[1] * dpadR * 0.55f, cy = dpadY + a[2] * dpadR * 0.55f;
            float hw = a[1] != 0 ? dpadR * 0.47f : arm, hh = a[2] != 0 ? dpadR * 0.47f : arm;
            c.drawRoundRect(cx - hw, cy - hh, cx + hw, cy + hh, arm * 0.35f, arm * 0.35f, fill);
            fill.setColor(col(edge, 0.8f));
            float tx = dpadX + a[1] * dpadR * 0.72f, ty = dpadY + a[2] * dpadR * 0.72f, s = arm * 0.45f;
            path.reset();
            path.moveTo(tx + a[1] * s, ty + a[2] * s);
            path.lineTo(tx - a[1] * s * 0.6f + a[2] * s, ty - a[2] * s * 0.6f + a[1] * s);
            path.lineTo(tx - a[1] * s * 0.6f - a[2] * s, ty - a[2] * s * 0.6f - a[1] * s);
            path.close();
            c.drawPath(path, fill);
        }
        fill.setColor(col(base, 1f));
        c.drawRect(dpadX - arm, dpadY - arm, dpadX + arm, dpadY + arm, fill);

        // face buttons with the action under the letter
        int[] tints = { Color.rgb(90, 190, 110), Color.rgb(225, 95, 95), Color.rgb(95, 145, 235), Color.rgb(232, 200, 80) };
        for (int i = 0; i < 4; i++) {
            if (!faceShown[i]) continue;
            float[] p = facePos(i);
            boolean on = faceAction[i] != 0 && (mask & faceAction[i]) != 0 && pressedFace(i);
            float r = faceR(i);
            fill.setColor(col(on ? tints[i] : base, 1f));
            c.drawCircle(p[0], p[1], r, fill);
            stroke.setColor(col(tints[i], 0.95f));
            c.drawCircle(p[0], p[1], r, stroke);
            text.setColor(col(on ? Color.WHITE : tints[i], 1f));
            text.setTextSize(r * 0.78f);
            c.drawText(FACE[i], p[0], p[1] - r * 0.05f, text);
            text.setTextSize(r * 0.3f);
            text.setColor(col(on ? Color.WHITE : edge, 0.9f));
            c.drawText(faceLabel[i], p[0], p[1] + r * 0.55f, text);
        }

        // start pill
        boolean on = (mask & START) != 0;
        fill.setColor(col(on ? lit : base, 1f));
        float rad = startRect.height() / 2;
        c.drawRoundRect(startRect, rad, rad, fill);
        text.setTextSize(startRect.height() * 0.5f);
        text.setColor(col(edge, 1f));
        c.drawText("START", startRect.centerX(), startRect.centerY() - (text.descent() + text.ascent()) / 2, text);
    }

    /** a face button is drawn lit when one of the pointers holds exactly its action */
    private boolean pressedFace(int i) {
        for (int k = 0; k < pointers.size(); k++)
            if (pointers.valueAt(k)[1] == faceAction[i]) return true;
        return false;
    }

    /** #33: round button with two triangles, lit with the speed under it while held */
    private void drawFF(Canvas c, boolean on, int base, int lit, int edge) {
        float op = opacity;
        opacity = Math.max(opacity, 0.6f); // findable at low overlay opacity, like the gear
        fill.setColor(col(on ? lit : base, 1f));
        c.drawCircle(ffX, ffY, ffR, fill);
        fill.setColor(col(on ? Color.WHITE : edge, 0.95f));
        float s = ffR * 0.42f;
        for (int i = 0; i < 2; i++) {
            float ox = ffX - s * 0.95f + i * s * 0.95f;
            path.reset();
            path.moveTo(ox, ffY - s);
            path.lineTo(ox + s, ffY);
            path.lineTo(ox, ffY + s);
            path.close();
            c.drawPath(path, fill);
        }
        if (on) {
            text.setTextSize(ffR * 0.62f);
            text.setColor(col(lit, 1f));
            c.drawText(ffSpeed + "x", ffX, ffY + ffR + text.getTextSize() * 1.05f, text);
        }
        opacity = op;
    }

    /** #52: round button with a magnifier and a minus (zoom out); the level is shown as 0-2 dots under it */
    private void drawZoom(Canvas c, boolean on, int base, int lit, int edge) {
        float op = opacity;
        opacity = Math.max(opacity, 0.6f); // findable at low overlay opacity, like the gear
        fill.setColor(col(on || zoomLevel > 0 ? lit : base, 1f));
        c.drawCircle(zoomX, zoomY, zoomR, fill);
        float lr = zoomR * 0.34f, lx = zoomX - zoomR * 0.1f, ly = zoomY - zoomR * 0.1f;
        float sw = stroke.getStrokeWidth();
        stroke.setStrokeWidth(Math.max(2f, zoomR * 0.13f));
        stroke.setStrokeCap(Paint.Cap.ROUND);
        stroke.setColor(col(on ? Color.WHITE : edge, 0.95f));
        c.drawCircle(lx, ly, lr, stroke);
        float d = lr * 0.7071f;
        c.drawLine(lx + d, ly + d, lx + d + zoomR * 0.3f, ly + d + zoomR * 0.3f, stroke);
        c.drawLine(lx - lr * 0.5f, ly, lx + lr * 0.5f, ly, stroke);
        stroke.setStrokeCap(Paint.Cap.BUTT);
        stroke.setStrokeWidth(sw);
        fill.setColor(col(zoomLevel > 0 ? lit : edge, zoomLevel > 0 ? 1f : 0.5f));
        float dr = zoomR * 0.11f, dy = zoomY + zoomR + dr * 2.2f;
        for (int i = 0; i < 2; i++) {
            float dx = zoomX + (i - 0.5f) * dr * 3f;
            if (i < zoomLevel) c.drawCircle(dx, dy, dr, fill);
            else {
                stroke.setColor(col(edge, 0.6f));
                c.drawCircle(dx, dy, dr, stroke);
            }
        }
        opacity = op;
    }

    private void drawGear(Canvas c, boolean on, int base, int lit, int edge) {
        float op = opacity;
        opacity = Math.max(opacity, 0.6f); // the gear stays findable at low overlay opacity
        fill.setColor(col(on ? lit : base, 1f));
        c.drawCircle(gearX, gearY, gearR, fill);
        fill.setColor(col(edge, 0.9f));
        float rIn = gearR * 0.42f, rOut = gearR * 0.68f, tooth = gearR * 0.16f;
        for (int i = 0; i < 8; i++) {
            double a = Math.PI * 2 * i / 8;
            c.drawCircle(gearX + (float) Math.cos(a) * rOut, gearY + (float) Math.sin(a) * rOut, tooth, fill);
        }
        c.drawCircle(gearX, gearY, rOut * 0.95f, fill);
        fill.setColor(col(on ? lit : base, 1f));
        c.drawCircle(gearX, gearY, rIn * 0.7f, fill);
        opacity = op;
    }
}
