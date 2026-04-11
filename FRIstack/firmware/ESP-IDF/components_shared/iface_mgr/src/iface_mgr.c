#include "iface_mgr.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_console.h"
#include "subcmd.h"

static const char *TAG = "iface_mgr";

typedef struct {
    uint8_t flags;
} iface_state_t;

#define IFACE_MAX 16   /* hard upper limit — increase if needed */

static const iface_desc_t *s_descs  = NULL;
static iface_state_t       s_states[IFACE_MAX];
static uint8_t             s_count  = 0;

static const char *type_str(iface_type_t t)
{
    switch (t) {
        case IFACE_TYPE_PROG:  return "prog";
        case IFACE_TYPE_UART:  return "uart";
        case IFACE_TYPE_I2C:   return "i2c";
        case IFACE_TYPE_SPI:   return "spi";
        case IFACE_TYPE_CAN:   return "can";
        case IFACE_TYPE_I2S:   return "i2s";
        case IFACE_TYPE_GPIO:  return "gpio";
        case IFACE_TYPE_EXT:   return "ext";
        default:               return "?";
    }
}

static bool valid(uint8_t id)
{
    return s_descs != NULL && id < s_count;
}

/* Accept either a decimal integer or a name string from CLI args */
static bool resolve(const char *arg, uint8_t *out_id)
{
    char *end;
    long v = strtol(arg, &end, 10);
    if (*end == '\0' && v >= 0 && v < s_count) {
        *out_id = (uint8_t)v;
        return true;
    }
    const iface_desc_t *d = iface_mgr_find_by_name(arg);
    if (d) { *out_id = d->id; return true; }
    return false;
}

esp_err_t iface_mgr_init(const iface_desc_t *descs, uint8_t count)
{
    if (!descs || count == 0 || count > IFACE_MAX) return ESP_ERR_INVALID_ARG;
    s_descs = descs;
    s_count = count;
    for (uint8_t i = 0; i < count; i++) {
        s_states[i].flags = descs[i].init_flags;
    }
    ESP_LOGI(TAG, "registered %u interface(s)", (unsigned)count);
    return ESP_OK;
}

uint8_t iface_mgr_count(void) { return s_count; }

const iface_desc_t *iface_mgr_get_desc(uint8_t id)
{
    return valid(id) ? &s_descs[id] : NULL;
}

uint8_t iface_mgr_get_flags(uint8_t id)
{
    return valid(id) ? s_states[id].flags : 0;
}

bool iface_mgr_is_enabled(uint8_t id)
{
    return valid(id) && (s_states[id].flags & IFACE_F_ENABLED);
}

bool iface_mgr_is_active(uint8_t id)
{
    return valid(id) && (s_states[id].flags & IFACE_F_ACTIVE);
}

const iface_desc_t *iface_mgr_find_by_name(const char *name)
{
    if (!name || !s_descs) return NULL;
    for (uint8_t i = 0; i < s_count; i++) {
        if (s_descs[i].name && strcmp(s_descs[i].name, name) == 0) {
            return &s_descs[i];
        }
    }
    return NULL;
}

esp_err_t iface_mgr_enable(uint8_t id)
{
    if (!valid(id)) return ESP_ERR_INVALID_ARG;
    if (s_states[id].flags & IFACE_F_ENABLED) return ESP_OK;

    const iface_desc_t *d = &s_descs[id];
    if (d->on_enable) {
        esp_err_t err = d->on_enable(id);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "enable callback refused iface %u '%s': %s",
                     id, d->name, esp_err_to_name(err));
            return err;
        }
    }
    s_states[id].flags |= IFACE_F_ENABLED;
    ESP_LOGI(TAG, "iface %u '%s' enabled", id, d->name ? d->name : "?");
    return ESP_OK;
}

esp_err_t iface_mgr_disable(uint8_t id)
{
    if (!valid(id)) return ESP_ERR_INVALID_ARG;

    if (s_states[id].flags & IFACE_F_READONLY) {
        ESP_LOGW(TAG, "iface %u '%s' is read-only", id, s_descs[id].name);
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (!(s_states[id].flags & IFACE_F_ENABLED)) return ESP_OK;

    const iface_desc_t *d = &s_descs[id];
    if (d->on_disable) {
        esp_err_t err = d->on_disable(id);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "disable callback refused iface %u '%s': %s",
                     id, d->name, esp_err_to_name(err));
            return err;
        }
    }
    s_states[id].flags &= ~(IFACE_F_ENABLED | IFACE_F_ACTIVE);
    ESP_LOGI(TAG, "iface %u '%s' disabled", id, d->name ? d->name : "?");
    return ESP_OK;
}

void iface_mgr_set_active(uint8_t id, bool active)
{
    if (!valid(id)) return;
    if (active) s_states[id].flags |=  IFACE_F_ACTIVE;
    else        s_states[id].flags &= ~IFACE_F_ACTIVE;
}

void iface_mgr_set_fault(uint8_t id, bool fault)
{
    if (!valid(id)) return;
    if (fault) s_states[id].flags |=  IFACE_F_FAULT;
    else       s_states[id].flags &= ~IFACE_F_FAULT;
}

