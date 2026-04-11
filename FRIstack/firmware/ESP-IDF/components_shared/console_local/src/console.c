#include "console.h"

#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "esp_err.h"
#include "esp_log.h"

#include "linenoise/linenoise.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"

#if defined(CONFIG_IDF_TARGET_ESP32S3)
  #include "core_features.h"
  #include "core_pins.h"
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
  #include "iot_features.h"
  #include "iot_pins.h"
#elif defined(CONFIG_IDF_TARGET_ESP32H2)
  #include "node_features.h"
  #include "node_pins.h"
#endif

static const char *TAG = "console";

static int cmd_info(int argc, char **argv)
{
    (void)argc;
    (void)argv;

#ifdef BOARD_NAME
    printf("Board: %s (%s)\n", BOARD_NAME, BOARD_MCU);
#else
    printf("FRIStack (unknown board)\n");
#endif
    printf("Type 'help' for list of commands.\n");
    return 0;
}

static int cmd_features(int argc, char **argv)
{
    (void)argc;
    (void)argv;

#ifdef BOARD_NAME
    printf("Board:    %s (%s)\n", BOARD_NAME, BOARD_MCU);
#else
    printf("Board:    unknown\n");
#endif

#ifdef BOARD_HAS_I2C
    printf("I2C:      %s\n", BOARD_HAS_I2C ? "yes" : "no");
#endif
#ifdef BOARD_HAS_SPI
    printf("SPI:      %s\n", BOARD_HAS_SPI ? "yes" : "no");
#endif
#ifdef BOARD_HAS_SD_SPI
    printf("SD SPI:   %s\n", BOARD_HAS_SD_SPI ? "yes" : "no");
#endif
#ifdef BOARD_HAS_TWAI
    printf("TWAI:     %s\n", BOARD_HAS_TWAI ? "yes" : "no");
#endif
#ifdef BOARD_HAS_UART0
    printf("UART0:    %s\n", BOARD_HAS_UART0 ? "yes" : "no");
#endif
#ifdef BOARD_HAS_USB_SERIALJTAG
    printf("USB JTAG: %s\n", BOARD_HAS_USB_SERIALJTAG ? "yes" : "no");
#endif
#ifdef BOARD_HAS_I2S
    printf("I2S:      %s\n", BOARD_HAS_I2S ? "yes" : "no");
#endif
#ifdef BOARD_HAS_ADC
    printf("ADC:      %s\n", BOARD_HAS_ADC ? "yes" : "no");
#endif
#ifdef BOARD_HAS_CRYSTAL
    printf("32k XTAL: %s\n", BOARD_HAS_CRYSTAL ? "yes" : "no");
#endif

    return 0;
}

