#include "ui_wifi.h"
#include "ui_state.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include <string.h>
#include <stdio.h>
#include "lwip/ip4_addr.h"

static const char *TAG = "ui_wifi";

#define WIFI_CONNECTED_BIT  BIT0
#define WIFI_FAIL_BIT       BIT1
#define WIFI_MAX_RETRY      5
#define WIFI_NVS_NS         "ui_wifi"
#define WIFI_NVS_KEY_SSID   "ssid"
#define WIFI_NVS_KEY_PASS   "pass"

static EventGroupHandle_t s_wifi_eg;
static esp_netif_t *s_sta_netif;
static volatile bool s_connected = false;
static volatile bool s_connecting = false;
static volatile bool s_wifi_started = false;
static bool s_static_ip = false;
static int s_retry = 0;

static bool s_wifi_loaded = false;
static bool s_wifi_saved = false;
static char s_wifi_ssid[33];
static char s_wifi_pass[65];

static void sync_wifi_state(void)
{
    ui_state_t *st = ui_state_get();
    ui_state_lock();
    st->wifi.connected = s_connected;
    st->wifi.connecting = s_connecting;
    st->wifi.saved = s_wifi_saved;
    st->wifi.retry_count = (uint8_t)s_retry;
    strlcpy(st->wifi.ssid, s_wifi_ssid, sizeof(st->wifi.ssid));
    ui_state_unlock();
}

static void wifi_set_defaults(void)
{
    const char *ssid = CONFIG_UI_WIFI_SSID;
    const char *pass = CONFIG_UI_WIFI_PASS;
    bool use_fallback = (ssid == NULL || ssid[0] == '\0');

    if (use_fallback) {
        ssid = UI_WIFI_FALLBACK_SSID;
    }
    if (pass == NULL || (pass[0] == '\0' && use_fallback)) {
        pass = use_fallback ? UI_WIFI_FALLBACK_PASS : "";
    }

    strlcpy(s_wifi_ssid, ssid, sizeof(s_wifi_ssid));
    strlcpy(s_wifi_pass, pass, sizeof(s_wifi_pass));
}

static void wifi_load_credentials(void)
{
    if (s_wifi_loaded) {
        return;
    }

    wifi_set_defaults();

    nvs_handle_t nvs;
    if (nvs_open(WIFI_NVS_NS, NVS_READONLY, &nvs) == ESP_OK) {
        char ssid[sizeof(s_wifi_ssid)] = {0};
        char pass[sizeof(s_wifi_pass)] = {0};
        size_t ssid_len = sizeof(ssid);
        size_t pass_len = sizeof(pass);
        esp_err_t ssid_ok = nvs_get_str(nvs, WIFI_NVS_KEY_SSID, ssid, &ssid_len);
        esp_err_t pass_ok = nvs_get_str(nvs, WIFI_NVS_KEY_PASS, pass, &pass_len);

        if (ssid_ok == ESP_OK && ssid[0] != '\0') {
            strlcpy(s_wifi_ssid, ssid, sizeof(s_wifi_ssid));
            strlcpy(s_wifi_pass, pass_ok == ESP_OK ? pass : "", sizeof(s_wifi_pass));
            s_wifi_saved = true;
        }

        nvs_close(nvs);
    }

    s_wifi_loaded = true;
    sync_wifi_state();
}

static bool wifi_store_credentials(const char *ssid, const char *pass)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(WIFI_NVS_NS, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "NVS open failed: %s", esp_err_to_name(err));
        return false;
    }

    err = nvs_set_str(nvs, WIFI_NVS_KEY_SSID, ssid);
    if (err == ESP_OK) {
        err = nvs_set_str(nvs, WIFI_NVS_KEY_PASS, pass);
    }
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "NVS save failed: %s", esp_err_to_name(err));
        return false;
    }

    return true;
}

static void trim_copy(char *dst, size_t dst_len, const char *src)
{
    if (dst == NULL || dst_len == 0) {
        return;
    }

    if (src == NULL) {
        dst[0] = '\0';
        return;
    }

    while (*src == ' ' || *src == '\t' || *src == '\n' || *src == '\r') {
        src++;
    }

    strlcpy(dst, src, dst_len);

    size_t n = strlen(dst);
    while (n > 0) {
        char c = dst[n - 1];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            break;
        }
        dst[--n] = '\0';
    }
}

