#include "core_sd_store.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "driver/sdspi_host.h"
#include "sdmmc_cmd.h"

static const char *TAG          = "sd_store";
static const char *MOUNT_PT     = "/sdcard";
static const char *LOG_FILE     = "/sdcard/core/events.csv";
static const char *IOT_LOG_FILE = "/sdcard/iot/node_sensor.csv";

static sd_log_record_t s_buf[SD_STORE_BUF_RECORDS];
static uint16_t        s_head   = 0;   /* next write position */
static uint16_t        s_count  = 0;   /* records pending     */
static SemaphoreHandle_t s_mutex = NULL;

static sdmmc_card_t *s_card      = NULL;
static TaskHandle_t  s_task      = NULL;
static bool          s_mounted   = false;
static sd_log_mode_t s_log_mode  = SD_LOG_MODE_TAGGED;  /* default: honour PF_LOG_SD */

static void rb_push(const sd_log_record_t *rec)
{
    s_buf[s_head] = *rec;
    s_head = (s_head + 1) % SD_STORE_BUF_RECORDS;
    if (s_count < SD_STORE_BUF_RECORDS) {
        s_count++;
    }
    /* If count == BUF_RECORDS we wrapped around and overwrote the oldest. */
}

static uint16_t rb_drain(sd_log_record_t *dst, uint16_t max)
{
    /* tail = position of the oldest record */
    uint16_t tail = (s_head - s_count + SD_STORE_BUF_RECORDS) % SD_STORE_BUF_RECORDS;
    uint16_t n = (s_count < max) ? s_count : max;
    for (uint16_t i = 0; i < n; i++) {
        dst[i] = s_buf[(tail + i) % SD_STORE_BUF_RECORDS];
    }
    s_count = 0;
    s_head  = 0;
    return n;
}

esp_err_t core_sd_store_flush(void)
{
    if (!s_mounted) return ESP_ERR_INVALID_STATE;

    /* Drain buffer under lock, then write without holding it. */
    static sd_log_record_t tmp[SD_STORE_BUF_RECORDS];
    uint16_t n = 0;

    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        n = rb_drain(tmp, SD_STORE_BUF_RECORDS);
        xSemaphoreGive(s_mutex);
    } else {
        ESP_LOGW(TAG, "flush: mutex timeout");
        return ESP_ERR_TIMEOUT;
    }

    if (n == 0) return ESP_OK;

    FILE *f = fopen(LOG_FILE, "a");
    if (!f) {
        ESP_LOGE(TAG, "fopen %s failed", LOG_FILE);
        return ESP_FAIL;
    }

    for (uint16_t i = 0; i < n; i++) {
        fprintf(f, "%lu,%u,0x%02X,%u,%u\n",
                (unsigned long)tmp[i].timestamp_ms,
                tmp[i].node_id,
                tmp[i].flags,
                tmp[i].p0,
                tmp[i].p1);
    }

    fclose(f);
    ESP_LOGI(TAG, "flushed %u records -> %s", n, LOG_FILE);
    return ESP_OK;
}

static void flush_task(void *arg)
{
    (void)arg;
    int64_t last_flush_us = esp_timer_get_time();

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(5000));  /* check every 5 s */

        uint16_t pending = core_sd_store_pending();
        int64_t  now_us  = esp_timer_get_time();
        bool     timeout = (now_us - last_flush_us) >= (int64_t)SD_STORE_FLUSH_PERIOD_MS * 1000;

        if (pending >= SD_STORE_FLUSH_THRESH || (pending > 0 && timeout)) {
            esp_err_t err = core_sd_store_flush();
            if (err == ESP_OK) {
                last_flush_us = esp_timer_get_time();
            }
        }
    }
}

