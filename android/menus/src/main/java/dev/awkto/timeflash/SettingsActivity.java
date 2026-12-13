package dev.awkto.timeflash;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.File;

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
    private OptionCards cards;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        inGame = getIntent().getBooleanExtra(EXTRA_IN_GAME, false) && FrontHost.get().gameRunning();
        startedPortrait = Prefs.portrait(this);
        m = new Menu(this);
        cards = new OptionCards(this, m, null);
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);
        root.addView(new Px.Backdrop(this), new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        host = new FrameLayout(this);
        root.addView(host, new FrameLayout.LayoutParams(Menu.MATCH, Menu.MATCH));
        Menu.fitSystemBars(root, host);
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
        cards.sound(s.body);
        cards.game(s.body);
        if (transitionsApply()) cards.travel(s.body);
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
    private boolean transitionsApply() { return !inGame || OptionCards.transitionsApplyInGame(); }

    private void put(String key, String value) { Prefs.set(this, key, value); }

    private LinearLayout titled(String title, String hint, View content) { return cards.titled(title, hint, content); }

    private static void hintOf(View card, String text) { OptionCards.hintOf(card, text); }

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
