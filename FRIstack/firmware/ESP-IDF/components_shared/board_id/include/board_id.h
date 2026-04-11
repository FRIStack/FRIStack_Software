#pragma once
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * board_id: unique per-board 32-bit identifier stored in NVS.
 *
 * Write-once: board_id_set() refuses to overwrite a non-zero value.
 * Set at first boot or via CLI: `board id set <hex>`
 *
 * Future: migrate to ESP32 eFuse BLOCK3 for hardware-protected ID.
 * For now NVS is sufficient — it survives OTA but can be cleared by
 * a full flash erase (acceptable for dev; burn eFuse at production).
 */

/* Returns the stored board ID, or 0 if not set. */
uint32_t board_id_get(void);

/*
 * If no board ID is stored, derive a unique one from the chip's eFuse MAC
 * and persist it in NVS.  No-op if an ID is already set.
 * Call once from app_main after nvs_flash_init().
 */
void board_id_init_from_mac(void);

/*
 * Writes the board ID to NVS.
 * Returns ESP_ERR_INVALID_STATE if a non-zero ID is already stored
 * (write-once protection).
 */
esp_err_t board_id_set(uint32_t id);

#ifdef __cplusplus
}
#endif
