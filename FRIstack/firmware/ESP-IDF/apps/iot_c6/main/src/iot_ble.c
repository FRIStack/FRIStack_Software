#include "iot_ble.h"

#include <string.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "nvs_flash.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"

#include "esp_timer.h"
#include "bus_twai.h"
#include "proto_frame.h"
#include "proto_crc.h"
#include "iot_sd_buf.h"

static const char *TAG = "iot_ble";

static uint16_t s_conn_handle     = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_status_handle   = 0;
static uint16_t s_sensor_handle   = 0;
static uint16_t s_cmd_handle      = 0;
static uint16_t s_status_cccd     = 0;
static uint16_t s_sensor_cccd     = 0;
static uint8_t  s_own_addr_type;
static uint8_t  s_peer_addr[6];
static uint8_t  s_peer_addr_type;

/* Discovery phase tracking */
typedef enum {
    DISC_IDLE = 0,
    DISC_SVC,
    DISC_CHR,
    DISC_CCCD_STATUS,
    DISC_CCCD_SENSOR,
    DISC_DONE,
} disc_phase_t;

static disc_phase_t s_disc_phase = DISC_IDLE;
static uint16_t     s_svc_start  = 0;
static uint16_t     s_svc_end    = 0;

static uint8_t s_seq = 0;  /* CAN sequence counter */

/* Forward generic sensor data as MSG_DATA_RAW | PF_SRC_BLE */
static void forward_to_can(uint8_t p0, uint8_t p1, uint8_t extra_flags)
{
    proto_frame8_t f = {0};
    f.v     = PROTO_VERSION;
    f.src   = NODE_IOT_C6;
    f.dst   = NODE_BROADCAST;
    f.seq   = s_seq++;
    f.flags = PF_SRC_BLE | extra_flags;
    f.p0    = p0;
    f.p1    = p1;
    f.crc8  = proto_crc8((const uint8_t *)&f, 7);

    uint32_t id = proto_can_id(PRIO_TEL, MSG_DATA_RAW);
    esp_err_t err = bus_twai_send(id, false, (const uint8_t *)&f, sizeof(f),
                                  pdMS_TO_TICKS(50));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "CAN sensor fwd fail: %s", esp_err_to_name(err));
    }
}

/* Forward NODE status heartbeat as MSG_RSP_NODE_HB to CORE */
static void forward_node_hb(int8_t rssi, uint8_t uptime_low)
{
    proto_frame8_t f = {0};
    f.v     = PROTO_VERSION;
    f.src   = NODE_IOT_C6;
    f.dst   = NODE_CORE_S3;
    f.seq   = s_seq++;
    f.flags = PF_SRC_BLE;
    f.p0    = (uint8_t)rssi;   /* int8 cast to uint8 — CORE casts back */
    f.p1    = uptime_low;
    f.crc8  = proto_crc8((const uint8_t *)&f, 7);

    uint32_t id = proto_can_id(PRIO_TEL, MSG_RSP_NODE_HB);
    esp_err_t err = bus_twai_send(id, false, (const uint8_t *)&f, sizeof(f),
                                  pdMS_TO_TICKS(50));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "CAN NODE_HB fwd fail: %s", esp_err_to_name(err));
    }
}

static void start_scan(void);

static int on_cccd_write(uint16_t conn_handle, const struct ble_gatt_error *error,
                          struct ble_gatt_attr *attr, void *arg)
{
    if (error->status != 0) {
        ESP_LOGW(TAG, "CCCD write err=%d", error->status);
        return 0;
    }

    if (s_disc_phase == DISC_CCCD_STATUS) {
        ESP_LOGI(TAG, "subscribed to STATUS notifications");
        /* Now subscribe to SENSOR */
        s_disc_phase = DISC_CCCD_SENSOR;
        uint16_t val = htole16(0x0001);   /* CCCD: enable notifications */
        ble_gattc_write_flat(s_conn_handle, s_sensor_cccd,
                             &val, sizeof(val), on_cccd_write, NULL);
    } else if (s_disc_phase == DISC_CCCD_SENSOR) {
        ESP_LOGI(TAG, "subscribed to SENSOR notifications — discovery done");
        s_disc_phase = DISC_DONE;
    }
    return 0;
}

/* SENSOR CCCD discovery callback — called after STATUS CCCD discovery completes. */
static int on_disc_dsc_sensor(uint16_t conn_handle, const struct ble_gatt_error *error,
                               uint16_t chr_def_handle, const struct ble_gatt_dsc *dsc, void *arg)
{
    (void)arg;
    if (error->status == BLE_HS_EDONE) {
        /* Both CCCDs now known — subscribe to STATUS first */
        if (s_status_cccd != 0) {
            uint16_t val = htole16(0x0001);
            ble_gattc_write_flat(conn_handle, s_status_cccd,
                                 &val, sizeof(val), on_cccd_write, NULL);
        }
        return 0;
    }
    if (error->status != 0 || !dsc) return 0;
    if (ble_uuid_u16(&dsc->uuid.u) == BLE_GATT_DSC_CLT_CFG_UUID16) {
        s_sensor_cccd = dsc->handle;
    }
    return 0;
}

