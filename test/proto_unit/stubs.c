/*
 * Host stubs for the PROTO01 dispatch test: a controllable focuser motors/tmc
 * state, the ESP/CDC primitives the proto layer depends on, and call counters
 * for idempotency/rejection checks.  No hardware.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "config.h"
#include "ds18b20.h"
#include "motors.h"
#include "tmc.h"
#include "proto_line.h"
#include "usb_cdc.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_random.h"

/* ── controllable motors/tmc state ───────────────────────────────── */

static MotorsStatus s_status = MOTORS_STATUS_READY;
static int64_t s_position = MOTORS_REFERENCE_POSITION;
static bool s_counter_valid = true;
static bool s_enabled = true;
static bool s_power = true;
static bool s_hardware_fault = false;
static MotorResultCode s_move_result = MOTOR_OK;
static MotorResultCode s_stop_result = MOTOR_OK;
static MotorResultCode s_enable_result = MOTOR_OK;

int g_move_calls = 0;
int g_stop_calls = 0;
int g_enable_calls = 0;

void stub_motors_reset(void) {
    s_status = MOTORS_STATUS_READY;
    s_position = MOTORS_REFERENCE_POSITION;
    s_counter_valid = true;
    s_enabled = true;
    s_power = true;
    s_hardware_fault = false;
    s_move_result = MOTOR_OK;
    s_stop_result = MOTOR_OK;
    s_enable_result = MOTOR_OK;
}

void stub_motors_set_status(MotorsStatus st) { s_status = st; }
void stub_motors_set_position(int64_t p) { s_position = p; }
void stub_motors_set_hardware_fault(bool f) { s_hardware_fault = f; }
void stub_motors_set_move_result(MotorResultCode r) { s_move_result = r; }
void stub_motors_set_stop_result(MotorResultCode r) { s_stop_result = r; }
void stub_motors_set_enable_result(MotorResultCode r) { s_enable_result = r; }

/* ── motors stubs ────────────────────────────────────────────────── */

MotorsState motors_current_state(void) {
    MotorsState s = {
        .position = s_position,
        .counter_valid = s_counter_valid,
        .status = s_status,
        .reservation_generation = 0,
    };
    return s;
}

MotorResultCode motors_move_by(int64_t steps, int64_t expected_counter,
                               bool has_expected, int64_t *position_out) {
    (void) steps;
    (void) expected_counter;
    (void) has_expected;
    g_move_calls++;
    if (position_out != NULL) {
        *position_out = s_position;
    }
    return s_move_result;
}

MotorResultCode motors_stop(void) {
    g_stop_calls++;
    return s_stop_result;
}

MotorResultCode motors_set_enabled(bool enabled) {
    g_enable_calls++;
    s_enabled = enabled;
    return s_enable_result;
}

bool motors_is_enabled(void) { return s_enabled; }
bool motors_has_power(void) { return s_power; }
bool motors_has_hardware_fault(void) { return s_hardware_fault; }
bool motors_status_is_error(MotorsStatus st) { return st == MOTORS_STATUS_ERROR; }
bool motors_status_is_busy(MotorsStatus st) {
    return st == MOTORS_STATUS_QUEUED || st == MOTORS_STATUS_MOVING
        || st == MOTORS_STATUS_STOPPING;
}

int64_t motors_min_position(void) {
    return (int64_t) MOTORS_REFERENCE_POSITION - (int64_t) MOTORS_MAX_TRAVEL_STEPS;
}

int64_t motors_max_position(void) {
    return (int64_t) MOTORS_REFERENCE_POSITION + (int64_t) MOTORS_MAX_TRAVEL_STEPS;
}

/* ── tmc stub ────────────────────────────────────────────────────── */

bool tmc2209_is_initialized(void) { return true; }

/* ── ds18b20 stub ────────────────────────────────────────────────── */

static Ds18b20State s_sensor_state = {
    .valid = true,
    .temperature_c = 20.5f,
    .fault = false,
};

void ds18b20_get_state(Ds18b20State *out) {
    if (out != NULL) {
        *out = s_sensor_state;
    }
}

void stub_ds18b20_set(bool valid, float temperature_c, bool fault) {
    s_sensor_state.valid = valid;
    s_sensor_state.temperature_c = temperature_c;
    s_sensor_state.fault = fault;
}

/* ── ESP / CDC stubs ─────────────────────────────────────────────── */

uint32_t esp_random(void) {
    return 0xDEADBEEFu;
}

/* usb_cdc_send accumulates responses so the tests can assert count and order. */
#define STUB_MAX_RESPONSES 64
static char s_responses[STUB_MAX_RESPONSES][PROTO_MAX_LINE + 2];
static int s_response_count;
static bool s_send_fail = false;

void stub_send_fail(bool fail) { s_send_fail = fail; }

bool usb_cdc_send(const uint8_t *data, size_t len, uint32_t generation) {
    (void) generation;
    if (s_send_fail) {
        return false;
    }
    if (len + 1 > sizeof(s_responses[0]) || s_response_count >= STUB_MAX_RESPONSES) {
        return false;
    }
    memcpy(s_responses[s_response_count], data, len);
    s_responses[s_response_count][len] = '\0';
    s_response_count++;
    return true;
}

int usb_cdc_prepare_download(void) {
    return 0; /* ESP_OK */
}

/* Connection generation: the test bumps it to simulate a disconnect. */
static uint32_t s_conn_generation = 0;

uint32_t usb_cdc_connection_generation(void) {
    return s_conn_generation;
}

void stub_conn_generation_bump(void) {
    s_conn_generation++;
}

void stub_conn_generation_reset(void) {
    s_conn_generation = 0;
}

const char *stub_response_at(int i) {
    return (i >= 0 && i < s_response_count) ? s_responses[i] : "";
}

const char *stub_response(void) {
    return s_response_count > 0 ? s_responses[s_response_count - 1] : "";
}

int stub_response_count(void) {
    return s_response_count;
}

void stub_response_clear(void) {
    s_response_count = 0;
}

static int64_t s_clock_us = 0;

int64_t esp_timer_get_time(void) {
    return s_clock_us;
}

void stub_set_time(int64_t us) {
    s_clock_us = us;
}

int g_timer_create_calls = 0;
int g_timer_delete_calls = 0;
static bool s_timer_create_fail = false;
static bool s_timer_start_fail = false;

void stub_timer_create_fail(bool fail) { s_timer_create_fail = fail; }
void stub_timer_start_fail(bool fail) { s_timer_start_fail = fail; }
void stub_timer_reset(void) {
    g_timer_create_calls = 0;
    g_timer_delete_calls = 0;
    s_timer_create_fail = false;
    s_timer_start_fail = false;
}

int esp_timer_create(const esp_timer_create_args_t *args, esp_timer_handle_t *out) {
    (void) args;
    g_timer_create_calls++;
    if (s_timer_create_fail) {
        return -1;
    }
    if (out != NULL) {
        *out = (esp_timer_handle_t) 1;
    }
    return 0;
}

int esp_timer_start_once(esp_timer_handle_t timer, uint64_t timeout_us) {
    (void) timer;
    (void) timeout_us;
    if (s_timer_start_fail) {
        return -1;
    }
    return 0;
}

int esp_timer_delete(esp_timer_handle_t timer) {
    (void) timer;
    g_timer_delete_calls++;
    return 0;
}

void esp_restart(void) {
    /* counted via g_reset_calls in the test driver; no-op here */
}

int g_reset_calls = 0;
