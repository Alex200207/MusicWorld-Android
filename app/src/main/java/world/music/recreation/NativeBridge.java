package world.music.recreation;

/** JNI contract for libmusicworld.so; names and signatures must match C.
 * Use the UI thread: global native state is not synchronized.
 * See docs/CODE.md for memory offsets and the supported image format. */
final class NativeBridge {
    static { System.loadLibrary("musicworld"); }
    /** Initialize a session from the exact expanded image and private save directory. */
    static native void boot(byte[] image, String filesFolder);
    /** Release session memory and file handles without deleting saved progress. */
    static native void shutdown();
    /** Diagnostics: up to 100 synthetic 50 ms ticks; not for normal playback. */
    static native void step(int ticks);
    /** One normal WISE tick using monotonic time. */
    static native void stepWiseTick();
    /** Exclude time spent in the background from the game clock. */
    static native void setPaused(boolean paused);
    /** action: 0=down, 1=up, 2=move; x/y use the 240 x 378 canvas. */
    static native void touch(int action, int x, int y);
    /** output must contain at least 240 x 378 ARGB integers. */
    static native void pixels(int[] output);
    /** Return and drain native records [operation, a, b, c, d]. */
    static native int[] audioCommands();
    /** Copy a validated audio range from the executable RO image. */
    static native byte[] audioData(int pointer, int length);
    /** [scene, substate, clockMs, requestedAudio, reservedPosition, exit]. */
    static native int[] state();
}
