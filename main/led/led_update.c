/* Led — led_update.c
 *
 * Purpose: periodic LED state decision — the single public entry point for all
 * LED state changes.
 *
 * Called from the peripheral task every ~200 ms. Inspects the motors and
 * temperature-sensor state to pick the correct LED state:
 *
 *   1. Motor error (power loss or driver fault) -> green beacon
 *   2. Temperature-sensor fault                 -> blue beacon
 *   3. Focuser disabled (manual focus)          -> blue (solid)
 *   4. Otherwise                                -> green (normal)
 *
 * No other module calls led_set_state() directly. This keeps all LED logic
 * cohesive in one place.
 */
#include "led_internal.h"

#include "ds18b20.h"
#include "motors.h"

void led_update(void) {
    MotorsState ms = motors_current_state();

    if (motors_status_is_error(ms.status)) {
        led_set_state(LED_STATE_ERROR);
        led_beacon_update();   /* advance the animation (driven by the peripheral task) */
    } else if (ds18b20_has_fault()) {
        led_set_state(LED_STATE_TEMP_FAULT);
        led_beacon_update();
    } else if (!motors_is_enabled()) {
        led_set_state(LED_STATE_MANUAL);
    } else {
        led_set_state(LED_STATE_NORMAL);
    }
}
