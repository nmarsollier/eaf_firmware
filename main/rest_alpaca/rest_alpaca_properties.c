/* rest_alpaca_properties.c — IFocuserV4 properties. */
#include "rest_alpaca.h"
#include "rest_alpaca_internal.h"
#include "alpaca_bridge.h"

#include <stdint.h>
#include <stdio.h>

/* Absolute — always true (the focuser publishes an absolute position). */
esp_err_t rest_alpaca_absolute_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_value(req, "true", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_ismoving_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_value(req, alpaca_bridge_get_is_moving() ? "true" : "false", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_maxincrement_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    char buf[32];
    snprintf(buf, sizeof(buf), "%lld", (long long) alpaca_bridge_get_max_increment());
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_maxstep_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    char buf[32];
    snprintf(buf, sizeof(buf), "%lld", (long long) alpaca_bridge_get_max_step());
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_position_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();

    int64_t position = alpaca_bridge_get_position();
    if (position > INT32_MAX || position < INT32_MIN) {
        rest_alpaca_response_error(req, ALPACA_ERR_INVALID_VALUE,
                              "Position unrepresentable", cid, stx);
        return ESP_OK;
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "%lld", (long long) position);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}

/* StepSize — not calibrated yet. */
esp_err_t rest_alpaca_stepsize_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_error(req, ALPACA_ERR_NOT_IMPLEMENTED,
                          "StepSize not calibrated", cid, stx);
    return ESP_OK;
}

/* TempComp / TempCompAvailable — temperature compensation inactive. */
esp_err_t rest_alpaca_tempcomp_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_value(req, "false", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_tempcompavailable_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();
    rest_alpaca_response_value(req, "false", cid, stx);
    return ESP_OK;
}

esp_err_t rest_alpaca_temperature_handler(httpd_req_t *req) {
    uint32_t cid = rest_alpaca_get_client_transaction_id(req);
    uint32_t stx = rest_alpaca_next_server_tx();

    float t;
    if (!alpaca_bridge_get_temperature(&t)) {
        rest_alpaca_response_error(req, ALPACA_ERR_NOT_IMPLEMENTED,
                              "No temperature sensor available", cid, stx);
        return ESP_OK;
    }
    char buf[64];
    snprintf(buf, sizeof(buf), "%.6f", (double) t);
    rest_alpaca_response_value(req, buf, cid, stx);
    return ESP_OK;
}