void iface_mgr_print_one(uint8_t id)
{
    if (!valid(id)) { printf("  [?] invalid id %u\n", id); return; }

    const iface_desc_t *d = &s_descs[id];
    uint8_t f = s_states[id].flags;

    /* Build compact pin list: "24,23" or "10,11,-1,-1" skipping trailing -1s */
    char pins_buf[20] = {0};
    int  pos = 0;
    int  last = -1;
    for (int i = 3; i >= 0; i--) { if (d->pins.p[i] >= 0) { last = i; break; } }
    for (int i = 0; i <= last; i++) {
        if (d->pins.p[i] >= 0) {
            pos += snprintf(pins_buf + pos, sizeof(pins_buf) - pos, "%d", d->pins.p[i]);
        } else {
            pos += snprintf(pins_buf + pos, sizeof(pins_buf) - pos, "-");
        }
        if (i < last) pins_buf[pos++] = ',';
    }

    printf("  [%u] %-8s %-5s  %-26s  pins=[%-14s]  %s%s%s%s%s\n",
           id,
           d->name  ? d->name  : "?",
           type_str(d->type),
           d->label ? d->label : "",
           pins_buf,
           (f & IFACE_F_ENABLED)  ? "EN "     : "dis ",
           (f & IFACE_F_ACTIVE)   ? "ACTIVE " : "",
           (f & IFACE_F_FAULT)    ? "FAULT "  : "",
           (f & IFACE_F_READONLY) ? "RO "     : "",
           (f & IFACE_F_REMOTE)   ? "rem"     : "");
}

void iface_mgr_print_all(void)
{
    if (s_count == 0) { printf("No interfaces registered.\n"); return; }
    printf("Interfaces (%u):\n", s_count);
    printf("  [id] name     type   label                       pins            flags\n");
    for (uint8_t i = 0; i < s_count; i++) {
        iface_mgr_print_one(i);
    }
}

static int cli_list(int argc, char **argv)
{
    (void)argc; (void)argv;
    iface_mgr_print_all();
    return 0;
}

static int cli_info(int argc, char **argv)
{
    if (argc < 2) { printf("Usage: info <id|name>\n"); return 1; }
    uint8_t id;
    if (!resolve(argv[1], &id)) {
        printf("Not found: '%s'\n", argv[1]);
        return 1;
    }
    const iface_desc_t *d = &s_descs[id];
    printf("Interface %u\n", id);
    printf("  name   : %s\n", d->name  ? d->name  : "?");
    printf("  type   : %s\n", type_str(d->type));
    printf("  label  : %s\n", d->label ? d->label : "");
    printf("  pins   : [%d, %d, %d, %d]\n",
           d->pins.p[0], d->pins.p[1], d->pins.p[2], d->pins.p[3]);
    uint8_t f = s_states[id].flags;
    printf("  flags  : 0x%02X  %s%s%s%s%s\n", f,
           (f & IFACE_F_ENABLED)  ? "ENABLED "  : "",
           (f & IFACE_F_ACTIVE)   ? "ACTIVE "   : "",
           (f & IFACE_F_FAULT)    ? "FAULT "    : "",
           (f & IFACE_F_READONLY) ? "READONLY " : "",
           (f & IFACE_F_REMOTE)   ? "REMOTE"    : "");
    printf("  cb     : enable=%s  disable=%s\n",
           d->on_enable  ? "yes" : "no",
           d->on_disable ? "yes" : "no");
    return 0;
}

static int cli_enable(int argc, char **argv)
{
    if (argc < 2) { printf("Usage: enable <id|name>\n"); return 1; }
    uint8_t id;
    if (!resolve(argv[1], &id)) { printf("Not found: '%s'\n", argv[1]); return 1; }
    esp_err_t err = iface_mgr_enable(id);
    if (err == ESP_OK) printf("iface %u '%s' enabled\n", id, s_descs[id].name);
    else               printf("Failed: %s\n", esp_err_to_name(err));
    return (err == ESP_OK) ? 0 : 1;
}

static int cli_disable(int argc, char **argv)
{
    if (argc < 2) { printf("Usage: disable <id|name>\n"); return 1; }
    uint8_t id;
    if (!resolve(argv[1], &id)) { printf("Not found: '%s'\n", argv[1]); return 1; }
    esp_err_t err = iface_mgr_disable(id);
    if (err == ESP_OK) printf("iface %u '%s' disabled\n", id, s_descs[id].name);
    else               printf("Failed: %s\n", esp_err_to_name(err));
    return (err == ESP_OK) ? 0 : 1;
}

static const subcmd_t s_iface_cmds[] = {
    { "list",    cli_list,    "List all interfaces" },
    { "info",    cli_info,    "Detailed info: info <id|name>" },
    { "enable",  cli_enable,  "Enable an interface: enable <id|name>" },
    { "disable", cli_disable, "Disable an interface: disable <id|name>" },
    { NULL, NULL, NULL }
};

static int cmd_iface(int argc, char **argv)
{
    return subcmd_dispatch(s_iface_cmds, "iface", argc, argv);
}

void iface_mgr_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "iface",
        .help    = "Interface manager: iface list|info|enable|disable",
        .hint    = NULL,
        .func    = cmd_iface,
    });
}
