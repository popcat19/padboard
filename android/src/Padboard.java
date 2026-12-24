// Purpose: Route IME and gamepad input to the active Android editor.
package wine.dawn.padboard;

import android.inputmethodservice.InputMethodService;
import android.hardware.input.InputManager;
import android.util.SparseBooleanArray;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.KeyCharacterMap;
import android.view.MotionEvent;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;

public final class Padboard extends InputMethodService implements InputManager.InputDeviceListener {
    private static final int[] MOD_KEYS = {KeyEvent.KEYCODE_SHIFT_LEFT, KeyEvent.KEYCODE_CTRL_LEFT,
            KeyEvent.KEYCODE_ALT_LEFT, KeyEvent.KEYCODE_META_LEFT};
    private final long[] downAt = new long[MOD_KEYS.length];
    private InputConnection heldEditor;
    private int held;
    private int modifierButton = -1;
    private String buttonModifier;
    private int controllerId = -1;
    private Keyboard keyboard;
    private static final int DPAD = -1, MOVE = -2, FLICK = -3;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Board.Repeat hold = new Board.Repeat();
    private final Board.Dpad dpad = new Board.Dpad();
    private String direction = "";
    private final Board.Start start = new Board.Start();
    private final Runnable singleStart = () -> finishStart(SystemClock.uptimeMillis());
    private boolean flickRepeated;
    private Board board = new Board();
    private final SparseBooleanArray consumed = new SparseBooleanArray();

    @Override public void onCreate() {
        super.onCreate();
        getSystemService(InputManager.class).registerInputDeviceListener(this, null);
    }

    @Override public void onInputDeviceAdded(int id) {}
    @Override public void onInputDeviceChanged(int id) {}
    @Override public void onInputDeviceRemoved(int id) {
        if (id == controllerId) clearInput();
    }

    @Override public void onDestroy() {
        clearInput();
        getSystemService(InputManager.class).unregisterInputDeviceListener(this);
        super.onDestroy();
    }

    @Override public View onCreateInputView() {
        if (keyboard != null) keyboard.reset();
        keyboard = new Keyboard(this);
        return keyboard;
    }

    @Override public boolean onEvaluateFullscreenMode() { return false; }
    @Override public boolean onEvaluateInputViewShown() { return true; }

    @Override public void onStartInput(EditorInfo info, boolean restarting) {
        clearInput();
        super.onStartInput(info, restarting);
    }

    @Override public void onStartInputView(EditorInfo info, boolean restarting) {
        clearInput();
        super.onStartInputView(info, restarting);
        board = new Board();
        if (keyboard != null) {
            keyboard.refreshPalette();
            keyboard.reset();
        }
    }

    @Override public void onFinishInputView(boolean finishingInput) {
        clearInput();
        super.onFinishInputView(finishingInput);
    }

    @Override public void onFinishInput() {
        clearInput();
        super.onFinishInput();
    }

    @Override public void onWindowHidden() {
        clearInput();
        super.onWindowHidden();
    }

    @Override public void onUnbindInput() {
        clearInput();
        super.onUnbindInput();
    }

    private void clearInput() {
        cancelConfirmation();
        if (keyboard != null) keyboard.reset();
        board.release();
        syncModifiers(heldEditor, 0);
        controllerId = modifierButton = -1;
        buttonModifier = null;
        cancelRepeat();
        dpad.reset();
        direction = "";
        cancelStart();
        flickRepeated = false;
        consumed.clear();
    }

    private void syncModifiers(InputConnection editor, int target) {
        if (heldEditor != null && editor != heldEditor) syncModifiers(heldEditor, 0);
        if (editor == null) return;
        for (int i = 0; i < MOD_KEYS.length; i++) {
            int bit = 1 << i;
            if (((held ^ target) & bit) == 0) continue;
            long now = SystemClock.uptimeMillis();
            boolean press = (target & bit) != 0;
            if (press) downAt[i] = now;
            held ^= bit;
            heldEditor = held == 0 ? null : editor;
            editor.sendKeyEvent(new KeyEvent(downAt[i], now,
                    press ? KeyEvent.ACTION_DOWN : KeyEvent.ACTION_UP, MOD_KEYS[i], 0,
                    metaState(held | bit), KeyCharacterMap.VIRTUAL_KEYBOARD, 0,
                    KeyEvent.FLAG_SOFT_KEYBOARD, InputDevice.SOURCE_KEYBOARD));
        }
    }

