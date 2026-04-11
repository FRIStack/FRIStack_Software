#pragma once

/*
 * Driver for SPH0645LM4H I2S MEMS microphone (GY-SPH0645 module).
 *
 * The sensor outputs 18-bit audio data left-justified in a 32-bit I2S frame:
 *   bits [31:14] — 18-bit signed PCM (2's complement)
 *   bits [13: 0] — always zero
 *
 * The GY module ties L/R to GND → mic responds on the LEFT channel (WS low).
 *
 * This driver sits on top of bus_i2s and is only compiled when
 * BOARD_HAS_I2S is enabled in the board feature header.
 */

#if defined(BOARD_HAS_I2S) && BOARD_HAS_I2S

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int      gpio_bclk;        /* Bit clock  (BCLK)  → connect to board I2S BCLK */
    int      gpio_ws;          /* Word select (LRCK) → connect to board I2S LRCK */
    int      gpio_din;         /* Data in from mic   → connect to board I2S DIN  */
    uint32_t sample_rate_hz;   /* e.g. 16000, 44100, 48000  (default 16000)      */
} sph0645_config_t;

/* Convenience macro for CORE board pins (BOARD_CORE only). */
#ifdef BOARD_CORE
#include "core_pins.h"
#define SPH0645_CONFIG_CORE_DEFAULT() {          \
    .gpio_bclk      = PIN_I2S_BCLK,             \
    .gpio_ws        = PIN_I2S_LRCK,             \
    .gpio_din       = PIN_I2S_DIN,              \
    .sample_rate_hz = 16000,                    \
}
#endif

/*
 * Initialise the SPH0645. Calls bus_i2s_init() internally.
 * Must be called once before any read functions.
 */
esp_err_t sph0645_init(const sph0645_config_t *cfg);

/*
 * Release the I2S channel. Mirrors bus_i2s_deinit().
 */
esp_err_t sph0645_deinit(void);

bool sph0645_is_ready(void);

/*
 * Read `samples` raw 32-bit I2S words into `buf`.
 * The 18-bit audio data occupies bits [31:14] of each word.
 * `samples_read` receives the number of samples actually captured.
 */
esp_err_t sph0645_read_raw(int32_t *buf, size_t samples,
                            size_t *samples_read, TickType_t timeout);

/*
 * Read `samples` PCM samples into `buf`, each as a signed 18-bit value
 * stored in a 32-bit int (range ±131071).
 * Internally reads raw words and arithmetic-shifts right by 14.
 */
esp_err_t sph0645_read_pcm(int32_t *buf, size_t samples,
                            size_t *samples_read, TickType_t timeout);

/*
 * Compute the RMS level of `samples` raw 32-bit words already captured
 * by sph0645_read_raw(). Returns value in the 18-bit PCM range [0, 131071].
 * Useful for sound-level metering without a separate buffer allocation.
 */
uint32_t sph0645_rms(const int32_t *raw_buf, size_t samples);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_HAS_I2S */
