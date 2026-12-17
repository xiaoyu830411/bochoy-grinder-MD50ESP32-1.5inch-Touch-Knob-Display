#include "recipe_seed.h"
#include "host_test.h"

#include <string.h>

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
} memory_storage_t;

static const recipe_limits_t crystal_limits = {
    .grind = {.minimum = 0, .maximum = 1500},
    .motor = {.minimum = 0, .maximum = 1500},
    .feed = {.minimum = 0, .maximum = 150},
};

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

    if (size > MEMORY_STORAGE_VALUE_CAPACITY) {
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

typedef struct {
    const char *label;
    int32_t grind;
    int32_t motor;
    int32_t feed;
    int32_t weight;
} expected_step_t;

typedef struct {
    const char *id;
    const char *name;
    uint8_t step_count;
    expected_step_t steps[RECIPE_MAX_STEPS];
} expected_recipe_t;

static const expected_recipe_t prototype_recipes[] = {
    {"sandwich", "三明治", 3, {{"细粉", 420, 260, 8, 6}, {"中粉", 680, 300, 12, 8}, {"粗粉", 1040, 340, 18, 6}}},
    {"latte", "拿铁常用", 1, {{"意式", 680, 800, 20, 18}}},
    {"pour-over", "手冲 · 中细", 1, {{"手冲", 540, 650, 20, 20}}},
    {"espresso-dark", "意式深烘", 1, {{"深烘", 610, 760, 20, 18}}},
    {"cold-brew", "冷萃粗磨", 1, {{"冷萃", 1180, 1100, 35, 40}}},
    {"americano", "美式常规", 1, {{"美式", 700, 800, 20, 18}}},
    {"moka", "摩卡壶", 1, {{"细研磨", 480, 620, 18, 16}}},
    {"french", "法压壶", 1, {{"粗研磨", 1240, 920, 30, 30}}},
    {"aeropress", "爱乐压", 1, {{"中细", 560, 540, 15, 15}}},
    {"clever", "聪明杯", 1, {{"中研磨", 760, 680, 22, 22}}},
    {"siphon", "虹吸壶", 1, {{"中细", 590, 680, 22, 22}}},
    {"ice-drip", "冰滴", 1, {{"中粗", 960, 1000, 30, 30}}},
    {"cupping", "杯测", 1, {{"杯测", 820, 420, 12, 12}}},
    {"espresso-light", "浓缩 · 浅烘", 1, {{"浅烘", 520, 800, 20, 19}}},
    {"espresso-medium", "浓缩 · 中烘", 1, {{"中烘", 620, 800, 20, 18}}},
    {"espresso-deep", "浓缩 · 深烘", 1, {{"深烘", 690, 800, 20, 18}}},
    {"pour-light", "手冲 · 浅烘", 1, {{"浅烘", 580, 650, 20, 20}}},
    {"pour-dark", "手冲 · 深烘", 1, {{"深烘", 650, 650, 20, 20}}},
    {"turkish", "土耳其咖啡", 1, {{"极细", 120, 400, 10, 10}}},
    {"drip-bag", "挂耳咖啡", 1, {{"挂耳", 700, 360, 12, 12}}},
    {"temporary", "自由研磨", 1, {{"自由研磨", 750, 500, 16, 16}}},
};

static void assert_recipe_matches(const recipe_t *actual,
                                  const expected_recipe_t *expected)
{
    HOST_TEST_ASSERT_TRUE(actual != NULL);
    if (actual == NULL) {
        return;
    }
    HOST_TEST_ASSERT_STREQ(expected->id, actual->id);
    HOST_TEST_ASSERT_STREQ(expected->name, actual->name);
    HOST_TEST_ASSERT_EQ_INT(expected->step_count, actual->step_count);
    HOST_TEST_ASSERT_TRUE(recipe_validate(actual, &crystal_limits));
    for (uint8_t i = 0; i < expected->step_count && i < actual->step_count; ++i) {
        HOST_TEST_ASSERT_STREQ(expected->steps[i].label, actual->steps[i].label);
        HOST_TEST_ASSERT_EQ_INT(expected->steps[i].grind,
                                actual->steps[i].grind_setting);
        HOST_TEST_ASSERT_EQ_INT(expected->steps[i].motor,
                                actual->steps[i].motor_value);
        HOST_TEST_ASSERT_EQ_INT(expected->steps[i].feed,
                                actual->steps[i].feed_value);
        HOST_TEST_ASSERT_TRUE(actual->steps[i].has_reference_dose);
        HOST_TEST_ASSERT_EQ_INT(expected->steps[i].weight * 10,
                                actual->steps[i].reference_dose_tenths);
    }
}

static void pristine_store_is_seeded_with_every_prototype_recipe(void)
{
    memory_storage_t memory;
    recipe_store_t store;
    const recipe_storage_t storage = memory_storage_interface(&memory);

    memset(&memory, 0, sizeof(memory));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&store, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK, recipe_seed_if_pristine(&store));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_MAX_PERSISTENT,
                            recipe_store_persistent_count(&store));
    for (uint8_t i = 0; i < RECIPE_STORE_MAX_PERSISTENT; ++i) {
        assert_recipe_matches(recipe_store_persistent_at(&store, i),
                              &prototype_recipes[i]);
    }
    assert_recipe_matches(recipe_store_free(&store), &prototype_recipes[20]);
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_PERSISTENT,
                            recipe_store_selection(&store).type);
    HOST_TEST_ASSERT_EQ_INT(0, recipe_store_selection(&store).persistent_index);
}

static void seeding_never_overwrites_existing_recipes_or_an_empty_user_group(void)
{
    memory_storage_t memory;
    recipe_store_t store;
    recipe_store_t restored;
    const recipe_storage_t storage = memory_storage_interface(&memory);

    memset(&memory, 0, sizeof(memory));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&store, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK, recipe_seed_if_pristine(&store));
    if (recipe_store_persistent_count(&store) == 0) {
        return;
    }
    recipe_t edited = *recipe_store_persistent_at(&store, 0);
    strcpy(edited.name, "本机修改");
    edited.steps[0].grind_setting = 900;
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_update_persistent(&store, 0, &edited));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK, recipe_seed_if_pristine(&store));
    assert_recipe_matches(recipe_store_persistent_at(&store, 1),
                          &prototype_recipes[1]);
    HOST_TEST_ASSERT_STREQ("本机修改",
                           recipe_store_persistent_at(&store, 0)->name);
    HOST_TEST_ASSERT_EQ_INT(900,
                            recipe_store_persistent_at(&store, 0)->steps[0].grind_setting);

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&restored, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK, recipe_seed_if_pristine(&restored));
    HOST_TEST_ASSERT_STREQ("本机修改",
                           recipe_store_persistent_at(&restored, 0)->name);

    memset(&memory, 0, sizeof(memory));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&store, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&store, NULL, 0));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK, recipe_seed_if_pristine(&store));
    HOST_TEST_ASSERT_EQ_INT(0, recipe_store_persistent_count(&store));
    HOST_TEST_ASSERT_TRUE(recipe_store_free(&store) == NULL);
}

int main(void)
{
    HOST_TEST_RUN(pristine_store_is_seeded_with_every_prototype_recipe);
    HOST_TEST_RUN(seeding_never_overwrites_existing_recipes_or_an_empty_user_group);

    return host_test_report("recipe_seed");
}
