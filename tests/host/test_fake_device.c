#include "fake_device.h"
#include "host_test.h"

static void new_fake_device_has_an_unavailable_snapshot(void)
{
    fake_device_t fake;
    grinder_snapshot_t snapshot;

    fake_device_init(&fake);
    memset(&snapshot, 0xA5, sizeof(snapshot));
    grinder_device_get_snapshot(fake_device_device(&fake), &snapshot);

    HOST_TEST_ASSERT_TRUE(!snapshot.connected);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_UNKNOWN, snapshot.activity);
    HOST_TEST_ASSERT_TRUE(!snapshot.current_grind_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot.target_grind_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot.motor_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot.feed_valid);
}

static void fake_device_declares_its_parameter_ranges(void)
{
    fake_device_t fake;
    grinder_capabilities_t capabilities;

    fake_device_init(&fake);
    grinder_device_get_capabilities(fake_device_device(&fake), &capabilities);

    HOST_TEST_ASSERT_EQ_INT(0, capabilities.grind.minimum);
    HOST_TEST_ASSERT_EQ_INT(1500, capabilities.grind.maximum);
    HOST_TEST_ASSERT_EQ_INT(0, capabilities.motor.minimum);
    HOST_TEST_ASSERT_EQ_INT(1500, capabilities.motor.maximum);
    HOST_TEST_ASSERT_EQ_INT(0, capabilities.feed.minimum);
    HOST_TEST_ASSERT_EQ_INT(150, capabilities.feed.maximum);
}

static void injected_snapshot_is_cached_and_published_once(void)
{
    fake_device_t fake;
    const grinder_snapshot_t injected = {
        .connected = true,
        .activity = GRINDER_ACTIVITY_IDLE,
        .current_grind_valid = true,
        .current_grind = 830,
        .target_grind_valid = true,
        .target_grind = 840,
        .motor_valid = true,
        .motor = 1200,
        .feed_valid = true,
        .feed = 88,
    };
    grinder_snapshot_t actual;
    grinder_device_event_t event;

    fake_device_init(&fake);
    fake_device_set_snapshot(&fake, &injected);
    grinder_device_get_snapshot(fake_device_device(&fake), &actual);

    HOST_TEST_ASSERT_TRUE(actual.connected);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_IDLE, actual.activity);
    HOST_TEST_ASSERT_EQ_INT(830, actual.current_grind);
    HOST_TEST_ASSERT_EQ_INT(840, actual.target_grind);
    HOST_TEST_ASSERT_EQ_INT(1200, actual.motor);
    HOST_TEST_ASSERT_EQ_INT(88, actual.feed);
    HOST_TEST_ASSERT_TRUE(grinder_device_poll_event(fake_device_device(&fake), &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_SNAPSHOT_UPDATED, event.type);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(fake_device_device(&fake), &event));
}

static void disconnected_device_rejects_every_operation(void)
{
    fake_device_t fake;
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};

    fake_device_init(&fake);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_DISCONNECTED,
                            grinder_device_set_params(fake_device_device(&fake),
                                                      &params));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_DISCONNECTED,
                            grinder_device_start(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_DISCONNECTED,
                            grinder_device_stop(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_NONE,
                            fake.active_operation);
    HOST_TEST_ASSERT_EQ_INT(0, fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fake.stop_calls);
}

static void disconnected_fake_can_request_connection_without_auto_reconnect(void)
{
    fake_device_t fake;
    grinder_snapshot_t snapshot;
    grinder_device_event_t event;

    fake_device_init(&fake);
    fake_device_reject_next_operation(&fake, GRINDER_DEVICE_RESULT_OCCUPIED);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OCCUPIED,
                            grinder_device_request_connect(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(0, fake.connect_calls);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_request_connect(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(1, fake.connect_calls);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_CONNECT,
                            fake.active_operation);
    grinder_device_get_snapshot(fake_device_device(&fake), &snapshot);
    HOST_TEST_ASSERT_TRUE(!snapshot.connected);

    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(&fake,
                                                         GRINDER_DEVICE_RESULT_OK));
    grinder_device_get_snapshot(fake_device_device(&fake), &snapshot);
    HOST_TEST_ASSERT_TRUE(snapshot.connected);
    const bool got_event = grinder_device_poll_event(fake_device_device(&fake),
                                                     &event);
    HOST_TEST_ASSERT_TRUE(got_event);
    if (got_event) {
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_OPERATION_COMPLETED, event.type);
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_CONNECT, event.operation);
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    }
}

