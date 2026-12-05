/* Proto — proto_operation.c — last-operation lifecycle (op_status).
 *
 * A finite operation (a focuser move) advances idle → running → completed (or
 * cancelled on stop/disable, failed on a hardware fault).  The STATE handler
 * reports the last lifecycle so the host can reconcile after a disconnect.
 * s_op is shared between the request (RX) task and the runtime loop, so every
 * access is serialised by s_op_lock.
 */
#include "proto_internal.h"

#include "freertos/FreeRTOS.h"

static ProtoOpStatus s_op_status = PROTO_OP_IDLE;
static int64_t s_target_counter;
static portMUX_TYPE s_op_lock = portMUX_INITIALIZER_UNLOCKED;

void proto_operation_start(int64_t target_counter) {
    portENTER_CRITICAL(&s_op_lock);
    s_op_status = PROTO_OP_RUNNING;
    s_target_counter = target_counter;
    portEXIT_CRITICAL(&s_op_lock);
}

void proto_operation_cancel(void) {
    portENTER_CRITICAL(&s_op_lock);
    if (s_op_status == PROTO_OP_RUNNING) {
        s_op_status = PROTO_OP_CANCELLED;
    }
    portEXIT_CRITICAL(&s_op_lock);
}

/* Advance a running operation to its terminal state once the motor stops:
 * completed only if it reached the target, failed on a hardware fault, and
 * cancelled otherwise (e.g. the focuser was disabled mid-move). */
void proto_operation_poll(void) {
    portENTER_CRITICAL(&s_op_lock);
    if (s_op_status != PROTO_OP_RUNNING) {
        portEXIT_CRITICAL(&s_op_lock);
        return;
    }
    MotorsState ms = motors_current_state();
    if (motors_status_is_busy(ms.status)) {
        portEXIT_CRITICAL(&s_op_lock);
        return;
    }
    if (motors_status_is_error(ms.status)) {
        s_op_status = PROTO_OP_FAILED;
    } else if (ms.position == s_target_counter) {
        s_op_status = PROTO_OP_COMPLETED;
    } else {
        s_op_status = PROTO_OP_CANCELLED;
    }
    portEXIT_CRITICAL(&s_op_lock);
}

ProtoOpStatus proto_operation_status(void) {
    ProtoOpStatus status;
    portENTER_CRITICAL(&s_op_lock);
    status = s_op_status;
    portEXIT_CRITICAL(&s_op_lock);
    return status;
}

void proto_operation_reset(void) {
    portENTER_CRITICAL(&s_op_lock);
    s_op_status = PROTO_OP_IDLE;
    s_target_counter = 0;
    portEXIT_CRITICAL(&s_op_lock);
}

void proto_poll(void) {
    proto_operation_poll();
}
