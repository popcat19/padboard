// Purpose: Verify touch and gamepad gestures, modifiers and generated navigation.
package wine.dawn.padboard;

import java.util.Random;

public final class BoardTest {
    private static void expect(String actual, String expected) {
        if (!actual.equals(expected)) throw new AssertionError(actual + " != " + expected);
    }

    private static void straightFlicks() {
        Key e = Layout.KEYS[2], q = Layout.KEYS[0], nav = Layout.KEYS[Layout.SPACE_INDEX + 1];
        int[][] cases = {{0, -20, 2}, {-3, -20, 2}, {20, 3, 2}, {3, 20, 3}, {-20, -3, 3}, {-20, -20, 1}};
        for (int[] c : cases) {
            if (Board.flick(e, c[0], c[1], 12) != c[2]) throw new AssertionError("nearest corner");
        }
        if (Board.flick(q, -3, -20, 12) != 1 || Board.flick(q, 3, -20, 12) != 2) throw new AssertionError("near side");
        if (Board.flick(nav, 0, -20, 12) != 7 || Board.flick(nav, -20, 0, 12) != 5) throw new AssertionError("arrows");
    }

    private static void corners() {
        straightFlicks();
        Board board = new Board();
        String[] raised = {"1 2 3 4 5 6 7 8 9 0", "F1 F2 F3 F4 F5 F6 - = [ ]", "F7 F8 F9 F10 F11 F12 # \\ pageUp pageDown"};
        String[] lowered = {"! @ # $ % ^ & * ( )", "F1 F2 F3 F4 F5 F6 _ + { }", "F7 F8 F9 F10 F11 F12 ~ | home end"};
        for (int row = 0; row < 3; row++) {
            for (int col = 0; col < 10; col++) {
                board.selection = row * 10 + col;
                for (int dy : new int[]{-1, 1}) {
                    String output = (dy < 0 ? raised : lowered)[row].split(" ")[col];
                    expect(board.apply(Board.FLICKS[Board.flick(Layout.KEYS[board.selection], -dy * 15, dy * 15, 12)]), output);
                    expect(board.stick(-dy, dy), "");
                    expect(board.apply(board.stick(0, 0)), output);
                }
            }
        }
        board.selection = Layout.SPACE_INDEX - 1;
        board.apply("select");
        board.apply("space");
        if (board.outputMods != Board.ALT || board.mods != 0) throw new AssertionError("Alt latch");
        board.selection = Layout.SPACE_INDEX - 4;
        board.apply("flick-sw");
        if (!board.caps) throw new AssertionError("Caps");
        board.apply("flick-sw");
        board.apply("select");
        board.apply("space");
        if (board.outputMods != Board.SHIFT || board.mods != 0) throw new AssertionError("Shift latch");
        board.apply("select", true);
        board.apply("space");
        if (board.mods != Board.SHIFT || board.locks != Board.SHIFT) throw new AssertionError("Shift lock");
        board.selection = 19;
        expect(board.apply("flick-nw"), "'");
        if (board.outputMods != 0) throw new AssertionError("Shift changed quote");
        board.selection = 0;
        expect(board.apply("flick-nw"), "`");
        if (board.outputMods != 0) throw new AssertionError("Shift changed backtick");
        board.selection = Layout.SPACE_INDEX - 3;
        expect(board.apply("select"), "tab");
        if (board.outputMods != Board.SHIFT) throw new AssertionError("Shift+Tab");
        board.selection = Layout.SPACE_INDEX - 4;
        board.apply("select");
        if (board.mods != 0 || board.locks != 0) throw new AssertionError("Shift unlock");
    }

