/* Proto — proto_init.c — wire the CDC receive stream to the line parser. */
#include "proto.h"
#include "proto_internal.h"

#include "usb_cdc.h"

static void proto_rx(const uint8_t *data, size_t len, uint32_t generation, void *arg) {
    (void) arg;
    proto_feed(data, len, generation);
}

static void proto_on_conn(bool connected, void *arg) {
    (void) arg;
    (void) connected;
    /* Invoked by the RX task (via usb_cdc_apply_conn_change), so the parser and
     * session are owned by this task.  Any connection transition ends the
     * session: reset the session (cache + handshake) and drop any partial line.
     * The transport clears the TX FIFO on reconnect. */
    proto_session_reset();
    proto_frame_reset();
}

void proto_init(void) {
    proto_session_init();
    usb_cdc_set_rx_callback(proto_rx, NULL);
    usb_cdc_set_conn_callback(proto_on_conn, NULL);
}
