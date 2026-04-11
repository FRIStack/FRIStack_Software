#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "ble_proto.h"   /* UUIDs, device name, sensor types, packed structs, node_cmd_t */

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Initialise NimBLE stack and start advertising.
 * Call once from app_main after NVS is initialised.
 */
esp_err_t node_ble_init(void);

/* True while a central is connected. */
bool node_ble_is_connected(void);

/*
 * Send a sensor notification to the connected central.
 * No-op if no central is connected or STATUS/SENSOR CCCD not subscribed.
 */
void node_ble_notify_sensor(const ble_sensor_pkt_t *pkt);
void node_ble_notify_status(const ble_status_pkt_t *pkt);

/* Notify interval in seconds (default 1). Changed by NODE_CMD_SET_RATE. */
void    node_ble_set_notify_rate(uint8_t seconds);
uint8_t node_ble_get_notify_rate(void);

#ifdef __cplusplus
}
#endif
