package io.github.wasabules.revforge.voices;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.Dialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.graphics.Insets;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.Build;
import android.os.Bundle;
import android.os.PowerManager;
import android.view.View;
import android.view.WindowInsets;
import android.widget.Button;
import android.widget.ProgressBar;
import android.widget.RadioGroup;
import android.widget.TextView;
import android.widget.Toast;

import java.util.Arrays;

/** L'écran : une voiture sous le pouce, d'autres autour, et ce que cela coûte à l'appareil. */
public final class MainActivity extends Activity implements VoiceEngine.Listener {
    /** Une part d'un cœur se lit sur une demi-seconde environ ; le pire bloc, sur la dernière seconde. */
    private static final double SMOOTH = 0.2;
    private static final int WORST_POLLS = 10;
    private static final int[] DETAILS = {R.id.detail_full, R.id.detail_half, R.id.detail_distant};
    private static final int[] OTHERS_DETAILS = {R.id.others_full, R.id.others_half, R.id.others_distant};

    private VoiceEngine engine;
    private AudioManager audio;
    private AudioFocusRequest focus;
    private boolean visible;
    private boolean benching;

    private String[] presetIds;
    private String[] presetNames;
    private int preset;
    private int cars = 1;
    private float throttle;
    private float brake;
    private boolean ignition;
    private boolean stalled;

    // Les mesures depuis le dernier réglage.
    private final double[] share = new double[NativeEngine.MAX_CARS];
    private final double[][] worst = new double[NativeEngine.MAX_CARS][WORST_POLLS];
    private double total;
    private int polls;
    private long missed;
    private long holes;
    private long holesBefore = -1;

    private Button carButton;
    private TextView carCount;
    private RadioGroup threads;
    private RadioGroup myDetail;
    private RadioGroup othersDetail;
    private LoadView loads;
    private TextView summary;
    private TextView rpm;
    private TextView speed;
    private TextView gear;
    private Button start;
    private PedalView throttlePedal;
    private PedalView brakePedal;
    private Dialog benchDialog;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        setContentView(R.layout.main);
        setVolumeControlStream(AudioManager.STREAM_MUSIC);
        keepOffSystemBars(findViewById(R.id.root));
        presetIds = getResources().getStringArray(R.array.preset_ids);
        presetNames = getResources().getStringArray(R.array.preset_names);
        for (int i = 0; i < presetIds.length; i++) {
            if (presetIds[i].equals("v8_cross_plane")) preset = i;
        }

        carButton = findViewById(R.id.car);
        carCount = findViewById(R.id.car_count);
        threads = findViewById(R.id.threads);
        myDetail = findViewById(R.id.my_detail);
        othersDetail = findViewById(R.id.others_detail);
        loads = findViewById(R.id.loads);
        summary = findViewById(R.id.summary);
        rpm = findViewById(R.id.rpm);
        speed = findViewById(R.id.speed);
        gear = findViewById(R.id.gear);
        start = findViewById(R.id.start);
        throttlePedal = findViewById(R.id.throttle);
        brakePedal = findViewById(R.id.brake);

        audio = getSystemService(AudioManager.class);
        engine = new VoiceEngine(this);

