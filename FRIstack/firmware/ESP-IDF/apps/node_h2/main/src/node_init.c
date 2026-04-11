#include "node_init.h"
#include "node_pins.h"

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "node_init";

static void cfg_out(gpio_num_t pin, int level)
{
    gpio_config_t io = {
        .pin_bit_mask  = 1ULL << pin,
        .mode          = GPIO_MODE_OUTPUT,
        .pull_up_en    = GPIO_PULLUP_DISABLE,
        .pull_down_en  = GPIO_PULLDOWN_DISABLE,
        .intr_type     = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    gpio_set_level(pin, level);
}

static void cfg_in(gpio_num_t pin)
{
    gpio_config_t io = {
        .pin_bit_mask  = 1ULL << pin,
        .mode          = GPIO_MODE_INPUT,
        .pull_up_en    = GPIO_PULLUP_DISABLE,
        .pull_down_en  = GPIO_PULLDOWN_DISABLE,
        .intr_type     = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
}

esp_err_t node_init(void)
{
    /* SPI CS deasserted (active-low) */
    cfg_out((gpio_num_t)PIN_SPI_CS, 1);

    /* ADC pins as inputs */
    cfg_in((gpio_num_t)PIN_ADC_2);
    cfg_in((gpio_num_t)PIN_ADC_3);

    /* General purpose pin as input */
    cfg_in((gpio_num_t)PIN_GPIO12);

    ESP_LOGI(TAG, "Node H2 pins initialised");
    return ESP_OK;
}
