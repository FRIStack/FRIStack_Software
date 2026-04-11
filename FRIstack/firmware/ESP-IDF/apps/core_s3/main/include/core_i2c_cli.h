#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/*
 * core_i2c_cli — CLI commands for I2C bus diagnostics and testing.
 *
 * All commands use the shared bus_i2c driver which must have been initialised
 * by bus_i2c_init() in app_main() before any command is run. The CLI will
 * print a clear error if the bus is not ready.
 *
 * Commands registered under 'i2c':
 *
 *   i2c scan
 *       Probe every 7-bit address from 0x08 to 0x77.
 *       Prints ACKing addresses in a grid, plus a count at the end.
 *       Useful as the first thing to run when connecting a new sensor.
 *
 *   i2c read <addr_hex> <reg_hex> [len]
 *       Read 'len' bytes (default 1) starting at register 'reg' from device
 *       at 7-bit address 'addr'. Both addresses in hex (no 0x prefix needed).
 *       Uses a combined write-then-read (repeated START) transaction.
 *
 *   i2c write <addr_hex> <reg_hex> <byte_hex> [byte_hex ...]
 *       Write one or more bytes to a register on the device.
 *       Up to 31 data bytes per call (bus_i2c_reg_write limit).
 *
 *   i2c dump <addr_hex> <start_reg_hex> <len>
 *       Print a formatted hex dump of 'len' consecutive registers starting
 *       at 'start_reg'. 16 bytes per row with ASCII side-by-side.
 *       Maximum 256 bytes per call to keep output manageable.
 */
void core_i2c_cli_register(void);

#ifdef __cplusplus
}
#endif
