/* Motors - motors_motion_task.c
 *
 * Purpose: FreeRTOS motion task — consumes MotionCommands from the queue
 * and drives the focuser position via RMT step pulses with a trapezoidal
 * acceleration ramp (accelerate → cruise → decelerate).
 *
 * The motion task is the sole writer of motors_state.position. It drives the
 * QUEUED→MOVING and MOVING→READY status transitions through motors_transition.c
 * (the single owner of status).
 */
#include "motors_internal.h"

#include "esp_log.h"
#include "freertos/task.h"

static const char *TAG = "MOTORS_MOTION_TASK";

#ifdef MOTORS_TEST_HOOK
/* Test-only hook (host build): fired between the reservation check and the
 * QUEUED→MOVING transition, to exercise the cancellation race. */
void (*motors_test_hook_before_moving)(void) = NULL;

/* Test-only hook (host build): fired once, after the first emitted batch, to
 * exercise a cancellation that lands mid-motion. */
void (*motors_test_hook_mid_motion)(void) = NULL;
#endif

#define MOTION_TASK_STACK_BYTES 4096  /* xTaskCreatePinnedToCore stack is in bytes */
#define MOTION_TASK_PRIORITY    23

/* Steps per batch during the ramp — small batches keep the frequency ramp
 * smooth without hammering RMT. */
#define RAMP_BATCH 8U

/* ── Ramp helpers ──────────────────────────────────────────── */

/* Number of steps to accelerate from start to max speed. */
static uint32_t accel_step_count(void) {
    uint32_t num = MOTORS_MAX_SPEED_HZ * MOTORS_MAX_SPEED_HZ
                 - MOTORS_START_SPEED_HZ * MOTORS_START_SPEED_HZ;
    uint32_t den = 2U * MOTORS_ACCEL_HZ;
    return num / den;
}

/* Step period (RMT ticks) for a given step rate. */
static uint32_t speed_to_period_ticks(uint32_t speed_hz) {
    return (RMT_RESOLUTION_HZ + speed_hz / 2) / speed_hz;
}

/* Frequency at step `i` of an `n`-step accelerating ramp (linear in freq). */
static uint32_t ramp_speed_up(uint32_t i, uint32_t n) {
    if (n <= 1) return MOTORS_START_SPEED_HZ;
    return MOTORS_START_SPEED_HZ
         + (MOTORS_MAX_SPEED_HZ - MOTORS_START_SPEED_HZ) * i / (n - 1);
}

/* Frequency at step `i` of an `n`-step decelerating ramp (linear in freq). */
static uint32_t ramp_speed_down(uint32_t i, uint32_t n) {
    if (n <= 1) return MOTORS_START_SPEED_HZ;
    return MOTORS_MAX_SPEED_HZ
         - (MOTORS_MAX_SPEED_HZ - MOTORS_START_SPEED_HZ) * i / (n - 1);
}

/* ── State helpers ─────────────────────────────────────────── */

static int64_t read_position(void) {
    int64_t pos;
    portENTER_CRITICAL(&motors_state_lock);
    pos = motors_state.position;
    portEXIT_CRITICAL(&motors_state_lock);
    return pos;
}

static void add_position(int64_t delta, uint32_t epoch) {
    portENTER_CRITICAL(&motors_state_lock);
    /* Account physically emitted steps only while the reference is still the
     * one this batch was reserved against: counter_valid covers a power loss,
     * and the reference epoch covers a recover/reference redeclaration that
     * landed while the RMT transmission was pending. A normal STOP keeps both,
     * so its partial steps are still accounted. */
    if (motors_state.counter_valid && motors_reference_epoch == epoch) {
        motors_state.position += delta;
    }
    portEXIT_CRITICAL(&motors_state_lock);
}

/* ── Step emission ─────────────────────────────────────────── */

/*
 * Emit `count` steps at a uniform `period_ticks`, in RMT batches of up to
 * RMT_MEM_BLOCK_SYMBOLS. Returns false if a STOP landed mid-emission.
 */
static bool emit_steps(uint32_t period_ticks, uint32_t count,
                       MotorDirection dir, uint32_t generation,
                       uint32_t reference_epoch)
{
    /* Motion-task-owned static buffer: it never expires, so a latched RMT
     * failure cannot leave a dead caller buffer referenced by the driver. The
     * motion task is the sole user, so no concurrent access. */
    static rmt_symbol_word_t symbols[RMT_MEM_BLOCK_SYMBOLS];
    int64_t sign = (dir == MOTOR_DIRECTION_POSITIVE) ? 1 : -1;

    while (count > 0) {
        if (generation != motors_generation_get()) {
            return false;  /* aborted by a STOP */
        }

        uint32_t n = count < RMT_MEM_BLOCK_SYMBOLS ? count : RMT_MEM_BLOCK_SYMBOLS;
        uint32_t encoded = motors_rmt_encode_steps(symbols, RMT_MEM_BLOCK_SYMBOLS,
                                                   period_ticks, n);
        if (motors_rmt_transmit(symbols, encoded) != ESP_OK) {
            ESP_LOGE(TAG, "RMT transmit failed — hardware fault");
            motors_enter_hardware_fault();
            return false;
        }

        add_position(sign * (int64_t) n, reference_epoch);
        count -= n;

#ifdef MOTORS_TEST_HOOK
        if (motors_test_hook_mid_motion != NULL) {
            void (*hook)(void) = motors_test_hook_mid_motion;
            motors_test_hook_mid_motion = NULL;  /* fire once */
            hook();
        }
#endif
    }
    return true;
}

