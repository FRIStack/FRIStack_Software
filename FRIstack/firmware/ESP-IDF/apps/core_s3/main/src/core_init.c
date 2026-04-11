#include "core_init.h"
#include "core_pins.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static void cfg_out_level(gpio_num_t pin, int level)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io);
    gpio_set_level(pin, level);
}

static void cfg_in_floating(gpio_num_t pin)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_INPUT,             // high-Z
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io);
}

esp_err_t board_init_pins_default(void)
{

    vTaskDelay(pdMS_TO_TICKS(2));
    
    return ESP_OK;
}

void power_init_pins(void)
{
    cfg_in_floating((gpio_num_t)PIN_CHG_PG);
    cfg_in_floating((gpio_num_t)PIN_CHG_STAT1);
    cfg_in_floating((gpio_num_t)PIN_CHG_STAT2);
    cfg_out_level((gpio_num_t)PIN_CHG_USB_CURRENT, 1);
    cfg_out_level((gpio_num_t)PIN_CHG_TIMER, 1);
}

void spi_init_pins(void)
{
    cfg_in_floating((gpio_num_t)PIN_SPI_MOSI);
    cfg_in_floating((gpio_num_t)PIN_SPI_SCK);
    cfg_in_floating((gpio_num_t)PIN_SPI_MISO);
    cfg_out_level((gpio_num_t)PIN_SPI_CS_SDCARD, 1);
}

void twai_init_pins(void)
{
    cfg_in_floating((gpio_num_t)PIN_I2C_SDA);
    cfg_in_floating((gpio_num_t)PIN_I2C_SCL);
}

void uart0_init_pins(void)
{
    cfg_in_floating((gpio_num_t)PIN_UART0_RX);
    cfg_out_level((gpio_num_t)PIN_UART0_TX, 1);
}

void i2c_init_pins(void)
{
    cfg_in_floating((gpio_num_t)PIN_I2C_SDA);
    cfg_in_floating((gpio_num_t)PIN_I2C_SCL);
}

void i2s_init_pins(void)
{
    cfg_out_level((gpio_num_t)PIN_I2S_BCLK, 0);
    cfg_out_level((gpio_num_t)PIN_I2S_LRCK, 0);
    cfg_in_floating((gpio_num_t)PIN_I2S_DIN);
    cfg_out_level((gpio_num_t)PIN_I2S_DOUT, 0);
}

void adc_init_pins(void)
{
    cfg_in_floating((gpio_num_t)PIN_ADC_1);
}

void usb_mux_init_pins(void)
{
    cfg_out_level((gpio_num_t)PIN_USB_SEL, 0); // CORE USB selected by default
}

