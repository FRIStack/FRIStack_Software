#include "core_can_router.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"

#include "bus_twai.h"
#include "proto_frame.h"
#include "proto_crc.h"
#include "core_usb_mux.h"
#include "core_sd_store.h"
#include "core_sd_arbiter.h"
#include "core_spi_arb.h"

static const char *TAG = "can_router";

/* Sequence counter shared by heartbeat and announce frames */
static uint8_t s_seq = 0;

/* Bridge output queue (set by core_can_router_init, may be NULL) */
static QueueHandle_t s_bridge_rxq = NULL;

/* NODE monitor: prints NODE heartbeat + sensor frames when true */
static volatile bool s_node_mon = false;

/* CAN bus monitor: prints every validated incoming frame when true */
static volatile bool s_can_mon = false;

/* Heartbeat pause: set by 'bridge quiet', cleared by 'bridge resume'.
 * The heartbeat_task still runs its 1-second sleep; it just skips the TX. */
static volatile bool s_hb_paused = false;

/* IOT boot wait semaphore — given by handle_announce() on IOT's ANNOUNCE */
static SemaphoreHandle_t s_iot_boot_sem  = NULL;
static volatile bool     s_wait_iot_boot = false;

/* Connected boards table */
static connected_board_t s_boards[CONNECTED_BOARDS_MAX];
static SemaphoreHandle_t s_boards_mutex = NULL;

static proto_frame8_t make_frame(uint8_t src, uint8_t dst,
                                  uint8_t flags, uint8_t p0, uint8_t p1)
{
    proto_frame8_t f = {0};
    f.v     = PROTO_VERSION;
    f.src   = src;
    f.dst   = dst;
    f.seq   = s_seq++;
    f.flags = flags;
    f.p0    = p0;
    f.p1    = p1;
    f.crc8  = proto_crc8((const uint8_t *)&f, 7);
    return f;
}

static void can_send_frame(uint8_t prio, uint8_t msg_type, const proto_frame8_t *f)
{
    uint32_t id = proto_can_id(prio, msg_type);
    esp_err_t err = bus_twai_send(id, false, (const uint8_t *)f, sizeof(*f),
                                  pdMS_TO_TICKS(50));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "TX fail type=0x%02X err=%s", msg_type, esp_err_to_name(err));
    }
}

static void handle_announce(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    board_type_t btype = (board_type_t)f->p0;
    uint8_t      bid   = f->p1;

    ESP_LOGI(TAG, "ANNOUNCE: node=%u board_type=%u board_id_low=0x%02X",
             f->src, (unsigned)btype, bid);

    if (xSemaphoreTake(s_boards_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        /* Update existing entry or add new one */
        bool found = false;
        for (int i = 0; i < CONNECTED_BOARDS_MAX; i++) {
            if (s_boards[i].valid && s_boards[i].node_id == f->src) {
                s_boards[i].board_type    = btype;
                s_boards[i].board_id_low  = bid;
                found = true;
                break;
            }
        }
        if (!found) {
            for (int i = 0; i < CONNECTED_BOARDS_MAX; i++) {
                if (!s_boards[i].valid) {
                    s_boards[i].valid        = true;
                    s_boards[i].node_id      = f->src;
                    s_boards[i].board_type   = btype;
                    s_boards[i].board_id_low = bid;
                    break;
                }
            }
        }
        xSemaphoreGive(s_boards_mutex);
    }

    /* unblock 'iot reset --wait' if it's waiting */
    if (s_wait_iot_boot && f->src == NODE_IOT_C6) {
        s_wait_iot_boot = false;
        xSemaphoreGive(s_iot_boot_sem);
    }
}

static void handle_usb_rel(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    ESP_LOGI(TAG, "USB_REL from node=%u — switching USB back to CORE", f->src);
    usb_mux_set(USB_PATH_CORE);

    proto_frame8_t rsp = make_frame(NODE_CORE_S3, f->src, PF_ACK,
                                     (uint8_t)USB_PATH_CORE, 0);
    can_send_frame(PRIO_RSP, MSG_RSP_USB_SEL, &rsp);
}

static void handle_usb_req(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    ESP_LOGI(TAG, "USB_REQ from node=%u — switching USB to HD/IOT", f->src);
    usb_mux_set(USB_PATH_HD);

    proto_frame8_t rsp = make_frame(NODE_CORE_S3, f->src, PF_ACK,
                                     (uint8_t)USB_PATH_HD, 0);
    can_send_frame(PRIO_RSP, MSG_RSP_USB_SEL, &rsp);
}

static void handle_reset(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    if (f->dst != NODE_CORE_S3) return;
    ESP_LOGW(TAG, "RESET requested by node=%u — rebooting in 100 ms", f->src);
    proto_frame8_t rsp = make_frame(NODE_CORE_S3, f->src, PF_ACK, 0, 0);
    can_send_frame(PRIO_RSP, MSG_PONG, &rsp);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
}

static void handle_pong(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    if (f->dst != NODE_CORE_S3) return;
    if (!(f->flags & PF_ACK)) return;
    ESP_LOGI(TAG, "PONG from=%u seq=%u p0=0x%02X p1=0x%02X",
             f->src, f->seq, f->p0, f->p1);
}

static void handle_node_hb(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    int8_t  rssi      = (int8_t)f->p0;
    uint8_t uptime_lo = f->p1;
    ESP_LOGD(TAG, "NODE_HB via IOT: rssi=%d dBm uptime_lo=%u", (int)rssi, uptime_lo);
    if (s_node_mon) {
        printf("[NODE hb] rssi=%ddBm  uptime~%us\n", (int)rssi, (unsigned)uptime_lo);
        fflush(stdout);
    }
}

static void handle_sd_grant_req(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    (void)rx;
    if (!core_sd_store_is_mounted()) {
        ESP_LOGW(TAG, "SD_GRANT_REQ from node=%u: SD not mounted — DENY", f->src);
        proto_frame8_t rsp = make_frame(NODE_CORE_S3, f->src, 0, 0, 0);
        can_send_frame(PRIO_RSP, MSG_RSP_SD_DENY, &rsp);
        return;
    }

    esp_err_t err = core_sd_arbiter_acquire(f->src);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "SD_GRANT_REQ from node=%u: GRANT", f->src);
        proto_frame8_t rsp = make_frame(NODE_CORE_S3, f->src, 0, 0, 0);
        can_send_frame(PRIO_RSP, MSG_RSP_SD_GRANT, &rsp);
    } else {
        ESP_LOGW(TAG, "SD_GRANT_REQ from node=%u: DENY (holder=%u)", f->src,
                 core_sd_arbiter_get_holder());
        proto_frame8_t rsp = make_frame(NODE_CORE_S3, f->src, 0,
                                         core_sd_arbiter_get_holder(), 0);
        can_send_frame(PRIO_RSP, MSG_RSP_SD_DENY, &rsp);
    }
}

