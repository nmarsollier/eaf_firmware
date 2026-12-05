# EAF test suite

## Host (no hardware)

Deterministic regression tests for the focuser motor layer. The harness compiles
the production `main/motors/*.c` with mocked FreeRTOS/ESP-IDF/RMT/TMC and drives
the motion task synchronously through the shared `motors_motion_process` path.
The motor contract is described in `main/motors/README.md`.

```sh
make -f test/host/Makefile run      # 29 scenarios
make -f test/host/Makefile ubsan    # same scenarios under UBSan
```

Covered scenarios (29):

- **Admission / reservation** — expected-counter rejection, zero-delta no-op, a
  valid move, soft-limit rejection, INT64_MIN/INT64_MAX overflow, failed queue
  insertion, the disable-race admission (QUEUED→DISABLED).
- **Cancellation** — the F7 STOP race (a stale command emits no STEP pulses), a
  stale command followed by a valid one, a stale command while a newer
  reservation exists, an enqueue failure after cancellation, a cancellation
  between dequeue and the QUEUED→MOVING transition, cancellation during motion,
  disable and power-loss races between reservation and enqueue, the
  STOP-from-READY queue race.
- **Enable / disable** — disable, reference re-declaration on enable, a MOVE
  blocked during disable, EN-pin/status consistency with an injected MOVE.
- **Power / faults** — power loss/recovery, ERROR-vs-COUNTER_CHANGED precedence,
  a latched hardware fault blocking recovery, reference corruption during a
  pending RMT transmission, RMT timeout (channel disabled), a failed
  rmt_disable, partial-init safety, control-mutex init failure, GPIO init
  failure.

## Protocol (host, no hardware)

Protocol conformance tests for the CSV (PROTO01) layer. The harness compiles the
production `main/proto/*.c` (framing, parsing, serialization, session, dispatch
and handlers) with mocked motors/TMC/ESP and drives the real `proto_feed` path.

```sh
make -C test/proto_unit test
make -C test/proto_unit ubsan
```

Covered: LF/CRLF/CR framing, embedded NUL, over-long lines, incremental and
multi-line assembly, incomplete-line timeout abandon, the handshake (compatible,
incompatible, malformed, gate, revocation, collision), idempotency replay,
collision and eviction, cache precedence over range validation, rejected-action
replay, exact boolean parsing, malformed-line correlation, response order,
rejection side effects, MOVE result mapping (limit/busy/disabled/error/
counter-changed), RESET/BOOTLOADER timer-failure → `INTERNAL`, session teardown
during an in-flight handler, operation persistence across teardown, transport
failure, and the complete §5.9 wire vectors for all eight commands.

## USB transport (host, no hardware)

Transport-boundary regression tests that compile the real `main/usb_cdc/*.c`
(init, rx, tx) with minimal TinyUSB/FreeRTOS stubs and drive the connection
state, the RX drain and the TX send directly.

```sh
make -C test/transport_unit test
make -C test/transport_unit ubsan
```

Covered: disconnect between RX read and callback (chunk discarded), reconnect
applied before each chunk (session-reset ordering), residual old-session bytes
discarded on disconnect, disconnect between protocol validation and TX admission
(stale response refused), TX while disconnected, disconnect during the final TX
write (send aborted), reconnect during partial TX, and RX/TX FIFO cleanup
(RX flushed on disconnect, TX cleared on reconnect).

**Real transport guarantees.** TinyUSB's CDC driver only marks the TX FIFO
overwritable on DTR deassert; it never touches the RX FIFO. The firmware
therefore flushes the RX FIFO on **disconnect** (not on reconnect), so clearing
it cannot discard a legitimate HANDSHAKE the host sends immediately after
asserting DTR.

**Host-test limitations.** The transport harness drives `usb_cdc_drain()` /
`usb_cdc_send()` synchronously with scripted TinyUSB reads/writes. It exercises
the connection-generation and admission logic deterministically but does **not**
reproduce real TinyUSB-task preemption timing (prio 20 vs 19 on core 0), which
must be observed on hardware.

## Stub limitations (important)

The host harness is **single-threaded** and its FreeRTOS semaphore/mutex stubs are
**non-blocking** (`xSemaphoreTake` returns `pdFAIL` instead of blocking; a mutex
is a binary semaphore). Consequently:

