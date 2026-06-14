#include "bus_twai.h"

#include <string.h>
#include <stdbool.h>

#include "esp_log.h"

#include "driver/twai.h"


static const char *TAG = "bus_twai";

static QueueHandle_t s_rxq      = NULL;
static TaskHandle_t  s_rx_task  = NULL;

static bus_twai_stats_t s_stats = {0};
static bool             s_ready = false;
static bus_twai_config_t s_cfg  = {0};

static inline twai_timing_config_t timing_from_bitrate(uint32_t bitrate)
{
    // NOTE: In IDF 5.5.x TWAI_TIMING_CONFIG_* macros expand to "{...}" (initializer),
    // so we must cast to compound literal to be usable as an expression/return value.
    switch (bitrate) {
        case  25000: return (twai_timing_config_t) TWAI_TIMING_CONFIG_25KBITS();
        case  50000: return (twai_timing_config_t) TWAI_TIMING_CONFIG_50KBITS();
        case 100000: return (twai_timing_config_t) TWAI_TIMING_CONFIG_100KBITS();
        case 125000: return (twai_timing_config_t) TWAI_TIMING_CONFIG_125KBITS();
        case 250000: return (twai_timing_config_t) TWAI_TIMING_CONFIG_250KBITS();
        case 500000: return (twai_timing_config_t) TWAI_TIMING_CONFIG_500KBITS();
        case 800000: return (twai_timing_config_t) TWAI_TIMING_CONFIG_800KBITS();
        case 1000000: return (twai_timing_config_t) TWAI_TIMING_CONFIG_1MBITS();
        default:
            return (twai_timing_config_t) TWAI_TIMING_CONFIG_500KBITS();
    }
}

static inline twai_mode_t mode_from_cfg(bus_twai_mode_t mode)
{
    switch (mode) {
        case BUS_TWAI_MODE_LISTEN_ONLY: return TWAI_MODE_LISTEN_ONLY;
        case BUS_TWAI_MODE_NO_ACK:      return TWAI_MODE_NO_ACK;
        case BUS_TWAI_MODE_NORMAL:
        default:                        return TWAI_MODE_NORMAL;
    }
}

static void update_alert_stats(uint32_t alerts)
{
    // Keep only alerts that exist in IDF 5.5.x.
    if (alerts & TWAI_ALERT_BUS_OFF) {
        s_stats.bus_off++;
    }

    if (alerts & TWAI_ALERT_ERR_PASS) {
        s_stats.err_passive++;
    }

    // If you add more counters into bus_twai_stats_t, you can track more:
    // - TWAI_ALERT_BUS_RECOVERED
    // - TWAI_ALERT_RX_QUEUE_FULL
    // - TWAI_ALERT_TX_FAILED
    // - TWAI_ALERT_RX_DATA
    // - TWAI_ALERT_TX_SUCCESS
}

