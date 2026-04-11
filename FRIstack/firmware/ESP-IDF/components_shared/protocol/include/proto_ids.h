#pragma once
#include <stdint.h>

/* Keep node IDs stable forever (printed on PCB / in docs) */
typedef enum {
    NODE_BROADCAST = 0,

    NODE_CORE_S3   = 1,
    NODE_IOT_C6    = 2,
    NODE_NODE_H2   = 3,

    /* reserve ranges */
    NODE_SENSOR_1  = 10,
    NODE_SENSOR_2  = 11,

    NODE_MAX = 127
} node_id_t;

/* Board type (useful for ANNOUNCE) */
typedef enum {
    BOARD_UNKNOWN = 0,
    BOARD_CORE_S3 = 1,
    BOARD_IOT_C6  = 2,
    BOARD_NODE_H2 = 3,
} board_type_t;

/* BLE command codes — forwarded CORE->IOT->NODE via MSG_CMD_NODE_FWD */
typedef enum {
    NODE_CMD_READ_ADC  = 0x01,  /* param0 = ADC channel               */
    NODE_CMD_READ_I2C  = 0x02,  /* param0 = i2c_addr, param1 = reg    */
    NODE_CMD_READ_SPI  = 0x03,  /* param0 = spi_cs,   param1 = reg    */
    NODE_CMD_SET_RATE  = 0x10,  /* param0 = notify interval (seconds) */
} node_cmd_t;

/* SPI bus ownership — carried in p0 of SPI arbitration messages */
typedef enum {
    SPI_OWNER_NONE = 0,
    SPI_OWNER_CORE = 1,
    SPI_OWNER_IOT  = 2,
    SPI_OWNER_EXT  = 3,
} spi_owner_t;