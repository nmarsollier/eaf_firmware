/* rest_alpaca_management.c — Alpaca management API. */
#include "rest_alpaca.h"
#include "rest_alpaca_internal.h"

#include <stdio.h>
#include <string.h>

esp_err_t rest_alpaca_management_apiversions_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"Value\":[1],\"ErrorNumber\":0,"
                       "\"ErrorMessage\":\"\",\"ClientTransactionID\":0,"
                       "\"ServerTransactionID\":0}");
    return ESP_OK;
}

esp_err_t rest_alpaca_management_description_handler(httpd_req_t *req) {
    char buf[512];
    snprintf(buf, sizeof(buf),
        "{\"Value\":{"
        "\"ServerName\":\"%s\","
        "\"Manufacturer\":\"%s\","
        "\"ManufacturerVersion\":\"%s\","
        "\"Location\":\"Embedded\""
        "},"
        "\"ErrorNumber\":0,\"ErrorMessage\":\"\","
        "\"ClientTransactionID\":0,\"ServerTransactionID\":0}",
        ALPACA_SERVER_NAME, ALPACA_SERVER_NAME, ALPACA_DRIVER_VERSION);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, buf, strlen(buf));
    return ESP_OK;
}

esp_err_t rest_alpaca_management_configureddevices_handler(httpd_req_t *req) {
    char buf[768];
    snprintf(buf, sizeof(buf),
        "{\"Value\":[{"
        "\"DeviceName\":\"%s\","
        "\"DeviceType\":\"%s\","
        "\"DeviceNumber\":%d,"
        "\"UniqueID\":\"%s\""
        "},{"
        "\"DeviceName\":\"%s\","
        "\"DeviceType\":\"%s\","
        "\"DeviceNumber\":%d,"
        "\"UniqueID\":\"%s\""
        "}],"
        "\"ErrorNumber\":0,\"ErrorMessage\":\"\","
        "\"ClientTransactionID\":0,\"ServerTransactionID\":0}",
        ALPACA_DEVICE_NAME, ALPACA_DEVICE_TYPE,
        ALPACA_DEVICE_NUMBER, ALPACA_UNIQUE_ID,
        ALPACA_SWITCH_DEVICE_NAME, ALPACA_SWITCH_DEVICE_TYPE,
        ALPACA_SWITCH_DEVICE_NUMBER, ALPACA_SWITCH_UNIQUE_ID);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, buf, strlen(buf));
    return ESP_OK;
}
