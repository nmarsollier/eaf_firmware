#pragma once
#include "esp_err.h"
typedef struct { int controller; int target; } usb_phy_config_t;
typedef void *usb_phy_handle_t;
#define USB_PHY_CTRL_SERIAL_JTAG 0
#define USB_PHY_TARGET_INT       0
esp_err_t usb_new_phy(const usb_phy_config_t *config, usb_phy_handle_t *handle);
