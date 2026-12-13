/* Runtime - runtime_loop.c
 *
 * Purpose: run the periodic board cycle — the essential control in one task and
 * the secondary sensor/LED in another, so a blocking peripheral never delays the
 * control path (EAF04). Motor motion runs in its own task (motors_motion_task).
 */
#include "runtime.h"

#include "esp_log.h"
#include "esp_system.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "buttons.h"
#include "ds18b20.h"
#include "led.h"
#include "motors.h"
#include "tmc.h"
#if CONFIG_TINYUSB_CDC_ENABLED
#include "proto.h"
#endif

/* Nominal period of both runtime tasks. This is a scheduling target, not a
 * deadline guarantee: vTaskDelayUntil() schedules in absolute ticks but does not
 * guarantee a task runs exactly on schedule, and the effective period must be
 * validated on hardware. */
#define MAIN_LOOP_PERIOD_MS            200
#define MAIN_TASK_STACK_SIZE           4096
#define MAIN_CONTROL_TASK_PRIORITY     5
#define MAIN_PERIPHERAL_TASK_PRIORITY  4
/* Core 1 — shared with the motion task (priority 23). Both runtime tasks sit
 * well below it, so sensor/LED I/O never pre-empts step generation. Core 0 is
 * left to the USB tasks (TinyUSB 20, RX 19), so a blocked peripheral can never
 * delay protocol dispatch. */
#define MAIN_TASK_CORE                 1

/* Probe the TMC2209 (external-power sense) once per this many control ticks
 * (~1 s at the 200 ms nominal period). */
#define POWER_PROBE_INTERVAL_TICKS     5

static const char *TAG = "RUNTIME_LOOP";

/*
 * Essential control: button polling, the TMC2209 power probe and protocol
 * housekeeping. The blocking 1-wire and LED operations are deliberately kept OUT
 * of this task (they live in the peripheral task below), but the control path is
 * not hard real-time either: the TMC2209 UART probe is a synchronous transaction
 * and power-loss recovery can block on the motion task's settle wait.
 */
static void runtime_control_tick(unsigned int *tick) {
    if (++*tick >= POWER_PROBE_INTERVAL_TICKS) {
        *tick = 0;
        motors_update_power(tmc2209_probe());
    }

    buttons_update();
#if CONFIG_TINYUSB_CDC_ENABLED
    proto_poll();
#endif
}

/*
 * Secondary sensor read + LED update. These may block on synchronous 1-wire/RMT
 * transactions (a stuck 1-wire bus waits up to ~1 s on the RMT RX done queue,
 * the LED up to ~100 ms on rmt_tx_wait_all_done). Isolated in a separate,
 * lower-priority task so none of that delays the control task.
 */
static void runtime_peripheral_tick(void) {
    ds18b20_update();
    led_update();
}

static void control_task(void *arg) {
    (void) arg;
    const TickType_t period = pdMS_TO_TICKS(MAIN_LOOP_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();
    unsigned int tick = 0;

    while (true) {
        runtime_control_tick(&tick);
        vTaskDelayUntil(&last_wake, period);
    }
}

static void peripheral_task(void *arg) {
    (void) arg;
    const TickType_t period = pdMS_TO_TICKS(MAIN_LOOP_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        runtime_peripheral_tick();
        vTaskDelayUntil(&last_wake, period);
    }
}

/*
 * Business use case: start the runtime tasks in the background.
 *
 * A transient task-creation failure is retried a bounded number of times; if
 * every attempt fails the device is rebooted rather than left partially
 * operational. A permanent failure simply reboots again after the next boot's
 * retries (residual risk: a repeated reboot loop under a permanent failure).
 * Reboot is coherent here because the focuser re-declares its position reference
 * at boot (motors_init), exactly as on a RESET.
 */
#define MAIN_TASK_CREATE_ATTEMPTS 3
#define MAIN_TASK_CREATE_RETRY_MS 50

static void create_task_or_reboot(void (*fn)(void *), const char *name, uint32_t priority) {
    for (int attempt = 1; attempt <= MAIN_TASK_CREATE_ATTEMPTS; attempt++) {
        if (xTaskCreatePinnedToCore(fn, name, MAIN_TASK_STACK_SIZE, NULL,
                                    priority, NULL, MAIN_TASK_CORE) == pdPASS) {
            return;
        }
        ESP_LOGW(TAG, "%s task creation failed (attempt %d/%d)",
                 name, attempt, MAIN_TASK_CREATE_ATTEMPTS);
        vTaskDelay(pdMS_TO_TICKS(MAIN_TASK_CREATE_RETRY_MS));
    }

    ESP_LOGE(TAG, "%s task creation failed after %d attempts; rebooting",
             name, MAIN_TASK_CREATE_ATTEMPTS);
    esp_restart();
    /* esp_restart() does not return; the loop keeps a hypothetical return from
     * falling through into a partially-initialised runtime. */
    while (1) { }
}

void setup_runtime_start(void) {
    create_task_or_reboot(control_task, "control", MAIN_CONTROL_TASK_PRIORITY);
    create_task_or_reboot(peripheral_task, "peripheral", MAIN_PERIPHERAL_TASK_PRIORITY);
}
