#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "driver/spi_master.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    spi_host_device_t host;           /* SPI2_HOST or SPI3_HOST */
    int               gpio_mosi;
    int               gpio_miso;
    int               gpio_sck;
    int               max_transfer_sz; /* bytes; 0 = 4096 */
} bus_spi_config_t;

typedef struct {
    int     gpio_cs;
    int     clock_speed_hz;
    uint8_t mode;           /* SPI mode 0-3 */
    int     queue_size;     /* pending transactions; 0 = 4 */
    int     input_delay_ns; /* compensate for MISO propagation; 0 = none */
} bus_spi_dev_config_t;

/* Opaque device handle (wraps spi_device_handle_t). */
typedef spi_device_handle_t bus_spi_dev_t;

/*
 * Initialise the SPI host once; DMA channel chosen automatically.
 * Must be called before bus_spi_add_device() or esp_vfs_fat_sdspi_mount().
 */
esp_err_t         bus_spi_init(const bus_spi_config_t *cfg);
esp_err_t         bus_spi_deinit(void);
bool              bus_spi_is_ready(void);
spi_host_device_t bus_spi_host(void);  /* host ID needed by sdspi/display drivers */

/* Register/unregister a chip-select device on the bus. */
esp_err_t bus_spi_add_device(const bus_spi_dev_config_t *cfg, bus_spi_dev_t *out);
esp_err_t bus_spi_remove_device(bus_spi_dev_t dev);

/* Full-duplex transfer; tx or rx may be NULL. */
esp_err_t bus_spi_transfer(bus_spi_dev_t dev,
                            const uint8_t *tx, uint8_t *rx,
                            size_t len);

/* Convenience wrappers. */
esp_err_t bus_spi_write(bus_spi_dev_t dev, const uint8_t *tx, size_t len);
esp_err_t bus_spi_read(bus_spi_dev_t dev, uint8_t *rx, size_t len);

/*
 * After bus_spi_deinit(), call this to put all SPI pins (and CS) into
 * INPUT/HiZ so the other board can safely drive the shared bus.
 * Pass -1 for any pin you don't want to touch.
 */
void bus_spi_release_pins(int gpio_mosi, int gpio_miso, int gpio_sck, int gpio_cs);

#ifdef __cplusplus
}
#endif
