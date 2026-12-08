#include "actions.h"
#include "fake_device.h"
#include "host_test.h"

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

static const recipe_limits_t test_limits = {
    .grind = {.minimum = 0, .maximum = 1500},
    .motor = {.minimum = 0, .maximum = 1500},
    .feed = {.minimum = 0, .maximum = 150},
};

typedef struct {
    recipe_store_t store;
    fake_device_t fake;
    actions_t actions;
} actions_fixture_t;

static recipe_t test_recipe(void)
{
    return (recipe_t){
        .name = "测试方案",
        .step_count = 1,
        .steps = {{
            .label = "第一步",
            .grind_setting = 830,
            .motor_value = 1200,
            .feed_value = 88,
        }},
    };
}

static grinder_snapshot_t matching_snapshot(void)
{
    return (grinder_snapshot_t){
        .connected = true,
        .activity = GRINDER_ACTIVITY_IDLE,
        .current_grind_valid = true,
        .current_grind = 830,
        .target_grind_valid = true,
        .target_grind = 830,
        .motor_valid = true,
        .motor = 1200,
        .feed_valid = true,
        .feed = 88,
    };
}

static void fixture_init(actions_fixture_t *fixture,
                         const recipe_t *recipe,
                         const grinder_snapshot_t *snapshot)
{
    const recipe_storage_t storage = {
        .read = empty_storage_read,
        .write = empty_storage_write,
    };

    memset(fixture, 0, sizeof(*fixture));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&fixture->store, &storage,
                                              &test_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_replace_persistent(&fixture->store,
                                                            recipe, 1));
    fake_device_init(&fixture->fake);
    fake_device_set_snapshot(&fixture->fake, snapshot);
    actions_init(&fixture->actions, &fixture->store,
                 fake_device_device(&fixture->fake));
}

static void assert_settled_phase(const grinder_snapshot_t *snapshot,
                                 actions_phase_t expected)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    const recipe_selection_t selection = {
        .type = RECIPE_SELECTION_PERSISTENT,
        .persistent_index = 0,
    };

    fixture_init(&fixture, &recipe, snapshot);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_select(&fixture.actions, selection, 100));
    actions_tick(&fixture.actions, 1099);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    actions_tick(&fixture.actions, 1100);
    HOST_TEST_ASSERT_EQ_INT(expected, actions_status(&fixture.actions).phase);
}

static void selection_settles_for_one_second_before_comparing_snapshot(void)
{
    grinder_snapshot_t snapshot = matching_snapshot();

    assert_settled_phase(&snapshot, ACTIONS_PHASE_READY);
    snapshot.current_grind = 831;
    assert_settled_phase(&snapshot, ACTIONS_PHASE_NEEDS_SYNC);
    snapshot = matching_snapshot();
    snapshot.connected = false;
    assert_settled_phase(&snapshot, ACTIONS_PHASE_UNAVAILABLE);
    snapshot = matching_snapshot();
    snapshot.activity = GRINDER_ACTIVITY_UNKNOWN;
    assert_settled_phase(&snapshot, ACTIONS_PHASE_UNAVAILABLE);
    snapshot = matching_snapshot();
    snapshot.motor_valid = false;
    assert_settled_phase(&snapshot, ACTIONS_PHASE_UNAVAILABLE);
}

static void settle_selected(actions_fixture_t *fixture)
{
    const recipe_selection_t selection = {
        .type = RECIPE_SELECTION_PERSISTENT,
        .persistent_index = 0,
    };

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_select(&fixture->actions, selection, 0));
    actions_tick(&fixture->actions, 1000);
}

