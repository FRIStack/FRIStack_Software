#include "core_power.h"
#include "core_pins.h"
#include "driver/gpio.h"
#include "MCP73871.h"

static core_chg_usb_current_t s_usb_current = CORE_CHG_USB_CURRENT_500MA;
static core_chg_timer_t       s_timer        = CORE_CHG_TIMER_OFF;

void core_power_init(void)
{
    // Configure CORE control pins
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << PIN_CHG_USB_CURRENT)
                      | (1ULL << PIN_CHG_TIMER),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);

    core_power_set_usb_current(s_usb_current);
    core_power_set_timer(s_timer);

    // Init MCP73871 driver with CORE-specific pins
    mcp73871_config_t mcp_cfg = {
        .pin_pg    = PIN_CHG_PG,
        .pin_stat1 = PIN_CHG_STAT1,
        .pin_stat2 = PIN_CHG_STAT2,
    };
    ESP_ERROR_CHECK(mcp73871_init(&mcp_cfg));
}

void core_power_set_usb_current(core_chg_usb_current_t usb_current)
{
    s_usb_current = usb_current;
    gpio_set_level(PIN_CHG_USB_CURRENT, usb_current == CORE_CHG_USB_CURRENT_500MA);
}

core_chg_usb_current_t core_power_get_usb_current(void)
{
    return s_usb_current;
}

void core_power_set_timer(core_chg_timer_t timer)
{
    s_timer = timer;
    gpio_set_level(PIN_CHG_TIMER, timer == CORE_CHG_TIMER_OFF);
}

core_chg_timer_t core_power_get_timer(void)
{
    return s_timer;
}