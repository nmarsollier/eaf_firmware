/* rest_alpaca_common.c — IAscomDevice common members (Focuser). */
#include "rest_alpaca.h"
#include "rest_alpaca_internal.h"
#include "alpaca_bridge.h"

#include <stdio.h>

/* Connected (GET) — always true: the embedded device is always connected. */
esp_err_t rest_alpaca_connected_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_value(req, alpaca_bridge_get_connected() ? "true" : "false", cid, stx);
    return ESP_OK;
}

/* Connected (PUT) — accepted but a no-op (the device is always connected). */
esp_err_t rest_alpaca_connected_put_handler(httpd_req_t *req) {
    rest_alpaca_read_body(req);
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    bool connected = false;
    if (!rest_alpaca_get_form_bool(req, "Connected", &connected)) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE, "Invalid Connected", cid, stx);
        return ESP_OK;
    }
    (void) connected;
    rest_alpaca_response_ok(req, cid, stx);
    return ESP_OK;
}

/* Connect / Disconnect — legacy no-ops. */
esp_err_t rest_alpaca_connect_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_ok(req, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_disconnect_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_ok(req, cid, stx);
    return ESP_OK;
}

/* Connecting — always false (connection is instantaneous). */
esp_err_t rest_alpaca_connecting_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_value(req, "false", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_description_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    char buf[128];
    snprintf(buf, sizeof(buf), "\"%s\"", ALPACA_SERVER_DESCRIPTION);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_driverinfo_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    char buf[128];
    snprintf(buf, sizeof(buf), "\"%s\"", ALPACA_DRIVER_INFO);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_driverversion_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    char buf[64];
    snprintf(buf, sizeof(buf), "\"%s\"", ALPACA_DRIVER_VERSION);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_interfaceversion_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", ALPACA_INTERFACE_VERSION);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_name_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    char buf[128];
    snprintf(buf, sizeof(buf), "\"%s\"", ALPACA_DEVICE_NAME);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_supportedactions_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_value(req, "[]", cid, stx);
    return ESP_OK;
}