static void rx_task(void *arg)
{
    (void)arg;

    twai_message_t msg;
    while (1) {
        esp_err_t err = twai_receive(&msg, pdMS_TO_TICKS(250));
        if (err == ESP_OK) {
            bus_twai_frame_t f = {0};
            f.id   = msg.identifier;
            f.extd = msg.extd;
            f.rtr  = msg.rtr;
            f.dlc  = msg.data_length_code;

            if (!f.rtr && f.dlc > 0) {
                // twai_message_t always has msg.data[8]
                uint8_t copy_len = (f.dlc > 8) ? 8 : f.dlc;
                memcpy(f.data, msg.data, copy_len);
            }

            if (s_rxq) {
                if (xQueueSend(s_rxq, &f, 0) == pdTRUE) {
                    s_stats.rx_ok++;
                } else {
                    s_stats.rx_drop++;
                }
            }
        } else if (err == ESP_ERR_TIMEOUT) {
            // nothing
        } else {
            // Driver error (bus-off, stopped, etc.) — yield to avoid starving idle task
            ESP_LOGW(TAG, "twai_receive err=%s", esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}

static void clear_rx_queue(void)
{
    if (!s_rxq) return;

    bus_twai_frame_t tmp;
    while (xQueueReceive(s_rxq, &tmp, 0) == pdTRUE) {
        // drain
    }
}

esp_err_t bus_twai_init(const bus_twai_config_t *cfg)
{
    if (!cfg) return ESP_ERR_INVALID_ARG;
    if (s_ready) return ESP_OK;

    s_cfg = *cfg;

    // Create RX queue once
    if (!s_rxq) {
        int qlen = (cfg->rx_queue_len > 0) ? cfg->rx_queue_len : 32;
        s_rxq = xQueueCreate(qlen, sizeof(bus_twai_frame_t));
        if (!s_rxq) return ESP_ERR_NO_MEM;
    } else {
        clear_rx_queue();
    }

    // General config (IDF macro fills defaults)
    twai_general_config_t g_cfg = TWAI_GENERAL_CONFIG_DEFAULT(
        (gpio_num_t)cfg->gpio_tx,
        (gpio_num_t)cfg->gpio_rx,
        mode_from_cfg(cfg->mode)
    );

    if (cfg->tx_queue_len > 0) {
        g_cfg.tx_queue_len = cfg->tx_queue_len;
    }

    // Timing from bitrate
    twai_timing_config_t t_cfg = timing_from_bitrate(cfg->bitrate);

    // Filter: accept all (needs cast because macro is "{...}")
    twai_filter_config_t f_cfg = (twai_filter_config_t) TWAI_FILTER_CONFIG_ACCEPT_ALL();

    ESP_LOGI(TAG, "install TWAI: TX=%d RX=%d bitrate=%u mode=%d",
             cfg->gpio_tx, cfg->gpio_rx, (unsigned)cfg->bitrate, (int)cfg->mode);

    esp_err_t err = twai_driver_install(&g_cfg, &t_cfg, &f_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "twai_driver_install failed: %s", esp_err_to_name(err));
        return err;
    }

    // Configure alerts before start (safe either way)
    uint32_t alerts = 0;
    alerts |= TWAI_ALERT_BUS_OFF;
    alerts |= TWAI_ALERT_BUS_RECOVERED;
    alerts |= TWAI_ALERT_ERR_PASS;
    alerts |= TWAI_ALERT_RX_QUEUE_FULL;
    alerts |= TWAI_ALERT_TX_FAILED;
    alerts |= TWAI_ALERT_RX_DATA;
    alerts |= TWAI_ALERT_TX_SUCCESS;

    (void)twai_reconfigure_alerts(alerts, NULL);

    err = twai_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "twai_start failed: %s", esp_err_to_name(err));
        (void)twai_driver_uninstall();
        return err;
    }

    // Spawn RX task (only once)
    if (!s_rx_task) {
        BaseType_t ok = xTaskCreate(rx_task, "bus_twai_rx", 4096, NULL, 18, &s_rx_task);
        if (ok != pdPASS) {
            ESP_LOGE(TAG, "Failed to create rx task");
            (void)twai_stop();
            (void)twai_driver_uninstall();
            s_rx_task = NULL;
            return ESP_ERR_NO_MEM;
        }
    }

    s_ready = true;
    return ESP_OK;
}

esp_err_t bus_twai_deinit(void)
{
    if (!s_ready) return ESP_OK;

    if (s_rx_task) {
        vTaskDelete(s_rx_task);
        s_rx_task = NULL;
    }

    (void)twai_stop();
    (void)twai_driver_uninstall();

    if (s_rxq) {
        vQueueDelete(s_rxq);
        s_rxq = NULL;
    }

    s_ready = false;
    return ESP_OK;
}

bool bus_twai_is_ready(void)
{
    return s_ready;
}

esp_err_t bus_twai_send(uint32_t id, bool extd, const uint8_t *data, uint8_t len, TickType_t timeout)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    if (len > 8)   return ESP_ERR_INVALID_ARG;

    twai_message_t msg = {0};
    msg.identifier = id;
    msg.extd       = extd ? 1 : 0;
    msg.rtr        = 0;
    msg.data_length_code = len;

    if (len > 0) {
        if (data) {
            memcpy(msg.data, data, len);
        } else {
            memset(msg.data, 0, len);
        }
    }

    esp_err_t err = twai_transmit(&msg, timeout);
    if (err == ESP_OK) {
        s_stats.tx_ok++;
        return ESP_OK;
    }

    s_stats.tx_fail++;
    ESP_LOGW(TAG, "twai_transmit err=%s", esp_err_to_name(err));
    return err;
}

