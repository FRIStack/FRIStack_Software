#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"

#include "nvs_flash.h"
#include "bus_twai.h"
#include "fr_rtc.h"
#include "board_id.h"

#include "console.h"
#include "iot_cli.h"
#include "iot_can_handler.h"
#include "iot_sd_buf.h"
#include "iot_spi_ctrl.h"
#include "iot_sd_cli.h"
#include "iot_ble.h"
#include "iot_pins.h"
#include "proto_frame.h"

static const char *TAG = "iot";

static void iot_can_init(void)
{
    bus_twai_config_t cfg = {
        .gpio_tx      = PIN_CAN_TX,
        .gpio_rx      = PIN_CAN_RX,
        .bitrate      = 500000,
        .mode         = BUS_TWAI_MODE_NORMAL,
        .tx_queue_len = 16,
        .rx_queue_len = 32,
        .accept_all   = true,
    };
    ESP_ERROR_CHECK(bus_twai_init(&cfg));
    ESP_LOGI(TAG, "TWAI ready (TX=%d RX=%d @500k)", PIN_CAN_TX, PIN_CAN_RX);
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting IOT C6...");

    /* NVS — required for board_id; must be before iot_can_handler_init */
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_err);

    board_id_init_from_mac();
    ESP_LOGI(TAG, "board_id = 0x%08X", (unsigned)board_id_get());

    fr_rtc_log_32k_status("RTC");

    /* SPI pins are shared with CORE via the board connector.
     * CORE is the SPI master and owns the SD card bus.
     * IOT must NOT initialise SPI as master — doing so would configure
     * MOSI (GPIO4) and SCK (GPIO6) as outputs, which conflicts with
     * CORE driving the same physical lines (GPIO13/GPIO12). */

    /* Console + shared base commands */
    console_init();
    console_register_commands();

    /* IOT-specific CLI (iot, usb, board) */
    iot_cli_register();

    /* SD buffer — must be before iot_can_handler_init() which may signal it */
    ESP_ERROR_CHECK(iot_sd_buf_init());

    /* SPI bus controller — does NOT init SPI; waits for GRANT from CORE */
    ESP_ERROR_CHECK(iot_spi_ctrl_init());

    /* CAN init */
    iot_can_init();

    /* CAN handler: rx dispatch + boot ANNOUNCE */
    ESP_ERROR_CHECK(iot_can_handler_init());

    /* SD CLI (replaces old sd command from iot_cli) */
    iot_sd_cli_register();

    /* BLE central: scan for Node H2 and forward data to CAN */
    ESP_ERROR_CHECK(iot_ble_init());

    ESP_LOGI(TAG, "Ready. Commands: info, iot reset, usb core|hd, board id, sd status, can speed");

    /* Start the interactive REPL (blocks forever) */
    console_start_repl();
}
