#include "core_spi_cli.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_console.h"
#include "esp_log.h"

#include "subcmd.h"
#include "core_spi_arb.h"
#include "core_sd_store.h"
#include "core_can_router.h"
#include "proto_frame.h"
#include "proto_ids.h"
#include "bus_twai.h"
#include "proto_crc.h"

static const char *TAG = "spi_cli";

static const char *owner_str(spi_owner_t o)
{
    switch (o) {
        case SPI_OWNER_NONE: return "NONE";
        case SPI_OWNER_CORE: return "CORE";
        case SPI_OWNER_IOT:  return "IOT";
        case SPI_OWNER_EXT:  return "EXT";
        default:             return "?";
    }
}

static void print_status(void)
{
    spi_owner_t o    = core_spi_arb_get_owner();
    uint8_t     node = core_spi_arb_get_holder_node();
    printf("SPI owner   : %s\n", owner_str(o));
    if (o == SPI_OWNER_IOT) {
        printf("Holder node : %u\n", (unsigned)node);
    }
    printf("SD mounted  : %s\n", core_sd_store_is_mounted() ? "yes" : "no");
}

static int subcmd_owner(int argc, char **argv)
{
    /* 'spi owner' with no arg — show status */
    if (argc < 2) {
        print_status();
        return 0;
    }

    const char *target = argv[1];

    if (!strcmp(target, "core")) {
        spi_owner_t cur = core_spi_arb_get_owner();
        if (cur == SPI_OWNER_CORE) {
            printf("SPI already owned by CORE\n");
            return 0;
        }
        if (cur == SPI_OWNER_IOT) {
            /* Send EVICT, wait 1 s, then force-take */
            uint8_t holder = core_spi_arb_get_holder_node();
            printf("Sending SPI_EVICT to node=%u, waiting 1 s...\n", holder);
            esp_err_t err = core_can_router_send_spi_evict(holder);
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "EVICT send failed: %s", esp_err_to_name(err));
            }
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        esp_err_t err = core_spi_arb_set_owner(SPI_OWNER_CORE, true);
        if (err == ESP_OK) {
            printf("SPI owner: CORE (SD %s)\n",
                   core_sd_store_is_mounted() ? "mounted" : "not mounted");
        } else {
            printf("Error setting owner to CORE: %s\n", esp_err_to_name(err));
            return 1;
        }
        return 0;
    }

    if (!strcmp(target, "iot")) {
        esp_err_t err = core_spi_arb_set_owner(SPI_OWNER_IOT, false);
        if (err == ESP_OK) {
            printf("SPI bus granted to IOT\n");
        } else {
            printf("Error granting to IOT: %s\n", esp_err_to_name(err));
            return 1;
        }
        return 0;
    }

    if (!strcmp(target, "ext")) {
        esp_err_t err = core_spi_arb_set_owner(SPI_OWNER_EXT, false);
        if (err == ESP_OK) {
            printf("SPI bus released for external device\n");
        } else {
            printf("Error setting EXT: %s\n", esp_err_to_name(err));
            return 1;
        }
        return 0;
    }

    if (!strcmp(target, "none")) {
        esp_err_t err = core_spi_arb_set_owner(SPI_OWNER_NONE, true);
        if (err == ESP_OK) {
            printf("SPI bus released (NONE — all pins HiZ)\n");
        } else {
            printf("Error setting NONE: %s\n", esp_err_to_name(err));
            return 1;
        }
        return 0;
    }

    printf("Usage: spi owner [core|iot|ext|none]\n");
    return 1;
}

static int subcmd_status(int argc, char **argv)
{
    (void)argc; (void)argv;
    print_status();
    return 0;
}

static const subcmd_t s_spi_subcmds[] = {
    { "status", subcmd_status, "Show SPI owner, holder node, SD state" },
    { "owner",  subcmd_owner,  "Get/set owner: owner [core|iot|ext|none]" },
    { NULL, NULL, NULL }
};

static int cmd_spi(int argc, char **argv)
{
    /* bare 'spi' with no args — print status */
    if (argc < 2) {
        print_status();
        return 0;
    }
    return subcmd_dispatch(s_spi_subcmds, "spi", argc, argv);
}

void core_spi_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "spi",
        .help    = "SPI bus arbitration: spi [status|owner [core|iot|ext|none]]",
        .hint    = NULL,
        .func    = cmd_spi,
    });
    ESP_LOGI(TAG, "SPI CLI registered");
}
