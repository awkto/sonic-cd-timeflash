package dev.awkto.timeflash;

import android.app.Activity;
import android.graphics.Color;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;

/**
 * The app's pause screen, shown while the game's own pause menu is open in a zone (GameActivity polls nativePauseInfo): zone, act
 * and period, the time stones, whether this act's machine in the Past and the Metal Sonic hologram are destroyed (the scripts'
 * Transporter_Destroyed / MetalSonic_Destroyed, read by the engine, TFPause.cpp), then Resume / Restart / Exit (picked in the
 * game's own menu, nativePauseSelect), the level map, the options and the spin dash style. In portrait it takes the place of the
 * controls under the game; in landscape it sits on the left of the screen, next to the game's menu. The game's own art throughout.
 */
final class PauseOverlay extends FrameLayout {
    interface Actions {
        void pick(int button); // 0 continue, 1 restart, 2 exit

        void map();

        void options();

        void spindash();
    }

    private final Activity a;
    private final Menu m;
    private final Actions act;
    private int[] shown;
    private int cursor;
    private final View[] cursors = new View[6];

    PauseOverlay(Activity a, Actions act) {
        super(a);
        this.a = a;
        this.act = act;
        m = new Menu(a);
        setBackgroundColor(Color.BLACK);
        setClickable(true); // the controls underneath get nothing while it is up
        setVisibility(GONE);
    }

    /** info: GameActivity.nativePauseInfo (open, zone, act, period, stones, machine, hologram, state, button) */
    void update(int[] info) {
        boolean open = info[0] != 0;
        if (!open) {
            if (getVisibility() != GONE) setVisibility(GONE);
            shown = null;
            return;
        }
        if (getVisibility() != VISIBLE) {
            setVisibility(VISIBLE);
            cursor = 0;
        }
        if (shown != null && same(shown, info)) return;
        shown = info.clone();
        build(info);
    }

    private static boolean same(int[] x, int[] y) {
        for (int i = 1; i <= 6; i++) if (x[i] != y[i]) return false;
        return true;
    }

    /** the settings may have changed the spin dash style: only that row changes (in place) */
    void refresh() { showSpindash(); }

    private Px.Spr sdCd, sdS2;
    private Px.Txt sdName;
    private View sdRow;

    private void showSpindash() {
        if (sdCd == null) return;
        boolean cd = "classic".equals(Prefs.spindash(a));
        sdCd.set(cd ? "sd-cd-hi" : "sd-cd");
        sdS2.set(cd ? "sd-s2" : "sd-s2-hi");
        sdName.set(cd ? "SEGA CD" : "SONIC 2", "so");
        sdRow.setContentDescription("Spin dash, now " + (cd ? "Sega CD" : "Sonic 2 style"));
    }

