package dev.awkto.timeflash;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.content.Intent;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageButton;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Launcher and the app's own title: the 8 save slots, native Android. Without data it first asks once for Data.rsdk.
 *
 * The game never shows a menu of its own here: the engine runs in its native front mode ([TimeFlash] NativeFront, written by
 * GameFiles) and starts exactly what this screen picked ([TimeFlash] NativeStart: continue / new game / level select in a
 * slot, the original intro, or the classic menus). Where the game would go back to its title (the pause menu's Exit, game
 * over, the end of the credits) the engine quits, the game activity closes and this screen shows again with fresh slot cards.
 * Slots are read and changed by SaveSlots (the same files and rules as the engine's front end).
 */
public class FrontActivity extends Activity {
    private static final int REQ_PICK = 1;
    static final String EXTRA_START = "nativeStart";
    private TextView status;
    private ProgressBar progress;
    private TextView pick;
    private Ui ui;

    /** engine mode colours of the front end (TFFront.cpp ModeColor), by Prefs.MODES order */
    private static final int[] MODE_COLORS = { Ui.ACCENT, Color.rgb(107, 226, 154), Ui.BLUE, Color.rgb(200, 156, 255), Color.rgb(77, 224, 216), Color.rgb(217, 176, 106), Color.rgb(232, 236, 255), Color.rgb(255, 107, 107), Color.rgb(242, 160, 123) };

    @Override
    protected void onResume() {
        super.onResume();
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
        show(); // rebuilt every time: the game may have saved, the settings page may have changed things
    }

    private void show() {
        ui = new Ui(this);
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Ui.BG);
        scroll.setFillViewport(true);
        LinearLayout page = ui.column();
        page.setPadding(ui.dp(16), ui.dp(12), ui.dp(16), ui.dp(24));
        scroll.addView(ui.centered(page, 640), new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // top bar: the version on the left, the settings gear on the right (once data is in)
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

        if (Prefs.hasData(this)) {
            page.addView(ui.titleBlock(null, 0.72f), ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(4)));
            buildSlots(page);
        } else {
            page.addView(spacer(1f));
            page.addView(ui.titleBlock("Instant time travel for Sonic CD", 1f));
            page.addView(spacer(1f));
            buildImport(page);
        }
        setContentView(scroll);
    }

    private View spacer(float weight) {
        View v = new View(this);
        v.setLayoutParams(new LinearLayout.LayoutParams(1, 0, weight));
        v.setMinimumHeight((int) (16 * getResources().getDisplayMetrics().density));
        return v;
    }

    // ---- the save slots
    private void buildSlots(LinearLayout page) {
        SaveSlots saves = SaveSlots.read(Prefs.gameDir(this));
        if (saves.lastSlot >= 1) {
            SaveSlots.Slot last = saves.slot(saves.lastSlot);
            if (last.used) {
                TextView cont = ui.button("▶  Continue", Ui.PRIMARY, v -> play("continue " + last.index));
                LinearLayout c = ui.column();
                c.addView(cont, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(64)));
                TextView sub = ui.text("Slot " + last.index + " · " + last.title() + " · " + modeTitle(last.mode), 13, Ui.DIM, false);
                sub.setGravity(Gravity.CENTER);
                c.addView(sub, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(6)));
                page.addView(c, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(18)));
            }
        }
        page.addView(ui.label("Save slots"), ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(20)));
        for (int r = 0; r < SaveSlots.SLOTS / 2; r++) {
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            for (int k = 0; k < 2; k++) {
                SaveSlots.Slot s = saves.slot(r * 2 + k + 1);
                LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1f);
                if (k > 0) p.leftMargin = ui.dp(10);
                row.addView(slotCard(s, s.index == saves.lastSlot), p);
            }
            page.addView(row, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, r == 0 ? 0 : ui.dp(10)));
        }
        TextView help = ui.text("Tap a slot to play it, hold it for options (level select, mode, delete). Each slot keeps the play mode it was started in. In game: gear or Back = settings, "
                + "pause > Exit = back here.", 12, Ui.DIM, false);
        help.setGravity(Gravity.CENTER);
        page.addView(help, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(12)));
        buildExtras(page);
    }

    private View slotCard(SaveSlots.Slot s, boolean last) {
        LinearLayout c = ui.column();
        float r = ui.dp(14);
        c.setBackground(Ui.ripple(Ui.rounded(s.used ? Ui.SURFACE : Ui.BG, r, ui.dp(last ? 2 : 1), last ? Ui.ACCENT : Ui.OUTLINE),
                Ui.rounded(Color.WHITE, r, 0, 0)));
        c.setPadding(ui.dp(12), ui.dp(10), ui.dp(12), ui.dp(10));
        c.setMinimumHeight(ui.dp(118));
        LinearLayout head = ui.row();
        TextView no = ui.text("SLOT " + s.index, 11, Ui.DIM, true);
        no.setLetterSpacing(0.12f);
        head.addView(no, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        if (s.used) head.addView(modeChip(s.mode));
        c.addView(head);
        if (s.used && (s.noBoss || s.noFlightAssist)) {
            TextView rules = ui.text(rulesText(s.noBoss, s.noFlightAssist).toUpperCase(Locale.US), 10, Ui.ACCENT, true);
            rules.setLetterSpacing(0.08f);
            c.addView(rules, ui.lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(2)));
        }
        if (!s.used) {
            TextView e = ui.text("Empty", 16, Ui.DIM, true);
            c.addView(e, ui.lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(10)));
            c.addView(ui.text("+ New game", 14, Ui.ACCENT, true), ui.lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(4)));
            c.setOnClickListener(v -> newGame(s.index));
            c.setContentDescription("Slot " + s.index + ", empty");
            return c;
        }
        TextView t = ui.text(s.title() + (s.special ? " ★" : ""), 15, Ui.TEXT, true);
        t.setMaxLines(2);
        t.setEllipsize(TextUtils.TruncateAt.END);
        c.addView(t, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(6)));
        // the 7 time stones
        StringBuilder st = new StringBuilder();
        for (int i = 0; i < 7; i++) st.append(((s.stoneBits >> i) & 1) != 0 ? "◆" : "◇");
        TextView stones = ui.text(st.toString(), 13, s.stones > 0 ? Ui.BLUE : Ui.OUTLINE, false);
        stones.setLetterSpacing(0.15f);
        c.addView(stones, ui.lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(4)));
        c.addView(ui.text(s.goodCount + " Good Future" + (s.goodCount == 1 ? "" : "s") + " · ×" + s.lives, 12, Ui.DIM, false),
                ui.lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(4)));
        c.addView(ui.text(score(s.score) + " · " + time(s.secs) + (s.completed ? " · ✓" : ""), 12, Ui.DIM, false),
                ui.lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, ui.dp(2)));
        // tap: straight back into the slot; hold: the slot's options (level select, mode, overwrite, delete)
        c.setOnClickListener(v -> play("continue " + s.index));
        c.setOnLongClickListener(v -> {
            v.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
            slotMenu(s);
            return true;
        });
        c.setContentDescription("Slot " + s.index + ", " + s.title() + ", " + modeTitle(s.mode)
                + (s.noBoss || s.noFlightAssist ? ", " + rulesText(s.noBoss, s.noFlightAssist) : "") + ". Tap to continue, hold for options");
        return c;
    }

    private TextView modeChip(String mode) {
        int i = mode == null ? -1 : Prefs.modeIndexOrNeg(mode);
        int col = i >= 0 ? MODE_COLORS[i] : Ui.DIM;
        TextView chip = ui.text(modeTitle(mode).toUpperCase(Locale.US), 10, col, true);
        chip.setLetterSpacing(0.08f);
        chip.setBackground(Ui.rounded(Color.TRANSPARENT, ui.dp(8), ui.dp(1), col));
        chip.setPadding(ui.dp(7), ui.dp(1), ui.dp(7), ui.dp(1));
        return chip;
    }

    static String modeTitle(String mode) {
        if (mode == null) return "Not set";
        int i = Prefs.modeIndexOrNeg(mode);
        return i >= 0 ? Prefs.MODE_TITLES[i] : mode;
    }

    static String rulesText(boolean noBoss, boolean noFlightAssist) {
        return noBoss && noFlightAssist ? "No boss, no flight assist" : noBoss ? "No boss" : noFlightAssist ? "Sidekick flight assist off" : "No rules";
    }

    private static String score(int sc) { return String.format(Locale.US, "%,d", Math.max(0, sc)); }

    private static String time(int secs) {
        return secs >= 3600 ? String.format(Locale.US, "%d:%02d:%02d", secs / 3600, (secs / 60) % 60, secs % 60)
                            : String.format(Locale.US, "%d:%02d", secs / 60, secs % 60);
    }

    // ---- dialogs: a list of options, each with a hint line
    private interface OnChoice { void on(int index); }

    private void choose(String title, String message, String[] titles, String[] hints, boolean[] enabled, int[] colors, OnChoice pick) {
        LinearLayout list = ui.column();
        list.setPadding(ui.dp(16), ui.dp(4), ui.dp(16), ui.dp(4));
        if (message != null) {
            TextView m = ui.text(message, 13, Ui.DIM, false);
            m.setPadding(ui.dp(4), 0, ui.dp(4), ui.dp(8));
            list.addView(m);
        }
        AlertDialog[] dlg = new AlertDialog[1];
        for (int i = 0; i < titles.length; i++) {
            boolean on = enabled == null || enabled[i];
            LinearLayout row = ui.column();
            float r = ui.dp(12);
            row.setBackground(Ui.ripple(Ui.rounded(Ui.SURFACE_HI, r, ui.dp(1), colors != null && colors[i] != 0 ? colors[i] : Ui.OUTLINE),
                    Ui.rounded(Color.WHITE, r, 0, 0)));
            row.setPadding(ui.dp(14), ui.dp(10), ui.dp(14), ui.dp(10));
            row.addView(ui.text(titles[i], 16, on ? (colors != null && colors[i] != 0 ? colors[i] : Ui.TEXT) : Ui.DIM, true));
            if (hints != null && hints[i] != null) row.addView(ui.text(hints[i], 12, Ui.DIM, false));
            row.setAlpha(on ? 1f : 0.5f);
            final int idx = i;
            if (on) row.setOnClickListener(v -> {
                dlg[0].dismiss();
                pick.on(idx);
            });
            row.setContentDescription(titles[i]);
            list.addView(row, ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, i == 0 ? 0 : ui.dp(8)));
        }
        ScrollView sv = new ScrollView(this);
        sv.addView(list);
        dlg[0] = new AlertDialog.Builder(this, R.style.TfDialog).setTitle(title).setView(sv).setNegativeButton("Cancel", null).show();
    }

    private void confirm(String title, String body, String ok, Runnable yes) {
        new AlertDialog.Builder(this, R.style.TfDialog).setTitle(title).setMessage(body)
                .setPositiveButton(ok, (d, w) -> yes.run()).setNegativeButton("Cancel", null).show();
    }

    /** the five modes, the hint line of each */
    private void pickMode(String title, String message, String current, OnChoice pick) {
        String[] t = new String[Prefs.MODES.length];
        for (int i = 0; i < t.length; i++) t[i] = Prefs.MODE_TITLES[i] + (Prefs.MODES[i].equals(current) ? "  (now)" : "");
        choose(title, message, t, Prefs.MODE_HINTS, null, MODE_COLORS, pick);
    }

    private void pickLevel(String title, String message, boolean noBoss, OnChoice pick) {
        List<Prefs.Stage> st = levels(noBoss);
        String[] t = new String[st.size()];
        for (int i = 0; i < t.length; i++) t[i] = st.get(i).title;
        choose(title, message, t, null, null, null, pick);
    }

    /** the zones and acts of the level select (Prefs.stages without the title) */
    static List<Prefs.Stage> levels() { return levels(false); }

    /** #75: with No boss on, act 3 (each zone's boss act) is not in the list */
    static List<Prefs.Stage> levels(boolean noBoss) {
        List<Prefs.Stage> out = new ArrayList<>();
        for (Prefs.Stage s : Prefs.stages())
            if (!"Title".equals(s.folder) && !(noBoss && s.folder.endsWith("3C"))) out.add(s);
        return out;
    }

    private void newGame(int slot) {
        pickMode("New game · slot " + slot, "Pick how time travel works. The slot keeps this mode.", null, i -> {
            String mode = Prefs.MODES[i];
            // #73: then the rules (the slot keeps them; they start as the last ones picked), then the first level
            pickRules("Rules · slot " + slot, Prefs.noBoss(this), Prefs.noFlightAssist(this), (noBoss, noFlightAssist) -> {
                Prefs.set(this, "noBoss", noBoss ? "true" : "false");
                Prefs.set(this, "noFlightAssist", noFlightAssist ? "true" : "false");
                if ("free".equals(mode)) {
                    // Free mode: any level right away
                    pickLevel("Start at", "Free mode can start anywhere.", noBoss, li -> {
                        String folder = levels(noBoss).get(li).folder;
                        play(li == 0 ? "new " + slot + " free" : "newlevel " + slot + " free " + folder);
                    });
                } else {
                    play("new " + slot + " " + mode);
                }
            });
        });
    }

    private interface OnRules { void on(boolean noBoss, boolean noFlightAssist); }

    /** the two rules as switches, then Start / Save */
    private void pickRules(String title, boolean noBoss, boolean noFlightAssist, OnRules done) {
        boolean[] v = { noBoss, noFlightAssist };
        LinearLayout list = ui.column();
        list.setPadding(ui.dp(16), ui.dp(4), ui.dp(16), ui.dp(4));
        list.addView(ui.switchRow("No boss", "Act 3 of every zone is skipped: act 2 leads to the next zone, and the ending follows Metallic Madness 2",
                v[0], on -> v[0] = on));
        list.addView(ui.switchRow("Sidekick flight assist off", "an AI sidekick Tails does not fly or carry (no effect in Sonic CD, which has no sidekick)", v[1], on -> v[1] = on));
        ScrollView sv = new ScrollView(this);
        sv.addView(list);
        new AlertDialog.Builder(this, R.style.TfDialog).setTitle(title).setView(sv)
                .setPositiveButton("OK", (d, w) -> done.on(v[0], v[1])).setNegativeButton("Cancel", null).show();
    }

    private void slotMenu(SaveSlots.Slot s) {
        boolean levelOk = "free".equals(s.mode) || s.completed;
        String[] titles = { "Level select", "Change mode", "Rules", "New game here", "Delete" };
        String[] hints = { levelOk ? "Play any act with this slot's lives, stones and Good Futures"
                                   : "Unlocked once the game in this slot is finished (Free mode: always)",
                           "Now " + modeTitle(s.mode), "Now " + (s.noBoss || s.noFlightAssist ? rulesText(s.noBoss, s.noFlightAssist) : "none"),
                           "Start over in this slot", "Remove this save" };
        boolean[] on = { levelOk, true, true, true, true };
        int[] colors = { 0, 0, 0, 0, Ui.DANGER };
        choose("Slot " + s.index, s.title() + " · " + modeTitle(s.mode), titles, hints, on, colors, i -> {
            switch (i + 1) {
                case 1:
                    pickLevel("Level select · slot " + s.index, null, s.noBoss, li -> play("level " + s.index + " " + levels(s.noBoss).get(li).folder));
                    break;
                case 2:
                    pickMode("Change mode · slot " + s.index, "This save is " + modeTitle(s.mode) + ".", s.mode, mi -> {
                        String m = Prefs.MODES[mi];
                        if (m.equals(s.mode)) return;
                        confirm("Switch slot " + s.index + " to " + Prefs.MODE_TITLES[mi] + "?",
                                "This save is " + modeTitle(s.mode) + ". From now on it plays as " + Prefs.MODE_TITLES[mi] + " (you can switch back here).",
                                "Switch", () -> {
                                    SaveSlots.read(Prefs.gameDir(this)).setMode(s.index, m);
                                    show();
                                });
                    });
                    break;
                case 3:
                    pickRules("Rules · slot " + s.index, s.noBoss, s.noFlightAssist, (nb, nf) -> {
                        SaveSlots.read(Prefs.gameDir(this)).setRules(s.index, nb, nf);
                        show();
                    });
                    break;
                case 4:
                    confirm("Overwrite slot " + s.index + "?", s.title() + ", " + s.stones + " time stone" + (s.stones == 1 ? "" : "s") + " and "
                            + s.goodCount + " Good Future" + (s.goodCount == 1 ? "" : "s") + " will be lost.", "Overwrite", () -> newGame(s.index));
                    break;
                case 5:
                    confirm("Delete slot " + s.index + "?", s.title() + ", " + s.stones + " time stone" + (s.stones == 1 ? "" : "s") + " and "
                            + s.goodCount + " Good Future" + (s.goodCount == 1 ? "" : "s") + ". This cannot be undone.", "Delete", () -> {
                                SaveSlots.read(Prefs.gameDir(this)).delete(s.index);
                                show();
                            });
                    break;
            }
        });
    }

    // ---- extras: the original intro and the classic menus (the game's own title and menus)
    private void buildExtras(LinearLayout page) {
        LinearLayout card = ui.section(page, "Extras");
        LinearLayout intro = ui.column();
        intro.setPadding(0, ui.dp(12), 0, ui.dp(12));
        intro.addView(ui.text("Original intro", 15, Ui.TEXT, true));
        intro.addView(ui.text("The Sega logo and the 2011 title screen; Start (or the end of it) comes back here", 13, Ui.DIM, false));
        intro.addView(ui.button("Play the intro", Ui.SECONDARY, v -> play("intro")),
                ui.lp(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(46), ui.dp(10)));
        ui.addRow(card, intro);
        boolean classic = Prefs.classicMenus(this);
        ui.addRow(card, ui.switchRow("Classic menus", "A button here for the original Sega title and menus (they use slots 1-4)",
                classic, on -> {
                    Prefs.set(this, "classicMenus", on ? "true" : "false");
                    show();
                }));
        if (classic) {
            LinearLayout cm = ui.column();
            cm.setPadding(0, ui.dp(4), 0, ui.dp(12));
            cm.addView(ui.button("Start the classic menus", Ui.SECONDARY, v -> play("")),
                    new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(46)));
            ui.addRow(card, cm);
        }
    }

    // ---- first start: data import
    private void buildImport(LinearLayout page) {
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
                else show(); // on to the slots
            }
        });
    }

    private boolean starting = false;

    /**
     * Starts the game with this NativeStart (TFFront.cpp) once the previous game process (":game") has ended, so the engine
     * always starts fresh: "continue N", "new N mode", "level N folder", "newlevel N mode folder", "intro", or "" (classic menus).
     */
    private void play(String start) {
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
                startActivity(new Intent(FrontActivity.this, GameActivity.class).putExtra(EXTRA_START, start));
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
