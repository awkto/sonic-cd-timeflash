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
import android.widget.ImageButton;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.List;

/**
 * Front screen (launcher). Without data: asks once for Data.rsdk and copies it in. With data (#30): a text logo, the
 * mode as four cards (one line about the selected one), Transition and Start at pickers, a big Play and the settings gear,
 * all remembered, on one portrait screen. Kept simple and native so it can shrink to data import + device settings if
 * in-engine menus replace it later (issue #25).
 */
public class FrontActivity extends Activity {
    private static final int REQ_PICK = 1;
    private TextView status;
    private ProgressBar progress;
    private TextView pick;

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
        Ui ui = new Ui(this);
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Ui.BG);
        scroll.setFillViewport(true);
        LinearLayout page = ui.column();
        page.setPadding(ui.dp(20), ui.dp(12), ui.dp(20), ui.dp(20));
        scroll.addView(page, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // top bar: version on the left, the settings gear on the right (front screen only once data is in)
        LinearLayout bar = ui.row();
        TextView ver = ui.text("v" + BuildConfig.VERSION_NAME, 12, Ui.DIM, true);
        ver.setBackground(Ui.rounded(Ui.SURFACE, ui.dp(10), ui.dp(1), Ui.OUTLINE));
        ver.setPadding(ui.dp(10), ui.dp(4), ui.dp(10), ui.dp(4));
        bar.addView(ver);
        bar.addView(new View(this), new LinearLayout.LayoutParams(0, 1, 1f));
        if (Prefs.hasData(this)) {
            ImageButton gear = ui.iconButton(R.drawable.ic_gear, "Settings", v -> startActivity(new Intent(this, SettingsActivity.class)));
            bar.addView(gear, new LinearLayout.LayoutParams(ui.dp(48), ui.dp(48)));
        } else {
            bar.setMinimumHeight(ui.dp(48));
        }
        page.addView(bar);

        page.addView(spacer(1f));
        page.addView(ui.titleBlock("Instant time travel for Sonic CD", 1f));
        page.addView(spacer(1f));
        if (Prefs.hasData(this)) buildFront(ui, page);
        else buildImport(ui, page);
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
        if (req != REQ_PICK || res != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        pick.setEnabled(false);
        pick.setAlpha(0.5f);
        progress.setVisibility(View.VISIBLE);
        progress.setProgress(0);
        status.setVisibility(View.VISIBLE);
        status.setText("Copying Data.rsdk\u2026");
        DataImporter.importAsync(this, uri, new DataImporter.Listener() {
            @Override public void onProgress(int p) { progress.setProgress(p); status.setText("Copying Data.rsdk\u2026 " + p + "%"); }
            @Override public void onDone(String err) {
                progress.setVisibility(View.GONE);
                pick.setEnabled(true);
                pick.setAlpha(1f);
                if (err != null) status.setText(err);
                else show();
            }
        });
    }

    // ---- front screen (#30): mode cards, two pickers, a big Play
    private void buildFront(Ui ui, LinearLayout page) {
        page.addView(ui.label("Mode"));
        int mi = Prefs.modeIndex(Prefs.mode(this));
        TextView hint = ui.text(Prefs.MODE_HINTS[mi], 13, Ui.DIM, false);
        hint.setGravity(android.view.Gravity.CENTER);
        page.addView(ui.segmented(Prefs.MODE_TITLES, Prefs.MODE_CAPTIONS, mi, true, i -> {
            Prefs.set(this, "mode", Prefs.MODES[i]);
            hint.setText(Prefs.MODE_HINTS[i]);
        }));
        hint.setPadding(ui.dp(8), ui.dp(8), ui.dp(8), 0);
        page.addView(hint);

        LinearLayout card = ui.card();
        page.addView(card, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(14)));
        ui.addRow(card, ui.multiPickerRow("Transition", Prefs.TRANSITION_TITLES, transitionTicks(),
                ticked -> Prefs.transitionLabel(setTransitions(ticked))));
        List<Prefs.Stage> stages = Prefs.stages();
        String[] stageTitles = new String[stages.size()];
        int sel = 0;
        for (int i = 0; i < stages.size(); i++) {
            stageTitles[i] = stages.get(i).title;
            if (stages.get(i).folder.equals(Prefs.startStage(this))) sel = i;
        }
        ui.addRow(card, ui.pickerRow("Start at", stageTitles, sel, i -> Prefs.set(this, "startStage", stages.get(i).folder)));

        page.addView(spacer(1.4f));
        TextView play = ui.button("\u25B6  PLAY", Ui.PRIMARY, v -> play());
        page.addView(play, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(72), 0));
        TextView help = ui.text("A jump \u00B7 X Past \u00B7 Y Present \u00B7 B Future \u00B7 gear: settings", 12, Ui.DIM, false);
        help.setGravity(android.view.Gravity.CENTER);
        page.addView(help, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(12)));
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

    // #44: the Transition picker ticks one style or several (a random one of them on every time travel)
    private boolean[] transitionTicks() {
        java.util.List<String> l = Prefs.transitionList(Prefs.transition(this));
        boolean[] t = new boolean[Prefs.TRANSITIONS.length];
        for (int i = 0; i < t.length; i++) t[i] = l.contains(Prefs.TRANSITIONS[i]);
        return t;
    }

    private String setTransitions(boolean[] ticked) {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < ticked.length; i++)
            if (ticked[i]) b.append(b.length() > 0 ? "," : "").append(Prefs.TRANSITIONS[i]);
        String v = b.length() > 0 ? b.toString() : Prefs.DEFAULT_TRANSITION;
        Prefs.set(this, "transition", v);
        return v;
    }
}
