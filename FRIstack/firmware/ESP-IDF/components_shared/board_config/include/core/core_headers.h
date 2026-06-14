#pragma once

// Physical header connectors on the FRISTACK CORE (ESP32-S3) board.
// Each DEFINE_HEADER() declares a hdr_def_t that can be passed to hdr_claim().
//
// Call hdr_claim() for each header you intend to use during core_init.

#include "header_def.h"
#include "core_pins.h"

// ── HDR1: I2C expansion header ─────────────────────────────────────────────
// 4-pin connector: 3V3 · SDA · SCL · GND
DEFINE_HEADER(CORE_HDR_I2C,
    HDR_PIN_3V3(),
    HDR_PIN_I2C_SDA(PIN_I2C_SDA),
    HDR_PIN_I2C_SCL(PIN_I2C_SCL),
    HDR_PIN_GND(),
);

// ── HDR2: SPI expansion header ─────────────────────────────────────────────
// 6-pin connector: 3V3 · MOSI · MISO · SCK · CS · GND
DEFINE_HEADER(CORE_HDR_SPI,
    HDR_PIN_3V3(),
    HDR_PIN_SPI_MOSI(PIN_SPI_MOSI),
    HDR_PIN_SPI_MISO(PIN_SPI_MISO),
    HDR_PIN_SPI_SCK(PIN_SPI_SCK),
    HDR_PIN_SPI_CS(PIN_SPI_CS),
    HDR_PIN_GND(),
);

// ── HDR3: IOT programming header ───────────────────────────────────────────
// CORE drives RST and BOOT lines on IOT.
// UART1 TX/RX (GPIO17/GPIO3) removed — GPIO17 is now PIN_I2S_BCLK.
DEFINE_HEADER(CORE_HDR_PROG_IOT,
    HDR_PIN_3V3(),
    HDR_PIN_RESET(PIN_HDR_RST),
    HDR_PIN_BOOT(PIN_HDR_BOOT),
    HDR_PIN_GND(),
);

// ── HDR4: GPIO expansion header ────────────────────────────────────────────
// NOTE: GPIO17 is now PIN_I2S_BCLK — not available here.
// GPIO18 doubles as SD card CS (SD card is on the IOT module).
DEFINE_HEADER(CORE_HDR_GPIO_EXT,
    HDR_PIN_3V3(),
    HDR_PIN_SPI_CS(PIN_SPI_CS_SDCARD),
    HDR_PIN_GND(),
);

// ── HDR5: UART0 console header ─────────────────────────────────────────────
// Exposes the main UART0 debug/console lines.
DEFINE_HEADER(CORE_HDR_UART0,
    HDR_PIN_3V3(),
    HDR_PIN_UART_TX(PIN_UART0_TX),
    HDR_PIN_UART_RX(PIN_UART0_RX),
    HDR_PIN_GND(),
);

// ── HDR6: I2S audio header ─────────────────────────────────────────────────
// 6-pin connector: 3V3 · BCLK · LRCK/PDM_CLK · DIN · DOUT · GND
// PDM mode (default): BCLK unused, LRCK=PDM_CLK, DIN=mic data
// STD mode:           BCLK=GPIO17, LRCK=WS, DIN=RX, DOUT=TX
DEFINE_HEADER(CORE_HDR_I2S,
    HDR_PIN_3V3(),
    HDR_PIN_I2S_BCLK(PIN_I2S_BCLK),
    HDR_PIN_I2S_LRCK(PIN_I2S_LRCK),
    HDR_PIN_I2S_DIN(PIN_I2S_DIN),
    HDR_PIN_I2S_DOUT(PIN_I2S_DOUT),
    HDR_PIN_GND(),
);