static void short_press_synchronizes_parameters_with_retry_and_no_auto_start(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    snapshot.current_grind = 500;
    snapshot.target_grind = 500;
    snapshot.motor = 700;
    snapshot.feed = 20;
    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&fixture.actions).phase);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 1001));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(830, fixture.fake.last_params.grind);
    HOST_TEST_ASSERT_EQ_INT(1200, fixture.fake.last_params.motor);
    HOST_TEST_ASSERT_EQ_INT(88, fixture.fake.last_params.feed);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_IGNORED,
                            actions_short_press(&fixture.actions, 1002));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.set_params_calls);

    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_TIMEOUT));
    actions_tick(&fixture.actions, 1003);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNC_FAILED,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 1004));
    HOST_TEST_ASSERT_EQ_INT(2, fixture.fake.set_params_calls);

    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 1005);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).recipe_run_active);
}

static void manual_sync_locks_local_selection_and_editing(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();
    const recipe_selection_t selection = {
        .type = RECIPE_SELECTION_PERSISTENT,
        .persistent_index = 0,
    };

    snapshot.current_grind = 500;
    snapshot.target_grind = 500;
    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 1001));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_IGNORED,
                            actions_select(&fixture.actions, selection, 1002));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_IGNORED,
                            actions_long_press(&fixture.actions, 1003));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_IGNORED,
                            actions_pair(&fixture.actions, 0));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.set_params_calls);
}

static void disconnected_short_press_requests_reconnect_then_recompares(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    snapshot.connected = false;
    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_UNAVAILABLE_DISCONNECTED,
                            actions_status(&fixture.actions).unavailable_reason);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 1001));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.connect_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);

    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 1002);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    actions_tick(&fixture.actions, 2001);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
}

static void automatic_reconnect_ignores_manual_reconnect_short_press(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    snapshot.connected = false;
    snapshot.connecting = true;
    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_UNAVAILABLE_DISCONNECTED,
                            actions_status(&fixture.actions).unavailable_reason);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_IGNORED,
                            actions_short_press(&fixture.actions, 1001));

    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.connect_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_UNAVAILABLE,
                            actions_status(&fixture.actions).phase);
}

static void automatic_reconnect_backoff_ignores_manual_reconnect_short_press(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    snapshot.connected = false;
    snapshot.connecting = false;
    snapshot.reconnecting = true;
    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_IGNORED,
                            actions_short_press(&fixture.actions, 1001));
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.connect_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_UNAVAILABLE,
                            actions_status(&fixture.actions).phase);
}

static void explicit_connect_restarts_comparison_while_disconnect_settle_is_pending(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_disconnect(&fixture.actions, 1001));
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 1002);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_connect(&fixture.actions, 1100));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.connect_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 1101);
    actions_tick(&fixture.actions, 2099);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    actions_tick(&fixture.actions, 2100);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
}

static void local_disconnect_finishes_before_connection_is_recompared(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_disconnect(&fixture.actions, 1001));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.disconnect_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 1002);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    actions_tick(&fixture.actions, 2001);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_UNAVAILABLE,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_UNAVAILABLE_DISCONNECTED,
                            actions_status(&fixture.actions).unavailable_reason);

    actions_fixture_t active_fixture;
    snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
    fixture_init(&active_fixture, &recipe, &snapshot);
    settle_selected(&active_fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_DEVICE_ERROR,
                            actions_disconnect(&active_fixture.actions, 3000));
    HOST_TEST_ASSERT_EQ_INT(0, active_fixture.fake.disconnect_calls);
}

static void start_rechecks_snapshot_and_single_step_run_tracks_activity(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);

    snapshot.current_grind = 831;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_IGNORED,
                            actions_short_press(&fixture.actions, 1001));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);

    snapshot = matching_snapshot();
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 1002);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 1003));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_STARTING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(actions_status(&fixture.actions).recipe_run_active);

    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 1004);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_STARTING,
                            actions_status(&fixture.actions).phase);

    snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 1005);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_RUNNING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, actions_status(&fixture.actions).run_step_count);
    HOST_TEST_ASSERT_EQ_INT(0, actions_status(&fixture.actions).run_step_index);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_IGNORED,
                            actions_short_press(&fixture.actions, 1006));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.start_calls);

    snapshot.activity = GRINDER_ACTIVITY_IDLE;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 1007);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPLETE,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);
    HOST_TEST_ASSERT_TRUE(actions_status(&fixture.actions).run_recipe != NULL);
    HOST_TEST_ASSERT_EQ_INT(1, actions_status(&fixture.actions).run_step_count);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 1008));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    actions_tick(&fixture.actions, 2008);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
}

