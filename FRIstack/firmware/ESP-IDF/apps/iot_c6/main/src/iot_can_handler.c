#include "iot_can_handler.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"

#include "bus_twai.h"
#include "proto_frame.h"
#include "proto_ids.h"
#include "proto_crc.h"
#include "board_id.h"
#include "iot_ble.h"
#include "iot_sd_buf.h"
#include "iot_spi_ctrl.h"

static const char *TAG = "iot_can";

static uint8_t       s_seq      = 0;

/* set by SILENCE, cleared by RESUME — suppresses periodic CAN output */
static volatile bool s_silenced = false;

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

static void can_send(uint8_t prio, uint8_t msg_type, const proto_frame8_t *f)
{
    uint32_t id  = proto_can_id(prio, msg_type);
    esp_err_t err = bus_twai_send(id, false, (const uint8_t *)f, sizeof(*f),
                                  pdMS_TO_TICKS(50));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "TX fail type=0x%02X: %s", msg_type, esp_err_to_name(err));
    }
}

static void handle_announce_req(const proto_frame8_t *req)
{
    uint32_t bid = board_id_get();
    proto_frame8_t f = make_frame(NODE_IOT_C6, NODE_CORE_S3, 0,
                                   (uint8_t)BOARD_IOT_C6,
                                   (uint8_t)(bid & 0xFF));
    can_send(PRIO_RSP, MSG_ANNOUNCE, &f);
    ESP_LOGI(TAG, "ANNOUNCE_REQ from CORE — sent ANNOUNCE (board_type=%u bid_low=0x%02X)",
             (unsigned)BOARD_IOT_C6, (uint8_t)(bid & 0xFF));
}

static void handle_heartbeat(const proto_frame8_t *hb)
{
    if (s_silenced) {
        ESP_LOGD(TAG, "HB while silenced — skip PONG");
        return;
    }
    proto_frame8_t f = make_frame(NODE_IOT_C6, NODE_CORE_S3, PF_ACK, hb->p0, hb->p1);
    can_send(PRIO_RSP, MSG_PONG, &f);
    ESP_LOGI(TAG, "HB from CORE seq=%u — PONG sent", hb->seq);
}

static void handle_node_fwd(const proto_frame8_t *f)
{
    esp_err_t err = iot_ble_send_cmd(f->p0, f->p1, 0);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "NODE_FWD: cmd=0x%02X param=0x%02X forwarded via BLE", f->p0, f->p1);
    } else {
        ESP_LOGW(TAG, "NODE_FWD: BLE not connected or cmd failed (cmd=0x%02X): %s",
                 f->p0, esp_err_to_name(err));
    }
}

static void handle_silence(const proto_frame8_t *f)
{
    (void)f;
    s_silenced = true;
    ESP_LOGI(TAG, "SILENCE");
}

static void handle_resume(const proto_frame8_t *f)
{
    (void)f;
    s_silenced = false;
    ESP_LOGI(TAG, "RESUME");
}

static void handle_sd_grant(const proto_frame8_t *f)
{
    (void)f;
    ESP_LOGI(TAG, "SD token GRANTED by CORE");
    iot_sd_buf_signal_grant();
}

static void handle_sd_deny(const proto_frame8_t *f)
{
    ESP_LOGW(TAG, "SD token DENIED by CORE (holder=node %u)", f->p0);
    iot_sd_buf_signal_deny();
}

static void handle_usb_sel(const proto_frame8_t *cmd)
{
    const char *path = (cmd->p0 == 0) ? "CORE" : "HD (this board)";
    ESP_LOGI(TAG, "USB_SEL from CORE: path=%s", path);
    printf("[CAN] CORE switched USB -> %s\n", path);
}

static void handle_spi_grant(const proto_frame8_t *f)
{
    (void)f;
    ESP_LOGI(TAG, "SPI bus GRANTED by CORE");
    iot_spi_ctrl_signal_grant();
}

static void handle_spi_deny(const proto_frame8_t *f)
{
    ESP_LOGW(TAG, "SPI bus DENIED by CORE (owner=%u)", f->p0);
    iot_spi_ctrl_signal_deny();
}

static void handle_spi_evict(const proto_frame8_t *f)
{
    (void)f;
    ESP_LOGW(TAG, "SPI EVICT from CORE — releasing bus");
    iot_spi_ctrl_evict();
}

static void handle_spi_status_rsp(const proto_frame8_t *f)
{
    static const char *owner_str[] = {"NONE", "CORE", "IOT", "EXT"};
    printf("[SPI] owner=%s holder_node=%u\n",
           f->p0 < 4 ? owner_str[f->p0] : "?", f->p1);
}

