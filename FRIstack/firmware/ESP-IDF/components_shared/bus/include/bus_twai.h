#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BUS_TWAI_MODE_NORMAL = 0,
    BUS_TWAI_MODE_LISTEN_ONLY,
    BUS_TWAI_MODE_NO_ACK,
} bus_twai_mode_t;

typedef struct {
    int gpio_tx;
    int gpio_rx;

    int bitrate;              // e.g. 500000
    bus_twai_mode_t mode;

    int tx_queue_len;         // internal driver queue len
    int rx_queue_len;         // our FreeRTOS rx queue len

    bool accept_all;          // if true, accept all IDs
} bus_twai_config_t;

typedef struct {
    uint32_t id;              // CAN identifier (11 or 29 bit)
    bool     extd;            // extended frame (29-bit)
    bool     rtr;             // remote request
    uint8_t  dlc;
    uint8_t  data[8];
} bus_twai_frame_t;

typedef struct {
    uint32_t tx_ok;
    uint32_t tx_fail;
    uint32_t rx_ok;
    uint32_t rx_drop;
    uint32_t bus_off;
    uint32_t err_passive;
    uint32_t err_warn;
} bus_twai_stats_t;

esp_err_t bus_twai_init(const bus_twai_config_t *cfg);
esp_err_t bus_twai_deinit(void);

esp_err_t bus_twai_send(uint32_t id, bool extd, const uint8_t *data, uint8_t len, TickType_t timeout);
esp_err_t bus_twai_recv(bus_twai_frame_t *out, TickType_t timeout);

bool      bus_twai_is_ready(void);
void      bus_twai_get_stats(bus_twai_stats_t *out);
esp_err_t bus_twai_recover_if_needed(void);

uint32_t  bus_twai_get_bitrate(void);
esp_err_t bus_twai_set_bitrate(uint32_t bitrate);

#ifdef __cplusplus
}
#endif