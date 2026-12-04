/* Motors - motors_power.c
 *
 * Purpose: gate motor motion on the external-power rail, sensed through the
 * TMC2209 UART probe (the driver is fed by VM, so it is silent when the 12 V
 * rail is absent). When power is lost the motors enter ERROR and stay there
 * until power returns, at which point the TMC2209 is re-initialised (its
 * registers were lost while unpowered).
 */
#include "motors_internal.h"
#include "tmc.h"

#include "esp_log.h"

static const char *TAG = "MOTORS_POWER";

/* Cached power state, from the last TMC probe. Written under motors_state_lock;
 * read via motors_has_power() under the same lock. */
static bool s_power_ok = true;

/* True when the current ERROR was caused by a power loss (recoverable), as
 * opposed to a hardware fault (unrecoverable). Owned by motors_update_power
 * (under the control mutex) and boot-time init. */
static bool s_power_fault = false;

void motors_mark_power_fault(void) {
    s_power_fault = true;
}

bool motors_has_power(void) {
    bool power;
    portENTER_CRITICAL(&motors_state_lock);
    power = s_power_ok;
    portEXIT_CRITICAL(&motors_state_lock);
    return power;
}

/* A power loss admits ERROR and clears counter_valid atomically with the
 * generation bump (motors_transition_error); the motion task's add_position only
 * accounts steps while counter_valid is set. So a recover / reference
 * redeclaration is never followed by a stale position update from an invalidated
 * motion. */
void motors_update_power(bool power_ok) {
    if (!motors_control_lock()) {
        return;
    }
    portENTER_CRITICAL(&motors_state_lock);
    s_power_ok = power_ok;
    portEXIT_CRITICAL(&motors_state_lock);

    if (!power_ok) {
        if (!s_power_fault) {
            ESP_LOGW(TAG, "external power lost — motors in ERROR");
        }
        motors_enter_error_state();
        s_power_fault = true;
        motors_control_unlock();
        return;
    }

    if (!s_power_fault) {
        motors_control_unlock();
        return;  /* power was already on — nothing to do */
    }

    s_power_fault = false;

    if (motors_has_hardware_fault()) {
        ESP_LOGI(TAG, "external power restored — hardware fault persists");
        motors_control_unlock();
        return;
    }

    /* Wait for the motion task to finish any obsolete RMT batch before
     * re-enabling the driver and re-declaring the reference. */
    if (xSemaphoreTake(motors_idle_sem, pdMS_TO_TICKS(5500)) != pdTRUE) {
        ESP_LOGE(TAG, "motion task did not settle before recovery");
        motors_enter_hardware_fault();
        motors_control_unlock();
        return;
    }
    xSemaphoreGive(motors_idle_sem);

    if (tmc2209_reinit() == ESP_OK) {
        ESP_LOGI(TAG, "external power restored");
        /* The re-init unconditionally enables the driver, so restore the
         * user's desired enable state, then recover to READY or DISABLED
         * according to that intent. */
        motors_enable_reapply();
        motors_transition_recover(motors_is_enabled());
    } else {
        ESP_LOGE(TAG, "external power restored but TMC re-init failed — hardware fault");
        motors_enter_hardware_fault();
    }
    motors_control_unlock();
}
