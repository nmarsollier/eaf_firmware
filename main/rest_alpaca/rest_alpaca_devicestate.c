/* rest_alpaca_devicestate.c — DeviceState aggregate.
 *
 * Returns every Focuser operational property in one call as a JSON array of
 * {"Name","Value"} pairs, derived from a single motors_current_state() read so
 * IsMoving and Position reflect one acquisition.
 */
#include "rest_alpaca.h"
#include "rest_alpaca_internal.h"
#include "alpaca_bridge.h"

#include <stdio.h>

esp_err_t rest_alpaca_devicestate_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();

    AlpacaFocuserState s;
    alpaca_bridge_get_focuser_state(&s);

    char buf[512];
    int n = snprintf(buf, sizeof(buf),
        "["
        "{\"Name\":\"IsMoving\",\"Value\":%s},"
        "{\"Name\":\"Position\",\"Value\":%lld}"
        ,
        s.is_moving ? "true" : "false",
        (long long) s.position);
    int used = n;

    if (s.temperature_valid) {
        n = snprintf(buf + used, sizeof(buf) - used,
            ",{\"Name\":\"Temperature\",\"Value\":%.6f}",
            (double) s.temperature_c);
        used += n;
    }

    n = snprintf(buf + used, sizeof(buf) - used, "]");
    used += n;

    if (used < 0 || used >= (int) sizeof(buf)) {
        rest_alpaca_response_value(req, "[]", cid, stx);
        return ESP_OK;
    }

    rest_alpaca_response_value_dynamic(req, buf, cid, stx);
    return ESP_OK;
}
