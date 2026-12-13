package dev.awkto.timeflash;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.util.ArrayDeque;
import java.util.List;

/**
 * Launcher and the app's own menus, in the look of Sonic CD (2011) itself: every sprite, letter and picture is the game's own art,
 * cut at runtime out of the player's Data.rsdk (CdArt) or captured from the player's own game (ZonePics); nothing of the game is
 * in the app. Screens: the title, the main menu (Continue), the save select (8 slots), new game (character, play mode, rules), the
 * level select, extras (videos, level map, credits, the original intro and menus). Options are SettingsActivity.
 *
 * The game never shows a menu of its own here: the engine runs in its native front mode ([TimeFlash] NativeFront, written by
 * GameFiles) and starts exactly what this screen picked ([TimeFlash] NativeStart: continue / new game / level select in a slot,
 * the original intro, a video, or the classic menus). Where the game would go back to its title (the pause menu's Exit, game over,
 * the end of the credits) the engine quits, the game activity closes and this screen shows again with fresh slot cards.
 * Slots are read and changed by SaveSlots (the same files and rules as the engine's front end). Without data it first asks once
 * for Data.rsdk.
 */
public class FrontActivity extends Activity {
    private static final int REQ_PICK = 1;
    static final String EXTRA_START = "nativeStart";
    static final String EXTRA_OPEN_MAP = "openMap";

    /** chip colours of the play modes, by Prefs.MODES order (the engine front end's ModeColor) */
    static final int[] MODE_COLORS = { Color.rgb(240, 192, 48), Color.rgb(107, 226, 154), Color.rgb(90, 160, 255), Color.rgb(200, 156, 255),
                                       Color.rgb(77, 224, 216), Color.rgb(217, 176, 106), Color.rgb(232, 236, 255), Color.rgb(255, 107, 107),
                                       Color.rgb(242, 160, 123) };
    /** the stage select font each mode's pill is written in (blue, orange, cyan) */
    private static final String[] MODE_FONTS = { "so", "sc", "sb", "sb", "sc", "so", "sb", "so", "so" };
    /** the one-period modes and their period (0 Present, 1 Past, 2 Good Future, 3 Bad Future) */
    private static final String[] PERIOD_MODES = { "future", "past", "present", "badfuture" };
    private static final int[] PERIOD_OF = { 2, 1, 0, 3 };
    private static final String[] TRAVEL_MODES = { "rings", "free", "modern", "classic", "original" };

    private FrameLayout root, host;
    private Menu m;
    private final ArrayDeque<String> stack = new ArrayDeque<>();
    private String screen = "title";
    private SaveSlots saves;
    private int sel = 1; // the slot picked on the save select
    // new game / change mode
    private boolean ngEdit;
    private int ngSlot = 1;
    private String ngChar = "sonic", ngMode = "rings";
    private boolean ngNoBoss;
    // level select
    private int lvSlot = 1, lvZone = 0, lvAct = 1, lvPeriod = 0;
    private String lvNewMode; // a new game (Free) picks its first act here; null = a used slot
    private boolean lvNoBoss;
    // first start: data import
    private TextView status, pick;
    private ProgressBar progress;

    @Override
    protected void onResume() {
        super.onResume();
        try { // recents entry: the host's label and icon
            android.graphics.drawable.Drawable ic = FrontHost.get().appIcon(this);
            Bitmap bm = Bitmap.createBitmap(192, 192, Bitmap.Config.ARGB_8888);
            ic.setBounds(0, 0, 192, 192);
            ic.draw(new android.graphics.Canvas(bm));
            setTaskDescription(new ActivityManager.TaskDescription(String.valueOf(FrontHost.get().appLabel(this)), bm));
        } catch (Throwable ignored) {}
        if (progress != null && progress.getVisibility() == View.VISIBLE) return; // an import is running
        // "Restart game now" on the in-game settings page: the game process ended, start the same game again
        if ("1".equals(Prefs.get(this, "relaunch", "0"))) {
            Prefs.set(this, "relaunch", "0");
            String again = Prefs.get(this, "lastStart", "");
            if (Prefs.hasData(this) && !again.isEmpty()) {
                play(again);
                return;
            }
        }
        start();
    }

    private void start() {
        if (!Prefs.hasData(this)) {
            showImport();
            return;
        }
        if (host != null && host.isAttachedToWindow() && CdArt.ready(this)) {
            // back from the options or a game: the same backdrop, the page shown again with fresh slot data
            show(screen);
            return;
        }
        if (!CdArt.ready(this)) {
            // the menus' art is cut from Data.rsdk once (and again after a new Data.rsdk)
            showPlain("Preparing the menus from your Data.rsdk…");
            new Thread(() -> {
                boolean ok = CdArt.extract(this);
                runOnUiThread(() -> {
                    if (ok) build();
                    else showPlain("Could not read the menu art from Data.rsdk. Is it the Sonic CD (2011) one? Settings > Data can import it again.");
                });
            }, "cdart").start();
            return;
        }
        build();
    }

