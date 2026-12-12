package dev.awkto.timeflash;

import android.app.Activity;
import android.graphics.Color;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * The pause screen, shown while the game's own pause menu is open in a zone (the host polls nativePauseInfo). Three pages in one
 * panel under the zone, act and period:
 * <ul>
 * <li>Pause: the time stones, this act's machine in the Past and the Metal Sonic hologram (the scripts' Transporter_Destroyed /
 * MetalSonic_Destroyed), then Resume / Restart / Map / Options / Sound / Exit as big buttons and the spin dash style;</li>
 * <li>Options: the settings page's Sound, Game and Time travel cards (OptionCards), applied live;</li>
 * <li>Sound: Music, Sound FX and Jump volume on the game's volume bar, and the jump sound, heard at once.</li>
 * </ul>
 * Back steps one page back; Back on Pause resumes. The pages change in place: the panel, the heading and the game stay, only the
 * page below the heading is swapped (no rebuild of what is on screen, no flicker). In portrait it takes the place of the controls
 * under the game; in landscape it sits on the left of the screen, next to the game's menu. The game's own art throughout.
 */
final class PauseOverlay extends FrameLayout {
    interface Actions {
        /** 0 continue, 1 restart, 2 exit (picked in the game's own pause menu) */
        void pick(int button);

        /** whether the level map can open here */
        boolean hasMap();

        void map();

        /** a setting changed (Prefs): apply it to the running game now */
        void apply();
    }

    static final int MAIN = 0, OPTIONS = 1, SOUND = 2;

    private final Activity a;
    private final Menu m;
    private final Actions act;
    private final OptionCards cards;
    private final ScrollView sc;
    private final LinearLayout head, info, grid;
    private final LinearLayout[] pages = new LinearLayout[3];
    private int[] shown;
    private int page = MAIN;
    private Boolean mapShown;

