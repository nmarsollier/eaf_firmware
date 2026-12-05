#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool usb_cdc_send(const uint8_t *data, size_t len, uint32_t generation);
int usb_cdc_prepare_download(void);
uint32_t usb_cdc_connection_generation(void);
