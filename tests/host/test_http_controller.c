#include "http_controller.h"

#include "cJSON.h"
#include "fake_device.h"
#include "host_test.h"

#include <stdlib.h>
#include <string.h>

static recipe_storage_result_t empty_storage_read(
    void *context, const char *key, void *output, size_t capacity,
    size_t *actual_size)
{
    (void)context;
    (void)key;
    (void)output;
    (void)capacity;
    (void)actual_size;
    return RECIPE_STORAGE_NOT_FOUND;
}

static recipe_storage_result_t empty_storage_write(
    void *context, const char *key, const void *data, size_t size)
{
    (void)context;
    (void)key;
    (void)data;
    (void)size;
    return RECIPE_STORAGE_OK;
}

static recipe_storage_result_t failing_storage_write(
    void *context, const char *key, const void *data, size_t size)
{
    (void)context;
    (void)key;
    (void)data;
    (void)size;
    return RECIPE_STORAGE_ERROR;
}

static const recipe_limits_t test_limits = {
    .grind = {.minimum = 0, .maximum = 1500},
    .motor = {.minimum = 0, .maximum = 1500},
    .feed = {.minimum = 0, .maximum = 150},
};

static recipe_t test_recipe(void)
{
    return (recipe_t){
        .id = "recipe-1",
        .source = "app",
        .name = "三明治",
        .step_count = 2,
        .steps = {
            {
                .label = "细粉",
                .grind_setting = 420,
                .motor_value = 260,
                .feed_value = 8,
                .has_reference_dose = true,
                .reference_dose_tenths = 185,
            },
            {
                .label = "粗粉",
                .grind_setting = 860,
                .motor_value = 700,
                .feed_value = 20,
            },
        },
    };
}

typedef struct {
    recipe_store_t store;
    settings_store_t settings;
    fake_device_t fake;
    actions_t actions;
    http_controller_t controller;
    char response_body[HTTP_CONTROLLER_BODY_LIMIT];
} http_fixture_t;

static void fixture_init(http_fixture_t *fixture)
{
    const recipe_storage_t storage = {
        .read = empty_storage_read,
        .write = empty_storage_write,
    };

    memset(fixture, 0, sizeof(*fixture));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&fixture->store, &storage,
                                              &test_limits));
    const recipe_t recipe = test_recipe();
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&fixture->store,
                                                            &recipe, 1));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&fixture->settings, &storage));
    const settings_grinder_t paired = {
        .address = {0x7C, 0xE5, 0xDD, 0xCC, 0xBB, 0xAA},
        .address_type = 0,
        .name = "CRYSTAL-E57C",
    };
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_paired_grinder(&fixture->settings,
                                                              &paired));
    fake_device_init(&fixture->fake);
    actions_init(&fixture->actions, &fixture->store,
                 fake_device_device(&fixture->fake));
    http_controller_init(&fixture->controller, &fixture->actions,
                         &fixture->store, fake_device_device(&fixture->fake),
                         &fixture->settings, "BOCHOY-GW-8F2C");
}

static void call_controller(http_fixture_t *fixture,
                            http_controller_method_t method, const char *path,
                            const char *body, size_t body_length,
                            http_controller_response_t *response)
{
    const http_controller_request_t request = {
        .method = method,
        .path = path,
        .body = body,
        .body_length = body_length,
    };

    *response = (http_controller_response_t){
        .body = fixture->response_body,
        .body_capacity = sizeof(fixture->response_body),
    };
    http_controller_handle(&fixture->controller, &request, response);
}

static void status_reports_the_gateway_identity_and_release_version(void)
{
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_GET, "/api/v1/status", NULL, 0,
                    &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root == NULL) {
        return;
    }
    HOST_TEST_ASSERT_STREQ(
        "bochoy-gw",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "device")));
    HOST_TEST_ASSERT_STREQ(
        "BOCHOY-GW-8F2C",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "name")));
    HOST_TEST_ASSERT_EQ_INT(
        1, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(
               root, "protocolVersion")));
    HOST_TEST_ASSERT_STREQ(
        "0.9", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "firmware")));
    cJSON_Delete(root);
}

