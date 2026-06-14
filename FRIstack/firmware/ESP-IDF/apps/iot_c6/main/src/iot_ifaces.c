#include "iot_ifaces.h"
#include "iface_mgr.h"
#include "iot_pins.h"

/*
 * IOT C6 physical interface table.
 *
 * PIN_HDR_RST (GPIO8) and PIN_HDR_BOOT (GPIO9) are the RST/BOOT control
 * lines routed out to the programming header — they can drive the reset and
 * download-mode pins of a connected device (e.g. NODE via the shared header).
 *
 * IDs are stable — do NOT reorder.  Add new entries at the end.
 */
static const iface_desc_t s_iot_ifaces[] = {

    /* 0 — Programming header (HDR_RST, HDR_BOOT, UART0 TX/RX) */
    {
        .id         = 0,
        .type       = IFACE_TYPE_PROG,
        .name       = "prog",
        .label      = "Programming header",
        .pins       = IFACE_PINS_PROG(PIN_HDR_RST, PIN_HDR_BOOT,
                                      PIN_UART0_TX, PIN_UART0_RX),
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

    /* 2 — I2C header (GND 3V3 SDA SCL) */
    {
        .id         = 2,
        .type       = IFACE_TYPE_I2C,
        .name       = "i2c",
        .label      = "I2C header",
        .pins       = IFACE_PINS_I2C(PIN_I2C_SDA, PIN_I2C_SCL),
        .init_flags = 0,
        .on_enable  = NULL,
        .on_disable = NULL,
    },

    /* 3 — SPI header (MOSI MISO SCK CS) */
    {
        .id         = 3,
        .type       = IFACE_TYPE_SPI,
        .name       = "spi",
        .label      = "SPI header",
        .pins       = IFACE_PINS_SPI(PIN_SPI_MOSI, PIN_SPI_MISO,
                                     PIN_SPI_SCK,  PIN_SPI_CS),
        .init_flags = 0,
        .on_enable  = NULL,
        .on_disable = NULL,
    },

    /* 4 — CAN bus (always-on transceiver) */
    {
        .id         = 4,
        .type       = IFACE_TYPE_CAN,
        .name       = "can",
        .label      = "CAN bus (SN65HVD232)",
        .pins       = IFACE_PINS_CAN(PIN_CAN_TX, PIN_CAN_RX),
        .init_flags = IFACE_F_ENABLED | IFACE_F_ACTIVE | IFACE_F_READONLY,
        .on_enable  = NULL,
        .on_disable = NULL,
    },

    /* 5 — GPIO17 general purpose */
    {
        .id         = 5,
        .type       = IFACE_TYPE_GPIO,
        .name       = "gpio17",
        .label      = "General purpose GPIO17",
        .pins       = IFACE_PINS_GPIO(PIN_GPIO17),
        .init_flags = 0,
        .on_enable  = NULL,
        .on_disable = NULL,
    },

    /* 6 — SD card CS / GPIO18 (shared; usable as GPIO only when SD is inactive) */
    {
        .id         = 6,
        .type       = IFACE_TYPE_GPIO,
        .name       = "gpio18",
        .label      = "SD-card CS / GPIO18",
        .pins       = IFACE_PINS_GPIO(PIN_SPI_CS_SDCARD),
        .init_flags = 0,
        .on_enable  = NULL,
        .on_disable = NULL,
    },
};

esp_err_t iot_ifaces_init(void)
{
    return iface_mgr_init(s_iot_ifaces,
                          sizeof(s_iot_ifaces) / sizeof(s_iot_ifaces[0]));
}
