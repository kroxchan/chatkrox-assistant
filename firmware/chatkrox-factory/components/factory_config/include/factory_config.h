#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// Call after NVS initialization, before Settings or application installation.
esp_err_t factory_config_migrate(void);
// Call after Settings initializes STA, before system_status starts networking.
// Saves credentials only; never starts/connects Wi-Fi or installs event handlers.
esp_err_t factory_config_migrate_wifi(void);
esp_err_t factory_config_get_preference(const char *key, int32_t *value);
esp_err_t factory_config_set_preference(const char *key, int32_t value);
// Migrated fields live separately in chatkrox_v2, not the factory WS keystore.
// NVS length includes the terminating NUL; short buffers are never truncated.
esp_err_t factory_config_get_string(const char *key, char *out, size_t *size);

#ifdef __cplusplus
}
#endif
