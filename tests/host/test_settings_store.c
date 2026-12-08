#include "settings_store.h"
#include "host_test.h"

#include <string.h>

typedef struct {
    bool present;
    size_t size;
    uint8_t data[64];
    unsigned write_count;
    bool grinder_present;
    size_t grinder_size;
    uint8_t grinder_data[64];
    char grinder_key[24];
    unsigned grinder_write_count;
    bool fail_writes;
} memory_storage_t;

static recipe_storage_result_t memory_storage_read(
    void *context, const char *key, void *output, size_t capacity,
    size_t *actual_size)
{
    memory_storage_t *memory = context;

    if (strcmp(key, "settings.lang") == 0 && memory->present) {
        if (memory->size > capacity) {
            return RECIPE_STORAGE_ERROR;
        }
        memcpy(output, memory->data, memory->size);
        *actual_size = memory->size;
        return RECIPE_STORAGE_OK;
    }
    if (memory->grinder_present &&
        strcmp(key, memory->grinder_key) == 0) {
        if (memory->grinder_size > capacity) {
            return RECIPE_STORAGE_ERROR;
        }
        memcpy(output, memory->grinder_data, memory->grinder_size);
        *actual_size = memory->grinder_size;
        return RECIPE_STORAGE_OK;
    }
    return RECIPE_STORAGE_NOT_FOUND;
}

static recipe_storage_result_t memory_storage_write(
    void *context, const char *key, const void *data, size_t size)
{
    memory_storage_t *memory = context;

    if (memory->fail_writes || size > sizeof(memory->data)) {
        return RECIPE_STORAGE_ERROR;
    }
    if (strcmp(key, "settings.lang") == 0) {
        ++memory->write_count;
        memory->present = true;
        memory->size = size;
        memcpy(memory->data, data, size);
        return RECIPE_STORAGE_OK;
    }
    if (strncmp(key, "settings.", 9) == 0) {
        if (strlen(key) >= sizeof(memory->grinder_key)) {
            return RECIPE_STORAGE_ERROR;
        }
        ++memory->grinder_write_count;
        memory->grinder_present = true;
        memory->grinder_size = size;
        memcpy(memory->grinder_data, data, size);
        strcpy(memory->grinder_key, key);
        return RECIPE_STORAGE_OK;
    }
    return RECIPE_STORAGE_ERROR;
}

static recipe_storage_t memory_storage_interface(memory_storage_t *memory)
{
    return (recipe_storage_t){
        .context = memory,
        .read = memory_storage_read,
        .write = memory_storage_write,
    };
}

static void confirmed_english_is_written_once_and_restored_after_restart(void)
{
    memory_storage_t memory;
    settings_store_t settings;
    settings_store_t restored;
    const recipe_storage_t storage = memory_storage_interface(&memory);

    memset(&memory, 0, sizeof(memory));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&settings, &storage));
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH,
                            settings_store_language(&settings));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_language(&settings,
                                                        I18N_LANGUAGE_EN));
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN,
                            settings_store_language(&settings));
    HOST_TEST_ASSERT_EQ_INT(1, memory.write_count);

    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&restored, &storage));
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN,
                            settings_store_language(&restored));
    HOST_TEST_ASSERT_EQ_INT(1, memory.write_count);
}

static void paired_grinder_address_is_restored_after_restart(void)
{
    memory_storage_t memory;
    settings_store_t settings;
    settings_store_t restored;
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
        .name = "CRYSTAL-E57C",
    };
    const recipe_storage_t storage = memory_storage_interface(&memory);

    memset(&memory, 0, sizeof(memory));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&settings, &storage));
    HOST_TEST_ASSERT_TRUE(!settings_store_has_paired_grinder(&settings));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_paired_grinder(&settings, &paired));
    HOST_TEST_ASSERT_TRUE(settings_store_has_paired_grinder(&settings));
    HOST_TEST_ASSERT_TRUE(strlen(memory.grinder_key) <= 15);
    HOST_TEST_ASSERT_EQ_INT(1, memory.grinder_write_count);

    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&restored, &storage));
    const settings_grinder_t *actual = settings_store_paired_grinder(&restored);
    HOST_TEST_ASSERT_TRUE(actual != NULL);
    if (actual != NULL) {
        HOST_TEST_ASSERT_BYTES(paired.address, actual->address, 6);
        HOST_TEST_ASSERT_EQ_INT(paired.address_type, actual->address_type);
        HOST_TEST_ASSERT_STREQ(paired.name, actual->name);
    }
    HOST_TEST_ASSERT_EQ_INT(1, memory.grinder_write_count);
}