static void wifi_fill_config(wifi_config_t *wc)
{
    memset(wc, 0, sizeof(*wc));
    strlcpy((char *)wc->sta.ssid, s_wifi_ssid, sizeof(wc->sta.ssid));
    strlcpy((char *)wc->sta.password, s_wifi_pass, sizeof(wc->sta.password));
    wc->sta.threshold.authmode = s_wifi_pass[0] == '\0' ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
}

static bool wifi_uses_hotspot_profile(void)
{
    return strcmp(s_wifi_ssid, UI_WIFI_FALLBACK_SSID) == 0 ||
           strcmp(s_wifi_ssid, "RELENTLESS") == 0;
}

static void wifi_configure_static_ip(void)
{
    if (s_sta_netif == NULL || !wifi_uses_hotspot_profile()) {
        s_static_ip = false;
        return;
    }

    esp_err_t err = esp_netif_dhcpc_stop(s_sta_netif);
    if (err != ESP_OK && err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) {
        ESP_LOGW(TAG, "DHCP stop failed: %s", esp_err_to_name(err));
    }

    esp_netif_ip_info_t ip_info = {0};
    IP4_ADDR(&ip_info.ip, 192, 168, 137, 200);
    IP4_ADDR(&ip_info.gw, 192, 168, 137, 1);
    IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);

    err = esp_netif_set_ip_info(s_sta_netif, &ip_info);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "static IP config failed: %s", esp_err_to_name(err));
        s_static_ip = false;
        return;
    }

    esp_netif_dns_info_t dns = {0};
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    IP4_ADDR(&dns.ip.u_addr.ip4, 192, 168, 137, 1);
    esp_netif_set_dns_info(s_sta_netif, ESP_NETIF_DNS_MAIN, &dns);

    s_static_ip = true;
    ESP_LOGI(TAG, "Static hotspot IP=" IPSTR " GW=" IPSTR,
             IP2STR(&ip_info.ip), IP2STR(&ip_info.gw));
}

static void wifi_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        s_connecting = true;
        sync_wifi_state();
        esp_wifi_connect();

    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        if (s_static_ip) {
            s_retry = 0;
            s_connected = true;
            s_connecting = false;
            xEventGroupSetBits(s_wifi_eg, WIFI_CONNECTED_BIT);
            ESP_LOGI(TAG, "WiFi connected with static IP");
            sync_wifi_state();
        }

    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_connected = false;
        s_connecting = true;
        if (s_retry < WIFI_MAX_RETRY) {
            esp_wifi_connect();
            s_retry++;
            ESP_LOGW(TAG, "WiFi retry %d/%d", s_retry, WIFI_MAX_RETRY);
        } else {
            ESP_LOGW(TAG, "WiFi retry limit reached");
            xEventGroupSetBits(s_wifi_eg, WIFI_FAIL_BIT);
        }
        sync_wifi_state();

    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = (const ip_event_got_ip_t *)data;
        s_retry = 0;
        s_connected = true;
        s_connecting = false;
        xEventGroupSetBits(s_wifi_eg, WIFI_CONNECTED_BIT);
        ESP_LOGI(TAG, "WiFi connected, IP=" IPSTR, IP2STR(&event->ip_info.ip));
        sync_wifi_state();

    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        s_connected = false;
        s_connecting = true;
        sync_wifi_state();
    }
}

static void wifi_request_reconnect(void)
{
    s_retry = 0;
    if (s_wifi_eg != NULL) {
        xEventGroupClearBits(s_wifi_eg, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);
    }
    s_connecting = true;
    sync_wifi_state();

    esp_err_t err = esp_wifi_disconnect();
    if (err == ESP_OK) {
        ESP_LOGW(TAG, "WiFi associated without IP; disconnecting to restart DHCP");
        return;
    }

    if (err != ESP_ERR_WIFI_NOT_CONNECT) {
        ESP_LOGW(TAG, "WiFi disconnect before reconnect failed: %s", esp_err_to_name(err));
    }

    err = esp_wifi_connect();
    if (err == ESP_ERR_WIFI_CONN) {
        ESP_LOGW(TAG, "WiFi still associated without IP; waiting for disconnect event");
        return;
    }
    if (err != ESP_OK && err != ESP_ERR_WIFI_CONN) {
        ESP_LOGW(TAG, "WiFi reconnect request failed: %s", esp_err_to_name(err));
    }
}

