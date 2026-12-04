/* Test stubs — mocked FreeRTOS, ESP-IDF GPIO/RMT, and TMC for the host build. */
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_err.h"
#include "tmc.h"
#include "config.h"

/* ── Test knobs ───────────────────────────────────────────────────── */

uint32_t stub_pulses = 0;       /* STEP pulses emitted via rmt_transmit */
bool stub_queue_fail_put = false;
void (*stub_pre_tx_done_hook)(void) = NULL;
void (*stub_queue_reset_hook)(void) = NULL;
bool stub_rmt_skip_done = false;
bool stub_rmt_disabled = false;
bool stub_mutex_create_fail = false;
bool stub_gpio_config_fail = false;
int stub_gpio_level_writes = 0;
bool stub_rmt_disable_fail = false;

static bool stub_on_trans_done_registered = false;
static bool (*stub_on_trans_done)(rmt_channel_handle_t, const rmt_tx_done_event_data_t *, void *);
static void *stub_cbs_arg;

/* ── FreeRTOS queue ────────────────────────────────────────────────── */

typedef struct {
    uint8_t *storage;
    uint32_t item_size;
    uint32_t capacity;
    uint32_t count;
    uint32_t head;
    uint32_t tail;
} host_queue_t;

QueueHandle_t xQueueCreate(uint32_t length, uint32_t item_size) {
    host_queue_t *q = calloc(1, sizeof(host_queue_t));
    q->storage = calloc(length, item_size);
    q->item_size = item_size;
    q->capacity = length;
    return (QueueHandle_t) q;
}

int stub_queue_count(QueueHandle_t q) {
    return q != NULL ? (int) ((host_queue_t *) q)->count : 0;
}

BaseType_t xQueueSendToBack(QueueHandle_t qh, const void *item, TickType_t ticks) {
    (void) ticks;
    host_queue_t *q = (host_queue_t *) qh;
    if (q == NULL || stub_queue_fail_put) {
        return pdFAIL;
    }
    if (q->count >= q->capacity) {
        return pdFAIL;
    }
    memcpy(q->storage + q->tail * q->item_size, item, q->item_size);
    q->tail = (q->tail + 1) % q->capacity;
    q->count++;
    return pdPASS;
}

BaseType_t xQueueReceive(QueueHandle_t qh, void *out, TickType_t ticks) {
    (void) ticks;
    host_queue_t *q = (host_queue_t *) qh;
    if (q == NULL || q->count == 0) {
        return pdFAIL;
    }
    memcpy(out, q->storage + q->head * q->item_size, q->item_size);
    q->head = (q->head + 1) % q->capacity;
    q->count--;
    return pdPASS;
}

BaseType_t xQueueReset(QueueHandle_t qh) {
    host_queue_t *q = (host_queue_t *) qh;
    if (q == NULL) {
        return pdFAIL;
    }
    if (stub_queue_reset_hook != NULL) {
        void (*hook)(void) = stub_queue_reset_hook;
        stub_queue_reset_hook = NULL;   /* fire once */
        hook();
    }
    q->count = 0;
    q->head = 0;
    q->tail = 0;
    return pdPASS;
}

/* ── FreeRTOS semaphore ────────────────────────────────────────────── */

typedef struct { int count; } host_sem_t;

SemaphoreHandle_t xSemaphoreCreateBinary(void) {
    host_sem_t *s = calloc(1, sizeof(host_sem_t));
    return (SemaphoreHandle_t) s;
}

/* A mutex starts "full" (count 1), unlike a binary semaphore (count 0). */
SemaphoreHandle_t xSemaphoreCreateMutex(void) {
    if (stub_mutex_create_fail) {
        return NULL;
    }
    host_sem_t *s = calloc(1, sizeof(host_sem_t));
    if (s != NULL) {
        s->count = 1;
    }
    return (SemaphoreHandle_t) s;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t sh) {
    host_sem_t *s = (host_sem_t *) sh;
    if (s == NULL || s->count >= 1) {
        return pdFAIL;   /* binary semaphore is already full */
    }
    s->count = 1;
    return pdPASS;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t sh, TickType_t ticks) {
    (void) ticks;
    host_sem_t *s = (host_sem_t *) sh;
    if (s == NULL || s->count == 0) {
        return pdFAIL;
    }
    s->count = 0;
    return pdPASS;
}

BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t sh, BaseType_t *woken) {
    if (woken != NULL) {
        *woken = pdFALSE;
    }
    return xSemaphoreGive(sh);
}

/* ── FreeRTOS task ─────────────────────────────────────────────────── */

