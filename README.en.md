# Bochoy Grinder — MD50ET Local Controller

**Language / 语言：[简体中文](README.md)**

A local grinder controller for the VIEWE UEDX46460015-MD50ET knob display. This repository contains flashable ESP-IDF demonstration firmware, portable C behavior and protocol modules, and macOS host tests.

> **Current boundary:** the firmware uses the `demo_device` simulated grinder and **cannot control a real grinder**. It has no NimBLE Central, real BLE scan/connection/GATT writes, HTTP server, or OTA. Connection and grinding states shown on the display are demonstration data.

## Current features

- 20 persistent recipes plus one Free Grind recipe, with 1–5 steps per recipe.
- A local short press is required before every subsequent step of a multi-step run.
- The latest simulated snapshot is compared before the first and every later step. A mismatch is synchronized first and never starts automatically.
- Unknown, disconnected, and busy states cannot start a run. A failed start returns to comparison rather than retrying directly.
- Each demonstration step automatically returns from Active to Idle after five seconds.
- Rotary input, short press, two-second long press, and touch gestures. The bottom action is equivalent to a short press; touching the running page does not stop it.
- Runtime Simplified Chinese and English packs, defaulting to Chinese, with the selection stored in NVS.
- Fixed-size arrays and whole-group NVS persistence rather than runtime recipe linked lists.

## Hardware requirements and adaptation

The only reference hardware is the **VIEWESMART UEDX46460015-MD50ET**. Unverified generic ESP32-S3 boards are not supported.

For exact parts, pins, display constraints, partitions, and a hardware-change-to-source-module matrix, see:

- [Hardware requirements and adaptation guide](docs/hardware.md)

## Software structure

| Module | Responsibility |
|---|---|
| `components/ui_view/` | LVGL view binding, layout, fonts, and icons; no business-state decisions |
| `components/ui_controller/` | Screens, interaction, ViewData, and editing models in testable C |
| `components/actions/` | Synchronization, playback, start/stop, and Gateway Busy behavior |
| `components/grinder_device/` | Device capabilities and snapshots without a specific BLE transport |
| `components/demo_device/` | Current demonstration backend and simulated timing |
| `components/crystal_proto/` | Portable C CRYSTAL protocol codec |
| `components/recipe_store/`, `components/settings_store/` | Versioned recipe and settings storage logic |
| `components/i18n/` | Runtime language-pack parsing and lookup |
| `main/main.c` | Target composition for NVS, BSP, input queue, PSRAM, and the main loop |

The network must never control the grinder. Synchronization is an unconditional whole-group replacement and is rejected while a Recipe Run is active. See `docs/adr/`, `docs/api.md`, and `CONTEXT.md`.

## Build and test

ESP-IDF **5.5 or a later compatible version** is required. The locked and actually built version is **5.5.4**, targeting `esp32s3`. Dependency versions are fixed by `dependencies.lock`.

```sh
# Portable C host tests plus documentation, font, icon, partition, and UI contracts
tests/host/run_tests.sh

# Enter your own ESP-IDF environment first
. "$HOME/esp/esp-idf/export.sh"

# Only needed initially or when changing targets
idf.py set-target esp32s3
idf.py build
```

`managed_components/`, `sdkconfig`, and build directories are generated and excluded from version control. Do not edit code under `managed_components/`; change the BSP through `main/idf_component.yml` and project-owned adaptation code.

Python Pillow is needed only when regenerating fonts. Font sources, copyright notices, and SIL OFL 1.1 licenses are in `tools/font_generator/assets/`; generated LVGL fonts are in `components/ui_view/fonts/`.

## Back up before flashing

Create a complete 16 MB flash backup for every device before flashing. Replace the example macOS port with the actual enumerated port:

```sh
PORT=/dev/cu.usbmodemXXXX
BACKUP="backups/flash-16mb-$(date +%Y%m%d-%H%M%S).bin"
mkdir -p backups

python -m esptool --chip esp32s3 --port "$PORT" \
  read_flash 0 0x1000000 "$BACKUP"

# macOS: require exactly 16,777,216 bytes and retain the SHA-256
stat -f "%z bytes" "$BACKUP"
shasum -a 256 "$BACKUP"
```

**Do not flash if backup reading or validation fails.** Backups and NVS dumps may contain device state, are excluded by `.gitignore`, and must not be published.

After validating the backup:

```sh
idf.py -p "$PORT" flash
```

This writes the bootloader, application, and partition table and **does not intentionally erase NVS**. Do not run `erase-flash` by default. Restore a whole-flash image only when an explicit rollback is requested.

## Verification boundary

Passing host tests is not real-grinder verification. Protocol, Actions, storage, and UI logic are covered by host tests; display and fonts have been iterated through on-device review. Real BLE, multi-central occupation, mechanical start/stop, and HTTP integration are not implemented and must not be described as accepted.
