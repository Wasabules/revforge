package io.github.wasabules.revforge.voices;

import android.content.Context;
import android.content.res.TypedArray;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.util.AttributeSet;
import android.view.MotionEvent;
import android.view.View;

/** Une pédale sous le pouce : la hauteur du doigt fait l'enfoncement, de rien en bas à tout en haut. Lâchée, elle remonte d'un coup. */
public final class PedalView extends View {
    interface Listener {
        void onPedal(float value);
    }

    /** Le doigt n'a pas à toucher les bords : les pleins gaz viennent un peu avant le haut, et rien un peu après le bas. */
    private static final float EDGE = 0.12f;

    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path shape = new Path();
    private final String label;
    private final int color;
    private final float density;
    private Listener listener;
    private float value;

    public PedalView(Context context, AttributeSet attributes) {
        super(context, attributes);
        final TypedArray given = context.obtainStyledAttributes(attributes, R.styleable.PedalView);
        final String text = given.getString(R.styleable.PedalView_pedalLabel);
        label = text == null ? "" : text;
        color = given.getColor(R.styleable.PedalView_pedalColor, 0xFFFFFFFF);
        given.recycle();
        density = getResources().getDisplayMetrics().density;
        setContentDescription(label);
    }

    void setListener(Listener listener) {
        this.listener = listener;
    }

    void release() {
        set(0f);
    }

    private void set(float next) {
        if (next == value) return;
        value = next;
        if (listener != null) listener.onPedal(value);
        invalidate();
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_MOVE:
                final float up = 1f - event.getY() / Math.max(1, getHeight());
                set(Math.max(0f, Math.min(1f, (up - EDGE) / (1f - 2f * EDGE))));
                return true;
            case MotionEvent.ACTION_UP:
                performClick();
                set(0f);
                return true;
            case MotionEvent.ACTION_CANCEL:
                set(0f);
                return true;
            default:
                return super.onTouchEvent(event);
        }
    }

    @Override
    public boolean performClick() {
        super.performClick();
        return true;
    }

    @Override
    protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        shape.reset();
        shape.addRoundRect(0, 0, width, height, 16 * density, 16 * density, Path.Direction.CW);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        final int width = getWidth();
        final int height = getHeight();
        canvas.save();
        canvas.clipPath(shape);
        canvas.drawColor(getContext().getColor(R.color.control));
        paint.setColor(color);
        canvas.drawRect(0, height * (1f - value), width, height, paint);
        canvas.restore();
        paint.setColor(getContext().getColor(value > 0.5f ? R.color.on_accent : R.color.text));
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTextSize(16 * getResources().getConfiguration().fontScale * density);
        canvas.drawText(label, width / 2f, height / 2f + 6 * density, paint);
    }
}
