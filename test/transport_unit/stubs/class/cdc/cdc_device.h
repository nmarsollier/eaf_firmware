#pragma once
#include <stdbool.h>
#include <stdint.h>
void tud_cdc_n_read_flush(uint8_t itf);
bool tud_cdc_n_write_clear(uint8_t itf);
