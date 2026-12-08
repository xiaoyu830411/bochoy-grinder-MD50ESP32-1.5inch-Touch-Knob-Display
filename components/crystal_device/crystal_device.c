#include "crystal_device.h"

#include <string.h>

static crystal_device_t *from_public(grinder_device_t *device)
{
    return device->context;
}

static grinder_device_result_t start_scan_op(grinder_device_t *device)
{
    return crystal_device_start_scan(from_public(device)) == 0
               ? GRINDER_DEVICE_RESULT_OK
               : GRINDER_DEVICE_RESULT_FAILED;
}

static void stop_scan_op(grinder_device_t *device)
{
    crystal_device_stop_scan(from_public(device));
}

static uint8_t scan_count_op(grinder_device_t *device)
{
    return crystal_device_scan_count(from_public(device));
}

static bool scan_result_op(grinder_device_t *device, uint8_t index,
                           grinder_scan_result_t *result)
{
    return crystal_device_scan_result(from_public(device), index, result);
}

static grinder_device_result_t pair_op(grinder_device_t *device, uint8_t index)
{
    return crystal_device_pair(from_public(device), index) == 0
               ? GRINDER_DEVICE_RESULT_OK
               : GRINDER_DEVICE_RESULT_FAILED;
}

static void get_snapshot_op(grinder_device_t *device, grinder_snapshot_t *snapshot)
{
    *snapshot = from_public(device)->published_snapshot;
}

static bool poll_event_op(grinder_device_t *device, grinder_device_event_t *event)
{
    crystal_device_t *crystal = from_public(device);
    if (crystal->event_count == 0) {
        if (!crystal->operation_event_pending) {
            return false;
        }
        *event = crystal->operation_event;
        crystal->operation_event_pending = false;
        return true;
    }
    *event = crystal->events[crystal->event_head];
    crystal->event_head =
        (uint8_t)((crystal->event_head + 1) % CRYSTAL_DEVICE_EVENT_CAPACITY);
    --crystal->event_count;
    return true;
}

static void get_capabilities_op(grinder_device_t *device,
                                grinder_capabilities_t *capabilities)
{
    (void)from_public(device);
    *capabilities = (grinder_capabilities_t){
        .grind = {.minimum = 0, .maximum = 1500},
        .motor = {.minimum = 0, .maximum = 1500},
        .feed = {.minimum = 0, .maximum = 150},
    };
}

static grinder_device_result_t request_connect_op(grinder_device_t *device)
{
    return grinder_session_reconnect(from_public(device)->session) == 0
               ? GRINDER_DEVICE_RESULT_OK
               : GRINDER_DEVICE_RESULT_FAILED;
}

static grinder_device_result_t disconnect_op(grinder_device_t *device)
{
    return grinder_session_request_disconnect(from_public(device)->session) == 0
               ? GRINDER_DEVICE_RESULT_OK
               : GRINDER_DEVICE_RESULT_FAILED;
}

static grinder_device_result_t set_params_op(grinder_device_t *device,
                                             const grinder_params_t *params)
{
    return grinder_session_set_params(from_public(device)->session, params);
}

static grinder_device_result_t start_op(grinder_device_t *device)
{
    return grinder_session_start(from_public(device)->session);
}

static grinder_device_result_t stop_op(grinder_device_t *device)
{
    return grinder_session_stop(from_public(device)->session);
}

static const grinder_device_ops_t crystal_ops = {
    .get_snapshot = get_snapshot_op,
    .get_capabilities = get_capabilities_op,
    .poll_event = poll_event_op,
    .set_params = set_params_op,
    .start = start_op,
    .stop = stop_op,
    .request_connect = request_connect_op,
    .disconnect = disconnect_op,
    .start_scan = start_scan_op,
    .stop_scan = stop_scan_op,
    .scan_count = scan_count_op,
    .scan_result = scan_result_op,
    .pair = pair_op,
};

