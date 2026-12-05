/* Proto — proto_frame.c — CSV line framing over the CDC byte stream.
 *
 * The frame parser assembles LF-terminated lines incrementally (a USB read is
 * never a message boundary), drops CR immediately before LF, and delivers the
 * buffered prefix of a failed line so the dispatcher can still correlate by
 * cmd/id before discarding the rest.  A partial line idle past
 * PROTO_RX_STUCK_US is abandoned so its continuation is never read as a new
 * command.  No new tasks: this runs in the existing CDC RX callback.
 *
 * The parser and the session are owned by the single RX task.  The connection
 * (DTR) transitions are detected by the TinyUSB task, which bumps a generation
 * counter; the RX task applies the transition (invoking the connection
 * callback) and tags each received chunk with the generation captured at the
 * read.  A line or response whose generation no longer matches the current
 * connection is dropped, so bytes and responses never leak across a
 * disconnect/reconnect.
 */
#include "proto_internal.h"

#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "usb_cdc.h"

static const char *TAG = "PROTO_FRAME";

/* Drop a partial line that fails to complete within this window. */
#define PROTO_RX_STUCK_US 1000000

static proto_line_parser_t s_parser;
static int64_t s_progress_us;

/* The connection generation of the chunk currently being dispatched, captured
 * at the FIFO read and passed in by proto_feed. */
static uint32_t s_dispatch_generation;

#ifdef PROTO_TEST_HOOK
/* Fired at the top of every line emit (before the generation check) so a host
 * test can inject a deterministic disconnect between two lines of one chunk. */
void (*proto_test_hook)(void) = NULL;
#endif

/* Called by proto_line_feed for each complete or failed line. */
static void proto_on_line(const char *line, bool valid) {
#ifdef PROTO_TEST_HOOK
    if (proto_test_hook != NULL) {
        proto_test_hook();
    }
#endif
    /* A connection transition since the chunk was read makes this line stale:
     * drop it rather than dispatch it into the new session. */
    if (!proto_dispatch_current()) {
        return;
    }
    if (valid) {
        proto_dispatch_line(line);
    } else {
        proto_dispatch_malformed(line);
    }
}

void proto_feed(const uint8_t *data, size_t len, uint32_t generation) {
    s_dispatch_generation = generation;

    /* A partial line idle past the window is stuck — revoke authorization if its
     * prefix identifies a malformed HANDSHAKE, then abandon it so the rest of it
     * is discarded up to the next LF, never interpreted as a new command. */
    if (s_parser.len > 0
        && (esp_timer_get_time() - s_progress_us) > PROTO_RX_STUCK_US) {
        proto_dispatch_abandon(s_parser.buf, s_parser.len);
        proto_line_abandon(&s_parser);
    }
    s_progress_us = esp_timer_get_time();

    proto_line_feed(&s_parser, data, len, proto_on_line);
}

/* Reset the line parser, dropping any half-received line.  Called from the RX
 * task (the connection callback) on host reconnect so a line split across the
 * old and new sessions cannot be completed by the new bytes. */
void proto_frame_reset(void) {
    proto_line_reset(&s_parser);
}

/* True while the connection generation is unchanged since the current chunk was
 * read — i.e. no disconnect/reconnect landed mid-dispatch. */
bool proto_dispatch_current(void) {
    return usb_cdc_connection_generation() == s_dispatch_generation;
}

void proto_send_line(const char *line) {
    if (line == NULL) {
        return;
    }
    size_t len = strlen(line);
    if (len == 0 || len > PROTO_MAX_LINE) {
        ESP_LOGW(TAG, "refusing to send %u-byte line", (unsigned) len);
        return;
    }

    char buf[PROTO_MAX_LINE + 2];
    memcpy(buf, line, len);
    buf[len] = '\n';
    if (!usb_cdc_send((const uint8_t *) buf, len + 1, s_dispatch_generation)) {
        ESP_LOGW(TAG, "failed to queue %u-byte line", (unsigned) (len + 1));
    }
}

void proto_send_result(uint32_t cmd, uint32_t id, uint8_t result) {
    char buf[PROTO_RESPONSE_BUF_SIZE];
    proto_csv_writer_t w;
    proto_csv_writer_init(&w, buf, sizeof(buf));
    proto_csv_writer_append(&w, "%lu,%lu,%u",
                            (unsigned long) cmd, (unsigned long) id,
                            (unsigned) result);
    proto_send_writer(&w);
}

void proto_send_writer(proto_csv_writer_t *w) {
    if (w->overflow) {
        ESP_LOGW(TAG, "refusing to send an over-long response");
        return;
    }
    /* A connection transition landed while the handler ran: drop the response
     * rather than transmit it into the new session's byte stream. */
    if (!proto_dispatch_current()) {
        return;
    }
    proto_send_line(w->buf);
}
