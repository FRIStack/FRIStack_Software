#include "core_uart_bridge.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "esp_log.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_console.h"
#include "subcmd.h"
#include "bus_twai.h"
#include "proto_frame.h"
#include "core_pins.h"
#include "core_can_router.h"

static const char *TAG = "bridge";

/* UART0 physical pins — USB-JTAG has the main console, UART0 is free */
#define BRIDGE_UART     UART_NUM_0
#define BRIDGE_BAUD     115200
#define BRIDGE_BUF_SZ   256

/* SLIP special bytes */
#define SLIP_END        0xC0u
#define SLIP_ESC        0xDBu
#define SLIP_ESC_END    0xDCu
#define SLIP_ESC_ESC    0xDDu

static QueueHandle_t  s_rxq        = NULL;
static bool           s_enabled    = false;
static bridge_mode_t  s_mode       = BRIDGE_MODE_SLIP;
static bool           s_log_rx     = false;  /* echo decoded UART frames to console */

/* quiet mode: HB paused, nodes silenced, UART0 becomes a CLI terminal */
static volatile bool  s_quiet      = false;

/* FILE* opened on /dev/uart/0 — used to redirect printf during quiet REPL. */
static FILE          *s_uart0_out  = NULL;

/* Write one SLIP-escaped byte to UART */
static void slip_write_byte(uint8_t b)
{
    if (b == SLIP_END) {
        uint8_t esc[2] = { SLIP_ESC, SLIP_ESC_END };
        uart_write_bytes(BRIDGE_UART, (const char *)esc, 2);
    } else if (b == SLIP_ESC) {
        uint8_t esc[2] = { SLIP_ESC, SLIP_ESC_ESC };
        uart_write_bytes(BRIDGE_UART, (const char *)esc, 2);
    } else {
        uart_write_bytes(BRIDGE_UART, (const char *)&b, 1);
    }
}

/* Encode and send a bus_twai_frame_t as a SLIP frame */
static void slip_send_frame(const bus_twai_frame_t *f)
{
    uint8_t end = SLIP_END;
    uart_write_bytes(BRIDGE_UART, (const char *)&end, 1);

    /* id (16-bit LE, 11-bit CAN id fits) */
    slip_write_byte((uint8_t)(f->id & 0xFF));
    slip_write_byte((uint8_t)((f->id >> 8) & 0xFF));

    /* flags byte: bit0=extd bit1=rtr */
    uint8_t fb = (f->extd ? 0x01 : 0) | (f->rtr ? 0x02 : 0);
    slip_write_byte(fb);

    /* dlc */
    slip_write_byte(f->dlc);

    /* data */
    for (int i = 0; i < f->dlc && i < 8; i++) {
        slip_write_byte(f->data[i]);
    }

    uart_write_bytes(BRIDGE_UART, (const char *)&end, 1);
}

/* Send a bus_twai_frame_t as a human-readable ASCII line */
static void ascii_send_frame(const bus_twai_frame_t *f)
{
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "CAN 0x%03X [", (unsigned)f->id);
    for (int i = 0; i < f->dlc && i < 8; i++) {
        n += snprintf(buf + n, sizeof(buf) - n, "%02X%s",
                      f->data[i], (i < f->dlc - 1) ? " " : "");
    }
    n += snprintf(buf + n, sizeof(buf) - n, "]\r\n");
    uart_write_bytes(BRIDGE_UART, buf, n);
}

static void bridge_tx_task(void *arg)
{
    (void)arg;
    bus_twai_frame_t frame;

    while (1) {
        if (xQueueReceive(s_rxq, &frame, portMAX_DELAY) != pdTRUE) continue;

        /* Don't forward CAN frames to UART while in quiet mode —
         * the connected terminal is acting as a CLI, not a CAN sniffer. */
        if (!s_enabled || s_quiet) continue;

        if (s_mode == BRIDGE_MODE_SLIP) {
            slip_send_frame(&frame);
        } else {
            ascii_send_frame(&frame);
        }
    }
}

/*
 * Read one line from UART0, echoing each character back to the sender.
 * Returns true when a complete line is ready in `buf`.
 * Returns false immediately when s_quiet has been cleared externally
 * (i.e. 'bridge resume' was typed on the USB-JTAG console).
 */
