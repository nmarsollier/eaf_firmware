/* Motors - motors_move.c
 *
 * Purpose: enqueue move commands — absolute (move_to) and relative
 * (move_by). Both are serialized through the motion command queue, and both
 * atomically reserve the axis so a second move is rejected while one is
 * queued, running, or disabled.
 */
#include "motors_internal.h"

#ifdef MOTORS_TEST_HOOK
/* Test-only hook (host build): fired between reservation and enqueue so a test
 * can inject a deterministic STOP/disable/power-loss and exercise the F7
 * generation race. */
void (*motors_test_hook)(void) = NULL;
#endif

static MotorResultCode motors_move_enqueue(int64_t target_steps, bool relative,
                                           int64_t expected_counter,
                                           bool has_expected,
                                           int64_t *position_out) {
    /* Reserve the axis atomically: the status checks, the expected-counter
     * comparison and the zero-delta no-op all run under motors_state_lock, and
     * the stop epoch and position are captured at reservation so the destination
     * is validated against the position the move was reserved for. */
    MotorReservation reservation;
    MotorResultCode result = motors_transition_reserve(
        expected_counter, has_expected, relative && target_steps == 0,
        &reservation);
    if (result != MOTOR_OK) {
        return result;
    }
    if (position_out != NULL) {
        *position_out = reservation.position;
    }
    if (!reservation.reserved) {
        return MOTOR_OK;   /* zero-delta no-op */
    }

#ifdef MOTORS_TEST_HOOK
    if (motors_test_hook != NULL) {
        motors_test_hook();
    }
#endif

    /* Guard the relative destination against int64 overflow: the motion task
     * counts steps in uint32, so a delta outside that range is rejected here
     * (the handler also rejects it; this is defence in depth for direct calls). */
    if (relative
        && (target_steps > (int64_t) UINT32_MAX
            || target_steps < -(int64_t) UINT32_MAX)) {
        motors_transition_release(reservation.generation);
        return MOTOR_ERR_LIMIT;
    }

    int64_t target = relative ? reservation.position + target_steps : target_steps;
    if (target < motors_min_position() || target > motors_max_position()) {
        motors_transition_release(reservation.generation);
        return MOTOR_ERR_LIMIT;
    }

    MotionCommand cmd = {
        .target_steps = target,  /* absolute target from reservation.position */
        .generation = reservation.generation,  /* captured at reservation */
        .reference_epoch = reservation.reference_epoch,  /* captured at reservation */
    };
    if (!motors_queue_put(&cmd)) {
        motors_transition_release(reservation.generation);
        return MOTOR_ERR_BUSY;
    }
    return MOTOR_OK;
}

MotorResultCode motors_move_to(int64_t position) {
    return motors_move_enqueue(position, false, 0, false, NULL);
}

MotorResultCode motors_move_by(int64_t steps, int64_t expected_counter,
                               bool has_expected, int64_t *position_out) {
    return motors_move_enqueue(steps, true, expected_counter, has_expected,
                               position_out);
}

int64_t motors_min_position(void) {
    return (int64_t) MOTORS_REFERENCE_POSITION - (int64_t) MOTORS_MAX_TRAVEL_STEPS;
}

int64_t motors_max_position(void) {
    return (int64_t) MOTORS_REFERENCE_POSITION + (int64_t) MOTORS_MAX_TRAVEL_STEPS;
}
