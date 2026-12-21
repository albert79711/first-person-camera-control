# Development

Technical notes for building and maintaining **First Person Camera Control**.

## Requirements

- C++20 compiler.
- CMake 3.24 or newer.
- VISE public SDK headers (`vise.h`, `vise.hpp`).
- For in-game testing: VISE ABI 1.6 or newer on Windows x64 with the `hooks` capability and the
  overlay enabled.
- Game build 1.0.2.1 only.

The plugin source is in `src/`; shared pure C++20 helpers are in `include/first_person/`.
`docs/exploration.md` keeps the original game reverse-engineering notes.

## VISE integration

- **Entry points:** `vise_plugin_init` and `vise_plugin_shutdown`.
- **Image checks:** `host.target_image` supplies the game image base. The plugin verifies the
  PE size, COFF timestamp, the final-FOV getter bytes and the camera component's vtable slot.
- **Function hooks (`register_hook`, ABI 1.6):** two function-entry hooks with expected-byte
  checks:
  1. RVA `0x042240E0` — the camera component's per-frame update; captures the component pointer
     from the first argument (`rcx`).
  2. RVA `0x053AF8B0` — the camera frame copy routine; after the game copies the camera view,
     rewrites only the final rendered frame (position, look range, FOV).
  VISE owns trampoline creation, instruction relocation, thread-safe patching and removal. The
  plugin has no custom inline patcher or thread-suspension code. This uses the existing ABI 1.6
  API; no VISE core changes are needed.
- **Keyboard events:** `register_key` drives the toggle tap/hold and menu navigation.
- **HUD drawing:** `register_hud` draws the menu with `vise_draw_api_v1`; `draw_text_px` is used
  when present (ABI 1.8+), with a `draw_text` fallback.
- **Settings:** `plugins/first-person-camera-control/first-person-camera-control.ini`, created
  automatically. A legacy `first-person.ini` beside the `.asi` is copied into the new folder once.
- **Logging:** all lines go through the host log to `vise.log` with the
  `first-person-camera-control:` prefix.
- **Input guard:** the plugin chains the host executable's `user32!GetAsyncKeyState` and
  `user32!GetRawInputData` IAT entries so the game does not see the toggle key, or the menu keys
  while the menu is open. This is plugin-owned and separate from VISE.

The exported plugin has only `vise_plugin_init` and `vise_plugin_shutdown`, links the static MSVC
runtime on Windows, and imports only `KERNEL32.dll`.

## Building

The in-tree layout expects VISE at `../VISE`. Outside that layout pass the SDK include folder
explicitly:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DVISE_SDK_INCLUDE_DIR=/path/to/VISE/sdk/include
cmake --build build
ctest --test-dir build --output-on-failure
```

Windows x64 with Visual Studio:

```powershell
cmake -S . -B build -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The plugin output is `build/modules/first-person-camera-control.asi` on Windows or
`build/modules/first-person-camera-control.so` on Linux. A prebuilt
`first-person-camera-control.asi` is kept at the repository root.

Cross-compiling from Linux with `clang-cl` and an xwin sysroot also works; configure with
`-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` so the static CRT is used.

## Build/test script

`scripts/build.py` is a small cross-platform wrapper around CMake/CTest:

```bash
# Linux tests + build
python3 scripts/build.py --build-dir build

# Windows Visual Studio build + tests
python scripts/build.py --build-dir build --config Release

# With an explicit VISE SDK checkout
python3 scripts/build.py --vise-sdk ../VISE/sdk/include --build-dir build

# Configure only the plugin (skip unit tests)
python3 scripts/build.py --build-dir build --no-tests

# Clean build directory first
python3 scripts/build.py --build-dir build --clean

# Windows cross-compile from Linux with clang-cl
python3 scripts/build.py --build-dir build-win --config Release \
  --generator Ninja --toolchain /path/to/clang-xwin-toolchain.cmake \
  --cmake-arg CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded --no-tests
```

Useful options:

| Option | Meaning |
|---|---|
| `--build-dir PATH` | Build directory (default `build`). |
| `--config NAME` | Configuration (default `Release`). |
| `--vise-sdk PATH` | Path to `sdk/include` (default tries `../VISE/sdk/include`). |
| `--generator NAME` | CMake generator (default: Ninja when available with a compiler in PATH, otherwise Visual Studio on Windows / Unix Makefiles). |
| `--arch NAME` | Architecture for Visual Studio generators (default `x64`). |
| `--toolchain PATH` | `CMAKE_TOOLCHAIN_FILE`. |
| `--cmake-arg KEY=VALUE` | Extra CMake variable; may be repeated. |
| `--no-tests` | Build the plugin only. |
| `--clean` | Delete the build directory before configuring. |
| `--jobs N` | Parallel build jobs. |