static void failed_start_short_press_recompares_without_retrying_start(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);
    fake_device_reject_next_operation(&fixture.fake, GRINDER_DEVICE_RESULT_FAILED);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_DEVICE_ERROR,
                            actions_short_press(&fixture.actions, 1001));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_START_FAILED,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 1002));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    snapshot.current_grind = 831;
    snapshot.target_grind = 831;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 1003);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    actions_tick(&fixture.actions, 2002);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).recipe_run_active);
}

static void complete_start_and_mark_active(actions_fixture_t *fixture,
                                           grinder_snapshot_t *snapshot)
{
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture->fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture->actions, 2000);
    snapshot->activity = GRINDER_ACTIVITY_ACTIVE;
    fake_device_set_snapshot(&fixture->fake, snapshot);
    actions_tick(&fixture->actions, 2001);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_RUNNING,
                            actions_status(&fixture->actions).phase);
}

static void multi_step_run_prepares_each_next_step_without_auto_starting(void)
{
    actions_fixture_t fixture;
    recipe_t recipe = test_recipe();
    recipe_step_t second = recipe.steps[0];
    recipe_step_t third = recipe.steps[0];
    grinder_snapshot_t snapshot = matching_snapshot();

    second.grind_setting = 600;
    second.motor_value = 900;
    second.feed_value = 40;
    third.grind_setting = 300;
    third.motor_value = 500;
    third.feed_value = 10;
    HOST_TEST_ASSERT_TRUE(recipe_add_step(&recipe, &second, &test_limits));
    HOST_TEST_ASSERT_TRUE(recipe_add_step(&recipe, &third, &test_limits));
    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 1001));
    complete_start_and_mark_active(&fixture, &snapshot);
    snapshot.activity = GRINDER_ACTIVITY_IDLE;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 2002);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_PREPARING_NEXT,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, actions_status(&fixture.actions).run_step_index);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(600, fixture.fake.last_params.grind);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.start_calls);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 2003);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_AWAIT_NEXT,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.start_calls);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 2004));
    HOST_TEST_ASSERT_EQ_INT(2, fixture.fake.start_calls);
    complete_start_and_mark_active(&fixture, &snapshot);
    snapshot.activity = GRINDER_ACTIVITY_IDLE;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 2005);
    HOST_TEST_ASSERT_EQ_INT(2, actions_status(&fixture.actions).run_step_index);
    HOST_TEST_ASSERT_EQ_INT(2, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(300, fixture.fake.last_params.grind);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 2006);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_AWAIT_NEXT,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(2, fixture.fake.start_calls);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 2007));
    HOST_TEST_ASSERT_EQ_INT(3, fixture.fake.start_calls);
    complete_start_and_mark_active(&fixture, &snapshot);
    snapshot.current_grind = 300;
    snapshot.target_grind = 300;
    snapshot.motor = 500;
    snapshot.feed = 10;
    snapshot.activity = GRINDER_ACTIVITY_IDLE;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 2008);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(2, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(3, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPLETE,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(actions_status(&fixture.actions).run_recipe != NULL);
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 2009);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPLETE,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 2010));
    actions_tick(&fixture.actions, 3010);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&fixture.actions).phase);
}

static recipe_t two_step_recipe(void)
{
    recipe_t recipe = test_recipe();
    recipe_step_t second = recipe.steps[0];

    second.grind_setting = 600;
    second.motor_value = 900;
    second.feed_value = 40;
    HOST_TEST_ASSERT_TRUE(recipe_add_step(&recipe, &second, &test_limits));
    return recipe;
}

