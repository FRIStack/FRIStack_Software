#include "core_usb_mux.h"
#include "core_pins.h"

#include "driver/gpio.h"
#include "esp_log.h"

static const char* TAG = "usb_mux";
static usb_path_t g_path = USB_PATH_CORE;

static void sel_drive_high(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << PIN_USB_SEL),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = 0,
        .pull_down_en = 0,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&cfg);
    gpio_set_level(PIN_USB_SEL, 1);
}

static void sel_release_hiz(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << PIN_USB_SEL),
        .mode = GPIO_MODE_INPUT,   // Hi-Z -> R29 pulldown makes SEL=0
        .pull_up_en = 0,
        .pull_down_en = 0,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&cfg);
}

void usb_mux_init(void)
{
    sel_release_hiz();
    g_path = USB_PATH_CORE;
    ESP_LOGI(TAG, "USB -> CORE (SEL pulled down)");
}

void usb_mux_set(usb_path_t path)
{
    if (path == USB_PATH_HD) {
        ESP_LOGW(TAG, "USB -> HD (CORE will lose USB connection)");
        sel_drive_high();
        g_path = USB_PATH_HD;
    } else {
        ESP_LOGI(TAG, "USB -> CORE");
        sel_release_hiz();
        g_path = USB_PATH_CORE;
    }
}

usb_path_t usb_mux_get_cached(void) { return g_path; }
