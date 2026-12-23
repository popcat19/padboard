#!/usr/bin/env bash
# Purpose: Generate client bindings and compile the local Wayland executable.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
export TMPDIR="$PWD/build"
python3 shared/generate.py
protocols=$(pkg-config --variable=pkgdatadir wayland-protocols)
protocol() {
	wayland-scanner client-header "$1" "build/$2.h"
	wayland-scanner private-code "$1" "build/$2.c"
}
protocol "$protocols/stable/xdg-shell/xdg-shell.xml" xdg
protocol desktop/protocols/wlr-layer-shell-unstable-v1.xml layer
protocol desktop/protocols/virtual-keyboard-unstable-v1.xml virtual
read -ra flags <<<"$(pkg-config --cflags --libs wayland-client wayland-cursor cairo xkbcommon)"
cc -D_GNU_SOURCE -std=c17 -Wall -Wextra -Werror -Wno-unused-parameter -O2 -Ibuild \
	desktop/*.c build/{xdg,layer,virtual}.c "${flags[@]}" -lm -o build/padboard
mv build/padboard ./padboard