static void status_reports_the_complete_connected_idle_snapshot(void)
{
    http_fixture_t fixture;
    http_controller_response_t response;
    const grinder_snapshot_t snapshot = {
        .connected = true,
        .activity = GRINDER_ACTIVITY_IDLE,
        .sys_state_valid = true,
        .sys_state = 0,
        .current_grind_valid = true,
        .current_grind = 830,
        .target_grind_valid = true,
        .target_grind = 830,
        .motor_valid = true,
        .motor = 800,
        .feed_valid = true,
        .feed = 20,
    };

    fixture_init(&fixture);
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    call_controller(&fixture, HTTP_CONTROLLER_GET, "/api/v1/status", NULL, 0,
                    &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root == NULL) {
        return;
    }
    HOST_TEST_ASSERT_TRUE(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(root, "busy")));
    HOST_TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(root, "activity")));
    cJSON *grinder = cJSON_GetObjectItemCaseSensitive(root, "grinder");
    HOST_TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(grinder, "connected")));
    HOST_TEST_ASSERT_STREQ(
        "CRYSTAL-E57C",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(grinder, "name")));
    HOST_TEST_ASSERT_STREQ(
        "AA:BB:CC:DD:E5:7C",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(grinder, "address")));
    HOST_TEST_ASSERT_EQ_INT(
        0, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(grinder, "sysState")));
    HOST_TEST_ASSERT_EQ_INT(
        830, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(grinder, "servoAngle")));
    HOST_TEST_ASSERT_EQ_INT(
        830, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(grinder, "tfAngle")));
    HOST_TEST_ASSERT_EQ_INT(
        800, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(grinder, "mtRpm")));
    HOST_TEST_ASSERT_EQ_INT(
        20, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(grinder, "xdRpm")));
    cJSON *recipes = cJSON_GetObjectItemCaseSensitive(root, "recipes");
    HOST_TEST_ASSERT_EQ_INT(
        1, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(recipes, "persistentCount")));
    HOST_TEST_ASSERT_EQ_INT(
        20, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(recipes, "maxPersistent")));
    HOST_TEST_ASSERT_TRUE(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(recipes, "hasFree")));
    HOST_TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(root, "playback")));
    cJSON_Delete(root);
}

static void status_reports_the_active_recipe_run_and_playback_phase(void)
{
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    fixture.actions.recipe_run_active = true;
    fixture.actions.phase = ACTIONS_PHASE_RUNNING;
    fixture.actions.run_recipe = test_recipe();
    fixture.actions.run_step_index = 1;
    call_controller(&fixture, HTTP_CONTROLLER_GET, "/api/v1/status", NULL, 0,
                    &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root == NULL) {
        return;
    }
    HOST_TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "busy")));
    HOST_TEST_ASSERT_STREQ(
        "playback",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "activity")));
    cJSON *playback = cJSON_GetObjectItemCaseSensitive(root, "playback");
    HOST_TEST_ASSERT_STREQ(
        "三明治",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(playback, "recipe")));
    HOST_TEST_ASSERT_EQ_INT(
        2, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(playback, "step")));
    HOST_TEST_ASSERT_EQ_INT(
        2, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(playback, "steps")));
    HOST_TEST_ASSERT_STREQ(
        "running",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(playback, "phase")));
    cJSON_Delete(root);
}

static void status_distinguishes_await_next_from_syncing(void)
{
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    fixture.actions.recipe_run_active = true;
    fixture.actions.run_recipe = test_recipe();
    fixture.actions.phase = ACTIONS_PHASE_AWAIT_NEXT;
    call_controller(&fixture, HTTP_CONTROLLER_GET, "/api/v1/status", NULL, 0,
                    &response);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        cJSON *playback = cJSON_GetObjectItemCaseSensitive(root, "playback");
        HOST_TEST_ASSERT_STREQ(
            "await-next",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(playback, "phase")));
        cJSON_Delete(root);
    }

    fixture.actions.phase = ACTIONS_PHASE_PREPARING_NEXT;
    call_controller(&fixture, HTTP_CONTROLLER_GET, "/api/v1/status", NULL, 0,
                    &response);
    root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        cJSON *playback = cJSON_GetObjectItemCaseSensitive(root, "playback");
        HOST_TEST_ASSERT_STREQ(
            "syncing",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(playback, "phase")));
        cJSON_Delete(root);
    }
}