    private static void triggers() {
        Board board = new Board();
        expect(board.trigger(true, true, 1), "");
        expect(board.apply("select"), "G");
        expect(board.apply("select"), "G");
        board.trigger(true, false, 0.8f);
        board.trigger(true, true, 0);
        expect(board.apply("select"), "G");
        expect(board.trigger(true, false, 0), "");
        expect(board.apply("select"), "g");
        board.apply("shift", true);
        board.trigger(true, false, 1);
        board.trigger(true, false, 0);
        expect(board.apply("select"), "G");
        board.apply("shift");
        expect(board.trigger(false, false, 0.31f), "rawEnter");
        if (board.trigger(false, false, 0.25f) != null || board.trigger(false, true, 1) != null
                || board.trigger(false, false, 0) != null || !board.enterHeld()
                || board.trigger(false, true, 0) != null || board.enterHeld())
            throw new AssertionError("duplicate Enter");
        expect(board.trigger(false, true, 1), "rawEnter");
        board.trigger(true, false, 1);
        expect(board.apply("rawEnter"), "rawEnter");
        if (board.outputMods != Board.SHIFT) throw new AssertionError("Shift+Enter");
        board.release();
        if (board.modifiers() != 0) throw new AssertionError("stuck Shift");
        expect(board.trigger(false, true, 1), "rawEnter");
    }

    private static void repeat() {
        Board.Repeat hold = new Board.Repeat();
        Board board = new Board();
        for (String value : new String[]{"", "shift", "alt", "ctrl", "meta", "caps", "nav", "cycle", "hide", "release"}) {
            if (Board.repeatable(value)) throw new AssertionError("repeating " + value);
        }
        for (String value : new String[]{"g", "space", "backspace", "enter", "rawEnter", "delete", "F5", "tab",
                "escape", "cursorUp", "left", "right", "up", "down"}) {
            if (!Board.repeatable(value)) throw new AssertionError("not repeating " + value);
        }
        hold.arm(1, "select", 100);
        if (hold.tick(499) != null || hold.fired || !hold.owns(1)) throw new AssertionError("early touch");
        hold.cancel();
        if (hold.tick(500) != null || hold.fired) throw new AssertionError("quick tap");
        hold.arm(1, "select", 600);
        hold.arm(1, "flick-ne", 900);
        if (hold.tick(1000) != null || hold.deadline() != 1300) throw new AssertionError("gesture change");
        expect(board.apply(hold.tick(1300)), "F5");
        if (!hold.fired || hold.tick(1371) != null) throw new AssertionError("flick interval");
        expect(board.apply(hold.tick(1372)), "F5");
        hold.cancel();
        if (!hold.fired || hold.tick(1500) != null) throw new AssertionError("duplicate release");
        hold.reset();
        if (hold.fired || hold.deadline() != 0 || hold.owns(1)) throw new AssertionError("reset");
        board.trigger(true, true, 1);
        expect(board.apply("select"), "G");
        hold.arm(2, "select", 0);
        expect(board.apply(hold.tick(400)), "G");
        board.trigger(true, true, 0);
        expect(board.apply(hold.tick(472)), "g");
        hold.arm(3, "right", 500);
        if (hold.owns(2)) throw new AssertionError("wrong owner");
        board.apply("right");
        board.apply(hold.tick(900));
        expect(board.apply("select"), "j");
        board.selection = Layout.SPACE_INDEX + 1;
        board.apply("select");
        expect(board.apply(hold.tick(972)), "cursorRight");
        expect(board.apply(hold.tick(1044)), "cursorRight");
        board.release();
        board.selection = 0;
        expect(board.stick(1, -1, 0), "");
        expect(board.stick(-0.6f, 0.6f, 200), "");
        if (board.preview != 3 || board.flickStarted != 200) throw new AssertionError("turn below peak");
        expect(board.stick(-0.7f, 0.7f, 400), "");
        if (board.flickStarted != 200) throw new AssertionError("stable flick restarted");
        expect(board.stick(0, 0, 600), "flick-sw");
        board.stick(1, -1, 700);
        board.stick(-0.6f, 0.6f, 750);
        expect(board.stick(0, 0, 800), "flick-ne");
        board.stick(1, -1, 900);
        board.stick(0, -1, 1600);
        expect(board.stick(0, 0, 1608), "flick-ne");
        if (board.flickStarted != 900) throw new AssertionError("split-axis release lost modifier hold");
        board.stick(1, -1, 1700);
        board.cancelStick();
        expect(board.stick(1, -1, 1800), "");
        expect(board.stick(0, 0, 1900), "");
    }

