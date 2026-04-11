#include "iot_sd_cli.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dirent.h>
#include <sys/stat.h>

#include "esp_console.h"
#include "esp_log.h"

#include "subcmd.h"
#include "iot_spi_ctrl.h"
#include "iot_sd_buf.h"
#include "iot_can_handler.h"

static const char *TAG      = "sd_cli";
static const char *MOUNT_PT = "/sdcard";

#define SD_CAT_LINE_LIMIT  256

/* Returns 0 on success, 1 on failure.  Sets *acquired and *mounted to
 * indicate what this call set up (so the caller knows what to tear down). */
static int auto_acquire(bool *acquired, bool *mounted)
{
    *acquired = false;
    *mounted  = false;

    if (!iot_spi_ctrl_is_owner()) {
        esp_err_t err = iot_spi_ctrl_request(5000);
        if (err != ESP_OK) {
            printf("Error: could not acquire SPI bus (%s)\n", esp_err_to_name(err));
            return 1;
        }
        *acquired = true;
    }

    if (!iot_spi_ctrl_sd_is_mounted()) {
        esp_err_t err = iot_spi_ctrl_mount_sd();
        if (err != ESP_OK) {
            printf("Error: SD mount failed (%s)\n", esp_err_to_name(err));
            if (*acquired) { iot_spi_ctrl_release(); *acquired = false; }
            return 1;
        }
        *mounted = true;
    }

    return 0;
}

static void auto_release(bool acquired, bool mounted)
{
    if (mounted)   iot_spi_ctrl_umount_sd();
    if (acquired)  iot_spi_ctrl_release();
}

static int subcmd_status(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("SPI bus owner : %s\n", iot_spi_ctrl_is_owner() ? "IOT (us)" : "other");
    printf("SD mounted    : %s\n", iot_spi_ctrl_sd_is_mounted() ? "yes" : "no");
    printf("SD buf pending: %u / %u\n",
           (unsigned)iot_sd_buf_pending(), (unsigned)IOT_SD_BUF_RECORDS);
    printf("HWM threshold : %u records\n", (unsigned)iot_sd_buf_get_hwm());
    printf("HWM reached   : %s\n", iot_sd_buf_is_hwm() ? "yes" : "no");
    return 0;
}

static int subcmd_req(int argc, char **argv)
{
    (void)argc; (void)argv;
    if (iot_spi_ctrl_is_owner()) {
        printf("Already own SPI bus\n");
        return 0;
    }
    printf("Requesting SPI bus from CORE (5 s timeout)...\n");
    esp_err_t err = iot_spi_ctrl_request(5000);
    if (err == ESP_OK) {
        printf("SPI bus acquired\n");
    } else {
        printf("SPI bus request failed: %s\n", esp_err_to_name(err));
        return 1;
    }
    return 0;
}

static int subcmd_rel(int argc, char **argv)
{
    (void)argc; (void)argv;
    if (!iot_spi_ctrl_is_owner()) {
        printf("Not owner of SPI bus\n");
        return 0;
    }
    iot_spi_ctrl_release();
    printf("SPI bus released\n");
    return 0;
}

static int subcmd_mount(int argc, char **argv)
{
    (void)argc; (void)argv;

    if (iot_spi_ctrl_sd_is_mounted()) {
        printf("SD already mounted\n");
        return 0;
    }

    bool acquired = false;
    if (!iot_spi_ctrl_is_owner()) {
        printf("Requesting SPI bus from CORE...\n");
        esp_err_t err = iot_spi_ctrl_request(5000);
        if (err != ESP_OK) {
            printf("Cannot acquire SPI bus: %s\n", esp_err_to_name(err));
            return 1;
        }
        acquired = true;
    }

    esp_err_t err = iot_spi_ctrl_mount_sd();
    if (err == ESP_OK) {
        printf("SD mounted at %s\n", MOUNT_PT);
    } else {
        printf("SD mount failed: %s\n", esp_err_to_name(err));
        if (acquired) iot_spi_ctrl_release();
        return 1;
    }
    return 0;
}

static int subcmd_umount(int argc, char **argv)
{
    (void)argc; (void)argv;
    if (!iot_spi_ctrl_sd_is_mounted()) {
        printf("SD not mounted\n");
        return 0;
    }
    esp_err_t err = iot_spi_ctrl_umount_sd();
    if (err == ESP_OK) {
        printf("SD unmounted\n");
    } else {
        printf("Unmount error: %s\n", esp_err_to_name(err));
        return 1;
    }
    return 0;
}