        carButton.setOnClickListener(v -> chooseCar());
        findViewById(R.id.fewer).setOnClickListener(v -> setCars(cars - 1));
        findViewById(R.id.more).setOnClickListener(v -> setCars(cars + 1));
        final RadioGroup.OnCheckedChangeListener apply = (group, id) -> configure();
        threads.setOnCheckedChangeListener(apply);
        myDetail.setOnCheckedChangeListener(apply);
        othersDetail.setOnCheckedChangeListener(apply);
        throttlePedal.setListener(value -> {
            throttle = value;
            engine.pedals(throttle, brake);
        });
        brakePedal.setListener(value -> {
            brake = value;
            engine.pedals(throttle, brake);
        });
        start.setOnClickListener(v -> turnKey());
        findViewById(R.id.bench).setOnClickListener(v -> startBench());
        configure();
    }

    @Override
    protected void onStart() {
        super.onStart();
        visible = true;
        resumeSound();
    }

    @Override
    protected void onStop() {
        visible = false;
        // Le son s'arrête, et le banc aussi : en arrière-plan, le système ne laisse plus les mêmes cœurs.
        engine.cancelBench();
        silence();
        throttlePedal.release();
        brakePedal.release();
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        if (benchDialog != null) benchDialog.dismiss();
        engine.close();
        super.onDestroy();
    }

    /** Sous les barres du système, rien ne se touche : l'écran entier se pose entre elles (obligatoire depuis Android 15). */
    @SuppressWarnings("deprecation")
    private static void keepOffSystemBars(View root) {
        root.setOnApplyWindowInsetsListener((view, insets) -> {
            if (Build.VERSION.SDK_INT >= 30) {
                final Insets bars = insets.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                view.setPadding(bars.left, bars.top, bars.right, bars.bottom);
            } else {
                view.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(), insets.getSystemWindowInsetRight(),
                        insets.getSystemWindowInsetBottom());
            }
            return insets;
        });
    }

    // ── Le son ────────────────────────────────────────────────────────────────────────────────────────────────────────────

    private void resumeSound() {
        if (!visible || benching) return;
        if (focus == null) {
            focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                    .setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
                    .setOnAudioFocusChangeListener(change -> {
                        // Un appel, une autre application : on se tait, et on reprend quand elle rend la main.
                        if (change == AudioManager.AUDIOFOCUS_GAIN) engine.play();
                        else if (change != AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK) engine.pause();
                    })
                    .build();
        }
        if (audio.requestAudioFocus(focus) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED) engine.play();
    }

    private void silence() {
        if (focus != null) audio.abandonAudioFocusRequest(focus);
        engine.pause();
    }

    private void turnKey() {
        ignition = !ignition || stalled;
        engine.key(ignition);
        stalled = false;
        start.setText(ignition ? R.string.stop : R.string.start);
        start.setActivated(ignition);
    }

    // ── Les réglages ──────────────────────────────────────────────────────────────────────────────────────────────────────

    private void chooseCar() {
        new AlertDialog.Builder(this)
                .setTitle(R.string.choose_car)
                .setSingleChoiceItems(presetNames, preset, (dialog, which) -> {
                    preset = which;
                    configure();
                    dialog.dismiss();
                })
                .show();
    }

    private void setCars(int count) {
        cars = Math.max(1, Math.min(NativeEngine.MAX_CARS, count));
        configure();
    }

    private static int indexOf(int[] ids, int id) {
        for (int i = 0; i < ids.length; i++) {
            if (ids[i] == id) return i;
        }
        return 0;
    }

    private void configure() {
        carButton.setText(presetNames[preset]);
        carCount.setText(String.valueOf(cars));
        loads.setCars(cars);
        Arrays.fill(share, 0);
        for (double[] car : worst) Arrays.fill(car, 0);
        total = 0;
        polls = 0;
        missed = 0;
        holesBefore = -1;
        engine.configure(presetIds[preset], cars, indexOf(DETAILS, myDetail.getCheckedRadioButtonId()),
                indexOf(OTHERS_DETAILS, othersDetail.getCheckedRadioButtonId()), threads.getCheckedRadioButtonId() == R.id.threads_each);
    }

    // ── Les mesures ───────────────────────────────────────────────────────────────────────────────────────────────────────

    @Override
    public void onLoad(double[] load) {
        final int flags = (int) load[NativeEngine.FLAGS];
        rpm.setText(getString(R.string.rpm, Math.round(load[NativeEngine.RPM] / 10) * 10));
        speed.setText(getString(R.string.speed, Math.round(load[NativeEngine.SPEED])));
        final int gearNow = (int) load[NativeEngine.GEAR];
        gear.setText(gearNow > 0 ? String.valueOf(gearNow) : "N");
        final boolean stalledNow = ignition && (flags & NativeEngine.STATE_STALLED) != 0;
        if (stalledNow != stalled) {
            stalled = stalledNow;
            start.setText(stalled ? R.string.restart : ignition ? R.string.stop : R.string.start);
        }

        // Un état d'avant le dernier réglage, encore en route : pas le même nombre de voitures.
        if ((int) load[NativeEngine.CARS] != cars) return;
        // La première lecture couvre la mise en place.
        if (polls++ == 0) return;
        final double weight = polls == 2 ? 1 : SMOOTH;
        for (int i = 0; i < cars; i++) {
            final int at = NativeEngine.PER_CAR + NativeEngine.CAR_FIELDS * i;
            share[i] += (load[at] - share[i]) * weight;
            worst[i][polls % WORST_POLLS] = load[at + 1];
            double most = 0;
            for (double ms : worst[i]) most = Math.max(most, ms);
            loads.set(i, share[i], most, (int) load[at + 2]);
        }
        total += (load[NativeEngine.SHARE] - total) * weight;
        missed += (long) load[NativeEngine.MISSED];
        final long holesNow = (long) load[NativeEngine.HOLES];
        // Un flux rouvert recompte ses trous depuis zéro.
        if (holesBefore < 0 || holesNow < holesBefore) holesBefore = polls == 2 ? holesNow : 0;
        holes = holesNow - holesBefore;
        final double rate = Math.max(1, load[NativeEngine.SAMPLE_RATE]);
        summary.setText(getString(R.string.summary, total * 100, load[NativeEngine.MIX] * 100, missed, holes, load[NativeEngine.BUFFER] * 1000 / rate,
                load[NativeEngine.LEAD] * 1000 / rate, (int) load[NativeEngine.BURST], (int) load[NativeEngine.NICE]));
    }

    @Override
    public void onNoAudio() {
        Toast.makeText(this, R.string.no_audio, Toast.LENGTH_LONG).show();
    }

    // ── Le banc ───────────────────────────────────────────────────────────────────────────────────────────────────────────

    private void startBench() {
        if (benching) return;
        benching = true;
        benchDialog = new Dialog(this, R.style.Full);
        benchDialog.setContentView(R.layout.bench);
        keepOffSystemBars(benchDialog.findViewById(R.id.bench_root));
        benchDialog.findViewById(R.id.bench_close).setOnClickListener(v -> benchDialog.cancel());
        benchDialog.setOnDismissListener(dialog -> {
            engine.cancelBench();
            benchDialog = null;
        });
        benchDialog.show();
        engine.bench(device(), getResources().getBoolean(R.bool.french));
        followBench(benchDialog.findViewById(R.id.bench_progress));
    }

    private void followBench(ProgressBar bar) {
        if (!benching) return;
        bar.setProgress(Math.round(engine.benchProgress() * bar.getMax()));
        bar.postDelayed(() -> followBench(bar), 200);
    }

    @Override
    public void onBench(String report) {
        benching = false;
        resumeSound();
        if (benchDialog == null) return;
        benchDialog.findViewById(R.id.bench_running).setVisibility(View.GONE);
        if (report == null) {
            final TextView note = benchDialog.findViewById(R.id.bench_note);
            note.setText(R.string.bench_interrupted);
            return;
        }
        benchDialog.findViewById(R.id.bench_note).setVisibility(View.GONE);
        final TextView text = benchDialog.findViewById(R.id.bench_report);
        text.setText(report);
        benchDialog.findViewById(R.id.bench_result).setVisibility(View.VISIBLE);
        benchDialog.findViewById(R.id.bench_copy).setOnClickListener(v -> {
            getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText(getString(R.string.app_name), report));
            // Depuis Android 13, le système le dit lui-même.
            if (Build.VERSION.SDK_INT < 33) Toast.makeText(this, R.string.copied, Toast.LENGTH_SHORT).show();
        });
        benchDialog.findViewById(R.id.bench_share).setOnClickListener(v -> startActivity(
                Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, report), getString(R.string.share))));
    }

    /** Ce qui explique les chiffres : l'appareil, sa puce, et l'économie d'énergie, qui bride les cœurs. Rien qui identifie son propriétaire. */
    private String device() {
        final StringBuilder out = new StringBuilder();
        out.append(Build.MANUFACTURER).append(' ').append(Build.MODEL).append(", Android ").append(Build.VERSION.RELEASE);
        if (Build.VERSION.SDK_INT >= 31 && !Build.UNKNOWN.equals(Build.SOC_MODEL)) out.append('\n').append(Build.SOC_MANUFACTURER).append(' ').append(Build.SOC_MODEL);
        if (getSystemService(PowerManager.class).isPowerSaveMode()) out.append('\n').append(getString(R.string.power_save));
        return out.toString();
    }
}
