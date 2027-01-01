# Padboard

A local, US English keyboard for Hyprland and Android. Both builds generate key positions, compass alternates, and navigation from [shared/layout.json](shared/layout.json). No desktop gamepad grab, clipboard, input history or network service.

The ten-column layout follows the inner columns of the Planck keymap. Flick to the top right for Raise or bottom left for Lower, without switching modes.

| Keys | Top right (Raise) | Bottom left (Lower) |
| --- | --- | --- |
| Q through P | 1 2 3 4 5 6 7 8 9 0 | ! @ # $ % ^ & * ( ) |
| A through H | F1 through F6 | F1 through F6 |
| J K L ; | - = [ ] | _ + { } |
| Z through N | F7 through F12 | F7 through F12 |
| M and comma | # and backslash | ~ and pipe |
| Period and slash | PgUp and PgDn | Home and End |

Tap semicolon for **;** or Shift it for **:**. Flick semicolon to the top left for a single quote or bottom right for a double quote. Flick comma, period or slash to the top left for `<`, `>` or `?`. The bottom row is Ctrl, Shift, Tab, Meta, Alt, Space (2 cells), Nav, Bksp, Enter. From Space, move left once for Alt or right once for Nav.

- Q: top left backtick, bottom right tilde.
- A: top left Esc, where the Planck has it.
- Shift: bottom left Caps.
- Meta: bottom left Point, bottom right Hide. Point switches between Type and Point mode, like one Select tap. It is highlighted in Point mode and blank on Android.
- Nav: swipe straight for arrows. Upper corners send Home and PgUp, lower corners End and PgDn. Tap to toggle D-pad cursor mode.
- Bksp: top right Delete.

## NixOS desktop

From a checkout with nixpkgs on the Nix search path:

```sh
cd ~/projects/padboard
nix-shell --run './desktop/build.sh'
./padboard toggle
```

With a flake-only setup, use `nix-shell -I nixpkgs=flake:nixpkgs` and run the build script inside it. The desktop build uses a C17 compiler, pkg-config, Python 3, wayland-scanner, Wayland client and cursor libraries, wayland-protocols, libxkbcommon and Cairo. The JVM tests also need JDK 21.

The executable needs a Wayland session with layer-shell and virtual-keyboard support, US XKB data and a private `XDG_RUNTIME_DIR`. Fredoka is preferred, with system fallback. Set `PADBOARD_OUTPUT` to a connector name such as `DSI-1` to pin the overlay to one screen. Set `PADBOARD_HEIGHT` to a percentage from 10 to 100 to span the full width at that share of the usable height, with keys and labels scaled to fit. Set `PADBOARD_HAPTIC` to the name of a rumble device, or `auto` for the first one found, to vibrate on touch presses, typed keys and modifier taps, with a stronger pulse for a lock. Repeats, highlight moves and held L2 stay silent. It is off by default and needs write access to the event device. All are read when the overlay opens. The bottom-anchored overlay uses keyboard interactivity NONE and an input region restricted to the panel. The focused application receives virtual US keyboard events. Compositor shortcuts still apply. Check the target before typing.

The desktop Kanata profile gives the controller two modes. Padboard opens in Type mode, and Select switches between them.

| Control | Type mode | Point mode |
| --- | --- | --- |
| Left stick | Move the highlight | Move the pointer |
| Right stick | Flick the highlighted key | Scroll |
| D-pad | Arrow keys | Arrow keys |
| A | Type the highlighted key | Left click |
| B | Escape | Mouse back |
| X | Alt for the next key | Right click |
| Y | Ctrl for the next key | Mouse forward |
| L3 | Swap the two highlights | Focus the next screen |
| R3 | Type the highlighted key | Middle click |
| L1, R1 | Space, Backspace | Space, Backspace |
| L2, R2 | Hold Shift, Enter | Hold Shift, Enter |
| Start | Tab | Tab |

