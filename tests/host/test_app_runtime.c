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

static void incompatible_recipe_format_is_replaced_with_new_seed_without_clearing_settings(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    const recipe_storage_t storage = {
        .context = &memory,
        .read = memory_read,
        .write = memory_write,
    };
    const grinder_snapshot_t snapshot = initial_snapshot();
    HOST_TEST_ASSERT_TRUE(app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n"));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_language(&runtime.settings,
                                                        I18N_LANGUAGE_EN));
    static const char *keys[] = {"persistent", "free", "selection"};
    const uint32_t legacy_version = 1;
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        memory_value_t *value = memory_find(&memory, keys[i]);
        HOST_TEST_ASSERT_TRUE(value != NULL);
        if (value != NULL) {
            memcpy(value->data, &legacy_version, sizeof(legacy_version));
        }
    }

    const bool initialized = app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n");
    HOST_TEST_ASSERT_TRUE(initialized);
    if (!initialized) {
        return;
    }
    HOST_TEST_ASSERT_EQ_INT(20, recipe_store_persistent_count(&runtime.store));
    HOST_TEST_ASSERT_STREQ("三明治", recipe_store_persistent_at(&runtime.store, 0)->name);
    HOST_TEST_ASSERT_STREQ("自由研磨", recipe_store_free(&runtime.store)->name);
    HOST_TEST_ASSERT_EQ_INT(0, recipe_store_selection(&runtime.store).persistent_index);
    HOST_TEST_ASSERT_EQ_INT(60,
        recipe_store_persistent_at(&runtime.store, 0)->steps[0].reference_dose_tenths);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN,
                            settings_store_language(&runtime.settings));
}

