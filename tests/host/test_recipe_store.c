#include "recipe_store.h"
#include "host_test.h"

#include <string.h>

static const recipe_limits_t crystal_limits = {
    .grind = {.minimum = 0, .maximum = 1500},
    .motor = {.minimum = 0, .maximum = 1500},
    .feed = {.minimum = 0, .maximum = 150},
};

#define MEMORY_STORAGE_VALUES 3
#define MEMORY_STORAGE_VALUE_CAPACITY 32768

typedef struct {
    bool present;
    char key[16];
    size_t size;
    uint8_t data[MEMORY_STORAGE_VALUE_CAPACITY];
} memory_value_t;

typedef struct {
    memory_value_t values[MEMORY_STORAGE_VALUES];
    bool fail_writes;
} memory_storage_t;

static void memory_storage_init(memory_storage_t *memory)
{
    memset(memory, 0, sizeof(*memory));
}

static memory_value_t *memory_storage_find(memory_storage_t *memory,
                                           const char *key)
{
    for (int i = 0; i < MEMORY_STORAGE_VALUES; ++i) {
        if (memory->values[i].present &&
            strcmp(memory->values[i].key, key) == 0) {
            return &memory->values[i];
        }
    }
    return NULL;
}

static recipe_storage_result_t memory_storage_read(
    void *context, const char *key, void *output, size_t capacity,
    size_t *actual_size)
{
    memory_storage_t *memory = context;
    memory_value_t *value = memory_storage_find(memory, key);

    if (value == NULL) {
        return RECIPE_STORAGE_NOT_FOUND;
    }
    if (value->size > capacity) {
        return RECIPE_STORAGE_ERROR;
    }

    memcpy(output, value->data, value->size);
    *actual_size = value->size;
    return RECIPE_STORAGE_OK;
}

static recipe_storage_result_t memory_storage_write(
    void *context, const char *key, const void *data, size_t size)
{
    memory_storage_t *memory = context;
    memory_value_t *value = memory_storage_find(memory, key);

    if (memory->fail_writes || size > MEMORY_STORAGE_VALUE_CAPACITY) {
        return RECIPE_STORAGE_ERROR;
    }
    if (value == NULL) {
        for (int i = 0; i < MEMORY_STORAGE_VALUES; ++i) {
            if (!memory->values[i].present) {
                value = &memory->values[i];
                break;
            }
        }
    }
    if (value == NULL) {
        return RECIPE_STORAGE_ERROR;
    }

    memset(value, 0, sizeof(*value));
    value->present = true;
    strcpy(value->key, key);
    value->size = size;
    memcpy(value->data, data, size);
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

static recipe_t valid_recipe(void)
{
    recipe_t recipe = {
        .id = "recipe-1",
        .source = "app",
        .name = "三明治",
        .step_count = 1,
        .steps = {{
            .label = "细粉",
            .grind_setting = 830,
            .motor_value = 1200,
            .feed_value = 88,
            .has_reference_dose = true,
            .reference_dose_tenths = 180,
        }},
    };

    return recipe;
}

static void recipe_validation_enforces_the_documented_model(void)
{
    recipe_t recipe = valid_recipe();

    HOST_TEST_ASSERT_TRUE(recipe_validate(&recipe, &crystal_limits));

    recipe.step_count = 0;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
    recipe.step_count = RECIPE_MAX_STEPS + 1;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));

    recipe = valid_recipe();
    recipe.steps[0].grind_setting = -1;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
    recipe.steps[0].grind_setting = 1501;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
    recipe = valid_recipe();
    recipe.steps[0].motor_value = -1;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
    recipe.steps[0].motor_value = 1501;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
    recipe = valid_recipe();
    recipe.steps[0].feed_value = -1;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
    recipe.steps[0].feed_value = 151;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));

    recipe = valid_recipe();
    recipe.name[0] = '\0';
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
    strcpy(recipe.name, "\xC0\xAF");
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
    memset(recipe.name, 0, sizeof(recipe.name));
    for (int i = 0; i < 33; ++i) {
        strcat(recipe.name, "细");
    }
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));

    recipe = valid_recipe();
    memset(recipe.steps[0].label, 0, sizeof(recipe.steps[0].label));
    for (int i = 0; i < 33; ++i) {
        strcat(recipe.steps[0].label, "粉");
    }
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));

    recipe = valid_recipe();
    recipe.steps[0].has_reference_dose = false;
    recipe.steps[0].reference_dose_tenths = 0;
    HOST_TEST_ASSERT_TRUE(recipe_validate(&recipe, &crystal_limits));
}

static void reference_dose_validation_uses_only_integer_tenths(void)
{
    recipe_t recipe = valid_recipe();

    HOST_TEST_ASSERT_TRUE(recipe_validate(&recipe, &crystal_limits));
}

