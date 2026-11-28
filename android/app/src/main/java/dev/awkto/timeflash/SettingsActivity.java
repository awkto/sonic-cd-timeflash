package dev.awkto.timeflash;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.View;
import android.view.ViewGroup;
import android.widget.AdapterView;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.Switch;
import android.widget.TextView;

import java.io.File;
import java.util.Arrays;

/**
 * Settings (the gear on the controls, the Back key or gamepad Select in game; "Settings" on the front screen).
 * Mode, transition, transition speed, spindash, soundtrack and full screen apply live in a running game
 * (GameActivity.onResume -> TFAndroid.cpp / SDL); orientation applies on the next start ("Restart game" does that now).
 */
public class SettingsActivity extends Activity {
    static final String EXTRA_IN_GAME = "inGame";
    /** #27: the same face buttons on the screen and on a gamepad; A is the only jump */
    static final String BUTTON_HELP =
            "A jump · X Past · Y Present · B Future · Start pause · gear / Select settings (touch and gamepad alike).\n"
            + "Free: X / Y / B go to that period; B in a Future switches Good <-> Bad.\n"
            + "Rings: X one period back, B one forward (10 rings; the Future is Good only if you broke the Past machine).\n"
            + "Modern: X / B arm a trip back / forward with a time post credit, then run; the same button cancels.\n"
            + "Keyboard: arrows, Z/X/C jump, Enter start, A / S / D = X / Y / B.";
    private static final int REQ_PICK = 2;

