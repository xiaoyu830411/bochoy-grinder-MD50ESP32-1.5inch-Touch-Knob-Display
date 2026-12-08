#include "actions.h"

#include <string.h>

void actions_init(actions_t *actions, recipe_store_t *store,
                  grinder_device_t *device)
{
    memset(actions, 0, sizeof(*actions));
    actions->store = store;
    actions->device = device;
    actions->phase = ACTIONS_PHASE_COMPARING;
}

static bool snapshot_is_usable(const grinder_snapshot_t *snapshot)
{
    return snapshot->connected && snapshot->activity == GRINDER_ACTIVITY_IDLE &&
           snapshot->current_grind_valid && snapshot->motor_valid &&
           snapshot->feed_valid;
}

static bool snapshot_matches_step(const grinder_snapshot_t *snapshot,
                                  const recipe_step_t *step)
{
    return snapshot->current_grind == step->grind_setting &&
           snapshot->motor == step->motor_value &&
           snapshot->feed == step->feed_value;
}

static void compare_selected(actions_t *actions)
{
    const recipe_t *selected = recipe_store_selected(actions->store);
    grinder_snapshot_t snapshot;

    grinder_device_get_snapshot(actions->device, &snapshot);
    if (selected == NULL || !snapshot_is_usable(&snapshot)) {
        actions->phase = ACTIONS_PHASE_UNAVAILABLE;
        return;
    }

    actions->phase = snapshot_matches_step(&snapshot, &selected->steps[0])
                         ? ACTIONS_PHASE_READY
                         : ACTIONS_PHASE_NEEDS_SYNC;
}

static actions_result_t map_store_result(recipe_store_result_t result)
{
    switch (result) {
    case RECIPE_STORE_OK:
        return ACTIONS_RESULT_OK;
    case RECIPE_STORE_TOO_MANY:
        return ACTIONS_RESULT_TOO_MANY;
    case RECIPE_STORE_INVALID_RECIPE:
        return ACTIONS_RESULT_INVALID;
    case RECIPE_STORE_NOT_FOUND:
        return ACTIONS_RESULT_NOT_FOUND;
    case RECIPE_STORE_STORAGE_ERROR:
    default:
        return ACTIONS_RESULT_STORAGE_ERROR;
    }
}

actions_result_t actions_select(actions_t *actions,
                                recipe_selection_t selection,
                                uint32_t now_ms)
{
    if (actions->phase == ACTIONS_PHASE_SYNCING) {
        return ACTIONS_RESULT_IGNORED;
    }
    if (actions->recipe_run_active) {
        return ACTIONS_RESULT_GATEWAY_BUSY;
    }

    const recipe_store_result_t result = recipe_store_select(actions->store,
                                                             selection);
    if (result != RECIPE_STORE_OK) {
        return map_store_result(result);
    }

    actions->settle_pending = true;
    actions->settle_deadline = now_ms + 1000;
    actions->phase = ACTIONS_PHASE_COMPARING;
    return ACTIONS_RESULT_OK;
}

static bool result_is_unavailable(grinder_device_result_t result);
static void finish_current_step(actions_t *actions);
static actions_result_t begin_next_sync(actions_t *actions);
static actions_unavailable_reason_t unavailable_reason(const actions_t *actions);