static void start_first_step(actions_fixture_t *fixture,
                             grinder_snapshot_t *snapshot)
{
    settle_selected(fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture->actions, 1001));
    complete_start_and_mark_active(fixture, snapshot);
}

static void reach_next_step_preparation(actions_fixture_t *fixture,
                                        grinder_snapshot_t *snapshot)
{
    start_first_step(fixture, snapshot);
    snapshot->activity = GRINDER_ACTIVITY_IDLE;
    fake_device_set_snapshot(&fixture->fake, snapshot);
    actions_tick(&fixture->actions, 2002);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_PREPARING_NEXT,
                            actions_status(&fixture->actions).phase);
}

static void editing_a_persistent_recipe_saves_once_and_recompares(void)
{
    actions_fixture_t fixture;
    recipe_t updated = test_recipe();
    const grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &updated, &snapshot);
    settle_selected(&fixture);
    updated.steps[0].motor_value = 900;
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_update_persistent(&fixture.actions, 0, &updated));
    HOST_TEST_ASSERT_EQ_INT(900,
                            recipe_store_selected(&fixture.store)->steps[0].motor_value);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_NOT_FOUND,
                            actions_update_persistent(&fixture.actions, 1, &updated));

    actions_fixture_t running;
    recipe_t original = test_recipe();
    grinder_snapshot_t running_snapshot = matching_snapshot();
    fixture_init(&running, &original, &running_snapshot);
    start_first_step(&running, &running_snapshot);
    original.steps[0].motor_value = 700;
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_GATEWAY_BUSY,
                            actions_update_persistent(&running.actions, 0, &original));
    HOST_TEST_ASSERT_EQ_INT(1200,
                            recipe_store_selected(&running.store)->steps[0].motor_value);
}

static void long_press_stops_running_and_requests_edit_when_not_running(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &recipe, &snapshot);
    start_first_step(&fixture, &snapshot);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_long_press(&fixture.actions, 3000));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.stop_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_STOPPING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(actions_status(&fixture.actions).recipe_run_active);

    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 3001);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_STOPPING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(actions_status(&fixture.actions).recipe_run_active);

    snapshot.activity = GRINDER_ACTIVITY_IDLE;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 3002);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_EDIT_REQUESTED,
                            actions_long_press(&fixture.actions, 3003));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.stop_calls);
}

static void long_press_aborts_multi_step_run_without_extra_stop_or_start(void)
{
    actions_fixture_t waiting;
    const recipe_t recipe = two_step_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&waiting, &recipe, &snapshot);
    reach_next_step_preparation(&waiting, &snapshot);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &waiting.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&waiting.actions, 3000);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_AWAIT_NEXT,
                            actions_status(&waiting.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_long_press(&waiting.actions, 3001));
    HOST_TEST_ASSERT_TRUE(!actions_status(&waiting.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(0, waiting.fake.stop_calls);
    HOST_TEST_ASSERT_EQ_INT(1, waiting.fake.start_calls);

    actions_fixture_t preparing;
    snapshot = matching_snapshot();
    fixture_init(&preparing, &recipe, &snapshot);
    reach_next_step_preparation(&preparing, &snapshot);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_long_press(&preparing.actions, 3002));
    HOST_TEST_ASSERT_TRUE(!actions_status(&preparing.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(0, preparing.fake.stop_calls);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &preparing.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&preparing.actions, 3003);
    HOST_TEST_ASSERT_TRUE(!actions_status(&preparing.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&preparing.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, preparing.fake.start_calls);
}

static void recipe_sync_refreshes_idle_comparison_without_changing_selection(void)
{
    actions_fixture_t persistent_fixture;
    recipe_t incoming = test_recipe();
    const grinder_snapshot_t snapshot = matching_snapshot();
    const recipe_selection_t free_selection = {
        .type = RECIPE_SELECTION_FREE,
    };

    fixture_init(&persistent_fixture, &incoming, &snapshot);
    settle_selected(&persistent_fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&persistent_fixture.actions).phase);
    incoming.steps[0].grind_setting = 500;
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_replace_persistent(&persistent_fixture.actions,
                                                       &incoming, 1));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&persistent_fixture.actions).phase);

    actions_fixture_t free_fixture;
    recipe_t free_recipe = test_recipe();
    fixture_init(&free_fixture, &free_recipe, &snapshot);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_set_free(&free_fixture.actions, &free_recipe));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_select(&free_fixture.actions, free_selection,
                                           2000));
    actions_tick(&free_fixture.actions, 3000);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&free_fixture.actions).phase);
    free_recipe.steps[0].motor_value = 900;
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_set_free(&free_fixture.actions, &free_recipe));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&free_fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_FREE,
                            recipe_store_selection(&free_fixture.store).type);
}

