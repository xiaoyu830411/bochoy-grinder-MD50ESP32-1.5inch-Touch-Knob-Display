#ifndef I18N_H
#define I18N_H

#include <stdbool.h>
#include <stddef.h>

#define I18N_MAX_KEYS 208
#define I18N_KEY_CAPACITY 64
#define I18N_VALUE_CAPACITY 256

typedef enum {
    I18N_LANGUAGE_ZH = 0,
    I18N_LANGUAGE_EN,
    I18N_LANGUAGE_COUNT
} i18n_language_t;

typedef struct {
    char key[I18N_KEY_CAPACITY];
    char value[I18N_VALUE_CAPACITY];
} i18n_entry_t;

typedef struct {
    i18n_entry_t entries[I18N_MAX_KEYS];
    size_t count;
} i18n_pack_t;

typedef struct {
    i18n_pack_t packs[I18N_LANGUAGE_COUNT];
    i18n_language_t language;
} i18n_t;

void i18n_init(i18n_t *i18n);
bool i18n_load(i18n_t *i18n, i18n_language_t language, const char *text);
bool i18n_set_language(i18n_t *i18n, i18n_language_t language);
const char *i18n_translate(const i18n_t *i18n, const char *key);
bool i18n_key_sets_equal(const i18n_t *i18n);
bool i18n_format(const i18n_t *i18n, const char *key,
                 const char *const *arguments, size_t argument_count,
                 char *output, size_t output_capacity);

#endif
