#ifndef RECIPE_STORE_H
#define RECIPE_STORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RECIPE_STORE_MAX_PERSISTENT 20
#define RECIPE_MAX_STEPS 5
#define RECIPE_MAX_TEXT_CHARS 32
#define RECIPE_UTF8_CAPACITY (RECIPE_MAX_TEXT_CHARS * 4 + 1)
#define RECIPE_ID_CAPACITY 65
#define RECIPE_SOURCE_CAPACITY 32

typedef struct {
    int32_t minimum;
    int32_t maximum;
} recipe_range_t;

typedef struct {
    recipe_range_t grind;
    recipe_range_t motor;
    recipe_range_t feed;
} recipe_limits_t;

typedef struct {
    char label[RECIPE_UTF8_CAPACITY];
    int32_t grind_setting;
    int32_t motor_value;
    int32_t feed_value;
    bool has_reference_dose;
    uint16_t reference_dose_tenths;
} recipe_step_t;

typedef struct {
    char id[RECIPE_ID_CAPACITY];
    char source[RECIPE_SOURCE_CAPACITY];
    char name[RECIPE_UTF8_CAPACITY];
    uint8_t step_count;
    recipe_step_t steps[RECIPE_MAX_STEPS];
} recipe_t;

typedef enum {
    RECIPE_STORAGE_OK = 0,
    RECIPE_STORAGE_NOT_FOUND,
    RECIPE_STORAGE_ERROR
} recipe_storage_result_t;

typedef struct {
    void *context;
    recipe_storage_result_t (*read)(void *context, const char *key,
                                    void *output, size_t capacity,
                                    size_t *actual_size);
    recipe_storage_result_t (*write)(void *context, const char *key,
                                     const void *data, size_t size);
} recipe_storage_t;

typedef enum {
    RECIPE_STORE_OK = 0,
    RECIPE_STORE_TOO_MANY,
    RECIPE_STORE_INVALID_RECIPE,
    RECIPE_STORE_NOT_FOUND,
    RECIPE_STORE_STORAGE_ERROR,
    RECIPE_STORE_FORMAT_ERROR
} recipe_store_result_t;

typedef enum {
    RECIPE_SELECTION_PERSISTENT = 0,
    RECIPE_SELECTION_FREE
} recipe_selection_type_t;

typedef struct {
    recipe_selection_type_t type;
    uint8_t persistent_index;
} recipe_selection_t;

typedef struct {
    recipe_storage_t storage;
    recipe_limits_t limits;
    recipe_t recipes[RECIPE_STORE_MAX_PERSISTENT];
    uint8_t persistent_count;
    recipe_t free_recipe;
    bool has_free_recipe;
    bool persistent_key_present;
    bool free_key_present;
    recipe_selection_t selection;
} recipe_store_t;

bool recipe_validate(const recipe_t *recipe, const recipe_limits_t *limits);
bool recipe_add_step(recipe_t *recipe, const recipe_step_t *step,
                     const recipe_limits_t *limits);
bool recipe_remove_step(recipe_t *recipe, uint8_t index);

recipe_store_result_t recipe_store_init(recipe_store_t *store,
                                        const recipe_storage_t *storage,
                                        const recipe_limits_t *limits);
uint8_t recipe_store_persistent_count(const recipe_store_t *store);
bool recipe_store_is_pristine(const recipe_store_t *store);
const recipe_t *recipe_store_persistent_at(const recipe_store_t *store,
                                           uint8_t index);
recipe_store_result_t recipe_store_replace_persistent(
    recipe_store_t *store, const recipe_t *recipes, uint8_t count);
recipe_store_result_t recipe_store_update_persistent(
    recipe_store_t *store, uint8_t index, const recipe_t *recipe);
const recipe_t *recipe_store_free(const recipe_store_t *store);
recipe_store_result_t recipe_store_set_free(recipe_store_t *store,
                                            const recipe_t *recipe);
recipe_selection_t recipe_store_selection(const recipe_store_t *store);
recipe_store_result_t recipe_store_select(recipe_store_t *store,
                                          recipe_selection_t selection);
const recipe_t *recipe_store_selected(const recipe_store_t *store);

#endif
