/* Ds18b20 — ds18b20_read.c
 *
 * Purpose: read the temperature without stalling the essential control path.
 *
 * The DS18B20 converts in ~750 ms. ds18b20_update() starts a conversion on one
 * tick and reads the scratchpad on a later tick once it has finished, so the
 * conversion wait never blocks; the 1-wire transactions themselves (reset, write,
 * read) are synchronous with bounded timeouts and run in the peripheral task. A
 * read is started at most every DS18B20_READ_INTERVAL_MS. The temperature is
 * validated with the scratchpad CRC-8 and cached; DS18B20_RETRY_COUNT consecutive
 * failed reads flag the sensor faulty (the status LED blinks blue). A bus that
 * failed to be created is retried at a bounded interval.
 */
#include "ds18b20_internal.h"
#include "ds18b20_parse.h"

#include "esp_timer.h"
#include "onewire_cmd.h"
#include "onewire_crc.h"

bool ds18b20_has_fault(void) {
    bool fault;
    portENTER_CRITICAL(&ds18b20_sensor.lock);
    fault = ds18b20_sensor.fault;
    portEXIT_CRITICAL(&ds18b20_sensor.lock);
    return fault;
}

bool ds18b20_reading_valid(void) {
    bool valid;
    portENTER_CRITICAL(&ds18b20_sensor.lock);
    valid = ds18b20_sensor.valid;
    portEXIT_CRITICAL(&ds18b20_sensor.lock);
    return valid;
}

float ds18b20_get_temperature_c(void) {
    float t;
    portENTER_CRITICAL(&ds18b20_sensor.lock);
    t = ds18b20_sensor.temperature_c;
    portEXIT_CRITICAL(&ds18b20_sensor.lock);
    return t;
}

void ds18b20_get_state(Ds18b20State *out) {
    if (out == NULL) {
        return;
    }
    portENTER_CRITICAL(&ds18b20_sensor.lock);
    out->valid = ds18b20_sensor.valid;
    out->temperature_c = ds18b20_sensor.temperature_c;
    out->fault = ds18b20_sensor.fault;
    portEXIT_CRITICAL(&ds18b20_sensor.lock);
}

/* Start a conversion. The reset and the skip-rom/convert write are synchronous
 * 1-wire transactions with bounded timeouts; the conversion itself completes
 * asynchronously and is awaited on a later tick. */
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
    portENTER_CRITICAL(&ds18b20_sensor.lock);
    ds18b20_sensor.valid = false;
    ds18b20_sensor.consecutive_failures++;
    if (ds18b20_sensor.consecutive_failures >= DS18B20_RETRY_COUNT) {
        ds18b20_sensor.fault = true;
    }
    portEXIT_CRITICAL(&ds18b20_sensor.lock);
}

void ds18b20_update(void) {
    int64_t now = esp_timer_get_time();

    /* A failed bus creation leaves the bus NULL. Retry at a bounded interval so
     * a transient failure (e.g. RMT channels briefly unavailable) recovers, while
     * a permanent failure stays cheap and still feeds the fault policy. */
    if (ds18b20_sensor.bus == NULL) {
        if (now < ds18b20_sensor.next_bus_retry_us) {
            return;
        }
        ds18b20_sensor.next_bus_retry_us = now + DS18B20_BUS_RETRY_INTERVAL_US;
        if (ds18b20_bus_create() != ESP_OK) {
            note_failure();
            return;
        }
        /* Bus created — fall through to the read path on this tick. */
    }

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
        /* The conversion clock starts only after the reset and convert command
         * are on the wire, so the minimum conversion time is not shortened by the
         * synchronous 1-wire transaction that precedes it. */
        ds18b20_sensor.convert_started_us = esp_timer_get_time();
        return;
    }

    /* Wait for the conversion to finish before reading. */
    if (now - ds18b20_sensor.convert_started_us < DS18B20_CONVERT_TIME_US) {
        return;
    }

    ds18b20_sensor.converting = false;

    float t;
    if (read_scratchpad(&t) == ESP_OK) {
        portENTER_CRITICAL(&ds18b20_sensor.lock);
        ds18b20_sensor.temperature_c = t;
        ds18b20_sensor.valid = true;
        ds18b20_sensor.consecutive_failures = 0;
        ds18b20_sensor.fault = false;
        portEXIT_CRITICAL(&ds18b20_sensor.lock);
    } else {
        note_failure();
    }
}
