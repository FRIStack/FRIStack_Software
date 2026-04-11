#include "core_adc.h"
#include "core_pins.h"

#include "esp_log.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

static const char *TAG = "core_adc";

/*
 * GPIO7 = ADC1 channel 6 on ESP32-S3.
 * Pin-to-channel mapping: ADC1_CH0=GPIO1 … ADC1_CH6=GPIO7 … ADC1_CH9=GPIO10.
 *
 * ADC_ATTEN_DB_12 covers 0..~3100 mV input (ESP32-S3 datasheet table).
 * Above ~3.0 V the reading saturates — don't feed more than that to this pin.
 */
#define CORE_ADC_UNIT      ADC_UNIT_1
#define CORE_ADC_CHANNEL   ADC_CHANNEL_6   /* GPIO7 */
#define CORE_ADC_ATTEN     ADC_ATTEN_DB_12

static adc_oneshot_unit_handle_t s_handle    = NULL;
static adc_cali_handle_t         s_cali      = NULL;
static bool                      s_cali_ok   = false;
static float                     s_ratio     = 1.0f;
static bool                      s_ready     = false;
static adc_bitwidth_t            s_bitwidth  = ADC_BITWIDTH_DEFAULT;
static adc_atten_t               s_atten     = CORE_ADC_ATTEN;

/*
 * Try to create a calibration scheme.
 * ESP32-S3 chips with eFuse data support curve-fitting (more accurate).
 * Chips without it fall back to line-fitting (still useful, ~5% error).
 * If neither works the code falls back to a fixed linear approximation.
 */
static void init_calibration(void)
{
    esp_err_t err = ESP_FAIL;

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id  = CORE_ADC_UNIT,
        .chan     = CORE_ADC_CHANNEL,
        .atten   = CORE_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    err = adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "calibration: curve-fitting");
        s_cali_ok = true;
        return;
    }
#endif

#if ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    adc_cali_line_fitting_config_t line_cfg = {
        .unit_id  = CORE_ADC_UNIT,
        .atten    = CORE_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    err = adc_cali_create_scheme_line_fitting(&line_cfg, &s_cali);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "calibration: line-fitting");
        s_cali_ok = true;
        return;
    }
#endif

    /* No calibration — raw-to-mV will use a fixed 3100 mV full-scale constant.
     * Accuracy is ±10-15% but good enough for battery state estimation. */
    ESP_LOGW(TAG, "no calibration data — using linear fallback (less accurate)");
    (void)err;
}

esp_err_t core_adc_init(void)
{
    if (s_ready) return ESP_OK;

    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id  = CORE_ADC_UNIT,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    esp_err_t err = adc_oneshot_new_unit(&unit_cfg, &s_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "adc_oneshot_new_unit failed: %s", esp_err_to_name(err));
        return err;
    }

    adc_oneshot_chan_cfg_t chan_cfg = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten    = CORE_ADC_ATTEN,
    };
    err = adc_oneshot_config_channel(s_handle, CORE_ADC_CHANNEL, &chan_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "adc_oneshot_config_channel failed: %s", esp_err_to_name(err));
        adc_oneshot_del_unit(s_handle);
        s_handle = NULL;
        return err;
    }

    init_calibration();

    ESP_LOGI(TAG, "ADC1 CH%d (GPIO%d) ready, atten=12dB, ratio=%.2f",
             (int)CORE_ADC_CHANNEL, PIN_ADC_1, (double)s_ratio);
    s_ready = true;
    return ESP_OK;
}

bool core_adc_is_ready(void) { return s_ready; }

int core_adc_read_raw(void)
{
    if (!s_ready) return -1;
    int raw;
    if (adc_oneshot_read(s_handle, CORE_ADC_CHANNEL, &raw) != ESP_OK) return -1;
    return raw;
}

int core_adc_read_mv(void)
{
    int raw = core_adc_read_raw();
    if (raw < 0) return -1;

    int pin_mv;
    if (s_cali_ok && s_cali) {
        if (adc_cali_raw_to_voltage(s_cali, raw, &pin_mv) != ESP_OK) {
            /* Calibration call failed unexpectedly — fall through to linear */
            pin_mv = (raw * 3100) / 4095;
        }
    } else {
        /* Linear: 0..4095 raw → 0..3100 mV (worst-case approximation) */
        pin_mv = (raw * 3100) / 4095;
    }

    /* Apply divider ratio. With ratio=1.0 this is a no-op. */
    return (int)(pin_mv * s_ratio);
}

/* Re-apply channel config with current s_bitwidth + s_atten, then recalibrate. */
static esp_err_t reconfigure_channel(void)
{
    adc_oneshot_chan_cfg_t chan_cfg = {
        .bitwidth = s_bitwidth,
        .atten    = s_atten,
    };
    esp_err_t err = adc_oneshot_config_channel(s_handle, CORE_ADC_CHANNEL, &chan_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "reconfigure_channel failed: %s", esp_err_to_name(err));
        return err;
    }

    /* Rebuild calibration for potentially new attenuation */
    if (s_cali_ok && s_cali) {
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
        adc_cali_delete_scheme_curve_fitting(s_cali);
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
        adc_cali_delete_scheme_line_fitting(s_cali);
#endif
        s_cali    = NULL;
        s_cali_ok = false;
    }
    init_calibration();
    return ESP_OK;
}

esp_err_t core_adc_set_bitwidth(adc_bitwidth_t bw)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    s_bitwidth = bw;
    return reconfigure_channel();
}

esp_err_t core_adc_set_atten(adc_atten_t atten)
{
    if (!s_ready) return ESP_ERR_INVALID_STATE;
    s_atten = atten;
    return reconfigure_channel();
}

adc_bitwidth_t core_adc_get_bitwidth(void) { return s_bitwidth; }
adc_atten_t    core_adc_get_atten(void)    { return s_atten; }

void core_adc_set_divider_ratio(float ratio)
{
    if (ratio > 0.0f) s_ratio = ratio;
}

float core_adc_get_divider_ratio(void) { return s_ratio; }