/* STATUS CCCD discovery callback — called first after all characteristics found. */
static int on_disc_dsc_status(uint16_t conn_handle, const struct ble_gatt_error *error,
                               uint16_t chr_def_handle, const struct ble_gatt_dsc *dsc, void *arg)
{
    (void)arg;
    if (error->status == BLE_HS_EDONE) {
        /* STATUS CCCD done — chain to SENSOR CCCD discovery */
        ble_gattc_disc_all_dscs(conn_handle, s_sensor_handle,
                                s_cmd_handle - 1, on_disc_dsc_sensor, NULL);
        return 0;
    }
    if (error->status != 0 || !dsc) return 0;
    if (ble_uuid_u16(&dsc->uuid.u) == BLE_GATT_DSC_CLT_CFG_UUID16) {
        s_status_cccd = dsc->handle;
    }
    return 0;
}

static int on_disc_chr(uint16_t conn_handle, const struct ble_gatt_error *error,
                        const struct ble_gatt_chr *chr, void *arg)
{
    if (error->status == BLE_HS_EDONE) {
        /* All chars discovered — start sequential CCCD discovery then subscribe */
        ESP_LOGI(TAG, "chr discovery done  status=%u  sensor=%u  cmd=%u",
                 s_status_handle, s_sensor_handle, s_cmd_handle);

        s_disc_phase = DISC_CCCD_STATUS;
        /* STATUS CCCD first; on_disc_dsc_status chains to SENSOR, then subscribes */
        ble_gattc_disc_all_dscs(conn_handle, s_status_handle,
                                s_sensor_handle - 1, on_disc_dsc_status, NULL);
        return 0;
    }
    if (error->status != 0 || !chr) return 0;

    uint16_t uuid16 = ble_uuid_u16(&chr->uuid.u);
    if (uuid16 == FRISTACK_CHR_STATUS_UUID) {
        s_status_handle = chr->val_handle;
        ESP_LOGI(TAG, "found STATUS  handle=%u", s_status_handle);
    } else if (uuid16 == FRISTACK_CHR_SENSOR_UUID) {
        s_sensor_handle = chr->val_handle;
        ESP_LOGI(TAG, "found SENSOR  handle=%u", s_sensor_handle);
    } else if (uuid16 == FRISTACK_CHR_CMD_UUID) {
        s_cmd_handle = chr->val_handle;
        ESP_LOGI(TAG, "found CMD     handle=%u", s_cmd_handle);
    }
    return 0;
}

static int on_disc_svc(uint16_t conn_handle, const struct ble_gatt_error *error,
                        const struct ble_gatt_svc *svc, void *arg)
{
    if (error->status == BLE_HS_EDONE) {
        if (s_svc_start == 0) {
            ESP_LOGW(TAG, "FRIStack service not found");
            return 0;
        }
        ESP_LOGI(TAG, "FRIStack service found [%u..%u] — discovering chars",
                 s_svc_start, s_svc_end);
        s_disc_phase = DISC_CHR;
        ble_gattc_disc_all_chrs(conn_handle, s_svc_start, s_svc_end,
                                on_disc_chr, NULL);
        return 0;
    }
    if (error->status != 0 || !svc) return 0;

    s_svc_start = svc->start_handle;
    s_svc_end   = svc->end_handle;
    return 0;
}

