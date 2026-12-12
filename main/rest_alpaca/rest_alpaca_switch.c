/* rest_alpaca_switch.c — Alpaca Switch device (manual-focus motor enable).
 *
 * Exposes the focuser motor enable/disable as a single switch channel so
 * N.I.N.A. can release the holding torque for manual focusing. Channel 0 is
 * "on" while the motor is enabled (holding torque) and "off" while disabled
 * (manual focus).
 */
#include "rest_alpaca.h"
#include "rest_alpaca_internal.h"
#include "alpaca_bridge.h"

#include <stdio.h>

/* The switch exposes exactly one channel; Id must be 0. */
static bool switch_id_ok(httpd_req_t *req) {
    int id = 0;
    return rest_alpaca_get_form_int(req, "Id", &id) && id == 0;
}

/* Device name / description — the Switch device's own identity. */
esp_err_t rest_alpaca_switch_name_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    char buf[128];
    snprintf(buf, sizeof(buf), "\"%s\"", ALPACA_SWITCH_DEVICE_NAME);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_description_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    char buf[128];
    snprintf(buf, sizeof(buf), "\"%s\"", ALPACA_SWITCH_DEVICE_NAME);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_maxswitch_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_value(req, "1", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_getswitch_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    rest_alpaca_response_value(req, alpaca_bridge_get_enabled() ? "true" : "false", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_setswitch_handler(httpd_req_t *req) {
    rest_alpaca_read_body(req);
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();

    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    bool state = false;
    if (!rest_alpaca_get_form_bool(req, "State", &state)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid State", cid, stx);
        return ESP_OK;
    }

    AlpacaBridgeResult r = alpaca_bridge_set_enabled(state);
    if (r != ALPACA_BRIDGE_OK) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Focuser error", cid, stx);
        return ESP_OK;
    }
    rest_alpaca_response_ok(req, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_getswitchname_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    char buf[128];
    snprintf(buf, sizeof(buf), "\"%s\"", ALPACA_SWITCH_CHANNEL_NAME);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_getswitchdescription_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    char buf[256];
    snprintf(buf, sizeof(buf), "\"%s\"", ALPACA_SWITCH_CHANNEL_DESC);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_getswitchvalue_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    rest_alpaca_response_value(req, alpaca_bridge_get_enabled() ? "1.0" : "0.0", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_minswitchvalue_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    rest_alpaca_response_value(req, "0.0", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_maxswitchvalue_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    rest_alpaca_response_value(req, "1.0", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_canwrite_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    rest_alpaca_response_value(req, "true", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_switchstep_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    /* Binary switch: value steps from 0 to 1. */
    rest_alpaca_response_value(req, "1.0", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_setswitchname_handler(httpd_req_t *req) {
    rest_alpaca_read_body(req);
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    /* The channel name is fixed — accept the rename as a no-op. */
    rest_alpaca_response_ok(req, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_setswitchvalue_handler(httpd_req_t *req) {
    rest_alpaca_read_body(req);
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    float value = 0.0f;
    if (!rest_alpaca_get_form_float(req, "Value", &value)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Value", cid, stx);
        return ESP_OK;
    }
    AlpacaBridgeResult r = alpaca_bridge_set_enabled(value != 0.0f);
    if (r != ALPACA_BRIDGE_OK) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Focuser error", cid, stx);
        return ESP_OK;
    }
    rest_alpaca_response_ok(req, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_canasync_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    if (!switch_id_ok(req)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Id", cid, stx);
        return ESP_OK;
    }
    rest_alpaca_response_value(req, "false", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_setasync_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_error(req, ALPACA_ERR_NOT_IMPLEMENTED, "Async not supported", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_setasyncvalue_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_error(req, ALPACA_ERR_NOT_IMPLEMENTED, "Async not supported", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_cancelasync_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    /* No async operations — nothing to cancel. */
    rest_alpaca_response_ok(req, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_statechangecomplete_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_value(req, "true", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_switch_devicestate_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();

    char buf[128];
    snprintf(buf, sizeof(buf),
        "[{\"Name\":\"%s\",\"Value\":%s}]",
        ALPACA_SWITCH_CHANNEL_NAME,
        alpaca_bridge_get_enabled() ? "true" : "false");
    rest_alpaca_response_value_dynamic(req, buf, cid, stx);
    return ESP_OK;
}
