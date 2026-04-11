#pragma once

// USB MUX (FSUSB42) SEL
#define PIN_USB_SEL          38   // OUTPUT: LOW = CORE USB, HIGH = IOT/NODE USB

// MCP73871 status
#define PIN_CHG_PG            2   // INPUT: LOW = powered by USB/adapter also possible with battery, HIGH = powered by battery only
#define PIN_CHG_STAT1        47   // INPUT: charging = 0, charged = 1, ERROR = 0, STANDBY = 1
#define PIN_CHG_STAT2        21   // INPUT: charging = 1, charged = 0, ERROR = 0, STANDBY = 1

// MCP73871 control/config
#define PIN_CHG_USB_CURRENT   1   // OUTPUT: LOW = 100mA, HIGH = 500mA
#define PIN_CHG_TIMER        48   // OUTPUT: LOW = timer on->charging for 6 hours, HIGH = timer off

// CAN (SN65HVD232)
#define PIN_CAN_TX           41
#define PIN_CAN_RX           42

// rst,boot
#define PIN_HDR_RST          39
#define PIN_HDR_BOOT         40

// UART0
#define PIN_UART0_TX         43   // 22ohm series resistor on TX line
#define PIN_UART0_RX         44   // 22ohm series resistor on RX line


// I2S
#define PIN_I2S_BCLK         17
#define PIN_I2S_LRCK          4
#define PIN_I2S_DIN           5
#define PIN_I2S_DOUT          6

// ADC,I2C,SPI
#define PIN_ADC_1             7   // 0.1uF decoupling capacitor on ADC line
#define PIN_I2C_SDA           8
#define PIN_I2C_SCL           9
#define PIN_SPI_CS           10   // 10kohm pull-up resistor on CS line
#define PIN_SPI_MISO         11   // 10kohm pull-up resistor on MISO line
#define PIN_SPI_SCK          12   // 10kohm pull-up resistor on SCK line
#define PIN_SPI_MOSI         13   // 10kohm pull-up resistor on MOSI line

// 32k XTAL
#define PIN_XTAL_32K_P       15
#define PIN_XTAL_32K_N       16

// extra header GPIO
#define PIN_GPIO18           18   // GENERAL PURPOSE IO PIN ONLY WHEN SD CARD IS NOT USED BY CORE OR IOT MODULE
#define PIN_SPI_CS_SDCARD    PIN_GPIO18   // OUTPUT: SD CARD CS (SD CARD IS ON IOT MODULE)

// USB
#define PIN_USB_DN           19   // 22ohm series resistor on DN line
#define PIN_USB_DP           20   // 22ohm series resistor on DP line
