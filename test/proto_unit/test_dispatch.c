/*
 * PROTO01 dispatch unit tests — handshake, dispatch, idempotency, malformed
 * correlation, timeout recovery, response order and the complete literal
 * wire-contract for all eight EAF commands, over the real proto framing/
 * dispatch/session/handlers with the motors/tmc and ESP layers stubbed (see
 * stubs.c).  No hardware.
 */
#include <stdio.h>
#include <string.h>

#include "proto_internal.h"
#include "usb_cdc.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

extern int g_move_calls, g_stop_calls, g_enable_calls;
extern int g_timer_create_calls, g_timer_delete_calls, g_reset_calls;
extern const char *stub_response(void);
extern const char *stub_response_at(int i);
extern int stub_response_count(void);
extern void stub_response_clear(void);
extern void stub_set_time(int64_t us);
extern void stub_motors_reset(void);
extern void stub_motors_set_status(MotorsStatus st);
extern void stub_motors_set_move_result(MotorResultCode r);
extern void stub_motors_set_stop_result(MotorResultCode r);
extern void stub_motors_set_enable_result(MotorResultCode r);
extern void stub_ds18b20_set(bool valid, float temperature_c, bool fault);
extern void stub_timer_create_fail(bool fail);
extern void stub_timer_start_fail(bool fail);
extern void stub_timer_reset(void);
extern void stub_send_fail(bool fail);
extern void stub_conn_generation_bump(void);
extern void stub_conn_generation_reset(void);
#ifdef PROTO_TEST_HOOK
extern void (*proto_test_hook)(void);
#endif

/* Feed a full LF-terminated line through the framing + dispatch and return the
 * captured (latest) response. */
static const char *send(const char *line) {
    stub_response_clear();
    proto_feed((const uint8_t *) line, strlen(line), usb_cdc_connection_generation());
    return stub_response();
}

/* Feed raw bytes (possibly partial / multiple lines) with the current
 * connection generation. */
static void feed(const char *bytes, size_t len) {
    proto_feed((const uint8_t *) bytes, len, usb_cdc_connection_generation());
}

static void reset_session(void) {
    stub_motors_reset();      /* focuser back to ready@reference, results OK */
    stub_ds18b20_set(true, 20.5f, false);
    stub_timer_reset();
    stub_send_fail(false);
    stub_conn_generation_reset();
    proto_session_init();     /* boot: boot_id, handshake=false, op reset */
    proto_session_reset();    /* clear the idempotency ring */
    proto_frame_reset();      /* drop any half-received line */
    g_move_calls = g_stop_calls = g_enable_calls = 0;
    g_reset_calls = 0;
    stub_response_clear();
    stub_set_time(0);
}

/* ── handshake ──────────────────────────────────────────────────── */

static void test_handshake_compatible(void) {
    reset_session();
    CHECK(strcmp(send("0,1,3\n"), "0,1,0,3,1,eaf,0.1.0,3735928559\n") == 0);
    CHECK(proto_session_handshake_done());
}

static void test_handshake_incompatible(void) {
    reset_session();
    CHECK(strcmp(send("0,1,1\n"), "0,1,3,3\n") == 0);
    CHECK(!proto_session_handshake_done());
}

static void test_handshake_malformed(void) {
    reset_session();
    CHECK(strcmp(send("0,1\n"), "0,1,1\n") == 0);
    CHECK(!proto_session_handshake_done());
}

static void test_handshake_gate(void) {
    reset_session();
    CHECK(strcmp(send("2,1\n"), "2,1,2\n") == 0); /* HANDSHAKE_REQUIRED */
}

static void test_handshake_revoke(void) {
    reset_session();
    send("0,1,3\n");
    CHECK(proto_session_handshake_done());
    send("0,2,1\n");                       /* incompatible → revoke */
    CHECK(!proto_session_handshake_done());
    CHECK(strcmp(send("2,3\n"), "2,3,2\n") == 0);
}

static void test_handshake_malformed_id_revokes(void) {
    reset_session();
    send("0,1,3\n");
    CHECK(proto_session_handshake_done());
    send("0,abc\n");                       /* id unparseable → revoke */
    CHECK(!proto_session_handshake_done());
    CHECK(strcmp(send("2,3\n"), "2,3,2\n") == 0);
}

