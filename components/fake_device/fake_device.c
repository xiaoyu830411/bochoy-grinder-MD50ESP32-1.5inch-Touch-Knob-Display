#include "fake_device.h"

#include <string.h>

static void fake_get_snapshot(grinder_device_t *device,
                              grinder_snapshot_t *snapshot);
static void fake_get_capabilities(grinder_device_t *device,
                                  grinder_capabilities_t *capabilities);
static bool fake_poll_event(grinder_device_t *device,
                            grinder_device_event_t *event);
static grinder_device_result_t fake_set_params(grinder_device_t *device,
                                               const grinder_params_t *params);
static grinder_device_result_t fake_start(grinder_device_t *device);
static grinder_device_result_t fake_stop(grinder_device_t *device);
static grinder_device_result_t fake_request_connect(grinder_device_t *device);
static grinder_device_result_t fake_disconnect(grinder_device_t *device);

static const grinder_device_ops_t fake_ops = {
    .get_snapshot = fake_get_snapshot,
    .get_capabilities = fake_get_capabilities,
    .poll_event = fake_poll_event,
    .set_params = fake_set_params,
    .start = fake_start,
    .stop = fake_stop,
    .request_connect = fake_request_connect,
    .disconnect = fake_disconnect,
};

void fake_device_init(fake_device_t *fake)
{
    memset(fake, 0, sizeof(*fake));
    fake->device.context = fake;
    fake->device.ops = &fake_ops;
    fake->snapshot.activity = GRINDER_ACTIVITY_UNKNOWN;
}

grinder_device_t *fake_device_device(fake_device_t *fake)
{
    return &fake->device;
}

static void fake_push_event(fake_device_t *fake, grinder_device_event_t event)
{
    if (fake->event_count == FAKE_DEVICE_EVENT_CAPACITY) {
        return;
    }

    const unsigned tail = (fake->event_head + fake->event_count) %
                          FAKE_DEVICE_EVENT_CAPACITY;
    fake->events[tail] = event;
    ++fake->event_count;
}

void fake_device_set_snapshot(fake_device_t *fake,
                              const grinder_snapshot_t *snapshot)
{
    fake->snapshot = *snapshot;
    fake_push_event(fake, (grinder_device_event_t){
        .type = GRINDER_DEVICE_EVENT_SNAPSHOT_UPDATED,
    });
}

bool fake_device_complete_operation(fake_device_t *fake,
                                    grinder_device_result_t result)
{
    if (fake->active_operation == GRINDER_DEVICE_OPERATION_NONE) {
        return false;
    }

    const grinder_device_operation_t operation = fake->active_operation;
    fake->active_operation = GRINDER_DEVICE_OPERATION_NONE;

    if (operation == GRINDER_DEVICE_OPERATION_SET_PARAMS &&
        result == GRINDER_DEVICE_RESULT_OK) {
        fake->snapshot.current_grind = fake->last_params.grind;
        fake->snapshot.current_grind_valid = true;
        fake->snapshot.target_grind = fake->last_params.grind;
        fake->snapshot.target_grind_valid = true;
        fake->snapshot.motor = fake->last_params.motor;
        fake->snapshot.motor_valid = true;
        fake->snapshot.feed = fake->last_params.feed;
        fake->snapshot.feed_valid = true;
    }
    if (operation == GRINDER_DEVICE_OPERATION_CONNECT &&
        result == GRINDER_DEVICE_RESULT_OK) {
        fake->snapshot.connected = true;
    }
    if (operation == GRINDER_DEVICE_OPERATION_DISCONNECT &&
        result == GRINDER_DEVICE_RESULT_OK) {
        fake->snapshot.connected = false;
    }

    fake_push_event(fake, (grinder_device_event_t){
        .type = GRINDER_DEVICE_EVENT_OPERATION_COMPLETED,
        .operation = operation,
        .result = result,
    });
    return true;
}

void fake_device_push_event(fake_device_t *fake,
                            const grinder_device_event_t *event)
{
    fake_push_event(fake, *event);
}

