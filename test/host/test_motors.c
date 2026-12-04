/* Deterministic regression tests for the EAF motors module (F7/F8).
 *
 * Compiles the production motors C with mocked FreeRTOS/ESP-IDF/RMT/TMC and
 * drives the motion task synchronously via motors_motion_process_one(). The
 * F7 race is exercised by motors_test_hook, which injects a STOP between the
 * atomic reservation and the queue insertion.
 */
#include <stdio.h>

#include "motors.h"
#include "motors_internal.h"
#include "freertos/FreeRTOS.h"

extern uint32_t stub_pulses;
extern bool stub_queue_fail_put;

static int failures = 0;

#define CHECK(cond, msg) \
    do { \
        if (!(cond)) { \
            printf("FAIL: %s (line %d)\n", (msg), __LINE__); \
            failures++; \
        } \
    } while (0)

static void reset_motors(void) {
    motors_set_enabled(true);
    motors_state.status = MOTORS_STATUS_READY;
    motors_state.position = MOTORS_REFERENCE_POSITION;
    motors_state.counter_valid = true;
    motors_queue_clear();
    motors_generation_bump();   /* invalidate any stale command from a prior test */
    stub_pulses = 0;
}

/* Wrap motors_stop to match the void(*)(void) test hook signature. */
static void inject_stop(void) {
    (void) motors_stop();
}

static void inject_disable(void) {
    motors_set_enabled(false);
}

static void inject_power_loss(void) {
    motors_update_power(false);
}

/* Simulate a STOP's non-blocking effects (generation bump + queue clear +
 * release) without the semaphore wait, so a hook firing while the motion task
 * holds the idle token does not deadlock. This is a SIMULATION of the
 * invalidation only — tests that exercise the real motors_stop() use
 * inject_stop. */
static void inject_cancel(void) {
    uint32_t gen_before = motors_generation_get();
    motors_generation_bump();
    motors_queue_clear();
    motors_transition_release(gen_before);
}

/* A hook for the enqueue-failure-after-cancellation scenario: cancel, reserve a
 * newer move, then force the original move's enqueue to fail. */
static void inject_cancel_reserve_fail(void) {
    int64_t pos = -1;
    motors_test_hook = NULL;                                      /* avoid re-entrant firing */
    (void) motors_stop();                                          /* generation bump + settle */
    (void) motors_move_by(5, MOTORS_REFERENCE_POSITION, true, &pos); /* newer reservation */
    stub_queue_fail_put = true;                                    /* original enqueue fails */
}

static void test_expected_counter(void) {
    int64_t pos = -1;
    reset_motors();
    CHECK(motors_move_by(10, 99999, true, &pos) == MOTOR_ERR_COUNTER_CHANGED,
          "wrong expected counter is rejected");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY,
          "axis stays READY after a counter-mismatch rejection");
    CHECK(stub_queue_count(motion_cmd_queue) == 0,
          "no command enqueued on rejection");
}

static void test_zero_delta(void) {
    int64_t pos = -1;
    reset_motors();
    CHECK(motors_move_by(0, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "zero-delta is accepted");
    CHECK(pos == MOTORS_REFERENCE_POSITION, "zero-delta reports the current position");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY,
          "zero-delta does not reserve the axis");
    CHECK(stub_queue_count(motion_cmd_queue) == 0, "zero-delta enqueues nothing");
}

static void test_valid_move(void) {
    int64_t pos = -1;
    reset_motors();
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "valid move is accepted");
    CHECK(pos == MOTORS_REFERENCE_POSITION, "reservation position is reported");
    CHECK(stub_queue_count(motion_cmd_queue) == 1, "command is enqueued");
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "command is processed");
    CHECK(stub_pulses > 0, "STEP pulses are emitted");
    CHECK(motors_current_state().position == MOTORS_REFERENCE_POSITION + 10,
          "position advances by the delta");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY, "settles to READY");
}

static void test_stop_race_stale_command(void) {
    int64_t pos = -1;
    reset_motors();
    /* Inject a STOP between the reservation and the enqueue (the F7 race). */
    motors_test_hook = inject_stop;
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "move is accepted even though a STOP raced the enqueue");
    motors_test_hook = NULL;
    CHECK(stub_queue_count(motion_cmd_queue) == 1,
          "the raced command carries the generation captured at reservation");
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "the stale command is processed");
    CHECK(stub_pulses == 0, "the stale command emits no STEP pulses");
    CHECK(motors_current_state().position == MOTORS_REFERENCE_POSITION,
          "the stale command does not move the axis");
}

