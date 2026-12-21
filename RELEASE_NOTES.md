# First Person Camera Control 0.8.0

This is the first VISE-based release of the mod, renamed from the older standalone build to
**First Person Camera Control**.

## What's new

- Native VISE plugin: `first-person-camera-control.asi`.
- Uses VISE function hooks, keyboard events, logging and the HUD overlay instead of a separate
  GDI window or proxy DLL.
- Full camera menu: hold **F3** to open it, tap **F3** to toggle the view.
- Field of view multiplier, with separate on-foot and vehicle deltas.
- Look down/up limits for on-foot and vehicle views, with page-specific reset.
- Optional head follow with adjustable forward/up offsets and smoothing rate.
- Horizon leniency and shoulder swing controls.
- Per-view settings for FOV, head offsets, leniency and swing.
- Settings moved to:
  `plugins/first-person-camera-control/first-person-camera-control.ini`.
  An older `first-person.ini` beside the plugin is migrated automatically on first run.
- Clean, larger HUD menu text using VISE's `draw_text_px` when available.
- Cross-platform build/test helper (`scripts/build.py`) and GitHub Actions CI.

## Install

1. Download `first-person-camera-control-0.8.0-windows-x64.zip` and extract it, or download
   `first-person-camera-control.asi` directly.
2. Copy `first-person-camera-control.asi` into the runner's `plugins/` folder.
3. Start the game and load a save.
4. Tap **F3** to toggle first person. Hold **F3** for about half a second to open the camera menu.

## Requirements

- The title build **1.0.2.1** (PE timestamp `1794606036`).
- Windows x64.
- VISE with the in-game overlay enabled.

## Checksums

`SHA256SUMS.txt` is included with the release assets.

## License

GPL-3.0-or-later. See `LICENSE` in the package or repository.