void fake_device_reject_next_operation(fake_device_t *fake,
                                       grinder_device_result_t result)
{
    fake->next_operation_rejection = result;
}

static void fake_get_snapshot(grinder_device_t *device,
                              grinder_snapshot_t *snapshot)
{
    const fake_device_t *fake = device->context;
    *snapshot = fake->snapshot;
}

static void fake_get_capabilities(grinder_device_t *device,
                                  grinder_capabilities_t *capabilities)
{
    (void)device;
    *capabilities = (grinder_capabilities_t){
        .grind = {.minimum = 0, .maximum = 1500},
        .motor = {.minimum = 0, .maximum = 1500},
        .feed = {.minimum = 0, .maximum = 150},
    };
}

static bool fake_poll_event(grinder_device_t *device,
                            grinder_device_event_t *event)
{
    fake_device_t *fake = device->context;

    if (fake->event_count == 0) {
        return false;
    }

    *event = fake->events[fake->event_head];
    fake->event_head = (fake->event_head + 1) % FAKE_DEVICE_EVENT_CAPACITY;
    --fake->event_count;
    return true;
}

static grinder_device_result_t fake_begin_operation(
    fake_device_t *fake, grinder_device_operation_t operation)
{
    if (fake->next_operation_rejection != GRINDER_DEVICE_RESULT_OK) {
        const grinder_device_result_t result = fake->next_operation_rejection;
        fake->next_operation_rejection = GRINDER_DEVICE_RESULT_OK;
        return result;
    }

    if (fake->active_operation != GRINDER_DEVICE_OPERATION_NONE) {
        return GRINDER_DEVICE_RESULT_BUSY;
    }

    fake->active_operation = operation;
    return GRINDER_DEVICE_RESULT_OK;
}

static grinder_device_result_t fake_set_params(grinder_device_t *device,
                                               const grinder_params_t *params)
{
    fake_device_t *fake = device->context;
    const grinder_device_result_t result = fake_begin_operation(
        fake, GRINDER_DEVICE_OPERATION_SET_PARAMS);

    if (result != GRINDER_DEVICE_RESULT_OK) {
        return result;
    }
    ++fake->set_params_calls;
    fake->last_params = *params;
    return GRINDER_DEVICE_RESULT_OK;
}

static grinder_device_result_t fake_start(grinder_device_t *device)
{
    fake_device_t *fake = device->context;
    const grinder_device_result_t result = fake_begin_operation(
        fake, GRINDER_DEVICE_OPERATION_START);

    if (result != GRINDER_DEVICE_RESULT_OK) {
        return result;
    }
    ++fake->start_calls;
    return GRINDER_DEVICE_RESULT_OK;
}

static grinder_device_result_t fake_stop(grinder_device_t *device)
{
    fake_device_t *fake = device->context;
    const grinder_device_result_t result = fake_begin_operation(
        fake, GRINDER_DEVICE_OPERATION_STOP);

    if (result != GRINDER_DEVICE_RESULT_OK) {
        return result;
    }
    ++fake->stop_calls;
    return GRINDER_DEVICE_RESULT_OK;
}

static grinder_device_result_t fake_request_connect(grinder_device_t *device)
{
    fake_device_t *fake = device->context;
    const grinder_device_result_t result = fake_begin_operation(
        fake, GRINDER_DEVICE_OPERATION_CONNECT);

    if (result != GRINDER_DEVICE_RESULT_OK) {
        return result;
    }
    ++fake->connect_calls;
    return GRINDER_DEVICE_RESULT_OK;
}

static grinder_device_result_t fake_disconnect(grinder_device_t *device)
{
    fake_device_t *fake = device->context;
    const grinder_device_result_t result = fake_begin_operation(
        fake, GRINDER_DEVICE_OPERATION_DISCONNECT);

    if (result != GRINDER_DEVICE_RESULT_OK) {
        return result;
    }
    ++fake->disconnect_calls;
    return GRINDER_DEVICE_RESULT_OK;
}