static void test_handshake_collision(void) {
    reset_session();
    send("0,1,3\n");
    send("17,5\n");                        /* RESET id=5 → recorded */
    CHECK(g_timer_create_calls == 1);
    /* HANDSHAKE reusing id=5 collides → rejected and revokes. */
    CHECK(strcmp(send("0,5,3\n"), "0,5,1\n") == 0);
    CHECK(!proto_session_handshake_done());
}

/* ── idempotency ────────────────────────────────────────────────── */

static void test_idempotency_replay(void) {
    reset_session();
    send("0,1,3\n");
    CHECK(strcmp(send("18,6,-320,100000\n"), "18,6,0\n") == 0);
    CHECK(g_move_calls == 1);
    CHECK(strcmp(send("18,6,-320,100000\n"), "18,6,0\n") == 0);
    CHECK(g_move_calls == 1);              /* not re-executed */
}

static void test_idempotency_collision(void) {
    reset_session();
    send("0,1,3\n");
    send("18,6,-320,100000\n");
    CHECK(g_move_calls == 1);
    CHECK(strcmp(send("18,6,-100,100000\n"), "18,6,1\n") == 0);
    CHECK(g_move_calls == 1);
}

static void test_reset_idempotency(void) {
    reset_session();
    send("0,1,3\n");
    CHECK(strcmp(send("17,2\n"), "17,2,0\n") == 0);
    CHECK(g_timer_create_calls == 1);
    CHECK(strcmp(send("17,2\n"), "17,2,0\n") == 0); /* replay */
    CHECK(g_timer_create_calls == 1);                /* not re-executed */
}

static void test_dispatch_collision_outside_cache(void) {
    reset_session();
    send("0,1,3\n");
    send("18,7,-320,100000\n");
    CHECK(g_move_calls == 1);
    CHECK(strcmp(send("2,7\n"), "2,7,1\n") == 0); /* read reusing cached id */
}

/* ── malformed payload / correlation ────────────────────────────── */

static void test_payload_field_errors(void) {
    reset_session();
    send("0,1,3\n");
    /* Empty payload field still correlates cmd/id. */
    CHECK(strcmp(send("18,2,-320,\n"), "18,2,1\n") == 0);
    CHECK(strcmp(send("21,2,\n"), "21,2,1\n") == 0);
}

static void test_field_array_overflow(void) {
    reset_session();
    send("0,1,3\n");
    /* More fields than PROTO_CSV_MAX_FIELDS: cmd/id still recovered. */
    CHECK(strcmp(send("18,2,-320,100000,1,2,3,4,5,6\n"), "18,2,1\n") == 0);
}

static void test_frame_bad_cr_correlation(void) {
    reset_session();
    /* The interrupted id field is not used for correlation. */
    CHECK(strcmp(send("1,2\rx\n"), "0,0,1\n") == 0);
    /* With a trailing comma the id is complete and correlation is preserved. */
    CHECK(strcmp(send("1,2,3\rx\n"), "1,2,1\n") == 0);
}

static void test_malformed_unrecoverable(void) {
    reset_session();
    CHECK(strcmp(send("abc,def\n"), "0,0,1\n") == 0);
}

/* ── timeout recovery ───────────────────────────────────────────── */

static void test_timeout_recovery(void) {
    reset_session();
    send("0,1,3\n");

    feed("1", 1);   /* partial "1" (cmd, no LF) */
    CHECK(g_timer_create_calls == 0);

    stub_set_time(2 * 1000 * 1000);
    stub_response_clear();
    /* The discarded continuation would complete a different command; it must
     * never be executed. */
    feed("7,2\n", 4);
    CHECK(g_timer_create_calls == 0);
    CHECK(stub_response_count() == 0);

    feed("17,3\n", 5);
    CHECK(g_timer_create_calls == 1);
    CHECK(strcmp(stub_response_at(0), "17,3,0\n") == 0);
}

/* An abandoned partial HANDSHAKE revokes authorization (§6.1). */
static void test_timeout_abandon_revokes_handshake(void) {
    reset_session();
    send("0,1,3\n");
    CHECK(proto_session_handshake_done());

    feed("0,", 2);  /* partial "0," (HANDSHAKE cmd) */
    stub_set_time(2 * 1000 * 1000);
    stub_response_clear();
    feed("9\n", 2);  /* discarded continuation */
    CHECK(stub_response_count() == 0);
    CHECK(!proto_session_handshake_done());
}

/* ── response count and order ───────────────────────────────────── */

