// Purpose: Resolve taps, flicks and held modifiers without Android dependencies.
package wine.dawn.padboard;

import java.util.Locale;

final class Board {
    static final int SHIFT = 1, CTRL = 2, ALT = 4, META = 8;
    static final String[] FLICKS = {"select", "flick-nw", "flick-ne", "flick-sw", "flick-se",
            "flick-w", "flick-e", "flick-n", "flick-s"};
    private static final String[] ARROWS = {"cursorLeft", "cursorRight", "cursorUp", "cursorDown"};
    int selection = Layout.START, saved = Layout.SPACE_INDEX;
    final Comb stickComb = new Comb();
    private boolean blocked, displaced;
    int steps;

    static final class Comb {
        private int teeth;
        private boolean locked, vertical;

        void reset() {
            locked = vertical = false;
            teeth = 0;
        }

        String arrow(int delta) {
            if (delta == 0) return "";
            if (vertical) return delta < 0 ? "cursorUp" : "cursorDown";
            return delta < 0 ? "cursorLeft" : "cursorRight";
        }

        int sample(float x, float y, float width, float height) {
            if (!Float.isFinite(x) || !Float.isFinite(y)) return 0;
            if (Math.hypot(x / width, y / height) < 3000.0 / 32767) {
                reset();
                return 0;
            }
            if (!locked) vertical = Math.abs(y) > Math.abs(x);
            float value = vertical ? y / height : x / width;
            int count = vertical ? 3 : 5;
            if (value * teeth < 0) teeth = 0;
            int before = Math.abs(teeth), after = before;
            float travel = Math.abs(value);
            while (after > 0 && travel < (float)after / count - 0.03f) after--;
            while (after < count && travel + 0.5 / 32767 >= (double)(after + 1) / count) after++;
            if (after > 0) locked = true;
            int sign = value < 0 ? -1 : 1;
            teeth = sign * after;
            return sign * Math.max(0, after - before);
        }
    }
    int mods, locks, outputMods;
    private final Trigger left = new Trigger(), right = new Trigger();

    // A controller may report the same trigger as both a key and an axis.
    private static final class Trigger {
        boolean button, axis;
        boolean held() { return button || axis; }
    }

    String trigger(boolean l2, boolean digital, float value) {
        Trigger t = l2 ? left : right;
        boolean wasHeld = t.held();
        if (digital) t.button = value != 0;
        else t.axis = value > (t.axis ? 0.20f : 0.30f);
        if (wasHeld == t.held()) return null;
        if (l2) return "";
        return t.held() ? "rawEnter" : null;
    }

    int modifiers() { return mods | (left.held() ? SHIFT : 0); }
    long flickStarted;

    void release() {
        mods = locks = outputMods = 0;
        left.button = left.axis = right.button = right.axis = false;
        caps = nav = false;
        blocked = displaced;
        peak = preview = steps = 0;
        stickComb.reset();
    }

    private void changeModifier(int bit, boolean lock) {
        if ((locks & bit) != 0 || ((mods & bit) != 0 && !lock)) {
            mods &= ~bit;
            locks &= ~bit;
        } else {
            if (lock || bit == META) locks |= bit;
            mods |= bit;
        }
    }
    boolean caps, nav;
    int preview, origin;
    private float peak;

    static int direction(String action) {
        switch (action) {
            case "left": return 0;
            case "right": return 1;
            case "up": return 2;
            case "down": return 3;
            default: return -1;
        }
    }

    static String hat(float x, float y) {
        if (Math.abs(x) > 0.5f) return x > 0 ? "right" : "left";
        if (Math.abs(y) > 0.5f) return y > 0 ? "down" : "up";
        return "";
    }

    static int modifier(String value) {
        switch (value) {
            case "shift": return SHIFT;
            case "ctrl": return CTRL;
            case "alt": return ALT;
            case "meta": return META;
            default: return 0;
        }
    }

    boolean active(String value) {
        switch (value) {
            case "caps": return caps;
            case "nav": return nav;
            default: return (modifier(value) & modifiers()) != 0;
        }
    }

    String center(Key key, boolean label) {
        String s = label ? key.labels[0] : key.values[0];
        int mods = modifiers();
        if ((mods & ~SHIFT) != 0) return s;
        if ((mods & SHIFT) != 0) s = Layout.shifted(s);
        return s.length() == 1 && caps != ((mods & SHIFT) != 0) ? s.toUpperCase(Locale.ROOT) : s;
    }

    static int flick(float x, float y, float threshold) {
        if (Math.hypot(x, y) < threshold) return 0;
        if (Math.abs(x) < Math.abs(y) * 0.41f) return y < 0 ? 7 : 8;
        if (Math.abs(y) < Math.abs(x) * 0.41f) return x < 0 ? 5 : 6;
        if (x < 0) return y < 0 ? 1 : 3;
        return y < 0 ? 2 : 4;
    }

    String stick(float x, float y) {
        float magnitude = x * x + y * y;
        steps = 0;
        displaced = magnitude >= 0.0084f;
        if (blocked) {
            blocked = displaced;
            return "";
        }
        if (peak == 0 && selection == Layout.SPACE_INDEX) {
            steps = stickComb.sample(x, y, 1, 1);
            return stickComb.arrow(steps);
        }
        if (stickComb.locked) {
            stickComb.reset();
            blocked = displaced;
            return "";
        }
        if (magnitude < 0.075f && peak > 0) {
            String action = FLICKS[preview];
            preview = 0;
            peak = 0;
            selection = origin;
            return action;
        }
        if (magnitude >= 0.30f && magnitude >= peak) {
            if (peak == 0) origin = selection;
            peak = magnitude;
            preview = flick(x, y, 0);
        }
        return "";
    }

    String apply(String action) { return apply(action, false); }

    String apply(String action, boolean longPress) {
        if (action.equals("release")) {
            release();
            return "";
        }
        if (action.equals("cycle")) {
            int old = selection;
            selection = saved;
            saved = old;
            nav = false;
            blocked = displaced;
            peak = preview = steps = 0;
            stickComb.reset();
            return "";
        }
        Key key = Layout.KEYS[selection];
        if (!key.values[0].equals("nav")) nav = false;
        int direction = direction(action);
        if (direction >= 0) {
            if (!nav) {
                selection = key.neighbors[direction];
                return "";
            }
            action = ARROWS[direction];
        }
        for (int i = 0; i < FLICKS.length; i++) {
            if (FLICKS[i].equals(action)) {
                action = i == 0 ? center(key, false) : key.values[i];
                break;
            }
        }
        if (modifier(action) != 0) {
            changeModifier(modifier(action), longPress);
            return "";
        }
        switch (action) {
            case "": return "";
            case "hide": release(); return "hide";
            case "caps": caps = !caps; return "";
            case "nav": nav = !nav; return "";
            default:
                outputMods = modifiers();
                if (outputMods == SHIFT && action.length() == 1) outputMods = 0;
                mods = locks;
                return action;
        }
    }
}
