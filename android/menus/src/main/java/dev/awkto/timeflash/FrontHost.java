package dev.awkto.timeflash;

import android.content.Context;
import android.content.Intent;
import android.graphics.drawable.Drawable;

import java.io.File;

/**
 * What the embedding app supplies to the TimeFlash menus. The app creates one and calls {@link #install} from
 * Application.onCreate (which runs in every process of the app, the settings page included).
 */
public interface FrontHost {
    /** The folder with Data.rsdk, the saves and the mod files. */
    File gameDir(Context c);

    /** File name (inside the app's files dir) of the menus' own settings. */
    String prefsName();

    /** Folder the menus keep their extracted art and zone pictures in (cdart/ and zonepics/ go under it). */
    File artDir(Context c);

    /** startGame: the intent that launches the engine activity. start: "continue N", "new N ...", "intro", "" ...; openMap: open the level map. */
    Intent startGame(Context c, String start, boolean openMap);

    /** The settings page; inGame: opened from the pause menu of a running game. */
    Intent settings(Context c, boolean inGame);

    CharSequence appLabel(Context c);
    Drawable appIcon(Context c);

    String versionName();
    int versionCode();

    // the engine bridge (the engine lives in the app)
    /** The engine's control mode (+16 while in the menus). */
    int controlMode();
    /** Held touch buttons as a bitmask. */
    void setTouchPad(int mask);
    /** True while an engine run is alive. */
    boolean gameRunning();
    /** Ask the running engine to end cleanly. */
    void requestQuit();

    /** True (default): the game shows the library's pause screen (PauseOverlay: Pause / Options / Sound); false: the host keeps its own. */
    default boolean usesLibraryPause() { return true; }

    final class Holder {
        private static volatile FrontHost host;
        private Holder() {}
    }

    static void install(FrontHost h) { Holder.host = h; }

    static FrontHost get() {
        FrontHost h = Holder.host;
        if (h == null) throw new IllegalStateException("FrontHost not installed");
        return h;
    }
}
