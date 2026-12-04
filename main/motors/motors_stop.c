/* Motors - motors_stop.c
 *
 * Purpose: stop all motor movement. Atomically admits STOPPING (blocking new
 * reservations) and bumps the stop generation, clears the command queue, then
 * waits for the motion task to settle before publishing READY (or staying
 * DISABLED if disabled).
 */
#include "motors_internal.h"

#include "esp_log.h"

static const char *TAG = "MOTORS_STOP";

MotorResultCode motors_stop_locked(void) {
    /* STOP never transitions out of ERROR: a recoverable power fault is cleared
     * only by power return, and a latched fault only by reboot. */
    if (motors_status_is_error(motors_status_get())) {
        return MOTOR_ERR_HARDWARE_ERROR;
    }

    /* Atomically invalidate the current reservation and admit STOPPING, so a
     * MOVE cannot be admitted between the generation bump and the settle. */
    motors_transition_stopping();
    motors_queue_clear();

    /* Wait for the motion task to settle: the idle token is held while the task
     * is mid-move, so taking it blocks until the previous batch is emitted and
     * its position is accounted. */
    if (xSemaphoreTake(motors_idle_sem, pdMS_TO_TICKS(5500)) != pdTRUE) {
        ESP_LOGE(TAG, "motion task did not settle within 5.5 s");
        motors_enter_hardware_fault();
        return MOTOR_ERR_HARDWARE_ERROR;
    }
    xSemaphoreGive(motors_idle_sem);

    /* Publish READY only after the motion has settled. */
    motors_transition_stop_done();

    if (motors_status_is_error(motors_status_get())) {
        return MOTOR_ERR_HARDWARE_ERROR;
    }

    return MOTOR_OK;
}

MotorResultCode motors_stop(void) {
    if (!motors_control_lock()) {
        return MOTOR_ERR_HARDWARE_ERROR;
    }
    MotorResultCode r = motors_stop_locked();
    motors_control_unlock();
    return r;
}
