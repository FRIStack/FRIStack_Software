#pragma once
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Start the IOT CAN rx task.
 * Handles:
 *   MSG_ANNOUNCE_REQ  — replies with MSG_ANNOUNCE (board_type + board_id_low)
 *   MSG_HEARTBEAT     — replies with MSG_PONG (skipped when silenced)
 *   MSG_CMD_USB_SEL   — logs the USB path switch commanded by CORE
 *   MSG_CMD_SILENCE   — sets silenced flag; stops periodic CAN output
 *   MSG_CMD_RESUME    — clears silenced flag; resumes normal operation
 *
 * Also exposes iot_can_send_usb_release() for the 'usb release' CLI command.
 */
esp_err_t iot_can_handler_init(void);

/* Send MSG_CMD_USB_REL to CORE — "I'm done with USB, give it back." */
esp_err_t iot_can_send_usb_release(void);

/* Send MSG_CMD_USB_REQ to CORE — "please switch USB to HD/IOT path." */
esp_err_t iot_can_send_usb_request(void);

/* Send MSG_CMD_RESET to target node. Use NODE_CORE_S3 to reboot CORE. */
esp_err_t iot_can_send_reset(uint8_t target_node);

/* Send MSG_CMD_SD_GRANT_REQ to CORE — "I need the SD token." */
esp_err_t iot_can_send_sd_req(void);

/* Send MSG_CMD_SD_REL to CORE — "I'm done with SD, releasing token." */
esp_err_t iot_can_send_sd_rel(void);

/* Send MSG_CMD_SPI_REQ to CORE — "I want the SPI bus." */
esp_err_t iot_can_send_spi_req(void);

/* Send MSG_CMD_SPI_REL to CORE — "I am done with the SPI bus." */
esp_err_t iot_can_send_spi_rel(void);

/* Send MSG_CMD_SPI_STATUS to CORE — query current SPI bus owner. */
esp_err_t iot_can_send_spi_status_req(void);

/*
 * Returns true while IOT has received MSG_CMD_SILENCE and not yet MSG_CMD_RESUME.
 * Check this in iot_ble.c or any other module that does periodic CAN TX,
 * so that all unsolicited output stops during CORE quiet mode.
 */
bool iot_can_handler_is_silenced(void);

#ifdef __cplusplus
}
#endif