static void reference_dose_rejects_zero_tenths_when_present(void)
{
    recipe_t recipe = valid_recipe();

    recipe.steps[0].reference_dose_tenths = 0;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
}

static void reference_dose_enforces_the_200_gram_upper_boundary(void)
{
    recipe_t recipe = valid_recipe();

    recipe.steps[0].reference_dose_tenths = 2000;
    HOST_TEST_ASSERT_TRUE(recipe_validate(&recipe, &crystal_limits));
    recipe.steps[0].reference_dose_tenths = 2001;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
}

static void reference_dose_requires_zero_tenths_when_absent(void)
{
    recipe_t recipe = valid_recipe();

    recipe.steps[0].has_reference_dose = false;
    recipe.steps[0].reference_dose_tenths = 1;
    HOST_TEST_ASSERT_TRUE(!recipe_validate(&recipe, &crystal_limits));
}

static void steps_can_be_added_up_to_five_and_removed_down_to_one(void)
{
    recipe_t recipe = valid_recipe();
    recipe_step_t extra = recipe.steps[0];

    for (int i = 0; i < 4; ++i) {
        extra.grind_setting = 100 + i;
        HOST_TEST_ASSERT_TRUE(recipe_add_step(&recipe, &extra, &crystal_limits));
    }
    HOST_TEST_ASSERT_EQ_INT(5, recipe.step_count);
    HOST_TEST_ASSERT_TRUE(!recipe_add_step(&recipe, &extra, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(5, recipe.step_count);

    HOST_TEST_ASSERT_TRUE(recipe_remove_step(&recipe, 1));
    HOST_TEST_ASSERT_EQ_INT(4, recipe.step_count);
    HOST_TEST_ASSERT_EQ_INT(101, recipe.steps[1].grind_setting);
    HOST_TEST_ASSERT_TRUE(!recipe_remove_step(&recipe, 4));

    HOST_TEST_ASSERT_TRUE(recipe_remove_step(&recipe, 0));
    HOST_TEST_ASSERT_TRUE(recipe_remove_step(&recipe, 0));
    HOST_TEST_ASSERT_TRUE(recipe_remove_step(&recipe, 0));
    HOST_TEST_ASSERT_EQ_INT(1, recipe.step_count);
    HOST_TEST_ASSERT_TRUE(!recipe_remove_step(&recipe, 0));
    HOST_TEST_ASSERT_EQ_INT(1, recipe.step_count);
}

static void assert_persistent_name(const recipe_store_t *store, uint8_t index,
                                   const char *expected)
{
    const recipe_t *recipe = recipe_store_persistent_at(store, index);

    HOST_TEST_ASSERT_TRUE(recipe != NULL);
    if (recipe != NULL) {
        HOST_TEST_ASSERT_STREQ(expected, recipe->name);
    }
}

static void assert_persistent_grind(const recipe_store_t *store, uint8_t index,
                                    int32_t expected)
{
    const recipe_t *recipe = recipe_store_persistent_at(store, index);

    HOST_TEST_ASSERT_TRUE(recipe != NULL);
    if (recipe != NULL) {
        HOST_TEST_ASSERT_EQ_INT(expected, recipe->steps[0].grind_setting);
    }
}

static void persistent_group_replacement_is_atomic_and_persistent(void)
{
    memory_storage_t memory;
    recipe_store_t store;
    recipe_store_t restored;
    const recipe_storage_t storage = memory_storage_interface(&memory);
    recipe_t old_recipe = valid_recipe();
    recipe_t replacement[2] = {valid_recipe(), valid_recipe()};

    memory_storage_init(&memory);
    strcpy(old_recipe.name, "旧方案");
    strcpy(replacement[0].name, "第一段");
    strcpy(replacement[1].name, "第二段");
    replacement[1].steps[0].grind_setting = 1000;

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&store, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, &old_recipe, 1));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, replacement, 2));
    HOST_TEST_ASSERT_EQ_INT(2, recipe_store_persistent_count(&store));
    assert_persistent_name(&store, 0, "第一段");
    assert_persistent_name(&store, 1, "第二段");
    HOST_TEST_ASSERT_TRUE(recipe_store_persistent_at(&store, 2) == NULL);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_TOO_MANY,
                            recipe_store_replace_persistent(&store, replacement, 21));
    recipe_t invalid[2] = {replacement[0], replacement[1]};
    invalid[1].name[0] = '\0';
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_INVALID_RECIPE,
                            recipe_store_replace_persistent(&store, invalid, 2));
    memory.fail_writes = true;
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_STORAGE_ERROR,
                            recipe_store_replace_persistent(&store, &old_recipe, 1));
    memory.fail_writes = false;
    HOST_TEST_ASSERT_EQ_INT(2, recipe_store_persistent_count(&store));
    assert_persistent_name(&store, 0, "第一段");

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&restored, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(2, recipe_store_persistent_count(&restored));
    assert_persistent_grind(&restored, 1, 1000);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, NULL, 0));
    HOST_TEST_ASSERT_EQ_INT(0, recipe_store_persistent_count(&store));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&restored, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(0, recipe_store_persistent_count(&restored));
}