static void test_response_order(void) {
    reset_session();
    const char *batch = "0,1,3\n10,2\n18,3,-320,100000\n";
    feed(batch, strlen(batch));
    CHECK(stub_response_count() == 3);
    CHECK(strcmp(stub_response_at(0), "0,1,0,3,1,eaf,0.1.0,3735928559\n") == 0);
    CHECK(strcmp(stub_response_at(1), "10,2,0\n") == 0);
    CHECK(strcmp(stub_response_at(2), "18,3,0\n") == 0);
}

/* ── rejection side effects ─────────────────────────────────────── */

static void test_rejection_side_effects(void) {
    reset_session();
    send("0,1,3\n");
    /* |delta| > UINT32_MAX is rejected before the motors reservation. */
    CHECK(strcmp(send("18,2,5000000000,100000\n"), "18,2,18\n") == 0);
    CHECK(g_move_calls == 0);
    /* INT64_MIN parses but its magnitude exceeds UINT32_MAX. */
    CHECK(strcmp(send("18,2,-9223372036854775808,100000\n"), "18,2,18\n") == 0);
    CHECK(g_move_calls == 0);
}

/* ── MOVE result mapping ────────────────────────────────────────── */

static void test_move_result_mapping(void) {
    reset_session();
    send("0,1,3\n");

    stub_motors_set_move_result(MOTOR_ERR_LIMIT);
    CHECK(strcmp(send("18,2,10,200000\n"), "18,2,18\n") == 0); /* soft limit */
    stub_motors_set_move_result(MOTOR_ERR_BUSY);
    CHECK(strcmp(send("18,3,10,100000\n"), "18,3,20\n") == 0);
    stub_motors_set_move_result(MOTOR_ERR_DISABLED);
    CHECK(strcmp(send("18,4,10,100000\n"), "18,4,30\n") == 0);
    stub_motors_set_move_result(MOTOR_ERR_HARDWARE_ERROR);
    CHECK(strcmp(send("18,5,10,100000\n"), "18,5,13\n") == 0);
    stub_motors_set_move_result(MOTOR_ERR_COUNTER_CHANGED);
    CHECK(strcmp(send("18,6,-320,99999\n"), "18,6,31\n") == 0);
}

/* ── STOP / ENABLE / timer failures ─────────────────────────────── */

static void test_stop_in_error(void) {
    reset_session();
    send("0,1,3\n");
    stub_motors_set_stop_result(MOTOR_ERR_HARDWARE_ERROR);
    CHECK(strcmp(send("10,2\n"), "10,2,13\n") == 0);
}

static void test_enable_exact_boolean(void) {
    reset_session();
    send("0,1,3\n");
    CHECK(strcmp(send("21,2,1\n"), "21,2,0\n") == 0);
    CHECK(strcmp(send("21,3,0\n"), "21,3,0\n") == 0);
    CHECK(g_enable_calls == 2);
    /* Exactly "0"/"1"; leading zeros and any other token are rejected. */
    CHECK(strcmp(send("21,4,00\n"), "21,4,1\n") == 0);
    CHECK(strcmp(send("21,5,01\n"), "21,5,1\n") == 0);
    CHECK(strcmp(send("21,6,2\n"), "21,6,1\n") == 0);
    CHECK(strcmp(send("21,7,\n"), "21,7,1\n") == 0);
    CHECK(g_enable_calls == 2);
}

static void test_enable_error(void) {
    reset_session();
    send("0,1,3\n");
    stub_motors_set_enable_result(MOTOR_ERR_HARDWARE_ERROR);
    CHECK(strcmp(send("21,2,1\n"), "21,2,13\n") == 0);
    CHECK(g_enable_calls == 1);
}

static void test_reset_timer_failure(void) {
    reset_session();
    send("0,1,3\n");
    stub_timer_create_fail(true);
    CHECK(strcmp(send("17,2\n"), "17,2,4\n") == 0);
    stub_timer_create_fail(false);
    stub_timer_start_fail(true);
    CHECK(strcmp(send("17,3\n"), "17,3,4\n") == 0);
    CHECK(g_timer_delete_calls == 1); /* start-fail deletes the timer */
}

static void test_bootloader_timer_failure(void) {
    reset_session();
    send("0,1,3\n");
    stub_timer_create_fail(true);
    CHECK(strcmp(send("22,2\n"), "22,2,4\n") == 0);
}

/* ── complete wire contract (success cases) ─────────────────────── */

typedef struct {
    const char *name;
    const char *request;
    const char *expected;
} wire_case_t;

