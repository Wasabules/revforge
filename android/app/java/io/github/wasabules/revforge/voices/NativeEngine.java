package io.github.wasabules.revforge.voices;

/** La bibliothèque native (app/cpp/jni.cpp). La poignée vient de {@link #create} ; {@link VoiceEngine} dit quel fil appelle quoi. */
final class NativeEngine {
    static {
        System.loadLibrary("revforge_phone");
    }

    // La place de chaque chiffre dans le tableau de `load` : les mêmes, dans le même ordre, dans jni.cpp.
    static final int RPM = 0;
    static final int REDLINE = 1;
    static final int SPEED = 2;
    static final int GEAR = 3;
    static final int FLAGS = 4;
    static final int SHARE = 5;
    static final int MIX = 6;
    static final int MISSED = 7;
    static final int LEAD = 8;
    static final int NICE = 9;
    static final int LIMITER = 10;
    static final int SAMPLE_RATE = 11;
    static final int BURST = 12;
    static final int BUFFER = 13;
    static final int HOLES = 14;
    static final int LOW_LATENCY = 15;
    static final int CARS = 16;
    static final int PER_CAR = 17;
    /** Par voiture : sa part d'un cœur, son pire bloc (ms), le cœur qui la calcule. */
    static final int CAR_FIELDS = 3;
    static final int MAX_CARS = 8;
    static final int LENGTH = PER_CAR + CAR_FIELDS * MAX_CARS;

    /** Les drapeaux de l'état d'une voiture qui servent ici (REVFORGE_STATE_*, revforge.h). */
    static final int STATE_RUNNING = 0x1;
    static final int STATE_STALLED = 0x4;

    private NativeEngine() {}

    static native long create();

    static native void destroy(long handle);

    static native boolean configure(long handle, String preset, int cars, int myDetail, int othersDetail, boolean threads);

    static native boolean play(long handle);

    static native void pause(long handle);

    static native void pedals(long handle, float throttle, float brake);

    static native void key(long handle, boolean on);

    static native void load(long handle, double[] out);

    static native String bench(long handle, String device, boolean french);

    static native void benchReset(long handle);

    static native void benchCancel(long handle);

    static native float benchProgress(long handle);
}
