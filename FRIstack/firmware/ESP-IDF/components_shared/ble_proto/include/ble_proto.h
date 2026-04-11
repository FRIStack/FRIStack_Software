#pragma once
/*
 * ble_proto.h — FRIstack BLE wire protocol: UUIDs, device name, packed structs.
 *
 * Shared by:
 *   node_h2  — peripheral: populates and sends these packets
 *   iot_c6   — central: receives and decodes them
 *   core_s3  — (future) if CORE ever hosts a BLE role
 *
 * Only wire-level definitions live here. App-specific logic stays in
 * node_ble.h / iot_ble.h.
 */

#include <stdint.h>
#include "proto_ids.h"   /* node_cmd_t, node_id_t */

#define FRISTACK_NODE_SVC_UUID      0xAB00
#define FRISTACK_CHR_STATUS_UUID    0xAB01   /* READ | NOTIFY — node health  */
#define FRISTACK_CHR_SENSOR_UUID    0xAB02   /* READ | NOTIFY — sensor data  */
#define FRISTACK_CHR_CMD_UUID       0xAB03   /* WRITE         — commands     */

#define FRISTACK_BLE_DEVICE_NAME    "FRIStack-Node"

typedef enum {
    NODE_SENSOR_DEMO   = 0x00,  /* placeholder / demo counter          */
    NODE_SENSOR_ADC    = 0x01,  /* ADC channel reading                 */
    NODE_SENSOR_I2C    = 0x02,  /* I2C register read result            */
    NODE_SENSOR_SPI    = 0x03,  /* SPI register read result            */
    NODE_SENSOR_GPIO   = 0x04,  /* GPIO state                          */
} node_sensor_type_t;

#pragma pack(push, 1)

/* Characteristic 0xAB01 — STATUS (6 bytes) */
typedef struct {
    uint8_t  node_id;       /* NODE_NODE_H2 = 3                        */
    uint8_t  flags;         /* reserved, set to 0                      */
    uint16_t uptime_s;      /* seconds since boot (wraps at 65535)     */
    int8_t   rssi;          /* BLE RSSI as seen by NODE (dBm)          */
    uint8_t  notify_rate_s; /* current sensor notify interval          */
} ble_status_pkt_t;

/* Characteristic 0xAB02 — SENSOR (6 bytes) */
typedef struct {
    uint8_t sensor_type;    /* node_sensor_type_t                      */
    uint8_t channel;        /* ADC ch / I2C addr / SPI cs              */
    uint8_t data[4];        /* raw value, little-endian                */
} ble_sensor_pkt_t;

/* Characteristic 0xAB03 — CMD write (3 bytes) */
typedef struct {
    uint8_t cmd;            /* node_cmd_t                              */
    uint8_t param0;
    uint8_t param1;
} ble_cmd_pkt_t;

#pragma pack(pop)
