#include "bus_spi.h"

#include <string.h>
#include "esp_log.h"
#include "driver/gpio.h"

static const char *TAG = "bus_spi";

static spi_host_device_t s_host  = SPI2_HOST;
static bool              s_ready = false;

/* ------------------------------------------------------------------ */

esp_err_t bus_spi_init(const bus_spi_config_t *cfg)
{
    if (!cfg)    return ESP_ERR_INVALID_ARG;
    if (s_ready) return ESP_OK;

    s_host = cfg->host;

    spi_bus_config_t bus_cfg = {
        .mosi_io_num     = cfg->gpio_mosi,
        .miso_io_num     = cfg->gpio_miso,
        .sclk_io_num     = cfg->gpio_sck,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = (cfg->max_transfer_sz > 0) ? cfg->max_transfer_sz : 4096,
    };

    esp_err_t err = spi_bus_initialize(s_host, &bus_cfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_initialize host=%d failed: %s",
                 (int)s_host, esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "host=%d MOSI=%d MISO=%d SCK=%d ready",
             (int)s_host, cfg->gpio_mosi, cfg->gpio_miso, cfg->gpio_sck);
    s_ready = true;
    return ESP_OK;
}

esp_err_t bus_spi_deinit(void)
{
    if (!s_ready) return ESP_OK;
    esp_err_t err = spi_bus_free(s_host);
    if (err == ESP_OK) s_ready = false;
    return err;
}

bool              bus_spi_is_ready(void) { return s_ready; }
spi_host_device_t bus_spi_host(void)    { return s_host;  }

/* ------------------------------------------------------------------ */

esp_err_t bus_spi_add_device(const bus_spi_dev_config_t *cfg, bus_spi_dev_t *out)
{
    if (!cfg || !out) return ESP_ERR_INVALID_ARG;
    if (!s_ready)     return ESP_ERR_INVALID_STATE;

    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz  = cfg->clock_speed_hz,
        .mode            = cfg->mode,
        .spics_io_num    = cfg->gpio_cs,
        .queue_size      = (cfg->queue_size > 0) ? cfg->queue_size : 4,
        .input_delay_ns  = cfg->input_delay_ns,
    };

    esp_err_t err = spi_bus_add_device(s_host, &dev_cfg, out);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "add_device cs=%d failed: %s", cfg->gpio_cs, esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "device cs=%d @%dHz mode=%u added",
                 cfg->gpio_cs, cfg->clock_speed_hz, cfg->mode);
    }
    return err;
}

esp_err_t bus_spi_remove_device(bus_spi_dev_t dev)
{
    return spi_bus_remove_device(dev);
}

/* ------------------------------------------------------------------ */

esp_err_t bus_spi_transfer(bus_spi_dev_t dev,
                            const uint8_t *tx, uint8_t *rx,
                            size_t len)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    if (len == 0) return ESP_OK;

    spi_transaction_t t = {
        .length    = len * 8,  /* bits */
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    return spi_device_transmit(dev, &t);
}

esp_err_t bus_spi_write(bus_spi_dev_t dev, const uint8_t *tx, size_t len)
{
    return bus_spi_transfer(dev, tx, NULL, len);
}

esp_err_t bus_spi_read(bus_spi_dev_t dev, uint8_t *rx, size_t len)
{
    return bus_spi_transfer(dev, NULL, rx, len);
}

/* ------------------------------------------------------------------ */

void bus_spi_release_pins(int gpio_mosi, int gpio_miso, int gpio_sck, int gpio_cs)
{
    if (gpio_mosi >= 0) gpio_reset_pin((gpio_num_t)gpio_mosi);
    if (gpio_miso >= 0) gpio_reset_pin((gpio_num_t)gpio_miso);
    if (gpio_sck  >= 0) gpio_reset_pin((gpio_num_t)gpio_sck);
    if (gpio_cs   >= 0) gpio_reset_pin((gpio_num_t)gpio_cs);
    ESP_LOGI(TAG, "SPI pins released to HiZ: MOSI=%d MISO=%d SCK=%d CS=%d",
             gpio_mosi, gpio_miso, gpio_sck, gpio_cs);
}