static int subcmd_ls(int argc, char **argv)
{
    (void)argc; (void)argv;

    bool acquired, mounted;
    bool was_owner   = iot_spi_ctrl_is_owner();
    bool was_mounted = iot_spi_ctrl_sd_is_mounted();

    if (auto_acquire(&acquired, &mounted) != 0) return 1;

    DIR *dir = opendir(MOUNT_PT);
    if (!dir) {
        printf("Cannot open %s\n", MOUNT_PT);
        auto_release(!was_owner && acquired, !was_mounted && mounted);
        return 1;
    }

    printf("Contents of %s:\n", MOUNT_PT);
    struct dirent *ent;
    int count = 0;
    while ((ent = readdir(dir)) != NULL) {
        char path[270];
        snprintf(path, sizeof(path), "%s/%s", MOUNT_PT, ent->d_name);
        struct stat st;
        if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
            printf("  %-30s  %7ld B\n", ent->d_name, (long)st.st_size);
        } else {
            printf("  %-30s  [dir]\n", ent->d_name);
        }
        count++;
    }
    closedir(dir);
    if (count == 0) printf("  (empty)\n");

    if (!was_mounted) iot_spi_ctrl_umount_sd();
    if (!was_owner)   iot_spi_ctrl_release();
    return 0;
}

static int subcmd_cat(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: sd cat <filename>   (relative to %s)\n", MOUNT_PT);
        return 1;
    }

    bool was_owner   = iot_spi_ctrl_is_owner();
    bool was_mounted = iot_spi_ctrl_sd_is_mounted();
    bool acquired, mounted;

    if (auto_acquire(&acquired, &mounted) != 0) return 1;

    char path[128];
    if (argv[1][0] == '/') {
        snprintf(path, sizeof(path), "%s", argv[1]);
    } else {
        snprintf(path, sizeof(path), "%s/%s", MOUNT_PT, argv[1]);
    }

    FILE *f = fopen(path, "r");
    if (!f) {
        printf("Cannot open '%s'\n", path);
        if (!was_mounted) iot_spi_ctrl_umount_sd();
        if (!was_owner)   iot_spi_ctrl_release();
        return 1;
    }

    char line[256];
    int  printed = 0;
    while (fgets(line, sizeof(line), f) != NULL) {
        fputs(line, stdout);
        printed++;
        if (printed >= SD_CAT_LINE_LIMIT) {
            printf("\n... output truncated at %d lines\n", SD_CAT_LINE_LIMIT);
            break;
        }
    }
    fclose(f);
    if (printed == 0) printf("(empty file)\n");

    if (!was_mounted) iot_spi_ctrl_umount_sd();
    if (!was_owner)   iot_spi_ctrl_release();
    return 0;
}

static int subcmd_buf(int argc, char **argv)
{
    if (argc < 2 || !strcmp(argv[1], "status")) {
        printf("SD buf pending : %u / %u\n",
               (unsigned)iot_sd_buf_pending(), (unsigned)IOT_SD_BUF_RECORDS);
        printf("HWM threshold  : %u records\n", (unsigned)iot_sd_buf_get_hwm());
        printf("HWM reached    : %s\n", iot_sd_buf_is_hwm() ? "yes" : "no");
        return 0;
    }
    if (!strcmp(argv[1], "hwm") && argc == 3) {
        uint16_t hwm = (uint16_t)strtoul(argv[2], NULL, 10);
        iot_sd_buf_set_hwm(hwm);
        printf("HWM threshold set to %u\n", (unsigned)iot_sd_buf_get_hwm());
        return 0;
    }
    printf("sd buf [status|hwm <n>]\n");
    return 1;
}

static const subcmd_t s_sd_subcmds[] = {
    { "status", subcmd_status, "Show SPI owner, SD state, buffer info" },
    { "req",    subcmd_req,    "Request SPI bus from CORE" },
    { "rel",    subcmd_rel,    "Release SPI bus (unmounts SD if mounted)" },
    { "mount",  subcmd_mount,  "Mount SD (auto-req if needed)" },
    { "umount", subcmd_umount, "Unmount SD card" },
    { "ls",     subcmd_ls,     "List files (auto-req+mount, auto-umount+rel after)" },
    { "cat",    subcmd_cat,    "Print file: cat <name> (auto-req+mount+cleanup)" },
    { "buf",    subcmd_buf,    "Buffer: buf [status|hwm <n>]" },
    { NULL, NULL, NULL }
};

static int cmd_sd(int argc, char **argv)
{
    return subcmd_dispatch(s_sd_subcmds, "sd", argc, argv);
}

void iot_sd_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "sd",
        .help    = "SD card: sd status|req|rel|mount|umount|ls|cat|buf",
        .hint    = NULL,
        .func    = cmd_sd,
    });
    ESP_LOGI(TAG, "SD CLI registered");
}
