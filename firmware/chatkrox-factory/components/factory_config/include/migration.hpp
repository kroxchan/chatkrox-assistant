#pragma once

#include <cstddef>
#include <cstdint>

namespace factory_config {

// Exact byte layout of the old device_config_t; no padding or version header.
struct LegacyDevice {
    char ssid[33], password[65], ws[256], access[201], account[65];
    char deepseek[201], minimax[401], voice[201], model[81], persona[1025], engine[16];
};
static_assert(sizeof(LegacyDevice) == 2545, "Legacy NVS ABI changed");

enum class Result { ok, missing, invalid, error };

class Store {
public:
    virtual ~Store() = default;
    virtual Result blob(void *out, size_t &size) = 0;
    // Presence checks must distinguish missing from wrong type and read errors.
    virtual Result contains(const char *space, const char *key) = 0;
    virtual Result integer(const char *space, const char *key, int32_t &value) = 0;
    // Successful writes include durable commit.
    virtual Result putString(const char *space, const char *key, const char *value) = 0;
    virtual Result putInteger(const char *space, const char *key, int32_t value) = 0;
};

class Wifi {
public:
    virtual ~Wifi() = default;
    virtual Result hasSavedNetwork(bool &saved) = 0;
    virtual Result save(const char *ssid, size_t ssid_length,
                        const char *password, size_t password_length) = 0;
};

bool decode(const void *blob, size_t size, LegacyDevice &out);
Result migrateSettings(Store &store);
Result migrateWifi(Store &store, Wifi &wifi);
bool validPreference(const char *key, int32_t value);

} // namespace factory_config
