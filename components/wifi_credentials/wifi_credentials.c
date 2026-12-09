#include "wifi_credentials.h"

#include <string.h>

#define WIFI_CREDENTIALS_FORMAT_VERSION 1u
#define WIFI_CREDENTIALS_KEY "wifi.cred"

typedef struct {
    uint32_t version;
    wifi_credentials_t credentials;
} wifi_credentials_blob_t;

bool wifi_credentials_valid(const wifi_credentials_t *credentials)
{
    if (credentials == NULL) {
        return false;
    }
    const char *ssid_end = memchr(credentials->ssid, '\0', WIFI_SSID_CAPACITY);
    const char *password_end = memchr(credentials->password, '\0',
                                      WIFI_PASSWORD_CAPACITY);
    if (ssid_end == NULL || password_end == NULL || ssid_end == credentials->ssid) {
        return false;
    }
    const size_t password_length = (size_t)(password_end - credentials->password);
    return password_length == 0 || (password_length >= 8 && password_length <= 63);
}

wifi_credentials_result_t wifi_credentials_store_init(
    wifi_credentials_store_t *store, const recipe_storage_t *storage)
{
    memset(store, 0, sizeof(*store));
    store->storage = *storage;

    wifi_credentials_blob_t blob;
    size_t actual_size = 0;
    const recipe_storage_result_t result = storage->read(
        storage->context, WIFI_CREDENTIALS_KEY, &blob, sizeof(blob), &actual_size);
    if (result == RECIPE_STORAGE_ERROR) {
        return WIFI_CREDENTIALS_STORAGE_ERROR;
    }
    if (result == RECIPE_STORAGE_OK) {
        if (actual_size != sizeof(blob) ||
            blob.version != WIFI_CREDENTIALS_FORMAT_VERSION ||
            !wifi_credentials_valid(&blob.credentials)) {
            return WIFI_CREDENTIALS_STORAGE_ERROR;
        }
        store->credentials = blob.credentials;
        store->has_credentials = true;
    }
    return WIFI_CREDENTIALS_OK;
}

bool wifi_credentials_store_has(const wifi_credentials_store_t *store)
{
    return store->has_credentials;
}

const wifi_credentials_t *wifi_credentials_store_get(
    const wifi_credentials_store_t *store)
{
    return store->has_credentials ? &store->credentials : NULL;
}

wifi_credentials_result_t wifi_credentials_store_save(
    wifi_credentials_store_t *store, const wifi_credentials_t *credentials)
{
    if (!wifi_credentials_valid(credentials)) {
        return WIFI_CREDENTIALS_INVALID;
    }

    const wifi_credentials_blob_t blob = {
        .version = WIFI_CREDENTIALS_FORMAT_VERSION,
        .credentials = *credentials,
    };
    const recipe_storage_result_t result = store->storage.write(
        store->storage.context, WIFI_CREDENTIALS_KEY, &blob, sizeof(blob));
    if (result != RECIPE_STORAGE_OK) {
        return WIFI_CREDENTIALS_STORAGE_ERROR;
    }
    store->credentials = *credentials;
    store->has_credentials = true;
    return WIFI_CREDENTIALS_OK;
}
