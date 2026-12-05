/*
 * USB transport regression tests — the real usb_cdc implementation compiled
 * with minimal TinyUSB/FreeRTOS stubs.  Each case drives the connection state,
 * the RX drain and the TX send directly (no hardware, no tasks).
 */
#include <stdio.h>
#include <string.h>

#include "usb_cdc.h"
#include "usb_cdc_internal.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

/* Stub controls (stubs.c). */
extern void stub_rx_set(const uint8_t *bytes, size_t len);
extern void stub_rx_read_hook(void (*fn)(void));
extern void stub_tx_reset(void);
extern void stub_tx_set_max_queue(size_t n);
extern void stub_tx_queue_hook(void (*fn)(void));
extern void stub_tx_flush_fail(bool fail);
extern const uint8_t *stub_tx_data(void);
extern size_t stub_tx_len(void);
extern int g_read_flush_calls;
extern int g_write_clear_calls;

/* RX / connection callbacks (the protocol side under test). */
static int g_rx_calls;
static uint32_t g_rx_generation;
static int g_conn_calls;
static bool g_conn_last;
static int g_seq;
static int g_conn_seq;
static int g_rx_seq;

static void rx_cb(const uint8_t *data, size_t len, uint32_t generation, void *arg) {
    (void) data;
    (void) len;
    (void) arg;
    g_rx_calls++;
    g_rx_generation = generation;
    g_rx_seq = ++g_seq;
}

static void conn_cb(bool connected, void *arg) {
    (void) arg;
    g_conn_calls++;
    g_conn_last = connected;
    g_conn_seq = ++g_seq;
}

static void disconnect_hook(void) {
    usb_cdc_conn_transition(false);
}

static void reset(void) {
    usb_cdc_conn_reset();
    stub_rx_set(NULL, 0);
    stub_rx_read_hook(NULL);
    stub_tx_reset();
    stub_tx_set_max_queue((size_t) -1);
    stub_tx_queue_hook(NULL);
    g_rx_calls = 0;
    g_rx_generation = 0;
    g_conn_calls = 0;
    g_conn_last = false;
    g_seq = 0;
    g_conn_seq = 0;
    g_rx_seq = 0;
    g_read_flush_calls = 0;
    g_write_clear_calls = 0;
}

/* ── 1. Disconnect between RX read and callback ─────────────────── */

static void test_disconnect_during_read(void) {
    reset();
    usb_cdc_set_rx_callback(rx_cb, NULL);
    usb_cdc_set_conn_callback(conn_cb, NULL);

    /* Host is connected; settle the reconnect first. */
    usb_cdc_conn_transition(true);
    usb_cdc_apply_conn_change();
    g_conn_calls = 0;

    stub_rx_set((const uint8_t *) "18,1,-320,100000\n", 17);
    stub_rx_read_hook(disconnect_hook);  /* disconnect lands during the read */

    usb_cdc_drain();

    CHECK(g_rx_calls == 0);  /* old bytes discarded, never delivered */
    CHECK(g_conn_calls == 1);
    CHECK(g_conn_last == false);
}

/* ── 2. Reconnect applied before a chunk (session-reset ordering) ── */

static void test_reconnect_before_chunk(void) {
    reset();
    usb_cdc_set_rx_callback(rx_cb, NULL);
    usb_cdc_set_conn_callback(conn_cb, NULL);

    usb_cdc_conn_transition(true);   /* reconnect (gen 0→1) */
    stub_rx_set((const uint8_t *) "0,1,2\n", 6);  /* fresh chunk */

    usb_cdc_drain();

    CHECK(g_conn_calls == 1);       /* reconnect applied */
    CHECK(g_rx_calls == 1);         /* fresh chunk delivered after reset */
    CHECK(g_rx_generation == 1);
    /* The connection callback (which resets the session) runs before delivery. */
    CHECK(g_conn_seq != 0 && g_rx_seq != 0 && g_conn_seq < g_rx_seq);
}

/* ── 3. Residual old-session bytes are discarded on disconnect ──── */

static void test_residual_bytes_discarded(void) {
    reset();
    usb_cdc_set_rx_callback(rx_cb, NULL);

    /* Host connected, then old-session bytes are pending when it disconnects. */
    usb_cdc_conn_transition(true);
    usb_cdc_apply_conn_change();   /* settle the reconnect */
    g_read_flush_calls = 0;

    stub_rx_set((const uint8_t *) "18,1,-320,100000\n", 17);
    usb_cdc_conn_transition(false);  /* disconnect → RX flushed */
    usb_cdc_drain();

    CHECK(g_rx_calls == 0);       /* residual bytes discarded */
    CHECK(g_read_flush_calls == 1);
}

/* ── 4. Disconnect between protocol validation and TX admission ─── */

