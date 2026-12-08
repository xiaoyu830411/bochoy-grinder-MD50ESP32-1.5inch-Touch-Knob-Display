#include "settings_store.h"

#include <string.h>

#define SETTINGS_STORE_FORMAT_VERSION 1u
#define SETTINGS_STORE_LANGUAGE_KEY "settings.lang"
#define SETTINGS_STORE_GRINDER_FORMAT_VERSION 1u
#define SETTINGS_STORE_GRINDER_KEY "settings.grndr"

typedef struct {
    uint32_t version;
    i18n_language_t language;
} settings_language_blob_t;

typedef struct {
    uint32_t version;
    settings_grinder_t grinder;
} settings_grinder_blob_t;

settings_store_result_t settings_store_init(
    settings_store_t *settings, const recipe_storage_t *storage)
{
    settings_language_blob_t blob;
    settings_grinder_blob_t grinder_blob;
    size_t actual_size = 0;

    settings->storage = *storage;
    settings->language = I18N_LANGUAGE_ZH;
    settings->has_paired_grinder = false;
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

    actual_size = 0;
    const recipe_storage_result_t grinder_result = storage->read(
        storage->context, SETTINGS_STORE_GRINDER_KEY, &grinder_blob,
        sizeof(grinder_blob), &actual_size);
    if (grinder_result == RECIPE_STORAGE_ERROR) {
        return SETTINGS_STORE_STORAGE_ERROR;
    }
    if (grinder_result == RECIPE_STORAGE_OK &&
        actual_size == sizeof(grinder_blob) &&
        grinder_blob.version == SETTINGS_STORE_GRINDER_FORMAT_VERSION &&
        grinder_blob.grinder.address_type <= 3 &&
        memchr(grinder_blob.grinder.name, '\0',
               SETTINGS_GRINDER_NAME_CAPACITY) != NULL) {
        settings->paired_grinder = grinder_blob.grinder;
        settings->has_paired_grinder = true;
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

bool settings_store_has_paired_grinder(const settings_store_t *settings)
{
    return settings->has_paired_grinder;
}

const settings_grinder_t *settings_store_paired_grinder(
    const settings_store_t *settings)
{
    return settings->has_paired_grinder ? &settings->paired_grinder : NULL;
}

settings_store_result_t settings_store_set_paired_grinder(
    settings_store_t *settings, const settings_grinder_t *grinder)
{
    const settings_grinder_blob_t blob = {
        .version = SETTINGS_STORE_GRINDER_FORMAT_VERSION,
        .grinder = *grinder,
    };
    const recipe_storage_result_t result = settings->storage.write(
        settings->storage.context, SETTINGS_STORE_GRINDER_KEY, &blob,
        sizeof(blob));
    if (result != RECIPE_STORAGE_OK) {
        return SETTINGS_STORE_STORAGE_ERROR;
    }
    settings->paired_grinder = *grinder;
    settings->has_paired_grinder = true;
    return SETTINGS_STORE_OK;
}
