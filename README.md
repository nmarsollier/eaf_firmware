# eaf_firmware

Electronic focuser (EAF) for a Newtonian telescope, built on the ESP32-S3. This
board drives the focuser only; the fan and the ambient/vibration sensors live in
their own boards (`fan_firmware` and `amb_firmware`).

## Overview

Drives a NEMA 11 stepper through a TMC2209 driver and exposes the focuser as
ASCOM Alpaca devices — a Focuser V4 and a Switch (manual-focus motor enable) —
over a USB Ethernet (NCM) link, with REST + UDP discovery and no external
gateway.

## Features

- Focuser motion: STEP/DIR over RMT with a trapezoidal acceleration ramp.
- External 12 V detection (the TMC2209 answers a UART probe only when its 12 V rail
  is present).
- Temperature sensor (DS18B20-compatible 1-wire), read every `DS18B20_READ_INTERVAL_MS`.
- ASCOM Alpaca Focuser V4 (REST + UDP discovery) over USB Ethernet (NCM).
- ASCOM Alpaca Switch device (manual-focus motor enable) — N.I.N.A. can release
  the holding torque for manual focusing.
- A service endpoint (`POST /service/flash`) to enter ROM download mode.
- Onboard RGB status LED (green when enabled and healthy, blue when disabled for
  manual focus, green beacon on a power or driver fault, blue beacon on a
  temperature-sensor fault).
- A local focuser enable/disable button.

## Requirements

- ESP-IDF v6.0.1 (`~/.espressif/v6.0.1/esp-idf`).
- A C11 compiler (`cc`) for the host test suites.
- Python 3 with `pyserial` (bundled with ESP-IDF) for the flashing workflow.
- Windows 10/11 host (to connect via ASCOM): the built-in NCM class driver
  `usbncm.sys` — no manual install; the firmware advertises the Microsoft OS 2.0
  descriptor (`WINNCM`), so Windows loads it automatically when the device is
  plugged in. macOS/Linux use their built-in NCM drivers.

## Build

```
. ~/.espressif/v6.0.1/esp-idf/export.sh
idf.py build
```

## Flash

Connect exactly one ESP32-S3, then run:

```
make flash             # build, enter download mode, verify ROM, then flash
make flash-download    # build and flash a board already in ROM download mode
make enter-flash       # enter and verify download mode without flashing
```

`make flash` reaches the device over its USB Ethernet link (192.168.8.1) and
posts the Alpaca service endpoint (`/service/flash`) to enter ROM download mode.
The flashing workflow does not validate device or firmware identity — the
operator selects the board and firmware.

**First flash (bootstrap).** `make flash` requires the device to already be
running this firmware (it needs the USB Ethernet link and the `/service/flash`
endpoint). To flash the firmware for the first time — a blank board, or one
running an older firmware — enter ROM download mode manually (hold **BOOT**,
press **RESET**) and run `make flash-download`. After that, `make flash` works.

## ASCOM (Alpaca) setup

The firmware advertises itself as an Alpaca **Focuser** device over its USB
Ethernet (NCM) link: the host sees a network adapter at `192.168.8.1` (the
Windows driver is listed under Requirements).

### 1. Discover the focuser and create the bridge

1. Connect the EAF over USB and wait for the host to bring up the network adapter.
2. Open **ASCOM Diagnostics** (Windows Start menu) or the client's equipment
   chooser (N.I.N.A.).
3. Go to **Choose Device → Choose and Connect to Device**.
4. Pick the **Focuser** type and press **Choose**.
5. In the **Focuser Chooser**, open the **Alpaca** menu (top, next to **Trace**).
6. Enable **Enable Discovery**.
7. Wait a few seconds and open the focuser list.
8. Select the entry for **NRM - EAF** (it may appear as **NEW ALPACA DEVICE…**).
9. Press **OK** and accept the administrator prompt to create the driver.

If it does not appear, use the **Create** option in the **Alpaca** menu to create
a **Focuser** driver manually.

### 2. Check the bridge configuration

| Field | Value |
| --- | --- |
| HTTP Service Type | `http` |
| Remote Device Host Name or IP Address | `192.168.8.1` (the EAF's USB address) |
| Alpaca Port | `11111` |
| Remote device number | `0` |
| Discovery Port | `32227` |
| Username and password | Empty |

The HTTP port (`11111`) and the discovery port (`32227`) are different.

Press **OK** to save and confirm the ASCOM chooser too.

### 3. Select the focuser in the client

1. In N.I.N.A., open the equipment setup and add a **Focuser**.
2. Select **NRM - EAF (ASCOM)** (or the name assigned to the bridge).
3. Connect.

### 4. Add the Switch for manual focus

To release the motor's holding torque from N.I.N.A. (for manual focusing by
hand), add the EAF a second time as a **Switch** device:

1. In N.I.N.A., open **Equipment → Switch** and add a device.
2. Select **NRM - EAF Switch (ASCOM)**.
3. Toggle the **Focuser Motor** channel: `on` holds torque, `off` releases it
   (manual focus).

### Troubleshooting

- **Not discovered:** check the EAF is powered, connected over USB, and not in an
  error state — the firmware suppresses discovery responses while the motor is in
  ERROR.
- **Shows up but won't connect:** re-check the IP address (`192.168.8.1`), the
  HTTP port (`11111`) and the device number (`0`).

## Tests

```
make -f test/host/Makefile run       # host motor-layer regression
make -f test/host/Makefile ubsan     # the same scenarios under UBSan
python3 scripts/test_flash.py        # flashing workflow tests
```

## Documentation

- [CLAUDE.md](CLAUDE.md) — project rules and development guidelines.
- [docs/ALPACA_SPECIFICATION.md](docs/ALPACA_SPECIFICATION.md) — ASCOM Alpaca (REST + UDP) interface.
- [BOARD.md](docs/BOARD.md) — reference board and pinout.
- [TMC.md](docs/TMC.md) — TMC2209 driver.
- [S18B20.md](docs/S18B20.md) — DS18B20-compatible temperature sensor.
- [main/motors/README.md](main/motors/README.md) — motor subsystem contract.
- [test/README.md](test/README.md) — detailed test coverage and hardware validation.