static void get_recipes_exports_persistent_free_and_full_step_schema(void)
{
    http_fixture_t fixture;
    http_controller_response_t response;
    recipe_t free_recipe = test_recipe();

    fixture_init(&fixture);
    strcpy(free_recipe.name, "自由内容");
    free_recipe.step_count = 1;
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_set_free(&fixture.store, &free_recipe));

    call_controller(&fixture, HTTP_CONTROLLER_GET, "/api/v1/recipes", NULL, 0,
                    &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root == NULL) {
        return;
    }
    cJSON *recipes = cJSON_GetObjectItemCaseSensitive(root, "recipes");
    HOST_TEST_ASSERT_EQ_INT(1, cJSON_GetArraySize(recipes));
    cJSON *recipe = cJSON_GetArrayItem(recipes, 0);
    HOST_TEST_ASSERT_STREQ(
        "recipe-1",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(recipe, "id")));
    HOST_TEST_ASSERT_STREQ(
        "app",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(recipe, "source")));
    HOST_TEST_ASSERT_STREQ(
        "三明治",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(recipe, "name")));
    cJSON *steps = cJSON_GetObjectItemCaseSensitive(recipe, "steps");
    HOST_TEST_ASSERT_EQ_INT(2, cJSON_GetArraySize(steps));
    cJSON *step = cJSON_GetArrayItem(steps, 0);
    HOST_TEST_ASSERT_STREQ(
        "细粉",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(step, "label")));
    HOST_TEST_ASSERT_EQ_INT(
        420, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(
                 step, "grindSetting")));
    HOST_TEST_ASSERT_EQ_INT(
        260, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(
                 step, "motorValue")));
    HOST_TEST_ASSERT_EQ_INT(
        8, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(
                 step, "feedValue")));
    HOST_TEST_ASSERT_TRUE(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(
                              step, "referenceDoseGrams")) == 18.5);
    HOST_TEST_ASSERT_TRUE(cJSON_GetObjectItemCaseSensitive(
                              cJSON_GetArrayItem(steps, 1),
                              "referenceDoseGrams") == NULL);
    HOST_TEST_ASSERT_STREQ(
        "自由内容",
        cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(
            cJSON_GetObjectItemCaseSensitive(root, "free"), "name")));
    cJSON_Delete(root);
}

static void get_recipes_formats_integer_reference_dose_as_an_exact_decimal(void)
{
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    fixture.store.recipes[0].steps[0].reference_dose_tenths = 1;
    call_controller(&fixture, HTTP_CONTROLLER_GET, "/api/v1/recipes", NULL, 0,
                    &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    HOST_TEST_ASSERT_TRUE(strstr(response.body, "\"referenceDoseGrams\":0.1") != NULL);
}

static void put_persistent_replaces_the_whole_group_without_touching_the_grinder(void)
{
    static const char body[] =
        "{\"recipes\":["
        "{\"id\":\"remote-1\",\"source\":\"decaid\",\"name\":\"远程一\","
        "\"steps\":[{\"label\":\"首步\",\"grindSetting\":510,"
        "\"motorValue\":900,\"feedValue\":12,"
        "\"referenceDoseGrams\":16.5}]},"
        "{\"name\":\"远程二\",\"steps\":[{\"grindSetting\":0,"
        "\"motorValue\":0,\"feedValue\":0}]}"
        "]}";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "ok")));
        HOST_TEST_ASSERT_EQ_INT(
            2, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(root, "count")));
        cJSON_Delete(root);
    }
    HOST_TEST_ASSERT_EQ_INT(2, recipe_store_persistent_count(&fixture.store));
    const recipe_t *first = recipe_store_persistent_at(&fixture.store, 0);
    if (first == NULL || recipe_store_persistent_count(&fixture.store) != 2) {
        return;
    }
    HOST_TEST_ASSERT_STREQ("remote-1", first->id);
    HOST_TEST_ASSERT_STREQ("decaid", first->source);
    HOST_TEST_ASSERT_STREQ("远程一", first->name);
    HOST_TEST_ASSERT_EQ_INT(1, first->step_count);
    HOST_TEST_ASSERT_STREQ("首步", first->steps[0].label);
    HOST_TEST_ASSERT_EQ_INT(510, first->steps[0].grind_setting);
    HOST_TEST_ASSERT_EQ_INT(900, first->steps[0].motor_value);
    HOST_TEST_ASSERT_EQ_INT(12, first->steps[0].feed_value);
    HOST_TEST_ASSERT_TRUE(first->steps[0].has_reference_dose);
    HOST_TEST_ASSERT_EQ_INT(165, first->steps[0].reference_dose_tenths);
    HOST_TEST_ASSERT_STREQ("远程二", recipe_store_persistent_at(&fixture.store, 1)->name);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);
}

