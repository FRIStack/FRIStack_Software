#pragma once

// Physical header connectors on the FRISTACK NODE (ESP32-H2) board.
// Each DEFINE_HEADER() declares a hdr_def_t that can be passed to hdr_claim().

#include "header_def.h"
#include "node_pins.h"

// ── HDR1: I2C bus 0 sensor header ──────────────────────────────────────────
// Primary sensor bus (100 ohm series resistors on PCB).
// 4-pin connector: 3V3 · SDA · SCL · GND
DEFINE_HEADER(NODE_HDR_I2C0,
    HDR_PIN_3V3(),
    HDR_PIN_I2C_SDA(PIN_I2C0_SDA),
    HDR_PIN_I2C_SCL(PIN_I2C0_SCL),
    HDR_PIN_GND(),
);

// ── HDR2: I2C bus 1 sensor header ──────────────────────────────────────────
// Secondary sensor bus (22 ohm series resistors on PCB).
// 4-pin connector: 3V3 · SDA · SCL · GND
DEFINE_HEADER(NODE_HDR_I2C1,
    HDR_PIN_3V3(),
    HDR_PIN_I2C_SDA(PIN_I2C1_SDA),
    HDR_PIN_I2C_SCL(PIN_I2C1_SCL),
    HDR_PIN_GND(),
);

// ── HDR3: SPI sensor bus header ────────────────────────────────────────────
// Internal FSPI bus to on-board sensors.
// NOTE: PIN_SPI_CS (GPIO1) is shared with PIN_ADC_1.
//       Claiming both NODE_HDR_SPI and NODE_HDR_ADC produces a GPIO1 conflict.
DEFINE_HEADER(NODE_HDR_SPI,
    HDR_PIN_3V3(),
    HDR_PIN_SPI_MOSI(PIN_SPI_MOSI),
    HDR_PIN_SPI_MISO(PIN_SPI_MISO),
    HDR_PIN_SPI_SCK(PIN_SPI_SCK),
    HDR_PIN_SPI_CS(PIN_SPI_CS),
    HDR_PIN_GND(),
);

// ── HDR4: ADC header ───────────────────────────────────────────────────────
// Three analog input channels.
// NOTE: ADC channel 1 (GPIO1) is shared with PIN_SPI_CS.
//       Claiming both NODE_HDR_ADC and NODE_HDR_SPI produces a GPIO1 conflict.
DEFINE_HEADER(NODE_HDR_ADC,
    HDR_PIN_3V3(),
    HDR_PIN_ADC(PIN_ADC_1),
    HDR_PIN_ADC(PIN_ADC_2),
    HDR_PIN_ADC(PIN_ADC_3),
    HDR_PIN_GND(),
);

// ── HDR5: UART0 console header ─────────────────────────────────────────────
DEFINE_HEADER(NODE_HDR_UART0,
    HDR_PIN_3V3(),
    HDR_PIN_UART_TX(PIN_UART0_TX),
    HDR_PIN_UART_RX(PIN_UART0_RX),
    HDR_PIN_GND(),
);
