#include "node_ifaces.h"
#include "iface_mgr.h"
#include "node_pins.h"

/*
 * NODE H2 physical interface table.
 *
 * IDs are stable — do NOT reorder entries (remote CAN commands reference them
 * by id).  Add new entries at the end only.
 *
 * PROG: p[0]=RST(-1 = dedicated chip pin, not a GPIO),
 *       p[1]=BOOT, p[2]=TX, p[3]=RX
 *
 * Interfaces marked IFACE_F_READONLY cannot be disabled via 'iface disable'.
 * on_enable / on_disable are NULL for now — add hardware-control callbacks
 * (e.g. toggling a power-enable pin) as needed.
 */
static const iface_desc_t s_node_ifaces[] = {

    /* 0 — Programming header (BOOT strap + UART0, always-on) */
    {
        .id         = 0,
        .type       = IFACE_TYPE_PROG,
        .name       = "prog",
        .label      = "Programming header",
        .pins       = IFACE_PINS_PROG(-1, PIN_BOOT, PIN_UART0_TX, PIN_UART0_RX),
        .init_flags = IFACE_F_ENABLED | IFACE_F_READONLY,
        .on_enable  = NULL,
        .on_disable = NULL,
    },

    /* 1 — UART0 debug header (GND 3V3 TX RX) */
    {
        .id         = 1,
        .type       = IFACE_TYPE_UART,
        .name       = "uart0",
        .label      = "UART debug header",
        .pins       = IFACE_PINS_UART(PIN_UART0_TX, PIN_UART0_RX),
        .init_flags = IFACE_F_ENABLED,
        .on_enable  = NULL,
        .on_disable = NULL,
    },

    /* 2 — I2C header 0 (GND 3V3 SDA SCL) */
    {
        .id         = 2,
        .type       = IFACE_TYPE_I2C,
        .name       = "i2c0",
        .label      = "I2C header 0",
        .pins       = IFACE_PINS_I2C(PIN_I2C0_SDA, PIN_I2C0_SCL),
        .init_flags = 0,
        .on_enable  = NULL,
        .on_disable = NULL,
    },

    /* 3 — I2C header 1 (GND 3V3 SDA SCL) */
    {
        .id         = 3,
        .type       = IFACE_TYPE_I2C,
        .name       = "i2c1",
        .label      = "I2C header 1",
        .pins       = IFACE_PINS_I2C(PIN_I2C1_SDA, PIN_I2C1_SCL),
        .init_flags = 0,
        .on_enable  = NULL,
        .on_disable = NULL,
    },

    /* 4 — SPI header (MOSI MISO SCK CS) */
    {
        .id         = 4,
        .type       = IFACE_TYPE_SPI,
        .name       = "spi",
        .label      = "SPI header",
        .pins       = IFACE_PINS_SPI(PIN_SPI_MOSI, PIN_SPI_MISO, PIN_SPI_SCK, PIN_SPI_CS),
        .init_flags = 0,
        .on_enable  = NULL,
        .on_disable = NULL,
    },

    /* 5 — GPIO12 general purpose pin */
    {
        .id         = 5,
        .type       = IFACE_TYPE_GPIO,
        .name       = "gpio12",
        .label      = "General purpose GPIO12",
        .pins       = IFACE_PINS_GPIO(PIN_GPIO12),
        .init_flags = 0,
        .on_enable  = NULL,
        .on_disable = NULL,
    },
};

esp_err_t node_ifaces_init(void)
{
    return iface_mgr_init(s_node_ifaces,
                          sizeof(s_node_ifaces) / sizeof(s_node_ifaces[0]));
}
