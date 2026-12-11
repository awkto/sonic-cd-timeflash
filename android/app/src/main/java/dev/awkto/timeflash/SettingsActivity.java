package dev.awkto.timeflash;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Rect;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Options (the main menu's Settings, the gear on the controls, gamepad Select, the Back key in game, the pause screen's Options),
 * in the Sonic CD 2011 look (art from CdArt): Sound (soundtrack with the game's JP / US buttons, jump sound, jump volume on the
 * game's volume bar), Game (spin dash with the game's own icons and Sonic's real animation, camera, zoom, fast-forward, skip act
 * end), Time travel (every transition as a live preview of the engine's own effect, tick one or several, speed), then Screen,
 * Controls, Data. Every value goes to Prefs at once; a running game applies it when it comes back (GameActivity.onResume ->
 * TFAndroid.cpp / SDL); orientation applies on the next start ("Restart game now" does that at once).
 */
public class SettingsActivity extends Activity {
    static final String EXTRA_IN_GAME = "inGame";
    /** #27: the same face buttons on the screen and on a gamepad; A is the only jump */
    static final String BUTTON_HELP =
            "A jump · X Past · Y Present · B Future · Start pause · gear / Select settings (touch and gamepad alike).\n"
            + "Free: X / Y / B go to that period; B gives the Bad Future first, again in a Future the Good one (and back).\n"
            + "Rings: X (BACK) one period back, B (AHEAD) one forward (10 rings; the Future is Good only if you broke the Past machine).\n"
            + "Modern: X (BACK) / B (AHEAD) arm a trip with a time post credit, then run; the same button cancels.\n"
            + "Classic / Original: the time posts travel, so the screen shows only A (Original plays the warp cutscene).\n"
            + "Hold >> (top right; gamepad RT / R2) to fast-forward. End of an act: Start skips to the next act.\n"
            + "Keyboard: arrows, Z/X/C jump, Enter start, A / S / D = X / Y / B, hold Tab = fast-forward.";
    private static final int REQ_PICK = 2;

    private boolean inGame, startedPortrait, importing;
    private String dataNote;
    private Menu m;
    private FrameLayout host;
    private ProgressBar progress;
    private final Map<String, TransitionPreview> previews = new HashMap<>();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        inGame = getIntent().getBooleanExtra(EXTRA_IN_GAME, false) && GameActivity.sRunning;
        startedPortrait = Prefs.portrait(this);
        m = new Menu(this);
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);
        root.addView(new Px.Backdrop(this), new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        host = new FrameLayout(this);
        root.addView(host, new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        setContentView(root);
        if (!CdArt.ready(this)) {
            new Thread(() -> {
                CdArt.extract(this);
                runOnUiThread(() -> rebuild(false));
            }, "cdart").start();
        } else rebuild(false);
    }

    private void rebuild(boolean keepScroll) {
        int y = 0;
        ScrollView old = host.getChildCount() > 0 ? findScroll(host.getChildAt(0)) : null;
        if (keepScroll && old != null) y = old.getScrollY();
        for (TransitionPreview p : previews.values()) if (p.getParent() != null) ((ViewGroup) p.getParent()).removeView(p);
        host.removeAllViews();
        View head = inGame ? m.txt("PAUSED", "so", 1.5f) : m.txt("V" + BuildConfig.VERSION_NAME, "sb", 1);
        Menu.Screen s = m.screen(m.spr("h-options", 2), head, this::finish);
        sound(s.body);
        game(s.body);
        travel(s.body);
        if (!inGame) classic(s.body);
        screen(s.body);
        controls(s.body);
        data(s.body);
        TextView about = m.hint("Sonic CD TimeFlash " + BuildConfig.VERSION_NAME + " (" + BuildConfig.VERSION_CODE + "). Fan mod on the RSDKv3 "
                + "decompilation (RSDKModding). Not affiliated with SEGA; uses your own game data, and these menus are made from its art. Non-commercial.");
        about.setGravity(Gravity.CENTER);
        s.body.addView(about, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(20)));
        FrameLayout done = new FrameLayout(this);
        done.addView(m.spr("btn-bar", 1.5f), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER_VERTICAL));
        FrameLayout.LayoutParams dp = new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER_VERTICAL);
        dp.leftMargin = Math.round(19 * 1.5f * m.u);
        done.addView(m.txt(inGame ? "BACK TO GAME" : "DONE", "so", 1.5f), dp);
        done.setMinimumHeight(m.dp(48));
        done.setContentDescription(inGame ? "Back to game" : "Done");
        done.setOnClickListener(v -> finish());
        s.footRight.addView(done);
        host.addView(s.root, new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        final int yy = y;
        if (keepScroll) s.scroll.post(() -> s.scroll.scrollTo(0, yy));
    }

    private static ScrollView findScroll(View v) {
        if (v instanceof ScrollView) return (ScrollView) v;
        if (v instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) v).getChildCount(); i++) {
                ScrollView s = findScroll(((ViewGroup) v).getChildAt(i));
                if (s != null) return s;
            }
        return null;
    }

    private void set(String key, String value) {
        Prefs.set(this, key, value);
        rebuild(true);
    }

    private View titled(String title, String hint, View content) {
        LinearLayout c = m.card();
        c.addView(m.txt(title, "menu", 1.5f), Menu.lp(Menu.WRAP, Menu.WRAP));
        c.addView(content, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        if (hint != null) {
            TextView h = m.line(hint);
            c.addView(h, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        }
        c.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        return c;
    }

    // ---------------------------------------------------------------- Sound
    private void sound(LinearLayout b) {
        b.addView(m.sect("SOUND"));
        LinearLayout c = m.card();
        LinearLayout r = m.row();
        FrameLayout dj = new FrameLayout(this);
        dj.addView(new Px.Spr(this, new String[] { "st-egg0", "st-egg1" }, 2, 260), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        dj.addView(new Px.Spr(this, new String[] { "st-note0", "", "st-note0" }, 1, 500), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.TOP | Gravity.START));
        dj.addView(new Px.Spr(this, new String[] { "", "st-note1" }, 1, 500), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.TOP | Gravity.END));
        r.addView(dj, Menu.lp(m.dp(90), m.dp(84)));
        LinearLayout st = m.col();
        st.setPadding(m.dp(10), 0, 0, 0);
        st.addView(m.txt("SOUNDTRACK", "menu", 1.5f));
        LinearLayout jpus = m.row();
        boolean us = "us".equals(Prefs.soundtrack(this));
        for (int k = 0; k < 2; k++) {
            boolean on = (k == 1) == us;
            FrameLayout bt = new FrameLayout(this);
            bt.setBackground(Px.box(this, on ? Color.argb(200, 64, 24, 0) : Color.argb(160, 10, 6, 48), on ? Px.ORANGE : Px.FRAME));
            bt.addView(m.spr((k == 0 ? "st-jp" : "st-us") + (on ? "-hi" : ""), 1.5f), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
            final int kk = k;
            bt.setContentDescription((k == 0 ? "JP and EU" : "US") + " soundtrack" + (on ? ", selected" : ""));
            bt.setOnClickListener(v -> set("soundtrack", kk == 1 ? "us" : "jp"));
            LinearLayout.LayoutParams p = Menu.lp(m.dp(112), m.dp(48));
            if (k > 0) p.leftMargin = m.dp(6);
            jpus.addView(bt, p);
        }
        st.addView(jpus, Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(8)));
        r.addView(st, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        c.addView(r, Menu.lp(Menu.MATCH, Menu.WRAP));
        c.addView(m.line(us ? "The North American score; the Past is the same in both" : "The original JP / EU score (default)"), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        b.addView(c, Menu.lp(Menu.MATCH, Menu.WRAP));
        // jump sound and its volume (the game's volume bar: 10 steps of 4 px, OptionsMenu.txt #18-#28)
        LinearLayout jc = m.col();
        String[] js = { "SONIC CD", "SONIC 3", "HYBRID" };
        jc.addView(m.seg(js, Prefs.jumpSoundEngineId(Prefs.jumpSound(this)), 1.5f, i -> set("jumpSound", Prefs.JUMP_SOUNDS[i])));
        LinearLayout vr = m.row();
        vr.setPadding(0, m.dp(10), 0, 0);
        int vi = Prefs.jumpVolumeIndex(Prefs.jumpVolume(this));
        View minus = m.spr("minus", 2), plus = m.spr("plus", 2);
        minus.setContentDescription("Quieter jump");
        plus.setContentDescription("Louder jump");
        minus.setMinimumWidth(m.dp(44));
        plus.setMinimumWidth(m.dp(44));
        minus.setOnClickListener(v -> { if (vi < Prefs.JUMP_VOLUMES.length - 1) set("jumpVolume", String.valueOf(Prefs.JUMP_VOLUMES[vi + 1])); });
        plus.setOnClickListener(v -> { if (vi > 0) set("jumpVolume", String.valueOf(Prefs.JUMP_VOLUMES[vi - 1])); });
        vr.addView(minus, Menu.lp(m.dp(44), m.dp(44)));
        vr.addView(new VolBar(this, Prefs.JUMP_VOLUMES[vi] / 10), Menu.lp(Menu.WRAP, Menu.WRAP));
        vr.addView(plus, Menu.lp(m.dp(44), m.dp(44)));
        View pct = m.txt(Prefs.JUMP_VOLUMES[vi] == 100 ? "FULL" : String.valueOf(Prefs.JUMP_VOLUMES[vi]), "sb", 1.5f);
        LinearLayout.LayoutParams pp = Menu.lp(Menu.WRAP, Menu.WRAP);
        pp.leftMargin = m.dp(8);
        vr.addView(pct, pp);
        jc.addView(vr, Menu.lp(Menu.MATCH, Menu.WRAP));
        b.addView(titled("JUMP SOUND", "The game's own jump, or TimeFlash's Sonic 3 style or hybrid one; the volume is the jump's only", jc));
    }

    /** the game's volume bar: the empty bar, and the full one cut to n of its 10 steps */
    private static final class VolBar extends View {
        private final Bitmap empty, full;
        private final int steps;
        private final android.graphics.Paint p = Px.pixelPaint();

        VolBar(Activity a, int steps) {
            super(a);
            empty = CdArt.get(a, "vol-min");
            full = CdArt.get(a, "vol-full");
            this.steps = steps;
            setContentDescription("Jump volume " + steps * 10 + " percent");
        }

        @Override
        protected void onMeasure(int w, int h) {
            int u = Px.U(getContext()) * 2;
            setMeasuredDimension(38 * u, 20 * u);
        }

        @Override
        protected void onDraw(Canvas c) {
            int u = Px.U(getContext()) * 2;
            if (empty != null) c.drawBitmap(empty, new Rect(0, 0, empty.getWidth(), empty.getHeight()), new Rect(0, 0, empty.getWidth() * u, empty.getHeight() * u), p);
            if (full != null) {
                int w = Math.min(full.getWidth(), steps * 4);
                c.drawBitmap(full, new Rect(0, 0, w, full.getHeight()), new Rect(0, 0, w * u, full.getHeight() * u), p);
            }
        }
    }

    // ---------------------------------------------------------------- Game
    private void game(LinearLayout b) {
        b.addView(m.sect("GAME"));
        LinearLayout sd = m.row();
        boolean cd = "classic".equals(Prefs.spindash(this));
        for (int k = 0; k < 2; k++) {
            boolean isCd = k == 0, on = isCd == cd;
            LinearLayout c = m.col();
            c.setGravity(Gravity.CENTER_HORIZONTAL);
            c.setBackground(Px.card(this, on));
            c.setPadding(m.dp(4), m.dp(8), m.dp(4), m.dp(8));
            c.addView(m.spr((isCd ? "sd-cd" : "sd-s2") + (on ? "-hi" : ""), 1.5f));
            FrameLayout an = new FrameLayout(this);
            an.addView(Px.Spr.anim(this, isCd ? "sonic-ball" : "sonic-spindash", 1, isCd ? 300 : 400), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
            c.addView(an, Menu.lp(Menu.MATCH, m.dp(42)));
            c.addView(m.spr((isCd ? "l-original" : "l-genesis") + (on ? "-hi" : ""), 2));
            TextView h = m.hint(isCd ? "Sega CD: hold down + jump, let go" : "Sonic 2 style: tap jump to rev (default)");
            h.setGravity(Gravity.CENTER);
            h.setMinLines(2);
            c.addView(h, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(4)));
            c.setContentDescription("Spin dash " + (isCd ? "Sega CD" : "Sonic 2 style") + (on ? ", selected" : ""));
            final boolean v = isCd;
            c.setOnClickListener(x -> set("spindash", v ? "classic" : "modern"));
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, Menu.WRAP, 1f);
            if (k > 0) p.leftMargin = m.dp(8);
            sd.addView(c, p);
        }
        b.addView(sd, Menu.lp(Menu.MATCH, Menu.WRAP));
        boolean mania = "mania".equals(Prefs.camera(this));
        LinearLayout cam = m.col();
        cam.addView(m.seg(new String[] { "SONIC CD", "MANIA" }, mania ? 1 : 0, 1.5f, i -> set("camera", i == 1 ? "mania" : "classic")));
        cam.addView(m.seg(new String[] { "DEFAULT", "ZOOM 1", "ZOOM 2" }, Prefs.zoom(this), 1.5f, i -> set("zoom", String.valueOf(i))), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(titled("CAMERA", mania ? "Mania: small jumps and drops do not move the camera" : "Zoom shows 1.25x or 1.5x more of the level (zones only)", cam));
        String[] ff = new String[Prefs.FF_SPEEDS.length];
        int fsel = 2;
        for (int i = 0; i < ff.length; i++) {
            ff[i] = Prefs.FF_SPEEDS[i] + "X";
            if (Prefs.FF_SPEEDS[i] == Prefs.ffSpeed(this)) fsel = i;
        }
        b.addView(titled("FAST FORWARD", "While you hold >> (gamepad RT / R2); the music keeps its tempo",
                m.seg(ff, fsel, 1.5f, i -> set("ffSpeed", String.valueOf(Prefs.FF_SPEEDS[i])))));
        View skip = m.toggleCard(null, "SKIP ACT END", "Start at the sign post, capsule or results: bonuses added", Prefs.skipActEnd(this),
                () -> set("skipActEnd", Prefs.skipActEnd(this) ? "false" : "true"));
        skip.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(skip);
    }

    // ---------------------------------------------------------------- Time travel: the transitions, live
    private void travel(LinearLayout b) {
        b.addView(m.sect("TIME TRAVEL"));
        b.addView(m.hint("Tick several: every trip picks one of them at random, never the same twice in a row."), Menu.lp(Menu.MATCH, Menu.WRAP));
        List<String> cur = Prefs.transitionList(Prefs.transition(this));
        int speed = Math.max(0, Prefs.speedIndex(Prefs.transitionSpeed(this)));
        int engineSpeed = Prefs.speedEngineId(Prefs.transitionSpeed(this)); // 0 normal, 1 slow, 2 slower
        android.widget.GridLayout g = new android.widget.GridLayout(this);
        g.setColumnCount(2);
        for (int i = 0; i < Prefs.TRANSITIONS.length; i++) {
            String id = Prefs.TRANSITIONS[i];
            boolean on = cur.contains(id);
            LinearLayout c = m.col();
            c.setBackground(Px.card(this, on));
            c.setPadding(m.dp(4), m.dp(4), m.dp(4), m.dp(4));
            TransitionPreview pv = previews.get(id);
            if (pv == null) {
                pv = new TransitionPreview(this, id, engineSpeed);
                previews.put(id, pv);
            }
            pv.setSpeed(engineSpeed);
            FrameLayout pf = new FrameLayout(this);
            pf.addView(pv, new FrameLayout.LayoutParams(Menu.MATCH, Menu.WRAP));
            if (on) pf.addView(m.spr("tri", 2), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.TOP | Gravity.END));
            c.addView(pf, Menu.lp(Menu.MATCH, Menu.WRAP));
            LinearLayout lr = m.row();
            lr.setPadding(0, m.dp(4), 0, 0);
            lr.addView(m.txt(Prefs.TRANSITION_TITLES[i].replace(" (hard cut)", ""), on ? "so" : "menu", 1));
            if (id.equals(Prefs.DEFAULT_TRANSITION)) {
                lr.addView(new View(this), new LinearLayout.LayoutParams(0, 1, 1f));
                lr.addView(m.txt("DEFAULT", "sc", 1));
            }
            c.addView(lr, Menu.lp(Menu.MATCH, m.dp(20)));
            c.setContentDescription(Prefs.TRANSITION_TITLES[i] + (on ? ", ticked" : ""));
            c.setOnClickListener(v -> {
                List<String> l = new java.util.ArrayList<>(Prefs.transitionList(Prefs.transition(this)));
                if (l.contains(id)) {
                    if (l.size() == 1) {
                        m.toast("Keep at least one");
                        return;
                    }
                    l.remove(id);
                } else l.add(id);
                StringBuilder s = new StringBuilder();
                for (String t : Prefs.TRANSITIONS) if (l.contains(t)) s.append(s.length() > 0 ? "," : "").append(t);
                set("transition", s.toString());
            });
            android.widget.GridLayout.LayoutParams p = new android.widget.GridLayout.LayoutParams(android.widget.GridLayout.spec(i / 2),
                    android.widget.GridLayout.spec(i % 2, 1f));
            p.width = 0;
            p.setMargins(m.dp(3), m.dp(3), m.dp(3), m.dp(3));
            g.addView(c, p);
        }
        b.addView(g, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        String[] sp = { "NORMAL", "SLOW", "SLOWER" };
        b.addView(titled("SPEED", new String[] { "0.7 s", "1.3 s (default)", "2 s" }[speed] + " · the picture only, the level switches at once",
                m.seg(sp, speed, 1.5f, i -> set("transitionSpeed", Prefs.SPEEDS[i]))));
    }

    // ---------------------------------------------------------------- the classic menus (not in game: a save keeps its own mode)
    private void classic(LinearLayout b) {
        b.addView(m.sect("CLASSIC MENUS"));
        View t = m.toggleCard(null, "CLASSIC MENUS", "Extras can start the original 2011 Sega title and menus (slots 1-4)", Prefs.classicMenus(this),
                () -> set("classicMenus", Prefs.classicMenus(this) ? "false" : "true"));
        b.addView(t, Menu.lp(Menu.MATCH, Menu.WRAP));
        String[] titles = new String[Prefs.MODES.length];
        for (int i = 0; i < titles.length; i++) titles[i] = Prefs.MODE_TITLES[i];
        b.addView(titled("THEIR PLAY MODE", "The original menus' games use this; save slots keep their own",
                m.seg(titles, Prefs.modeIndex(Prefs.mode(this)), 1, i -> set("mode", Prefs.MODES[i]))));
    }

    // ---------------------------------------------------------------- Screen
    private void screen(LinearLayout b) {
        b.addView(m.sect("SCREEN"));
        boolean portrait = Prefs.portrait(this);
        LinearLayout c = m.col();
        c.addView(m.seg(new String[] { "PORTRAIT", "LANDSCAPE" }, portrait ? 0 : 1, 1.5f, i -> set("orientation", i == 0 ? "portrait" : "landscape")));
        if (portrait != startedPortrait && inGame) {
            View r = m.toggleCard(null, "RESTART GAME NOW", "The orientation changes when the game restarts", false, () -> quit(true));
            c.addView(r, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        }
        b.addView(titled("ORIENTATION", portrait ? "4:3 game on top, controls below (default)" : "Wide game, controls on top of it", c));
        View fs = m.toggleCard(null, "FULL SCREEN", "Hide the status and navigation bars", Prefs.fullscreen(this),
                () -> set("fullscreen", Prefs.fullscreen(this) ? "false" : "true"));
        fs.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(fs);
    }

    // ---------------------------------------------------------------- Controls
    private void controls(LinearLayout b) {
        b.addView(m.sect("CONTROLS"));
        String c = Prefs.controls(this);
        int ci = "on".equals(c) ? 1 : "off".equals(c) ? 2 : 0;
        b.addView(titled("ON SCREEN", new String[] { "Hidden while a gamepad is connected (default)", "Always shown", "Gamepad / keyboard only (the gear stays)" }[ci],
                m.seg(new String[] { "AUTO", "ON", "OFF" }, ci, 1.5f, i -> set("controls", i == 1 ? "on" : i == 2 ? "off" : "auto"))));
        int[] ops = { 25, 50, 75, 100 };
        int op = Prefs.opacity(this), oi = 0;
        for (int i = 0; i < ops.length; i++) if (Math.abs(ops[i] - op) < Math.abs(ops[oi] - op)) oi = i;
        b.addView(titled("LANDSCAPE OPACITY", "How see-through the buttons are over the game in landscape",
                m.seg(new String[] { "25", "50", "75", "100" }, oi, 1.5f, i -> set("opacity", String.valueOf(ops[i])))));
        View h = m.toggleCard(null, "HAPTICS", "Vibrate on button press", Prefs.haptics(this), () -> set("haptics", Prefs.haptics(this) ? "false" : "true"));
        h.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(h);
        LinearLayout g = m.card();
        g.addView(m.txt("BUTTON GUIDE", "menu", 1.5f));
        g.addView(m.hint(BUTTON_HELP + "\nIn the menus B is back."), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        g.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(g);
    }

    // ---------------------------------------------------------------- Data
    private void data(LinearLayout b) {
        b.addView(m.sect("DATA"));
        LinearLayout c = m.card();
        File f = Prefs.dataFile(this);
        LinearLayout r = m.row();
        TextView st = m.bold(importing ? (dataNote != null ? dataNote : "Copying…")
                : f.isFile() ? String.format(java.util.Locale.US, "Data.rsdk · %.0f MB", f.length() / 1048576.0) + (dataNote != null ? " · " + dataNote : "")
                : "Data.rsdk missing", Px.WHITE);
        st.setTextSize(15);
        r.addView(st, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        FrameLayout re = new FrameLayout(this);
        re.setBackground(Px.box(this, Color.argb(200, 10, 6, 48), Px.FRAME));
        re.addView(m.txt("REIMPORT", "sb", 1.5f), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        re.setPadding(m.dp(10), 0, m.dp(10), 0);
        re.setContentDescription("Re-import Data.rsdk");
        re.setOnClickListener(v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, REQ_PICK);
        });
        r.addView(re, Menu.lp(Menu.WRAP, m.dp(46)));
        c.addView(r, Menu.lp(Menu.MATCH, Menu.WRAP));
        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(100);
        progress.setVisibility(importing ? View.VISIBLE : View.GONE);
        progress.setProgressTintList(android.content.res.ColorStateList.valueOf(Px.ORANGE));
        c.addView(progress, Menu.lpm(Menu.MATCH, m.dp(16), m.dp(6)));
        c.addView(m.hint("Game folder (saves, settings.ini, mods, videos):\n" + Prefs.gameDir(this).getAbsolutePath()), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(c, Menu.lp(Menu.MATCH, Menu.WRAP));
        if (inGame) {
            View q = m.toggleCard(null, "QUIT GAME", "Back to the title (the slot keeps its last save)", false, () -> quit(false));
            q.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
            b.addView(q);
        }
    }

    private void quit(boolean relaunch) {
        Prefs.set(this, "relaunch", relaunch ? "1" : "0");
        GameActivity.sQuitRequested = true;
        finish();
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ_PICK || res != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        importing = true;
        dataNote = "Copying…";
        rebuild(true);
        DataImporter.importAsync(this, uri, new DataImporter.Listener() {
            public void onProgress(int p) { if (progress != null) progress.setProgress(p); }
            public void onDone(String err) {
                importing = false;
                dataNote = err != null ? err : inGame ? "restart the game to use it" : "the menus are made again from it";
                rebuild(true);
            }
        });
    }

    @Override
    public void onBackPressed() { finish(); }
}
