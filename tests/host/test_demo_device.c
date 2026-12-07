#include "demo_device.h"
#include "host_test.h"

static grinder_snapshot_t prototype_idle_snapshot(void)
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

static void parameter_sync_finishes_asynchronously_without_changing_current_values_early(void)
{
    demo_device_t demo;
    const grinder_snapshot_t initial = prototype_idle_snapshot();
    const grinder_params_t params = {.grind = 420, .motor = 260, .feed = 8};
    grinder_snapshot_t snapshot;
    grinder_device_event_t event;

    demo_device_init(&demo, &initial);
    HOST_TEST_ASSERT_TRUE(grinder_device_poll_event(demo_device_device(&demo),
                                                    &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_SNAPSHOT_UPDATED, event.type);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_set_params(demo_device_device(&demo),
                                                      &params));
    demo_device_tick(&demo, 0);
    demo_device_tick(&demo, DEMO_DEVICE_SET_PARAMS_DURATION_MS - 1);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_EQ_INT(680, snapshot.current_grind);
    HOST_TEST_ASSERT_EQ_INT(800, snapshot.motor);
    HOST_TEST_ASSERT_EQ_INT(20, snapshot.feed);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(demo_device_device(&demo),
                                                     &event));

    demo_device_tick(&demo, DEMO_DEVICE_SET_PARAMS_DURATION_MS);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_EQ_INT(420, snapshot.current_grind);
    HOST_TEST_ASSERT_EQ_INT(260, snapshot.motor);
    HOST_TEST_ASSERT_EQ_INT(8, snapshot.feed);
    HOST_TEST_ASSERT_TRUE(grinder_device_poll_event(demo_device_device(&demo),
                                                    &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_OPERATION_COMPLETED, event.type);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_SET_PARAMS, event.operation);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(demo_device_device(&demo),
                                                     &event));
}

static void start_enters_active_then_returns_to_idle_after_five_seconds(void)
{
    demo_device_t demo;
    const grinder_snapshot_t initial = prototype_idle_snapshot();
    grinder_snapshot_t snapshot;
    grinder_device_event_t event;
    bool got_event;

    demo_device_init(&demo, &initial);
    while (grinder_device_poll_event(demo_device_device(&demo), &event)) {
    }
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_start(demo_device_device(&demo)));
    demo_device_tick(&demo, 0);
    demo_device_tick(&demo, 499);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_IDLE, snapshot.activity);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(demo_device_device(&demo),
                                                     &event));

    demo_device_tick(&demo, 500);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_ACTIVE, snapshot.activity);
    got_event = grinder_device_poll_event(demo_device_device(&demo), &event);
    HOST_TEST_ASSERT_TRUE(got_event);
    if (got_event) {
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_OPERATION_COMPLETED,
                                event.type);
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_START, event.operation);
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    }
    got_event = grinder_device_poll_event(demo_device_device(&demo), &event);
    HOST_TEST_ASSERT_TRUE(got_event);
    if (got_event) {
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_SNAPSHOT_UPDATED, event.type);
    }

    demo_device_tick(&demo, 5499);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_ACTIVE, snapshot.activity);
    demo_device_tick(&demo, 5500);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_IDLE, snapshot.activity);
    got_event = grinder_device_poll_event(demo_device_device(&demo), &event);
    HOST_TEST_ASSERT_TRUE(got_event);
    if (got_event) {
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_SNAPSHOT_UPDATED, event.type);
    }
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(demo_device_device(&demo),
                                                     &event));
}

static void stop_finishes_asynchronously_and_cancels_the_automatic_idle_transition(void)
{
    demo_device_t demo;
    const grinder_snapshot_t initial = prototype_idle_snapshot();
    grinder_snapshot_t snapshot;
    grinder_device_event_t event;
    bool got_event;

    demo_device_init(&demo, &initial);
    while (grinder_device_poll_event(demo_device_device(&demo), &event)) {
    }
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_start(demo_device_device(&demo)));
    demo_device_tick(&demo, 0);
    demo_device_tick(&demo, 500);
    while (grinder_device_poll_event(demo_device_device(&demo), &event)) {
    }

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_stop(demo_device_device(&demo)));
    demo_device_tick(&demo, 500);
    demo_device_tick(&demo, 999);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_ACTIVE, snapshot.activity);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(demo_device_device(&demo),
                                                     &event));

    demo_device_tick(&demo, 1000);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_IDLE, snapshot.activity);
    got_event = grinder_device_poll_event(demo_device_device(&demo), &event);
    HOST_TEST_ASSERT_TRUE(got_event);
    if (got_event) {
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_OPERATION_COMPLETED,
                                event.type);
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_STOP, event.operation);
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    }
    got_event = grinder_device_poll_event(demo_device_device(&demo), &event);
    HOST_TEST_ASSERT_TRUE(got_event);
    if (got_event) {
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_SNAPSHOT_UPDATED, event.type);
    }

    demo_device_tick(&demo, 5500);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(demo_device_device(&demo),
                                                     &event));
}

static void explicit_connect_and_disconnect_apply_after_their_async_completions(void)
{
    demo_device_t demo;
    grinder_snapshot_t initial = prototype_idle_snapshot();
    grinder_snapshot_t snapshot;
    grinder_device_event_t event;
    bool got_event;

    initial.connected = false;
    demo_device_init(&demo, &initial);
    while (grinder_device_poll_event(demo_device_device(&demo), &event)) {
    }

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_request_connect(demo_device_device(&demo)));
    demo_device_tick(&demo, 0);
    demo_device_tick(&demo, 499);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_TRUE(!snapshot.connected);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(demo_device_device(&demo),
                                                     &event));
    demo_device_tick(&demo, 500);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_TRUE(snapshot.connected);
    got_event = grinder_device_poll_event(demo_device_device(&demo), &event);
    HOST_TEST_ASSERT_TRUE(got_event);
    if (got_event) {
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_CONNECT, event.operation);
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    }

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_disconnect(demo_device_device(&demo)));
    demo_device_tick(&demo, 500);
    demo_device_tick(&demo, 999);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_TRUE(snapshot.connected);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(demo_device_device(&demo),
                                                     &event));
    demo_device_tick(&demo, 1000);
    grinder_device_get_snapshot(demo_device_device(&demo), &snapshot);
    HOST_TEST_ASSERT_TRUE(!snapshot.connected);
    got_event = grinder_device_poll_event(demo_device_device(&demo), &event);
    HOST_TEST_ASSERT_TRUE(got_event);
    if (got_event) {
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_DISCONNECT,
                                event.operation);
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    }
}

int main(void)
{
    HOST_TEST_RUN(parameter_sync_finishes_asynchronously_without_changing_current_values_early);
    HOST_TEST_RUN(start_enters_active_then_returns_to_idle_after_five_seconds);
    HOST_TEST_RUN(stop_finishes_asynchronously_and_cancels_the_automatic_idle_transition);
    HOST_TEST_RUN(explicit_connect_and_disconnect_apply_after_their_async_completions);

    return host_test_report("demo_device");
}
