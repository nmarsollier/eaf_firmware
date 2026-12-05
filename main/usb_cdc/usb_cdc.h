#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/*
 * USB CDC-ACM transport for the focuser protocol.
 *
 * Configures the ESP32-S3 USB OTG peripheral as a single CDC-ACM serial port
 * via TinyUSB.  The host sees a plain serial port; the focuser protocol is
 * carried as LF-terminated CSV lines over that byte stream.
 *
 * Ownership: the connection (DTR) state is detected in the TinyUSB task and
 * recorded under a critical section; the RX task applies every connection
 * transition and owns the parser/session/TX-FIFO cleanup.  A monotonically
 * increasing connection generation is captured with each received chunk so the
 * protocol layer can drop bytes and responses that belong to a superseded
 * connection.
 */

/* Callback invoked with every chunk of bytes received from the host, tagged
 * with the connection generation captured when the chunk was read.  Runs in
 * the CDC RX task context, not in a TinyUSB callback. */
typedef void (*usb_cdc_rx_fn)(const uint8_t *data, size_t len,
                              uint32_t generation, void *arg);

/*
 * Install the TinyUSB CDC-ACM device and start the RX task.
 * Returns ESP_OK on success; the device enumerates as a serial port once the
 * host re-enumerates.
 */
esp_err_t usb_cdc_init(void);

/* Release application USB and prepare the ROM download connection before reboot. */
esp_err_t usb_cdc_prepare_download(void);

/* Register the receive callback invoked by the RX task. */
void usb_cdc_set_rx_callback(usb_cdc_rx_fn cb, void *arg);

/* Callback invoked in the RX task when the host asserts (connected) or
 * deasserts (disconnected) DTR — i.e. opens or closes the serial port. */
typedef void (*usb_cdc_conn_fn)(bool connected, void *arg);

/* Register a callback invoked on host connect/disconnect (DTR change).  It is
 * invoked by the RX task, never the TinyUSB task. */
void usb_cdc_set_conn_callback(usb_cdc_conn_fn cb, void *arg);

/* The current connection generation (bumped on every DTR transition). */
uint32_t usb_cdc_connection_generation(void);

/*
 * Queue `data` for transmission and flush to the host, bound to the connection
 * generation the data belongs to.  Non-blocking: returns false when the TX FIFO
 * cannot accept the whole buffer, when the host is disconnected, when the
 * connection generation has advanced since the data was produced (a stale
 * response), or when a disconnect landed mid-transmission (the caller must not
 * retry; a reconnect resets the FIFO).
 */
bool usb_cdc_send(const uint8_t *data, size_t len, uint32_t generation);
