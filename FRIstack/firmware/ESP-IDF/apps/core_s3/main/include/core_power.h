#pragma once
#include <stdint.h>

typedef enum {
    CORE_CHG_USB_CURRENT_100MA = 0,
    CORE_CHG_USB_CURRENT_500MA,
} core_chg_usb_current_t;

void core_power_init(void);
void core_power_set_usb_current(core_chg_usb_current_t usb_current);
core_chg_usb_current_t core_power_get_usb_current(void);

typedef enum {
    CORE_CHG_TIMER_OFF = 0,
    CORE_CHG_TIMER_ON,
} core_chg_timer_t;

void core_power_set_timer(core_chg_timer_t timer);
core_chg_timer_t core_power_get_timer(void);
