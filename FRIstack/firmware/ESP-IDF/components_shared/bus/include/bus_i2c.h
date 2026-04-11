#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "driver/i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    i2c_port_t port;
    int        gpio_sda;
    int        gpio_scl;
    uint32_t   clock_hz;   /* e.g. 100000 or 400000 */
    bool       pullup_en;  /* enable ESP32 internal pull-ups (leave false if external resistors fitted) */
} bus_i2c_config_t;

esp_err_t bus_i2c_init(const bus_i2c_config_t *cfg);
esp_err_t bus_i2c_deinit(void);
bool      bus_i2c_is_ready(void);

/* Raw write / read. */
esp_err_t bus_i2c_write(uint8_t addr, const uint8_t *buf, size_t len,
                         TickType_t timeout);
esp_err_t bus_i2c_read(uint8_t addr, uint8_t *buf, size_t len,
                        TickType_t timeout);

/*
 * Write-then-read in a single transaction (repeated START).
 * Covers the most common sensor pattern: send register address, read data.
 */
esp_err_t bus_i2c_write_read(uint8_t addr,
                              const uint8_t *tx, size_t tx_len,
                              uint8_t *rx,       size_t rx_len,
                              TickType_t timeout);

/* Shorthand for single-register sensor access (register + optional data). */
esp_err_t bus_i2c_reg_read(uint8_t addr, uint8_t reg,
                             uint8_t *buf, size_t len, TickType_t timeout);
/* len must be <= 31 to keep the combined [reg|data] buffer on the stack. */
esp_err_t bus_i2c_reg_write(uint8_t addr, uint8_t reg,
                              const uint8_t *buf, size_t len, TickType_t timeout);

/* Returns ESP_OK if a device ACKs at `addr`, ESP_ERR_NOT_FOUND otherwise. */
esp_err_t bus_i2c_probe(uint8_t addr);

#ifdef __cplusplus
}
#endif
