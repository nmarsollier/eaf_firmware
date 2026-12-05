#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/*
 * Focuser motor subsystem — the single stepper axis driven by the TMC2209.
 *
 * Position is an int64_t absolute STEP-pulse counter (MICROSTEPS, 16, per full
 * step). It is always relative to a reference that is re-declared on boot and on
 * every disable→enable (MOTORS_REFERENCE_POSITION), and bounded by soft limits
 * MOTORS_MAX_TRAVEL_STEPS on either side of that reference.
 */

typedef enum {
    /* The driver is disabled (EN released) — no motion until re-enabled. */
    MOTORS_STATUS_DISABLED,
    /* Ready to accept a move command. */
    MOTORS_STATUS_READY,
    /* A move command is reserved and waiting for the motion task. */
    MOTORS_STATUS_QUEUED,
    /* Executing a move to a target position. */
    MOTORS_STATUS_MOVING,
    /* A STOP is in progress (cancelling); admission is blocked until READY. */
    MOTORS_STATUS_STOPPING,
    /* Error state — recoverable (external power loss) or latched (hardware
     * fault). The latched case is cleared only by reboot. */
    MOTORS_STATUS_ERROR
} MotorsStatus;

typedef enum {
    MOTOR_OK = 0,
    MOTOR_ERR_HARDWARE_ERROR,
    MOTOR_ERR_BUSY,
    MOTOR_ERR_DISABLED,
    MOTOR_ERR_LIMIT,
    MOTOR_ERR_COUNTER_CHANGED
} MotorResultCode;

/*
 * Authoritative snapshot of the motors subsystem. Position is read under a
 * spinlock so a cross-core reader never sees a torn int64_t.
 */
typedef struct {
    int64_t position;      /* absolute STEP-pulse counter */
    bool counter_valid;    /* false when the reference has been lost */
    MotorsStatus status;
    /* Stop epoch of the pending reservation (0 when READY/DISABLED/ERROR). Lets
     * a settle/release verify it is releasing the reservation it means to, so an
     * earlier STOP never alters a newer reservation. */
    uint32_t reservation_generation;
} MotorsState;

/*
 * Initialize the motors subsystem — STEP/DIR GPIO, RMT, command queue,
 * motion task and the focuser status LED. Returns ESP_OK on success;
 * on failure the subsystem is left in ERROR state.
 */
esp_err_t motors_init(void);

/*
 * Put the motors subsystem into the recoverable ERROR state (external power
 * loss / TMC silent): aborts any in-flight motion and sets MOTORS_STATUS_ERROR.
 * Recovery re-declares the reference on power return. For the latched hardware
 * fault, use motors_enter_hardware_fault().
 */
void motors_enter_error_state(void);

/*
 * Update the motors' view of the external power rail (from the TMC probe).
 * When power is lost the motors enter ERROR and reject all motion; when power
 * returns the driver is re-initialised and the motors recover to READY.
 */
void motors_update_power(bool power_ok);

/* True when the external power rail is present (cached from the last probe). */
bool motors_has_power(void);

/* Return a snapshot copy of the current MotorsState. */
MotorsState motors_current_state(void);

/* Move to an absolute position. Returns MOTOR_ERR_LIMIT if `position` is
 * outside the soft limits, MOTOR_ERR_HARDWARE_ERROR in ERROR. */
MotorResultCode motors_move_to(int64_t position);

/* Move by a relative number of steps, guarded by an expected counter so a
 * focuser moved by a local button (or a re-declared reference) between the
 * caller's read and this call is detected instead of applying the move to a
 * stale position. Returns MOTOR_ERR_COUNTER_CHANGED when `expected_counter`
 * does not match the current position, MOTOR_ERR_LIMIT when the resulting
 * position would be outside the soft limits. On MOTOR_OK, *position_out
 * receives the position captured atomically with the reservation (the current
 * position for a zero-delta move). */
MotorResultCode motors_move_by(int64_t steps, int64_t expected_counter,
                               bool has_expected, int64_t *position_out);

/* Stop the current motion and settle. Returns to READY on success; stays
 * DISABLED if disabled, or returns MOTOR_ERR_HARDWARE_ERROR if the settle
 * times out (latching a hardware fault) or the axis is already in ERROR. */
MotorResultCode motors_stop(void);

/* Soft-limit bounds: the positions the axis may not move past. */
int64_t motors_min_position(void);
int64_t motors_max_position(void);

/*
 * Enable/disable the focuser driver (TMC2209 EN pin). Disabling releases the
 * motor's holding torque so the focuser can be turned by hand, and rejects all
 * motion until re-enabled. Re-enabling re-declares the position reference, so
 * the counter restarts at MOTORS_REFERENCE_POSITION. Toggled by the local
 * enable/disable button.
 *
 * Returns MOTOR_OK once the intent was accepted (the flag and EN pin are set);
 * MOTOR_ERR_HARDWARE_ERROR when the control path could not accept it (control
 * mutex unavailable).
 */
MotorResultCode motors_set_enabled(bool enabled);
bool motors_is_enabled(void);

const char *motors_status_to_string(MotorsStatus status);

/* True if `status` is the error state (recoverable power loss or latched
 * hardware fault). */
bool motors_status_is_error(MotorsStatus status);

/* True while a move is pending or in progress, or a STOP is cancelling
 * (QUEUED, MOVING or STOPPING). */
bool motors_status_is_busy(MotorsStatus status);

/* True if a latched hardware fault occurred (e.g. TMC init failed). */
bool motors_has_hardware_fault(void);
