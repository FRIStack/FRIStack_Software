#include "core_sd_cli.h"

#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>

#include "esp_console.h"
#include "esp_log.h"

#include "subcmd.h"
#include "core_sd_store.h"
#include "core_sd_arbiter.h"
#include "core_pins.h"
#include "bus_spi.h"

static const char *TAG       = "sd_cli";
static const char *MOUNT_PT  = "/sdcard";

/* Maximum lines printed by 'sd cat' before stopping.
 * Prevents accidentally printing a huge CSV log to the console. */
#define SD_CAT_LINE_LIMIT  256

static int subcmd_mount(int argc, char **argv)
{
    (void)argc; (void)argv;

    if (core_sd_store_is_mounted()) {
        printf("SD already mounted\n");
        return 0;
    }

    /* bus_spi_init() must have succeeded at boot; check here so the error
     * message is clear if someone calls 'sd mount' on a board without SPI. */
    if (!bus_spi_is_ready()) {
        printf("Error: SPI bus not initialised — cannot mount SD\n");
        return 1;
    }

    esp_err_t err = core_sd_store_init(bus_spi_host(), PIN_SPI_CS_SDCARD);
    if (err == ESP_OK) {
        printf("SD mounted at %s\n", MOUNT_PT);
    } else {
        printf("SD mount failed: %s\n", esp_err_to_name(err));
        printf("Check: card inserted? CS on GPIO%d? SPI wiring?\n", PIN_SPI_CS_SDCARD);
        return 1;
    }
    return 0;
}

static int subcmd_umount(int argc, char **argv)
{
    (void)argc; (void)argv;

    if (!core_sd_store_is_mounted()) {
        printf("SD not mounted\n");
        return 0;
    }

    esp_err_t err = core_sd_store_deinit();
    if (err == ESP_OK) {
        printf("SD unmounted\n");
    } else {
        printf("Unmount error: %s\n", esp_err_to_name(err));
        return 1;
    }
    return 0;
}

static const char *log_mode_str(sd_log_mode_t m)
{
    switch (m) {
        case SD_LOG_MODE_OFF:    return "off";
        case SD_LOG_MODE_TAGGED: return "tagged";
        case SD_LOG_MODE_ALL:    return "all";
        default:                 return "?";
    }
}

static int subcmd_status(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("SD mounted  : %s\n", core_sd_store_is_mounted() ? "yes" : "no");
    printf("Log mode    : %s\n", log_mode_str(core_sd_store_get_log_mode()));
    printf("Pending recs: %u / %u\n",
           (unsigned)core_sd_store_pending(), (unsigned)SD_STORE_BUF_RECORDS);
    printf("Flush thresh: %u records or %u ms\n",
           (unsigned)SD_STORE_FLUSH_THRESH, (unsigned)SD_STORE_FLUSH_PERIOD_MS);
    return 0;
}

static int subcmd_flush(int argc, char **argv)
{
    (void)argc; (void)argv;

    if (!core_sd_store_is_mounted()) {
        printf("SD not mounted\n");
        return 1;
    }

    uint16_t before = core_sd_store_pending();
    esp_err_t err = core_sd_store_flush();
    if (err == ESP_OK) {
        printf("Flushed %u records to %s/core/events.csv\n", (unsigned)before, MOUNT_PT);
    } else {
        printf("Flush failed: %s\n", esp_err_to_name(err));
        return 1;
    }
    return 0;
}

static int subcmd_log(int argc, char **argv)
{
    if (argc < 2) {
        printf("log mode: %s\n", log_mode_str(core_sd_store_get_log_mode()));
        printf("Usage: sd log off|tagged|all\n");
        printf("  off     — stop all SD logging\n");
        printf("  tagged  — log CAN frames that have PF_LOG_SD set (default)\n");
        printf("  all     — log every CAN frame (fills buffer fast on busy bus)\n");
        return 0;
    }

    sd_log_mode_t mode;
    if      (!strcmp(argv[1], "off"))    mode = SD_LOG_MODE_OFF;
    else if (!strcmp(argv[1], "tagged")) mode = SD_LOG_MODE_TAGGED;
    else if (!strcmp(argv[1], "all"))    mode = SD_LOG_MODE_ALL;
    else {
        printf("Unknown mode '%s'. Use: off, tagged, all\n", argv[1]);
        return 1;
    }

    core_sd_store_set_log_mode(mode);
    printf("SD log mode: %s\n", log_mode_str(mode));

    if (mode == SD_LOG_MODE_ALL) {
        printf("Warning: ALL mode logs every CAN frame. "
               "Buffer holds %u records; busy bus fills it in seconds.\n",
               (unsigned)SD_STORE_BUF_RECORDS);
    }
    return 0;
}

