// Purpose: Paint the touch keyboard and resolve swipes from the original key.
package wine.dawn.padboard;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.SystemClock;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;

final class Keyboard extends View {
    private static final int[] DX = {0, -1, 1, -1, 1, -1, 1, 0, 0};
    private static final int[] DY = {0, -1, -1, 1, 1, 0, 0, -1, 1};
    private int[] colors;
    private final Padboard ime;
    private final float dp;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF bounds = new RectF();
    private final Typeface type = Typeface.create("sans-serif-medium", Typeface.NORMAL);
    private final Typeface bold = Typeface.create("sans-serif", Typeface.BOLD);
    private int pressed = -1, pointer = -1, gesture;
    private float originX, originY;
    private long gestureSince;
    private boolean dragged;
    private final Board.Repeat hold = new Board.Repeat();
    private final Board.Comb drag = new Board.Comb();
    private float halfSpace, verticalTravel;

    private void dragSpace(float x, float y) {
        int steps = drag.sample(x - originX, y - originY, halfSpace, verticalTravel);
        if (steps == 0) return;
        dragged = true;
        cancelRepeat();
        ime.board().selection = pressed;
        ime.moveCaret(drag.arrow(steps), steps);
    }

    private void cancelRepeat() {
        removeCallbacks(repeat);
        hold.cancel();
    }

    private void preview(int next, long time) {
        cancelRepeat();
        gesture = next;
        gestureSince = time;
        if (Board.repeatable(Layout.KEYS[pressed].values[next])) {
            String value = Layout.KEYS[pressed].values[next];
            hold.arm(pressed, value.equals("enter") ? "rawEnter" : Board.FLICKS[next], time);
            schedule();
        }
        invalidate();
    }

    private void schedule() {
        if (hold.owns(pressed)) postDelayed(repeat, Math.max(0, hold.deadline() - SystemClock.uptimeMillis()));
    }

    private final Runnable repeat = new Runnable() {
        @Override public void run() {
            String action = hold.tick(SystemClock.uptimeMillis());
            if (action != null) {
                ime.board().selection = pressed;
                ime.runAction(action);
            }
            schedule();
        }
    };

    Keyboard(Padboard ime) {
        super(ime);
        this.ime = ime;
        dp = getResources().getDisplayMetrics().density;
        paint.setTextAlign(Paint.Align.CENTER);
        refreshPalette();
    }

    void refreshPalette() {
        int hue = 20;
        if (android.os.Build.VERSION.SDK_INT >= 31) {
            try {
                hue = Palette.hue(ime.getColor(android.R.color.system_accent1_200));
            } catch (android.content.res.Resources.NotFoundException unavailable) {
                hue = 20;
            }
        }
        colors = Layout.COLORS[hue];
        setBackgroundColor(colors[Layout.PANEL]);
        invalidate();
    }

    @Override protected void onConfigurationChanged(android.content.res.Configuration config) {
        super.onConfigurationChanged(config);
        refreshPalette();
    }

    void reset() {
        removeCallbacks(repeat);
        hold.reset();
        pressed = pointer = -1;
        gesture = 0;
        dragged = false;
        drag.reset();
        invalidate();
    }

    @Override protected void onDetachedFromWindow() {
        reset();
        super.onDetachedFromWindow();
    }

    @Override protected void onMeasure(int w, int h) {
        boolean compact = getResources().getConfiguration().screenHeightDp < 480;
        setMeasuredDimension(MeasureSpec.getSize(w), resolveSize(Math.round(dp * (compact ? 172 : 236)), h));
    }

    private void locate(Key key) {
        float dx = (getWidth() - 12 * dp) / Layout.COLUMNS;
        float dy = (getHeight() - 12 * dp) / 4;
        float x = 8 * dp + dx * key.x, y = 8 * dp + dy * key.y;
        bounds.set(x, y, x + dx * key.width - 4 * dp, y + dy - 4 * dp);
    }

    private void text(Canvas canvas, String label, float x, float y, int color, int size, boolean strong) {
        paint.setColor(color);
        paint.setTextSize(size * dp);
        paint.setTextScaleX(1);
        paint.setTypeface(strong ? bold : type);
        float available = bounds.width() - 2 * dp;
        if (available > 0 && paint.measureText(label) > available)
            paint.setTextScaleX(available / paint.measureText(label));
        canvas.drawText(label, x, y - (paint.ascent() + paint.descent()) / 2, paint);
    }

