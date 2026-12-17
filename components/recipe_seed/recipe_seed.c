#include "recipe_seed.h"

#define SEED_STEP(label_value, grind_value, motor_arg, feed_arg, weight_value) \
    {                                                                            \
        .label = label_value, .grind_setting = grind_value,                      \
        .motor_value = motor_arg, .feed_value = feed_arg,                        \
        .has_reference_dose = true, .reference_dose_tenths = weight_value * 10,   \
    }

static const recipe_t persistent_seeds[RECIPE_STORE_MAX_PERSISTENT] = {
    {
        .id = "sandwich", .source = "prototype", .name = "三明治", .step_count = 3,
        .steps = {
            SEED_STEP("细粉", 420, 260, 8, 6),
            SEED_STEP("中粉", 680, 300, 12, 8),
            SEED_STEP("粗粉", 1040, 340, 18, 6),
        },
    },
    {.id = "latte", .source = "prototype", .name = "拿铁常用", .step_count = 1,
     .steps = {SEED_STEP("意式", 680, 800, 20, 18)}},
    {.id = "pour-over", .source = "prototype", .name = "手冲 · 中细", .step_count = 1,
     .steps = {SEED_STEP("手冲", 540, 650, 20, 20)}},
    {.id = "espresso-dark", .source = "prototype", .name = "意式深烘", .step_count = 1,
     .steps = {SEED_STEP("深烘", 610, 760, 20, 18)}},
    {.id = "cold-brew", .source = "prototype", .name = "冷萃粗磨", .step_count = 1,
     .steps = {SEED_STEP("冷萃", 1180, 1100, 35, 40)}},
    {.id = "americano", .source = "prototype", .name = "美式常规", .step_count = 1,
     .steps = {SEED_STEP("美式", 700, 800, 20, 18)}},
    {.id = "moka", .source = "prototype", .name = "摩卡壶", .step_count = 1,
     .steps = {SEED_STEP("细研磨", 480, 620, 18, 16)}},
    {.id = "french", .source = "prototype", .name = "法压壶", .step_count = 1,
     .steps = {SEED_STEP("粗研磨", 1240, 920, 30, 30)}},
    {.id = "aeropress", .source = "prototype", .name = "爱乐压", .step_count = 1,
     .steps = {SEED_STEP("中细", 560, 540, 15, 15)}},
    {.id = "clever", .source = "prototype", .name = "聪明杯", .step_count = 1,
     .steps = {SEED_STEP("中研磨", 760, 680, 22, 22)}},
    {.id = "siphon", .source = "prototype", .name = "虹吸壶", .step_count = 1,
     .steps = {SEED_STEP("中细", 590, 680, 22, 22)}},
    {.id = "ice-drip", .source = "prototype", .name = "冰滴", .step_count = 1,
     .steps = {SEED_STEP("中粗", 960, 1000, 30, 30)}},
    {.id = "cupping", .source = "prototype", .name = "杯测", .step_count = 1,
     .steps = {SEED_STEP("杯测", 820, 420, 12, 12)}},
    {.id = "espresso-light", .source = "prototype", .name = "浓缩 · 浅烘", .step_count = 1,
     .steps = {SEED_STEP("浅烘", 520, 800, 20, 19)}},
    {.id = "espresso-medium", .source = "prototype", .name = "浓缩 · 中烘", .step_count = 1,
     .steps = {SEED_STEP("中烘", 620, 800, 20, 18)}},
    {.id = "espresso-deep", .source = "prototype", .name = "浓缩 · 深烘", .step_count = 1,
     .steps = {SEED_STEP("深烘", 690, 800, 20, 18)}},
    {.id = "pour-light", .source = "prototype", .name = "手冲 · 浅烘", .step_count = 1,
     .steps = {SEED_STEP("浅烘", 580, 650, 20, 20)}},
    {.id = "pour-dark", .source = "prototype", .name = "手冲 · 深烘", .step_count = 1,
     .steps = {SEED_STEP("深烘", 650, 650, 20, 20)}},
    {.id = "turkish", .source = "prototype", .name = "土耳其咖啡", .step_count = 1,
     .steps = {SEED_STEP("极细", 120, 400, 10, 10)}},
    {.id = "drip-bag", .source = "prototype", .name = "挂耳咖啡", .step_count = 1,
     .steps = {SEED_STEP("挂耳", 700, 360, 12, 12)}},
};

static const recipe_t free_seed = {
    .id = "temporary", .source = "prototype", .name = "自由研磨", .step_count = 1,
    .steps = {SEED_STEP("自由研磨", 750, 500, 16, 16)},
};

static recipe_store_result_t seed_all(recipe_store_t *store)
{
    recipe_store_result_t result = recipe_store_replace_persistent(
        store, persistent_seeds, RECIPE_STORE_MAX_PERSISTENT);
    if (result != RECIPE_STORE_OK) {
        return result;
    }
    result = recipe_store_set_free(store, &free_seed);
    if (result != RECIPE_STORE_OK) {
        return result;
    }
    return recipe_store_select(store, (recipe_selection_t){
        .type = RECIPE_SELECTION_PERSISTENT,
        .persistent_index = 0,
    });
}

recipe_store_result_t recipe_seed_if_pristine(recipe_store_t *store)
{
    if (!recipe_store_is_pristine(store)) {
        return RECIPE_STORE_OK;
    }
    return seed_all(store);
}

recipe_store_result_t recipe_seed_reset(recipe_store_t *store)
{
    return seed_all(store);
}