In Type mode, tilt the left stick one-third of the way for one step or reach 90% travel for two. Both steps are immediate. Each fires once per direction. Return to center to rearm or change axis. Crossing directly into the opposite direction works too. Double-tapping Select within 300 ms switches controller mouse mode. These mappings live outside this repo.

Set `PADBOARD_MODE_COMMAND` to a program to run it with `type` or `point` whenever the mode changes, for example to show a notification.

For mouse or touch, press a key and drag at least 12 pixels toward an alternate. On a key without a straight label, a straight flick picks the nearest labeled corner on that side. Release to send it from the original key. A short tap sends the center.

| Action | Behavior |
| --- | --- |
| `show`, `toggle`, `hide` | Start or close the overlay. Reopening restores the highlight and latched or locked modifiers. Hide is idempotent. |
| `jump-nav` | Jump to Nav with caret arrows active, or return to the previous highlight and mode. |
| `comb` | Toggle two-step left-stick capture while visible. |
| `cycle` | Swap the active highlight and parked highlight without typing. |
| `status` | Prints shown (exit 0) or hidden (exit 1). Errors exit 2. |
| `left`, `right`, `up`, `down`, `select` | Move the highlight or choose its center. Hidden actions exit 1. |
| `flick-nw`, `flick-ne`, `flick-sw`, `flick-se`, `flick-n`, `flick-s`, `flick-e`, `flick-w` | Choose a labeled alternate. Empty slots do nothing. |
| `shift`, `ctrl`, `alt`, `meta` | Latch for one output. Repeat to cancel. |
| `lock-shift`, `lock-ctrl`, `lock-alt`, `lock-meta` | Lock until the same modifier is tapped again. |
| `release` | Clear modifiers and stop stick capture and repeats without hiding. |
| `caps`, `nav`, `slide` | Toggle caps, D-pad cursor navigation or slide mode. |
| `enter`, `space`, `backspace`, `delete`, `tab`, `escape`, `home`, `end`, `pageUp`, `pageDown`, `cursorLeft`, `cursorRight`, `cursorUp`, `cursorDown` | Send the named key. |

### Key repeat

Hold for 400 ms to start repeating, then once every 72 ms. Controller buttons act immediately. In Type mode, tap Y for Ctrl or X for Alt. The modifier applies to outside clicks and drags until the next Padboard output or a second tap. B sends one Escape. L3, modifiers, B, Start and toggles never repeat.

For mouse, touch and right-stick flicks, release before 400 ms for one output. Hold the center or a labeled alternate to repeat it without another output on release. Moving into another corner restarts the delay. Dragging Space moves the caret and does not auto-repeat. On Android and the right stick, modifier holds still lock at 600 ms.

### Held modifiers

Tap Meta for **Meta/Super**. It follows the same rules as Shift, Ctrl and Alt. Desktop sends real left modifier key transitions and the depressed XKB mask. Super+mouse behavior still depends on the compositor's bindings. Use `./padboard release` to clear all holds. Closing the keyboard releases them too.

Modifiers stay down until the next Padboard output, including during mouse clicks and drags. A second tap cancels. On Android and the right stick, hold the key or corner for 600 ms before releasing to lock; tap again to unlock. Moving into a corner restarts the timer. With Shift alone, printable flicks still type the printed symbol. A locked modifier persists across outputs. Desktop shows [once] or [lock]. Android shows a dot or a longer mark. The IME sends app-level modifier events and clears holds when the input session ends or its active controller disconnects.