    @Override protected void onDraw(Canvas canvas) {
        Board board = ime.board();
        for (int i = 0; i < Layout.KEYS.length; i++) {
            Key key = Layout.KEYS[i];
            locate(key);
            boolean active = board.active(key.values[0]);
            boolean selected = i == board.selection, held = i == pressed;
            boolean bright = held || active || selected;
            float radius = 8 * dp;
            if (i == board.saved && !held) {
                paint.setColor(bright ? colors[Layout.HINT] : colors[Layout.ACTIVE]);
                canvas.drawRoundRect(bounds, radius, radius, paint);
                bounds.inset(2 * dp, 2 * dp);
                radius -= 2 * dp;
            }
            paint.setColor(held ? colors[Layout.ACTIVE] : selected ? colors[Layout.FOCUS] : active ? colors[Layout.ACTIVE] : colors[Layout.KEY]);
            canvas.drawRoundRect(bounds, radius, radius, paint);
            int preview = held ? gesture : i == board.origin ? board.preview : 0;
            String label = preview > 0 && !key.labels[preview].isEmpty()
                    ? key.labels[preview] : board.center(key, true);
            if (i == Layout.SPACE_INDEX && preview == 0 && board.leftStick.combing) label = "Space · LS 2";
            if (bounds.width() < 48 * dp) label = Layout.compact(label);
            int size = label.length() == 1 || (key.width > 2 && bounds.width() >= 140 * dp) ? 16 : 12;
            if (bounds.width() < 38 * dp && bounds.height() < 48 * dp) size = 11;
            if (key.values[0].equals("nav")) size = bounds.width() < 80 * dp ? 10 : 12;
            text(canvas, label, bounds.centerX(), bounds.centerY(), bright ? colors[Layout.FLOOR] : colors[Layout.LABEL],
                    size, selected || active);
            if (held) continue;
            if (active) mark(canvas, bounds.centerX(), bounds.bottom - 5 * dp, board, key.values[0], true);
            for (int j = 1; j < 9; j++) {
                String hint = key.labels[j];
                if (hint.isEmpty()) continue;
                boolean nav = key.values[0].equals("nav");
                boolean ctrl = key.values[0].equals("ctrl");
                boolean narrow = bounds.width() < 52 * dp;
                // Diagonal labels do not fit beside the arrows on a narrow Nav key.
                if (nav && narrow && DX[j] != 0 && DY[j] != 0) continue;
                if ((nav && bounds.width() < 110 * dp) || narrow
                        || (i == Layout.SPACE_INDEX && bounds.width() < 140 * dp)) hint = Layout.compact(hint);
                boolean on = board.active(key.values[j]) || preview == j;
                int font = bounds.width() >= (nav ? 110 : 72) * dp && bounds.height() >= 48 * dp ? 12 : 8;
                if (ctrl) font = narrow ? 7 : 9;
                float pad = Math.max(font, hint.length() * font * 0.30f + 2) * dp;
                if (ctrl && narrow) pad = bounds.width() / 4;
                float x = bounds.centerX() + DX[j] * (bounds.width() / 2 - pad);
                float y = bounds.centerY() + DY[j] * (bounds.height() / 2 - 8 * dp);
                if (narrow) y = bounds.centerY() + DY[j] * bounds.height() * 0.38f;
                text(canvas, hint, x, y, bright ? colors[Layout.FLOOR] : on ? colors[Layout.FOCUS] : colors[Layout.LABEL], font, on);
                if (board.active(key.values[j])) mark(canvas, x, y + (DY[j] < 0 ? 7 : -7) * dp, board, key.values[j], bright);
            }
        }
    }

    private void mark(Canvas canvas, float x, float y, Board board, String value, boolean bright) {
        int bit = Board.modifier(value);
        if (bit == 0) return;
        float half = (board.locks & bit) == 0 ? 2 * dp : 6 * dp;
        paint.setColor(bright ? colors[Layout.FLOOR] : colors[Layout.FOCUS]);
        canvas.drawRoundRect(x - half, y - dp, x + half, y + dp, dp, dp, paint);
    }

    @Override public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_CANCEL) {
            reset();
            return true;
        }
        if (action == MotionEvent.ACTION_DOWN) {
            reset();
            originX = event.getX();
            originY = event.getY();
            for (int i = 0; i < Layout.KEYS.length; i++) {
                Key key = Layout.KEYS[i];
                locate(key);
                if (!bounds.contains(originX, originY)) continue;
                ime.beginTouch();
                pressed = i;
                if (i == Layout.SPACE_INDEX) {
                    halfSpace = Math.max(dp, bounds.width() / 2);
                    verticalTravel = Math.max(dp, Math.min(30 * dp, bounds.height() / 2 + 3 * dp));
                }
                pointer = event.getPointerId(0);
                performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
                preview(0, event.getEventTime());
                break;
            }
            return true;
        }
        int index = event.findPointerIndex(pointer);
        if (pressed < 0 || index < 0) return true;
        float dx = event.getX(index) - originX, dy = event.getY(index) - originY;
        if (pressed == Layout.SPACE_INDEX) {
            for (int i = 0; i < event.getHistorySize(); i++) {
                dragSpace(event.getHistoricalX(index, i), event.getHistoricalY(index, i));
            }
            dragSpace(event.getX(index), event.getY(index));
        } else {
            int next = Board.flick(Layout.KEYS[pressed], dx, dy, 12 * dp);
            if (next != gesture) preview(next, event.getEventTime());
        }
        if ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP)
                && index == event.getActionIndex()) {
            if (!hold.fired && !dragged) {
                ime.board().selection = pressed;
                ime.runAction(Board.FLICKS[gesture], event.getEventTime() - gestureSince >= Board.LOCK);
            }
            reset();
        }
        return true;
    }
}
