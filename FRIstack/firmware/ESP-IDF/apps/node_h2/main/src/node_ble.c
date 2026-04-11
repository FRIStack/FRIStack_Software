#include "node_ble.h"

#include <string.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "node_ble";

static uint16_t s_status_handle  = 0;
static uint16_t s_sensor_handle  = 0;
static uint16_t s_conn_handle    = BLE_HS_CONN_HANDLE_NONE;
static uint8_t  s_notify_rate_s  = 1;
static uint8_t  s_own_addr_type;

static int chr_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)arg;

    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        if (attr_handle == s_status_handle) {
            ble_status_pkt_t pkt = {
                .node_id       = 3,  /* NODE_NODE_H2 */
                .flags         = 0,
                .uptime_s      = (uint16_t)(esp_timer_get_time() / 1000000ULL),
                .rssi          = 0,
                .notify_rate_s = s_notify_rate_s,
            };
            return os_mbuf_append(ctxt->om, &pkt, sizeof(pkt));
        }
        if (attr_handle == s_sensor_handle) {
            ble_sensor_pkt_t pkt = {
                .sensor_type = NODE_SENSOR_DEMO,
                .channel     = 0,
                .data        = {0},
            };
            return os_mbuf_append(ctxt->om, &pkt, sizeof(pkt));
        }
        return BLE_ATT_ERR_UNLIKELY;
    }

    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        /* CMD characteristic */
        ble_cmd_pkt_t cmd = {0};
        uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
        if (len < sizeof(cmd)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        os_mbuf_copydata(ctxt->om, 0, sizeof(cmd), &cmd);

        switch (cmd.cmd) {
            case NODE_CMD_SET_RATE:
                if (cmd.param0 > 0) {
                    s_notify_rate_s = cmd.param0;
                    ESP_LOGI(TAG, "notify rate set to %u s", s_notify_rate_s);
                }
                break;
            case NODE_CMD_READ_ADC:
                ESP_LOGI(TAG, "CMD read ADC ch=%u", cmd.param0);
                /* TODO: read ADC and send notify */
                break;
            case NODE_CMD_READ_I2C:
                ESP_LOGI(TAG, "CMD read I2C addr=0x%02X reg=0x%02X",
                         cmd.param0, cmd.param1);
                /* TODO: read I2C and send notify */
                break;
            case NODE_CMD_READ_SPI:
                ESP_LOGI(TAG, "CMD read SPI cs=%u reg=0x%02X",
                         cmd.param0, cmd.param1);
                /* TODO: read SPI and send notify */
                break;
            default:
                ESP_LOGW(TAG, "unknown cmd 0x%02X", cmd.cmd);
                break;
        }
        return 0;
    }

    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def s_gatt_defs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(FRISTACK_NODE_SVC_UUID),
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid       = BLE_UUID16_DECLARE(FRISTACK_CHR_STATUS_UUID),
                .access_cb  = chr_access_cb,
                .val_handle = &s_status_handle,
                .flags      = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
            },
            {
                .uuid       = BLE_UUID16_DECLARE(FRISTACK_CHR_SENSOR_UUID),
                .access_cb  = chr_access_cb,
                .val_handle = &s_sensor_handle,
                .flags      = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
            },
            {
                .uuid      = BLE_UUID16_DECLARE(FRISTACK_CHR_CMD_UUID),
                .access_cb = chr_access_cb,
                .flags     = BLE_GATT_CHR_F_WRITE,
            },
            { 0 }
        },
    },
    { 0 }
};

static void start_advertising(void);

static int gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0) {
                s_conn_handle = event->connect.conn_handle;
                ESP_LOGI(TAG, "connected  handle=%u", s_conn_handle);
            } else {
                ESP_LOGW(TAG, "connect failed status=%d", event->connect.status);
                s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
                start_advertising();
            }
            break;

        case BLE_GAP_EVENT_DISCONNECT:
            ESP_LOGI(TAG, "disconnected reason=%d", event->disconnect.reason);
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            start_advertising();
            break;

        case BLE_GAP_EVENT_ADV_COMPLETE:
            ESP_LOGI(TAG, "advertising complete — restarting");
            start_advertising();
            break;

        case BLE_GAP_EVENT_SUBSCRIBE:
            ESP_LOGI(TAG, "subscribe attr=%u notify=%d",
                     event->subscribe.attr_handle,
                     event->subscribe.cur_notify);
            break;

        default:
            break;
    }
    return 0;
}

