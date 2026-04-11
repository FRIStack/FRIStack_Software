#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/spi_master.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * core_sd_store — RAM ring buffer + FATFS flush for the core board.
 *
 * Any node on the CAN bus can request data be logged to SD by setting
 * PF_LOG_SD in their frame flags. The CAN router enqueues those records
 * here. A background task flushes to /sdcard/log.csv periodically or
 * when the buffer fills up.
 *
 * The SPI bus (bus_spi_init) must already be initialised before calling
 * core_sd_store_init().
 *
 * SD ownership over CAN (MSG_CMD_SD_GRANT_REQ / MSG_RSP_SD_GRANT) is
 * defined in proto_frame.h but not yet handled — all writes go through
 * CORE for now.
 */

/* One logged record (compact, fits many in RAM). */
typedef struct {
    uint32_t timestamp_ms;  /* ms since boot via esp_timer_get_time()  */
    uint8_t  node_id;       /* originating CAN node (node_id_t)        */
    uint8_t  flags;         /* proto PF_* flags of the source frame     */
    uint8_t  p0;            /* frame payload byte 0                    */
    uint8_t  p1;            /* frame payload byte 1                    */
} sd_log_record_t;

/* Capacity of the in-RAM ring buffer (records, not bytes). */
#define SD_STORE_BUF_RECORDS    64

/* Auto-flush when pending record count reaches this threshold. */
#define SD_STORE_FLUSH_THRESH   32

/* Also flush unconditionally every this many milliseconds. */
#define SD_STORE_FLUSH_PERIOD_MS  30000

/*
 * Mount the SD card and start the background flush task.
 * host: the SPI host already initialised with bus_spi_init().
 * gpio_cs: chip-select GPIO (PIN_SPI_CS_SDCARD from core_pins.h).
 */
esp_err_t core_sd_store_init(spi_host_device_t host, int gpio_cs);

/* Unmount SD and stop the flush task. */
esp_err_t core_sd_store_deinit(void);

/* True after a successful core_sd_store_init(). */
bool core_sd_store_is_mounted(void);

/*
 * Enqueue a record. Thread-safe (called from CAN RX task).
 * If the buffer is full, the oldest record is silently dropped.
 */
void core_sd_store_enqueue(const sd_log_record_t *rec);

/*
 * Write all pending records to /sdcard/core/events.csv and clear the buffer.
 * Safe to call from any task. Returns ESP_OK even if 0 records pending.
 */
esp_err_t core_sd_store_flush(void);

/*
 * Create /sdcard/core/ and /sdcard/iot/ subdirectories if they don't exist.
 * Called automatically from core_sd_store_init(); exposed for diagnostics.
 */
esp_err_t core_sd_store_ensure_dirs(void);

/*
 * Write a single IOT sensor record directly to /sdcard/iot/node_sensor.csv.
 * Called by core_can_router when IOT holds the SD arbiter token.
 * NOT buffered — writes immediately, so call only when SD is mounted.
 */
esp_err_t core_sd_store_write_iot_record(uint32_t timestamp_ms,
                                          uint8_t  sensor_type,
                                          uint8_t  channel,
                                          uint8_t  value);

/* Number of records waiting to be flushed. */
uint16_t core_sd_store_pending(void);

/*
 * Logging mode — controls which CAN frames get buffered to SD.
 *
 * OFF    : nothing is written even if SD is mounted.
 * TAGGED : only frames where the sender set PF_LOG_SD in flags (default).
 * ALL    : every incoming CAN frame is logged regardless of flags.
 *          Useful for short debug captures; fills the buffer fast on a busy bus.
 *
 * The mode survives until the next reboot; it is not persisted to NVS.
 * Default after core_sd_store_init() is TAGGED.
 */
typedef enum {
    SD_LOG_MODE_OFF    = 0,
    SD_LOG_MODE_TAGGED = 1,
    SD_LOG_MODE_ALL    = 2,
} sd_log_mode_t;

void          core_sd_store_set_log_mode(sd_log_mode_t mode);
sd_log_mode_t core_sd_store_get_log_mode(void);

#ifdef __cplusplus
}
#endif
