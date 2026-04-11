#include "header_claim.h"
#include "esp_log.h"
#include <string.h>

#define TAG "hdr_claim"

// ESP32-S3 goes up to GPIO48; 64 covers all current ESP32 variants.
#define MAX_GPIO 64

static const char *s_owner[MAX_GPIO];  // NULL = unclaimed

esp_err_t hdr_claim(const hdr_def_t *hdr)
{
    esp_err_t ret = ESP_OK;

    for (int i = 0; i < hdr->pin_count; i++) {
        int gpio = hdr->pins[i].gpio;
        if (gpio < 0) {
            continue;  // power / GND pin, no GPIO number
        }
        if (gpio >= MAX_GPIO) {
            ESP_LOGE(TAG, "%s: GPIO%d out of range (max %d)",
                     hdr->name, gpio, MAX_GPIO - 1);
            ret = ESP_ERR_INVALID_ARG;
            continue;
        }
        if (s_owner[gpio] != NULL) {
            ESP_LOGE(TAG, "GPIO%d conflict: '%s' wants it but '%s' already owns it",
                     gpio, hdr->name, s_owner[gpio]);
            ret = ESP_ERR_INVALID_STATE;
            continue;
        }
        s_owner[gpio] = hdr->name;
        ESP_LOGD(TAG, "GPIO%d claimed by '%s' (%s)",
                 gpio, hdr->name, hdr->pins[i].label);
    }

    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "header '%s' claimed OK (%d pins)", hdr->name, hdr->pin_count);
    }
    return ret;
}

void hdr_release(const hdr_def_t *hdr)
{
    for (int i = 0; i < hdr->pin_count; i++) {
        int gpio = hdr->pins[i].gpio;
        if (gpio >= 0 && gpio < MAX_GPIO) {
            s_owner[gpio] = NULL;
        }
    }
    ESP_LOGI(TAG, "header '%s' released", hdr->name);
}

const char *hdr_gpio_owner(int gpio)
{
    if (gpio < 0 || gpio >= MAX_GPIO) {
        return NULL;
    }
    return s_owner[gpio];
}

void hdr_claim_dump(void)
{
    ESP_LOGI(TAG, "── GPIO claim map ──────────────────────────");
    for (int i = 0; i < MAX_GPIO; i++) {
        if (s_owner[i] != NULL) {
            ESP_LOGI(TAG, "  GPIO%-3d  →  %s", i, s_owner[i]);
        }
    }
    ESP_LOGI(TAG, "────────────────────────────────────────────");
}
