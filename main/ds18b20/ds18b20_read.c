/* Ds18b20 — ds18b20_read.c
 *
 * Purpose: read the temperature without stalling the runtime loop.
 *
 * The DS18B20 converts in ~750 ms. ds18b20_update() starts a conversion on one
 * tick and reads the scratchpad on a later tick once it has finished. A read is
 * started at most every DS18B20_READ_INTERVAL_MS. The temperature is validated
 * with the scratchpad CRC-8 and cached; DS18B20_RETRY_COUNT consecutive failed
 * reads flag the sensor faulty (the status LED blinks blue).
 */
#include "ds18b20_internal.h"
#include "ds18b20_parse.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "onewire_cmd.h"
#include "onewire_crc.h"

static const char *TAG = "DS18B20_READ";

bool ds18b20_has_fault(void) {
    return ds18b20_sensor.fault;
}

bool ds18b20_reading_valid(void) {
    return ds18b20_sensor.valid;
}

float ds18b20_get_temperature_c(void) {
    return ds18b20_sensor.temperature_c;
}

/* Start a conversion (reset + skip-rom + convert). Non-blocking. */
static esp_err_t start_conversion(void) {
    esp_err_t err = onewire_bus_reset(ds18b20_sensor.bus);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t cmd[2] = { ONEWIRE_CMD_SKIP_ROM, DS18B20_CMD_CONVERT_TEMP };
    return onewire_bus_write_bytes(ds18b20_sensor.bus, cmd, sizeof(cmd));
}

/* Read and validate the 9-byte scratchpad, then convert to °C. */
static esp_err_t read_scratchpad(float *temperature_c) {
    esp_err_t err = onewire_bus_reset(ds18b20_sensor.bus);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t cmd[2] = { ONEWIRE_CMD_SKIP_ROM, DS18B20_CMD_READ_SCRATCHPAD };
    err = onewire_bus_write_bytes(ds18b20_sensor.bus, cmd, sizeof(cmd));
    if (err != ESP_OK) {
        return err;
    }

    uint8_t sp[9] = { 0 };
    err = onewire_bus_read_bytes(ds18b20_sensor.bus, sp, sizeof(sp));
    if (err != ESP_OK) {
        return err;
    }

    /* Scratchpad CRC covers the first 8 bytes. */
    if (onewire_crc8(0, sp, 8) != sp[8]) {
        return ESP_ERR_INVALID_CRC;
    }

    return ds18b20_parse_temperature(sp, temperature_c);
}

/* Record a failed read cycle; after enough consecutive failures, flag a fault. */
static void note_failure(void) {
    ds18b20_sensor.valid = false;
    ds18b20_sensor.consecutive_failures++;
    if (ds18b20_sensor.consecutive_failures >= DS18B20_RETRY_COUNT) {
        ds18b20_sensor.fault = true;
    }
}

void ds18b20_update(void) {
    /* A failed bus init leaves the bus NULL — nothing to do. */
    if (ds18b20_sensor.bus == NULL) {
        return;
    }

    int64_t now = esp_timer_get_time();

    if (!ds18b20_sensor.converting) {
        /* Cadence gate: at most one read per DS18B20_READ_INTERVAL_MS. */
        if (now - ds18b20_sensor.last_read_us < (int64_t) DS18B20_READ_INTERVAL_MS * 1000) {
            return;
        }
        ds18b20_sensor.last_read_us = now;

        if (start_conversion() != ESP_OK) {
            note_failure();
            return;
        }
        ds18b20_sensor.converting = true;
        ds18b20_sensor.convert_started_us = now;
        return;
    }

    /* Wait for the conversion to finish before reading. */
    if (now - ds18b20_sensor.convert_started_us < DS18B20_CONVERT_TIME_US) {
        return;
    }

    ds18b20_sensor.converting = false;

    float t;
    if (read_scratchpad(&t) == ESP_OK) {
        ds18b20_sensor.temperature_c = t;
        ds18b20_sensor.valid = true;
        ds18b20_sensor.consecutive_failures = 0;
        ds18b20_sensor.fault = false;
    } else {
        note_failure();
    }
}
