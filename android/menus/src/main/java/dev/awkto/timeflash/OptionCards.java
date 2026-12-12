package dev.awkto.timeflash;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Rect;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * The option cards shared by the settings page and the pause screen's Options page: Sound (soundtrack, jump sound and volume),
 * Game (spin dash, camera, zoom, fast forward, skip act end) and Time travel (the transitions as live previews, speed). Every
 * control changes itself in place; each value goes to Prefs at once, then {@code changed} runs (the pause screen applies it live).
 */
final class OptionCards {
    private final Activity a;
    private final Menu m;
    private final Runnable changed;
    private final Map<String, TransitionPreview> previews = new HashMap<>();

    OptionCards(Activity a, Menu m, Runnable changed) {
        this.a = a;
        this.m = m;
        this.changed = changed;
    }

    private void put(String key, String value) {
        Prefs.set(a, key, value);
        if (changed != null) changed.run();
    }

    /**
     * The transitions are only for a game that can travel in time: in game not for the slot's mode when it never uses them (the
     * one-period modes; Original plays the warp cutscene). Classic travels with the time posts, whose warps use the transition.
     */
    static boolean transitionsApplyInGame() {
        try {
            int em = FrontHost.get().controlMode() & 15; // engine mode: 0 original, 1 classic, 2 modern, 3 free, 4 rings, 5-8 one period
            return em >= 1 && em <= 4;
        } catch (UnsatisfiedLinkError e) {
            return true;
        }
    }