    PauseOverlay(Activity a, Actions act) {
        super(a);
        this.a = a;
        this.act = act;
        m = new Menu(a);
        cards = new OptionCards(a, m, act::apply);
        setBackgroundColor(Color.BLACK);
        setClickable(true); // the controls underneath get nothing while it is up
        setVisibility(GONE);
        sc = new ScrollView(a);
        LinearLayout b = m.col();
        b.setPadding(m.dp(14), m.dp(8), m.dp(14), m.dp(12));
        sc.addView(b);
        addView(sc, new LayoutParams(Menu.MATCH, Menu.MATCH));
        View rule = new View(a);
        rule.setBackgroundColor(Px.WHITE);
        addView(rule, new LayoutParams(Menu.MATCH, m.dp(3), Gravity.TOP));
        head = m.row();
        head.setMinimumHeight(m.dp(44));
        b.addView(head, Menu.lp(Menu.MATCH, Menu.WRAP));
        for (int i = 0; i < 3; i++) {
            pages[i] = m.col();
            pages[i].setVisibility(i == MAIN ? VISIBLE : GONE);
            b.addView(pages[i], Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(4)));
        }
        // Pause: the info (rebuilt when the act's state differs, i.e. when it opens), the buttons, the spin dash style
        info = m.col();
        pages[MAIN].addView(info, Menu.lp(Menu.MATCH, Menu.WRAP));
        grid = m.col();
        pages[MAIN].addView(grid, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(4)));
        pages[MAIN].addView(spindashRow(), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
    }

    /** info: nativePauseInfo (open, zone, act, period, stones, machine, hologram, state, button) */
    void update(int[] in) {
        boolean open = in[0] != 0;
        if (!open) {
            if (getVisibility() != GONE) setVisibility(GONE);
            shown = null;
            return;
        }
        if (getVisibility() != VISIBLE) {
            show(MAIN); // a new pause starts on the Pause page
            boolean map = act.hasMap();
            if (mapShown == null || mapShown != map) buildGrid(map);
            setVisibility(VISIBLE);
        }
        if (shown != null && same(shown, in)) return;
        shown = in.clone();
        buildInfo(in);
    }

    private static boolean same(int[] x, int[] y) {
        for (int i = 1; i <= 6; i++) if (x[i] != y[i]) return false;
        return true;
    }

    /** the settings page (gear) may have changed things: the shown page follows */
    void refresh() {
        showSpindash();
        if (page != MAIN && getVisibility() == VISIBLE) show(page);
    }

    int page() { return page; }

    /** Back: one page back; on Pause it resumes. False when the pause screen is not up. */
    boolean back() {
        if (getVisibility() != VISIBLE) return false;
        if (page != MAIN) show(MAIN);
        else act.pick(0);
        return true;
    }

    /** switches the page below the heading; Options and Sound are made afresh while still hidden (their values may have changed) */
    void show(int p) {
        if (p == OPTIONS) buildOptions();
        else if (p == SOUND) buildSound();
        else showSpindash();
        for (int i = 0; i < 3; i++) {
            int v = i == p ? VISIBLE : GONE;
            if (pages[i].getVisibility() != v) pages[i].setVisibility(v);
        }
        page = p;
        sc.scrollTo(0, 0);
    }

    // ---------------------------------------------------------------- the heading and the act's state
    private void buildInfo(int[] in) {
        int zone = Math.max(0, Math.min(ZonePics.ZONE_IDS.length - 1, in[1])), actNo = in[2], period = Math.max(0, Math.min(3, in[3])), stones = in[4];
        boolean machine = in[5] != 0, holo = in[6] != 0;
        head.removeAllViews(); // the game draws its own PAUSE heading: here the zone, the act and the period, as on the mockup
        head.addView(m.spr("zn-" + ZonePics.ZONE_IDS[zone] + "-hi", 1));
        head.addView(new View(a), Menu.lp(m.dp(8), 1));
        head.addView(m.spr("act-" + actNo, 1));
        if (period == 1 || period >= 2) {
            head.addView(new View(a), Menu.lp(m.dp(8), 1));
            head.addView(m.spr(period == 1 ? "sign-past" : "sign-future", 1));
        }
        if (period >= 2) {
            head.addView(new View(a), Menu.lp(m.dp(4), 1));
            head.addView(m.txt(period == 2 ? "GOOD" : "BAD", period == 2 ? "sc" : "so", 1));
        }
        head.setContentDescription("Paused: " + ZonePics.ZONE_NAMES[zone] + " act " + actNo + ", " + ZonePics.PERIOD_NAMES[period]);
        info.removeAllViews();
        // the time stones
        LinearLayout st = m.row();
        for (int i = 0; i < 7; i++) {
            Px.Spr s = m.spr("stone-" + i, 2);
            s.setAlpha(((stones >> i) & 1) != 0 ? 1f : 0.22f);
            st.addView(s, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        }
        st.setContentDescription(Integer.bitCount(stones) + " of 7 time stones");
        info.addView(st, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(4)));
        // the Past's machine and the Metal Sonic hologram (acts 1 and 2)
        LinearLayout mach = m.row();
        boolean a3 = actNo == 3;
        mach.addView(status(machine ? "gen-broken" : "gen-ok", 0.75f, "MACHINE", a3 ? "NONE IN ACT 3" : machine ? "DESTROYED" : "RUNNING", !a3 && machine),
                new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        LinearLayout.LayoutParams hp = new LinearLayout.LayoutParams(0, Menu.WRAP, 1f);
        hp.leftMargin = m.dp(8);
        mach.addView(status(holo ? "projector" : "metal-stand", holo ? 2f : 1f, "HOLOGRAM", a3 ? "NONE IN ACT 3" : holo ? "DESTROYED" : "STILL THERE", !a3 && holo), hp);
        info.addView(mach, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(10)));
    }

    private View status(String icon, float scale, String label, String value, boolean done) {
        LinearLayout c = m.row();
        c.setBackground(Px.card(a, false));
        c.setPadding(m.dp(6), m.dp(6), m.dp(6), m.dp(6));
        c.setMinimumHeight(m.dp(64));
        FrameLayout ic = new FrameLayout(a);
        ic.addView(m.spr(icon, scale), new LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        c.addView(ic, Menu.lp(m.dp(52), m.dp(48)));
        LinearLayout t = m.col();
        t.setPadding(m.dp(6), 0, 0, 0);
        t.addView(m.txt(label, "menu", 1));
        t.addView(m.txt(value, done ? "sc" : "so", 1), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(4)));
        c.addView(t, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        c.setContentDescription(label + ": " + value);
        return c;
    }

    // ---------------------------------------------------------------- Pause: the big buttons, two by two
    private void buildGrid(boolean map) {
        mapShown = map;
        grid.removeAllViews();
        java.util.List<View> l = new java.util.ArrayList<>();
        l.add(big(m.spr("p-continue", 2), "Resume", () -> act.pick(0)));
        l.add(big(m.spr("p-restart", 2), "Restart", () -> act.pick(1)));
        if (map) l.add(big(m.txt("MAP", "menu", 2), "Level map", act::map));
        l.add(big(m.txt("OPTIONS", "menu", 2), "Options", () -> show(OPTIONS)));
        l.add(big(m.txt("SOUND", "menu", 2), "Sound", () -> show(SOUND)));
        l.add(big(m.spr("p-exit", 2), "Exit", () -> act.pick(2)));
        LinearLayout row = null;
        for (int i = 0; i < l.size(); i++) {
            if (i % 2 == 0) {
                row = m.row();
                grid.addView(row, Menu.lpm(Menu.MATCH, Menu.WRAP, i == 0 ? 0 : m.dp(8)));
            }
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, m.dp(60), 1f);
            if (i % 2 == 1) p.leftMargin = m.dp(8);
            row.addView(l.get(i), p);
        }
        if (l.size() % 2 == 1) row.addView(new View(a), leftGap(new LinearLayout.LayoutParams(0, m.dp(60), 1f)));
    }

    private LinearLayout.LayoutParams leftGap(LinearLayout.LayoutParams p) {
        p.leftMargin = m.dp(8);
        return p;
    }

    private View big(View content, String desc, Runnable r) {
        FrameLayout f = new FrameLayout(a);
        f.setBackground(Px.card(a, false));
        f.addView(content, new LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        f.setContentDescription(desc);
        f.setOnClickListener(v -> r.run());
        return f;
    }

    private Px.Spr sdCd, sdS2;
    private View sdRow;

    private View spindashRow() {
        LinearLayout r = m.row();
        r.setBackground(Px.card(a, false));
        r.setPadding(m.dp(10), m.dp(6), m.dp(10), m.dp(6));
        r.setMinimumHeight(m.dp(52));
        r.addView(m.txt("SPIN DASH", "menu", 1.5f));
        r.addView(new View(a), new LinearLayout.LayoutParams(0, 1, 1f));
        sdCd = m.spr("sd-cd", 1);
        sdS2 = m.spr("sd-s2", 1);
        r.addView(sdCd);
        r.addView(new View(a), Menu.lp(m.dp(6), 1));
        r.addView(sdS2);
        r.setOnClickListener(v -> {
            Prefs.set(a, "spindash", "classic".equals(Prefs.spindash(a)) ? "modern" : "classic");
            act.apply();
            showSpindash();
        });
        sdRow = r;
        showSpindash();
        return r;
    }

    private void showSpindash() {
        if (sdCd == null) return;
        boolean cd = "classic".equals(Prefs.spindash(a));
        sdCd.set(cd ? "sd-cd-hi" : "sd-cd");
        sdS2.set(cd ? "sd-s2" : "sd-s2-hi");
        sdRow.setContentDescription("Spin dash, now " + (cd ? "Sega CD" : "Sonic 2 style"));
    }

    // ---------------------------------------------------------------- Options and Sound
    /** a sub-page's heading: the game's Back button (one page back) and the page's name */
    private View sub(String title) {
        LinearLayout r = m.row();
        r.setMinimumHeight(m.dp(52));
        FrameLayout bb = new FrameLayout(a);
        bb.addView(m.spr("back", 1.5f), new LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER_VERTICAL));
        bb.setMinimumWidth(m.dp(64));
        bb.setContentDescription("Back to the pause menu");
        bb.setOnClickListener(v -> show(MAIN));
        r.addView(bb, Menu.lp(Menu.WRAP, m.dp(48)));
        LinearLayout.LayoutParams tp = Menu.lp(Menu.WRAP, Menu.WRAP);
        tp.leftMargin = m.dp(12);
        r.addView(m.txt(title, "card", 1), tp);
        return r;
    }

    private void buildOptions() {
        LinearLayout p = pages[OPTIONS];
        p.removeAllViews();
        p.addView(sub("OPTIONS"), Menu.lp(Menu.MATCH, Menu.WRAP));
        cards.sound(p);
        cards.game(p);
        if (OptionCards.transitionsApplyInGame()) cards.travel(p);
    }

    private void buildSound() {
        LinearLayout p = pages[SOUND];
        p.removeAllViews();
        p.addView(sub("SOUND"), Menu.lpm(Menu.MATCH, Menu.WRAP, 0));
        p.addView(volRow("MUSIC", "Music volume", () -> Prefs.musicVolume(a) / 10, d -> {
            Prefs.set(a, "musicVolume", String.valueOf(Math.max(0, Math.min(10, Prefs.musicVolume(a) / 10 + d)) * 10));
            act.apply();
        }), Menu.lp(Menu.MATCH, Menu.WRAP));
        p.addView(volRow("SOUND FX", "Sound effects volume", () -> Prefs.sfxVolume(a) / 10, d -> {
            Prefs.set(a, "sfxVolume", String.valueOf(Math.max(0, Math.min(10, Prefs.sfxVolume(a) / 10 + d)) * 10));
            act.apply();
        }), Menu.lp(Menu.MATCH, Menu.WRAP));
        // the jump: 20 / 50 / 100 percent of the sound effects (Prefs.JUMP_VOLUMES runs loud to quiet)
        p.addView(volRow("JUMP", "Jump volume", () -> Prefs.JUMP_VOLUMES[Prefs.jumpVolumeIndex(Prefs.jumpVolume(a))] / 10, d -> {
            int vi = Prefs.jumpVolumeIndex(Prefs.jumpVolume(a)) - d;
            vi = Math.max(0, Math.min(Prefs.JUMP_VOLUMES.length - 1, vi));
            Prefs.set(a, "jumpVolume", String.valueOf(Prefs.JUMP_VOLUMES[vi]));
            act.apply();
        }), Menu.lp(Menu.MATCH, Menu.WRAP));
        View js = m.txt("JUMP SOUND", "menu", 1.5f);
        p.addView(js, Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(12)));
        p.addView(m.seg(new String[] { "SONIC CD", "SONIC 3", "HYBRID" }, Prefs.jumpSoundEngineId(Prefs.jumpSound(a)), 1.5f, i -> {
            Prefs.set(a, "jumpSound", Prefs.JUMP_SOUNDS[i]);
            act.apply();
        }), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        TextView h = m.hint("Changes are heard at once; the game stays paused.");
        p.addView(h, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(10)));
    }

    interface Steps { int get(); }

    interface Step { void by(int d); }

    /** a volume: its name, then - / the game's volume bar / + ; the bar changes in place */
    private View volRow(String label, String desc, Steps cur, Step step) {
        LinearLayout r = m.row();
        r.setMinimumHeight(m.dp(52));
        r.addView(m.txt(label, "menu", 1.5f));
        r.addView(new View(a), new LinearLayout.LayoutParams(0, 1, 1f));
        View minus = m.spr("minus", 2), plus = m.spr("plus", 2);
        minus.setContentDescription(desc + " down");
        plus.setContentDescription(desc + " up");
        OptionCards.VolBar bar = new OptionCards.VolBar(a, cur.get());
        bar.what = desc;
        bar.setSteps(cur.get());
        minus.setOnClickListener(v -> {
            step.by(-1);
            bar.setSteps(cur.get());
        });
        plus.setOnClickListener(v -> {
            step.by(1);
            bar.setSteps(cur.get());
        });
        r.addView(minus, Menu.lp(m.dp(44), m.dp(44)));
        r.addView(bar, Menu.lp(Menu.WRAP, Menu.WRAP));
        r.addView(plus, Menu.lp(m.dp(44), m.dp(44)));
        return r;
    }
}
