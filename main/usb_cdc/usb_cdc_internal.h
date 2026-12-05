#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

/* Binary semaphore posted by the TinyUSB CDC_EVENT_RX callback; the RX task
 * blocks on it and then drains the CDC RX FIFO. */
extern SemaphoreHandle_t usb_cdc_rx_sem;

/* Mutex serialising usb_cdc_send() and usb_cdc_tx_reset(). */
extern SemaphoreHandle_t usb_cdc_tx_mutex;

/* Connection state, shared between the TinyUSB task (which detects DTR
 * transitions) and the RX task (which applies them).  Guarded by
 * usb_cdc_conn_lock. */
extern portMUX_TYPE usb_cdc_conn_lock;
extern uint32_t usb_cdc_conn_generation;       /* bumped on every DTR transition */
extern bool usb_cdc_conn_connected;            /* last DTR state */
extern bool usb_cdc_conn_disconnect_pending;   /* a deassert happened since apply */
extern bool usb_cdc_conn_reconnect_pending;    /* an assert happened since apply */

/* Start the dedicated RX task (called once by usb_cdc_init). */
void usb_cdc_rx_task_start(void);

/* Apply a pending connection transition and return the generation the
 * session/parser now corresponds to.  Called by the RX task before each chunk
 * is admitted. */
uint32_t usb_cdc_apply_conn_change(void);

/* True when `generation` is the current generation and DTR is asserted — the
 * connection a response or chunk belongs to is still live. */
bool usb_cdc_conn_current(uint32_t generation);

/* Record a DTR transition (invoked by the TinyUSB line-state callback and, for
 * testing, directly by the host transport test). */
void usb_cdc_conn_transition(bool dtr);

/* Drain the RX FIFO once (exposed for the host transport test). */
void usb_cdc_drain(void);

/* Reset the connection state (generation, DTR, applied generation).  Used by
 * the host transport test to start each case from a clean connection. */
void usb_cdc_conn_reset(void);

/* Clear any partially-queued TX frame and re-arm sending.  Called by the RX
 * task on host reconnect (DTR assert) so a frame abandoned mid-send never
 * leaks its tail into the new session's byte stream. */
void usb_cdc_tx_reset(void);
