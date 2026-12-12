/* Alpaca bridge — alpaca_bridge.c — Focuser ↔ domain mapping. */
#include "alpaca_bridge.h"

#include "ds18b20.h"
#include "motors.h"

bool alpaca_bridge_get_connected(void) {
    /* The embedded device is always connected — there is no serial link to
     * drop, so Connected is always true. */
    return true;
}

int64_t alpaca_bridge_get_position(void) {
    return motors_current_state().position;
}

bool alpaca_bridge_get_is_moving(void) {
    MotorsState ms = motors_current_state();
    return motors_status_is_busy(ms.status);
}

int64_t alpaca_bridge_get_max_step(void) {
    return motors_max_position();
}

int64_t alpaca_bridge_get_max_increment(void) {
    return motors_max_position() - motors_min_position();
}

AlpacaBridgeResult alpaca_bridge_move_to(int64_t position) {
    MotorsState ms = motors_current_state();
    if (!ms.counter_valid) {
        return ALPACA_BRIDGE_NO_REFERENCE;
    }

    int64_t delta = position - ms.position;
    if (delta == 0) {
        /* Zero-displacement is a no-op, never a reservation: return OK even
         * while the focuser is busy, matching the gateway's behaviour. */
        return ALPACA_BRIDGE_OK;
    }
    MotorResultCode r = motors_move_by(delta, ms.position, true, NULL);
    switch (r) {
    case MOTOR_OK:
        return ALPACA_BRIDGE_OK;
    case MOTOR_ERR_LIMIT:
        return ALPACA_BRIDGE_OUT_OF_RANGE;
    case MOTOR_ERR_BUSY:
        return ALPACA_BRIDGE_BUSY;
    case MOTOR_ERR_DISABLED:
        return ALPACA_BRIDGE_DISABLED;
    case MOTOR_ERR_COUNTER_CHANGED:
        return ALPACA_BRIDGE_COUNTER_CHANGED;
    case MOTOR_ERR_HARDWARE_ERROR:
    default:
        return ALPACA_BRIDGE_ERROR;
    }
}

AlpacaBridgeResult alpaca_bridge_halt(void) {
    MotorResultCode r = motors_stop();
    switch (r) {
    case MOTOR_OK:
        return ALPACA_BRIDGE_OK;
    case MOTOR_ERR_HARDWARE_ERROR:
    default:
        return ALPACA_BRIDGE_ERROR;
    }
}

bool alpaca_bridge_get_enabled(void) {
    return motors_is_enabled();
}

AlpacaBridgeResult alpaca_bridge_set_enabled(bool enabled) {
    MotorResultCode r = motors_set_enabled(enabled);
    return (r == MOTOR_OK) ? ALPACA_BRIDGE_OK : ALPACA_BRIDGE_ERROR;
}

bool alpaca_bridge_get_temperature(float *out) {
    if (out == NULL || !ds18b20_reading_valid()) {
        return false;
    }
    *out = ds18b20_get_temperature_c();
    return true;
}

void alpaca_bridge_get_focuser_state(AlpacaFocuserState *out) {
    if (out == NULL) {
        return;
    }
    MotorsState ms = motors_current_state();
    out->is_moving = motors_status_is_busy(ms.status);
    out->position = ms.position;
    out->temperature_valid = ds18b20_reading_valid();
    out->temperature_c = out->temperature_valid ? ds18b20_get_temperature_c() : 0.0f;
}
