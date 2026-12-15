#include "migration.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace factory_config;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __func__, __LINE__, #expr); \
    std::exit(1); } } while (0)

struct MemoryStore : Store {
    LegacyDevice legacy{};
    size_t blob_size = sizeof(legacy);
    bool blob_present = true;
    bool read_error = false;
    int fail_write = -1;
    int writes = 0;
    std::map<std::string, std::string> strings;
    std::map<std::string, int32_t> integers;
    MemoryStore() {
        std::strcpy(legacy.ssid, "test-network");
        std::strcpy(legacy.password, "test-password");
        std::strcpy(legacy.ws, "wss://example.invalid/voice");
        std::strcpy(legacy.access, "test-access");
        std::strcpy(legacy.account, "test-account");
        integers["chatkrox/volume"] = 35;
        integers["chatkrox/brightness"] = 60;
    }
    static std::string path(const char *ns, const char *key) {
        return std::string(ns) + "/" + key;
    }
    Result blob(void *out, size_t &size) override {
        if (read_error) return Result::error;
        if (!blob_present) return Result::missing;
        if (!out) { size = blob_size; return Result::ok; }
        if (size < blob_size || blob_size > sizeof(legacy)) return Result::invalid;
        std::memcpy(out, &legacy, blob_size);
        size = blob_size;
        return Result::ok;
    }
    Result contains(const char *ns, const char *key) override {
        if (read_error) return Result::error;
        return strings.count(path(ns, key)) || integers.count(path(ns, key))
            ? Result::ok : Result::missing;
    }
    Result integer(const char *ns, const char *key, int32_t &value) override {
        if (read_error) return Result::error;
        auto it = integers.find(path(ns, key));
        if (it == integers.end())
            return strings.count(path(ns, key)) ? Result::invalid : Result::missing;
        value = it->second;
        return Result::ok;
    }
    bool fail() { return fail_write >= 0 && writes == fail_write; }
    Result putString(const char *ns, const char *key, const char *value) override {
        if (fail()) return Result::error;
        ++writes;
        strings[path(ns, key)] = value;
        return Result::ok;
    }
    Result putInteger(const char *ns, const char *key, int32_t value) override {
        if (fail()) return Result::error;
        ++writes;
        integers[path(ns, key)] = value;
        return Result::ok;
    }
};

struct MemoryWifi : Wifi {
    bool saved = false;
    bool error = false;
    bool save_error = false;
    int writes = 0;
    std::string ssid, password;
    Result hasSavedNetwork(bool &out) override {
        if (error) return Result::error;
        out = saved;
        return Result::ok;
    }
    Result save(const char *s, size_t n, const char *p, size_t m) override {
        if (error || save_error) return Result::error;
        ssid.assign(s, n);
        password.assign(p, m);
        saved = true;
        ++writes;
        return Result::ok;
    }
};

static void exact_size() {
    MemoryStore s;
    LegacyDevice out{};
    CHECK(decode(&s.legacy, sizeof(s.legacy), out));
    CHECK(!decode(nullptr, sizeof(s.legacy), out));
    for (size_t size = 0; size < sizeof(s.legacy); ++size)
        CHECK(!decode(&s.legacy, size, out));
    CHECK(!decode(&s.legacy, sizeof(s.legacy) + 1, out));
    CHECK(!decode(&s.legacy, SIZE_MAX, out));
}

static void every_field_bounded() {
    MemoryStore s;
    const std::vector<std::pair<size_t, size_t>> fields = {
#define FIELD(name) {offsetof(LegacyDevice, name), sizeof(s.legacy.name)}
        FIELD(ssid), FIELD(password), FIELD(ws), FIELD(access), FIELD(account),
        FIELD(deepseek), FIELD(minimax), FIELD(voice), FIELD(model), FIELD(persona), FIELD(engine)
#undef FIELD
    };
    for (auto [offset, capacity] : fields) {
        auto legacy = s.legacy;
        char *field = reinterpret_cast<char *>(&legacy) + offset;
        std::memset(field, 'x', capacity);
        LegacyDevice out{};
        CHECK(!decode(&legacy, sizeof(legacy), out));
        field[capacity - 1] = 0;
        CHECK(decode(&legacy, sizeof(legacy), out));
    }
}

