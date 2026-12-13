/* led_internal.h — internal API shared among the led module files. */

#pragma once

#include "led.h"
#include "config.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

/* ── WS2812 RMT configuration ─────────────────────────────── */

#define LED_RMT_RES_HZ      10000000  /* 10 MHz, 0.1 µs/tick */

/* WS2812 bit timing (in 0.1 µs ticks). */
#define LED_WS2812_T0H      4         /* 0.4 µs high */
#define LED_WS2812_T0L      9         /* 0.9 µs low  */
#define LED_WS2812_T1H      8         /* 0.8 µs high */
#define LED_WS2812_T1L      4         /* 0.4 µs low  */

/* ── Status colors (RGB) ──────────────────────────────────── */

#define LED_NORMAL_R        0
#define LED_NORMAL_G        64
#define LED_NORMAL_B        0

#define LED_MANUAL_R        0
#define LED_MANUAL_G        0
#define LED_MANUAL_B        64

#define LED_ERROR_R         0
#define LED_ERROR_G         64
#define LED_ERROR_B         0

#define LED_TEMP_FAULT_R    0
#define LED_TEMP_FAULT_G    0
#define LED_TEMP_FAULT_B    64

/* ── Shared state ──────────────────────────────────────────── */

extern LedState led_current_state;
extern rmt_channel_handle_t led_tx_chan;
extern rmt_encoder_handle_t led_encoder;

/* Serialises led_set_color() so the persistent RMT buffer is never overwritten
 * while a transmission is still encoding from it. */
extern SemaphoreHandle_t led_mutex;

/* ── Internal helpers ─────────────────────────────────────── */

/* Result of an attempt to apply a color to the WS2812. */
typedef enum {
    LED_COLOR_REJECTED = 0,  /* rmt_transmit refused the frame (or no channel) */
    LED_COLOR_PENDING,       /* frame queued, completion not yet confirmed */
    LED_COLOR_DONE,          /* frame queued and confirmed finished */
} led_color_result_t;

/* Set the WS2812 color (RGB).  Returns one of led_color_result_t: DONE when the
 * frame finished, PENDING when it was queued but not yet confirmed (or a previous
 * frame is still in flight), REJECTED when it could not be queued. */
led_color_result_t led_set_color(uint8_t r, uint8_t g, uint8_t b);

/* Start / stop the beacon animation (blink, in the given color).  Start records
 * the animation state and returns true (the first blink is applied by
 * led_beacon_update on the same tick). */
bool led_beacon_start(uint8_t r, uint8_t g, uint8_t b);
void led_beacon_stop(void);

/* Advance the beacon animation: set the on/off color for the current phase,
 * based on elapsed time (no timer callback, no blocking in a callback).  Called
 * from led_update() in the peripheral task. */
void led_beacon_update(void);

/* Internal: apply a state transition (green / beacon). Only called from
 * led_update() — not part of the public API. */
void led_set_state(LedState state);

/* Mark the current state as not-yet-applied, so led_set_state() retries it on the
 * next led_update() even though the logical state is unchanged.  Used when the
 * first RMT transmission during led_init() fails. */
void led_mark_unapplied(void);
