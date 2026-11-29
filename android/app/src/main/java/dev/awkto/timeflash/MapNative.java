package dev.awkto.timeflash;

/**
 * Level map (#26): the engine side, engine/RSDKv3/TFMap.cpp (JNI names Java_dev_awkto_timeflash_MapNative_*).
 * Call pause(true) until it returns true (the engine loop is then parked), then the rest from one worker thread; pause(false) resumes.
 * Pixels come back as Android ARGB ints.
 */
final class MapNative {
    private MapNative() {}

    static native boolean nativePause(boolean on);
    static native boolean nativeInStage();                  // #51: a zone is running (not the title, intro, continue, special stage)
    static native String nativeOpen();                      // stage, periods, player, Good Future flags (JSON)
    static native String nativePeriod(int stageListPos);    // layers + objects of that period (JSON)
    static native String nativeCapture(int first, int count); // object stamps for objects [first, first + count) (JSON)
    static native void nativeStamp(int id, int[] out);
    static native void nativePlayerStamp(int[] out);
    static native void nativeRender(int layer, int px, int py, int w, int h, int shift, int[] out);
    static native void nativeBackdrop(int camX, int camY, int w, int h, int[] out);
    static native void nativeClose();
}
