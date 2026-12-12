# main component — sources and REQUIRES grouped by module.
set(main_srcs
        "main.c"

        "led/led_init.c"
        "led/led_state.c"
        "led/led_beacon.c"
        "led/led_update.c"

        "tmc/tmc_init.c"
        "tmc/tmc_get_initialized.c"

        "motors/motors_init.c"
        "motors/motors_hw.c"
        "motors/motors_rmt.c"
        "motors/motors_command_queue.c"
        "motors/motors_motion_task.c"
        "motors/motors_current_state.c"
        "motors/motors_transition.c"
        "motors/motors_error.c"
        "motors/motors_power.c"
        "motors/motors_move.c"
        "motors/motors_stop.c"
        "motors/motors_enable.c"

        "ds18b20/ds18b20_init.c"
        "ds18b20/ds18b20_read.c"
        "ds18b20/ds18b20_parse.c"

        "buttons/buttons.c"

        "usb_net/usb_net_init.c"
        "usb_net/usb_net_data.c"
        "usb_net/usb_net_tx.c"
        "usb_net/usb_net_descriptors.c"

        "udp_alpaca/udp_alpaca.c"

        "bootloader/bootloader.c"

        "alpaca_bridge/alpaca_bridge.c"

        "rest_alpaca/rest_alpaca_helpers.c"
        "rest_alpaca/rest_alpaca_server.c"
        "rest_alpaca/rest_alpaca_common.c"
        "rest_alpaca/rest_alpaca_properties.c"
        "rest_alpaca/rest_alpaca_methods.c"
        "rest_alpaca/rest_alpaca_devicestate.c"
        "rest_alpaca/rest_alpaca_management.c"
        "rest_alpaca/rest_alpaca_service.c"
        "rest_alpaca/rest_alpaca_switch.c"

        "runtime/runtime_setup.c"
        "runtime/runtime_loop.c"
)

idf_component_register(
        SRCS ${main_srcs}

        INCLUDE_DIRS
        "."
        "config"
        "led"
        "tmc"
        "motors"
        "ds18b20"
        "buttons"
        "usb_net"
        "udp_alpaca"
        "bootloader"
        "alpaca_bridge"
        "rest_alpaca"
        "runtime"

        REQUIRES
        esp_timer
        nvs_flash
        esp_http_server
        esp_netif
        esp_event
        esp_driver_gpio
        esp_driver_uart
        esp_driver_rmt
)
