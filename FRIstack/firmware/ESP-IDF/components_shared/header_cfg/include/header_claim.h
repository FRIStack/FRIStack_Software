#pragma once

#include "header_def.h"
#include "esp_err.h"

// ── GPIO claim registry ────────────────────────────────────────────────────
//
// Call hdr_claim() for each header during board init (before peripheral
// drivers are started).  Any GPIO that is already claimed by another header
// is reported via ESP_LOGE and the function returns ESP_ERR_INVALID_STATE.
//
// Power/GND pins (gpio == -1) are silently skipped.
//
// Thread safety: intended for single-threaded init only.

// Claim all GPIOs belonging to 'hdr'.
// Returns ESP_OK on success, ESP_ERR_INVALID_STATE on conflict.
esp_err_t hdr_claim(const hdr_def_t *hdr);

// Release all GPIOs belonging to 'hdr'.
void hdr_release(const hdr_def_t *hdr);

// Returns the name of the header that owns 'gpio', or NULL if unclaimed.
const char *hdr_gpio_owner(int gpio);

// Logs all currently claimed GPIOs (ESP_LOGI, tag "hdr_claim").
void hdr_claim_dump(void);
