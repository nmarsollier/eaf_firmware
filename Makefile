# eaf_firmware — top-level convenience Makefile.
#
#   make flash          flash the firmware (button-less: enters download mode first)
#   make flash-download flash a board already in ROM download mode (first flash)
#   make enter-flash    only put the module into ROM download mode
#
# `flash` POSTs the Alpaca service endpoint `/service/flash` over the device's
# USB Ethernet (NCM) link to enter ROM download mode, waits for the
# USB-Serial-JTAG (download) port to enumerate, then runs idf.py against it — no
# BOOT button needed. `enter-flash` only performs the first step. `flash-download`
# flashes a board that is already in download mode: a blank board has no app to
# answer the service endpoint. The firmware itself is built with idf.py (CMake),
# not make.

MAKEFLAGS += --no-print-directory

.PHONY: flash flash-download enter-flash

# Button-less flash: enter download mode, then flash the re-enumerated port.
# The ESP-IDF environment is sourced so idf.py resolves inside scripts/flash.py.
flash:
	@bash -c 'source "$$HOME/.espressif/v6.0.1/esp-idf/export.sh" && python3 scripts/flash.py'

# First flash of a blank board: it is already in ROM download mode (no app is
# running to answer the service endpoint), so flash the download port directly.
flash-download:
	@bash -c 'source "$$HOME/.espressif/v6.0.1/esp-idf/export.sh" && python3 scripts/flash.py --download'

# The device is reached over USB Ethernet; the download port is auto-detected.
enter-flash:
	@bash -c 'source "$$HOME/.espressif/v6.0.1/esp-idf/export.sh" && python3 scripts/enter_download.py'
