#ifndef ACTIONS_H
#define ACTIONS_H

#include "grinder_device.h"
#include "recipe_store.h"

typedef enum {
    ACTIONS_PHASE_COMPARING = 0,
    ACTIONS_PHASE_NEEDS_SYNC,
    ACTIONS_PHASE_SYNCING,
    ACTIONS_PHASE_READY,
    ACTIONS_PHASE_UNAVAILABLE,
    ACTIONS_PHASE_SYNC_FAILED,
    ACTIONS_PHASE_STARTING,
    ACTIONS_PHASE_RUNNING,
    ACTIONS_PHASE_PREPARING_NEXT,
    ACTIONS_PHASE_STEP_SYNC_FAILED,
    ACTIONS_PHASE_AWAIT_NEXT,
    ACTIONS_PHASE_STOPPING,
    ACTIONS_PHASE_START_FAILED,
    ACTIONS_PHASE_COMPLETE
} actions_phase_t;

typedef enum {
    ACTIONS_RESULT_OK = 0,
    ACTIONS_RESULT_IGNORED,
    ACTIONS_RESULT_EDIT_REQUESTED,
    ACTIONS_RESULT_GATEWAY_BUSY,
    ACTIONS_RESULT_INVALID,
    ACTIONS_RESULT_TOO_MANY,
    ACTIONS_RESULT_NOT_FOUND,
    ACTIONS_RESULT_STORAGE_ERROR,
    ACTIONS_RESULT_DEVICE_ERROR
} actions_result_t;

typedef enum {
    ACTIONS_UNAVAILABLE_NONE = 0,
    ACTIONS_UNAVAILABLE_NO_RECIPE,
    ACTIONS_UNAVAILABLE_DISCONNECTED,
    ACTIONS_UNAVAILABLE_BUSY,
    ACTIONS_UNAVAILABLE_STATE_UNKNOWN
} actions_unavailable_reason_t;

typedef struct {
    actions_phase_t phase;
    bool recipe_run_active;
    uint8_t run_step_index;
    uint8_t run_step_count;
    const recipe_t *selected_recipe;
    const recipe_t *run_recipe;
    grinder_device_result_t last_device_result;
    bool occupied;
    actions_unavailable_reason_t unavailable_reason;
} actions_status_t;

typedef struct {
    recipe_store_t *store;
    grinder_device_t *device;
    actions_phase_t phase;
    bool settle_pending;
    uint32_t settle_deadline;
    bool recipe_run_active;
    recipe_t run_recipe;
    uint8_t run_step_index;
    grinder_device_result_t last_device_result;
    bool occupied;
} actions_t;

void actions_init(actions_t *actions, recipe_store_t *store,
                  grinder_device_t *device);
actions_result_t actions_select(actions_t *actions,
                                recipe_selection_t selection,
                                uint32_t now_ms);
void actions_tick(actions_t *actions, uint32_t now_ms);
actions_result_t actions_short_press(actions_t *actions, uint32_t now_ms);
actions_result_t actions_long_press(actions_t *actions, uint32_t now_ms);
actions_result_t actions_connect(actions_t *actions, uint32_t now_ms);
actions_result_t actions_pair(actions_t *actions, uint8_t scan_index);
actions_result_t actions_disconnect(actions_t *actions, uint32_t now_ms);
actions_result_t actions_replace_persistent(actions_t *actions,
                                            const recipe_t *recipes,
                                            uint8_t count);
actions_result_t actions_update_persistent(actions_t *actions,
                                           uint8_t index,
                                           const recipe_t *recipe);
actions_result_t actions_set_free(actions_t *actions,
                                  const recipe_t *recipe);
actions_status_t actions_status(const actions_t *actions);

#endif