    private void build() {
        m = new Menu(this);
        root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);
        root.addView(new Px.Backdrop(this), new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        host = new FrameLayout(this);
        root.addView(host, new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        Menu.fitSystemBars(root, host); // the backdrop stays full screen, the pages (and their footers) clear the system bars
        setContentView(root);
        show(screen);
    }

    private void go(String s) {
        stack.push(screen);
        show(s);
    }

    @Override
    public void onBackPressed() {
        if (host != null && host.getChildCount() > 1) { // a dialog
            host.removeViewAt(host.getChildCount() - 1);
            return;
        }
        if (host == null || "title".equals(screen)) {
            super.onBackPressed();
            return;
        }
        if ("main".equals(screen) || stack.isEmpty()) {
            show("title");
            return;
        }
        show(stack.pop());
    }

    private void back() { onBackPressed(); }

    private void show(String s) {
        screen = s;
        saves = SaveSlots.read(Prefs.gameDir(this));
        host.removeAllViews();
        View v;
        switch (s) {
            case "main": v = mainMenu(); break;
            case "saves": v = saveSelect(); break;
            case "newgame": v = newGame(); break;
            case "levels": v = levelSelect(); break;
            case "extras": v = extras(); break;
            case "credits": v = credits(); break;
            default: v = title(); break;
        }
        host.addView(v, new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
    }

    // ================================================================ title
    private View title() {
        FrameLayout f = new FrameLayout(this);
        TitleView t = new TitleView(this);
        f.addView(t, new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        TextView v = m.hint("v" + FrontHost.get().versionName());
        v.setTextColor(0x998890D0);
        f.addView(v, new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL));
        ((FrameLayout.LayoutParams) v.getLayoutParams()).bottomMargin = m.dp(10);
        t.setOnClickListener(x -> go("main"));
        return f;
    }

    // ================================================================ main menu
    private View mainMenu() {
        Menu.Screen s = m.screen(m.spr("h-main", 2), null, () -> show("title"));
        stack.clear();
        LinearLayout b = s.body;
        SaveSlots.Slot last = saves.lastSlot >= 1 ? saves.slot(saves.lastSlot) : null;
        if (last != null && last.used) {
            LinearLayout c = m.row();
            c.setBackground(Px.card(this, false));
            c.setPadding(m.dp(8), m.dp(8), m.dp(8), m.dp(8));
            c.addView(picture(last.zone < 0 ? 6 : last.zone, Math.max(1, last.act), slotPeriod(last), 120, 80), Menu.lp(m.dp(120), m.dp(80)));
            LinearLayout info = m.col();
            info.setPadding(m.dp(10), 0, 0, 0);
            info.addView(m.txt("CONTINUE", "so", 2), Menu.lp(Menu.WRAP, Menu.WRAP));
            if (last.zone >= 0) info.addView(m.spr("zn-" + ZonePics.ZONE_IDS[last.zone] + "-hi", 1), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(4)));
            LinearLayout pr = m.row();
            pr.addView(m.txt(last.zone < 0 ? "GAME CLEAR" : "ACT " + last.act, "menu", 1), Menu.lp(Menu.WRAP, Menu.WRAP));
            pr.addView(gap(6));
            pr.addView(modePill(last.mode));
            if (last.noBoss) {
                pr.addView(gap(4));
                pr.addView(noBossPill());
            }
            info.addView(pr, Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(6)));
            c.addView(info, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
            c.setContentDescription("Continue slot " + last.index);
            c.setOnClickListener(v -> play("continue " + last.index));
            b.addView(c, Menu.lp(Menu.MATCH, Menu.WRAP));
        }
        LinearLayout list = m.col();
        list.setPadding(0, m.dp(10), 0, 0);
        list.addView(m.menuButton("startgame", true, () -> go("saves")));
        list.addView(m.menuButton("stagesel", false, () -> {
            SaveSlots.Slot l = last;
            if (l != null && l.used && ("free".equals(l.mode) || l.completed)) openLevels(l.index, null);
            else {
                m.toast("The level select opens for Free slots and finished games. Pick a slot:");
                go("saves");
            }
        }));
        list.addView(m.menuButton("settings", false, () -> startActivity(FrontHost.get().settings(this, false))));
        list.addView(m.menuButton("extras", false, () -> go("extras")));
        list.addView(m.menuButton("exit", false, this::finish));
        b.addView(list, Menu.lp(Menu.WRAP, Menu.WRAP));
        s.footRight.addView(m.txt("TIMEFLASH " + FrontHost.get().versionName(), "sb", 1));
        // Sonic & Amy in the corner, behind the menu (Menu/SonicAmy.gif)
        FrameLayout g = new FrameLayout(this);
        Px.Spr amy = m.spr("sonic-amy", 1);
        amy.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        FrameLayout.LayoutParams ap = new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.BOTTOM | Gravity.END);
        ap.bottomMargin = m.dp(66);
        ap.rightMargin = -m.dp(40);
        g.addView(amy, ap);
        g.addView(s.root, new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        return g;
    }

    private View gap(int dp) { View v = new View(this); v.setLayoutParams(Menu.lp(m.dp(dp), 1)); return v; }

    // ================================================================ pictures and pills
    /** a zone in a period: the player's own capture, framed on Sonic, else the zone's time attack picture */
    private View picture(int zone, int act, int period, int wDp, int hDp) {
        Bitmap b = ZonePics.picture(this, zone, act, period);
        Px.Pic p = b != null ? new Px.Pic(this, b, 0f, ZonePics.focusY(zone)) : new Px.Pic(this, CdArt.get(this, "ta-" + ZonePics.ZONE_IDS[zone]), 0.5f, 0.45f);
        p.setContentDescription(ZonePics.ZONE_NAMES[zone] + ", " + ZonePics.PERIOD_NAMES[period]);
        return p;
    }

    /** the time period's sign: the HUD's Past / Future plates (Display.gif), GOOD / BAD next to the Future one */
    private View periodSign(int period) {
        LinearLayout r = m.row();
        if (period == 1) r.addView(m.spr("sign-past", 1));
        else if (period >= 2) {
            r.addView(m.spr("sign-future", 1));
            r.addView(gap(3));
            r.addView(m.txt(period == 2 ? "GOOD" : "BAD", period == 2 ? "sc" : "so", 1));
        } else r.addView(m.txt("PRESENT", "sb", 1));
        return r;
    }

    private View modePill(String mode) {
        int i = mode == null ? -1 : Prefs.modeIndexOrNeg(mode);
        if (i < 0) return m.pill("NOT SET", Px.DIM, "sb");
        return m.pill(Prefs.MODE_TITLES[i], MODE_COLORS[i], MODE_FONTS[i]);
    }

    private View noBossPill() { return m.pill("NO ACT 3", Color.rgb(255, 107, 107), "so"); }

    private View stones(int bits, float scale) {
        LinearLayout r = m.row();
        for (int i = 0; i < 7; i++) {
            Px.Spr s = m.spr(((bits >> i) & 1) != 0 ? "ts-" + i : "ts-off", scale);
            LinearLayout.LayoutParams p = Menu.lp(Menu.WRAP, Menu.WRAP);
            p.rightMargin = m.dp(3);
            r.addView(s, p);
        }
        int n = Integer.bitCount(bits & 0x7F);
        r.setContentDescription(n + " of 7 time stones");
        return r;
    }

    // ================================================================ save select
    /** something on a page that shows whether it is the picked one; changed in place */
    private interface Pickable { void set(boolean on); }

    private final Pickable[] slotPick = new Pickable[SaveSlots.SLOTS + 1];
    private final View[] slotView = new View[SaveSlots.SLOTS + 1];
    private FrameLayout barPlay, barLevel, barMode, barDel;
    private Px.Txt barPlayTxt, slotFoot;

    private View saveSelect() {
        Menu.Screen s = m.screen(m.spr("h-save", 2), null, this::back);
        LinearLayout list = s.body;
        for (int i = 1; i <= SaveSlots.SLOTS; i++) {
            SaveSlots.Slot sl = saves.slot(i);
            LinearLayout.LayoutParams p = Menu.lp(Menu.MATCH, Menu.WRAP);
            if (i > 1) p.topMargin = m.dp(10);
            list.addView(slotCard(sl), p);
        }
        list.addView(m.hint("Each slot keeps its own play mode and rules. Tap a slot to pick it, tap it again to play."), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(12)));
        // the slot bar: play / new, level select, mode and rules, delete (they act on the picked slot)
        LinearLayout bar = m.row();
        barPlayTxt = m.txt("PLAY", "so", 1.5f);
        barPlay = barBox(barPlayTxt, "Play", () -> playSlot(saves.slot(sel)));
        barLevel = barBox(m.txt("LEVEL", "sb", 1.5f), "Level select", () -> openLevels(sel, null));
        barMode = barBox(m.txt("MODE", "sb", 1.5f), "Mode and rules", () -> openNewGame(sel, true));
        barDel = barBox(m.spr("b-delete", 1), "Delete", () -> askDelete(saves.slot(sel)));
        bar.addView(barPlay, new LinearLayout.LayoutParams(0, m.dp(48), 1f));
        bar.addView(barLevel, barLp());
        bar.addView(barMode, barLp());
        bar.addView(barDel, barLp());
        LinearLayout foot = (LinearLayout) s.footRight.getParent();
        LinearLayout wrap = m.col();
        wrap.setBackgroundColor(Color.BLACK);
        wrap.setPadding(m.dp(16), m.dp(8), m.dp(16), 0);
        wrap.addView(bar, Menu.lp(Menu.MATCH, Menu.WRAP));
        s.root.addView(wrap, s.root.indexOfChild(foot));
        slotFoot = m.txt("SLOT " + sel, "sb", 1);
        s.footRight.addView(slotFoot);
        pickSlot(sel);
        return s.root;
    }

