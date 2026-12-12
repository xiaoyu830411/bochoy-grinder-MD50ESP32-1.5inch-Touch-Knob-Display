# Bochoy Grinder — MD50ET Local Controller

**Language / 语言：[简体中文](README.md)**

A local grinder controller for the VIEWE UEDX46460015-MD50ET knob display. This repository contains flashable ESP-IDF firmware, a real NimBLE BLE backend by default, an optional demonstration backend, portable C behavior and protocol modules, and macOS host tests.

> **Current boundary:** normal firmware uses a real NimBLE Central and implements scanning, manual pairing, state subscription/reads, local parameter synchronization, smart start, and stop. M2 joint simulator acceptance passed on 2026-12-08; real-grinder control has **not been verified on a real grinder**. Wi-Fi provisioning, HTTP, mDNS, and BLE discovery advertising are implemented. One on-device provisioning transaction and read-only LAN HTTP/mDNS checks completed on 2026-12-09. The current source includes the startup-order fix and opt-in periodic-heap diagnostics, still at version 0.9; the corresponding diagnostic firmware passed a 200-second BLE run, two local parameter synchronizations, Android advertising checks, and a 30-minute joint run on 2026-12-12. Actual recipe push, whole-group replacement, and 400/413/503 paths have been verified with the original recipe data restored; other provisioning exceptional-path acceptance remains incomplete, and OTA is not implemented. See the [acceptance record](docs/acceptance-2026-12-12.md) (Chinese). `demo_device` is used only with an explicit `CONFIG_APP_USE_DEMO_DEVICE=y`.

## Current features

- 20 persistent recipes plus one Free Grind recipe, with 1–5 steps per recipe.
- A local short press is required before every subsequent step of a multi-step run.
- First boot requires the user to select and pair one grinder manually. Only one pairing is stored; a previously paired grinder may reconnect automatically.
- The latest device snapshot is compared before the first and every later step. A mismatch is synchronized first and never starts automatically.
- Parameters are written serially as `TF_ANGLE → BOOT_SIGN=5 → MT_RPM → XD_RPM`, then read back for verification. Start writes only `BOOT_SIGN=3`; stop writes only `BOOT_SIGN=4`.
- Unknown, disconnected, and busy states cannot start a run. A failed start returns to comparison rather than retrying directly.
- Only the demonstration backend automatically returns each step from Active to Idle after five seconds.
- Rotary input, short press, two-second long press, and touch gestures. The bottom action is equivalent to a short press; touching the running page does not stop it.
- Runtime Simplified Chinese and English packs, defaulting to Chinese, with the selection stored in NVS.
- Fixed-size arrays and whole-group NVS persistence rather than runtime recipe linked lists.
- Locally initiated WPA2 SoftAP provisioning with a per-session random eight-digit password shown only on the local display; captive portal and 2.4 GHz network selection are included.
- LAN HTTP provides only whole-group recipe synchronization and read-only status; mDNS uses `bochoy-gw.local:8080`.
- Non-connectable `BOCHOY-GW-XXXX` BLE advertising carries optional IP/port Service Data and exposes no gateway GATT control.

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
| `components/grinder_session/` | Pairing, connection initialization, reconnection, and serial control state machine in testable C |
| `components/crystal_device/` | Adapts the real session to the protocol-neutral device interface |
| `components/nimble_transport/` | NimBLE Central scanning, GATT, event queue, restricted control writes, and non-connectable discovery advertising |
| `components/wifi_manager/`, `components/esp_wifi_gateway/` | Credential transaction, SoftAP/STA state, and ESP-IDF Wi-Fi adaptation |
| `components/http_controller/`, `components/esp_http_gateway/` | Read-only/recipe-sync API, provisioning JSON, network-selection page, and HTTP server lifecycle |
| `components/captive_dns/` | Bounded DNS replies and cooperative service lifecycle during provisioning |
| `components/gateway_discovery/`, `components/esp_mdns_gateway/` | 29-byte discovery payload encoding and the `bochoy-gw.local` service |
| `components/demo_device/` | Backend and simulated timing for the explicit demonstration configuration |
| `components/crystal_proto/` | Portable C CRYSTAL protocol codec |
| `components/recipe_store/`, `components/settings_store/` | Versioned recipe and settings storage logic |
| `components/i18n/` | Runtime language-pack parsing and lookup |
| `main/main.c` | Target composition for NVS, BSP, input queue, PSRAM, and the main loop |

