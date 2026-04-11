#pragma once
#include <stdbool.h>

typedef enum {
  USB_PATH_CORE = 0,
  USB_PATH_HD   = 1,
} usb_path_t;

void usb_mux_init(void);
void usb_mux_set(usb_path_t path);
usb_path_t usb_mux_get_cached(void);