static void a_json_nul_escape_cannot_truncate_recipe_strings(void)
{
    static const char body[] =
        "{\"recipes\":[{\"id\":\"remote-1\",\"source\":\"app\","
        "\"name\":\"hidden\\u0000suffix\",\"steps\":[{\"grindSetting\":510,"
        "\"motorValue\":900,\"feedValue\":12}]}]}";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(400, response.status_code);
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
    HOST_TEST_ASSERT_STREQ("recipe-1", recipe_store_persistent_at(&fixture.store, 0)->id);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);
}

static void recipe_run_rejects_replacement_with_the_current_playback_position(void)
{
    static const char body[] = "{\"recipes\":[]}";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    fixture.actions.recipe_run_active = true;
    fixture.actions.phase = ACTIONS_PHASE_RUNNING;
    fixture.actions.run_recipe = test_recipe();
    fixture.actions.run_step_index = 1;
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(503, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_STREQ(
            "gateway_busy",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "error")));
        HOST_TEST_ASSERT_STREQ(
            "playback",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "activity")));
        HOST_TEST_ASSERT_STREQ(
            "三明治",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "recipe")));
        HOST_TEST_ASSERT_EQ_INT(
            2, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(root, "step")));
        HOST_TEST_ASSERT_EQ_INT(
            2, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(root, "steps")));
        cJSON_Delete(root);
    }
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
    HOST_TEST_ASSERT_STREQ("三明治", recipe_store_persistent_at(&fixture.store, 0)->name);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);
}

static void put_temporary_replaces_only_the_free_recipe(void)
{
    static const char body[] =
        "{\"id\":\"free-remote\",\"source\":\"app\",\"name\":\"自由远程\","
        "\"steps\":[{\"label\":\"自由步\",\"grindSetting\":330,"
        "\"motorValue\":440,\"feedValue\":9}]}";
    http_fixture_t fixture;
    http_controller_response_t response;
    recipe_t old_free = test_recipe();

    fixture_init(&fixture);
    strcpy(old_free.name, "旧自由");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_set_free(&fixture.store, &old_free));
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes/temporary",
                    body, strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_TRUE(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "ok")));
        HOST_TEST_ASSERT_EQ_INT(
            1, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(root, "count")));
        cJSON_Delete(root);
    }
    const recipe_t *free_recipe = recipe_store_free(&fixture.store);
    HOST_TEST_ASSERT_TRUE(free_recipe != NULL);
    if (free_recipe == NULL) {
        return;
    }
    HOST_TEST_ASSERT_STREQ("free-remote", free_recipe->id);
    HOST_TEST_ASSERT_STREQ("app", free_recipe->source);
    HOST_TEST_ASSERT_STREQ("自由远程", free_recipe->name);
    HOST_TEST_ASSERT_EQ_INT(1, free_recipe->step_count);
    HOST_TEST_ASSERT_STREQ("自由步", free_recipe->steps[0].label);
    HOST_TEST_ASSERT_EQ_INT(330, free_recipe->steps[0].grind_setting);
    HOST_TEST_ASSERT_EQ_INT(440, free_recipe->steps[0].motor_value);
    HOST_TEST_ASSERT_EQ_INT(9, free_recipe->steps[0].feed_value);
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
    HOST_TEST_ASSERT_STREQ("三明治", recipe_store_persistent_at(&fixture.store, 0)->name);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);
}

