#ifndef MICROPIXEL_PLATFORM_MEMORY_BUNDLEFS_HEAP_H
#define MICROPIXEL_PLATFORM_MEMORY_BUNDLEFS_HEAP_H

#include "esp_heap_caps.h"
#include "sdkconfig.h"

// Keep PSRAM-only allocations on PSRAM boards (and host builds) so Catalog and
// work buffers never silently spill into internal SRAM. On no-PSRAM ESP targets
// (e.g. ESP32-C3/C5/C6), allocate from regular 8-bit internal RAM.
#if !defined(ESP_PLATFORM) || defined(CONFIG_SPIRAM)
#define MICROPIXEL_BUNDLEFS_BUFFER_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#else
#define MICROPIXEL_BUNDLEFS_BUFFER_CAPS (MALLOC_CAP_8BIT)
#endif

// Scale mapping cache metadata tables down on no-PSRAM targets to preserve SRAM
// while keeping full capacity on PSRAM and host builds.
#if defined(ESP_PLATFORM) && !defined(CONFIG_SPIRAM)
#define MICROPIXEL_BUNDLEFS_WINDOW_CAPACITY 16U
#define MICROPIXEL_BUNDLEFS_LEASE_CAPACITY 32U
#else
#define MICROPIXEL_BUNDLEFS_WINDOW_CAPACITY 64U
#define MICROPIXEL_BUNDLEFS_LEASE_CAPACITY 256U
#endif

#endif
