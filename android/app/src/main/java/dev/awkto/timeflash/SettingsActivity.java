package dev.awkto.timeflash;

import android.app.Activity;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;

/**
 * Settings (the gear on the slot screen and on the controls, gamepad Select, the Back key in game).
 * #30: grouped cards (Game, Screen, Controls, Data) with segmented controls, switches and pickers; Back to game fixed at the bottom.
 * Mode, transition, transition speed, spindash, soundtrack, jump sound, camera, fast-forward speed, act end skip, full screen and zoom apply live in a running game
 * (GameActivity.onResume -> TFAndroid.cpp / SDL); orientation applies on the next start ("Restart game" does that now).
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

    private boolean inGame;
    private boolean startedPortrait;
    private TextView dataStatus;
    private View restartRow;
    private TextView restartNote;
    private ProgressBar progress;
    private Ui ui;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        inGame = getIntent().getBooleanExtra(EXTRA_IN_GAME, false) && GameActivity.sRunning;
        startedPortrait = Prefs.portrait(this);
        ui = new Ui(this);

        // #30: top bar, a scrolling column of grouped cards (capped width, centered in landscape), a fixed footer with
        // the main action, so "Back to game" is always one tap away. Works with and without system bars (the page is a
        // normal window; the game's full screen setting does not apply here).
        LinearLayout root = ui.column();
        root.setBackgroundColor(Ui.BG);

        LinearLayout bar = ui.row();
        bar.setPadding(ui.dp(12), ui.dp(10), ui.dp(16), ui.dp(10));
        bar.addView(ui.iconButton(R.drawable.ic_back, inGame ? "Back to game" : "Back", v -> finish()),
                new LinearLayout.LayoutParams(ui.dp(44), ui.dp(44)));
        TextView title = ui.text("Settings", 22, Ui.TEXT, true);
        title.setPadding(ui.dp(14), 0, 0, 0);
        bar.addView(title, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView tag = ui.text(inGame ? "PAUSED" : "v" + BuildConfig.VERSION_NAME, 11, inGame ? Ui.ACCENT : Ui.DIM, true);
        tag.setLetterSpacing(0.1f);
        tag.setBackground(Ui.rounded(Ui.SURFACE, ui.dp(10), ui.dp(1), inGame ? Ui.ACCENT : Ui.OUTLINE));
        tag.setPadding(ui.dp(10), ui.dp(4), ui.dp(10), ui.dp(4));
        bar.addView(tag);
        // short screens (landscape phones): the main action moves up into the top bar instead of a footer
        barMain = ui.button(inGame ? "\u25B6  Back to game" : "Done", Ui.PRIMARY, v -> finish());
        barMain.setTextSize(15);
        barMain.setPadding(ui.dp(18), 0, ui.dp(18), 0);
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(42));
        bp.leftMargin = ui.dp(12);
        bar.addView(barMain, bp);
        root.addView(bar);

        ScrollView scroll = new ScrollView(this);
        LinearLayout list = ui.column();
        list.setPadding(ui.dp(16), 0, ui.dp(16), ui.dp(20));
        scroll.addView(ui.centered(list, 640));
        root.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        buildGame(list);
        buildScreen(list);
        buildControls(list);
        buildData(list);

        TextView about = ui.text("Sonic CD TimeFlash " + BuildConfig.VERSION_NAME + " (" + BuildConfig.VERSION_CODE + "). Fan mod on the RSDKv3 "
                + "decompilation (RSDKModding). Not affiliated with SEGA; uses your own game data. Non-commercial.", 12, Ui.DIM, false);
        about.setGravity(Gravity.CENTER);
        list.addView(about, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(20)));

        // footer: the main action
        LinearLayout foot = ui.column();
        foot.setPadding(ui.dp(16), ui.dp(10), ui.dp(16), ui.dp(12));
        GradientDrawable fb = new GradientDrawable(GradientDrawable.Orientation.BOTTOM_TOP, new int[] { Ui.BG, Ui.BG, Color.argb(0, 13, 15, 30) });
        foot.setBackground(fb);
        TextView main = ui.button(inGame ? "\u25B6  Back to game" : "Done", Ui.PRIMARY, v -> finish());
        foot.addView(ui.centered(main, 640));
        main.getLayoutParams().height = ui.dp(inGame ? 58 : 52);
        root.addView(foot);
        footer = foot;
        applyHeight(getResources().getConfiguration());

        setContentView(root);
    }

    private View footer;
    private TextView barMain;

    private void applyHeight(Configuration c) {
        boolean compact = c.screenHeightDp < 520;
        footer.setVisibility(compact ? View.GONE : View.VISIBLE);
        barMain.setVisibility(compact ? View.VISIBLE : View.GONE);
    }

    @Override
    public void onConfigurationChanged(Configuration c) {
        super.onConfigurationChanged(c);
        applyHeight(c);
    }

    /** a labelled segmented control whose hint line follows the selection */
    private void seg(LinearLayout card, String title, String[] titles, String[] hints, int sel, Ui.OnPick pick) {
        final TextView[] hint = new TextView[1];
        LinearLayout row = ui.segmentRow(title, hints == null ? null : hints[sel], titles, sel, i -> {
            pick.on(i);
            if (hint[0] != null) hint[0].setText(hints[i]);
        });
        hint[0] = (TextView) row.getTag();
        ui.addRow(card, row);
    }

    // ---- Game: mode, transition, transition speed, spindash, soundtrack, jump sound, camera, fast-forward, skip act end (all live)
    private void buildGame(LinearLayout list) {
        LinearLayout card = ui.section(list, "Game");
        // #71: not on the in-game page (Back / gear while playing): a save keeps its mode, switched only with Change mode on the slot screen
        if (!inGame) {
            seg(card, "Mode", Prefs.MODE_TITLES, Prefs.MODE_HINTS, Prefs.modeIndex(Prefs.mode(this)),
                    i -> Prefs.set(this, "mode", Prefs.MODES[i]));
            ui.addRow(card, ui.infoRow("Save slots keep their own mode: it is picked for a new game and switched with Change mode on the "
                    + "slot screen. This one is for the classic menus."));
            // #73: the defaults a new slot starts with; a slot keeps its own (changed with Rules on the slot screen)
            ui.addRow(card, ui.switchRow("No boss", "New games skip act 3 of every zone; the ending follows Metallic Madness 2",
                    Prefs.noBoss(this), on -> Prefs.set(this, "noBoss", on ? "true" : "false")));
            ui.addRow(card, ui.switchRow("Sidekick flight assist off", "New games: an AI sidekick Tails does not fly (no effect in Sonic CD yet)",
                    Prefs.noFlightAssist(this), on -> Prefs.set(this, "noFlightAssist", on ? "true" : "false")));
        }
        // #44: tick one style, or several for a random one of them on every time travel
        LinearLayout tr = ui.column();
        tr.setPadding(0, ui.dp(12), 0, 0);
        tr.addView(ui.text("Transition", 15, Ui.TEXT, true));
        TextView trHint = ui.text(transitionHint(Prefs.transition(this)), 13, Ui.DIM, false);
        tr.addView(trHint, ui.lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(2)));
        java.util.List<String> cur = Prefs.transitionList(Prefs.transition(this));
        boolean[] ticks = new boolean[Prefs.TRANSITIONS.length];
        String[] chipTitles = new String[Prefs.TRANSITIONS.length];
        for (int i = 0; i < ticks.length; i++) {
            ticks[i] = cur.contains(Prefs.TRANSITIONS[i]);
            chipTitles[i] = Prefs.TRANSITION_TITLES[i].replace(" (hard cut)", "");
        }
        tr.addView(ui.chipGrid(chipTitles, ticks, 2, t -> {
            StringBuilder b = new StringBuilder();
            for (int i = 0; i < t.length; i++) if (t[i]) b.append(b.length() > 0 ? "," : "").append(Prefs.TRANSITIONS[i]);
            Prefs.set(this, "transition", b.toString());
            trHint.setText(transitionHint(b.toString()));
        }), ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(10)));
        ui.addRow(card, tr);
        seg(card, "Transition speed", Prefs.SPEED_TITLES,
                new String[] { "0.7 s \u00B7 the picture only, the level switches at once", "1.3 s (default) \u00B7 the picture only",
                               "2 s \u00B7 the picture only, the level switches at once" },
                Math.max(0, Prefs.speedIndex(Prefs.transitionSpeed(this))), i -> Prefs.set(this, "transitionSpeed", Prefs.SPEEDS[i]));
        seg(card, "Spindash", new String[] { "Modern", "Sega CD" },
                new String[] { "Sonic 2 style: hold down, tap jump to rev, let go (default)",
                               "Hold down + jump, let go; original air speed cap and camera" },
                "classic".equals(Prefs.spindash(this)) ? 1 : 0, i -> Prefs.set(this, "spindash", i == 1 ? "classic" : "modern"));
        seg(card, "Soundtrack", new String[] { "JP / EU", "US" },
                new String[] { "The original score (default)", "The North American score; the Past is the same in both" },
                "us".equals(Prefs.soundtrack(this)) ? 1 : 0, i -> Prefs.set(this, "soundtrack", i == 1 ? "us" : "jp"));
        // #60
        seg(card, "Jump sound", Prefs.JUMP_SOUND_TITLES,
                new String[] { "The game's own jump (default)", "TimeFlash's own jump in the style of Sonic 3",
                               "TimeFlash's own jump, between the two" },
                Prefs.jumpSoundEngineId(Prefs.jumpSound(this)), i -> Prefs.set(this, "jumpSound", Prefs.JUMP_SOUNDS[i]));
        // #69
        seg(card, "Jump volume", Prefs.JUMP_VOLUME_TITLES,
                new String[] { "The jump as loud as the other sounds (default)", "The jump at half volume, whichever jump sound is picked",
                               "The jump at a fifth of the volume, whichever jump sound is picked" },
                Prefs.jumpVolumeIndex(Prefs.jumpVolume(this)), i -> Prefs.set(this, "jumpVolume", String.valueOf(Prefs.JUMP_VOLUMES[i])));
        seg(card, "Camera", new String[] { "Classic", "Mania" },
                new String[] { "Sonic CD: the camera keeps Sonic near the middle (default)",
                               "Sonic Mania: jumps and small drops do not move the camera, it eases back after landing" },
                "mania".equals(Prefs.camera(this)) ? 1 : 0, i -> Prefs.set(this, "camera", i == 1 ? "mania" : "classic"));
        // #33: the >> button (top right of the controls), gamepad RT / R2, keyboard Tab: fast-forward while held
        String[] ffTitles = new String[Prefs.FF_SPEEDS.length], ffHints = new String[Prefs.FF_SPEEDS.length];
        int ffSel = 2;
        for (int i = 0; i < Prefs.FF_SPEEDS.length; i++) {
            ffTitles[i] = Prefs.FF_SPEEDS[i] + "x";
            ffHints[i] = "While you hold >> (gamepad RT / R2): " + Prefs.FF_SPEEDS[i] + " times as fast" + (Prefs.FF_SPEEDS[i] == 4 ? " (default)" : "")
                    + "; the music keeps its tempo";
            if (Prefs.FF_SPEEDS[i] == Prefs.ffSpeed(this)) ffSel = i;
        }
        seg(card, "Fast-forward", ffTitles, ffHints, ffSel, i -> Prefs.set(this, "ffSpeed", String.valueOf(Prefs.FF_SPEEDS[i])));
        // #32
        ui.addRow(card, ui.switchRow("Skip act end", "Start at the sign post, capsule or results: bonuses added, next act at once",
                Prefs.skipActEnd(this), on -> Prefs.set(this, "skipActEnd", on ? "true" : "false")));
        // #36
        ui.addRow(card, ui.switchRow("Classic menus", "The slot screen's Extras get a button for the original Sega title and menus",
                Prefs.classicMenus(this), on -> Prefs.set(this, "classicMenus", on ? "true" : "false")));
        ui.addRow(card, ui.infoRow(inGame ? "These change as soon as you go back to the game." : "Used from the next start."));
    }

    // ---- Screen: orientation (next start), full screen (live)
    private void buildScreen(LinearLayout list) {
        LinearLayout card = ui.section(list, "Screen");
        seg(card, "Orientation", new String[] { "Portrait", "Landscape" },
                new String[] { "4:3 game on top, controls below (default)", "Wide game, controls on top of it" },
                startedPortrait ? 0 : 1, i -> {
                    Prefs.set(this, "orientation", i == 0 ? "portrait" : "landscape");
                    updateRestart();
                });
        ui.addRow(card, ui.switchRow("Full screen", "Hide the status and navigation bars", Prefs.fullscreen(this),
                on -> Prefs.set(this, "fullscreen", on ? "true" : "false")));
        // #52: also the magnifier button next to the map button in game
        seg(card, "Zoom", Prefs.ZOOM_TITLES,
                new String[] { "The game's own view (default)", "See 1.25x more of the level (zones only)",
                               "See 1.5x more of the level (zones only)" },
                Prefs.zoom(this), i -> Prefs.set(this, "zoom", String.valueOf(i)));
        LinearLayout rr = ui.column();
        rr.setPadding(0, ui.dp(10), 0, ui.dp(12));
        restartNote = ui.text("", 13, Ui.ACCENT, true);
        rr.addView(restartNote);
        if (inGame)
            rr.addView(ui.button("Restart game now", Ui.SECONDARY, v -> quit(true)),
                    ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(48), ui.dp(8)));
        restartRow = rr;
        ui.addRow(card, rr);
        updateRestart();
    }

    // ---- Controls: on-screen controls, opacity, haptics, button guide
    private void buildControls(LinearLayout list) {
        LinearLayout card = ui.section(list, "Controls");
        String c = Prefs.controls(this);
        seg(card, "On-screen controls", new String[] { "Auto", "On", "Off" },
                new String[] { "Hidden while a gamepad is connected (default)", "Always shown", "Gamepad / keyboard only (the gear stays)" },
                "on".equals(c) ? 1 : "off".equals(c) ? 2 : 0, i -> Prefs.set(this, "controls", i == 1 ? "on" : i == 2 ? "off" : "auto"));
        ui.addRow(card, ui.sliderRow("Opacity in landscape", 100, Prefs.opacity(this), p -> {
            int v = Math.max(10, p);
            Prefs.set(this, "opacity", String.valueOf(v));
            return v + "%";
        }));
        ui.addRow(card, ui.switchRow("Haptics", "Vibrate on button press", Prefs.haptics(this),
                on -> Prefs.set(this, "haptics", on ? "true" : "false")));
        // the button guide, folded away
        LinearLayout guide = ui.column();
        LinearLayout head = ui.row();
        head.setMinimumHeight(ui.dp(52));
        head.setPadding(ui.dp(2), 0, 0, 0);
        head.addView(ui.text("Button guide", 15, Ui.TEXT, true), new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView chev = ui.text("\u25BE", 16, Ui.DIM, false);
        head.addView(chev);
        TextView body = ui.infoRow(BUTTON_HELP + "\nIn the menus B is back.");
        body.setPadding(ui.dp(2), 0, ui.dp(2), ui.dp(12));
        body.setVisibility(View.GONE);
        head.setOnClickListener(v -> {
            boolean open = body.getVisibility() != View.VISIBLE;
            body.setVisibility(open ? View.VISIBLE : View.GONE);
            chev.setText(open ? "\u25B4" : "\u25BE");
        });
        guide.addView(head);
        guide.addView(body);
        ui.addRow(card, guide);
    }

    // ---- Data: Data.rsdk status and re-import, game folder, quit
    private void buildData(LinearLayout list) {
        LinearLayout card = ui.section(list, "Data");
        LinearLayout st = ui.column();
        st.setPadding(0, ui.dp(12), 0, ui.dp(12));
        LinearLayout line = ui.row();
        dataStatus = ui.text("", 15, Ui.TEXT, true);
        line.addView(dataStatus, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView reimport = ui.button("Re-import\u2026", Ui.SECONDARY, v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, REQ_PICK);
        });
        reimport.setPadding(ui.dp(16), 0, ui.dp(16), 0);
        line.addView(reimport, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(42)));
        st.addView(line);
        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(100);
        progress.setVisibility(View.GONE);
        progress.setProgressTintList(android.content.res.ColorStateList.valueOf(Ui.ACCENT));
        st.addView(progress, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(16), ui.dp(6)));
        ui.addRow(card, st);
        updateDataStatus();
        ui.addRow(card, ui.infoRow("Game folder (saves, settings.ini, mods):\n" + Prefs.gameDir(this).getAbsolutePath()));
        if (inGame) {
            LinearLayout q = ui.column();
            q.setPadding(0, ui.dp(12), 0, ui.dp(12));
            q.addView(ui.button("Quit game", Ui.DANGER_OUTLINE, v -> quit(false)),
                    new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(48)));
            ui.addRow(card, q);
        }
    }

    private void quit(boolean relaunch) {
        Prefs.set(this, "relaunch", relaunch ? "1" : "0");
        GameActivity.sQuitRequested = true;
        finish();
    }

    private void updateRestart() {
        boolean changed = Prefs.portrait(this) != startedPortrait;
        restartNote.setText(inGame ? "The orientation changes when the game restarts." : "Used from the next start.");
        restartRow.setVisibility(changed ? View.VISIBLE : View.GONE);
    }

    private void updateDataStatus() {
        File f = Prefs.dataFile(this);
        dataStatus.setText(f.isFile() ? String.format(java.util.Locale.US, "Data.rsdk \u00B7 %.0f MB", f.length() / 1048576.0) : "Data.rsdk missing");
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ_PICK || res != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        progress.setVisibility(View.VISIBLE);
        dataStatus.setText("Copying…");
        DataImporter.importAsync(this, uri, new DataImporter.Listener() {
            public void onProgress(int p) { progress.setProgress(p); dataStatus.setText("Copying… " + p + "%"); }
            public void onDone(String err) {
                progress.setVisibility(View.GONE);
                if (err != null) dataStatus.setText(err);
                else {
                    updateDataStatus();
                    if (inGame) {
                        dataStatus.append(" \u00B7 restart the game to use it");
                        restartNote.setText("New Data.rsdk: restart the game to use it.");
                        restartRow.setVisibility(View.VISIBLE);
                    }
                }
            }
        });
    }

    // #44: what the Transition chips mean right now
    private static String transitionHint(String v) {
        java.util.List<String> l = Prefs.transitionList(v);
        if (l.size() == 1) return Prefs.TRANSITION_HINTS[Prefs.transitionIndex(l.get(0))] + ". Tick more for a random one each time.";
        return "Random (" + l.size() + "): every time travel picks one of the ticked styles, never the same twice in a row.";
    }
}