static void larger_legacy_persistent_blob_is_replaced_with_new_seed(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    const recipe_storage_t storage = {
        .context = &memory,
        .read = memory_read,
        .write = memory_write,
    };
    const grinder_snapshot_t snapshot = initial_snapshot();
    HOST_TEST_ASSERT_TRUE(app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n"));
    memory_value_t *value = memory_find(&memory, "persistent");
    HOST_TEST_ASSERT_TRUE(value != NULL);
    if (value != NULL) {
        const uint32_t legacy_version = 1;
        memcpy(value->data, &legacy_version, sizeof(legacy_version));
        value->size += 4;
    }

    const bool initialized = app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n");
    HOST_TEST_ASSERT_TRUE(initialized);
    if (!initialized) {
        return;
    }
    HOST_TEST_ASSERT_EQ_INT(20, recipe_store_persistent_count(&runtime.store));
    HOST_TEST_ASSERT_EQ_INT(60,
        recipe_store_persistent_at(&runtime.store, 0)->steps[0].reference_dose_tenths);
}

static void larger_legacy_free_blob_is_replaced_with_new_seed(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    const recipe_storage_t storage = {
        .context = &memory,
        .read = memory_read,
        .write = memory_write,
    };
    const grinder_snapshot_t snapshot = initial_snapshot();
    HOST_TEST_ASSERT_TRUE(app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n"));
    memory_value_t *value = memory_find(&memory, "free");
    HOST_TEST_ASSERT_TRUE(value != NULL);
    if (value != NULL) {
        const uint32_t legacy_version = 1;
        memcpy(value->data, &legacy_version, sizeof(legacy_version));
        value->size += 4;
    }

    const bool initialized = app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n");
    HOST_TEST_ASSERT_TRUE(initialized);
    if (!initialized) {
        return;
    }
    HOST_TEST_ASSERT_EQ_INT(20, recipe_store_persistent_count(&runtime.store));
    HOST_TEST_ASSERT_TRUE(recipe_store_free(&runtime.store) != NULL);
    HOST_TEST_ASSERT_EQ_INT(160,
        recipe_store_free(&runtime.store)->steps[0].reference_dose_tenths);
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

static uint32_t runtime_sequential_random(void *context)
{
    uint32_t *next = context;
    return (*next)++;
}

static void runtime_network_init_restores_saved_sta_and_injected_gateway_identity(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    uint32_t random_value = 0;
    const recipe_storage_t storage = {
        .context = &memory,
        .read = memory_read,
        .write = memory_write,
    };
    wifi_credentials_store_t credentials;
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_init(&credentials, &storage));
    const wifi_credentials_t saved = {
        .ssid = "HomeWiFi",
        .password = "home-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&credentials, &saved));
    const grinder_snapshot_t snapshot = initial_snapshot();
    HOST_TEST_ASSERT_TRUE(app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n"));
    const app_network_config_t network = {
        .gateway_name = "BOCHOY-GW-A1B2",
        .random = runtime_sequential_random,
        .random_context = &random_value,
    };

    HOST_TEST_ASSERT_TRUE(app_runtime_init_network(&runtime, &storage, &network));
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_CONNECTING, runtime.wifi.state);
    HOST_TEST_ASSERT_STREQ("HomeWiFi", runtime.wifi.ssid);
    HOST_TEST_ASSERT_STREQ("BOCHOY-GW-A1B2", runtime.wifi.ap_name);
    HOST_TEST_ASSERT_TRUE(runtime.ui.wifi == &runtime.wifi);
}

static void runtime_tick_expires_the_provisioning_session(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    uint32_t random_value = 0;
    const recipe_storage_t storage = {
        .context = &memory,
        .read = memory_read,
        .write = memory_write,
    };
    const grinder_snapshot_t snapshot = initial_snapshot();
    HOST_TEST_ASSERT_TRUE(app_runtime_init(
        &runtime, &storage, &snapshot,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n"));
    const app_network_config_t network = {
        .gateway_name = "BOCHOY-GW-A1B2",
        .random = runtime_sequential_random,
        .random_context = &random_value,
    };
    HOST_TEST_ASSERT_TRUE(app_runtime_init_network(&runtime, &storage, &network));
    const app_input_t rotate = {.type = APP_INPUT_ROTATE, .value = -1};
    const app_input_t action = {.type = APP_INPUT_ACTION};
    app_runtime_handle_input(&runtime, &rotate, 100);
    app_runtime_handle_input(&runtime, &action, 200);
    app_runtime_handle_input(&runtime, &action, 300);
    app_runtime_handle_input(&runtime, &action, 400);
    HOST_TEST_ASSERT_TRUE(runtime.wifi.provisioning_active);

    app_runtime_tick(&runtime, 400 + WIFI_PROVISIONING_TIMEOUT_MS);
    HOST_TEST_ASSERT_TRUE(!runtime.wifi.provisioning_active);
    HOST_TEST_ASSERT_EQ_INT('\0', runtime.wifi.ap_password[0]);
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

static void rotation_acceleration_uses_event_time_instead_of_dequeue_time(void)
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
    const app_input_t press_down = {.type = APP_INPUT_PRESS_DOWN};
    const app_input_t press_up = {.type = APP_INPUT_PRESS_UP};
    app_runtime_handle_input(&runtime, &press_down, 200);
    app_runtime_tick(&runtime, 2200);
    app_runtime_handle_input(&runtime, &press_up, 2201);
    const app_input_t action = {.type = APP_INPUT_ACTION};
    app_runtime_handle_input(&runtime, &action, 2300);
    HOST_TEST_ASSERT_TRUE(app_runtime_view_data(&runtime)->editing_value);

    const app_input_t first = {
        .type = APP_INPUT_ROTATE,
        .value = 1,
        .occurred_at_ms = 1000,
    };
    const app_input_t second = {
        .type = APP_INPUT_ROTATE,
        .value = 1,
        .occurred_at_ms = 1150,
    };
    app_runtime_handle_input(&runtime, &first, 5000);
    app_runtime_handle_input(&runtime, &second, 5000);

    HOST_TEST_ASSERT_STREQ("450", app_runtime_view_data(&runtime)->metric_value);
}

typedef struct {
    unsigned connect_calls;
    unsigned scan_calls;
    unsigned subscribe_calls;
    unsigned read_calls;
    crystal_characteristic_t reads[32];
    unsigned write_calls;
    crystal_characteristic_t writes[16];
    uint8_t write_values[16][2];
} runtime_test_transport_t;

static int runtime_test_connect(void *context, const uint8_t *address,
                                uint8_t address_type)
{
    runtime_test_transport_t *fake = context;
    (void)address;
    (void)address_type;
    ++fake->connect_calls;
    return 0;
}

static int runtime_test_start_scan(void *context)
{
    runtime_test_transport_t *fake = context;
    ++fake->scan_calls;
    return 0;
}

static int runtime_test_discover(void *context)
{
    (void)context;
    return 0;
}

static int runtime_test_subscribe(void *context,
                                  crystal_characteristic_t characteristic)
{
    (void)context;
    (void)characteristic;
    return 0;
}

static int runtime_test_read(void *context,
                             crystal_characteristic_t characteristic)
{
    runtime_test_transport_t *fake = context;
    fake->reads[fake->read_calls++] = characteristic;
    return 0;
}

static int runtime_test_write(void *context,
                              crystal_characteristic_t characteristic,
                              const uint8_t *data, size_t length)
{
    runtime_test_transport_t *fake = context;
    fake->writes[fake->write_calls] = characteristic;
    if (length == 2) {
        memcpy(fake->write_values[fake->write_calls], data, 2);
    }
    ++fake->write_calls;
    return 0;
}

static grinder_transport_t runtime_test_transport_interface(
    runtime_test_transport_t *fake)
{
    return (grinder_transport_t){
        .context = fake,
        .connect = runtime_test_connect,
        .discover = runtime_test_discover,
        .subscribe = runtime_test_subscribe,
        .read = runtime_test_read,
        .write = runtime_test_write,
        .start_scan = runtime_test_start_scan,
    };
}

static void crystal_runtime_is_real_unpaired_binding_instead_of_demo_home(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    runtime_test_transport_t fake = {0};
    const recipe_storage_t storage = {
        .context = &memory,
        .read = memory_read,
        .write = memory_write,
    };
    const grinder_transport_t transport = {
        .context = &fake,
        .connect = runtime_test_connect,
        .start_scan = runtime_test_start_scan,
    };

    const bool initialized = app_runtime_init_crystal(
        &runtime, &storage, &transport,
        "status.comparing=待比较\n",
        "status.comparing=Checking\n");

    HOST_TEST_ASSERT_TRUE(initialized);
    if (!initialized) {
        return;
    }
    HOST_TEST_ASSERT_TRUE(runtime.uses_crystal);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_BIND, app_runtime_view_data(&runtime)->screen);
    HOST_TEST_ASSERT_EQ_INT(0, fake.connect_calls);
    HOST_TEST_ASSERT_EQ_INT(1, fake.scan_calls);
    HOST_TEST_ASSERT_EQ_INT(0, runtime.demo.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, runtime.demo.fake.set_params_calls);
}

static bool initialize_connected_crystal_runtime(
    app_runtime_t *runtime, memory_storage_t *memory,
    runtime_test_transport_t *fake)
{
    const recipe_storage_t storage = {
        .context = memory,
        .read = memory_read,
        .write = memory_write,
    };
    settings_store_t settings;
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
        .name = "CRYSTAL-TEST",
    };
    if (settings_store_init(&settings, &storage) != SETTINGS_STORE_OK ||
        settings_store_set_paired_grinder(&settings, &paired) !=
            SETTINGS_STORE_OK) {
        return false;
    }
    const grinder_transport_t transport =
        runtime_test_transport_interface(fake);
    if (!app_runtime_init_crystal(
            runtime, &storage, &transport,
            "status.comparing=待比较\n",
            "status.comparing=Checking\n")) {
        return false;
    }

    grinder_session_on_connected(&runtime->session);
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;
    grinder_session_on_discovery(&runtime->session, true, all, all, all);
    static const crystal_characteristic_t subscriptions[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_XD_RPM,
    };
    for (size_t i = 0; i < sizeof(subscriptions) / sizeof(subscriptions[0]); ++i) {
        grinder_session_on_subscribe(&runtime->session, subscriptions[i], true);
    }
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint16_t values[] = {0, 680, 680, 800, 20};
    for (size_t i = 0; i < sizeof(reads) / sizeof(reads[0]); ++i) {
        uint8_t encoded[CRYSTAL_PROTO_VALUE_SIZE];
        crystal_proto_encode(values[i], encoded);
        grinder_session_on_read(&runtime->session, reads[i], encoded,
                                sizeof(encoded), true);
    }
    app_runtime_tick(runtime, 0);
    app_runtime_tick(runtime, 1000);
    return grinder_session_snapshot(&runtime->session)->connected;
}

static void press_runtime_action(app_runtime_t *runtime, uint32_t now_ms)
{
    const app_input_t action = {.type = APP_INPUT_ACTION};
    app_runtime_handle_input(runtime, &action, now_ms);
}

static void complete_runtime_parameter_sync(app_runtime_t *runtime,
                                            const grinder_params_t *params,
                                            uint32_t now_ms)
{
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&runtime->session, CRYSTAL_CHAR_SYS_STATE,
                            idle, sizeof(idle), true);
    grinder_session_on_write(&runtime->session, CRYSTAL_CHAR_TF_ANGLE, true);
    app_runtime_tick(runtime, now_ms);
    app_runtime_tick(runtime, now_ms + 300);
    grinder_session_on_write(&runtime->session, CRYSTAL_CHAR_BOOT_SIGN, true);
    const uint8_t active[] = {0, 1};
    grinder_session_on_notify(&runtime->session, CRYSTAL_CHAR_SYS_STATE,
                              active, sizeof(active));
    app_runtime_tick(runtime, now_ms + 300);
    app_runtime_tick(runtime, now_ms + 600);
    grinder_session_on_write(&runtime->session, CRYSTAL_CHAR_MT_RPM, true);
    app_runtime_tick(runtime, now_ms + 600);
    app_runtime_tick(runtime, now_ms + 900);
    grinder_session_on_write(&runtime->session, CRYSTAL_CHAR_XD_RPM, true);
    grinder_session_on_notify(&runtime->session, CRYSTAL_CHAR_SYS_STATE,
                              idle, sizeof(idle));
    const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SERVO_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    const uint16_t values[] = {params->grind, params->motor, params->feed};
    for (size_t i = 0; i < 3; ++i) {
        uint8_t encoded[CRYSTAL_PROTO_VALUE_SIZE];
        crystal_proto_encode(values[i], encoded);
        grinder_session_on_read(&runtime->session, reads[i], encoded,
                                sizeof(encoded), true);
    }
    app_runtime_tick(runtime, now_ms + 1200);
}

static void crystal_sync_completion_does_not_automatically_start_grinding(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    runtime_test_transport_t fake = {0};
    HOST_TEST_ASSERT_TRUE(
        initialize_connected_crystal_runtime(&runtime, &memory, &fake));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&runtime.actions).phase);

    press_runtime_action(&runtime, 1100);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&runtime.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fake.write_calls);
    const grinder_params_t first = {.grind = 420, .motor = 260, .feed = 8};
    complete_runtime_parameter_sync(&runtime, &first, 1100);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&runtime.actions).phase);
    HOST_TEST_ASSERT_TRUE(!actions_status(&runtime.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(4, fake.write_calls);
    const uint8_t apply[] = {0, 5};
    HOST_TEST_ASSERT_BYTES(apply, fake.write_values[1], 2);
    app_runtime_tick(&runtime, 3000);
    HOST_TEST_ASSERT_EQ_INT(4, fake.write_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&runtime.actions).phase);
}

