#include "bus_i2s.h"

#if defined(BOARD_HAS_I2S) && BOARD_HAS_I2S

#include "esp_log.h"
#include "driver/i2s_std.h"
#include "driver/i2s_pdm.h"

static const char *TAG = "bus_i2s";

static i2s_chan_handle_t s_rx = NULL;
static i2s_chan_handle_t s_tx = NULL;
static bool              s_ready = false;

static esp_err_t init_std(const bus_i2s_config_t *cfg)
{
    i2s_role_t role = cfg->slave ? I2S_ROLE_SLAVE : I2S_ROLE_MASTER;
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, role);
    chan_cfg.dma_frame_num = (cfg->dma_buf_len   > 0) ? cfg->dma_buf_len   : 1024;
    chan_cfg.dma_desc_num  = (cfg->dma_buf_count > 0) ? cfg->dma_buf_count : 6;

    /* Duplex: single controller call, both handles share the peripheral. */
    if (cfg->dir == BUS_I2S_DIR_DUPLEX) {
        esp_err_t err = i2s_new_channel(&chan_cfg, &s_tx, &s_rx);
        if (err != ESP_OK) return err;
    } else if (cfg->dir == BUS_I2S_DIR_TX) {
        esp_err_t err = i2s_new_channel(&chan_cfg, &s_tx, NULL);
        if (err != ESP_OK) return err;
    } else {
        esp_err_t err = i2s_new_channel(&chan_cfg, NULL, &s_rx);
        if (err != ESP_OK) return err;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(cfg->sample_rate_hz),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(
                        (i2s_data_bit_width_t)cfg->bits_per_sample,
                        (cfg->channels == 1) ? I2S_SLOT_MODE_MONO
                                             : I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .bclk = cfg->gpio_bclk,
            .ws   = cfg->gpio_ws,
            .dout = (cfg->gpio_dout >= 0) ? cfg->gpio_dout : I2S_GPIO_UNUSED,
            .din  = (cfg->gpio_din  >= 0) ? cfg->gpio_din  : I2S_GPIO_UNUSED,
            .invert_flags = { 0 },
        },
    };

    esp_err_t err;
    if (s_rx) {
        err = i2s_channel_init_std_mode(s_rx, &std_cfg);
        if (err != ESP_OK) return err;
        err = i2s_channel_enable(s_rx);
        if (err != ESP_OK) return err;
    }
    if (s_tx) {
        err = i2s_channel_init_std_mode(s_tx, &std_cfg);
        if (err != ESP_OK) return err;
        err = i2s_channel_enable(s_tx);
        if (err != ESP_OK) return err;
    }
    return ESP_OK;
}

static esp_err_t init_pdm_rx(const bus_i2s_config_t *cfg)
{
    i2s_role_t role = cfg->slave ? I2S_ROLE_SLAVE : I2S_ROLE_MASTER;
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, role);
    chan_cfg.dma_frame_num = (cfg->dma_buf_len   > 0) ? cfg->dma_buf_len   : 1024;
    chan_cfg.dma_desc_num  = (cfg->dma_buf_count > 0) ? cfg->dma_buf_count : 6;

    esp_err_t err = i2s_new_channel(&chan_cfg, NULL, &s_rx);
    if (err != ESP_OK) return err;

    i2s_pdm_rx_config_t pdm_cfg = {
        .clk_cfg  = I2S_PDM_RX_CLK_DEFAULT_CONFIG(cfg->sample_rate_hz),
        .slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(
                        (i2s_data_bit_width_t)cfg->bits_per_sample,
                        (cfg->channels == 1) ? I2S_SLOT_MODE_MONO
                                             : I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .clk          = cfg->gpio_bclk,
            .din          = cfg->gpio_din,
            .invert_flags = { 0 },
        },
    };

    err = i2s_channel_init_pdm_rx_mode(s_rx, &pdm_cfg);
    if (err != ESP_OK) return err;

    return i2s_channel_enable(s_rx);
}

static esp_err_t init_pdm_tx(const bus_i2s_config_t *cfg)
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO,
                                                             I2S_ROLE_MASTER);
    chan_cfg.dma_frame_num = (cfg->dma_buf_len   > 0) ? cfg->dma_buf_len   : 1024;
    chan_cfg.dma_desc_num  = (cfg->dma_buf_count > 0) ? cfg->dma_buf_count : 6;

    esp_err_t err = i2s_new_channel(&chan_cfg, &s_tx, NULL);
    if (err != ESP_OK) return err;

    i2s_pdm_tx_config_t pdm_cfg = {
        .clk_cfg  = I2S_PDM_TX_CLK_DEFAULT_CONFIG(cfg->sample_rate_hz),
        .slot_cfg = I2S_PDM_TX_SLOT_DEFAULT_CONFIG(
                        (i2s_data_bit_width_t)cfg->bits_per_sample,
                        (cfg->channels == 1) ? I2S_SLOT_MODE_MONO
                                             : I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .clk  = cfg->gpio_bclk,
            .dout = cfg->gpio_dout,
            .invert_flags = { 0 },
        },
    };

    err = i2s_channel_init_pdm_tx_mode(s_tx, &pdm_cfg);
    if (err != ESP_OK) return err;

    return i2s_channel_enable(s_tx);
}

esp_err_t bus_i2s_init(const bus_i2s_config_t *cfg)
{
    if (!cfg)    return ESP_ERR_INVALID_ARG;
    if (s_ready) return ESP_OK;

    esp_err_t err;
    switch (cfg->mode) {
        case BUS_I2S_MODE_STD:
            err = init_std(cfg);
            break;
        case BUS_I2S_MODE_PDM:
            if (cfg->dir == BUS_I2S_DIR_TX) err = init_pdm_tx(cfg);
            else                             err = init_pdm_rx(cfg);
            break;
        default:
            ESP_LOGE(TAG, "unsupported mode %d", cfg->mode);
            return ESP_ERR_NOT_SUPPORTED;
    }

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "init failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "mode=%d dir=%d @%uHz %u-bit %uch ready",
             cfg->mode, cfg->dir, (unsigned)cfg->sample_rate_hz,
             cfg->bits_per_sample, cfg->channels);
    s_ready = true;
    return ESP_OK;
}

esp_err_t bus_i2s_deinit(void)
{
    if (!s_ready) return ESP_OK;
    if (s_rx) { i2s_channel_disable(s_rx); i2s_del_channel(s_rx); s_rx = NULL; }
    if (s_tx) { i2s_channel_disable(s_tx); i2s_del_channel(s_tx); s_tx = NULL; }
    s_ready = false;
    return ESP_OK;
}

bool bus_i2s_is_ready(void) { return s_ready; }

esp_err_t bus_i2s_read(void *buf, size_t len,
                        size_t *bytes_read, TickType_t timeout)
{
    if (!s_ready || !s_rx) return ESP_ERR_INVALID_STATE;
    return i2s_channel_read(s_rx, buf, len, bytes_read, timeout);
}

esp_err_t bus_i2s_write(const void *buf, size_t len,
                         size_t *bytes_written, TickType_t timeout)
{
    if (!s_ready || !s_tx) return ESP_ERR_INVALID_STATE;
    return i2s_channel_write(s_tx, buf, len, bytes_written, timeout);
}

#endif /* BOARD_HAS_I2S */
