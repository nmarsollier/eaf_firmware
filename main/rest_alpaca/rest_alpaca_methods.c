/* rest_alpaca_methods.c — IFocuserV4 methods + legacy device methods. */
#include "rest_alpaca.h"
#include "rest_alpaca_internal.h"
#include "alpaca_bridge.h"

#include <stdint.h>

/* Map a focuser operation result to an Alpaca error number: a missing position
 * reference is an invalid operation (1035); every other domain rejection is an
 * invalid value (1025). */
static int bridge_error_number(AlpacaBridgeResult r) {
    if (r == ALPACA_BRIDGE_NO_REFERENCE) {
        return ALPACA_ERR_INVALID_OPERATION;
    }
    return ALPACA_ERR_INVALID_VALUE;
}

static const char *bridge_error_message(AlpacaBridgeResult r) {
    switch (r) {
    case ALPACA_BRIDGE_NO_REFERENCE:    return "Position reference not established";
    case ALPACA_BRIDGE_OUT_OF_RANGE:    return "Position out of range";
    case ALPACA_BRIDGE_BUSY:            return "Focuser busy";
    case ALPACA_BRIDGE_DISABLED:        return "Focuser disabled";
    case ALPACA_BRIDGE_COUNTER_CHANGED: return "Position changed, retry";
    case ALPACA_BRIDGE_ERROR:
    default:                            return "Focuser error";
    }
}

/* Move to an absolute Position. */
esp_err_t rest_alpaca_move_handler(httpd_req_t *req) {
    rest_alpaca_read_body(req);
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();

    int position = 0;
    if (!rest_alpaca_get_form_int(req, "Position", &position)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Missing Position", cid, stx);
        return ESP_OK;
    }

    AlpacaBridgeResult r = alpaca_bridge_move_to((int64_t) position);
    if (r != ALPACA_BRIDGE_OK) {
        rest_alpaca_response_error(req, bridge_error_number(r), bridge_error_message(r), cid, stx);
        return ESP_OK;
    }
    rest_alpaca_response_ok(req, cid, stx);
    return ESP_OK;
}

/* Halt — stop any motion. */
esp_err_t rest_alpaca_halt_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();

    AlpacaBridgeResult r = alpaca_bridge_halt();
    if (r != ALPACA_BRIDGE_OK) {
        rest_alpaca_response_error(req, bridge_error_number(r), bridge_error_message(r), cid, stx);
        return ESP_OK;
    }
    rest_alpaca_response_ok(req, cid, stx);
    return ESP_OK;
}

/* TempComp (set) — not implemented. */
esp_err_t rest_alpaca_tempcomp_put_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_error(req, ALPACA_ERR_NOT_IMPLEMENTED,
                          "TempComp not implemented", cid, stx);
    return ESP_OK;
}

/* Legacy device methods — not supported. */
esp_err_t rest_alpaca_commandblind_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_error(req, ALPACA_ERR_NOT_IMPLEMENTED,
                          "CommandBlind not supported", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_commandbool_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_error(req, ALPACA_ERR_NOT_IMPLEMENTED,
                          "CommandBool not supported", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_commandstring_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_error(req, ALPACA_ERR_NOT_IMPLEMENTED,
                          "CommandString not supported", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_action_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_error(req, ALPACA_ERR_NOT_IMPLEMENTED,
                          "Action not supported", cid, stx);
    return ESP_OK;
}
