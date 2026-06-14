#pragma once

#include <stdbool.h>
#include <stddef.h>

#define UI_WIFI_FALLBACK_SSID  "RELENTLESS"
#define UI_WIFI_FALLBACK_PASS  "12345678"

void ui_wifi_start(void);
bool ui_wifi_connected(void);
void ui_wifi_get_credentials(char *ssid, size_t ssid_len, char *pass, size_t pass_len);
bool ui_wifi_set_credentials(const char *ssid, const char *pass);
