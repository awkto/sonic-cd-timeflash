package dev.awkto.timeflash;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.view.ViewGroup;
import android.widget.AdapterView;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.TextView;

import java.util.Arrays;
import java.util.List;

/**
 * Front screen (launcher). Without data: asks once for Data.rsdk and copies it in. With data: Mode, Transition,
 * Start level and Play, all remembered. Kept simple and native so it can shrink to data import + device settings if
 * in-engine menus replace it later (issue #25).
 */
public class FrontActivity extends Activity {
    private static final int REQ_PICK = 1;
    private TextView status;
    private ProgressBar progress;
    private Button pick;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
    }

    @Override
    protected void onResume() {
        super.onResume();
        // "Restart game" on the in-game settings page: the game process ended, start it again with the new settings
        if ("1".equals(Prefs.get(this, "relaunch", "0"))) {
            Prefs.set(this, "relaunch", "0");
            if (Prefs.hasData(this)) play();
        }
        if (progress == null || progress.getVisibility() != View.VISIBLE)
            show(); // rebuilt every time: the settings page (game process) may have changed mode / transition
    }

    private void show() {
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Ui.BG);
        scroll.setFillViewport(true);
        LinearLayout list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        Ui ui = new Ui(this, list);
        list.setPadding(ui.dp(22), ui.dp(28), ui.dp(22), ui.dp(28));
        scroll.addView(list);
        ui.heading("Sonic CD TimeFlash", 28);
        TextView sub = ui.note("Instant time travel for Sonic CD · " + BuildConfig.VERSION_NAME);
        sub.setPadding(0, 0, 0, ui.dp(8));
        if (Prefs.hasData(this)) buildFront(ui);
        else buildImport(ui);
        setContentView(scroll);
    }

    // ---- first start: data import
    private void buildImport(Ui ui) {
        ui.section("Game data");
        ui.note("TimeFlash needs the Data.rsdk from your own copy of Sonic CD (2011: Steam, Android or iOS release). "
                + "Pick it once; it is copied into the app (about 75 MB) and never leaves your phone.");
        pick = ui.button("Locate Data.rsdk", true, v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, REQ_PICK);
        });
        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(100);
        progress.setVisibility(View.GONE);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(24));
        lp.topMargin = ui.dp(14);
        ui.list.addView(progress, lp);
        status = ui.note("");
        ui.note("Folder: " + Prefs.gameDir(this).getAbsolutePath());
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ_PICK || res != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        pick.setEnabled(false);
        progress.setVisibility(View.VISIBLE);
        progress.setProgress(0);
        status.setText("Copying Data.rsdk…");
        DataImporter.importAsync(this, uri, new DataImporter.Listener() {
            @Override public void onProgress(int p) { progress.setProgress(p); status.setText("Copying Data.rsdk… " + p + "%"); }
            @Override public void onDone(String err) {
                progress.setVisibility(View.GONE);
                pick.setEnabled(true);
                if (err != null) status.setText(err);
                else show();
            }
        });
    }

    // ---- front screen
    private void buildFront(Ui ui) {
        ui.section("Mode");
        RadioGroup modes = new RadioGroup(this);
        String cur = Prefs.mode(this);
        for (int i = 0; i < Prefs.MODES.length; i++) {
            modes.addView(ui.radio(Prefs.MODE_TITLES[i], Prefs.MODE_HINTS[i], 100 + i));
            if (Prefs.MODES[i].equals(cur)) modes.check(100 + i);
        }
        if (modes.getCheckedRadioButtonId() == -1) modes.check(100);
        modes.setOnCheckedChangeListener((g, id) -> Prefs.set(this, "mode", Prefs.MODES[id - 100]));
        ui.list.addView(modes);

        ui.section("Transition");
        List<String> tTitles = Arrays.asList(Prefs.TRANSITION_TITLES);
        Spinner trans = ui.spinner(tTitles, Arrays.asList(Prefs.TRANSITIONS).indexOf(Prefs.transition(this)));
        trans.setOnItemSelectedListener(new Sel(i -> Prefs.set(this, "transition", Prefs.TRANSITIONS[i])));

        ui.section("Start at");
        List<Prefs.Stage> stages = Prefs.stages();
        int sel = 0;
        for (int i = 0; i < stages.size(); i++)
            if (stages.get(i).folder.equals(Prefs.startStage(this))) sel = i;
        Spinner start = ui.spinner(stages, sel);
        start.setOnItemSelectedListener(new Sel(i -> Prefs.set(this, "startStage", stages.get(i).folder)));
        ui.note("A level skips the title, menu and character select (Sonic, 3 lives, nothing is saved).");

        ui.button("Play", true, v -> play());
        ui.button("Settings", false, v -> startActivity(new Intent(this, SettingsActivity.class)));
        ui.note("Touch: A jump · B time travel · X pick Past · Y pick Future · Start pause · gear settings.\n"
                + "Gamepad: A/B/X jump · LB Past · RB Future · Y travel · Start pause · Select settings.");
    }

    private boolean starting = false;

    /** Starts the game once the previous game process (":game") has ended, so the engine always starts fresh. */
    private void play() {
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
                startActivity(new Intent(FrontActivity.this, GameActivity.class));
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

    /** OnItemSelectedListener as a lambda (the initial callback just stores the current value again) */
    private static final class Sel implements AdapterView.OnItemSelectedListener {
        interface F { void on(int i); }
        private final F f;
        Sel(F f) { this.f = f; }
        @Override public void onItemSelected(AdapterView<?> p, View v, int pos, long id) { f.on(pos); }
        @Override public void onNothingSelected(AdapterView<?> p) {}
    }
}
