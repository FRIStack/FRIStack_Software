#include "core_adc_sensors.h"
#include "core_adc.h"

#include <stdio.h>
#include <string.h>
#include <limits.h>

#include "esp_console.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "adc_sensors";

static TaskHandle_t s_loop_task         = NULL;
static int          s_loop_interval_ms  = 1000;

static void adc_loop_task(void *arg)
{
    (void)arg;
    while (1) {
        printf("--- ADC ---\n");
        adc_sensors_read_all();
        fflush(stdout);
        vTaskDelay(pdMS_TO_TICKS(s_loop_interval_ms));
    }
}

static void adc_loop_start(int interval_ms)
{
    if (s_loop_task) {
        printf("ADC loop already running (stop it first with 'adc stop')\n");
        return;
    }
    s_loop_interval_ms = (interval_ms >= 50) ? interval_ms : 1000;
    BaseType_t ok = xTaskCreate(adc_loop_task, "adc_loop", 4096, NULL, 5, &s_loop_task);
    if (ok != pdPASS) {
        printf("Failed to create ADC loop task\n");
        s_loop_task = NULL;
    } else {
        printf("ADC loop started (every %d ms) — 'adc stop' to stop\n", s_loop_interval_ms);
    }
}

static void adc_loop_stop(void)
{
    if (!s_loop_task) {
        printf("ADC loop is not running\n");
        return;
    }
    vTaskDelete(s_loop_task);
    s_loop_task = NULL;
    printf("ADC loop stopped\n");
}

static const adc_sensor_def_t *s_sensors[ADC_SENSORS_MAX];
static int                     s_count = 0;

esp_err_t adc_sensors_register(const adc_sensor_def_t *def)
{
    if (!def || !def->name || !def->convert) return ESP_ERR_INVALID_ARG;
    if (s_count >= ADC_SENSORS_MAX)          return ESP_ERR_NO_MEM;

    s_sensors[s_count++] = def;
    ESP_LOGI(TAG, "registered sensor '%s' (%s)", def->name, def->description);
    return ESP_OK;
}

int adc_sensors_count(void) { return s_count; }

esp_err_t adc_sensors_read(const char *name, int *out_value)
{
    if (!name || !out_value) return ESP_ERR_INVALID_ARG;

    for (int i = 0; i < s_count; i++) {
        if (strcmp(s_sensors[i]->name, name) == 0) {
            int mv = core_adc_read_mv();
            if (mv < 0) return ESP_ERR_INVALID_STATE;
            *out_value = s_sensors[i]->convert(mv);
            return ESP_OK;
        }
    }
    return ESP_ERR_NOT_FOUND;
}

/* Print one sensor reading.  Returns false if ADC not ready. */
static bool print_sensor(int idx)
{
    const adc_sensor_def_t *s = s_sensors[idx];
    int mv = core_adc_read_mv();
    if (mv < 0) {
        printf("  %-12s  ADC not ready\n", s->name);
        return false;
    }

    int val = s->convert(mv);
    if (val == INT_MIN) {
        printf("  %-12s  out of range  (%d mV raw)\n", s->name, mv);
    } else if (s->scale > 1) {
        printf("  %-12s  %d.%0*d %s  (%d mV raw)  [%s]\n",
               s->name,
               val / s->scale,
               (s->scale == 10 ? 1 : s->scale == 100 ? 2 : 3),
               (val % s->scale < 0 ? -(val % s->scale) : val % s->scale),
               s->unit, mv,
               s->description);
    } else {
        printf("  %-12s  %d %s  (%d mV raw)  [%s]\n",
               s->name, val, s->unit, mv, s->description);
    }
    return true;
}

void adc_sensors_read_all(void)
{
    if (s_count == 0) {
        printf("No sensors registered.\n");
        return;
    }
    for (int i = 0; i < s_count; i++) {
        print_sensor(i);
    }
}

