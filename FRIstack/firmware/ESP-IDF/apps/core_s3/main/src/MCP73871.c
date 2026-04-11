#include "MCP73871.h"

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_err.h"

static const char *TAG = "mcp73871";

static mcp73871_config_t  s_cfg;
static QueueHandle_t      s_evt_queue;
static mcp73871_cb_t      s_user_cb;
static void              *s_user_ctx;
static mcp73871_state_t   s_state = MCP73871_UNKNOWN;

static mcp73871_state_t decode(int pg, int s1, int s2)
{
    // gpio_get_level: 0=LOW(driven), 1=HIGH(Hi-Z via pullup)
    if (pg == 1 && s1 == 1 && s2 == 1) return MCP73871_BATTERY_ONLY;
    if (pg == 1 && s1 == 0 && s2 == 1) return MCP73871_LOW_BATTERY;
    if (pg == 0 && s1 == 0 && s2 == 1) return MCP73871_CHARGING;
    if (pg == 0 && s1 == 1 && s2 == 0) return MCP73871_CHARGE_COMPLETE;
    if (pg == 0 && s1 == 0 && s2 == 0) return MCP73871_FAULT;
    if (pg == 0 && s1 == 1 && s2 == 1) return MCP73871_NO_BATTERY_OR_DISABLED;
    return MCP73871_UNKNOWN;
}

static void IRAM_ATTR gpio_isr_handler(void *arg)
{
    uint32_t gpio_num = (uint32_t)arg;
    xQueueSendFromISR(s_evt_queue, &gpio_num, NULL);
}

static void charger_task(void *arg)
{
    (void)arg;
    uint32_t io_num;

    while (1) {
        if (xQueueReceive(s_evt_queue, &io_num, portMAX_DELAY)) {
            /* Drain burst of edges from oscillating STAT pins, then wait for
             * the signals to settle before sampling. */
            while (xQueueReceive(s_evt_queue, &io_num, 0) == pdTRUE) {}
            vTaskDelay(pdMS_TO_TICKS(50));
            while (xQueueReceive(s_evt_queue, &io_num, 0) == pdTRUE) {}

            int pg = gpio_get_level(s_cfg.pin_pg);
            int s1 = gpio_get_level(s_cfg.pin_stat1);
            int s2 = gpio_get_level(s_cfg.pin_stat2);

            mcp73871_state_t new_state = decode(pg, s1, s2);
            if (new_state != s_state) {
                s_state = new_state;
                ESP_LOGI(TAG, "State: %s", mcp73871_state_str(new_state));
                if (s_user_cb) s_user_cb(new_state, s_user_ctx);
            }
        }
    }
}

esp_err_t mcp73871_init(const mcp73871_config_t *cfg)
{
    if (!cfg) return ESP_ERR_INVALID_ARG;
    s_cfg = *cfg;

    gpio_config_t io = {
        .pin_bit_mask = (1ULL << cfg->pin_pg)
                      | (1ULL << cfg->pin_stat1)
                      | (1ULL << cfg->pin_stat2),
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_ANYEDGE,
    };
    gpio_config(&io);

    s_evt_queue = xQueueCreate(10, sizeof(uint32_t));
    if (!s_evt_queue) return ESP_ERR_NO_MEM;

    xTaskCreate(charger_task, "mcp73871", 2048, NULL, 5, NULL);

    gpio_install_isr_service(0);
    gpio_isr_handler_add(cfg->pin_pg,    gpio_isr_handler, (void *)(uintptr_t)cfg->pin_pg);
    gpio_isr_handler_add(cfg->pin_stat1, gpio_isr_handler, (void *)(uintptr_t)cfg->pin_stat1);
    gpio_isr_handler_add(cfg->pin_stat2, gpio_isr_handler, (void *)(uintptr_t)cfg->pin_stat2);

    // Read initial state
    s_state = mcp73871_get_state();
    ESP_LOGI(TAG, "Init OK, state: %s", mcp73871_state_str(s_state));

    return ESP_OK;
}

mcp73871_raw_t mcp73871_read_raw(void)
{
    mcp73871_raw_t r;
    r.pg_low    = (gpio_get_level(s_cfg.pin_pg)    == 0);
    r.stat1_low = (gpio_get_level(s_cfg.pin_stat1) == 0);
    r.stat2_low = (gpio_get_level(s_cfg.pin_stat2) == 0);
    return r;
}

mcp73871_state_t mcp73871_get_state(void)
{
    return decode(
        gpio_get_level(s_cfg.pin_pg),
        gpio_get_level(s_cfg.pin_stat1),
        gpio_get_level(s_cfg.pin_stat2)
    );
}

const char *mcp73871_state_str(mcp73871_state_t s)
{
    switch (s) {
        case MCP73871_BATTERY_ONLY:           return "BATTERY_ONLY";
        case MCP73871_CHARGING:               return "CHARGING";
        case MCP73871_CHARGE_COMPLETE:        return "CHARGE_COMPLETE";
        case MCP73871_FAULT:                  return "FAULT(TEMP/TIMER)";
        case MCP73871_LOW_BATTERY:            return "LOW_BATTERY(LBO)";
        case MCP73871_NO_BATTERY_OR_DISABLED: return "NO_BATT_OR_DISABLED";
        default:                              return "UNKNOWN";
    }
}

void mcp73871_register_callback(mcp73871_cb_t cb, void *ctx)
{
    s_user_cb  = cb;
    s_user_ctx = ctx;
}