The network must never control the grinder. Synchronization is an unconditional whole-group replacement and is rejected while a Recipe Run is active. See `docs/adr/`, `docs/api.md`, and `CONTEXT.md`.

## AI-assisted development

When using another AI coding tool, provide the following prompt together with the specific task. It is an entry point, not a replacement for the repository's authoritative documents:

```text
You are assisting development of the Bochoy Grinder MD50ET local controller. Before changing anything, read CLAUDE.md, CONTEXT.md, docs/adr/, docs/hardware.md, docs/PLAN.md, and the relevant modules and tests. Follow the project rules, not just this prompt.

1. Follow strict TDD red-green cycles. Write a failing assertion test first, run it, and observe the assertion failure. A compilation failure is not red. Add only the minimal implementation that passes, then refactor. Never add implementation before its test; verify one behavior at a time.
2. Keep behavior, device capabilities, and the CRYSTAL protocol separate. Protocol codecs, state machines, and UI models must remain ESP-IDF-independent C with macOS host tests. LVGL views only bind ViewData.
3. The network must never start, stop, or write grinder parameters. Start writes only BOOT_SIGN=3 and stop writes only BOOT_SIGN=4; never call this an emergency stop. Unknown SYS_STATE values must not be treated as idle. Synchronization is an unconditional whole-group replacement and returns 503 during a Recipe Run.
4. Normal firmware uses real BLE by default. `demo_device` may only be enabled through an explicit `CONFIG_APP_USE_DEMO_DEVICE=y`; never describe simulated snapshots as real BLE. M2 simulator acceptance passed, but real-grinder control remains unverified. M3 has completed one on-device provisioning transaction, read-only HTTP/mDNS checks, and four accepted Wi-Fi layout fixes. Startup-fix diagnostic firmware additionally passed a 200-second BLE run, two local parameter synchronizations, Android advertising checks, a 30-minute joint run, and read-only HTTP latency measurements. Actual recipe push, whole-group replacement, restoration of the original data, and 400/413/503 paths have passed acceptance; other provisioning exceptional paths and remaining visual acceptance are still incomplete. When another central occupies the grinder, ask for disconnection rather than forcing a connection. A successful GATT write does not prove mechanical completion.
5. Every visible UI string uses an i18n key, and Chinese and English key sets must match. Preserve user recipe names unchanged. Regenerate and validate fonts after adding text.
6. Do not introduce undiscussed third-party dependencies. Do not commit or push on your own. Do not erase NVS, flash firmware, restore a whole flash image, or operate an existing emulator process without explicit authorization for that exact operation.
7. Before editing, identify the affected modules, tests, and acceptance steps. Report the commands actually run and their real output. Never mark an unexecuted test or on-device check as passed. Ask first when requirements or safety boundaries are unclear.
```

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

The default is `CONFIG_APP_USE_DEMO_DEVICE=n`, selecting real BLE. Enable that option through `menuconfig` only for an explicitly requested demonstration build; never substitute simulated snapshots for a real connection in normal firmware.

`managed_components/`, `sdkconfig`, and build directories are generated and excluded from version control. Do not edit code under `managed_components/`; change the BSP through `main/idf_component.yml` and project-owned adaptation code.

Python Pillow is needed only when regenerating fonts. Font sources, copyright notices, and SIL OFL 1.1 licenses are in `tools/font_generator/assets/`; generated LVGL fonts are in `components/ui_view/fonts/`.

## Provisioning and recipe push

Start provisioning locally in Settings and join the SoftAP using the name and per-session random eight-digit password shown on the display. A phone may open the setup page automatically; otherwise, manually open `http://192.168.8.1`. The page scans once on open and offers a rescan action. It merges duplicate SSIDs using the strongest 2.4 GHz signal, still accepts hidden network names manually, marks enterprise/WEP networks unsupported, and permits an empty password for open networks.

The SoftAP remains available after submission and after a wrong password or failed connection so the user can retry. New credentials are saved only after the candidate obtains an IP address; failures preserve the previous credentials. Success, cancellation, or ten minutes of inactivity closes SoftAP, DHCP, DNS, and the provisioning HTTP service; the normal LAN API is available only afterward. Reprovisioning while connected requires local confirmation.

