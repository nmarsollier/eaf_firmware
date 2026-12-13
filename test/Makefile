# eaf_firmware — direct idf.py flash helper (no BOOTLOADER/ROM handshake).
#
#   make -f test/Makefile flash PORT=/dev/cu.usbmodem...   flash over that port
#
# A board already in ROM download mode (or a blank board) has no app running to
# answer the button-less `make flash` protocol, so this target runs `idf.py
# flash` directly. Per the flashing policy, it never validates device or firmware
# identity — the operator selects the board and firmware.
#
# Run it from the repository root (or anywhere): the project root is derived from
# this file's location, and idf.py runs there.

MAKEFLAGS += --no-print-directory

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))..)

.PHONY: flash

# The ESP-IDF environment is sourced with bash (the same mechanism as the
# top-level Makefile); PORT is optional and defaults to idf.py's own single-port
# detection when not given.
flash:
	@bash -c 'source "$$HOME/.espressif/v6.0.1/esp-idf/export.sh" && \
	          cd "$(ROOT)" && idf.py $(if $(PORT),-p "$(PORT)",) flash'
