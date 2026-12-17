#ifndef APP_RUNTIME_H
#define APP_RUNTIME_H

#include "demo_device.h"
#include "crystal_device.h"
#include "recipe_seed.h"
#include "settings_store.h"
#include "ui_controller.h"

typedef struct {
    recipe_store_t store;
    settings_store_t settings;
    demo_device_t demo;
    grinder_session_t session;
    crystal_device_t crystal;
    bool uses_crystal;
    actions_t actions;
    i18n_t i18n;
    wifi_manager_t wifi;
    ui_controller_t ui;
} app_runtime_t;

typedef struct {
    const char *gateway_name;
    wifi_manager_random_fn random;
    void *random_context;
} app_network_config_t;

typedef enum {
    APP_INPUT_ROTATE = 0,
    APP_INPUT_PRESS_DOWN,
    APP_INPUT_PRESS_UP,
    APP_INPUT_ACTION,
    APP_INPUT_SWIPE,
    APP_INPUT_ADD_STEP,
    APP_INPUT_DELETE_STEP,
    APP_INPUT_CANCEL_DELETE
} app_input_type_t;

typedef struct {
    app_input_type_t type;
    int value;
    uint32_t occurred_at_ms;
} app_input_t;

bool app_runtime_init(app_runtime_t *runtime, const recipe_storage_t *storage,
                      const grinder_snapshot_t *initial_snapshot,
                      const char *chinese_pack, const char *english_pack);
bool app_runtime_init_crystal(app_runtime_t *runtime,
                              const recipe_storage_t *storage,
                              const grinder_transport_t *transport,
                              const char *chinese_pack,
                              const char *english_pack);
bool app_runtime_init_network(app_runtime_t *runtime,
                              const recipe_storage_t *storage,
                              const app_network_config_t *config);
void app_runtime_tick(app_runtime_t *runtime, uint32_t now_ms);
void app_runtime_handle_input(app_runtime_t *runtime, const app_input_t *input,
                              uint32_t now_ms);
const ui_view_data_t *app_runtime_view_data(const app_runtime_t *runtime);

#endif
