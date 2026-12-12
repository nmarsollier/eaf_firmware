/* rest_alpaca_server.c — Alpaca HTTP server (Focuser V4 + management + service). */
#include "rest_alpaca.h"
#include "rest_alpaca_internal.h"

#include <esp_http_server.h>
#include <esp_log.h>
#include <netinet/tcp.h>
#include <lwip/sockets.h>

static const char *TAG = "REST_ALPACA_SERVER";

#define FOCUSER_PATH "/api/v1/focuser/0"
#define SWITCH_PATH  "/api/v1/switch/0"

static void register_get(httpd_handle_t server, const char *uri,
                         esp_err_t (*handler)(httpd_req_t *)) {
    httpd_uri_t u = { .uri = uri, .method = HTTP_GET, .handler = handler, .user_ctx = NULL };
    httpd_register_uri_handler(server, &u);
}

static void register_put(httpd_handle_t server, const char *uri,
                         esp_err_t (*handler)(httpd_req_t *)) {
    httpd_uri_t u = { .uri = uri, .method = HTTP_PUT, .handler = handler, .user_ctx = NULL };
    httpd_register_uri_handler(server, &u);
}

static void register_post(httpd_handle_t server, const char *uri,
                          esp_err_t (*handler)(httpd_req_t *)) {
    httpd_uri_t u = { .uri = uri, .method = HTTP_POST, .handler = handler, .user_ctx = NULL };
    httpd_register_uri_handler(server, &u);
}

/* Disable Nagle on accepted sockets — the httpd emits a response as several
 * small TCP segments; Nagle would stall each behind the previous ACK on the
 * USB-NCM link. */
static esp_err_t open_nodelay(httpd_handle_t hd, int sockfd) {
    (void) hd;
    int nodelay = 1;
    setsockopt(sockfd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));
    return ESP_OK;
}

