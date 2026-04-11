#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/*
 * core_sd_cli — CLI commands for SD card management.
 *
 * Commands registered:
 *
 *   sd mount             Mount the SD card (calls core_sd_store_init).
 *                        Safe to call even if already mounted.
 *   sd umount            Flush pending records and unmount.
 *   sd status            Show mount state, pending record count, log mode.
 *   sd flush             Force-write all pending records to /sdcard/log.csv now.
 *   sd log off|tagged|all  Set the CAN frame logging mode:
 *                          off     — no logging
 *                          tagged  — only PF_LOG_SD frames (default)
 *                          all     — every CAN frame
 *   sd ls                List files in /sdcard.
 *   sd cat <filename>    Print a file from /sdcard to the console.
 *                        Limited to 256 lines to avoid flooding the terminal.
 *                        Use the full path from /sdcard root, e.g. "log.csv".
 *
 * The SD SPI bus must have been initialised (bus_spi_init) before sd mount
 * will succeed — this is done in app_main() before this CLI registers.
 */
void core_sd_cli_register(void);

#ifdef __cplusplus
}
#endif
