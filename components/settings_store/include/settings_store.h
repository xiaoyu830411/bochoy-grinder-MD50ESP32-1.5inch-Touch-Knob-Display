#ifndef SETTINGS_STORE_H
#define SETTINGS_STORE_H

#include "i18n.h"
#include "recipe_store.h"

#define SETTINGS_GRINDER_ADDRESS_SIZE 6
#define SETTINGS_GRINDER_NAME_CAPACITY 32

typedef struct {
    uint8_t address[SETTINGS_GRINDER_ADDRESS_SIZE];
    uint8_t address_type;
    char name[SETTINGS_GRINDER_NAME_CAPACITY];
} settings_grinder_t;

typedef enum {
    SETTINGS_STORE_OK = 0,
    SETTINGS_STORE_INVALID_LANGUAGE,
    SETTINGS_STORE_STORAGE_ERROR
} settings_store_result_t;

typedef struct {
    recipe_storage_t storage;
    i18n_language_t language;
    bool has_paired_grinder;
    settings_grinder_t paired_grinder;
} settings_store_t;

settings_store_result_t settings_store_init(
    settings_store_t *settings, const recipe_storage_t *storage);
i18n_language_t settings_store_language(const settings_store_t *settings);
settings_store_result_t settings_store_set_language(
    settings_store_t *settings, i18n_language_t language);
bool settings_store_has_paired_grinder(const settings_store_t *settings);
const settings_grinder_t *settings_store_paired_grinder(
    const settings_store_t *settings);
settings_store_result_t settings_store_set_paired_grinder(
    settings_store_t *settings, const settings_grinder_t *grinder);

#endif