static void oversized_json_is_rejected_before_it_can_replace_recipes(void)
{
    static const char prefix[] = "{\"recipes\":[]}";
    const size_t body_length = HTTP_CONTROLLER_BODY_LIMIT + 1;
    http_fixture_t fixture;
    http_controller_response_t response;
    char *body = malloc(body_length + 1);

    HOST_TEST_ASSERT_TRUE(body != NULL);
    if (body == NULL) {
        return;
    }
    memset(body, ' ', body_length);
    memcpy(body, prefix, sizeof(prefix) - 1);
    body[body_length] = '\0';
    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    body_length, &response);
    free(body);

    HOST_TEST_ASSERT_EQ_INT(413, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_STREQ(
            "too_large",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "error")));
        HOST_TEST_ASSERT_EQ_INT(
            HTTP_CONTROLLER_BODY_LIMIT,
            cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(root, "maxBytes")));
        cJSON_Delete(root);
    }
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
    if (recipe_store_persistent_count(&fixture.store) != 1) {
        return;
    }
    HOST_TEST_ASSERT_STREQ("三明治", recipe_store_persistent_at(&fixture.store, 0)->name);
}

static void twenty_one_persistent_recipes_are_rejected_with_the_documented_limit(void)
{
    http_fixture_t fixture;
    http_controller_response_t response;
    cJSON *request_root = cJSON_CreateObject();
    cJSON *recipes = cJSON_AddArrayToObject(request_root, "recipes");

    for (int i = 0; i < RECIPE_STORE_MAX_PERSISTENT + 1; ++i) {
        cJSON *recipe = cJSON_CreateObject();
        cJSON_AddStringToObject(recipe, "name", "remote");
        cJSON *steps = cJSON_AddArrayToObject(recipe, "steps");
        cJSON *step = cJSON_CreateObject();
        cJSON_AddNumberToObject(step, "grindSetting", 100);
        cJSON_AddNumberToObject(step, "motorValue", 200);
        cJSON_AddNumberToObject(step, "feedValue", 10);
        cJSON_AddItemToArray(steps, step);
        cJSON_AddItemToArray(recipes, recipe);
    }
    char *body = cJSON_PrintUnformatted(request_root);
    cJSON_Delete(request_root);
    HOST_TEST_ASSERT_TRUE(body != NULL);
    if (body == NULL) {
        return;
    }

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);
    cJSON_free(body);

    HOST_TEST_ASSERT_EQ_INT(400, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_STREQ(
            "too_many",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "error")));
        HOST_TEST_ASSERT_EQ_INT(
            RECIPE_STORE_MAX_PERSISTENT,
            cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(root, "max")));
        cJSON_Delete(root);
    }
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
}

static void malformed_json_returns_validation_details_without_modifying_recipes(void)
{
    static const char body[] = "{not-json";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(400, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_STREQ(
            "validation",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "error")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsString(cJSON_GetObjectItemCaseSensitive(root, "details")));
        cJSON_Delete(root);
    }
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);
}

static void fractional_step_values_return_validation_details(void)
{
    static const char body[] =
        "{\"recipes\":[{\"name\":\"非法步进\",\"steps\":[{"
        "\"grindSetting\":1.5,\"motorValue\":200,\"feedValue\":10}]}]}";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(400, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_STREQ(
            "validation",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "error")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsString(cJSON_GetObjectItemCaseSensitive(root, "details")));
        cJSON_Delete(root);
    }
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
    HOST_TEST_ASSERT_STREQ("三明治", recipe_store_persistent_at(&fixture.store, 0)->name);
}

static void reference_dose_with_multiple_decimal_places_is_rejected(void)
{
    static const char body[] =
        "{\"recipes\":[{\"name\":\"非法豆重\",\"steps\":[{"
        "\"grindSetting\":500,\"motorValue\":200,\"feedValue\":10,"
        "\"referenceDoseGrams\":16.55}]}]}";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(400, response.status_code);
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
    HOST_TEST_ASSERT_STREQ("三明治", recipe_store_persistent_at(&fixture.store, 0)->name);
}

