/* Ds18b20 — ds18b20_init.c
 *
 * Purpose: bring up the temperature sensor on its 1-wire bus.
 *
 * Creates an RMT-backed 1-wire bus on DS18B20_GPIO and probes for the sensor
 * with a reset pulse.  A missing sensor is not fatal: the read state machine
 * retries and flags a fault after DS18B20_RETRY_COUNT failed reads.  A bus that
 * fails to be created is retried periodically by ds18b20_update() (EAF01/EAF07).
 */
#include "ds18b20_internal.h"

#include "esp_log.h"

static const char *TAG = "DS18B20_INIT";

Ds18b20Sensor ds18b20_sensor;

esp_err_t ds18b20_bus_create(void) {
    onewire_bus_config_t bus_config = {
        .bus_gpio_num = DS18B20_GPIO,
        .flags.en_pull_up = true,
    };
    onewire_bus_rmt_config_t rmt_config = {
        .max_rx_bytes = 9,  /* 8 scratchpad bytes + CRC */
    };

    esp_err_t err = onewire_new_bus_rmt(&bus_config, &rmt_config, &ds18b20_sensor.bus);
    if (err != ESP_OK) {
        /* onewire_new_bus_rmt() frees any partial allocation on failure and only
         * writes the handle on success; still, never retain a stale handle. */
        ds18b20_sensor.bus = NULL;
        ESP_LOGE(TAG, "1-wire bus on GPIO %d failed: %s",
                 (int) DS18B20_GPIO, esp_err_to_name(err));
    }
    return err;
}

esp_err_t ds18b20_init(void) {
    portMUX_INITIALIZE(&ds18b20_sensor.lock);
    ds18b20_sensor.bus = NULL;
    ds18b20_sensor.converting = false;
    ds18b20_sensor.convert_started_us = 0;
    /* Start the first read on the next tick (the cadence gate sees an elapsed
     * interval already). */
    ds18b20_sensor.last_read_us = -((int64_t) DS18B20_READ_INTERVAL_MS * 1000);
    ds18b20_sensor.next_bus_retry_us = 0;   /* retry immediately if the bus fails */
    ds18b20_sensor.valid = false;
    ds18b20_sensor.temperature_c = 0.0f;
    ds18b20_sensor.consecutive_failures = 0;
    ds18b20_sensor.fault = false;

    if (ds18b20_bus_create() != ESP_OK) {
        /* Non-fatal: ds18b20_update() retries the creation at a bounded interval
         * and feeds the failures into the fault policy. */
        return ESP_ERR_INVALID_STATE;
    }

    /* A reset pulse finds any device on the bus. A missing sensor is not fatal:
     * ds18b20_update() retries and flags a fault after repeated failures. */
    esp_err_t err = onewire_bus_reset(ds18b20_sensor.bus);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "no DS18B20 on GPIO %d (%s) — will retry",
                 (int) DS18B20_GPIO, esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "DS18B20 ready on GPIO %d", (int) DS18B20_GPIO);
    return ESP_OK;
}
