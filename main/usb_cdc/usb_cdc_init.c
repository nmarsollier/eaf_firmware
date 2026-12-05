/* USB CDC — usb_cdc_init.c — TinyUSB CDC-ACM device installation. */
#include "usb_cdc.h"
#include "usb_cdc_internal.h"

#include "esp_log.h"
#include "esp_private/usb_phy.h"
#include "freertos/task.h"

#include "tinyusb.h"
#include "tinyusb_cdc_acm.h"
#include "tinyusb_default_config.h"
#include "class/cdc/cdc_device.h"   /* tud_cdc_n_read_flush */

static const char *TAG = "USB_CDC_INIT";

static usb_cdc_conn_fn s_conn_fn;
static void *s_conn_arg;

/* Connection state, guarded by usb_cdc_conn_lock. */
portMUX_TYPE usb_cdc_conn_lock = portMUX_INITIALIZER_UNLOCKED;
uint32_t usb_cdc_conn_generation;
bool usb_cdc_conn_connected;
bool usb_cdc_conn_disconnect_pending;
bool usb_cdc_conn_reconnect_pending;

/* The connection generation last applied by the RX task.  RX-task-owned. */
static uint32_t s_applied_generation;

/* CDC_EVENT_RX callback — runs in the TinyUSB task context.  It only posts
 * the semaphore so the RX task wakes and drains the FIFO; no CDC API is called
 * from here (flush/read from a callback is explicitly discouraged). */
static void usb_cdc_rx_event(int itf, cdcacm_event_t *event) {
    (void) itf;
    (void) event;
    if (usb_cdc_rx_sem != NULL) {
        xSemaphoreGive(usb_cdc_rx_sem);
    }
}

/* CDC_EVENT_LINE_STATE_CHANGED — the host opened or closed the serial port.
 * Runs in the TinyUSB task: it only records the transition and wakes the RX
 * task, which applies it (and clears the TX FIFO on reconnect). */
static void usb_cdc_line_state(int itf, cdcacm_event_t *event) {
    (void) itf;
    usb_cdc_conn_transition(event->line_state_changed_data.dtr);
}

void usb_cdc_conn_transition(bool dtr) {
    portENTER_CRITICAL(&usb_cdc_conn_lock);
    if (dtr != usb_cdc_conn_connected) {
        usb_cdc_conn_connected = dtr;
        usb_cdc_conn_generation++;
        /* Record the direction so a coalesced disconnect/reconnect still gets
         * both cleanups when the RX task applies the transition. */
        if (dtr) {
            usb_cdc_conn_reconnect_pending = true;
        } else {
            usb_cdc_conn_disconnect_pending = true;
        }
    }
    portEXIT_CRITICAL(&usb_cdc_conn_lock);
    if (usb_cdc_rx_sem != NULL) {
        xSemaphoreGive(usb_cdc_rx_sem);
    }
}

void usb_cdc_conn_reset(void) {
    portENTER_CRITICAL(&usb_cdc_conn_lock);
    usb_cdc_conn_generation = 0;
    usb_cdc_conn_connected = false;
    usb_cdc_conn_disconnect_pending = false;
    usb_cdc_conn_reconnect_pending = false;
    portEXIT_CRITICAL(&usb_cdc_conn_lock);
    s_applied_generation = 0;
}

void usb_cdc_set_conn_callback(usb_cdc_conn_fn cb, void *arg) {
    s_conn_fn = cb;
    s_conn_arg = arg;
}

uint32_t usb_cdc_connection_generation(void) {
    uint32_t gen;
    portENTER_CRITICAL(&usb_cdc_conn_lock);
    gen = usb_cdc_conn_generation;
    portEXIT_CRITICAL(&usb_cdc_conn_lock);
    return gen;
}

bool usb_cdc_conn_current(uint32_t generation) {
    bool ok;
    portENTER_CRITICAL(&usb_cdc_conn_lock);
    ok = usb_cdc_conn_connected && (usb_cdc_conn_generation == generation);
    portEXIT_CRITICAL(&usb_cdc_conn_lock);
    return ok;
}

