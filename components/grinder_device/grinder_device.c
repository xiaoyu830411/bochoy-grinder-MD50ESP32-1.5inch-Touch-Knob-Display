#include "grinder_device.h"

#include <stddef.h>

void grinder_device_get_snapshot(grinder_device_t *device,
                                 grinder_snapshot_t *snapshot)
{
    device->ops->get_snapshot(device, snapshot);
}

void grinder_device_get_capabilities(grinder_device_t *device,
                                     grinder_capabilities_t *capabilities)
{
    device->ops->get_capabilities(device, capabilities);
}

bool grinder_device_poll_event(grinder_device_t *device,
                               grinder_device_event_t *event)
{
    return device->ops->poll_event(device, event);
}

static bool value_in_range(int32_t value, grinder_range_t range)
{
    return value >= range.minimum && value <= range.maximum;
}

static grinder_device_result_t check_device_state(
    const grinder_snapshot_t *snapshot, bool known_idle_required)
{
    if (!snapshot->connected) {
        return GRINDER_DEVICE_RESULT_DISCONNECTED;
    }
    if (!known_idle_required || snapshot->activity == GRINDER_ACTIVITY_IDLE) {
        return GRINDER_DEVICE_RESULT_OK;
    }
    if (snapshot->activity == GRINDER_ACTIVITY_ACTIVE) {
        return GRINDER_DEVICE_RESULT_NOT_IDLE;
    }
    return GRINDER_DEVICE_RESULT_STATE_UNKNOWN;
}

grinder_device_result_t grinder_device_set_params(
    grinder_device_t *device, const grinder_params_t *params)
{
    grinder_snapshot_t snapshot;
    grinder_capabilities_t capabilities;

    device->ops->get_capabilities(device, &capabilities);
    if (!value_in_range(params->grind, capabilities.grind) ||
        !value_in_range(params->motor, capabilities.motor) ||
        !value_in_range(params->feed, capabilities.feed)) {
        return GRINDER_DEVICE_RESULT_INVALID_ARGUMENT;
    }

    device->ops->get_snapshot(device, &snapshot);
    const grinder_device_result_t state_result = check_device_state(&snapshot, true);
    if (state_result != GRINDER_DEVICE_RESULT_OK) {
        return state_result;
    }
    return device->ops->set_params(device, params);
}

grinder_device_result_t grinder_device_start(grinder_device_t *device)
{
    grinder_snapshot_t snapshot;

    device->ops->get_snapshot(device, &snapshot);
    const grinder_device_result_t state_result = check_device_state(&snapshot, true);
    if (state_result != GRINDER_DEVICE_RESULT_OK) {
        return state_result;
    }
    return device->ops->start(device);
}

grinder_device_result_t grinder_device_stop(grinder_device_t *device)
{
    grinder_snapshot_t snapshot;

    device->ops->get_snapshot(device, &snapshot);
    const grinder_device_result_t state_result = check_device_state(&snapshot, false);
    if (state_result != GRINDER_DEVICE_RESULT_OK) {
        return state_result;
    }
    return device->ops->stop(device);
}

grinder_device_result_t grinder_device_request_connect(grinder_device_t *device)
{
    if (device->ops->request_connect == NULL) {
        return GRINDER_DEVICE_RESULT_FAILED;
    }
    return device->ops->request_connect(device);
}

grinder_device_result_t grinder_device_disconnect(grinder_device_t *device)
{
    grinder_snapshot_t snapshot;

    device->ops->get_snapshot(device, &snapshot);
    const grinder_device_result_t state_result = check_device_state(&snapshot, true);
    if (state_result != GRINDER_DEVICE_RESULT_OK) {
        return state_result;
    }
    if (device->ops->disconnect == NULL) {
        return GRINDER_DEVICE_RESULT_FAILED;
    }
    return device->ops->disconnect(device);
}

grinder_device_result_t grinder_device_start_scan(grinder_device_t *device)
{
    if (device->ops->start_scan == NULL) {
        return GRINDER_DEVICE_RESULT_FAILED;
    }
    return device->ops->start_scan(device);
}

void grinder_device_stop_scan(grinder_device_t *device)
{
    if (device->ops->stop_scan != NULL) {
        device->ops->stop_scan(device);
    }
}

uint8_t grinder_device_scan_count(grinder_device_t *device)
{
    return device->ops->scan_count == NULL ? 0 : device->ops->scan_count(device);
}

bool grinder_device_scan_result(grinder_device_t *device, uint8_t index,
                                grinder_scan_result_t *result)
{
    return device->ops->scan_result != NULL &&
           device->ops->scan_result(device, index, result);
}

grinder_device_result_t grinder_device_pair(grinder_device_t *device,
                                            uint8_t index)
{
    if (device->ops->pair == NULL) {
        return GRINDER_DEVICE_RESULT_FAILED;
    }
    return device->ops->pair(device, index);
}