static void disconnection_ends_playback_without_late_writes_or_auto_resume(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = two_step_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &recipe, &snapshot);
    reach_next_step_preparation(&fixture, &snapshot);
    snapshot.connected = false;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 3000);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_UNAVAILABLE,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);

    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 3001);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_UNAVAILABLE,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.set_params_calls);

    snapshot = matching_snapshot();
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 3002);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 3003));
    complete_start_and_mark_active(&fixture, &snapshot);
    snapshot.connected = false;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 3004);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_UNAVAILABLE,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);
}

static void stop_failures_remain_running_and_allow_long_press_retry(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &recipe, &snapshot);
    start_first_step(&fixture, &snapshot);
    fake_device_reject_next_operation(&fixture.fake,
                                      GRINDER_DEVICE_RESULT_FAILED);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_DEVICE_ERROR,
                            actions_long_press(&fixture.actions, 3000));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_RUNNING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(actions_status(&fixture.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_long_press(&fixture.actions, 3001));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_STOPPING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.stop_calls);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_TIMEOUT));
    actions_tick(&fixture.actions, 3002);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_RUNNING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(actions_status(&fixture.actions).recipe_run_active);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_long_press(&fixture.actions, 3003));
    HOST_TEST_ASSERT_EQ_INT(2, fixture.fake.stop_calls);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 3004);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_STOPPING,
                            actions_status(&fixture.actions).phase);
    snapshot.activity = GRINDER_ACTIVITY_IDLE;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 3005);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
}

static void assert_unavailable_reason(grinder_snapshot_t snapshot,
                                      actions_unavailable_reason_t expected)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();

    fixture_init(&fixture, &recipe, &snapshot);
    settle_selected(&fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_UNAVAILABLE,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(expected,
                            actions_status(&fixture.actions).unavailable_reason);
}

static void unavailable_status_exposes_why_the_grinder_cannot_be_used(void)
{
    grinder_snapshot_t snapshot = matching_snapshot();

    snapshot.connected = false;
    assert_unavailable_reason(snapshot, ACTIONS_UNAVAILABLE_DISCONNECTED);
    snapshot = matching_snapshot();
    snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
    assert_unavailable_reason(snapshot, ACTIONS_UNAVAILABLE_BUSY);
    snapshot = matching_snapshot();
    snapshot.activity = GRINDER_ACTIVITY_UNKNOWN;
    assert_unavailable_reason(snapshot, ACTIONS_UNAVAILABLE_STATE_UNKNOWN);
    snapshot = matching_snapshot();
    snapshot.motor_valid = false;
    assert_unavailable_reason(snapshot, ACTIONS_UNAVAILABLE_STATE_UNKNOWN);

    actions_fixture_t occupied_fixture;
    const recipe_t recipe = test_recipe();
    snapshot = matching_snapshot();
    snapshot.connected = false;
    fixture_init(&occupied_fixture, &recipe, &snapshot);
    const grinder_device_event_t occupied = {
        .type = GRINDER_DEVICE_EVENT_OCCUPIED,
    };
    fake_device_push_event(&occupied_fixture.fake, &occupied);
    settle_selected(&occupied_fixture);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_UNAVAILABLE_BUSY,
                            actions_status(&occupied_fixture.actions).unavailable_reason);

    actions_fixture_t empty_fixture;
    snapshot = matching_snapshot();
    fixture_init(&empty_fixture, &recipe, &snapshot);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_replace_persistent(&empty_fixture.actions,
                                                       NULL, 0));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_UNAVAILABLE_NO_RECIPE,
                            actions_status(&empty_fixture.actions).unavailable_reason);
}

