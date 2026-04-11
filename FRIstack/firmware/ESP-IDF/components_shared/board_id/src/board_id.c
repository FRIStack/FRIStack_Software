#include "board_id.h"

#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "esp_mac.h"

static const char *TAG      = "board_id";
static const char *NVS_NS   = "board";
static const char *NVS_KEY  = "id";

static uint32_t s_cached_id = 0;
static bool     s_loaded    = false;

static void load_once(void)
{
    if (s_loaded) return;
    s_loaded = true;

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        /* namespace doesn't exist yet — ID is 0 */
        s_cached_id = 0;
        return;
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_open failed: %s", esp_err_to_name(err));
        s_cached_id = 0;
        return;
    }

    uint32_t val = 0;
    err = nvs_get_u32(h, NVS_KEY, &val);
    nvs_close(h);

    if (err == ESP_OK) {
        s_cached_id = val;
        ESP_LOGI(TAG, "board_id = 0x%08X", (unsigned)s_cached_id);
    } else if (err == ESP_ERR_NVS_NOT_FOUND) {
        s_cached_id = 0;
    } else {
        ESP_LOGW(TAG, "nvs_get_u32 failed: %s", esp_err_to_name(err));
        s_cached_id = 0;
    }
}

uint32_t board_id_get(void)
{
    load_once();
    return s_cached_id;
}

esp_err_t board_id_set(uint32_t id)
{
    load_once();

    if (s_cached_id != 0) {
        ESP_LOGW(TAG, "board_id already set (0x%08X); write blocked", (unsigned)s_cached_id);
        return ESP_ERR_INVALID_STATE;
    }

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open RW failed: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_set_u32(h, NVS_KEY, id);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);

    if (err == ESP_OK) {
        s_cached_id = id;
        ESP_LOGI(TAG, "board_id written: 0x%08X", (unsigned)id);
    } else {
        ESP_LOGE(TAG, "nvs write failed: %s", esp_err_to_name(err));
    }
    return err;
}

void board_id_init_from_mac(void)
{
    load_once();
    if (s_cached_id != 0) return;  /* already set — nothing to do */

    uint8_t mac[6] = {0};
    esp_err_t err = esp_read_mac(mac, ESP_MAC_BASE);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_read_mac failed: %s — board_id stays 0", esp_err_to_name(err));
        return;
    }

    /* Build a 24-bit ID from the three device-unique lower bytes.
     * Prefix with 0x01 so the result is never 0. */
    uint32_t id = 0x01000000u
                | ((uint32_t)mac[3] << 16)
                | ((uint32_t)mac[4] <<  8)
                |  (uint32_t)mac[5];

    err = board_id_set(id);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "board_id auto-set from MAC %02X:%02X:%02X:%02X:%02X:%02X -> 0x%08X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], (unsigned)id);
    }
}
