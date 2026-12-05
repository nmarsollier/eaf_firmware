#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "motors.h"
#include "tmc.h"

#include "proto_csv.h"
#include "proto_line.h"

/* Firmware build version reported by the handshake. */
#define EAF_FIRMWARE_VERSION "0.1.0"

/* Response buffer: a full line plus the terminating NUL (LF is appended on
 * send, CR is never emitted). */
#define PROTO_RESPONSE_BUF_SIZE (PROTO_MAX_LINE + 1)

/* ── Explicit wire-identifier mappings (§7) ────────────────────────
 *
 * The internal enums do not share the wire values, and the wire catalog is
 * fixed, so these mappings translate each internal value into its stable wire
 * code. */

static inline int proto_state_wire(MotorsStatus s) {
    switch (s) {
    case MOTORS_STATUS_READY:    return 0;
    case MOTORS_STATUS_QUEUED:
    case MOTORS_STATUS_MOVING:
    case MOTORS_STATUS_STOPPING: return 1; /* busy */
    case MOTORS_STATUS_DISABLED: return 2;
    case MOTORS_STATUS_ERROR:    return 3;
    default:                     return 3;
    }
}

/* Map an internal motors result to its stable wire result code (§6). */
static inline uint8_t proto_motor_result_code(MotorResultCode r) {
    switch (r) {
    case MOTOR_OK:                  return PROTO_RESULT_OK;
    case MOTOR_ERR_HARDWARE_ERROR:  return PROTO_RESULT_ERROR_STATE;
    case MOTOR_ERR_BUSY:            return PROTO_RESULT_BUSY;
    case MOTOR_ERR_DISABLED:        return PROTO_RESULT_DISABLED;
    case MOTOR_ERR_LIMIT:           return PROTO_RESULT_OUT_OF_RANGE;
    case MOTOR_ERR_COUNTER_CHANGED: return PROTO_RESULT_COUNTER_CHANGED;
    default:                        return PROTO_RESULT_ERROR_STATE;
    }
}

/* ── Session / identity (proto_session.c) ───────────────────────── */

void proto_session_init(void);
uint32_t proto_boot_id(void);
bool proto_session_handshake_done(void);
void proto_session_mark_handshake(void);
/* Revoke protocol authorization (a failed/incompatible handshake) without
 * touching the idempotency cache. */
void proto_session_invalidate(void);
/* Full session teardown — revoke authorization and clear the idempotency cache.
 * RX-task-owned: invoked from the connection callback in the RX task. */
void proto_session_reset(void);

/* ── Idempotency (proto_session.c) ──────────────────────────────── */

typedef enum {
    PROTO_IDEM_MISS = 0,   /* not seen — execute */
    PROTO_IDEM_REPLAY,     /* seen with same cmd+args — replay recorded result */
    PROTO_IDEM_COLLISION,  /* seen with different cmd+args — reject */
} proto_idem_result_t;

proto_idem_result_t proto_action_lookup(uint32_t id, uint8_t cmd,
                                        const int64_t *args, uint8_t nargs,
                                        uint8_t *result_out);
void proto_action_record(uint32_t id, uint8_t cmd,
                         const int64_t *args, uint8_t nargs, uint8_t result);
/* True when `id` is cached under a different command — a collision that must be
 * rejected regardless of which command carries it. */
bool proto_id_collides(uint32_t id, uint8_t cmd);

/* ── Operation lifecycle (proto_operation.c) ────────────────────── */

typedef enum {
    PROTO_OP_IDLE = 0,
    PROTO_OP_RUNNING = 1,
    PROTO_OP_COMPLETED = 2,
    PROTO_OP_CANCELLED = 3,
    PROTO_OP_FAILED = 4,
} ProtoOpStatus;

void proto_operation_start(int64_t target_counter);
void proto_operation_cancel(void);
void proto_operation_poll(void);
ProtoOpStatus proto_operation_status(void);
/* Clear the tracked operation (back to idle). Device-lifecycle reset — not
 * part of session teardown, because physical motion outlives a disconnect. */
void proto_operation_reset(void);

/* ── Framing (proto_frame.c) ────────────────────────────────────── */

/* Feed a received chunk, tagged with the connection generation captured when
 * the chunk was read (from usb_cdc). */
void proto_feed(const uint8_t *data, size_t len, uint32_t generation);
void proto_frame_reset(void);
void proto_send_line(const char *line);

/* True while the in-flight dispatch still belongs to the connection it was read
 * from (false once the connection generation has advanced mid-handler). */
bool proto_dispatch_current(void);

/* Emit a response carrying only the result code: "<cmd>,<id>,<result>". */
void proto_send_result(uint32_t cmd, uint32_t id, uint8_t result);

/* Finalize a response writer: send its line, or log an over-long refusal. */
void proto_send_writer(proto_csv_writer_t *w);

/* ── Dispatch (proto_dispatch.c) ────────────────────────────────── */

void proto_dispatch_line(const char *line);
/* A line that failed framing: recover cmd/id for correlation, or answer the
 * uncorrelated sentinel.  Never routes to a handler. */
void proto_dispatch_malformed(const char *line);
/* Revoke authorization when an idle-timeout-abandoned prefix identifies a
 * malformed HANDSHAKE (§6.1). Emits no response. */
void proto_dispatch_abandon(const char *prefix, size_t len);
void proto_handle_handshake(uint32_t id, const proto_csv_field_t *fields, int n);

/* ── Handlers ───────────────────────────────────────────────────── */

void proto_handle_capabilities(uint32_t id, const proto_csv_field_t *fields, int n);
void proto_handle_state(uint32_t id, const proto_csv_field_t *fields, int n);
void proto_handle_stop(uint32_t id, const proto_csv_field_t *fields, int n);
void proto_handle_move(uint32_t id, const proto_csv_field_t *fields, int n);
void proto_handle_reset(uint32_t id, const proto_csv_field_t *fields, int n);
void proto_handle_enable(uint32_t id, const proto_csv_field_t *fields, int n);
void proto_handle_bootloader(uint32_t id, const proto_csv_field_t *fields, int n);
