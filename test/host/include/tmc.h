#pragma once

#include <stdbool.h>
#include "esp_err.h"

typedef enum { TMC_NOT_INIT = 0, TMC_OK, TMC_ERROR } TmcStatus;
typedef enum { TMC_ERROR_NONE = 0 } TmcError;

esp_err_t tmc2209_hw_init(void);
bool tmc2209_probe(void);
esp_err_t tmc2209_reinit(void);
bool tmc2209_is_initialized(void);
TmcStatus tmc2209_get_status(void);
TmcError tmc2209_get_error(void);
const char *tmc2209_status_to_string(TmcStatus s);
const char *tmc2209_error_to_string(TmcError e);