static int cmd_pins(int argc, char **argv)
{
    (void)argc;
    (void)argv;

#if defined(CONFIG_IDF_TARGET_ESP32S3)
    printf("CAN:     TX=%-3d RX=%d\n",   PIN_CAN_TX,    PIN_CAN_RX);
    printf("I2C:     SDA=%-2d SCL=%d\n", PIN_I2C_SDA,   PIN_I2C_SCL);
    printf("SPI:     MOSI=%-2d MISO=%-2d SCK=%-2d CS=%d\n",
           PIN_SPI_MOSI, PIN_SPI_MISO, PIN_SPI_SCK, PIN_SPI_CS);
    printf("UART0:   TX=%-3d RX=%d\n",   PIN_UART0_TX,  PIN_UART0_RX);
    printf("USB:     DP=%-3d DN=%d\n",   PIN_USB_DP,    PIN_USB_DN);
    printf("I2S:     LRCK=%-2d DIN=%-2d DOUT=%d\n",
           PIN_I2S_LRCK, PIN_I2S_DIN, PIN_I2S_DOUT);
    printf("ADC:     %d\n",              PIN_ADC_1);
    printf("XTAL:    P=%-3d N=%d\n",     PIN_XTAL_32K_P, PIN_XTAL_32K_N);
    printf("USB_SEL: %d\n",              PIN_USB_SEL);

#elif defined(CONFIG_IDF_TARGET_ESP32C6)
    printf("CAN:   TX=%-3d RX=%d\n",     PIN_CAN_TX,    PIN_CAN_RX);
    printf("I2C:   SDA=%-2d SCL=%d\n",   PIN_I2C_SDA,   PIN_I2C_SCL);
    printf("SPI:   MOSI=%-2d MISO=%-2d SCK=%-2d CS=%d\n",
           PIN_SPI_MOSI, PIN_SPI_MISO, PIN_SPI_SCK, PIN_SPI_CS);
    printf("UART0: TX=%-3d RX=%d\n",     PIN_UART0_TX,  PIN_UART0_RX);
    printf("USB:   DP=%-3d DN=%d\n",     PIN_USB_DP,    PIN_USB_DN);
    printf("XTAL:  P=%-3d N=%d\n",       PIN_XTAL_32K_P, PIN_XTAL_32K_N);
    printf("SD CS: %d\n",                PIN_SPI_CS_SDCARD);

#elif defined(CONFIG_IDF_TARGET_ESP32H2)
    printf("I2C0:  SDA=%-2d SCL=%d\n",   PIN_I2C0_SDA,  PIN_I2C0_SCL);
    printf("I2C1:  SDA=%-2d SCL=%d\n",   PIN_I2C1_SDA,  PIN_I2C1_SCL);
    printf("SPI:   MOSI=%-2d MISO=%-2d SCK=%-2d CS=%d\n",
           PIN_SPI_MOSI, PIN_SPI_MISO, PIN_SPI_SCK, PIN_SPI_CS);
    printf("ADC:   1=%-2d 2=%-2d 3=%d\n", PIN_ADC_1, PIN_ADC_2, PIN_ADC_3);
    printf("UART0: TX=%-3d RX=%d\n",     PIN_UART0_TX,  PIN_UART0_RX);
    printf("USB:   DP=%-3d DN=%d\n",     PIN_USB_DP,    PIN_USB_DN);
    printf("XTAL:  P=%-3d N=%d\n",       PIN_XTAL_32K_P, PIN_XTAL_32K_N);

#else
    printf("pins: unknown target\n");
#endif

    return 0;
}

static int cmd_usb(int argc, char **argv)
{
#ifdef USB_PATH_CORE
    if (argc < 2) { printf("usb core|hd\n"); return 0; }

    if (!strcmp(argv[1], "core")) {
        usb_mux_set(USB_PATH_CORE);
        printf("USB mux -> CORE\n");
        return 0;
    }
    if (!strcmp(argv[1], "hd")) {
        usb_mux_set(USB_PATH_HD);
        printf("USB mux -> HD/IOT\n");
        return 0;
    }
    printf("usb core|hd\n");
    return 0;
#else
    (void)argc;
    (void)argv;
    printf("USB mux not available on this board\n");
    return 0;
#endif
}

static int cmd_usbstat(int argc, char **argv)
{
    (void)argc;
    (void)argv;

#ifdef PIN_USB_SEL
    int sel = gpio_get_level(PIN_USB_SEL);
    printf("USB_SEL=%d -> %s\n", sel, sel == 0 ? "USB_PATH_CORE" : "USB_PATH_HD");
#else
    printf("USB_SEL not defined\n");
#endif
    return 0;
}

static int cmd_sel(int argc, char **argv)
{
#ifdef PIN_USB_SEL
    if (argc < 2) { printf("sel 0|1\n"); return 0; }

    ESP_ERROR_CHECK(gpio_reset_pin(PIN_USB_SEL));
    ESP_ERROR_CHECK(gpio_set_direction(PIN_USB_SEL, GPIO_MODE_OUTPUT));

    if (!strcmp(argv[1], "0")) {
        ESP_ERROR_CHECK(gpio_set_level(PIN_USB_SEL, 0));
        printf("USB_SEL -> 0\n");
        return 0;
    }
    if (!strcmp(argv[1], "1")) {
        ESP_ERROR_CHECK(gpio_set_level(PIN_USB_SEL, 1));
        printf("USB_SEL -> 1\n");
        return 0;
    }
    printf("sel 0|1\n");
    return 0;
#else
    (void)argc;
    (void)argv;
    printf("USB_SEL not defined\n");
    return 0;
#endif
}

