package io.github.wasabules.revforge.voices;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.util.AttributeSet;
import android.view.View;

/** Ce que coûte chaque voix : une barre par voiture, pleine à un cœur entier, avec son pire bloc et le cœur qui la calcule. */
public final class LoadView extends View {
    private static final float ROW_DP = 22;
    /** Au-delà, une voix n'a plus de marge. */
    private static final double TIGHT = 0.8;

    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final float density;
    private final float scale;
    private final double[] share = new double[NativeEngine.MAX_CARS];
    private final double[] worstMs = new double[NativeEngine.MAX_CARS];
    private final int[] core = new int[NativeEngine.MAX_CARS];
    private int cars = 1;

    public LoadView(Context context, AttributeSet attributes) {
        super(context, attributes);
        density = getResources().getDisplayMetrics().density;
        scale = density * getResources().getConfiguration().fontScale;
    }

    void setCars(int count) {
        cars = Math.max(1, Math.min(NativeEngine.MAX_CARS, count));
        for (int i = 0; i < cars; i++) share[i] = worstMs[i] = 0;
        requestLayout();
        invalidate();
    }

    void set(int car, double shareNow, double worstNow, int coreNow) {
        if (car >= cars) return;
        share[car] = shareNow;
        worstMs[car] = worstNow;
        core[car] = coreNow;
        invalidate();
    }

    @Override
    protected void onMeasure(int widthSpec, int heightSpec) {
        setMeasuredDimension(MeasureSpec.getSize(widthSpec), Math.round(cars * ROW_DP * scale));
    }

    @Override
    protected void onDraw(Canvas canvas) {
        final float row = ROW_DP * scale;
        final float left = 20 * scale;
        final float right = getWidth() - 148 * scale;
        paint.setTextSize(13 * scale);
        for (int i = 0; i < cars; i++) {
            final float top = i * row;
            final float line = top + row / 2 + 4.5f * scale;
            paint.setTextAlign(Paint.Align.LEFT);
            paint.setColor(getContext().getColor(R.color.text_dim));
            canvas.drawText(Integer.toString(i + 1), 0, line, paint);
            final float half = 4 * density;
            final float middle = top + row / 2;
            paint.setColor(getContext().getColor(R.color.control));
            canvas.drawRoundRect(left, middle - half, right, middle + half, half, half, paint);
            final float end = left + (right - left) * (float) Math.min(1.0, share[i]);
            paint.setColor(getContext().getColor(share[i] > TIGHT ? R.color.alarm : R.color.accent));
            if (end > left) canvas.drawRoundRect(left, middle - half, Math.max(end, left + 2 * half), middle + half, half, half, paint);
            paint.setTextAlign(Paint.Align.RIGHT);
            paint.setColor(getContext().getColor(R.color.text));
            canvas.drawText(getResources().getString(R.string.load_share, share[i] * 100), getWidth() - 88 * scale, line, paint);
            paint.setColor(getContext().getColor(R.color.text_dim));
            canvas.drawText(getResources().getString(R.string.load_worst, worstMs[i], core[i] < 0 ? "-" : Integer.toString(core[i])), getWidth(), line, paint);
        }
    }
}
