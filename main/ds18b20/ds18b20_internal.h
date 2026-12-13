/* ds18b20_internal.h — internal API shared among the ds18b20 files. */

#pragma once

#include <stdint.h>

#include "config.h"
#include "onewire_bus.h"
#include "ds18b20.h"

#include "freertos/portmacro.h"

/* ── DS18B20 commands ─────────────────────────────────────── */

#define DS18B20_CMD_CONVERT_TEMP       0x44
#define DS18B20_CMD_READ_SCRATCHPAD    0xBE

/* ── DS18B20 timing (datasheet) ───────────────────────────── */

/* 12-bit conversion takes up to 750 ms. */
#define DS18B20_CONVERT_TIME_US  750000

/* Bus-creation retry: a failed onewire_new_bus_rmt() (e.g. the RMT channels it
 * needs temporarily unavailable) is retried at most this often. Bounded so a
 * permanent failure stays cheap and never disturbs the focuser. */
#define DS18B20_BUS_RETRY_INTERVAL_US  1000000

/* ── Sensor state ─────────────────────────────────────────── */

typedef struct {
    portMUX_TYPE lock;           /* serialises the shared fields below */
    onewire_bus_handle_t bus;
    bool converting;            /* a conversion is in flight */
    int64_t convert_started_us; /* when the in-flight conversion started */
    int64_t last_read_us;       /* when the last read cycle started (cadence gate) */
    int64_t next_bus_retry_us;  /* when the next bus-creation retry may run (0 = now) */
    bool valid;                 /* a valid (CRC-checked) reading is cached */
    float temperature_c;        /* last cached temperature */
    uint32_t consecutive_failures; /* failed read cycles in a row */
    bool fault;                 /* persistent fault (see ds18b20_has_fault) */
} Ds18b20Sensor;

extern Ds18b20Sensor ds18b20_sensor;

/* Create the 1-wire bus on DS18B20_GPIO.  On failure the handle stays NULL and
 * no resource is retained.  Shared by ds18b20_init() and the bus-recovery path
 * in ds18b20_update(). */
esp_err_t ds18b20_bus_create(void);
