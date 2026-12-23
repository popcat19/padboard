// Purpose: Route IME and gamepad input to the active Android editor.
package wine.dawn.padboard;

import android.inputmethodservice.InputMethodService;
import android.hardware.input.InputManager;
import android.util.SparseBooleanArray;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.KeyCharacterMap;
import android.view.MotionEvent;
import android.os.SystemClock;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;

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
    private boolean moved;
    private String hat = "";
    private String lastDirection = "";
    private long lastTime;
    private boolean lastWasHat;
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
        keyboard = new Keyboard(this);
        return keyboard;
    }

    @Override public boolean onEvaluateFullscreenMode() { return false; }
    @Override public boolean onEvaluateInputViewShown() { return true; }

    @Override public void onStartInputView(EditorInfo info, boolean restarting) {
        clearInput();
        super.onStartInputView(info, restarting);
        board = new Board();
        moved = false;
        hat = lastDirection = "";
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
        if (keyboard != null) keyboard.reset();
        board.release();
        syncModifiers(heldEditor, 0);
        controllerId = modifierButton = -1;
        buttonModifier = null;
        moved = false;
        hat = lastDirection = "";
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
            board.release();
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

    private void move(String action, boolean fromHat, long time) {
        if (lastWasHat != fromHat && lastDirection.equals(action) && Math.abs(time - lastTime) < 50) return;
        lastDirection = action;
        lastTime = time;
        lastWasHat = fromHat;
        runAction(action);
    }

    void moveCaret(String arrow, int steps) {
        for (int i = 0; i < Math.abs(steps); i++) runAction(arrow);
    }

    private void rightStick(float x, float y, long time) {
        int previous = board.preview;
        String action = board.stick(x, y);
        if (board.preview != 0 && board.preview != previous) board.flickStarted = time;
        if (board.steps != 0) moveCaret(action, board.steps);
        else runAction(action, previous != 0 && time - board.flickStarted >= 600);
    }

    private void trigger(boolean left, boolean digital, float value) {
        String action = board.trigger(left, digital, value);
        if (action != null) runAction(action);
    }

    private void sample(MotionEvent event, int index) {
        trigger(true, false, Math.max(axis(event, MotionEvent.AXIS_LTRIGGER, index),
                axis(event, MotionEvent.AXIS_BRAKE, index)));
        trigger(false, false, Math.max(axis(event, MotionEvent.AXIS_RTRIGGER, index),
                axis(event, MotionEvent.AXIS_GAS, index)));
        rightStick(axis(event, MotionEvent.AXIS_Z, index), axis(event, MotionEvent.AXIS_RZ, index),
                index < 0 ? event.getEventTime() : event.getHistoricalEventTime(index));
    }

    private static float axis(MotionEvent event, int axis, int index) {
        return index < 0 ? event.getAxisValue(axis) : event.getHistoricalAxisValue(axis, index);
    }

    @Override public boolean onGenericMotionEvent(MotionEvent event) {
        if (!isInputViewShown() || !event.isFromSource(InputDevice.SOURCE_JOYSTICK)
                || event.getAction() != MotionEvent.ACTION_MOVE) return super.onGenericMotionEvent(event);
        controllerId = event.getDeviceId();
        for (int i = 0; i < event.getHistorySize(); i++) sample(event, i);
        sample(event, -1);
        String next = Board.hat(event.getAxisValue(MotionEvent.AXIS_HAT_X),
                event.getAxisValue(MotionEvent.AXIS_HAT_Y));
        if (!next.equals(hat) && !next.isEmpty()) move(next, true, event.getEventTime());
        hat = next;
        float x = event.getAxisValue(MotionEvent.AXIS_X);
        float y = event.getAxisValue(MotionEvent.AXIS_Y);
        if (Math.abs(x) < 0.25 && Math.abs(y) < 0.25) moved = false;
        if (!moved && Math.max(Math.abs(x), Math.abs(y)) > 0.55) {
            moved = true;
            runAction(Math.abs(x) > Math.abs(y) ? (x < 0 ? "left" : "right") : (y < 0 ? "up" : "down"));
        }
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
            case KeyEvent.KEYCODE_BUTTON_START: return "enter";
            default: return null;
        }
    }

    @Override public boolean onKeyDown(int code, KeyEvent event) {
        String action = control(code);
        boolean controller = event.isFromSource(InputDevice.SOURCE_GAMEPAD)
                || event.isFromSource(InputDevice.SOURCE_DPAD)
                || event.isFromSource(InputDevice.SOURCE_JOYSTICK)
                || KeyEvent.isGamepadButton(code);
        if (action == null || !controller || !isInputViewShown()) {
            return super.onKeyDown(code, event);
        }
        controllerId = event.getDeviceId();
        consumed.put(code, true);
        if (action.equals("trigger")) {
            if (event.getRepeatCount() == 0) trigger(code == KeyEvent.KEYCODE_BUTTON_L2, true, 1);
            return true;
        }
        String center = Layout.KEYS[board.selection].values[0];
        if (action.equals("select") && event.getRepeatCount() == 0 && Board.modifier(center) != 0) {
            modifierButton = code;
            buttonModifier = center;
            return true;
        }
        if (event.getRepeatCount() == 0 || Board.direction(action) >= 0 || action.equals("backspace")) {
            if (Board.direction(action) >= 0) move(action, false, event.getEventTime());
            else runAction(action);
        }
        return true;
    }

    @Override public boolean onKeyUp(int code, KeyEvent event) {
        if (!consumed.get(code)) return super.onKeyUp(code, event);
        consumed.delete(code);
        if (code == KeyEvent.KEYCODE_BUTTON_L2 || code == KeyEvent.KEYCODE_BUTTON_R2) {
            trigger(code == KeyEvent.KEYCODE_BUTTON_L2, true, 0);
        }
        if (code == modifierButton) {
            modifierButton = -1;
            if (!event.isCanceled() && isInputViewShown()) {
                runAction(buttonModifier, event.getEventTime() - event.getDownTime() >= 600);
            }
            buttonModifier = null;
        }
        return true;
    }
}