    /** the picked slot changes in place: the cards' frames and names, the bar, the footer; nothing is rebuilt */
    private void pickSlot(int n) {
        sel = n;
        for (int i = 1; i <= SaveSlots.SLOTS; i++) if (slotPick[i] != null) slotPick[i].set(i == n);
        SaveSlots.Slot cur = saves.slot(n);
        boolean used = cur.used, levelOk = used && ("free".equals(cur.mode) || cur.completed);
        barPlayTxt.set(used ? "PLAY" : "NEW", "so");
        barPlay.setContentDescription(used ? "Play slot " + n : "New game in slot " + n);
        barOn(barLevel, levelOk);
        barOn(barMode, used);
        barOn(barDel, used);
        slotFoot.set("SLOT " + n, "sb");
    }

    private LinearLayout.LayoutParams barLp() {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, m.dp(48), 1f);
        p.leftMargin = m.dp(6);
        return p;
    }

    private FrameLayout barBox(View content, String desc, Runnable r) {
        FrameLayout f = new FrameLayout(this);
        f.setBackground(Px.box(this, Color.rgb(10, 6, 48), Px.FRAME));
        f.addView(content, new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        f.setContentDescription(desc);
        f.setOnClickListener(v -> r.run());
        return f;
    }

    private static void barOn(View v, boolean on) {
        v.setAlpha(on ? 1f : 0.35f);
        v.setEnabled(on);
    }

    private View slotCard(SaveSlots.Slot s) {
        LinearLayout c = m.row();
        c.setGravity(Gravity.TOP);
        c.setPadding(m.dp(8), m.dp(8), m.dp(8), m.dp(8));
        c.setMinimumHeight(m.dp(116));
        FrameLayout pic = new FrameLayout(this);
        pic.setBackgroundColor(Color.BLACK);
        View num;
        if (s.index <= 4) num = m.spr("gear-" + s.index, 1);
        else {
            FrameLayout g = new FrameLayout(this);
            g.addView(m.spr("gear", 1), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP));
            g.addView(m.txt(String.valueOf(s.index), "menu", 1), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
            num = g;
        }
        LinearLayout meta = m.col();
        meta.setPadding(m.dp(10), 0, 0, 0);
        LinearLayout top = m.row();
        top.addView(num, Menu.lp(Menu.WRAP, Menu.WRAP));
        Pickable look;
        if (!s.used) {
            LinearLayout ng = m.col();
            ng.setGravity(Gravity.CENTER);
            ng.addView(m.spr("gear", 1.5f), Menu.lp(Menu.WRAP, Menu.WRAP));
            Px.Spr lbl = m.spr("l-newgame", 1);
            ng.addView(lbl, Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(6)));
            pic.addView(ng, new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
            top.addView(gap(6));
            top.addView(m.txt("NO SAVE", "sb", 1));
            meta.addView(top, Menu.lp(Menu.WRAP, Menu.WRAP));
            meta.addView(m.hint("Tap again to start a new game here"), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(6)));
            c.setContentDescription("Slot " + s.index + ", empty");
            look = on -> lbl.set(on ? "l-newgame-hi" : "l-newgame");
        } else {
            int zone = s.zone < 0 ? 6 : s.zone, act = s.zone < 0 ? 3 : s.act, period = slotPeriod(s);
            pic.addView(picture(zone, act, period, 132, 99), new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
            FrameLayout.LayoutParams sp = new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.TOP | Gravity.START);
            sp.leftMargin = sp.topMargin = m.dp(3);
            pic.addView(periodSign(period), sp);
            FrameLayout.LayoutParams ap = new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.BOTTOM | Gravity.END);
            ap.rightMargin = -m.dp(6);
            ap.bottomMargin = -m.dp(8);
            if (s.zone >= 0) pic.addView(m.spr("act-" + act, 1), ap);
            top.addView(gap(6));
            if (s.zone >= 0) {
                Px.Spr zn = m.spr("zn-" + ZonePics.ZONE_IDS[zone], 1);
                top.addView(zn);
                look = on -> zn.set("zn-" + ZonePics.ZONE_IDS[zone] + (on ? "-hi" : ""));
            } else {
                Px.Txt clear = m.txt("GAME CLEAR", "sb", 1);
                top.addView(clear);
                look = on -> clear.set("GAME CLEAR", on ? "so" : "sb");
            }
            meta.addView(top, Menu.lp(Menu.WRAP, Menu.WRAP));
            LinearLayout lives = m.row();
            lives.addView(m.spr(s.player == 1 ? "mini-tails" : "mini-sonic", 1));
            lives.addView(gap(4));
            lives.addView(m.txt("X" + s.lives, "menu", 1));
            meta.addView(lives, Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(4)));
            meta.addView(stones(s.stoneBits, 2), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(6)));
            LinearLayout pills = m.row();
            pills.addView(modePill(s.mode));
            if (s.noBoss) {
                pills.addView(gap(4));
                pills.addView(noBossPill());
            }
            meta.addView(pills, Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(6)));
            c.setContentDescription("Slot " + s.index + ", " + s.title() + ", " + modeTitle(s.mode) + (s.noBoss ? ", no act 3" : ""));
        }
        c.addView(pic, Menu.lp(m.dp(132), m.dp(99)));
        c.addView(meta, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        final Pickable inner = look;
        slotView[s.index] = c;
        slotPick[s.index] = on -> {
            c.setBackground(Px.card(this, on));
            inner.set(on);
        };
        c.setOnClickListener(v -> {
            if (sel == s.index) playSlot(saves.slot(s.index));
            else pickSlot(s.index);
        });
        return c;
    }

    /** the period a slot's card shows: a one-period mode's own period, else the last one played */
    static int slotPeriod(SaveSlots.Slot s) {
        for (int i = 0; i < PERIOD_MODES.length; i++) if (PERIOD_MODES[i].equals(s.mode)) return PERIOD_OF[i];
        return s.period;
    }

    private void playSlot(SaveSlots.Slot s) {
        if (s.used) play("continue " + s.index);
        else openNewGame(s.index, false);
    }

    private void askDelete(SaveSlots.Slot s) {
        FrameLayout dim = new FrameLayout(this);
        dim.setBackgroundColor(0xAA000000);
        dim.setClickable(true);
        LinearLayout box = m.col();
        box.setGravity(Gravity.CENTER_HORIZONTAL);
        box.setBackground(Px.box(this, Color.BLACK, Px.FRAME));
        box.setPadding(m.dp(16), m.dp(16), m.dp(16), m.dp(16));
        box.addView(m.spr("l-delq", 1.5f));
        box.addView(m.txt("SLOT " + s.index, "so", 1.5f), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(10)));
        box.addView(m.hint(s.title() + ", " + s.stones + " time stone" + (s.stones == 1 ? "" : "s") + ". This cannot be undone."), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(8)));
        LinearLayout btns = m.row();
        View yes = m.spr("b-yes", 1.5f), no = m.spr("b-no-hi", 1.5f);
        yes.setContentDescription("Yes, delete");
        no.setContentDescription("No");
        yes.setMinimumHeight(m.dp(48));
        no.setMinimumHeight(m.dp(48));
        btns.addView(yes, Menu.lp(Menu.WRAP, m.dp(48)));
        btns.addView(gap(16));
        btns.addView(no, Menu.lp(Menu.WRAP, m.dp(48)));
        box.addView(btns, Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(12)));
        dim.addView(box, new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        host.addView(dim, new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        no.setOnClickListener(v -> host.removeView(dim));
        dim.setOnClickListener(v -> host.removeView(dim));
        yes.setOnClickListener(v -> {
            SaveSlots.read(Prefs.gameDir(this)).delete(s.index);
            m.toast("Slot " + s.index + " deleted");
            host.removeView(dim);
            // only that card changes: a new empty card in its place, the bar follows (no page rebuild)
            saves = SaveSlots.read(Prefs.gameDir(this));
            View old = slotView[s.index];
            ViewGroup list = (ViewGroup) old.getParent();
            int at = list.indexOfChild(old);
            ViewGroup.LayoutParams lp = old.getLayoutParams();
            list.removeViewAt(at);
            list.addView(slotCard(saves.slot(s.index)), at, lp);
            pickSlot(sel);
        });
    }

    // ================================================================ new game / change mode
    private void openNewGame(int slot, boolean edit) {
        ngSlot = slot;
        ngEdit = edit;
        SaveSlots.Slot s = saves.slot(slot);
        if (edit && s.used) {
            ngMode = s.mode != null ? s.mode : Prefs.mode(this);
            ngNoBoss = s.noBoss;
        } else {
            ngMode = Prefs.mode(this);
            ngNoBoss = Prefs.noBoss(this);
            ngChar = "sonic";
        }
        if (Prefs.modeIndexOrNeg(ngMode) < 0) ngMode = "rings";
        go("newgame");
    }

    private View newGame() {
        View right = m.txt(ngEdit ? "SLOT " + ngSlot : "NEW GAME", "so", 1.5f);
        Menu.Screen s = m.screen(m.spr("h-save", 2), right, this::back);
        LinearLayout b = s.body;
        boolean tails = saves.tailsUnlocked();
        if (!ngEdit) {
            b.addView(m.spr("l-playersel", 1), Menu.lp(Menu.WRAP, Menu.WRAP));
            LinearLayout chars = m.row();
            chars.setPadding(0, m.dp(8), 0, 0);
            chars.addView(charCard("sonic", true), new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
            LinearLayout.LayoutParams tp = new LinearLayout.LayoutParams(0, Menu.WRAP, 1f);
            tp.leftMargin = m.dp(10);
            chars.addView(charCard("tails", tails), tp);
            b.addView(chars, Menu.lp(Menu.MATCH, Menu.WRAP));
        }
        b.addView(m.sect("PLAY MODE"));
        int tsel = -1;
        String[] tt = new String[TRAVEL_MODES.length];
        for (int i = 0; i < tt.length; i++) {
            tt[i] = Prefs.MODE_TITLES[Prefs.modeIndex(TRAVEL_MODES[i])];
            if (TRAVEL_MODES[i].equals(ngMode)) tsel = i;
        }
        // the picker changes in place: the segmented row, the four chips and the one line below (nothing is rebuilt)
        LinearLayout[] chip = new LinearLayout[4];
        View sw = new View(this);
        TextView d = m.line("");
        final Menu.Seg[] seg = new Menu.Seg[1];
        Runnable showMode = () -> {
            int ti = -1;
            for (int i = 0; i < TRAVEL_MODES.length; i++) if (TRAVEL_MODES[i].equals(ngMode)) ti = i;
            seg[0].select(ti);
            for (int i = 0; i < 4; i++) {
                boolean on = PERIOD_MODES[i].equals(ngMode);
                chip[i].setBackground(Px.card(this, on));
                chip[i].setContentDescription(Prefs.MODE_TITLES[Prefs.modeIndex(PERIOD_MODES[i])] + " only" + (on ? ", selected" : ""));
            }
            int mi = Prefs.modeIndex(ngMode);
            sw.setBackgroundColor(MODE_COLORS[mi]);
            d.setText(Prefs.MODE_TITLES[mi] + " · " + Prefs.MODE_HINTS[mi]);
        };
        seg[0] = m.new Seg(tt, tsel, 1, i -> {
            ngMode = TRAVEL_MODES[i];
            showMode.run();
        });
        b.addView(seg[0].view, Menu.lp(Menu.MATCH, Menu.WRAP));
        b.addView(m.txt("ONE PERIOD ONLY", "sb", 1), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(10)));
        LinearLayout chips = m.row();
        chips.setPadding(0, m.dp(6), 0, 0);
        for (int i = 0; i < 4; i++) {
            String id = PERIOD_MODES[i];
            LinearLayout c = m.col();
            c.setGravity(Gravity.CENTER_HORIZONTAL);
            c.setPadding(m.dp(3), m.dp(3), m.dp(3), m.dp(5));
            c.addView(picture(0, 1, PERIOD_OF[i], 80, 44), Menu.lp(Menu.MATCH, m.dp(44)));
            c.addView(m.txt(i == 0 ? "GOOD" : i == 3 ? "BAD" : Prefs.MODE_TITLES[Prefs.modeIndex(id)], "menu", 1), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(4)));
            c.setOnClickListener(v -> {
                ngMode = id;
                showMode.run();
            });
            chip[i] = c;
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, Menu.WRAP, 1f);
            if (i > 0) p.leftMargin = m.dp(6);
            chips.addView(c, p);
        }
        b.addView(chips, Menu.lp(Menu.MATCH, Menu.WRAP));
        LinearLayout desc = m.row();
        desc.setPadding(0, m.dp(10), 0, 0);
        desc.addView(sw, Menu.lp(m.dp(4), m.dp(20)));
        d.setPadding(m.dp(8), 0, 0, 0);
        desc.addView(d, new LinearLayout.LayoutParams(0, m.dp(20), 1f));
        b.addView(desc, Menu.lp(Menu.MATCH, Menu.WRAP));
        showMode.run();
        b.addView(m.sect("RULES"));
        // "Boss acts (act 3)" (the menu font has no brackets): on = act 3 is played; the stored value stays the no-boss flag (ngNoBoss, NoBoss=1 = skip)
        b.addView(m.toggleCard(m.spr("egg-dj", 1), "BOSS ACTS", "Act 3 of every zone. Off: act 2 leads straight to the next zone, act 3 and its boss are skipped", !ngNoBoss,
                on -> ngNoBoss = !on), Menu.lp(Menu.MATCH, Menu.WRAP));
        // footer: start (or save the slot's new mode and rules)
        View go = ngEdit ? footBar(m.txt("SAVE", "so", 2)) : footBar(m.spr("l-startgame-hi", 1.5f));
        go.setContentDescription(ngEdit ? "Save" : "Start game");
        go.setOnClickListener(v -> ngStart());
        s.footRight.addView(go);
        return s.root;
    }

    /** the slate bar with something on it, for the footer's main action */
    private View footBar(View on) {
        FrameLayout f = new FrameLayout(this);
        f.addView(m.spr("btn-bar", 1.5f), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER_VERTICAL));
        FrameLayout.LayoutParams p = new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER_VERTICAL);
        p.leftMargin = Math.round(19 * 1.5f * m.u);
        f.addView(on, p);
        f.setMinimumHeight(m.dp(48));
        return f;
    }

    private final java.util.Map<String, Pickable> charPick = new java.util.HashMap<>();

    /** Sonic or Tails: the picked one has the orange frame, the yellow name and moves; changed in place */
    private View charCard(String id, boolean unlocked) {
        LinearLayout c = m.col();
        c.setGravity(Gravity.CENTER_HORIZONTAL);
        c.setPadding(m.dp(6), m.dp(12), m.dp(6), m.dp(10));
        FrameLayout portrait = new FrameLayout(this);
        portrait.addView(m.spr("ps-border", 2), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        View still = m.spr(id.equals("sonic") ? "ps-sonic" : unlocked ? "ps-tails" : "ps-tails-lock", 2);
        View moving = unlocked ? (id.equals("sonic") ? Px.Spr.anim(this, "sonic-wait", 2, 1200) : Px.Spr.anim(this, "tails-run", 2, 300)) : null;
        portrait.addView(still, new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        if (moving != null) portrait.addView(moving, new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
        c.addView(portrait, Menu.lp(m.dp(100), m.dp(100)));
        Px.Spr name = m.spr(id.equals("sonic") ? "n-sonic" : unlocked ? "n-tails" : "n-tails-lock", 2);
        c.addView(name, Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(8)));
        TextView h = m.hint(!unlocked ? "Finish the game to unlock" : id.equals("tails") ? "Flies and carries" : "Spin dash and Super Peel Out");
        h.setGravity(Gravity.CENTER);
        h.setMinLines(2);
        c.addView(h, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        Pickable look = on -> {
            c.setBackground(Px.card(this, on));
            if (moving != null) {
                moving.setVisibility(on ? View.VISIBLE : View.INVISIBLE);
                still.setVisibility(on ? View.INVISIBLE : View.VISIBLE);
            }
            if (unlocked) name.set((id.equals("sonic") ? "n-sonic" : "n-tails") + (on ? "-hi" : ""));
            c.setContentDescription(id + (unlocked ? "" : ", locked") + (on ? ", selected" : ""));
        };
        charPick.put(id, look);
        look.set(id.equals(ngChar));
        c.setOnClickListener(v -> {
            if (!unlocked) {
                m.toast("Tails is unlocked once the game is finished");
                return;
            }
            ngChar = id;
            for (java.util.Map.Entry<String, Pickable> e : charPick.entrySet()) e.getValue().set(e.getKey().equals(id));
        });
        return c;
    }

    private void ngStart() {
        if (ngEdit) {
            SaveSlots w = SaveSlots.read(Prefs.gameDir(this));
            SaveSlots.Slot s = w.slot(ngSlot);
            if (!ngMode.equals(s.mode)) w.setMode(ngSlot, ngMode);
            if (ngNoBoss != s.noBoss) w.setRules(ngSlot, ngNoBoss, s.noFlightAssist);
            m.toast("Slot " + ngSlot + ": " + modeTitle(ngMode) + (ngNoBoss ? ", no act 3" : ""));
            back();
            return;
        }
        // the rules a new game starts with (GameFiles writes them into settings.ini); the slot keeps them
        Prefs.set(this, "noBoss", ngNoBoss ? "true" : "false");
        Prefs.set(this, "mode", ngMode);
        if ("free".equals(ngMode)) {
            openLevels(ngSlot, ngMode); // Free mode can start anywhere
            return;
        }
        play("new " + ngSlot + " " + ngMode + ("tails".equals(ngChar) ? " tails" : ""));
    }

    // ================================================================ level select
    private void openLevels(int slot, String newMode) {
        lvSlot = slot;
        lvNewMode = newMode;
        SaveSlots.Slot s = saves.slot(slot);
        lvNoBoss = newMode != null ? ngNoBoss : s.noBoss;
        if (newMode == null && s.used && s.zone >= 0) {
            lvZone = s.zone;
            lvAct = s.act;
        }
        if (lvNoBoss && lvAct == 3) lvAct = 2;
        if (lvAct == 3 && lvPeriod < 2) lvPeriod = 2;
        go("levels");
    }

    /** a zone in a period for a picture window: the capture framed on Sonic, else the time attack picture */
    private void setPicture(Px.Pic p, int zone, int act, int period) {
        Bitmap b = ZonePics.picture(this, zone, act, period);
        if (b != null) p.set(b, 0f, ZonePics.focusY(zone));
        else p.set(CdArt.get(this, "ta-" + ZonePics.ZONE_IDS[zone]), 0.5f, 0.45f);
        p.setContentDescription(ZonePics.ZONE_NAMES[zone] + ", " + ZonePics.PERIOD_NAMES[period]);
    }

    private View levelSelect() {
        Menu.Screen s = m.screen(m.txt("LEVEL SELECT", "grad", 2), null, this::back);
        LinearLayout b = s.body;
        FrameLayout[] zt = new FrameLayout[7], at = new FrameLayout[4], pt = new FrameLayout[4];
        Px.Txt[] zl = new Px.Txt[7], pl = new Px.Txt[4];
        Px.Pic[] pp = new Px.Pic[4];
        int[] order = { 1, 0, 2, 3 };
        Px.Spr name = m.spr("zn-" + ZonePics.ZONE_IDS[lvZone] + "-hi", 2);
        TextView note = m.line("");
        // everything that follows the picks, changed in place (no rebuild, the scroll stays where it is)
        Runnable show = () -> {
            for (int z = 0; z < 7; z++) {
                boolean on = z == lvZone;
                zt[z].setBackground(Px.card(this, on));
                zl[z].set(ZonePics.ZONE_IDS[z], on ? "so" : "sb");
                zt[z].setContentDescription(ZonePics.ZONE_NAMES[z] + (on ? ", selected" : ""));
            }
            name.set("zn-" + ZonePics.ZONE_IDS[lvZone] + "-hi");
            for (int a = 1; a <= 3; a++) {
                boolean on = a == lvAct;
                at[a].setBackground(on ? Px.box(this, Color.TRANSPARENT, Px.ORANGE) : null);
            }
            for (int k = 0; k < 4; k++) {
                int pd = order[k];
                boolean dis = lvAct == 3 && pd < 2, on = pd == lvPeriod;
                pt[k].setBackground(Px.card(this, on));
                setPicture(pp[k], lvZone, lvAct, pd);
                pl[k].set(pd == 2 ? "GOOD" : pd == 3 ? "BAD" : ZonePics.PERIOD_NAMES[pd], on ? "so" : "menu");
                pt[k].setAlpha(dis ? 0.3f : 1f);
                pt[k].setEnabled(!dis);
                pt[k].setContentDescription(ZonePics.PERIOD_NAMES[pd] + (dis ? ", not in act 3" : on ? ", selected" : ""));
            }
            SaveSlots.Slot sl = saves.slot(lvSlot);
            note.setText(lvAct == 3 ? "Act 3 is played in the Good or the Bad Future only."
                    : lvNewMode != null ? "A new " + modeTitle(lvNewMode) + " game in slot " + lvSlot + "."
                    : "Plays in slot " + lvSlot + " with its lives, stones and Good Futures (" + modeTitle(sl.mode) + ").");
        };
        android.widget.GridLayout zones = new android.widget.GridLayout(this);
        zones.setColumnCount(4);
        for (int z = 0; z < 7; z++) {
            final int zz = z;
            FrameLayout t = new FrameLayout(this);
            t.setPadding(m.dp(2), m.dp(2), m.dp(2), m.dp(2));
            t.addView(new Px.Pic(this, CdArt.get(this, "ta-" + ZonePics.ZONE_IDS[z]), 0.5f, 0.4f), new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
            FrameLayout lab = new FrameLayout(this);
            lab.setBackgroundColor(0xCC000000);
            zl[z] = m.txt(ZonePics.ZONE_IDS[z], "sb", 1);
            lab.addView(zl[z], new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
            t.addView(lab, new FrameLayout.LayoutParams(Menu.MATCH, m.dp(20), Gravity.BOTTOM));
            t.setOnClickListener(v -> {
                lvZone = zz;
                show.run();
            });
            zt[z] = t;
            android.widget.GridLayout.LayoutParams p = new android.widget.GridLayout.LayoutParams(android.widget.GridLayout.spec(z / 4),
                    android.widget.GridLayout.spec(z % 4, 1f));
            p.width = 0;
            p.height = m.dp(84);
            p.setMargins(m.dp(3), m.dp(3), m.dp(3), m.dp(3));
            zones.addView(t, p);
        }
        b.addView(zones, Menu.lp(Menu.MATCH, Menu.WRAP));
        LinearLayout nm = m.row();
        nm.setGravity(Gravity.CENTER);
        nm.setMinimumHeight(m.dp(40));
        nm.addView(name);
        b.addView(nm, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8)));
        LinearLayout acts = m.row();
        acts.setGravity(Gravity.CENTER);
        for (int a = 1; a <= 3; a++) {
            final int aa = a;
            boolean dis = a == 3 && lvNoBoss;
            FrameLayout g = new FrameLayout(this);
            g.addView(m.spr(dis ? "gear-lock" : "act-" + a, dis ? 1.5f : 1), new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.CENTER));
            g.setAlpha(dis ? 0.4f : 1f);
            g.setContentDescription("Act " + a + (dis ? ", skipped: boss acts are off" : ""));
            if (!dis) g.setOnClickListener(v -> {
                lvAct = aa;
                if (aa == 3 && lvPeriod < 2) lvPeriod = 2;
                show.run();
            });
            at[a] = g;
            LinearLayout.LayoutParams p = Menu.lp(m.dp(58), m.dp(58));
            p.leftMargin = p.rightMargin = m.dp(6);
            acts.addView(g, p);
        }
        b.addView(acts, Menu.lp(Menu.MATCH, Menu.WRAP));
        android.widget.GridLayout per = new android.widget.GridLayout(this);
        per.setColumnCount(2);
        for (int k = 0; k < 4; k++) {
            int pd = order[k];
            FrameLayout t = new FrameLayout(this);
            t.setPadding(m.dp(2), m.dp(2), m.dp(2), m.dp(2));
            pp[k] = new Px.Pic(this, null, 0, 0);
            t.addView(pp[k], new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
            LinearLayout lab = m.row();
            lab.setGravity(Gravity.CENTER);
            lab.setBackgroundColor(0xCC000000);
            if (pd == 1) lab.addView(m.spr("sign-past", 1));
            else if (pd >= 2) lab.addView(m.spr("sign-future", 1));
            lab.addView(gap(6));
            pl[k] = m.txt(ZonePics.PERIOD_NAMES[pd], "menu", 1);
            lab.addView(pl[k]);
            t.addView(lab, new FrameLayout.LayoutParams(Menu.MATCH, m.dp(22), Gravity.BOTTOM));
            t.setOnClickListener(v -> {
                if (lvAct == 3 && pd < 2) return;
                lvPeriod = pd;
                show.run();
            });
            pt[k] = t;
            android.widget.GridLayout.LayoutParams p = new android.widget.GridLayout.LayoutParams(android.widget.GridLayout.spec(k / 2),
                    android.widget.GridLayout.spec(k % 2, 1f));
            p.width = 0;
            p.height = m.dp(104);
            p.setMargins(m.dp(4), m.dp(4), m.dp(4), m.dp(4));
            per.addView(t, p);
        }
        b.addView(per, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(10)));
        b.addView(note, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(10)));
        show.run();
        View go = footBar(m.txt("GO", "so", 2));
        go.setContentDescription("Go");
        go.setOnClickListener(v -> {
            String folder = ZonePics.folder(lvZone, lvAct, lvPeriod);
            if (lvNewMode != null) play("newlevel " + lvSlot + " " + lvNewMode + " " + folder + ("tails".equals(ngChar) ? " tails" : ""));
            else play("level " + lvSlot + " " + folder);
        });
        s.footRight.addView(go);
        return s.root;
    }

    // ================================================================ extras and credits
    private View extras() {
        Menu.Screen s = m.screen(m.spr("h-extras", 2), null, this::back);
        LinearLayout b = s.body;
        b.addView(m.sect("VIDEOS"));
        LinearLayout vids = m.row();
        String[][] v = { { "opening", "vl-opening", "" }, { "good", "vl-good", "Good_Ending" }, { "bad", "vl-bad", "Bad_Ending" } };
        for (int i = 0; i < 3; i++) {
            String file = v[i][2];
            boolean have = file.isEmpty() || new File(Prefs.gameDir(this), "videos/" + file + ".ogv").isFile();
            LinearLayout c = m.col();
            c.setGravity(Gravity.CENTER_HORIZONTAL);
            c.setBackground(Px.card(this, false));
            c.setPadding(m.dp(4), m.dp(10), m.dp(4), m.dp(10));
            c.addView(m.spr("v-" + v[i][0], 2));
            c.addView(m.spr(v[i][1], 1), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(8)));
            c.setAlpha(have ? 1f : 0.4f);
            c.setContentDescription(v[i][0] + (have ? "" : ", not in your game folder"));
            c.setOnClickListener(x -> {
                if (file.isEmpty()) play("intro"); // the Sega logo, the opening and the 2011 title, then back here
                else if (have) play("video " + file);
                else m.toast("Copy the videos folder of the Steam release into the game folder: " + Prefs.gameDir(this).getPath());
            });
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, Menu.WRAP, 1f);
            if (i > 0) p.leftMargin = m.dp(8);
            vids.addView(c, p);
        }
        b.addView(vids, Menu.lp(Menu.MATCH, Menu.WRAP));
        b.addView(m.hint("The endings play from the Steam release's videos folder (Good_Ending.ogv, Bad_Ending.ogv) in the game folder."), Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(6)));
        b.addView(m.sect("MORE"));
        SaveSlots.Slot last = saves.lastSlot >= 1 ? saves.slot(saves.lastSlot) : null;
        b.addView(xrow(new Px.Pic(this, CdArt.get(this, "ta-pp"), 0.5f, 0.6f), m.txt("LEVEL MAP", "menu", 1.5f),
                "The act you are playing in all four periods; opens with your last slot", () -> {
                    if (last != null && last.used) play("continue " + last.index, true);
                    else m.toast("Play a slot first; in a zone the map button opens it too");
                }));
        b.addView(xrow(new Px.Pic(this, CdArt.get(this, "tx-3"), 0.5f, 0.5f), m.spr("l-credits", 1.5f), "Who made what", () -> go("credits")));
        // the original menus: one switch; the row's line follows it in place
        String on = "The 2011 Sega title and menus (they use slots 1-4). Tap to start", off = "Turn on Classic menus below to start the 2011 Sega title and menus";
        View orig = xrow(new Px.Pic(this, CdArt.get(this, "tx-7"), 0.5f, 0.5f), m.txt("ORIGINAL MENUS", "menu", 1.5f),
                Prefs.classicMenus(this) ? on : off, () -> {
                    if (Prefs.classicMenus(this)) play("");
                    else m.toast("Turn on Classic menus first");
                });
        TextView origHint = (TextView) ((LinearLayout) ((LinearLayout) orig).getChildAt(1)).getChildAt(1);
        b.addView(orig);
        View sw = m.toggleCard(null, "CLASSIC MENUS", "Offer the original menus here", Prefs.classicMenus(this), cm -> {
            Prefs.set(this, "classicMenus", cm ? "true" : "false");
            origHint.setText(cm ? on : off);
        });
        b.addView(sw, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(4)));
        // the Little Planet turning slowly behind (DA Garden)
        FrameLayout f = new FrameLayout(this);
        Px.Spr lp = m.spr("lp-1", 1);
        lp.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        FrameLayout.LayoutParams p = new FrameLayout.LayoutParams(Menu.WRAP, Menu.WRAP, Gravity.BOTTOM | Gravity.END);
        p.bottomMargin = m.dp(76);
        p.rightMargin = -m.dp(60);
        f.addView(lp, p);
        lp.animate().rotationBy(360 * 1000).setDuration(60000L * 1000).setInterpolator(new android.view.animation.LinearInterpolator()).start();
        f.addView(s.root, new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        return f;
    }

    private View xrow(View pic, View title, String hint, Runnable r) {
        LinearLayout c = m.row();
        c.setBackground(Px.card(this, false));
        c.setPadding(m.dp(8), m.dp(8), m.dp(8), m.dp(8));
        c.setMinimumHeight(m.dp(84));
        c.addView(pic, Menu.lp(m.dp(112), m.dp(64)));
        LinearLayout t = m.col();
        t.setPadding(m.dp(12), 0, 0, 0);
        t.addView(title, Menu.lp(Menu.WRAP, Menu.WRAP));
        t.addView(m.hint(hint), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(4)));
        c.addView(t, new LinearLayout.LayoutParams(0, Menu.WRAP, 1f));
        c.setContentDescription(hint);
        c.setOnClickListener(v -> r.run());
        LinearLayout.LayoutParams p = Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(8));
        c.setLayoutParams(p);
        return c;
    }

    private View credits() {
        Menu.Screen s = m.screen(m.spr("l-credits-hi", 2), null, this::back);
        LinearLayout b = s.body;
        b.setGravity(Gravity.CENTER_HORIZONTAL);
        b.addView(m.spr("m-emblem", 1), Menu.lp(Menu.WRAP, Menu.WRAP));
        String[][] rows = { { "SONIC CD", "SEGA" }, { "RETRO ENGINE", "THE SONIC CD 2011 TEAM" }, { "DECOMPILATION", "RSDK MODDING" },
                            { "TIMEFLASH", "INSTANT TIME TRAVEL MOD" }, { "THESE MENUS", "MADE FROM YOUR GAMES OWN ART" } };
        for (String[] r : rows) {
            b.addView(m.txt(r[0], "card", 1), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(12)));
            b.addView(m.txt(r[1], "menu", 1), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(4)));
        }
        TextView t = m.hint("Sonic CD is © SEGA. TimeFlash is an unofficial, non-commercial fan mod on the RSDKv3 decompilation and uses "
                + "your own game data; it is not affiliated with or endorsed by SEGA.");
        t.setGravity(Gravity.CENTER);
        b.addView(t, Menu.lpm(Menu.MATCH, Menu.WRAP, m.dp(16)));
        b.addView(m.spr("metal", 1), Menu.lpm(Menu.WRAP, Menu.WRAP, m.dp(12)));
        return s.root;
    }

    // ================================================================ helpers
    static String modeTitle(String mode) {
        if (mode == null) return "Not set";
        int i = Prefs.modeIndexOrNeg(mode);
        return i >= 0 ? Prefs.MODE_TITLES[i] : mode;
    }

    /** the zones and acts (Prefs.stages without the title); with boss acts off (no boss), act 3 is left out (#75) */
    static List<Prefs.Stage> levels(boolean noBoss) {
        List<Prefs.Stage> out = new java.util.ArrayList<>();
        for (Prefs.Stage s : Prefs.stages())
            if (!"Title".equals(s.folder) && !(noBoss && s.folder.endsWith("3C"))) out.add(s);
        return out;
    }

    private void showPlain(String msg) {
        LinearLayout l = new LinearLayout(this);
        l.setGravity(Gravity.CENTER);
        l.setBackgroundColor(Px.SKY);
        l.setPadding(48, 48, 48, 48);
        TextView t = new TextView(this);
        t.setText(msg);
        t.setTextColor(Color.WHITE);
        t.setTextSize(16);
        t.setGravity(Gravity.CENTER);
        l.addView(t);
        Menu.fitSystemBars(l, l);
        setContentView(l);
        host = null;
    }

    // ---- first start: data import (no game art yet: the plain kit)
    private void showImport() {
        Ui ui = new Ui(this);
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Ui.BG);
        scroll.setFillViewport(true);
        LinearLayout page = ui.column();
        page.setPadding(ui.dp(16), ui.dp(12), ui.dp(16), ui.dp(24));
        scroll.addView(ui.centered(page, 640), new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        page.addView(ui.titleBlock("Instant time travel for Sonic CD", 1f));
        LinearLayout card = ui.section(page, "Game data");
        ui.addRow(card, ui.infoRow("TimeFlash needs the Data.rsdk from your own copy of Sonic CD (2011: Steam, Android or iOS release). "
                + "Pick it once; it is copied into the app (about 75 MB) and never leaves your phone. The menus are then made from its own art."));
        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(100);
        progress.setVisibility(View.GONE);
        progress.setProgressTintList(android.content.res.ColorStateList.valueOf(Ui.ACCENT));
        card.addView(progress, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(20), ui.dp(4)));
        status = ui.text("", 14, Ui.ACCENT, true);
        status.setVisibility(View.GONE);
        card.addView(status);
        ui.addRow(card, ui.infoRow("Folder: " + Prefs.gameDir(this).getAbsolutePath()));
        pick = ui.button("Locate Data.rsdk", Ui.PRIMARY, v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, REQ_PICK);
        });
        page.addView(pick, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(68), ui.dp(16)));
        Menu.fitSystemBars(scroll, scroll);
        setContentView(scroll);
        host = null;
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ_PICK || res != RESULT_OK || data == null || data.getData() == null || pick == null) return;
        Uri uri = data.getData();
        pick.setEnabled(false);
        pick.setAlpha(0.5f);
        progress.setVisibility(View.VISIBLE);
        progress.setProgress(0);
        status.setVisibility(View.VISIBLE);
        status.setText("Copying Data.rsdk…");
        DataImporter.importAsync(this, uri, new DataImporter.Listener() {
            @Override public void onProgress(int p) { progress.setProgress(p); status.setText("Copying Data.rsdk… " + p + "%"); }
            @Override public void onDone(String err) {
                progress.setVisibility(View.GONE);
                pick.setEnabled(true);
                pick.setAlpha(1f);
                if (err != null) status.setText(err);
                else {
                    progress = null;
                    start(); // the art, then the title
                }
            }
        });
    }

    private boolean starting = false;

    private void play(String start) { play(start, false); }

    /**
     * Starts the game with this NativeStart (TFFront.cpp) once the previous game process (":game") has ended, so the engine
     * always starts fresh: "continue N", "new N mode [tails]", "level N folder", "newlevel N mode folder [tails]", "intro",
     * "video name", or "" (classic menus). openMap: open the level map as soon as the zone runs (Extras > Level map).
     */
    private void play(String start, boolean openMap) {
        if (starting) return;
        starting = true;
        final long t0 = System.currentTimeMillis();
        final Handler h = new Handler(Looper.getMainLooper());
        h.post(new Runnable() {
            @Override public void run() {
                if (gameProcessAlive() && System.currentTimeMillis() - t0 < 4000) {
                    h.postDelayed(this, 100);
                    return;
                }
                starting = false;
                startActivity(FrontHost.get().startGame(FrontActivity.this, start, openMap));
            }
        });
    }

    private boolean gameProcessAlive() {
        ActivityManager am = (ActivityManager) getSystemService(ACTIVITY_SERVICE);
        List<ActivityManager.RunningAppProcessInfo> ps = am.getRunningAppProcesses();
        if (ps != null)
            for (ActivityManager.RunningAppProcessInfo p : ps)
                if (p.processName.endsWith(":game")) return true;
        return false;
    }
}