    Board board() { return board; }

    void runAction(String action) { runAction(action, false); }

    void runAction(String action, boolean longPress) {
        InputConnection editor = getCurrentInputConnection();
        if (heldEditor != null && heldEditor != editor) clearInput();
        String output = board.apply(action, longPress);
        if (keyboard != null) keyboard.invalidate();
        if ("hide".equals(output)) {
            clearInput();
            requestHideSelf(0);
            return;
        }
        if (editor == null) {
            clearInput();
            return;
        }
        try {
            if (!output.isEmpty()) sendOutput(editor, output);
        } finally {
            syncModifiers(editor, board.modifiers());
        }
    }

    private void sendOutput(InputConnection editor, String output) {
        int mods = board.outputMods;
        if ("enter".equals(output) && mods == 0 && sendDefaultEditorAction(true)) return;
        if ("space".equals(output)) {
            if (mods == 0) editor.commitText(" ", 1);
            else sendChord(editor, KeyEvent.KEYCODE_SPACE, metaState(mods));
            return;
        }
        if (output.length() == 1 && (mods & ~Board.SHIFT) == 0) {
            editor.commitText(output, 1);
            return;
        }
        int state = metaState(mods);
        if (output.length() == 1) {
            KeyEvent[] events = KeyCharacterMap.load(KeyCharacterMap.VIRTUAL_KEYBOARD)
                    .getEvents(output.toCharArray());
            if (events == null) return;
            for (KeyEvent event : events) {
                if (event.getAction() == KeyEvent.ACTION_DOWN && !KeyEvent.isModifierKey(event.getKeyCode())) {
                    sendChord(editor, event.getKeyCode(), state | event.getMetaState());
                    break;
                }
            }
            return;
        }
        int code;
        switch (output) {
            case "cursorLeft": code = KeyEvent.KEYCODE_DPAD_LEFT; break;
            case "cursorRight": code = KeyEvent.KEYCODE_DPAD_RIGHT; break;
            case "cursorUp": code = KeyEvent.KEYCODE_DPAD_UP; break;
            case "cursorDown": code = KeyEvent.KEYCODE_DPAD_DOWN; break;
            case "backspace": code = KeyEvent.KEYCODE_DEL; break;
            case "delete": code = KeyEvent.KEYCODE_FORWARD_DEL; break;
            case "rawEnter":
            case "enter": code = KeyEvent.KEYCODE_ENTER; break;
            case "tab": code = KeyEvent.KEYCODE_TAB; break;
            case "escape": code = KeyEvent.KEYCODE_ESCAPE; break;
            case "home": code = KeyEvent.KEYCODE_MOVE_HOME; break;
            case "end": code = KeyEvent.KEYCODE_MOVE_END; break;
            case "pageUp": code = KeyEvent.KEYCODE_PAGE_UP; break;
            case "pageDown": code = KeyEvent.KEYCODE_PAGE_DOWN; break;
            default:
                if (!output.startsWith("F")) return;
                code = KeyEvent.KEYCODE_F1 + Integer.parseInt(output.substring(1)) - 1;
        }
        sendChord(editor, code, state);
    }

    private static int metaState(int mods) {
        int state = 0;
        if ((mods & Board.SHIFT) != 0) state |= KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON;
        if ((mods & Board.CTRL) != 0) state |= KeyEvent.META_CTRL_ON | KeyEvent.META_CTRL_LEFT_ON;
        if ((mods & Board.ALT) != 0) state |= KeyEvent.META_ALT_ON | KeyEvent.META_ALT_LEFT_ON;
        if ((mods & Board.META) != 0) state |= KeyEvent.META_META_ON | KeyEvent.META_META_LEFT_ON;
        return state;
    }