static void next_step_sync_failure_can_be_retried_without_auto_starting(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = two_step_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &recipe, &snapshot);
    reach_next_step_preparation(&fixture, &snapshot);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_TIMEOUT));
    actions_tick(&fixture.actions, 3000);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_STEP_SYNC_FAILED,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(actions_status(&fixture.actions).recipe_run_active);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.start_calls);

    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 3001));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_PREPARING_NEXT,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(2, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(600, fixture.fake.last_params.grind);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 3002);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_AWAIT_NEXT,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.start_calls);
}

static void awaited_step_reprepares_when_grinder_parameters_have_drifted(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = two_step_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &recipe, &snapshot);
    reach_next_step_preparation(&fixture, &snapshot);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 3000);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_AWAIT_NEXT,
                            actions_status(&fixture.actions).phase);

    snapshot.current_grind = 700;
    snapshot.target_grind = 700;
    snapshot.motor = 1000;
    snapshot.feed = 50;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 3001);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_IGNORED,
                            actions_short_press(&fixture.actions, 3002));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_PREPARING_NEXT,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(2, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(600, fixture.fake.last_params.grind);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.start_calls);

    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 3003);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_AWAIT_NEXT,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 3004));
    HOST_TEST_ASSERT_EQ_INT(2, fixture.fake.start_calls);
}

static void occupied_grinder_is_reported_until_a_connection_is_available(void)
{
    actions_fixture_t fixture;
    const recipe_t recipe = test_recipe();
    const grinder_snapshot_t snapshot = matching_snapshot();

    fixture_init(&fixture, &recipe, &snapshot);
    const grinder_device_event_t occupied = {
        .type = GRINDER_DEVICE_EVENT_OCCUPIED,
    };
    fake_device_push_event(&fixture.fake, &occupied);
    actions_tick(&fixture.actions, 1000);
    HOST_TEST_ASSERT_TRUE(actions_status(&fixture.actions).occupied);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.stop_calls);

    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 1001);
    HOST_TEST_ASSERT_TRUE(!actions_status(&fixture.actions).occupied);
}

static void assert_free_name(actions_fixture_t *fixture, const char *expected)
{
    const recipe_t *recipe = recipe_store_free(&fixture->store);

    HOST_TEST_ASSERT_TRUE(recipe != NULL);
    if (recipe != NULL) {
        HOST_TEST_ASSERT_STREQ(expected, recipe->name);
    }
}

