/* Led — led_beacon.c
 *
 * Purpose: beacon animation for a fault state (motor or temperature sensor).
 *
 * Two quick blinks, then a pause — like a lighthouse — so a fault is obvious at
 * a glance. The blink color is set on start. Driven from the peripheral task
 * (led_beacon_update), not an esp_timer callback, so no potentially-blocking RMT
 * transmit happens in a timer callback, and the animation cannot race the task
 * that stops or replaces it (EAF09).
 *
 * The animation advances *sequentially* through the four phases — on, off, on,
 * off — one phase at a time on each update. Deriving the phase from absolute
 * wall-clock time (elapsed % period) would skip a phase whenever a tick lags past
 * a 200 ms boundary, merging the two pulses. Advancing one phase per update keeps
 * the two pulses distinguishable at any runtime cadence.
 */
#include "led_internal.h"

#include "esp_timer.h"

/* blink -> blink -> pause -> repeat. */
#define BEACON_ON1_MS   200
#define BEACON_OFF1_MS  100
#define BEACON_ON2_MS   200
#define BEACON_OFF2_MS  900

typedef enum {
    BEACON_PHASE_ON1 = 0,
    BEACON_PHASE_OFF1,
    BEACON_PHASE_ON2,
    BEACON_PHASE_OFF2,
} beacon_phase_t;

static const int k_beacon_phase_ms[4] = {
    BEACON_ON1_MS, BEACON_OFF1_MS, BEACON_ON2_MS, BEACON_OFF2_MS,
};

static bool s_beacon_active;
static beacon_phase_t s_beacon_phase;
static int64_t s_beacon_phase_start_us;
static uint8_t s_beacon_r;
static uint8_t s_beacon_g;
static uint8_t s_beacon_b;

bool led_beacon_start(uint8_t r, uint8_t g, uint8_t b) {
    s_beacon_r = r;
    s_beacon_g = g;
    s_beacon_b = b;
    s_beacon_active = true;
    s_beacon_phase = BEACON_PHASE_ON1;
    s_beacon_phase_start_us = esp_timer_get_time();
    return true;
}

void led_beacon_stop(void) {
    s_beacon_active = false;
}

void led_beacon_update(void) {
    if (!s_beacon_active) {
        return;
    }

    int64_t now = esp_timer_get_time();
    if (now - s_beacon_phase_start_us >= (int64_t) k_beacon_phase_ms[s_beacon_phase] * 1000) {
        /* Advance exactly one phase per update; catching up to wall-clock time
         * would skip a phase (and merge the two pulses) when a tick lags. */
        s_beacon_phase = (beacon_phase_t) ((s_beacon_phase + 1) % 4);
        s_beacon_phase_start_us = now;
    }

    bool on = (s_beacon_phase == BEACON_PHASE_ON1) || (s_beacon_phase == BEACON_PHASE_ON2);
    if (on) {
        led_set_color(s_beacon_r, s_beacon_g, s_beacon_b);
    } else {
        led_set_color(0, 0, 0);
    }
}
