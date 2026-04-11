#include "core_can_cli.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "esp_console.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "subcmd.h"
#include "bus_twai.h"
#include "proto_frame.h"
#include "proto_ids.h"
#include "proto_crc.h"
#include "core_can_router.h"
#include "core_usb_mux.h"
#include "board_id.h"

/* True when the user typed '?' or 'help' as the first argument */
#define SUBCMD_IS_HELP(s) (strcmp((s), "?") == 0 || strcmp((s), "help") == 0)

static int subcmd_stats(int argc, char **argv)
{
    (void)argc; (void)argv;
    bus_twai_stats_t s;
    bus_twai_get_stats(&s);
    printf("TX ok=%-6u fail=%-6u\n", (unsigned)s.tx_ok, (unsigned)s.tx_fail);
    printf("RX ok=%-6u drop=%-6u\n", (unsigned)s.rx_ok, (unsigned)s.rx_drop);
    printf("Bus off=%-4u err_passive=%-4u\n",
           (unsigned)s.bus_off, (unsigned)s.err_passive);
    return 0;
}

static int subcmd_send(int argc, char **argv)
{
    /* argv[0]="send"  argv[1]=id_hex  argv[2..]=data bytes */
    if (argc < 3) {
        printf("Usage: send <id_hex> <byte0_hex> [byte1..byte7]\n");
        return 1;
    }

    uint32_t id = (uint32_t)strtoul(argv[1], NULL, 16);
    uint8_t  data[8] = {0};
    uint8_t  len = 0;

    for (int i = 2; i < argc && len < 8; i++) {
        data[len++] = (uint8_t)strtoul(argv[i], NULL, 16);
    }

    esp_err_t err = bus_twai_send(id, false, data, len, pdMS_TO_TICKS(100));
    if (err == ESP_OK) {
        printf("TX id=0x%03X len=%u\n", (unsigned)id, len);
    } else {
        printf("TX failed: %s\n", esp_err_to_name(err));
    }
    return (err == ESP_OK) ? 0 : 1;
}

static int subcmd_hb(int argc, char **argv)
{
    if (argc < 2 || SUBCMD_IS_HELP(argv[1])) {
        printf("Heartbeat TX: %s\n", core_can_router_get_hb_pause() ? "paused" : "running");
        printf("Usage: hb on|off\n");
        printf("  on   resume periodic heartbeat to IOT (1 s)\n");
        printf("  off  pause heartbeat TX (IOT stops sending PONG)\n");
        return 0;
    }
    if (!strcmp(argv[1], "on")) {
        core_can_router_set_hb_pause(false);
        core_can_router_send_heartbeat();
        printf("Heartbeat resumed\n");
        return 0;
    }
    if (!strcmp(argv[1], "off")) {
        core_can_router_set_hb_pause(true);
        printf("Heartbeat paused (TX stopped)\n");
        return 0;
    }
    printf("hb on|off\n");
    return 1;
}

static const char *board_type_name(board_type_t t)
{
    switch (t) {
        case BOARD_CORE_S3: return "core_s3";
        case BOARD_IOT_C6:  return "iot_c6";
        case BOARD_NODE_H2: return "node_h2";
        default:            return "unknown";
    }
}

static board_type_t board_type_from_name(const char *name)
{
    if (!strcmp(name, "iot")  || !strcmp(name, "iot_c6"))  return BOARD_IOT_C6;
    if (!strcmp(name, "node") || !strcmp(name, "node_h2")) return BOARD_NODE_H2;
    if (!strcmp(name, "core") || !strcmp(name, "core_s3")) return BOARD_CORE_S3;
    return BOARD_UNKNOWN;
}

static void print_board(int idx, const connected_board_t *b)
{
    printf("  [%d] node=%-3u  %-10s  id_low=0x%02X\n",
           idx, b->node_id, board_type_name(b->board_type), b->board_id_low);
}

/* Scan bus, wait ms, return count. */
static uint8_t scan_boards(connected_board_t *out, uint8_t max, uint32_t wait_ms)
{
    core_can_router_send_announce_req();
    vTaskDelay(pdMS_TO_TICKS(wait_ms));
    return core_can_router_get_connected(out, max);
}