    private static void movement() {
        Board.Dpad dpad = new Board.Dpad();
        expect(dpad.update("left", true, true), "left");
        expect(dpad.update("left", false, true), "left");
        expect(dpad.update("", true, false), "left");
        expect(dpad.update("left", false, false), "");
        expect(dpad.update("up", false, true), "up");
        expect(dpad.update("up", true, true), "up");
        expect(dpad.update("up", false, false), "up");
        expect(dpad.update("right", true, true), "right");
        expect(dpad.update("", true, false), "");
        dpad.update("down", false, true);
        dpad.reset();
        expect(dpad.update("", true, false), "");
        expect(Board.movement("", 0.5f, 0), "");
        expect(Board.movement("", -0.6f, 0), "left");
        expect(Board.movement("left", -0.3f, 0), "left");
        expect(Board.movement("left", 0.4f, 0), "");
        expect(Board.movement("left", 0, -0.9f), "up");
        expect(Board.movement("up", 0, 0.2f), "");
    }

    private static void start() {
        Board.Start start = new Board.Start();
        if (start.tap(10) || start.expire(210) || !start.tap(210) || start.expire(211))
            throw new AssertionError("inclusive double Start");
        if (start.tap(400) || !start.expire(601) || start.expire(602) || start.tap(603))
            throw new AssertionError("single Start deadline");
        start.reset();
        if (start.expire(2000) || start.tap(2001)) throw new AssertionError("cancel Start");

        Board board = new Board();
        board.selection = 4;
        board.stick(1, 0);
        board.jumpNav();
        expect(board.stick(0, 0), "");
        expect(Layout.KEYS[board.selection].values[0], "nav");
        expect(board.apply("left"), "cursorLeft");
        board.jumpNav();
        if (board.nav || board.selection != 4 || board.saved != Layout.SPACE_INDEX)
            throw new AssertionError("restore highlight");
        board.jumpNav();
        board.apply("select");
        if (board.selection != 4 || board.nav) throw new AssertionError("exit via Nav");
        board.jumpNav();
        board.apply("cycle");
        if (board.saved != 4) throw new AssertionError("cycle saved temporary Nav");
        board.selection = Layout.NAV_INDEX;
        board.apply("select");
        board.jumpNav();
        board.jumpNav();
        expect(board.apply("down"), "cursorDown");
        board.jumpNav();
        board.release();
        board.selection = 2;
        board.jumpNav();
        expect(board.apply("right"), "cursorRight");
        board.jumpNav();
        if (board.selection != 2 || board.nav) throw new AssertionError("stale Nav return");
    }

    private static void leftStick() {
        Board board = new Board();
        Board.LeftStick stick = board.leftStick;
        if (!stick.combing) throw new AssertionError("default comb");
        String move = stick.sample(1, 0);
        expect(move, "right");
        if (stick.steps != 2) throw new AssertionError("horizontal count");
        for (int i = 0; i < stick.steps; i++) expect(board.apply(move), "");
        if (board.selection != Layout.START + 2) throw new AssertionError("highlight comb");
        expect(stick.sample(1, 0), "");
        expect(stick.sample(0.98f, 1), "");
        expect(stick.sample(0.6f, 1), "");
        expect(stick.sample(1, 0), "");
        expect(stick.sample(0.1f, 0), "");
        expect(stick.sample(-0.01f, 1), "");
        expect(stick.sample(1, 0), "");
        if (stick.steps != 0) throw new AssertionError("partial rearm");
        expect(stick.sample(-1, 0), "left");
        if (stick.steps != 2) throw new AssertionError("direct reversal");
        expect(stick.sample(0, 0), "");
        expect(stick.sample(10921 / 32767f, 0), "");
        expect(stick.sample(10922 / 32767f, 0), "right");
        if (stick.steps != 1) throw new AssertionError("first tooth at one third");
        expect(stick.sample(0.2f, 0), "");
        expect(stick.sample(10922 / 32767f, 0), "");
        expect(stick.sample(32766 / 32767f, 0), "");
        expect(stick.sample(1, 0), "right");
        if (stick.steps != 1) throw new AssertionError("second step only");
        board.apply("cycle");
        expect(stick.sample(1, 0), "");
        expect(stick.sample(0, 0), "");
        expect(stick.sample(0.32f, 0), "");
        expect(stick.sample(1f / 3, 0), "right");
        board.jumpNav();
        expect(stick.sample(1, 0), "");
        expect(stick.sample(0, 0), "");
        expect(stick.sample(0, -0.32f), "");
        expect(stick.sample(0, -1f / 3), "up");
        if (stick.steps != 1) throw new AssertionError("vertical first tooth");
        move = stick.sample(0, -1);
        if (stick.steps != 1) throw new AssertionError("vertical second tooth");
        for (int i = 0; i < stick.steps; i++) expect(board.apply(move), "cursorUp");
        expect(stick.sample(0, -0.2f), "");
        expect(stick.sample(0, -1), "");
        expect(stick.sample(0, 1), "down");
        stick.toggle();
        expect(stick.sample(0, 1), "");
        expect(stick.sample(0, 0), "");
        expect(stick.sample(0, 1), "down");
        stick.toggle();
        stick.reset();
        expect(stick.sample(0.4f, 0), "right");
        if (stick.steps != 1 || !stick.combing) throw new AssertionError("reset comb");
    }