static int cmd_adc(int argc, char **argv)
{
    if (!core_adc_is_ready()) {
        printf("ADC not initialised\n");
        return 1;
    }

    if (argc >= 2 && (strcmp(argv[1], "?") == 0 || strcmp(argv[1], "help") == 0)) {
        printf("adc list               list registered sensors\n");
        printf("adc read [<name>]      read all sensors, or one by name\n");
        printf("adc raw                GPIO7 raw (0-4095) and mV reading\n");
        printf("adc loop [<ms>]        start background loop (default 1000 ms)\n");
        printf("adc stop               stop the background loop\n");
        printf("adc res [9|10|11|12]   show or set bit-width (default 12)\n");
        printf("adc atten [0|2.5|6|12] show or set attenuation in dB (default 12)\n");
        printf("\n");
        printf("Attenuation vs input range (at 12-bit):\n");
        printf("  0 dB   →  0..950 mV   1LSB≈0.23 mV  (best precision, small range)\n");
        printf("  2.5 dB →  0..1250 mV  1LSB≈0.31 mV\n");
        printf("  6 dB   →  0..1750 mV  1LSB≈0.43 mV\n");
        printf("  12 dB  →  0..3100 mV  1LSB≈0.76 mV  (default, covers 3.3V sensors)\n");
        printf("\n");
        printf("Note: bit-width < 12 does NOT speed up conversion on ESP32-S3.\n");
        printf("      The SAR ADC always runs 12 internal cycles; result is truncated.\n");
        return 0;
    }

    if (argc < 2 || strcmp(argv[1], "read") == 0) {
        /* `adc` or `adc read` — read all */
        if (argc >= 3) {
            /* `adc read <name>` — read one */
            int val;
            esp_err_t err = adc_sensors_read(argv[2], &val);
            if (err == ESP_ERR_NOT_FOUND) {
                printf("Unknown sensor '%s'. Use `adc list` to see registered sensors.\n", argv[2]);
                return 1;
            }
            if (err != ESP_OK) { printf("Read error\n"); return 1; }

            for (int i = 0; i < s_count; i++) {
                if (strcmp(s_sensors[i]->name, argv[2]) == 0) {
                    const adc_sensor_def_t *s = s_sensors[i];
                    if (s->scale > 1)
                        printf("%s: %d.%d %s\n", s->name, val / s->scale,
                               val % s->scale < 0 ? -(val % s->scale) : val % s->scale,
                               s->unit);
                    else
                        printf("%s: %d %s\n", s->name, val, s->unit);
                    break;
                }
            }
            return 0;
        }
        adc_sensors_read_all();
        return 0;
    }

    if (strcmp(argv[1], "list") == 0) {
        if (s_count == 0) { printf("No sensors registered.\n"); return 0; }
        printf("Registered sensors (%d):\n", s_count);
        for (int i = 0; i < s_count; i++) {
            printf("  %-12s  %s  [unit: %s]\n",
                   s_sensors[i]->name,
                   s_sensors[i]->description,
                   s_sensors[i]->unit);
        }
        return 0;
    }

    if (strcmp(argv[1], "raw") == 0) {
        printf("GPIO7  raw=%d  mv=%d\n", core_adc_read_raw(), core_adc_read_mv());
        return 0;
    }

    if (strcmp(argv[1], "res") == 0) {
        if (argc < 3) {
            int bits = 12;
            adc_bitwidth_t bw = core_adc_get_bitwidth();
            if      (bw == ADC_BITWIDTH_9)  bits = 9;
            else if (bw == ADC_BITWIDTH_10) bits = 10;
            else if (bw == ADC_BITWIDTH_11) bits = 11;
            else                             bits = 12;
            printf("Resolution: %d-bit  (raw 0..%d)\n", bits, (1 << bits) - 1);
            printf("Note: lower bit-width does NOT speed up conversion on ESP32-S3.\n");
            printf("Usage: adc res 9|10|11|12\n");
            return 0;
        }
        int bits = atoi(argv[2]);
        adc_bitwidth_t bw;
        switch (bits) {
            case 9:  bw = ADC_BITWIDTH_9;  break;
            case 10: bw = ADC_BITWIDTH_10; break;
            case 11: bw = ADC_BITWIDTH_11; break;
            case 12: bw = ADC_BITWIDTH_12; break;
            default:
                printf("Invalid resolution '%s' — use 9, 10, 11, or 12\n", argv[2]);
                return 1;
        }
        esp_err_t err = core_adc_set_bitwidth(bw);
        if (err != ESP_OK) { printf("Failed: %s\n", esp_err_to_name(err)); return 1; }
        printf("Resolution set to %d-bit (raw 0..%d)\n", bits, (1 << bits) - 1);
        return 0;
    }

    if (strcmp(argv[1], "atten") == 0) {
        static const struct { const char *label; adc_atten_t val; int mv; float lsb; } attens[] = {
            { "0",   ADC_ATTEN_DB_0,   950,  0.23f },
            { "2.5", ADC_ATTEN_DB_2_5, 1250, 0.31f },
            { "6",   ADC_ATTEN_DB_6,   1750, 0.43f },
            { "12",  ADC_ATTEN_DB_12,  3100, 0.76f },
        };
        if (argc < 3) {
            adc_atten_t cur = core_adc_get_atten();
            printf("Attenuation options (input range / LSB at 12-bit):\n");
            for (int i = 0; i < 4; i++) {
                bool active = (attens[i].val == cur);
                printf("  adc atten %-4s  →  0..%4d mV  1LSB≈%.2f mV%s\n",
                       attens[i].label, attens[i].mv, (double)attens[i].lsb,
                       active ? "  ← active" : "");
            }
            return 0;
        }
        for (int i = 0; i < 4; i++) {
            if (strcmp(argv[2], attens[i].label) == 0) {
                esp_err_t err = core_adc_set_atten(attens[i].val);
                if (err != ESP_OK) { printf("Failed: %s\n", esp_err_to_name(err)); return 1; }
                printf("Attenuation: %s dB  →  0..%d mV range  1LSB≈%.2f mV\n",
                       attens[i].label, attens[i].mv, (double)attens[i].lsb);
                return 0;
            }
        }
        printf("Unknown attenuation '%s' — use: 0, 2.5, 6, 12\n", argv[2]);
        return 1;
    }

    if (strcmp(argv[1], "loop") == 0) {
        /* `adc loop [interval_ms]` — start background loop, returns immediately */
        int interval = 1000;
        if (argc >= 3) interval = atoi(argv[2]);
        adc_loop_start(interval);
        return 0;
    }

    if (strcmp(argv[1], "stop") == 0) {
        adc_loop_stop();
        return 0;
    }

    printf("adc [list | read [name] | raw | loop [ms] | stop]\n");
    return 0;
}