These rules use Unexpected Keyboard’s [default timeout and disabled double-tap locking](https://github.com/Julow/Unexpected-Keyboard/blob/95a6f5992311f711eab29c989f4ee01ea7501ef5/srcs/juloo.keyboard2/ConfigPrefs.java#L65-L68), [latching](https://github.com/Julow/Unexpected-Keyboard/blob/95a6f5992311f711eab29c989f4ee01ea7501ef5/srcs/juloo.keyboard2/Pointers.java#L156-L181), [long-press lock](https://github.com/Julow/Unexpected-Keyboard/blob/95a6f5992311f711eab29c989f4ee01ea7501ef5/srcs/juloo.keyboard2/Pointers.java#L432-L440) and [modifier key events](https://github.com/Julow/Unexpected-Keyboard/blob/95a6f5992311f711eab29c989f4ee01ea7501ef5/srcs/juloo.keyboard2/KeyEventHandler.java#L194-L226). Android touch input is single-pointer, so use a latch or lock for chords there.

### Desktop touch holds

On desktop, a modifier or Caps held for 250 ms by touch or mouse stays down until you let go. It never latches or locks, and it clears an earlier latch or lock of the same modifier. Flicked Caps works the same way. Touching another key starts the hold at once, so one finger can hold Ctrl while another types. A tap shorter than 250 ms still latches. Use `lock-shift` and its siblings to lock from the command line.

### Slide mode

Flick Meta to the upper right, or run `./padboard slide`, to switch slide mode on or off. Keys then stay pressed until you lift, for games. Slide a finger from W to A or D to change the held key. Each finger holds its own key. Letter rows lose their corner flicks in this mode, and fingers do not slide between letters and the bottom row. Meta and Nav keep their usual taps and flicks. The mode resets when Padboard closes. Android does not have it.

### Two highlights and Space combing

The filled highlight starts on G. The outlined highlight starts on Space. L3 swaps them, preserving each position while the keyboard is open. Move either highlight to any key when active. Cycling during a stick gesture cancels it until the stick returns to center.

On Space, comb left or right for five character steps or up or down for three line steps. The first step locks the axis until centered. Returning inward is silent. Pull back from the horizontal rim to 60%, then push out again for two more steps. Each threshold rearms 3% below its crossing. Crossing center reverses direction. Holding or releasing adds no steps. Android touch drags measure from the press point.

On desktop, touch and mouse swipes on Space work like [Unexpected Keyboard's space bar](https://github.com/Julow/Unexpected-Keyboard/blob/7bfebd2e63b06905f575e5970a1cfe1990055688/srcs/juloo.keyboard2/Pointers.java#L580-L685) instead. A short swipe moves the caret one step. Keep going and the caret follows your finger, faster when you move faster and backward when you reverse. Vertical swipes run at half speed, and Ctrl slows horizontal ones to a quarter. Latched modifiers stay latched, so Shift can extend a selection over several swipes. Other fingers are ignored until you lift. Tap for a space. The sticks still comb in steps.

### Right-stick transport

While combing is enabled, send left-stick samples to `$XDG_RUNTIME_DIR/padboard-$WAYLAND_DISPLAY-stick.ls`. Use the same coordinates as the right stick. Suppress mouse motion when the socket accepts input, including when its queue is full. After the socket closes, wait for center before restoring pointer motion. Release, disconnect and hide turn combing off.

For the right stick, send one ASCII `X Y` pair per AF_UNIX datagram to `$XDG_RUNTIME_DIR/padboard-$WAYLAND_DISPLAY-stick.sock`. Use a simple display basename, default `wayland-0`. Each axis ranges from -32767 to 32767, positive right and up. No newline or reply. While visible, send `cycle` on L3, `select` on R3, `space` on LB, `backspace` on RB and `enter` on R2. Send `select` on A press, `ctrl` on Y press, `alt` on X press and `escape` on B press. In Point mode, keep the sticks, face buttons and stick clicks for the mouse. These actions neither repeat nor send a release packet. Send `shift-down` on L2 press and `shift-up` on release. L2 works independently of the Shift corner and remains held across multiple outputs. Send `cursorUp`, `cursorDown`, `cursorLeft` or `cursorRight` for D-pad presses. `up`, `down`, `left` and `right` move the highlight instead. Kanata sends `repeat-` followed by the original action for held buttons and directions. Padboard ignores `repeat-select` on non-typing keys. Use `probe` to check the socket without changing modifier state. Send `release` on mode exit or disconnect. Both `release` and `reset` cancel pending gestures and clear held modifiers. Use `0 0` for ordinary stick centering. Treat absent or refused sockets as inactive. The receiver is created after overlay startup. Outside Space, radius 18000 starts a flick on the original key. A quick release below 9000 commits the peak direction once. Holding a direction repeats its alternate until release, with no extra output on centering. Five seconds without stick samples cancels the gesture as a safety timeout.

## Android

Use JDK 21, Python 3 and an existing SDK with platform 36 and build-tools 36.0.0. On NixOS use a Nix-packaged SDK with patched executables. No Gradle or device is required to build.

```sh
export ANDROID_HOME=/path/to/android-sdk
./android/build.sh
```

Output: `build/padboard-debug.apk`, package `wine.dawn.padboard`, minimum Android 8. The local debug key stays under `build/android/`. Preserve it for same-signature updates. This IME has no launcher activity. Once installed, enable Padboard under Settings → Keyboard → On-screen keyboard, then choose it in the system input-method picker.

Tap for center, swipe toward a printed alternate and release, or hold either to repeat. The view tracks one touch at a time. Choose Ctrl then a letter for a shortcut. Flick Meta to the bottom right to hide. Drag Space along either axis to move the cursor. The navigation key has arrow directions and Home, Page Up, End and Page Down corners. Tap it to toggle D-pad cursor mode.

Gamepad while visible: D-pad or left stick moves, A or R3 selects, L3 cycles, L2 holds Shift, R2 sends a literal Enter key event, X deletes, Y inserts a space, B hides, LB/L1 inserts Space, RB/R1 sends Backspace. Tap Start for Nav and return. Double-tap within 200 ms to hide or show the IME. Android must deliver the taps to the IME, which some apps prevent while hidden. The left stick defaults to combing on every open, with its first step at one-third travel. Tap Select to switch to normal repeating movement. Center the stick to rearm. Partial returns do not repeat steps. Reopening restores the highlighted key and latched or locked modifiers. Switching text fields or apps keeps the key and clears modifiers. Right stick previews, then repeats on hold or commits on quick release when Android forwards joystick events (Z/RZ). Controller motion delivery and shortcut handling vary by device and editor. IME Meta events are sent to the editor, not privileged system shortcuts.

## Checks

Run `nix-shell --run './tests/check.sh'` for strict native and Java compilation, sanitizer tests, model walks, dispatch and socket tests. The test server uses a private temporary runtime directory. For manual checks set `PADBOARD_HEADLESS=1` for every command, including `hide`. This mode prints selected values instead of typing and uses `padboard-test-stick.sock`. The native test writes `build/preview.png`. The Android build verifies APK signatures separately.

## Design and sources

The panel uses Project Minimalist Design Base16, 8px key radii, 4px gaps and a 16px shell. Desktop reads `$XDG_CONFIG_HOME/stylix/palette.json` (default `~/.config/stylix/palette.json`) at startup and follows symlink or file changes while open. Missing or partial updates keep the last valid palette. Android 12+ derives the OKLCH hue from Material You’s `system_accent1_200` on input start and configuration changes. It uses system typography and the dark PMD slots in [shared/palette.py](shared/palette.py). The fallback for missing or achromatic seeds and missing desktop config is PMD dark 20°.

Letter order follows [Unexpected Keyboard US QWERTY](https://github.com/Julow/Unexpected-Keyboard/blob/95a6f5992311f711eab29c989f4ee01ea7501ef5/srcs/layouts/latn_qwerty_us.xml#L40-L75), released under [CC0](https://github.com/Julow/Unexpected-Keyboard/blob/95a6f5992311f711eab29c989f4ee01ea7501ef5/srcs/layouts/LICENSE#L1-L16). The [upstream bottom row](https://github.com/Julow/Unexpected-Keyboard/blob/95a6f5992311f711eab29c989f4ee01ea7501ef5/res/xml/bottom_row.xml) is outside that license exception. Padboard implements its own controls, with Meta, Alt and movement corners enabled, navigation instead of Compose, and no clipboard, emoji or voice panels. No upstream app code or artwork is included. Vendored Wayland protocol definitions retain their copyright and license notices.
