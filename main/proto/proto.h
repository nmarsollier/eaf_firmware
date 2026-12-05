#pragma once

/*
 * Focuser protocol — public entry point.
 *
 * The protocol is a positional CSV line protocol (one message per LF-terminated
 * line) carried over the USB CDC-ACM transport.  It exposes the focuser as a
 * fixed catalog of numeric commands so a desktop application can translate them
 * into ASCOM Alpaca and a UI.  See docs/PROTO01_SPECIFICATION.md for the wire
 * contract.
 *
 * proto_init() must be called after usb_cdc_init(): it wires the CDC receive
 * stream to the line parser.
 */
void proto_init(void);

/*
 * Periodic housekeeping — advance the operation status (running → completed)
 * once the motor stops. Called from the runtime loop, never from a request
 * handler, so handlers stay pure readers of the cached state.
 */
void proto_poll(void);
