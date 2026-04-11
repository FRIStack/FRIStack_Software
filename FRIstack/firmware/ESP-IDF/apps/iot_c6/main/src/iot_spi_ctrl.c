#include "iot_spi_ctrl.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

#include "bus_spi.h"
#include "iot_pins.h"
#include "iot_can_handler.h"

static const char *TAG      = "spi_ctrl";
static const char *MOUNT_PT = "/sdcard";

#define EV_GRANT  (1u << 0)
#define EV_DENY   (1u << 1)

static EventGroupHandle_t s_ev        = NULL;
static bool               s_is_owner  = false;
static bool               s_sd_mounted = false;
static sdmmc_card_t      *s_card      = NULL;

/* IOT SPI bus config — matches IOT pin assignment */
static const bus_spi_config_t s_spi_cfg = {
    .host            = SPI2_HOST,
    .gpio_mosi       = PIN_SPI_MOSI,   /* GPIO4 */
    .gpio_miso       = PIN_SPI_MISO,   /* GPIO2 */
    .gpio_sck        = PIN_SPI_SCK,    /* GPIO6 */
    .max_transfer_sz = 4096,
};

esp_err_t iot_spi_ctrl_init(void)
{
    s_ev = xEventGroupCreate();
    if (!s_ev) {
        ESP_LOGE(TAG, "Failed to create event group");
        return ESP_ERR_NO_MEM;
    }
    s_is_owner   = false;
    s_sd_mounted = false;
    s_card       = NULL;
    ESP_LOGI(TAG, "IOT SPI controller ready (bus not owned yet)");
    return ESP_OK;
}

esp_err_t iot_spi_ctrl_request(uint32_t timeout_ms)
{
    if (s_is_owner) {
        ESP_LOGD(TAG, "Already owner — idempotent");
        return ESP_OK;
    }
    if (!s_ev) return ESP_ERR_INVALID_STATE;

    xEventGroupClearBits(s_ev, EV_GRANT | EV_DENY);

    esp_err_t err = iot_can_send_spi_req();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to send SPI_REQ: %s", esp_err_to_name(err));
        return err;
    }

    EventBits_t bits = xEventGroupWaitBits(s_ev, EV_GRANT | EV_DENY,
                                            pdTRUE, pdFALSE,
                                            pdMS_TO_TICKS(timeout_ms));

    if (bits & EV_GRANT) {
        err = bus_spi_init(&s_spi_cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "bus_spi_init after GRANT failed: %s", esp_err_to_name(err));
            /* Inform CORE we can't actually use the bus */
            iot_can_send_spi_rel();
            return err;
        }
        s_is_owner = true;
        ESP_LOGI(TAG, "SPI bus acquired");
        return ESP_OK;
    } else if (bits & EV_DENY) {
        ESP_LOGW(TAG, "SPI bus request denied by CORE");
        return ESP_FAIL;
    } else {
        ESP_LOGW(TAG, "SPI bus request timed out (%lu ms)", (unsigned long)timeout_ms);
        return ESP_ERR_TIMEOUT;
    }
}

void iot_spi_ctrl_release(void)
{
    if (!s_is_owner) return;

    /* Unmount SD first if still mounted */
    if (s_sd_mounted) {
        iot_spi_ctrl_umount_sd();
    }

    bus_spi_deinit();
    bus_spi_release_pins(PIN_SPI_MOSI, PIN_SPI_MISO, PIN_SPI_SCK, PIN_SPI_CS_SDCARD);

    s_is_owner = false;

    esp_err_t err = iot_can_send_spi_rel();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to send SPI_REL to CORE: %s", esp_err_to_name(err));
    }
    ESP_LOGI(TAG, "SPI bus released");
}

bool iot_spi_ctrl_is_owner(void)      { return s_is_owner;   }
bool iot_spi_ctrl_sd_is_mounted(void) { return s_sd_mounted; }

esp_err_t iot_spi_ctrl_mount_sd(void)
{
    if (s_sd_mounted) return ESP_OK;

    if (!s_is_owner) {
        ESP_LOGE(TAG, "Cannot mount SD — do not own SPI bus");
        return ESP_ERR_INVALID_STATE;
    }

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI2_HOST;

    sdspi_device_config_t slot_cfg = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_cfg.gpio_cs = PIN_SPI_CS_SDCARD;
    slot_cfg.host_id = SPI2_HOST;

    esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files              = 4,
        .allocation_unit_size   = 16 * 1024,
    };

    esp_err_t err = esp_vfs_fat_sdspi_mount(MOUNT_PT, &host, &slot_cfg,
                                             &mount_cfg, &s_card);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SD mount failed: %s", esp_err_to_name(err));
        return err;
    }

    sdmmc_card_print_info(stdout, s_card);
    s_sd_mounted = true;
    ESP_LOGI(TAG, "SD mounted at %s (CS=GPIO%d)", MOUNT_PT, PIN_SPI_CS_SDCARD);
    return ESP_OK;
}

esp_err_t iot_spi_ctrl_umount_sd(void)
{
    if (!s_sd_mounted) return ESP_OK;

    esp_err_t err = esp_vfs_fat_sdcard_unmount(MOUNT_PT, s_card);
    s_card       = NULL;
    s_sd_mounted = false;
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "SD unmount error: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "SD unmounted");
    }
    return err;
}

void iot_spi_ctrl_signal_grant(void)
{
    if (s_ev) xEventGroupSetBits(s_ev, EV_GRANT);
}

void iot_spi_ctrl_signal_deny(void)
{
    if (s_ev) xEventGroupSetBits(s_ev, EV_DENY);
}

void iot_spi_ctrl_evict(void)
{
    ESP_LOGW(TAG, "EVICT received from CORE — releasing bus immediately");
    iot_spi_ctrl_release();
}