static void only_an_active_recipe_run_rejects_recipe_sync_and_selection(void)
{
    actions_fixture_t fixture;
    recipe_t incoming = test_recipe();
    recipe_t free_recipe = test_recipe();
    grinder_snapshot_t snapshot = matching_snapshot();
    const recipe_selection_t first = {
        .type = RECIPE_SELECTION_PERSISTENT,
        .persistent_index = 0,
    };

    strcpy(incoming.name, "初始");
    fixture_init(&fixture, &incoming, &snapshot);
    snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 1000);
    strcpy(incoming.name, "外部忙也可同步");
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_replace_persistent(&fixture.actions,
                                                       &incoming, 1));
    HOST_TEST_ASSERT_STREQ("外部忙也可同步",
                           recipe_store_selected(&fixture.store)->name);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.fake.set_params_calls);

    snapshot.connected = false;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 1001);
    strcpy(free_recipe.name, "断连也可同步自由");
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_set_free(&fixture.actions, &free_recipe));

    snapshot = matching_snapshot();
    snapshot.current_grind = 500;
    snapshot.motor = 700;
    snapshot.feed = 20;
    fake_device_set_snapshot(&fixture.fake, &snapshot);
    actions_tick(&fixture.actions, 1002);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 1003));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&fixture.actions).phase);
    strcpy(incoming.name, "同步中可覆盖");
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_replace_persistent(&fixture.actions,
                                                       &incoming, 1));
    HOST_TEST_ASSERT_STREQ("同步中可覆盖",
                           recipe_store_selected(&fixture.store)->name);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&fixture.actions).phase);

    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(
        &fixture.fake, GRINDER_DEVICE_RESULT_OK));
    actions_tick(&fixture.actions, 1004);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_short_press(&fixture.actions, 1005));
    HOST_TEST_ASSERT_TRUE(actions_status(&fixture.actions).recipe_run_active);
    strcpy(incoming.name, "不应写入");
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_GATEWAY_BUSY,
                            actions_replace_persistent(&fixture.actions,
                                                       &incoming, 1));
    HOST_TEST_ASSERT_STREQ("同步中可覆盖",
                           recipe_store_selected(&fixture.store)->name);
    strcpy(free_recipe.name, "不应覆盖自由");
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_GATEWAY_BUSY,
                            actions_set_free(&fixture.actions, &free_recipe));
    assert_free_name(&fixture, "断连也可同步自由");
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_GATEWAY_BUSY,
                            actions_select(&fixture.actions, first, 1006));
    HOST_TEST_ASSERT_STREQ("同步中可覆盖",
                           recipe_store_selected(&fixture.store)->name);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_GATEWAY_BUSY,
                            actions_pair(&fixture.actions, 0));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.fake.start_calls);
}

int main(void)
{
    HOST_TEST_RUN(selection_settles_for_one_second_before_comparing_snapshot);
    HOST_TEST_RUN(short_press_synchronizes_parameters_with_retry_and_no_auto_start);
    HOST_TEST_RUN(manual_sync_locks_local_selection_and_editing);
    HOST_TEST_RUN(disconnected_short_press_requests_reconnect_then_recompares);
    HOST_TEST_RUN(automatic_reconnect_ignores_manual_reconnect_short_press);
    HOST_TEST_RUN(automatic_reconnect_backoff_ignores_manual_reconnect_short_press);
    HOST_TEST_RUN(explicit_connect_restarts_comparison_while_disconnect_settle_is_pending);
    HOST_TEST_RUN(local_disconnect_finishes_before_connection_is_recompared);
    HOST_TEST_RUN(start_rechecks_snapshot_and_single_step_run_tracks_activity);
    HOST_TEST_RUN(failed_start_short_press_recompares_without_retrying_start);
    HOST_TEST_RUN(multi_step_run_prepares_each_next_step_without_auto_starting);
    HOST_TEST_RUN(editing_a_persistent_recipe_saves_once_and_recompares);
    HOST_TEST_RUN(long_press_stops_running_and_requests_edit_when_not_running);
    HOST_TEST_RUN(long_press_aborts_multi_step_run_without_extra_stop_or_start);
    HOST_TEST_RUN(recipe_sync_refreshes_idle_comparison_without_changing_selection);
    HOST_TEST_RUN(disconnection_ends_playback_without_late_writes_or_auto_resume);
    HOST_TEST_RUN(stop_failures_remain_running_and_allow_long_press_retry);
    HOST_TEST_RUN(unavailable_status_exposes_why_the_grinder_cannot_be_used);
    HOST_TEST_RUN(next_step_sync_failure_can_be_retried_without_auto_starting);
    HOST_TEST_RUN(awaited_step_reprepares_when_grinder_parameters_have_drifted);
    HOST_TEST_RUN(occupied_grinder_is_reported_until_a_connection_is_available);
    HOST_TEST_RUN(only_an_active_recipe_run_rejects_recipe_sync_and_selection);

    return host_test_report("actions");
}
