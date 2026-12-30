#!/usr/bin/env bash
# Purpose: Run native and JVM checks, then exercise the isolated headless socket.
set -euo pipefail
cd "$(dirname "$0")/.."
./desktop/build.sh
export TMPDIR="$PWD/build"
read -ra flags <<<"$(pkg-config --cflags --libs cairo)"
cc -D_GNU_SOURCE -std=c17 -Wall -Wextra -Werror -Ibuild -Idesktop -O1 -g \
	-fsanitize=address,undefined -fno-omit-frame-pointer tests/board-test.c desktop/board.c desktop/{haptic,stick,palette,touch}.c \
	"${flags[@]}" -lm -o build/board-test
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 build/board-test
export JAVA_TOOL_OPTIONS="-Djava.io.tmpdir=$TMPDIR -XX:-UsePerfData"
javac --release 11 -Xlint:all -Werror -encoding UTF-8 -d build/tests \
	android/src/{Key,Board,Palette}.java build/Layout.java tests/BoardTest.java
java -cp build/tests wine.dawn.padboard.BoardTest
export PADBOARD_HEADLESS=1
XDG_RUNTIME_DIR=$(mktemp -d "$TMPDIR/test.XXXXXX")
export XDG_RUNTIME_DIR
trap './padboard hide; rm -rf "$XDG_RUNTIME_DIR"' EXIT
hidden() {
	local code=0
	./padboard status >"$XDG_RUNTIME_DIR/state" || code=$?
	[[ $code == 1 && $(<"$XDG_RUNTIME_DIR/state") == hidden ]]
}
hidden
./padboard toggle
./padboard show
[[ $(./padboard status) == shown ]]
[[ -S $XDG_RUNTIME_DIR/padboard-test-stick.ls ]]
[[ $(./padboard select) == g ]]
./padboard cycle
[[ $(./padboard select) == space ]]
./padboard cycle
[[ $(./padboard select) == g ]]
[[ $(./padboard flick-ne) == F5 ]]
[[ $(./padboard flick-sw) == F5 ]]
if WAYLAND_DISPLAY=another-test ./padboard select 2>/dev/null; then exit 1; fi
python3 tests/stick-test.py
./padboard up
./padboard shift
[[ $(./padboard select) == T ]]
[[ $(./padboard select) == t ]]
[[ $(./padboard flick-ne) == 5 ]]
[[ $(./padboard flick-sw) == % ]]
[[ $(./padboard select) == t ]]
for action in space enter backspace cursorLeft cursorRight; do
	[[ $(./padboard "$action") == "$action" ]]
done
./padboard lock-shift
./padboard comb
[[ ! -e $XDG_RUNTIME_DIR/padboard-test-stick.ls ]]
./padboard jump-nav
./padboard toggle
[[ ! -e $XDG_RUNTIME_DIR/padboard-test-stick.sock ]]
hidden
./padboard show
[[ -S $XDG_RUNTIME_DIR/padboard-test-stick.ls ]]
[[ $(./padboard select) == T ]]
[[ $(./padboard select) == T ]]
./padboard shift
./padboard shift
./padboard hide
./padboard show
[[ $(./padboard select) == T ]]
[[ $(./padboard select) == t ]]
./padboard hide
seq 8 | xargs -P4 -n1 bash -c './padboard toggle'
hidden
for record in '\001\004' '\001\004\001\000\000' '\002\004\001\000'; do
	printf '%b' "$record" >"$XDG_RUNTIME_DIR/padboard-test.sock.state"
	./padboard show
	[[ $(./padboard select) == g ]]
	./padboard hide
done
mode="$XDG_RUNTIME_DIR/mode"
cat >"$mode" <<-EOF
	#!$BASH
	echo "\$1" >>"$mode.log"
EOF
chmod +x "$mode"
PADBOARD_MODE_COMMAND="$mode" ./padboard show
for _ in 1 2; do
	./padboard comb
	sleep 0.2
done
./padboard select >/dev/null
./padboard hide
[[ $(<"$mode.log") == $'point\ntype' ]]
echo 'Headless dispatch, status and concurrent toggles passed'