static void handle_sd_rel(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    (void)rx;
    esp_err_t err = core_sd_arbiter_release(f->src);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "SD_REL from node=%u: token released", f->src);
    } else {
        ESP_LOGW(TAG, "SD_REL from node=%u: not current holder — ignored", f->src);
    }
}

static void handle_spi_req(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    (void)rx;
    core_spi_arb_handle_req(f->src);
}

static void handle_spi_rel(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    (void)rx;
    core_spi_arb_handle_rel(f->src);
}

static void handle_spi_status(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    (void)rx;
    core_spi_arb_handle_status_req(f->src);
}

static void handle_node_data(const bus_twai_frame_t *rx, const proto_frame8_t *f)
{
    if (!(f->flags & PF_SRC_BLE)) return;  /* only care about BLE-sourced data */
    ESP_LOGD(TAG, "NODE sensor via IOT: type=0x%02X val=0x%02X", f->p0, f->p1);
    if (s_node_mon) {
        printf("[NODE sensor] type=0x%02X  val=0x%02X\n", f->p0, f->p1);
        fflush(stdout);
    }

    /* If IOT holds the SD token, write directly to the IOT log file. */
    if ((f->flags & PF_LOG_SD) &&
        core_sd_store_is_mounted() &&
        core_sd_arbiter_get_holder() == f->src)
    {
        uint32_t ts_ms = (uint32_t)(esp_timer_get_time() / 1000);
        core_sd_store_write_iot_record(ts_ms, f->p0, 0, f->p1);
    }
}

