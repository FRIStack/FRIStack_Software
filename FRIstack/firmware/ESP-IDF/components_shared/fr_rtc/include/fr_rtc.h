#pragma once

#include <stdbool.h>
#include "esp_err.h"

typedef struct {
    int slow_clk_src;
} fr_rtc_32k_status_t;

esp_err_t fr_rtc_enable_32k_xtal(bool enable);
fr_rtc_32k_status_t fr_rtc_get_32k_status(void);
void fr_rtc_calibrate_32k(const char* tag);
void fr_rtc_log_32k_status(const char* tag);
