# Android IME

Purpose: Locate the keyboard service, state and rendering.

- Board.java: Resolve taps, flicks, gamepad gestures and held modifiers without Android dependencies.
- Key.java: Store geometry, center and alternate actions, labels and neighbors.
- Keyboard.java: Paint the touch keyboard and resolve swipes from the original key.
- Padboard.java: Route IME and gamepad input to the active Android editor.
- Palette.java: Derive a PMD hue from the Android Material You primary seed.
