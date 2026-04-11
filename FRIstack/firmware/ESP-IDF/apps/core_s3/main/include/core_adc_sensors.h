#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * core_adc_sensors — analog sensor registry on top of core_adc.
 *
 * Each sensor is described by adc_sensor_def_t.  Sensors are registered
 * at init time; the CLI command `adc` reads them on demand.
 *
 * Hardware: all sensors share the single ADC pin (GPIO7 / ADC1 CH6).
 * Only one sensor can be physically connected at a time unless an external
 * analog multiplexer is used.
 *
 * Adding a new sensor type:
 *   1. Write a convert function:  int my_sensor_convert(int mv)
 *   2. Fill adc_sensor_def_t and call adc_sensors_register().
 *   3. Optionally expose a convenience registration helper like
 *      adc_sensors_register_photoresistor().
 */

#define ADC_SENSORS_MAX  8   /* maximum number of registered sensors */

/*
 * Sensor descriptor.
 *
 * convert:  receives calibrated pin voltage in millivolts (0..3100),
 *           returns the value in the sensor's own unit (scaled integer).
 *           Return INT32_MIN to signal an invalid / out-of-range reading.
 *
 * unit:     short string printed after the value, e.g. "%", "deg", "lux".
 * scale:    divide the convert() result by this to get the real number,
 *           e.g. scale=10 means the value is in tenths of the unit.
 *           Use scale=1 for whole-number results.
 */
typedef struct {
    const char *name;                  /* unique identifier, e.g. "photo" */
    const char *description;           /* human label, e.g. "Photoresistor" */
    const char *unit;                  /* unit string, e.g. "%"            */
    int         scale;                 /* divisor for display, >= 1        */
    int       (*convert)(int mv);      /* mV → value in (unit / scale)     */
} adc_sensor_def_t;

/*
 * Register a sensor.  def must remain valid for the lifetime of the program
 * (point to a static or global struct).
 * Returns ESP_ERR_NO_MEM if the registry is full.
 */
esp_err_t adc_sensors_register(const adc_sensor_def_t *def);

/* Read a sensor by name. Returns ESP_ERR_NOT_FOUND if name unknown. */
esp_err_t adc_sensors_read(const char *name, int *out_value);

/* Print all registered sensors to stdout. */
void adc_sensors_read_all(void);

/* Number of currently registered sensors. */
int adc_sensors_count(void);

/* Register the `adc` CLI command. */
void adc_sensors_cli_register(void);

/*
 * Photoresistor in voltage-divider configuration:
 *   3V3 ── R_fixed (10 kΩ) ── GPIO7 ── R_photo ── GND
 *
 * Higher voltage at GPIO7 = more light (lower R_photo).
 * Output: brightness 0..100 %.
 *
 * name: sensor name used in CLI (e.g. "photo")
 */
void adc_sensors_register_photoresistor(const char *name);

/*
 * Potentiometer / rotary position sensor:
 *   3V3 ── one end,  GND ── other end,  wiper ── GPIO7
 *
 * Output: position 0..100 % (0 = wiper at GND, 100 = wiper at 3V3).
 *
 * name: sensor name used in CLI (e.g. "pot")
 */
void adc_sensors_register_potentiometer(const char *name);

#ifdef __cplusplus
}
#endif
