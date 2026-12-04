#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

typedef struct {
    uint16_t duration0 : 15;
    uint16_t level0    : 1;
    uint16_t duration1 : 15;
    uint16_t level1    : 1;
} rmt_symbol_word_t;

typedef void *rmt_channel_handle_t;
typedef void *rmt_encoder_handle_t;

typedef struct {
    int gpio_num;
    int clk_src;
    uint32_t resolution_hz;
    uint32_t mem_block_symbols;
    int trans_queue_depth;
    int intr_priority;
} rmt_tx_channel_config_t;

typedef struct {} rmt_copy_encoder_config_t;
typedef struct { int loop_count; } rmt_transmit_config_t;
typedef struct {} rmt_tx_done_event_data_t;

typedef struct {
    bool (*on_trans_done)(rmt_channel_handle_t, const rmt_tx_done_event_data_t *, void *);
} rmt_tx_event_callbacks_t;

#define RMT_CLK_SRC_DEFAULT 0
#define IRAM_ATTR

esp_err_t rmt_new_tx_channel(const rmt_tx_channel_config_t *cfg, rmt_channel_handle_t *out);
esp_err_t rmt_new_copy_encoder(const rmt_copy_encoder_config_t *cfg, rmt_encoder_handle_t *out);
esp_err_t rmt_tx_register_event_callbacks(rmt_channel_handle_t ch, const rmt_tx_event_callbacks_t *cbs, void *arg);
esp_err_t rmt_enable(rmt_channel_handle_t ch);
esp_err_t rmt_disable(rmt_channel_handle_t ch);
esp_err_t rmt_transmit(rmt_channel_handle_t ch, rmt_encoder_handle_t enc, const void *payload, size_t payload_bytes, const rmt_transmit_config_t *cfg);
esp_err_t rmt_del_channel(rmt_channel_handle_t ch);
esp_err_t rmt_del_encoder(rmt_encoder_handle_t enc);
