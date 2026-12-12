/* Main - main.c
 *
 * Purpose: initialize the runtime subsystems, start the Alpaca servers, then
 * start the main loop.
 */
#include "esp_log.h"
#include "rest_alpaca.h"
#include "runtime.h"
#include "udp_alpaca.h"

static const char *TAG = "MAIN";

void app_main(void) {
    runtime_init();

    rest_alpaca_server_start();
    udp_alpaca_start();

    runtime_start();

    ESP_LOGI(TAG, "Started");
}
