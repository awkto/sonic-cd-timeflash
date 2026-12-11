package dev.awkto.timeflash;

import android.app.Activity;
import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * Building blocks of the Sonic CD styled menus (front screen, options, pause): the 2011 heading bar, the slate menu buttons with a
 * gear, cards, segmented rows, ON / OFF switches, pills and the small help text. Art from CdArt, drawn by Px.
 */
final class Menu {
    final Activity a;
    final int u; // screen px per art px

    Menu(Activity a) {
        this.a = a;
        this.u = Px.U(a);
    }

    int dp(float v) { return Math.round(v * a.getResources().getDisplayMetrics().density); }

    LinearLayout col() {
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

    static LinearLayout.LayoutParams lp(int w, int h) { return new LinearLayout.LayoutParams(w, h); }

    static LinearLayout.LayoutParams lpm(int w, int h, int top) {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(w, h);
        p.topMargin = top;
        return p;
    }

    static final int MATCH = ViewGroup.LayoutParams.MATCH_PARENT, WRAP = ViewGroup.LayoutParams.WRAP_CONTENT;

    Px.Spr spr(String name, float scale) { return new Px.Spr(a, name, scale); }

    Px.Txt txt(String s, String font, float scale) { return new Px.Txt(a, s, font, scale); }

    /** small help text (the only non-pixel text) */
    TextView hint(String s) {
        TextView t = new TextView(a);
        t.setText(s);
        t.setTextSize(12);
        t.setTextColor(Px.DIM);
        t.setLineSpacing(0, 1.1f);
        return t;
    }

    /** one line, cut with an ellipsis: its height never changes */
    TextView line(String s) {
        TextView t = hint(s);
        t.setSingleLine(true);
        t.setEllipsize(TextUtils.TruncateAt.END);
        return t;
    }

    TextView bold(String s, int color) {
        TextView t = hint(s);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setTextColor(color);
        return t;
    }

    /** a screen: the 2011 heading (black bar, "SONIC THE HEDGEHOG CD", the heading art), a scrolling body, a black footer */
    static final class Screen {
        LinearLayout root, body, footRight;
        LinearLayout head;
        ScrollView scroll;
    }

    Screen screen(View heading, View headRight, Runnable back) {
        Screen s = new Screen();
        s.root = col();
        LinearLayout head = col();
        head.setBackgroundColor(Color.BLACK);
        head.setPadding(dp(16), dp(8), dp(16), dp(6));
        head.addView(spr("m-cdbar", 1), lp(WRAP, WRAP));
        LinearLayout hr = row();
        hr.setGravity(Gravity.BOTTOM);
        hr.setMinimumHeight(dp(48));
        if (heading != null) hr.addView(heading, lpm(WRAP, WRAP, dp(6)));
        hr.addView(new View(a), new LinearLayout.LayoutParams(0, 1, 1f));
        if (headRight != null) hr.addView(headRight, lp(WRAP, WRAP));
        head.addView(hr, lp(MATCH, WRAP));
        s.head = head;
        s.root.addView(head, lp(MATCH, WRAP));
        View stripe = new View(a);
        stripe.setBackground(new android.graphics.drawable.GradientDrawable(android.graphics.drawable.GradientDrawable.Orientation.LEFT_RIGHT,
                new int[] { Px.ORANGE, Px.ORANGE, Px.YELLOW, Color.TRANSPARENT, Color.TRANSPARENT }));
        s.root.addView(stripe, lp(MATCH, dp(5)));
        s.scroll = new ScrollView(a);
        s.scroll.setFillViewport(true);
        s.body = col();
        s.body.setPadding(dp(16), dp(12), dp(16), dp(18));
        s.scroll.addView(s.body, new FrameLayout.LayoutParams(MATCH, WRAP));
        s.root.addView(s.scroll, new LinearLayout.LayoutParams(MATCH, 0, 1f));
        LinearLayout foot = row();
        foot.setBackgroundColor(Color.BLACK);
        foot.setPadding(dp(16), dp(6), dp(16), dp(6));
        foot.setMinimumHeight(dp(60));
        if (back != null) {
            View b = spr("back", 1.5f);
            FrameLayout bb = new FrameLayout(a);
            bb.addView(b, new FrameLayout.LayoutParams(WRAP, WRAP, Gravity.CENTER_VERTICAL));
            bb.setMinimumHeight(dp(48));
            bb.setMinimumWidth(dp(64));
            bb.setContentDescription("Back");
            bb.setOnClickListener(v -> back.run());
            foot.addView(bb, lp(WRAP, dp(48)));
        }
        s.footRight = row();
        s.footRight.setGravity(Gravity.END | Gravity.CENTER_VERTICAL);
        foot.addView(s.footRight, new LinearLayout.LayoutParams(0, WRAP, 1f));
        s.root.addView(foot, lp(MATCH, WRAP));
        return s;
    }

    /** a section heading: the menu font and a line */
    View sect(String title) {
        LinearLayout r = row();
        r.setPadding(0, dp(16), 0, dp(8));
        r.addView(txt(title, "menu", 1.5f), lp(WRAP, WRAP));
        View line = new View(a);
        line.setBackground(new android.graphics.drawable.GradientDrawable(android.graphics.drawable.GradientDrawable.Orientation.LEFT_RIGHT,
                new int[] { Px.FRAME, Color.TRANSPARENT }));
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, dp(2), 1f);
        p.leftMargin = dp(8);
        r.addView(line, p);
        return r;
    }

