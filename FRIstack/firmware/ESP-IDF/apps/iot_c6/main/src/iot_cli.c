#include "iot_cli.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "esp_console.h"
#include "esp_err.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "subcmd.h"
#include "iot_can_handler.h"
#include "bus_twai.h"
#include "board_id.h"
#include "proto_ids.h"

#define SUBCMD_IS_HELP(s) (strcmp((s), "?") == 0 || strcmp((s), "help") == 0)

static int cmd_info(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("Board   : FRISTACK_IOT (ESP32-C6)\n\n");
    printf("  info                              this summary\n");
    printf("  iot  reset                        reboot this IOT board\n");
    printf("  usb  core|hd                      USB mux request to CORE\n");
    printf("  core reset                        ask CORE to reboot via CAN\n");
    printf("  sd   status                       SD card + bus + buffer state\n");
    printf("  sd   req                          request SPI bus from CORE\n");
    printf("  sd   rel                          release SPI bus\n");
    printf("  sd   mount|umount                 mount/unmount SD card\n");
    printf("  sd   ls                           list files on SD card\n");
    printf("  sd   cat <file>                   print file from SD card\n");
    printf("  sd   buf [status|hwm <n>]         sensor RAM buffer state\n");
    printf("  board id [set <hex>]              board ID management\n");
    printf("  can   speed [125|250|500|1000]    CAN bus speed (kbit/s)\n");
    return 0;
}

static int subcmd_reset(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("Rebooting IOT...\n");
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(50));
    esp_restart();
    return 0;
}

static const subcmd_t s_iot_subcmds[] = {
    { "reset", subcmd_reset, "Reboot this IOT board" },
    { NULL, NULL, NULL }
};

static int cmd_iot(int argc, char **argv)
{
    return subcmd_dispatch(s_iot_subcmds, "iot", argc, argv);
}

static int subcmd_usb_core(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("Requesting CORE to take back USB...\n");
    iot_can_send_usb_release();
    return 0;
}

static int subcmd_usb_hd(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("Requesting CORE to switch USB to IOT/HD...\n");
    iot_can_send_usb_request();
    return 0;
}

static const subcmd_t s_usb_subcmds[] = {
    { "core", subcmd_usb_core, "Ask CORE to reclaim USB (USB -> CORE)" },
    { "hd",   subcmd_usb_hd,   "Ask CORE to route USB to IOT/HD"       },
    { NULL, NULL, NULL }
};

static int cmd_usb(int argc, char **argv)
{
    return subcmd_dispatch(s_usb_subcmds, "usb", argc, argv);
}

static int subcmd_core_reset(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("Sending RESET to CORE...\n");
    iot_can_send_reset(NODE_CORE_S3);
    return 0;
}

static const subcmd_t s_core_subcmds[] = {
    { "reset", subcmd_core_reset, "Ask CORE to reboot (via CAN)" },
    { NULL, NULL, NULL }
};

static int cmd_core(int argc, char **argv)
{
    return subcmd_dispatch(s_core_subcmds, "core", argc, argv);
}

static int subcmd_board_id(int argc, char **argv)
{
    if (argc < 2 || SUBCMD_IS_HELP(argv[1])) {
        printf("board_id = 0x%08X\n", (unsigned)board_id_get());
        printf("Usage: board id [set <hex>]\n");
        printf("  (no args)       print current NVS board ID\n");
        printf("  set <hex>       write board ID (write-once; erase NVS to reset)\n");
        return 0;
    }
    if (!strcmp(argv[1], "set") && argc == 3) {
        uint32_t id = (uint32_t)strtoul(argv[2], NULL, 16);
        esp_err_t err = board_id_set(id);
        if (err == ESP_OK)                     printf("board_id set to 0x%08X\n", (unsigned)id);
        else if (err == ESP_ERR_INVALID_STATE) printf("already set (0x%08X)\n", (unsigned)board_id_get());
        else                                   printf("Error: %s\n", esp_err_to_name(err));
        return 0;
    }
    printf("board id [set <hex>]\n");
    return 1;
}

static const subcmd_t s_board_subcmds[] = {
    { "id", subcmd_board_id, "Board ID: id [set <hex>]" },
    { NULL, NULL, NULL }
};

static int cmd_board(int argc, char **argv)
{
    return subcmd_dispatch(s_board_subcmds, "board", argc, argv);
}

static const uint32_t s_valid_bitrates[] = {
    25000, 50000, 100000, 125000, 250000, 500000, 800000, 1000000
};

static int subcmd_can_speed(int argc, char **argv)
{
    uint32_t cur = bus_twai_get_bitrate();

    if (argc < 2 || SUBCMD_IS_HELP(argv[1])) {
        printf("CAN speed : %u kbit/s\n", (unsigned)(cur / 1000));
        printf("Supported : 25 / 50 / 100 / 125 / 250 / 500 / 800 / 1000 kbit/s\n");
        printf("Usage     : can speed <kbits>\n");
        printf("NOTE      : Use 'can speed set <kbits>' on CORE to change both boards safely.\n");
        printf("            Manual change here breaks CAN until CORE matches.\n");
        return 0;
    }

    uint32_t kbits   = (uint32_t)strtoul(argv[1], NULL, 10);
    uint32_t bitrate = kbits * 1000;

    bool valid = false;
    for (int i = 0; i < (int)(sizeof(s_valid_bitrates) / sizeof(s_valid_bitrates[0])); i++) {
        if (s_valid_bitrates[i] == bitrate) { valid = true; break; }
    }
    if (!valid) {
        printf("Invalid: '%s'. Supported: 25,50,100,125,250,500,800,1000 (kbit/s)\n", argv[1]);
        return 1;
    }
    if (bitrate == cur) {
        printf("Already at %u kbit/s — no change.\n", (unsigned)kbits);
        return 0;
    }

    printf("Changing IOT CAN speed to %u kbit/s...\n", (unsigned)kbits);
    printf("WARNING: CORE must also be set to %u kbit/s or CAN will not work.\n", (unsigned)kbits);
    esp_err_t err = bus_twai_set_bitrate(bitrate);
    if (err == ESP_OK) {
        printf("IOT CAN speed: %u kbit/s\n", (unsigned)kbits);
    } else {
        printf("Failed: %s\n", esp_err_to_name(err));
    }
    return (err == ESP_OK) ? 0 : 1;
}

static const subcmd_t s_can_subcmds[] = {
    { "speed", subcmd_can_speed, "Bus speed: speed [125|250|500|1000]" },
    { NULL, NULL, NULL }
};

static int cmd_can(int argc, char **argv)
{
    return subcmd_dispatch(s_can_subcmds, "can", argc, argv);
}

void iot_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "info",
        .help    = "Print board info and command list",
        .hint    = NULL,
        .func    = cmd_info,
    });
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "iot",
        .help    = "IOT control: iot reset",
        .hint    = NULL,
        .func    = cmd_iot,
    });
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "usb",
        .help    = "USB mux: usb core|hd",
        .hint    = NULL,
        .func    = cmd_usb,
    });
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "core",
        .help    = "CORE control via CAN: core reset",
        .hint    = NULL,
        .func    = cmd_core,
    });
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "board",
        .help    = "Board info: board id [set <hex>]",
        .hint    = NULL,
        .func    = cmd_board,
    });
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "can",
        .help    = "CAN bus: can speed [125|250|500|1000]",
        .hint    = NULL,
        .func    = cmd_can,
    });
}

void iot_cli_init(void)
{
    // console_init() already initialised esp_console
}