static void test_stale_then_valid(void) {
    int64_t pos = -1;
    reset_motors();
    /* Create a stale command via the STOP race, then a fresh command. */
    motors_test_hook = inject_stop;
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "stale move accepted");
    motors_test_hook = NULL;
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "the stale command is processed");
    CHECK(stub_pulses == 0, "the stale command emits no pulses");
    CHECK(motors_move_by(5, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "a fresh move after a stale command is accepted");
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "the fresh command is processed");
    CHECK(stub_pulses > 0, "the fresh command emits pulses");
    CHECK(motors_current_state().position == MOTORS_REFERENCE_POSITION + 5,
          "the fresh command moves the axis");
}

static void test_disable(void) {
    int64_t pos = -1;
    reset_motors();
    motors_set_enabled(false);
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_ERR_DISABLED,
          "a move is rejected while disabled");
}

static void test_reference_redeclaration(void) {
    reset_motors();
    motors_set_enabled(false);
    motors_set_enabled(true);   /* re-enabling re-declares the reference */
    CHECK(motors_current_state().position == MOTORS_REFERENCE_POSITION,
          "reference is re-declared on enable");
    CHECK(motors_current_state().counter_valid == true, "counter is valid after enable");
}

static void test_power_loss_and_return(void) {
    int64_t pos = -1;
    reset_motors();
    motors_update_power(false);
    CHECK(motors_current_state().status == MOTORS_STATUS_ERROR, "power loss → ERROR");
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_ERR_HARDWARE_ERROR,
          "a move is rejected in ERROR");
    motors_update_power(true);
    CHECK(motors_current_state().status == MOTORS_STATUS_READY, "power return → READY");
}

static void test_limit(void) {
    int64_t pos = -1;
    reset_motors();
    CHECK(motors_move_by(100001, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_ERR_LIMIT,
          "an out-of-range move is rejected");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY,
          "the reservation is released on a limit rejection");
    CHECK(stub_queue_count(motion_cmd_queue) == 0, "no command enqueued on limit");
}

static void test_failed_queue_insertion(void) {
    int64_t pos = -1;
    reset_motors();
    stub_queue_fail_put = true;
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_ERR_BUSY,
          "a failed queue insertion → BUSY");
    stub_queue_fail_put = false;
    CHECK(motors_current_state().status == MOTORS_STATUS_READY,
          "the reservation is released on an enqueue failure");
}

static void test_disable_race(void) {
    int64_t pos = -1;
    reset_motors();
    motors_test_hook = inject_disable;
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "move accepted even though a disable raced the enqueue");
    motors_test_hook = NULL;
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "the raced command is processed");
    CHECK(stub_pulses == 0, "the raced command emits no STEP pulses");
    CHECK(motors_current_state().status == MOTORS_STATUS_DISABLED, "axis ends disabled");
    motors_set_enabled(true);
}

static void test_power_loss_race(void) {
    int64_t pos = -1;
    reset_motors();
    motors_test_hook = inject_power_loss;
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "move accepted even though a power loss raced the enqueue");
    motors_test_hook = NULL;
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "the raced command is processed");
    CHECK(stub_pulses == 0, "the raced command emits no STEP pulses");
    CHECK(motors_current_state().status == MOTORS_STATUS_ERROR, "axis ends in ERROR");
    motors_update_power(true);
}

static void test_cancellation_before_moving(void) {
    int64_t pos = -1;
    reset_motors();
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "move accepted");
    motors_test_hook_before_moving = inject_cancel;
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "command processed");
    motors_test_hook_before_moving = NULL;
    CHECK(stub_pulses == 0, "a cancellation between dequeue and MOVING emits no pulses");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY, "settles to READY");
}

static void test_stale_while_newer_reservation(void) {
    int64_t pos = -1;
    reset_motors();
    /* Enqueue a stale command (STOP race), then a fresh command. */
    motors_test_hook = inject_stop;
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "stale move accepted");
    motors_test_hook = NULL;
    CHECK(motors_move_by(5, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "fresh move accepted");
    /* The stale command is skipped, and the newer reservation must survive. */
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "stale command processed");
    CHECK(stub_pulses == 0, "stale command emits no pulses");
    CHECK(motors_current_state().status == MOTORS_STATUS_QUEUED,
          "newer reservation survives the stale skip");
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "fresh command processed");
    CHECK(stub_pulses > 0, "fresh command emits pulses");
    CHECK(motors_current_state().position == MOTORS_REFERENCE_POSITION + 5,
          "fresh command moves");
}

