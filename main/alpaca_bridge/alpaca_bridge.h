#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Alpaca bridge — maps Alpaca Focuser concepts to the focuser domain
 * (motors + ds18b20). It is the only place the Alpaca REST layer calls into
 * the motors / ds18b20 modules, keeping the handlers thin.
 */

/* Result of a focuser operation, mapped to an Alpaca error number by the
 * REST layer (NO_REFERENCE → 1035, everything else → 1025). */
typedef enum {
    ALPACA_BRIDGE_OK = 0,
    ALPACA_BRIDGE_NO_REFERENCE,   /* counter_valid == false */
    ALPACA_BRIDGE_OUT_OF_RANGE,   /* soft-limit violation */
    ALPACA_BRIDGE_BUSY,           /* a move is already in flight */
    ALPACA_BRIDGE_DISABLED,       /* focuser disabled */
    ALPACA_BRIDGE_COUNTER_CHANGED,/* the counter moved since it was read */
    ALPACA_BRIDGE_ERROR,          /* hardware fault / error state */
} AlpacaBridgeResult;

/* Coherent focuser snapshot for the DeviceState aggregate. */
typedef struct {
    bool is_moving;
    int64_t position;
    bool temperature_valid;
    float temperature_c;
} AlpacaFocuserState;

/* Always true — the embedded device is always connected. */
bool alpaca_bridge_get_connected(void);

/* Absolute STEP counter. */
int64_t alpaca_bridge_get_position(void);

bool alpaca_bridge_get_is_moving(void);

/* Soft-limit ceiling and full travel range (Alpaca MaxStep / MaxIncrement). */
int64_t alpaca_bridge_get_max_step(void);
int64_t alpaca_bridge_get_max_increment(void);

/* Move to an absolute position. */
AlpacaBridgeResult alpaca_bridge_move_to(int64_t position);

/* Stop any motion. */
AlpacaBridgeResult alpaca_bridge_halt(void);

/* Focuser enable state (motor holding torque). */
bool alpaca_bridge_get_enabled(void);
AlpacaBridgeResult alpaca_bridge_set_enabled(bool enabled);

/* Focuser temperature (°C) from the onboard DS18B20. */
bool alpaca_bridge_get_temperature(float *out);

/* Fill *out from one motors_current_state() read. */
void alpaca_bridge_get_focuser_state(AlpacaFocuserState *out);
