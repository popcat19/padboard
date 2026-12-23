// Purpose: Verify touch and gamepad gestures, modifiers and generated navigation.
package wine.dawn.padboard;

import java.util.Random;

public final class BoardTest {
    private static void expect(String actual, String expected) {
        if (!actual.equals(expected)) throw new AssertionError(actual + " != " + expected);
    }

    private static void corners() {
        Board board = new Board();
        for (String centers : new String[]{"qwertyuiop", "1234567890"}) {
            for (int col = 0; col < 10; col++) {
                board.selection = col;
                String function = "F" + (col + 1);
                expect(board.apply("flick-nw"), function);
                expect(board.apply("flick-ne"), Integer.toString((col + 1) % 10));
                if (col == 1 || col == 2) expect(board.apply("flick-se"), col == 1 ? "~" : "!");
                if (!board.symbols) {
                    board.apply("fn");
                    expect(board.apply("select"), function);
                }
                expect(board.apply("select"), centers.substring(col, col + 1));
            }
            board.apply("symbols");
        }
        board.selection = 0;
        board.apply("up");
        board.apply("flick-nw");
        if (board.mods != 0) throw new AssertionError("Ctrl northwest");
        board.apply("right");
        board.apply("select");
        board.apply("space");
        if (board.outputMods != Board.SHIFT || board.mods != 0) throw new AssertionError("Shift latch");
        board.apply("select", true);
        board.apply("space");
        if (board.mods != Board.SHIFT || board.locks != Board.SHIFT) throw new AssertionError("Shift lock");
        board.apply("select");
        if (board.mods != 0 || board.locks != 0) throw new AssertionError("Shift unlock");
    }

    public static void main(String[] args) {
        corners();
        if (Palette.hue(0xff808080) != 20 || Palette.hue(0xffff0000) != 29
                || Layout.COLORS[20][Layout.LABEL] != 0xfff8a4a3
                || Layout.COLORS[250][Layout.ACTIVE] != 0xffbcdbfc) throw new AssertionError("PMD seed");
        Board board = new Board();
        board.selection = 0;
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
        expect(board.apply("select"), "'");
        board.apply("shift");
        expect(board.apply("select"), "\"");
        expect(board.apply("flick-ne"), "\"");
        board.apply("down");
        expect(board.apply("select"), "/");
        board.apply("shift");
        expect(board.apply("select"), "?");
        expect(board.apply("flick-ne"), "?");
        board.apply("down");
        expect(board.apply("select"), "enter");
        board.apply("left");
        expect(board.apply("select"), "backspace");
        expect(board.apply("flick-ne"), "delete");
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
        if (drag.sample(0.2f) != 1 || drag.sample(0.19f) != 0 || drag.sample(0.2f) != 0
                || drag.sample(0.15f) != 0 || drag.sample(0.4f) != 2 || drag.sample(-2f) != -5) {
            throw new AssertionError("touch hysteresis");
        }
        expect(board.apply("select"), "g");
        expect(board.apply(Board.FLICKS[Board.flick(18, -22, 12)]), "-");
        expect(board.apply(Board.FLICKS[Board.flick(-18, 22, 12)]), "_");
        expect(board.apply(Board.FLICKS[Board.flick(4, 3, 12)]), "g");
        expect(board.stick(1, 0), "");
        expect(board.stick(0.85f, -0.82f), "");
        expect(board.stick(0.33f, 0), "");
        expect(board.apply(board.stick(0, 0)), "-");
        expect(board.stick(0, 0), "");
        board.selection = 0;
        board.apply("up");
        board.apply("flick-ne");
        board.selection = 0;
        expect(board.apply("select"), "q");
        if (board.mods != Board.META || board.outputMods != Board.META) throw new AssertionError("Meta");
        expect(board.apply("space"), "space");
        expect(board.apply("backspace"), "backspace");
        if (board.mods != Board.META || board.outputMods != Board.META) throw new AssertionError("held");
        board.apply("up");
        board.apply("flick-ne");
        if (board.mods != 0 || board.locks != 0) throw new AssertionError("toggle");
        board.selection = 0;
        for (String modifier : new String[]{"shift", "ctrl", "alt"}) {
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
        board.apply("meta");
        board.apply("hide");
        if (board.mods != 0 || board.locks != 0) throw new AssertionError("hide");
        expect(board.apply("flick-ne"), "1");
        expect(board.apply("flick-se"), "escape");
        board.apply("shift");
        expect(board.apply("select"), "Q");
        expect(board.apply("select"), "q");
        board.apply("fn");
        expect(board.apply("select"), "F1");
        board.apply("symbols");
        expect(board.apply("select"), "1");
        board.apply("symbols");
        board.apply("left");
        expect(board.apply("select"), "p");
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
        board.apply("meta");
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
