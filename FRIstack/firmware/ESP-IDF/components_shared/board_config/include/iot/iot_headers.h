#pragma once

// Physical header connectors on the FRISTACK IOT (ESP32-C6) board.
// Each DEFINE_HEADER() declares a hdr_def_t that can be passed to hdr_claim().

#include "header_def.h"
#include "iot_pins.h"

// ── HDR1: I2C expansion header ─────────────────────────────────────────────
// 4-pin connector: 3V3 · SDA · SCL · GND
DEFINE_HEADER(IOT_HDR_I2C,
    HDR_PIN_3V3(),
    HDR_PIN_I2C_SDA(PIN_I2C_SDA),
    HDR_PIN_I2C_SCL(PIN_I2C_SCL),
    HDR_PIN_GND(),
);

// ── HDR2: SPI expansion header ─────────────────────────────────────────────
// 6-pin connector: 3V3 · MOSI · MISO · SCK · CS · GND
DEFINE_HEADER(IOT_HDR_SPI,
    HDR_PIN_3V3(),
    HDR_PIN_SPI_MOSI(PIN_SPI_MOSI),
    HDR_PIN_SPI_MISO(PIN_SPI_MISO),
    HDR_PIN_SPI_SCK(PIN_SPI_SCK),
    HDR_PIN_SPI_CS(PIN_SPI_CS),
    HDR_PIN_GND(),
);

// ── HDR3: Programming input header ─────────────────────────────────────────
// CORE drives RST and BOOT on this board to enter download mode.
// UART0 is used by CORE as the flashing transport.
DEFINE_HEADER(IOT_HDR_PROG,
    HDR_PIN_3V3(),
    HDR_PIN_UART_RX(PIN_UART0_RX),
    HDR_PIN_UART_TX(PIN_UART0_TX),
    HDR_PIN_RESET(PIN_HDR_RST),
    HDR_PIN_BOOT(PIN_HDR_BOOT),
    HDR_PIN_GND(),
);

// ── HDR4: GPIO expansion header ────────────────────────────────────────────
DEFINE_HEADER(IOT_HDR_GPIO_EXT,
    HDR_PIN_3V3(),
    HDR_PIN_SPI_CS(PIN_SPI_CS_SDCARD),
    HDR_PIN_GND(),
);