void crystal_device_init(crystal_device_t *device, grinder_session_t *session)
{
    memset(device, 0, sizeof(*device));
    device->session = session;
    device->published_snapshot.activity = GRINDER_ACTIVITY_UNKNOWN;
    device->device.context = device;
    device->device.ops = &crystal_ops;
}

static void push_event(crystal_device_t *device,
                       const grinder_device_event_t *event)
{
    if (device->event_count == CRYSTAL_DEVICE_EVENT_CAPACITY) {
        device->event_head = (uint8_t)((device->event_head + 1) %
                                      CRYSTAL_DEVICE_EVENT_CAPACITY);
        --device->event_count;
    }
    const uint8_t tail = (uint8_t)((device->event_head + device->event_count) %
                                   CRYSTAL_DEVICE_EVENT_CAPACITY);
    device->events[tail] = *event;
    ++device->event_count;
}

void crystal_device_tick(crystal_device_t *device, uint32_t now_ms)
{
    grinder_session_tick(device->session, now_ms);
    const grinder_snapshot_t *snapshot =
        grinder_session_snapshot(device->session);
    if (memcmp(&device->published_snapshot, snapshot, sizeof(*snapshot)) != 0) {
        device->published_snapshot = *snapshot;
        push_event(device, &(grinder_device_event_t){
            .type = GRINDER_DEVICE_EVENT_SNAPSHOT_UPDATED,
            .operation = GRINDER_DEVICE_OPERATION_NONE,
            .result = GRINDER_DEVICE_RESULT_OK,
        });
    }
    grinder_device_event_t completion;
    if (!device->operation_event_pending &&
        grinder_session_take_operation_completion(device->session, &completion)) {
        device->operation_event = completion;
        device->operation_event_pending = true;
    }
}

int crystal_device_start_scan(crystal_device_t *device)
{
    device->scan_count = 0;
    device->scanning = true;
    const int result = device->session->transport.start_scan(
        device->session->transport.context);
    if (result != 0) {
        device->scanning = false;
    }
    return result;
}

void crystal_device_stop_scan(crystal_device_t *device)
{
    if (!device->scanning) {
        return;
    }
    device->scanning = false;
    (void)device->session->transport.stop_scan(
        device->session->transport.context);
}

uint8_t crystal_device_scan_count(const crystal_device_t *device)
{
    return device->scan_count;
}

bool crystal_device_scan_result(const crystal_device_t *device, uint8_t index,
                                grinder_scan_result_t *result)
{
    if (result == 0 || index >= device->scan_count) {
        return false;
    }
    *result = device->scan_results[index];
    return true;
}

int crystal_device_pair(crystal_device_t *device, uint8_t index)
{
    if (index >= device->scan_count) {
        return -1;
    }
    const grinder_scan_result_t *result = &device->scan_results[index];
    settings_grinder_t target = {
        .address_type = result->address_type,
    };
    memcpy(target.address, result->address, SETTINGS_GRINDER_ADDRESS_SIZE);
    memcpy(target.name, result->name, SETTINGS_GRINDER_NAME_CAPACITY);
    target.name[SETTINGS_GRINDER_NAME_CAPACITY - 1] = '\0';
    crystal_device_stop_scan(device);
    return grinder_session_pair(device->session, &target);
}

void crystal_device_on_scan_result(crystal_device_t *device,
                                   const grinder_scan_result_t *result)
{
    if (!device->scanning || result == 0) {
        return;
    }
    for (uint8_t i = 0; i < device->scan_count; ++i) {
        if (device->scan_results[i].address_type == result->address_type &&
            memcmp(device->scan_results[i].address, result->address,
                   GRINDER_SCAN_ADDRESS_SIZE) == 0) {
            device->scan_results[i] = *result;
            return;
        }
    }
    if (device->scan_count >= CRYSTAL_DEVICE_SCAN_CAPACITY) {
        return;
    }
    device->scan_results[device->scan_count++] = *result;
}