void adc_sensors_cli_register(void)
{
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "adc",
        .help    = "ADC sensors: adc list|read|raw|loop|stop|res|atten — 'adc ?' for help",
        .hint    = NULL,
        .func    = &cmd_adc,
    });
}

/*
 * Circuit: 3V3 ── R_fixed(10k) ── GPIO7 ── R_photo ── GND
 *
 * In darkness  R_photo >> R_fixed → GPIO7 ≈ 0 V  → brightness = 0 %
 * In bright light R_photo → 0    → GPIO7 ≈ 3V3  → brightness = 100 %
 *
 * Simple linear mapping: brightness% = pin_mv * 100 / 3100
 */
static int photoresistor_convert(int mv)
{
    int pct = mv * 100 / 3100;
    if (pct < 0)   pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

static const adc_sensor_def_t s_photoresistor_def = {
    .name        = "photo",
    .description = "Photoresistor (10k divider, brighter = higher V)",
    .unit        = "%",
    .scale       = 1,
    .convert     = photoresistor_convert,
};

void adc_sensors_register_photoresistor(const char *name)
{
    /* Allow custom name via a small static pool (up to 4 custom-named instances) */
    static adc_sensor_def_t custom[4];
    static int              n = 0;

    if (!name || strcmp(name, "photo") == 0 || n >= 4) {
        adc_sensors_register(&s_photoresistor_def);
        return;
    }
    custom[n]      = s_photoresistor_def;
    custom[n].name = name;
    adc_sensors_register(&custom[n]);
    n++;
}

/*
 * Circuit: 3V3 ── track-end-A,  GND ── track-end-B,  wiper ── GPIO7
 *
 * Wiper at GND → 0 mV  → 0 %
 * Wiper at 3V3 → 3100 mV → 100 %
 *
 * Returns position in tenths of a percent (scale=10) for 0.1 % resolution.
 */
static int potentiometer_convert(int mv)
{
    int val = mv * 1000 / 3100;   /* 0..1000 = 0.0 .. 100.0 % */
    if (val < 0)    val = 0;
    if (val > 1000) val = 1000;
    return val;
}

static const adc_sensor_def_t s_potentiometer_def = {
    .name        = "pot",
    .description = "Potentiometer / rotary position sensor",
    .unit        = "%",
    .scale       = 10,            /* value is in tenths → display as X.Y % */
    .convert     = potentiometer_convert,
};

void adc_sensors_register_potentiometer(const char *name)
{
    static adc_sensor_def_t custom[4];
    static int              n = 0;

    if (!name || strcmp(name, "pot") == 0 || n >= 4) {
        adc_sensors_register(&s_potentiometer_def);
        return;
    }
    custom[n]      = s_potentiometer_def;
    custom[n].name = name;
    adc_sensors_register(&custom[n]);
    n++;
}
