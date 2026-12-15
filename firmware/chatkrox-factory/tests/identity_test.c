#include "chatkrox_identity.h"
#include "nvs.h"
#include <assert.h>
#include <stdbool.h>
#include <string.h>

static char saved_uuid[80], saved_secret[80], pending_uuid[80], pending_secret[80];
static int commits, writes, random_calls, fail_read, fail_commit, opened;
esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *handle) {
    assert(strcmp(ns, "board") == 0 && mode == NVS_READWRITE);
    opened++; *handle = 1;
    strcpy(pending_uuid, saved_uuid); strcpy(pending_secret, saved_secret);
    return ESP_OK;
}
esp_err_t nvs_get_str(nvs_handle_t h, const char *key, char *out, size_t *size) {
    assert(h == 1);
    if (fail_read) return ESP_FAIL;
    const char *value = strcmp(key, "uuid") == 0 ? saved_uuid : saved_secret;
    if (!value[0]) return ESP_ERR_NVS_NOT_FOUND;
    if (*size < strlen(value) + 1) return ESP_ERR_NVS_INVALID_LENGTH;
    strcpy(out, value); *size = strlen(value) + 1;
    return ESP_OK;
}
esp_err_t nvs_set_str(nvs_handle_t h, const char *key, const char *value) {
    assert(h == 1); writes++;
    strcpy(strcmp(key, "uuid") == 0 ? pending_uuid : pending_secret, value);
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h) {
    assert(h == 1); commits++;
    if (fail_commit) return ESP_FAIL;
    strcpy(saved_uuid, pending_uuid); strcpy(saved_secret, pending_secret);
    return ESP_OK;
}
void nvs_close(nvs_handle_t h) { assert(h == 1); opened--; }
void esp_fill_random(void *buffer, size_t size) {
    random_calls++;
    for (size_t i = 0; i < size; ++i) ((unsigned char *)buffer)[i] = (i + random_calls);
}
static void reset(void) {
    saved_uuid[0] = saved_secret[0] = 0;
    commits = writes = random_calls = fail_read = fail_commit = opened = 0;
}
int main(void) {
    chatkrox_identity_t identity, second;
    reset();
    assert(chatkrox_identity_load(&identity) == ESP_OK);
    assert(strlen(identity.uuid) == 36 && identity.uuid[14] == '4');
    assert(strlen(identity.secret) == 64 && commits == 1 && writes == 2);
    assert(random_calls == 2 && opened == 0);
    assert(chatkrox_identity_load(&second) == ESP_OK);
    assert(memcmp(&identity, &second, sizeof(identity)) == 0);
    assert(commits == 1 && writes == 2 && random_calls == 2);
    // Upgrading an existing UUID adds a secret without replacing the UUID.
    saved_secret[0] = 0;
    assert(chatkrox_identity_load(&second) == ESP_OK);
    assert(strcmp(identity.uuid, second.uuid) == 0);
    assert(writes == 3);
    strcpy(saved_uuid, "ABCDEF12-ABCD-4ABC-8DEF-ABCDEF123456");
    assert(chatkrox_identity_load(&second) == ESP_OK);
    assert(strcmp(second.uuid, saved_uuid) == 0 && writes == 3);
    // Read failure must not silently generate/rebind another identity.
    fail_read = 1;
    assert(chatkrox_identity_load(&second) == ESP_FAIL);
    assert(!second.uuid[0] && !second.secret[0] && writes == 3);
    assert(opened == 0);
    reset(); fail_commit = 1;
    assert(chatkrox_identity_load(&second) == ESP_FAIL);
    assert(!second.uuid[0] && !second.secret[0] && !saved_uuid[0]);
    assert(opened == 0);
    reset(); strcpy(saved_uuid, "invalid-existing-id");
    assert(chatkrox_identity_load(&second) == ESP_ERR_INVALID_STATE);
    assert(writes == 0 && random_calls == 0);
    assert(chatkrox_identity_load(NULL) == ESP_ERR_INVALID_ARG);
}