static int subcmd_usb(int argc, char **argv)
{
    if (argc < 2 || SUBCMD_IS_HELP(argv[1])) {
        printf("usb connect [iot|node|core]\n");
        return 0;
    }

    if (!strcmp(argv[1], "connect")) {
        board_type_t filter = BOARD_UNKNOWN;
        if (argc >= 3) {
            filter = board_type_from_name(argv[2]);
            if (filter == BOARD_UNKNOWN) {
                printf("Unknown board name '%s'. Use: iot, node, core\n", argv[2]);
                return 1;
            }
        }

        printf("Scanning CAN bus...\n");
        connected_board_t boards[CONNECTED_BOARDS_MAX];
        uint8_t count = scan_boards(boards, CONNECTED_BOARDS_MAX, 500);

        if (count == 0) {
            printf("No boards replied.\n");
            return 0;
        }

        /* Apply optional filter */
        connected_board_t *target = NULL;
        uint8_t matches = 0;
        for (int i = 0; i < count; i++) {
            print_board(i, &boards[i]);
            if (filter == BOARD_UNKNOWN || boards[i].board_type == filter) {
                target = &boards[i];
                matches++;
            }
        }

        if (filter != BOARD_UNKNOWN && matches == 0) {
            printf("No '%s' board found on bus.\n", board_type_name(filter));
            return 0;
        }
        if (matches > 1) {
            printf("WARNING: %u matching boards — specify node ID with 'can board id'.\n",
                   matches);
            return 0;
        }

        printf("Switching USB -> HD  (node=%u %s)\n",
               target->node_id, board_type_name(target->board_type));
        fflush(stdout);
        vTaskDelay(pdMS_TO_TICKS(100));
        usb_mux_set(USB_PATH_HD);
        printf("USB -> HD\n");
        return 0;
    }

    printf("usb: unknown subcommand '%s'. Try 'usb ?'\n", argv[1]);
    return 1;
}

static int subcmd_board(int argc, char **argv)
{
    if (argc < 2 || SUBCMD_IS_HELP(argv[1])) {
        printf("Usage: board <subcommand>\n");
        printf("  list              scan CAN bus and list all connected boards\n");
        printf("  find <name>       find board by type: iot, node, core\n");
        printf("  id                print this board's NVS ID\n");
        printf("  id set <hex>      set this board's NVS ID (write-once until NVS erase)\n");
        return 0;
    }

    /* board list */
    if (!strcmp(argv[1], "list")) {
        printf("Scanning CAN bus...\n");
        connected_board_t boards[CONNECTED_BOARDS_MAX];
        uint8_t count = scan_boards(boards, CONNECTED_BOARDS_MAX, 500);
        if (count == 0) {
            printf("No boards found.\n");
            return 0;
        }
        printf("%u board(s) on bus:\n", count);
        for (int i = 0; i < count; i++) {
            print_board(i, &boards[i]);
        }
        return 0;
    }

    /* board find <name> */
    if (!strcmp(argv[1], "find")) {
        if (argc < 3) {
            printf("board find <name>  (iot, node, core)\n");
            return 1;
        }
        board_type_t want = board_type_from_name(argv[2]);
        if (want == BOARD_UNKNOWN) {
            printf("Unknown board name '%s'. Use: iot, node, core\n", argv[2]);
            return 1;
        }

        printf("Looking for '%s' on CAN bus...\n", board_type_name(want));
        connected_board_t boards[CONNECTED_BOARDS_MAX];
        uint8_t count = scan_boards(boards, CONNECTED_BOARDS_MAX, 500);
        uint8_t found = 0;
        for (int i = 0; i < count; i++) {
            if (boards[i].board_type == want) {
                print_board((int)found, &boards[i]);
                found++;
            }
        }
        if (found == 0) {
            printf("No '%s' board found.\n", board_type_name(want));
        }
        return 0;
    }

    /* board id [set <hex>] */
    if (!strcmp(argv[1], "id")) {
        if (argc == 2) {
            printf("board_id = 0x%08X\n", (unsigned)board_id_get());
            return 0;
        }
        if (argc == 4 && !strcmp(argv[2], "set")) {
            uint32_t id = (uint32_t)strtoul(argv[3], NULL, 16);
            esp_err_t err = board_id_set(id);
            if (err == ESP_OK) {
                printf("board_id set to 0x%08X\n", (unsigned)id);
            } else if (err == ESP_ERR_INVALID_STATE) {
                printf("board_id already set (0x%08X) — erase NVS to reset\n",
                       (unsigned)board_id_get());
            } else {
                printf("Error: %s\n", esp_err_to_name(err));
            }
            return (err == ESP_OK) ? 0 : 1;
        }
    }

    printf("board: unknown subcommand '%s'. Try 'board ?'\n", argv[1]);
    return 1;
}

static int subcmd_node_mon(int argc, char **argv)
{
    if (argc < 2 || SUBCMD_IS_HELP(argv[1])) {
        printf("NODE monitor: %s\n",
               core_can_router_get_node_mon() ? "on" : "off");
        printf("Usage: node mon on|off\n");
        return 0;
    }
    if (!strcmp(argv[1], "on")) {
        core_can_router_set_node_mon(true);
        printf("NODE monitor: ON\n");
    } else if (!strcmp(argv[1], "off")) {
        core_can_router_set_node_mon(false);
        printf("NODE monitor OFF\n");
    } else {
        printf("mon on|off\n");
        return 1;
    }
    return 0;
}

