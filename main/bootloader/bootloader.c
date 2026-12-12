/* Bootloader — bootloader.c — ROM download mode entry. */
#include "bootloader.h"

#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_private/usb_phy.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/soc.h"
#include "tinyusb.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "BOOTLOADER";

esp_err_t bootloader_enter_download(void) {
    esp_err_t err = tinyusb_driver_uninstall();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Unable to stop TinyUSB: %s", esp_err_to_name(err));
        return err;
    }
    /* Let the host observe the disconnect before assigning the shared PHY to
     * the ROM USB. */
    vTaskDelay(pdMS_TO_TICKS(100));

    usb_phy_config_t config = {
        .controller = USB_PHY_CTRL_SERIAL_JTAG,
        .target = USB_PHY_TARGET_INT,
    };
    usb_phy_handle_t phy = NULL;
    err = usb_new_phy(&config, &phy);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Unable to prepare download USB: %s", esp_err_to_name(err));
        return err;
    }

    REG_SET_BIT(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
    esp_restart();
    return ESP_OK; /* unreachable */
}

static void bootloader_delayed_cb(void *arg) {
    (void) arg;
    bootloader_enter_download();
}

void bootloader_enter_download_delayed(uint32_t delay_ms) {
    static esp_timer_handle_t timer;
    esp_timer_create_args_t args = {
        .callback = bootloader_delayed_cb,
        .name = "bootloader",
    };
    if (esp_timer_create(&args, &timer) == ESP_OK) {
        esp_timer_start_once(timer, (uint64_t) delay_ms * 1000);
    }
}
