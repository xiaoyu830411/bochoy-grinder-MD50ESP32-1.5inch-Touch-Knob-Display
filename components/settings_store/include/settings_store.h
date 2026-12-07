#ifndef SETTINGS_STORE_H
#define SETTINGS_STORE_H

#include "i18n.h"
#include "recipe_store.h"

typedef enum {
    SETTINGS_STORE_OK = 0,
    SETTINGS_STORE_INVALID_LANGUAGE,
    SETTINGS_STORE_STORAGE_ERROR
} settings_store_result_t;

typedef struct {
    recipe_storage_t storage;
    i18n_language_t language;
} settings_store_t;

settings_store_result_t settings_store_init(
    settings_store_t *settings, const recipe_storage_t *storage);
i18n_language_t settings_store_language(const settings_store_t *settings);
settings_store_result_t settings_store_set_language(
    settings_store_t *settings, i18n_language_t language);

#endif