    private void sendChord(InputConnection editor, int code, int state) {
        long now = SystemClock.uptimeMillis();
        KeyEvent down = new KeyEvent(now, now, KeyEvent.ACTION_DOWN, code, 0, state,
                KeyCharacterMap.VIRTUAL_KEYBOARD, 0, KeyEvent.FLAG_SOFT_KEYBOARD, InputDevice.SOURCE_KEYBOARD);
        editor.sendKeyEvent(down);
        editor.sendKeyEvent(KeyEvent.changeAction(down, KeyEvent.ACTION_UP));
    }

    private void cancelRepeat() {
        handler.removeCallbacks(repeat);
        hold.reset();
    }

    private void stop(int source) {
        if (hold.owns(source)) cancelRepeat();
    }

    private final Runnable repeat = new Runnable() {
        @Override public void run() {
            if (!isInputViewShown()) {
                clearInput();
                return;
            }
            String action = hold.tick(SystemClock.uptimeMillis());
            if (action != null) {
                if (hold.owns(FLICK)) {
                    flickRepeated = true;
                    board.selection = board.origin;
                }
                runAction(action);
            }
            if (hold.deadline() != 0) handler.postAtTime(this, hold.deadline());
        }
    };

    private void cancelStart() {
        handler.removeCallbacks(singleStart);
        start.reset();
    }

    private void finishStart(long now) {
        if (!start.expire(now) || !isInputViewShown()) return;
        beginControllerAction();
        board.jumpNav();
        if (keyboard != null) keyboard.invalidate();
    }

    private void tapStart(long time) {
        handler.removeCallbacks(singleStart);
        finishStart(time);
        if (!start.tap(time)) {
            handler.postAtTime(singleStart, start.deadline());
        } else if (isInputViewShown()) {
            clearInput();
            requestHideSelf(0);
        } else {
            showFromController();
        }
    }

    @SuppressWarnings("deprecation")
    private void showFromController() {
        if (android.os.Build.VERSION.SDK_INT >= 28) {
            requestShowSelf(0);
            return;
        }
        android.view.Window window = getWindow().getWindow();
        if (window != null && window.getAttributes().token != null) {
            getSystemService(InputMethodManager.class)
                    .showSoftInputFromInputMethod(window.getAttributes().token, 0);
        }
    }

    void beginTouch() {
        cancelConfirmation();
        cancelStart();
        cancelRepeat();
        board.cancelStick();
    }

    private void beginControllerAction() {
        cancelConfirmation();
        takeControl();
    }

    private void takeControl() {
        if (keyboard != null) keyboard.reset();
        cancelRepeat();
    }

    private void arm(int source, String action, long time) {
        hold.arm(source, action, time);
        handler.postAtTime(repeat, hold.deadline());
    }

    private void press(int source, String action, long time) {
        beginControllerAction();
        if (board.preview != 0) board.cancelStick();
        String value = action.equals("select") ? Layout.KEYS[board.selection].values[0] : action;
        if (Board.repeatable(value)) {
            arm(source, value.equals("enter") ? "rawEnter" : action, time);
        }
        runAction(action);
    }

    private void dpad(String action, boolean fromHat, boolean down, long time) {
        String next = dpad.update(action, fromHat, down);
        if (next.equals(direction)) return;
        cancelConfirmation();
        direction = next;
        if (next.isEmpty()) stop(DPAD);
        else press(DPAD, next, time);
    }

    void moveCaret(String arrow, int steps) {
        for (int i = 0; i < Math.abs(steps); i++) runAction(arrow);
    }

    private void rightStick(float x, float y, long time) {
        int previous = board.preview;
        String action = board.stick(x, y, time);
        if (board.steps != 0) {
            beginControllerAction();
            moveCaret(action, board.steps);
        } else if (board.preview != previous) {
            cancelConfirmation();
            if (board.preview == 0) {
                stop(FLICK);
                if (!flickRepeated) runAction(action, time - board.flickStarted >= Board.LOCK);
                flickRepeated = false;
            } else {
                if (previous == 0) flickRepeated = false;
                beginControllerAction();
                if (Board.repeatable(Layout.KEYS[board.origin].values[board.preview])) {
                    arm(FLICK, Board.FLICKS[board.preview], time);
                }
            }
            if (keyboard != null) keyboard.invalidate();
        }
    }