static int subcmd_ls(int argc, char **argv)
{
    (void)argc; (void)argv;

    if (!core_sd_store_is_mounted()) {
        printf("SD not mounted. Run 'sd mount' first.\n");
        return 1;
    }

    DIR *dir = opendir(MOUNT_PT);
    if (!dir) {
        printf("Cannot open %s\n", MOUNT_PT);
        return 1;
    }

    printf("Contents of %s:\n", MOUNT_PT);
    struct dirent *ent;
    int count = 0;
    while ((ent = readdir(dir)) != NULL) {
        /* Build full path to stat the file size */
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

    if (count == 0) {
        printf("  (empty)\n");
    }
    return 0;
}

static int subcmd_cat(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: sd cat <filename>   (relative to %s)\n", MOUNT_PT);
        printf("Example: sd cat log.csv\n");
        return 1;
    }

    if (!core_sd_store_is_mounted()) {
        printf("SD not mounted. Run 'sd mount' first.\n");
        return 1;
    }

    char path[128];
    /* Accept bare names ("log.csv") and full paths ("/sdcard/log.csv") */
    if (argv[1][0] == '/') {
        snprintf(path, sizeof(path), "%s", argv[1]);
    } else {
        snprintf(path, sizeof(path), "%s/%s", MOUNT_PT, argv[1]);
    }

    FILE *f = fopen(path, "r");
    if (!f) {
        printf("Cannot open '%s'\n", path);
        return 1;
    }

    char line[256];
    int  printed = 0;
    while (fgets(line, sizeof(line), f) != NULL) {
        fputs(line, stdout);
        printed++;
        if (printed >= SD_CAT_LINE_LIMIT) {
            printf("\n... output truncated at %d lines (file has more)\n",
                   SD_CAT_LINE_LIMIT);
            break;
        }
    }
    fclose(f);

    if (printed == 0) {
        printf("(empty file)\n");
    }
    return 0;
}

static int subcmd_arbiter(int argc, char **argv)
{
    /* arbiter — show status
     * arbiter release — force-release the token
     * arbiter timeout [<ms>] — get/set watchdog timeout */

    if (argc < 2 || !strcmp(argv[1], "status")) {
        bool free = core_sd_arbiter_is_free();
        printf("SD arbiter : %s\n", free ? "free" : "held");
        if (!free) {
            printf("Holder     : node=%u\n", core_sd_arbiter_get_holder());
        }
        printf("Timeout    : %lu ms%s\n",
               (unsigned long)core_sd_arbiter_get_timeout_ms(),
               core_sd_arbiter_get_timeout_ms() == 0 ? " (disabled)" : "");
        return 0;
    }

    if (!strcmp(argv[1], "release")) {
        if (core_sd_arbiter_is_free()) {
            printf("Arbiter already free\n");
        } else {
            printf("Force-releasing token from node=%u\n", core_sd_arbiter_get_holder());
            core_sd_arbiter_force_release();
        }
        return 0;
    }

    if (!strcmp(argv[1], "timeout")) {
        if (argc < 3) {
            printf("Watchdog timeout: %lu ms\n",
                   (unsigned long)core_sd_arbiter_get_timeout_ms());
            printf("Usage: sd arbiter timeout <ms>  (0 = disable)\n");
            return 0;
        }
        uint32_t ms = (uint32_t)strtoul(argv[2], NULL, 10);
        core_sd_arbiter_set_timeout_ms(ms);
        printf("SD arbiter watchdog set to %lu ms%s\n",
               (unsigned long)ms, ms == 0 ? " (disabled)" : "");
        return 0;
    }

    printf("sd arbiter [status|release|timeout [<ms>]]\n");
    return 1;
}

static const subcmd_t s_sd_subcmds[] = {
    { "mount",   subcmd_mount,   "Mount SD card" },
    { "umount",  subcmd_umount,  "Flush and unmount SD card" },
    { "status",  subcmd_status,  "Show mount state, log mode, pending records" },
    { "flush",   subcmd_flush,   "Force-write pending records now" },
    { "log",     subcmd_log,     "Set log mode: log off|tagged|all" },
    { "ls",      subcmd_ls,      "List files on SD card" },
    { "cat",     subcmd_cat,     "Print file: cat <filename>" },
    { "arbiter", subcmd_arbiter, "SD token: arbiter [status|release|timeout]" },
    { NULL, NULL, NULL }
};

static int cmd_sd(int argc, char **argv)
{
    return subcmd_dispatch(s_sd_subcmds, "sd", argc, argv);
}

void core_sd_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "sd",
        .help    = "SD card: sd mount|umount|status|flush|log|ls|cat",
        .hint    = NULL,
        .func    = cmd_sd,
    });
    ESP_LOGI(TAG, "SD CLI registered");
}