static bool uart0_readline(char *buf, int max)
{
    int pos = 0;

    while (1) {
        /* 'bridge resume' from the USB-JTAG side clears s_quiet — bail out */
        if (!s_quiet) {
            buf[0] = '\0';
            return false;
        }

        uint8_t c;
        int n = uart_read_bytes(BRIDGE_UART, &c, 1, pdMS_TO_TICKS(100));
        if (n <= 0) continue;

        if (c == '\r' || c == '\n') {
            uart_write_bytes(BRIDGE_UART, "\r\n", 2);
            buf[pos] = '\0';
            return true;
        }

        /* Backspace / DEL */
        if (c == 127 || c == '\b') {
            if (pos > 0) {
                pos--;
                uart_write_bytes(BRIDGE_UART, (const uint8_t *)"\b \b", 3);
            }
            continue;
        }

        /* Ignore other control characters */
        if (c < 0x20) continue;

        if (pos < max - 1) {
            buf[pos++] = (char)c;
            uart_write_bytes(BRIDGE_UART, &c, 1);  /* echo */
        }
    }
}

/*
 * Run a simple interactive REPL on UART0.
 * Called from bridge_rx_task when s_quiet becomes true.
 * Returns when s_quiet is cleared (either from this REPL via 'bridge resume'
 * or from the USB-JTAG console on the other task).
 *
 * Command output is redirected to UART0 by temporarily swapping the global
 * `stdout` FILE*.  This works because all CLI handlers use printf(), and
 * FreeRTOS tasks share the same libc FILE table.  The swap is done around
 * each esp_console_run() call so it is as short as possible.
 */
static void run_uart0_repl(void)
{
    char banner[256];
    snprintf(banner, sizeof(banner),
        "\r\n"
        "=========================================\r\n"
        "  CORE S3  --  UART0 console\r\n"
        "  TX=%d  RX=%d  @115200\r\n"
        "  CAN traffic silenced.\r\n"
        "  Type 'bridge resume' to return to normal.\r\n"
        "=========================================\r\n",
        PIN_UART0_TX, PIN_UART0_RX);
    uart_write_bytes(BRIDGE_UART, banner, strlen(banner));

    char line[256];
    while (s_quiet) {
        uart_write_bytes(BRIDGE_UART, (const uint8_t *)"core> ", 6);

        /* Returns false when quiet mode is cancelled from the other console */
        if (!uart0_readline(line, sizeof(line))) break;
        if (strlen(line) == 0) continue;

        /* Redirect stdout so that printf inside command handlers goes to UART0.
         * s_uart0_out is unbuffered (setvbuf _IONBF), so output appears immediately. */
        FILE *saved_stdout = stdout;
        stdout = s_uart0_out;

        int ret = 0;
        esp_err_t err = esp_console_run(line, &ret);
        fflush(stdout);

        stdout = saved_stdout;

        if (err == ESP_ERR_NOT_FOUND) {
            const char msg[] = "Unknown command. Type 'info' for help.\r\n";
            uart_write_bytes(BRIDGE_UART, msg, sizeof(msg) - 1);
        } else if (err == ESP_ERR_INVALID_ARG) {
            const char msg[] = "Command error: invalid argument.\r\n";
            uart_write_bytes(BRIDGE_UART, msg, sizeof(msg) - 1);
        }
    }

    const char bye[] = "\r\n=== Normal operation resumed ===\r\n";
    uart_write_bytes(BRIDGE_UART, bye, sizeof(bye) - 1);
}