BaseType_t xTaskCreatePinnedToCore(void (*fn)(void *), const char *name,
                                   uint32_t stack, void *arg, uint32_t prio,
                                   TaskHandle_t *handle, int core) {
    (void) fn; (void) name; (void) stack; (void) arg; (void) prio; (void) core;
    if (handle != NULL) {
        *handle = (TaskHandle_t) 1;
    }
    return pdPASS;
}

/* ── ESP-IDF GPIO / err ────────────────────────────────────────────── */

esp_err_t gpio_config(const gpio_config_t *cfg) {
    (void) cfg;
    return stub_gpio_config_fail ? ESP_FAIL : ESP_OK;
}

int stub_en_pin = 0;                 /* last TMC_EN_GPIO level (1 = disabled) */
void (*stub_en_high_hook)(void) = NULL; /* fired when EN is driven HIGH */

esp_err_t gpio_set_level(gpio_num_t pin, int level) {
    stub_gpio_level_writes++;
    if (pin == TMC_EN_GPIO) {
        stub_en_pin = level;
        if (level == 1 && stub_en_high_hook != NULL) {
            void (*hook)(void) = stub_en_high_hook;
            stub_en_high_hook = NULL;   /* fire once */
            hook();
        }
    }
    return ESP_OK;
}
int gpio_get_level(gpio_num_t pin) { (void) pin; return 0; }

const char *esp_err_to_name(esp_err_t err) {
    (void) err;
    return "OK";
}

/* ── RMT ───────────────────────────────────────────────────────────── */

esp_err_t rmt_new_tx_channel(const rmt_tx_channel_config_t *cfg, rmt_channel_handle_t *out) {
    (void) cfg;
    if (out != NULL) *out = (rmt_channel_handle_t) 1;
    return ESP_OK;
}

esp_err_t rmt_new_copy_encoder(const rmt_copy_encoder_config_t *cfg, rmt_encoder_handle_t *out) {
    (void) cfg;
    if (out != NULL) *out = (rmt_encoder_handle_t) 1;
    return ESP_OK;
}

esp_err_t rmt_tx_register_event_callbacks(rmt_channel_handle_t ch, const rmt_tx_event_callbacks_t *cbs, void *arg) {
    (void) ch;
    stub_on_trans_done = cbs->on_trans_done;
    stub_cbs_arg = arg;
    stub_on_trans_done_registered = true;
    return ESP_OK;
}

esp_err_t rmt_enable(rmt_channel_handle_t ch) { (void) ch; return ESP_OK; }
esp_err_t rmt_disable(rmt_channel_handle_t ch) {
    (void) ch;
    stub_rmt_disabled = true;
    return stub_rmt_disable_fail ? ESP_FAIL : ESP_OK;
}

esp_err_t rmt_transmit(rmt_channel_handle_t ch, rmt_encoder_handle_t enc,
                       const void *payload, size_t payload_bytes,
                       const rmt_transmit_config_t *cfg) {
    (void) ch; (void) enc; (void) payload; (void) cfg;
    stub_pulses += (uint32_t) (payload_bytes / sizeof(rmt_symbol_word_t));
    if (stub_pre_tx_done_hook != NULL) {
        void (*hook)(void) = stub_pre_tx_done_hook;
        stub_pre_tx_done_hook = NULL;   /* fire once */
        hook();
    }
    if (stub_rmt_skip_done) {
        stub_rmt_skip_done = false;     /* fire once: simulate a stuck peripheral */
        return ESP_OK;
    }
    if (stub_on_trans_done_registered && stub_on_trans_done != NULL) {
        stub_on_trans_done(ch, NULL, stub_cbs_arg);
    }
    return ESP_OK;
}

esp_err_t rmt_del_channel(rmt_channel_handle_t ch) { (void) ch; return ESP_OK; }
esp_err_t rmt_del_encoder(rmt_encoder_handle_t enc) { (void) enc; return ESP_OK; }

/* ── TMC stub ──────────────────────────────────────────────────────── */

static bool stub_tmc_initialized = true;

esp_err_t tmc2209_hw_init(void) { stub_tmc_initialized = true; return ESP_OK; }
bool tmc2209_probe(void) { return stub_tmc_initialized; }
esp_err_t tmc2209_reinit(void) { stub_tmc_initialized = true; return ESP_OK; }
bool tmc2209_is_initialized(void) { return stub_tmc_initialized; }
TmcStatus tmc2209_get_status(void) { return stub_tmc_initialized ? TMC_OK : TMC_ERROR; }
TmcError tmc2209_get_error(void) { return TMC_ERROR_NONE; }
const char *tmc2209_status_to_string(TmcStatus s) { return s == TMC_OK ? "ok" : "error"; }
const char *tmc2209_error_to_string(TmcError e) { (void) e; return "none"; }
