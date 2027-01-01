package io.github.wasabules.revforge.voices;

import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;

/**
 * Le moteur audio vu de l'écran. Tout ce qui crée, change ou arrête des voitures passe par un fil à lui : créer une voiture prend des dizaines de
 * millisecondes, que l'écran ne doit pas attendre. Les pédales, la clé et le suivi du banc y vont tout droit. Les réponses reviennent à l'écran.
 */
final class VoiceEngine {
    interface Listener {
        /** Une dizaine de fois par seconde : les places de {@link NativeEngine}. */
        void onLoad(double[] load);

        void onNoAudio();

        /** {@code report} nul : arrêté avant la fin. */
        void onBench(String report);
    }

    private static final long POLL_MS = 100;

    private final Listener listener;
    private final Handler screen = new Handler(Looper.getMainLooper());
    private final HandlerThread thread = new HandlerThread("revforge-engine");
    private final Handler worker;
    private final long handle;
    private boolean closed;

    // Au fil du moteur.
    private boolean playing;
    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            if (!playing) return;
            final double[] load = new double[NativeEngine.LENGTH];
            NativeEngine.load(handle, load);
            answer(() -> listener.onLoad(load));
            worker.postDelayed(this, POLL_MS);
        }
    };

    VoiceEngine(Listener listener) {
        this.listener = listener;
        handle = NativeEngine.create();
        if (handle == 0) throw new OutOfMemoryError("revforge");
        thread.start();
        worker = new Handler(thread.getLooper());
    }

    void configure(String preset, int cars, int myDetail, int othersDetail, boolean threads) {
        worker.post(() -> NativeEngine.configure(handle, preset, cars, myDetail, othersDetail, threads));
    }

    void play() {
        worker.post(() -> {
            if (playing) return;
            playing = true;
            if (!NativeEngine.play(handle)) answer(listener::onNoAudio);
            worker.post(poll);
        });
    }

    void pause() {
        worker.post(() -> {
            playing = false;
            worker.removeCallbacks(poll);
            NativeEngine.pause(handle);
        });
    }

    void pedals(float throttle, float brake) {
        if (!closed) NativeEngine.pedals(handle, throttle, brake);
    }

    void key(boolean on) {
        if (!closed) NativeEngine.key(handle, on);
    }

    /** Le son s'arrête pendant le banc ; à l'écran de le relancer. */
    void bench(String device, boolean french) {
        NativeEngine.benchReset(handle);
        pause();
        worker.post(() -> {
            final String report = NativeEngine.bench(handle, device, french);
            answer(() -> listener.onBench(report));
        });
    }

    void cancelBench() {
        if (!closed) NativeEngine.benchCancel(handle);
    }

    float benchProgress() {
        return closed ? 0f : NativeEngine.benchProgress(handle);
    }

    /** Après quoi la poignée n'existe plus. */
    void close() {
        cancelBench();
        pause();
        closed = true;
        worker.post(() -> NativeEngine.destroy(handle));
        thread.quitSafely();
    }

    private void answer(Runnable action) {
        screen.post(() -> {
            if (!closed) action.run();
        });
    }
}
