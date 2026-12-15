#include "migration.hpp"

#include <cstring>

namespace factory_config {
namespace {
struct Secret {
    LegacyDevice value{};
    ~Secret() {
        volatile unsigned char *bytes = reinterpret_cast<volatile unsigned char *>(&value);
        for (size_t i = 0; i < sizeof(value); ++i) bytes[i] = 0;
    }
};

Result readLegacy(Store &store, LegacyDevice &out)
{
    size_t size = 0;
    Result result = store.blob(nullptr, size);
    if (result != Result::ok) return result;
    if (size != sizeof(LegacyDevice)) return Result::invalid;
    Secret raw;
    result = store.blob(&raw.value, size);
    if (result != Result::ok) return result;
    return decode(&raw.value, size, out) ? Result::ok : Result::invalid;
}

Result copyString(Store &store, const char *key, const char *value)
{
    Result result = store.contains("chatkrox_v2", key);
    if (result == Result::ok) return Result::ok;
    if (result != Result::missing) return result;
    return store.putString("chatkrox_v2", key, value);
}

Result copyPreference(Store &store, const char *key)
{
    Result result = store.contains("storage", key);
    if (result == Result::ok) return Result::ok;
    if (result != Result::missing) return result;
    int32_t value = 0;
    result = store.integer("chatkrox", key, value);
    if (result == Result::missing || result == Result::invalid) return Result::ok;
    if (result != Result::ok) return result;
    if (!validPreference(key, value)) return Result::ok;
    return store.putInteger("storage", key, value);
}

bool validPassword(const char *password, size_t size)
{
    if (size == 0 || (size >= 8 && size <= 63)) return true;
    if (size != 64) return false;
    for (size_t i = 0; i < size; ++i) {
        char c = password[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}
} // namespace

bool decode(const void *blob, size_t size, LegacyDevice &out)
{
    if (blob == nullptr || size != sizeof(LegacyDevice)) return false;
    Secret candidate;
    std::memcpy(&candidate.value, blob, size);
#define BOUNDED(name) \
    if (!std::memchr(candidate.value.name, 0, sizeof(candidate.value.name))) return false
    BOUNDED(ssid); BOUNDED(password); BOUNDED(ws); BOUNDED(access); BOUNDED(account);
    BOUNDED(deepseek); BOUNDED(minimax); BOUNDED(voice); BOUNDED(model); BOUNDED(persona); BOUNDED(engine);
#undef BOUNDED
    out = candidate.value;
    return true;
}

bool validPreference(const char *key, int32_t value)
{
    if (key == nullptr) return false;
    if (std::strcmp(key, "volume") == 0) return value >= 0 && value <= 100;
    if (std::strcmp(key, "brightness") == 0) return value >= 10 && value <= 100;
    return false;
}

Result migrateSettings(Store &store)
{
    Secret legacy;
    Result result = readLegacy(store, legacy.value);
    if (result != Result::ok && result != Result::missing) return result;
    if (result == Result::ok) {
        // The old /voice URL is not a factory-protocol endpoint.
        result = copyString(store, "legacy_ws", legacy.value.ws);
        if (result != Result::ok) return result;
#define COPY(name) \
        result = copyString(store, #name, legacy.value.name); \
        if (result != Result::ok) return result
        COPY(access); COPY(account); COPY(deepseek); COPY(minimax);
        COPY(voice); COPY(model); COPY(persona); COPY(engine);
#undef COPY
    }
    result = copyPreference(store, "volume");
    if (result != Result::ok) return result;
    return copyPreference(store, "brightness");
}

Result migrateWifi(Store &store, Wifi &wifi)
{
    Result result = store.contains("chatkrox_v2", "wifi_migrated");
    if (result == Result::ok) return Result::ok;
    if (result != Result::missing) return result;
    const Result enabled_state = store.contains("storage", "wifi_en");
    if (enabled_state != Result::ok && enabled_state != Result::missing) return enabled_state;

    Secret legacy;
    result = readLegacy(store, legacy.value);
    if (result != Result::ok && result != Result::missing) return result;
    bool saved = false;
    Result wifi_result = wifi.hasSavedNetwork(saved);
    if (wifi_result != Result::ok) return wifi_result;
    if (result == Result::ok && legacy.value.ssid[0] != 0) {
        const size_t ssid_size = std::strlen(legacy.value.ssid);
        const size_t password_size = std::strlen(legacy.value.password);
        if (!validPassword(legacy.value.password, password_size)) return Result::invalid;
        // Old firmware used WIFI_STORAGE_RAM, so driver flash can be stale.
        result = wifi.save(legacy.value.ssid, ssid_size, legacy.value.password, password_size);
        if (result != Result::ok) return result;
        saved = true;
    }
    if (!saved) return Result::ok;
    if (enabled_state == Result::missing) {
        result = store.putInteger("storage", "wifi_en", 1);
        if (result != Result::ok) return result;
    }
    return store.putInteger("chatkrox_v2", "wifi_migrated", 1);
}
} // namespace factory_config
