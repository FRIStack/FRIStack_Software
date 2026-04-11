#include "core_prog_iot.h"
#include "core_pins.h"

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "prog_iot";

static void cfg_out(gpio_num_t pin, int level)
{
    gpio_config_t io = {
        .pin_bit_mask    = 1ULL << pin,
        .mode            = GPIO_MODE_OUTPUT,
        .pull_up_en      = GPIO_PULLUP_DISABLE,
        .pull_down_en    = GPIO_PULLDOWN_DISABLE,
        .intr_type       = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    gpio_set_level(pin, level);
}

esp_err_t core_prog_iot_init(void)
{
    cfg_out((gpio_num_t)PIN_HDR_RST,  1);  /* RST  deasserted (active-low) */
    cfg_out((gpio_num_t)PIN_HDR_BOOT, 1);  /* BOOT deasserted (active-low) */
    ESP_LOGI(TAG, "prog pins ready RST=%d BOOT=%d", PIN_HDR_RST, PIN_HDR_BOOT);
    return ESP_OK;
}

esp_err_t core_prog_iot_reset_normal(void)
{
    gpio_set_level((gpio_num_t)PIN_HDR_BOOT, 1);  /* ensure run mode */
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level((gpio_num_t)PIN_HDR_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level((gpio_num_t)PIN_HDR_RST, 1);
    ESP_LOGI(TAG, "IOT normal reset");
    return ESP_OK;
}

esp_err_t core_prog_iot_reset_download(void)
{
    gpio_set_level((gpio_num_t)PIN_HDR_BOOT, 0);  /* assert BOOT (download) */
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level((gpio_num_t)PIN_HDR_RST, 0);   /* assert RST */
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level((gpio_num_t)PIN_HDR_RST, 1);   /* release RST -> boots to ROM loader */
    vTaskDelay(pdMS_TO_TICKS(50));
    gpio_set_level((gpio_num_t)PIN_HDR_BOOT, 1);  /* release BOOT */
    ESP_LOGI(TAG, "IOT download mode");
    return ESP_OK;
}
