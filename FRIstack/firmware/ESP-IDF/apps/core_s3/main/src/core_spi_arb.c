#include "core_spi_arb.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "esp_log.h"

#include "bus_spi.h"
#include "bus_twai.h"
#include "proto_frame.h"
#include "proto_crc.h"
#include "proto_ids.h"
#include "core_sd_store.h"
#include "core_pins.h"

static const char *TAG = "spi_arb";

static spi_owner_t       s_owner       = SPI_OWNER_NONE;
static uint8_t           s_holder_node = 0;   /* only valid when owner == IOT */
static SemaphoreHandle_t s_mutex       = NULL;
static uint8_t           s_seq         = 0;

/* Saved SPI bus config so we can reinit after granting the bus away. */
static bus_spi_config_t  s_spi_cfg;
static bool              s_spi_cfg_valid = false;

static void arb_can_send(uint8_t prio, uint8_t msg_type,
                          uint8_t dst, uint8_t p0, uint8_t p1)
{
    proto_frame8_t f = {0};
    f.v     = PROTO_VERSION;
    f.src   = NODE_CORE_S3;
    f.dst   = dst;
    f.seq   = s_seq++;
    f.flags = 0;
    f.p0    = p0;
    f.p1    = p1;
    f.crc8  = proto_crc8((const uint8_t *)&f, 7);

    uint32_t  id  = proto_can_id(prio, msg_type);
    esp_err_t err = bus_twai_send(id, false, (const uint8_t *)&f, sizeof(f),
                                  pdMS_TO_TICKS(50));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "CAN TX fail type=0x%02X dst=%u: %s",
                 msg_type, dst, esp_err_to_name(err));
    }
}

/* Release the bus from CORE: unmount SD, free SPI, put pins HiZ. */
static void release_bus_from_core(void)
{
    if (core_sd_store_is_mounted()) {
        ESP_LOGI(TAG, "Unmounting SD before releasing SPI bus");
        core_sd_store_deinit();
    }
    if (bus_spi_is_ready()) {
        ESP_LOGI(TAG, "Freeing SPI bus");
        bus_spi_deinit();
    }
    /* Release all shared SPI lines to HiZ so the other board can drive them. */
    bus_spi_release_pins(PIN_SPI_MOSI, PIN_SPI_MISO, PIN_SPI_SCK, PIN_SPI_CS_SDCARD);
}

/* Reclaim the bus for CORE: reinit SPI, remount SD. */
static void reclaim_bus_for_core(void)
{
    if (!bus_spi_is_ready() && s_spi_cfg_valid) {
        esp_err_t err = bus_spi_init(&s_spi_cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "SPI reinit failed: %s", esp_err_to_name(err));
            return;
        }
    }
    if (!core_sd_store_is_mounted()) {
        esp_err_t err = core_sd_store_init(s_spi_cfg.host, PIN_SPI_CS_SDCARD);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "SD remount failed (non-fatal): %s", esp_err_to_name(err));
        }
    }
}

esp_err_t core_spi_arb_init(spi_owner_t owner_at_boot)
{
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) return ESP_ERR_NO_MEM;

    /* Snapshot the current SPI config so we can reinit after granting. */
    if (bus_spi_is_ready()) {
        s_spi_cfg = (bus_spi_config_t){
            .host            = bus_spi_host(),
            .gpio_mosi       = PIN_SPI_MOSI,
            .gpio_miso       = PIN_SPI_MISO,
            .gpio_sck        = PIN_SPI_SCK,
            .max_transfer_sz = 4096,
        };
        s_spi_cfg_valid = true;
    } else {
        /* Provide defaults even if SPI isn't ready yet */
        s_spi_cfg = (bus_spi_config_t){
            .host            = SPI2_HOST,
            .gpio_mosi       = PIN_SPI_MOSI,
            .gpio_miso       = PIN_SPI_MISO,
            .gpio_sck        = PIN_SPI_SCK,
            .max_transfer_sz = 4096,
        };
        s_spi_cfg_valid = true;
    }

    if (owner_at_boot == SPI_OWNER_CORE) {
        s_owner       = SPI_OWNER_CORE;
        s_holder_node = NODE_CORE_S3;

        /* Mount SD if SPI is ready (non-fatal) */
        if (bus_spi_is_ready() && !core_sd_store_is_mounted()) {
            esp_err_t err = core_sd_store_init(s_spi_cfg.host, PIN_SPI_CS_SDCARD);
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "SD mount at boot failed (non-fatal): %s",
                         esp_err_to_name(err));
            }
        }
    } else {
        s_owner       = owner_at_boot;
        s_holder_node = 0;
    }

    ESP_LOGI(TAG, "SPI arbiter init: owner=%u", (unsigned)s_owner);
    return ESP_OK;
}

spi_owner_t core_spi_arb_get_owner(void)      { return s_owner;       }
uint8_t     core_spi_arb_get_holder_node(void) { return s_holder_node; }

/* Internal state transition — caller MUST hold s_mutex.
 * If new_owner == SPI_OWNER_IOT, *out_grant_node is set to the node
 * to GRANT; caller sends the CAN frame after releasing the mutex. */