static bool wifi_init(void)
{
    wifi_load_credentials();
    s_wifi_eg = xEventGroupCreate();

    esp_err_t r;
    r = esp_netif_init();
    if (r != ESP_OK && r != ESP_ERR_INVALID_STATE) ESP_ERROR_CHECK(r);
    r = esp_event_loop_create_default();
    if (r != ESP_OK && r != ESP_ERR_INVALID_STATE) ESP_ERROR_CHECK(r);
    s_sta_netif = esp_netif_create_default_wifi_sta();
    wifi_configure_static_ip();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_handler, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT,   ESP_EVENT_ANY_ID, wifi_handler, NULL, NULL);

    wifi_config_t wc;
    wifi_fill_config(&wc);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());
    s_wifi_started = true;
    s_connecting = true;
    sync_wifi_state();

    ESP_LOGI(TAG, "Connecting to '%s' ...", s_wifi_ssid);

    EventBits_t bits = xEventGroupWaitBits(s_wifi_eg,
        WIFI_CONNECTED_BIT | WIFI_FAIL_BIT, pdFALSE, pdFALSE,
        pdMS_TO_TICKS(30000));

    return (bits & WIFI_CONNECTED_BIT) != 0;
}

static void wifi_task(void *arg)
{
    if (!wifi_init()) {
        ESP_LOGW(TAG, "WiFi failed — retrying periodically");
    }

    for (;;) {
        if (!s_connected) {
            wifi_request_reconnect();
        }
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}

void ui_wifi_start(void)
{
    xTaskCreate(wifi_task, "ui_wifi", 6144, NULL, 5, NULL);
}

bool ui_wifi_connected(void)
{
    return s_connected;
}

void ui_wifi_get_credentials(char *ssid, size_t ssid_len, char *pass, size_t pass_len)
{
    wifi_load_credentials();

    if (ssid != NULL && ssid_len > 0) {
        strlcpy(ssid, s_wifi_ssid, ssid_len);
    }
    if (pass != NULL && pass_len > 0) {
        strlcpy(pass, s_wifi_pass, pass_len);
    }
}

bool ui_wifi_set_credentials(const char *ssid, const char *pass)
{
    wifi_load_credentials();

    char next_ssid[sizeof(s_wifi_ssid)];
    char next_pass[sizeof(s_wifi_pass)];
    trim_copy(next_ssid, sizeof(next_ssid), ssid);

    bool use_fallback = (next_ssid[0] == '\0');
    strlcpy(next_pass,
            use_fallback ? UI_WIFI_FALLBACK_PASS : (pass != NULL ? pass : ""),
            sizeof(next_pass));

    size_t pass_len = strlen(next_pass);
    if (pass_len > 0 && pass_len < 8) {
        ESP_LOGW(TAG, "WiFi password must be empty or at least 8 chars");
        return false;
    }

    strlcpy(s_wifi_ssid, use_fallback ? UI_WIFI_FALLBACK_SSID : next_ssid, sizeof(s_wifi_ssid));
    strlcpy(s_wifi_pass, next_pass, sizeof(s_wifi_pass));
    s_wifi_saved = wifi_store_credentials(s_wifi_ssid, s_wifi_pass);

    s_connected = false;
    s_connecting = true;
    s_retry = 0;
    sync_wifi_state();

    if (s_wifi_started) {
        wifi_config_t wc;
        wifi_fill_config(&wc);
        esp_wifi_disconnect();
        esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &wc);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "WiFi set_config failed: %s", esp_err_to_name(err));
            sync_wifi_state();
            return false;
        }
        if (s_wifi_eg != NULL) {
            xEventGroupClearBits(s_wifi_eg, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);
        }
        wifi_request_reconnect();
    }

    ESP_LOGI(TAG, "WiFi credentials set to '%s'", s_wifi_ssid);
    return s_wifi_saved;
}
