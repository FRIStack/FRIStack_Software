#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "fr_rtc.h"
#include "node_init.h"
#include "node_ble.h"
#include "node_cli.h"
#include "board_id.h"
#include "console.h"

static const char *TAG = "node";

void app_main(void)
{
    ESP_LOGI(TAG, "Starting NODE H2...");

    /* NVS required by NimBLE for bond storage */
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    board_id_init_from_mac();
    ESP_LOGI(TAG, "board_id = 0x%08X", (unsigned)board_id_get());

    fr_rtc_log_32k_status("RTC");

    ESP_ERROR_CHECK(node_init());

    /* Console — must be before node_ble_init() which starts the BLE task */
    console_init();
    console_register_commands();
    node_cli_register();

    /* BLE starts its own FreeRTOS task and returns */
    ESP_ERROR_CHECK(node_ble_init());

    ESP_LOGI(TAG, "Ready — advertising as '%s'", FRISTACK_BLE_DEVICE_NAME);

    /* REPL blocks forever; BLE runs in its own task */
    console_start_repl();
}
