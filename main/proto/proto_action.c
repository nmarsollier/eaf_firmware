/* Proto — proto_action.c — STOP, MOVE, RESET, BOOTLOADER and ENABLE.
 *
 * The five write commands share the bounded idempotency ring: a retried
 * (id, cmd, args) replays the original result instead of re-executing, and a
 * reused id with a different command or arguments is rejected.  RESET and
 * BOOTLOADER still record so a retry does not double-reboot.
 */
#include "proto_internal.h"

#include <stdint.h>

#include "esp_system.h"
#include "esp_timer.h"
#include "usb_cdc.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/soc.h"

/* ── idempotency helpers ─────────────────────────────────────────── */

/* Returns true when the caller should execute; on replay/collision it emits the
 * response and returns false. */
static bool proto_action_admit(uint32_t cmd, uint32_t id,
                               const int64_t *args, uint8_t nargs) {
    uint8_t recorded = 0;
    proto_idem_result_t r = proto_action_lookup(id, (uint8_t) cmd, args, nargs,
                                                &recorded);
    if (r == PROTO_IDEM_REPLAY) {
        proto_send_result(cmd, id, recorded);
        return false;
    }
    if (r == PROTO_IDEM_COLLISION) {
        proto_send_result(cmd, id, PROTO_RESULT_INVALID_REQUEST);
        return false;
    }
    return true;
}

static void proto_action_finish(uint32_t cmd, uint32_t id,
                                const int64_t *args, uint8_t nargs,
                                uint8_t result) {
    proto_action_record(id, (uint8_t) cmd, args, nargs, result);
    proto_send_result(cmd, id, result);
}

/* ── delayed reboot / bootloader ─────────────────────────────────── */

/* Delayed reboot: the handler returns and the response is flushed before this
 * fires ~200 ms later. */
static void proto_reset_restart(void *arg) {
    (void) arg;
    esp_restart();
}

/* Delayed reboot into ROM download mode (button-less flashing). */
static void proto_bootloader_restart(void *arg) {
    (void) arg;
    if (usb_cdc_prepare_download() != ESP_OK) {
        return;
    }
    REG_SET_BIT(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
    esp_restart();
}

/* Arm a one-shot timer; answer OK only once it is armed, INTERNAL on a
 * create/start failure. */
static uint8_t proto_arm_timer(const char *name, void (*callback)(void *)) {
    esp_timer_handle_t timer = NULL;
    esp_timer_create_args_t args = {
        .callback = callback,
        .name = name,
    };
    esp_err_t err = esp_timer_create(&args, &timer);
    if (err == ESP_OK) {
        err = esp_timer_start_once(timer, 200 * 1000);
        if (err != ESP_OK) {
            esp_timer_delete(timer);
        }
    }
    return err == ESP_OK ? PROTO_RESULT_OK : PROTO_RESULT_INTERNAL;
}

/* ── STOP ────────────────────────────────────────────────────────── */

void proto_handle_stop(uint32_t id, const proto_csv_field_t *fields, int n) {
    (void) fields;
    if (n != 2) {
        proto_send_result(PROTO_CMD_STOP, id, PROTO_RESULT_INVALID_REQUEST);
        return;
    }

    int64_t args[2] = {0};
    if (!proto_action_admit(PROTO_CMD_STOP, id, args, 0)) {
        return;
    }

    MotorResultCode r = motors_stop();
    uint8_t result = proto_motor_result_code(r);
    proto_action_finish(PROTO_CMD_STOP, id, args, 0, result);

    if (r == MOTOR_OK) {
        proto_operation_cancel();
    }
}

/* ── MOVE ────────────────────────────────────────────────────────── */

void proto_handle_move(uint32_t id, const proto_csv_field_t *fields, int n) {
    if (n != 4) {
        proto_send_result(PROTO_CMD_MOVE, id, PROTO_RESULT_INVALID_REQUEST);
        return;
    }

    int64_t delta = 0;
    int64_t expected = 0;
    if (!proto_csv_field_i64(&fields[2], &delta)
        || !proto_csv_field_i64(&fields[3], &expected)) {
        proto_send_result(PROTO_CMD_MOVE, id, PROTO_RESULT_INVALID_REQUEST);
        return;
    }

    int64_t args[2] = { delta, expected };
    /* Cache admission before range validation: a cached id re-sent with
     * different (even out-of-range) args answers INVALID_REQUEST. */
    if (!proto_action_admit(PROTO_CMD_MOVE, id, args, 2)) {
        return;
    }

    /* The motion task counts a single move in uint32 steps; reject a delta whose
     * magnitude does not fit (INT64_MIN parses but exceeds this bound). */
    if (delta > (int64_t) UINT32_MAX || delta < -(int64_t) UINT32_MAX) {
        proto_send_result(PROTO_CMD_MOVE, id, PROTO_RESULT_OUT_OF_RANGE);
        return;
    }

    int64_t position = 0;
    MotorResultCode r = motors_move_by(delta, expected, true, &position);
    uint8_t result = proto_motor_result_code(r);
    proto_action_finish(PROTO_CMD_MOVE, id, args, 2, result);

    if (result == PROTO_RESULT_OK && delta != 0) {
        proto_operation_start(position + delta);
    }
}

/* ── RESET ───────────────────────────────────────────────────────── */

void proto_handle_reset(uint32_t id, const proto_csv_field_t *fields, int n) {
    (void) fields;
    if (n != 2) {
        proto_send_result(PROTO_CMD_RESET, id, PROTO_RESULT_INVALID_REQUEST);
        return;
    }
    int64_t args[2] = {0};
    if (!proto_action_admit(PROTO_CMD_RESET, id, args, 0)) {
        return;
    }
    proto_action_finish(PROTO_CMD_RESET, id, args, 0,
                        proto_arm_timer("proto_reset", proto_reset_restart));
}

/* ── BOOTLOADER ──────────────────────────────────────────────────── */

void proto_handle_bootloader(uint32_t id, const proto_csv_field_t *fields, int n) {
    (void) fields;
    if (n != 2) {
        proto_send_result(PROTO_CMD_BOOTLOADER, id, PROTO_RESULT_INVALID_REQUEST);
        return;
    }
    int64_t args[2] = {0};
    if (!proto_action_admit(PROTO_CMD_BOOTLOADER, id, args, 0)) {
        return;
    }
    proto_action_finish(PROTO_CMD_BOOTLOADER, id, args, 0,
                        proto_arm_timer("proto_bootloader", proto_bootloader_restart));
}

/* ── ENABLE ──────────────────────────────────────────────────────── */

void proto_handle_enable(uint32_t id, const proto_csv_field_t *fields, int n) {
    if (n != 3) {
        proto_send_result(PROTO_CMD_ENABLE, id, PROTO_RESULT_INVALID_REQUEST);
        return;
    }

    bool enabled = false;
    if (!proto_csv_field_bool(&fields[2], &enabled)) {
        proto_send_result(PROTO_CMD_ENABLE, id, PROTO_RESULT_INVALID_REQUEST);
        return;
    }

    int64_t args[2] = { enabled ? 1 : 0 };
    if (!proto_action_admit(PROTO_CMD_ENABLE, id, args, 1)) {
        return;
    }

    /* `result=0` means the intent was accepted (the flag and EN pin were set),
     * not that the driver is physically enabled or a fault recovered. When the
     * motor control path cannot even accept the intent (control mutex
     * unavailable) the command reports ERROR_STATE instead of a false success. */
    MotorResultCode r = motors_set_enabled(enabled);
    proto_action_finish(PROTO_CMD_ENABLE, id, args, 1, proto_motor_result_code(r));
}
