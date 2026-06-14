#include "ui_state.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include <string.h>

static ui_state_t s_state;
static portMUX_TYPE s_state_mux = portMUX_INITIALIZER_UNLOCKED;

void ui_state_init(void)
{
    memset(&s_state, 0, sizeof(s_state));
    s_state.battery_percent = 255;
    strlcpy(s_state.battery_status, "---", sizeof(s_state.battery_status));
}

ui_state_t *ui_state_get(void)
{
    return &s_state;
}

void ui_state_lock(void)
{
    taskENTER_CRITICAL(&s_state_mux);
}

void ui_state_unlock(void)
{
    taskEXIT_CRITICAL(&s_state_mux);
}

void ui_state_snapshot(ui_state_t *dst)
{
    if (dst == NULL) {
        return;
    }

    ui_state_lock();
    *dst = s_state;
    ui_state_unlock();
}
