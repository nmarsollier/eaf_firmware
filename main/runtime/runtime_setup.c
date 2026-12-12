/* Runtime - runtime_setup.c
 *
 * Purpose: initialize the subsystems needed before the runtime loop starts.
 */
#include "runtime.h"

#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "nvs_flash.h"

#include "buttons.h"
#include "ds18b20.h"
#include "led.h"
#include "motors.h"
#include "tmc.h"
#include "usb_net.h"

static const char *TAG = "RUNTIME_SETUP";

/*
 * Business use case: prepare the focuser for operation.
 *
 * Objective: bring the core services, board peripherals, motor subsystem and
 * the USB transport online so the focuser starts in a usable state.
 *
 * LED state is managed exclusively by led_update() in the runtime loop — no
 * explicit set_state calls here.
 */
void runtime_init(void) {
    esp_err_t nvs_result = nvs_flash_init();
    if (nvs_result == ESP_ERR_NVS_NO_FREE_PAGES || nvs_result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_result = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_result);

    /* Network stack bootstrap — required by USB net and the HTTP servers. */
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    led_init();

    /* Configure the TMC2209 (UART + EN). Logs its own failure. */
    tmc2209_hw_init();

    esp_err_t motors_err = motors_init();
    if (motors_err != ESP_OK) {
        ESP_LOGE(TAG, "motors_init failed: %s — focuser in ERROR state",
                 esp_err_to_name(motors_err));
    }

    buttons_init();

    /* Temperature sensor (1-wire) — non-fatal: a missing sensor flags a fault. */
    esp_err_t ds_err = ds18b20_init();
    if (ds_err != ESP_OK) {
        ESP_LOGW(TAG, "DS18B20 init failed: %s — temperature unavailable",
                 esp_err_to_name(ds_err));
    }

    /* USB Ethernet (NCM) — the Alpaca REST/UDP servers run over it. Non-fatal:
     * without it the device is reachable only over a serial console. */
    esp_err_t usb_result = usb_net_init();
    if (usb_result != ESP_OK) {
        ESP_LOGW(TAG, "USB net init skipped: %s", esp_err_to_name(usb_result));
    }

    ESP_LOGI(TAG, "Board ready");
}
