#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Status LED — the onboard RGB indicator (WS2812 on `LED_GPIO`).
 *
 * NORMAL     — green (solid), the focuser is healthy and enabled.
 * MANUAL     — blue (solid), the focuser is disabled so it can be turned by hand.
 * ERROR      — green beacon (blink-blink-pause), a motor fault: recoverable
 *              power loss or a latched TMC driver fault.
 * TEMP_FAULT — blue beacon (blink-blink-pause), the temperature sensor has
 *              failed repeatedly.
 *
 * All state decisions are made inside led_update(), the single public entry
 * point for LED state changes. No other module should call led_set_state()
 * directly.
 */
typedef enum {
    LED_STATE_NORMAL,
    LED_STATE_MANUAL,
    LED_STATE_ERROR,
    LED_STATE_TEMP_FAULT
} LedState;

/* Initialise the WS2812 (RMT) driver and start in NORMAL (green). */
void led_init(void);

/* Periodic update, called every ~200 ms from the runtime loop. */
void led_update(void);
