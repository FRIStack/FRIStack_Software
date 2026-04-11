#include "core_cli.h"

#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart_vfs.h"

#include "core_power.h"
#include "MCP73871.h"
#include "core_usb_mux.h"
#include "core_prog_iot.h"
#include "core_can_router.h"
#include "core_adc.h"
#include "proto_ids.h"

static QueueHandle_t s_power_monitor_queue;
static TaskHandle_t s_power_monitor_task;

static void core_power_monitor_cb(mcp73871_state_t state, void *ctx)
{
    (void)ctx;
    if (s_power_monitor_queue) {
        xQueueSendFromISR(s_power_monitor_queue, &state, NULL);
    }
}

static void core_power_monitor_task(void *arg)
{
    (void)arg;
    mcp73871_state_t state;
    mcp73871_state_t prev = MCP73871_UNKNOWN;

    while (xQueueReceive(s_power_monitor_queue, &state, portMAX_DELAY) == pdTRUE) {
        /* Show transitions as "OLD → NEW" so you can see what changed.
         * On the very first event prev is UNKNOWN — just show the current state. */
        if (prev == MCP73871_UNKNOWN) {
            printf("[power] %s\n", mcp73871_state_str(state));
        } else {
            printf("[power] %s  →  %s\n",
                   mcp73871_state_str(prev), mcp73871_state_str(state));
        }
        fflush(stdout);
        prev = state;
    }
}

static void core_power_monitor_start(void)
{
    if (s_power_monitor_task) return; // already running

    s_power_monitor_queue = xQueueCreate(10, sizeof(mcp73871_state_t));
    if (!s_power_monitor_queue) return;

    mcp73871_register_callback(core_power_monitor_cb, NULL);
    xTaskCreate(core_power_monitor_task, "power_mon", 2048, NULL, 10, &s_power_monitor_task);
}

static void core_power_monitor_stop(void)
{
    if (!s_power_monitor_task) return;

    mcp73871_register_callback(NULL, NULL);
    vTaskDelete(s_power_monitor_task);
    s_power_monitor_task = NULL;

    if (s_power_monitor_queue) {
        vQueueDelete(s_power_monitor_queue);
        s_power_monitor_queue = NULL;
    }
}

static int cmd_info(int argc, char** argv)
{
    (void)argc; (void)argv;
    printf("Board   : FRISTACK_CORE (ESP32-S3)\n\n");
    printf("  info                       this summary\n");
    printf("  features                   hardware feature list\n");
    printf("  pins                       pin assignments\n");
    printf("  usb  core|hd               USB mux switch\n");
    printf("  iot  reset [--wait]|dl|usb IOT module control\n");
    printf("  power status|voltage|...   charger and power\n");
    printf("  can  stats|hb|board|...    CAN bus commands\n");
    printf("  bridge on|off|status|...   UART bridge to NODE\n");
    printf("  sd   mount|status|log|...  SD card management\n");
    printf("  i2c  scan|read|write|dump  I2C bus commands\n");
    printf("  i2s  start|stop|status     I2S TX test (440 Hz sine)\n");
    printf("  adc  list|read|raw|loop|stop ADC analog sensors\n");
    return 0;
}

static int cmd_usb(int argc, char** argv)
{
    if (argc < 2) { printf("usb core|hd\n"); return 0; }

    if (!strcmp(argv[1], "core")) { usb_mux_set(USB_PATH_CORE); return 0; }
    if (!strcmp(argv[1], "hd"))   { usb_mux_set(USB_PATH_HD);   return 0; }

    printf("usb core|hd\n");
    return 0;
}

static int cmd_iot(int argc, char** argv)
{
    if (argc < 2) {
        printf("iot reset [--wait]  — normal reset; --wait blocks until IOT announces (3 s)\n");
        printf("iot dl              — enter download mode (esptool via UART)\n");
        printf("iot usb             — download mode + switch USB to HD (flash via USB)\n");
        return 0;
    }

    if (!strcmp(argv[1], "reset")) {
        bool wait = (argc >= 3 && !strcmp(argv[2], "--wait"));

        printf("IOT: normal reset\n");
        fflush(stdout);
        core_prog_iot_reset_normal();

        if (wait) {
            printf("Waiting for IOT boot announcement (3 s timeout)...\n");
            fflush(stdout);
            esp_err_t err = core_can_router_wait_iot_boot(3000);
            if (err == ESP_OK) {
                printf("IOT online\n");
            } else {
                printf("Timeout (3 s) — no ANNOUNCE from IOT\n");
            }
        }
        return 0;
    }

    if (!strcmp(argv[1], "dl")) {
        printf("IOT: entering download mode (UART esptool)\n");
        core_prog_iot_reset_download();
        return 0;
    }

    if (!strcmp(argv[1], "usb")) {
        printf("IOT: download mode + USB->HD (this console will disconnect)\n");
        fflush(stdout);
        vTaskDelay(pdMS_TO_TICKS(200));
        core_prog_iot_reset_download();
        usb_mux_set(USB_PATH_HD);
        return 0;
    }

    printf("iot reset [--wait] | dl | usb\n");
    return 0;
}

