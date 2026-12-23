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

        void reset() { teeth = 0; }

        int sample(float x) {
            if (!Float.isFinite(x)) return 0;
            if (x * teeth < 0) teeth = 0;
            int before = Math.abs(teeth), after = before;
            float travel = Math.abs(x);
            while (after > 0 && travel < after / 5f - 0.03f) after--;
            while (after < 5 && travel >= (after + 1) / 5f) after++;
            int sign = x < 0 ? -1 : 1;
            teeth = after * sign;
            return sign * Math.max(0, after - before);
        }
    }
    int mods, locks, outputMods;
    long flickStarted;

    void release() {
        mods = locks = outputMods = 0;
        caps = fn = false;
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
    boolean caps, symbols, fn, nav;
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
            case "symbols": return symbols;
            case "fn": return fn;
            case "nav": return nav;
            default: return (modifier(value) & mods) != 0;
        }
    }

    String center(Key key, boolean label) {
        if (key.y == 0 && fn) return key.values[1];
        if (symbols && key.values[0].length() == 1) {
            for (int i = 2; i <= 4; i++) {
                if (key.values[i].length() == 1) return key.values[i];
            }
        }
        String s = label ? key.labels[0] : key.values[0];
        if ((mods & ~SHIFT) != 0) return s;
        if ((mods & SHIFT) != 0 && (s.equals("'") || s.equals("/"))) return key.values[2];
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
            steps = stickComb.sample(x);
            return steps == 0 ? "" : steps < 0 ? "cursorLeft" : "cursorRight";
        }
        if (stickComb.teeth != 0) {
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
            case "symbols": symbols = !symbols; fn = false; return "";
            case "fn": fn = !fn; symbols = false; return "";
            case "nav": nav = !nav; return "";
            default:
                outputMods = mods;
                mods = locks;
                fn = false;
                return action;
        }
    }
}