    /** the 2011 menu button: a gear, the slate bar and its label (white, the game's yellow version when highlighted) */
    View menuButton(String label, boolean sel, Runnable go) {
        float bs = a.getResources().getDisplayMetrics().widthPixels / (float) u < 370 ? 1.75f : 2f;
        LinearLayout r = row();
        r.setMinimumHeight(dp(52));
        Px.Spr gear = spr("gear", 1.5f);
        r.addView(gear, lp(WRAP, WRAP));
        FrameLayout bar = new FrameLayout(a);
        bar.addView(spr("btn-bar", bs), new FrameLayout.LayoutParams(WRAP, WRAP));
        Px.Spr lbl = spr("l-" + label + (sel ? "-hi" : ""), bs);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(WRAP, WRAP);
        lp.leftMargin = Math.round(19 * bs * u);
        lp.topMargin = Math.round(4 * bs * u);
        bar.addView(lbl, lp);
        LinearLayout.LayoutParams bp = lp(WRAP, WRAP);
        bp.leftMargin = dp(6);
        r.addView(bar, bp);
        r.setContentDescription(label);
        r.setOnTouchListener((v, e) -> {
            if (e.getAction() == MotionEvent.ACTION_DOWN) lbl.set("l-" + label + "-hi");
            else if (e.getAction() == MotionEvent.ACTION_CANCEL) lbl.set("l-" + label + (sel ? "-hi" : ""));
            return false;
        });
        r.setOnClickListener(v -> go.run());
        return r;
    }

    /** a coloured frame round a word in one of the stage select fonts */
    View pill(String text, int color, String font) {
        FrameLayout f = new FrameLayout(a);
        f.setBackground(Px.box(a, Color.argb(140, 0, 0, 0), color));
        f.setPadding(dp(6), dp(3), dp(6), dp(3));
        f.addView(txt(text, font, 1), new FrameLayout.LayoutParams(WRAP, WRAP, Gravity.CENTER));
        return f;
    }

    /** ON / OFF in the menu font, the chosen one on the orange of the selection */
    View onoff(boolean on) {
        LinearLayout r = row();
        r.setBackground(Px.box(a, Color.TRANSPARENT, Px.FRAME));
        for (int k = 0; k < 2; k++) {
            FrameLayout c = new FrameLayout(a);
            boolean lit = (k == 0) == on;
            if (lit) c.setBackgroundColor(Px.ORANGE);
            c.addView(txt(k == 0 ? "ON" : "OFF", "menu", 1.5f), new FrameLayout.LayoutParams(WRAP, WRAP, Gravity.CENTER));
            c.setMinimumWidth(dp(48));
            r.addView(c, lp(dp(52), dp(38)));
        }
        return r;
    }

    /** a card row with a title, a hint and an ON / OFF switch; the whole card is the switch */
    View toggleCard(View icon, String title, String hint, boolean on, Runnable flip) {
        LinearLayout r = row();
        r.setBackground(Px.card(a, false));
        r.setPadding(dp(12), dp(10), dp(12), dp(10));
        r.setMinimumHeight(dp(64));
        if (icon != null) {
            LinearLayout.LayoutParams ip = lp(WRAP, WRAP);
            ip.rightMargin = dp(10);
            r.addView(icon, ip);
        }
        LinearLayout t = col();
        t.addView(txt(title, "menu", 1.5f), lp(WRAP, WRAP));
        if (hint != null) t.addView(hint(hint), lpm(WRAP, WRAP, dp(2)));
        r.addView(t, new LinearLayout.LayoutParams(0, WRAP, 1f));
        r.addView(onoff(on), lp(WRAP, WRAP));
        r.setContentDescription(title + (on ? ", on" : ", off"));
        r.setOnClickListener(v -> flip.run());
        return r;
    }

    interface Pick { void on(int i); }

    /**
     * Choices side by side, all in the white menu font (the chosen one on orange, so nothing changes width when the choice
     * changes); the row wraps when it is too wide.
     */
    View seg(String[] titles, int sel, float scale, Pick pick) {
        android.widget.GridLayout g = new android.widget.GridLayout(a);
        int cols = titles.length;
        float avail = a.getResources().getDisplayMetrics().widthPixels / (float) u - 60;
        CdArt.Font f = CdArt.font(a, "menu");
        float need = 0;
        for (String t : titles) need += (f == null ? 40 : f.width(t) * scale) + 20;
        if (need > avail && cols > 2) cols = (cols + 1) / 2;
        g.setColumnCount(cols);
        for (int i = 0; i < titles.length; i++) {
            FrameLayout c = new FrameLayout(a);
            c.setBackground(Px.box(a, i == sel ? Color.argb(230, 64, 24, 0) : Color.argb(200, 10, 6, 48), i == sel ? Px.ORANGE : Px.FRAME));
            c.addView(txt(titles[i], "menu", scale), new FrameLayout.LayoutParams(WRAP, WRAP, Gravity.CENTER));
            c.setContentDescription(titles[i] + (i == sel ? ", selected" : ""));
            final int k = i;
            c.setOnClickListener(v -> pick.on(k));
            android.widget.GridLayout.LayoutParams p = new android.widget.GridLayout.LayoutParams(
                    android.widget.GridLayout.spec(i / cols), android.widget.GridLayout.spec(i % cols, 1f));
            p.width = 0;
            p.height = dp(46);
            p.setMargins(dp(2), dp(2), dp(2), dp(2));
            g.addView(c, p);
        }
        return g;
    }

    /** a card holding a column */
    LinearLayout card() {
        LinearLayout c = col();
        c.setBackground(Px.card(a, false));
        c.setPadding(dp(12), dp(10), dp(12), dp(12));
        return c;
    }

    void toast(String s) { android.widget.Toast.makeText(a, s, android.widget.Toast.LENGTH_SHORT).show(); }
}
