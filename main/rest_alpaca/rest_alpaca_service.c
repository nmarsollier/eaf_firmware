/* rest_alpaca_service.c — service endpoints (outside the Alpaca API).
 *
 * POST /service/flash puts the chip into ROM download mode so the flashing
 * workflow (`make flash`) can write the firmware. It replaces the CSV
 * BOOTLOADER command.
 */
#include "rest_alpaca.h"
#include "rest_alpaca_internal.h"
#include "bootloader.h"

esp_err_t rest_alpaca_service_flash_handler(httpd_req_t *req) {
    /* Respond first, then enter download mode after a short delay so the
     * response flushes over the USB link before the reboot. */
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":true}");
    bootloader_enter_download_delayed(200);
    return ESP_OK;
}