static void migration_preserves_source_and_distinctions() {
    MemoryStore s;
    auto original = s.legacy;
    CHECK(migrateSettings(s) == Result::ok);
    CHECK(s.strings.at("chatkrox_v2/access") == "test-access");
    CHECK(s.strings.at("chatkrox_v2/account") == "test-account");
    CHECK(s.strings.at("chatkrox_v2/legacy_ws") == "wss://example.invalid/voice");
    CHECK(!s.strings.count("chatkrox_v2/ws"));
    CHECK(s.integers.at("storage/volume") == 35);
    CHECK(s.integers.at("storage/brightness") == 60);
    CHECK(std::memcmp(&original, &s.legacy, sizeof(original)) == 0);
    int writes = s.writes;
    CHECK(migrateSettings(s) == Result::ok);
    CHECK(s.writes == writes);
}

static void existing_empty_and_wrong_type_win() {
    MemoryStore s;
    s.strings["board/uuid"] = "existing-identity";
    s.strings["chatkrox_v2/access"] = "";
    s.strings["chatkrox_v2/account"] = "new-account";
    s.integers["chatkrox_v2/voice"] = 7;
    s.integers["storage/volume"] = 0;
    s.strings["storage/brightness"] = "wrong-type-but-preserved";
    CHECK(migrateSettings(s) == Result::ok);
    CHECK(s.strings.at("chatkrox_v2/access").empty());
    CHECK(s.strings.at("chatkrox_v2/account") == "new-account");
    CHECK(!s.strings.count("chatkrox_v2/voice"));
    CHECK(s.integers.at("storage/volume") == 0);
    CHECK(!s.integers.count("storage/brightness"));
    CHECK(s.strings.at("board/uuid") == "existing-identity");
}

static void corrupt_blob_not_migrated() {
    for (size_t size : {size_t(0), sizeof(LegacyDevice)-1, sizeof(LegacyDevice)+1}) {
        MemoryStore s;
        s.blob_size = size;
        CHECK(migrateSettings(s) == Result::invalid);
        CHECK(s.writes == 0);
    }
    MemoryStore s;
    std::memset(s.legacy.persona, 'x', sizeof(s.legacy.persona));
    CHECK(migrateSettings(s) == Result::invalid);
    CHECK(s.writes == 0);
}

static void preferences_bounds_and_missing_blob() {
    CHECK(validPreference("volume", 0));
    CHECK(validPreference("volume", 100));
    CHECK(!validPreference("volume", -1));
    CHECK(!validPreference("volume", 101));
    CHECK(validPreference("brightness", 10));
    CHECK(validPreference("brightness", 100));
    CHECK(!validPreference("brightness", 9));
    CHECK(!validPreference("brightness", 101));
    CHECK(!validPreference("unknown", 50));
    MemoryStore s;
    s.blob_present = false;
    s.integers["chatkrox/volume"] = 0;
    s.integers["chatkrox/brightness"] = 10;
    CHECK(migrateSettings(s) == Result::ok);
    CHECK(s.integers.at("storage/volume") == 0);
    CHECK(s.integers.at("storage/brightness") == 10);
    CHECK(s.strings.empty());
    MemoryStore bad;
    bad.integers["chatkrox/volume"] = 101;
    bad.integers["chatkrox/brightness"] = 9;
    CHECK(migrateSettings(bad) == Result::ok);
    CHECK(!bad.integers.count("storage/volume"));
    CHECK(!bad.integers.count("storage/brightness"));
    MemoryStore maximum;
    maximum.integers["chatkrox/volume"] = 100;
    maximum.integers["chatkrox/brightness"] = 100;
    CHECK(migrateSettings(maximum) == Result::ok);
    CHECK(maximum.integers.at("storage/volume") == 100);
    CHECK(maximum.integers.at("storage/brightness") == 100);
}

static void failed_read_never_means_missing() {
    MemoryStore s;
    s.read_error = true;
    CHECK(migrateSettings(s) == Result::error);
    CHECK(s.writes == 0);
    MemoryWifi wifi;
    CHECK(migrateWifi(s, wifi) == Result::error);
    CHECK(wifi.writes == 0);
}

static void interrupted_writes_retry_without_overwrite() {
    for (int fail_at = 0; fail_at < 11; ++fail_at) {
        MemoryStore s;
        s.fail_write = fail_at;
        CHECK(migrateSettings(s) == Result::error);
        auto original = s.strings;
        s.fail_write = -1;
        CHECK(migrateSettings(s) == Result::ok);
        for (auto &[key, value] : original) CHECK(s.strings.at(key) == value);
        int writes = s.writes;
        CHECK(migrateSettings(s) == Result::ok);
        CHECK(s.writes == writes);
    }
}