static void handle_device_event(actions_t *actions,
                                const grinder_device_event_t *event)
{
    if (event->type == GRINDER_DEVICE_EVENT_OCCUPIED) {
        actions->occupied = true;
        return;
    }

    if (event->type == GRINDER_DEVICE_EVENT_SNAPSHOT_UPDATED) {
        grinder_snapshot_t snapshot;
        grinder_device_get_snapshot(actions->device, &snapshot);
        if (snapshot.connected) {
            actions->occupied = false;
        }

        if (actions->recipe_run_active) {
            if (!snapshot.connected) {
                actions->recipe_run_active = false;
                actions->phase = ACTIONS_PHASE_UNAVAILABLE;
            } else if (actions->phase == ACTIONS_PHASE_STARTING &&
                       snapshot.activity == GRINDER_ACTIVITY_ACTIVE) {
                actions->phase = ACTIONS_PHASE_RUNNING;
            } else if (actions->phase == ACTIONS_PHASE_RUNNING &&
                       snapshot.activity == GRINDER_ACTIVITY_IDLE) {
                finish_current_step(actions);
            } else if (actions->phase == ACTIONS_PHASE_STOPPING &&
                       snapshot.activity == GRINDER_ACTIVITY_IDLE) {
                actions->recipe_run_active = false;
                compare_selected(actions);
            }
            return;
        }

        if (!actions->settle_pending &&
            (actions->phase == ACTIONS_PHASE_COMPARING ||
             actions->phase == ACTIONS_PHASE_READY ||
             actions->phase == ACTIONS_PHASE_NEEDS_SYNC ||
             actions->phase == ACTIONS_PHASE_UNAVAILABLE ||
             actions->phase == ACTIONS_PHASE_SYNC_FAILED ||
             actions->phase == ACTIONS_PHASE_START_FAILED)) {
            compare_selected(actions);
        }
        return;
    }

    if (event->type == GRINDER_DEVICE_EVENT_OPERATION_COMPLETED &&
        event->operation == GRINDER_DEVICE_OPERATION_SET_PARAMS) {
        actions->last_device_result = event->result;
        if (actions->phase == ACTIONS_PHASE_SYNCING) {
            if (event->result == GRINDER_DEVICE_RESULT_OK) {
                compare_selected(actions);
            } else {
                actions->phase = result_is_unavailable(event->result)
                                     ? ACTIONS_PHASE_UNAVAILABLE
                                     : ACTIONS_PHASE_SYNC_FAILED;
            }
        } else if (actions->phase == ACTIONS_PHASE_PREPARING_NEXT) {
            grinder_snapshot_t snapshot;
            grinder_device_get_snapshot(actions->device, &snapshot);
            if (event->result == GRINDER_DEVICE_RESULT_OK &&
                snapshot_is_usable(&snapshot) &&
                snapshot_matches_step(
                    &snapshot,
                    &actions->run_recipe.steps[actions->run_step_index])) {
                actions->phase = ACTIONS_PHASE_AWAIT_NEXT;
            } else if (result_is_unavailable(event->result)) {
                actions->recipe_run_active = false;
                actions->phase = ACTIONS_PHASE_UNAVAILABLE;
            } else {
                actions->phase = ACTIONS_PHASE_STEP_SYNC_FAILED;
            }
        } else if (!actions->recipe_run_active &&
                   event->result == GRINDER_DEVICE_RESULT_OK) {
            compare_selected(actions);
        }
    }

    if (event->type == GRINDER_DEVICE_EVENT_OPERATION_COMPLETED &&
        event->operation == GRINDER_DEVICE_OPERATION_START &&
        actions->phase == ACTIONS_PHASE_STARTING) {
        actions->last_device_result = event->result;
        if (event->result != GRINDER_DEVICE_RESULT_OK) {
            actions->recipe_run_active = false;
            actions->phase = result_is_unavailable(event->result)
                                 ? ACTIONS_PHASE_UNAVAILABLE
                                 : ACTIONS_PHASE_START_FAILED;
        }
    }

    if (event->type == GRINDER_DEVICE_EVENT_OPERATION_COMPLETED &&
        event->operation == GRINDER_DEVICE_OPERATION_STOP &&
        actions->phase == ACTIONS_PHASE_STOPPING) {
        actions->last_device_result = event->result;
        if (event->result != GRINDER_DEVICE_RESULT_OK) {
            if (result_is_unavailable(event->result)) {
                actions->recipe_run_active = false;
                actions->phase = ACTIONS_PHASE_UNAVAILABLE;
            } else {
                actions->phase = ACTIONS_PHASE_RUNNING;
            }
        }
    }
}

void actions_tick(actions_t *actions, uint32_t now_ms)
{
    grinder_device_event_t event;

    while (grinder_device_poll_event(actions->device, &event)) {
        handle_device_event(actions, &event);
    }

    if (actions->settle_pending &&
        (int32_t)(now_ms - actions->settle_deadline) >= 0) {
        actions->settle_pending = false;
        compare_selected(actions);
    }
}

static bool result_is_unavailable(grinder_device_result_t result)
{
    return result == GRINDER_DEVICE_RESULT_DISCONNECTED ||
           result == GRINDER_DEVICE_RESULT_NOT_IDLE ||
           result == GRINDER_DEVICE_RESULT_STATE_UNKNOWN;
}

