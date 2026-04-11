#pragma once

// NODE board pin definitions
// Hardware revision: 1.0
// Pins marked PIN_NC are planned but not populated in this revision
#define PIN_NC  (-1)

// UART0
#define PIN_UART0_TX         24   // 22ohm series resistor on TX line
#define PIN_UART0_RX         23   // 22ohm series resistor on RX line

// USB Serial-JTAG
#define PIN_USB_DP           27   // 22ohm series resistor on DP line
#define PIN_USB_DN           26   // 22ohm series resistor on DN line

// 32k XTAL
#define PIN_XTAL_32K_P       13
#define PIN_XTAL_32K_N       14

// I2C bus 0
#define PIN_I2C0_SDA         10   // 100ohm series resistor on SDA line
#define PIN_I2C0_SCL         11   // 100ohm series resistor on SCL line

// I2C bus 1
#define PIN_I2C1_SDA          3   // 22ohm series resistor on SDA line
#define PIN_I2C1_SCL         22   // 22ohm series resistor on SCL line

// SPI (FSPI — internal bus to on-board sensors)
#define PIN_SPI_MISO          0   // FSPIQ
#define PIN_SPI_MOSI          5   // FSPID
#define PIN_SPI_SCK           4   // FSPICLK
#define PIN_SPI_CS            1   // FSPICS0

// ADC — note shared pins: ADC2 shares GPIO with I2C1_SDA, ADC3 shares with SPI_SCK
#define PIN_ADC_1             2   // ADC1_CH1, 0.1uF cap to GND; also FSPIWP and MTMS
#define PIN_ADC_2  PIN_I2C1_SDA   // ADC1_CH2, mutually exclusive with I2C1
#define PIN_ADC_3  PIN_SPI_SCK    // ADC1_CH3, mutually exclusive with SPI

// BOOT strapping (HIGH = normal boot, LOW = download mode)
// Also usable as GPIO after boot — drive carefully
#define PIN_BOOT              9

// General purpose
#define PIN_GPIO8             8   // strapping pin (pull-up)
#define PIN_GPIO12           12   // not connected in rev 1.0, reserved for future use