static esp_err_t set_owner_locked(spi_owner_t new_owner, bool force,
                                   uint8_t *out_grant_node)
{
    spi_owner_t old_owner = s_owner;

    if (new_owner == SPI_OWNER_CORE && old_owner == SPI_OWNER_IOT && !force) {
        ESP_LOGW(TAG, "set_owner: IOT still holds the bus — use force or send EVICT");
        return ESP_ERR_INVALID_STATE;
    }

    if (new_owner == old_owner) {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "SPI ownership: %u -> %u (force=%d)", old_owner, new_owner, (int)force);

    if (old_owner == SPI_OWNER_CORE)
        release_bus_from_core();

    s_owner = new_owner;
    switch (new_owner) {
        case SPI_OWNER_CORE: s_holder_node = NODE_CORE_S3; break;
        case SPI_OWNER_IOT:  break;  /* caller already set s_holder_node */
        default:             s_holder_node = 0; break;
    }

    if (new_owner == SPI_OWNER_CORE) {
        reclaim_bus_for_core();
        s_holder_node = NODE_CORE_S3;
    }

    if (out_grant_node)
        *out_grant_node = s_holder_node;

    return ESP_OK;
}

esp_err_t core_spi_arb_set_owner(spi_owner_t new_owner, bool force)
{
    if (!s_mutex) return ESP_ERR_INVALID_STATE;

    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        ESP_LOGE(TAG, "set_owner: mutex timeout");
        return ESP_ERR_TIMEOUT;
    }

    uint8_t grant_node = 0;
    esp_err_t err = set_owner_locked(new_owner, force, &grant_node);
    xSemaphoreGive(s_mutex);

    if (err == ESP_OK && new_owner == SPI_OWNER_IOT) {
        ESP_LOGI(TAG, "SPI GRANT -> node=%u", grant_node);
        arb_can_send(PRIO_RSP, MSG_RSP_SPI_GRANT, grant_node, 0, 0);
    }

    return err;
}

void core_spi_arb_handle_req(uint8_t from_node)
{
    if (!s_mutex) return;

    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        ESP_LOGW(TAG, "handle_req: mutex timeout");
        return;
    }

    spi_owner_t owner = s_owner;

    if (owner == SPI_OWNER_EXT) {
        uint8_t holder = s_holder_node;
        xSemaphoreGive(s_mutex);
        ESP_LOGW(TAG, "SPI_REQ from node=%u: denied (EXT device connected)", from_node);
        arb_can_send(PRIO_RSP, MSG_RSP_SPI_DENY, from_node,
                     (uint8_t)SPI_OWNER_EXT, holder);
        return;
    }

    if (owner == SPI_OWNER_IOT) {
        if (s_holder_node == from_node) {
            xSemaphoreGive(s_mutex);
            ESP_LOGI(TAG, "SPI_REQ from node=%u: already owner, re-granting", from_node);
            arb_can_send(PRIO_RSP, MSG_RSP_SPI_GRANT, from_node, 0, 0);
        } else {
            uint8_t holder = s_holder_node;
            xSemaphoreGive(s_mutex);
            ESP_LOGW(TAG, "SPI_REQ from node=%u: denied (node=%u holds bus)",
                     from_node, holder);
            arb_can_send(PRIO_RSP, MSG_RSP_SPI_DENY, from_node,
                         (uint8_t)SPI_OWNER_IOT, holder);
        }
        return;
    }

    /* Bus is free (CORE or NONE) — grant to requester. */
    s_holder_node = from_node;
    esp_err_t err = set_owner_locked(SPI_OWNER_IOT, false, NULL);
    if (err != ESP_OK) {
        uint8_t cur_owner  = (uint8_t)s_owner;
        uint8_t cur_holder = s_holder_node;
        xSemaphoreGive(s_mutex);
        ESP_LOGE(TAG, "SPI_REQ: set_owner failed: %s", esp_err_to_name(err));
        arb_can_send(PRIO_RSP, MSG_RSP_SPI_DENY, from_node, cur_owner, cur_holder);
    } else {
        xSemaphoreGive(s_mutex);
        ESP_LOGI(TAG, "SPI GRANT -> node=%u", from_node);
        arb_can_send(PRIO_RSP, MSG_RSP_SPI_GRANT, from_node, 0, 0);
    }
}

void core_spi_arb_handle_rel(uint8_t from_node)
{
    if (!s_mutex) return;

    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        ESP_LOGW(TAG, "handle_rel: mutex timeout");
        return;
    }

    if (s_owner == SPI_OWNER_IOT && s_holder_node == from_node) {
        esp_err_t err = set_owner_locked(SPI_OWNER_CORE, false, NULL);
        xSemaphoreGive(s_mutex);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "SPI_REL from node=%u: bus reclaimed for CORE", from_node);
        } else {
            ESP_LOGE(TAG, "SPI_REL: reclaim failed: %s", esp_err_to_name(err));
        }
    } else {
        uint8_t cur_owner  = (uint8_t)s_owner;
        uint8_t cur_holder = s_holder_node;
        xSemaphoreGive(s_mutex);
        ESP_LOGW(TAG, "SPI_REL from node=%u: not current holder (owner=%u holder=%u) — ignored",
                 from_node, cur_owner, cur_holder);
    }
}

void core_spi_arb_handle_status_req(uint8_t from_node)
{
    ESP_LOGD(TAG, "SPI_STATUS req from node=%u: owner=%u holder=%u",
             from_node, (unsigned)s_owner, s_holder_node);
    arb_can_send(PRIO_RSP, MSG_RSP_SPI_STATUS, from_node,
                 (uint8_t)s_owner, s_holder_node);
}
