#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "proto_ids.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * core_spi_arb — SPI bus ownership arbiter for CORE (ESP32-S3).
 *
 * Physical SPI lines are shared with IOT via the board connector.
 * Only one board may drive MOSI/SCK/CS at a time.  CORE is the default
 * owner (SD card mounted at boot).  When IOT needs the bus it sends
 * MSG_CMD_SPI_REQ; CORE responds with GRANT/DENY, unmounts SD, frees
 * the SPI peripheral and releases all pins to HiZ.
 *
 * When IOT is done it sends MSG_CMD_SPI_REL and CORE reclaims the bus.
 * The CLI 'spi owner <core|iot|ext|none>' command allows manual control.
 */

/* Initialize the SPI bus arbiter. Call after bus_spi_init() in main().
 * owner_at_boot: SPI_OWNER_CORE means CORE already has the bus and SD
 * should be mounted (non-fatal if no card present). */
esp_err_t   core_spi_arb_init(spi_owner_t owner_at_boot);

/* Current owner. */
spi_owner_t core_spi_arb_get_owner(void);

/* node_id of the board currently holding the bus (meaningful for IOT). */
uint8_t     core_spi_arb_get_holder_node(void);

/*
 * Transfer ownership.  Handles all physical bus transitions:
 *   CORE -> IOT  : unmount SD, free SPI, release pins, send CAN GRANT to IOT
 *   CORE -> EXT  : unmount SD, free SPI, release pins (no CAN)
 *   CORE -> NONE : unmount SD, free SPI, release pins (no CAN)
 *   IOT  -> CORE : reinit SPI, remount SD
 *   EXT  -> CORE : reinit SPI, remount SD
 *   NONE -> CORE : reinit SPI, remount SD
 *   *    -> IOT  : send CAN GRANT to IOT (bus must already be free)
 *   *    -> EXT  : no CAN (external device, no recipient)
 *
 * If force=false and current owner is IOT, returns ESP_ERR_INVALID_STATE
 * (caller should send MSG_CMD_SPI_EVICT first and wait).
 * If force=true, takes the bus regardless.
 */
esp_err_t core_spi_arb_set_owner(spi_owner_t new_owner, bool force);

/* Called from CAN router when arbitration messages arrive. */
void core_spi_arb_handle_req(uint8_t from_node);         /* MSG_CMD_SPI_REQ    */
void core_spi_arb_handle_rel(uint8_t from_node);         /* MSG_CMD_SPI_REL    */
void core_spi_arb_handle_status_req(uint8_t from_node);  /* MSG_CMD_SPI_STATUS */

#ifdef __cplusplus
}
#endif
