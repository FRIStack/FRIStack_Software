#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * core_adc — single-channel ADC driver for CORE S3.
 *
 * Hardware: GPIO7 = ADC1 channel 6 on ESP32-S3.
 *           A 0.1 µF decoupling cap is fitted on the board (see core_pins.h).
 *
 * The board's schematic may route an external voltage through a resistor
 * divider to this pin. Call core_adc_set_divider_ratio() if that is the case
 * so core_adc_read_mv() returns the actual source voltage, not the divided one.
 *
 * Attenuation is fixed at 12 dB (full 0..3.1 V input range on ESP32-S3).
 * Calibration uses the ESP-IDF built-in scheme (curve-fitting if the chip has
 * eFuse calibration values burned, line-fitting otherwise). The log at startup
 * will tell you which one was used.
 *
 * Only one task should call core_adc_read_raw() / core_adc_read_mv() at a
 * time — the IDF oneshot driver is not thread-safe by default.
 */

/*
 * Initialise the ADC unit and channel. Safe to call multiple times.
 * Must be called before any read functions.
 */
esp_err_t core_adc_init(void);

/* True after a successful core_adc_init(). */
bool core_adc_is_ready(void);

/*
 * Read the raw ADC conversion result (0..4095 for 12-bit).
 * Returns -1 on error (not initialised, or IDF driver failure).
 */
int core_adc_read_raw(void);

/*
 * Read the voltage at the ADC pin in millivolts, with IDF calibration applied.
 * Falls back to a linear approximation if calibration data is unavailable.
 * The result is then multiplied by the divider ratio (default 1.0 = no divider).
 * Returns -1 on error.
 */
int core_adc_read_mv(void);

/*
 * Divider ratio for external voltage dividers in front of the ADC pin.
 *
 * Example: if a 100 k / 100 k divider halves the battery voltage before
 * feeding GPIO7, set ratio = 2.0f so core_adc_read_mv() returns the
 * battery voltage directly.
 *
 * Default = 1.0f (no divider — reads pin voltage as-is).
 * The ratio must be > 0; values <= 0 are silently ignored.
 */
void  core_adc_set_divider_ratio(float ratio);
float core_adc_get_divider_ratio(void);

/*
 * Runtime reconfiguration of bit-width and attenuation.
 * Both trigger a channel reconfigure + calibration rebuild.
 *
 * Bit-width: ADC_BITWIDTH_9 .. ADC_BITWIDTH_12 (ADC_BITWIDTH_DEFAULT = 12).
 *   Note: lower bit-width does NOT speed up conversion on ESP32-S3 — the SAR
 *   always runs 12 internal clock cycles; result is just right-shifted.
 *   Use lower bit-width only if you need a smaller output range.
 *
 * Attenuation: controls the input voltage range (and effective LSB size):
 *   ADC_ATTEN_DB_0   →  0 .. 950 mV   (1 LSB ≈ 0.23 mV at 12-bit)
 *   ADC_ATTEN_DB_2_5 →  0 .. 1250 mV  (1 LSB ≈ 0.31 mV)
 *   ADC_ATTEN_DB_6   →  0 .. 1750 mV  (1 LSB ≈ 0.43 mV)
 *   ADC_ATTEN_DB_12  →  0 .. 3100 mV  (1 LSB ≈ 0.76 mV)  ← default
 */
esp_err_t      core_adc_set_bitwidth(adc_bitwidth_t bw);
esp_err_t      core_adc_set_atten(adc_atten_t atten);
adc_bitwidth_t core_adc_get_bitwidth(void);
adc_atten_t    core_adc_get_atten(void);

#ifdef __cplusplus
}
#endif
