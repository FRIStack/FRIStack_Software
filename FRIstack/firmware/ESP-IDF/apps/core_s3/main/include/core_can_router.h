#pragma once
#include <stdint.h>
#include <stdbool.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#include "proto_ids.h"
#include "bus_twai.h"
#include "proto_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Record of a board that replied to MSG_ANNOUNCE_REQ */
typedef struct {
    board_type_t board_type;
    uint8_t      board_id_low;   // lower byte of NVS board_id
    uint8_t      node_id;        // node_id_t from the CAN frame src field
    bool         valid;
} connected_board_t;

#define CONNECTED_BOARDS_MAX 4

/*
 * Start the CAN router:
 *   - rx_task: dispatches all incoming CAN frames
 *   - heartbeat_task: sends MSG_HEARTBEAT every second
 *
 * bridge_rxq: if non-NULL, frames that pass PF_NO_FWD check are
 *             posted here for the UART bridge to forward.
 */
esp_err_t core_can_router_init(QueueHandle_t bridge_rxq);

/*
 * Broadcast MSG_ANNOUNCE_REQ and clear the connected_boards table.
 * Call before sleeping 500 ms, then core_can_router_get_connected().
 */
esp_err_t core_can_router_send_announce_req(void);

/*
 * Copy the current connected_boards snapshot into `out` (up to `max` entries).
 * Returns the number of valid entries written.
 */
uint8_t core_can_router_get_connected(connected_board_t *out, uint8_t max);

/* Send a single heartbeat frame immediately (also called from heartbeat_task). */
esp_err_t core_can_router_send_heartbeat(void);

/*
 * Send MSG_CMD_NODE_FWD to IOT — IOT will relay cmd+param0 to NODE via BLE.
 * cmd: node_cmd_t (NODE_CMD_SET_RATE, NODE_CMD_READ_ADC, …)
 * param0: first command parameter
 */
esp_err_t core_can_router_send_node_cmd(uint8_t cmd, uint8_t param0);

/*
 * NODE monitor: when on, each MSG_RSP_NODE_HB and NODE MSG_DATA_RAW
 * received on CAN is printed to stdout in real time.
 */
void core_can_router_set_node_mon(bool on);
bool core_can_router_get_node_mon(void);

/*
 * CAN bus monitor: when on, every validated incoming frame is printed to
 * stdout before it is dispatched. Useful for debugging unknown traffic.
 * Format: [CAN] id=0xXXX type=0xXX src=N dst=N seq=N flags=0xXX p0=XX p1=XX
 */
void core_can_router_set_can_mon(bool on);
bool core_can_router_get_can_mon(void);

/*
 * Block the calling task until IOT sends MSG_ANNOUNCE (its normal boot
 * broadcast), or timeout_ms elapses. Call this right after
 * core_prog_iot_reset_normal() to confirm the board came back up.
 *
 * Returns ESP_OK on success, ESP_ERR_TIMEOUT if no ANNOUNCE arrived in time.
 * Only one caller at a time is supported.
 */
esp_err_t core_can_router_wait_iot_boot(uint32_t timeout_ms);

/*
 * Heartbeat pause — used by quiet mode to stop CORE from flooding the bus
 * while UART0 is used as a terminal. Heartbeat task keeps running but skips
 * the TX when paused; unpausing resumes immediately on the next 1-second tick.
 */
void core_can_router_set_hb_pause(bool pause);
bool core_can_router_get_hb_pause(void);

/*
 * Send MSG_CMD_SILENCE (silence=true) or MSG_CMD_RESUME (silence=false) to
 * all nodes on the bus. Nodes that honour the message will stop their own
 * periodic CAN transmissions until RESUME arrives.
 *
 * Used by 'bridge quiet' to clean up the bus before switching UART0 to CLI.
 */
esp_err_t core_can_router_send_silence(bool silence);

/*
 * SPI bus arbitration CAN helpers.
 * Called from core_spi_cli.c and core_spi_arb.c.
 */

/* Send MSG_CMD_SPI_EVICT to target node — ask it to release SPI bus. */
esp_err_t core_can_router_send_spi_evict(uint8_t target_node);

/* Send MSG_RSP_SPI_GRANT to target node. */
esp_err_t core_can_router_send_spi_grant(uint8_t target_node);

/* Send MSG_RSP_SPI_DENY to target node with current owner info. */
esp_err_t core_can_router_send_spi_deny(uint8_t target_node,
                                         spi_owner_t current_owner,
                                         uint8_t     holder_node);

/* Send MSG_RSP_SPI_STATUS to target node with current owner info. */
esp_err_t core_can_router_send_spi_status(uint8_t target_node,
                                           spi_owner_t owner,
                                           uint8_t     holder_node);

#ifdef __cplusplus
}
#endif
