/*
 * Host stubs for the USB transport tests: a scripted TinyUSB CDC (RX bytes,
 * TX accumulation, FIFO flush/clear counters) and single-threaded FreeRTOS
 * (semaphores/mutexes that always succeed, a recorded-but-never-run task, a
 * tick counter).  No hardware.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "esp_err.h"
#include "tinyusb.h"
#include "tinyusb_cdc_acm.h"
#include "class/cdc/cdc_device.h"
#include "esp_private/usb_phy.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "usb_cdc.h"
#include "usb_cdc_internal.h"

/* ── FreeRTOS (single-threaded) ─────────────────────────────────── */

SemaphoreHandle_t xSemaphoreCreateBinary(void) { return (void *) 1; }
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (void *) 2; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t t) {
    (void) s; (void) t; return pdTRUE;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) {
    (void) s; return pdTRUE;
}

BaseType_t xTaskCreatePinnedToCore(void (*fn)(void *), const char *name,
                                   uint32_t stack, void *arg, uint32_t prio,
                                   TaskHandle_t *handle, int core) {
    (void) fn; (void) name; (void) stack; (void) arg; (void) prio;
    (void) handle; (void) core;
    return pdPASS;
}

void vTaskDelay(TickType_t ticks) { (void) ticks; }

static TickType_t s_ticks;
TickType_t xTaskGetTickCount(void) { return s_ticks++; }

const char *esp_err_to_name(esp_err_t err) {
    (void) err;
    return "ERR";
}

/* ── TinyUSB CDC (scripted) ─────────────────────────────────────── */

/* RX: scripted bytes; a one-shot hook fires during the read to simulate a
 * connection transition. */
static uint8_t s_rx_script[256];
static size_t s_rx_len;
static void (*s_rx_read_hook)(void);

void stub_rx_set(const uint8_t *bytes, size_t len) {
    if (len > 0 && bytes != NULL) {
        memcpy(s_rx_script, bytes, len);
    }
    s_rx_len = len;
}

void stub_rx_read_hook(void (*fn)(void)) { s_rx_read_hook = fn; }

esp_err_t tinyusb_cdcacm_read(tinyusb_cdcacm_itf_t itf, uint8_t *out,
                              size_t sz, size_t *received) {
    (void) itf;
    if (s_rx_read_hook != NULL) {
        void (*fn)(void) = s_rx_read_hook;
        s_rx_read_hook = NULL;
        fn();
    }
    size_t n = s_rx_len < sz ? s_rx_len : sz;
    memcpy(out, s_rx_script, n);
    s_rx_len = 0;
    *received = n;
    return ESP_OK;
}

/* TX: accumulate queued bytes; a max-queue limit simulates a full ring, and a
 * one-shot hook fires during queue to simulate a connection transition. */
static uint8_t s_tx[512];
static size_t s_tx_len;
static size_t s_tx_max_queue = (size_t) -1;
static void (*s_tx_queue_hook)(void);

void stub_tx_reset(void) { s_tx_len = 0; }
void stub_tx_set_max_queue(size_t n) { s_tx_max_queue = n; }
void stub_tx_queue_hook(void (*fn)(void)) { s_tx_queue_hook = fn; }
const uint8_t *stub_tx_data(void) { return s_tx; }
size_t stub_tx_len(void) { return s_tx_len; }

size_t tinyusb_cdcacm_write_queue(tinyusb_cdcacm_itf_t itf, const uint8_t *in,
                                  size_t sz) {
    (void) itf;
    if (s_tx_queue_hook != NULL) {
        void (*fn)(void) = s_tx_queue_hook;
        s_tx_queue_hook = NULL;
        fn();
    }
    size_t room = s_tx_max_queue < sz ? s_tx_max_queue : sz;
    memcpy(s_tx + s_tx_len, in, room);
    s_tx_len += room;
    return room;
}

static bool s_tx_flush_fail = false;
void stub_tx_flush_fail(bool fail) { s_tx_flush_fail = fail; }

esp_err_t tinyusb_cdcacm_write_flush(tinyusb_cdcacm_itf_t itf, uint32_t t) {
    (void) itf; (void) t;
    return s_tx_flush_fail ? ESP_FAIL : ESP_OK;
}

int g_read_flush_calls;
int g_write_clear_calls;

void tud_cdc_n_read_flush(uint8_t itf) {
    (void) itf;
    g_read_flush_calls++;
    /* Mirror the real driver: discard any pending RX bytes. */
    s_rx_len = 0;
}

bool tud_cdc_n_write_clear(uint8_t itf) {
    (void) itf;
    g_write_clear_calls++;
    s_tx_len = 0;
    return true;
}

/* ── TinyUSB driver / phy ───────────────────────────────────────── */

esp_err_t tinyusb_driver_install(const tinyusb_config_t *cfg) {
    (void) cfg;
    return ESP_OK;
}

esp_err_t tinyusb_driver_uninstall(void) {
    return ESP_OK;
}

esp_err_t tinyusb_cdcacm_init(const tinyusb_config_cdcacm_t *cfg) {
    (void) cfg;
    return ESP_OK;
}

esp_err_t usb_new_phy(const usb_phy_config_t *config, usb_phy_handle_t *handle) {
    (void) config;
    if (handle != NULL) {
        *handle = (void *) 1;
    }
    return ESP_OK;
}