void rest_alpaca_server_start(void) {
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = ALPACA_DEFAULT_PORT;
    config.max_uri_handlers = ALPACA_MAX_URI_HANDLERS;
    config.max_open_sockets = 14;
    config.lru_purge_enable = true;
    config.ctrl_port = 32769;
    config.core_id = 0;
    /* Above main_loop (5); below lwIP (18). */
    config.task_priority = 10;
    config.open_fn = open_nodelay;

    esp_err_t result = httpd_start(&server, &config);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start Alpaca server: %s", esp_err_to_name(result));
        return;
    }

    /* ─── Management API ─── */
    register_get(server, "/management/apiversions", rest_alpaca_management_apiversions_handler);
    register_get(server, "/management/v1/apiversions", rest_alpaca_management_apiversions_handler);
    register_get(server, "/management/description", rest_alpaca_management_description_handler);
    register_get(server, "/management/v1/description", rest_alpaca_management_description_handler);
    register_get(server, "/management/configureddevices", rest_alpaca_management_configureddevices_handler);
    register_get(server, "/management/v1/configureddevices", rest_alpaca_management_configureddevices_handler);

    /* ─── Common device endpoints ─── */
    register_get(server, FOCUSER_PATH "/connected", rest_alpaca_connected_handler);
    register_put(server, FOCUSER_PATH "/connected", rest_alpaca_connected_put_handler);
    register_put(server, FOCUSER_PATH "/connect", rest_alpaca_connect_handler);
    register_put(server, FOCUSER_PATH "/disconnect", rest_alpaca_disconnect_handler);
    register_get(server, FOCUSER_PATH "/connecting", rest_alpaca_connecting_handler);
    register_get(server, FOCUSER_PATH "/description", rest_alpaca_description_handler);
    register_get(server, FOCUSER_PATH "/driverinfo", rest_alpaca_driverinfo_handler);
    register_get(server, FOCUSER_PATH "/driverversion", rest_alpaca_driverversion_handler);
    register_get(server, FOCUSER_PATH "/interfaceversion", rest_alpaca_interfaceversion_handler);
    register_get(server, FOCUSER_PATH "/name", rest_alpaca_name_handler);
    register_get(server, FOCUSER_PATH "/supportedactions", rest_alpaca_supportedactions_handler);
    register_get(server, FOCUSER_PATH "/devicestate", rest_alpaca_devicestate_handler);

    /* ─── Focuser properties ─── */
    register_get(server, FOCUSER_PATH "/absolute", rest_alpaca_absolute_handler);
    register_get(server, FOCUSER_PATH "/ismoving", rest_alpaca_ismoving_handler);
    register_get(server, FOCUSER_PATH "/maxincrement", rest_alpaca_maxincrement_handler);
    register_get(server, FOCUSER_PATH "/maxstep", rest_alpaca_maxstep_handler);
    register_get(server, FOCUSER_PATH "/position", rest_alpaca_position_handler);
    register_get(server, FOCUSER_PATH "/stepsize", rest_alpaca_stepsize_handler);
    register_get(server, FOCUSER_PATH "/tempcomp", rest_alpaca_tempcomp_handler);
    register_get(server, FOCUSER_PATH "/tempcompavailable", rest_alpaca_tempcompavailable_handler);
    register_get(server, FOCUSER_PATH "/temperature", rest_alpaca_temperature_handler);

    /* ─── Focuser methods + legacy device methods ─── */
    register_put(server, FOCUSER_PATH "/move", rest_alpaca_move_handler);
    register_put(server, FOCUSER_PATH "/halt", rest_alpaca_halt_handler);
    register_put(server, FOCUSER_PATH "/tempcomp", rest_alpaca_tempcomp_put_handler);
    register_put(server, FOCUSER_PATH "/commandblind", rest_alpaca_commandblind_handler);
    register_put(server, FOCUSER_PATH "/commandbool", rest_alpaca_commandbool_handler);
    register_put(server, FOCUSER_PATH "/commandstring", rest_alpaca_commandstring_handler);
    register_put(server, FOCUSER_PATH "/action", rest_alpaca_action_handler);

    /* ─── Switch device (manual-focus motor enable) ─── */
    register_get(server, SWITCH_PATH "/connected", rest_alpaca_connected_handler);
    register_put(server, SWITCH_PATH "/connected", rest_alpaca_connected_put_handler);
    register_put(server, SWITCH_PATH "/connect", rest_alpaca_connect_handler);
    register_put(server, SWITCH_PATH "/disconnect", rest_alpaca_disconnect_handler);
    register_get(server, SWITCH_PATH "/connecting", rest_alpaca_connecting_handler);
    register_get(server, SWITCH_PATH "/description", rest_alpaca_switch_description_handler);
    register_get(server, SWITCH_PATH "/driverinfo", rest_alpaca_driverinfo_handler);
    register_get(server, SWITCH_PATH "/driverversion", rest_alpaca_driverversion_handler);
    register_get(server, SWITCH_PATH "/interfaceversion", rest_alpaca_interfaceversion_handler);
    register_get(server, SWITCH_PATH "/name", rest_alpaca_switch_name_handler);
    register_get(server, SWITCH_PATH "/supportedactions", rest_alpaca_supportedactions_handler);
    register_get(server, SWITCH_PATH "/devicestate", rest_alpaca_switch_devicestate_handler);

    register_get(server, SWITCH_PATH "/maxswitch", rest_alpaca_switch_maxswitch_handler);
    register_get(server, SWITCH_PATH "/getswitch", rest_alpaca_switch_getswitch_handler);
    register_put(server, SWITCH_PATH "/setswitch", rest_alpaca_switch_setswitch_handler);
    register_get(server, SWITCH_PATH "/getswitchname", rest_alpaca_switch_getswitchname_handler);
    register_get(server, SWITCH_PATH "/getswitchdescription", rest_alpaca_switch_getswitchdescription_handler);
    register_get(server, SWITCH_PATH "/getswitchvalue", rest_alpaca_switch_getswitchvalue_handler);
    register_get(server, SWITCH_PATH "/minswitchvalue", rest_alpaca_switch_minswitchvalue_handler);
    register_get(server, SWITCH_PATH "/maxswitchvalue", rest_alpaca_switch_maxswitchvalue_handler);
    register_get(server, SWITCH_PATH "/switchstep", rest_alpaca_switch_switchstep_handler);
    register_get(server, SWITCH_PATH "/canwrite", rest_alpaca_switch_canwrite_handler);
    register_put(server, SWITCH_PATH "/setswitchname", rest_alpaca_switch_setswitchname_handler);
    register_put(server, SWITCH_PATH "/setswitchvalue", rest_alpaca_switch_setswitchvalue_handler);
    register_get(server, SWITCH_PATH "/canasync", rest_alpaca_switch_canasync_handler);
    register_put(server, SWITCH_PATH "/setasync", rest_alpaca_switch_setasync_handler);
    register_put(server, SWITCH_PATH "/setasyncvalue", rest_alpaca_switch_setasyncvalue_handler);
    register_put(server, SWITCH_PATH "/cancelasync", rest_alpaca_switch_cancelasync_handler);
    register_get(server, SWITCH_PATH "/statechangecomplete", rest_alpaca_switch_statechangecomplete_handler);

    /* ─── Service endpoint: enter ROM download (flash) mode ─── */
    register_post(server, "/service/flash", rest_alpaca_service_flash_handler);

    ESP_LOGI(TAG, "Alpaca server started on port %d", ALPACA_DEFAULT_PORT);
}
