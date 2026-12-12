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
        inGame = getIntent().getBooleanExtra(EXTRA_IN_GAME, false) && FrontHost.get().gameRunning();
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

    /** builds the page once; every control after that changes itself in place (no rebuild, no scroll jump, no flicker) */
    private void rebuild(boolean keepScroll) {
        host.removeAllViews();
        View head = inGame ? m.txt("PAUSED", "so", 1.5f) : m.txt("V" + FrontHost.get().versionName(), "sb", 1);
        Menu.Screen s = m.screen(m.spr("h-options", 2), head, this::finish);
        sound(s.body);
        game(s.body);
        if (transitionsApply()) travel(s.body);
        if (!inGame) classic(s.body);
        screen(s.body);
        controls(s.body);
        data(s.body);
        TextView about = m.hint("Sonic CD TimeFlash " + FrontHost.get().versionName() + " (" + FrontHost.get().versionCode() + "). Fan mod on the RSDKv3 "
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
    }

    /**
     * The transitions are only for a game that can travel in time: from the front screen always; in game not for the slot's
     * mode when it never uses them (the one-period modes; Original plays the warp cutscene). Classic travels with the time posts,
     * whose warps use the transition, so it keeps them.
     */
    private boolean transitionsApply() {
        if (!inGame) return true;
        try {
            int em = FrontHost.get().controlMode() & 15; // engine mode: 0 original, 1 classic, 2 modern, 3 free, 4 rings, 5-8 one period
            return em >= 1 && em <= 4;
        } catch (UnsatisfiedLinkError e) {
            return true;
        }
    }

    private static void put(Activity a, String key, String value) { Prefs.set(a, key, value); }

    private void put(String key, String value) { Prefs.set(this, key, value); }

    /** a titled card; its hint line is the tag (a TextView) so it can be changed in place */
    private LinearLayout titled(String title, String hint, View content) {
        LinearLayout c = m.card();
        c.addView(m.txt(title, "menu", 1.5f), Menu.lp(Menu.WRAP, Menu.WRAP));
        c.addView(content, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        TextView h = m.line(hint == null ? "" : hint);
        if (hint == null) h.setVisibility(View.GONE);
        c.addView(h, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        c.setTag(h);
        c.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        return c;
    }

    private static void hintOf(View card, String text) { ((TextView) card.getTag()).setText(text); }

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
        FrameLayout[] bt = new FrameLayout[2];
        Px.Spr[] art = new Px.Spr[2];
        TextView hint = m.line("");
        Runnable show = () -> {
            boolean us = "us".equals(Prefs.soundtrack(this));
            for (int k = 0; k < 2; k++) {
                boolean on = (k == 1) == us;
                bt[k].setBackground(Px.box(this, on ? Color.argb(200, 64, 24, 0) : Color.argb(160, 10, 6, 48), on ? Px.ORANGE : Px.FRAME));
                art[k].set((k == 0 ? "st-jp" : "st-us") + (on ? "-hi" : ""));
                bt[k].setContentDescription((k == 0 ? "JP and EU" : "US") + " soundtrack" + (on ? ", selected" : ""));
            }
            hint.setText(us ? "The North American score; the Past is the same in both" : "The original JP / EU score (default)");
        };
        for (int k = 0; k < 2; k++) {
            bt[k] = new FrameLayout(this);
            art[k] = m.spr(k == 0 ? "st-jp" : "st-us", 1.5f);
            bt[k].addView(art[k], new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
            final int kk = k;
            bt[k].setOnClickListener(v -> {
                put("soundtrack", kk == 1 ? "us" : "jp");
                show.run();
            });
            LinearLayout.LayoutParams p = Menu.lp(m.dp(112), m.dp(48));
            if (k > 0) p.leftMargin = m.dp(6);
            jpus.addView(bt[k], p);
        }
        st.addView(jpus, Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(8)));
        r.addView(st, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        c.addView(r, Menu.lp(Menu.MATCH, Menu.WRAP));
        c.addView(hint, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        show.run();
        b.addView(c, Menu.lp(Menu.MATCH, Menu.WRAP));
        // jump sound and its volume (the game's volume bar: 10 steps of 4 px, OptionsMenu.txt #18-#28)
        LinearLayout jc = m.col();
        String[] js = { "SONIC CD", "SONIC 3", "HYBRID" };
        jc.addView(m.seg(js, Prefs.jumpSoundEngineId(Prefs.jumpSound(this)), 1.5f, i -> put("jumpSound", Prefs.JUMP_SOUNDS[i])));
        LinearLayout vr = m.row();
        vr.setPadding(0, m.dp(10), 0, 0);
        View minus = m.spr("minus", 2), plus = m.spr("plus", 2);
        minus.setContentDescription("Quieter jump");
        plus.setContentDescription("Louder jump");
        VolBar bar = new VolBar(this, Prefs.jumpVolume(this) / 10);
        Px.Txt pct = m.txt("FULL", "sb", 1.5f);
        Runnable vol = () -> {
            int v = Prefs.JUMP_VOLUMES[Prefs.jumpVolumeIndex(Prefs.jumpVolume(this))];
            bar.setSteps(v / 10);
            pct.set(v == 100 ? "FULL" : String.valueOf(v), "sb");
        };
        minus.setOnClickListener(v -> {
            int vi = Prefs.jumpVolumeIndex(Prefs.jumpVolume(this));
            if (vi < Prefs.JUMP_VOLUMES.length - 1) put("jumpVolume", String.valueOf(Prefs.JUMP_VOLUMES[vi + 1]));
            vol.run();
        });
        plus.setOnClickListener(v -> {
            int vi = Prefs.jumpVolumeIndex(Prefs.jumpVolume(this));
            if (vi > 0) put("jumpVolume", String.valueOf(Prefs.JUMP_VOLUMES[vi - 1]));
            vol.run();
        });
        vr.addView(minus, Menu.lp(m.dp(44), m.dp(44)));
        vr.addView(bar, Menu.lp(Menu.WRAP, Menu.WRAP));
        vr.addView(plus, Menu.lp(m.dp(44), m.dp(44)));
        LinearLayout.LayoutParams pp = Menu.lp(Menu.WRAP, Menu.WRAP);
        pp.leftMargin = m.dp(8);
        vr.addView(pct, pp);
        vol.run();
        jc.addView(vr, Menu.lp(Menu.MATCH, Menu.WRAP));
        b.addView(titled("JUMP SOUND", "The game's own jump, or TimeFlash's Sonic 3 style or hybrid one; the volume is the jump's only", jc));
    }

    /** the game's volume bar: the empty bar, and the full one cut to n of its 10 steps */
    private static final class VolBar extends View {
        private final Bitmap empty, full;
        private int steps;
        private final android.graphics.Paint p = Px.pixelPaint();

        VolBar(Activity a, int steps) {
            super(a);
            empty = CdArt.get(a, "vol-min");
            full = CdArt.get(a, "vol-full");
            setSteps(steps);
        }

        void setSteps(int s) {
            steps = s;
            setContentDescription("Jump volume " + s * 10 + " percent");
            invalidate();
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
        LinearLayout[] card = new LinearLayout[2];
        Px.Spr[] icon = new Px.Spr[2], label = new Px.Spr[2];
        Runnable show = () -> {
            boolean cd = "classic".equals(Prefs.spindash(this));
            for (int k = 0; k < 2; k++) {
                boolean isCd = k == 0, on = isCd == cd;
                card[k].setBackground(Px.card(this, on));
                icon[k].set((isCd ? "sd-cd" : "sd-s2") + (on ? "-hi" : ""));
                label[k].set((isCd ? "l-original" : "l-genesis") + (on ? "-hi" : ""));
                card[k].setContentDescription("Spin dash " + (isCd ? "Sega CD" : "Sonic 2 style") + (on ? ", selected" : ""));
            }
        };
        for (int k = 0; k < 2; k++) {
            boolean isCd = k == 0;
            LinearLayout c = m.col();
            c.setGravity(Gravity.CENTER_HORIZONTAL);
            c.setPadding(m.dp(4), m.dp(8), m.dp(4), m.dp(8));
            icon[k] = m.spr(isCd ? "sd-cd" : "sd-s2", 1.5f);
            c.addView(icon[k]);
            FrameLayout an = new FrameLayout(this);
            an.addView(Px.Spr.anim(this, isCd ? "sonic-ball" : "sonic-spindash", 1, isCd ? 300 : 400), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
            c.addView(an, Menu.lp(Menu.MATCH, m.dp(42)));
            label[k] = m.spr(isCd ? "l-original" : "l-genesis", 2);
            c.addView(label[k]);
            TextView h = m.hint(isCd ? "Sega CD: hold down + jump, let go" : "Sonic 2 style: tap jump to rev (default)");
            h.setGravity(Gravity.CENTER);
            h.setMinLines(2);
            c.addView(h, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(4)));
            c.setOnClickListener(x -> {
                put("spindash", isCd ? "classic" : "modern");
                show.run();
            });
            card[k] = c;
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, Menu.WRAP, 1f);
            if (k > 0) p.leftMargin = m.dp(8);
            sd.addView(c, p);
        }
        show.run();
        b.addView(sd, Menu.lp(Menu.MATCH, Menu.WRAP));
        boolean mania = "mania".equals(Prefs.camera(this));
        LinearLayout cam = m.col();
        final LinearLayout[] camCard = new LinearLayout[1];
        cam.addView(m.seg(new String[] { "SONIC CD", "MANIA" }, mania ? 1 : 0, 1.5f, i -> {
            put("camera", i == 1 ? "mania" : "classic");
            hintOf(camCard[0], camHint());
        }));
        cam.addView(m.seg(new String[] { "DEFAULT", "ZOOM 1", "ZOOM 2" }, Prefs.zoom(this), 1.5f, i -> put("zoom", String.valueOf(i))), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        camCard[0] = titled("CAMERA", camHint(), cam);
        b.addView(camCard[0]);
        String[] ff = new String[Prefs.FF_SPEEDS.length];
        int fsel = 2;
        for (int i = 0; i < ff.length; i++) {
            ff[i] = Prefs.FF_SPEEDS[i] + "X";
            if (Prefs.FF_SPEEDS[i] == Prefs.ffSpeed(this)) fsel = i;
        }
        b.addView(titled("FAST FORWARD", "While you hold >> (gamepad RT / R2); the music keeps its tempo",
                m.seg(ff, fsel, 1.5f, i -> put("ffSpeed", String.valueOf(Prefs.FF_SPEEDS[i])))));
        View skip = m.toggleCard(null, "SKIP ACT END", "Start at the sign post, capsule or results: bonuses added", Prefs.skipActEnd(this),
                on -> put("skipActEnd", on ? "true" : "false"));
        skip.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(skip);
    }

    private String camHint() {
        return "mania".equals(Prefs.camera(this)) ? "Mania: small jumps and drops do not move the camera" : "Zoom shows 1.25x or 1.5x more of the level (zones only)";
    }

    // ---------------------------------------------------------------- Time travel: the transitions, live
    private void travel(LinearLayout b) {
        b.addView(m.sect("TIME TRAVEL"));
        b.addView(m.hint("Tick several: every trip picks one of them at random, never the same twice in a row."), Menu.lp(Menu.MATCH, Menu.WRAP));
        int engineSpeed = Prefs.speedEngineId(Prefs.transitionSpeed(this)); // 0 normal, 1 slow, 2 slower
        android.widget.GridLayout g = new android.widget.GridLayout(this);
        g.setColumnCount(2);
        int n = Prefs.TRANSITIONS.length;
        LinearLayout[] card = new LinearLayout[n];
        View[] tick = new View[n];
        Px.Txt[] name = new Px.Txt[n];
        Runnable show = () -> {
            List<String> cur = Prefs.transitionList(Prefs.transition(this));
            for (int i = 0; i < n; i++) {
                boolean on = cur.contains(Prefs.TRANSITIONS[i]);
                card[i].setBackground(Px.card(this, on));
                tick[i].setVisibility(on ? View.VISIBLE : View.INVISIBLE);
                name[i].set(Prefs.TRANSITION_TITLES[i].replace(" (hard cut)", ""), on ? "so" : "menu");
                card[i].setContentDescription(Prefs.TRANSITION_TITLES[i] + (on ? ", ticked" : ""));
            }
        };
        for (int i = 0; i < n; i++) {
            String id = Prefs.TRANSITIONS[i];
            LinearLayout c = m.col();
            c.setPadding(m.dp(4), m.dp(4), m.dp(4), m.dp(4));
            TransitionPreview pv = previews.get(id);
            if (pv == null) {
                pv = new TransitionPreview(this, id, engineSpeed);
                previews.put(id, pv);
            }
            FrameLayout pf = new FrameLayout(this);
            pf.addView(pv, new FrameLayout.LayoutParams(Menu.MATCH, Menu.WRAP));
            tick[i] = m.spr("tri", 2);
            pf.addView(tick[i], new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.TOP | Gravity.END));
            c.addView(pf, Menu.lp(Menu.MATCH, Menu.WRAP));
            LinearLayout lr = m.row();
            lr.setPadding(0, m.dp(4), 0, 0);
            name[i] = m.txt(Prefs.TRANSITION_TITLES[i].replace(" (hard cut)", ""), "menu", 1);
            lr.addView(name[i]);
            if (id.equals(Prefs.DEFAULT_TRANSITION)) {
                lr.addView(new View(this), new LinearLayout.LayoutParams(0, 1, 1f));
                lr.addView(m.txt("DEFAULT", "sc", 1));
            }
            c.addView(lr, Menu.lp(Menu.MATCH, m.dp(20)));
            c.setOnClickListener(v -> {
                List<String> l = new java.util.ArrayList<>(Prefs.transitionList(Prefs.transition(this)));
                if (l.contains(id)) {
                    if (l.size() == 1) {
                        m.toast("Keep at least one");
                        return;
                    }
                    l.remove(id);
                } else l.add(id);
                StringBuilder sb = new StringBuilder();
                for (String t : Prefs.TRANSITIONS) if (l.contains(t)) sb.append(sb.length() > 0 ? "," : "").append(t);
                put("transition", sb.toString());
                show.run();
            });
            card[i] = c;
            android.widget.GridLayout.LayoutParams p = new android.widget.GridLayout.LayoutParams(android.widget.GridLayout.spec(i / 2),
                    android.widget.GridLayout.spec(i % 2, 1f));
            p.width = 0;
            p.setMargins(m.dp(3), m.dp(3), m.dp(3), m.dp(3));
            g.addView(c, p);
        }
        show.run();
        b.addView(g, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        String[] sp = { "NORMAL", "SLOW", "SLOWER" }, sh = { "0.7 s", "1.3 s (default)", "2 s" };
        int speed = Math.max(0, Prefs.speedIndex(Prefs.transitionSpeed(this)));
        final LinearLayout[] sc = new LinearLayout[1];
        sc[0] = titled("SPEED", sh[speed] + " · the picture only, the level switches at once", m.seg(sp, speed, 1.5f, i -> {
            put("transitionSpeed", Prefs.SPEEDS[i]);
            hintOf(sc[0], sh[i] + " · the picture only, the level switches at once");
            int es = Prefs.speedEngineId(Prefs.SPEEDS[i]);
            for (TransitionPreview p : previews.values()) p.setSpeed(es);
        }));
        b.addView(sc[0]);
    }

    // ---------------------------------------------------------------- the classic menus (not in game: a save keeps its own mode)
    private void classic(LinearLayout b) {
        b.addView(m.sect("CLASSIC MENUS"));
        View t = m.toggleCard(null, "CLASSIC MENUS", "Extras can start the original 2011 Sega title and menus (slots 1-4)", Prefs.classicMenus(this),
                on -> put("classicMenus", on ? "true" : "false"));
        b.addView(t, Menu.lp(Menu.MATCH, Menu.WRAP));
        String[] titles = new String[Prefs.MODES.length];
        for (int i = 0; i < titles.length; i++) titles[i] = Prefs.MODE_TITLES[i];
        b.addView(titled("THEIR PLAY MODE", "The original menus' games use this; save slots keep their own",
                m.seg(titles, Prefs.modeIndex(Prefs.mode(this)), 1, i -> put("mode", Prefs.MODES[i]))));
    }

    // ---------------------------------------------------------------- Screen
    private void screen(LinearLayout b) {
        b.addView(m.sect("SCREEN"));
        LinearLayout c = m.col();
        View restart = m.actionCard("RESTART GAME NOW", "The orientation changes when the game restarts", () -> quit(true));
        final LinearLayout[] oc = new LinearLayout[1];
        c.addView(m.seg(new String[] { "PORTRAIT", "LANDSCAPE" }, Prefs.portrait(this) ? 0 : 1, 1.5f, i -> {
            put("orientation", i == 0 ? "portrait" : "landscape");
            hintOf(oc[0], i == 0 ? "4:3 game on top, controls below (default)" : "Wide game, controls on top of it");
            restart.setVisibility(inGame && Prefs.portrait(this) != startedPortrait ? View.VISIBLE : View.GONE);
        }));
        restart.setVisibility(inGame && Prefs.portrait(this) != startedPortrait ? View.VISIBLE : View.GONE);
        c.addView(restart, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        oc[0] = titled("ORIENTATION", Prefs.portrait(this) ? "4:3 game on top, controls below (default)" : "Wide game, controls on top of it", c);
        b.addView(oc[0]);
        View fs = m.toggleCard(null, "FULL SCREEN", "Hide the status and navigation bars", Prefs.fullscreen(this), on -> put("fullscreen", on ? "true" : "false"));
        fs.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(fs);
    }

    // ---------------------------------------------------------------- Controls
    private void controls(LinearLayout b) {
        b.addView(m.sect("CONTROLS"));
        String c = Prefs.controls(this);
        int ci = "on".equals(c) ? 1 : "off".equals(c) ? 2 : 0;
        String[] ch = { "Hidden while a gamepad is connected (default)", "Always shown", "Gamepad / keyboard only (the gear stays)" };
        final LinearLayout[] cc = new LinearLayout[1];
        cc[0] = titled("ON SCREEN", ch[ci], m.seg(new String[] { "AUTO", "ON", "OFF" }, ci, 1.5f, i -> {
            put("controls", i == 1 ? "on" : i == 2 ? "off" : "auto");
            hintOf(cc[0], ch[i]);
        }));
        b.addView(cc[0]);
        int[] ops = { 25, 50, 75, 100 };
        int op = Prefs.opacity(this), oi = 0;
        for (int i = 0; i < ops.length; i++) if (Math.abs(ops[i] - op) < Math.abs(ops[oi] - op)) oi = i;
        b.addView(titled("LANDSCAPE OPACITY", "How see-through the buttons are over the game in landscape",
                m.seg(new String[] { "25", "50", "75", "100" }, oi, 1.5f, i -> put("opacity", String.valueOf(ops[i])))));
        View h = m.toggleCard(null, "HAPTICS", "Vibrate on button press", Prefs.haptics(this), on -> put("haptics", on ? "true" : "false"));
        h.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(h);
        LinearLayout g = m.card();
        g.addView(m.txt("BUTTON GUIDE", "menu", 1.5f));
        g.addView(m.hint(BUTTON_HELP + "\nIn the menus B is back."), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        g.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(g);
    }

    // ---------------------------------------------------------------- Data
    private TextView dataStatus;

    private void data(LinearLayout b) {
        b.addView(m.sect("DATA"));
        LinearLayout c = m.card();
        LinearLayout r = m.row();
        dataStatus = m.bold("", Px.WHITE);
        dataStatus.setTextSize(15);
        updateData();
        r.addView(dataStatus, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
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
        progress.setVisibility(View.INVISIBLE);
        progress.setProgressTintList(android.content.res.ColorStateList.valueOf(Px.ORANGE));
        c.addView(progress, Menu.lpm(Menu.MATCH, m.dp(16), m.dp(6)));
        c.addView(m.hint("Game folder (saves, settings.ini, mods, videos):\n" + Prefs.gameDir(this).getAbsolutePath()), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(c, Menu.lp(Menu.MATCH, Menu.WRAP));
        if (inGame) {
            View q = m.actionCard("QUIT GAME", "Back to the title (the slot keeps its last save)", () -> quit(false));
            q.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
            b.addView(q);
        }
    }

    private void updateData() {
        File f = Prefs.dataFile(this);
        dataStatus.setText(importing ? (dataNote != null ? dataNote : "Copying…")
                : f.isFile() ? String.format(java.util.Locale.US, "Data.rsdk · %.0f MB", f.length() / 1048576.0) + (dataNote != null ? " · " + dataNote : "")
                : "Data.rsdk missing");
    }

    private void quit(boolean relaunch) {
        Prefs.set(this, "relaunch", relaunch ? "1" : "0");
        FrontHost.get().requestQuit();
        finish();
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ_PICK || res != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        importing = true;
        dataNote = "Copying\u2026";
        updateData();
        progress.setVisibility(View.VISIBLE);
        DataImporter.importAsync(this, uri, new DataImporter.Listener() {
            public void onProgress(int p) { progress.setProgress(p); }
            public void onDone(String err) {
                importing = false;
                progress.setVisibility(View.INVISIBLE);
                dataNote = err != null ? err : inGame ? "restart the game to use it" : "the menus are made again from it";
                updateData();
            }
        });
    }

    @Override
    public void onBackPressed() { finish(); }
}
