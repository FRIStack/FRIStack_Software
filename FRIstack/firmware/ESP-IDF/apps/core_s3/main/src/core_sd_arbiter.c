#include "core_sd_arbiter.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "proto_ids.h"   /* NODE_BROADCAST */

static const char *TAG = "sd_arbiter";

static SemaphoreHandle_t s_sem     = NULL;   /* binary: given = free */
static volatile uint8_t  s_holder  = NODE_BROADCAST;
static volatile uint32_t s_timeout_ms = SD_ARBITER_TIMEOUT_MS_DEFAULT;

static esp_timer_handle_t s_watchdog = NULL;

static void watchdog_cb(void *arg)
{
    (void)arg;
    if (s_holder != NODE_BROADCAST) {
        ESP_LOGW(TAG, "timeout: force-releasing token from node=%u", s_holder);
        core_sd_arbiter_force_release();
    }
}

static void watchdog_start(void)
{
    if (!s_watchdog || s_timeout_ms == 0) return;
    /* Cancel any pending alarm before arming a fresh one */
    esp_timer_stop(s_watchdog);
    esp_timer_start_once(s_watchdog, (uint64_t)s_timeout_ms * 1000);
}

static void watchdog_stop(void)
{
    if (s_watchdog) esp_timer_stop(s_watchdog);
}

esp_err_t core_sd_arbiter_init(void)
{
    s_sem = xSemaphoreCreateBinary();
    if (!s_sem) return ESP_ERR_NO_MEM;
    xSemaphoreGive(s_sem);

    s_holder = NODE_BROADCAST;

    esp_timer_create_args_t ta = {
        .callback        = watchdog_cb,
        .arg             = NULL,
        .dispatch_method = ESP_TIMER_TASK,
        .name            = "sd_arbiter_wd",
    };
    esp_err_t err = esp_timer_create(&ta, &s_watchdog);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "watchdog timer create failed: %s", esp_err_to_name(err));
        /* Non-fatal — arbiter still works, just without auto-release */
        s_watchdog = NULL;
    }

    ESP_LOGI(TAG, "SD arbiter ready (timeout=%lu ms)", (unsigned long)s_timeout_ms);
    return ESP_OK;
}

esp_err_t core_sd_arbiter_acquire(uint8_t node_id)
{
    if (node_id == NODE_BROADCAST) return ESP_ERR_INVALID_ARG;
    if (!s_sem) return ESP_ERR_INVALID_STATE;

    if (xSemaphoreTake(s_sem, 0) != pdTRUE) {
        ESP_LOGW(TAG, "acquire denied for node=%u (held by node=%u)", node_id, s_holder);
        return ESP_ERR_INVALID_STATE;
    }

    s_holder = node_id;
    watchdog_start();
    ESP_LOGI(TAG, "token granted to node=%u", node_id);
    return ESP_OK;
}

esp_err_t core_sd_arbiter_release(uint8_t node_id)
{
    if (!s_sem) return ESP_ERR_INVALID_STATE;
    if (s_holder != node_id) {
        ESP_LOGW(TAG, "release from node=%u but holder is node=%u — ignored",
                 node_id, s_holder);
        return ESP_ERR_INVALID_STATE;
    }
    core_sd_arbiter_force_release();
    return ESP_OK;
}

void core_sd_arbiter_force_release(void)
{
    watchdog_stop();
    uint8_t prev = s_holder;
    s_holder = NODE_BROADCAST;
    if (s_sem) xSemaphoreGive(s_sem);
    ESP_LOGI(TAG, "token released (was held by node=%u)", prev);
}

bool core_sd_arbiter_is_free(void)
{
    return s_holder == NODE_BROADCAST;
}

uint8_t core_sd_arbiter_get_holder(void)
{
    return s_holder;
}

void core_sd_arbiter_set_timeout_ms(uint32_t ms)
{
    s_timeout_ms = ms;
}

uint32_t core_sd_arbiter_get_timeout_ms(void)
{
    return s_timeout_ms;
}
