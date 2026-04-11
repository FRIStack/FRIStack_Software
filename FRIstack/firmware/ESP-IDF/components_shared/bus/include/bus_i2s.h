#pragma once

#if defined(BOARD_HAS_I2S) && BOARD_HAS_I2S

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BUS_I2S_MODE_STD = 0,  /* Standard I2S / left-justified / right-justified */
    BUS_I2S_MODE_PDM,      /* PDM — TX (ESP32-S3/C3/S2) or RX */
    /* BUS_I2S_MODE_TDM not yet implemented */
} bus_i2s_mode_t;

typedef enum {
    BUS_I2S_DIR_RX     = 0,
    BUS_I2S_DIR_TX     = 1,
    BUS_I2S_DIR_DUPLEX = 2,
} bus_i2s_dir_t;

typedef struct {
    bus_i2s_mode_t mode;
    bus_i2s_dir_t  dir;
    bool           slave;       /* true = slave (CLK driven externally) */

    int      gpio_bclk;         /* Bit clock (BCLK) / PDM CLK */
    int      gpio_ws;           /* Word select / LRCK */
    int      gpio_din;          /* Data input  (RX side); -1 if TX only */
    int      gpio_dout;         /* Data output (TX side); -1 if RX only */

    uint32_t sample_rate_hz;    /* e.g. 16000, 44100, 48000 */
    uint8_t  bits_per_sample;   /* 16 or 32 */
    uint8_t  channels;          /* 1 = mono, 2 = stereo */

    size_t   dma_buf_len;       /* samples per DMA buffer; 0 = 1024 */
    size_t   dma_buf_count;     /* number of DMA buffers;  0 = 6    */
} bus_i2s_config_t;

/*
 * Initialise the I2S peripheral with the given config.
 * Uses ESP-IDF 5.x i2s_std / i2s_pdm driver APIs.
 */
esp_err_t bus_i2s_init(const bus_i2s_config_t *cfg);
esp_err_t bus_i2s_deinit(void);
bool      bus_i2s_is_ready(void);

/*
 * Read audio samples into `buf` (RX or DUPLEX mode required).
 * `bytes_read` is filled with the actual number of bytes received.
 */
esp_err_t bus_i2s_read(void *buf, size_t len,
                        size_t *bytes_read, TickType_t timeout);

/*
 * Write audio samples from `buf` (TX or DUPLEX mode required).
 * `bytes_written` is filled with the actual number of bytes sent.
 */
esp_err_t bus_i2s_write(const void *buf, size_t len,
                         size_t *bytes_written, TickType_t timeout);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_HAS_I2S */
