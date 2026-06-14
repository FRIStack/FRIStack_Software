#include "ui_power.h"
#include "ui_state.h"

#include "bsp/esp-bsp.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include <stdio.h>
#include <string.h>

#define AXP2101_ADDR                 0x34
#define AXP2101_REG_STATUS1          0x00
#define AXP2101_REG_STATUS2          0x01
#define AXP2101_REG_FUEL_GAUGE_CTRL  0xA2
#define AXP2101_REG_BAT_PERCENT      0xA4

#define AXP2101_STATUS1_BAT_PRESENT  (1U << 3)
#define AXP2101_STATUS1_VBUS_GOOD    (1U << 5)
#define AXP2101_FUEL_GAUGE_ENABLE    (1U << 3)

static const char *TAG = "ui_power";
static i2c_master_dev_handle_t s_axp;

static esp_err_t axp_read_u8(uint8_t reg, uint8_t *out)
{
    return i2c_master_transmit_receive(s_axp, &reg, 1, out, 1, 1000);
}

static esp_err_t axp_write_u8(uint8_t reg, uint8_t value)
{
    uint8_t data[2] = { reg, value };
    return i2c_master_transmit(s_axp, data, sizeof(data), 1000);
}

static esp_err_t axp_enable_fuel_gauge(void)
{
    uint8_t ctrl = 0;
    esp_err_t err = axp_read_u8(AXP2101_REG_FUEL_GAUGE_CTRL, &ctrl);
    if (err != ESP_OK) {
        return err;
    }

    if ((ctrl & AXP2101_FUEL_GAUGE_ENABLE) == 0) {
        err = axp_write_u8(AXP2101_REG_FUEL_GAUGE_CTRL,
                           ctrl | AXP2101_FUEL_GAUGE_ENABLE);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "AXP2101 fuel gauge enabled");
        }
    }
    return err;
}

static esp_err_t axp_init(void)
{
    if (s_axp != NULL) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(bsp_i2c_init(), TAG, "bsp_i2c_init failed");

    i2c_master_bus_handle_t bus = NULL;
    ESP_RETURN_ON_ERROR(i2c_master_get_bus_handle(BSP_I2C_NUM, &bus),
                        TAG, "get I2C bus failed");

    const i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDR,
        .scl_speed_hz = CONFIG_BSP_I2C_CLK_SPEED_HZ,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev_cfg, &s_axp),
                        TAG, "add AXP2101 device failed");

    return axp_enable_fuel_gauge();
}

static const char *battery_status_text(uint8_t status1, uint8_t status2)
{
    if ((status1 & AXP2101_STATUS1_BAT_PRESENT) == 0) {
        return "No batt";
    }

    uint8_t charging_status = status2 & 0x07;
    uint8_t direction = (status2 >> 5) & 0x03;

    if (charging_status == 4) {
        return "Full";
    }
    if (direction == 1 || charging_status <= 3) {
        return "Charging";
    }
    if (direction == 2) {
        return "Battery";
    }
    if ((status1 & AXP2101_STATUS1_VBUS_GOOD) != 0) {
        return "USB";
    }
    if (charging_status == 5) {
        return "Idle";
    }
    return "---";
}

static bool battery_is_charging(uint8_t status2)
{
    uint8_t charging_status = status2 & 0x07;
    uint8_t direction = (status2 >> 5) & 0x03;
    return direction == 1 || charging_status <= 3;
}

static void publish_unknown(const char *status)
{
    ui_state_t *st = ui_state_get();
    ui_state_lock();
    st->battery_present = false;
    st->battery_charging = false;
    st->battery_percent = 255;
    st->battery_last_update_ms = (uint32_t)(esp_timer_get_time() / 1000);
    strlcpy(st->battery_status, status, sizeof(st->battery_status));
    ui_state_unlock();
}

static esp_err_t axp_poll_once(void)
{
    uint8_t status1 = 0;
    uint8_t status2 = 0;
    uint8_t percent = 0;

    ESP_RETURN_ON_ERROR(axp_read_u8(AXP2101_REG_STATUS1, &status1),
                        TAG, "read status1 failed");
    ESP_RETURN_ON_ERROR(axp_read_u8(AXP2101_REG_STATUS2, &status2),
                        TAG, "read status2 failed");
    ESP_RETURN_ON_ERROR(axp_read_u8(AXP2101_REG_BAT_PERCENT, &percent),
                        TAG, "read battery percent failed");

    ui_state_t *st = ui_state_get();
    bool present = (status1 & AXP2101_STATUS1_BAT_PRESENT) != 0;
    bool charging = present && battery_is_charging(status2);
    uint8_t battery_percent = (present && percent <= 100) ? percent : 255;
    uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
    const char *status_text = battery_status_text(status1, status2);

    ui_state_lock();
    st->battery_present = present;
    st->battery_charging = charging;
    st->battery_percent = battery_percent;
    st->battery_last_update_ms = now_ms;
    strlcpy(st->battery_status, status_text, sizeof(st->battery_status));
    ui_state_unlock();

    char pct_text[8];
    if (battery_percent <= 100) {
        snprintf(pct_text, sizeof(pct_text), "%u%%", battery_percent);
    } else {
        strlcpy(pct_text, "--%", sizeof(pct_text));
    }

    ESP_LOGI(TAG, "battery: %s pct=%s status1=0x%02x status2=0x%02x",
             status_text, pct_text, status1, status2);
    return ESP_OK;
}

static void ui_power_task(void *arg)
{
    (void)arg;

    esp_err_t err = axp_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "AXP2101 init failed: %s", esp_err_to_name(err));
        publish_unknown("PMIC err");
    }

    for (;;) {
        if (s_axp == NULL) {
            err = axp_init();
        } else {
            err = ESP_OK;
        }

        if (err == ESP_OK) {
            err = axp_poll_once();
        }

        if (err != ESP_OK) {
            ESP_LOGW(TAG, "battery poll failed: %s", esp_err_to_name(err));
            publish_unknown("PMIC err");
        }

        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

void ui_power_monitor_start(void)
{
    xTaskCreate(ui_power_task, "ui_power", 4096, NULL, 5, NULL);
}
