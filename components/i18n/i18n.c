#include "i18n.h"

#include <stdlib.h>
#include <string.h>

void i18n_init(i18n_t *i18n)
{
    memset(i18n, 0, sizeof(*i18n));
    i18n->language = I18N_LANGUAGE_ZH;
}

static void trim_span(const char **start, size_t *length)
{
    while (*length > 0 &&
           ((*start)[0] == ' ' || (*start)[0] == '\t' ||
            (*start)[0] == '\r')) {
        ++*start;
        --*length;
    }
    while (*length > 0 &&
           ((*start)[*length - 1] == ' ' ||
            (*start)[*length - 1] == '\t' ||
            (*start)[*length - 1] == '\r')) {
        --*length;
    }
}

static bool key_is_valid(const char *key, size_t length)
{
    bool segment_has_character = false;

    if (length == 0) {
        return false;
    }
    for (size_t i = 0; i < length; ++i) {
        if (key[i] == '.') {
            if (!segment_has_character) {
                return false;
            }
            segment_has_character = false;
        } else if ((key[i] >= 'a' && key[i] <= 'z') ||
                   (key[i] >= '0' && key[i] <= '9')) {
            segment_has_character = true;
        } else {
            return false;
        }
    }
    return segment_has_character;
}

static bool key_is_duplicate(const i18n_pack_t *pack, const char *key,
                             size_t length)
{
    for (size_t i = 0; i < pack->count; ++i) {
        if (strlen(pack->entries[i].key) == length &&
            memcmp(pack->entries[i].key, key, length) == 0) {
            return true;
        }
    }
    return false;
}

static bool decode_value(char *output, const char *input, size_t length)
{
    size_t output_length = 0;

    for (size_t i = 0; i < length; ++i) {
        char decoded = input[i];
        if (decoded == '\\') {
            if (++i >= length) {
                return false;
            }
            switch (input[i]) {
            case 'n':
                decoded = '\n';
                break;
            case 'r':
                decoded = '\r';
                break;
            case 't':
                decoded = '\t';
                break;
            case '\\':
            case '=':
            case '#':
            case ';':
                decoded = input[i];
                break;
            default:
                return false;
            }
        }
        if (output_length + 1 >= I18N_VALUE_CAPACITY) {
            return false;
        }
        output[output_length++] = decoded;
    }
    output[output_length] = '\0';
    return true;
}

static bool parse_line(i18n_pack_t *pack, const char *start, size_t length)
{
    trim_span(&start, &length);
    if (length == 0 || start[0] == '#' || start[0] == ';') {
        return true;
    }

    const char *equals = memchr(start, '=', length);
    if (equals == NULL) {
        return false;
    }
    const char *value = equals + 1;
    size_t key_length = (size_t)(equals - start);
    size_t value_length = length - key_length - 1;
    trim_span(&start, &key_length);
    trim_span(&value, &value_length);
    if (!key_is_valid(start, key_length) ||
        key_length >= I18N_KEY_CAPACITY || pack->count >= I18N_MAX_KEYS ||
        key_is_duplicate(pack, start, key_length)) {
        return false;
    }

    i18n_entry_t *entry = &pack->entries[pack->count];
    memcpy(entry->key, start, key_length);
    if (!decode_value(entry->value, value, value_length)) {
        return false;
    }
    ++pack->count;
    return true;
}

bool i18n_load(i18n_t *i18n, i18n_language_t language, const char *text)
{
    if (language < 0 || language >= I18N_LANGUAGE_COUNT || text == NULL) {
        return false;
    }

    i18n_pack_t *pack = calloc(1, sizeof(*pack));
    if (pack == NULL) {
        return false;
    }
    const char *cursor = text;
    while (*cursor != '\0') {
        const char *newline = strchr(cursor, '\n');
        const char *end = newline == NULL ? cursor + strlen(cursor) : newline;
        if (!parse_line(pack, cursor, (size_t)(end - cursor))) {
            free(pack);
            return false;
        }
        if (newline == NULL) {
            break;
        }
        cursor = newline + 1;
    }

    i18n->packs[language] = *pack;
    free(pack);
    return true;
}

bool i18n_set_language(i18n_t *i18n, i18n_language_t language)
{
    if (language < 0 || language >= I18N_LANGUAGE_COUNT) {
        return false;
    }
    i18n->language = language;
    return true;
}

static const char *find_translation(const i18n_pack_t *pack, const char *key)
{
    for (size_t i = 0; i < pack->count; ++i) {
        if (strcmp(pack->entries[i].key, key) == 0) {
            return pack->entries[i].value;
        }
    }
    return NULL;
}

const char *i18n_translate(const i18n_t *i18n, const char *key)
{
    const char *value = find_translation(&i18n->packs[i18n->language], key);
    if (value == NULL && i18n->language != I18N_LANGUAGE_EN) {
        value = find_translation(&i18n->packs[I18N_LANGUAGE_EN], key);
    }
    return value == NULL ? key : value;
}

bool i18n_key_sets_equal(const i18n_t *i18n)
{
    const i18n_pack_t *chinese = &i18n->packs[I18N_LANGUAGE_ZH];
    const i18n_pack_t *english = &i18n->packs[I18N_LANGUAGE_EN];

    if (chinese->count != english->count) {
        return false;
    }
    for (size_t i = 0; i < chinese->count; ++i) {
        if (find_translation(english, chinese->entries[i].key) == NULL) {
            return false;
        }
    }
    return true;
}

static bool append_output(char *output, size_t capacity, size_t *length,
                          const char *text, size_t text_length)
{
    if (text_length >= capacity - *length) {
        return false;
    }
    memcpy(output + *length, text, text_length);
    *length += text_length;
    output[*length] = '\0';
    return true;
}

bool i18n_format(const i18n_t *i18n, const char *key,
                 const char *const *arguments, size_t argument_count,
                 char *output, size_t output_capacity)
{
    if (output == NULL || output_capacity == 0 || key == NULL ||
        (argument_count > 0 && arguments == NULL)) {
        return false;
    }
    output[0] = '\0';

    const char *text = i18n_translate(i18n, key);
    size_t output_length = 0;
    size_t i = 0;
    while (text[i] != '\0') {
        if (text[i] == '{' && text[i + 1] >= '0' && text[i + 1] <= '9') {
            size_t end = i + 1;
            size_t argument_index = 0;
            while (text[end] >= '0' && text[end] <= '9') {
                const size_t digit = (size_t)(text[end] - '0');
                if (argument_index > ((size_t)-1 - digit) / 10) {
                    goto fail;
                }
                argument_index = argument_index * 10 + digit;
                ++end;
            }
            if (text[end] == '}') {
                if (argument_index >= argument_count ||
                    arguments[argument_index] == NULL) {
                    goto fail;
                }
                const char *argument = arguments[argument_index];
                if (!append_output(output, output_capacity, &output_length,
                                   argument, strlen(argument))) {
                    goto fail;
                }
                i = end + 1;
                continue;
            }
        }
        if (!append_output(output, output_capacity, &output_length, text + i, 1)) {
            goto fail;
        }
        ++i;
    }
    return true;

fail:
    output[0] = '\0';
    return false;
}
