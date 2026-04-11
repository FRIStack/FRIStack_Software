#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * iot_sd_buf — IOT-side RAM ring buffer for NODE sensor data.
 *
 * BLE sensor notifications are pushed here. When the buffer reaches the
 * high-water-mark (HWM), a background task requests the SD token from CORE
 * via CAN (MSG_CMD_SD_GRANT_REQ). On grant, all buffered records are sent
 * to CORE as MSG_DATA_RAW | PF_SRC_BLE | PF_LOG_SD frames. CORE writes
 * them to /sdcard/iot/node_sensor.csv. IOT then releases the token
 * (MSG_CMD_SD_REL).
 *
 * Call iot_sd_buf_init() before iot_can_handler_init().
 * iot_sd_buf_signal_grant() / iot_sd_buf_signal_deny() are called from
 * iot_can_handler when the CORE response arrives.
 */

/* Ring buffer capacity (records). */
#define IOT_SD_BUF_RECORDS    128

/* Flush triggered when pending records reach this count (80% default). */
#define IOT_SD_BUF_HWM        102

typedef struct {
    uint32_t timestamp_ms;   /* esp_timer_get_time() / 1000 at time of push */
    uint8_t  sensor_type;    /* ble_sensor_pkt_t.sensor_type                */
    uint8_t  channel;        /* ble_sensor_pkt_t.channel                    */
    uint8_t  value;          /* ble_sensor_pkt_t.data[0]                    */
} iot_buf_rec_t;

/* Initialise ring buffer, mutex, event group, and flush task. */
esp_err_t iot_sd_buf_init(void);

/* Push one sensor record. Thread-safe. Oldest is dropped on overflow. */
void iot_sd_buf_push(uint32_t timestamp_ms, uint8_t sensor_type,
                     uint8_t channel, uint8_t value);

/* Number of records waiting to be flushed. */
uint16_t iot_sd_buf_pending(void);

/* True if pending >= HWM. */
bool iot_sd_buf_is_hwm(void);

/*
 * Called from iot_can_handler when MSG_RSP_SD_GRANT arrives.
 * Unblocks the flush task to start sending data.
 */
void iot_sd_buf_signal_grant(void);

/*
 * Called from iot_can_handler when MSG_RSP_SD_DENY arrives.
 * Flush task backs off and retries later.
 */
void iot_sd_buf_signal_deny(void);

/* Get/set HWM threshold (records count). Change takes effect on next check. */
void     iot_sd_buf_set_hwm(uint16_t hwm);
uint16_t iot_sd_buf_get_hwm(void);

#ifdef __cplusplus
}
#endif
