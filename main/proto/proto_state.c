/* Proto — proto_state.c — STATE: a coherent snapshot of the focuser.
 *
 * Position and status are read from motors_current_state() under one spinlock;
 * the driver/power/operation figures are read individually (each atomic, but
 * not under one lock, so a transition between reads can leave a momentarily
 * stale combination — strictly more consistent than the old two-request read).
 * The temperature is read as its own coherent snapshot (ds18b20_get_state).
 */
#include "proto_internal.h"

#include "ds18b20.h"

/* Three-value fault code (§5.2): latched hardware fault takes precedence over
 * a recoverable power loss. */
static int proto_fault_wire(MotorsStatus status) {
    if (motors_has_hardware_fault()) {
        return 2;
    }
    if (motors_status_is_error(status)) {
        return 1;
    }
    return 0;
}

void proto_handle_state(uint32_t id, const proto_csv_field_t *fields, int n) {
    (void) fields;
    if (n != 2) {
        proto_send_result(PROTO_CMD_STATE, id, PROTO_RESULT_INVALID_REQUEST);
        return;
    }

    MotorsState ms = motors_current_state();
    Ds18b20State sensor;
    ds18b20_get_state(&sensor);

    char buf[PROTO_RESPONSE_BUF_SIZE];
    proto_csv_writer_t w;
    proto_csv_writer_init(&w, buf, sizeof(buf));
    proto_csv_writer_append(&w, "%u,%lu,%u", PROTO_CMD_STATE,
                            (unsigned long) id, PROTO_RESULT_OK);

    proto_csv_put_u32(&w, proto_boot_id());
    proto_csv_put_enum(&w, proto_state_wire(ms.status));
    proto_csv_put_i64(&w, ms.position);
    proto_csv_put_bool(&w, ms.counter_valid);
    proto_csv_put_bool(&w, motors_is_enabled());
    proto_csv_put_bool(&w, motors_has_power());
    proto_csv_put_bool(&w, tmc2209_is_initialized());
    proto_csv_put_enum(&w, proto_fault_wire(ms.status));
    proto_csv_put_enum(&w, proto_operation_status());
    proto_csv_put_bool(&w, sensor.valid);
    proto_csv_put_f32(&w, sensor.valid ? sensor.temperature_c : 0.0f, 2);
    proto_csv_put_bool(&w, sensor.fault);

    proto_send_writer(&w);
}