The script exits non-zero on any configure/build/test failure and prints the artifact path.

## Release packaging

`scripts/package_release.py` verifies the built `.asi` and creates:

- `dist/first-person-camera-control.asi` — raw Windows plugin
- `dist/first-person-camera-control-<version>-windows-x64.zip` — plugin plus README, LICENSE,
  screenshot, docs and release notes
- `dist/SHA256SUMS.txt`

```bash
python3 scripts/package_release.py \
  --artifact build/modules/first-person-camera-control.asi \
  --tag 0.8.0 \
  --out-dir dist
```

The tag must match the version in `CMakeLists.txt` and `src/plugin.cpp`.

## GitHub Actions

`.github/workflows/ci.yml` runs the build and tests on `ubuntu-latest` and `windows-latest`.
It checks out `letilav0/VISE` into a sibling `VISE` directory and passes its
`sdk/include` path to `scripts/build.py`. On Windows it also verifies that the built `.asi`
exports `vise_plugin_init` and `vise_plugin_shutdown` and imports only `KERNEL32.dll`.

`.github/workflows/release.yml` runs on version tags (`0.8.0`, `0.9.0`, ...) or by manual
`workflow_dispatch` with an existing tag. It builds and tests on Windows, packages the release
assets, updates `RELEASE_NOTES.md` as the release body, and creates or updates the GitHub release.
To publish a release:

```bash
git tag -a 0.8.0 -m "First Person Camera Control 0.8.0"
git push origin 0.8.0
```

## Source layout

```text
CMakeLists.txt
include/first_person/
  math.hpp              geometry, tangent FOV widening, packed position, JOAAT
  settings_codec.hpp    INI parsing/editing, key-name parsing, template
src/
  plugin.cpp            VISE entry, hooks, keyboard/HUD callbacks, lifecycle
  camera.cpp/.hpp       camera component state machine and worker loop
  follow.cpp/.hpp       head-follow position correction
  frame.cpp/.hpp        final rendered frame post-processing
  fov.cpp/.hpp          FOV filter and recent-output guard
  head.cpp/.hpp         read-only player/ped/skeleton/camera probes
  look.cpp/.hpp         on-foot/vehicle context and look-limit scaling
  menu.cpp/.hpp         menu state, actions and VISE HUD drawing
  settings.cpp/.hpp     runtime settings, INI persistence, legacy migration
  vehicle.cpp/.hpp      ped vehicle-component seat read
  memory.cpp/.hpp       fault-safe process memory reads/writes
  input_guard.cpp/.hpp  host-exe IAT guard for the mod's keys
  logging.cpp/.hpp      VISE log wrapper with plugin prefix
  platform.cpp/.hpp     module path lookup
  game_offsets.hpp      build 1.0.2.1 RVAs, field offsets and expected bytes
tests/
  first_person_camera_control_tests.cpp   offline unit tests
scripts/
  build.py              cross-platform configure/build/test helper
  package_release.py    release asset verifier and packager
docs/
  exploration.md        original reverse-engineering notes
  development.md        this file
```

## Credits

Camera/FOV research is in [`docs/exploration.md`](exploration.md). The reference implementations
it draws on:

- [VISE](https://github.com/letilav0/VISE): plugin runtime, public SDK, function hooks,
  keyboard events, logging and HUD overlay.
- [protagonist-swap-mod](https://github.com/Sweet-Victory/protagonist-swap-mod): hook and UI
  patterns used as a reference.
- [VI-FirstPerson](https://github.com/erfet/VI-FirstPerson) (MIT): requested-mode switching,
  final-frame FOV hook and guard.
- the `first_person_native` plugin (MIT): the original camera-field offsets and RVAs.
- [Kerosene](https://github.com/ACDevkit/Kerosene) (MIT): another runtime's first-person module,
  used to cross-check the state machine.
- The vehicle-seat read follows larp's `vehicle` module (GPL-3.0-or-later).

The mod is GPL-3.0-or-later (see `LICENSE`).