static void wifi_persistence_and_explicit_off() {
    MemoryStore s;
    s.integers["storage/wifi_en"] = 0;
    MemoryWifi wifi;
    CHECK(migrateWifi(s, wifi) == Result::ok);
    CHECK(wifi.writes == 1);
    CHECK(wifi.ssid == "test-network");
    CHECK(wifi.password == "test-password");
    CHECK(s.integers.at("storage/wifi_en") == 0);
    CHECK(migrateWifi(s, wifi) == Result::ok);
    CHECK(wifi.writes == 1);
    wifi.saved = false; // User subsequently forgot the migrated network.
    CHECK(migrateWifi(s, wifi) == Result::ok);
    CHECK(wifi.writes == 1);
}

static void wifi_legacy_replaces_stale_driver_only_once() {
    MemoryStore s;
    MemoryWifi wifi;
    wifi.saved = true;
    CHECK(migrateWifi(s, wifi) == Result::ok);
    CHECK(wifi.writes == 1);
    CHECK(wifi.ssid == "test-network");
    CHECK(s.integers.at("storage/wifi_en") == 1);
    std::strcpy(s.legacy.ssid, "changed-legacy");
    CHECK(migrateWifi(s, wifi) == Result::ok);
    CHECK(wifi.writes == 1);
    MemoryStore old_driver_only;
    old_driver_only.blob_present = false;
    MemoryWifi saved_driver;
    saved_driver.saved = true;
    CHECK(migrateWifi(old_driver_only, saved_driver) == Result::ok);
    CHECK(saved_driver.writes == 0);
    CHECK(old_driver_only.integers.at("storage/wifi_en") == 1);
    MemoryStore marked;
    marked.integers["chatkrox_v2/wifi_migrated"] = 1;
    marked.integers["storage/wifi_en"] = 0;
    MemoryWifi new_settings;
    new_settings.saved = true;
    new_settings.ssid = "new-network";
    CHECK(migrateWifi(marked, new_settings) == Result::ok);
    CHECK(new_settings.writes == 0);
    CHECK(new_settings.ssid == "new-network");
    CHECK(marked.writes == 0);
}

static void wifi_bounds_and_open_network() {
    MemoryStore s;
    MemoryWifi wifi;
    std::memset(s.legacy.ssid, 's', 32);
    std::memset(s.legacy.password, 'a', 64); // 64-digit hexadecimal PSK.
    CHECK(migrateWifi(s, wifi) == Result::ok);
    CHECK(wifi.ssid.size() == 32);
    CHECK(wifi.password.size() == 64);
    MemoryStore open;
    MemoryWifi open_wifi;
    open.legacy.password[0] = 0;
    CHECK(migrateWifi(open, open_wifi) == Result::ok);
    CHECK(open_wifi.password.empty());
    for (const char *password : {"short", "zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz"}) {
        MemoryStore bad;
        MemoryWifi bad_wifi;
        std::strcpy(bad.legacy.password, password);
        CHECK(migrateWifi(bad, bad_wifi) == Result::invalid);
        CHECK(bad_wifi.writes == 0);
    }
    MemoryStore empty;
    MemoryWifi empty_wifi;
    empty.legacy.ssid[0] = 0;
    CHECK(migrateWifi(empty, empty_wifi) == Result::ok);
    CHECK(empty_wifi.writes == 0);
    CHECK(!empty.integers.count("storage/wifi_en"));
}

static void wifi_error_and_partial_commit_retry() {
    MemoryStore s;
    MemoryWifi wifi;
    wifi.error = true;
    CHECK(migrateWifi(s, wifi) == Result::error);
    CHECK(s.writes == 0);
    wifi.error = false;
    wifi.save_error = true;
    CHECK(migrateWifi(s, wifi) == Result::error);
    CHECK(s.writes == 0);
    CHECK(wifi.writes == 0);
    wifi.save_error = false;
    s.fail_write = 0;
    CHECK(migrateWifi(s, wifi) == Result::error);
    CHECK(wifi.writes == 1);
    s.fail_write = -1;
    CHECK(migrateWifi(s, wifi) == Result::ok);
    CHECK(wifi.writes == 2); // Retry before the durable marker is expected.
    CHECK(s.integers.at("storage/wifi_en") == 1);
}

int main() {
    exact_size();
    every_field_bounded();
    migration_preserves_source_and_distinctions();
    existing_empty_and_wrong_type_win();
    corrupt_blob_not_migrated();
    preferences_bounds_and_missing_blob();
    failed_read_never_means_missing();
    interrupted_writes_retry_without_overwrite();
    wifi_persistence_and_explicit_off();
    wifi_legacy_replaces_stale_driver_only_once();
    wifi_bounds_and_open_network();
    wifi_error_and_partial_commit_retry();
    std::puts("PASS: 12 migration test groups (synthetic credentials only)");
}
