#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * iot_spi_ctrl — IOT-side SPI bus controller.
 *
 * IOT does NOT own the SPI bus at boot.  It must request the bus from
 * CORE via CAN (MSG_CMD_SPI_REQ) and wait for GRANT (MSG_RSP_SPI_GRANT)
 * before calling bus_spi_init().  When done, it releases via MSG_CMD_SPI_REL.
 *
 * CORE may force a release by sending MSG_CMD_SPI_EVICT, which triggers
 * iot_spi_ctrl_evict() — the bus is released and REL sent immediately.
 */

/* Initialize controller state.  Does NOT init SPI — waits for GRANT. */
esp_err_t iot_spi_ctrl_init(void);

/* Request SPI bus from CORE.  Blocks until GRANT/DENY or timeout.
 * On GRANT: calls bus_spi_init() and marks IOT as owner.
 * Returns ESP_OK if bus acquired, ESP_FAIL if denied, ESP_ERR_TIMEOUT. */
esp_err_t iot_spi_ctrl_request(uint32_t timeout_ms);

/* Release SPI bus back to CORE.  Unmounts SD if mounted, calls
 * bus_spi_deinit(), releases pins to HiZ, sends MSG_CMD_SPI_REL. */
void iot_spi_ctrl_release(void);

/* True while IOT holds the SPI bus. */
bool iot_spi_ctrl_is_owner(void);

/* Mount SD card at /sdcard (must own bus first). */
esp_err_t iot_spi_ctrl_mount_sd(void);

/* Unmount SD card. */
esp_err_t iot_spi_ctrl_umount_sd(void);

/* True while SD is mounted. */
bool iot_spi_ctrl_sd_is_mounted(void);

/* Called from iot_can_handler when CORE responds: */
void iot_spi_ctrl_signal_grant(void);
void iot_spi_ctrl_signal_deny(void);

/* Called when CORE sends MSG_CMD_SPI_EVICT — release immediately. */
void iot_spi_ctrl_evict(void);

#ifdef __cplusplus
}
#endif