static grinder_snapshot_t idle_snapshot(void)
{
    return (grinder_snapshot_t){
        .connected = true,
        .activity = GRINDER_ACTIVITY_IDLE,
        .current_grind_valid = true,
        .current_grind = 500,
        .target_grind_valid = true,
        .target_grind = 500,
        .motor_valid = true,
        .motor = 700,
        .feed_valid = true,
        .feed = 20,
    };
}

static void idle_device_accepts_and_records_parameter_sync(void)
{
    fake_device_t fake;
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    const grinder_snapshot_t snapshot = idle_snapshot();

    fake_device_init(&fake);
    fake_device_set_snapshot(&fake, &snapshot);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_set_params(fake_device_device(&fake),
                                                      &params));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_SET_PARAMS,
                            fake.active_operation);
    HOST_TEST_ASSERT_EQ_INT(1, fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(830, fake.last_params.grind);
    HOST_TEST_ASSERT_EQ_INT(1200, fake.last_params.motor);
    HOST_TEST_ASSERT_EQ_INT(88, fake.last_params.feed);
}

static void parameter_sync_rejects_values_outside_device_capabilities(void)
{
    fake_device_t fake;
    const grinder_snapshot_t snapshot = idle_snapshot();
    const grinder_params_t invalid_grind = {.grind = 1501, .motor = 1200, .feed = 88};
    const grinder_params_t invalid_motor = {.grind = 830, .motor = 1501, .feed = 88};
    const grinder_params_t invalid_feed = {.grind = 830, .motor = 1200, .feed = 151};

    fake_device_init(&fake);
    fake_device_set_snapshot(&fake, &snapshot);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_INVALID_ARGUMENT,
                            grinder_device_set_params(fake_device_device(&fake),
                                                      &invalid_grind));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_INVALID_ARGUMENT,
                            grinder_device_set_params(fake_device_device(&fake),
                                                      &invalid_motor));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_INVALID_ARGUMENT,
                            grinder_device_set_params(fake_device_device(&fake),
                                                      &invalid_feed));
    HOST_TEST_ASSERT_EQ_INT(0, fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_NONE,
                            fake.active_operation);
}

static void idle_device_accepts_start_request(void)
{
    fake_device_t fake;
    const grinder_snapshot_t snapshot = idle_snapshot();

    fake_device_init(&fake);
    fake_device_set_snapshot(&fake, &snapshot);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_start(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_START,
                            fake.active_operation);
    HOST_TEST_ASSERT_EQ_INT(1, fake.start_calls);
}

