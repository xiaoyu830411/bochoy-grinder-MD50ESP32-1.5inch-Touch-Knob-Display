#include "app_runtime.h"

#include <string.h>

static bool runtime_init(app_runtime_t *runtime, const recipe_storage_t *storage,
                         const grinder_snapshot_t *initial_snapshot,
                         const grinder_transport_t *transport,
                         const char *chinese_pack, const char *english_pack)
{
    memset(runtime, 0, sizeof(*runtime));
    recipe_store_result_t recipe_result = recipe_store_init(
        &runtime->store, storage, &(recipe_limits_t){
            .grind = {.minimum = 0, .maximum = 1500},
            .motor = {.minimum = 0, .maximum = 1500},
            .feed = {.minimum = 0, .maximum = 150},
        });
    if (recipe_result == RECIPE_STORE_FORMAT_ERROR) {
        recipe_result = recipe_seed_reset(&runtime->store);
    }
    if (recipe_result != RECIPE_STORE_OK ||
        settings_store_init(&runtime->settings, storage) != SETTINGS_STORE_OK ||
        recipe_seed_if_pristine(&runtime->store) != RECIPE_STORE_OK) {
        return false;
    }
    i18n_init(&runtime->i18n);
    if (!i18n_load(&runtime->i18n, I18N_LANGUAGE_ZH, chinese_pack) ||
        !i18n_load(&runtime->i18n, I18N_LANGUAGE_EN, english_pack) ||
        !i18n_key_sets_equal(&runtime->i18n)) {
        return false;
    }
    grinder_device_t *device;
    if (transport != 0) {
        runtime->uses_crystal = true;
        grinder_session_init(&runtime->session, transport, &runtime->settings,
                             settings_store_paired_grinder(&runtime->settings));
        crystal_device_init(&runtime->crystal, &runtime->session);
        device = &runtime->crystal.device;
    } else {
        demo_device_init(&runtime->demo, initial_snapshot);
        device = demo_device_device(&runtime->demo);
    }
    actions_init(&runtime->actions, &runtime->store, device);
    if (actions_select(&runtime->actions,
                       recipe_store_selection(&runtime->store), 0) !=
        ACTIONS_RESULT_OK) {
        return false;
    }
    ui_controller_init(&runtime->ui, &runtime->actions, &runtime->i18n,
                       &runtime->settings, &runtime->wifi);
    return true;
}

bool app_runtime_init(app_runtime_t *runtime, const recipe_storage_t *storage,
                      const grinder_snapshot_t *initial_snapshot,
                      const char *chinese_pack, const char *english_pack)
{
    return runtime_init(runtime, storage, initial_snapshot, 0,
                        chinese_pack, english_pack);
}

bool app_runtime_init_crystal(app_runtime_t *runtime,
                              const recipe_storage_t *storage,
                              const grinder_transport_t *transport,
                              const char *chinese_pack,
                              const char *english_pack)
{
    return runtime_init(runtime, storage, 0, transport,
                        chinese_pack, english_pack);
}

bool app_runtime_init_network(app_runtime_t *runtime,
                              const recipe_storage_t *storage,
                              const app_network_config_t *config)
{
    if (wifi_manager_init(&runtime->wifi, storage, config->gateway_name,
                          config->random, config->random_context) !=
        WIFI_MANAGER_OK) {
        return false;
    }
    wifi_manager_start(&runtime->wifi);
    return true;
}

void app_runtime_tick(app_runtime_t *runtime, uint32_t now_ms)
{
    wifi_manager_tick(&runtime->wifi, now_ms);
    if (runtime->uses_crystal) {
        crystal_device_tick(&runtime->crystal, now_ms);
    } else {
        demo_device_tick(&runtime->demo, now_ms);
    }
    actions_tick(&runtime->actions, now_ms);
    ui_controller_tick(&runtime->ui, now_ms);
}

void app_runtime_handle_input(app_runtime_t *runtime, const app_input_t *input,
                              uint32_t now_ms)
{
    switch (input->type) {
    case APP_INPUT_ROTATE:
        ui_controller_rotate(&runtime->ui, input->value, input->occurred_at_ms,
                             now_ms);
        break;
    case APP_INPUT_PRESS_DOWN:
        ui_controller_press_down(&runtime->ui, now_ms);
        break;
    case APP_INPUT_PRESS_UP:
        ui_controller_press_up(&runtime->ui, now_ms);
        break;
    case APP_INPUT_ACTION:
        ui_controller_short_press(&runtime->ui, now_ms);
        break;
    case APP_INPUT_SWIPE:
        ui_controller_swipe_metric(&runtime->ui, input->value);
        break;
    case APP_INPUT_ADD_STEP:
        ui_controller_add_step(&runtime->ui);
        break;
    case APP_INPUT_DELETE_STEP:
        ui_controller_delete_step(&runtime->ui);
        break;
    case APP_INPUT_CANCEL_DELETE:
        ui_controller_cancel_delete(&runtime->ui);
        break;
    default:
        break;
    }
}

const ui_view_data_t *app_runtime_view_data(const app_runtime_t *runtime)
{
    return ui_controller_view_data(&runtime->ui);
}
