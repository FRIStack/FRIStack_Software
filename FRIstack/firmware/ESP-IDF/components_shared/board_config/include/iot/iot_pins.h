#pragma once

// CAN (SN65HVD232)
#define PIN_CAN_TX           20
#define PIN_CAN_RX           21

// strapping,boot
#define PIN_STRAPPING         8   // 10kohm pull-up resistor on strapping pin
#define PIN_HDR_BOOT          9   // goes from core to main header

// UART0
#define PIN_UART0_TX         16   // 22ohm series resistor on TX line
#define PIN_UART0_RX         17   // 22ohm series resistor on RX line

// ADC,I2C,SPI
#define PIN_I2C_SDA          22   // 22ohm series resistor on SDA line
#define PIN_I2C_SCL          23   // 22ohm series resistor on SCL line
#define PIN_SPI_CS           19   // 22kohm series resistor on CS line
#define PIN_SPI_MISO          2   // 47kohm series resistor on MISO line
#define PIN_SPI_SCK           6
#define PIN_SPI_MOSI          4

// 32k XTAL
#define PIN_XTAL_32K_P        0
#define PIN_XTAL_32K_N        1

// extra header GPIO
#define PIN_GPIO18           18   // GENERAL PURPOSE IO PIN ONLY WHEN SD CARD IS NOT USED BY CORE OR IOT MODULE
#define PIN_SPI_CS_SDCARD    PIN_GPIO18   // 22kohm series resistor on CS line

// USB
#define PIN_USB_DN           12   // 22ohm series resistor on DN line
#define PIN_USB_DP           13   // 22ohm series resistor on DP line