static int cmd_power(int argc, char **argv)
{
    if (argc < 2 ||
        strcmp(argv[1], "?")    == 0 ||
        strcmp(argv[1], "help") == 0)
    {
        printf("power status               charger state (PG/STAT pins)\n");
        printf("power voltage              ADC reading on GPIO7 (battery/divider)\n");
        printf("power monitor on           start background charger state monitor\n");
        printf("power monitor off          stop background charger state monitor\n");
        printf("power usb 100              set USB charge current to 100 mA\n");
        printf("power usb 500              set USB charge current to 500 mA\n");
        printf("power timer on             enable 6-hour charge safety timer\n");
        printf("power timer off            disable 6-hour charge safety timer\n");
        return 0;
    }

    if (!strcmp(argv[1], "status")) {
        mcp73871_raw_t raw = mcp73871_read_raw();
        mcp73871_state_t state = mcp73871_get_state();
        printf("CHG: PG=%d STAT1=%d STAT2=%d\n", raw.pg_low, raw.stat1_low, raw.stat2_low);
        printf("STATE: %s\n", mcp73871_state_str(state));
        printf("USB current: %s\n", core_power_get_usb_current() == CORE_CHG_USB_CURRENT_500MA ? "500mA" : "100mA");
        printf("Timer: %s\n", core_power_get_timer() == CORE_CHG_TIMER_ON ? "on" : "off");
        return 0;
    }

    if (!strcmp(argv[1], "monitor")) {
        if (argc < 3) {
            printf("power monitor on|off\n");
            return 0;
        }

        if (!strcmp(argv[2], "on")) {
            core_power_monitor_start();
            printf("Power monitor: on\n");
            return 0;
        }

        if (!strcmp(argv[2], "off")) {
            core_power_monitor_stop();
            printf("Power monitor: off\n");
            return 0;
        }

        printf("power monitor on|off\n");
        return 0;
    }

    if (!strcmp(argv[1], "usb")) {
        if (argc < 3) {
            printf("power usb 100|500\n");
            return 0;
        }

        if (!strcmp(argv[2], "100")) {
            core_power_set_usb_current(CORE_CHG_USB_CURRENT_100MA);
            printf("USB current set to 100mA\n");
            return 0;
        }

        if (!strcmp(argv[2], "500")) {
            core_power_set_usb_current(CORE_CHG_USB_CURRENT_500MA);
            printf("USB current set to 500mA\n");
            return 0;
        }

        printf("power usb 100|500\n");
        return 0;
    }

    if (!strcmp(argv[1], "voltage")) {
        if (!core_adc_is_ready()) {
            printf("ADC not ready\n");
            return 1;
        }
        int raw = core_adc_read_raw();
        int mv  = core_adc_read_mv();
        printf("ADC (GPIO7) raw=%-5d  pin_voltage=%d mV", raw, mv);
        if (core_adc_get_divider_ratio() != 1.0f) {
            printf("  (divider ratio=%.2f  → source=%.0f mV)",
                   (double)core_adc_get_divider_ratio(), (double)mv);
        }
        printf("\n");
        return 0;
    }

    if (!strcmp(argv[1], "timer")) {
        if (argc < 3) {
            printf("power timer on|off\n");
            return 0;
        }

        if (!strcmp(argv[2], "on")) {
            core_power_set_timer(CORE_CHG_TIMER_ON);
            printf("Timer enabled (6h)\n");
            return 0;
        }

        if (!strcmp(argv[2], "off")) {
            core_power_set_timer(CORE_CHG_TIMER_OFF);
            printf("Timer disabled\n");
            return 0;
        }

        printf("power timer on|off\n");
        return 0;
    }

    printf("power status|voltage|monitor on|off|usb 100|500|timer on|off\n");
    return 0;
}

void core_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "info", .help = "Print info", .hint = NULL, .func = &cmd_info
    });

    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "usb", .help = "Switch USB mux: usb core|hd", .hint = NULL, .func = &cmd_usb
    });

    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "iot", .help = "IOT control: iot reset|dl|usb", .hint = NULL, .func = &cmd_iot
    });

    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "power", .help = "Show charger status", .hint = NULL, .func = &cmd_power
    });
}

void core_cli_init(void)
{
    // simplest: console via UART0
    uart_vfs_dev_use_driver(UART_NUM_0);  

    esp_console_config_t cfg = {
        .max_cmdline_length = 256,
        .max_cmdline_args = 8
    };
    ESP_ERROR_CHECK(esp_console_init(&cfg));
}

    