// Purpose: Resolve taps, flicks, gamepad gestures and held modifiers without Android dependencies.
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

    static final int DELAY = 400, INTERVAL = 72, LOCK = 600;

    static final class Start {
        private static final int DOUBLE_TAP_MS = 200;
        private long deadline;

        long deadline() { return deadline; }
        void reset() { deadline = 0; }

        boolean expire(long now) {
            if (deadline == 0 || now < deadline) return false;
            reset();
            return true;
        }

        boolean tap(long time) {
            if (deadline != 0 && time < deadline) {
                reset();
                return true;
            }
            deadline = time + DOUBLE_TAP_MS + 1; // Include taps exactly on the boundary.
            return false;
        }
    }

    static final class Repeat {
        private int source;
        private String action;
        private long due;
        boolean fired;

        void cancel() { action = null; }

        void reset() {
            cancel();
            fired = false;
        }

        void arm(int source, String action, long now) {
            this.source = source;
            this.action = action;
            due = now + DELAY;
        }

        boolean owns(int source) { return action != null && this.source == source; }
        long deadline() { return action == null ? 0 : due; }

        String tick(long now) {
            if (action == null || now < due) return null;
            fired = true;
            due = now + INTERVAL;
            return action;
        }
    }

    static boolean repeatable(String value) {
        return !value.isEmpty() && modifier(value) == 0 && !value.equals("nav") && !value.equals("caps")
                && !value.equals("hide") && !value.equals("cycle") && !value.equals("release");
    }

    // Reports for the same direction may overlap for the entire hold.
    static final class Dpad {
        private int buttons;
        private String hat = "", current = "";

        String update(String action, boolean fromHat, boolean down) {
            boolean alreadyHeld = held(action);
            if (fromHat) hat = action;
            else if (down) buttons |= 1 << direction(action);
            else buttons &= ~(1 << direction(action));
            if (!action.isEmpty() && down && !alreadyHeld) current = action;
            else if (!held(current)) current = "";
            return current;
        }

        private boolean held(String action) {
            return !action.isEmpty() && (hat.equals(action) || (buttons & (1 << direction(action))) != 0);
        }

        void reset() {
            buttons = 0;
            hat = current = "";
        }
    }

    static String movement(String current, float x, float y) {
        float magnitude = Math.max(Math.abs(x), Math.abs(y));
        if (!(magnitude >= 0.25f)) return "";
        String next = Math.abs(x) > Math.abs(y) ? (x < 0 ? "left" : "right") : (y < 0 ? "up" : "down");
        return magnitude > 0.55f || next.equals(current) ? next : "";
    }

    final LeftStick leftStick = new LeftStick();

    static final class LeftStick {
        private final Comb comb = new Comb(true);
        private boolean displaced, blocked;
        boolean combing = true;
        int steps;
        String current = "";

        void toggle() {
            combing = !combing;
            clearMotion();
        }

        private void clearMotion() {
            blocked = displaced;
            comb.reset();
            steps = 0;
            current = "";
        }

        void reset() {
            displaced = false;
            open();
        }

        void open() {
            combing = true;
            clearMotion();
        }

        String sample(float x, float y) {
            steps = 0;
            displaced = Math.hypot(x, y) >= 3000.0 / 32767;
            if (blocked) {
                blocked = displaced;
                return "";
            }
            if (!combing) return current = movement(current, x, y);
            int delta = comb.sample(x, y, 1, 1);
            steps = Math.abs(delta);
            if (steps == 0) return "";
            if (comb.vertical) return delta < 0 ? "up" : "down";
            return delta < 0 ? "left" : "right";
        }
    }

    static final class Comb {
        private final boolean leftStick;

        Comb() { this(false); }
        private Comb(boolean leftStick) { this.leftStick = leftStick; }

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
            int count = leftStick ? 2 : vertical ? 3 : 5;
            float travel = Math.abs(value);
            double firstLeftStickTooth = 1.0 / 3;
            double toothTolerance = 0.5 / 32767;
            if (leftStick && travel + toothTolerance < firstLeftStickTooth) return 0;
            if (value * teeth < 0) teeth = 0;
            int before = Math.abs(teeth), after = before;
            while (!leftStick && after > 0 && travel < (float)after / count - 0.03f) after--;
            while (after < count && travel + toothTolerance >=
                    (leftStick && after == 0 ? firstLeftStickTooth : (double)(after + 1) / count)) after++;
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

    boolean enterHeld() { return right.held(); }
    int modifiers() { return mods | (left.held() ? SHIFT : 0); }
    long flickStarted;

    void open() {
        saved = Layout.SPACE_INDEX;
        leftStick.open();
    }

    void close() {
        outputMods = 0;
        left.button = left.axis = right.button = right.axis = false;
        leftStick.clearMotion();
        if (returnKey >= 0) selection = returnKey;
        returnKey = -1;
        caps = nav = false;
        cancelStick();
    }

    void release() {
        close();
        mods = locks = 0;
        leftStick.reset();
    }

    void cancelStick() {
        blocked = displaced;
        peak = preview = steps = 0;
        stickComb.reset();
    }

    private void changeModifier(int bit, boolean lock) {
        if ((locks & bit) != 0 || ((mods & bit) != 0 && !lock)) {
            mods &= ~bit;
            locks &= ~bit;
        } else {
            if (lock) locks |= bit;
            mods |= bit;
        }
    }
    private int returnKey = -1;
    private boolean returnNav;
    boolean caps, nav;

    void jumpNav() {
        leftStick.clearMotion();
        cancelStick();
        if (returnKey >= 0) {
            selection = returnKey;
            nav = returnNav;
            returnKey = -1;
            return;
        }
        returnKey = selection;
        returnNav = nav;
        selection = Layout.NAV_INDEX;
        nav = true;
    }

    int preview, origin;
    private float peak;
    private int peakDirection;
    private long peakStarted;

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

    static int flick(Key key, float x, float y, float threshold) {
        if (Math.hypot(x, y) < threshold) return 0;
        if (Math.abs(x) < Math.abs(y) * 0.41f) {
            int straight = y < 0 ? 7 : 8;
            if (!key.values[straight].isEmpty()) return straight;
            // Without a straight label, take the nearest labeled corner on that side.
            int left = y < 0 ? 1 : 3, near = left + (x < 0 ? 0 : 1), far = left + (x < 0 ? 1 : 0);
            return key.values[near].isEmpty() && !key.values[far].isEmpty() ? far : near;
        }
        if (Math.abs(y) < Math.abs(x) * 0.41f) {
            int straight = x < 0 ? 5 : 6;
            if (!key.values[straight].isEmpty()) return straight;
            int top = x < 0 ? 1 : 2, near = top + (y < 0 ? 0 : 2), far = top + (y < 0 ? 2 : 0);
            return key.values[near].isEmpty() && !key.values[far].isEmpty() ? far : near;
        }
        if (x < 0) return y < 0 ? 1 : 3;
        return y < 0 ? 2 : 4;
    }

    String stick(float x, float y) { return stick(x, y, 0); }

    String stick(float x, float y, long time) {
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
            // A quick flick uses the peak; a sustained turn uses the new direction.
            if (time - flickStarted < DELAY) {
                preview = peakDirection;
                flickStarted = peakStarted;
            }
            String action = FLICKS[preview];
            preview = 0;
            peak = 0;
            selection = origin;
            return action;
        }
        if (magnitude >= 0.30f) {
            if (peak == 0) origin = selection;
            int next = flick(Layout.KEYS[origin], x, y, 0);
            if (preview != next) {
                if (preview != 0 && time - flickStarted >= DELAY) {
                    peakDirection = preview;
                    peakStarted = flickStarted;
                }
                flickStarted = time;
            }
            if (magnitude >= peak) {
                peak = magnitude;
                peakDirection = next;
                peakStarted = flickStarted;
            }
            preview = next;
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
            if (returnKey >= 0) jumpNav();
            else leftStick.clearMotion();
            int old = selection;
            selection = saved;
            saved = old;
            nav = false;
            cancelStick();
            return "";
        }
        Key key = Layout.KEYS[selection];
        boolean onNavKey = key.values[0].equals("nav");
        if (!onNavKey) nav = false;
        int direction = direction(action);
        if (direction >= 0) {
            if (!nav) {
                if (!onNavKey) returnKey = -1;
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
        if (action.equals("hide")) {
            close();
            return "hide";
        }
        if (!onNavKey) returnKey = -1;
        if (modifier(action) != 0) {
            changeModifier(modifier(action), longPress);
            return "";
        }
        switch (action) {
            case "": return "";
            case "caps": caps = !caps; return "";
            case "nav":
                if (returnKey >= 0) jumpNav();
                else {
                    leftStick.clearMotion();
                    nav = !nav;
                }
                return "";
            default:
                outputMods = modifiers();
                if (outputMods == SHIFT && action.length() == 1) outputMods = 0;
                mods = locks;
                return action;
        }
    }
}
