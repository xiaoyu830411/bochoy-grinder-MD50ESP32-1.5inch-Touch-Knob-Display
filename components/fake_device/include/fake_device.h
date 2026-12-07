#ifndef FAKE_DEVICE_H
#define FAKE_DEVICE_H

#include "grinder_device.h"

#define FAKE_DEVICE_EVENT_CAPACITY 16

typedef struct {
    grinder_device_t device;
    grinder_snapshot_t snapshot;
    grinder_device_event_t events[FAKE_DEVICE_EVENT_CAPACITY];
    unsigned event_head;
    unsigned event_count;
    grinder_device_operation_t active_operation;
    unsigned set_params_calls;
    unsigned start_calls;
    unsigned stop_calls;
    unsigned connect_calls;
    unsigned disconnect_calls;
    grinder_params_t last_params;
    grinder_device_result_t next_operation_rejection;
} fake_device_t;

void fake_device_init(fake_device_t *fake);
grinder_device_t *fake_device_device(fake_device_t *fake);
void fake_device_set_snapshot(fake_device_t *fake,
                              const grinder_snapshot_t *snapshot);
bool fake_device_complete_operation(fake_device_t *fake,
                                    grinder_device_result_t result);
void fake_device_push_event(fake_device_t *fake,
                            const grinder_device_event_t *event);
void fake_device_reject_next_operation(fake_device_t *fake,
                                       grinder_device_result_t result);

#endif
