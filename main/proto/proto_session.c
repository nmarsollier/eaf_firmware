/* Proto — proto_session.c — boot identity, handshake gate and action
 * idempotency.
 *
 * `boot_id` is a random value drawn once per boot so the gateway can detect a
 * restart.  The idempotency ring remembers each write command's (id, cmd, args)
 * and its result, so a retried request replays that result and a reused id with
 * a different command or arguments is rejected — never re-executed or confused
 * with an unrelated response.
 *
 * Ownership: the session (the handshake flag and the ring) is owned by the
 * single RX task.  Connection transitions are applied by the RX task (via the
 * connection callback), which calls proto_session_reset(); the generation
 * captured with each received chunk gates recording, so a handler whose session
 * was torn down mid-flight never contaminates the new session.
 */
#include "proto_internal.h"

#include "esp_log.h"
#include "esp_random.h"

#include "freertos/FreeRTOS.h"

static const char *TAG = "PROTO_SESSION";

#define PROTO_SEEN_IDS 8

static uint32_t s_boot_id;
static bool s_handshake_done;

typedef struct {
    uint32_t id;
    uint8_t cmd;
    uint8_t nargs;
    int64_t args[2];   /* exact typed equality: delta_steps / expected_counter
                        * are int64, `enabled` is 0/1 — all fit exactly */
    uint8_t result;
} proto_seen_slot_t;

static proto_seen_slot_t s_seen[PROTO_SEEN_IDS];
static uint32_t s_seen_len;
static uint32_t s_seen_next;
static portMUX_TYPE s_seen_lock = portMUX_INITIALIZER_UNLOCKED;

void proto_session_init(void) {
    s_boot_id = esp_random();
    s_handshake_done = false;
    /* Boot is a device-lifecycle reset: clear the tracked operation. */
    proto_operation_reset();

    ESP_LOGI(TAG, "boot_id=%lu", (unsigned long) s_boot_id);
}

uint32_t proto_boot_id(void) {
    return s_boot_id;
}

bool proto_session_handshake_done(void) {
    return s_handshake_done;
}

void proto_session_mark_handshake(void) {
    s_handshake_done = true;
}

void proto_session_invalidate(void) {
    s_handshake_done = false;
}

void proto_session_reset(void) {
    s_handshake_done = false;

    portENTER_CRITICAL(&s_seen_lock);
    s_seen_len = 0;
    s_seen_next = 0;
    portEXIT_CRITICAL(&s_seen_lock);
}

/* ── Idempotency ────────────────────────────────────────────────── */

static bool args_equal(const int64_t *a, const int64_t *b, uint8_t n) {
    for (uint8_t i = 0; i < n; i++) {
        if (a[i] != b[i]) {
            return false;
        }
    }
    return true;
}

proto_idem_result_t proto_action_lookup(uint32_t id, uint8_t cmd,
                                        const int64_t *args, uint8_t nargs,
                                        uint8_t *result_out) {
    if (id == 0) {
        return PROTO_IDEM_MISS;
    }

    portENTER_CRITICAL(&s_seen_lock);
    for (uint32_t i = 0; i < s_seen_len; i++) {
        if (s_seen[i].id == id) {
            if (s_seen[i].cmd == cmd && s_seen[i].nargs == nargs
                && args_equal(s_seen[i].args, args, nargs)) {
                if (result_out != NULL) {
                    *result_out = s_seen[i].result;
                }
                portEXIT_CRITICAL(&s_seen_lock);
                return PROTO_IDEM_REPLAY;
            }
            portEXIT_CRITICAL(&s_seen_lock);
            return PROTO_IDEM_COLLISION;
        }
    }
    portEXIT_CRITICAL(&s_seen_lock);
    return PROTO_IDEM_MISS;
}

bool proto_id_collides(uint32_t id, uint8_t cmd) {
    if (id == 0) {
        return false;
    }

    portENTER_CRITICAL(&s_seen_lock);
    for (uint32_t i = 0; i < s_seen_len; i++) {
        if (s_seen[i].id == id && s_seen[i].cmd != cmd) {
            portEXIT_CRITICAL(&s_seen_lock);
            return true;
        }
    }
    portEXIT_CRITICAL(&s_seen_lock);
    return false;
}

void proto_action_record(uint32_t id, uint8_t cmd,
                         const int64_t *args, uint8_t nargs, uint8_t result) {
    if (id == 0) {
        return;
    }

    /* The connection was torn down while this handler executed: recording now
     * would populate the new session's cache with an old-session entry. */
    if (!proto_dispatch_current()) {
        return;
    }

    portENTER_CRITICAL(&s_seen_lock);

    /* Update an existing entry rather than duplicating it. */
    for (uint32_t i = 0; i < s_seen_len; i++) {
        if (s_seen[i].id == id) {
            s_seen[i].cmd = cmd;
            s_seen[i].nargs = nargs;
            for (uint8_t j = 0; j < nargs; j++) {
                s_seen[i].args[j] = args[j];
            }
            s_seen[i].result = result;
            portEXIT_CRITICAL(&s_seen_lock);
            return;
        }
    }

    proto_seen_slot_t *slot = &s_seen[s_seen_next];
    slot->id = id;
    slot->cmd = cmd;
    slot->nargs = nargs;
    for (uint8_t j = 0; j < nargs; j++) {
        slot->args[j] = args[j];
    }
    slot->result = result;
    s_seen_next = (s_seen_next + 1) % PROTO_SEEN_IDS;
    if (s_seen_len < PROTO_SEEN_IDS) {
        s_seen_len++;
    }

    portEXIT_CRITICAL(&s_seen_lock);
}