static const wire_case_t k_wire_cases[] = {
    { "CAPABILITIES", "1,2\n",
      "1,2,0,EAF,575,16,1000,100000,100000,0,200000\n" },
    { "STATE", "2,2\n",
      "2,2,0,3735928559,0,100000,1,1,1,1,0,0,1,20.50,0\n" },
    { "STOP", "10,2\n", "10,2,0\n" },
    { "MOVE", "18,2,-320,100000\n", "18,2,0\n" },
    { "RESET", "17,2\n", "17,2,0\n" },
    { "ENABLE", "21,2,1\n", "21,2,0\n" },
    { "BOOTLOADER", "22,2\n", "22,2,0\n" },
};

static void test_wire_contract(void) {
    for (size_t i = 0; i < sizeof(k_wire_cases) / sizeof(k_wire_cases[0]); i++) {
        reset_session();
        feed("0,1,3\n", 6); /* handshake */
        const char *got = send(k_wire_cases[i].request);
        if (strcmp(got, k_wire_cases[i].expected) != 0) {
            printf("FAIL wire case %s:\n  got:  %s  want: %s",
                   k_wire_cases[i].name, got, k_wire_cases[i].expected);
            g_failures++;
        }
        g_checks++;
    }
}

/* ── cache precedence / eviction / rejected replay ──────────────── */

static void test_cache_precedence_over_range(void) {
    reset_session();
    send("0,1,3\n");
    send("18,6,-320,100000\n");
    CHECK(g_move_calls == 1);
    /* A cached id re-sent with different (out-of-range) args answers the
     * collision (INVALID_REQUEST), not the range error (OUT_OF_RANGE). */
    CHECK(strcmp(send("18,6,5000000000,100000\n"), "18,6,1\n") == 0);
    CHECK(g_move_calls == 1);
}

static void test_cache_eviction(void) {
    reset_session();
    send("0,1,3\n");
    for (int i = 1; i <= 8; i++) {
        char line[32];
        char want[32];
        snprintf(line, sizeof(line), "21,%d,1\n", i);
        snprintf(want, sizeof(want), "21,%d,0\n", i);
        CHECK(strcmp(send(line), want) == 0);
    }
    CHECK(g_enable_calls == 8);
    /* The 9th id evicts the oldest (id=1) from the eight-entry ring. */
    CHECK(strcmp(send("21,9,1\n"), "21,9,0\n") == 0);
    CHECK(g_enable_calls == 9);
    /* Re-sending id=1 re-executes (it was evicted), not a replay. */
    CHECK(strcmp(send("21,1,1\n"), "21,1,0\n") == 0);
    CHECK(g_enable_calls == 10);
}

static void test_rejected_action_replay(void) {
    reset_session();
    send("0,1,3\n");
    stub_motors_set_move_result(MOTOR_ERR_BUSY);
    CHECK(strcmp(send("18,6,-320,100000\n"), "18,6,20\n") == 0);
    CHECK(g_move_calls == 1);
    stub_motors_set_move_result(MOTOR_OK);
    /* The rejection is cached; a retry replays it without re-executing. */
    CHECK(strcmp(send("18,6,-320,100000\n"), "18,6,20\n") == 0);
    CHECK(g_move_calls == 1);
}

/* ── session concurrency / lifecycle ────────────────────────────── */

/* Begin a dispatch at the current connection generation, then advance the
 * generation as a disconnect would. */
static void dispatch_then_disconnect(void) {
    proto_feed((const uint8_t *) "", 0, usb_cdc_connection_generation());
    stub_conn_generation_bump();
}

static void test_teardown_mid_handler(void) {
    reset_session();
    send("0,1,3\n");

    /* The connection drops (generation advances) after the dispatch begins but
     * before the handler records/sends; both must be dropped. */
    dispatch_then_disconnect();

    stub_response_clear();
    int64_t args[2] = { -320, 100000 };
    proto_action_record(6, PROTO_CMD_MOVE, args, 2, PROTO_RESULT_OK);
    proto_send_result(PROTO_CMD_MOVE, 6, PROTO_RESULT_OK);

    CHECK(proto_action_lookup(6, PROTO_CMD_MOVE, args, 2, NULL) == PROTO_IDEM_MISS);
    CHECK(stub_response_count() == 0);
}