esp_err_t bus_twai_recv(bus_twai_frame_t *out, TickType_t timeout)
{
    if (!out)  return ESP_ERR_INVALID_ARG;
    if (!s_rxq) return ESP_ERR_INVALID_STATE;

    if (xQueueReceive(s_rxq, out, timeout) == pdTRUE) {
        return ESP_OK;
    }
    return ESP_ERR_TIMEOUT;
}

void bus_twai_get_stats(bus_twai_stats_t *out)
{
    if (!out) return;
    *out = s_stats;
}

esp_err_t bus_twai_recover_if_needed(void)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;

    uint32_t alerts = 0;
    esp_err_t err = twai_read_alerts(&alerts, 0);
    if (err != ESP_OK || !alerts) {
        return ESP_OK;
    }

    update_alert_stats(alerts);

    if (alerts & TWAI_ALERT_BUS_OFF) {
        ESP_LOGW(TAG, "BUS-OFF detected -> initiating recovery");
        (void)twai_initiate_recovery();

        // Wait until recovered (max 1s)
        TickType_t start = xTaskGetTickCount();
        while ((xTaskGetTickCount() - start) < pdMS_TO_TICKS(1000)) {
            uint32_t a2 = 0;
            if (twai_read_alerts(&a2, pdMS_TO_TICKS(50)) == ESP_OK) {
                update_alert_stats(a2);
                if (a2 & TWAI_ALERT_BUS_RECOVERED) {
                    ESP_LOGI(TAG, "BUS recovered");
                    break;
                }
            }
        }
    }

    return ESP_OK;
}

uint32_t bus_twai_get_bitrate(void)
{
    return (uint32_t)s_cfg.bitrate;
}

esp_err_t bus_twai_set_bitrate(uint32_t bitrate)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;

    /* Stop and uninstall the driver. The internal rx_task will get
     * ESP_ERR_INVALID_STATE from twai_receive() and sleep 100 ms — that is
     * fine. The core_can_router rx task reads via bus_twai_recv() which just
     * times out during the brief downtime. The queue and both tasks are kept
     * alive; only the TWAI peripheral is reinstalled with the new timing. */
    s_ready = false;
    (void)twai_stop();
    (void)twai_driver_uninstall();

    s_cfg.bitrate = (int)bitrate;

    twai_general_config_t g_cfg = TWAI_GENERAL_CONFIG_DEFAULT(
        (gpio_num_t)s_cfg.gpio_tx,
        (gpio_num_t)s_cfg.gpio_rx,
        mode_from_cfg(s_cfg.mode)
    );
    if (s_cfg.tx_queue_len > 0) {
        g_cfg.tx_queue_len = s_cfg.tx_queue_len;
    }

    twai_timing_config_t t_cfg = timing_from_bitrate(bitrate);
    twai_filter_config_t f_cfg = (twai_filter_config_t) TWAI_FILTER_CONFIG_ACCEPT_ALL();

    ESP_LOGI(TAG, "set bitrate=%u", (unsigned)bitrate);

    esp_err_t err = twai_driver_install(&g_cfg, &t_cfg, &f_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "twai_driver_install failed: %s", esp_err_to_name(err));
        return err;
    }

    uint32_t alerts = TWAI_ALERT_BUS_OFF     | TWAI_ALERT_BUS_RECOVERED |
                      TWAI_ALERT_ERR_PASS    | TWAI_ALERT_RX_QUEUE_FULL |
                      TWAI_ALERT_TX_FAILED   | TWAI_ALERT_RX_DATA       |
                      TWAI_ALERT_TX_SUCCESS;
    (void)twai_reconfigure_alerts(alerts, NULL);

    err = twai_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "twai_start failed: %s", esp_err_to_name(err));
        (void)twai_driver_uninstall();
        return err;
    }

    s_ready = true;
    return ESP_OK;
}