static void test_tx_stale_generation_refused(void) {
    reset();

    usb_cdc_conn_transition(true);       /* host connected */
    uint32_t gen = usb_cdc_connection_generation();
    usb_cdc_conn_transition(false);      /* disconnect after the response is built */

    bool ok = usb_cdc_send((const uint8_t *) "2,5,0\n", 6, gen);
    CHECK(!ok);               /* refused: generation no longer matches */
    CHECK(stub_tx_len() == 0); /* nothing was queued */
}

/* ── 5. TX while disconnected ───────────────────────────────────── */

static void test_tx_while_disconnected(void) {
    reset();

    usb_cdc_conn_transition(true);   /* connected (gen 1) */
    usb_cdc_conn_transition(false);  /* disconnected (gen 2) */

    /* Generation is current but DTR is deasserted: refuse. */
    bool ok = usb_cdc_send((const uint8_t *) "2,5,0\n", 6,
                           usb_cdc_connection_generation());
    CHECK(!ok);
    CHECK(stub_tx_len() == 0);
}

/* ── 6. Disconnect during the final write ───────────────────────── */

static void test_final_write_disconnect(void) {
    reset();

    usb_cdc_conn_transition(true);
    uint32_t gen = usb_cdc_connection_generation();

    stub_tx_set_max_queue(100);     /* the whole frame fits in one write */
    stub_tx_queue_hook(disconnect_hook);  /* disconnect during that final write */

    bool ok = usb_cdc_send((const uint8_t *) "123456", 6, gen);
    CHECK(!ok);  /* refused: disconnect landed during the final write */
}

/* ── 7. Reconnect during partial TX ─────────────────────────────── */

static void test_partial_tx_reconnect(void) {
    reset();

    usb_cdc_conn_transition(true);   /* host connected */
    uint32_t gen = usb_cdc_connection_generation();

    stub_tx_set_max_queue(4);            /* the ring accepts only 4 bytes at a time */
    stub_tx_queue_hook(disconnect_hook);  /* a disconnect lands mid-transmission */

    bool ok = usb_cdc_send((const uint8_t *) "1234567890", 10, gen);
    CHECK(!ok);  /* aborted mid-send */
}

/* ── 8. RX/TX FIFO cleanup on disconnect / reconnect ────────────── */

static void test_fifo_cleanup(void) {
    reset();

    usb_cdc_conn_transition(true);   /* reconnect → TX cleared */
    usb_cdc_apply_conn_change();
    CHECK(g_write_clear_calls == 1);
    CHECK(g_read_flush_calls == 0);  /* reconnect does not flush RX */

    usb_cdc_conn_transition(false);  /* disconnect → RX flushed */
    usb_cdc_apply_conn_change();
    CHECK(g_read_flush_calls == 1);
}

/* ── 9. Coalesced disconnect/reconnect ──────────────────────────── */

static void test_coalesced_disconnect_reconnect(void) {
    reset();
    usb_cdc_set_rx_callback(rx_cb, NULL);

    /* Host connected and settled. */
    usb_cdc_conn_transition(true);
    usb_cdc_apply_conn_change();
    g_read_flush_calls = 0;
    g_write_clear_calls = 0;

    /* An old-session HANDSHAKE is left in the RX FIFO. */
    stub_rx_set((const uint8_t *) "0,1,2\n", 6);

    /* Disconnect then reconnect, before the RX task applies either. */
    usb_cdc_conn_transition(false);
    usb_cdc_conn_transition(true);

    usb_cdc_drain();

    /* The coalesced transition applies BOTH cleanups: the old HANDSHAKE is
     * flushed (not delivered) and the TX is reset. */
    CHECK(g_rx_calls == 0);
    CHECK(g_read_flush_calls == 1);
    CHECK(g_write_clear_calls == 1);
}

/* ── 10. TX flush failure is tolerated ──────────────────────────── */

static void test_flush_failure(void) {
    reset();

    usb_cdc_conn_transition(true);
    uint32_t gen = usb_cdc_connection_generation();

    stub_tx_flush_fail(true);   /* write_flush returns ESP_FAIL */

    /* The flush is best-effort; a failed flush does not change admission of a
     * fully queued frame. */
    bool ok = usb_cdc_send((const uint8_t *) "2,5,0\n", 6, gen);
    CHECK(ok);
    CHECK(stub_tx_len() == 6);
    stub_tx_flush_fail(false);
}

int main(void) {
    /* usb_cdc_init() installs the (stubbed) driver and sync primitives. */
    if (usb_cdc_init() != ESP_OK) {
        printf("usb_cdc_init failed\n");
        return 1;
    }

    test_disconnect_during_read();
    test_reconnect_before_chunk();
    test_residual_bytes_discarded();
    test_tx_stale_generation_refused();
    test_tx_while_disconnected();
    test_final_write_disconnect();
    test_partial_tx_reconnect();
    test_fifo_cleanup();
    test_coalesced_disconnect_reconnect();
    test_flush_failure();

    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