static void out_of_range_step_values_return_validation_details(void)
{
    static const char body[] =
        "{\"recipes\":[{\"name\":\"越界\",\"steps\":[{"
        "\"grindSetting\":1501,\"motorValue\":200,\"feedValue\":10}]}]}";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(400, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_STREQ(
            "validation",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "error")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsString(cJSON_GetObjectItemCaseSensitive(root, "details")));
        cJSON_Delete(root);
    }
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
    HOST_TEST_ASSERT_STREQ("三明治", recipe_store_persistent_at(&fixture.store, 0)->name);
}

static void trailing_garbage_after_valid_json_is_rejected(void)
{
    static const char body[] = "{\"recipes\":[]} trailing";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(400, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_STREQ(
            "validation",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "error")));
        cJSON_Delete(root);
    }
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
}

static void missing_recipe_ids_are_generated_for_persistent_and_free_recipes(void)
{
    static const char persistent_body[] =
        "{\"recipes\":["
        "{\"name\":\"无ID一\",\"steps\":[{\"grindSetting\":1,"
        "\"motorValue\":2,\"feedValue\":3}]},"
        "{\"name\":\"无ID二\",\"steps\":[{\"grindSetting\":4,"
        "\"motorValue\":5,\"feedValue\":6}]}"
        "]}";
    static const char free_body[] =
        "{\"name\":\"自由无ID\",\"steps\":[{\"grindSetting\":7,"
        "\"motorValue\":8,\"feedValue\":9}]}";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes",
                    persistent_body, strlen(persistent_body), &response);
    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    const recipe_t *first = recipe_store_persistent_at(&fixture.store, 0);
    const recipe_t *second = recipe_store_persistent_at(&fixture.store, 1);
    HOST_TEST_ASSERT_TRUE(first != NULL && second != NULL);
    if (first != NULL && second != NULL) {
        HOST_TEST_ASSERT_TRUE(first->id[0] != '\0');
        HOST_TEST_ASSERT_TRUE(second->id[0] != '\0');
        HOST_TEST_ASSERT_TRUE(strcmp(first->id, second->id) != 0);
    }

    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes/temporary",
                    free_body, strlen(free_body), &response);
    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    const recipe_t *free_recipe = recipe_store_free(&fixture.store);
    HOST_TEST_ASSERT_TRUE(free_recipe != NULL);
    if (free_recipe != NULL) {
        HOST_TEST_ASSERT_TRUE(free_recipe->id[0] != '\0');
    }
}

static void generated_ids_avoid_client_supplied_ids(void)
{
    static const char body[] =
        "{\"recipes\":["
        "{\"id\":\"gw-2\",\"name\":\"客户端ID\",\"steps\":[{"
        "\"grindSetting\":1,\"motorValue\":2,\"feedValue\":3}]},"
        "{\"name\":\"待生成ID\",\"steps\":[{\"grindSetting\":4,"
        "\"motorValue\":5,\"feedValue\":6}]}"
        "]}";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    const recipe_t *generated = recipe_store_persistent_at(&fixture.store, 1);
    HOST_TEST_ASSERT_TRUE(generated != NULL);
    if (generated != NULL) {
        HOST_TEST_ASSERT_TRUE(generated->id[0] != '\0');
        HOST_TEST_ASSERT_TRUE(strcmp(generated->id, "gw-2") != 0);
    }
}

static void invalid_temporary_recipe_preserves_the_previous_free_recipe(void)
{
    static const char body[] =
        "{\"steps\":[{\"grindSetting\":1,\"motorValue\":2,\"feedValue\":3}]}";
    http_fixture_t fixture;
    http_controller_response_t response;
    recipe_t old_free = test_recipe();

    fixture_init(&fixture);
    strcpy(old_free.name, "保留自由");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_set_free(&fixture.store, &old_free));
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes/temporary",
                    body, strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(400, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_STREQ(
            "validation",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "error")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsString(cJSON_GetObjectItemCaseSensitive(root, "details")));
        cJSON_Delete(root);
    }
    const recipe_t *free_recipe = recipe_store_free(&fixture.store);
    HOST_TEST_ASSERT_TRUE(free_recipe != NULL);
    if (free_recipe != NULL) {
        HOST_TEST_ASSERT_STREQ("保留自由", free_recipe->name);
    }
}

