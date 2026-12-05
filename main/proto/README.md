# EAF serial protocol

The internal focuser protocol is a positional CSV line protocol carried over USB
CDC-ACM — one message per LF-terminated line.

The authoritative wire specification is
[`docs/PROTO01_SPECIFICATION.md`](../../docs/PROTO01_SPECIFICATION.md) (command
catalog, framing, parser, handshake, result codes, precision and line-size
budgets).  Do not duplicate it here; this file only points at it.

Module layout (each domain in a folder, one `.c` per use case):

- `proto_csv.c` — pure CSV field parsing and response serialization.
- `proto_line.c` — LF/CRLF line framing over a raw byte stream.
- `proto_frame.c` — line framing over the USB CDC transport (idle-timeout
  abandon, checked transmission).
- `proto_session.c` — boot identity, handshake gate, idempotency ring.
- `proto_dispatch.c` — command/id recovery, handshake, routing, malformed-line
  correlation.
- `proto_capabilities.c`, `proto_state.c`, `proto_action.c` — the handlers.
- `proto_operation.c` — last-operation lifecycle (`op_status`).