static void assert_free_name(const recipe_store_t *store, const char *expected)
{
    const recipe_t *recipe = recipe_store_free(store);

    HOST_TEST_ASSERT_TRUE(recipe != NULL);
    if (recipe != NULL) {
        HOST_TEST_ASSERT_STREQ(expected, recipe->name);
    }
}

static void persistent_group_uses_format_version_two(void)
{
    memory_storage_t memory;
    recipe_store_t store;
    const recipe_storage_t storage = memory_storage_interface(&memory);
    const recipe_t recipe = valid_recipe();
    uint32_t version = 0;

    memory_storage_init(&memory);
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&store, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, &recipe, 1));
    const memory_value_t *value = memory_storage_find(&memory, "persistent");
    HOST_TEST_ASSERT_TRUE(value != NULL);
    if (value != NULL) {
        memcpy(&version, value->data, sizeof(version));
    }
    HOST_TEST_ASSERT_EQ_INT(2, version);
}

static void free_recipe_is_independent_atomic_and_persistent(void)
{
    memory_storage_t memory;
    recipe_store_t store;
    recipe_store_t restored;
    const recipe_storage_t storage = memory_storage_interface(&memory);
    recipe_t first = valid_recipe();
    recipe_t second = valid_recipe();

    memory_storage_init(&memory);
    strcpy(first.name, "自由一");
    strcpy(second.name, "自由二");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&store, &storage, &crystal_limits));
    HOST_TEST_ASSERT_TRUE(recipe_store_free(&store) == NULL);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_set_free(&store, &first));
    assert_free_name(&store, "自由一");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, &first, 1));
    assert_free_name(&store, "自由一");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_set_free(&store, &second));
    assert_free_name(&store, "自由二");

    second.name[0] = '\0';
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_INVALID_RECIPE,
                            recipe_store_set_free(&store, &second));
    strcpy(second.name, "写入失败");
    memory.fail_writes = true;
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_STORAGE_ERROR,
                            recipe_store_set_free(&store, &second));
    memory.fail_writes = false;
    assert_free_name(&store, "自由二");

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&restored, &storage, &crystal_limits));
    assert_free_name(&restored, "自由二");
}

static void assert_selected_name(const recipe_store_t *store, const char *expected)
{
    const recipe_t *recipe = recipe_store_selected(store);

    HOST_TEST_ASSERT_TRUE(recipe != NULL);
    if (recipe != NULL) {
        HOST_TEST_ASSERT_STREQ(expected, recipe->name);
    }
}

static void selection_is_validated_persistent_and_repaired_after_replacement(void)
{
    memory_storage_t memory;
    recipe_store_t store;
    recipe_store_t restored;
    const recipe_storage_t storage = memory_storage_interface(&memory);
    recipe_t recipes[2] = {valid_recipe(), valid_recipe()};
    recipe_t free_recipe = valid_recipe();
    const recipe_selection_t free_selection = {.type = RECIPE_SELECTION_FREE};
    const recipe_selection_t second_selection = {
        .type = RECIPE_SELECTION_PERSISTENT,
        .persistent_index = 1,
    };

    memory_storage_init(&memory);
    strcpy(recipes[0].name, "持久一");
    strcpy(recipes[1].name, "持久二");
    strcpy(free_recipe.name, "自由");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&store, &storage, &crystal_limits));
    HOST_TEST_ASSERT_TRUE(recipe_store_selected(&store) == NULL);
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_NOT_FOUND,
                            recipe_store_select(&store, free_selection));

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, recipes, 2));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_set_free(&store, &free_recipe));
    assert_selected_name(&store, "持久一");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_select(&store, second_selection));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_PERSISTENT,
                            recipe_store_selection(&store).type);
    HOST_TEST_ASSERT_EQ_INT(1,
                            recipe_store_selection(&store).persistent_index);
    assert_selected_name(&store, "持久二");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_select(&store, free_selection));
    assert_selected_name(&store, "自由");

    const recipe_selection_t invalid_selection = {
        .type = RECIPE_SELECTION_PERSISTENT,
        .persistent_index = 2,
    };
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_NOT_FOUND,
                            recipe_store_select(&store, invalid_selection));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_FREE,
                            recipe_store_selection(&store).type);
    memory.fail_writes = true;
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_STORAGE_ERROR,
                            recipe_store_select(&store, second_selection));
    memory.fail_writes = false;
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_FREE,
                            recipe_store_selection(&store).type);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&restored, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_FREE,
                            recipe_store_selection(&restored).type);
    assert_selected_name(&restored, "自由");

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_select(&store, second_selection));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, recipes, 1));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_PERSISTENT,
                            recipe_store_selection(&store).type);
    HOST_TEST_ASSERT_EQ_INT(0,
                            recipe_store_selection(&store).persistent_index);
    assert_selected_name(&store, "持久一");

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, NULL, 0));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_FREE,
                            recipe_store_selection(&store).type);
    assert_selected_name(&store, "自由");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&restored, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_FREE,
                            recipe_store_selection(&restored).type);
}