static void rx_task(void *arg)
{
    (void)arg;
    bus_twai_frame_t rx;

    while (1) {
        if (bus_twai_recv(&rx, pdMS_TO_TICKS(1000)) != ESP_OK) {
            bus_twai_recover_if_needed();
            continue;
        }

        /* Only handle standard 8-byte data frames */
        if (rx.extd || rx.rtr || rx.dlc != 8) continue;

        proto_frame8_t f;
        memcpy(&f, rx.data, sizeof(f));

        /* CRC check */
        uint8_t calc = proto_crc8((const uint8_t *)&f, 7);
        if (calc != f.crc8) {
            ESP_LOGW(TAG, "RX bad CRC id=0x%03X (got=0x%02X calc=0x%02X)",
                     (unsigned)rx.id, f.crc8, calc);
            continue;
        }

        /* CAN monitor — print all validated frames */
        uint8_t mt = proto_msg_type((uint16_t)rx.id);
        if (s_can_mon) {
            printf("[CAN] id=0x%03X type=0x%02X src=%u dst=%u seq=%u "
                   "flags=0x%02X p0=0x%02X p1=0x%02X\n",
                   (unsigned)rx.id, mt, f.src, f.dst, f.seq,
                   f.flags, f.p0, f.p1);
            fflush(stdout);
        }

        switch (mt) {
            case MSG_ANNOUNCE:          handle_announce(&rx, &f);      break;
            case MSG_CMD_USB_REL:       handle_usb_rel(&rx, &f);       break;
            case MSG_CMD_USB_REQ:       handle_usb_req(&rx, &f);       break;
            case MSG_CMD_RESET:         handle_reset(&rx, &f);         break;
            case MSG_PONG:              handle_pong(&rx, &f);          break;
            case MSG_RSP_NODE_HB:       handle_node_hb(&rx, &f);       break;
            case MSG_DATA_RAW:          handle_node_data(&rx, &f);     break;
            case MSG_CMD_SD_GRANT_REQ:  handle_sd_grant_req(&rx, &f);  break;
            case MSG_CMD_SD_REL:        handle_sd_rel(&rx, &f);        break;
            case MSG_CMD_SPI_REQ:       handle_spi_req(&rx, &f);       break;
            case MSG_CMD_SPI_REL:       handle_spi_rel(&rx, &f);       break;
            case MSG_CMD_SPI_STATUS:    handle_spi_status(&rx, &f);    break;
            default:
                ESP_LOGD(TAG, "RX unhandled type=0x%02X from=%u", mt, f.src);
                break;
        }

        /* buffer to SD; skip frames IOT already wrote directly to iot log */
        if (core_sd_store_is_mounted()) {
            sd_log_mode_t lm = core_sd_store_get_log_mode();
            bool should_log = (lm == SD_LOG_MODE_ALL) ||
                              (lm == SD_LOG_MODE_TAGGED && (f.flags & PF_LOG_SD));

            /* Skip ring buffer for IOT-flush frames already written to iot file */
            bool iot_flush = (mt == MSG_DATA_RAW) &&
                             (f.flags & PF_SRC_BLE) &&
                             (f.flags & PF_LOG_SD)  &&
                             (core_sd_arbiter_get_holder() == f.src);

            if (should_log && !iot_flush) {
                sd_log_record_t rec = {
                    .timestamp_ms = (uint32_t)(esp_timer_get_time() / 1000),
                    .node_id      = f.src,
                    .flags        = f.flags,
                    .p0           = f.p0,
                    .p1           = f.p1,
                };
                core_sd_store_enqueue(&rec);
            }
        }

        /* Forward to UART bridge unless flagged */
        if (s_bridge_rxq && !(f.flags & PF_NO_FWD)) {
            xQueueSend(s_bridge_rxq, &rx, 0);
        }

        bus_twai_recover_if_needed();
    }
}