static int cmd_iot(int argc, char **argv)
{
#ifndef USB_PATH_HD
    (void)argc;
    (void)argv;
    printf("IOT control not available on this board\n");
    return 0;
#else
    if (argc < 2) { printf("iot reset|dl|usb\n"); return 0; }

    if (!strcmp(argv[1], "reset")) { printf("IOT reset normal\n"); return 0; }
    if (!strcmp(argv[1], "dl"))    { printf("IOT download mode\n"); return 0; }
    if (!strcmp(argv[1], "usb")) {
        printf("IOT: download mode + USB->HD\n");
        fflush(stdout);
        vTaskDelay(pdMS_TO_TICKS(200));
        usb_mux_set(USB_PATH_HD);
        return 0;
    }
    printf("iot reset|dl|usb\n");
    return 0;
#endif
}

static int cmd_iotrst(int argc, char **argv)
{
#ifndef PIN_IOT_EN
    printf("PIN_IOT_EN not defined\n");
    return 0;
#else
    if (argc < 2) { printf("iotrst 0|1\n"); return 0; }

    ESP_ERROR_CHECK(gpio_reset_pin(PIN_IOT_EN));
    ESP_ERROR_CHECK(gpio_set_direction(PIN_IOT_EN, GPIO_MODE_OUTPUT));

    if (!strcmp(argv[1], "0")) { ESP_ERROR_CHECK(gpio_set_level(PIN_IOT_EN, 0)); printf("IOT_EN -> 0\n"); return 0; }
    if (!strcmp(argv[1], "1")) { ESP_ERROR_CHECK(gpio_set_level(PIN_IOT_EN, 1)); printf("IOT_EN -> 1\n"); return 0; }
    printf("iotrst 0|1\n");
    return 0;
#endif
}

static int cmd_iotboot(int argc, char **argv)
{
#ifndef PIN_IOT_GPIO0
    printf("PIN_IOT_GPIO0 not defined\n");
    return 0;
#else
    if (argc < 2) { printf("iotboot 0|1\n"); return 0; }

    ESP_ERROR_CHECK(gpio_reset_pin(PIN_IOT_GPIO0));
    ESP_ERROR_CHECK(gpio_set_direction(PIN_IOT_GPIO0, GPIO_MODE_OUTPUT));

    if (!strcmp(argv[1], "0")) { ESP_ERROR_CHECK(gpio_set_level(PIN_IOT_GPIO0, 0)); printf("IOT_GPIO0 -> 0\n"); return 0; }
    if (!strcmp(argv[1], "1")) { ESP_ERROR_CHECK(gpio_set_level(PIN_IOT_GPIO0, 1)); printf("IOT_GPIO0 -> 1\n"); return 0; }
    printf("iotboot 0|1\n");
    return 0;
#endif
}

