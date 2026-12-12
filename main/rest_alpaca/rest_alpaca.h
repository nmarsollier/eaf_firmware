#pragma once

#include <esp_http_server.h>

/* Start the Alpaca REST server (Focuser V4 + management + service). */
void rest_alpaca_server_start(void);

/* ─── Common device handlers (IAscomDevice) ─── */
esp_err_t rest_alpaca_connected_handler(httpd_req_t *req);
esp_err_t rest_alpaca_connected_put_handler(httpd_req_t *req);
esp_err_t rest_alpaca_connect_handler(httpd_req_t *req);
esp_err_t rest_alpaca_disconnect_handler(httpd_req_t *req);
esp_err_t rest_alpaca_connecting_handler(httpd_req_t *req);
esp_err_t rest_alpaca_description_handler(httpd_req_t *req);
esp_err_t rest_alpaca_driverinfo_handler(httpd_req_t *req);
esp_err_t rest_alpaca_driverversion_handler(httpd_req_t *req);
esp_err_t rest_alpaca_interfaceversion_handler(httpd_req_t *req);
esp_err_t rest_alpaca_name_handler(httpd_req_t *req);
esp_err_t rest_alpaca_supportedactions_handler(httpd_req_t *req);
esp_err_t rest_alpaca_devicestate_handler(httpd_req_t *req);

/* ─── Focuser properties (IFocuserV4) ─── */
esp_err_t rest_alpaca_absolute_handler(httpd_req_t *req);
esp_err_t rest_alpaca_ismoving_handler(httpd_req_t *req);
esp_err_t rest_alpaca_maxincrement_handler(httpd_req_t *req);
esp_err_t rest_alpaca_maxstep_handler(httpd_req_t *req);
esp_err_t rest_alpaca_position_handler(httpd_req_t *req);
esp_err_t rest_alpaca_stepsize_handler(httpd_req_t *req);
esp_err_t rest_alpaca_tempcomp_handler(httpd_req_t *req);
esp_err_t rest_alpaca_tempcompavailable_handler(httpd_req_t *req);
esp_err_t rest_alpaca_temperature_handler(httpd_req_t *req);

/* ─── Focuser methods (IFocuserV4) + legacy device methods ─── */
esp_err_t rest_alpaca_move_handler(httpd_req_t *req);
esp_err_t rest_alpaca_halt_handler(httpd_req_t *req);
esp_err_t rest_alpaca_tempcomp_put_handler(httpd_req_t *req);
esp_err_t rest_alpaca_commandblind_handler(httpd_req_t *req);
esp_err_t rest_alpaca_commandbool_handler(httpd_req_t *req);
esp_err_t rest_alpaca_commandstring_handler(httpd_req_t *req);
esp_err_t rest_alpaca_action_handler(httpd_req_t *req);

/* ─── Management handlers ─── */
esp_err_t rest_alpaca_management_apiversions_handler(httpd_req_t *req);
esp_err_t rest_alpaca_management_description_handler(httpd_req_t *req);
esp_err_t rest_alpaca_management_configureddevices_handler(httpd_req_t *req);

/* ─── Switch handlers (manual-focus motor enable) ─── */
esp_err_t rest_alpaca_switch_name_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_description_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_maxswitch_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_getswitch_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_setswitch_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_getswitchname_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_getswitchdescription_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_getswitchvalue_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_minswitchvalue_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_maxswitchvalue_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_switchstep_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_canwrite_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_setswitchname_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_setswitchvalue_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_canasync_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_setasync_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_setasyncvalue_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_cancelasync_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_statechangecomplete_handler(httpd_req_t *req);
esp_err_t rest_alpaca_switch_devicestate_handler(httpd_req_t *req);

/* ─── Service handler ─── */
esp_err_t rest_alpaca_service_flash_handler(httpd_req_t *req);
