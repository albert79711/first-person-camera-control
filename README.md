# First Person Camera Control

A VISE-based mod for the title (PC build 1.0.2.1) that turns on the game's hidden first-person
view and gives you real control over the camera.

![First Person Camera Control menu](screenshot.png)

## What it does

- **First-person view** — tap **F3** to switch between first person and third person.
- **Camera menu** — hold **F3** for about half a second to open the live camera menu.
- **Field of view** — widen the first-person FOV from x1.00 to x2.00.
- **Look limits** — change how far you can look up and down, with separate settings on foot and in
  a vehicle.
- **Head follow** — keep the first-person camera at the character's head so idle animations and
  body movement do not pull the view away.
- **Head offsets** — adjust how far forward and how high the corrected camera sits.
- **Horizon leniency** — keep some of the game's own camera movement near the horizon.
- **Shoulder swing** — let the eye move sideways around the neck when you look over your shoulder.
- **Per-view settings** — on-foot and vehicle views each have their own FOV, head offset,
  leniency and swing adjustments.

The mod uses the game's own first-person view. It does not replace the camera with a separate
script camera.

## Requirements

- The title build **1.0.2.1** (PE timestamp `1794606036`).
- Windows x64.
- [VISE](https://github.com/letilav0/VISE) with the in-game overlay enabled. The menu and its
  keyboard controls are drawn and delivered through VISE.

No game files are included. You need your own copy of the game.

## Install

1. Download `first-person-camera-control-<version>-windows-x64.zip` from the releases page and
   extract it into the runner's root folder. The zip contains only
   `plugins/first-person-camera-control.asi`. If you built the plugin yourself, copy
   `first-person-camera-control.asi` into the runner's `plugins/` folder instead.
2. Start the game and load a save.
3. Tap **F3** to toggle first person. Hold **F3** for about half a second to open the camera menu.

On first start the mod creates:

```text
plugins/first-person-camera-control/first-person-camera-control.ini
```

If an older `first-person.ini` sits next to the `.asi`, it is copied into the new folder
automatically the first time the new config is created.

To remove the mod, delete `first-person-camera-control.asi`. You can also delete the
`first-person-camera-control/` settings folder.

## Using the menu

The menu does not pause the game; it sits over the running game as a VISE HUD overlay.

| Key | Action |
|---|---|
| **Tap F3** | Turn first person on or off. If the menu is open, close it. |
| **Hold F3** | Open the camera menu. |
| **Esc** | Close the menu. |
| **Up / Down** | Move between rows. |
| **Left / Right** | Change the selected value or toggle. |
| **Enter** | Run the selected row's action, or reset the selected value. |
| **Backspace** | In **Camera modes**, go back to the main menu. |
| **Page Up / Page Down** | In **Camera modes**, switch between the on-foot and vehicle pages. |

The main menu has these rows:

- **First person** — shows whether the view is ON or OFF.
- **Field of view** — the base first-person FOV multiplier, x1.00 to x2.00.
- **Head follow** — ON/OFF switch for anchoring the camera to the head.
- **Head forward** — how far in front of the head the corrected camera sits.
- **Head up** — how high above the head the corrected camera sits.
- **Camera modes** — opens the separate on-foot and vehicle camera pages.
- **Head probe** — writes a diagnostic head/camera line to `vise.log` every few seconds. Off by
  default.
- **Camera dump** — writes the current camera component fields to `vise.log`.

**Camera modes** has an **On foot** page and a **Vehicle** page. Each page has:

- **Mode** — switch between On foot and Vehicle.
- **Look down / Look up** — the wanted look limits in degrees.
- **FOV fallback** — vehicle page only; used only if the game's vehicle seat cannot be read.
- **FOV delta** — added to the base FOV for that page.
- **Forward delta / Up delta** — added to the base head offsets for that page.
- **Horizon leniency** — how much of the game's own camera position to keep near the horizon.
- **Shoulder swing** — how far the eye swings around the neck when looking away from the body.
- **Reset this mode** — resets the page's values and deltas.

## Settings file

The mod writes `plugins/first-person-camera-control/first-person-camera-control.ini` on first
run, with comments and every option. Missing options are added to older files without touching
the lines you already changed.

```ini
key=F3
fov=1.00
probe=off
head_follow=off
head_forward=0.18
head_up=0.09
head_rate=8.0
look_foot_down=80.0
look_foot_up=85.0
look_vehicle_down=28.6
look_vehicle_up=45.8
look_vehicle_fov=50.0
fov_foot_delta=0.00
fov_vehicle_delta=0.00
head_forward_foot_delta=0.00
head_forward_vehicle_delta=0.00
head_up_foot_delta=0.00
head_up_vehicle_delta=0.00
head_leniency_foot=0.0
head_leniency_vehicle=0.0
head_swing_foot=0.0
head_swing_vehicle=0.0
```

| Option | What it does |
|---|---|
| `key` | The toggle/menu key. Default `F3`. Accepts names like `F8`, `Insert`, `Space`, or virtual-key codes like `0x78`. Up, Down, Left, Right, Enter and Esc are reserved for the menu. |
| `fov` | Base first-person FOV multiplier, `1.00` to `2.00`. The menu writes this line. |
| `probe` | `on` / `off`. Enables the optional head/camera diagnostic line in `vise.log`. |
| `head_follow` | `on` / `off`. Turns the head-anchored camera position on or off. Off by default. |
| `head_forward` | Metres in front of the head when looking down, `0.00` to `0.50`. Default `0.18`. |
| `head_up` | Metres above the head when looking level, `-0.20` to `0.50`. Default `0.09`. |
| `head_rate` | How fast the correction reaches its target, `0.5` to `40.0` per second. Default `8.0`. |
| `look_foot_down` | On-foot look-down limit in degrees, `5.0` to `89.0`. Default `80.0`. |
| `look_foot_up` | On-foot look-up limit in degrees, `5.0` to `89.0`. Default `85.0`. |
| `look_vehicle_down` | Vehicle look-down limit in degrees, `5.0` to `89.0`. Default `28.6`. |
| `look_vehicle_up` | Vehicle look-up limit in degrees, `5.0` to `89.0`. Default `45.8`. |
| `look_vehicle_fov` | Raw-FOV fallback split between on-foot and vehicle views, `30.0` to `52.0`. Default `50.0`. |
| `fov_foot_delta`, `fov_vehicle_delta` | Added to `fov` on that page, `-0.50` to `0.50`. |
| `head_forward_foot_delta`, `head_forward_vehicle_delta` | Added to `head_forward` on that page, `-0.50` to `0.50` m. |
| `head_up_foot_delta`, `head_up_vehicle_delta` | Added to `head_up` on that page, `-0.50` to `0.50` m. |
| `head_leniency_foot`, `head_leniency_vehicle` | How much of the game's own camera position to keep near the horizon, `0.0` to `1.0`. |
| `head_swing_foot`, `head_swing_vehicle` | Eye swing radius around the neck, `0.0` to `0.5` m. |

The key is read when the game starts, so restart after changing it. The mod hides the toggle key
from the game, and hides the menu keys while the menu is open.

## Good to know

- **This uses the game's hidden first-person view.** On foot and in vehicles it has the game's
  own camera behavior and FOV. The extra controls change the final rendered frame.
- **The vehicle view normally stops looking down early.** The Camera modes pages can stretch the
  visible look range so you can look lower, but the game's gameplay aim direction may still stop
  at its original limit.
- **Head follow is optional.** With it off, the game's own first-person camera position is used.
  Turn it on if idle animations or body movement pull the view away from the head.
- **FOV changes apply in first person only.** Third person keeps the game's normal angle.
- **The menu needs the VISE overlay.** If the overlay is disabled, the mod cannot draw the menu
  or receive its keyboard controls.
- **One switch at a time.** VISE Menu has its own first-person toggle. Do not use both switches
  together; turning this mod off asks the game for third person, which also ends VISE Menu's
  first-person view.
- **The mod only supports build 1.0.2.1.** On another build it logs the mismatch to `vise.log`
  and stays off.
- **Diagnostics are in `vise.log`.** Turn on **Head probe** in the menu if you need to report a
  camera problem.

## Building from source

See [`docs/development.md`](docs/development.md) for build instructions, the test/build script,
the GitHub Actions workflow and the technical design.

## Credits

- [VISE](https://github.com/letilav0/VISE) — plugin runtime, public SDK, function hooks,
  keyboard events, logging and HUD overlay.
- [protagonist-swap-mod](https://github.com/Sweet-Victory/protagonist-swap-mod) — hook and
  UI patterns used as a reference while building this mod.
- [VI-FirstPerson](https://github.com/erfet/VI-FirstPerson) (MIT) — requested-mode switching,
  final-frame FOV hook and guard.
- the `first_person_native` plugin (MIT) — original camera-field offsets and RVAs.
- [Kerosene](https://github.com/ACDevkit/Kerosene) (MIT) — cross-check for the first-person
  camera state machine.
- larp's `vehicle` module (GPL-3.0-or-later) — vehicle-seat component read.

See [`docs/development.md`](docs/development.md#credits) and
[`docs/exploration.md`](docs/exploration.md) for more detail.

This mod is licensed under **GPL-3.0-or-later** (see `LICENSE`).