static void test_enqueue_failure_after_cancel(void) {
    int64_t pos = -1;
    reset_motors();
    motors_test_hook = inject_cancel_reserve_fail;
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_ERR_BUSY,
          "enqueue failure after cancellation → BUSY");
    motors_test_hook = NULL;
    stub_queue_fail_put = false;
    CHECK(motors_current_state().status == MOTORS_STATUS_QUEUED,
          "newer reservation survives the failed enqueue's release");
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "newer command processed");
    CHECK(stub_pulses > 0, "newer command emits pulses");
    CHECK(motors_current_state().position == MOTORS_REFERENCE_POSITION + 5,
          "newer command moves");
}

static void test_error_precedence(void) {
    int64_t pos = -1;
    reset_motors();
    motors_update_power(false);
    /* ERROR precedes the expected-counter check. */
    CHECK(motors_move_by(10, 99999, true, &pos) == MOTOR_ERR_HARDWARE_ERROR,
          "ERROR precedes COUNTER_CHANGED");
    motors_update_power(true);
}

static void test_cancellation_during_motion(void) {
    int64_t pos = -1;
    reset_motors();
    /* A move spanning multiple batches. */
    CHECK(motors_move_by(100, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "move accepted");
    motors_test_hook_mid_motion = inject_cancel;
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "command processed");
    motors_test_hook_mid_motion = NULL;
    CHECK(stub_pulses > 0, "some pulses emitted before the cancellation");
    CHECK(motors_current_state().position < MOTORS_REFERENCE_POSITION + 100,
          "the move was aborted before the target");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY, "settles to READY");
}

static void run_test(const char *name, void (*fn)(void)) {
    fprintf(stderr, "running: %s\n", name);
    fn();
}

static void test_overflow(void) {
    int64_t pos = -1;
    reset_motors();
    CHECK(motors_move_by(INT64_MAX, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_ERR_LIMIT,
          "INT64_MAX delta rejected without overflow");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY,
          "axis stays READY after INT64_MAX rejection");
    reset_motors();
    CHECK(motors_move_by(INT64_MIN, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_ERR_LIMIT,
          "INT64_MIN delta rejected without overflow");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY,
          "axis stays READY after INT64_MIN rejection");
}

/* White-box: the disable transition must admit DISABLED from QUEUED and bump the
 * generation, so a MOVE reserved between the STOP settling to READY and the
 * driver disable is invalidated rather than executed. */
static void test_disable_race_queued(void) {
    int64_t pos = -1;
    reset_motors();
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "move reserved");
    CHECK(motors_current_state().status == MOTORS_STATUS_QUEUED, "axis QUEUED");
    uint32_t gen_before = motors_generation_get();
    motors_transition_disable();
    CHECK(motors_current_state().status == MOTORS_STATUS_DISABLED, "QUEUED → DISABLED");
    CHECK(motors_current_state().counter_valid == false, "counter invalid after disable");
    CHECK(motors_generation_get() == gen_before + 1, "disable bumps the generation");
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "the raced command is processed");
    CHECK(stub_pulses == 0, "the raced command emits no STEP pulses");
    motors_set_enabled(true);
}

/* Scenario A: a power loss landing while an RMT transmission is pending must not
 * corrupt the reference; recovery (after the obsolete RMT work has settled)
 * re-declares it. */
static void test_reference_corruption(void) {
    int64_t pos = -1;
    reset_motors();
    CHECK(motors_move_by(8, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "move accepted");
    stub_pre_tx_done_hook = inject_power_loss;
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == true, "command processed");
    stub_pre_tx_done_hook = NULL;
    CHECK(motors_current_state().status == MOTORS_STATUS_ERROR, "power loss → ERROR");
    CHECK(motors_current_state().position == MOTORS_REFERENCE_POSITION,
          "reference not corrupted by the obsolete batch");
    /* Recovery happens once the obsolete RMT work has settled. */
    motors_update_power(true);
    CHECK(motors_current_state().position == MOTORS_REFERENCE_POSITION, "reference re-declared");
    CHECK(motors_current_state().counter_valid == true, "counter valid after recover");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY, "recovered to READY");
}

/* Scenario B: a MOVE must not be accepted or emit pulses once the focuser is
 * being disabled (the disable now admits DISABLED before releasing torque). */
