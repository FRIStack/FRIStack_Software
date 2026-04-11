#include "bus_i2c.h"

#include <string.h>
#include "esp_log.h"

static const char *TAG = "bus_i2c";

static i2c_port_t s_port  = I2C_NUM_0;
static bool       s_ready = false;

/* ------------------------------------------------------------------ */

esp_err_t bus_i2c_init(const bus_i2c_config_t *cfg)
{
    if (!cfg)    return ESP_ERR_INVALID_ARG;
    if (s_ready) return ESP_OK;

    s_port = cfg->port;

    i2c_config_t conf = {
        .mode             = I2C_MODE_MASTER,
        .sda_io_num       = cfg->gpio_sda,
        .scl_io_num       = cfg->gpio_scl,
        .sda_pullup_en    = GPIO_PULLUP_DISABLE,
        .scl_pullup_en    = GPIO_PULLUP_DISABLE,
        .master.clk_speed = cfg->clock_hz,
    };

    esp_err_t err = i2c_param_config(s_port, &conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_param_config failed: %s", esp_err_to_name(err));
        return err;
    }

    err = i2c_driver_install(s_port, I2C_MODE_MASTER, 0, 0, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_driver_install failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "port=%d SDA=%d SCL=%d @%uHz ready",
             (int)s_port, cfg->gpio_sda, cfg->gpio_scl, (unsigned)cfg->clock_hz);
    s_ready = true;
    return ESP_OK;
}

esp_err_t bus_i2c_deinit(void)
{
    if (!s_ready) return ESP_OK;
    esp_err_t err = i2c_driver_delete(s_port);
    if (err == ESP_OK) s_ready = false;
    return err;
}

bool bus_i2c_is_ready(void) { return s_ready; }

/* ------------------------------------------------------------------ */

esp_err_t bus_i2c_write(uint8_t addr, const uint8_t *buf, size_t len,
                         TickType_t timeout)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    return i2c_master_write_to_device(s_port, addr, buf, len, timeout);
}

esp_err_t bus_i2c_read(uint8_t addr, uint8_t *buf, size_t len,
                        TickType_t timeout)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    return i2c_master_read_from_device(s_port, addr, buf, len, timeout);
}

esp_err_t bus_i2c_write_read(uint8_t addr,
                              const uint8_t *tx, size_t tx_len,
                              uint8_t *rx,       size_t rx_len,
                              TickType_t timeout)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    return i2c_master_write_read_device(s_port, addr, tx, tx_len, rx, rx_len, timeout);
}

esp_err_t bus_i2c_reg_read(uint8_t addr, uint8_t reg,
                             uint8_t *buf, size_t len, TickType_t timeout)
{
    return bus_i2c_write_read(addr, &reg, 1, buf, len, timeout);
}

esp_err_t bus_i2c_reg_write(uint8_t addr, uint8_t reg,
                              const uint8_t *buf, size_t len, TickType_t timeout)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    if (len > 31) return ESP_ERR_INVALID_ARG;

    uint8_t tmp[32];
    tmp[0] = reg;
    memcpy(tmp + 1, buf, len);
    return i2c_master_write_to_device(s_port, addr, tmp, len + 1, timeout);
}

esp_err_t bus_i2c_probe(uint8_t addr)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;

    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (uint8_t)((addr << 1) | I2C_MASTER_WRITE), true);
    i2c_master_stop(cmd);
    esp_err_t err = i2c_master_cmd_begin(s_port, cmd, pdMS_TO_TICKS(10));
    i2c_cmd_link_delete(cmd);
    return err;
}