    private void trigger(boolean left, boolean digital, float value, long time) {
        boolean heldEnter = board.enterHeld();
        String action = board.trigger(left, digital, value);
        if (action != null || heldEnter != board.enterHeld()) cancelConfirmation();
        if (left) {
            if (action != null) runAction(action);
        } else if (action != null) press(KeyEvent.KEYCODE_BUTTON_R2, action, time);
        else if (!board.enterHeld()) stop(KeyEvent.KEYCODE_BUTTON_R2);
    }

    private final Runnable confirm = () -> {
        if (!isInputViewShown()) cancelConfirmation();
        else confirmAt(SystemClock.uptimeMillis());
    };

    private void cancelConfirmation() {
        handler.removeCallbacks(confirm);
        board.leftStick.cancelPending();
    }

    private void confirmAt(long time) {
        String action = board.leftStick.tick(time);
        if (!action.isEmpty()) combStep(action);
    }

    private void combStep(String action) {
        takeControl();
        if (board.preview != 0) board.cancelStick();
        runAction(action);
    }

    private void sample(MotionEvent event, int index) {
        long time = index < 0 ? event.getEventTime() : event.getHistoricalEventTime(index);
        // Replay deadlines in event time before applying each batched state change.
        confirmAt(time);
        if (controllerId != event.getDeviceId()) return;
        trigger(true, false, Math.max(axis(event, MotionEvent.AXIS_LTRIGGER, index),
                axis(event, MotionEvent.AXIS_BRAKE, index)), time);
        trigger(false, false, Math.max(axis(event, MotionEvent.AXIS_RTRIGGER, index),
                axis(event, MotionEvent.AXIS_GAS, index)), time);
        rightStick(axis(event, MotionEvent.AXIS_Z, index), axis(event, MotionEvent.AXIS_RZ, index), time);
        if (controllerId != event.getDeviceId()) return;
        String hat = Board.hat(axis(event, MotionEvent.AXIS_HAT_X, index),
                axis(event, MotionEvent.AXIS_HAT_Y, index));
        dpad(hat, true, !hat.isEmpty(), time);
        if (controllerId != event.getDeviceId()) return;
        Board.LeftStick leftStick = board.leftStick;
        String previous = leftStick.current;
        String next = leftStick.sample(axis(event, MotionEvent.AXIS_X, index),
                axis(event, MotionEvent.AXIS_Y, index), time);
        if (leftStick.combing) {
            if (!next.isEmpty()) combStep(next);
        } else if (!next.equals(previous)) {
            if (next.isEmpty()) stop(MOVE);
            else press(MOVE, next, time);
        }
    }

    private static float axis(MotionEvent event, int axis, int index) {
        return index < 0 ? event.getAxisValue(axis) : event.getHistoricalAxisValue(axis, index);
    }

    @Override public boolean onGenericMotionEvent(MotionEvent event) {
        if (!event.isFromSource(InputDevice.SOURCE_JOYSTICK))
            return super.onGenericMotionEvent(event);
        if (event.getAction() == MotionEvent.ACTION_CANCEL && event.getDeviceId() == controllerId) {
            clearInput();
            return true;
        }
        if (!isInputViewShown() || event.getAction() != MotionEvent.ACTION_MOVE) return super.onGenericMotionEvent(event);
        if (controllerId != -1 && controllerId != event.getDeviceId()) clearInput();
        controllerId = event.getDeviceId();
        for (int i = 0; i < event.getHistorySize(); i++) {
            sample(event, i);
            if (controllerId != event.getDeviceId()) return true;
        }
        sample(event, -1);
        handler.removeCallbacks(confirm);
        long due = board.leftStick.deadline();
        if (due != 0) handler.postAtTime(confirm, due);
        return true;
    }