static void handle_can_speed(const proto_frame8_t *f)
{
    uint32_t kbits   = (uint32_t)f->p0 | ((uint32_t)f->p1 << 8);
    uint32_t bitrate = kbits * 1000;

    ESP_LOGI(TAG, "CMD_CAN_SPEED: switching to %u kbit/s", (unsigned)kbits);
    printf("[CAN] Speed change commanded by CORE: %u kbit/s\n", (unsigned)kbits);

    esp_err_t err = bus_twai_set_bitrate(bitrate);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "bus_twai_set_bitrate(%u) failed: %s",
                 (unsigned)bitrate, esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "IOT now at %u kbit/s", (unsigned)kbits);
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

        if (rx.extd || rx.rtr || rx.dlc != 8) continue;

        proto_frame8_t f;
        memcpy(&f, rx.data, sizeof(f));

        uint8_t calc = proto_crc8((const uint8_t *)&f, 7);
        if (calc != f.crc8) {
            ESP_LOGW(TAG, "Bad CRC id=0x%03X", (unsigned)rx.id);
            continue;
        }

        /* Ignore frames not addressed to us (except broadcasts) */
        if (f.dst != NODE_IOT_C6 && f.dst != NODE_BROADCAST) continue;

        uint8_t mt = proto_msg_type((uint16_t)rx.id);
        switch (mt) {
            case MSG_ANNOUNCE_REQ:  handle_announce_req(&f); break;
            case MSG_HEARTBEAT:     handle_heartbeat(&f);    break;
            case MSG_CMD_USB_SEL:   handle_usb_sel(&f);      break;
            case MSG_CMD_NODE_FWD:  handle_node_fwd(&f);     break;
            case MSG_CMD_SILENCE:   handle_silence(&f);      break;
            case MSG_CMD_RESUME:    handle_resume(&f);       break;
            case MSG_RSP_SD_GRANT:  handle_sd_grant(&f);          break;
            case MSG_RSP_SD_DENY:   handle_sd_deny(&f);           break;
            case MSG_RSP_SPI_GRANT: handle_spi_grant(&f);         break;
            case MSG_RSP_SPI_DENY:  handle_spi_deny(&f);          break;
            case MSG_CMD_SPI_EVICT:   handle_spi_evict(&f);       break;
            case MSG_RSP_SPI_STATUS:  handle_spi_status_rsp(&f);  break;
            case MSG_CMD_CAN_SPEED:   handle_can_speed(&f);       break;
            default:
                ESP_LOGD(TAG, "Unhandled type=0x%02X from=%u", mt, f.src);
                break;
        }

        bus_twai_recover_if_needed();
    }
}

esp_err_t iot_can_handler_init(void)
{
    BaseType_t ok = xTaskCreate(rx_task, "iot_can_rx", 4096, NULL, 5, NULL);
    if (ok != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "IOT CAN handler started");

    /* Announce ourselves on the bus at boot */
    uint32_t bid = board_id_get();
    proto_frame8_t f = make_frame(NODE_IOT_C6, NODE_BROADCAST, 0,
                                   (uint8_t)BOARD_IOT_C6,
                                   (uint8_t)(bid & 0xFF));
    can_send(PRIO_TEL, MSG_ANNOUNCE, &f);
    ESP_LOGI(TAG, "Boot ANNOUNCE sent (board_type=%u bid_low=0x%02X)",
             (unsigned)BOARD_IOT_C6, (uint8_t)(bid & 0xFF));

    return ESP_OK;
}

esp_err_t iot_can_send_usb_release(void)
{
    proto_frame8_t f = make_frame(NODE_IOT_C6, NODE_CORE_S3, 0, 0, 0);
    can_send(PRIO_CMD, MSG_CMD_USB_REL, &f);
    ESP_LOGI(TAG, "USB_REL sent to CORE");
    return ESP_OK;
}

esp_err_t iot_can_send_usb_request(void)
{
    proto_frame8_t f = make_frame(NODE_IOT_C6, NODE_CORE_S3, 0, 0, 0);
    can_send(PRIO_CMD, MSG_CMD_USB_REQ, &f);
    ESP_LOGI(TAG, "USB_REQ sent to CORE");
    return ESP_OK;
}

esp_err_t iot_can_send_reset(uint8_t target_node)
{
    proto_frame8_t f = make_frame(NODE_IOT_C6, target_node, 0, target_node, 0);
    can_send(PRIO_CMD, MSG_CMD_RESET, &f);
    ESP_LOGI(TAG, "RESET sent to node=%u", target_node);
    return ESP_OK;
}

esp_err_t iot_can_send_sd_req(void)
{
    proto_frame8_t f = make_frame(NODE_IOT_C6, NODE_CORE_S3, 0, 0, 0);
    can_send(PRIO_CMD, MSG_CMD_SD_GRANT_REQ, &f);
    ESP_LOGI(TAG, "SD_GRANT_REQ sent to CORE");
    return ESP_OK;
}

esp_err_t iot_can_send_sd_rel(void)
{
    proto_frame8_t f = make_frame(NODE_IOT_C6, NODE_CORE_S3, 0, 0, 0);
    can_send(PRIO_CMD, MSG_CMD_SD_REL, &f);
    ESP_LOGI(TAG, "SD_REL sent to CORE");
    return ESP_OK;
}

esp_err_t iot_can_send_spi_req(void)
{
    proto_frame8_t f = make_frame(NODE_IOT_C6, NODE_CORE_S3, 0, 0, 0);
    can_send(PRIO_CMD, MSG_CMD_SPI_REQ, &f);
    ESP_LOGI(TAG, "SPI_REQ sent to CORE");
    return ESP_OK;
}

esp_err_t iot_can_send_spi_rel(void)
{
    proto_frame8_t f = make_frame(NODE_IOT_C6, NODE_CORE_S3, 0, 0, 0);
    can_send(PRIO_CMD, MSG_CMD_SPI_REL, &f);
    ESP_LOGI(TAG, "SPI_REL sent to CORE");
    return ESP_OK;
}

esp_err_t iot_can_send_spi_status_req(void)
{
    proto_frame8_t f = make_frame(NODE_IOT_C6, NODE_CORE_S3, 0, 0, 0);
    can_send(PRIO_CMD, MSG_CMD_SPI_STATUS, &f);
    ESP_LOGI(TAG, "SPI_STATUS_REQ sent to CORE");
    return ESP_OK;
}

bool iot_can_handler_is_silenced(void)
{
    return s_silenced;
}
