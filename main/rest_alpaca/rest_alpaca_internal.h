#pragma once

#include "config.h"

#include <esp_http_server.h>
#include <stdbool.h>
#include <stdint.h>

/* ─── Alpaca identity (values from config.h) ─── */
#define ALPACA_SERVER_DESCRIPTION ALPACA_DEVICE_NAME " \xe2\x80\x94 Focuser Controller"

#define ALPACA_MAX_URI_HANDLERS   64

/* ─── ASCOM error numbers ─── */
#define ALPACA_ERR_NOT_IMPLEMENTED    1024
#define ALPACA_ERR_INVALID_VALUE      1025
#define ALPACA_ERR_NOT_CONNECTED      1031
#define ALPACA_ERR_INVALID_OPERATION  1035

/* ─── Response helpers ─── */
void rest_alpaca_response_value(httpd_req_t *req, const char *value_json,
                           uint32_t client_transaction_id, uint32_t server_tx);
void rest_alpaca_response_value_dynamic(httpd_req_t *req, const char *value_json,
                                   uint32_t client_transaction_id, uint32_t server_tx);
void rest_alpaca_response_ok(httpd_req_t *req,
                        uint32_t client_transaction_id, uint32_t server_tx);
void rest_alpaca_response_error(httpd_req_t *req, int error_number,
                           const char *message,
                           uint32_t client_transaction_id, uint32_t server_tx);

/* ─── Parameter parsing ─── */
uint32_t rest_alpaca_get_client_transaction_id(httpd_req_t *req);
char *rest_alpaca_get_form_param(httpd_req_t *req, const char *key);
bool rest_alpaca_get_form_float(httpd_req_t *req, const char *key, float *out);
bool rest_alpaca_get_form_bool(httpd_req_t *req, const char *key, bool *out);
bool rest_alpaca_get_form_int(httpd_req_t *req, const char *key, int *out);
uint32_t rest_alpaca_next_server_tx(void);
void rest_alpaca_read_body(httpd_req_t *req);
