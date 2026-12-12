#pragma once

#include <stdint.h>

#include "esp_err.h"

/*
 * ROM download (bootloader) entry — puts the chip into the mode the flashing
 * workflow uses (`make flash`). Replaces the CSV BOOTLOADER command, now
 * triggered over HTTP by the Alpaca service endpoint.
 */

/*
 * Enter ROM download mode: stop TinyUSB, hand the shared USB PHY to the
 * serial-JTAG/ROM, force the download boot flag and reboot. Never returns on
 * success.
 */
esp_err_t bootloader_enter_download(void);

/* Arm a one-shot timer that enters download mode after `delay_ms`, so the
 * caller can flush its response before the reboot. */
void bootloader_enter_download_delayed(uint32_t delay_ms);
