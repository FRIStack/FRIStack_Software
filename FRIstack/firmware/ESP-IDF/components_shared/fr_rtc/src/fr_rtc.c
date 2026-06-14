// components_shared/fr_rtc/fr_rtc.c
#include "fr_rtc.h"

#include "sdkconfig.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "soc/soc_caps.h"

// All RTC clock helpers used below (rtc_clk_32k_enable, rtc_clk_cal,
// RTC_CAL_32K_XTAL, rtc_clk_slow_freq_get / rtc_clk_slow_src_get and the
// matching slow-clock-source enums) are declared in the per-target soc/rtc.h
// exported by esp_hw_support — for S3, C6 and H2 alike.
#include "soc/rtc.h"

#define FR_RTC_SUPPORTED \
    (CONFIG_IDF_TARGET_ESP32S3 || CONFIG_IDF_TARGET_ESP32C6 || CONFIG_IDF_TARGET_ESP32H2)

esp_err_t fr_rtc_enable_32k_xtal(bool enable)
{
#if FR_RTC_SUPPORTED
    rtc_clk_32k_enable(enable);
    vTaskDelay(pdMS_TO_TICKS(300));
    return ESP_OK;
#else
    (void)enable;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

fr_rtc_32k_status_t fr_rtc_get_32k_status(void)
{
    fr_rtc_32k_status_t s = { .slow_clk_src = -1 };

#if CONFIG_IDF_TARGET_ESP32S3
    s.slow_clk_src = (int)rtc_clk_slow_freq_get();
#elif CONFIG_IDF_TARGET_ESP32C6 || CONFIG_IDF_TARGET_ESP32H2
    s.slow_clk_src = (int)rtc_clk_slow_src_get();
#endif

    return s;
}

void fr_rtc_calibrate_32k(const char* tag)
{
    if (!tag) tag = "FR_RTC";

#if FR_RTC_SUPPORTED
    uint32_t cal = 0;
    for (int i = 0; i < 5; i++) {
        cal = rtc_clk_cal(RTC_CAL_32K_XTAL, 100);
        ESP_LOGI(tag, "cal[%d]=%u", i, (unsigned)cal);
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    if (cal == 0) {
        ESP_LOGW(tag, "32k XTAL calibration returned 0 (not running / not present / wiring issue)");
    }
#else
    (void)tag;
#endif
}

void fr_rtc_log_32k_status(const char* tag)
{
    if (!tag) tag = "FR_RTC";

#if FR_RTC_SUPPORTED
    (void)fr_rtc_enable_32k_xtal(true);
    vTaskDelay(pdMS_TO_TICKS(300));

#if CONFIG_IDF_TARGET_ESP32S3
    rtc_slow_freq_t src = rtc_clk_slow_freq_get();
    bool using_xtal = (src == RTC_SLOW_FREQ_32K_XTAL);
#elif CONFIG_IDF_TARGET_ESP32C6 || CONFIG_IDF_TARGET_ESP32H2
    soc_rtc_slow_clk_src_t src = rtc_clk_slow_src_get();
    bool using_xtal = (src == SOC_RTC_SLOW_CLK_SRC_XTAL32K);
#endif

    if (using_xtal) {
        ESP_LOGI(tag, "32k XTAL IS being used as RTC slow clock.");
    } else {
        ESP_LOGW(tag, "32k XTAL is NOT used. slow_clk_src=%d", (int)src);
    }

    fr_rtc_calibrate_32k(tag);
#else
    ESP_LOGW(tag, "32k XTAL helpers not supported on this target");
#endif
}