    /** a titled card; its hint line is the tag (a TextView) so it can be changed in place */
    LinearLayout titled(String title, String hint, View content) {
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

    static void hintOf(View card, String text) { ((TextView) card.getTag()).setText(text); }

    // ---------------------------------------------------------------- Sound
    void sound(LinearLayout b) {
        b.addView(m.sect("SOUND"));
        LinearLayout c = m.card();
        LinearLayout r = m.row();
        FrameLayout dj = new FrameLayout(a);
        dj.addView(new Px.Spr(a, new String[] { "st-egg0", "st-egg1" }, 2, 260), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        dj.addView(new Px.Spr(a, new String[] { "st-note0", "", "st-note0" }, 1, 500), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.TOP | Gravity.START));
        dj.addView(new Px.Spr(a, new String[] { "", "st-note1" }, 1, 500), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.TOP | Gravity.END));
        r.addView(dj, Menu.lp(m.dp(90), m.dp(84)));
        LinearLayout st = m.col();
        st.setPadding(m.dp(10), 0, 0, 0);
        st.addView(m.txt("SOUNDTRACK", "menu", 1.5f));
        LinearLayout jpus = m.row();
        FrameLayout[] bt = new FrameLayout[2];
        Px.Spr[] art = new Px.Spr[2];
        TextView hint = m.line("");
        Runnable show = () -> {
            boolean us = "us".equals(Prefs.soundtrack(a));
            for (int k = 0; k < 2; k++) {
                boolean on = (k == 1) == us;
                bt[k].setBackground(Px.box(a, on ? Color.argb(200, 64, 24, 0) : Color.argb(160, 10, 6, 48), on ? Px.ORANGE : Px.FRAME));
                art[k].set((k == 0 ? "st-jp" : "st-us") + (on ? "-hi" : ""));
                bt[k].setContentDescription((k == 0 ? "JP and EU" : "US") + " soundtrack" + (on ? ", selected" : ""));
            }
            hint.setText(us ? "The North American score; the Past is the same in both" : "The original JP / EU score (default)");
        };
        for (int k = 0; k < 2; k++) {
            bt[k] = new FrameLayout(a);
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
        jc.addView(m.seg(js, Prefs.jumpSoundEngineId(Prefs.jumpSound(a)), 1.5f, i -> put("jumpSound", Prefs.JUMP_SOUNDS[i])));
        LinearLayout vr = m.row();
        vr.setPadding(0, m.dp(10), 0, 0);
        View minus = m.spr("minus", 2), plus = m.spr("plus", 2);
        minus.setContentDescription("Quieter jump");
        plus.setContentDescription("Louder jump");
        VolBar bar = new VolBar(a, Prefs.jumpVolume(a) / 10);
        Px.Txt pct = m.txt("FULL", "sb", 1.5f);
        Runnable vol = () -> {
            int v = Prefs.JUMP_VOLUMES[Prefs.jumpVolumeIndex(Prefs.jumpVolume(a))];
            bar.setSteps(v / 10);
            pct.set(v == 100 ? "FULL" : String.valueOf(v), "sb");
        };
        minus.setOnClickListener(v -> {
            int vi = Prefs.jumpVolumeIndex(Prefs.jumpVolume(a));
            if (vi < Prefs.JUMP_VOLUMES.length - 1) put("jumpVolume", String.valueOf(Prefs.JUMP_VOLUMES[vi + 1]));
            vol.run();
        });
        plus.setOnClickListener(v -> {
            int vi = Prefs.jumpVolumeIndex(Prefs.jumpVolume(a));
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
    static final class VolBar extends View {
        private final Bitmap empty, full;
        private int steps;
        String what = "Jump volume";
        private final android.graphics.Paint p = Px.pixelPaint();

        VolBar(Activity a, int steps) {
            super(a);
            empty = CdArt.get(a, "vol-min");
            full = CdArt.get(a, "vol-full");
            setSteps(steps);
        }

        void setSteps(int s) {
            steps = s;
            setContentDescription(what + " " + s * 10 + " percent");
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
    void game(LinearLayout b) {
        b.addView(m.sect("GAME"));
        LinearLayout sd = m.row();
        LinearLayout[] card = new LinearLayout[2];
        Px.Spr[] icon = new Px.Spr[2], label = new Px.Spr[2];
        Runnable show = () -> {
            boolean cd = "classic".equals(Prefs.spindash(a));
            for (int k = 0; k < 2; k++) {
                boolean isCd = k == 0, on = isCd == cd;
                card[k].setBackground(Px.card(a, on));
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
            FrameLayout an = new FrameLayout(a);
            an.addView(Px.Spr.anim(a, isCd ? "sonic-ball" : "sonic-spindash", 1, isCd ? 300 : 400), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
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
        boolean mania = "mania".equals(Prefs.camera(a));
        LinearLayout cam = m.col();
        final LinearLayout[] camCard = new LinearLayout[1];
        cam.addView(m.seg(new String[] { "SONIC CD", "MANIA" }, mania ? 1 : 0, 1.5f, i -> {
            put("camera", i == 1 ? "mania" : "classic");
            hintOf(camCard[0], camHint());
        }));
        cam.addView(m.seg(new String[] { "DEFAULT", "ZOOM 1", "ZOOM 2" }, Prefs.zoom(a), 1.5f, i -> put("zoom", String.valueOf(i))), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        camCard[0] = titled("CAMERA", camHint(), cam);
        b.addView(camCard[0]);
        String[] ff = new String[Prefs.FF_SPEEDS.length];
        int fsel = 2;
        for (int i = 0; i < ff.length; i++) {
            ff[i] = Prefs.FF_SPEEDS[i] + "X";
            if (Prefs.FF_SPEEDS[i] == Prefs.ffSpeed(a)) fsel = i;
        }
        b.addView(titled("FAST FORWARD", "While you hold >> (gamepad RT / R2); the music keeps its tempo",
                m.seg(ff, fsel, 1.5f, i -> put("ffSpeed", String.valueOf(Prefs.FF_SPEEDS[i])))));
        View skip = m.toggleCard(null, "SKIP ACT END", "Start at the sign post, capsule or results: bonuses added", Prefs.skipActEnd(a),
                on -> put("skipActEnd", on ? "true" : "false"));
        skip.setLayoutParams(Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(skip);
    }

    private String camHint() {
        return "mania".equals(Prefs.camera(a)) ? "Mania: small jumps and drops do not move the camera" : "Zoom shows 1.25x or 1.5x more of the level (zones only)";
    }

    // ---------------------------------------------------------------- Time travel: the transitions, live
    void travel(LinearLayout b) {
        b.addView(m.sect("TIME TRAVEL"));
        b.addView(m.hint("Tick several: every trip picks one of them at random, never the same twice in a row."), Menu.lp(Menu.MATCH, Menu.WRAP));
        int engineSpeed = Prefs.speedEngineId(Prefs.transitionSpeed(a)); // 0 normal, 1 slow, 2 slower
        android.widget.GridLayout g = new android.widget.GridLayout(a);
        g.setColumnCount(2);
        int n = Prefs.TRANSITIONS.length;
        LinearLayout[] card = new LinearLayout[n];
        View[] tick = new View[n];
        Px.Txt[] name = new Px.Txt[n];
        Runnable show = () -> {
            List<String> cur = Prefs.transitionList(Prefs.transition(a));
            for (int i = 0; i < n; i++) {
                boolean on = cur.contains(Prefs.TRANSITIONS[i]);
                card[i].setBackground(Px.card(a, on));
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
                pv = new TransitionPreview(a, id, engineSpeed);
                previews.put(id, pv);
            }
            FrameLayout pf = new FrameLayout(a);
            pf.addView(pv, new FrameLayout.LayoutParams(Menu.MATCH, Menu.WRAP));
            tick[i] = m.spr("tri", 2);
            pf.addView(tick[i], new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.TOP | Gravity.END));
            c.addView(pf, Menu.lp(Menu.MATCH, Menu.WRAP));
            LinearLayout lr = m.row();
            lr.setPadding(0, m.dp(4), 0, 0);
            name[i] = m.txt(Prefs.TRANSITION_TITLES[i].replace(" (hard cut)", ""), "menu", 1);
            lr.addView(name[i]);
            if (id.equals(Prefs.DEFAULT_TRANSITION)) {
                lr.addView(new View(a), new LinearLayout.LayoutParams(0, 1, 1f));
                lr.addView(m.txt("DEFAULT", "sc", 1));
            }
            c.addView(lr, Menu.lp(Menu.MATCH, m.dp(20)));
            c.setOnClickListener(v -> {
                List<String> l = new java.util.ArrayList<>(Prefs.transitionList(Prefs.transition(a)));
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
        int speed = Math.max(0, Prefs.speedIndex(Prefs.transitionSpeed(a)));
        final LinearLayout[] sc = new LinearLayout[1];
        sc[0] = titled("SPEED", sh[speed] + " · the picture only, the level switches at once", m.seg(sp, speed, 1.5f, i -> {
            put("transitionSpeed", Prefs.SPEEDS[i]);
            hintOf(sc[0], sh[i] + " · the picture only, the level switches at once");
            int es = Prefs.speedEngineId(Prefs.SPEEDS[i]);
            for (TransitionPreview p : previews.values()) p.setSpeed(es);
        }));
        b.addView(sc[0]);
    }
}
