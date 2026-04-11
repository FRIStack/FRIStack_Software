#pragma once

#include <stdint.h>

// ── Pin roles ──────────────────────────────────────────────────────────────

typedef enum {
    HDR_ROLE_NC = 0,    // not connected
    HDR_ROLE_GND,       // ground
    HDR_ROLE_3V3,       // 3.3 V supply
    HDR_ROLE_5V,        // 5 V supply
    HDR_ROLE_GPIO,      // general-purpose IO
    HDR_ROLE_I2C_SDA,
    HDR_ROLE_I2C_SCL,
    HDR_ROLE_I2S_BCLK,
    HDR_ROLE_I2S_LRCK,
    HDR_ROLE_I2S_DIN,
    HDR_ROLE_I2S_DOUT,
    HDR_ROLE_UART_TX,
    HDR_ROLE_UART_RX,
    HDR_ROLE_SPI_MOSI,
    HDR_ROLE_SPI_MISO,
    HDR_ROLE_SPI_SCK,
    HDR_ROLE_SPI_CS,
    HDR_ROLE_ADC,
    HDR_ROLE_RESET,     // hardware reset line
    HDR_ROLE_BOOT,      // boot / programming strapping pin
} hdr_pin_role_t;

// ── Single pin descriptor ──────────────────────────────────────────────────

typedef struct {
    int            gpio;   // GPIO number; -1 for power/GND pins
    hdr_pin_role_t role;
    const char    *label;  // short human-readable label, e.g. "SDA", "TX"
} hdr_pin_t;

// ── Header connector descriptor ───────────────────────────────────────────

typedef struct {
    const char      *name;
    const hdr_pin_t *pins;
    uint8_t          pin_count;
} hdr_def_t;

// ── Convenience macros for building pin lists ──────────────────────────────

#define HDR_PIN_NC()         { .gpio = -1,  .role = HDR_ROLE_NC,       .label = "NC"   }
#define HDR_PIN_GND()        { .gpio = -1,  .role = HDR_ROLE_GND,      .label = "GND"  }
#define HDR_PIN_3V3()        { .gpio = -1,  .role = HDR_ROLE_3V3,      .label = "3V3"  }
#define HDR_PIN_5V()         { .gpio = -1,  .role = HDR_ROLE_5V,       .label = "5V"   }
#define HDR_PIN_GPIO(g)      { .gpio = (g), .role = HDR_ROLE_GPIO,     .label = "GPIO" }
#define HDR_PIN_I2C_SDA(g)   { .gpio = (g), .role = HDR_ROLE_I2C_SDA, .label = "SDA"  }
#define HDR_PIN_I2C_SCL(g)   { .gpio = (g), .role = HDR_ROLE_I2C_SCL, .label = "SCL"  }
#define HDR_PIN_I2S_BCLK(g)  { .gpio = (g), .role = HDR_ROLE_I2S_BCLK, .label = "BCLK" }
#define HDR_PIN_I2S_LRCK(g)  { .gpio = (g), .role = HDR_ROLE_I2S_LRCK, .label = "LRCK" }
#define HDR_PIN_I2S_DIN(g)   { .gpio = (g), .role = HDR_ROLE_I2S_DIN,  .label = "DIN"  }
#define HDR_PIN_I2S_DOUT(g)  { .gpio = (g), .role = HDR_ROLE_I2S_DOUT, .label = "DOUT" }
#define HDR_PIN_UART_TX(g)   { .gpio = (g), .role = HDR_ROLE_UART_TX, .label = "TX"   }
#define HDR_PIN_UART_RX(g)   { .gpio = (g), .role = HDR_ROLE_UART_RX, .label = "RX"   }
#define HDR_PIN_SPI_MOSI(g)  { .gpio = (g), .role = HDR_ROLE_SPI_MOSI,.label = "MOSI" }
#define HDR_PIN_SPI_MISO(g)  { .gpio = (g), .role = HDR_ROLE_SPI_MISO,.label = "MISO" }
#define HDR_PIN_SPI_SCK(g)   { .gpio = (g), .role = HDR_ROLE_SPI_SCK, .label = "SCK"  }
#define HDR_PIN_SPI_CS(g)    { .gpio = (g), .role = HDR_ROLE_SPI_CS,  .label = "CS"   }
#define HDR_PIN_ADC(g)       { .gpio = (g), .role = HDR_ROLE_ADC,     .label = "ADC"  }
#define HDR_PIN_RESET(g)     { .gpio = (g), .role = HDR_ROLE_RESET,   .label = "RST"  }
#define HDR_PIN_BOOT(g)      { .gpio = (g), .role = HDR_ROLE_BOOT,    .label = "BOOT" }

// ── DEFINE_HEADER ──────────────────────────────────────────────────────────
//
// Declares a static hdr_def_t variable with its accompanying pin array.
//
// Usage (in a header file or translation unit):
//
//   DEFINE_HEADER(MY_HDR,
//       HDR_PIN_3V3(),
//       HDR_PIN_I2C_SDA(PIN_I2C_SDA),
//       HDR_PIN_I2C_SCL(PIN_I2C_SCL),
//       HDR_PIN_GND(),
//   );
//
// Then pass &MY_HDR to hdr_claim() during board init.

#define DEFINE_HEADER(hdr_name, ...)                                       \
    static const hdr_pin_t hdr_name##_pins[] = { __VA_ARGS__ };           \
    static const hdr_def_t hdr_name = {                                    \
        .name      = #hdr_name,                                            \
        .pins      = hdr_name##_pins,                                      \
        .pin_count = (uint8_t)(sizeof(hdr_name##_pins) /                   \
                               sizeof(hdr_name##_pins[0]))                 \
    }
