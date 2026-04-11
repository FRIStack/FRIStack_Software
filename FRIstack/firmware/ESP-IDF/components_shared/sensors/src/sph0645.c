#include "sph0645.h"

#if defined(BOARD_HAS_I2S) && BOARD_HAS_I2S

#include <math.h>
#include "esp_log.h"
#include "bus_i2s.h"

static const char *TAG = "sph0645";

static bool s_ready = false;

esp_err_t sph0645_init(const sph0645_config_t *cfg)
{
    if (!cfg)    return ESP_ERR_INVALID_ARG;
    if (s_ready) return ESP_OK;

    /*
     * SPH0645 requires standard I2S, RX only, 32-bit words, mono.
     * The mic is always master-clock-driven (slave = false here means
     * the ESP32 generates BCLK and WS).
     */
    bus_i2s_config_t i2s_cfg = {
        .mode           = BUS_I2S_MODE_STD,
        .dir            = BUS_I2S_DIR_RX,
        .slave          = false,
        .gpio_bclk      = cfg->gpio_bclk,
        .gpio_ws        = cfg->gpio_ws,
        .gpio_din       = cfg->gpio_din,
        .gpio_dout      = -1,
        .sample_rate_hz = (cfg->sample_rate_hz > 0) ? cfg->sample_rate_hz : 16000,
        .bits_per_sample = 32,
        .channels       = 1,
        .dma_buf_len    = 0,   /* use bus default (1024) */
        .dma_buf_count  = 0,   /* use bus default (6)    */
    };

    esp_err_t err = bus_i2s_init(&i2s_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "bus_i2s_init failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "SPH0645 ready @ %u Hz", (unsigned)i2s_cfg.sample_rate_hz);
    s_ready = true;
    return ESP_OK;
}

esp_err_t sph0645_deinit(void)
{
    if (!s_ready) return ESP_OK;
    esp_err_t err = bus_i2s_deinit();
    s_ready = false;
    return err;
}

bool sph0645_is_ready(void) { return s_ready; }

esp_err_t sph0645_read_raw(int32_t *buf, size_t samples,
                            size_t *samples_read, TickType_t timeout)
{
    if (!s_ready)     return ESP_ERR_INVALID_STATE;
    if (!buf || !samples_read) return ESP_ERR_INVALID_ARG;

    size_t bytes_read = 0;
    esp_err_t err = bus_i2s_read(buf, samples * sizeof(int32_t),
                                  &bytes_read, timeout);
    *samples_read = bytes_read / sizeof(int32_t);
    return err;
}

esp_err_t sph0645_read_pcm(int32_t *buf, size_t samples,
                            size_t *samples_read, TickType_t timeout)
{
    if (!s_ready)     return ESP_ERR_INVALID_STATE;
    if (!buf || !samples_read) return ESP_ERR_INVALID_ARG;

    /* Read raw words in-place, then convert. */
    esp_err_t err = sph0645_read_raw(buf, samples, samples_read, timeout);
    if (err != ESP_OK) return err;

    /*
     * SPH0645 data is in bits [31:14] of each 32-bit word.
     * Arithmetic right-shift by 14 yields a signed 18-bit value
     * in the range [-131072, +131071].
     */
    for (size_t i = 0; i < *samples_read; i++) {
        buf[i] = buf[i] >> 14;
    }
    return ESP_OK;
}

uint32_t sph0645_rms(const int32_t *raw_buf, size_t samples)
{
    if (!raw_buf || samples == 0) return 0;

    uint64_t sum_sq = 0;
    for (size_t i = 0; i < samples; i++) {
        int32_t s = raw_buf[i] >> 14;   /* convert to 18-bit signed */
        sum_sq += (uint64_t)((int64_t)s * s);
    }
    return (uint32_t)sqrtf((float)(sum_sq / samples));
}

#endif /* BOARD_HAS_I2S */
