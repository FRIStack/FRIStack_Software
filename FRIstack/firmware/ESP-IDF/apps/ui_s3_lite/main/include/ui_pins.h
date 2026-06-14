#pragma once

#include "driver/gpio.h"

/*
 * CoreS3 Lite internal GPIO allocations (do NOT use):
 *   LCD SPI : G37, G36, G3, G35
 *   SD  SPI : G35, G37, G36, G4
 *   I2C bus : G11, G12  (touch, PMIC, IMU, RTC)
 *   Camera  : G15, G16, G38-G42, G45-G48
 *   Audio   : G0, G13, G14, G33, G34
 *   Port.A  : G1, G2  (HY2.0-4P, 5V + GND + data)
 *
 * Do NOT include FRIstack core_pins.h here — both CoreS3 Lite and
 * FRIstack CORE are ESP32-S3; headers.h would pull in the wrong pins.
 *
 * Candidates for FRIstack UI UART link (verify against CoreS3 Lite
 * schematic / M-BUS pinout before PCB):
 *   Port.A G1/G2 are the easiest external-facing option.
 *   G6/G7 not shown as internally used, but verify.
 */
#define UI_UART_TX_GPIO  GPIO_NUM_1   /* Port.A — to verify */
#define UI_UART_RX_GPIO  GPIO_NUM_2   /* Port.A — to verify */
#define UI_IRQ_GPIO      GPIO_NUM_NC
