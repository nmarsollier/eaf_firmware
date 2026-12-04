/* Motors - motors_error.c
 *
 * Purpose: error-state handling. ERROR is recoverable (external power loss /
 * TMC silent — see motors_enter_error_state) or latched (hardware fault — see
 * motors_enter_hardware_fault); both abort any in-flight motion.
 */
#include "motors_internal.h"

/* Latched hardware fault — set by an unrecoverable fault (init, RMT transmit,
 * stop settle or TMC re-init failure). Only a reboot clears it. Read/written
 * under motors_state_lock. */
static bool s_hardware_fault = false;

void motors_enter_error_state(void) {
    /* Remove queued commands first, then atomically invalidate in-flight motion
     * and admit ERROR (motors_transition_error bumps the generation under the
     * state lock). */
    motors_queue_clear();

    motors_transition_error();
}

void motors_enter_hardware_fault(void) {
    /* Establish the latched fault, invalidate the generation and admit ERROR in
     * one critical section, so the recover (which checks the fault under the
     * same lock) can never observe ERROR without the latch. */
    motors_queue_clear();
    portENTER_CRITICAL(&motors_state_lock);
    s_hardware_fault = true;
    motors_stop_generation++;
    motors_state.status = MOTORS_STATUS_ERROR;
    motors_state.counter_valid = false;
    motors_state.reservation_generation = 0;
    portEXIT_CRITICAL(&motors_state_lock);

    /* Release torque so a stuck peripheral cannot drive the motor. */
    motors_hw_set_enabled(false);
}

bool motors_has_hardware_fault_locked(void) {
    return s_hardware_fault;
}

bool motors_has_hardware_fault(void) {
    bool fault;
    portENTER_CRITICAL(&motors_state_lock);
    fault = s_hardware_fault;
    portEXIT_CRITICAL(&motors_state_lock);
    return fault;
}