    private boolean inGame;
    private boolean startedPortrait;
    private TextView restartNote, dataStatus;
    private Button restart;
    private ProgressBar progress;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        inGame = getIntent().getBooleanExtra(EXTRA_IN_GAME, false) && GameActivity.sRunning;
        startedPortrait = Prefs.portrait(this);

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Ui.BG);
        LinearLayout list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        Ui ui = new Ui(this, list);
        list.setPadding(ui.dp(20), ui.dp(24), ui.dp(20), ui.dp(24));
        scroll.addView(list);

        ui.heading("Settings", 24);
        if (inGame) ui.button("Back to game", true, v -> finish());

        // ---- play
        ui.section("Mode");
        RadioGroup modes = new RadioGroup(this);
        String cur = Prefs.mode(this);
        for (int i = 0; i < Prefs.MODES.length; i++) {
            modes.addView(ui.radio(Prefs.MODE_TITLES[i], Prefs.MODE_HINTS[i], 100 + i));
            if (Prefs.MODES[i].equals(cur)) modes.check(100 + i);
        }
        modes.setOnCheckedChangeListener((g, id) -> Prefs.set(this, "mode", Prefs.MODES[id - 100]));
        list.addView(modes);
        ui.section("Transition");
        Spinner trans = ui.spinner(Arrays.asList(Prefs.TRANSITION_TITLES), Arrays.asList(Prefs.TRANSITIONS).indexOf(Prefs.transition(this)));
        trans.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override public void onItemSelected(AdapterView<?> p, View v, int pos, long id) { Prefs.set(SettingsActivity.this, "transition", Prefs.TRANSITIONS[pos]); }
            @Override public void onNothingSelected(AdapterView<?> p) {}
        });
        ui.section("Transition speed");
        Spinner speed = ui.spinner(Arrays.asList(Prefs.SPEED_TITLES), Arrays.asList(Prefs.SPEEDS).indexOf(Prefs.transitionSpeed(this)));
        speed.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override public void onItemSelected(AdapterView<?> p, View v, int pos, long id) { Prefs.set(SettingsActivity.this, "transitionSpeed", Prefs.SPEEDS[pos]); }
            @Override public void onNothingSelected(AdapterView<?> p) {}
        });
        ui.note("Any style: normal 0.7 s, slow 1.3 s, slower 2 s. Only the picture; the level switches at once either way.");

        // ---- game (#28)
        ui.section("Spindash");
        RadioGroup spin = new RadioGroup(this);
        spin.addView(ui.radio("Modern (Sonic 2 style)", "Hold down, tap jump to rev, let go of down (default)", 1));
        spin.addView(ui.radio("Classic (Sega CD)", "Hold down + jump, let go of down; also the original air speed cap", 2));
        spin.check("classic".equals(Prefs.spindash(this)) ? 2 : 1);
        spin.setOnCheckedChangeListener((g, id) -> Prefs.set(this, "spindash", id == 2 ? "classic" : "modern"));
        list.addView(spin);
        ui.section("Soundtrack");
        RadioGroup ost = new RadioGroup(this);
        ost.addView(ui.radio("JP / EU", "The original score (default)", 1));
        ost.addView(ui.radio("US", "The North American score (the Past is the same in both)", 2));
        ost.check("us".equals(Prefs.soundtrack(this)) ? 2 : 1);
        ost.setOnCheckedChangeListener((g, id) -> Prefs.set(this, "soundtrack", id == 2 ? "us" : "jp"));
        list.addView(ost);
        ui.note(inGame ? "Mode, transition, speed, spindash and soundtrack change as soon as you go back to the game."
                       : "Used from the next Play.");

        // ---- screen
        ui.section("Screen");
        RadioGroup orient = new RadioGroup(this);
        orient.addView(ui.radio("Portrait", "4:3 game on top, controls below (default)", 1));
        orient.addView(ui.radio("Landscape", "Full screen, controls on top of the game", 2));
        orient.check(startedPortrait ? 1 : 2);
        orient.setOnCheckedChangeListener((g, id) -> {
            Prefs.set(this, "orientation", id == 1 ? "portrait" : "landscape");
            updateRestart();
        });
        list.addView(orient);
        Switch full = new Switch(this);
        full.setText("Full screen (hide the status and navigation bars)");
        full.setTextColor(Ui.TEXT);
        full.setTextSize(15);
        full.setChecked(Prefs.fullscreen(this));
        full.setPadding(0, ui.dp(10), 0, ui.dp(10));
        full.setOnCheckedChangeListener((b, on) -> Prefs.set(this, "fullscreen", on ? "true" : "false"));
        list.addView(full);
        restartNote = ui.note("");
        if (inGame) restart = ui.button("Restart game now", false, v -> quit(true));
        updateRestart();

        // ---- controls
        ui.section("On-screen controls");
        RadioGroup ctl = new RadioGroup(this);
        ctl.addView(ui.radio("Auto", "Hidden while a gamepad is connected", 1));
        ctl.addView(ui.radio("Always on", null, 2));
        ctl.addView(ui.radio("Off", "Gamepad / keyboard only (the gear stays)", 3));
        String c = Prefs.controls(this);
        ctl.check("on".equals(c) ? 2 : "off".equals(c) ? 3 : 1);
        ctl.setOnCheckedChangeListener((g, id) -> Prefs.set(this, "controls", id == 2 ? "on" : id == 3 ? "off" : "auto"));
        list.addView(ctl);

        Switch haptics = new Switch(this);
        haptics.setText("Vibrate on button press");
        haptics.setTextColor(Ui.TEXT);
        haptics.setTextSize(15);
        haptics.setChecked(Prefs.haptics(this));
        haptics.setPadding(0, ui.dp(10), 0, ui.dp(10));
        haptics.setOnCheckedChangeListener((b, on) -> Prefs.set(this, "haptics", on ? "true" : "false"));
        list.addView(haptics);

        TextView opLabel = ui.note("");
        SeekBar opacity = new SeekBar(this);
        opacity.setMax(100);
        opacity.setProgress(Prefs.opacity(this));
        opLabel.setText("Landscape overlay opacity: " + Prefs.opacity(this) + "%");
        opacity.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar s, int p, boolean u) {
                int v = Math.max(10, p);
                Prefs.set(SettingsActivity.this, "opacity", String.valueOf(v));
                opLabel.setText("Landscape overlay opacity: " + v + "%");
            }
            public void onStartTrackingTouch(SeekBar s) {}
            public void onStopTrackingTouch(SeekBar s) {}
        });
        list.addView(opacity);

        ui.section("Buttons");
        ui.note(BUTTON_HELP + "\nIn the menus B is back.");

        // ---- data
        ui.section("Game data");
        dataStatus = ui.note("");
        updateDataStatus();
        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(100);
        progress.setVisibility(View.GONE);
        list.addView(progress, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(24)));
        ui.button("Re-import Data.rsdk…", false, v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, REQ_PICK);
        });
        ui.note("Game folder (saves, settings.ini, mods):\n" + Prefs.gameDir(this).getAbsolutePath());

        ui.section("About");
        ui.note("Sonic CD TimeFlash " + BuildConfig.VERSION_NAME + " (" + BuildConfig.VERSION_CODE + "). Fan mod on the RSDKv3 "
                + "decompilation (RSDKModding). Not affiliated with SEGA; uses your own game data. Non-commercial.");

        if (inGame) ui.button("Quit to front screen", false, v -> quit(false));
        else ui.button("Done", false, v -> finish());
        setContentView(scroll);
    }

    private void quit(boolean relaunch) {
        Prefs.set(this, "relaunch", relaunch ? "1" : "0");
        GameActivity.sQuitRequested = true;
        finish();
    }

    private void updateRestart() {
        boolean changed = Prefs.portrait(this) != startedPortrait;
        restartNote.setText(changed ? (inGame ? "The orientation changes when the game restarts." : "Used from the next Play.") : "");
        restartNote.setVisibility(changed ? View.VISIBLE : View.GONE);
        if (restart != null) restart.setVisibility(changed ? View.VISIBLE : View.GONE);
    }

    private void updateDataStatus() {
        File f = Prefs.dataFile(this);
        dataStatus.setText(f.isFile() ? String.format("Data.rsdk: %.0f MB", f.length() / 1048576.0) : "Data.rsdk: missing");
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
                        dataStatus.append(" (new copy: restart the game to use it)");
                        if (restart != null) restart.setVisibility(View.VISIBLE);
                    }
                }
            }
        });
    }
}