static int subcmd_node_cmd(int argc, char **argv)
{
    /* argv[0]="cmd"  argv[1]=<name>  argv[2..]=params */
    if (argc < 2 || SUBCMD_IS_HELP(argv[1])) {
        printf("Usage: node cmd <command> [param]\n");
        printf("  set_rate <seconds>   set NODE BLE notify interval (min 1 s)\n");
        printf("  read_adc <channel>   trigger one ADC read on NODE (channel 0..)\n");
        printf("Commands are relayed CORE -> IOT (CAN) -> NODE (BLE).\n");
        return 0;
    }

    uint8_t cmd = 0, param0 = 0;

    if (!strcmp(argv[1], "set_rate")) {
        if (argc < 3) { printf("set_rate <seconds>\n"); return 1; }
        param0 = (uint8_t)atoi(argv[2]);
        if (param0 == 0) param0 = 1;
        cmd = (uint8_t)NODE_CMD_SET_RATE;
    } else if (!strcmp(argv[1], "read_adc")) {
        if (argc < 3) { printf("read_adc <channel>\n"); return 1; }
        cmd    = (uint8_t)NODE_CMD_READ_ADC;
        param0 = (uint8_t)atoi(argv[2]);
    } else {
        printf("unknown: '%s'. Use: set_rate, read_adc\n", argv[1]);
        return 1;
    }

    core_can_router_send_node_cmd(cmd, param0);
    printf("Sent to IOT (BLE relay): cmd=0x%02X param=0x%02X\n", cmd, param0);
    return 0;
}

static int subcmd_node_status(int argc, char **argv)
{
    (void)argc; (void)argv;
    bool mon = core_can_router_get_node_mon();
    printf("NODE monitor: %s\n", mon ? "on" : "off");
    core_can_router_send_node_cmd((uint8_t)NODE_CMD_SET_RATE, 1);
    return 0;
}

static const subcmd_t s_node_subcmds[] = {
    { "mon",    subcmd_node_mon,    "Live monitor: mon on|off" },
    { "cmd",    subcmd_node_cmd,    "Relay cmd: cmd set_rate <s> | read_adc <ch>" },
    { "status", subcmd_node_status, "Print monitor state + trigger status notify" },
    { NULL, NULL, NULL }
};

static int subcmd_node(int argc, char **argv)
{
    return subcmd_dispatch(s_node_subcmds, "node", argc, argv);
}

static const uint32_t s_valid_bitrates[] = {
    25000, 50000, 100000, 125000, 250000, 500000, 800000, 1000000
};
#define VALID_BITRATE_COUNT  (sizeof(s_valid_bitrates) / sizeof(s_valid_bitrates[0]))

static bool bitrate_valid(uint32_t bitrate)
{
    for (int i = 0; i < (int)VALID_BITRATE_COUNT; i++) {
        if (s_valid_bitrates[i] == bitrate) return true;
    }
    return false;
}

static void print_speed_info(void)
{
    uint32_t cur = bus_twai_get_bitrate();
    printf("CAN speed : %u kbit/s\n", (unsigned)(cur / 1000));
    printf("Supported : 25 / 50 / 100 / 125 / 250 / 500 / 800 / 1000 kbit/s\n");
    printf("Usage:\n");
    printf("  can speed <kbits>        — change CORE only (manual, risky)\n");
    printf("  can speed set <kbits>    — change IOT first, then CORE (safe)\n");
}

/* wait for IOT to finish reinit before CORE switches */
#define CAN_SPEED_SWITCH_DELAY_MS  200

