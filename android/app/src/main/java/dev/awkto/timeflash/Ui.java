package dev.awkto.timeflash;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.Spinner;
import android.widget.TextView;

import java.util.List;

/** Small helpers for the code-built screens (front screen, settings). */
final class Ui {
    static final int BG = Color.rgb(18, 19, 28), CARD = Color.rgb(30, 32, 46), ACCENT = Color.rgb(232, 184, 48),
            TEXT = Color.rgb(236, 236, 244), DIM = Color.rgb(160, 162, 184), SECTION = Color.rgb(140, 150, 230);

    private final Activity a;
    final LinearLayout list;

    Ui(Activity a, LinearLayout list) { this.a = a; this.list = list; }

    int dp(float v) { return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, a.getResources().getDisplayMetrics()); }

    TextView heading(String t, float size) {
        TextView v = new TextView(a);
        v.setText(t);
        v.setTextSize(size);
        v.setTextColor(TEXT);
        v.setTypeface(Typeface.DEFAULT_BOLD);
        list.addView(v);
        return v;
    }

    TextView section(String t) {
        TextView v = new TextView(a);
        v.setText(t.toUpperCase());
        v.setTextSize(13);
        v.setLetterSpacing(0.08f);
        v.setTextColor(SECTION);
        v.setPadding(0, dp(18), 0, dp(4));
        list.addView(v);
        return v;
    }

    TextView note(String t) {
        TextView v = new TextView(a);
        v.setText(t);
        v.setTextSize(14);
        v.setTextColor(DIM);
        v.setPadding(0, dp(4), 0, dp(4));
        list.addView(v);
        return v;
    }

    RadioButton radio(String title, String hint, int id) {
        RadioButton r = new RadioButton(a);
        r.setText(hint == null ? title : title + "\n" + hint);
        r.setId(id);
        r.setTextColor(TEXT);
        r.setTextSize(15);
        r.setPadding(dp(6), dp(8), 0, dp(8));
        return r;
    }

    <T> Spinner spinner(List<T> items, int selected) {
        Spinner s = new Spinner(a, Spinner.MODE_DROPDOWN);
        ArrayAdapter<T> ad = new ArrayAdapter<>(a, android.R.layout.simple_spinner_item, items);
        ad.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        s.setAdapter(ad);
        s.setSelection(Math.max(0, selected));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(48));
        lp.topMargin = dp(4);
        list.addView(s, lp);
        return s;
    }

    Button button(String t, boolean primary, View.OnClickListener l) {
        Button b = new Button(a);
        b.setText(t);
        b.setAllCaps(false);
        b.setTextSize(primary ? 20 : 15);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setTextColor(primary ? Color.rgb(30, 22, 0) : TEXT);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(primary ? ACCENT : CARD);
        bg.setCornerRadius(dp(10));
        b.setBackground(bg);
        b.setGravity(Gravity.CENTER);
        b.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(primary ? 64 : 50));
        lp.topMargin = dp(primary ? 18 : 10);
        list.addView(b, lp);
        return b;
    }
}
