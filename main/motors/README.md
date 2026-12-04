# Motors — focuser motor subsystem

Authoritative description of the focuser motor layer. The C source is the source
of truth for behaviour; this document summarises the design and its invariants.

## State machine

| From | To | Trigger | Effect |
|---|---|---|---|
| DISABLED | READY | enable | re-declares the reference, bumps the reference epoch |
| READY | QUEUED | reserve | valid move (not error/busy/disabled, counter matches) |
| QUEUED | MOVING | motion task starts | generation-guarded |
| QUEUED / MOVING | READY | release | move done / aborted / skipped; generation-guarded |
| READY / QUEUED / MOVING | STOPPING | STOP admitted | bumps the stop generation |
| STOPPING | READY | stop done | after the motion task settles |
| READY / QUEUED / MOVING | DISABLED | disable | bumps the stop generation; `counter_valid` = false |
| any | ERROR | power loss / hardware fault | bumps the stop generation; `counter_valid` = false |
| ERROR | READY | power return (enable intent true) | re-declares the reference, bumps the reference epoch |
| ERROR | DISABLED | power return (enable intent false) | `counter_valid` stays false |

Statuses: `DISABLED` (EN released, no motion), `READY` (accepts a move),
`QUEUED` (reserved, waiting for the motion task), `MOVING` (executing),
`STOPPING` (cancelling; admission blocked), `ERROR` (recoverable power loss or
latched hardware fault).

- `MOTORS_STATUS_STOPPING` is a transient state: entered atomically with the stop
  generation bump, it blocks new reservations until the motion task settles and
  the STOP publishes `READY`.
- `ERROR` is **not** exclusively unrecoverable: an external 12 V power loss is
  recoverable (power return re-initialises the TMC and re-declares the
  reference); a hardware fault (`motors_enter_hardware_fault`) is latched until
  reboot.

## Synchronization

Two primitives, always acquired in the order **control mutex → state spinlock**
and never the reverse:

1. **control mutex** (`motors_control_mutex`, a FreeRTOS mutex) — serialises the
   complete control operations: STOP, ENABLE, DISABLE and power recovery. It is
   held across the blocking settle wait (the motion task's idle token), so it
   must be a mutex, not the spinlock.
2. **`motors_state_lock`** (spinlock) — guards `MotorsState` (`status`,
   `position`, `counter_valid`, `reservation_generation`) and the shared flags
   (`s_enabled`, `s_hardware_fault`, `s_power_ok`). Short critical sections only;
   no blocking, no FreeRTOS calls inside.

The motion task never takes the control mutex, so a control operation waiting on
it cannot deadlock.

Ownership:

- `s_enabled`, `s_hardware_fault`, `s_power_ok` — read/written under
  `motors_state_lock` (getters take the lock; `motors_has_hardware_fault_locked`
  is the lock-held variant).
- `s_power_fault` — owned by `motors_update_power` (under the control mutex) plus
  boot-time init.
- `motors_stop_generation`, `motors_reference_epoch` — read/written under
  `motors_state_lock`.

## Reservation ownership, generations and epochs

- **Reservation** (`motors_transition_reserve`) atomically checks error/busy,
  the expected counter, the zero-delta no-op and disabled, then transitions
  READY→QUEUED under `motors_state_lock`, capturing the **stop generation**, the
  **reference epoch** and the **position** into the command.
- **Stop generation** (`motors_stop_generation`) increments on STOP, DISABLE and ERROR
  admission; a command is valid only while its generation matches. The release
  and the QUEUED→MOVING transition are generation-guarded, so a stale command can
  never overwrite ERROR/DISABLED or a newer reservation.
- **Reservation generation** (`reservation_generation` in `MotorsState`) records
  which generation the current reservation belongs to, so a settle/release can
  verify it is releasing the reservation it means to.
- **Reference epoch** (`motors_reference_epoch`) increments only on reference
  re-declaration (enable and power recovery). `add_position` accounts emitted
  steps only while `counter_valid` is set **and** the command's reference epoch is
  unchanged — a normal STOP keeps its partial-step accounting, while an obsolete
  motion cannot modify a newly re-declared reference.

## Motion

- **`expected_counter` is validated atomically** with the reservation (in
  `motors_transition_reserve`), returning `MOTOR_ERR_COUNTER_CHANGED` when it
  does not match the reserved position.
- **Absolute targets** — the command stores the absolute destination computed
  from the reserved position; the motion task does not re-derive a relative
  target at execution. The relative delta is guarded against int64 overflow
  (`|delta| ≤ UINT32_MAX`).
- **Soft limits** — the destination must lie in `[min_counter, max_counter]`
  (`MOTORS_REFERENCE_POSITION ∓ MOTORS_MAX_TRAVEL_STEPS`), enforced at enqueue.

## STOP, ENABLE/DISABLE and counter validity

- **STOP** admits `STOPPING` (bumping the generation) before clearing the queue,
  then waits for the motion task's idle token and publishes `READY`. It stays
  `DISABLED` if the axis was disabled; a settle timeout latches a hardware fault.
- **ENABLE/DISABLE** are serialised by the control mutex. Disabling admits
  `DISABLED` before releasing torque (so no MOVE can be admitted mid-disable) and
  then stops the motion task. Enabling re-declares the reference
  (`position = MOTORS_REFERENCE_POSITION`, `counter_valid = true`) and bumps the
  reference epoch; it does **not** restore torque while a latched hardware fault
  is present.
- **`counter_valid`** is true at boot and after enable (and after a power recovery
  to READY); false after disable, power loss, a recovery to DISABLED, or a
  hardware fault (the reference is no longer trustworthy).

## Power faults and hardware faults

- **Recoverable power fault** — `motors_update_power(false)` →
  `motors_enter_error_state` admits ERROR without latching. On power return the
  TMC is re-initialised; the axis recovers to READY (re-declaring the reference)
  only when the enable intent is true, otherwise to DISABLED with `counter_valid`
  still false.
- **Latched hardware fault** — `motors_enter_hardware_fault` atomically sets the
  latch, bumps the generation, admits ERROR, clears `counter_valid`, releases
  torque (EN high), and is never cleared by recovery (only reboot). Recovery
  checks the latch atomically under `motors_state_lock`.

## GPIO initialization and RMT

- **`s_hw_ready`** gates `motors_hw_set_enabled`/`motors_hw_set_direction`; it is
  set only after `gpio_config` succeeds, so a partial init failure never drives
  unconfigured pins. The initial enable is performed after the guard is set.
- **RMT buffer** — the STEP symbol buffer is a motion-task-owned `static`, so it
  never expires. On a 5 s done-semaphore timeout, `motors_rmt_transmit` calls
  `rmt_disable()` (and logs a disable failure) before returning `ESP_ERR_TIMEOUT`,
  which the motion task turns into a latched hardware fault.

## Safety invariants

1. READY implies no motion is pending and the counter is accounted.
2. No MOVE admission during STOP (STOPPING), disable or recovery.
3. Physical enable and logical status agree after a completed control operation
   (and a latched fault holds the driver disabled).
4. Old motion cannot modify a new reference (reference epoch + `counter_valid`).
5. A latched hardware fault cannot be cleared by recovery.
6. No spinlock is held across a blocking call; the motion task can finish while a
   control operation waits on it.
