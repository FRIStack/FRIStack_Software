#include "core_i2s_cli.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#include "esp_console.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "bus_i2s.h"
#include "sph0645.h"
#include "core_pins.h"

#define TAG "i2s_cli"

/* Konfigurácia */
#define I2S_BITS          16
#define I2S_BUF_FRAMES    128
#define TONE_HZ           440
#define TONE_AMPLITUDE    8000

static TaskHandle_t s_task = NULL;
static bool s_stress_running = false;

/* --- Pôvodný STD TX Task upravený pre premenlivú frekvenciu --- */
static void i2s_stress_tx_task(void *arg)
{
    uint32_t rates[] = {8000, 16000, 32000, 44100, 48000, 88200, 96000, 192000};
    int rate_idx = 0;
    int num_rates = sizeof(rates) / sizeof(rates[0]);

    while (s_stress_running && rate_idx < num_rates) {
        uint32_t current_rate = rates[rate_idx];
        printf("\n[STRESS] >>> TEST RÝCHLOSTI: %lu Hz <<<\n", current_rate);

        bus_i2s_config_t cfg = {
            .mode            = BUS_I2S_MODE_STD,
            .dir             = BUS_I2S_DIR_TX,
            .slave           = false,
            .gpio_bclk       = PIN_I2S_BCLK,
            .gpio_ws         = PIN_I2S_LRCK,
            .gpio_dout       = PIN_I2S_DOUT,
            .sample_rate_hz  = current_rate,
            .bits_per_sample = I2S_BITS,
            .channels        = 1,
            .dma_buf_len     = 256,
            .dma_buf_count   = 8,
        };

        if (bus_i2s_init(&cfg) != ESP_OK) {
            printf("[STRESS] Fail pri %lu Hz\n", current_rate);
            break;
        }

        float phase = 0.0f;
        float phase_inc = 2.0f * (float)M_PI * TONE_HZ / current_rate;
        TickType_t start_tick = xTaskGetTickCount();

        // 10 sekúnd vysielania tónu
        while (s_stress_running && (xTaskGetTickCount() - start_tick) < pdMS_TO_TICKS(10000)) {
            int16_t buf[I2S_BUF_FRAMES];
            for (int i = 0; i < I2S_BUF_FRAMES; i++) {
                buf[i] = (int16_t)(TONE_AMPLITUDE * sinf(phase));
                phase += phase_inc;
                if (phase >= 2.0f * (float)M_PI) phase -= 2.0f * (float)M_PI;
            }
            size_t written;
            bus_i2s_write(buf, sizeof(buf), &written, portMAX_DELAY);
        }

        bus_i2s_deinit();
        vTaskDelay(pdMS_TO_TICKS(500));
        rate_idx++;
    }
    printf("[STRESS] Koniec testu.\n");
    s_stress_running = false;
    s_task = NULL;
    vTaskDelete(NULL);
}

/* --- Tvoj pôvodný PDM RX Task --- */
static void i2s_pdm_rx_task(void *arg) {
    static int16_t buf[I2S_BUF_FRAMES];
    int16_t peak = 0; uint32_t total_samp = 0;
    TickType_t last_print = xTaskGetTickCount();
    while (true) {
        size_t bytes_read = 0;
        if (bus_i2s_read(buf, sizeof(buf), &bytes_read, pdMS_TO_TICKS(200)) == ESP_OK) {
            int samples = (int)(bytes_read / sizeof(int16_t));
            for (int i = 0; i < samples; i++) {
                int16_t s = abs(buf[i]);
                if (s > peak) peak = s;
            }
            total_samp += samples;
        }
        if ((xTaskGetTickCount() - last_print) >= pdMS_TO_TICKS(1000)) {
            printf("[i2s_pdm] samples/s: %u peak: %d\n", (unsigned)total_samp, (int)peak);
            peak = 0; total_samp = 0; last_print = xTaskGetTickCount();
        }
    }
}

#define MIC_BUF_SAMPLES 256

static TaskHandle_t s_mic_task = NULL;
static bool s_mic_running = false;

static void mic_monitor_task(void *arg)
{
    static int32_t buf[MIC_BUF_SAMPLES];

    while (s_mic_running) {
        size_t got = 0;
        if (sph0645_read_pcm(buf, MIC_BUF_SAMPLES, &got,
                             pdMS_TO_TICKS(300)) == ESP_OK && got > 0) {
            /* compute RMS from pcm values (already shifted) */
            uint64_t sum_sq = 0;
            for (size_t i = 0; i < got; i++) {
                sum_sq += (uint64_t)((int64_t)buf[i] * buf[i]);
            }
            uint32_t rms = (uint32_t)sqrtf((float)(sum_sq / got));
            /* simple bar: scale rms (0-131071) to 40 chars */
            int bar = (int)(rms * 40UL / 131071);
            printf("[mic] rms=%6lu |", (unsigned long)rms);
            for (int i = 0; i < bar && i < 40; i++) putchar('#');
            putchar('\n');
        }
    }
    sph0645_deinit();
    s_mic_task = NULL;
    vTaskDelete(NULL);
}

/* ------------------------------------------------------------------ */

static int cmd_i2s(int argc, char **argv) {
    if (argc < 2) return 1;

    if (!strcmp(argv[1], "mic")) {
        if (s_mic_running) { printf("already running\n"); return 0; }
        sph0645_config_t mc = {
            .gpio_bclk      = PIN_I2S_BCLK,
            .gpio_ws        = PIN_I2S_LRCK,
            .gpio_din       = PIN_I2S_DIN,
            .sample_rate_hz = 16000,
        };
        if (sph0645_init(&mc) != ESP_OK) { printf("sph0645_init failed\n"); return 1; }
        s_mic_running = true;
        xTaskCreate(mic_monitor_task, "mic_mon", 4096, NULL, 5, &s_mic_task);
    } else if (!strcmp(argv[1], "micstop")) {
        s_mic_running = false;
    } else if (!strcmp(argv[1], "stress")) {
        if (s_stress_running) return 0;
        s_stress_running = true;
        xTaskCreate(i2s_stress_tx_task, "stress_tx", 4096, NULL, 5, &s_task);
    } else if (!strcmp(argv[1], "stop")) {
        s_stress_running = false;
        if (bus_i2s_is_ready()) bus_i2s_deinit();
        if (s_task) { vTaskDelete(s_task); s_task = NULL; }
    } else if (!strcmp(argv[1], "pdm")) {
        // Tvoj pôvodný PDM štart
        bus_i2s_config_t cfg = { .mode = BUS_I2S_MODE_PDM, .dir = BUS_I2S_DIR_RX, .slave = false,
            .gpio_bclk = PIN_I2S_LRCK, .gpio_din = PIN_I2S_DIN, .sample_rate_hz = 16000, 
            .bits_per_sample = 16, .channels = 1, .dma_buf_len = 256, .dma_buf_count = 8 };
        bus_i2s_init(&cfg);
        xTaskCreate(i2s_pdm_rx_task, "pdm_rx", 4096, NULL, 5, &s_task);
    }
    return 0;
}

void core_i2s_cli_register(void) {
    esp_console_cmd_register(&(esp_console_cmd_t){
        .command = "i2s",
        .help    = "I2S: mic | micstop | stress | pdm | stop",
        .func    = &cmd_i2s,
    });
}