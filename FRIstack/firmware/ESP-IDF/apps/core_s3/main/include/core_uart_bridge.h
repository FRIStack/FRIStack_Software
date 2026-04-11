#pragma once
#include <stdint.h>
#include <stdbool.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * UART bridge — two operating modes:
 *
 * NORMAL MODE (bridge on)
 *   Forwards CAN frames to UART0 physical pins (TX=43, RX=44) using SLIP or
 *   ASCII framing, and injects UART0-received SLIP frames back onto the CAN bus.
 *   Useful for sniffing CAN traffic from a host PC or scripting CAN commands.
 *
 *   Wire format (SLIP, each frame between 0xC0 END bytes):
 *     [id_lo][id_hi][flags_byte][dlc][data0..data7]   = 12 bytes before escaping
 *     flags_byte bit0 = extd, bit1 = rtr
 *
 *   ASCII mode (human debugging):
 *     "CAN 0x%03X [%02X %02X ...]\r\n"
 *
 * QUIET MODE (bridge quiet)
 *   Pauses the CORE heartbeat, sends MSG_CMD_SILENCE to all nodes, then turns
 *   the UART0 header into a full interactive CLI terminal.  Connect a 3.3 V
 *   serial adapter at 115200 8N1 and you get the same command set as the
 *   USB-JTAG console.  Type 'bridge resume' on either console to exit.
 *
 *   UART0 pins are the only physically accessible UART header on CORE.
 */

typedef enum {
    BRIDGE_MODE_SLIP  = 0,   /* default: binary SLIP */
    BRIDGE_MODE_ASCII = 1,   /* human-readable */
} bridge_mode_t;

/*
 * Initialise the bridge.
 * rxq: queue of bus_twai_frame_t produced by core_can_router (frames to forward).
 * Starts the TX task (CAN->UART) and RX task (UART->CAN / REPL).
 */
esp_err_t core_uart_bridge_init(QueueHandle_t rxq);

/* Enable or disable CAN->UART forwarding (has no effect in quiet mode). */
void core_uart_bridge_enable(bool en);
bool core_uart_bridge_is_enabled(void);

/* Switch framing mode at runtime (SLIP / ASCII). */
void core_uart_bridge_set_mode(bridge_mode_t mode);
bridge_mode_t core_uart_bridge_get_mode(void);

/*
 * UART RX logging: when enabled, every complete SLIP frame decoded from UART0
 * is also printed to the USB-JTAG console (in addition to being injected into
 * CAN). Off by default — only useful when debugging what a host is sending.
 */
void core_uart_bridge_set_log(bool en);
bool core_uart_bridge_get_log(void);

/*
 * Quiet mode: when true the bridge_rx_task runs an interactive REPL on UART0
 * instead of decoding SLIP frames.  Normally set/cleared through the CLI
 * ('bridge quiet' / 'bridge resume') so you don't need to call this directly.
 */
void core_uart_bridge_set_quiet(bool quiet);
bool core_uart_bridge_get_quiet(void);

/* Register the 'bridge' CLI command. */
void core_uart_bridge_cli_register(void);

#ifdef __cplusplus
}
#endif