static void parameter_sync_and_start_require_known_idle_state(void)
{
    fake_device_t fake;
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_snapshot_t snapshot = idle_snapshot();

    fake_device_init(&fake);
    snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
    fake_device_set_snapshot(&fake, &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_NOT_IDLE,
                            grinder_device_set_params(fake_device_device(&fake),
                                                      &params));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_NOT_IDLE,
                            grinder_device_start(fake_device_device(&fake)));

    snapshot.activity = GRINDER_ACTIVITY_UNKNOWN;
    fake_device_set_snapshot(&fake, &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_STATE_UNKNOWN,
                            grinder_device_set_params(fake_device_device(&fake),
                                                      &params));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_STATE_UNKNOWN,
                            grinder_device_start(fake_device_device(&fake)));

    snapshot.activity = (grinder_activity_t)99;
    fake_device_set_snapshot(&fake, &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_STATE_UNKNOWN,
                            grinder_device_start(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(0, fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_NONE,
                            fake.active_operation);
}

static void disconnect_requires_known_idle_and_applies_only_on_completion(void)
{
    fake_device_t fake;
    grinder_snapshot_t snapshot = idle_snapshot();
    grinder_snapshot_t actual;
    grinder_device_event_t event;

    fake_device_init(&fake);
    fake_device_set_snapshot(&fake, &snapshot);
    (void)grinder_device_poll_event(fake_device_device(&fake), &event);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_disconnect(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(1, fake.disconnect_calls);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_DISCONNECT,
                            fake.active_operation);
    grinder_device_get_snapshot(fake_device_device(&fake), &actual);
    HOST_TEST_ASSERT_TRUE(actual.connected);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(&fake,
                                                         GRINDER_DEVICE_RESULT_OK));
    grinder_device_get_snapshot(fake_device_device(&fake), &actual);
    HOST_TEST_ASSERT_TRUE(!actual.connected);
    const bool got_event = grinder_device_poll_event(fake_device_device(&fake),
                                                     &event);
    HOST_TEST_ASSERT_TRUE(got_event);
    if (got_event) {
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_DISCONNECT,
                                event.operation);
        HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    }

    fake_device_init(&fake);
    snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
    fake_device_set_snapshot(&fake, &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_NOT_IDLE,
                            grinder_device_disconnect(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(0, fake.disconnect_calls);
}

static void connected_active_device_accepts_stop_request(void)
{
    fake_device_t fake;
    grinder_snapshot_t snapshot = idle_snapshot();

    fake_device_init(&fake);
    snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
    fake_device_set_snapshot(&fake, &snapshot);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_stop(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_STOP,
                            fake.active_operation);
    HOST_TEST_ASSERT_EQ_INT(1, fake.stop_calls);
}

static void in_flight_operation_serializes_other_requests(void)
{
    fake_device_t fake;
    const grinder_snapshot_t snapshot = idle_snapshot();
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};

    fake_device_init(&fake);
    fake_device_set_snapshot(&fake, &snapshot);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_start(fake_device_device(&fake)));

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_BUSY,
                            grinder_device_start(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_BUSY,
                            grinder_device_set_params(fake_device_device(&fake),
                                                      &params));
    HOST_TEST_ASSERT_EQ_INT(1, fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_START,
                            fake.active_operation);
}

static void discard_events(fake_device_t *fake)
{
    grinder_device_event_t event;

    while (grinder_device_poll_event(fake_device_device(fake), &event)) {
    }
}

static void parameter_completion_applies_only_successful_results(void)
{
    fake_device_t fake;
    const grinder_snapshot_t initial = idle_snapshot();
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_snapshot_t actual;
    grinder_device_event_t event;

    fake_device_init(&fake);
    fake_device_set_snapshot(&fake, &initial);
    discard_events(&fake);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_set_params(fake_device_device(&fake),
                                                      &params));
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(&fake,
                                                         GRINDER_DEVICE_RESULT_TIMEOUT));
    HOST_TEST_ASSERT_TRUE(grinder_device_poll_event(fake_device_device(&fake), &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_OPERATION_COMPLETED, event.type);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_SET_PARAMS, event.operation);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_TIMEOUT, event.result);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_NONE, fake.active_operation);
    grinder_device_get_snapshot(fake_device_device(&fake), &actual);
    HOST_TEST_ASSERT_EQ_INT(500, actual.current_grind);
    HOST_TEST_ASSERT_EQ_INT(700, actual.motor);
    HOST_TEST_ASSERT_EQ_INT(20, actual.feed);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_set_params(fake_device_device(&fake),
                                                      &params));
    discard_events(&fake);
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(&fake,
                                                         GRINDER_DEVICE_RESULT_OK));
    grinder_device_get_snapshot(fake_device_device(&fake), &actual);
    HOST_TEST_ASSERT_EQ_INT(830, actual.current_grind);
    HOST_TEST_ASSERT_EQ_INT(830, actual.target_grind);
    HOST_TEST_ASSERT_EQ_INT(1200, actual.motor);
    HOST_TEST_ASSERT_EQ_INT(88, actual.feed);
    HOST_TEST_ASSERT_TRUE(actual.current_grind_valid);
    HOST_TEST_ASSERT_TRUE(actual.target_grind_valid);
    HOST_TEST_ASSERT_TRUE(actual.motor_valid);
    HOST_TEST_ASSERT_TRUE(actual.feed_valid);
    HOST_TEST_ASSERT_TRUE(grinder_device_poll_event(fake_device_device(&fake), &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
}

static void start_and_stop_completion_do_not_change_activity(void)
{
    fake_device_t fake;
    grinder_snapshot_t snapshot = idle_snapshot();
    grinder_snapshot_t actual;
    grinder_device_event_t event;

    fake_device_init(&fake);
    fake_device_set_snapshot(&fake, &snapshot);
    discard_events(&fake);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_start(fake_device_device(&fake)));
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(&fake,
                                                         GRINDER_DEVICE_RESULT_OK));
    grinder_device_get_snapshot(fake_device_device(&fake), &actual);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_IDLE, actual.activity);
    HOST_TEST_ASSERT_TRUE(grinder_device_poll_event(fake_device_device(&fake), &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_START, event.operation);

    snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
    fake_device_set_snapshot(&fake, &snapshot);
    discard_events(&fake);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_stop(fake_device_device(&fake)));
    HOST_TEST_ASSERT_TRUE(fake_device_complete_operation(&fake,
                                                         GRINDER_DEVICE_RESULT_OK));
    grinder_device_get_snapshot(fake_device_device(&fake), &actual);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_ACTIVE, actual.activity);
    HOST_TEST_ASSERT_TRUE(grinder_device_poll_event(fake_device_device(&fake), &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_STOP, event.operation);
}