static void invalid_language_is_rejected_without_writing(void)
{
    memory_storage_t memory;
    settings_store_t settings;
    const recipe_storage_t storage = memory_storage_interface(&memory);

    memset(&memory, 0, sizeof(memory));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&settings, &storage));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_INVALID_LANGUAGE,
                            settings_store_set_language(
                                &settings, (i18n_language_t)I18N_LANGUAGE_COUNT));
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH,
                            settings_store_language(&settings));
    HOST_TEST_ASSERT_EQ_INT(0, memory.write_count);
    HOST_TEST_ASSERT_TRUE(!memory.present);
}

static void failed_language_write_keeps_the_current_language(void)
{
    memory_storage_t memory;
    settings_store_t settings;
    const recipe_storage_t storage = memory_storage_interface(&memory);

    memset(&memory, 0, sizeof(memory));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&settings, &storage));
    memory.fail_writes = true;
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_STORAGE_ERROR,
                            settings_store_set_language(&settings,
                                                        I18N_LANGUAGE_EN));
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH,
                            settings_store_language(&settings));
    HOST_TEST_ASSERT_EQ_INT(0, memory.write_count);
    HOST_TEST_ASSERT_TRUE(!memory.present);
}

static void malformed_stored_language_defaults_to_chinese(void)
{
    memory_storage_t memory;
    settings_store_t settings;
    settings_store_t restored;
    const recipe_storage_t storage = memory_storage_interface(&memory);

    memset(&memory, 0, sizeof(memory));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&settings, &storage));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_language(&settings,
                                                        I18N_LANGUAGE_EN));
    memory.data[0] = 99;
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&restored, &storage));
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH,
                            settings_store_language(&restored));

    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_language(&settings,
                                                        I18N_LANGUAGE_EN));
    memory.data[sizeof(uint32_t)] = 99;
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&restored, &storage));
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH,
                            settings_store_language(&restored));

    memory.size = 2;
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&restored, &storage));
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH,
                            settings_store_language(&restored));
}

static void malformed_paired_grinder_is_not_restored(void)
{
    typedef struct {
        uint32_t version;
        settings_grinder_t grinder;
    } stored_grinder_t;
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
        .name = "CRYSTAL-E57C",
    };
    for (unsigned malformed = 0; malformed < 2; ++malformed) {
        memory_storage_t memory;
        settings_store_t settings;
        settings_store_t restored;
        memset(&memory, 0, sizeof(memory));
        const recipe_storage_t storage = memory_storage_interface(&memory);
        settings_store_init(&settings, &storage);
        settings_store_set_paired_grinder(&settings, &paired);
        stored_grinder_t stored;
        memcpy(&stored, memory.grinder_data, sizeof(stored));
        if (malformed == 0) {
            memset(stored.grinder.name, 'X', sizeof(stored.grinder.name));
        } else {
            stored.grinder.address_type = 4;
        }
        memcpy(memory.grinder_data, &stored, sizeof(stored));

        HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                                settings_store_init(&restored, &storage));
        HOST_TEST_ASSERT_TRUE(!settings_store_has_paired_grinder(&restored));
        HOST_TEST_ASSERT_TRUE(settings_store_paired_grinder(&restored) == NULL);
    }
}

int main(void)
{
    HOST_TEST_RUN(confirmed_english_is_written_once_and_restored_after_restart);
    HOST_TEST_RUN(paired_grinder_address_is_restored_after_restart);
    HOST_TEST_RUN(invalid_language_is_rejected_without_writing);
    HOST_TEST_RUN(failed_language_write_keeps_the_current_language);
    HOST_TEST_RUN(malformed_stored_language_defaults_to_chinese);
    HOST_TEST_RUN(malformed_paired_grinder_is_not_restored);

    return host_test_report("settings_store");
}
