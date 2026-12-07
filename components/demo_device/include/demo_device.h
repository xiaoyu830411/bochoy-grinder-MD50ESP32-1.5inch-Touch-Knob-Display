#ifndef DEMO_DEVICE_H
#define DEMO_DEVICE_H

#include "fake_device.h"

#define DEMO_DEVICE_SET_PARAMS_DURATION_MS 2000u

typedef struct {
    fake_device_t fake;
    bool operation_timed;
    uint32_t operation_deadline;
    bool active_timed;
    uint32_t active_deadline;
} demo_device_t;

void demo_device_init(demo_device_t *demo,
                      const grinder_snapshot_t *initial_snapshot);
grinder_device_t *demo_device_device(demo_device_t *demo);
void demo_device_tick(demo_device_t *demo, uint32_t now_ms);

#endif