static void test_disable_blocks_move(void) {
    int64_t pos = -1;
    reset_motors();
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK,
          "move reserved");
    CHECK(motors_current_state().status == MOTORS_STATUS_QUEUED, "axis QUEUED");
    motors_set_enabled(false);
    CHECK(motors_current_state().status == MOTORS_STATUS_DISABLED, "axis disabled");
    stub_pulses = 0;
    CHECK(motors_motion_process_one() == false, "no command to process (queue cleared)");
    CHECK(stub_pulses == 0, "no pulses emitted while disabled");
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_ERR_DISABLED,
          "a new MOVE is rejected while disabled");
    motors_set_enabled(true);
}

/* Result captured from an injected MOVE so a test can assert it. */
static MotorResultCode g_injected_move_result;

/* A MOVE injected from the EN-HIGH hook (during the GPIO disable). */
static void inject_move(void) {
    int64_t pos = -1;
    g_injected_move_result = motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos);
}

/* Scenario: a MOVE injected when the EN pin is driven HIGH (during disable) must
 * be rejected, and the EN pin must stay consistent with the status. */
static void test_enable_disable_pin(void) {
    int64_t pos = -1;
    reset_motors();
    stub_en_pin = 0;
    g_injected_move_result = MOTOR_OK;
    stub_pulses = 0;
    stub_en_high_hook = inject_move;
    motors_set_enabled(false);
    stub_en_high_hook = NULL;
    CHECK(stub_en_pin == 1, "EN driven HIGH on disable");
    CHECK(motors_current_state().status == MOTORS_STATUS_DISABLED, "axis DISABLED");
    CHECK(g_injected_move_result == MOTOR_ERR_DISABLED, "MOVE injected during disable is rejected with DISABLED");
    CHECK(stub_pulses == 0, "no STEP pulses emitted while disabled");
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_ERR_DISABLED,
          "a MOVE is rejected while disabled");
    motors_set_enabled(true);
    CHECK(stub_en_pin == 0, "EN driven LOW on enable");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY, "axis READY");
}

/* A MOVE injected inside xQueueReset during a real motors_stop() from READY. */
static void inject_move_into_stop(void) {
    int64_t pos = -1;
    g_injected_move_result = motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos);
}

/* Scenario: a MOVE injected during a real motors_stop() (from READY) must be
 * rejected, and the STOP must complete leaving the axis READY with an empty
 * queue. */
static void test_stop_from_ready_blocks_move(void) {
    reset_motors();
    g_injected_move_result = MOTOR_OK;
    stub_queue_reset_hook = inject_move_into_stop;
    MotorResultCode stop_r = motors_stop();
    stub_queue_reset_hook = NULL;
    CHECK(stop_r == MOTOR_OK, "STOP returns OK");
    CHECK(g_injected_move_result == MOTOR_ERR_BUSY, "injected MOVE is rejected with BUSY");
    CHECK(motors_current_state().status == MOTORS_STATUS_READY, "final status READY");
    CHECK(stub_queue_count(motion_cmd_queue) == 0, "queue empty");
}

/* A latched hardware fault must block normal recovery. This test runs LAST
 * because it latches the fault (cleared only by reboot). */
static void test_latched_fault_blocks_recovery(void) {
    reset_motors();
    motors_update_power(false);     /* power loss → ERROR (recoverable) */
    motors_enter_hardware_fault();  /* latched hardware fault */
    motors_update_power(true);      /* power return → recovery must not happen */
    CHECK(motors_current_state().status == MOTORS_STATUS_ERROR,
          "latched fault blocks recovery");
    CHECK(motors_has_hardware_fault() == true, "hardware fault remains latched");
}

/* A control mutex creation failure must be detected and not silently ignored. */
static void test_control_init_failure(void) {
    stub_mutex_create_fail = true;
    CHECK(motors_control_init() == ESP_ERR_NO_MEM, "mutex creation failure is detected");
    stub_mutex_create_fail = false;
    CHECK(motors_control_init() == ESP_OK, "mutex creation succeeds after clearing the failure");
}

/* A stuck RMT peripheral (no done callback) must disable the channel so the
 * caller's stack buffer is no longer referenced by a pending transaction. This
 * test latches a hardware fault, so it runs last. */
