#include "recipe_store.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static bool text_is_valid_utf8(const char *text, size_t capacity,
                               size_t minimum_characters,
                               size_t maximum_characters)
{
    size_t offset = 0;
    size_t characters = 0;

    while (offset < capacity && text[offset] != '\0') {
        const unsigned char first = (unsigned char)text[offset];
        size_t length;
        uint32_t codepoint;
        uint32_t minimum_codepoint;

        if (first <= 0x7F) {
            length = 1;
            codepoint = first;
            minimum_codepoint = 0;
        } else if (first >= 0xC2 && first <= 0xDF) {
            length = 2;
            codepoint = first & 0x1F;
            minimum_codepoint = 0x80;
        } else if (first >= 0xE0 && first <= 0xEF) {
            length = 3;
            codepoint = first & 0x0F;
            minimum_codepoint = 0x800;
        } else if (first >= 0xF0 && first <= 0xF4) {
            length = 4;
            codepoint = first & 0x07;
            minimum_codepoint = 0x10000;
        } else {
            return false;
        }

        for (size_t i = 1; i < length; ++i) {
            if (offset + i >= capacity) {
                return false;
            }
            const unsigned char continuation = (unsigned char)text[offset + i];
            if ((continuation & 0xC0) != 0x80) {
                return false;
            }
            codepoint = (codepoint << 6) | (continuation & 0x3F);
        }

        if (codepoint < minimum_codepoint || codepoint > 0x10FFFF ||
            (codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
            return false;
        }

        offset += length;
        ++characters;
        if (characters > maximum_characters) {
            return false;
        }
    }

    return offset < capacity && characters >= minimum_characters;
}

static bool value_in_range(int32_t value, recipe_range_t range)
{
    return value >= range.minimum && value <= range.maximum;
}

static bool step_is_valid(const recipe_step_t *step, const recipe_limits_t *limits)
{
    return text_is_valid_utf8(step->label, sizeof(step->label), 0,
                              RECIPE_MAX_TEXT_CHARS) &&
           value_in_range(step->grind_setting, limits->grind) &&
           value_in_range(step->motor_value, limits->motor) &&
           value_in_range(step->feed_value, limits->feed) &&
           ((!step->has_reference_dose &&
             step->reference_dose_tenths == 0) ||
            (step->has_reference_dose &&
             step->reference_dose_tenths > 0 &&
             step->reference_dose_tenths <= 2000));
}

bool recipe_validate(const recipe_t *recipe, const recipe_limits_t *limits)
{
    if (!text_is_valid_utf8(recipe->id, sizeof(recipe->id), 0,
                            sizeof(recipe->id) - 1) ||
        !text_is_valid_utf8(recipe->source, sizeof(recipe->source), 0,
                            sizeof(recipe->source) - 1) ||
        !text_is_valid_utf8(recipe->name, sizeof(recipe->name), 1,
                            RECIPE_MAX_TEXT_CHARS) ||
        recipe->step_count == 0 || recipe->step_count > RECIPE_MAX_STEPS) {
        return false;
    }

    for (uint8_t i = 0; i < recipe->step_count; ++i) {
        const recipe_step_t *step = &recipe->steps[i];

        if (!step_is_valid(step, limits)) {
            return false;
        }
    }

    return true;
}

bool recipe_add_step(recipe_t *recipe, const recipe_step_t *step,
                     const recipe_limits_t *limits)
{
    if (recipe->step_count >= RECIPE_MAX_STEPS ||
        !step_is_valid(step, limits)) {
        return false;
    }

    recipe->steps[recipe->step_count] = *step;
    ++recipe->step_count;
    return true;
}

bool recipe_remove_step(recipe_t *recipe, uint8_t index)
{
    if (recipe->step_count <= 1 || index >= recipe->step_count) {
        return false;
    }

    --recipe->step_count;
    if (index < recipe->step_count) {
        memmove(&recipe->steps[index], &recipe->steps[index + 1],
                (recipe->step_count - index) * sizeof(recipe->steps[0]));
    }
    memset(&recipe->steps[recipe->step_count], 0,
           sizeof(recipe->steps[recipe->step_count]));
    return true;
}

#define RECIPE_STORE_FORMAT_VERSION 2
#define RECIPE_STORE_PERSISTENT_KEY "persistent"
#define RECIPE_STORE_FREE_KEY "free"
#define RECIPE_STORE_SELECTION_KEY "selection"

typedef struct {
    uint32_t version;
    recipe_selection_t selection;
} selection_blob_t;
typedef struct {
    uint32_t version;
    bool present;
    recipe_t recipe;
} free_blob_t;
typedef struct {
    uint32_t version;
    uint8_t count;
    recipe_t recipes[RECIPE_STORE_MAX_PERSISTENT];
} persistent_blob_t;

static bool persistent_blob_is_valid(const persistent_blob_t *blob, size_t size,
                                     const recipe_limits_t *limits)
{
    if (size != sizeof(*blob) || blob->version != RECIPE_STORE_FORMAT_VERSION ||
        blob->count > RECIPE_STORE_MAX_PERSISTENT) {
        return false;
    }

    for (uint8_t i = 0; i < blob->count; ++i) {
        if (!recipe_validate(&blob->recipes[i], limits)) {
            return false;
        }
    }
    return true;
}

static bool selection_is_valid(const recipe_store_t *store,
                               recipe_selection_t selection)
{
    if (selection.type == RECIPE_SELECTION_FREE) {
        return store->has_free_recipe;
    }
    return selection.type == RECIPE_SELECTION_PERSISTENT &&
           selection.persistent_index < store->persistent_count;
}

static void normalize_selection(recipe_store_t *store)
{
    if (selection_is_valid(store, store->selection)) {
        return;
    }

    if (store->persistent_count > 0) {
        store->selection = (recipe_selection_t){
            .type = RECIPE_SELECTION_PERSISTENT,
            .persistent_index = 0,
        };
    } else if (store->has_free_recipe) {
        store->selection = (recipe_selection_t){
            .type = RECIPE_SELECTION_FREE,
        };
    } else {
        store->selection = (recipe_selection_t){
            .type = RECIPE_SELECTION_PERSISTENT,
            .persistent_index = 0,
        };
    }
}

static recipe_store_result_t load_persistent(recipe_store_t *store)
{
    persistent_blob_t *blob = malloc(sizeof(*blob) + 1024);
    if (blob == NULL) {
        return RECIPE_STORE_STORAGE_ERROR;
    }

    size_t actual_size = 0;
    const recipe_storage_result_t read_result = store->storage.read(
        store->storage.context, RECIPE_STORE_PERSISTENT_KEY, blob, sizeof(*blob) + 1024,
        &actual_size);
    if (read_result == RECIPE_STORAGE_NOT_FOUND) {
        free(blob);
        return RECIPE_STORE_OK;
    }
    if (read_result != RECIPE_STORAGE_OK) {
        free(blob);
        return RECIPE_STORE_STORAGE_ERROR;
    }
    if (actual_size != sizeof(*blob) ||
        blob->version != RECIPE_STORE_FORMAT_VERSION) {
        free(blob);
        return RECIPE_STORE_FORMAT_ERROR;
    }
    if (!persistent_blob_is_valid(blob, actual_size, &store->limits)) {
        free(blob);
        return RECIPE_STORE_STORAGE_ERROR;
    }

    store->persistent_count = blob->count;
    memcpy(store->recipes, blob->recipes, sizeof(store->recipes));
    store->persistent_key_present = true;
    free(blob);
    return RECIPE_STORE_OK;
}

static recipe_store_result_t load_free(recipe_store_t *store)
{
    free_blob_t *blob = malloc(sizeof(*blob) + 1024);
    if (blob == NULL) {
        return RECIPE_STORE_STORAGE_ERROR;
    }

    size_t actual_size = 0;
    const recipe_storage_result_t read_result = store->storage.read(
        store->storage.context, RECIPE_STORE_FREE_KEY, blob, sizeof(*blob) + 1024,
        &actual_size);

    if (read_result == RECIPE_STORAGE_NOT_FOUND) {
        free(blob);
        return RECIPE_STORE_OK;
    }
    if (read_result != RECIPE_STORAGE_OK) {
        free(blob);
        return RECIPE_STORE_STORAGE_ERROR;
    }
    if (actual_size != sizeof(*blob) ||
        blob->version != RECIPE_STORE_FORMAT_VERSION) {
        free(blob);
        return RECIPE_STORE_FORMAT_ERROR;
    }
    if (blob->present && !recipe_validate(&blob->recipe, &store->limits)) {
        free(blob);
        return RECIPE_STORE_STORAGE_ERROR;
    }

    store->has_free_recipe = blob->present;
    store->free_recipe = blob->recipe;
    store->free_key_present = true;
    free(blob);
    return RECIPE_STORE_OK;
}

static recipe_store_result_t load_selection(recipe_store_t *store)
{
    selection_blob_t blob;
    size_t actual_size = 0;
    const recipe_storage_result_t read_result = store->storage.read(
        store->storage.context, RECIPE_STORE_SELECTION_KEY, &blob, sizeof(blob),
        &actual_size);

    if (read_result == RECIPE_STORAGE_OK) {
        if (actual_size != sizeof(blob) ||
            blob.version != RECIPE_STORE_FORMAT_VERSION) {
            return RECIPE_STORE_FORMAT_ERROR;
        }
        store->selection = blob.selection;
    } else if (read_result != RECIPE_STORAGE_NOT_FOUND) {
        return RECIPE_STORE_STORAGE_ERROR;
    }

    normalize_selection(store);
    return RECIPE_STORE_OK;
}

recipe_store_result_t recipe_store_init(recipe_store_t *store,
                                        const recipe_storage_t *storage,
                                        const recipe_limits_t *limits)
{
    memset(store, 0, sizeof(*store));
    store->storage = *storage;
    store->limits = *limits;

    const recipe_store_result_t persistent_result = load_persistent(store);
    if (persistent_result != RECIPE_STORE_OK) {
        return persistent_result;
    }
    const recipe_store_result_t free_result = load_free(store);
    if (free_result != RECIPE_STORE_OK) {
        return free_result;
    }
    return load_selection(store);
}

uint8_t recipe_store_persistent_count(const recipe_store_t *store)
{
    return store->persistent_count;
}

bool recipe_store_is_pristine(const recipe_store_t *store)
{
    return !store->persistent_key_present && !store->free_key_present;
}

const recipe_t *recipe_store_persistent_at(const recipe_store_t *store,
                                           uint8_t index)
{
    if (index >= store->persistent_count) {
        return NULL;
    }
    return &store->recipes[index];
}

recipe_store_result_t recipe_store_replace_persistent(
    recipe_store_t *store, const recipe_t *recipes, uint8_t count)
{
    if (count > RECIPE_STORE_MAX_PERSISTENT) {
        return RECIPE_STORE_TOO_MANY;
    }
    if (count > 0 && recipes == NULL) {
        return RECIPE_STORE_INVALID_RECIPE;
    }
    for (uint8_t i = 0; i < count; ++i) {
        if (!recipe_validate(&recipes[i], &store->limits)) {
            return RECIPE_STORE_INVALID_RECIPE;
        }
    }

    persistent_blob_t *blob = calloc(1, sizeof(*blob));
    if (blob == NULL) {
        return RECIPE_STORE_STORAGE_ERROR;
    }
    blob->version = RECIPE_STORE_FORMAT_VERSION;
    blob->count = count;
    if (count > 0) {
        memcpy(blob->recipes, recipes, count * sizeof(recipes[0]));
    }

    const recipe_storage_result_t write_result = store->storage.write(
        store->storage.context, RECIPE_STORE_PERSISTENT_KEY, blob, sizeof(*blob));
    if (write_result != RECIPE_STORAGE_OK) {
        free(blob);
        return RECIPE_STORE_STORAGE_ERROR;
    }

    store->persistent_count = count;
    memcpy(store->recipes, blob->recipes, sizeof(store->recipes));
    store->persistent_key_present = true;
    normalize_selection(store);
    free(blob);
    return RECIPE_STORE_OK;
}

recipe_store_result_t recipe_store_update_persistent(
    recipe_store_t *store, uint8_t index, const recipe_t *recipe)
{
    if (index >= store->persistent_count) {
        return RECIPE_STORE_NOT_FOUND;
    }
    if (recipe == NULL) {
        return RECIPE_STORE_INVALID_RECIPE;
    }

    recipe_t *updated = malloc(store->persistent_count * sizeof(*updated));
    if (updated == NULL) {
        return RECIPE_STORE_STORAGE_ERROR;
    }
    memcpy(updated, store->recipes,
           store->persistent_count * sizeof(*updated));
    updated[index] = *recipe;
    const recipe_store_result_t result = recipe_store_replace_persistent(
        store, updated, store->persistent_count);
    free(updated);
    return result;
}

const recipe_t *recipe_store_free(const recipe_store_t *store)
{
    return store->has_free_recipe ? &store->free_recipe : NULL;
}

recipe_store_result_t recipe_store_set_free(recipe_store_t *store,
                                            const recipe_t *recipe)
{
    if (recipe == NULL || !recipe_validate(recipe, &store->limits)) {
        return RECIPE_STORE_INVALID_RECIPE;
    }

    const free_blob_t blob = {
        .version = RECIPE_STORE_FORMAT_VERSION,
        .present = true,
        .recipe = *recipe,
    };
    const recipe_storage_result_t write_result = store->storage.write(
        store->storage.context, RECIPE_STORE_FREE_KEY, &blob, sizeof(blob));
    if (write_result != RECIPE_STORAGE_OK) {
        return RECIPE_STORE_STORAGE_ERROR;
    }

    store->has_free_recipe = true;
    store->free_recipe = *recipe;
    store->free_key_present = true;
    normalize_selection(store);
    return RECIPE_STORE_OK;
}

recipe_selection_t recipe_store_selection(const recipe_store_t *store)
{
    return store->selection;
}

recipe_store_result_t recipe_store_select(recipe_store_t *store,
                                          recipe_selection_t selection)
{
    if (!selection_is_valid(store, selection)) {
        return RECIPE_STORE_NOT_FOUND;
    }

    const selection_blob_t blob = {
        .version = RECIPE_STORE_FORMAT_VERSION,
        .selection = selection,
    };
    const recipe_storage_result_t write_result = store->storage.write(
        store->storage.context, RECIPE_STORE_SELECTION_KEY, &blob, sizeof(blob));
    if (write_result != RECIPE_STORAGE_OK) {
        return RECIPE_STORE_STORAGE_ERROR;
    }

    store->selection = selection;
    return RECIPE_STORE_OK;
}

const recipe_t *recipe_store_selected(const recipe_store_t *store)
{
    if (!selection_is_valid(store, store->selection)) {
        return NULL;
    }
    if (store->selection.type == RECIPE_SELECTION_FREE) {
        return &store->free_recipe;
    }
    return &store->recipes[store->selection.persistent_index];
}
