# eaf_firmware Development Rules

Keep this file in a simple format so it can be read and edited quickly.

## Reference projects

- **`~/Dev/bft_firmware`** — ESP32-S3 fork equatorial mount firmware (the mount
  this focuser pairs with). Reference for the motor logic and the USB CDC-ACM serial
  protocol.
- **`~/Dev/mount_panel`** — Go gateway (Alpaca/UI). Exposes the Alpaca Focuser for
  this project.

## Project definition

- Electronic focuser (EAF) for a Newtonian telescope, on ESP32-S3.
- Functions: EAF (NEMA 11 motor + TMC2209 driver) and an onboard RGB status LED.
- 12 V supply (TMC2209 and ESP); the ESP is also powered over USB.
- USB CDC-ACM communication with JSON messages.
- Hardware detail in `README.md`.

## Architecture

Layers, outside-in:

```
Desktop app (Go) (Alpaca/UI) → USB CDC-ACM → Proto → Focuser → TMC2209/GPIO (hardware)
```

- **config** (`main/config/`) — single source of truth for pins and build constants.
- **led** (`main/led/`) — the onboard RGB status LED.
- **tmc** (`main/tmc/`) — TMC2209 (single-wire UART + EN).
- **motors** (`main/motors/`) — focuser motion (STEP/DIR, RMT, ramp).
- **usb_cdc** (`main/usb_cdc/`) — USB CDC-ACM transport.
- **proto** (`main/proto/`) — CSV (PROTO01 v3) protocol (framing, dispatch, handlers).
- **buttons** (`main/buttons/`) — local button (focuser enable/disable).
- **ds18b20** (`main/ds18b20/`) — 1-wire temperature sensor (state machine + recovery).
- **runtime** (`main/runtime/`) — init and the two periodic tasks (control + peripheral).

## Current state

Implemented: `led` (onboard RGB status LED), `tmc` (TMC2209; a periodic UART probe
doubles as the 12 V sense), `motors` (motion + power gating), `usb_cdc` (transport),
`proto` (CSV PROTO01 v3 protocol, `device_id="eaf"`, with
handshake/capabilities/state/stop/move/reset/enable/bootloader handlers),
`buttons` (local focuser enable/disable toggle) and `ds18b20` (optional 1-wire
temperature sensor — read every 60 s, flagged faulty after three consecutive
failed reads; its absence never blocks focuser motion).

LED behaviour: the onboard RGB LED is green when healthy, blue when the focuser
is disabled for manual focus, green-beacons on a missing 12 V rail or a TMC
driver fault, and blue-beacons on a temperature-sensor fault.

One physical button is wired (push-to-GND on `BUTTON_FOCUSER_ENABLE_GPIO`, GPIO 8):
focuser enable/disable toggle.

Pending: events/extended session, `config/set` with persistence, and the Go
gateway (the `mount_panel` EAF consumer still speaks the legacy JSON protocol and
must be migrated to CSV — see `docs/PROTO01_SPECIFICATION.md`; the firmware now
speaks only CSV).

Contracts are documented in `main/proto/README.md` (implemented CSV (PROTO01)
wire protocol) and `main/motors/README.md` (motor subsystem — state machine,
synchronization, reservation and fault handling).

## Flashing policy

The operator is responsible for connecting the intended ESP32 and selecting the
firmware to flash; only one ESP32 is connected during flashing.

Flashing tools must flash the selected firmware directly onto the connected
ESP32. They must never validate `device_id`, `device_type`, board identity,
installed firmware identity or firmware version, never require the installed
application protocol to match the firmware being flashed, never implement
firmware-to-device compatibility checks, and never request identity
confirmations. Keep the scripts simple and independent of application-level
device identity, retaining only the operational checks for bootloader entry,
communication, flash writing and error reporting.

Applies to MOUNT, EAF, FAN and AMB. Here it only affects `scripts/flash.py`.

## README policy

The root `README.md` is concise and operational, with this order of sections:

- Overview
- Features
- Requirements
- Build
- Flash
- Tests
- Documentation

Describe the project and its capabilities at a high level. Provide complete,
accurate and reproducible build, flashing and test commands from the actual
implementation. Respect the flashing policy (one connected ESP32, no device or
firmware identity validation). Keep architecture, hardware details, protocol
specifications, state machines, synchronization mechanisms and detailed test
coverage in their own documentation files and link to them instead of
duplicating their contents. This file remains the authoritative source of
project rules and development guidelines.

## General rules

- Never commit or push to GitHub without explicit authorization.
- Commit only when the whole feature is verified and compiling.
- Always base on code on disk as the single source of truth. Source code is the
  only valid reference for implementation details.
- Before any change, read the current state of the file to modify.
- Project written in C, following a functional style when possible.
- Modules separated by domain, each domain in a folder under `main/`.
- Each domain exposes:
    - `domain.h` — public API (functions other modules may call)
    - `domain_internal.h` — internal API (functions shared only among the module's files)
- One `.c` file per use case within each module.
- Public functions start with the module name followed by `_`.
- A module's state variables are never accessed directly from outside, only
  through the module's public functions.
- Respect: DRY - YAGNI - KISS.
- Header documentation describes the business problem or use case the function
  solves, not implementation details.
- Only comment code when it is hard for a human to understand.
- When documenting a parameter that has a named constant, reference the
  constant's name (e.g. `BUTTON_FOCUSER_ENABLE_GPIO`), never its literal value.
- Code, comments and documentation (`.c`, `.h` and `.md`) are written in English.

## Code conventions

- **Language**: C (not C++)
- **snake_case** for functions and variables
- **UPPER_CASE** for macros and defines
- **Headers**: `#pragma once`, includes organized: the module's own first, then framework libraries
- **Logging**: `ESP_LOGI()`, `ESP_LOGW()`, `ESP_LOGE()` with a static tag per file
- **Results between layers**: use per-module `Result` types with the `{ ok, message }` shape
