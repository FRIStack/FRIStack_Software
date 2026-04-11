#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "esp_log.h"
#include "driver/gpio.h"

#include "nvs_flash.h"
#include "bus_twai.h"
#include "bus_spi.h"
#include "bus_i2c.h"
#include "fr_rtc.h"
#include "board_id.h"

#include "core_usb_mux.h"
#include "core_prog_iot.h"
#include "core_power.h"
#include "core_adc.h"
#include "core_adc_sensors.h"
#include "core_cli.h"
#include "core_can_router.h"
#include "core_can_cli.h"
#include "core_uart_bridge.h"
#include "core_sd_store.h"
#include "core_sd_arbiter.h"
#include "core_sd_cli.h"
#include "core_spi_arb.h"
#include "core_spi_cli.h"
#include "core_i2c_cli.h"
#include "core_i2s_cli.h"
#include "console.h"
#include "core_pins.h"
#include "core_headers.h"
#include "header_claim.h"
#include "proto_frame.h"

static const char *TAG = "core";

/* Queue between CAN router and UART bridge (bridge reads frames from here) */
#define BRIDGE_Q_LEN 16
static QueueHandle_t s_bridge_rxq = NULL;

static void core_can_init(void)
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
    ESP_LOGI(TAG, "Starting CORE S3...");

    /* NVS */
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_err);

    board_id_init_from_mac();
    ESP_LOGI(TAG, "board_id = 0x%08X", (unsigned)board_id_get());

    /* Claim all physical header connectors — detects GPIO conflicts early */
    hdr_claim(&CORE_HDR_I2C);
    hdr_claim(&CORE_HDR_SPI);
    hdr_claim(&CORE_HDR_PROG_IOT);
    hdr_claim(&CORE_HDR_GPIO_EXT);
    hdr_claim(&CORE_HDR_UART0);
    hdr_claim(&CORE_HDR_I2S);

    /* USB mux: default to CORE on boot */
    usb_mux_init();
    usb_mux_set(USB_PATH_CORE);

    fr_rtc_log_32k_status("RTC");

    /* Console + shared base commands */
    console_init();
    console_register_commands();

    /* SPI — must come before SD */
    bus_spi_config_t spi_cfg = {
        .host            = SPI2_HOST,
        .gpio_mosi       = PIN_SPI_MOSI,
        .gpio_miso       = PIN_SPI_MISO,
        .gpio_sck        = PIN_SPI_SCK,
        .max_transfer_sz = 4096,
    };
    esp_err_t spi_err = bus_spi_init(&spi_cfg);
    if (spi_err != ESP_OK) {
        ESP_LOGW(TAG, "SPI init failed (%s) — SD card disabled",
                 esp_err_to_name(spi_err));
    }

    /* SPI arbiter — mounts SD at boot, manages ownership with IOT */
    esp_err_t arb_err = core_spi_arb_init(SPI_OWNER_CORE);
    if (arb_err != ESP_OK) {
        ESP_LOGW(TAG, "SPI arbiter init failed: %s", esp_err_to_name(arb_err));
    }

    /* I2C — external pull-ups on board, internal disabled */
    bus_i2c_config_t i2c_cfg = {
        .port      = I2C_NUM_0,
        .gpio_sda  = PIN_I2C_SDA,
        .gpio_scl  = PIN_I2C_SCL,
        .clock_hz  = 400000,
        .pullup_en = false,
    };
    esp_err_t i2c_err = bus_i2c_init(&i2c_cfg);
    if (i2c_err != ESP_OK) {
        ESP_LOGW(TAG, "I2C init failed (%s) — i2c commands unavailable",
                 esp_err_to_name(i2c_err));
    }

    /* ADC — GPIO7, 12 dB atten (0..3.1 V) */
    esp_err_t adc_err = core_adc_init();
    if (adc_err != ESP_OK) {
        ESP_LOGW(TAG, "ADC init failed (%s) — ADC commands unavailable",
                 esp_err_to_name(adc_err));
    } else {
        adc_sensors_register_photoresistor("photo");
    }

    /* Core-specific commands (power/charger) */
    core_power_init();
    core_prog_iot_init();
    core_cli_register();

    /* SD arbiter — must be before core_can_router_init() */
    ESP_ERROR_CHECK(core_sd_arbiter_init());

    /* CAN init */
    core_can_init();

    /* Bridge queue: router posts here, bridge reads */
    s_bridge_rxq = xQueueCreate(BRIDGE_Q_LEN, sizeof(bus_twai_frame_t));
    if (!s_bridge_rxq) {
        ESP_LOGE(TAG, "Failed to create bridge queue");
    }

    /* CAN router: rx dispatch + heartbeat (pass bridge queue) */
    ESP_ERROR_CHECK(core_can_router_init(s_bridge_rxq));

    /* UART bridge to NODE */
    ESP_ERROR_CHECK(core_uart_bridge_init(s_bridge_rxq));

    /* CAN-specific CLI commands */
    core_can_cli_register();
    core_uart_bridge_cli_register();

    /* SD card, I2C, I2S, ADC sensor and SPI arbitration CLI */
    core_sd_cli_register();
    core_i2c_cli_register();
    core_i2s_cli_register();
    adc_sensors_cli_register();
    core_spi_cli_register();

    ESP_LOGI(TAG, "Ready. Type 'info' for command list.");

    /* Start the interactive REPL (blocks forever) */
    console_start_repl();
}