static void heartbeat_task(void *arg)
{
    (void)arg;
    while (1) {
        if (!s_hb_paused) {
            core_can_router_send_heartbeat();
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

esp_err_t core_can_router_init(QueueHandle_t bridge_rxq)
{
    s_bridge_rxq = bridge_rxq;

    s_boards_mutex = xSemaphoreCreateMutex();
    if (!s_boards_mutex) return ESP_ERR_NO_MEM;

    /* semaphore for wait_iot_boot() */
    s_iot_boot_sem = xSemaphoreCreateBinary();
    if (!s_iot_boot_sem) return ESP_ERR_NO_MEM;

    memset(s_boards, 0, sizeof(s_boards));

    BaseType_t ok;
    ok = xTaskCreate(rx_task, "can_rx", 4096, NULL, 5, NULL);
    if (ok != pdPASS) return ESP_ERR_NO_MEM;

    ok = xTaskCreate(heartbeat_task, "can_hb", 4096, NULL, 4, NULL);
    if (ok != pdPASS) return ESP_ERR_NO_MEM;

    ESP_LOGI(TAG, "CAN router started");
    return ESP_OK;
}

esp_err_t core_can_router_send_announce_req(void)
{
    /* Clear table so stale entries don't linger */
    if (xSemaphoreTake(s_boards_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        memset(s_boards, 0, sizeof(s_boards));
        xSemaphoreGive(s_boards_mutex);
    }

    proto_frame8_t f = make_frame(NODE_CORE_S3, NODE_BROADCAST, 0, 0, 0);
    can_send_frame(PRIO_CMD, MSG_ANNOUNCE_REQ, &f);
    ESP_LOGI(TAG, "ANNOUNCE_REQ sent (broadcast)");
    return ESP_OK;
}

uint8_t core_can_router_get_connected(connected_board_t *out, uint8_t max)
{
    if (!out || max == 0) return 0;
    uint8_t count = 0;

    if (xSemaphoreTake(s_boards_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        for (int i = 0; i < CONNECTED_BOARDS_MAX && count < max; i++) {
            if (s_boards[i].valid) {
                out[count++] = s_boards[i];
            }
        }
        xSemaphoreGive(s_boards_mutex);
    }
    return count;
}

esp_err_t core_can_router_send_heartbeat(void)
{
    proto_frame8_t f = make_frame(NODE_CORE_S3, NODE_BROADCAST,
                                   PF_ACK_REQ, 0xA5, s_seq);
    can_send_frame(PRIO_TEL, MSG_HEARTBEAT, &f);
    ESP_LOGD(TAG, "TX HB seq=%u", f.seq);
    return ESP_OK;
}

esp_err_t core_can_router_send_node_cmd(uint8_t cmd, uint8_t param0)
{
    proto_frame8_t f = make_frame(NODE_CORE_S3, NODE_IOT_C6, 0, cmd, param0);
    can_send_frame(PRIO_CMD, MSG_CMD_NODE_FWD, &f);
    ESP_LOGI(TAG, "NODE cmd -> IOT: cmd=0x%02X param0=0x%02X", cmd, param0);
    return ESP_OK;
}

void core_can_router_set_node_mon(bool on)
{
    s_node_mon = on;
    ESP_LOGI(TAG, "NODE monitor %s", on ? "ON" : "OFF");
}

bool core_can_router_get_node_mon(void)
{
    return s_node_mon;
}

void core_can_router_set_can_mon(bool on)
{
    s_can_mon = on;
    ESP_LOGI(TAG, "CAN monitor %s", on ? "ON" : "OFF");
}

bool core_can_router_get_can_mon(void)
{
    return s_can_mon;
}

esp_err_t core_can_router_wait_iot_boot(uint32_t timeout_ms)
{
    xSemaphoreTake(s_iot_boot_sem, 0);   /* drain stale token */
    s_wait_iot_boot = true;
    bool got = (xSemaphoreTake(s_iot_boot_sem, pdMS_TO_TICKS(timeout_ms)) == pdTRUE);
    s_wait_iot_boot = false;

    return got ? ESP_OK : ESP_ERR_TIMEOUT;
}

void core_can_router_set_hb_pause(bool pause)
{
    s_hb_paused = pause;
    ESP_LOGI(TAG, "Heartbeat %s", pause ? "PAUSED" : "RESUMED");
}

bool core_can_router_get_hb_pause(void)
{
    return s_hb_paused;
}

esp_err_t core_can_router_send_silence(bool silence)
{
    proto_frame8_t f = make_frame(NODE_CORE_S3, NODE_BROADCAST, 0, 0, 0);
    uint8_t msg_type  = silence ? MSG_CMD_SILENCE : MSG_CMD_RESUME;
    can_send_frame(PRIO_CMD, msg_type, &f);
    ESP_LOGI(TAG, "Sent %s to all nodes", silence ? "SILENCE" : "RESUME");
    return ESP_OK;
}

esp_err_t core_can_router_send_spi_evict(uint8_t target_node)
{
    proto_frame8_t f = make_frame(NODE_CORE_S3, target_node, 0, 0, 0);
    can_send_frame(PRIO_CMD, MSG_CMD_SPI_EVICT, &f);
    ESP_LOGI(TAG, "SPI_EVICT -> node=%u", target_node);
    return ESP_OK;
}

esp_err_t core_can_router_send_spi_grant(uint8_t target_node)
{
    proto_frame8_t f = make_frame(NODE_CORE_S3, target_node, 0, 0, 0);
    can_send_frame(PRIO_RSP, MSG_RSP_SPI_GRANT, &f);
    ESP_LOGI(TAG, "SPI_GRANT -> node=%u", target_node);
    return ESP_OK;
}

esp_err_t core_can_router_send_spi_deny(uint8_t target_node,
                                         spi_owner_t current_owner,
                                         uint8_t     holder_node)
{
    proto_frame8_t f = make_frame(NODE_CORE_S3, target_node, 0,
                                   (uint8_t)current_owner, holder_node);
    can_send_frame(PRIO_RSP, MSG_RSP_SPI_DENY, &f);
    ESP_LOGW(TAG, "SPI_DENY -> node=%u (owner=%u holder=%u)",
             target_node, (unsigned)current_owner, holder_node);
    return ESP_OK;
}

esp_err_t core_can_router_send_spi_status(uint8_t target_node,
                                           spi_owner_t owner,
                                           uint8_t     holder_node)
{
    proto_frame8_t f = make_frame(NODE_CORE_S3, target_node, 0,
                                   (uint8_t)owner, holder_node);
    can_send_frame(PRIO_RSP, MSG_RSP_SPI_STATUS, &f);
    ESP_LOGD(TAG, "SPI_STATUS -> node=%u (owner=%u holder=%u)",
             target_node, (unsigned)owner, holder_node);
    return ESP_OK;
}
