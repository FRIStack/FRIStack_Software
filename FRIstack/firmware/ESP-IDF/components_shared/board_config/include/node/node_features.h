#pragma once

#define BOARD_NAME               "FRISTACK_NODE"
#define BOARD_MCU                "ESP32-H2"

// HW features
#define BOARD_HAS_I2C            1
#define BOARD_HAS_SPI            1
#define BOARD_HAS_SD_SPI         0
#define BOARD_HAS_TWAI           0   // no CAN on H2
#define BOARD_HAS_UART0          1
#define BOARD_HAS_USB_SERIALJTAG 1
#define BOARD_HAS_I2S            0
#define BOARD_HAS_ADC            1
#define BOARD_HAS_BLE            1   // IEEE 802.15.4 + BLE 5
#define BOARD_HAS_IEEE802154     1
#define BOARD_HAS_CRYSTAL        1
