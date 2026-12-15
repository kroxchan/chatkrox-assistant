#include "factory_config.h"
#include "migration.hpp"

#include <cstring>
#include "esp_wifi.h"
#include "nvs.h"

namespace {
using factory_config::Result;

Result resultOf(esp_err_t error)
{
    if (error == ESP_OK) return Result::ok;
    if (error == ESP_ERR_NVS_NOT_FOUND) return Result::missing;
    if (error == ESP_ERR_NVS_TYPE_MISMATCH || error == ESP_ERR_NVS_INVALID_LENGTH)
        return Result::invalid;
    return Result::error;
}

struct Handle {
    nvs_handle_t value = 0;
    ~Handle() { if (value) nvs_close(value); }
};

class NvsStore : public factory_config::Store {
public:
    esp_err_t error = ESP_OK;
    Result record(esp_err_t value) { error = value; return resultOf(value); }

    Result blob(void *out, size_t &size) override {
        Handle handle;
        esp_err_t result = nvs_open("chatkrox", NVS_READONLY, &handle.value);
        if (result == ESP_OK) result = nvs_get_blob(handle.value, "device", out, &size);
        return record(result);
    }
    Result contains(const char *space, const char *key) override {
        Handle handle;
        esp_err_t result = nvs_open(space, NVS_READONLY, &handle.value);
        nvs_type_t type;
        if (result == ESP_OK) result = nvs_find_key(handle.value, key, &type);
        return record(result);
    }
    Result integer(const char *space, const char *key, int32_t &value) override {
        Handle handle;
        esp_err_t result = nvs_open(space, NVS_READONLY, &handle.value);
        if (result == ESP_OK) result = nvs_get_i32(handle.value, key, &value);
        return record(result);
    }
    Result putString(const char *space, const char *key, const char *value) override {
        Handle handle;
        esp_err_t result = nvs_open(space, NVS_READWRITE, &handle.value);
        if (result == ESP_OK) result = nvs_set_str(handle.value, key, value);
        if (result == ESP_OK) result = nvs_commit(handle.value);
        return record(result);
    }
    Result putInteger(const char *space, const char *key, int32_t value) override {
        Handle handle;
        esp_err_t result = nvs_open(space, NVS_READWRITE, &handle.value);
        if (result == ESP_OK) result = nvs_set_i32(handle.value, key, value);
        if (result == ESP_OK) result = nvs_commit(handle.value);
        return record(result);
    }
};

struct WifiConfig {
    wifi_config_t value{};
    ~WifiConfig() {
        volatile unsigned char *p = reinterpret_cast<volatile unsigned char *>(&value);
        for (size_t i = 0; i < sizeof(value); ++i) p[i] = 0;
    }
};

class DriverWifi : public factory_config::Wifi {
public:
    esp_err_t error = ESP_OK;
    Result hasSavedNetwork(bool &saved) override {
        WifiConfig config;
        error = esp_wifi_get_config(WIFI_IF_STA, &config.value);
        if (error != ESP_OK) return Result::error;
        saved = config.value.sta.ssid[0] != 0;
        return Result::ok;
    }
    Result save(const char *ssid, size_t ssid_size,
                const char *password, size_t password_size) override {
        WifiConfig config;
        if (ssid_size > sizeof(config.value.sta.ssid) ||
                password_size > sizeof(config.value.sta.password)) return Result::invalid;
        std::memcpy(config.value.sta.ssid, ssid, ssid_size);
        std::memcpy(config.value.sta.password, password, password_size);
        error = esp_wifi_set_storage(WIFI_STORAGE_FLASH);
        if (error == ESP_OK) error = esp_wifi_set_config(WIFI_IF_STA, &config.value);
        return error == ESP_OK ? Result::ok : Result::error;
    }
};

esp_err_t espResult(Result result, esp_err_t detail)
{
    if (result == Result::ok) return ESP_OK;
    if (result == Result::missing) return ESP_ERR_NVS_NOT_FOUND;
    if (result == Result::invalid) return ESP_ERR_INVALID_ARG;
    return detail != ESP_OK ? detail : ESP_FAIL;
}
} // namespace

extern "C" esp_err_t factory_config_migrate(void)
{
    NvsStore store;
    const Result result = factory_config::migrateSettings(store);
    return espResult(result, store.error);
}

extern "C" esp_err_t factory_config_migrate_wifi(void)
{
    NvsStore store;
    DriverWifi wifi;
    const Result result = factory_config::migrateWifi(store, wifi);
    return espResult(result, wifi.error != ESP_OK ? wifi.error : store.error);
}

extern "C" esp_err_t factory_config_get_preference(const char *key, int32_t *value)
{
    if (!key || !value) return ESP_ERR_INVALID_ARG;
    NvsStore store;
    int32_t candidate = 0;
    const Result result = store.integer("storage", key, candidate);
    if (result != Result::ok) return espResult(result, store.error);
    if (!factory_config::validPreference(key, candidate)) return ESP_ERR_INVALID_ARG;
    *value = candidate;
    return ESP_OK;
}

extern "C" esp_err_t factory_config_set_preference(const char *key, int32_t value)
{
    if (!factory_config::validPreference(key, value)) return ESP_ERR_INVALID_ARG;
    NvsStore store;
    const Result result = store.putInteger("storage", key, value);
    return espResult(result, store.error);
}

extern "C" esp_err_t factory_config_get_string(const char *key, char *out, size_t *size)
{
    if (!key || !size) return ESP_ERR_INVALID_ARG;
    Handle handle;
    esp_err_t result = nvs_open("chatkrox_v2", NVS_READONLY, &handle.value);
    if (result == ESP_OK) result = nvs_get_str(handle.value, key, out, size);
    return result;
}
