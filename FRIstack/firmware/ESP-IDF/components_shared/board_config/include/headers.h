#pragma once

// Auto-selects the header connector definitions for the current board target.
// Include this file instead of the board-specific *_headers.h directly.
//
// Dispatches on the IDF target define set by sdkconfig:
//   ESP32-S3  →  FRISTACK CORE  →  core_headers.h
//   ESP32-C6  →  FRISTACK IOT   →  iot_headers.h
//   ESP32-H2  →  FRISTACK NODE  →  node_headers.h

#if defined(CONFIG_IDF_TARGET_ESP32S3)
#   include "core/core_headers.h"
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
#   include "iot/iot_headers.h"
#elif defined(CONFIG_IDF_TARGET_ESP32H2)
#   include "node/node_headers.h"
#else
#   error "headers.h: no header definitions for this IDF target"
#endif
