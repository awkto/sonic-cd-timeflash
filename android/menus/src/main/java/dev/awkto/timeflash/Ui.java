package dev.awkto.timeflash;

import dev.awkto.timeflash.menus.R;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

/**
 * TimeFlash UI kit (#30): the dark, compact, game-like look of the front screen and the settings page, built in code
 * (no layouts, no androidx). Kept generic on purpose so in-app menus that later replace the in-game ones (#25) can
 * reuse the same pieces: title block, section cards, segmented controls, picker rows, switch rows, slider rows, buttons.
 *
 * Every builder returns a detached view; the caller adds it where it belongs.
 */
final class Ui {
    // ---- palette (also in res/values/colors.xml): deep night blue, Sonic CD gold accent, time-warp blue secondary
    static final int BG = Color.rgb(13, 15, 30), SURFACE = Color.rgb(24, 27, 50), SURFACE_HI = Color.rgb(34, 38, 70),
            OUTLINE = Color.rgb(48, 53, 92), ACCENT = Color.rgb(255, 196, 41), ACCENT_DEEP = Color.rgb(255, 140, 26),
            ON_ACCENT = Color.rgb(34, 22, 0), BLUE = Color.rgb(77, 141, 255), TEXT = Color.rgb(240, 241, 250),
            DIM = Color.rgb(150, 155, 190), DANGER = Color.rgb(255, 107, 107);
    /** kept for the touch controls and older callers */
    static final int CARD = SURFACE, SECTION = DIM;

    final Activity a;

    Ui(Activity a) { this.a = a; }