static int gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {

        case BLE_GAP_EVENT_DISC: {
            /* Check advertised name */
            struct ble_hs_adv_fields fields;
            if (ble_hs_adv_parse_fields(&fields, event->disc.data,
                                        event->disc.length_data) != 0) break;

            if (!fields.name || fields.name_len == 0) break;
            if (fields.name_len != strlen(FRISTACK_BLE_DEVICE_NAME)) break;
            if (memcmp(fields.name, FRISTACK_BLE_DEVICE_NAME,
                       fields.name_len) != 0) break;

            ESP_LOGI(TAG, "found '%s' — connecting", FRISTACK_BLE_DEVICE_NAME);
            ble_gap_disc_cancel();

            memcpy(s_peer_addr, event->disc.addr.val, 6);
            s_peer_addr_type = event->disc.addr.type;

            ble_addr_t peer_addr = {
                .type = s_peer_addr_type,
            };
            memcpy(peer_addr.val, s_peer_addr, 6);

            ble_gap_connect(s_own_addr_type, &peer_addr,
                            30000, NULL, gap_event_cb, NULL);
            break;
        }

        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0) {
                s_conn_handle = event->connect.conn_handle;
                s_disc_phase  = DISC_SVC;
                ESP_LOGI(TAG, "connected handle=%u — discovering services",
                         s_conn_handle);

                ble_uuid16_t svc_uuid = BLE_UUID16_INIT(FRISTACK_NODE_SVC_UUID);
                ble_gattc_disc_svc_by_uuid(s_conn_handle, &svc_uuid.u,
                                           on_disc_svc, NULL);
            } else {
                ESP_LOGW(TAG, "connect failed status=%d — scanning again",
                         event->connect.status);
                s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
                start_scan();
            }
            break;

        case BLE_GAP_EVENT_DISCONNECT:
            ESP_LOGI(TAG, "disconnected reason=%d — scanning again",
                     event->disconnect.reason);
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            s_disc_phase  = DISC_IDLE;
            s_svc_start   = 0;
            s_status_handle = s_sensor_handle = s_cmd_handle = 0;
            s_status_cccd   = s_sensor_cccd = 0;
            start_scan();
            break;

        case BLE_GAP_EVENT_NOTIFY_RX: {
            uint16_t attr = event->notify_rx.attr_handle;
            uint16_t len  = OS_MBUF_PKTLEN(event->notify_rx.om);

            if (attr == s_status_handle) {
                /* NODE status heartbeat — decode and forward as MSG_RSP_NODE_HB */
                if (len < (uint16_t)sizeof(ble_status_pkt_t)) break;
                ble_status_pkt_t spkt = {0};
                os_mbuf_copydata(event->notify_rx.om, 0, sizeof(spkt), &spkt);
                ESP_LOGD(TAG, "NODE status: uptime=%us rssi=%ddBm rate=%us",
                         (unsigned)spkt.uptime_s, (int)spkt.rssi,
                         (unsigned)spkt.notify_rate_s);
                forward_node_hb(spkt.rssi, (uint8_t)(spkt.uptime_s & 0xFF));

            } else if (attr == s_sensor_handle) {
                /* NODE sensor data — forward as MSG_DATA_RAW | PF_SRC_BLE | PF_LOG_SD */
                if (len < (uint16_t)sizeof(ble_sensor_pkt_t)) break;
                ble_sensor_pkt_t dpkt = {0};
                os_mbuf_copydata(event->notify_rx.om, 0, sizeof(dpkt), &dpkt);
                ESP_LOGD(TAG, "NODE sensor: type=0x%02X ch=%u data[0]=0x%02X",
                         dpkt.sensor_type, dpkt.channel, dpkt.data[0]);
                forward_to_can(dpkt.sensor_type, dpkt.data[0], PF_LOG_SD);
                /* Also buffer for SD flush via CAN arbiter */
                uint32_t ts_ms = (uint32_t)(esp_timer_get_time() / 1000);
                iot_sd_buf_push(ts_ms, dpkt.sensor_type, dpkt.channel, dpkt.data[0]);
            }
            break;
        }

        case BLE_GAP_EVENT_DISC_COMPLETE:
            if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
                ESP_LOGI(TAG, "scan complete — restarting");
                start_scan();
            }
            break;

        default:
            break;
    }
    return 0;
}

static void start_scan(void)
{
    struct ble_gap_disc_params params = {
        .filter_duplicates = 1,
        .passive           = 0,
        .itvl              = 0,
        .window            = 0,
        .filter_policy     = 0,
        .limited           = 0,
    };
    int rc = ble_gap_disc(s_own_addr_type, BLE_HS_FOREVER, &params,
                          gap_event_cb, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ESP_LOGE(TAG, "ble_gap_disc rc=%d", rc);
    } else {
        ESP_LOGI(TAG, "scanning for '%s'...", FRISTACK_BLE_DEVICE_NAME);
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

    start_scan();
}

static void ble_host_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "BLE host task started");
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t iot_ble_init(void)
{
    nimble_port_init();

    ble_hs_cfg.reset_cb        = on_reset;
    ble_hs_cfg.sync_cb         = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    ble_svc_gap_init();

    nimble_port_freertos_init(ble_host_task);

    ESP_LOGI(TAG, "NimBLE central init done");
    return ESP_OK;
}

bool iot_ble_is_connected(void)
{
    return s_conn_handle != BLE_HS_CONN_HANDLE_NONE;
}

esp_err_t iot_ble_send_cmd(uint8_t cmd, uint8_t param0, uint8_t param1)
{
    if (s_cmd_handle == 0 || s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t buf[3] = { cmd, param0, param1 };
    int rc = ble_gattc_write_flat(s_conn_handle, s_cmd_handle,
                                  buf, sizeof(buf), NULL, NULL);
    return (rc == 0) ? ESP_OK : ESP_FAIL;
}