static actions_result_t begin_manual_sync(actions_t *actions)
{
    const recipe_t *selected = recipe_store_selected(actions->store);
    if (selected == NULL) {
        actions->phase = ACTIONS_PHASE_UNAVAILABLE;
        return ACTIONS_RESULT_NOT_FOUND;
    }

    const grinder_params_t params = {
        .grind = (uint16_t)selected->steps[0].grind_setting,
        .motor = (uint16_t)selected->steps[0].motor_value,
        .feed = (uint16_t)selected->steps[0].feed_value,
    };
    const grinder_device_result_t result = grinder_device_set_params(
        actions->device, &params);
    actions->last_device_result = result;
    if (result != GRINDER_DEVICE_RESULT_OK) {
        actions->phase = result_is_unavailable(result)
                             ? ACTIONS_PHASE_UNAVAILABLE
                             : ACTIONS_PHASE_SYNC_FAILED;
        return ACTIONS_RESULT_DEVICE_ERROR;
    }

    actions->phase = ACTIONS_PHASE_SYNCING;
    return ACTIONS_RESULT_OK;
}

static actions_result_t begin_next_sync(actions_t *actions)
{
    const recipe_step_t *step =
        &actions->run_recipe.steps[actions->run_step_index];
    const grinder_params_t params = {
        .grind = (uint16_t)step->grind_setting,
        .motor = (uint16_t)step->motor_value,
        .feed = (uint16_t)step->feed_value,
    };
    const grinder_device_result_t result = grinder_device_set_params(
        actions->device, &params);
    actions->last_device_result = result;
    if (result != GRINDER_DEVICE_RESULT_OK) {
        if (result_is_unavailable(result)) {
            actions->recipe_run_active = false;
            actions->phase = ACTIONS_PHASE_UNAVAILABLE;
        } else {
            actions->phase = ACTIONS_PHASE_STEP_SYNC_FAILED;
        }
        return ACTIONS_RESULT_DEVICE_ERROR;
    }

    actions->phase = ACTIONS_PHASE_PREPARING_NEXT;
    return ACTIONS_RESULT_OK;
}

static void finish_current_step(actions_t *actions)
{
    if (actions->run_step_index + 1 >= actions->run_recipe.step_count) {
        actions->recipe_run_active = false;
        actions->phase = ACTIONS_PHASE_COMPLETE;
        return;
    }

    ++actions->run_step_index;
    (void)begin_next_sync(actions);
}

static actions_result_t start_awaited_step(actions_t *actions)
{
    const recipe_step_t *step =
        &actions->run_recipe.steps[actions->run_step_index];
    grinder_snapshot_t snapshot;
    grinder_device_get_snapshot(actions->device, &snapshot);

    if (!snapshot_is_usable(&snapshot)) {
        actions->recipe_run_active = false;
        actions->phase = ACTIONS_PHASE_UNAVAILABLE;
        return ACTIONS_RESULT_DEVICE_ERROR;
    }
    if (!snapshot_matches_step(&snapshot, step)) {
        (void)begin_next_sync(actions);
        return ACTIONS_RESULT_IGNORED;
    }

    const grinder_device_result_t result = grinder_device_start(actions->device);
    actions->last_device_result = result;
    if (result != GRINDER_DEVICE_RESULT_OK) {
        actions->recipe_run_active = false;
        actions->phase = result_is_unavailable(result)
                             ? ACTIONS_PHASE_UNAVAILABLE
                             : ACTIONS_PHASE_START_FAILED;
        return ACTIONS_RESULT_DEVICE_ERROR;
    }

    actions->phase = ACTIONS_PHASE_STARTING;
    return ACTIONS_RESULT_OK;
}

static actions_result_t begin_run(actions_t *actions)
{
    const recipe_t *selected = recipe_store_selected(actions->store);
    grinder_snapshot_t snapshot;

    grinder_device_get_snapshot(actions->device, &snapshot);
    if (selected == NULL || !snapshot_is_usable(&snapshot)) {
        actions->phase = ACTIONS_PHASE_UNAVAILABLE;
        return ACTIONS_RESULT_DEVICE_ERROR;
    }
    if (!snapshot_matches_step(&snapshot, &selected->steps[0])) {
        actions->phase = ACTIONS_PHASE_NEEDS_SYNC;
        return ACTIONS_RESULT_IGNORED;
    }

    const grinder_device_result_t result = grinder_device_start(actions->device);
    actions->last_device_result = result;
    if (result != GRINDER_DEVICE_RESULT_OK) {
        actions->phase = result_is_unavailable(result)
                             ? ACTIONS_PHASE_UNAVAILABLE
                             : ACTIONS_PHASE_START_FAILED;
        return ACTIONS_RESULT_DEVICE_ERROR;
    }

    actions->run_recipe = *selected;
    actions->run_step_index = 0;
    actions->recipe_run_active = true;
    actions->phase = ACTIONS_PHASE_STARTING;
    return ACTIONS_RESULT_OK;
}

