#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool present;
    bool mounted;
    bool writable;
    bool logging_enabled;
    bool buffer_nonempty;
    bool flush_active;
    bool low_space;
    bool error;
    uint8_t used_percent;
    uint32_t last_update_ms;
} ui_sd_status_t;

typedef struct {
    bool connected;
    bool connecting;
    bool saved;
    char ssid[33];
    uint8_t retry_count;
} ui_wifi_status_t;

typedef struct {
    bool can_healthy;
    bool core_seen;
    bool iot_seen;
    bool node_seen;
    bool usb_hd;
    bool charger_active;
    bool any_error;
    bool battery_present;
    bool battery_charging;
    uint8_t battery_percent;
    uint32_t battery_last_update_ms;
    char battery_status[16];
    ui_sd_status_t core_sd;
    ui_sd_status_t iot_sd;
    ui_sd_status_t ui_sd;
    ui_wifi_status_t wifi;
} ui_state_t;

void ui_state_init(void);
ui_state_t *ui_state_get(void);
void ui_state_lock(void);
void ui_state_unlock(void);
void ui_state_snapshot(ui_state_t *dst);