static void crystal_start_rechecks_idle_before_writing_smart_start(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    runtime_test_transport_t fake = {0};
    HOST_TEST_ASSERT_TRUE(
        initialize_connected_crystal_runtime(&runtime, &memory, &fake));
    press_runtime_action(&runtime, 1100);
    const grinder_params_t first = {.grind = 420, .motor = 260, .feed = 8};
    complete_runtime_parameter_sync(&runtime, &first, 1100);

    press_runtime_action(&runtime, 3000);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_STARTING,
                            actions_status(&runtime.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(10, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[9]);
    HOST_TEST_ASSERT_EQ_INT(4, fake.write_calls);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&runtime.session, CRYSTAL_CHAR_SYS_STATE,
                            idle, sizeof(idle), true);
    HOST_TEST_ASSERT_EQ_INT(5, fake.write_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_BOOT_SIGN, fake.writes[4]);
    const uint8_t start[] = {0, 3};
    HOST_TEST_ASSERT_BYTES(start, fake.write_values[4], 2);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_IDLE,
                            grinder_session_snapshot(&runtime.session)->activity);
}

static void crystal_next_step_waits_for_local_confirmation_after_sync(void)
{
    app_runtime_t runtime;
    memory_storage_t memory = {0};
    runtime_test_transport_t fake = {0};
    HOST_TEST_ASSERT_TRUE(
        initialize_connected_crystal_runtime(&runtime, &memory, &fake));
    press_runtime_action(&runtime, 1100);
    const grinder_params_t first = {.grind = 420, .motor = 260, .feed = 8};
    complete_runtime_parameter_sync(&runtime, &first, 1100);
    press_runtime_action(&runtime, 3000);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&runtime.session, CRYSTAL_CHAR_SYS_STATE,
                            idle, sizeof(idle), true);
    grinder_session_on_write(&runtime.session, CRYSTAL_CHAR_BOOT_SIGN, true);
    app_runtime_tick(&runtime, 3000);
    const uint8_t active[] = {0, 1};
    grinder_session_on_notify(&runtime.session, CRYSTAL_CHAR_SYS_STATE,
                              active, sizeof(active));
    app_runtime_tick(&runtime, 3100);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_RUNNING,
                            actions_status(&runtime.actions).phase);

    grinder_session_on_notify(&runtime.session, CRYSTAL_CHAR_SYS_STATE,
                              idle, sizeof(idle));
    app_runtime_tick(&runtime, 4100);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_PREPARING_NEXT,
                            actions_status(&runtime.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, actions_status(&runtime.actions).run_step_index);
    HOST_TEST_ASSERT_EQ_INT(11, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[10]);
    const grinder_params_t second = {.grind = 680, .motor = 300, .feed = 12};
    complete_runtime_parameter_sync(&runtime, &second, 4100);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_AWAIT_NEXT,
                            actions_status(&runtime.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(9, fake.write_calls);

    press_runtime_action(&runtime, 6000);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_STARTING,
                            actions_status(&runtime.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(15, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[14]);
    HOST_TEST_ASSERT_EQ_INT(9, fake.write_calls);
}

int main(void)
{
    HOST_TEST_RUN(runtime_boot_seeds_prototype_recipes_and_shows_the_selected_home);
    HOST_TEST_RUN(incompatible_recipe_format_is_replaced_with_new_seed_without_clearing_settings);
    HOST_TEST_RUN(larger_legacy_persistent_blob_is_replaced_with_new_seed);
    HOST_TEST_RUN(larger_legacy_free_blob_is_replaced_with_new_seed);
    HOST_TEST_RUN(runtime_tick_advances_device_actions_and_view_in_order);
    HOST_TEST_RUN(runtime_network_init_restores_saved_sta_and_injected_gateway_identity);
    HOST_TEST_RUN(runtime_tick_expires_the_provisioning_session);
    HOST_TEST_RUN(action_input_is_equivalent_to_a_local_short_press);
    HOST_TEST_RUN(runtime_routes_physical_and_edit_touch_events_to_the_controller);
    HOST_TEST_RUN(rotation_acceleration_uses_event_time_instead_of_dequeue_time);
    HOST_TEST_RUN(crystal_runtime_is_real_unpaired_binding_instead_of_demo_home);
    HOST_TEST_RUN(crystal_sync_completion_does_not_automatically_start_grinding);
    HOST_TEST_RUN(crystal_start_rechecks_idle_before_writing_smart_start);
    HOST_TEST_RUN(crystal_next_step_waits_for_local_confirmation_after_sync);
    return host_test_report("app_runtime");
}
