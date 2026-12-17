#ifndef UI_CONTROLLER_H
#define UI_CONTROLLER_H

#include "actions.h"
#include "i18n.h"
#include "settings_store.h"
#include "rotation_acceleration.h"
#include "wifi_manager.h"

#define UI_VIEW_TEXT_CAPACITY 256
#define UI_SETTINGS_ITEM_COUNT 6
#define UI_DETAIL_COUNT_MAX 3
#define UI_SYNC_STAGE_COUNT 3

typedef enum {
    UI_SCREEN_HOME = 0,
    UI_SCREEN_RUNNING,
    UI_SCREEN_PREPARING,
    UI_SCREEN_WAITING,
    UI_SCREEN_COMPLETE,
    UI_SCREEN_EDIT,
    UI_SCREEN_SETTINGS,
    UI_SCREEN_WIFI,
    UI_SCREEN_BIND,
    UI_SCREEN_INFO,
    UI_SCREEN_SAFETY,
    UI_SCREEN_OTA,
    UI_SCREEN_LANGUAGE
} ui_screen_t;

typedef enum {
    UI_TONE_GRAY = 0,
    UI_TONE_AMBER,
    UI_TONE_MINT,
    UI_TONE_GREEN,
    UI_TONE_BLUE,
    UI_TONE_RED
} ui_tone_t;

typedef struct {
    ui_screen_t screen;
    ui_tone_t tone;
    bool spinner;
    bool action_enabled;
    bool grinder_connected;
    char connection_text[64];
    char status[UI_VIEW_TEXT_CAPACITY];
    char title[UI_VIEW_TEXT_CAPACITY];
    char action[UI_VIEW_TEXT_CAPACITY];
    char caption[UI_VIEW_TEXT_CAPACITY];
    char hint[UI_VIEW_TEXT_CAPACITY];
    char subtitle[UI_VIEW_TEXT_CAPACITY];
    uint8_t detail_count;
    char detail_labels[UI_DETAIL_COUNT_MAX][64];
    char detail_values[UI_DETAIL_COUNT_MAX][64];
    uint8_t sync_stage_count;
    uint8_t sync_stage;
    char sync_stage_labels[UI_SYNC_STAGE_COUNT][64];
    char recipe_name[RECIPE_UTF8_CAPACITY];
    char step_label[RECIPE_UTF8_CAPACITY];
    char step_ordinal[32];
    uint8_t step_index;
    uint8_t step_count;
    char step_position[16];
    bool free_recipe;
    bool home_settings_entry;
    char grind_value[16];
    char motor_value[16];
    char feed_value[16];
    bool has_reference_dose;
    char reference_dose_value[16];
    char parameter_text[UI_VIEW_TEXT_CAPACITY];
    char free_badge[32];
    bool home_readout_pending;
    char home_readout_value[16];
    char elapsed_number[16];
    char elapsed_unit[16];
    char metric_unit[16];
    uint8_t metric_tab_count;
    char metric_tabs[RECIPE_MAX_STEPS][32];
    uint8_t step_tab_count;
    char step_tab_labels[RECIPE_MAX_STEPS][RECIPE_UTF8_CAPACITY];
    char elapsed_value[32];
    uint8_t completed_mask;
    uint8_t summary_count;
    char summary_labels[RECIPE_MAX_STEPS][RECIPE_UTF8_CAPACITY];
    char summary_status[RECIPE_MAX_STEPS][32];
    uint8_t metric_index;
    bool editing_value;
    bool edit_value_visible;
    char metric_label[UI_VIEW_TEXT_CAPACITY];
    char metric_value[32];
    char secondary_action[UI_VIEW_TEXT_CAPACITY];
    bool secondary_action_enabled;
    bool add_confirmation;
    bool delete_confirmation;
    bool save_failed;
    uint8_t settings_count;
    uint8_t settings_index;
    char settings_items[UI_SETTINGS_ITEM_COUNT][64];
    uint8_t language_count;
    uint8_t language_index;
    char language_options[I18N_LANGUAGE_COUNT][64];
} ui_view_data_t;

typedef struct {
    actions_t *actions;
    i18n_t *i18n;
    settings_store_t *settings;
    wifi_manager_t *wifi;
    ui_screen_t screen;
    int home_slot;
    int settings_index;
    uint8_t scan_index;
    bool bind_pairing_pending;
    actions_phase_t previous_phase;
    uint32_t sync_started_at;
    uint8_t sync_stage;
    bool run_clock_active;
    uint32_t active_since;
    uint32_t elapsed_seconds;
    bool button_down;
    bool long_press_fired;
    uint32_t button_down_since;
    recipe_t edit_draft;
    uint8_t edit_step_index;
    uint8_t edit_metric_index;
    bool editing_value;
    rotation_acceleration_t rotation_acceleration;
    bool edit_value_visible;
    bool edit_rotation_paused;
    uint32_t edit_blink_started_at;
    bool edit_free;
    uint8_t edit_persistent_index;
    bool delete_confirmation;
    bool edit_save_failed;
    bool add_confirmation;
    uint8_t edit_step_limit;
    i18n_language_t language_draft;
    bool language_save_failed;
    bool wifi_reprovision_confirmation;
    ui_view_data_t view;
} ui_controller_t;

void ui_controller_init(ui_controller_t *ui, actions_t *actions, i18n_t *i18n,
                        settings_store_t *settings, wifi_manager_t *wifi);
void ui_controller_tick(ui_controller_t *ui, uint32_t now_ms);
void ui_controller_rotate(ui_controller_t *ui, int delta,
                          uint32_t occurred_at_ms, uint32_t now_ms);
void ui_controller_short_press(ui_controller_t *ui, uint32_t now_ms);
void ui_controller_press_down(ui_controller_t *ui, uint32_t now_ms);
void ui_controller_press_up(ui_controller_t *ui, uint32_t now_ms);
void ui_controller_swipe_metric(ui_controller_t *ui, int direction);
void ui_controller_add_step(ui_controller_t *ui);
void ui_controller_delete_step(ui_controller_t *ui);
void ui_controller_cancel_delete(ui_controller_t *ui);
const ui_view_data_t *ui_controller_view_data(const ui_controller_t *ui);

#endif
