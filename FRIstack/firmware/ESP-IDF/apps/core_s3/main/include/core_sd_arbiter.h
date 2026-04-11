#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * core_sd_arbiter — SD card ownership token for multi-node writes.
 *
 * Only CORE physically holds the SD card. Other nodes (IOT) that need to
 * write to it must acquire a token via CAN (MSG_CMD_SD_GRANT_REQ).
 * CORE's CAN router calls core_sd_arbiter_acquire() and sends MSG_RSP_SD_GRANT
 * on success or MSG_RSP_SD_DENY if the token is already held.
 *
 * An auto-release watchdog (default 10 s) ensures the token is returned even
 * if the holder crashes or forgets to send MSG_CMD_SD_REL.
 *
 * NODE_BROADCAST (0) is used internally to mean "no holder".
 */

#define SD_ARBITER_TIMEOUT_MS_DEFAULT  10000u

/* Initialise the arbiter. Call once at boot before core_can_router_init(). */
esp_err_t core_sd_arbiter_init(void);

/*
 * Try to acquire the SD token for node_id.
 * Returns ESP_OK if granted, ESP_ERR_INVALID_STATE if already held by
 * another node, ESP_ERR_INVALID_ARG if node_id is NODE_BROADCAST.
 * Starts the auto-release watchdog on success.
 */
esp_err_t core_sd_arbiter_acquire(uint8_t node_id);

/*
 * Release the token. node_id must match the current holder.
 * Returns ESP_OK on success, ESP_ERR_INVALID_STATE if not held by node_id.
 */
esp_err_t core_sd_arbiter_release(uint8_t node_id);

/* Force-release regardless of holder (console override / watchdog). */
void core_sd_arbiter_force_release(void);

/* True when no node holds the token. */
bool core_sd_arbiter_is_free(void);

/* Returns the node_id of the current holder, or NODE_BROADCAST if free. */
uint8_t core_sd_arbiter_get_holder(void);

/* Auto-release watchdog timeout in ms. Set to 0 to disable. Default 10000. */
void     core_sd_arbiter_set_timeout_ms(uint32_t ms);
uint32_t core_sd_arbiter_get_timeout_ms(void);

#ifdef __cplusplus
}
#endif
