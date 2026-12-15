#pragma once
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    char uuid[37];
    char secret[65];
} chatkrox_identity_t;
/* Called by the serialized app control path before opening any transport.
 * Outputs are usable only after successful durable storage. Never log secret. */
esp_err_t chatkrox_identity_load(chatkrox_identity_t *identity);
#ifdef __cplusplus
}
#endif
