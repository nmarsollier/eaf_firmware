/* Led — led_state.c
 *
 * Purpose: apply LED state transitions (green / beacon).
 *
 * Internal helper called exclusively from led_update(); other modules must
 * never call led_set_state() directly.  A state is only marked applied once its
 * RMT transmission is actually queued, and a pending transmission is confirmed
 * finished even when the desired state is unchanged (R02).
 */
#include "led_internal.h"

#include "esp_err.h"
#include "esp_log.h"

/* ── Shared state ──────────────────────────────────────────── */

LedState led_current_state = LED_STATE_NORMAL;

static const char *TAG = "LED";

/* Persistent transmit buffer: rmt_transmit() may encode the data after the call
 * returns, so the buffer must outlive led_set_color() — a stack array would be
 * dead by then. */
static uint8_t s_rgb[3];

/* Set while a transmission is in flight and its completion has not yet been
 * confirmed.  While set, s_rgb may still be in use by RMT, so no further
 * transmission may overwrite it. */
static bool s_pending;

/* Set when the current state's color/animation could not be applied (rejected,
 * or deferred behind a still-pending transmission), so led_set_state() retries
 * on the next led_update() even though the logical state is unchanged. */
static bool s_apply_failed;

void led_mark_unapplied(void) {
    s_apply_failed = true;
}

led_color_result_t led_set_color(uint8_t r, uint8_t g, uint8_t b) {
    /* If any handle is NULL the LED was never brought up; no-op. */
    if (led_mutex == NULL || led_tx_chan == NULL || led_encoder == NULL) {
        return LED_COLOR_REJECTED;
    }
    if (xSemaphoreTake(led_mutex, portMAX_DELAY) != pdTRUE) {
        return LED_COLOR_REJECTED;
    }

    /* A still-pending transmission keeps s_rgb in use.  Poll its completion
     * without blocking; if it has not finished, do not overwrite the buffer. */
    if (s_pending) {
        if (rmt_tx_wait_all_done(led_tx_chan, 0) != ESP_OK) {
            xSemaphoreGive(led_mutex);
            return LED_COLOR_PENDING;
        }
        s_pending = false;
    }

    s_rgb[0] = r;   /* LED byte order is RGB (this board's clone) */
    s_rgb[1] = g;
    s_rgb[2] = b;

    rmt_transmit_config_t tx_conf = { .loop_count = 0 };
    esp_err_t err = rmt_transmit(led_tx_chan, led_encoder, s_rgb, sizeof(s_rgb), &tx_conf);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "rmt_transmit failed: %s", esp_err_to_name(err));
        xSemaphoreGive(led_mutex);
        return LED_COLOR_REJECTED;
    }

    /* A WS2812 frame is ~30 µs, so 100 ms is effectively "until done". */
    err = rmt_tx_wait_all_done(led_tx_chan, 100);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "led wait incomplete: %s", esp_err_to_name(err));
        /* The transmission is still pending — protect s_rgb from reuse. */
        s_pending = true;
        xSemaphoreGive(led_mutex);
        return LED_COLOR_PENDING;
    }

    xSemaphoreGive(led_mutex);
    return LED_COLOR_DONE;
}

void led_set_state(LedState state) {
    /* Confirm completion of any pending transmission (non-blocking poll).  This
     * runs even when the desired state is unchanged, so a pending frame is
     * confirmed finished rather than left unprocessed. */
    if (s_pending && rmt_tx_wait_all_done(led_tx_chan, 0) == ESP_OK) {
        s_pending = false;
    }

    /* Fully applied (or a pending frame carrying the applied color is still
     * finishing): nothing to re-apply. */
    if (state == led_current_state && !s_apply_failed) {
        return;
    }

    /* A transmission is still in flight (s_rgb in use).  A new color cannot be
     * written until it completes; flag a retry and let the next tick apply it. */
    if (s_pending) {
        s_apply_failed = true;
        return;
    }

    /* s_rgb is free: apply the desired state.  A queued-but-pending frame is
     * treated as applied — it already carries this state's color — and is
     * confirmed by the poll above on a later tick. */
    bool applied = false;
    switch (state) {
    case LED_STATE_NORMAL:
        applied = led_set_color(LED_NORMAL_R, LED_NORMAL_G, LED_NORMAL_B) != LED_COLOR_REJECTED;
        break;
    case LED_STATE_MANUAL:
        applied = led_set_color(LED_MANUAL_R, LED_MANUAL_G, LED_MANUAL_B) != LED_COLOR_REJECTED;
        break;
    case LED_STATE_ERROR:
        applied = led_beacon_start(LED_ERROR_R, LED_ERROR_G, LED_ERROR_B);
        break;
    case LED_STATE_TEMP_FAULT:
        applied = led_beacon_start(LED_TEMP_FAULT_R, LED_TEMP_FAULT_G, LED_TEMP_FAULT_B);
        break;
    }

    if (!applied) {
        s_apply_failed = true;
        return;
    }

    s_apply_failed = false;
    if (state != LED_STATE_ERROR && state != LED_STATE_TEMP_FAULT) {
        led_beacon_stop();
    }
    led_current_state = state;
}