/* Apply pending connection transitions, in the RX task, and return the
 * generation the session/parser now corresponds to.  A transition may be a
 * disconnect, a reconnect, or both since the last apply; each gets its own
 * cleanup (RX flush on disconnect, TX reset on reconnect), and the protocol
 * callback resets both the session and the parser. */
uint32_t usb_cdc_apply_conn_change(void) {
    uint32_t gen;
    bool connected;
    bool disconnect_pending;
    bool reconnect_pending;
    portENTER_CRITICAL(&usb_cdc_conn_lock);
    gen = usb_cdc_conn_generation;
    connected = usb_cdc_conn_connected;
    disconnect_pending = usb_cdc_conn_disconnect_pending;
    reconnect_pending = usb_cdc_conn_reconnect_pending;
    usb_cdc_conn_disconnect_pending = false;
    usb_cdc_conn_reconnect_pending = false;
    portEXIT_CRITICAL(&usb_cdc_conn_lock);

    if (gen != s_applied_generation) {
        s_applied_generation = gen;

        if (disconnect_pending) {
            /* Disconnect: clear residual RX bytes from the superseded session,
             * before any new session bytes can arrive. */
            tud_cdc_n_read_flush(TINYUSB_CDC_ACM_0);
        }
        if (reconnect_pending) {
            /* Reconnect: clear any stale TX frame so it cannot leak into the
             * new session's byte stream.  The RX FIFO is left alone here so a
             * legitimate immediate HANDSHAKE is not discarded. */
            usb_cdc_tx_reset();
        }
        if (s_conn_fn != NULL) {
            s_conn_fn(connected, s_conn_arg);
        }
    }
    return gen;
}

esp_err_t usb_cdc_init(void) {
    /* Descriptors are left NULL so esp_tinyusb supplies the Kconfig-driven
     * CDC device/configuration/string descriptors (CDC class + custom
     * VID/PID/strings from sdkconfig.defaults). */
    tinyusb_config_t cfg = TINYUSB_DEFAULT_CONFIG();
    /* Keep the TinyUSB task on core 0: the motion task owns core 1 at priority
     * 23 and would starve it.  Priority 20 sits below the motion task (so
     * STOP's RMT teardown never races USB) and above the RX task (19). */
    cfg.task.xCoreID = 0;
    cfg.task.priority = 20;

    usb_cdc_rx_sem = xSemaphoreCreateBinary();
    usb_cdc_tx_mutex = xSemaphoreCreateMutex();
    if (usb_cdc_rx_sem == NULL || usb_cdc_tx_mutex == NULL) {
        ESP_LOGE(TAG, "failed to create sync primitives");
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = tinyusb_driver_install(&cfg);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "tinyusb_driver_install: %s", esp_err_to_name(err));
        return err;
    }
    /* ESP_ERR_INVALID_STATE means the driver is already installed — just init
     * CDC below. */

    tinyusb_config_cdcacm_t acm_cfg = {
        .cdc_port = TINYUSB_CDC_ACM_0,
        .callback_rx = usb_cdc_rx_event,
        .callback_rx_wanted_char = NULL,
        .callback_line_state_changed = usb_cdc_line_state,
        .callback_line_coding_changed = NULL,
    };
    err = tinyusb_cdcacm_init(&acm_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "tinyusb_cdcacm_init: %s", esp_err_to_name(err));
        return err;
    }

    usb_cdc_rx_task_start();

    ESP_LOGI(TAG, "CDC-ACM serial device started");
    return ESP_OK;
}

esp_err_t usb_cdc_prepare_download(void) {
    esp_err_t err = tinyusb_driver_uninstall();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Unable to stop TinyUSB: %s", esp_err_to_name(err));
        return err;
    }
    // Let the host observe a disconnect before assigning the shared PHY to ROM USB.
    vTaskDelay(pdMS_TO_TICKS(100));
    usb_phy_config_t config = {
        .controller = USB_PHY_CTRL_SERIAL_JTAG,
        .target = USB_PHY_TARGET_INT,
    };
    usb_phy_handle_t phy = NULL;
    err = usb_new_phy(&config, &phy);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Unable to prepare download USB: %s", esp_err_to_name(err));
    }
    // Keep the PHY active across the CPU reset; ROM will take ownership.
    return err;
}
