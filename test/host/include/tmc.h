#pragma once

#include <stdbool.h>
#include "esp_err.h"

esp_err_t tmc2209_hw_init(void);
bool tmc2209_probe(void);
esp_err_t tmc2209_reinit(void);
bool tmc2209_is_initialized(void);