actions_result_t actions_short_press(actions_t *actions, uint32_t now_ms)
{
    (void)now_ms;
    if (actions->phase == ACTIONS_PHASE_NEEDS_SYNC ||
        actions->phase == ACTIONS_PHASE_SYNC_FAILED) {
        return begin_manual_sync(actions);
    }
    if (actions->phase == ACTIONS_PHASE_AWAIT_NEXT) {
        return start_awaited_step(actions);
    }
    if (actions->phase == ACTIONS_PHASE_STEP_SYNC_FAILED) {
        return begin_next_sync(actions);
    }
    if (actions->phase == ACTIONS_PHASE_UNAVAILABLE &&
        unavailable_reason(actions) == ACTIONS_UNAVAILABLE_DISCONNECTED) {
        grinder_snapshot_t snapshot;
        grinder_device_get_snapshot(actions->device, &snapshot);
        if (snapshot.connecting || snapshot.reconnecting) {
            return ACTIONS_RESULT_IGNORED;
        }
        return actions_connect(actions, now_ms);
    }
    if (actions->phase == ACTIONS_PHASE_START_FAILED ||
        actions->phase == ACTIONS_PHASE_COMPLETE) {
        actions->settle_pending = true;
        actions->settle_deadline = now_ms + 1000;
        actions->phase = ACTIONS_PHASE_COMPARING;
        return ACTIONS_RESULT_OK;
    }
    if (actions->phase == ACTIONS_PHASE_READY) {
        return begin_run(actions);
    }
    return ACTIONS_RESULT_IGNORED;
}

actions_result_t actions_long_press(actions_t *actions, uint32_t now_ms)
{
    if (actions->phase == ACTIONS_PHASE_SYNCING) {
        return ACTIONS_RESULT_IGNORED;
    }
    if (actions->phase == ACTIONS_PHASE_COMPLETE) {
        actions->settle_pending = true;
        actions->settle_deadline = now_ms + 1000;
        actions->phase = ACTIONS_PHASE_COMPARING;
        return ACTIONS_RESULT_OK;
    }
    if (actions->recipe_run_active) {
        if (actions->phase == ACTIONS_PHASE_AWAIT_NEXT ||
            actions->phase == ACTIONS_PHASE_PREPARING_NEXT ||
            actions->phase == ACTIONS_PHASE_STEP_SYNC_FAILED ||
            actions->phase == ACTIONS_PHASE_START_FAILED) {
            actions->recipe_run_active = false;
            compare_selected(actions);
            return ACTIONS_RESULT_OK;
        }
        if (actions->phase == ACTIONS_PHASE_STOPPING) {
            return ACTIONS_RESULT_IGNORED;
        }
        if (actions->phase == ACTIONS_PHASE_RUNNING ||
            actions->phase == ACTIONS_PHASE_STARTING) {
            const grinder_device_result_t result = grinder_device_stop(
                actions->device);
            actions->last_device_result = result;
            if (result != GRINDER_DEVICE_RESULT_OK) {
                return ACTIONS_RESULT_DEVICE_ERROR;
            }
            actions->phase = ACTIONS_PHASE_STOPPING;
            return ACTIONS_RESULT_OK;
        }
    }

    if (recipe_store_selected(actions->store) == NULL) {
        return ACTIONS_RESULT_NOT_FOUND;
    }
    return ACTIONS_RESULT_EDIT_REQUESTED;
}

actions_result_t actions_connect(actions_t *actions, uint32_t now_ms)
{
    const grinder_device_result_t result =
        grinder_device_request_connect(actions->device);
    actions->last_device_result = result;
    if (result != GRINDER_DEVICE_RESULT_OK) {
        return ACTIONS_RESULT_DEVICE_ERROR;
    }
    actions->settle_pending = true;
    actions->settle_deadline = now_ms + 1000;
    actions->phase = ACTIONS_PHASE_COMPARING;
    return ACTIONS_RESULT_OK;
}