    private static String control(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_LEFT: return "left";
            case KeyEvent.KEYCODE_DPAD_RIGHT: return "right";
            case KeyEvent.KEYCODE_DPAD_UP: return "up";
            case KeyEvent.KEYCODE_DPAD_DOWN: return "down";
            case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_BUTTON_THUMBR:
            case KeyEvent.KEYCODE_BUTTON_A: return "select";
            case KeyEvent.KEYCODE_BUTTON_THUMBL: return "cycle";
            case KeyEvent.KEYCODE_BUTTON_L2:
            case KeyEvent.KEYCODE_BUTTON_R2: return "trigger";
            case KeyEvent.KEYCODE_BUTTON_B: return "hide";
            case KeyEvent.KEYCODE_BUTTON_X: return "backspace";
            case KeyEvent.KEYCODE_BUTTON_Y: return "space";
            case KeyEvent.KEYCODE_BUTTON_L1: return "space";
            case KeyEvent.KEYCODE_BUTTON_R1: return "backspace";
            case KeyEvent.KEYCODE_BUTTON_START: return "start";
            case KeyEvent.KEYCODE_BUTTON_SELECT: return "toggleStick";
            default: return null;
        }
    }

    @Override public boolean onKeyDown(int code, KeyEvent event) {
        String action = control(code);
        boolean controller = event.isFromSource(InputDevice.SOURCE_GAMEPAD)
                || event.isFromSource(InputDevice.SOURCE_DPAD)
                || event.isFromSource(InputDevice.SOURCE_JOYSTICK)
                || KeyEvent.isGamepadButton(code);
        if (action == null || !controller || (!isInputViewShown() && code != KeyEvent.KEYCODE_BUTTON_START)) {
            return super.onKeyDown(code, event);
        }
        if (event.getRepeatCount() != 0) return true;
        if (controllerId != -1 && controllerId != event.getDeviceId()) clearInput();
        controllerId = event.getDeviceId();
        if (consumed.get(code)) return true;
        cancelConfirmation();
        consumed.put(code, true);
        if (code == KeyEvent.KEYCODE_BUTTON_START || code == KeyEvent.KEYCODE_BUTTON_SELECT) {
            beginControllerAction();
            board.cancelStick();
            if (keyboard != null) keyboard.invalidate();
            return true;
        }
        if (action.equals("trigger")) {
            trigger(code == KeyEvent.KEYCODE_BUTTON_L2, true, 1, event.getEventTime());
            return true;
        }
        String center = Layout.KEYS[board.selection].values[0];
        if (action.equals("select") && Board.modifier(center) != 0) {
            beginControllerAction();
            board.cancelStick();
            modifierButton = code;
            buttonModifier = center;
            return true;
        }
        if (Board.direction(action) >= 0) dpad(action, false, true, event.getEventTime());
        else press(code, action, event.getEventTime());
        return true;
    }

    @Override public boolean onKeyUp(int code, KeyEvent event) {
        if (controllerId != event.getDeviceId() || !consumed.get(code)) return super.onKeyUp(code, event);
        cancelConfirmation();
        consumed.delete(code);
        if (code == KeyEvent.KEYCODE_BUTTON_START) {
            if (event.isCanceled()) cancelStart();
            else tapStart(event.getEventTime());
            return true;
        }
        if (code == KeyEvent.KEYCODE_BUTTON_SELECT) {
            if (!event.isCanceled() && isInputViewShown()) {
                stop(MOVE);
                board.leftStick.toggle();
                if (keyboard != null) keyboard.invalidate();
            }
            return true;
        }
        if (code == KeyEvent.KEYCODE_BUTTON_L2 || code == KeyEvent.KEYCODE_BUTTON_R2) {
            trigger(code == KeyEvent.KEYCODE_BUTTON_L2, true, 0, event.getEventTime());
        } else if (Board.direction(control(code)) >= 0) {
            dpad(control(code), false, false, event.getEventTime());
        } else stop(code);
        if (code == modifierButton) {
            modifierButton = -1;
            if (!event.isCanceled() && isInputViewShown()) {
                runAction(buttonModifier, event.getEventTime() - event.getDownTime() >= Board.LOCK);
            }
            buttonModifier = null;
        }
        return true;
    }
}