- True concurrent/blocking interleavings (two tasks racing, a control operation
  blocking on the motion task's idle token) are **not** reproduced; the
  admission/cancellation windows are exercised deterministically via build-time
  hooks (`motors_test_hook*`, `stub_*_hook`).
- The real STOP/recovery settle wait (which blocks on the idle semaphore in
  production) is not exercised by the stub; tests inject the equivalent
  invalidation effects instead.
- A firmware `idf.py build` is a **compile/link check, not a runtime concurrency
  test**: it does not run the firmware and cannot validate multi-core
  interleavings.

## Remaining hardware validation checklist

The deterministic hook tests cover the admission/cancellation windows. The
remaining multi-core timing must be validated on real hardware (deferred, not a
blocker for the motor-layer model), driven by three stimulus channels: **USB**
(CSV CDC commands), the **physical enable/disable button**, and the **12 V power
rail** (loss/return transitions):

1. (USB) Drive `18 MOVE` concurrently with `10 STOP` and `21 ENABLE`; observe
   `2 STATE` (`state`, `enabled`, `counter_steps`) — no MOVE is admitted during
   STOP/disable, and `counter_steps` settles to a value consistent with the
   emitted steps.
2. (Power) Cut the 12 V rail mid-move and confirm `2 STATE` reports the
   recoverable power fault (`fault=1`) and, on return, `counter_steps` is
   re-declared at the reference (100000) with `counter_valid=true`.
3. (Power) Confirm a latched driver fault (`fault=2`, TMC absent/unresponsive)
   survives a power return (the recover must not clear it).
4. (Button) Press the focuser button mid-move: the focuser disables, motion stops,
   and re-enabling re-declares the reference.
5. (USB) Exercise the 5.5 s settle-wait timeout path (a STOP while the motion task
   is stalled) and confirm it latches a hardware fault rather than hanging.

## RMT timeout audit (ESP-IDF v6.0.1)

`rmt_transmit` is asynchronous — it queues a transaction descriptor (storing the
caller's payload pointer) and returns. `on_trans_done` fires only after the
peripheral has finished transmitting the transaction (`rmt_tx.c`). Four cases:

- **Normal completion** — the done semaphore is given by `on_trans_done`, and
  `motors_rmt_transmit` returns `ESP_OK` after peripheral completion.
- **Timeout (5 s, stuck peripheral)** — `motors_rmt_transmit` calls
  `rmt_disable()` to stop the peripheral, logs a disable failure if any, and
  returns `ESP_ERR_TIMEOUT` → a latched hardware fault.
- **Successful cancellation** — `rmt_disable()` stops the hardware; the pending
  descriptor is abandoned but the payload is no longer read.
- **Failed cancellation** — the payload is a **motion-task-owned static buffer**
  (`emit_steps`' `static rmt_symbol_word_t symbols[...]`), so it never expires
  even if `rmt_disable()` fails. The latched hardware fault leaves the axis in
  ERROR (no new motion is admitted), so the buffer is not reused — the motion
  task itself keeps running.

- `test/host/include/` — stub headers shadowing the ESP-IDF/freertos/RMT/TMC
  headers used by the motors module.
- `test/host/stubs.c` — mock FreeRTOS (queue/semaphore/task/spinlock), GPIO, RMT
  (records STEP pulses), and TMC.
- `test/host/test_motors.c` — the scenarios, driven by the build-time hooks
  `motors_test_hook` and `motors_motion_process_one` (guarded by
  `MOTORS_TEST_HOOK`, compiled out of production).

## Flashing and flashing tests

Button-less flashing (builds, enters download mode via the CSV `BOOTLOADER`
command after a `HANDSHAKE`, then flashes the re-enumerated port — no BOOT
button):

```sh
make flash              # enter download mode, then flash
make flash-download     # flash a board already in ROM download mode (first flash)
make enter-flash        # only enter ROM download mode
make -f test/Makefile flash   # idf.py flash over the USB-Serial/JTAG port
```

The flashing workflow is independent of device identity: it never validates
`device_id`, `device_type`, board identity, installed firmware identity or
firmware version (see the flashing policy in `CLAUDE.md`). It is covered by a
host unit suite:

```sh
python3 scripts/test_flash.py
```