static int cmd_iotpulse(int argc, char **argv)
{
    (void)argc;
    (void)argv;

#ifndef PIN_IOT_EN
    printf("PIN_IOT_EN not defined\n");
    return 0;
#else
    ESP_ERROR_CHECK(gpio_reset_pin(PIN_IOT_EN));
    ESP_ERROR_CHECK(gpio_set_direction(PIN_IOT_EN, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(PIN_IOT_EN, 0));
    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_ERROR_CHECK(gpio_set_level(PIN_IOT_EN, 1));
    printf("IOT reset pulse done\n");
    return 0;
#endif
}

void console_register_commands(void)
{
    /* NOTE: 'info' is NOT registered here — each board registers its own
     * board-specific 'info' command in its CLI module. */
    ESP_ERROR_CHECK(esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "features", .help = "Show hardware features",            .hint = NULL, .func = &cmd_features
    }));
    ESP_ERROR_CHECK(esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "pins",     .help = "Show pin assignments",              .hint = NULL, .func = &cmd_pins
    }));
    ESP_ERROR_CHECK(esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "usb",      .help = "Switch USB mux: usb core|hd",      .hint = NULL, .func = &cmd_usb
    }));
    ESP_ERROR_CHECK(esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "usbstat",  .help = "Show USB mux state",               .hint = NULL, .func = &cmd_usbstat
    }));
    ESP_ERROR_CHECK(esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "sel",      .help = "Drive USB_SEL pin: sel 0|1",       .hint = NULL, .func = &cmd_sel
    }));
    ESP_ERROR_CHECK(esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "iot",      .help = "IOT control: iot reset|dl|usb",    .hint = NULL, .func = &cmd_iot
    }));
    ESP_ERROR_CHECK(esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "iotrst",   .help = "Drive IOT reset pin: iotrst 0|1",  .hint = NULL, .func = &cmd_iotrst
    }));
    ESP_ERROR_CHECK(esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "iotboot",  .help = "Drive IOT boot pin: iotboot 0|1",  .hint = NULL, .func = &cmd_iotboot
    }));
    ESP_ERROR_CHECK(esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "iotpulse", .help = "Pulse IOT reset pin",              .hint = NULL, .func = &cmd_iotpulse
    }));

    ESP_LOGI(TAG, "Console commands registered");
}

void console_init(void)
{
    esp_console_config_t cfg = {
        .max_cmdline_length = 256,
        .max_cmdline_args   = 8,
    };
    ESP_ERROR_CHECK(esp_console_init(&cfg));
    esp_console_register_help_command();
    linenoiseSetMultiLine(1);
    linenoiseSetMaxLineLen(256);
    ESP_LOGI(TAG, "Console initialized");
}

void console_start_repl(void)
{
#if CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
    ESP_LOGI(TAG, "REPL on USB-Serial-JTAG");

    char line[256];
    int pos = 0;

    printf("\r\nesp> ");
    fflush(stdout);

    while (1) {
        int c = fgetc(stdin);
        if (c == EOF) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        if (c == '\r' || c == '\n') {
            line[pos] = '\0';
            printf("\r\n");

            if (pos > 0) {
                int ret;
                esp_err_t err = esp_console_run(line, &ret);
                if (err == ESP_ERR_NOT_FOUND) {
                    printf("Unknown command: %s\n", line);
                } else if (err != ESP_OK && err != ESP_ERR_INVALID_ARG) {
                    printf("Error: %s\n", esp_err_to_name(err));
                }
                pos = 0;
            }

            printf("esp> ");
            fflush(stdout);

        } else if (c == 0x7f || c == '\b') {
            if (pos > 0) {
                pos--;
                printf("\b \b");
                fflush(stdout);
            }
        } else if (c >= 0x20 && pos < 255) {
            line[pos++] = (char)c;
            printf("%c", c);
            fflush(stdout);
        }
    }

#else
    ESP_LOGI(TAG, "REPL on UART%d", CONFIG_ESP_CONSOLE_UART_NUM);

    char line[256];
    int pos = 0;

    printf("\r\nesp> ");
    fflush(stdout);

    while (1) {
        int c = fgetc(stdin);
        if (c == EOF) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        if (c == '\r' || c == '\n') {
            line[pos] = '\0';
            printf("\r\n");

            if (pos > 0) {
                int ret;
                esp_err_t err = esp_console_run(line, &ret);
                if (err == ESP_ERR_NOT_FOUND) {
                    printf("Unknown command: %s\n", line);
                } else if (err != ESP_OK && err != ESP_ERR_INVALID_ARG) {
                    printf("Error: %s\n", esp_err_to_name(err));
                }
                pos = 0;
            }

            printf("esp> ");
            fflush(stdout);

        } else if (c == 0x7f || c == '\b') {
            if (pos > 0) {
                pos--;
                printf("\b \b");
                fflush(stdout);
            }
        } else if (c >= 0x20 && pos < 255) {
            line[pos++] = (char)c;
            printf("%c", c);
            fflush(stdout);
        }
        /* ignore all other control/garbage characters silently */
    }
#endif
}