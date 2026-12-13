/* Proto — proto_capabilities.c — CAPABILITIES: static identity and scale.
 *
 * The handshake already carries the identity (device_type, device_id,
 * firmware_version, boot_id); CAPABILITIES adds the focuser's mechanical scale
 * and capability flags, read from config.h and the motors soft limits so the
 * client derives every expectation without a second source of constants.
 */
#include "proto_internal.h"

/* Capability flags, LSB first (§7.3): relative_move, signed_counter, stop,
 * enable, local_buttons, tmc_uart, temperature_sensor. */
static int proto_capability_flags(void) {
    return (1 << 0) | (1 << 1) | (1 << 2) | (1 << 3)
         | (1 << 4) | (1 << 5) | (1 << 9);
}

void proto_handle_capabilities(uint32_t id, const proto_csv_field_t *fields, int n) {
    (void) fields;
    if (n != 2) {
        proto_send_result(PROTO_CMD_CAPABILITIES, id, PROTO_RESULT_INVALID_REQUEST);
        return;
    }

    char buf[PROTO_RESPONSE_BUF_SIZE];
    proto_csv_writer_t w;
    proto_csv_writer_init(&w, buf, sizeof(buf));
    proto_csv_writer_append(&w, "%u,%lu,%u", PROTO_CMD_CAPABILITIES,
                            (unsigned long) id, PROTO_RESULT_OK);

    proto_csv_put_text(&w, DEVICE_NAME, PROTO_TEXT_MAX_NAME);
    proto_csv_put_enum(&w, proto_capability_flags());
    proto_csv_put_u32(&w, (uint32_t) MICROSTEPS);
    proto_csv_put_u32(&w, (uint32_t) MOTORS_MAX_SPEED_HZ);
    proto_csv_put_i64(&w, (int64_t) MOTORS_REFERENCE_POSITION);
    proto_csv_put_u32(&w, (uint32_t) MOTORS_MAX_TRAVEL_STEPS);
    proto_csv_put_i64(&w, motors_min_position());
    proto_csv_put_i64(&w, motors_max_position());

    proto_send_writer(&w);
}
