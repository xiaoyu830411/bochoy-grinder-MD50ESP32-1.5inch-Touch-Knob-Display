#include "app_runtime.h"
#include "host_test.h"

#include <string.h>

#define RUNTIME_TEST_STORAGE_VALUES 4
#define RUNTIME_TEST_STORAGE_CAPACITY 32768

typedef struct {
    bool present;
    char key[24];
    size_t size;
    uint8_t data[RUNTIME_TEST_STORAGE_CAPACITY];
} memory_value_t;

typedef struct {
    memory_value_t values[RUNTIME_TEST_STORAGE_VALUES];
} memory_storage_t;

static memory_value_t *memory_find(memory_storage_t *memory, const char *key)
{
    for (int i = 0; i < RUNTIME_TEST_STORAGE_VALUES; ++i) {
        if (memory->values[i].present &&
            strcmp(memory->values[i].key, key) == 0) {
            return &memory->values[i];
        }
    }
    return NULL;
}

static recipe_storage_result_t memory_read(
    void *context, const char *key, void *output, size_t capacity,
    size_t *actual_size)
{
    memory_value_t *value = memory_find(context, key);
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

static recipe_storage_result_t memory_write(
    void *context, const char *key, const void *data, size_t size)
{
    memory_storage_t *memory = context;
    memory_value_t *value = memory_find(memory, key);
    if (size > RUNTIME_TEST_STORAGE_CAPACITY) {
        return RECIPE_STORAGE_ERROR;
    }
    if (value == NULL) {
        for (int i = 0; i < RUNTIME_TEST_STORAGE_VALUES; ++i) {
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

static grinder_snapshot_t initial_snapshot(void)
{
    return (grinder_snapshot_t){
        .connected = true,
        .activity = GRINDER_ACTIVITY_IDLE,
        .current_grind_valid = true,
        .current_grind = 680,
        .target_grind_valid = true,
        .target_grind = 680,
        .motor_valid = true,
        .motor = 800,
        .feed_valid = true,
        .feed = 20,
    };
}

static void runtime_boot_seeds_prototype_recipes_and_shows_the_selected_home(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    const recipe_storage_t storage = {
        .context = &memory,
        .read = memory_read,
        .write = memory_write,
    };
    const grinder_snapshot_t snapshot = initial_snapshot();

    const bool initialized = app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n");
    HOST_TEST_ASSERT_TRUE(initialized);
    if (!initialized) {
        return;
    }
    HOST_TEST_ASSERT_EQ_INT(20, recipe_store_persistent_count(&runtime.store));
    HOST_TEST_ASSERT_STREQ("自由研磨", recipe_store_free(&runtime.store)->name);
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_PERSISTENT,
                            recipe_store_selection(&runtime.store).type);
    HOST_TEST_ASSERT_EQ_INT(0,
                            recipe_store_selection(&runtime.store).persistent_index);
    const ui_view_data_t *view = app_runtime_view_data(&runtime);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME, view->screen);
    HOST_TEST_ASSERT_STREQ("三明治", view->recipe_name);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&runtime.actions).phase);
}

static void runtime_tick_advances_device_actions_and_view_in_order(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    const recipe_storage_t storage = {
        .context = &memory,
        .read = memory_read,
        .write = memory_write,
    };
    const grinder_snapshot_t snapshot = initial_snapshot();
    const bool initialized = app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n");
    HOST_TEST_ASSERT_TRUE(initialized);
    if (!initialized) {
        return;
    }

    app_runtime_tick(&runtime, 999);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&runtime.actions).phase);
    app_runtime_tick(&runtime, 1000);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&runtime.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_AMBER, app_runtime_view_data(&runtime)->tone);
}

static void action_input_is_equivalent_to_a_local_short_press(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    const recipe_storage_t storage = {
        .context = &memory,
        .read = memory_read,
        .write = memory_write,
    };
    const grinder_snapshot_t snapshot = initial_snapshot();
    const bool initialized = app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n");
    HOST_TEST_ASSERT_TRUE(initialized);
    if (!initialized) {
        return;
    }
    app_runtime_tick(&runtime, 1000);
    const app_input_t action = {.type = APP_INPUT_ACTION};
    app_runtime_handle_input(&runtime, &action, 1100);

    HOST_TEST_ASSERT_EQ_INT(1, runtime.demo.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&runtime.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, runtime.demo.fake.start_calls);
}

static void runtime_routes_physical_and_edit_touch_events_to_the_controller(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    const recipe_storage_t storage = {
        .context = &memory,
        .read = memory_read,
        .write = memory_write,
    };
    const grinder_snapshot_t snapshot = initial_snapshot();
    const bool initialized = app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n");
    HOST_TEST_ASSERT_TRUE(initialized);
    if (!initialized) {
        return;
    }

    const app_input_t rotate_next = {.type = APP_INPUT_ROTATE, .value = 1};
    const app_input_t rotate_previous = {.type = APP_INPUT_ROTATE, .value = -1};
    app_runtime_handle_input(&runtime, &rotate_next, 100);
    HOST_TEST_ASSERT_STREQ("拿铁常用", app_runtime_view_data(&runtime)->recipe_name);
    app_runtime_handle_input(&runtime, &rotate_previous, 150);
    HOST_TEST_ASSERT_STREQ("三明治", app_runtime_view_data(&runtime)->recipe_name);

    const app_input_t press_down = {.type = APP_INPUT_PRESS_DOWN};
    const app_input_t press_up = {.type = APP_INPUT_PRESS_UP};
    app_runtime_handle_input(&runtime, &press_down, 200);
    app_runtime_tick(&runtime, 2200);
    app_runtime_handle_input(&runtime, &press_up, 2201);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_EDIT, app_runtime_view_data(&runtime)->screen);

    const app_input_t swipe_left = {.type = APP_INPUT_SWIPE, .value = -1};
    app_runtime_handle_input(&runtime, &swipe_left, 2300);
    HOST_TEST_ASSERT_EQ_INT(4, app_runtime_view_data(&runtime)->metric_index);
    const app_input_t delete_step = {.type = APP_INPUT_DELETE_STEP};
    app_runtime_handle_input(&runtime, &delete_step, 2400);
    HOST_TEST_ASSERT_TRUE(app_runtime_view_data(&runtime)->delete_confirmation);
    const app_input_t cancel_delete = {.type = APP_INPUT_CANCEL_DELETE};
    app_runtime_handle_input(&runtime, &cancel_delete, 2500);
    HOST_TEST_ASSERT_TRUE(!app_runtime_view_data(&runtime)->delete_confirmation);
    const app_input_t add_step = {.type = APP_INPUT_ADD_STEP};
    app_runtime_handle_input(&runtime, &add_step, 2600);
    HOST_TEST_ASSERT_TRUE(app_runtime_view_data(&runtime)->add_confirmation);
}

int main(void)
{
    HOST_TEST_RUN(runtime_boot_seeds_prototype_recipes_and_shows_the_selected_home);
    HOST_TEST_RUN(runtime_tick_advances_device_actions_and_view_in_order);
    HOST_TEST_RUN(action_input_is_equivalent_to_a_local_short_press);
    HOST_TEST_RUN(runtime_routes_physical_and_edit_touch_events_to_the_controller);
    return host_test_report("app_runtime");
}