static void local_persistent_edit_is_atomic_and_keeps_selection(void)
{
    memory_storage_t memory;
    recipe_store_t store;
    recipe_store_t restored;
    const recipe_storage_t storage = memory_storage_interface(&memory);
    recipe_t recipes[2] = {valid_recipe(), valid_recipe()};
    const recipe_selection_t second = {
        .type = RECIPE_SELECTION_PERSISTENT,
        .persistent_index = 1,
    };

    memory_storage_init(&memory);
    strcpy(recipes[0].name, "未编辑");
    strcpy(recipes[1].name, "原名称");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&store, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, recipes, 2));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_select(&store, second));

    recipe_t edited = recipes[1];
    strcpy(edited.name, "本机编辑");
    edited.steps[0].grind_setting = 950;
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_update_persistent(&store, 1, &edited));
    assert_selected_name(&store, "本机编辑");
    assert_persistent_name(&store, 0, "未编辑");
    assert_persistent_grind(&store, 1, 950);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_NOT_FOUND,
                            recipe_store_update_persistent(&store, 2, &edited));
    edited.name[0] = '\0';
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_INVALID_RECIPE,
                            recipe_store_update_persistent(&store, 1, &edited));
    strcpy(edited.name, "失败");
    memory.fail_writes = true;
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_STORAGE_ERROR,
                            recipe_store_update_persistent(&store, 1, &edited));
    memory.fail_writes = false;
    assert_selected_name(&store, "本机编辑");

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&restored, &storage, &crystal_limits));
    assert_selected_name(&restored, "本机编辑");
    HOST_TEST_ASSERT_EQ_INT(1,
                            recipe_store_selection(&restored).persistent_index);
}

static void pristine_detection_survives_restart_and_treats_an_empty_written_group_as_user_data(void)
{
    memory_storage_t memory;
    recipe_store_t store;
    recipe_store_t restored;
    const recipe_storage_t storage = memory_storage_interface(&memory);
    const recipe_t recipe = valid_recipe();

    memory_storage_init(&memory);
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&store, &storage, &crystal_limits));
    HOST_TEST_ASSERT_TRUE(recipe_store_is_pristine(&store));

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, NULL, 0));
    HOST_TEST_ASSERT_TRUE(!recipe_store_is_pristine(&store));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&restored, &storage, &crystal_limits));
    HOST_TEST_ASSERT_TRUE(!recipe_store_is_pristine(&restored));

    memory_storage_init(&memory);
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&store, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_set_free(&store, &recipe));
    HOST_TEST_ASSERT_TRUE(!recipe_store_is_pristine(&store));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&restored, &storage, &crystal_limits));
    HOST_TEST_ASSERT_TRUE(!recipe_store_is_pristine(&restored));
}

int main(void)
{
    HOST_TEST_RUN(recipe_validation_enforces_the_documented_model);
    HOST_TEST_RUN(reference_dose_validation_uses_only_integer_tenths);
    HOST_TEST_RUN(reference_dose_rejects_zero_tenths_when_present);
    HOST_TEST_RUN(reference_dose_enforces_the_200_gram_upper_boundary);
    HOST_TEST_RUN(reference_dose_requires_zero_tenths_when_absent);
    HOST_TEST_RUN(steps_can_be_added_up_to_five_and_removed_down_to_one);
    HOST_TEST_RUN(persistent_group_replacement_is_atomic_and_persistent);
    HOST_TEST_RUN(persistent_group_uses_format_version_two);
    HOST_TEST_RUN(free_recipe_is_independent_atomic_and_persistent);
    HOST_TEST_RUN(selection_is_validated_persistent_and_repaired_after_replacement);
    HOST_TEST_RUN(local_persistent_edit_is_atomic_and_keeps_selection);
    HOST_TEST_RUN(pristine_detection_survives_restart_and_treats_an_empty_written_group_as_user_data);

    return host_test_report("recipe_store");
}
