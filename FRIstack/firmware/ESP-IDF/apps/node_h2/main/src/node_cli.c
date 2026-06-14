#include "node_cli.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "esp_console.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "node_ble.h"
#include "board_id.h"

static int cmd_info(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("Board   : FRISTACK_NODE (ESP32-H2)\n\n");
    printf("  info                       this summary\n");
    printf("  features                   hardware feature list\n");
    printf("  pins                       pin assignments\n");
    printf("  ble  status                BLE connection status\n");
    printf("  ble  rate <s>              set notify interval (seconds)\n");
    printf("  node reset                 reboot this NODE board\n");
    printf("  board id [set <hex>]       board ID management\n");
    return 0;
}

static int subcmd_ble_status(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("Connected : %s\n", node_ble_is_connected() ? "yes" : "no (advertising)");
    printf("Notify    : every %u s\n", (unsigned)node_ble_get_notify_rate());
    return 0;
}

static int subcmd_ble_rate(int argc, char **argv)
{
    if (argc < 2) {
        printf("Current rate: %u s\n", (unsigned)node_ble_get_notify_rate());
        printf("Usage: ble rate <seconds>\n");
        return 0;
    }
    unsigned s = (unsigned)strtoul(argv[1], NULL, 10);
    if (s == 0 || s > 255) {
        printf("Rate must be 1–255 seconds\n");
        return 1;
    }
    node_ble_set_notify_rate((uint8_t)s);
    printf("Notify rate set to %u s\n", s);
    return 0;
}

static const struct { const char *name; int (*fn)(int, char**); const char *help; } s_ble_subcmds[] = {
    { "status", subcmd_ble_status, "BLE connection state and notify rate" },
    { "rate",   subcmd_ble_rate,   "Set notify rate: ble rate <seconds>"  },
    { NULL, NULL, NULL }
};

static int cmd_ble(int argc, char **argv)
{
    if (argc < 2) {
        subcmd_ble_status(0, NULL);
        return 0;
    }
    if (strcmp(argv[1], "?") == 0 || strcmp(argv[1], "help") == 0) {
        printf("ble status             BLE connection state and notify rate\n");
        printf("ble rate <s>           set notify interval (1-255 seconds)\n");
        return 0;
    }
    for (int i = 0; s_ble_subcmds[i].name; i++) {
        if (!strcmp(argv[1], s_ble_subcmds[i].name)) {
            return s_ble_subcmds[i].fn(argc - 1, argv + 1);
        }
    }
    printf("ble status|rate <s>  — try 'ble ?' for help\n");
    return 1;
}

static int subcmd_node_reset(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("Rebooting NODE...\n");
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(50));
    esp_restart();
    return 0;
}

static int cmd_node(int argc, char **argv)
{
    if (argc < 2) {
        printf("node reset\n");
        return 0;
    }
    if (!strcmp(argv[1], "reset")) {
        return subcmd_node_reset(argc, argv);
    }
    printf("Unknown subcommand. Usage: node reset\n");
    return 1;
}

static int cmd_board(int argc, char **argv)
{
    if (argc < 2) {
        printf("board_id = 0x%08X\n", (unsigned)board_id_get());
        return 0;
    }
    if (!strcmp(argv[1], "id")) {
        if (argc == 2) {
            printf("board_id = 0x%08X\n", (unsigned)board_id_get());
            return 0;
        }
        if (!strcmp(argv[2], "set") && argc == 4) {
            uint32_t id = (uint32_t)strtoul(argv[3], NULL, 16);
            esp_err_t err = board_id_set(id);
            if (err == ESP_OK)                     printf("board_id set to 0x%08X\n", (unsigned)id);
            else if (err == ESP_ERR_INVALID_STATE)  printf("already set (0x%08X)\n", (unsigned)board_id_get());
            else                                    printf("Error: %s\n", esp_err_to_name(err));
            return 0;
        }
    }
    printf("board id [set <hex>]\n");
    return 1;
}

void node_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "info",  .help = "Print board info and command list", .hint = NULL, .func = cmd_info
    });
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "ble",   .help = "BLE status: ble status|rate <s>",  .hint = NULL, .func = cmd_ble
    });
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "node",  .help = "NODE control: node reset",          .hint = NULL, .func = cmd_node
    });
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "board", .help = "Board ID: board id [set <hex>]",    .hint = NULL, .func = cmd_board
    });
}