Use the whole-group format from `docs/api.md` in `recipes.json`, for example:

```json
{"recipes":[{"name":"Example","steps":[{"grindSetting":420,"motorValue":260,"feedValue":8}]}]}
```

Run the standard-library reference tool on a trusted LAN:

```sh
python3 tools/push_recipes.py --host bochoy-gw.local recipes.json
# Or specify the current IP
python3 tools/push_recipes.py --host 192.168.1.50 recipes.json
```

The tool validates the status endpoint identity before replacing the persistent group. HTTP errors produce a nonzero exit without automatic retries, and the tool never scans BLE. The network interface cannot start, stop, or write parameters to the grinder.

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

Passing host tests and firmware builds is not on-device or real-grinder verification. M2 simulator acceptance passed on 2026-12-08 for pairing, two parameter synchronizations, a continuous 200-second run, and automatic reconnection after deliberate disconnection; those results do not cover the newer network functions.

One on-device provisioning transaction completed on 2026-12-09: logs confirm SoftAP startup, a phone receiving a DHCP address, credentials being saved after the STA obtained an IP, SoftAP shutdown, and LAN HTTP/mDNS startup. Read-only status requests through both the LAN address and `bochoy-gw.local:8080` returned HTTP 200. The 100 read-only status requests at that time all succeeded, with p95 = 288.258 ms and a maximum of 1224.789 ms. On 2026-12-09, the user accepted four Wi-Fi layout fixes on device: centered connected/waiting status, enlarged and centered reprovisioning confirmation, revised hotspot typography, and removal of the initial-guide last-line clipping.

On 2026-12-12, **v0.9 plus periodic-heap diagnostics and a startup-order fix that were uncommitted at acceptance time** passed further checks. An isolated A1B2 target retained the same connection and all five subscriptions for 200 seconds; two local synchronizations used the required write order and read back correctly after Idle without automatically starting. Android measurements confirmed the advertising name, type, UUID, and payload. A subsequent 30-minute Wi-Fi STA + BLE + advertising run used the existing E57C target. All 360 periodic read-only requests succeeded, with p95 = 435.061 ms and maximum 1743.369 ms; all 100 sequential requests succeeded, with p95 = 308.631 ms and maximum 523.984 ms. All 60 heap samples were complete, baseline and final median changes were 0%, and there were no DMA allocation failures, `ESP_ERR_NO_MEM`, crashes, or watchdog signatures. Deliberate reconnection was not repeated in this round; the 2026-12-08 single-instance result remains the applicable acceptance. With separate user authorization, an actual 20-recipe push then replaced the whole group; readback confirmed removal of every old ID and no change to the Free Recipe. The original 20 recipes were restored afterward, the restored file had the same SHA-256 as the original backup, and the grinder snapshot did not change. Malformed JSON and out-of-range values returned 400 `validation`, 21 recipes returned 400 `too_many`, and a 70,027-byte body returned 413 `too_large`. While “三明治” awaited step 2/3 confirmation, a push returned 503 `gateway_busy`. Every rejected request left the persistent group and Free Recipe unchanged, and the locally terminated Recipe Run returned to `busy=false`. See the [full acceptance record](docs/acceptance-2026-12-12.md) (Chinese) for evidence and scope.

**The current source contains these fixes and remains at version 0.9; the original local v0.9 build does not. The remaining on-device network acceptance has not run** for the pending items: web scanning/selection interaction, captive auto-popup behavior, failed-connection retries, cancellation/timeout, and STA reconnection. M3-E is complete, but this does not accept the entire M3 network scope. Multi-central occupation and mechanical start/stop have **not been verified on a real grinder** and must not be described as accepted.

## License

The project's original code and documentation are licensed under the [MIT License](LICENSE).

The following third-party content remains under its respective license; the root MIT license does not change those terms:

- Font sources and generated fonts under `components/ui_view/fonts/`: SIL OFL 1.1; copyright and license notices are in `tools/font_generator/assets/`.
- Lucide icons in `components/ui_view/icons/`: ISC, with notices retained in each SVG file.
- ESP-IDF-derived code in `components/captive_dns/`: the Unlicense OR CC0-1.0 and Espressif copyright notices remain in the source files.
- ESP-IDF, the BSP, and other dependencies: their respective licenses.