static void test_stale_handshake_not_authorize_new_session(void) {
    reset_session();
    send("0,1,3\n");
    CHECK(proto_session_handshake_done());

    /* Host disconnects and reconnects: the connection callback (RX task)
     * resets the session and the parser. */
    stub_conn_generation_bump();
    proto_session_reset();
    proto_frame_reset();

    /* A non-handshake command is refused: the stale handshake did not
     * authorize the new session. */
    CHECK(strcmp(send("2,5\n"), "2,5,2\n") == 0);
    CHECK(!proto_session_handshake_done());
}

static void test_old_session_response_dropped(void) {
    reset_session();
    send("0,1,3\n");
    dispatch_then_disconnect();

    stub_response_clear();
    proto_send_result(PROTO_CMD_STATE, 6, PROTO_RESULT_OK);
    CHECK(stub_response_count() == 0);  /* old-session response not admitted */
}

#ifdef PROTO_TEST_HOOK
static int g_emit_count = 0;
static void disconnect_after_first_line(void) {
    if (++g_emit_count == 2) {
        stub_conn_generation_bump();
    }
}

static void test_old_chunk_lines_dropped(void) {
    reset_session();
    send("0,1,3\n");

    /* One chunk carries two MOVE lines.  The disconnect lands after the first
     * line is emitted, so the second (stale) line must not be dispatched. */
    g_emit_count = 0;
    proto_test_hook = disconnect_after_first_line;
    stub_response_clear();
    feed("18,1,-320,100000\n18,2,-320,100000\n", 34);
    proto_test_hook = NULL;

    CHECK(g_move_calls == 1);           /* only the first MOVE executed */
    CHECK(stub_response_count() == 1);  /* only the first MOVE's response */
    CHECK(strcmp(stub_response_at(0), "18,1,0\n") == 0);
}
#endif

static void test_operation_persists_across_teardown(void) {
    reset_session();
    send("0,1,3\n");
    send("18,2,-320,100000\n");
    /* op_status is running (1) after the move. */
    CHECK(strcmp(send("2,3\n"), "2,3,0,3735928559,0,100000,1,1,1,1,0,1,1,20.50,0\n") == 0);

    /* Teardown (connection callback) does not reset op_status. */
    stub_conn_generation_bump();
    proto_session_reset();
    proto_frame_reset();
    send("0,1,3\n");
    CHECK(strcmp(send("2,4\n"), "2,4,0,3735928559,0,100000,1,1,1,1,0,1,1,20.50,0\n") == 0);
}

static void test_transport_failure(void) {
    reset_session();
    send("0,1,3\n");
    stub_send_fail(true);
    stub_response_clear();
    /* A refused send drops the response and does not crash. */
    feed("2,3\n", 4);
    CHECK(stub_response_count() == 0);
    stub_send_fail(false);
}

/* STATE reports the temperature placeholder (0.00) and the sensor fault when
 * there is no valid reading. */
static void test_state_temperature_placeholder(void) {
    reset_session();
    send("0,1,3\n");
    stub_ds18b20_set(false, 0.0f, true);
    CHECK(strcmp(send("2,3\n"), "2,3,0,3735928559,0,100000,1,1,1,1,0,0,0,0.00,1\n") == 0);
}

int main(void) {
    proto_session_init();

    test_handshake_compatible();
    test_handshake_incompatible();
    test_handshake_malformed();
    test_handshake_gate();
    test_handshake_revoke();
    test_handshake_malformed_id_revokes();
    test_handshake_collision();
    test_idempotency_replay();
    test_idempotency_collision();
    test_reset_idempotency();
    test_dispatch_collision_outside_cache();
    test_payload_field_errors();
    test_field_array_overflow();
    test_frame_bad_cr_correlation();
    test_malformed_unrecoverable();
    test_timeout_recovery();
    test_timeout_abandon_revokes_handshake();
    test_response_order();
    test_rejection_side_effects();
    test_move_result_mapping();
    test_stop_in_error();
    test_enable_exact_boolean();
    test_enable_error();
    test_reset_timer_failure();
    test_bootloader_timer_failure();
    test_wire_contract();
    test_state_temperature_placeholder();
    test_cache_precedence_over_range();
    test_cache_eviction();
    test_rejected_action_replay();
    test_teardown_mid_handler();
    test_stale_handshake_not_authorize_new_session();
    test_old_session_response_dropped();
#ifdef PROTO_TEST_HOOK
    test_old_chunk_lines_dropped();
#endif
    test_operation_persists_across_teardown();
    test_transport_failure();

    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
