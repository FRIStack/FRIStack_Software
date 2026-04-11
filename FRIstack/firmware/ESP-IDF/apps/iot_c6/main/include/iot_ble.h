#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "ble_proto.h"   /* UUIDs, device name, sensor types, packed structs, node_cmd_t */

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Initialise NimBLE as central.
 * Immediately starts scanning for FRISTACK_BLE_DEVICE_NAME.
 * On connection: discovers service, subscribes to STATUS + SENSOR notifications.
 * On each notification: wraps payload into CAN MSG_DATA_RAW | PF_SRC_BLE and transmits.
 * Automatically reconnects on disconnect.
 */
esp_err_t iot_ble_init(void);

/* True while connected to a Node. */
bool iot_ble_is_connected(void);

/*
 * Send a command to the connected Node (writes to FRISTACK_CHR_CMD_UUID).
 * cmd / param0 / param1: see node_cmd_t in proto_ids.h.
 */
esp_err_t iot_ble_send_cmd(uint8_t cmd, uint8_t param0, uint8_t param1);

#ifdef __cplusplus
}
#endif