static void empty_persistent_array_clears_only_the_persistent_group(void)
{
    static const char body[] = "{\"recipes\":[]}";
    http_fixture_t fixture;
    http_controller_response_t response;
    recipe_t free_recipe = test_recipe();

    fixture_init(&fixture);
    strcpy(free_recipe.name, "保留自由");
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_set_free(&fixture.store, &free_recipe));
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_EQ_INT(
            0, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(root, "count")));
        cJSON_Delete(root);
    }
    HOST_TEST_ASSERT_EQ_INT(0, recipe_store_persistent_count(&fixture.store));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_FREE,
                            recipe_store_selection(&fixture.store).type);
    HOST_TEST_ASSERT_STREQ("保留自由", recipe_store_free(&fixture.store)->name);
}

static void exactly_twenty_persistent_recipes_are_accepted(void)
{
    http_fixture_t fixture;
    http_controller_response_t response;
    cJSON *request_root = cJSON_CreateObject();
    cJSON *recipes = cJSON_AddArrayToObject(request_root, "recipes");

    for (int i = 0; i < RECIPE_STORE_MAX_PERSISTENT; ++i) {
        cJSON *recipe = cJSON_CreateObject();
        cJSON_AddStringToObject(recipe, "name", "remote");
        cJSON *steps = cJSON_AddArrayToObject(recipe, "steps");
        cJSON *step = cJSON_CreateObject();
        cJSON_AddNumberToObject(step, "grindSetting", i);
        cJSON_AddNumberToObject(step, "motorValue", 200);
        cJSON_AddNumberToObject(step, "feedValue", 10);
        cJSON_AddItemToArray(steps, step);
        cJSON_AddItemToArray(recipes, recipe);
    }
    char *body = cJSON_PrintUnformatted(request_root);
    cJSON_Delete(request_root);
    HOST_TEST_ASSERT_TRUE(body != NULL);
    if (body == NULL) {
        return;
    }

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);
    cJSON_free(body);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_MAX_PERSISTENT,
                            recipe_store_persistent_count(&fixture.store));
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);
}

static void status_preserves_an_unknown_raw_system_state(void)
{
    http_fixture_t fixture;
    http_controller_response_t response;
    const grinder_snapshot_t snapshot = {
        .connected = true,
        .activity = GRINDER_ACTIVITY_UNKNOWN,
        .sys_state_valid = true,
        .sys_state = 2,
    };

    fixture_init(&fixture);
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    call_controller(&fixture, HTTP_CONTROLLER_GET, "/api/v1/status", NULL, 0,
                    &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        cJSON *grinder = cJSON_GetObjectItemCaseSensitive(root, "grinder");
        HOST_TEST_ASSERT_EQ_INT(
            2, cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(grinder, "sysState")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(
            grinder, "servoAngle")));
        cJSON_Delete(root);
    }
}

static void disconnected_status_does_not_expose_stale_grinder_values(void)
{
    http_fixture_t fixture;
    http_controller_response_t response;
    const grinder_snapshot_t snapshot = {
        .connected = false,
        .activity = GRINDER_ACTIVITY_IDLE,
        .sys_state_valid = true,
        .sys_state = 0,
        .current_grind_valid = true,
        .current_grind = 830,
        .target_grind_valid = true,
        .target_grind = 830,
        .motor_valid = true,
        .motor = 800,
        .feed_valid = true,
        .feed = 20,
    };

    fixture_init(&fixture);
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    call_controller(&fixture, HTTP_CONTROLLER_GET, "/api/v1/status", NULL, 0,
                    &response);

    HOST_TEST_ASSERT_EQ_INT(200, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        cJSON *grinder = cJSON_GetObjectItemCaseSensitive(root, "grinder");
        HOST_TEST_ASSERT_TRUE(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(
            grinder, "connected")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(grinder, "name")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(grinder, "address")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(grinder, "sysState")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(grinder, "servoAngle")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(grinder, "tfAngle")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(grinder, "mtRpm")));
        HOST_TEST_ASSERT_TRUE(cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(grinder, "xdRpm")));
        cJSON_Delete(root);
    }
}

