#include "core_i2c_cli.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#include "esp_console.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "subcmd.h"
#include "bus_i2c.h"

static const char *TAG = "i2c_cli";

/*
 * Probe 0x08..0x77 — the valid 7-bit range (0x00-0x07 and 0x78-0x7F are
 * reserved by the I2C spec). Each probe sends a START + address + STOP and
 * checks for an ACK. Expect ~10 ms total scan time at 400 kHz.
 *
 * Grid layout is borrowed from i2cdetect(1): rows = upper nibble,
 * columns = lower nibble. "--" means not probed (reserved), "XX" means no
 * device, "HH" shows the address of a found device.
 */
static int subcmd_scan(int argc, char **argv)
{
    (void)argc; (void)argv;

    if (!bus_i2c_is_ready()) {
        printf("I2C bus not initialised\n");
        return 1;
    }

    printf("     0  1  2  3  4  5  6  7  8  9  a  b  c  d  e  f\n");

    int found = 0;
    for (int row = 0; row < 8; row++) {
        printf("%02x: ", row * 16);
        for (int col = 0; col < 16; col++) {
            uint8_t addr = (uint8_t)(row * 16 + col);

            /* Skip reserved address ranges */
            if (addr < 0x08 || addr > 0x77) {
                printf("   ");
                continue;
            }

            esp_err_t err = bus_i2c_probe(addr);
            if (err == ESP_OK) {
                printf("%02x ", addr);
                found++;
            } else {
                printf("-- ");
            }
        }
        printf("\n");
    }

    printf("Found %d device(s)\n", found);
    return 0;
}

static int subcmd_read(int argc, char **argv)
{
    /* argv: read <addr_hex> <reg_hex> [len] */
    if (argc < 3) {
        printf("Usage: i2c read <addr_hex> <reg_hex> [len=1]\n");
        printf("  Example: i2c read 68 00 7\n");
        return 1;
    }

    if (!bus_i2c_is_ready()) { printf("I2C bus not initialised\n"); return 1; }

    uint8_t addr = (uint8_t)strtoul(argv[1], NULL, 16);
    uint8_t reg  = (uint8_t)strtoul(argv[2], NULL, 16);
    int     len  = (argc >= 4) ? atoi(argv[3]) : 1;

    if (len <= 0 || len > 32) {
        printf("len must be 1..32\n");
        return 1;
    }

    uint8_t buf[32] = {0};
    esp_err_t err = bus_i2c_reg_read(addr, reg, buf, (size_t)len, pdMS_TO_TICKS(100));
    if (err != ESP_OK) {
        printf("Read failed: %s  (device 0x%02X present?)\n",
               esp_err_to_name(err), addr);
        return 1;
    }

    printf("0x%02X reg=0x%02X:", addr, reg);
    for (int i = 0; i < len; i++) {
        printf(" %02X", buf[i]);
    }
    printf("\n");
    return 0;
}

static int subcmd_write(int argc, char **argv)
{
    /* argv: write <addr_hex> <reg_hex> <byte_hex> [byte_hex ...] */
    if (argc < 4) {
        printf("Usage: i2c write <addr_hex> <reg_hex> <byte_hex> [byte_hex ...]\n");
        printf("  Example: i2c write 68 6B 00\n");
        return 1;
    }

    if (!bus_i2c_is_ready()) { printf("I2C bus not initialised\n"); return 1; }

    uint8_t addr = (uint8_t)strtoul(argv[1], NULL, 16);
    uint8_t reg  = (uint8_t)strtoul(argv[2], NULL, 16);

    /* Collect data bytes — bus_i2c_reg_write allows up to 31 */
    uint8_t data[31];
    int     data_len = 0;
    for (int i = 3; i < argc && data_len < 31; i++) {
        data[data_len++] = (uint8_t)strtoul(argv[i], NULL, 16);
    }

    esp_err_t err = bus_i2c_reg_write(addr, reg, data, (size_t)data_len,
                                       pdMS_TO_TICKS(100));
    if (err != ESP_OK) {
        printf("Write failed: %s\n", esp_err_to_name(err));
        return 1;
    }

    printf("Written %d byte(s) to 0x%02X reg=0x%02X\n", data_len, addr, reg);
    return 0;
}

static int subcmd_dump(int argc, char **argv)
{
    /* argv: dump <addr_hex> <start_reg_hex> <len> */
    if (argc < 4) {
        printf("Usage: i2c dump <addr_hex> <start_reg_hex> <len>\n");
        printf("  Example: i2c dump 68 00 128\n");
        printf("  Maximum len: 256\n");
        return 1;
    }

    if (!bus_i2c_is_ready()) { printf("I2C bus not initialised\n"); return 1; }

    uint8_t addr      = (uint8_t)strtoul(argv[1], NULL, 16);
    uint8_t start_reg = (uint8_t)strtoul(argv[2], NULL, 16);
    int     len       = atoi(argv[3]);

    if (len <= 0 || len > 256) {
        printf("len must be 1..256\n");
        return 1;
    }

    /* Read in chunks of 32 (bus_i2c_reg_read has no hard limit but smaller
     * chunks are safer when auto-increment register behaviour is uncertain). */
    uint8_t buf[256] = {0};
    int     done     = 0;

    while (done < len) {
        int chunk = len - done;
        if (chunk > 32) chunk = 32;

        uint8_t cur_reg = (uint8_t)(start_reg + done);
        esp_err_t err = bus_i2c_reg_read(addr, cur_reg, buf + done,
                                          (size_t)chunk, pdMS_TO_TICKS(100));
        if (err != ESP_OK) {
            printf("Read failed at reg=0x%02X: %s\n", cur_reg, esp_err_to_name(err));
            return 1;
        }
        done += chunk;
    }

    /* Print hex dump — 16 bytes per row, with address and ASCII side panel */
    printf("Dump 0x%02X  reg=0x%02X..0x%02X  (%d bytes):\n",
           addr, start_reg, (uint8_t)(start_reg + len - 1), len);

    for (int i = 0; i < len; i += 16) {
        /* Register address column */
        printf("  [%02X] ", (unsigned)(start_reg + i));

        /* Hex bytes */
        for (int j = 0; j < 16; j++) {
            if (i + j < len) {
                printf("%02X ", buf[i + j]);
            } else {
                printf("   ");  /* pad incomplete last row */
            }
        }

        /* ASCII panel — printable chars only */
        printf(" |");
        for (int j = 0; j < 16 && i + j < len; j++) {
            uint8_t c = buf[i + j];
            printf("%c", isprint(c) ? (char)c : '.');
        }
        printf("|\n");
    }

    return 0;
}

static const subcmd_t s_i2c_subcmds[] = {
    { "scan",  subcmd_scan,  "Probe 0x08..0x77, show found devices" },
    { "read",  subcmd_read,  "Read register: read <addr> <reg> [len=1]" },
    { "write", subcmd_write, "Write register: write <addr> <reg> <byte>..." },
    { "dump",  subcmd_dump,  "Hex dump: dump <addr> <start_reg> <len>" },
    { NULL, NULL, NULL }
};

static int cmd_i2c(int argc, char **argv)
{
    return subcmd_dispatch(s_i2c_subcmds, "i2c", argc, argv);
}

void core_i2c_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "i2c",
        .help    = "I2C bus: i2c scan|read|write|dump",
        .hint    = NULL,
        .func    = cmd_i2c,
    });
    ESP_LOGI(TAG, "I2C CLI registered");
}
