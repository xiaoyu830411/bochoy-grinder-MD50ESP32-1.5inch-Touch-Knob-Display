#include "demo_device.h"

void demo_device_init(demo_device_t *demo,
                      const grinder_snapshot_t *initial_snapshot)
{
    fake_device_init(&demo->fake);
    fake_device_set_snapshot(&demo->fake, initial_snapshot);
    demo->operation_timed = false;
    demo->operation_deadline = 0;
    demo->active_timed = false;
    demo->active_deadline = 0;
}

grinder_device_t *demo_device_device(demo_device_t *demo)
{
    return fake_device_device(&demo->fake);
}

static void publish_activity(demo_device_t *demo, grinder_activity_t activity)
{
    grinder_snapshot_t snapshot = demo->fake.snapshot;
    snapshot.activity = activity;
    fake_device_set_snapshot(&demo->fake, &snapshot);
}

void demo_device_tick(demo_device_t *demo, uint32_t now_ms)
{
    const grinder_device_operation_t operation = demo->fake.active_operation;

    if (operation != GRINDER_DEVICE_OPERATION_NONE) {
        if (!demo->operation_timed) {
            demo->operation_timed = true;
            demo->operation_deadline = now_ms +
                (operation == GRINDER_DEVICE_OPERATION_SET_PARAMS
                     ? DEMO_DEVICE_SET_PARAMS_DURATION_MS
                     : 500u);
        }
        if ((int32_t)(now_ms - demo->operation_deadline) >= 0) {
            (void)fake_device_complete_operation(&demo->fake,
                                                 GRINDER_DEVICE_RESULT_OK);
            demo->operation_timed = false;
            if (operation == GRINDER_DEVICE_OPERATION_START) {
                publish_activity(demo, GRINDER_ACTIVITY_ACTIVE);
                demo->active_timed = true;
                demo->active_deadline = now_ms + 5000u;
            } else if (operation == GRINDER_DEVICE_OPERATION_STOP) {
                demo->active_timed = false;
                publish_activity(demo, GRINDER_ACTIVITY_IDLE);
            }
        }
    }

    if (demo->active_timed &&
        (int32_t)(now_ms - demo->active_deadline) >= 0) {
        publish_activity(demo, GRINDER_ACTIVITY_IDLE);
        demo->active_timed = false;
    }
}
