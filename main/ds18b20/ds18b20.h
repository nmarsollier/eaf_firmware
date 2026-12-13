#pragma once

#include <stdbool.h>

#include "esp_err.h"

/*
 * DS18B20 temperature sensor (1-wire) on a dedicated GPIO (DS18B20_GPIO).
 *
 * The conversion (~750 ms) is awaited across ticks so the update never stalls on
 * it; the 1-wire transactions themselves (reset/write/read) are synchronous with
 * bounded timeouts. ds18b20_update() runs in the peripheral task, isolated from
 * the essential control path. A read is started at most every
 * DS18B20_READ_INTERVAL_MS. After DS18B20_RETRY_COUNT consecutive failed reads
 * the sensor is flagged faulty (the status LED blinks blue); a successful read
 * clears the fault. A bus that failed to be created is retried periodically.
 *
 * The sensor state is written from the peripheral task (ds18b20_update) and read
 * from the protocol task, so the shared fields are guarded by a spinlock and
 * exposed as a coherent snapshot (ds18b20_get_state).
 */

/* Coherent snapshot of the sensor state, taken under the sensor lock so a
 * cross-task reader never sees a torn valid/temperature pair. */
typedef struct {
    bool valid;              /* a valid (CRC-checked) reading is cached */
    float temperature_c;     /* cached temperature (valid only when valid) */
    bool fault;              /* persistent fault (see ds18b20_has_fault) */
} Ds18b20State;

/* Bring up the 1-wire bus and probe for the sensor. */
esp_err_t ds18b20_init(void);

/* Advance the conversion/read state machine (the conversion wait is
 * non-blocking; the 1-wire transactions are synchronous with bounded timeouts).
 * Called periodically from the peripheral task. */
void ds18b20_update(void);

/* True once the sensor has failed DS18B20_RETRY_COUNT reads in a row. */
bool ds18b20_has_fault(void);

/* True once a temperature has been read successfully. */
bool ds18b20_reading_valid(void);

/* Last cached temperature in °C (valid only when reading_valid()). */
float ds18b20_get_temperature_c(void);

/* Coherent snapshot of the sensor state (see Ds18b20State). */
void ds18b20_get_state(Ds18b20State *out);