static void occupied_event_can_be_injected(void)
{
    fake_device_t fake;
    const grinder_device_event_t injected = {
        .type = GRINDER_DEVICE_EVENT_OCCUPIED,
        .result = GRINDER_DEVICE_RESULT_OCCUPIED,
    };
    grinder_device_event_t actual;

    fake_device_init(&fake);
    fake_device_push_event(&fake, &injected);

    HOST_TEST_ASSERT_TRUE(grinder_device_poll_event(fake_device_device(&fake),
                                                    &actual));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_OCCUPIED, actual.type);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OCCUPIED, actual.result);
}

static void next_operation_rejection_is_one_shot(void)
{
    fake_device_t fake;
    const grinder_snapshot_t snapshot = idle_snapshot();

    fake_device_init(&fake);
    fake_device_set_snapshot(&fake, &snapshot);
    fake_device_reject_next_operation(&fake, GRINDER_DEVICE_RESULT_FAILED);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_FAILED,
                            grinder_device_start(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_NONE,
                            fake.active_operation);
    HOST_TEST_ASSERT_EQ_INT(0, fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_start(fake_device_device(&fake)));
    HOST_TEST_ASSERT_EQ_INT(1, fake.start_calls);
}

int main(void)
{
    HOST_TEST_RUN(new_fake_device_has_an_unavailable_snapshot);
    HOST_TEST_RUN(fake_device_declares_its_parameter_ranges);
    HOST_TEST_RUN(injected_snapshot_is_cached_and_published_once);
    HOST_TEST_RUN(disconnected_device_rejects_every_operation);
    HOST_TEST_RUN(disconnected_fake_can_request_connection_without_auto_reconnect);
    HOST_TEST_RUN(idle_device_accepts_and_records_parameter_sync);
    HOST_TEST_RUN(parameter_sync_rejects_values_outside_device_capabilities);
    HOST_TEST_RUN(idle_device_accepts_start_request);
    HOST_TEST_RUN(parameter_sync_and_start_require_known_idle_state);
    HOST_TEST_RUN(disconnect_requires_known_idle_and_applies_only_on_completion);
    HOST_TEST_RUN(connected_active_device_accepts_stop_request);
    HOST_TEST_RUN(in_flight_operation_serializes_other_requests);
    HOST_TEST_RUN(parameter_completion_applies_only_successful_results);
    HOST_TEST_RUN(start_and_stop_completion_do_not_change_activity);
    HOST_TEST_RUN(occupied_event_can_be_injected);
    HOST_TEST_RUN(next_operation_rejection_is_one_shot);

    return host_test_report("fake_device");
}
