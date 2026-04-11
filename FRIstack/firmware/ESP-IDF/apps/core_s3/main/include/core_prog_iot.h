#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Configure PIN_HDR_RST and PIN_HDR_BOOT as outputs (both deasserted).
 * Call once in app_main before any reset/download operations.
 */
esp_err_t core_prog_iot_init(void);

/* Pull RST low briefly — IOT boots normally. */
esp_err_t core_prog_iot_reset_normal(void);

/*
 * Enter ROM download mode:
 *   Assert BOOT, pulse RST, release BOOT.
 * After this returns, switch USB to HD and open esptool.
 */
esp_err_t core_prog_iot_reset_download(void);

#ifdef __cplusplus
}
#endif
