#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ui_state.h"
#include "ui_pages.h"
#include "ui_wifi.h"
#include "ui_power.h"

static const char *TAG = "ui_s3_lite";

void app_main(void)
{
    ESP_LOGI(TAG, "FRIstack UI — " BOARD_NAME " booting");

    /* NVS is required by WiFi */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    ui_state_init();

    /* display + LVGL (BSP manages the LVGL task) */
    bsp_display_start();
    bsp_display_backlight_on();

    bsp_display_lock(0);
    ui_pages_init();
    bsp_display_unlock();

    ui_wifi_start();
    ui_power_monitor_start();

    ESP_LOGI(TAG, "UI ready");

    for (;;) {
        ESP_LOGI(TAG, "UI alive");
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}
