package dev.awkto.timeflash;

import android.app.Application;
import android.content.Context;
import android.content.Intent;
import android.graphics.drawable.Drawable;

import java.io.File;

/** The standalone app: installs the FrontHost with the values the app has always used (runs in every process). */
public class TimeFlashApp extends Application implements FrontHost {
    @Override public void onCreate() {
        super.onCreate();
        FrontHost.install(this);
    }

    // game folder: Android/data/<id>/files/game (visible over USB, no storage permission needed)
    @Override public File gameDir(Context c) {
        File base = c.getExternalFilesDir(null);
        if (base == null) base = c.getFilesDir();
        return new File(base, "game");
    }
    @Override public String prefsName() { return "timeflash.properties"; }
    @Override public File artDir(Context c) { return c.getFilesDir(); }

    @Override public Intent startGame(Context c, String start, boolean openMap) {
        return new Intent(c, GameActivity.class).putExtra(FrontActivity.EXTRA_START, start).putExtra(FrontActivity.EXTRA_OPEN_MAP, openMap);
    }
    @Override public Intent settings(Context c, boolean inGame) {
        return new Intent(c, SettingsActivity.class).putExtra(SettingsActivity.EXTRA_IN_GAME, inGame);
    }

    @Override public CharSequence appLabel(Context c) { return c.getApplicationInfo().loadLabel(c.getPackageManager()); }
    @Override public Drawable appIcon(Context c) { return c.getApplicationInfo().loadIcon(c.getPackageManager()); }
    @Override public String versionName() { return BuildConfig.VERSION_NAME; }
    @Override public int versionCode() { return BuildConfig.VERSION_CODE; }

    @Override public int controlMode() { return GameActivity.nativeControlMode(); }
    @Override public void setTouchPad(int mask) { GameActivity.nativeSetTouchPad(mask); }
    @Override public boolean gameRunning() { return GameActivity.sRunning; }
    @Override public void requestQuit() { GameActivity.sQuitRequested = true; }
}