static void bridge_rx_task(void *arg)
{
    (void)arg;

    /* SLIP decoder state */
    uint8_t  buf[16];
    uint8_t  bpos   = 0;
    bool     in_pkt = false;
    bool     in_esc = false;

    uint8_t byte;

    while (1) {
        /* ---- Quiet mode: run the UART0 REPL until resume ---- */
        if (s_quiet) {
            run_uart0_repl();
            /* Reset SLIP state so we start clean when bridge mode resumes */
            bpos   = 0;
            in_pkt = false;
            in_esc = false;
            continue;
        }

        /* ---- Normal mode: SLIP decode from UART0 -> inject into CAN ---- */
        int n = uart_read_bytes(BRIDGE_UART, &byte, 1, pdMS_TO_TICKS(50));
        if (n <= 0) continue;

        if (byte == SLIP_END) {
            if (in_pkt && bpos >= 4) {
                /* Reconstruct frame */
                bus_twai_frame_t f = {0};
                f.id   = (uint32_t)buf[0] | ((uint32_t)buf[1] << 8);
                f.extd = (buf[2] & 0x01) != 0;
                f.rtr  = (buf[2] & 0x02) != 0;
                f.dlc  = buf[3];
                if (f.dlc > 8) f.dlc = 8;
                memcpy(f.data, &buf[4], f.dlc);

                if (s_log_rx) {
                    printf("[UART-RX] id=0x%03X dlc=%u [",
                           (unsigned)f.id, f.dlc);
                    for (int i = 0; i < f.dlc; i++) {
                        printf("%02X%s", f.data[i], i < f.dlc - 1 ? " " : "");
                    }
                    printf("]\n");
                    fflush(stdout);
                }

                if (s_enabled) {
                    esp_err_t err = bus_twai_send(f.id, f.extd, f.data, f.dlc,
                                                  pdMS_TO_TICKS(50));
                    if (err != ESP_OK) {
                        ESP_LOGW(TAG, "UART->CAN inject fail: %s", esp_err_to_name(err));
                    }
                }
            }
            bpos   = 0;
            in_pkt = true;
            in_esc = false;
            continue;
        }

        if (!in_pkt) continue;

        if (in_esc) {
            in_esc = false;
            if (byte == SLIP_ESC_END)      byte = SLIP_END;
            else if (byte == SLIP_ESC_ESC) byte = SLIP_ESC;
        } else if (byte == SLIP_ESC) {
            in_esc = true;
            continue;
        }

        if (bpos < sizeof(buf)) {
            buf[bpos++] = byte;
        }
    }
}

static int subcmd_on(int argc, char **argv)
{
    (void)argc; (void)argv;
    core_uart_bridge_enable(true);
    printf("Bridge: ON\n");
    return 0;
}

static int subcmd_off(int argc, char **argv)
{
    (void)argc; (void)argv;
    core_uart_bridge_enable(false);
    printf("Bridge: OFF\n");
    return 0;
}

static int subcmd_mode(int argc, char **argv)
{
    if (argc < 2) {
        printf("mode slip|ascii  (current: %s)\n",
               s_mode == BRIDGE_MODE_SLIP ? "slip" : "ascii");
        return 0;
    }
    if (!strcmp(argv[1], "slip"))  { core_uart_bridge_set_mode(BRIDGE_MODE_SLIP);  printf("Bridge mode: SLIP\n");  return 0; }
    if (!strcmp(argv[1], "ascii")) { core_uart_bridge_set_mode(BRIDGE_MODE_ASCII); printf("Bridge mode: ASCII\n"); return 0; }
    printf("mode slip|ascii\n");
    return 1;
}

static int subcmd_status(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("Bridge : %s\n", s_enabled ? "ON"    : "OFF");
    printf("Mode   : %s\n", s_mode == BRIDGE_MODE_SLIP ? "SLIP" : "ASCII");
    printf("RX log : %s\n", s_log_rx  ? "on"    : "off");
    if (s_quiet)
        printf("Quiet  : YES (UART0 TX=%d RX=%d is CLI terminal)\n", PIN_UART0_TX, PIN_UART0_RX);
    else
        printf("Quiet  : no\n");
    printf("HB     : %s\n", core_can_router_get_hb_pause() ? "paused" : "running");
    return 0;
}

static int subcmd_log(int argc, char **argv)
{
    if (argc < 2) {
        printf("RX log: %s\n", s_log_rx ? "on" : "off");
        printf("Usage: bridge log on|off\n");
        return 0;
    }
    if (!strcmp(argv[1], "on")) {
        core_uart_bridge_set_log(true);
        printf("Bridge RX log: ON\n");
    } else if (!strcmp(argv[1], "off")) {
        core_uart_bridge_set_log(false);
        printf("Bridge RX log OFF\n");
    } else {
        printf("log on|off\n");
        return 1;
    }
    return 0;
}

static int subcmd_quiet(int argc, char **argv)
{
    (void)argc; (void)argv;
    if (s_quiet) {
        printf("Already in quiet mode (UART0 TX=%d RX=%d)\n",
               PIN_UART0_TX, PIN_UART0_RX);
        return 0;
    }

    printf("Quiet mode: HB paused, nodes silenced, UART0 (%d/%d) -> CLI\n",
           PIN_UART0_TX, PIN_UART0_RX);
    fflush(stdout);

    core_can_router_set_hb_pause(true);
    core_can_router_send_silence(true);
    s_quiet = true;

    return 0;
}

