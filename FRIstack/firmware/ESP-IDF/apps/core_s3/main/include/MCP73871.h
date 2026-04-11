#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

// MCP73871 status outputs (open-drain). Logic LOW is active.
typedef struct {
    bool pg_low;      // Power Good (LOW == input present)
    bool stat1_low;   // STAT1 output
    bool stat2_low;   // STAT2 output
} mcp73871_raw_t;

typedef enum {
    MCP73871_BATTERY_ONLY = 0,        // PG=Hi-Z, STAT1=Hi-Z, STAT2=Hi-Z
    MCP73871_CHARGING,                // PG=L,    STAT1=L,    STAT2=Hi-Z
    MCP73871_CHARGE_COMPLETE,         // PG=L,    STAT1=Hi-Z, STAT2=L
    MCP73871_FAULT,                   // PG=L,    STAT1=L,    STAT2=L
    MCP73871_LOW_BATTERY,             // PG=Hi-Z, STAT1=L,    STAT2=Hi-Z
    MCP73871_NO_BATTERY_OR_DISABLED,  // PG=L,    STAT1=Hi-Z, STAT2=Hi-Z
    MCP73871_UNKNOWN,
} mcp73871_state_t;

typedef void (*mcp73871_cb_t)(mcp73871_state_t state, void *user_ctx);

// Hardware pin configuration - passed by caller (core_power)
typedef struct {
    int pin_pg;
    int pin_stat1;
    int pin_stat2;
} mcp73871_config_t;

esp_err_t       mcp73871_init(const mcp73871_config_t *cfg);

mcp73871_raw_t  mcp73871_read_raw(void);
mcp73871_state_t mcp73871_get_state(void);
const char     *mcp73871_state_str(mcp73871_state_t s);

void            mcp73871_register_callback(mcp73871_cb_t cb, void *ctx);