    int dp(float v) { return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, a.getResources().getDisplayMetrics()); }

    static GradientDrawable rounded(int fill, float radiusPx, int strokeW, int stroke) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(radiusPx);
        if (strokeW > 0) g.setStroke(strokeW, stroke);
        return g;
    }

    /** ripple on top of a background, for every tappable surface */
    static Drawable ripple(Drawable content, Drawable mask) {
        return new RippleDrawable(ColorStateList.valueOf(Color.argb(60, 255, 255, 255)), content, mask);
    }

    LinearLayout.LayoutParams lp(int w, int h, int topMargin) {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(w, h);
        p.topMargin = topMargin;
        return p;
    }

    LinearLayout column() {
        LinearLayout l = new LinearLayout(a);
        l.setOrientation(LinearLayout.VERTICAL);
        return l;
    }

    LinearLayout row() {
        LinearLayout l = new LinearLayout(a);
        l.setOrientation(LinearLayout.HORIZONTAL);
        l.setGravity(Gravity.CENTER_VERTICAL);
        return l;
    }

    TextView text(String t, float sp, int color, boolean bold) {
        TextView v = new TextView(a);
        v.setText(t);
        v.setTextSize(sp);
        v.setTextColor(color);
        if (bold) v.setTypeface(Typeface.DEFAULT_BOLD);
        return v;
    }

    /** small spaced caps label above a group */
    TextView label(String t) {
        TextView v = text(t.toUpperCase(), 12, DIM, true);
        v.setLetterSpacing(0.12f);
        v.setPadding(dp(4), 0, 0, dp(6));
        return v;
    }

    /** the text-only logo: "SONIC CD" spaced, "TIMEFLASH" big italic gold, a tagline. No game art. */
    LinearLayout titleBlock(String tagline, float scale) {
        LinearLayout c = column();
        c.setGravity(Gravity.CENTER_HORIZONTAL);
        TextView top = text("SONIC CD", 14 * scale, BLUE, true);
        top.setLetterSpacing(0.6f);
        top.setGravity(Gravity.CENTER);
        c.addView(top);
        TextView big = text("TIMEFLASH", 44 * scale, ACCENT, false);
        big.setTypeface(Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD_ITALIC));
        big.setLetterSpacing(0.02f);
        // no blurred text shadow (setShadowLayer): with the gradient shader it reliably took down the emulator's swiftshader GPU host
        big.setGravity(Gravity.CENTER);
        big.measure(0, 0);
        big.getPaint().setShader(new LinearGradient(0, 0, 0, big.getMeasuredHeight(),
                new int[] { Color.rgb(255, 236, 140), ACCENT, ACCENT_DEEP }, new float[] { 0f, 0.5f, 1f }, Shader.TileMode.CLAMP));
        c.addView(big);
        // a thin speed line under the logo
        View line = new View(a);
        line.setBackground(new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT,
                new int[] { Color.TRANSPARENT, BLUE, ACCENT, Color.TRANSPARENT }));
        c.addView(line, lp(dp(220 * scale), dp(3), dp(2)));
        if (tagline != null) {
            TextView tg = text(tagline, 14, DIM, false);
            tg.setGravity(Gravity.CENTER);
            c.addView(tg, lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, dp(8)));
        }
        return c;
    }

    /** a rounded surface card that holds rows; rows are separated by thin dividers via {@link #addRow} */
    LinearLayout card() {
        LinearLayout c = column();
        c.setBackground(rounded(SURFACE, dp(16), dp(1), OUTLINE));
        c.setPadding(dp(14), dp(4), dp(14), dp(4));
        return c;
    }

    void addRow(LinearLayout card, View row) {
        if (card.getChildCount() > 0) {
            View d = new View(a);
            d.setBackgroundColor(OUTLINE);
            card.addView(d, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 1));
        }
        card.addView(row, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    /** "Section label" + card, appended to a parent column; returns the card */
    LinearLayout section(LinearLayout parent, String title) {
        parent.addView(label(title), lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, dp(22)));
        LinearLayout c = card();
        parent.addView(c, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        return c;
    }

    // ---- segmented control

    interface OnPick { void on(int index); }

    /**
     * Equal-width segments in a pill track; the selected one is filled with the accent. Each segment has a title and an
     * optional small caption (null = title only). {@code tall} gives card-like segments (front screen mode picker).
     */
    LinearLayout segmented(String[] titles, String[] captions, int selected, boolean tall, OnPick pick) {
        LinearLayout track = row();
        track.setBackground(rounded(BG, dp(tall ? 16 : 12), dp(1), OUTLINE));
        track.setPadding(dp(4), dp(4), dp(4), dp(4));
        final TextView[][] parts = new TextView[titles.length][2];
        final LinearLayout[] segs = new LinearLayout[titles.length];
        for (int i = 0; i < titles.length; i++) {
            LinearLayout s = column();
            s.setGravity(Gravity.CENTER);
            s.setPadding(dp(4), dp(tall ? 10 : 7), dp(4), dp(tall ? 10 : 7));
            TextView t = text(titles[i], tall ? 16 : 14, TEXT, true);
            t.setGravity(Gravity.CENTER);
            t.setSingleLine(true);
            if (titles.length >= 5) { // five segments (the play modes) on a narrow phone: shrink the text rather than cut it
                t.setAutoSizeTextTypeUniformWithConfiguration(10, tall ? 16 : 14, 1, TypedValue.COMPLEX_UNIT_SP);
                s.addView(t, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
            } else {
                t.setEllipsize(TextUtils.TruncateAt.END);
                s.addView(t);
            }
            parts[i][0] = t;
            if (captions != null && captions[i] != null) {
                TextView c = text(captions[i], 11, DIM, false);
                c.setGravity(Gravity.CENTER);
                c.setSingleLine(true);
                c.setEllipsize(TextUtils.TruncateAt.END);
                s.addView(c);
                parts[i][1] = c;
            }
            final int idx = i;
            s.setOnClickListener(v -> {
                styleSegments(segs, parts, idx, tall);
                pick.on(idx);
            });
            s.setContentDescription(titles[i]);
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            if (i > 0) p.leftMargin = dp(4);
            track.addView(s, p);
            segs[i] = s;
        }
        styleSegments(segs, parts, selected, tall);
        return track;
    }

    private void styleSegments(LinearLayout[] segs, TextView[][] parts, int sel, boolean tall) {
        float r = dp(tall ? 12 : 9);
        for (int i = 0; i < segs.length; i++) {
            boolean on = i == sel;
            segs[i].setSelected(on);
            GradientDrawable bg = on ? rounded(ACCENT, r, 0, 0) : rounded(tall ? SURFACE : Color.TRANSPARENT, r, 0, 0);
            segs[i].setBackground(ripple(bg, rounded(Color.WHITE, r, 0, 0)));
            parts[i][0].setTextColor(on ? ON_ACCENT : TEXT);
            if (parts[i][1] != null) parts[i][1].setTextColor(on ? Color.argb(200, 34, 22, 0) : DIM);
        }
    }

    /** label (+ optional hint) above a full-width segmented control, as a card row */
    LinearLayout segmentRow(String title, String hint, String[] titles, int selected, OnPick pick) {
        LinearLayout r = column();
        r.setPadding(0, dp(12), 0, dp(12));
        r.addView(text(title, 15, TEXT, true));
        final TextView h = hint == null ? null : text(hint, 13, DIM, false);
        if (h != null) r.addView(h, lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, dp(2)));
        r.addView(segmented(titles, null, selected, false, pick),
                lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, dp(10)));
        r.setTag(h);
        return r;
    }

    // ---- picker row: "Title ........ Value ▾", opens a single-choice dialog

    LinearLayout pickerRow(String title, String[] items, int selected, OnPick pick) {
        LinearLayout r = row();
        r.setMinimumHeight(dp(56));
        r.setPadding(dp(2), dp(8), dp(2), dp(8));
        TextView t = text(title, 15, TEXT, true);
        r.addView(t, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView val = text(items[Math.max(0, selected)], 15, ACCENT, true);
        val.setSingleLine(true);
        val.setEllipsize(TextUtils.TruncateAt.END);
        val.setGravity(Gravity.END);
        LinearLayout.LayoutParams vp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        vp.leftMargin = dp(12);
        r.addView(val, vp);
        val.setMaxWidth(dp(220));
        TextView chev = text("▾", 16, DIM, false);
        chev.setPadding(dp(8), 0, 0, 0);
        r.addView(chev);
        r.setBackground(ripple(null, rounded(Color.WHITE, dp(10), 0, 0)));
        final int[] cur = { Math.max(0, selected) };
        r.setOnClickListener(v -> new AlertDialog.Builder(a, R.style.tf_Dialog)
                .setTitle(title)
                .setSingleChoiceItems(items, cur[0], (d, which) -> {
                    cur[0] = which;
                    val.setText(items[which]);
                    pick.on(which);
                    d.dismiss();
                })
                .setNegativeButton("Cancel", null)
                .show());
        r.setContentDescription(title);
        return r;
    }

    // ---- multi-choice picker row (#44): "Title ........ Value ▾", opens a dialog with checkboxes

    interface OnMulti { String on(boolean[] checked); } // returns the new value text

    LinearLayout multiPickerRow(String title, String[] items, boolean[] checked, OnMulti pick) {
        LinearLayout r = row();
        r.setMinimumHeight(dp(56));
        r.setPadding(dp(2), dp(8), dp(2), dp(8));
        r.addView(text(title, 15, TEXT, true), new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView val = text(pick.on(checked.clone()), 15, ACCENT, true);
        val.setSingleLine(true);
        val.setEllipsize(TextUtils.TruncateAt.END);
        val.setGravity(Gravity.END);
        val.setMaxWidth(dp(220));
        LinearLayout.LayoutParams vp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        vp.leftMargin = dp(12);
        r.addView(val, vp);
        TextView chev = text("▾", 16, DIM, false);
        chev.setPadding(dp(8), 0, 0, 0);
        r.addView(chev);
        r.setBackground(ripple(null, rounded(Color.WHITE, dp(10), 0, 0)));
        final boolean[] cur = checked.clone();
        r.setOnClickListener(v -> {
            final boolean[] work = cur.clone();
            new AlertDialog.Builder(a, R.style.tf_Dialog)
                    .setTitle(title + ": tick several for a random one each time")
                    .setMultiChoiceItems(items, work, (d, which, on) -> work[which] = on)
                    .setPositiveButton("OK", (d, w) -> {
                        boolean any = false;
                        for (boolean b : work) any |= b;
                        if (!any) return; // nothing ticked: keep the old choice
                        System.arraycopy(work, 0, cur, 0, cur.length);
                        val.setText(pick.on(cur.clone()));
                    })
                    .setNegativeButton("Cancel", null)
                    .show();
        });
        r.setContentDescription(title);
        return r;
    }

    // ---- chip grid (#44): toggle chips in rows of {@code perRow}, at least one stays on

    interface OnChips { void on(boolean[] checked); }

    LinearLayout chipGrid(String[] titles, boolean[] checked, int perRow, OnChips change) {
        LinearLayout grid = column();
        grid.setPadding(0, dp(4), 0, dp(12));
        final boolean[] cur = checked.clone();
        final TextView[] chips = new TextView[titles.length];
        LinearLayout line = null;
        for (int i = 0; i < titles.length; i++) {
            if (i % perRow == 0) {
                line = row();
                grid.addView(line, lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, i == 0 ? 0 : dp(8)));
            }
            TextView c = text(titles[i], 14, TEXT, true);
            c.setGravity(Gravity.CENTER);
            c.setSingleLine(true);
            c.setEllipsize(TextUtils.TruncateAt.END);
            c.setPadding(dp(8), dp(9), dp(8), dp(9));
            c.setClickable(true);
            c.setContentDescription(titles[i]);
            final int idx = i;
            c.setOnClickListener(v -> {
                boolean on = !cur[idx];
                if (!on) {
                    int n = 0;
                    for (boolean b : cur) if (b) n++;
                    if (n <= 1) return; // keep at least one
                }
                cur[idx] = on;
                styleChip(chips[idx], on);
                change.on(cur.clone());
            });
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            if (i % perRow > 0) p.leftMargin = dp(8);
            line.addView(c, p);
            chips[i] = c;
            styleChip(c, cur[i]);
        }
        // pad the last line so the chips keep their width
        for (int i = titles.length; i % perRow != 0; i++) {
            View sp = new View(a);
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, 1, 1f);
            p.leftMargin = dp(8);
            line.addView(sp, p);
        }
        return grid;
    }

    private void styleChip(TextView c, boolean on) {
        float r = dp(18);
        GradientDrawable bg = on ? rounded(ACCENT, r, 0, 0) : rounded(BG, r, dp(1), OUTLINE);
        c.setBackground(ripple(bg, rounded(Color.WHITE, r, 0, 0)));
        c.setTextColor(on ? ON_ACCENT : TEXT);
        c.setText((on ? "\u2713 " : "") + c.getContentDescription());
        c.setSelected(on);
    }

    // ---- switch row

    interface OnToggle { void on(boolean checked); }

    LinearLayout switchRow(String title, String hint, boolean checked, OnToggle t) {
        LinearLayout r = row();
        r.setMinimumHeight(dp(56));
        r.setPadding(dp(2), dp(10), 0, dp(10));
        LinearLayout texts = column();
        texts.addView(text(title, 15, TEXT, true));
        if (hint != null) texts.addView(text(hint, 13, DIM, false));
        r.addView(texts, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        Switch s = new Switch(a);
        s.setChecked(checked);
        int[][] states = { { android.R.attr.state_checked }, {} };
        s.setThumbTintList(new ColorStateList(states, new int[] { ACCENT, Color.rgb(200, 202, 220) }));
        s.setTrackTintList(new ColorStateList(states, new int[] { Color.argb(140, 255, 196, 41), OUTLINE }));
        s.setOnCheckedChangeListener((b, on) -> t.on(on));
        s.setContentDescription(title);
        r.addView(s);
        r.setOnClickListener(v -> s.toggle());
        return r;
    }

    // ---- slider row: title + live value on one line, the bar below

    interface OnSlide { String on(int value); }

    LinearLayout sliderRow(String title, int max, int value, OnSlide s) {
        LinearLayout r = column();
        r.setPadding(dp(2), dp(12), 0, dp(8));
        LinearLayout top = row();
        top.addView(text(title, 15, TEXT, true), new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView val = text("", 15, ACCENT, true);
        top.addView(val);
        r.addView(top);
        SeekBar bar = new SeekBar(a);
        bar.setMax(max);
        bar.setProgress(value);
        bar.setProgressTintList(ColorStateList.valueOf(ACCENT));
        bar.setThumbTintList(ColorStateList.valueOf(ACCENT));
        bar.setProgressBackgroundTintList(ColorStateList.valueOf(OUTLINE));
        val.setText(s.on(value));
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar b, int p, boolean fromUser) { if (fromUser) val.setText(s.on(p)); }
            public void onStartTrackingTouch(SeekBar b) {}
            public void onStopTrackingTouch(SeekBar b) {}
        });
        bar.setContentDescription(title);
        r.addView(bar, lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, dp(6)));
        return r;
    }

    /** a plain text row (status line, path, help) inside a card */
    TextView infoRow(String t) {
        TextView v = text(t, 13, DIM, false);
        v.setPadding(dp(2), dp(12), dp(2), dp(12));
        v.setLineSpacing(dp(2), 1f);
        return v;
    }

    // ---- buttons

    static final int PRIMARY = 0, SECONDARY = 1, DANGER_OUTLINE = 2;

    TextView button(String t, int kind, View.OnClickListener l) {
        TextView b = text(t, kind == PRIMARY ? 20 : 15, kind == PRIMARY ? ON_ACCENT : kind == DANGER_OUTLINE ? DANGER : TEXT, true);
        b.setGravity(Gravity.CENTER);
        b.setAllCaps(false);
        if (kind == PRIMARY) b.setLetterSpacing(0.06f);
        float r = dp(kind == PRIMARY ? 18 : 14);
        GradientDrawable bg;
        if (kind == PRIMARY) {
            bg = new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[] { Color.rgb(255, 214, 92), ACCENT, ACCENT_DEEP });
            bg.setCornerRadius(r);
        } else if (kind == DANGER_OUTLINE) {
            bg = rounded(Color.TRANSPARENT, r, dp(1.5f), Color.argb(170, 255, 107, 107));
        } else {
            bg = rounded(SURFACE_HI, r, dp(1), OUTLINE);
        }
        b.setBackground(ripple(bg, rounded(Color.WHITE, r, 0, 0)));
        // no elevation shadow (kept flat; the emulator's swiftshader GPU host was flaky with the new screens, see docs/platforms.md "Android app")
        b.setClickable(true);
        b.setFocusable(true);
        b.setOnClickListener(l);
        return b;
    }

    /** round icon button (gear, back) */
    ImageButton iconButton(int drawable, String desc, View.OnClickListener l) {
        ImageButton b = new ImageButton(a);
        b.setImageResource(drawable);
        b.setImageTintList(ColorStateList.valueOf(TEXT));
        b.setBackground(ripple(rounded(SURFACE, dp(24), dp(1), OUTLINE), rounded(Color.WHITE, dp(24), 0, 0)));
        b.setContentDescription(desc);
        b.setScaleType(android.widget.ImageView.ScaleType.CENTER);
        b.setOnClickListener(l);
        return b;
    }

    /** content column capped at a readable width and centered (landscape, tablets) */
    FrameLayout centered(View content, int maxWidthDp) {
        FrameLayout f = new FrameLayout(a) {
            @Override protected void onMeasure(int w, int h) {
                int max = dp(maxWidthDp), width = MeasureSpec.getSize(w);
                FrameLayout.LayoutParams p = (FrameLayout.LayoutParams) content.getLayoutParams();
                p.width = Math.min(width, max);
                super.onMeasure(w, h);
            }
        };
        f.addView(content, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER_HORIZONTAL));
        return f;
    }
}
