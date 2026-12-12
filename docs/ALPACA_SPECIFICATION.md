# Alpaca — EAF focuser protocol specification

This document specifies the **ASCOM Alpaca** interface the standalone EAF
firmware exposes. It describes the *protocol itself* — REST and UDP — so the
native implementation can be built without consulting `mount_panel`, which is
used here only as a protocol reference.

Authoritative source: [ASCOM Alpaca API Reference](https://ascom-standards.org/AlpacaDeveloper/ASCOMAlpacaAPIReference.html).

## 1. Scope

The EAF is a **Focuser** device (electronic auto-focuser). It implements the
ASCOM **IFocuserV4** interface plus the inherited **IAscomDevice** common
members, the **Management API**, and the **Alpaca Discovery** (UDP) protocol. It
also exposes a **Switch** device (ISwitchV3) for the manual-focus motor
enable/disable (§14).

The Focuser and Switch device types are in scope. The Telescope, Rotator, Dome,
Camera and FilterWheel device types are out of scope.

## 2. Transport

Two transports, both device-hosted:

| Service | Protocol | Default port | Notes |
|---|---|---|---|
| REST API (device + management) | HTTP/1.1, JSON | any (advertised) | `AlpacaPort` |
| Discovery | UDP | 32227 | broadcast request, unicast reply |

- The REST server listens on an IPv4 address (the device's own interface) on a
  port chosen by the firmware and advertised through discovery (`AlpacaPort`).
- Discovery is IPv4 UDP on port **32227** by default. IPv6 uses the link-local
  multicast group `ff12::a1:9aca` with the same port, message and reply.

## 3. Response envelope

Every REST response is a JSON object with the same envelope. **Errors are
reported in the envelope, never with a non-200 HTTP status** — the HTTP status is
always `200 OK`.

```json
{
  "Value":            <the typed value, omitted on error>,
  "ClientTransactionID": 0,
  "ServerTransactionID": 1,
  "ErrorNumber":      0,
  "ErrorMessage":     ""
}
```

| Field | Type | Meaning |
|---|---|---|
| `Value` | any | The property value / result. Omitted (or absent) on error. |
| `ClientTransactionID` | uint32 | Echo of the client's transaction id. `0` when absent/malformed. |
| `ServerTransactionID` | uint32 | Monotonically increasing id assigned by the server (starts at 1). |
| `ErrorNumber` | int | ASCOM error code; `0` = success. |
| `ErrorMessage` | string | Human-readable message; empty on success. |

Rules:

- `ClientTransactionID` is read from the request's `ClientTransactionID`
  parameter (query string or form body) and echoed verbatim; it is `0` when the
  parameter is absent or not a valid uint32. It is an opaque correlation id —
  the server never interprets it.
- `ServerTransactionID` increments by one on every response, including errors.
  It is a fresh value per response, never reused.
- `Value` is omitted from the JSON (`omitempty`) on error responses; a
  successful response may carry a `null` value only for properties that are
  legitimately null (none in the Focuser scope).

## 4. Error codes

ASCOM error numbers (the `ErrorCodes` registry). The EAF uses the subset below;
the full registry reserves `0x000–0x3FF` for vendor drivers, `0x400–0x4FF` for
the standard driver errors and `0x500+` for driver exceptions.

| Error | Decimal | Hex | Used by EAF |
|---|---|---|---|
| Success | 0 | 0x000 | yes |
| NotImplemented | 1024 | 0x400 | yes (StepSize, TempComp set, Command*, Action) |
| InvalidValue | 1025 | 0x401 | yes (move/range/busy/disabled/counter-changed/error-state) |
| ValueNotSet | 1026 | 0x402 | no |
| NotConnected | 1031 | 0x407 | no (the device is always connected) |
| InvalidWhileParked | 1032 | 0x408 | no |
| InvalidOperation | 1035 | 0x40B | yes (move without a position reference) |

`ErrorMessage` carries a short human-readable explanation (e.g.
`"Not Connected"`, `"Position out of range"`, `"StepSize not calibrated"`).

## 5. HTTP conventions

- **Verbs** — `GET` reads a property; `PUT` invokes a method or writes a
  property. There are no other verbs.
- **Parameters** — passed either in the query string (GET) or as
  `application/x-www-form-urlencoded` form body (PUT). The server reads query
  string first, then the body, so a parameter is accepted from either. Parameter
  names are case-insensitive per the ASCOM spec.
- **ClientTransactionID** — an optional parameter on every request (see §3).
- **Paths** — lowercase, of the form `/api/v1/focuser/{device_number}/{member}`
  and `/management/…` (see §7 and §8).
- **Boolean parameters** — `true`/`false` (case-insensitive) or `1`/`0`; any
  other token is rejected as `InvalidValue`.
- **Numeric parameters** — strict decimal integers/floats; `NaN`/`Inf`/overflow
  are rejected as `InvalidValue`.

## 6. Device identity

The EAF exposes **two** devices:

| Device | `DeviceType` | `DeviceNumber` | `DeviceName` | `UniqueID` |
|---|---|---|---|---|
| Focuser | `Focuser` | `0` | `NRM - EAF` | `nrm-eaf-focuser-001` |
| Switch (manual focus) | `Switch` | `0` | `NRM - EAF Switch` | `nrm-eaf-switch-001` |

These values are the *native* device's own identity — there is no dependency on
`mount_panel` and no shared identity. `InterfaceVersion` is `4` for both.

## 7. Management API

Device-agnostic endpoints, registered at both the unversioned and versioned
paths (`/management/…` and `/management/v1/…`). They answer with the standard
envelope (§3) and a fixed `ClientTransactionID`/`ServerTransactionID` of `0`.

### 7.1 `GET /management/apiversions`

`Value` is the JSON array of supported Alpaca API versions:

```json
{"Value":[1], "ErrorNumber":0, "ErrorMessage":"", "ClientTransactionID":0, "ServerTransactionID":0}
```

### 7.2 `GET /management/description`

`Value` is a JSON object:

```json
{
  "Value": {
    "ServerName": "…",
    "Manufacturer": "…",
    "ManufacturerVersion": "…",
    "Location": "Embedded"
  },
  "ErrorNumber": 0, "ErrorMessage": "", "ClientTransactionID": 0, "ServerTransactionID": 0
}
```

### 7.3 `GET /management/configureddevices`

`Value` is the JSON array of configured devices:

```json
{
  "Value": [
    { "DeviceName": "NRM - EAF", "DeviceType": "Focuser", "DeviceNumber": 0, "UniqueID": "nrm-eaf-focuser-001" },
    { "DeviceName": "NRM - EAF Switch", "DeviceType": "Switch", "DeviceNumber": 0, "UniqueID": "nrm-eaf-switch-001" }
  ],
  "ErrorNumber": 0, "ErrorMessage": "", "ClientTransactionID": 0, "ServerTransactionID": 0
}
```

## 8. UDP Discovery

A client discovers the Alpaca server by broadcasting a fixed magic payload and
reading the unicast reply.

1. The client sends the 16-byte ASCII payload **`alpacadiscovery1`**
   (`"alpacadiscovery"` + version byte `1`) to UDP port **32227**.
2. The server validates the payload (must contain `alpacadiscovery1`), ignores
   anything else, and replies by **unicast** to the sender with:

```json
{
  "AlpacaPort":       11111,
  "ServerName":       "…",
  "Version":          "v1",
  "InterfaceVersion": 4
}
```

| Field | Meaning |
|---|---|
| `AlpacaPort` | The TCP port where the REST device/management API is served. |
| `ServerName` | Human-readable server name. |
| `Version` | Discovery protocol version string (`v1`). |
| `InterfaceVersion` | Alpaca interface version (`4`). |

The client then connects to the sender's IP address on `AlpacaPort` and queries
the Management API (§7) to enumerate devices.

## 9. Focuser V4 — endpoint catalog

Base path: `/api/v1/focuser/0`.

### 9.1 Common device members (IAscomDevice)

| Member | Verb | Type | Behaviour |
|---|---|---|---|
| `connected` | GET | bool | Logical connection state (see §11). |
| `connected` | PUT | bool | Set the logical connection state. |
| `connecting` | GET | bool | Always `false` (connection is instantaneous). |
| `description` | GET | string | Device description. |
| `driverinfo` | GET | string | Driver identification string. |
| `driverversion` | GET | string | Driver version string. |
| `interfaceversion` | GET | int | `4`. |
| `name` | GET | string | Device name. |
| `supportedactions` | GET | array | Always `[]` (no custom actions). |
| `devicestate` | GET | array | Aggregated operational state (see §9.4). |
| `connect` | PUT | — | Set `Connected = true`. |
| `disconnect` | PUT | — | Set `Connected = false`. |
| `action` | PUT | — | `1024 NotImplemented`. |
| `commandblind` | PUT | — | `1024 NotImplemented`. |
| `commandbool` | PUT | — | `1024 NotImplemented`. |
| `commandstring` | PUT | — | `1024 NotImplemented`. |

`connect`/`disconnect`/`connected` PUT take no value; they toggle the logical
connection and return success (empty `Value`).

### 9.2 Focuser properties (IFocuserV4)

| Member | Verb | Type | Behaviour |
|---|---|---|---|
| `absolute` | GET | bool | Always `true` (the focuser publishes an absolute position). |
| `ismoving` | GET | bool | `true` while a move/stop is in progress. |
| `maxincrement` | GET | int | Maximum per-move increment (soft-limit range). |
| `maxstep` | GET | int | Maximum absolute position. |
| `position` | GET | int | Current absolute position (STEP counter). |
| `stepsize` | GET | double | `1024 NotImplemented` (not calibrated). |
| `tempcomp` | GET | bool | Always `false` (temperature compensation inactive). |
| `tempcompavailable` | GET | bool | Always `false`. |
| `temperature` | GET | double | Focuser temperature in °C (own DS18B20). |

### 9.3 Focuser methods (IFocuserV4)

| Member | Verb | Parameter | Behaviour |
|---|---|---|---|
| `move` | PUT | `Position` (int) | Move to the absolute `Position`. |
| `halt` | PUT | — | Stop any motion. |
| `tempcomp` | PUT | `TempComp` (bool) | `1024 NotImplemented`. |

`move` returns success (empty `Value`) once the movement is admitted; read the
position back from `position`. `halt` stops motion and returns success.

### 9.4 `devicestate` aggregate

`GET /api/v1/focuser/0/devicestate` returns `Value` as a JSON array of
`{Name, Value}` pairs, all derived from **one** coherent acquisition:

```json
[
  { "Name": "IsMoving", "Value": false },
  { "Name": "Position", "Value": 100000 },
  { "Name": "Temperature", "Value": 22.500000 }
]
```

`Temperature` is omitted when no reading is available. `Position` is omitted when
the counter cannot be represented as the external int32.

## 10. Native data mapping

Where each Focuser value comes from in the standalone firmware (no serial link,
no `mount_panel`):

| Alpaca member | Native source |
|---|---|
| `position` | `motors_current_state().position` (int64 STEP counter, narrowed to int32; error 1025 if out of int32 range) |
| `ismoving` | `state` in `{QUEUED, MOVING, STOPPING}` (the busy states) |
| `absolute` | constant `true` |
| `maxstep` | `motors_max_position()` (`MOTORS_REFERENCE_POSITION + MOTORS_MAX_TRAVEL_STEPS`) |
| `maxincrement` | `motors_max_position() − motors_min_position()` (the full soft-limit range) |
| `move` | `motors_move_by(delta, expected_counter, …)` — absolute target `Position`, guarded by the expected counter |
| `halt` | `motors_stop()` |
| `temperature` | `ds18b20_get_temperature_c()` (own DS18B20; `1024 NotImplemented` when no valid reading) |
| `tempcomp` / `tempcompavailable` | constant `false` |
| `stepsize` | `1024 NotImplemented` (no calibration yet) |

The movement limits are the firmware's own soft limits
(`MOTORS_REFERENCE_POSITION ∓ MOTORS_MAX_TRAVEL_STEPS`, i.e. `[0, 200000]`),
reported directly — never hardcoded.

## 11. `Connected` semantics

**What it means in the ASCOM standard.** `Connected` is the logical link to the
device hardware: a client sets it `true` before use and `false` when done. A
driver must return `Not Connected` (1031) for operations attempted before the
client connects. `Connecting` reports an in-progress (asynchronous) connect.

**What it means in `mount_panel`.** The gateway keeps two separate notions: the
`Connected` property is a client-driven boolean that is *informational only*,
while the `Not Connected` error is actually driven by the *serial link* to the
focuser — not by the flag. Operations fail with 1031 when the serial port is
down, regardless of `Connected`.

**Decision (applied).** The native EAF has no serial link — it *is* the focuser.
The device is **always connected**: `Connected` returns `true`, the
`PUT /connected`, `/connect` and `/disconnect` are accepted no-ops, and
operations **never** answer `Not Connected` (1031). `Connecting` is always
`false` (the device connects instantly).

## 12. Error mapping (domain → Alpaca)

The native firmware maps its internal motor results to Alpaca errors as follows:

| Domain condition | Alpaca error |
|---|---|
| No position reference (`counter_valid == false`) on `move` | `1035 InvalidOperation` |
| Target outside `[min_counter, max_counter]` | `1025 InvalidValue` |
| Focuser busy / disabled / in error state | `1025 InvalidValue` |
| `expected_counter` mismatch (exhausted reconciliation) | `1025 InvalidValue` |
| `Position` not representable as int32 | `1025 InvalidValue` |
| Temperature with no valid reading | `1024 NotImplemented` |
| `stepsize`, `tempcomp` (set), `command*`, `action` | `1024 NotImplemented` |

The distinct `counter_valid == false` → `1035` mapping (rather than a generic
invalid-value) preserves the "reference not established" condition for clients
that distinguish it.

## 13. Concurrency and transaction semantics

- One HTTP request is processed at a time per logical operation; a `move` that
  retries on `COUNTER_CHANGED` is bounded (recommend ≤ 3 reconciliation
  round-trips).
- `ServerTransactionID` is strictly monotonic across all responses.
- The device keeps no client session state beyond the `Connected` flag; the
  idempotency of a `move`/`halt` is the firmware's own responsibility (the motors
  layer's expected-counter guard), not a transaction concern at the HTTP layer.

## 14. Switch V3 — endpoint catalog

Base path: `/api/v1/switch/0`.

The firmware also exposes the focuser motor enable/disable as an ASCOM **Switch**
device (ISwitchV3) with one channel, so N.I.N.A. can release the holding torque
for manual focusing. Channel `0` is "on" while the motor is enabled and "off"
while disabled.

### 14.1 Common device members

Reuses the same handlers as the Focuser (§9.1): `connected`, `connecting`,
`description`, `driverinfo`, `driverversion`, `interfaceversion`, `name`,
`supportedactions`, `connect`, `disconnect`. `name`/`description` return the
Switch's own identity.

### 14.2 Switch channels

| Member | Verb | Type | Behaviour |
|---|---|---|---|
| `maxswitch` | GET | int | `1` (one channel). |
| `getswitch` | GET | bool | Channel 0 state — `true` while the motor is enabled. |
| `setswitch` | PUT | `Id`, `State` | Enable (`true`) or disable (`false`) the motor. |
| `getswitchname` | GET | string | `"Focuser Motor"`. |
| `getswitchdescription` | GET | string | Human-readable description. |
| `getswitchvalue` | GET | double | `1.0` when enabled, `0.0` when disabled. |
| `minswitchvalue` / `maxswitchvalue` | GET | double | `0.0` / `1.0`. |
| `switchstep` | GET | double | `1.0`. |
| `canwrite` | GET | bool | `true`. |
| `setswitchname` | PUT | — | No-op (the name is fixed). |
| `setswitchvalue` | PUT | `Value` | Enable (`≠ 0`) or disable (`0`). |
| `canasync` | GET | bool | `false` (no async). |
| `setasync` / `setasyncvalue` | PUT | — | `1024 NotImplemented`. |
| `cancelasync` | PUT | — | No-op. |
| `statechangecomplete` | GET | bool | `true`. |

### 14.3 Native data mapping

| Alpaca member | Native source |
|---|---|
| `getswitch` | `motors_is_enabled()` |
| `setswitch` / `setswitchvalue` | `motors_set_enabled(bool)` |
| `getswitchvalue` | `1.0` / `0.0` from `motors_is_enabled()` |

The switch and the physical button (`BUTTON_FOCUSER_ENABLE_GPIO`) share the same
state, so `getswitch` reflects changes made by either.
