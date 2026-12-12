#pragma once

#include <stdbool.h>

#include "esp_err.h"

/*
 * DS18B20 temperature sensor (1-wire) on a dedicated GPIO (DS18B20_GPIO).
 *
 * The sensor is read with a non-blocking state machine: ds18b20_update() starts
 * a 12-bit conversion (~750 ms) and reads the result on a later tick, so the
 * runtime loop never stalls on the slow conversion. A read is started at most
 * every DS18B20_READ_INTERVAL_MS. After DS18B20_RETRY_COUNT consecutive failed
 * reads the sensor is flagged faulty (the status LED blinks blue); a successful
 * read clears the fault.
 */

/* Bring up the 1-wire bus and probe for the sensor. */
esp_err_t ds18b20_init(void);

/* Advance the non-blocking conversion/read state machine. Call every tick. */
void ds18b20_update(void);

/* True once the sensor has failed DS18B20_RETRY_COUNT reads in a row. */
bool ds18b20_has_fault(void);

/* True once a temperature has been read successfully. */
bool ds18b20_reading_valid(void);

/* Last cached temperature in °C (valid only when reading_valid()). */
float ds18b20_get_temperature_c(void);
