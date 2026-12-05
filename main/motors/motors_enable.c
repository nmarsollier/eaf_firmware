/* Motors - motors_enable.c
 *
 * Purpose: focuser enable/disable. When disabled the TMC2209 EN pin is driven
 * HIGH so the motor holds no torque (the focuser can be turned by hand), and
 * motion is rejected until the focuser is re-enabled.
 */
#include "motors_internal.h"

/* Enable intent. Read/written under motors_state_lock (motors_is_enabled /
 * motors_set_enabled). */
static bool s_enabled = true;

/* Serializes the complete control operations (STOP, ENABLE, DISABLE, power
 * recovery): decision + intent flag + EN pin + state transition. A mutex rather
 * than the state spinlock, because the disable/stop path performs a blocking
 * settle wait. */
static SemaphoreHandle_t s_control_mutex;

esp_err_t motors_control_init(void) {
    s_control_mutex = xSemaphoreCreateMutex();
    return s_control_mutex != NULL ? ESP_OK : ESP_ERR_NO_MEM;
}

bool motors_control_lock(void) {
    if (s_control_mutex == NULL) {
        return false;
    }
    return xSemaphoreTake(s_control_mutex, portMAX_DELAY) == pdTRUE;
}

void motors_control_unlock(void) {
    if (s_control_mutex != NULL) {
        (void) xSemaphoreGive(s_control_mutex);
    }
}

MotorResultCode motors_set_enabled(bool enabled) {
    if (!motors_control_lock()) {
        return MOTOR_ERR_HARDWARE_ERROR;
    }
    bool changed;
    bool hw_fault;
    portENTER_CRITICAL(&motors_state_lock);
    changed = (enabled != s_enabled);
    if (changed) {
        s_enabled = enabled;
    }
    hw_fault = motors_has_hardware_fault_locked();
    portEXIT_CRITICAL(&motors_state_lock);
    if (!changed) {
        motors_control_unlock();
        return MOTOR_OK;
    }

    if (enabled) {
        if (!hw_fault) {
            motors_hw_set_enabled(true);
        }
        motors_transition_enable();
    } else {
        /* Admit DISABLED first — atomically blocking new reservations and
         * invalidating in-flight motion — then wait for the motion task to
         * settle and release torque. This closes the window where a MOVE could
         * be accepted after a STOP settled to READY but before the driver was
         * disabled. */
        motors_transition_disable();
        (void) motors_stop_locked();
        motors_hw_set_enabled(false);
    }
    motors_control_unlock();
    return MOTOR_OK;
}

bool motors_is_enabled(void) {
    bool enabled;
    portENTER_CRITICAL(&motors_state_lock);
    enabled = s_enabled;
    portEXIT_CRITICAL(&motors_state_lock);
    return enabled;
}

/* Re-apply the desired enable state to the EN pin. A TMC re-init (power
 * recovery) unconditionally enables the driver, so a focuser the user had
 * disabled must be driven back to disabled. */
void motors_enable_reapply(void) {
    motors_hw_set_enabled(s_enabled);
}
