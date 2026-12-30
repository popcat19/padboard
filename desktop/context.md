# Desktop

Purpose: Locate the Wayland keyboard and its command interface.

- board.h: Define desktop keyboard state and the compositor boundary.
- board.c: Resolve keyboard actions and paint the same geometry used for hit testing.
- cli.c: Serialize local actions, dispatch analog input and acknowledge startup.
- touch.c: Track fingers, modifier holds and slide mode.
- stick.c: Resolve flicks, Space caret combing and left-stick D-pad steps.
- overlay.c: Host a non-interactive-keyboard layer with pointer and touch input.
- build.sh: Generate client bindings and compile the local Wayland executable.
- haptic.c: Play key ticks on an evdev rumble device.
- palette.c: Follow Stylix Base16 updates without replacing a good palette with a partial one.
- protocols/: Vendored layer-shell and virtual-keyboard XML with embedded licenses.
