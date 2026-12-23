# Padboard

Purpose: Locate the keyboard model and its platform adapters.

## Vocabulary

- Domain: controller and touch text entry.
- Shared kernel: `shared/layout.json` specifies key positions, compass actions and PMD colors. `shared/generate.py` emits the C and Java tables using `shared/palette.py` for PMD colors.
- Desktop bounded context: `desktop/` owns the Wayland overlay, CLI and stick datagrams.
- Android bounded context: `android/` owns the IME, gesture view and editor dispatch.
- Context boundary: both adapters interpret the same named actions and generated neighbor graph.
- Infrastructure: `shell.nix` supplies build dependencies. `tests/check.sh` exercises both models and desktop IPC.
