#pragma once
#include "esp_err.h"

/*
 * Register NODE H2 physical interface table with iface_mgr.
 * Call once from app_main after iface_mgr is available.
 */
esp_err_t node_ifaces_init(void);