    private static void reopen() {
        Board board = new Board();
        board.selection = 4;
        board.saved = 7;
        board.apply("ctrl", true);
        expect(board.apply("backspace"), "backspace");
        board.apply("alt");
        board.apply("caps");
        board.jumpNav();
        board.trigger(true, true, 1);
        board.trigger(true, false, 1);
        expect(board.trigger(false, true, 1), "rawEnter");
        board.trigger(false, false, 1);
        expect(board.stick(1, 0), "");
        if (board.preview == 0) throw new AssertionError("no pending flick");
        board.leftStick.toggle();
        expect(board.leftStick.sample(1, 0), "right");
        expect(board.apply("hide"), "hide");
        board.close();
        board.open();
        if (board.selection != 4 || board.saved != Layout.SPACE_INDEX || board.nav || board.caps)
            throw new AssertionError("reopened highlight or mode");
        if (board.modifiers() != (Board.CTRL | Board.ALT) || board.locks != Board.CTRL
                || board.outputMods != 0 || board.enterHeld() || board.preview != 0)
            throw new AssertionError("reopened modifiers or held gesture");
        expect(board.stick(1, 0), "");
        expect(board.stick(0, 0), "");
        expect(board.leftStick.sample(1, 0), "");
        expect(board.leftStick.sample(0, 0), "");
        expect(board.leftStick.sample(1f / 3, 0), "right");
        if (!board.leftStick.combing || board.leftStick.steps != 1)
            throw new AssertionError("reopen did not restore comb with neutral rearm");
        expect(board.apply("space"), "space");
        if (board.outputMods != (Board.CTRL | Board.ALT) || board.mods != Board.CTRL)
            throw new AssertionError("reopened latch not consumed once or lock lost");
        board.jumpNav();
        board.jumpNav();
        if (board.selection != 4 || board.nav) throw new AssertionError("stale Start return");

        board.selection = Layout.NAV_INDEX;
        board.apply("select");
        board.close();
        board.open();
        if (board.selection != Layout.NAV_INDEX || board.nav)
            throw new AssertionError("nav highlight should survive without nav mode");
        board.selection = 2;
        board.apply("shift");
        board.jumpNav();
        board.selection = Layout.SPACE_INDEX - 2;
        expect(board.apply("flick-se"), "hide");
        board.open();
        if (board.selection != 2 || board.modifiers() != (Board.CTRL | Board.SHIFT))
            throw new AssertionError("touch hide overwrote the pre-Start highlight or modifiers");
        board.jumpNav();
        board.release();
        board.open();
        if (board.selection != 2 || board.modifiers() != 0 || board.locks != 0)
            throw new AssertionError("hard release should retain only highlight");
    }

