#include "settings_store.h"
#include "host_test.h"

#include <string.h>

typedef struct {
    bool present;
    size_t size;
    uint8_t data[64];
    unsigned write_count;
    bool fail_writes;
} memory_storage_t;

static recipe_storage_result_t memory_storage_read(
    void *context, const char *key, void *output, size_t capacity,
    size_t *actual_size)
{
    memory_storage_t *memory = context;

    if (strcmp(key, "settings.lang") != 0 || !memory->present) {
        return RECIPE_STORAGE_NOT_FOUND;
    }
    if (memory->size > capacity) {
        return RECIPE_STORAGE_ERROR;
    }
    memcpy(output, memory->data, memory->size);
    *actual_size = memory->size;
    return RECIPE_STORAGE_OK;
}

static recipe_storage_result_t memory_storage_write(
    void *context, const char *key, const void *data, size_t size)
{
    memory_storage_t *memory = context;

    if (memory->fail_writes || strcmp(key, "settings.lang") != 0 ||
        size > sizeof(memory->data)) {
        return RECIPE_STORAGE_ERROR;
    }
    ++memory->write_count;
    memory->present = true;
    memory->size = size;
    memcpy(memory->data, data, size);
    return RECIPE_STORAGE_OK;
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

int main(void)
{
    HOST_TEST_RUN(confirmed_english_is_written_once_and_restored_after_restart);
    HOST_TEST_RUN(invalid_language_is_rejected_without_writing);
    HOST_TEST_RUN(failed_language_write_keeps_the_current_language);
    HOST_TEST_RUN(malformed_stored_language_defaults_to_chinese);

    return host_test_report("settings_store");
}
