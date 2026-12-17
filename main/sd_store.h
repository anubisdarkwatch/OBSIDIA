#pragma once
#include "esp_err.h"
#include "rf_scales.h"
#include "freq_engine.h"

esp_err_t sd_store_init(void);
void sd_store_log_tick(const rf_state_t *rf, const freq_state_t *fq);
void sd_store_log_trackid(const freq_state_t *fq);