    public static void main(String[] args) {
        start();
        reopen();
        leftStick();
        repeat();
        movement();
        triggers();
        corners();
        if (Palette.hue(0xff808080) != 20 || Palette.hue(0xffff0000) != 29
                || Layout.COLORS[20][Layout.LABEL] != 0xfff8a4a3
                || Layout.COLORS[250][Layout.ACTIVE] != 0xffbcdbfc) throw new AssertionError("PMD seed");
        Board board = new Board();
        if (Layout.KEYS.length != 39) throw new AssertionError("thumb row");
        board.selection = Layout.SPACE_INDEX;
        board.apply("left");
        expect(Layout.KEYS[board.selection].values[0], "alt");
        board.apply("left");
        expect(Layout.KEYS[board.selection].values[0], "meta");
        board.apply("left");
        expect(board.apply("select"), "tab");
        for (String name : new String[]{"shift", "ctrl"}) {
            board.apply("left");
            expect(Layout.KEYS[board.selection].values[0], name);
        }
        board.apply("left");
        expect(board.apply("select"), "enter");
        board.apply("left");
        expect(board.apply("select"), "backspace");
        expect(board.apply("flick-ne"), "delete");
        board.selection = 10;
        expect(board.apply("flick-nw"), "escape");
        board.selection = 0;
        expect(board.apply("flick-nw"), "`");
        expect(board.apply("flick-se"), "~");
        for (String column : new String[]{"qaz", "wsx", "edc", "rfv", "tgb", "yhn", "ujm", "ik,", "ol."}) {
            for (int row = 0; row < 3; row++) {
                expect(board.apply("select"), column.substring(row, row + 1));
                if (row < 2) board.apply("down");
            }
            board.apply("up");
            board.apply("up");
            board.apply("right");
        }
        expect(board.apply("select"), "p");
        board.apply("down");
        expect(board.apply("select"), ":");
        board.apply("shift");
        expect(board.apply("select"), ";");
        if (board.outputMods != 0) throw new AssertionError("Shift consumed twice");
        expect(board.apply("flick-nw"), "'");
        expect(board.apply("flick-se"), "\"");
        board.apply("down");
        expect(board.apply("select"), "/");
        board.apply("shift");
        expect(board.apply("select"), "?");
        expect(board.apply("flick-nw"), "?");
        for (String output : new String[]{">", "<"}) {
            board.apply("left");
            expect(board.apply("flick-nw"), output);
            board.apply("shift");
            expect(board.apply("select"), output);
        }
        board.selection = Layout.START;
        board.apply("right");
        board.apply("cycle");
        expect(board.apply("select"), "space");
        expect(board.stick(1, 0), "cursorRight");
        if (board.steps != 5) throw new AssertionError("rim");
        expect(board.stick(1, 0), "");
        expect(board.stick(0.99f, 0), "");
        expect(board.stick(1, 0), "");
        expect(board.stick(0.60f, 0), "");
        expect(board.stick(1, 0), "cursorRight");
        if (board.steps != 2) throw new AssertionError("partial return");
        expect(board.stick(-1, 0), "cursorLeft");
        if (board.steps != -5) throw new AssertionError("reverse");
        expect(board.stick(0, 0), "");
        board.apply("cycle");
        expect(board.apply("select"), "h");
        board.apply("left");
        board.stick(0.8f, -0.8f);
        board.apply("cycle");
        expect(board.stick(1, 0), "");
        expect(board.stick(0, 0), "");
        board.apply("cycle");
        Board.Comb drag = new Board.Comb();
        if (drag.sample(20, 0, 100, 36) != 1 || drag.sample(19, 0, 100, 36) != 0
                || drag.sample(20, 0, 100, 36) != 0 || drag.sample(15, 0, 100, 36) != 0
                || drag.sample(40, 80, 100, 36) != 2 || drag.sample(-200, 0, 100, 36) != -5) {
            throw new AssertionError("touch hysteresis");
        }
        drag.reset();
        expect(drag.arrow(drag.sample(4, -12, 100, 36)), "cursorUp");
        if (drag.sample(80, -36, 100, 36) != -2 || drag.sample(80, -24, 100, 36) != 0
                || drag.sample(80, -36, 100, 36) != -1 || drag.sample(0, 36, 100, 36) != 3)
            throw new AssertionError("vertical touch");
        board.apply("cycle");
        expect(board.stick(0.1f, -1), "cursorUp");
        if (board.steps != -3) throw new AssertionError("vertical rim");
        expect(board.stick(1, -0.99f), "");
        expect(board.stick(1, -1), "");
        expect(board.stick(0, 1), "cursorDown");
        if (board.steps != 3) throw new AssertionError("vertical reversal");
        expect(board.stick(0, 0), "");
        board.apply("cycle");
        expect(board.apply("select"), "g");
        expect(board.apply(Board.FLICKS[Board.flick(Layout.KEYS[board.selection], 4, 3, 12)]), "g");
        expect(board.stick(1, 0), "");
        expect(board.stick(0.75f, -0.75f), "");
        expect(board.stick(0.33f, 0), "");
        expect(board.apply(board.stick(0, 0)), "F5");
        expect(board.stick(0, 0), "");
        board.selection = Layout.SPACE_INDEX - 2;
        board.apply("select", true);
        board.selection = 0;
        expect(board.apply("select"), "q");
        if (board.mods != Board.META || board.outputMods != Board.META) throw new AssertionError("Meta");
        expect(board.apply("space"), "space");
        expect(board.apply("backspace"), "backspace");
        if (board.mods != Board.META || board.outputMods != Board.META) throw new AssertionError("held");
        board.selection = Layout.SPACE_INDEX - 2;
        board.apply("select");
        if (board.mods != 0 || board.locks != 0) throw new AssertionError("toggle");
        board.selection = 0;
        for (String modifier : new String[]{"shift", "ctrl", "alt", "meta"}) {
            board.apply(modifier);
            board.apply(modifier);
            if (board.mods != 0) throw new AssertionError("cancel");
            board.apply(modifier, true);
            board.apply("backspace");
            if (board.mods != Board.modifier(modifier)) throw new AssertionError("lock");
            board.apply(modifier);
            if (board.mods != 0 || board.locks != 0) throw new AssertionError("unlock");
        }
        board.apply("ctrl");
        board.apply("alt");
        board.apply("space");
        if (board.outputMods != (Board.CTRL | Board.ALT) || board.mods != 0) throw new AssertionError("one shot");
        board.apply("meta");
        board.apply("shift", true);
        board.apply("release");
        if (board.mods != 0 || board.locks != 0 || board.outputMods != 0) throw new AssertionError("release");
        board.apply("meta", true);
        board.apply("hide");
        if (board.mods != Board.META || board.locks != Board.META) throw new AssertionError("hide lost lock");
        board.apply("release");
        expect(board.apply("flick-ne"), "1");
        expect(board.apply("flick-sw"), "!");
        board.apply("shift");
        expect(board.apply("select"), "Q");
        expect(board.apply("select"), "q");
        board.selection = Layout.SPACE_INDEX;
        board.apply("right");
        expect(board.apply("flick-e"), "cursorRight");
        expect(board.apply("flick-nw"), "home");
        board.apply("select");
        expect(board.apply("up"), "cursorUp");
        board.apply("select");
        board.apply("select");
        board.selection = Layout.START;
        board.apply("select");
        if (board.nav) throw new AssertionError("touch failed to exit nav");
        board.apply("caps");
        board.apply("meta");
        expect(board.apply("select"), "g");
        if (board.outputMods != Board.META) throw new AssertionError("Caps modified shortcut");
        if (board.mods != 0) throw new AssertionError("Meta outlived one output");
        board.apply("shift");
        expect(board.apply("space"), "space");
        if (board.outputMods != Board.SHIFT) throw new AssertionError("Shift+Space");
        expect(Board.hat(0, -1), "up");
        expect(Board.hat(1, 0), "right");
        expect(Board.hat(0, 0), "");
        Random rng = new Random(23);
        String[] moves = {"left", "right", "up", "down"};
        boolean[] visited = new boolean[Layout.KEYS.length];
        for (int i = 0; i < 10000; i++) {
            board.apply(moves[rng.nextInt(4)]);
            visited[board.selection] = true;
        }
        for (boolean seen : visited) if (!seen) throw new AssertionError("unreachable");
        System.out.println("Android gestures, modifiers and navigation passed");
    }
}
