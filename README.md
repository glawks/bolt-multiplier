# Bolt Multiplier

A native [OpenRAC](https://github.com/OpenRAC/OpenRAC) mod that brings a **Ratchet & Clank 2-style bolt multiplier** to the original **Ratchet & Clank**.

Build a streak by defeating enemies, earn more bolts, and try to reach **x20** without taking damage. Play with the multiplier from the start, or keep it exclusive to Challenge Mode.

## Features

- **x1–x20 multiplier:** Defeat enemies without taking damage to increase your multiplier. Reaching x20 requires a streak of 100 kills.
- **More bolts:** Collected bolts are multiplied, including bolts dropped by crates. Breaking crates does **not** increase your kill streak.
- **Streaks survive planet travel:** Keep your current kill streak when flying to another planet or revisiting one. Taking damage, dying, loading a save, starting a new game or starting another Challenge Mode cycle still resets it. The streak is held in memory, not written into the save file.
- **In-game HUD:** Calibrated widescreen Edge and Centre overlay presets, or the original RAC1 font. Both fade alongside the normal bolt counter.
- **Two activation modes:** Challenge Mode only (default), or From the start.

- **Death detection:** Resets the streak on same-level checkpoint respawns (including falling into the void or drowning), even if the zero-health frame is missed. Other same-level reloads may also reset the streak. Ordinary planet travel and pausing preserve it.

## Installation

1. Download `bolt-multiplier-<version>.zip` from the [GitHub Releases page](https://github.com/glawks/bolt-multiplier/releases).
2. Install the ZIP using the **Mods** tab in the OpenRAC Launcher.
3. Enable **Bolt Multiplier**, configure its settings, and launch Ratchet & Clank.

For unreleased development builds, the latest successful [GitHub Actions run](https://github.com/glawks/bolt-multiplier/actions) provides a **mod-release** artifact containing the mod ZIP.

## Settings

Find these in **OpenRAC Launcher → Mods → Bolt Multiplier**. Settings changes are applied on the next live settings notification (normally about once a second when gameplay ticks resume). Changing activation mode resets the streak.

| Setting | Default | Options |
| --- | --- | --- |
| Activation mode | **Challenge Mode only** | Challenge Mode only / From the start |
| Show multiplier HUD | **On** | On / Off |
| HUD renderer | **Overlay** | Overlay / Original native HUD |
| Overlay HUD layout | **HUD Edges** | HUD Edges / HUD Centre / 4:3 |
| Native HUD placement | **Near bolt** | Near bolt / On bolt icon (native only) |
| Detailed multiplier log | **Off** | On / Off |

### HUD placement

Choose the overlay preset matching the game's HUD layout: **HUD Edges** or **HUD Centre / 4:3**. The calibrated offsets are fixed (+2/+10 for Edges, -50/+8 for Centre), with gold text, shadow, and native bolt-counter fade. Layout selection is manual; automatic detection is not included.

The original native renderer is selectable and is the fallback if overlay registration fails. Its Near bolt placement stays inside the original 4:3 text canvas, while On bolt icon is intended for Centre / 4:3.

Before release, test both layouts, x1 and x20 alignment, fading, live renderer and visibility changes, save/load, damage and planet travel. Edge and Centre positions were calibrated on NTSC widescreen; PAL and other aspect ratios still need verification.

## Death detection verification

The local 0.3.7 build was tested on Windows NTSC-U: void death, drowning, damage death, planet travel, pause/unpause and streak rebuilding after respawn all passed. The detailed log confirmed same-level resets and travel preservation. The integrated branch retains the existing gameplay event handler and still requires its own CI verification.

## Compatibility

- **Game:** Ratchet & Clank 1 (PAL and NTSC-U)
- **Platform builds:** Windows x64, Linux x64/arm64, macOS Intel/Apple Silicon, Android arm64
- **OpenRAC mod API:** 1.15 or newer

The prior 0.3.1 gameplay and native HUD were tested in-game on Windows NTSC-U and Android arm64. The new overlay integration requires in-game regression testing before release; PAL remains unverified.

The mod is currently marked **single-player only**; its bolt economy has not been verified in multiplayer. Mods that change the same game functions may interact depending on load order.
On Android, install the mod through OpenRAC's Mods interface. The combined release ZIP contains the Android arm64 library alongside the desktop platform libraries.


## Building from source

Requires Python 3, CMake 3.20+, Ninja, and a C++17 compiler. The SDK download is pinned in `sdk.lock`.

```bash
python tools/fetch_sdk.py
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

On Windows, use an x64 compiler environment (such as the **x64 Native Tools Command Prompt for Visual Studio**).

The compiled mod is staged under `build/package/bolt_multiplier/`. To package it:

```bash
python .sdk/openrac-mod-sdk-1.20.0/tools/package_mod.py build/package/bolt_multiplier -o dist
```

GitHub Actions builds all supported platforms on both `main` and `dev`. Builds on `dev` provide downloadable Actions artifacts **without publishing a GitHub Release**. The `main` branch is for public releases: after a successful build it publishes the version from `openrac-mod.json` as a normal release, if that version is new. Existing release files are never overwritten by subsequent commits.

For new work, use the [`dev` branch](https://github.com/glawks/bolt-multiplier/tree/dev), test changes there, and merge them into `main` when ready to publish. **Increase the version in `openrac-mod.json` and `CMakeLists.txt` before the next public release.**

## Licence

Licensed under **GPL-3.0-or-later**. Copyright © 2026 glawks.

Enemy-class classification is adapted from the [OpenRAC Difficulty mod](https://github.com/OpenRAC/openrac-mods/tree/master/difficulty-mod). No original game assets are included.