esp_err_t core_sd_store_init(spi_host_device_t host, int gpio_cs)
{
    if (s_mounted) return ESP_OK;

    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) return ESP_ERR_NO_MEM;

    sdmmc_host_t host_cfg = SDSPI_HOST_DEFAULT();
    host_cfg.slot = host;

    sdspi_device_config_t slot_cfg = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_cfg.gpio_cs = gpio_cs;
    slot_cfg.host_id = host;

    esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files              = 4,
        .allocation_unit_size   = 16 * 1024,
    };

    esp_err_t err = esp_vfs_fat_sdspi_mount(MOUNT_PT, &host_cfg, &slot_cfg,
                                             &mount_cfg, &s_card);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mount failed: %s", esp_err_to_name(err));
        vSemaphoreDelete(s_mutex);
        s_mutex = NULL;
        return err;
    }

    sdmmc_card_print_info(stdout, s_card);
    s_mounted = true;

    /* Create subdirectory layout and write CSV headers if needed. */
    core_sd_store_ensure_dirs();

    BaseType_t ok = xTaskCreate(flush_task, "sd_flush", 4096, NULL, 3, &s_task);
    if (ok != pdPASS) {
        ESP_LOGW(TAG, "flush task create failed — manual flush only");
    }

    ESP_LOGI(TAG, "SD mounted at %s, CS=%d, log=%s", MOUNT_PT, gpio_cs, LOG_FILE);
    return ESP_OK;
}

static void ensure_dir(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0) {
        mkdir(path, 0775);
    }
}

static void ensure_csv_header(const char *path, const char *header)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        f = fopen(path, "w");
        if (f) {
            fprintf(f, "%s\n", header);
            fclose(f);
        }
    } else {
        fclose(f);
    }
}

esp_err_t core_sd_store_ensure_dirs(void)
{
    if (!s_mounted) return ESP_ERR_INVALID_STATE;

    ensure_dir("/sdcard/core");
    ensure_dir("/sdcard/iot");

    ensure_csv_header("/sdcard/core/events.csv",
                      "timestamp_ms,node_id,flags,p0,p1");
    ensure_csv_header("/sdcard/iot/node_sensor.csv",
                      "timestamp_ms,sensor_type,channel,value");

    return ESP_OK;
}

esp_err_t core_sd_store_write_iot_record(uint32_t timestamp_ms,
                                          uint8_t  sensor_type,
                                          uint8_t  channel,
                                          uint8_t  value)
{
    if (!s_mounted) return ESP_ERR_INVALID_STATE;

    FILE *f = fopen(IOT_LOG_FILE, "a");
    if (!f) {
        ESP_LOGE(TAG, "fopen %s failed", IOT_LOG_FILE);
        return ESP_FAIL;
    }
    fprintf(f, "%lu,%u,%u,%u\n",
            (unsigned long)timestamp_ms, sensor_type, channel, value);
    fclose(f);
    return ESP_OK;
}

esp_err_t core_sd_store_deinit(void)
{
    if (!s_mounted) return ESP_OK;

    if (s_task) {
        vTaskDelete(s_task);
        s_task = NULL;
    }

    core_sd_store_flush();  /* best-effort final flush */

    esp_vfs_fat_sdcard_unmount(MOUNT_PT, s_card);
    s_card    = NULL;
    s_mounted = false;

    if (s_mutex) {
        vSemaphoreDelete(s_mutex);
        s_mutex = NULL;
    }
    return ESP_OK;
}

bool core_sd_store_is_mounted(void)  { return s_mounted; }

void core_sd_store_set_log_mode(sd_log_mode_t mode) { s_log_mode = mode; }
sd_log_mode_t core_sd_store_get_log_mode(void)       { return s_log_mode; }

void core_sd_store_enqueue(const sd_log_record_t *rec)
{
    if (!rec || !s_mutex) return;
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        rb_push(rec);
        xSemaphoreGive(s_mutex);
    } else {
        ESP_LOGW(TAG, "enqueue: mutex timeout, record dropped");
    }
}

uint16_t core_sd_store_pending(void)
{
    if (!s_mutex) return 0;
    uint16_t n = 0;
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        n = s_count;
        xSemaphoreGive(s_mutex);
    }
    return n;
}