/* ── Move execution ────────────────────────────────────────── */

static void run_move(int64_t target, uint32_t generation, uint32_t reference_epoch)
{
    if (generation != motors_generation_get()) {
        return;  /* aborted before the move started */
    }

    int64_t distance = target - read_position();
    if (distance == 0) {
        return;
    }
    if (distance > (int64_t) UINT32_MAX || distance < -(int64_t) UINT32_MAX) {
        ESP_LOGE(TAG, "move distance %lld out of range", (long long) distance);
        motors_enter_hardware_fault();
        return;
    }

    MotorDirection dir = distance > 0 ? MOTOR_DIRECTION_POSITIVE : MOTOR_DIRECTION_NEGATIVE;
    uint32_t steps = (uint32_t)(distance > 0 ? distance : -distance);

    motors_hw_set_direction(dir);

#ifdef MOTORS_TEST_HOOK
    if (motors_test_hook_before_moving != NULL) {
        motors_test_hook_before_moving();
    }
#endif

    /* The QUEUED→MOVING transition is conditional on the reservation generation
     * and current state: a stale command must never overwrite ERROR/DISABLED or
     * a newer reservation. */
    if (!motors_transition_moving(generation)) {
        return;  /* a STOP/error/disable intervened — emit nothing */
    }

    uint32_t n_accel = accel_step_count();
    if (steps < 2 * n_accel) {
        n_accel = steps / 2;  /* triangular profile — no cruise */
    }

    /* Accelerate. */
    for (uint32_t done = 0; done < n_accel; done += RAMP_BATCH) {
        uint32_t n = n_accel - done < RAMP_BATCH ? n_accel - done : RAMP_BATCH;
        uint32_t speed = ramp_speed_up(done + n / 2, n_accel);
        if (!emit_steps(speed_to_period_ticks(speed), n, dir, generation, reference_epoch)) {
            return;
        }
    }

    /* Cruise. */
    uint32_t cruise = steps - 2 * n_accel;
    if (!emit_steps(speed_to_period_ticks(MOTORS_MAX_SPEED_HZ), cruise, dir, generation, reference_epoch)) {
        return;
    }

    /* Decelerate. */
    for (uint32_t done = 0; done < n_accel; done += RAMP_BATCH) {
        uint32_t n = n_accel - done < RAMP_BATCH ? n_accel - done : RAMP_BATCH;
        uint32_t speed = ramp_speed_down(done + n / 2, n_accel);
        if (!emit_steps(speed_to_period_ticks(speed), n, dir, generation, reference_epoch)) {
            return;
        }
    }
}

/* ── Task loop ─────────────────────────────────────────────── */

/* Process the next queued command: run it if its reservation is still current,
 * otherwise skip it, then release the reservation. `wait` selects a blocking
 * (motion task) or non-blocking (host test) dequeue. Shared by the real task and
 * the host test so both exercise the same production path. */
static bool motors_motion_process(TickType_t wait) {
    MotionCommand cmd;
    if (xQueueReceive(motion_cmd_queue, &cmd, wait) != pdTRUE) {
        return false;
    }

    /* Hold the idle token while a command is in flight, so a concurrent
     * motors_stop() blocks until this task settles and returns to READY. */
    xSemaphoreTake(motors_idle_sem, portMAX_DELAY);

    /* A command invalidated by a STOP/error that landed after it was reserved
     * is skipped without running. */
    if (cmd.generation == motors_generation_get()) {
        run_move(cmd.target_steps, cmd.generation, cmd.reference_epoch);
    }

    /* Release only this command's reservation: a move that completed, aborted
     * or was discarded returns to READY, but a newer reservation (a later
     * generation) is left untouched. A hardware fault (ERROR) is left
     * untouched. */
    motors_transition_release(cmd.generation);

    xSemaphoreGive(motors_idle_sem);
    return true;
}

static void motion_task(void *arg) {
    (void) arg;
    while (true) {
        (void) motors_motion_process(portMAX_DELAY);
    }
}

esp_err_t motors_motion_task_init(void) {
    if (xTaskCreatePinnedToCore(motion_task, "motors_motion",
                                MOTION_TASK_STACK_BYTES, NULL,
                                MOTION_TASK_PRIORITY, NULL, 1) != pdPASS) {
        ESP_LOGE(TAG, "failed to create motion task");
        return ESP_FAIL;
    }
    return ESP_OK;
}

#ifdef MOTORS_TEST_HOOK
/* Test-only (host build): process one queued command without blocking so a host
 * test can drive the motion task deterministically. Returns false when the
 * queue is empty. */
bool motors_motion_process_one(void) {
    return motors_motion_process(0);
}
#endif
