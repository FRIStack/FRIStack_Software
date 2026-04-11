#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "proto_ids.h"

#define PROTO_VERSION 1

/* 11-bit CAN ID: [prio:3][type:8] */
static inline uint16_t proto_can_id(uint8_t prio, uint8_t msg_type) {
    return (uint16_t)(((prio & 0x7) << 8) | (msg_type & 0xFF));
}
static inline uint8_t proto_msg_type(uint16_t can_id) { return (uint8_t)(can_id & 0xFF); }
static inline uint8_t proto_prio(uint16_t can_id)     { return (uint8_t)((can_id >> 8) & 0x7); }

/* Priorities (lower number = higher priority on CAN if you choose that convention) */
typedef enum {
    PRIO_CRIT = 0,   // errors, bus health
    PRIO_CMD  = 1,   // commands
    PRIO_RSP  = 2,   // responses
    PRIO_TEL  = 3,   // telemetry
    PRIO_LOG  = 4
} proto_prio_t;

/* Message types (start small, extend later) */
typedef enum {
    MSG_ANNOUNCE      = 0x01,  // board->broadcast on boot; p0=board_type, p1=board_id_low
    MSG_HEARTBEAT     = 0x02,
    MSG_PING          = 0x03,
    MSG_PONG          = 0x04,
    MSG_ERROR         = 0x05,
    MSG_ANNOUNCE_REQ  = 0x06,  // CORE->broadcast: "identify yourself"

    MSG_TEL_POWER = 0x10,
    MSG_TEL_ENV   = 0x11,

    MSG_CMD_SET_MODE    = 0x20,
    MSG_RSP_SET_MODE    = 0x21,
    MSG_CMD_READ_SENSOR = 0x22,
    MSG_RSP_READ_SENSOR = 0x23,

    /* USB mux control — flows between CORE and connected board */
    MSG_CMD_USB_SEL     = 0x30,  // CORE->board: p0=usb_path_t (0=CORE,1=HD)
    MSG_RSP_USB_SEL     = 0x31,  // board->CORE: p0=usb_path_t (acknowledgement)
    MSG_CMD_USB_REL     = 0x32,  // board->CORE: "I'm done, return USB to CORE"
    MSG_CMD_USB_REQ     = 0x33,  // board->CORE: "please switch USB to me (HD path)"

    MSG_CMD_RESET       = 0x80,  // board->board: request soft reset of target (p0=target node_id)

    /* Tagged data payload */
    MSG_DATA_RAW        = 0x40,  // generic payload; use PF_SRC_* flags to tag origin

    /* SD logging control */
    MSG_CMD_SD_MODE     = 0x50,  // p0=0 off, p0=1 on, p0=2 rotate

    /*
     * SD ownership handshake (for future direct SD access by eligible nodes).
     * Current flow: nodes set PF_LOG_SD and CORE buffers/writes on their behalf.
     * These messages reserve the protocol space for when nodes can hold the bus.
     */
    MSG_CMD_SD_GRANT_REQ = 0x51, // node->CORE: request SD write token
    MSG_RSP_SD_GRANT     = 0x52, // CORE->node: token granted, you may assert CS
    MSG_RSP_SD_DENY      = 0x53, // CORE->node: busy, retry later
    MSG_CMD_SD_REL       = 0x54, // node->CORE: releasing SD, CS deasserted

    /* SPI bus ownership arbitration */
    MSG_CMD_SPI_REQ    = 0x55,  // board->CORE: request SPI bus
    MSG_RSP_SPI_GRANT  = 0x56,  // CORE->board: bus granted
    MSG_RSP_SPI_DENY   = 0x57,  // CORE->board: bus denied; p0=current spi_owner_t
    MSG_CMD_SPI_REL    = 0x58,  // board->CORE: releasing bus
    MSG_CMD_SPI_STATUS = 0x59,  // any->CORE: query current owner
    MSG_RSP_SPI_STATUS = 0x5A,  // CORE->any: p0=spi_owner_t, p1=holder node_id
    MSG_CMD_SPI_EVICT  = 0x5B,  // CORE->board: release bus now

    /* NODE relay — CORE <-> IOT, forwarded to/from NODE via BLE */
    MSG_CMD_NODE_FWD = 0x60,     // CORE->IOT: p0=node_cmd_t, p1=param0 → BLE write to NODE
    MSG_RSP_NODE_HB  = 0x61,     // IOT->CORE: NODE status heartbeat; p0=rssi(int8), p1=uptime_s low byte

    /*
     * Console quiet mode — CORE tells all boards to stop broadcasting so
     * that the UART0 physical header can be used as a clean CLI terminal.
     *
     * MSG_CMD_SILENCE : stop all periodic TX (PONG, NODE data forwarding…)
     * MSG_CMD_RESUME  : return to normal operation
     *
     * Boards that receive SILENCE should stop all unsolicited CAN output
     * until they receive RESUME or reboot.
     */
    MSG_CMD_SILENCE = 0x70,
    MSG_CMD_RESUME  = 0x71,

    /*
     * Coordinated CAN bus speed change — sent by CORE to a target board.
     * p0 = target kbit/s low byte, p1 = target kbit/s high byte.
     * Receiver applies the new bitrate immediately after receiving this frame.
     * CORE must wait ~200 ms before switching its own speed so that both
     * sides complete their driver reinit before resuming traffic.
     */
    MSG_CMD_CAN_SPEED = 0x72,
} proto_msg_type_t;

/* ANNOUNCE message payload layout (p0, p1 of proto_frame8_t) */
/* p0 = board_type_t   p1 = lower byte of board_id (NVS) */

/* Compact frame that fits CAN classic (8 bytes payload) */
#pragma pack(push, 1)
typedef struct {
    uint8_t  v;        // protocol version
    uint8_t  src;      // node_id_t
    uint8_t  dst;      // node_id_t (0=broadcast)
    uint8_t  seq;      // sequence number
    uint8_t  flags;    // bit0=ack_req, bit1=ack, bit2=err, ...
    uint8_t  len;      // data length (0..2) because we need CRC too (see below)
    uint16_t crc;      // CRC16 over (v..data)
    uint8_t  data[0];  // flexible; actual bytes follow
} proto_hdr_t;
#pragma pack(pop)

/*
CAN classic gives you 8 bytes total. With header fields above you can't fit much.
So for CAN classic: use a smaller header OR put CRC at end and keep a strict layout.
Better: define fixed 8-byte "mini frame" now:
*/
typedef struct __attribute__((packed)) {
    uint8_t  v;        // 1
    uint8_t  src;      // 2
    uint8_t  dst;      // 3
    uint8_t  seq;      // 4
    uint8_t  flags;    // 5
    uint8_t  p0;       // 6 payload byte 0
    uint8_t  p1;       // 7 payload byte 1
    uint8_t  crc8;     // 8 CRC8 over bytes [0..6]
} proto_frame8_t;

/* flags */
#define PF_ACK_REQ  (1u<<0)   // sender wants an ACK
#define PF_ACK      (1u<<1)   // this frame is an ACK
#define PF_ERR      (1u<<2)   // payload describes an error
#define PF_LOG_SD   (1u<<3)   // frame should be persisted to SD card
#define PF_SRC_I2C  (1u<<4)   // payload originated from I2C
#define PF_SRC_I2S  (1u<<5)   // payload originated from I2S
#define PF_NO_FWD   (1u<<6)   // do not forward this frame to UART bridge
#define PF_SRC_BLE  (1u<<7)   // payload originated from BLE (Node->IoT->CAN path)