    private void build(int[] info) {
        int zone = info[1], actNo = info[2], period = info[3], stones = info[4];
        boolean machine = info[5] != 0, holo = info[6] != 0;
        removeAllViews();
        ScrollView sc = new ScrollView(a);
        LinearLayout b = m.col();
        b.setPadding(m.dp(14), m.dp(8), m.dp(14), m.dp(12));
        sc.addView(b);
        addView(sc, new LayoutParams(Menu.MATCH, Menu.MATCH));
        View rule = new View(a);
        rule.setBackgroundColor(Px.WHITE);
        addView(rule, new LayoutParams(Menu.MATCH, m.dp(3), Gravity.TOP));
        // zone, act, period
        LinearLayout head = m.row();
        head.addView(m.spr("p-heading", 1.5f));
        head.addView(new View(a), new LinearLayout.LayoutParams(0, 1, 1f));
        head.addView(m.spr("act-" + actNo, 1));
        b.addView(head, Menu.lp(Menu.MATCH, Menu.WRAP));
        LinearLayout where = m.row();
        where.addView(m.spr("zn-" + ZonePics.ZONE_IDS[zone] + "-hi", 1));
        View gap = new View(a);
        where.addView(gap, Menu.lp(m.dp(8), 1));
        if (period == 1) where.addView(m.spr("sign-past", 1));
        else if (period >= 2) where.addView(m.spr("sign-future", 1));
        where.addView(new View(a), Menu.lp(m.dp(4), 1));
        where.addView(m.txt(period == 2 ? "GOOD" : period == 3 ? "BAD" : ZonePics.PERIOD_NAMES[period], period == 2 ? "sc" : period == 3 ? "so" : "sb", 1));
        where.setContentDescription(ZonePics.ZONE_NAMES[zone] + " act " + actNo + ", " + ZonePics.PERIOD_NAMES[period]);
        b.addView(where, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(4)));
        // the time stones
        LinearLayout st = m.row();
        for (int i = 0; i < 7; i++) {
            Px.Spr s = m.spr("stone-" + i, 2);
            s.setAlpha(((stones >> i) & 1) != 0 ? 1f : 0.22f);
            st.addView(s, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        }
        st.setContentDescription(Integer.bitCount(stones) + " of 7 time stones");
        b.addView(st, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        // the Past's machine and the Metal Sonic hologram (acts 1 and 2)
        LinearLayout mach = m.row();
        boolean a3 = actNo == 3;
        mach.addView(status(machine ? "gen-broken" : "gen-ok", 0.75f, "MACHINE", a3 ? "NONE IN ACT 3" : machine ? "DESTROYED" : "RUNNING", !a3 && machine),
                new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        LinearLayout.LayoutParams hp = new LinearLayout.LayoutParams(0, Menu.WRAP, 1f);
        hp.leftMargin = m.dp(8);
        mach.addView(status(holo ? "projector" : "metal-stand", holo ? 2f : 1f, "HOLOGRAM", a3 ? "NONE IN ACT 3" : holo ? "DESTROYED" : "STILL THERE", !a3 && holo), hp);
        b.addView(mach, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(10)));
        // the choices; the game's own tiny Sonic is the cursor
        b.addView(item(0, m.spr("p-continue", 2), "Resume", () -> act.pick(0)), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        b.addView(item(1, m.spr("p-restart", 2), "Restart", () -> act.pick(1)), Menu.lp(Menu.MATCH, Menu.WRAP));
        b.addView(item(2, m.txt("LEVEL MAP", "menu", 1.5f), "Level map", act::map), Menu.lp(Menu.MATCH, Menu.WRAP));
        b.addView(item(3, m.txt("OPTIONS", "menu", 1.5f), "Options", act::options), Menu.lp(Menu.MATCH, Menu.WRAP));
        LinearLayout sd = m.row();
        sd.addView(m.txt("SPIN DASH", "menu", 1.5f));
        sd.addView(new View(a), new LinearLayout.LayoutParams(0, 1, 1f));
        sdCd = m.spr("sd-cd", 0.75f);
        sdS2 = m.spr("sd-s2", 0.75f);
        sdName = m.txt("SONIC 2", "so", 1);
        sd.addView(sdCd);
        sd.addView(sdS2);
        sd.addView(sdName);
        sdRow = item(4, sd, "Spin dash", () -> {
            act.spindash();
            showSpindash();
        });
        b.addView(sdRow, Menu.lp(Menu.MATCH, Menu.WRAP));
        showSpindash();
        b.addView(item(5, m.spr("p-exit", 2), "Exit", () -> act.pick(2)), Menu.lp(Menu.MATCH, Menu.WRAP));
    }

    private View status(String icon, float scale, String label, String value, boolean done) {
        LinearLayout c = m.row();
        c.setBackground(Px.card(a, false));
        c.setPadding(m.dp(6), m.dp(6), m.dp(6), m.dp(6));
        c.setMinimumHeight(m.dp(60));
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

    private View item(int i, View content, String desc, Runnable r) {
        LinearLayout row = m.row();
        row.setMinimumHeight(m.dp(48));
        FrameLayout cur = new FrameLayout(a);
        Px.Spr son = new Px.Spr(a, new String[] { "p-sonic0", "p-sonic1", "p-sonic0", "p-sonic2" }, 2, 260);
        son.setVisibility(i == cursor ? VISIBLE : INVISIBLE);
        cur.addView(son, new LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        row.addView(cur, Menu.lp(m.dp(40), m.dp(48)));
        row.addView(content, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        row.setContentDescription(desc);
        cursors[i] = son;
        row.setOnClickListener(v -> {
            cursor = i;
            for (int k = 0; k < cursors.length; k++) if (cursors[k] != null) cursors[k].setVisibility(k == i ? VISIBLE : INVISIBLE);
            r.run();
        });
        return row;
    }
}
