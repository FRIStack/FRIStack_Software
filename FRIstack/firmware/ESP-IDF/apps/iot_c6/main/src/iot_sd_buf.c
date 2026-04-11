#include "iot_sd_buf.h"
#include "iot_can_handler.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"

#include "esp_log.h"
#include "esp_timer.h"

#include "proto_frame.h"
#include "proto_ids.h"
#include "proto_crc.h"
#include "bus_twai.h"

static const char *TAG = "iot_sd_buf";

static iot_buf_rec_t     s_buf[IOT_SD_BUF_RECORDS];
static uint16_t          s_head  = 0;
static uint16_t          s_count = 0;
static SemaphoreHandle_t s_mutex = NULL;

static volatile uint16_t s_hwm = IOT_SD_BUF_HWM;

#define EV_GRANT  (1u << 0)
#define EV_DENY   (1u << 1)

static EventGroupHandle_t s_ev = NULL;

/* CAN sequence counter for flush frames */
static uint8_t s_seq = 0;

static void rb_push(const iot_buf_rec_t *rec)
{
    s_buf[s_head] = *rec;
    s_head = (s_head + 1) % IOT_SD_BUF_RECORDS;
    if (s_count < IOT_SD_BUF_RECORDS) s_count++;
}

static uint16_t rb_drain(iot_buf_rec_t *dst, uint16_t max)
{
    uint16_t tail = (s_head - s_count + IOT_SD_BUF_RECORDS) % IOT_SD_BUF_RECORDS;
    uint16_t n = (s_count < max) ? s_count : max;
    for (uint16_t i = 0; i < n; i++) {
        dst[i] = s_buf[(tail + i) % IOT_SD_BUF_RECORDS];
    }
    s_count = 0;
    s_head  = 0;
    return n;
}

static void send_record(const iot_buf_rec_t *r)
{
    proto_frame8_t f = {0};
    f.v     = PROTO_VERSION;
    f.src   = NODE_IOT_C6;
    f.dst   = NODE_CORE_S3;
    f.seq   = s_seq++;
    f.flags = PF_SRC_BLE | PF_LOG_SD | PF_NO_FWD;
    f.p0    = r->sensor_type;
    f.p1    = r->value;
    f.crc8  = proto_crc8((const uint8_t *)&f, 7);

    uint32_t id = proto_can_id(PRIO_TEL, MSG_DATA_RAW);
    esp_err_t err = bus_twai_send(id, false, (const uint8_t *)&f, sizeof(f),
                                  pdMS_TO_TICKS(50));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "flush TX fail: %s", esp_err_to_name(err));
    }
}

static void flush_task(void *arg)
{
    (void)arg;
    static iot_buf_rec_t tmp[IOT_SD_BUF_RECORDS];

    while (1) {
        /* Wait until HWM reached */
        while (!iot_sd_buf_is_hwm()) {
            vTaskDelay(pdMS_TO_TICKS(2000));
        }

        ESP_LOGI(TAG, "HWM reached (%u records) — requesting SD token", iot_sd_buf_pending());

        /* Clear any stale grant/deny events */
        xEventGroupClearBits(s_ev, EV_GRANT | EV_DENY);

        /* Request token from CORE */
        iot_can_send_sd_req();

        /* Wait up to 5 s for grant or deny */
        EventBits_t bits = xEventGroupWaitBits(s_ev, EV_GRANT | EV_DENY,
                                               pdTRUE, pdFALSE,
                                               pdMS_TO_TICKS(5000));

        if (!(bits & EV_GRANT)) {
            if (bits & EV_DENY) {
                ESP_LOGW(TAG, "SD token denied — retrying in 10 s");
            } else {
                ESP_LOGW(TAG, "SD token request timeout — retrying in 10 s");
            }
            vTaskDelay(pdMS_TO_TICKS(10000));
            continue;
        }

        ESP_LOGI(TAG, "SD token granted — flushing buffer");

        /* Drain buffer under lock */
        uint16_t n = 0;
        if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
            n = rb_drain(tmp, IOT_SD_BUF_RECORDS);
            xSemaphoreGive(s_mutex);
        } else {
            ESP_LOGW(TAG, "mutex timeout during flush — releasing token");
            iot_can_send_sd_rel();
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        /* Send records one by one — small inter-frame gap to avoid bus saturation */
        for (uint16_t i = 0; i < n; i++) {
            send_record(&tmp[i]);
            if ((i & 0x07) == 0x07) {
                vTaskDelay(pdMS_TO_TICKS(5));  /* brief yield every 8 frames */
            }
        }

        /* Release token */
        iot_can_send_sd_rel();
        ESP_LOGI(TAG, "Flush done: sent %u records, token released", n);
    }
}

esp_err_t iot_sd_buf_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) return ESP_ERR_NO_MEM;

    s_ev = xEventGroupCreate();
    if (!s_ev) return ESP_ERR_NO_MEM;

    BaseType_t ok = xTaskCreate(flush_task, "iot_sd_flush", 4096, NULL, 3, NULL);
    if (ok != pdPASS) return ESP_ERR_NO_MEM;

    ESP_LOGI(TAG, "IOT SD buf ready (cap=%u, hwm=%u)", IOT_SD_BUF_RECORDS, s_hwm);
    return ESP_OK;
}

void iot_sd_buf_push(uint32_t timestamp_ms, uint8_t sensor_type,
                     uint8_t channel, uint8_t value)
{
    if (!s_mutex) return;
    iot_buf_rec_t r = {
        .timestamp_ms = timestamp_ms,
        .sensor_type  = sensor_type,
        .channel      = channel,
        .value        = value,
    };
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        rb_push(&r);
        xSemaphoreGive(s_mutex);
    }
}

uint16_t iot_sd_buf_pending(void)
{
    if (!s_mutex) return 0;
    uint16_t n = 0;
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        n = s_count;
        xSemaphoreGive(s_mutex);
    }
    return n;
}

bool iot_sd_buf_is_hwm(void)
{
    return iot_sd_buf_pending() >= s_hwm;
}

void iot_sd_buf_signal_grant(void)
{
    if (s_ev) xEventGroupSetBits(s_ev, EV_GRANT);
}

void iot_sd_buf_signal_deny(void)
{
    if (s_ev) xEventGroupSetBits(s_ev, EV_DENY);
}

void iot_sd_buf_set_hwm(uint16_t hwm)
{
    s_hwm = (hwm > 0 && hwm <= IOT_SD_BUF_RECORDS) ? hwm : IOT_SD_BUF_HWM;
}

uint16_t iot_sd_buf_get_hwm(void)
{
    return s_hwm;
}
