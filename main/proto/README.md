# Focuser protocol (USB CDC-ACM)

Serial contract between the PC (Go gateway) and the focuser's ESP32-S3. It uses the
unified transport and identifies itself through the `capabilities` handshake
(`device_type="accessories"`, `device_id="eaf"`, `proto=2`).

This document describes the **currently implemented** JSON protocol. The planned
migration to a positional CSV protocol (PROTO01) is specified separately in
[`docs/PROTO01_SPECIFICATION.md`](../../docs/PROTO01_SPECIFICATION.md) and is **not**
implemented yet.

## Transport and framing

- USB CDC-ACM (TinyUSB), a single serial port.
- Frame: `[u32 little-endian length][JSON UTF-8]`, up to 2048 bytes per body, no
  application CRC (USB is reliable).
- The receiver accepts partial reads and several frames together; on error it drops a
  byte and resynchronizes.

## Message envelope

Request:

```json
{"proto":2,"type":"action","id":42,"session":"g-7f2a","boot_id":"a1b2c3d4",
 "target":"focuser","action":"move","params":{"delta_steps":320,"expected_counter":1200}}
```

Response (`ok:true` + `data`, or `ok:false` + `error`):

```json
{"proto":2,"type":"action","id":42,"session":"g-7f2a","boot_id":"a1b2c3d4",
 "ok":true,"data":{...}}
{"proto":2,"type":"action","id":42,"session":"g-7f2a","boot_id":"a1b2c3d4",
 "ok":false,"error":{"code":"DRIVER_FAULT","message":"TMC driver fault","field":null}}
```

- `type`: `capabilities` | `state` | `config` | `control` | `action`.
- `target`: `device` | `focuser` | `buttons` | `operation`.
- `action` (for `type=action`) or `op` (for control/config/state) names the operation.
- `params` is an object; `id` is a non-zero uint32 (0 is reserved for events, not yet
  implemented); `session`/`boot_id` are strings.

`action` requests are idempotent by `id`: a retried request with the same non-zero
`id` replays the original response verbatim instead of re-executing (a relative
`move` would otherwise move the focuser again). `id` 0 (or a reconnect, which resets
the ring) disables this.

`capabilities` is the exception: it uses the unified identification header below
instead of the session/data envelope.

## Unified capabilities

```json
{"type":"capabilities","id":1,"ok":true,
 "boot_id":"0e86a327","proto":2,
 "device_type":"accessories","device_id":"eaf",
 "name":"EAF","firmware_version":"0.1.0",
 "capabilities":{
   "focuser":{"relative_move":true,"signed_counter":true,"stop":true,
              "local_buttons":false,"tmc_uart":true,"encoder":false,
              "home_sensor":false,"temp_comp":false,"enable":true}}}
```

- `device_type`: `mount` | `accessories` — the discriminator.
- `device_id`, `name`, `firmware_version`, `proto`, `boot_id`: shared identity.

## Implemented catalog

| Operation | Status |
|---|---|
| `capabilities` | Unified handshake header + focuser capabilities (real). |
| `state / device` | `power_external_present` (from the TMC probe), `health`, `focuser_busy`, `faults[]` (real). |
| `state / focuser` | `counter_steps`, `counter_valid`, `enabled`, `is_moving`, `op_id`, counters, `guard` (soft-limit bounds), `driver.uart_ok` (real). |
| `action / focuser / move` | `params.delta_steps` + `expected_counter` → `motors_move_by`; rejected with `LIMIT` outside the soft limits (real). |
| `action / focuser / stop` | `motors_stop` (real). |
| `action / device / restart` | Deferred reboot (real). |
| `action / device / bootloader` | Reboot into ROM download mode (real, for button-less flashing). |
| `state / buttons` | Focuser button press state (real, debounced). |
| `state / operation` | Last operation: `op_id`, `status` (`idle`/`running`/`completed`/`cancelled`/`failed`) and `result`. |
| `config / <group> / get` | Read-only mock; `set` → `NOT_SUPPORTED`. |
| `control / focuser / enabled` | `params.value` (`true`/`false`) → `motors_set_enabled`. |
| `control / device / session_open`, `heartbeat` | Minimal, no real lease enforcement. |

**Compatibility placeholders.** Some response fields are constant values reserved
for future hardware/diagnostics and never change: `state/focuser` `speed_steps_s`
(0.0), `enabled_command` (true), `guard.enabled` (true), `last_error` (null) and
the `driver` detail (`last_read_ms`, `overtemp_warning`, `overtemp_shutdown`,
`short_a`, `short_b`, `open_load_a`, `open_load_b`); plus `state/buttons`
`local_focus_active` (false) and `last_input_change_ms` (0), and the
`state/operation` timestamps (`started_ms`/`ended_ms` 0, `error` null). `enabled`
reports the **enable intent** (the `motors_is_enabled` flag), not the physical EN
pin — during a fault the intent may be `true` while the driver is held disabled.

## Error codes (strings)

`INVALID_ARGUMENT`, `BUSY`, `COUNTER_CHANGED`, `DRIVER_FAULT`,
`DISABLED`, `LIMIT`, `INTERNAL`, `NOT_SUPPORTED`.

## State error model

A `state` request **always answers** — a driver fault is returned as data, never
as a hang or a fabricated reading. Fault reporting is per target:

- `state/focuser` — `error` is `"DRIVER_FAULT"` when the focuser is in the ERROR
  state, otherwise `null`.
- `state/device` — reports the fault in `faults[]` (no `error` field): a single
  `DRIVER_FAULT` entry when the focuser is in ERROR or the TMC is not initialised.
  The metadata is simplified: `fault_id` `"f1"`, `subsystem` `"focuser"`,
  `message` `"TMC2209 not initialised"`, `first_ms` `0`, `active` `true`, and
  `latched` **always** `true` — the JSON protocol does not distinguish a
  recoverable power fault from a latched hardware fault (the planned PROTO01 CSV
  `fault` code will).
- `state/buttons` — no error field.
- `state/operation` — `error` is always `null` (constant placeholder).

## Position reference and soft limits

The position counter is absolute and non-negative: it is declared at boot and
re-declared on every disable→enable (`control/focuser/enabled` with `value:true`,
or the local button) at `MOTORS_REFERENCE_POSITION` (100000). From there the axis
may move `MOTORS_MAX_TRAVEL_STEPS` (100000) in either direction, giving a valid
range of `0..200000`; a `move` whose destination falls outside those bounds is
rejected with `LIMIT`. The bounds are reported in `state/focuser` as
`guard.min_counter` / `guard.max_counter`.

## Pending (out of this iteration)

Events/subscription and push; real lease/heartbeat; op_id dedup by content
(`OUTCOME_UNKNOWN`/`ID_CONFLICT`); `jog`, `guard`, `identify`, `clear_fault`,
`driver_status`; `config/set` with persistence.
