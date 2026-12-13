# eaf_firmware

Electronic focuser (EAF) for a Newtonian telescope, built on the ESP32-S3. This
board drives the focuser only; the fan and the ambient/vibration sensors live in
their own boards (`fan_firmware` and `amb_firmware`).

## Overview

Drives a NEMA 11 stepper through a TMC2209 driver and reports focuser state over
USB CDC-ACM using the CSV (PROTO01) protocol. The Go gateway (`mount_panel`)
exposes this link as the Alpaca Focuser V4 interface.

## Features

- Focuser motion: STEP/DIR over RMT with a trapezoidal acceleration ramp.
- External 12 V detection (the TMC2209 answers a UART probe only when its 12 V rail
  is present).
- DS18B20 temperature sensor (1-wire, read every 60 s; the slow conversion is
  awaited without blocking the focuser control path).
- Onboard RGB status LED (green healthy, blue manual, green beacon on a motor fault,
  blue beacon on a temperature-sensor fault).
- A local focuser enable/disable button.

## Requirements

- ESP-IDF v6.0.1 (`~/.espressif/v6.0.1/esp-idf`).
- A C11 compiler (`cc`) for the host test suites.
- Python 3 with `pyserial` (bundled with ESP-IDF) for the flashing workflow.

## Build

```
. ~/.espressif/v6.0.1/esp-idf/export.sh
idf.py build
```

## Flash

Connect exactly one ESP32-S3, then run:

```
make flash             # build, request bootloader, verify ROM, then flash
make flash-download    # build and flash a board already in ROM download mode
make enter-flash       # enter and verify download mode without flashing
```

Pass `PORT=/dev/cu.usbmodem...` when more than one device is present. The flashing
workflow does not validate device or firmware identity — the operator selects the
board and firmware.

## Tests

```
make -f test/host/Makefile run       # host motor-layer regression
make -f test/host/Makefile ubsan     # the same scenarios under UBSan
make -C test/proto_unit test         # host protocol conformance (CSV framing/parsing/dispatch)
make -C test/proto_unit ubsan        # the same under UBSan
make -C test/transport_unit test     # host USB transport conformance (real usb_cdc, stubbed TinyUSB)
python3 scripts/test_flash.py        # flashing workflow tests
```

## Documentation

- [CLAUDE.md](CLAUDE.md) — project rules and development guidelines.
- [docs/PROTO01_SPECIFICATION.md](docs/PROTO01_SPECIFICATION.md) — CSV (PROTO01) protocol.
- [BOARD.md](docs/BOARD.md) — reference board and pinout.
- [TMC.md](TMC.md) — TMC2209 driver.
- [docs/S18B20.md](docs/S18B20.md) — DS18B20 temperature sensor.
- [main/proto/README.md](main/proto/README.md) — implemented CSV (PROTO01) wire protocol.
- [main/motors/README.md](main/motors/README.md) — motor subsystem contract.
- [test/README.md](test/README.md) — detailed test coverage and hardware validation.