static int subcmd_resume(int argc, char **argv)
{
    (void)argc; (void)argv;
    if (!s_quiet) {
        printf("Not in quiet mode.\n");
        return 0;
    }

    s_quiet = false;
    core_can_router_send_silence(false);
    core_can_router_set_hb_pause(false);
    printf("Quiet mode off\n");
    return 0;
}

static const subcmd_t s_bridge_subcmds[] = {
    { "on",     subcmd_on,     "Enable CAN->UART forwarding" },
    { "off",    subcmd_off,    "Disable CAN->UART forwarding" },
    { "mode",   subcmd_mode,   "Set framing: mode slip|ascii" },
    { "status", subcmd_status, "Show bridge status" },
    { "log",    subcmd_log,    "Echo UART RX to console: log on|off" },
    { "quiet",  subcmd_quiet,  "Silence CAN, use UART0 as CLI terminal" },
    { "resume", subcmd_resume, "Return to normal operation (also works from UART0)" },
    { NULL, NULL, NULL }
};

static int cmd_bridge(int argc, char **argv)
{
    return subcmd_dispatch(s_bridge_subcmds, "bridge", argc, argv);
}

void core_uart_bridge_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "bridge",
        .help    = "UART bridge / UART0 console: bridge on|off|mode|status|quiet|resume",
        .hint    = NULL,
        .func    = cmd_bridge,
    });
}

esp_err_t core_uart_bridge_init(QueueHandle_t rxq)
{
    s_rxq = rxq;

    uart_config_t cfg = {
        .baud_rate  = BRIDGE_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
    };

    esp_err_t err = uart_param_config(BRIDGE_UART, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "uart_param_config failed: %s", esp_err_to_name(err));
        return err;
    }

    /* Assign UART0 to the physical header pins (TX=43, RX=44). */
    err = uart_set_pin(BRIDGE_UART,
                       PIN_UART0_TX, PIN_UART0_RX,
                       UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "uart_set_pin failed: %s", esp_err_to_name(err));
        return err;
    }

    err = uart_driver_install(BRIDGE_UART, BRIDGE_BUF_SZ * 2, BRIDGE_BUF_SZ * 2, 0, NULL, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "uart_driver_install failed: %s", esp_err_to_name(err));
        return err;
    }

    uart_vfs_dev_use_driver(BRIDGE_UART);
    uart_vfs_dev_port_set_tx_line_endings(BRIDGE_UART, ESP_LINE_ENDINGS_CRLF);
    uart_vfs_dev_port_set_rx_line_endings(BRIDGE_UART, ESP_LINE_ENDINGS_CR);

    s_uart0_out = fopen("/dev/uart/0", "w");
    if (s_uart0_out) {
        setvbuf(s_uart0_out, NULL, _IONBF, 0);
    } else {
        ESP_LOGW(TAG, "fopen /dev/uart/0 failed — quiet mode printf redirect won't work");
    }

    xTaskCreate(bridge_tx_task, "bridge_tx", 3072, NULL, 4, NULL);
    xTaskCreate(bridge_rx_task, "bridge_rx", 4096, NULL, 4, NULL);

    ESP_LOGI(TAG, "UART bridge ready (UART%d TX=%d RX=%d @%d baud, quiet mode supported)",
             BRIDGE_UART, PIN_UART0_TX, PIN_UART0_RX, BRIDGE_BAUD);
    return ESP_OK;
}

void core_uart_bridge_enable(bool en)  { s_enabled = en; }
bool core_uart_bridge_is_enabled(void) { return s_enabled; }

void core_uart_bridge_set_mode(bridge_mode_t mode) { s_mode = mode; }
bridge_mode_t core_uart_bridge_get_mode(void)       { return s_mode; }

void core_uart_bridge_set_log(bool en) { s_log_rx = en; }
bool core_uart_bridge_get_log(void)    { return s_log_rx; }

void core_uart_bridge_set_quiet(bool quiet) { s_quiet = quiet; }
bool core_uart_bridge_get_quiet(void)        { return s_quiet; }
