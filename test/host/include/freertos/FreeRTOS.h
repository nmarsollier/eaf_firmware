#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Minimal FreeRTOS mock for the host test harness. The harness is
 * single-threaded: critical sections are no-ops, the queue is a fixed ring
 * buffer, the semaphore is a counter, and task creation is recorded but never
 * runs (the test drives the motion task via motors_motion_process_one). */

typedef int BaseType_t;
typedef uint32_t TickType_t;
typedef void *TaskHandle_t;
typedef void *QueueHandle_t;
typedef void *SemaphoreHandle_t;

#define pdTRUE   ((BaseType_t)1)
#define pdFALSE  ((BaseType_t)0)
#define pdPASS   ((BaseType_t)1)
#define pdFAIL   ((BaseType_t)0)

#define portMAX_DELAY      ((TickType_t)0xffffffffUL)
#define portTICK_PERIOD_MS 1
#define pdMS_TO_TICKS(ms)  ((TickType_t)(ms))

/* Spinlock — no-op in the single-threaded host build. */
typedef struct { int locked; } portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED { 0 }
#define portENTER_CRITICAL(mux) ((void)(mux))
#define portEXIT_CRITICAL(mux)  ((void)(mux))

/* Queue */
QueueHandle_t xQueueCreate(uint32_t length, uint32_t item_size);
BaseType_t xQueueSendToBack(QueueHandle_t q, const void *item, TickType_t ticks);
BaseType_t xQueueReceive(QueueHandle_t q, void *out, TickType_t ticks);
BaseType_t xQueueReset(QueueHandle_t q);

/* Semaphore */
SemaphoreHandle_t xSemaphoreCreateBinary(void);
SemaphoreHandle_t xSemaphoreCreateMutex(void);
BaseType_t xSemaphoreGive(SemaphoreHandle_t sem);
BaseType_t xSemaphoreTake(SemaphoreHandle_t sem, TickType_t ticks);
BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t sem, BaseType_t *woken);

/* Task */
BaseType_t xTaskCreatePinnedToCore(void (*fn)(void *), const char *name,
                                   uint32_t stack, void *arg, uint32_t prio,
                                   TaskHandle_t *handle, int core);

/* Test knobs (defined in stubs.c). */
extern uint32_t stub_pulses;       /* STEP pulses emitted via rmt_transmit */
extern bool stub_queue_fail_put;   /* when set, xQueueSendToBack returns pdFAIL */
extern void (*stub_pre_tx_done_hook)(void); /* fired in rmt_transmit before the done callback */
extern int stub_en_pin;            /* last TMC_EN_GPIO level (1 = disabled) */
extern void (*stub_en_high_hook)(void); /* fired when EN is driven HIGH */
extern void (*stub_queue_reset_hook)(void); /* fired in xQueueReset before clearing */
extern bool stub_rmt_skip_done;   /* when set, rmt_transmit skips the done callback once */
extern bool stub_rmt_disabled;    /* set when rmt_disable is called */
extern bool stub_mutex_create_fail; /* when set, xSemaphoreCreateMutex returns NULL */
extern bool stub_gpio_config_fail;  /* when set, gpio_config returns an error */
extern int stub_gpio_level_writes;  /* count of gpio_set_level calls */
extern bool stub_rmt_disable_fail;  /* when set, rmt_disable returns an error */
int stub_queue_count(QueueHandle_t q);
