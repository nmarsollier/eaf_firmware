/* Motors - motors_transition.c
 *
 * Purpose: the validated status transitions. Move, stop, enable/disable, power
 * loss and recovery route their status change through these functions, so the
 * machine rules live in one place. Only the hardware-fault path admits ERROR
 * directly (motors_error.c), to latch the fault atomically with the generation
 * bump.
 */
#include "motors_internal.h"

MotorResultCode motors_transition_reserve(int64_t expected_counter,
                                          bool has_expected,
                                          bool zero_delta,
                                          MotorReservation *out) {
    portENTER_CRITICAL(&motors_state_lock);

    out->reserved = false;
    out->generation = 0;
    out->reference_epoch = 0;
    out->position = 0;

    MotorResultCode result;
    if (motors_status_is_error(motors_state.status)) {
        result = MOTOR_ERR_HARDWARE_ERROR;
    } else if (motors_status_is_busy(motors_state.status)) {
        result = MOTOR_ERR_BUSY;
    } else if (has_expected && expected_counter != motors_state.position) {
        result = MOTOR_ERR_COUNTER_CHANGED;
    } else if (zero_delta) {
        /* No motion to perform: do not reserve, but report the current position
         * so the caller can describe the unchanged state. */
        out->position = motors_state.position;
        result = MOTOR_OK;
    } else if (motors_state.status == MOTORS_STATUS_DISABLED) {
        result = MOTOR_ERR_DISABLED;
    } else {
        motors_state.status = MOTORS_STATUS_QUEUED;
        motors_state.reservation_generation = motors_stop_generation;
        out->reserved = true;
        out->generation = motors_stop_generation;
        out->reference_epoch = motors_reference_epoch;
        out->position = motors_state.position;
        result = MOTOR_OK;
    }

    portEXIT_CRITICAL(&motors_state_lock);
    return result;
}

void motors_transition_release(uint32_t generation) {
    portENTER_CRITICAL(&motors_state_lock);
    if ((motors_state.status == MOTORS_STATUS_QUEUED
         || motors_state.status == MOTORS_STATUS_MOVING)
        && motors_state.reservation_generation == generation) {
        motors_state.status = MOTORS_STATUS_READY;
        motors_state.reservation_generation = 0;
    }
    portEXIT_CRITICAL(&motors_state_lock);
}

/* Atomically invalidate the current reservation and admit STOPPING, so a MOVE
 * cannot be admitted between the generation bump and the settle. */
void motors_transition_stopping(void) {
    portENTER_CRITICAL(&motors_state_lock);
    motors_stop_generation++;
    if (motors_state.status == MOTORS_STATUS_READY
        || motors_state.status == MOTORS_STATUS_QUEUED
        || motors_state.status == MOTORS_STATUS_MOVING) {
        motors_state.status = MOTORS_STATUS_STOPPING;
    }
    portEXIT_CRITICAL(&motors_state_lock);
}

/* Publish READY once the cancellation has settled. */
void motors_transition_stop_done(void) {
    portENTER_CRITICAL(&motors_state_lock);
    if (motors_state.status == MOTORS_STATUS_STOPPING) {
        motors_state.status = MOTORS_STATUS_READY;
        motors_state.reservation_generation = 0;
    }
    portEXIT_CRITICAL(&motors_state_lock);
}

bool motors_transition_moving(uint32_t generation) {
    bool moved = false;
    portENTER_CRITICAL(&motors_state_lock);
    /* Only a still-current reservation may start moving: a stale command must
     * never overwrite ERROR, DISABLED or a newer reservation. */
    if (motors_state.status == MOTORS_STATUS_QUEUED
        && motors_stop_generation == generation) {
        motors_state.status = MOTORS_STATUS_MOVING;
        moved = true;
    }
    portEXIT_CRITICAL(&motors_state_lock);
    return moved;
}

void motors_transition_disable(void) {
    portENTER_CRITICAL(&motors_state_lock);
    /* Admit DISABLED before the settle and torque release, atomically bumping the
     * generation so no MOVE can reserve between the admit and the EN release. */
    motors_stop_generation++;
    if (motors_state.status == MOTORS_STATUS_READY
        || motors_state.status == MOTORS_STATUS_QUEUED
        || motors_state.status == MOTORS_STATUS_MOVING) {
        motors_state.status = MOTORS_STATUS_DISABLED;
        /* Torque released — the position reference is lost. */
        motors_state.counter_valid = false;
        motors_state.reservation_generation = 0;
    }
    portEXIT_CRITICAL(&motors_state_lock);
}

void motors_transition_enable(void) {
    portENTER_CRITICAL(&motors_state_lock);
    if (motors_state.status == MOTORS_STATUS_DISABLED) {
        motors_state.status = MOTORS_STATUS_READY;
        /* The position reference is re-declared on every disable→enable:
         * whatever the user left focused is now the reference point again. */
        motors_state.position = MOTORS_REFERENCE_POSITION;
        motors_state.counter_valid = true;
        motors_reference_epoch++;
    }
    portEXIT_CRITICAL(&motors_state_lock);
}

void motors_transition_error(void) {
    portENTER_CRITICAL(&motors_state_lock);
    /* Atomically invalidate in-flight/queued motion and admit ERROR: the
     * generation bump and the ERROR admission are one critical section so a
     * MOVE cannot reserve between them. The fault (or the power loss that
     * caused it) makes the executed-step count uncertain, so the position
     * reference is no longer trustworthy. */
    motors_stop_generation++;
    motors_state.status = MOTORS_STATUS_ERROR;
    motors_state.counter_valid = false;
    motors_state.reservation_generation = 0;
    portEXIT_CRITICAL(&motors_state_lock);
}

void motors_transition_recover(bool enabled) {
    portENTER_CRITICAL(&motors_state_lock);
    if (motors_state.status == MOTORS_STATUS_ERROR && !motors_has_hardware_fault_locked()) {
        motors_state.status = enabled ? MOTORS_STATUS_READY : MOTORS_STATUS_DISABLED;
        if (enabled) {
            /* The driver was unpowered, so the reference was lost — re-declare
             * it on recovery, exactly as on enable. */
            motors_state.position = MOTORS_REFERENCE_POSITION;
            motors_state.counter_valid = true;
            motors_reference_epoch++;
        }
    }
    portEXIT_CRITICAL(&motors_state_lock);
}
