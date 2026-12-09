#include "wifi_credentials.h"

#include "host_test.h"

#include <string.h>

#define TEST_RECORD_CAPACITY 128

typedef struct {
    char key[32];
    uint8_t data[TEST_RECORD_CAPACITY];
    size_t size;
    bool present;
} test_record_t;

typedef struct {
    test_record_t records[4];
    unsigned write_calls;
} test_storage_t;

static recipe_storage_result_t test_read(void *context, const char *key,
                                         void *output, size_t capacity,
                                         size_t *actual_size)
{
    test_storage_t *storage = context;
    for (size_t i = 0; i < 4; ++i) {
        test_record_t *record = &storage->records[i];
        if (record->present && strcmp(record->key, key) == 0) {
            if (capacity < record->size) {
                return RECIPE_STORAGE_ERROR;
            }
            memcpy(output, record->data, record->size);
            *actual_size = record->size;
            return RECIPE_STORAGE_OK;
        }
    }
    return RECIPE_STORAGE_NOT_FOUND;
}

static recipe_storage_result_t test_write(void *context, const char *key,
                                          const void *data, size_t size)
{
    test_storage_t *storage = context;
    test_record_t *record = NULL;
    ++storage->write_calls;
    if (size > TEST_RECORD_CAPACITY || strlen(key) > 15 ||
        strlen(key) >= sizeof(record->key)) {
        return RECIPE_STORAGE_ERROR;
    }
    for (size_t i = 0; i < 4; ++i) {
        if (storage->records[i].present &&
            strcmp(storage->records[i].key, key) == 0) {
            record = &storage->records[i];
            break;
        }
        if (record == NULL && !storage->records[i].present) {
            record = &storage->records[i];
        }
    }
    if (record == NULL) {
        return RECIPE_STORAGE_ERROR;
    }
    memset(record, 0, sizeof(*record));
    strcpy(record->key, key);
    memcpy(record->data, data, size);
    record->size = size;
    record->present = true;
    return RECIPE_STORAGE_OK;
}

static const recipe_storage_t *test_storage_interface(test_storage_t *storage)
{
    static recipe_storage_t interface;
    memset(storage, 0, sizeof(*storage));
    interface = (recipe_storage_t){
        .context = storage,
        .read = test_read,
        .write = test_write,
    };
    return &interface;
}

static void saved_credentials_restore_from_their_independent_versioned_record(void)
{
    test_storage_t storage;
    const recipe_storage_t *interface = test_storage_interface(&storage);
    wifi_credentials_store_t store;
    wifi_credentials_store_t restored;
    const wifi_credentials_t credentials = {
        .ssid = "HomeWiFi",
        .password = "secret-password",
    };

    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_init(&store, interface));
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&store, &credentials));
    HOST_TEST_ASSERT_EQ_INT(1, storage.write_calls);
    HOST_TEST_ASSERT_STREQ("wifi.cred", storage.records[0].key);

    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_init(&restored, interface));
    HOST_TEST_ASSERT_TRUE(wifi_credentials_store_has(&restored));
    const wifi_credentials_t *loaded = wifi_credentials_store_get(&restored);
    HOST_TEST_ASSERT_TRUE(loaded != NULL);
    if (loaded != NULL) {
        HOST_TEST_ASSERT_STREQ("HomeWiFi", loaded->ssid);
        HOST_TEST_ASSERT_STREQ("secret-password", loaded->password);
    }
}

int main(void)
{
    HOST_TEST_RUN(saved_credentials_restore_from_their_independent_versioned_record);
    return host_test_report("wifi_credentials");
}