static void test_rmt_timeout_disables_channel(void) {
    int64_t pos = -1;
    reset_motors();
    stub_rmt_disabled = false;
    stub_rmt_skip_done = true;
    CHECK(motors_move_by(8, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK, "move accepted");
    CHECK(motors_motion_process_one() == true, "command processed");
    CHECK(stub_rmt_disabled == true, "RMT channel disabled on timeout");
    CHECK(motors_current_state().status == MOTORS_STATUS_ERROR, "hardware fault on timeout");
}

/* Public operations (ENABLE/DISABLE/MOVE/STOP) must be safe after a hardware
 * fault (as from a partial motors_init failure). Latches a fault, so runs last. */
static void test_partial_init_failure_safe(void) {
    int64_t pos = -1;
    reset_motors();
    motors_enter_hardware_fault();
    motors_set_enabled(true);
    motors_set_enabled(false);
    CHECK(motors_current_state().status == MOTORS_STATUS_ERROR, "axis stays ERROR after init failure");
    CHECK(motors_move_by(10, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_ERR_HARDWARE_ERROR,
          "MOVE rejected after init failure");
    CHECK(motors_stop() == MOTOR_ERR_HARDWARE_ERROR, "STOP rejected after init failure");
}

/* A GPIO init failure must not leave the public operations driving unconfigured
 * pins (the s_hw_ready guard). */
static void test_gpio_init_failure(void) {
    motors_hw_reset_ready_for_test();
    stub_gpio_config_fail = true;
    CHECK(motors_hw_init() == ESP_FAIL, "gpio init failure is detected");
    stub_gpio_config_fail = false;
    stub_gpio_level_writes = 0;
    motors_hw_set_enabled(true);
    motors_hw_set_direction(MOTOR_DIRECTION_POSITIVE);
    CHECK(stub_gpio_level_writes == 0, "unconfigured GPIO is not driven");
    CHECK(motors_hw_init() == ESP_OK, "gpio init succeeds after clearing the failure");
    CHECK(stub_en_pin == 0, "initial EN is driven low (enabled) after init");
}

/* A rmt_disable failure must still take the timeout path (hardware fault). */
static void test_rmt_disable_failure(void) {
    int64_t pos = -1;
    reset_motors();
    stub_rmt_disable_fail = true;
    stub_rmt_skip_done = true;
    CHECK(motors_move_by(8, MOTORS_REFERENCE_POSITION, true, &pos) == MOTOR_OK, "move accepted");
    CHECK(motors_motion_process_one() == true, "command processed");
    stub_rmt_disable_fail = false;
    CHECK(motors_current_state().status == MOTORS_STATUS_ERROR, "hardware fault even if rmt_disable fails");
}

int main(void) {
    if (motors_init() != ESP_OK) {
        printf("FATAL: motors_init failed\n");
        return 1;
    }

    run_test("control_init_failure", test_control_init_failure);
    run_test("gpio_init_failure", test_gpio_init_failure);
    run_test("expected_counter", test_expected_counter);
    run_test("zero_delta", test_zero_delta);
    run_test("valid_move", test_valid_move);
    run_test("stop_race_stale_command", test_stop_race_stale_command);
    run_test("stale_then_valid", test_stale_then_valid);
    run_test("disable", test_disable);
    run_test("reference_redeclaration", test_reference_redeclaration);
    run_test("power_loss_and_return", test_power_loss_and_return);
    run_test("limit", test_limit);
    run_test("failed_queue_insertion", test_failed_queue_insertion);
    run_test("disable_race", test_disable_race);
    run_test("power_loss_race", test_power_loss_race);
    run_test("cancellation_before_moving", test_cancellation_before_moving);
    run_test("stale_while_newer_reservation", test_stale_while_newer_reservation);
    run_test("enqueue_failure_after_cancel", test_enqueue_failure_after_cancel);
    run_test("error_precedence", test_error_precedence);
    run_test("cancellation_during_motion", test_cancellation_during_motion);
    run_test("overflow", test_overflow);
    run_test("disable_race_queued", test_disable_race_queued);
    run_test("reference_corruption", test_reference_corruption);
    run_test("disable_blocks_move", test_disable_blocks_move);
    run_test("enable_disable_pin", test_enable_disable_pin);
    run_test("stop_from_ready_blocks_move", test_stop_from_ready_blocks_move);
    run_test("latched_fault_blocks_recovery", test_latched_fault_blocks_recovery);
    run_test("rmt_timeout_disables_channel", test_rmt_timeout_disables_channel);
    run_test("rmt_disable_failure", test_rmt_disable_failure);
    run_test("partial_init_failure_safe", test_partial_init_failure_safe);

    if (failures == 0) {
        printf("ALL TESTS PASSED\n");
        return 0;
    }
    printf("%d FAILURES\n", failures);
    return 1;
}
