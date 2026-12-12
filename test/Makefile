# eaf_firmware — flash helper
#
#   make flash         flash the firmware

# USB-Serial/JTAG port — pass it explicitly:
#   make -f test/Makefile flash PORT=/dev/cu.usbserial-XXXX
PORT ?=

.PHONY: flash

# Flash the firmware.
flash:
	cd .. && source ~/.espressif/v6.0.1/esp-idf/export.sh && idf.py -p $(PORT) flash