static void start_advertising(void)
{
    struct ble_hs_adv_fields fields = {0};
    fields.flags              = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name               = (const uint8_t *)FRISTACK_BLE_DEVICE_NAME;
    fields.name_len           = strlen(FRISTACK_BLE_DEVICE_NAME);
    fields.name_is_complete   = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv_set_fields rc=%d", rc);
        return;
    }

    struct ble_gap_adv_params adv_params = {0};
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                           &adv_params, gap_event_cb, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv_start rc=%d", rc);
    } else {
        ESP_LOGI(TAG, "advertising as '%s'", FRISTACK_BLE_DEVICE_NAME);
    }
}

static void notify_task(void *arg)
{
    (void)arg;
    uint32_t demo_counter = 0;

    while (1) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)s_notify_rate_s * 1000));

        if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE) continue;

        /* Status notification */
        int8_t rssi = 0;
        ble_gap_conn_rssi(s_conn_handle, &rssi);
        ble_status_pkt_t spkt = {
            .node_id       = 3,
            .flags         = 0,
            .uptime_s      = (uint16_t)(esp_timer_get_time() / 1000000ULL),
            .rssi          = rssi,
            .notify_rate_s = s_notify_rate_s,
        };
        node_ble_notify_status(&spkt);

        /* Demo sensor notification — replace with real sensor reads */
        ble_sensor_pkt_t dpkt = {
            .sensor_type = NODE_SENSOR_DEMO,
            .channel     = 0,
        };
        dpkt.data[0] = (uint8_t)(demo_counter & 0xFF);
        dpkt.data[1] = (uint8_t)((demo_counter >> 8) & 0xFF);
        node_ble_notify_sensor(&dpkt);
        demo_counter++;
    }
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "BLE host reset reason=%d", reason);
}

static void on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    assert(rc == 0);

    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_id_infer_auto rc=%d", rc);
        return;
    }

    uint8_t addr[6];
    ble_hs_id_copy_addr(s_own_addr_type, addr, NULL);
    ESP_LOGI(TAG, "BLE addr %02X:%02X:%02X:%02X:%02X:%02X",
             addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);

    start_advertising();
}

static void ble_host_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "BLE host task started");
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t node_ble_init(void)
{
    nimble_port_init();

    ble_hs_cfg.reset_cb  = on_reset;
    ble_hs_cfg.sync_cb   = on_sync;
    ble_hs_cfg.gatts_register_cb = NULL;
    ble_hs_cfg.store_status_cb   = ble_store_util_status_rr;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    int rc = ble_gatts_count_cfg(s_gatt_defs);
    if (rc != 0) { ESP_LOGE(TAG, "gatts_count_cfg rc=%d", rc); return ESP_FAIL; }

    rc = ble_gatts_add_svcs(s_gatt_defs);
    if (rc != 0) { ESP_LOGE(TAG, "gatts_add_svcs rc=%d", rc); return ESP_FAIL; }

    rc = ble_svc_gap_device_name_set(FRISTACK_BLE_DEVICE_NAME);
    if (rc != 0) { ESP_LOGE(TAG, "device_name_set rc=%d", rc); return ESP_FAIL; }

    nimble_port_freertos_init(ble_host_task);

    xTaskCreate(notify_task, "ble_notify", 3072, NULL, 4, NULL);

    ESP_LOGI(TAG, "NimBLE peripheral init done");
    return ESP_OK;
}

bool node_ble_is_connected(void)
{
    return s_conn_handle != BLE_HS_CONN_HANDLE_NONE;
}

void node_ble_notify_sensor(const ble_sensor_pkt_t *pkt)
{
    if (!pkt || s_conn_handle == BLE_HS_CONN_HANDLE_NONE) return;

    struct os_mbuf *om = ble_hs_mbuf_from_flat(pkt, sizeof(*pkt));
    if (!om) return;

    int rc = ble_gatts_notify_custom(s_conn_handle, s_sensor_handle, om);
    if (rc != 0 && rc != BLE_HS_ENOTCONN) {
        ESP_LOGW(TAG, "sensor notify rc=%d", rc);
    }
}

void node_ble_notify_status(const ble_status_pkt_t *pkt)
{
    if (!pkt || s_conn_handle == BLE_HS_CONN_HANDLE_NONE) return;

    struct os_mbuf *om = ble_hs_mbuf_from_flat(pkt, sizeof(*pkt));
    if (!om) return;

    int rc = ble_gatts_notify_custom(s_conn_handle, s_status_handle, om);
    if (rc != 0 && rc != BLE_HS_ENOTCONN) {
        ESP_LOGW(TAG, "status notify rc=%d", rc);
    }
}

void    node_ble_set_notify_rate(uint8_t seconds) { s_notify_rate_s = seconds ? seconds : 1; }
uint8_t node_ble_get_notify_rate(void)             { return s_notify_rate_s; }