static void storage_failure_returns_500_without_changing_the_in_memory_group(void)
{
    static const char body[] = "{\"recipes\":[]}";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    fixture.store.storage.write = failing_storage_write;
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/recipes", body,
                    strlen(body), &response);

    HOST_TEST_ASSERT_EQ_INT(500, response.status_code);
    cJSON *root = cJSON_Parse(response.body);
    HOST_TEST_ASSERT_TRUE(root != NULL);
    if (root != NULL) {
        HOST_TEST_ASSERT_STREQ(
            "storage_error",
            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "error")));
        cJSON_Delete(root);
    }
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_persistent_count(&fixture.store));
    HOST_TEST_ASSERT_STREQ("三明治", recipe_store_persistent_at(&fixture.store, 0)->name);
}

static void unknown_control_routes_are_404_and_never_reach_the_device(void)
{
    static const char body[] = "{}";
    http_fixture_t fixture;
    http_controller_response_t response;

    fixture_init(&fixture);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/grinder/start", body,
                    strlen(body), &response);
    HOST_TEST_ASSERT_EQ_INT(404, response.status_code);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/grinder/stop", body,
                    strlen(body), &response);
    HOST_TEST_ASSERT_EQ_INT(404, response.status_code);
    call_controller(&fixture, HTTP_CONTROLLER_PUT, "/api/v1/grinder/params", body,
                    strlen(body), &response);
    HOST_TEST_ASSERT_EQ_INT(404, response.status_code);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);
}

int main(void)
{
    HOST_TEST_RUN(status_reports_the_gateway_identity_and_release_version);
    HOST_TEST_RUN(status_reports_the_complete_connected_idle_snapshot);
    HOST_TEST_RUN(status_reports_the_active_recipe_run_and_playback_phase);
    HOST_TEST_RUN(status_distinguishes_await_next_from_syncing);
    HOST_TEST_RUN(get_recipes_exports_persistent_free_and_full_step_schema);
    HOST_TEST_RUN(get_recipes_formats_integer_reference_dose_as_an_exact_decimal);
    HOST_TEST_RUN(put_persistent_replaces_the_whole_group_without_touching_the_grinder);
    HOST_TEST_RUN(a_json_nul_escape_cannot_truncate_recipe_strings);
    HOST_TEST_RUN(recipe_run_rejects_replacement_with_the_current_playback_position);
    HOST_TEST_RUN(put_temporary_replaces_only_the_free_recipe);
    HOST_TEST_RUN(oversized_json_is_rejected_before_it_can_replace_recipes);
    HOST_TEST_RUN(twenty_one_persistent_recipes_are_rejected_with_the_documented_limit);
    HOST_TEST_RUN(malformed_json_returns_validation_details_without_modifying_recipes);
    HOST_TEST_RUN(fractional_step_values_return_validation_details);
    HOST_TEST_RUN(reference_dose_with_multiple_decimal_places_is_rejected);
    HOST_TEST_RUN(out_of_range_step_values_return_validation_details);
    HOST_TEST_RUN(trailing_garbage_after_valid_json_is_rejected);
    HOST_TEST_RUN(missing_recipe_ids_are_generated_for_persistent_and_free_recipes);
    HOST_TEST_RUN(generated_ids_avoid_client_supplied_ids);
    HOST_TEST_RUN(invalid_temporary_recipe_preserves_the_previous_free_recipe);
    HOST_TEST_RUN(empty_persistent_array_clears_only_the_persistent_group);
    HOST_TEST_RUN(exactly_twenty_persistent_recipes_are_accepted);
    HOST_TEST_RUN(status_preserves_an_unknown_raw_system_state);
    HOST_TEST_RUN(disconnected_status_does_not_expose_stale_grinder_values);
    HOST_TEST_RUN(storage_failure_returns_500_without_changing_the_in_memory_group);
    HOST_TEST_RUN(unknown_control_routes_are_404_and_never_reach_the_device);
    return host_test_report("http_controller");
}
