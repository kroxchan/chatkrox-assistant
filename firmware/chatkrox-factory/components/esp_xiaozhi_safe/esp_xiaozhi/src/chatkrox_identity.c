#include "chatkrox_identity.h"
#include "esp_random.h"
#include "nvs.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static bool is_hex(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
}

static bool valid_identity_field(const char *value, bool uuid)
{
    const size_t length = uuid ? 36 : 64;
    if (strlen(value) != length) return false;
    for (size_t i = 0; i < length; ++i) {
        const bool separator = uuid && (i == 8 || i == 13 || i == 18 || i == 23);
        const bool valid_hex = is_hex(value[i]) ||
                               (uuid && value[i] >= 'A' && value[i] <= 'F');
        if (separator ? value[i] != '-' : !valid_hex) return false;
    }
    return true;
}

static esp_err_t load_field(nvs_handle_t nvs, const char *key, char *value,
                            size_t capacity, bool uuid, bool *changed)
{
    size_t size = capacity;
    esp_err_t result = nvs_get_str(nvs, key, value, &size);
    if (result != ESP_OK && result != ESP_ERR_NVS_NOT_FOUND) return result;
    if (result == ESP_OK && value[0]) {
        return valid_identity_field(value, uuid) ? ESP_OK : ESP_ERR_INVALID_STATE;
    }
    unsigned char bytes[32];
    const size_t count = uuid ? 16 : 32;
    esp_fill_random(bytes, count);
    if (uuid) {
        bytes[6] = (bytes[6] & 0x0f) | 0x40;
        bytes[8] = (bytes[8] & 0x3f) | 0x80;
    }
    size_t offset = 0;
    const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < count; ++i) {
        if (uuid && (i == 4 || i == 6 || i == 8 || i == 10)) value[offset++] = '-';
        value[offset++] = hex[bytes[i] >> 4];
        value[offset++] = hex[bytes[i] & 15];
    }
    value[offset] = '\0';
    memset(bytes, 0, sizeof(bytes));
    result = nvs_set_str(nvs, key, value);
    if (result == ESP_OK) *changed = true;
    return result;
}

esp_err_t chatkrox_identity_load(chatkrox_identity_t *identity)
{
    if (!identity) return ESP_ERR_INVALID_ARG;
    memset(identity, 0, sizeof(*identity));
    nvs_handle_t handle;
    esp_err_t result = nvs_open("board", NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;
    bool changed = false;
    result = load_field(handle, "uuid", identity->uuid, sizeof(identity->uuid),
                        true, &changed);
    if (result == ESP_OK) {
        result = load_field(handle, "chatkrox_key", identity->secret,
                            sizeof(identity->secret), false, &changed);
    }
    if (result == ESP_OK && changed) result = nvs_commit(handle);
    nvs_close(handle);
    if (result != ESP_OK) memset(identity, 0, sizeof(*identity));
    return result;
}
