#include "settings_store.h"

#define SETTINGS_STORE_FORMAT_VERSION 1u
#define SETTINGS_STORE_LANGUAGE_KEY "settings.lang"

typedef struct {
    uint32_t version;
    i18n_language_t language;
} settings_language_blob_t;

settings_store_result_t settings_store_init(
    settings_store_t *settings, const recipe_storage_t *storage)
{
    settings_language_blob_t blob;
    size_t actual_size = 0;

    settings->storage = *storage;
    settings->language = I18N_LANGUAGE_ZH;
    const recipe_storage_result_t result = storage->read(
        storage->context, SETTINGS_STORE_LANGUAGE_KEY, &blob, sizeof(blob),
        &actual_size);
    if (result == RECIPE_STORAGE_ERROR) {
        return SETTINGS_STORE_STORAGE_ERROR;
    }
    if (result == RECIPE_STORAGE_OK && actual_size == sizeof(blob) &&
        blob.version == SETTINGS_STORE_FORMAT_VERSION &&
        blob.language >= I18N_LANGUAGE_ZH &&
        blob.language < I18N_LANGUAGE_COUNT) {
        settings->language = blob.language;
    }
    return SETTINGS_STORE_OK;
}

i18n_language_t settings_store_language(const settings_store_t *settings)
{
    return settings->language;
}

settings_store_result_t settings_store_set_language(
    settings_store_t *settings, i18n_language_t language)
{
    if (language < I18N_LANGUAGE_ZH || language >= I18N_LANGUAGE_COUNT) {
        return SETTINGS_STORE_INVALID_LANGUAGE;
    }

    const settings_language_blob_t blob = {
        .version = SETTINGS_STORE_FORMAT_VERSION,
        .language = language,
    };
    const recipe_storage_result_t result = settings->storage.write(
        settings->storage.context, SETTINGS_STORE_LANGUAGE_KEY, &blob,
        sizeof(blob));
    if (result != RECIPE_STORAGE_OK) {
        return SETTINGS_STORE_STORAGE_ERROR;
    }
    settings->language = language;
    return SETTINGS_STORE_OK;
}