actions_result_t actions_pair(actions_t *actions, uint8_t scan_index)
{
    if (actions->recipe_run_active) {
        return ACTIONS_RESULT_GATEWAY_BUSY;
    }
    if (actions->phase == ACTIONS_PHASE_SYNCING) {
        return ACTIONS_RESULT_IGNORED;
    }
    const grinder_device_result_t result =
        grinder_device_pair(actions->device, scan_index);
    actions->last_device_result = result;
    return result == GRINDER_DEVICE_RESULT_OK ? ACTIONS_RESULT_OK
                                              : ACTIONS_RESULT_DEVICE_ERROR;
}

actions_result_t actions_disconnect(actions_t *actions, uint32_t now_ms)
{
    if (actions->recipe_run_active) {
        return ACTIONS_RESULT_GATEWAY_BUSY;
    }
    const grinder_device_result_t result =
        grinder_device_disconnect(actions->device);
    actions->last_device_result = result;
    if (result != GRINDER_DEVICE_RESULT_OK) {
        return ACTIONS_RESULT_DEVICE_ERROR;
    }
    actions->settle_pending = true;
    actions->settle_deadline = now_ms + 1000;
    actions->phase = ACTIONS_PHASE_COMPARING;
    return ACTIONS_RESULT_OK;
}

actions_result_t actions_replace_persistent(actions_t *actions,
                                            const recipe_t *recipes,
                                            uint8_t count)
{
    if (actions->recipe_run_active) {
        return ACTIONS_RESULT_GATEWAY_BUSY;
    }
    const actions_result_t result = map_store_result(
        recipe_store_replace_persistent(actions->store, recipes, count));
    if (result == ACTIONS_RESULT_OK && !actions->settle_pending &&
        actions->phase != ACTIONS_PHASE_SYNCING) {
        compare_selected(actions);
    }
    return result;
}

actions_result_t actions_update_persistent(actions_t *actions,
                                           uint8_t index,
                                           const recipe_t *recipe)
{
    if (actions->recipe_run_active) {
        return ACTIONS_RESULT_GATEWAY_BUSY;
    }
    const actions_result_t result = map_store_result(
        recipe_store_update_persistent(actions->store, index, recipe));
    if (result == ACTIONS_RESULT_OK && !actions->settle_pending &&
        actions->phase != ACTIONS_PHASE_SYNCING) {
        compare_selected(actions);
    }
    return result;
}

actions_result_t actions_set_free(actions_t *actions,
                                  const recipe_t *recipe)
{
    if (actions->recipe_run_active) {
        return ACTIONS_RESULT_GATEWAY_BUSY;
    }
    const actions_result_t result = map_store_result(
        recipe_store_set_free(actions->store, recipe));
    if (result == ACTIONS_RESULT_OK && !actions->settle_pending &&
        actions->phase != ACTIONS_PHASE_SYNCING) {
        compare_selected(actions);
    }
    return result;
}

static actions_unavailable_reason_t unavailable_reason(const actions_t *actions)
{
    if (recipe_store_selected(actions->store) == NULL) {
        return ACTIONS_UNAVAILABLE_NO_RECIPE;
    }
    if (actions->occupied) {
        return ACTIONS_UNAVAILABLE_BUSY;
    }

    grinder_snapshot_t snapshot;
    grinder_device_get_snapshot(actions->device, &snapshot);
    if (!snapshot.connected) {
        return ACTIONS_UNAVAILABLE_DISCONNECTED;
    }
    if (snapshot.activity == GRINDER_ACTIVITY_ACTIVE) {
        return ACTIONS_UNAVAILABLE_BUSY;
    }
    if (snapshot.activity != GRINDER_ACTIVITY_IDLE ||
        !snapshot.current_grind_valid || !snapshot.motor_valid ||
        !snapshot.feed_valid) {
        return ACTIONS_UNAVAILABLE_STATE_UNKNOWN;
    }
    return ACTIONS_UNAVAILABLE_NONE;
}

actions_status_t actions_status(const actions_t *actions)
{
    return (actions_status_t){
        .phase = actions->phase,
        .recipe_run_active = actions->recipe_run_active,
        .run_step_index = actions->run_step_index,
        .run_step_count = actions->run_recipe.step_count,
        .selected_recipe = recipe_store_selected(actions->store),
        .run_recipe = (actions->recipe_run_active ||
                       actions->phase == ACTIONS_PHASE_COMPLETE)
                          ? &actions->run_recipe
                          : NULL,
        .last_device_result = actions->last_device_result,
        .occupied = actions->occupied,
        .unavailable_reason = unavailable_reason(actions),
    };
}
