package dev.awkto.timeflash;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.DashPathEffect;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.SystemClock;
import android.util.TypedValue;
import android.view.GestureDetector;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * Level map overlay (#26), opened by the map button next to the gear. The game is paused (the engine loop parks) and the act
 * being played is drawn from the game's own data by the engine (engine/RSDKv3/TFMap.cpp via MapNative): the foreground in
 * 256 px chunks with mip levels, objects drawn by their own scripts, a still backdrop and the player as the game draws him.
 * Sonic CD: Present / Past / Good Future / Bad Future of the same act at the top (from the per-period snapshots, no load), time
 * posts, the Past machine and the Metal Sonic projector highlighted. Pan, pinch, fling, double tap; burger menu for the object
 * groups; X or Back returns to the game exactly where it was.
 * Modelled on the sister app sonicmania-mobile's MapOverlayView; all native calls run on one worker thread.
 */
public class MapOverlayView extends FrameLayout {
    private static final int CHUNK = 256, MAX_BITMAPS = 120, BACK_W = 424, BACK_H = 240, BATCH = 48;
    private static final String[][] GROUPS = {
        { "rings", "Rings" }, { "monitors", "Item boxes" }, { "enemies", "Enemies" }, { "springs", "Springs" },
        { "timeposts", "Time posts" }, { "machines", "Machine / projector" }, { "breakable", "Breakables" }, { "gimmicks", "Gimmicks" },
    };
    private static final String PERIOD_LETTERS = "ABCD";
    private static final String[] PERIOD_NAMES = { "Present", "Past", "Good Future", "Bad Future" };
    private static final int[] PERIOD_COLORS = { Color.rgb(124, 196, 255), Color.rgb(215, 180, 106), Color.rgb(124, 224, 138), Color.rgb(224, 122, 122) };

    public interface Listener { void onClosed(); }

    static class Obj { String name, group; int x, y; int stamp = -2; }
    static class Stamp { int ox, oy, w, h; Bitmap bmp; }
    static class Period { int pos; String folder; boolean current, available; }

    // ---- scene (UI thread)
    private final List<Obj> objects = new ArrayList<>();
    private final Map<Integer, Stamp> stamps = new HashMap<>();
    private final Map<String, Set<String>> groups = new HashMap<>();
    private final Map<String, Boolean> show = new LinkedHashMap<>();
    private final List<Period> periods = new ArrayList<>();
    private int fgW = 1, fgH = 1, selPos = -1, generation = 0;
    private String selFolder = "";
    private boolean selCurrent = false;
    private Bitmap backdrop;
    private int playerX, playerY, playerDir;
    private boolean playerOk;
    private Stamp playerStamp;
    private int flagMachine, flagProjector;
    private String stageFolder = "";

    // ---- view (world px at the viewport top-left, zoom = screen px per world px)
    private float camX, camY, zoom = 1.5f;
    private float flingVX, flingVY;
    private long flingLast;
    private boolean ready = false, closed = false;

    // ---- chunk cache (LRU by access order); rendering happens on the worker thread
    private final LinkedHashMap<String, Bitmap> cache = new LinkedHashMap<>(64, 0.75f, true);
    private final Set<String> emptyChunks = new HashSet<>();
    private final Set<String> pending = new HashSet<>();
    private final HandlerThread worker = new HandlerThread("tfmap");
    private final Handler bg, ui = new Handler(Looper.getMainLooper());
    private final int[] chunkBuf = new int[CHUNK * CHUNK];

    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG), bmpPaint = new Paint(), sprPaint = new Paint();
    private final MapCanvas canvasView;
    private final TextView status, title;
    private final LinearLayout topBar, periodRow;
    private ScrollView menu;
    private final Listener listener;
    private final ScaleGestureDetector scaler;
    private final GestureDetector gestures;

    private int dp(float v) { return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()); }

    public MapOverlayView(Context ctx, Listener listener) {
        super(ctx);
        this.listener = listener;
        setBackgroundColor(Color.rgb(11, 11, 16));
        setClickable(true); // touches never reach the game below
        for (String[] g : GROUPS) show.put(g[0], true);
        show.put("logic", false);
        show.put("backdrop", true);
        loadGroups(ctx);

        canvasView = new MapCanvas(ctx);
        addView(canvasView, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        status = new TextView(ctx);
        status.setTextColor(Color.rgb(176, 176, 200));
        status.setTextSize(12);
        status.setBackground(rounded(Color.argb(225, 21, 21, 29), 8));
        status.setPadding(dp(9), dp(5), dp(9), dp(5));
        status.setText("Opening map…");
        LayoutParams sl = new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT, Gravity.BOTTOM | Gravity.START);
        sl.setMargins(dp(8), 0, dp(8), dp(8));
        addView(status, sl);

        // top bar: burger, title, close; the period switcher below it
        topBar = new LinearLayout(ctx);
        topBar.setOrientation(LinearLayout.VERTICAL);
        topBar.setBackgroundColor(Color.argb(230, 21, 21, 29));
        LinearLayout row = new LinearLayout(ctx);
        row.setGravity(Gravity.CENTER_VERTICAL);
        TextView burger = iconButton(ctx, "☰");
        burger.setOnClickListener(v -> menu.setVisibility(menu.getVisibility() == VISIBLE ? GONE : VISIBLE));
        row.addView(burger, new LinearLayout.LayoutParams(dp(48), dp(44)));
        title = new TextView(ctx);
        title.setText("Map");
        title.setTextColor(Color.rgb(220, 220, 235));
        title.setTextSize(16);
        title.setSingleLine(true);
        title.setGravity(Gravity.CENTER_VERTICAL);
        row.addView(title, new LinearLayout.LayoutParams(0, dp(44), 1f));
        TextView close = iconButton(ctx, "✕");
        close.setContentDescription("Back to the game");
        close.setOnClickListener(v -> close());
        row.addView(close, new LinearLayout.LayoutParams(dp(48), dp(44)));
        topBar.addView(row);
        HorizontalScrollView hs = new HorizontalScrollView(ctx);
        hs.setHorizontalScrollBarEnabled(false);
        periodRow = new LinearLayout(ctx);
        periodRow.setPadding(dp(6), 0, dp(6), dp(6));
        hs.addView(periodRow);
        topBar.addView(hs);
        addView(topBar, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT, Gravity.TOP));

        menu = new ScrollView(ctx);
        menu.addView(buildMenu(ctx));
        menu.setVisibility(GONE);
        addView(menu, new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.START));

        setOnApplyWindowInsetsListener((v, insets) -> {
            int top, bottom;
            if (android.os.Build.VERSION.SDK_INT >= 30) {
                android.graphics.Insets in = insets.getInsets(android.view.WindowInsets.Type.systemBars() | android.view.WindowInsets.Type.displayCutout());
                top = in.top;
                bottom = in.bottom;
            } else {
                top = insets.getSystemWindowInsetTop();
                bottom = insets.getSystemWindowInsetBottom();
            }
            topBar.setPadding(dp(4), top + dp(2), dp(4), 0);
            ((LayoutParams) status.getLayoutParams()).bottomMargin = bottom + dp(8);
            status.requestLayout();
            topBar.post(() -> { ((LayoutParams) menu.getLayoutParams()).topMargin = topBar.getHeight() + dp(4); menu.requestLayout(); });
            return insets;
        });
        setFocusable(true);
        setFocusableInTouchMode(true);

        scaler = new ScaleGestureDetector(ctx, new ScaleGestureDetector.SimpleOnScaleGestureListener() {
            @Override
            public boolean onScale(ScaleGestureDetector d) {
                zoomAt(d.getFocusX(), d.getFocusY(), d.getScaleFactor());
                return true;
            }
        });
        gestures = new GestureDetector(ctx, new GestureDetector.SimpleOnGestureListener() {
            @Override
            public boolean onScroll(MotionEvent e1, MotionEvent e2, float dx, float dy) {
                camX += dx / zoom;
                camY += dy / zoom;
                canvasView.invalidate();
                return true;
            }

            @Override
            public boolean onDown(MotionEvent e) {
                flingVX = flingVY = 0; // a touch stops a glide
                if (menu.getVisibility() == VISIBLE) menu.setVisibility(GONE);
                return true;
            }

            @Override
            public boolean onFling(MotionEvent e1, MotionEvent e2, float vx, float vy) {
                flingVX = -vx / zoom;
                flingVY = -vy / zoom;
                flingLast = SystemClock.uptimeMillis();
                canvasView.invalidate();
                return true;
            }

            @Override
            public boolean onDoubleTap(MotionEvent e) {
                zoomAt(e.getX(), e.getY(), 2f);
                return true;
            }
        });

        worker.start();
        bg = new Handler(worker.getLooper());
        open();
    }

    // ------------------------------------------------------------------------------------------------- UI pieces

    private static GradientDrawable rounded(int color, float radiusDp) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(radiusDp * 3);
        return d;
    }

    private TextView iconButton(Context ctx, String glyph) {
        TextView t = new TextView(ctx);
        t.setText(glyph);
        t.setTextSize(22);
        t.setTextColor(Color.WHITE);
        t.setGravity(Gravity.CENTER);
        return t;
    }

    private LinearLayout buildMenu(Context ctx) {
        LinearLayout m = new LinearLayout(ctx);
        m.setOrientation(LinearLayout.VERTICAL);
        m.setBackground(rounded(Color.argb(245, 21, 21, 29), 8));
        m.setPadding(dp(8), dp(8), dp(8), dp(8));
        for (String[] g : GROUPS) m.addView(chip(ctx, g[1], g[0]));
        m.addView(chip(ctx, "Logic (invisible)", "logic"));
        m.addView(chip(ctx, "Backdrop", "backdrop"));
        TextView me = chip(ctx, "Find me", null);
        me.setOnClickListener(v -> { menu.setVisibility(GONE); flingVX = flingVY = 0; centerOnPlayer(); });
        m.addView(me);
        return m;
    }

    private TextView chip(Context ctx, String text, String key) {
        TextView t = new TextView(ctx);
        t.setText(text);
        t.setTextSize(14);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(dp(190), LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = dp(6);
        t.setPadding(dp(12), dp(10), dp(12), dp(10));
        t.setLayoutParams(lp);
        Runnable style = () -> {
            boolean on = key == null || Boolean.TRUE.equals(show.get(key));
            t.setBackground(rounded(on ? Color.rgb(140, 150, 230) : Color.rgb(34, 34, 46), 6));
            t.setTextColor(on ? Color.rgb(12, 12, 20) : Color.WHITE);
        };
        style.run();
        if (key != null) {
            t.setOnClickListener(v -> {
                show.put(key, !Boolean.TRUE.equals(show.get(key)));
                style.run();
                canvasView.invalidate();
            });
        }
        return t;
    }

    private void buildPeriodRow() {
        periodRow.removeAllViews();
        List<Period> sorted = new ArrayList<>(periods);
        sorted.sort((a, b) -> letter(a.folder) - letter(b.folder));
        for (Period p : sorted) {
            int li = Math.max(0, letter(p.folder));
            TextView b = new TextView(getContext());
            b.setText(PERIOD_NAMES[li] + (p.current ? " ●" : ""));
            b.setTextSize(13);
            b.setGravity(Gravity.CENTER);
            b.setPadding(dp(11), dp(6), dp(11), dp(6));
            boolean sel = p.pos == selPos;
            GradientDrawable d = rounded(sel ? PERIOD_COLORS[li] : Color.rgb(34, 34, 46), 6);
            d.setStroke(dp(1), PERIOD_COLORS[li]);
            b.setBackground(d);
            b.setTextColor(sel ? Color.rgb(12, 12, 20) : Color.WHITE);
            b.setAlpha(p.available ? 1f : 0.35f);
            if (p.available) b.setOnClickListener(v -> selectPeriod(p.pos));
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, dp(34));
            lp.rightMargin = dp(6);
            periodRow.addView(b, lp);
        }
    }

    private static int letter(String folder) { return folder.isEmpty() ? -1 : PERIOD_LETTERS.indexOf(folder.charAt(folder.length() - 1)); }

    private void loadGroups(Context ctx) {
        try (InputStream in = ctx.getAssets().open("object-groups.json")) {
            ByteArrayOutputStream bo = new ByteArrayOutputStream();
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) > 0) bo.write(buf, 0, n);
            JSONObject j = new JSONObject(new String(bo.toByteArray(), StandardCharsets.UTF_8));
            for (Iterator<String> it = j.keys(); it.hasNext();) {
                String k = it.next();
                JSONArray a = j.getJSONArray(k);
                Set<String> set = new HashSet<>();
                for (int i = 0; i < a.length(); i++) set.add(a.getString(i));
                groups.put(k, set);
            }
        } catch (Exception ignored) {}
    }

    private boolean in(String g, String name) {
        Set<String> s = groups.get(g);
        return s != null && s.contains(name);
    }

    private String groupOf(String name, int drawOrder, String folder) {
        if (in("hidden", name) || drawOrder >= 6) return "hidden";
        if (in("machines", name)) return letter(folder) == 1 ? "machines" : "gimmicks"; // they only matter in the Past
        for (String g : new String[] { "rings", "monitors", "timeposts", "springs", "enemies", "breakable" })
            if (in(g, name)) return g;
        if (name.contains("Spring")) return "springs";
        if (name.contains("Break") || name.contains("Crumble")) return "breakable";
        if (name.startsWith("Boss") || name.startsWith("Eggman")) return "enemies";
        return "gimmicks";
    }

    private static String titleCase(String s) {
        StringBuilder b = new StringBuilder();
        boolean up = true;
        for (char c : s.toLowerCase().toCharArray()) {
            b.append(up ? Character.toUpperCase(c) : c);
            up = !Character.isLetterOrDigit(c);
        }
        return b.toString().replaceAll("\\s+[A-Da-d]$", "");
    }

    // ------------------------------------------------------------------------------------------------- engine side (worker)

    /** park the engine loop, then read the stage, the player and the periods */
    private void open() {
        bg.post(() -> {
            long t0 = SystemClock.uptimeMillis();
            while (!MapNative.nativePause(true)) {
                if (SystemClock.uptimeMillis() - t0 > 2000) {
                    ui.post(() -> status.setText("Could not pause the game."));
                    return;
                }
                SystemClock.sleep(5);
            }
            try {
                JSONObject info = new JSONObject(MapNative.nativeOpen());
                String name = titleCase(info.getString("name"));
                stageFolder = info.getString("folder");
                JSONObject p = info.getJSONObject("player");
                List<Period> ps = new ArrayList<>();
                JSONArray pa = info.getJSONArray("periods");
                int cur = -1;
                for (int i = 0; i < pa.length(); i++) {
                    JSONObject o = pa.getJSONObject(i);
                    Period q = new Period();
                    q.pos = o.getInt("pos");
                    q.folder = o.getString("folder");
                    q.current = o.getBoolean("current");
                    q.available = o.getBoolean("available");
                    if (q.current) cur = q.pos;
                    ps.add(q);
                }
                JSONObject f = info.getJSONObject("flags");
                int fm = f.optInt("Transporter_Destroyed"), fp = f.optInt("MetalSonic_Destroyed");
                Stamp ps0 = null;
                if (p.getBoolean("ok") && p.has("stamp")) {
                    JSONArray s = p.getJSONArray("stamp");
                    ps0 = new Stamp();
                    ps0.ox = s.getInt(0);
                    ps0.oy = s.getInt(1);
                    ps0.w = s.getInt(2);
                    ps0.h = s.getInt(3);
                    int[] px = new int[ps0.w * ps0.h];
                    MapNative.nativePlayerStamp(px);
                    ps0.bmp = Bitmap.createBitmap(px, ps0.w, ps0.h, Bitmap.Config.ARGB_8888);
                }
                final Stamp pst = ps0;
                final int current = cur >= 0 ? cur : ps.get(0).pos;
                final boolean pok = p.getBoolean("ok");
                final int px = p.getInt("x"), py = p.getInt("y"), pd = p.getInt("dir");
                ui.post(() -> {
                    if (closed) return;
                    title.setText(name);
                    periods.clear();
                    periods.addAll(ps);
                    playerOk = pok;
                    playerX = px;
                    playerY = py;
                    playerDir = pd;
                    playerStamp = pst;
                    flagMachine = fm;
                    flagProjector = fp;
                    zoom = Math.max(1.5f, getResources().getDisplayMetrics().density); // about the game's own scale
                    centerOnPlayer();
                    selectPeriod(current);
                });
            } catch (Exception e) {
                ui.post(() -> status.setText("Map unavailable here."));
            }
        });
    }

    /** show another period of the act: objects, backdrop, then the object sprites in batches */
    private void selectPeriod(int pos) {
        final int gen = ++generation;
        selPos = pos;
        status.setText("Loading…");
        buildPeriodRow();
        bg.post(() -> {
            if (closed || gen != generation) return;
            try {
                long t0 = SystemClock.uptimeMillis();
                JSONObject pj = new JSONObject(MapNative.nativePeriod(pos));
                if (!pj.getBoolean("ok")) {
                    ui.post(() -> status.setText("This period is not available here."));
                    return;
                }
                String folder = "";
                boolean current = false;
                for (Period p : periods) if (p.pos == pos) { folder = p.folder; current = p.current; }
                int w = 1, h = 1;
                JSONArray ls = pj.getJSONArray("layers");
                for (int i = 0; i < ls.length(); i++) {
                    JSONObject l = ls.getJSONObject(i);
                    if (l.getInt("index") == 0) { w = l.getInt("w"); h = l.getInt("h"); }
                }
                List<Obj> objs = new ArrayList<>();
                JSONArray os = pj.getJSONArray("objects");
                Obj[] byIndex = new Obj[os.length()];
                for (int i = 0; i < os.length(); i++) {
                    JSONArray a = os.getJSONArray(i);
                    Obj o = new Obj();
                    o.name = a.getString(0);
                    o.x = a.getInt(1);
                    o.y = a.getInt(2);
                    o.group = groupOf(o.name, a.getInt(6), folder);
                    if (o.group.equals("hidden")) continue;
                    byIndex[i] = o;
                    objs.add(o);
                }
                int[] back = new int[BACK_W * BACK_H];
                MapNative.nativeBackdrop(playerX - BACK_W / 2, playerY - BACK_H / 2, BACK_W, BACK_H, back);
                Bitmap bd = Bitmap.createBitmap(back, BACK_W, BACK_H, Bitmap.Config.ARGB_8888);
                long tSel = SystemClock.uptimeMillis() - t0;
                final String fFolder = folder;
                final boolean fCur = current;
                final int fw = w, fh = h;
                ui.post(() -> {
                    if (closed || gen != generation) { bd.recycle(); return; }
                    clearCaches();
                    selFolder = fFolder;
                    selCurrent = fCur;
                    fgW = fw;
                    fgH = fh;
                    objects.clear();
                    objects.addAll(objs);
                    backdrop = bd;
                    keepViewInLayout();
                    ready = true;
                    status.setText(PERIOD_NAMES[Math.max(0, letter(fFolder))] + ": drawing objects…");
                    canvasView.invalidate();
                });
                // object sprites, drawn by the period's own scripts in the engine, deduplicated there
                long tc = SystemClock.uptimeMillis();
                int n = os.length(), stampCount = 0;
                for (int first = 0; first < n; first += BATCH) {
                    if (closed || gen != generation) return;
                    JSONObject r = new JSONObject(MapNative.nativeCapture(first, BATCH));
                    JSONArray st = r.getJSONArray("stamps");
                    Map<Integer, Stamp> made = new HashMap<>();
                    for (int i = 0; i < st.length(); i++) {
                        JSONArray a = st.getJSONArray(i);
                        Stamp s = new Stamp();
                        int id = a.getInt(0);
                        s.ox = a.getInt(1);
                        s.oy = a.getInt(2);
                        s.w = a.getInt(3);
                        s.h = a.getInt(4);
                        int[] px = new int[s.w * s.h];
                        MapNative.nativeStamp(id, px);
                        s.bmp = Bitmap.createBitmap(px, s.w, s.h, Bitmap.Config.ARGB_8888);
                        made.put(id, s);
                    }
                    stampCount += made.size();
                    JSONArray oa = r.getJSONArray("objs");
                    int[][] assign = new int[oa.length()][];
                    for (int i = 0; i < oa.length(); i++) assign[i] = new int[] { oa.getJSONArray(i).getInt(0), oa.getJSONArray(i).getInt(1) };
                    ui.post(() -> {
                        if (closed || gen != generation) { for (Stamp s : made.values()) s.bmp.recycle(); return; }
                        stamps.putAll(made);
                        for (int[] a : assign) {
                            Obj o = byIndex[a[0]];
                            if (o == null) continue;
                            o.stamp = a[1];
                            if (a[1] < 0 && o.group.equals("gimmicks")) o.group = "logic";
                        }
                        canvasView.invalidate();
                    });
                }
                final long tCap = SystemClock.uptimeMillis() - tc;
                final int fStamps = stampCount, fObjs = n;
                android.util.Log.i("TimeFlash", "map period " + fFolder + ": select+backdrop " + tSel + " ms, " + fObjs + " objects drawn in " + tCap
                        + " ms, " + fStamps + " stamps");
                ui.post(() -> { if (!closed && gen == generation) summary(); });
            } catch (Exception e) {
                ui.post(() -> status.setText("Map unavailable here."));
            }
        });
    }

    private void summary() {
        int rings = 0, boxes = 0, enemies = 0, posts = 0;
        boolean machine = false, projector = false;
        for (Obj o : objects) {
            switch (o.group) {
                case "rings": rings++; break;
                case "monitors": boxes++; break;
                case "enemies": enemies++; break;
                case "timeposts": posts++; break;
                case "machines":
                    if (o.name.equals("Transporter")) machine = true;
                    else projector = true;
                    break;
                default: break;
            }
        }
        StringBuilder s = new StringBuilder();
        s.append(PERIOD_NAMES[Math.max(0, letter(selFolder))]).append(selCurrent ? " (you are here)" : "").append(" · ")
         .append(rings).append(" rings · ").append(boxes).append(" item boxes · ").append(enemies).append(" enemies · ")
         .append(posts).append(" time posts");
        if (machine) s.append(" · machine here");
        if (projector) s.append(" · projector here");
        char act = stageFolder.length() >= 3 ? stageFolder.charAt(2) : '0';
        if (act == '1' || act == '2')
            s.append("\nPast machine: ").append(flagMachine != 0 ? "destroyed" : "intact").append(" · Metal Sonic projector: ")
             .append(flagProjector != 0 ? "destroyed" : "intact");
        status.setText(s.toString());
    }

    private void clearCaches() {
        for (Bitmap b : cache.values()) b.recycle();
        cache.clear();
        emptyChunks.clear();
        pending.clear();
        for (Stamp s : stamps.values()) s.bmp.recycle();
        stamps.clear();
        if (backdrop != null) backdrop.recycle();
        backdrop = null;
    }

    public void close() {
        if (closed) return;
        closed = true;
        bg.post(() -> {
            MapNative.nativeClose();
            MapNative.nativePause(false);
            ui.post(() -> {
                clearCaches();
                if (playerStamp != null) playerStamp.bmp.recycle();
                worker.quitSafely();
                if (getParent() instanceof ViewGroup) ((ViewGroup) getParent()).removeView(this);
                if (listener != null) listener.onClosed();
            });
        });
    }

    public boolean isMenuOpen() { return menu.getVisibility() == VISIBLE; }
    public void closeMenu() { menu.setVisibility(GONE); }

    private void centerOnPlayer() {
        float vw = canvasView.getWidth() > 0 ? canvasView.getWidth() : getResources().getDisplayMetrics().widthPixels;
        float vh = canvasView.getHeight() > 0 ? canvasView.getHeight() : getResources().getDisplayMetrics().heightPixels;
        camX = playerX - vw / 2 / zoom;
        camY = playerY - vh / 2 / zoom;
        canvasView.invalidate();
    }

    /** periods differ in size (R11A has 8 more chunk rows than R11B-D): keep the view centre inside the shown layout */
    private void keepViewInLayout() {
        float vw = canvasView.getWidth() > 0 ? canvasView.getWidth() : getResources().getDisplayMetrics().widthPixels;
        float vh = canvasView.getHeight() > 0 ? canvasView.getHeight() : getResources().getDisplayMetrics().heightPixels;
        float cx = camX + vw / 2 / zoom, cy = camY + vh / 2 / zoom;
        float nx = Math.max(0, Math.min(fgW, cx)), ny = Math.max(0, Math.min(fgH, cy));
        camX += nx - cx;
        camY += ny - cy;
    }

    private void zoomAt(float sx, float sy, float f) {
        float wx = camX + sx / zoom, wy = camY + sy / zoom;
        zoom = Math.max(0.015f, Math.min(6f, zoom * f));
        camX = wx - sx / zoom;
        camY = wy - sy / zoom;
        canvasView.invalidate();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (e.getKeyCode() == KeyEvent.KEYCODE_BACK) {
            if (e.getAction() == KeyEvent.ACTION_UP) {
                if (isMenuOpen()) closeMenu();
                else close();
            }
            return true;
        }
        return super.dispatchKeyEvent(e);
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        scaler.onTouchEvent(e);
        if (!scaler.isInProgress()) gestures.onTouchEvent(e);
        return true;
    }

    // ------------------------------------------------------------------------------------------------- rendering

    private void requestChunk(int cx, int cy, int lvl, String key) {
        if (pending.contains(key)) return;
        pending.add(key);
        final int gen = generation;
        bg.post(() -> {
            if (closed || gen != generation) { ui.post(() -> pending.remove(key)); return; }
            MapNative.nativeRender(0, (cx * CHUNK) << lvl, (cy * CHUNK) << lvl, CHUNK, CHUNK, lvl, chunkBuf);
            boolean any = false;
            for (int p : chunkBuf) if ((p >>> 24) != 0) { any = true; break; }
            Bitmap b = any ? Bitmap.createBitmap(chunkBuf, CHUNK, CHUNK, Bitmap.Config.ARGB_8888) : null;
            ui.post(() -> {
                pending.remove(key);
                if (closed || gen != generation) { if (b != null) b.recycle(); return; }
                if (b == null) emptyChunks.add(key);
                else cache.put(key, b);
                canvasView.invalidate();
            });
        });
    }

    private void evict(Set<String> visible) {
        int cap = Math.max(MAX_BITMAPS, visible.size() * 2);
        Iterator<Map.Entry<String, Bitmap>> it = cache.entrySet().iterator();
        while (cache.size() > cap && it.hasNext()) {
            Map.Entry<String, Bitmap> e = it.next();
            if (visible.contains(e.getKey())) continue; // never a chunk drawn in this frame (zoomed-out flicker)
            e.getValue().recycle();
            it.remove();
        }
    }

    private class MapCanvas extends View {
        private final Path arrow = new Path();
        private final RectF rect = new RectF();

        MapCanvas(Context c) { super(c); }

        @Override
        protected void onDraw(Canvas c) {
            int vw = getWidth(), vh = getHeight();
            if (!ready || closed) return;

            if (flingVX != 0 || flingVY != 0) { // glide after a fling, exponential friction
                long now = SystemClock.uptimeMillis();
                float dt = Math.min(0.05f, (now - flingLast) / 1000f);
                flingLast = now;
                camX += flingVX * dt;
                camY += flingVY * dt;
                float decay = (float) Math.exp(-3.2 * dt);
                flingVX *= decay;
                flingVY *= decay;
                if (Math.abs(flingVX) * zoom < 20 && Math.abs(flingVY) * zoom < 20) flingVX = flingVY = 0;
            }

            if (backdrop != null && Boolean.TRUE.equals(show.get("backdrop"))) {
                float k = Math.max(vw / (float) BACK_W, vh / (float) BACK_H);
                float bw = BACK_W * k, bh = BACK_H * k;
                rect.set((vw - bw) / 2, (vh - bh) / 2, (vw + bw) / 2, (vh + bh) / 2);
                bmpPaint.setFilterBitmap(true);
                c.drawBitmap(backdrop, null, rect, bmpPaint);
                c.drawColor(Color.argb(115, 11, 11, 16));
            }

            // foreground: mip level so a chunk texel is about one screen px
            int lvl = Math.max(0, Math.min(6, (int) Math.floor(Math.log(1 / zoom) / Math.log(2) + 1e-6)));
            float size = CHUNK << lvl;
            bmpPaint.setFilterBitmap(zoom * (1 << lvl) < 1f);
            Set<String> visible = new HashSet<>();
            int mx = (int) Math.ceil(fgW / size) - 1, my = (int) Math.ceil(fgH / size) - 1;
            int x0 = Math.max(0, (int) Math.floor(camX / size)), x1 = Math.min(mx, (int) Math.floor((camX + vw / zoom) / size));
            int y0 = Math.max(0, (int) Math.floor(camY / size)), y1 = Math.min(my, (int) Math.floor((camY + vh / zoom) / size));
            for (int cy = y0; cy <= y1; cy++)
                for (int cx = x0; cx <= x1; cx++) {
                    String key = lvl + ":" + cx + ":" + cy;
                    visible.add(key);
                    if (emptyChunks.contains(key)) continue;
                    Bitmap b = cache.get(key);
                    float sx0 = Math.round((cx * size - camX) * zoom), sy0 = Math.round((cy * size - camY) * zoom);
                    float sx1 = Math.round(((cx + 1) * size - camX) * zoom), sy1 = Math.round(((cy + 1) * size - camY) * zoom);
                    if (b == null) {
                        requestChunk(cx, cy, lvl, key);
                        // a coarser level that is already there fills the hole meanwhile
                        for (int up = 1; up <= 3 && lvl + up <= 6; up++) {
                            int fct = 1 << up;
                            String pk = (lvl + up) + ":" + (cx / fct) + ":" + (cy / fct);
                            Bitmap pb = cache.get(pk);
                            if (pb == null) continue;
                            visible.add(pk);
                            int sub = CHUNK / fct;
                            android.graphics.Rect src = new android.graphics.Rect((cx % fct) * sub, (cy % fct) * sub, (cx % fct + 1) * sub, (cy % fct + 1) * sub);
                            rect.set(sx0, sy0, sx1, sy1);
                            c.drawBitmap(pb, src, rect, bmpPaint);
                            break;
                        }
                        continue;
                    }
                    rect.set(sx0, sy0, sx1, sy1);
                    c.drawBitmap(b, null, rect, bmpPaint);
                }
            evict(visible);

            // objects
            c.save();
            c.scale(zoom, zoom);
            c.translate(-camX, -camY);
            float vx0 = camX - 160, vy0 = camY - 160, vx1 = camX + vw / zoom + 160, vy1 = camY + vh / zoom + 160;
            sprPaint.setFilterBitmap(zoom < 1f);
            Stamp ring = null;
            for (Obj o : objects) if (o.name.equals("Ring") && o.stamp >= 0 && stamps.containsKey(o.stamp)) { ring = stamps.get(o.stamp); break; }
            paint.setTextSize(13 / zoom);
            for (Obj o : objects) {
                if (!Boolean.TRUE.equals(show.get(o.group))) continue;
                if (o.x < vx0 || o.x > vx1 || o.y < vy0 || o.y > vy1) continue;
                Stamp st = o.stamp >= 0 ? stamps.get(o.stamp) : null;
                if (o.name.equals("SpecialRing") && ring != null) {
                    float k = Math.max(2.5f, 0.6f / zoom);
                    rect.set(o.x - ring.w * k / 2, o.y - ring.h * k / 2, o.x + ring.w * k / 2, o.y + ring.h * k / 2);
                    c.drawBitmap(ring.bmp, null, rect, sprPaint);
                    continue;
                }
                if (st != null) c.drawBitmap(st.bmp, o.x + st.ox, o.y + st.oy, sprPaint);
                if (o.group.equals("breakable")) {
                    float bx = st != null ? o.x + st.ox : o.x - 16, by = st != null ? o.y + st.oy : o.y - 16;
                    float bw = st != null ? st.w : 32, bh = st != null ? st.h : 32;
                    paint.setStyle(Paint.Style.FILL);
                    paint.setColor(Color.argb(46, 255, 150, 40));
                    c.drawRect(bx, by, bx + bw, by + bh, paint);
                    paint.setStyle(Paint.Style.STROKE);
                    paint.setStrokeWidth(2 / zoom);
                    paint.setPathEffect(new DashPathEffect(new float[] { 6 / zoom, 4 / zoom }, 0));
                    paint.setColor(Color.argb(230, 255, 150, 40));
                    c.drawRect(bx, by, bx + bw, by + bh, paint);
                    paint.setPathEffect(null);
                }
                if (o.group.equals("timeposts") || o.group.equals("machines")) {
                    boolean mach = o.group.equals("machines"), past = o.name.equals("PastPost");
                    int col = mach ? Color.rgb(255, 96, 96) : past ? Color.rgb(215, 180, 106) : Color.rgb(124, 196, 255);
                    float r = Math.max(mach ? 48 : 26, 9 / zoom);
                    paint.setStyle(Paint.Style.STROKE);
                    paint.setStrokeWidth(3 / zoom);
                    paint.setColor(col);
                    c.drawCircle(o.x, o.y - (st != null ? st.h / 4f : 0), r, paint);
                    if (zoom < 0.5f) { paint.setStyle(Paint.Style.FILL); c.drawCircle(o.x, o.y, 5 / zoom, paint); }
                    if (mach || zoom >= 0.3f) {
                        String label = o.name.equals("Transporter") ? "Machine" : o.name.equals("MSProjector") ? "Metal Sonic projector" : past ? "Past post" : "Future post";
                        paint.setStyle(Paint.Style.STROKE);
                        paint.setStrokeWidth(3 / zoom);
                        paint.setColor(Color.argb(220, 0, 0, 0));
                        c.drawText(label, o.x + 16 / zoom, o.y - 18 / zoom, paint);
                        paint.setStyle(Paint.Style.FILL);
                        paint.setColor(col);
                        c.drawText(label, o.x + 16 / zoom, o.y - 18 / zoom, paint);
                    }
                }
            }

            // player: pulsing ring, then the player as the game drew him when the map opened; in another period a faint copy
            // where he would arrive (the swap keeps X/Y, clamped into that period's layout)
            if (playerOk) {
                float px = selCurrent ? playerX : Math.max(16, Math.min(fgW - 16, playerX));
                float py = selCurrent ? playerY : Math.max(16, Math.min(fgH - 24, playerY));
                float pulse = (SystemClock.uptimeMillis() % 1200) / 1200f;
                float r = Math.max(22, 18 / zoom) * (1 + pulse * 0.6f);
                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(3 / zoom);
                paint.setColor(Color.argb((int) (255 * (1 - pulse) * (selCurrent ? 1 : 0.5f)), 255, 220, 80));
                c.drawCircle(px, py, r, paint);
                sprPaint.setAlpha(selCurrent ? 255 : 115);
                if (playerStamp != null) {
                    float k = Math.max(1f, 0.5f / zoom); // stays visible zoomed far out
                    rect.set(px + playerStamp.ox * k, py + playerStamp.oy * k, px + (playerStamp.ox + playerStamp.w) * k, py + (playerStamp.oy + playerStamp.h) * k);
                    c.drawBitmap(playerStamp.bmp, null, rect, sprPaint);
                } else {
                    paint.setStyle(Paint.Style.FILL);
                    paint.setColor(Color.rgb(255, 80, 80));
                    float a = 12 / zoom, dir = playerDir != 0 ? -1 : 1;
                    arrow.reset();
                    arrow.moveTo(px + dir * a, py);
                    arrow.lineTo(px - dir * a * 0.7f, py - a * 0.8f);
                    arrow.lineTo(px - dir * a * 0.3f, py);
                    arrow.lineTo(px - dir * a * 0.7f, py + a * 0.8f);
                    arrow.close();
                    c.drawPath(arrow, paint);
                }
                sprPaint.setAlpha(255);
            }
            c.restore();
            postInvalidateOnAnimation(); // keeps the marker pulsing and the fling going
        }
    }
}