static int subcmd_speed_set(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: can speed set <25|50|100|125|250|500|800|1000>\n");
        return 1;
    }

    uint32_t kbits   = (uint32_t)strtoul(argv[1], NULL, 10);
    uint32_t bitrate = kbits * 1000;

    if (!bitrate_valid(bitrate)) {
        printf("Invalid: '%s'. Supported: 25,50,100,125,250,500,800,1000 (kbit/s)\n", argv[1]);
        return 1;
    }

    uint32_t cur = bus_twai_get_bitrate();
    if (bitrate == cur) {
        printf("Already at %u kbit/s — no change.\n", (unsigned)kbits);
        return 0;
    }

    /* Build MSG_CMD_CAN_SPEED frame addressed to IOT.
     * kbits is ≤1000 and fits in 10 bits; split across p0 (low) / p1 (high). */
    static uint8_t s_seq = 0;
    proto_frame8_t f = {
        .v     = PROTO_VERSION,
        .src   = NODE_CORE_S3,
        .dst   = NODE_IOT_C6,
        .seq   = s_seq++,
        .flags = 0,
        .p0    = (uint8_t)(kbits & 0xFF),
        .p1    = (uint8_t)((kbits >> 8) & 0xFF),
    };
    f.crc8 = proto_crc8((const uint8_t *)&f, 7);

    printf("Step 1/2: Sending speed change (%u kbit/s) to IOT...\n", (unsigned)kbits);
    uint32_t can_id = proto_can_id(PRIO_CMD, MSG_CMD_CAN_SPEED);
    esp_err_t err = bus_twai_send(can_id, false, (const uint8_t *)&f, sizeof(f),
                                  pdMS_TO_TICKS(100));
    if (err != ESP_OK) {
        printf("Failed to send to IOT: %s\n", esp_err_to_name(err));
        return 1;
    }

    printf("Waiting %d ms for IOT to reinit...\n", CAN_SPEED_SWITCH_DELAY_MS);
    vTaskDelay(pdMS_TO_TICKS(CAN_SPEED_SWITCH_DELAY_MS));

    printf("Step 2/2: Changing CORE speed to %u kbit/s...\n", (unsigned)kbits);
    err = bus_twai_set_bitrate(bitrate);
    if (err == ESP_OK) {
        printf("Done. Both boards should now be at %u kbit/s.\n", (unsigned)kbits);
    } else {
        printf("CORE speed change failed: %s\n", esp_err_to_name(err));
    }
    return (err == ESP_OK) ? 0 : 1;
}

static int subcmd_speed(int argc, char **argv)
{
    /* can speed set <kbits> */
    if (argc >= 2 && !strcmp(argv[1], "set")) {
        return subcmd_speed_set(argc - 1, argv + 1);
    }

    if (argc < 2 || SUBCMD_IS_HELP(argv[1])) {
        print_speed_info();
        return 0;
    }

    uint32_t kbits   = (uint32_t)strtoul(argv[1], NULL, 10);
    uint32_t bitrate = kbits * 1000;

    if (!bitrate_valid(bitrate)) {
        printf("Invalid: '%s'. Supported: 25,50,100,125,250,500,800,1000 (kbit/s)\n", argv[1]);
        return 1;
    }
    uint32_t cur = bus_twai_get_bitrate();
    if (bitrate == cur) {
        printf("Already at %u kbit/s — no change.\n", (unsigned)kbits);
        return 0;
    }

    printf("Changing CORE CAN speed to %u kbit/s (CORE only)...\n", (unsigned)kbits);
    printf("WARNING: IOT is still at %u kbit/s — use 'can speed set' for both.\n",
           (unsigned)(cur / 1000));
    esp_err_t err = bus_twai_set_bitrate(bitrate);
    if (err == ESP_OK) {
        printf("CORE CAN speed: %u kbit/s\n", (unsigned)kbits);
    } else {
        printf("Failed: %s\n", esp_err_to_name(err));
    }
    return (err == ESP_OK) ? 0 : 1;
}

static int subcmd_monitor(int argc, char **argv)
{
    if (argc < 2 || SUBCMD_IS_HELP(argv[1])) {
        printf("CAN monitor: %s\n",
               core_can_router_get_can_mon() ? "on" : "off");
        printf("Usage: monitor on|off\n");
        return 0;
    }
    if (!strcmp(argv[1], "on")) {
        core_can_router_set_can_mon(true);
        printf("CAN monitor: ON\n");
    } else if (!strcmp(argv[1], "off")) {
        core_can_router_set_can_mon(false);
        printf("CAN monitor OFF\n");
    } else {
        printf("monitor: unknown arg '%s'. Try 'monitor ?'\n", argv[1]);
        return 1;
    }
    return 0;
}

static const subcmd_t s_can_subcmds[] = {
    { "stats",   subcmd_stats,   "CAN bus statistics" },
    { "send",    subcmd_send,    "Raw frame: send <id_hex> <byte_hex>..." },
    { "hb",      subcmd_hb,      "Heartbeat: hb on|off" },
    { "usb",     subcmd_usb,     "Switch USB: usb connect [iot|node|core]" },
    { "board",   subcmd_board,   "Board ops: list | find <name> | id [set <hex>]" },
    { "node",    subcmd_node,    "NODE relay: node mon|cmd|status" },
    { "monitor", subcmd_monitor, "Live CAN traffic: monitor on|off" },
    { "speed",   subcmd_speed,   "Bus speed: speed [<kbits>] | speed set <kbits>" },
    { NULL, NULL, NULL }
};

static int cmd_can(int argc, char **argv)
{
    return subcmd_dispatch(s_can_subcmds, "can", argc, argv);
}

void core_can_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "can",
        .help    = "CAN bus commands: can stats|send|hb|usb|board|node|monitor|speed",
        .hint    = NULL,
        .func    = cmd_can,
    });
}
