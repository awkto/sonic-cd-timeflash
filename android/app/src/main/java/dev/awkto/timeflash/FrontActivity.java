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
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.List;

/**
 * Launcher. Without data: asks once for Data.rsdk and copies it in. With data it starts the game straight away, which opens on
 * the in-game TimeFlash title with the save slots (the mode is picked per slot there; the transition, a quick play stage and the
 * rest are on the settings page). It stays below the game in the task only to come back to: when the game ends (Quit on the
 * title, Back on the title, "Quit game" in the settings) it closes too, so the app is gone; "Restart game now" starts it again.
 */
public class FrontActivity extends Activity {
    private static final int REQ_PICK = 1;
    private static final String STATE_LAUNCHED = "launched";
    private TextView status;
    private ProgressBar progress;
    private TextView pick;
    /** the game was started from here; coming back means it ended */
    private boolean launched = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (savedInstanceState != null) launched = savedInstanceState.getBoolean(STATE_LAUNCHED, false);
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putBoolean(STATE_LAUNCHED, launched);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (progress != null && progress.getVisibility() == View.VISIBLE) return; // an import is running
        // "Restart game now" on the in-game settings page: the game process ended, start it again with the new settings
        boolean relaunch = "1".equals(Prefs.get(this, "relaunch", "0"));
        if (relaunch) Prefs.set(this, "relaunch", "0");
        if (Prefs.hasData(this)) {
            if (launched && !relaunch && !starting) {
                finish(); // the game ended: close the app
                return;
            }
            showSplash();
            play();
        } else {
            show();
        }
    }

    /** the logo on the app's background while the game starts (no flash of an empty window) */
    private void showSplash() {
        Ui ui = new Ui(this);
        LinearLayout page = ui.column();
        page.setBackgroundColor(Ui.BG);
        page.setGravity(android.view.Gravity.CENTER);
        page.setPadding(ui.dp(20), ui.dp(20), ui.dp(20), ui.dp(20));
        page.addView(ui.titleBlock("Instant time travel for Sonic CD", 1f));
        setContentView(page);
    }

    private void show() {
        Ui ui = new Ui(this);
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Ui.BG);
        scroll.setFillViewport(true);
        LinearLayout page = ui.column();
        page.setPadding(ui.dp(20), ui.dp(12), ui.dp(20), ui.dp(20));
        scroll.addView(page, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // top bar: the version
        LinearLayout bar = ui.row();
        TextView ver = ui.text("v" + BuildConfig.VERSION_NAME, 12, Ui.DIM, true);
        ver.setBackground(Ui.rounded(Ui.SURFACE, ui.dp(10), ui.dp(1), Ui.OUTLINE));
        ver.setPadding(ui.dp(10), ui.dp(4), ui.dp(10), ui.dp(4));
        bar.addView(ver);
        bar.setMinimumHeight(ui.dp(48));
        page.addView(bar);

        page.addView(spacer(1f));
        page.addView(ui.titleBlock("Instant time travel for Sonic CD", 1f));
        page.addView(spacer(1f));
        buildImport(ui, page);
        setContentView(scroll);
    }

    private View spacer(float weight) {
        View v = new View(this);
        v.setLayoutParams(new LinearLayout.LayoutParams(1, 0, weight));
        v.setMinimumHeight((int) (16 * getResources().getDisplayMetrics().density));
        return v;
    }

    // ---- first start: data import
    private void buildImport(Ui ui, LinearLayout page) {
        LinearLayout card = ui.section(page, "Game data");
        ui.addRow(card, ui.infoRow("TimeFlash needs the Data.rsdk from your own copy of Sonic CD (2011: Steam, Android or iOS release). "
                + "Pick it once; it is copied into the app (about 75 MB) and never leaves your phone."));
        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(100);
        progress.setVisibility(View.GONE);
        progress.setProgressTintList(android.content.res.ColorStateList.valueOf(Ui.ACCENT));
        card.addView(progress, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(20), ui.dp(4)));
        status = ui.text("", 14, Ui.ACCENT, true);
        status.setVisibility(View.GONE);
        card.addView(status);
        ui.addRow(card, ui.infoRow("Folder: " + Prefs.gameDir(this).getAbsolutePath()));
        page.addView(spacer(1.2f));
        pick = ui.button("Locate Data.rsdk", Ui.PRIMARY, v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, REQ_PICK);
        });
        page.addView(pick, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(68), ui.dp(8)));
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
                    showSplash();
                    play(); // straight on to the title
                }
            }
        });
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
                launched = true;
                startActivity(new Intent(FrontActivity.this, GameActivity.class));
                overridePendingTransition(0, 0);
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
