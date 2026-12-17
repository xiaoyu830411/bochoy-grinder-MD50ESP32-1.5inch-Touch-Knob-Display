#include "ui_controller.h"

#include <stdio.h>
#include <string.h>

typedef enum {
    EDIT_STEP_LIMIT_NONE = 0,
    EDIT_STEP_LIMIT_FULL,
    EDIT_STEP_LIMIT_MINIMUM
} edit_step_limit_t;

typedef struct {
    ui_tone_t tone;
    const char *status_key;
    const char *action_key;
    bool spinner;
    bool action_enabled;
} home_presentation_t;

static const char *const step_ordinal_keys[RECIPE_MAX_STEPS] = {
    "run.step.1", "run.step.2", "run.step.3", "run.step.4", "run.step.5",
};

static home_presentation_t home_presentation(actions_status_t status,
                                             bool reconnecting)
{
    switch (status.phase) {
    case ACTIONS_PHASE_COMPARING:
        return (home_presentation_t){
            UI_TONE_GRAY, "status.comparing", "home.action.comparing", false,
            false,
        };
    case ACTIONS_PHASE_NEEDS_SYNC:
        return (home_presentation_t){
            UI_TONE_AMBER, "status.needs.sync", "home.action.needs.sync", false,
            true,
        };
    case ACTIONS_PHASE_SYNCING:
        return (home_presentation_t){
            UI_TONE_MINT, "status.syncing", "home.action.syncing", true, false,
        };
    case ACTIONS_PHASE_READY:
        return (home_presentation_t){
            UI_TONE_GREEN, "status.ready", "home.action.ready", false, true,
        };
    case ACTIONS_PHASE_SYNC_FAILED:
        return (home_presentation_t){
            UI_TONE_AMBER, "status.sync.failed", "home.action.sync.failed",
            false, true,
        };
    case ACTIONS_PHASE_START_FAILED:
        return (home_presentation_t){
            UI_TONE_RED, "status.start.failed", "home.action.start.failed",
            false, true,
        };
    case ACTIONS_PHASE_UNAVAILABLE:
        if (status.unavailable_reason == ACTIONS_UNAVAILABLE_DISCONNECTED &&
            reconnecting) {
            return (home_presentation_t){
                UI_TONE_GRAY, "status.disconnected", "home.action.reconnecting",
                false, false,
            };
        }
        if (status.unavailable_reason == ACTIONS_UNAVAILABLE_DISCONNECTED) {
            return (home_presentation_t){
                UI_TONE_GRAY, "status.disconnected", "home.action.disconnected",
                false, true,
            };
        }
        if (status.unavailable_reason == ACTIONS_UNAVAILABLE_BUSY) {
            return (home_presentation_t){
                UI_TONE_GRAY, "status.busy", "home.action.busy", false, false,
            };
        }
        return (home_presentation_t){
            UI_TONE_GRAY, "status.unknown", "home.action.unknown", false, false,
        };
    default:
        return (home_presentation_t){
            UI_TONE_GRAY, "status.unknown", "home.action.unknown", false, false,
        };
    }
}

static void append_list_item(char *output, size_t capacity, const char *item,
                             const char *separator)
{
    const size_t used = strlen(output);
    if (used >= capacity) {
        return;
    }
    snprintf(output + used, capacity - used, "%s%s", used > 0 ? separator : "",
             item);
}

static void rebuild_home_details(ui_controller_t *ui, actions_status_t status)
{
    const char *caption_key = NULL;
    const char *hint_key = "home.hint.edit";

    switch (status.phase) {
    case ACTIONS_PHASE_COMPARING:
        caption_key = "home.caption.comparing";
        break;
    case ACTIONS_PHASE_READY:
        caption_key = "home.caption.ready";
        break;
    case ACTIONS_PHASE_SYNC_FAILED:
        caption_key = status.last_device_result == GRINDER_DEVICE_RESULT_TIMEOUT
                          ? "home.caption.sync.timeout"
                          : "home.caption.sync.failed";
        break;
    case ACTIONS_PHASE_START_FAILED:
        hint_key = "home.hint.edit.current";
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 i18n_translate(ui->i18n, "home.title.start.failed"));
        switch (status.last_device_result) {
        case GRINDER_DEVICE_RESULT_DISCONNECTED:
            caption_key = "home.failure.disconnected";
            break;
        case GRINDER_DEVICE_RESULT_BUSY:
        case GRINDER_DEVICE_RESULT_NOT_IDLE:
        case GRINDER_DEVICE_RESULT_OCCUPIED:
            caption_key = "home.failure.occupied";
            break;
        case GRINDER_DEVICE_RESULT_STATE_UNKNOWN:
            caption_key = "home.failure.unknown";
            break;
        default:
            caption_key = "home.failure.generic";
            break;
        }
        break;
    case ACTIONS_PHASE_SYNCING:
        hint_key = "home.hint.syncing";
        break;
    case ACTIONS_PHASE_UNAVAILABLE:
        if (status.unavailable_reason == ACTIONS_UNAVAILABLE_DISCONNECTED) {
            caption_key = "home.caption.disconnected";
        } else if (status.unavailable_reason == ACTIONS_UNAVAILABLE_BUSY) {
            caption_key = "home.caption.busy";
        } else {
            caption_key = "home.caption.unknown";
        }
        break;
    default:
        break;
    }

    if (status.phase == ACTIONS_PHASE_NEEDS_SYNC &&
        status.selected_recipe != NULL) {
        grinder_snapshot_t snapshot;
        char mismatches[UI_VIEW_TEXT_CAPACITY] = {0};
        const recipe_step_t *step = &status.selected_recipe->steps[0];
        grinder_device_get_snapshot(ui->actions->device, &snapshot);
        const char *separator = i18n_translate(ui->i18n, "common.list.separator");
        if (snapshot.current_grind != step->grind_setting) {
            append_list_item(mismatches, sizeof(mismatches),
                             i18n_translate(ui->i18n, "metric.grind"), separator);
        }
        if (snapshot.motor != step->motor_value) {
            append_list_item(mismatches, sizeof(mismatches),
                             i18n_translate(ui->i18n, "metric.motor"), separator);
        }
        if (snapshot.feed != step->feed_value) {
            append_list_item(mismatches, sizeof(mismatches),
                             i18n_translate(ui->i18n, "metric.feed"), separator);
        }
        const char *arguments[] = {mismatches};
        (void)i18n_format(ui->i18n, "home.caption.mismatch", arguments, 1,
                          ui->view.caption, sizeof(ui->view.caption));
    } else if (caption_key != NULL) {
        snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                 i18n_translate(ui->i18n, caption_key));
    }
    snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
             i18n_translate(ui->i18n, hint_key));
}

static bool is_home_settings_entry(const ui_controller_t *ui)
{
    return ui->screen == UI_SCREEN_HOME &&
           ui->home_slot == recipe_store_persistent_count(ui->actions->store) + 1;
}

static void enter_edit(ui_controller_t *ui)
{
    const actions_status_t status = actions_status(ui->actions);
    if (status.selected_recipe == NULL) {
        return;
    }
    const recipe_selection_t selection = recipe_store_selection(ui->actions->store);
    ui->edit_draft = *status.selected_recipe;
    ui->edit_free = selection.type == RECIPE_SELECTION_FREE;
    ui->edit_persistent_index = selection.persistent_index;
    ui->edit_step_index = 0;
    ui->edit_metric_index = 0;
    ui->editing_value = false;
    ui->edit_value_visible = false;
    ui->delete_confirmation = false;
    ui->add_confirmation = false;
    ui->edit_step_limit = EDIT_STEP_LIMIT_NONE;
    ui->edit_save_failed = false;
    ui->screen = UI_SCREEN_EDIT;
}

static void save_edit(ui_controller_t *ui)
{
    rotation_acceleration_reset(&ui->rotation_acceleration);
    const actions_result_t result = ui->edit_free
        ? actions_set_free(ui->actions, &ui->edit_draft)
        : actions_update_persistent(ui->actions, ui->edit_persistent_index,
                                    &ui->edit_draft);
    if (result != ACTIONS_RESULT_OK) {
        ui->edit_save_failed = true;
        return;
    }
    ui->edit_save_failed = false;
    ui->editing_value = false;
    ui->edit_value_visible = false;
    ui->delete_confirmation = false;
    ui->add_confirmation = false;
    ui->screen = UI_SCREEN_HOME;
}

static void return_home_with_comparison(ui_controller_t *ui, uint32_t now_ms)
{
    const recipe_selection_t selection = recipe_store_selection(ui->actions->store);
    ui->home_slot = selection.type == RECIPE_SELECTION_FREE
                        ? recipe_store_persistent_count(ui->actions->store)
                        : selection.persistent_index;
    ui->screen = UI_SCREEN_HOME;
    (void)actions_select(ui->actions, selection, now_ms);
}

static bool is_settings_subpage(ui_screen_t screen)
{
    return screen == UI_SCREEN_WIFI || screen == UI_SCREEN_BIND ||
           screen == UI_SCREEN_INFO || screen == UI_SCREEN_SAFETY ||
           screen == UI_SCREEN_OTA || screen == UI_SCREEN_LANGUAGE;
}

static int64_t clamp_metric_value(int64_t value, int64_t maximum, bool *clamped)
{
    *clamped = value < 0 || value > maximum;
    if (value < 0) {
        return 0;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

static void adjust_edit_metric(ui_controller_t *ui, int delta)
{
    recipe_step_t *step = &ui->edit_draft.steps[ui->edit_step_index];
    const recipe_limits_t *limits = &ui->actions->store->limits;
    int64_t current;
    int64_t maximum;
    int64_t increment;
    bool clamped = false;

    switch (ui->edit_metric_index) {
    case 0:
        current = step->grind_setting;
        maximum = limits->grind.maximum;
        increment = 10;
        step->grind_setting = (int32_t)clamp_metric_value(
            current + (int64_t)delta * increment, maximum, &clamped);
        break;
    case 1:
        current = step->motor_value;
        maximum = limits->motor.maximum;
        increment = 10;
        step->motor_value = (int32_t)clamp_metric_value(
            current + (int64_t)delta * increment, maximum, &clamped);
        break;
    case 2:
        current = step->feed_value;
        maximum = limits->feed.maximum;
        increment = 1;
        step->feed_value = (int32_t)clamp_metric_value(
            current + (int64_t)delta * increment, maximum, &clamped);
        break;
    case 3:
        current = step->has_reference_dose ? step->reference_dose_tenths : 0;
        maximum = 2000;
        increment = 1;
        current = clamp_metric_value(current + (int64_t)delta * increment, maximum,
                                     &clamped);
        step->has_reference_dose = current > 0;
        step->reference_dose_tenths = (uint16_t)current;
        break;
    default:
        break;
    }
    if (clamped) {
        rotation_acceleration_reset(&ui->rotation_acceleration);
    }
}

static bool is_playback_screen(ui_screen_t screen)
{
    return screen == UI_SCREEN_RUNNING || screen == UI_SCREEN_PREPARING ||
           screen == UI_SCREEN_WAITING || screen == UI_SCREEN_COMPLETE;
}

static void update_playback_state(ui_controller_t *ui, uint32_t now_ms)
{
    const actions_status_t status = actions_status(ui->actions);
    if (ui->screen == UI_SCREEN_HOME || is_playback_screen(ui->screen)) {
        switch (status.phase) {
        case ACTIONS_PHASE_STARTING:
        case ACTIONS_PHASE_RUNNING:
        case ACTIONS_PHASE_STOPPING:
            ui->screen = UI_SCREEN_RUNNING;
            break;
        case ACTIONS_PHASE_PREPARING_NEXT:
        case ACTIONS_PHASE_STEP_SYNC_FAILED:
            ui->screen = UI_SCREEN_PREPARING;
            break;
        case ACTIONS_PHASE_AWAIT_NEXT:
            ui->screen = UI_SCREEN_WAITING;
            break;
        case ACTIONS_PHASE_COMPLETE:
            ui->screen = UI_SCREEN_COMPLETE;
            break;
        default:
            if (is_playback_screen(ui->screen)) {
                ui->screen = UI_SCREEN_HOME;
            }
            break;
        }
    }

    if (status.phase == ACTIONS_PHASE_SYNCING) {
        if (ui->previous_phase != ACTIONS_PHASE_SYNCING) {
            ui->sync_started_at = now_ms;
        }
        const uint32_t sync_elapsed = now_ms - ui->sync_started_at;
        ui->sync_stage = sync_elapsed < 800u ? 0 : sync_elapsed < 1650u ? 1 : 2;
    }
    if (status.phase == ACTIONS_PHASE_STARTING &&
        ui->previous_phase != ACTIONS_PHASE_STARTING) {
        ui->elapsed_seconds = 0;
        ui->run_clock_active = false;
    }
    if (status.phase == ACTIONS_PHASE_RUNNING) {
        if (!ui->run_clock_active) {
            ui->run_clock_active = true;
            ui->active_since = now_ms;
            ui->elapsed_seconds = 0;
        } else {
            ui->elapsed_seconds = (now_ms - ui->active_since) / 1000u;
        }
    } else if (status.phase != ACTIONS_PHASE_STARTING) {
        ui->run_clock_active = false;
    }
    ui->previous_phase = status.phase;
}

static void rebuild_settings_list(ui_controller_t *ui)
{
    static const char *const item_keys[UI_SETTINGS_ITEM_COUNT] = {
        "settings.wifi", "settings.bind", "settings.info",
        "settings.safety", "settings.ota", "settings.language",
    };

    ui->view.tone = UI_TONE_GRAY;
    ui->view.action_enabled = true;
    ui->view.settings_count = UI_SETTINGS_ITEM_COUNT;
    ui->view.settings_index = (uint8_t)ui->settings_index;
    snprintf(ui->view.title, sizeof(ui->view.title), "%s",
             i18n_translate(ui->i18n, "settings.title"));
    snprintf(ui->view.step_position, sizeof(ui->view.step_position), "%u/%u",
             (unsigned)ui->settings_index + 1, UI_SETTINGS_ITEM_COUNT);
    for (uint8_t i = 0; i < UI_SETTINGS_ITEM_COUNT; ++i) {
        snprintf(ui->view.settings_items[i], sizeof(ui->view.settings_items[i]),
                 "%s", i18n_translate(ui->i18n, item_keys[i]));
    }
    snprintf(ui->view.action, sizeof(ui->view.action), "%s",
             i18n_translate(ui->i18n, "settings.action.enter"));
    snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
             i18n_translate(ui->i18n, "settings.hint"));
}

static void rebuild_view(ui_controller_t *ui)
{
    const actions_status_t status = actions_status(ui->actions);
    const bool settings_entry = is_home_settings_entry(ui);
    const bool playback = is_playback_screen(ui->screen);
    const recipe_t *display_recipe = status.selected_recipe;
    uint8_t display_step_index = 0;

    if (ui->screen == UI_SCREEN_EDIT) {
        display_recipe = &ui->edit_draft;
        display_step_index = ui->edit_step_index;
    } else if (playback && status.run_recipe != NULL) {
        display_recipe = status.run_recipe;
        display_step_index = status.run_step_index;
        if (display_step_index >= display_recipe->step_count) {
            display_step_index = display_recipe->step_count - 1;
        }
    }

    memset(&ui->view, 0, sizeof(ui->view));
    ui->view.screen = ui->screen;
    ui->view.home_settings_entry = settings_entry;
    grinder_snapshot_t connection_snapshot;
    grinder_device_get_snapshot(ui->actions->device, &connection_snapshot);
    ui->view.grinder_connected = connection_snapshot.connected;
    snprintf(ui->view.connection_text, sizeof(ui->view.connection_text), "%s",
             i18n_translate(ui->i18n, connection_snapshot.connected
                 ? "connection.connected" : "status.disconnected"));
    if (display_recipe != NULL && !settings_entry) {
        const recipe_t *recipe = display_recipe;
        const recipe_step_t *step = &recipe->steps[display_step_index];
        snprintf(ui->view.recipe_name, sizeof(ui->view.recipe_name), "%s",
                 recipe->name);
        snprintf(ui->view.step_label, sizeof(ui->view.step_label), "%s",
                 step->label);
        ui->view.step_index = display_step_index;
        ui->view.step_count = recipe->step_count;
        if (ui->screen == UI_SCREEN_EDIT) {
            ui->view.step_tab_count = recipe->step_count;
            for (uint8_t i = 0; i < recipe->step_count; ++i) {
                snprintf(ui->view.step_tab_labels[i],
                         sizeof(ui->view.step_tab_labels[i]), "%u",
                         (unsigned)i + 1);
            }
        }
        if (playback || (ui->screen == UI_SCREEN_EDIT && ui->edit_metric_index == 4) ||
            recipe->step_count > 1) {
            snprintf(ui->view.step_position, sizeof(ui->view.step_position),
                     "%u/%u", (unsigned)display_step_index + 1,
                     (unsigned)recipe->step_count);
        }
        ui->view.free_recipe =
            recipe_store_selection(ui->actions->store).type == RECIPE_SELECTION_FREE;
        snprintf(ui->view.grind_value, sizeof(ui->view.grind_value), "%ld",
                 (long)step->grind_setting);
        snprintf(ui->view.motor_value, sizeof(ui->view.motor_value), "%ld",
                 (long)step->motor_value);
        snprintf(ui->view.feed_value, sizeof(ui->view.feed_value), "%ld",
                 (long)step->feed_value);
        ui->view.has_reference_dose = step->has_reference_dose;
        if (step->has_reference_dose) {
            snprintf(ui->view.reference_dose_value,
                     sizeof(ui->view.reference_dose_value), "%u.%u",
                     (unsigned)(step->reference_dose_tenths / 10),
                     (unsigned)(step->reference_dose_tenths % 10));
        }
        char parameter[96];
        char separator[16];
        snprintf(separator, sizeof(separator), "  %s  ",
                 i18n_translate(ui->i18n, "parameter.separator"));
        snprintf(ui->view.parameter_text, sizeof(ui->view.parameter_text),
                 "%s %s", i18n_translate(ui->i18n, "metric.motor"),
                 ui->view.motor_value);
        snprintf(parameter, sizeof(parameter), "%s %s",
                 i18n_translate(ui->i18n, "metric.short.feed"), ui->view.feed_value);
        append_list_item(ui->view.parameter_text,
                         sizeof(ui->view.parameter_text), parameter, separator);
        if (ui->view.has_reference_dose) {
            snprintf(parameter, sizeof(parameter), "%s %s",
                     i18n_translate(ui->i18n, "metric.short.weight"),
                     ui->view.reference_dose_value);
            append_list_item(ui->view.parameter_text,
                             sizeof(ui->view.parameter_text), parameter, separator);
        }
    }

    if (playback && status.run_recipe != NULL) {
        snprintf(ui->view.step_ordinal, sizeof(ui->view.step_ordinal), "%s",
                 i18n_translate(ui->i18n, step_ordinal_keys[display_step_index]));
        const uint8_t completed = status.phase == ACTIONS_PHASE_COMPLETE
                                      ? status.run_recipe->step_count
                                      : status.run_step_index;
        ui->view.completed_mask = (uint8_t)((1u << completed) - 1u);
    }

    if (ui->screen == UI_SCREEN_HOME || ui->screen == UI_SCREEN_WAITING) {
        snprintf(ui->view.metric_label, sizeof(ui->view.metric_label), "%s",
                 i18n_translate(ui->i18n, "metric.grind"));
    }

    if (ui->screen == UI_SCREEN_HOME && settings_entry) {
        ui->view.tone = UI_TONE_GRAY;
        ui->view.action_enabled = true;
        snprintf(ui->view.status, sizeof(ui->view.status), "%s",
                 i18n_translate(ui->i18n, "home.settings.system"));
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 i18n_translate(ui->i18n, "settings.title"));
        snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                 i18n_translate(ui->i18n, "home.settings.caption"));
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, "home.settings.action"));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "home.settings.hint"));
    } else if (ui->screen == UI_SCREEN_HOME) {
        const home_presentation_t presentation = home_presentation(
            status, !connection_snapshot.connected &&
                        (connection_snapshot.connecting ||
                         connection_snapshot.reconnecting));
        ui->view.home_readout_pending = status.phase == ACTIONS_PHASE_COMPARING;
        snprintf(ui->view.home_readout_value,
                 sizeof(ui->view.home_readout_value), "%s",
                 ui->view.home_readout_pending
                     ? i18n_translate(ui->i18n, "home.readout.pending")
                     : ui->view.grind_value);
        ui->view.tone = presentation.tone;
        ui->view.spinner = presentation.spinner;
        ui->view.action_enabled = presentation.action_enabled;
        snprintf(ui->view.status, sizeof(ui->view.status), "%s",
                 i18n_translate(ui->i18n, presentation.status_key));
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, presentation.action_key));
        rebuild_home_details(ui, status);
        if (status.phase == ACTIONS_PHASE_SYNCING) {
            static const char *const stage_keys[UI_SYNC_STAGE_COUNT] = {
                "sync.stage.write", "sync.stage.burr", "sync.stage.verify",
            };
            ui->view.sync_stage_count = UI_SYNC_STAGE_COUNT;
            ui->view.sync_stage = ui->sync_stage;
            for (uint8_t i = 0; i < UI_SYNC_STAGE_COUNT; ++i) {
                snprintf(ui->view.sync_stage_labels[i],
                         sizeof(ui->view.sync_stage_labels[i]), "%s",
                         i18n_translate(ui->i18n, stage_keys[i]));
            }
            snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                     ui->view.sync_stage_labels[ui->sync_stage]);
            snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                     i18n_translate(ui->i18n, ui->sync_stage == 1
                         ? "sync.caption.burr" : "sync.caption.communication"));
        }
    } else if (ui->screen == UI_SCREEN_SETTINGS) {
        rebuild_settings_list(ui);
    } else if (ui->screen == UI_SCREEN_WIFI) {
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 i18n_translate(ui->i18n, "settings.wifi"));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "settings.subpage.hint"));
        ui->view.action_enabled = true;
        if (ui->wifi_reprovision_confirmation) {
            ui->view.tone = UI_TONE_AMBER;
            snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                     i18n_translate(ui->i18n, "wifi.reprovision.subtitle"));
            snprintf(ui->view.status, sizeof(ui->view.status), "%s",
                     i18n_translate(ui->i18n, "wifi.reprovision.title"));
            snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                     i18n_translate(ui->i18n, "common.confirm"));
            snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                     i18n_translate(ui->i18n, "wifi.reprovision.hint"));
        } else if (ui->wifi->provisioning_active && ui->wifi->provisioning_failed) {
            ui->view.tone = UI_TONE_RED;
            ui->view.action_enabled = false;
            snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                     i18n_translate(ui->i18n, "wifi.softap.failed"));
        } else if (ui->wifi->provisioning_active && !ui->wifi->provisioning_ready) {
            ui->view.tone = UI_TONE_BLUE;
            ui->view.spinner = true;
            ui->view.action_enabled = false;
            snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                     i18n_translate(ui->i18n, "wifi.softap.starting"));
            snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                     i18n_translate(ui->i18n, "wifi.provisioning.hint"));
        } else if (ui->wifi->provisioning_active) {
            static const char *const detail_keys[UI_DETAIL_COUNT_MAX] = {
                "wifi.ssid", "wifi.password", "wifi.open",
            };
            const char *const values[UI_DETAIL_COUNT_MAX] = {
                ui->wifi->ap_name, ui->wifi->ap_password, "http://192.168.8.1",
            };
            ui->view.tone = UI_TONE_BLUE;
            ui->view.action_enabled = false;
            ui->view.detail_count = UI_DETAIL_COUNT_MAX;
            snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                     i18n_translate(ui->i18n, "wifi.softap"));
            for (uint8_t i = 0; i < UI_DETAIL_COUNT_MAX; ++i) {
                snprintf(ui->view.detail_labels[i],
                         sizeof(ui->view.detail_labels[i]), "%s",
                         i18n_translate(ui->i18n, detail_keys[i]));
                snprintf(ui->view.detail_values[i],
                         sizeof(ui->view.detail_values[i]), "%s", values[i]);
            }
            snprintf(ui->view.status, sizeof(ui->view.status), "%s",
                     i18n_translate(ui->i18n, "wifi.waiting"));
            snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                     i18n_translate(ui->i18n, "wifi.provisioning.hint"));
        } else if (ui->wifi->state == WIFI_STATE_CONNECTED) {
            ui->view.tone = UI_TONE_MINT;
            ui->view.detail_count = 2;
            snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                     i18n_translate(ui->i18n, "connection.connected"));
            snprintf(ui->view.detail_labels[0], sizeof(ui->view.detail_labels[0]),
                     "%s", i18n_translate(ui->i18n, "wifi.station.ssid"));
            snprintf(ui->view.detail_values[0], sizeof(ui->view.detail_values[0]),
                     "%s", ui->wifi->ssid);
            snprintf(ui->view.detail_labels[1], sizeof(ui->view.detail_labels[1]),
                     "%s", i18n_translate(ui->i18n, "info.ip"));
            snprintf(ui->view.detail_values[1], sizeof(ui->view.detail_values[1]),
                     "%s", ui->wifi->ip);
            snprintf(ui->view.status, sizeof(ui->view.status), "%s",
                     i18n_translate(ui->i18n, "wifi.connected"));
            snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                     i18n_translate(ui->i18n, "wifi.action.reprovision"));
        } else if (ui->wifi->state == WIFI_STATE_FAILED) {
            ui->view.tone = UI_TONE_RED;
            ui->view.detail_count = 1;
            snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                     i18n_translate(ui->i18n, "wifi.failed"));
            snprintf(ui->view.detail_labels[0], sizeof(ui->view.detail_labels[0]),
                     "%s", i18n_translate(ui->i18n, "wifi.station.ssid"));
            snprintf(ui->view.detail_values[0], sizeof(ui->view.detail_values[0]),
                     "%s", ui->wifi->ssid);
            snprintf(ui->view.status, sizeof(ui->view.status), "%s",
                     i18n_translate(ui->i18n, "wifi.failed"));
            snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                     i18n_translate(ui->i18n, "wifi.action.reprovision"));
        } else if (ui->wifi->state == WIFI_STATE_CONNECTING) {
            ui->view.tone = UI_TONE_BLUE;
            ui->view.spinner = true;
            ui->view.detail_count = 1;
            snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                     i18n_translate(ui->i18n, "connection.connecting"));
            snprintf(ui->view.detail_labels[0], sizeof(ui->view.detail_labels[0]),
                     "%s", i18n_translate(ui->i18n, "wifi.station.ssid"));
            snprintf(ui->view.detail_values[0], sizeof(ui->view.detail_values[0]),
                     "%s", ui->wifi->ssid);
            snprintf(ui->view.status, sizeof(ui->view.status), "%s",
                     i18n_translate(ui->i18n, "wifi.connecting"));
            snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                     i18n_translate(ui->i18n, "wifi.action.reprovision"));
        } else if (ui->wifi->state == WIFI_STATE_UNCONFIGURED) {
            ui->view.tone = UI_TONE_GRAY;
            snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                     i18n_translate(ui->i18n, "wifi.unconfigured"));
            snprintf(ui->view.caption, sizeof(ui->view.caption), "%s\n%s\n%s",
                     i18n_translate(ui->i18n, "wifi.guide.start"),
                     i18n_translate(ui->i18n, "wifi.guide.connect"),
                     i18n_translate(ui->i18n, "wifi.guide.open"));
            snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                     i18n_translate(ui->i18n, "wifi.action.provision"));
        }
    } else if (ui->screen == UI_SCREEN_BIND) {
        grinder_snapshot_t snapshot;
        grinder_device_get_snapshot(ui->actions->device, &snapshot);
        const uint8_t scan_count = grinder_device_scan_count(ui->actions->device);
        if (ui->scan_index >= scan_count) {
            ui->scan_index = 0;
        }
        grinder_scan_result_t scan_result;
        const bool has_scan_result =
            grinder_device_scan_result(ui->actions->device, ui->scan_index,
                                       &scan_result);
        const settings_grinder_t *paired =
            settings_store_paired_grinder(ui->settings);
        ui->view.tone = UI_TONE_GRAY;
        ui->view.action_enabled =
            !snapshot.connecting &&
            (snapshot.connected || has_scan_result || paired != NULL);
        ui->view.detail_count = 2;
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 i18n_translate(ui->i18n, "bind.title"));
        snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                 has_scan_result ? scan_result.name
                                 : paired != NULL
                                     ? paired->name
                                     : i18n_translate(ui->i18n, "bind.scanning"));
        snprintf(ui->view.detail_labels[0], sizeof(ui->view.detail_labels[0]),
                 "%s", i18n_translate(ui->i18n, "bind.connection"));
        snprintf(ui->view.detail_values[0], sizeof(ui->view.detail_values[0]),
                 "%s", i18n_translate(ui->i18n, snapshot.connected
                     ? "connection.connected"
                     : snapshot.connecting ? "connection.connecting"
                                           : "status.disconnected"));
        snprintf(ui->view.detail_labels[1], sizeof(ui->view.detail_labels[1]),
                 "%s", i18n_translate(ui->i18n, "bind.signal"));
        if (has_scan_result) {
            snprintf(ui->view.detail_values[1], sizeof(ui->view.detail_values[1]),
                     "%d dBm", (int)scan_result.rssi);
        } else {
            snprintf(ui->view.detail_values[1], sizeof(ui->view.detail_values[1]),
                     "%s", "—");
        }
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, snapshot.connected
                     ? "bind.action.disconnect" : "bind.action.connect"));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "settings.subpage.hint"));
    } else if (ui->screen == UI_SCREEN_INFO) {
        static const char *const label_keys[UI_DETAIL_COUNT_MAX] = {
            "info.ip", "info.firmware", "info.controller",
        };
        const char *const values[UI_DETAIL_COUNT_MAX] = {
            ui->wifi->state == WIFI_STATE_CONNECTED
                ? ui->wifi->ip
                : i18n_translate(ui->i18n, "info.ip.unavailable"),
            ("v" BOCHOY_FIRMWARE_VERSION), "ESP32-S3",
        };
        ui->view.tone = UI_TONE_GRAY;
        ui->view.action_enabled = true;
        ui->view.detail_count = UI_DETAIL_COUNT_MAX;
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 i18n_translate(ui->i18n, "settings.info"));
        snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                 ui->wifi->ap_name);
        for (uint8_t i = 0; i < UI_DETAIL_COUNT_MAX; ++i) {
            snprintf(ui->view.detail_labels[i], sizeof(ui->view.detail_labels[i]),
                     "%s", i18n_translate(ui->i18n, label_keys[i]));
            snprintf(ui->view.detail_values[i], sizeof(ui->view.detail_values[i]),
                     "%s", values[i]);
        }
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, "info.action.back"));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "settings.subpage.hint"));
    } else if (ui->screen == UI_SCREEN_SAFETY) {
        ui->view.tone = UI_TONE_AMBER;
        ui->view.action_enabled = true;
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 i18n_translate(ui->i18n, "settings.safety"));
        snprintf(ui->view.subtitle, sizeof(ui->view.subtitle), "%s",
                 i18n_translate(ui->i18n, "safety.subtitle"));
        snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                 i18n_translate(ui->i18n, "safety.copy"));
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, "safety.action.acknowledge"));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "settings.subpage.hint"));
    } else if (ui->screen == UI_SCREEN_OTA) {
        const char *version_arguments[] = {("v" BOCHOY_FIRMWARE_VERSION)};
        ui->view.tone = UI_TONE_GRAY;
        ui->view.action_enabled = true;
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 i18n_translate(ui->i18n, "settings.ota"));
        (void)i18n_format(ui->i18n, "ota.current.version", version_arguments, 1,
                          ui->view.subtitle, sizeof(ui->view.subtitle));
        snprintf(ui->view.status, sizeof(ui->view.status), "%s",
                 i18n_translate(ui->i18n, "ota.latest"));
        snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                 i18n_translate(ui->i18n, "ota.last.checked"));
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, "ota.action.check"));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "settings.subpage.hint"));
    } else if (ui->screen == UI_SCREEN_LANGUAGE) {
        static const char *const option_keys[I18N_LANGUAGE_COUNT] = {
            "settings.language.zh", "settings.language.en",
        };
        ui->view.tone = UI_TONE_GRAY;
        ui->view.action_enabled = true;
        ui->view.language_count = I18N_LANGUAGE_COUNT;
        ui->view.language_index = (uint8_t)ui->language_draft;
        for (uint8_t i = 0; i < I18N_LANGUAGE_COUNT; ++i) {
            snprintf(ui->view.language_options[i],
                     sizeof(ui->view.language_options[i]), "%s",
                     i18n_translate(ui->i18n, option_keys[i]));
        }
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 i18n_translate(ui->i18n, "settings.language"));
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, "common.confirm"));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "settings.language.hint"));
        if (ui->language_save_failed) {
            ui->view.save_failed = true;
            snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                     i18n_translate(ui->i18n, "error.storage"));
        }
    } else if (is_settings_subpage(ui->screen)) {
        ui->view.tone = UI_TONE_GRAY;
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "settings.subpage.hint"));
    } else if (ui->screen == UI_SCREEN_EDIT) {
        static const char *const metric_keys[] = {
            "metric.grind", "metric.motor", "metric.feed", "metric.weight",
        };
        static const char *const metric_tab_keys[] = {
            "metric.short.grind", "metric.short.motor", "metric.short.feed",
            "metric.short.weight", "edit.steps.page",
        };
        ui->view.tone = UI_TONE_AMBER;
        ui->view.action_enabled = true;
        ui->view.metric_index = ui->edit_metric_index;
        ui->view.metric_tab_count = 5;
        for (uint8_t i = 0; i < ui->view.metric_tab_count; ++i) {
            snprintf(ui->view.metric_tabs[i], sizeof(ui->view.metric_tabs[i]),
                     "%s", i18n_translate(ui->i18n, metric_tab_keys[i]));
        }
        ui->view.editing_value = ui->editing_value;
        ui->view.edit_value_visible =
            ui->editing_value && ui->edit_value_visible;
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 ui->view.recipe_name);
        if (ui->edit_metric_index < 4) {
            snprintf(ui->view.metric_label, sizeof(ui->view.metric_label), "%s",
                     i18n_translate(ui->i18n,
                                    metric_keys[ui->edit_metric_index]));
        }
        switch (ui->edit_metric_index) {
        case 0:
            snprintf(ui->view.metric_value, sizeof(ui->view.metric_value), "%s",
                     ui->view.grind_value);
            break;
        case 1:
            snprintf(ui->view.metric_value, sizeof(ui->view.metric_value), "%s",
                     ui->view.motor_value);
            break;
        case 2:
            snprintf(ui->view.metric_value, sizeof(ui->view.metric_value), "%s",
                     ui->view.feed_value);
            break;
        case 3:
            if (ui->view.has_reference_dose) {
                snprintf(ui->view.metric_value, sizeof(ui->view.metric_value),
                         "%s", ui->view.reference_dose_value);
            } else {
                snprintf(ui->view.metric_value, sizeof(ui->view.metric_value),
                         "%u", 0u);
            }
            break;
        default:
            break;
        }
        const char *badge_key = ui->editing_value ? "edit.badge.editing"
                                                  : "edit.badge.draft";
        const char *caption_key = ui->editing_value ? "edit.caption.editing"
                                                    : "edit.caption.idle";
        const char *action_key = ui->editing_value ? "edit.action.editing"
                                                   : "edit.action.idle";
        snprintf(ui->view.status, sizeof(ui->view.status), "%s",
                 i18n_translate(ui->i18n, badge_key));
        snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                 i18n_translate(ui->i18n, caption_key));
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, action_key));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "edit.hint"));
        if (ui->edit_metric_index == 4) {
            ui->view.add_confirmation = ui->add_confirmation;
            ui->view.delete_confirmation = ui->delete_confirmation;
            snprintf(ui->view.metric_label, sizeof(ui->view.metric_label), "%s",
                     i18n_translate(ui->i18n, "edit.steps.page"));
            if (ui->add_confirmation || ui->delete_confirmation) {
                snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                         i18n_translate(ui->i18n, "edit.confirm.hint"));
            }
            if (ui->add_confirmation) {
                ui->view.action_enabled = true;
                snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                         i18n_translate(ui->i18n, "edit.add.confirm.caption"));
                snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                         i18n_translate(ui->i18n, "common.confirm"));
            } else if (ui->delete_confirmation) {
                ui->view.action_enabled = true;
                snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                         i18n_translate(ui->i18n, "edit.delete.confirm.caption"));
                snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                         i18n_translate(ui->i18n, "common.confirm"));
            } else {
                ui->view.action_enabled = false;
                ui->view.secondary_action_enabled = false;
                ui->view.action[0] = '\0';
                ui->view.secondary_action[0] = '\0';
                snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                         i18n_translate(ui->i18n, "edit.steps.caption"));
                if (ui->edit_step_limit != EDIT_STEP_LIMIT_NONE) {
                    snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                             i18n_translate(ui->i18n,
                                 ui->edit_step_limit == EDIT_STEP_LIMIT_FULL
                                     ? "edit.steps.full" : "edit.steps.minimum"));
                }
            }
        }
        if (ui->edit_save_failed) {
            ui->view.save_failed = true;
            snprintf(ui->view.status, sizeof(ui->view.status), "%s",
                     i18n_translate(ui->i18n, "error.storage"));
            snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                     i18n_translate(ui->i18n, "error.storage"));
        }
    } else if (ui->screen == UI_SCREEN_RUNNING) {
        char seconds[16];
        snprintf(seconds, sizeof(seconds), "%lu", (unsigned long)ui->elapsed_seconds);
        snprintf(ui->view.elapsed_number, sizeof(ui->view.elapsed_number), "%s",
                 seconds);
        const char *arguments[] = {seconds};
        ui->view.tone = UI_TONE_BLUE;
        ui->view.action_enabled = true;
        (void)i18n_format(ui->i18n, "run.elapsed", arguments, 1,
                          ui->view.elapsed_value, sizeof(ui->view.elapsed_value));
        snprintf(ui->view.caption, sizeof(ui->view.caption), "%s",
                 i18n_translate(ui->i18n, "run.caption"));
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, "run.action.stop"));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "run.hint"));
    } else if (ui->screen == UI_SCREEN_PREPARING) {
        char step_number[16];
        snprintf(step_number, sizeof(step_number), "%u",
                 (unsigned)status.run_step_index + 1);
        const char *arguments[] = {step_number};
        ui->view.tone = UI_TONE_MINT;
        ui->view.spinner = true;
        ui->view.action_enabled = false;
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 i18n_translate(ui->i18n, "run.preparing.title"));
        (void)i18n_format(ui->i18n, "run.preparing.caption", arguments, 1,
                          ui->view.caption, sizeof(ui->view.caption));
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, "run.preparing.action"));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "run.preparing.hint"));
    } else if (ui->screen == UI_SCREEN_WAITING) {
        char next_number[16];
        snprintf(next_number, sizeof(next_number), "%u",
                 (unsigned)status.run_step_index + 1);
        const char *action_arguments[] = {next_number};
        ui->view.tone = UI_TONE_GREEN;
        ui->view.action_enabled = true;
        (void)i18n_format(ui->i18n, "run.waiting.action", action_arguments, 1,
                          ui->view.action, sizeof(ui->view.action));
        snprintf(ui->view.hint, sizeof(ui->view.hint), "%s",
                 i18n_translate(ui->i18n, "run.waiting.hint"));
    } else if (ui->screen == UI_SCREEN_COMPLETE) {
        ui->view.tone = UI_TONE_BLUE;
        ui->view.action_enabled = true;
        snprintf(ui->view.title, sizeof(ui->view.title), "%s",
                 i18n_translate(ui->i18n, "run.completed"));
        snprintf(ui->view.action, sizeof(ui->view.action), "%s",
                 i18n_translate(ui->i18n, "run.complete.action"));
    }
}

void ui_controller_init(ui_controller_t *ui, actions_t *actions, i18n_t *i18n,
                        settings_store_t *settings, wifi_manager_t *wifi)
{
    memset(ui, 0, sizeof(*ui));
    ui->actions = actions;
    ui->i18n = i18n;
    ui->settings = settings;
    ui->wifi = wifi;
    (void)i18n_set_language(i18n, settings_store_language(settings));
    ui->screen = UI_SCREEN_HOME;
    if (!settings_store_has_paired_grinder(settings) &&
        grinder_device_start_scan(actions->device) == GRINDER_DEVICE_RESULT_OK) {
        ui->screen = UI_SCREEN_BIND;
    }
    ui->previous_phase = actions_status(actions).phase;
    const recipe_selection_t selection = recipe_store_selection(actions->store);
    ui->home_slot = selection.type == RECIPE_SELECTION_FREE
                        ? recipe_store_persistent_count(actions->store)
                        : selection.persistent_index;
    rebuild_view(ui);
}

void ui_controller_tick(ui_controller_t *ui, uint32_t now_ms)
{
    if (ui->wifi->state != WIFI_STATE_CONNECTED) {
        ui->wifi_reprovision_confirmation = false;
    }
    if (ui->screen == UI_SCREEN_BIND && ui->bind_pairing_pending) {
        grinder_snapshot_t snapshot;
        grinder_device_get_snapshot(ui->actions->device, &snapshot);
        if (snapshot.connected) {
            ui->bind_pairing_pending = false;
            grinder_device_stop_scan(ui->actions->device);
            return_home_with_comparison(ui, now_ms);
        }
    }
    update_playback_state(ui, now_ms);
    if (ui->button_down && !ui->long_press_fired &&
        (uint32_t)(now_ms - ui->button_down_since) >= 2000u) {
        ui->long_press_fired = true;
        if (ui->screen == UI_SCREEN_EDIT) {
            if (ui->delete_confirmation || ui->add_confirmation) {
                ui->delete_confirmation = false;
                ui->add_confirmation = false;
            } else {
                save_edit(ui);
            }
        } else if (ui->screen == UI_SCREEN_SETTINGS) {
            return_home_with_comparison(ui, now_ms);
        } else if (ui->screen == UI_SCREEN_BIND) {
            grinder_device_stop_scan(ui->actions->device);
            if (settings_store_has_paired_grinder(ui->settings)) {
                ui->screen = UI_SCREEN_SETTINGS;
            } else {
                return_home_with_comparison(ui, now_ms);
            }
        } else if (ui->screen == UI_SCREEN_WIFI) {
            wifi_manager_cancel_provisioning(ui->wifi);
            ui->wifi_reprovision_confirmation = false;
            ui->screen = UI_SCREEN_SETTINGS;
        } else if (is_settings_subpage(ui->screen)) {
            ui->screen = UI_SCREEN_SETTINGS;
        } else {
            const actions_result_t result = actions_long_press(ui->actions, now_ms);
            if (result == ACTIONS_RESULT_EDIT_REQUESTED) {
                enter_edit(ui);
            }
        }
        update_playback_state(ui, now_ms);
    }
    if (ui->editing_value) {
        if (ui->edit_rotation_paused &&
            (uint32_t)(now_ms - ui->edit_blink_started_at) < 1000u) {
            ui->edit_value_visible = true;
        } else {
            if (ui->edit_rotation_paused) {
                ui->edit_rotation_paused = false;
                ui->edit_blink_started_at += 1000u;
            }
            ui->edit_value_visible =
                (uint32_t)(now_ms - ui->edit_blink_started_at) % 1000u < 500u;
        }
    } else {
        ui->edit_value_visible = false;
    }
    rebuild_view(ui);
}

void ui_controller_rotate(ui_controller_t *ui, int delta,
                          uint32_t occurred_at_ms, uint32_t now_ms)
{
    if (ui->screen == UI_SCREEN_LANGUAGE) {
        int next = ((int)ui->language_draft + delta) % I18N_LANGUAGE_COUNT;
        if (next < 0) {
            next += I18N_LANGUAGE_COUNT;
        }
        ui->language_draft = (i18n_language_t)next;
        rebuild_view(ui);
        return;
    }
    if (ui->screen == UI_SCREEN_SETTINGS) {
        int next = (ui->settings_index + delta) % UI_SETTINGS_ITEM_COUNT;
        if (next < 0) {
            next += UI_SETTINGS_ITEM_COUNT;
        }
        ui->settings_index = next;
        rebuild_view(ui);
        return;
    }
    if (ui->screen == UI_SCREEN_EDIT) {
        if (ui->delete_confirmation || ui->add_confirmation) {
            return;
        }
        ui->edit_step_limit = EDIT_STEP_LIMIT_NONE;
        if (ui->editing_value) {
            ui->edit_value_visible = true;
            ui->edit_rotation_paused = true;
            ui->edit_blink_started_at = now_ms;
            if (delta == 1 || delta == -1) {
                const uint8_t multiplier = rotation_acceleration_multiplier(
                    &ui->rotation_acceleration, delta, occurred_at_ms);
                adjust_edit_metric(ui, delta * multiplier);
            } else {
                adjust_edit_metric(ui, delta);
            }
        } else if (ui->edit_draft.step_count > 1) {
            int next = (ui->edit_step_index + delta) % ui->edit_draft.step_count;
            if (next < 0) {
                next += ui->edit_draft.step_count;
            }
            ui->edit_step_index = (uint8_t)next;
        }
        rebuild_view(ui);
        return;
    }
    if (ui->screen == UI_SCREEN_BIND) {
        grinder_snapshot_t snapshot;
        grinder_device_get_snapshot(ui->actions->device, &snapshot);
        const uint8_t count = grinder_device_scan_count(ui->actions->device);
        if (snapshot.connecting || count == 0) {
            return;
        }
        int next = ((int)ui->scan_index + delta) % count;
        if (next < 0) {
            next += count;
        }
        ui->scan_index = (uint8_t)next;
        rebuild_view(ui);
        return;
    }
    if (ui->screen != UI_SCREEN_HOME) {
        return;
    }
    const actions_status_t status = actions_status(ui->actions);
    if (status.phase == ACTIONS_PHASE_SYNCING || status.recipe_run_active) {
        return;
    }

    const int persistent_count = recipe_store_persistent_count(ui->actions->store);
    const int slot_count = persistent_count + 2;
    int next = (ui->home_slot + delta) % slot_count;
    if (next < 0) {
        next += slot_count;
    }
    if (next == ui->home_slot) {
        return;
    }
    if (next <= persistent_count) {
        const recipe_selection_t selection = next == persistent_count
            ? (recipe_selection_t){.type = RECIPE_SELECTION_FREE}
            : (recipe_selection_t){
                  .type = RECIPE_SELECTION_PERSISTENT,
                  .persistent_index = (uint8_t)next,
              };
        if (actions_select(ui->actions, selection, now_ms) != ACTIONS_RESULT_OK) {
            return;
        }
    }
    ui->home_slot = next;
    rebuild_view(ui);
}

void ui_controller_short_press(ui_controller_t *ui, uint32_t now_ms)
{
    if (ui->screen == UI_SCREEN_HOME && is_home_settings_entry(ui)) {
        ui->screen = UI_SCREEN_SETTINGS;
        ui->settings_index = 0;
        rebuild_view(ui);
        return;
    }
    if (ui->screen == UI_SCREEN_SETTINGS) {
        static const ui_screen_t screens[UI_SETTINGS_ITEM_COUNT] = {
            UI_SCREEN_WIFI, UI_SCREEN_BIND, UI_SCREEN_INFO,
            UI_SCREEN_SAFETY, UI_SCREEN_OTA, UI_SCREEN_LANGUAGE,
        };
        ui->screen = screens[ui->settings_index];
        if (ui->screen == UI_SCREEN_BIND) {
            ui->scan_index = 0;
            ui->bind_pairing_pending = false;
            (void)grinder_device_start_scan(ui->actions->device);
        }
        if (ui->screen == UI_SCREEN_LANGUAGE) {
            ui->language_draft = settings_store_language(ui->settings);
            ui->language_save_failed = false;
        }
        rebuild_view(ui);
        return;
    }
    if (ui->screen == UI_SCREEN_WIFI) {
        if (ui->wifi->state == WIFI_STATE_CONNECTED && !ui->wifi->provisioning_active) {
            if (ui->wifi_reprovision_confirmation) {
                ui->wifi_reprovision_confirmation = false;
                (void)wifi_manager_start_provisioning(ui->wifi, now_ms);
            } else {
                ui->wifi_reprovision_confirmation = true;
            }
        } else if (!ui->wifi->provisioning_active) {
            (void)wifi_manager_start_provisioning(ui->wifi, now_ms);
        }
        rebuild_view(ui);
        return;
    }
    if (ui->screen == UI_SCREEN_BIND) {
        grinder_snapshot_t snapshot;
        grinder_device_get_snapshot(ui->actions->device, &snapshot);
        if (snapshot.connected) {
            (void)actions_disconnect(ui->actions, now_ms);
        } else if (!snapshot.connecting) {
            grinder_scan_result_t selected;
            if (grinder_device_scan_result(ui->actions->device, ui->scan_index,
                                           &selected)) {
                if (actions_pair(ui->actions, ui->scan_index) == ACTIONS_RESULT_OK) {
                    ui->bind_pairing_pending = true;
                }
            } else {
                (void)actions_connect(ui->actions, now_ms);
            }
        }
        rebuild_view(ui);
        return;
    }
    if (ui->screen == UI_SCREEN_INFO || ui->screen == UI_SCREEN_SAFETY) {
        ui->screen = UI_SCREEN_SETTINGS;
        rebuild_view(ui);
        return;
    }
    if (ui->screen == UI_SCREEN_LANGUAGE) {
        const settings_store_result_t result =
            settings_store_set_language(ui->settings, ui->language_draft);
        ui->language_save_failed = result != SETTINGS_STORE_OK;
        if (result == SETTINGS_STORE_OK) {
            (void)i18n_set_language(ui->i18n, ui->language_draft);
        }
        rebuild_view(ui);
        return;
    }
    if (ui->screen == UI_SCREEN_EDIT) {
        if (ui->add_confirmation) {
            if (recipe_add_step(
                    &ui->edit_draft,
                    &ui->edit_draft.steps[ui->edit_step_index],
                    &ui->actions->store->limits)) {
                ui->edit_step_index = ui->edit_draft.step_count - 1;
            }
            ui->add_confirmation = false;
        } else if (ui->delete_confirmation) {
            if (recipe_remove_step(&ui->edit_draft, ui->edit_step_index)) {
                if (ui->edit_step_index >= ui->edit_draft.step_count) {
                    ui->edit_step_index = ui->edit_draft.step_count - 1;
                }
            }
            ui->delete_confirmation = false;
        } else if (ui->edit_metric_index < 4) {
            ui->editing_value = !ui->editing_value;
            rotation_acceleration_reset(&ui->rotation_acceleration);
            ui->edit_rotation_paused = false;
            ui->edit_blink_started_at = now_ms;
            ui->edit_value_visible = ui->editing_value;
        }
        rebuild_view(ui);
        return;
    }
    if (ui->screen != UI_SCREEN_HOME && !is_playback_screen(ui->screen)) {
        return;
    }
    (void)actions_short_press(ui->actions, now_ms);
    update_playback_state(ui, now_ms);
    rebuild_view(ui);
}

void ui_controller_press_down(ui_controller_t *ui, uint32_t now_ms)
{
    if (ui->button_down ||
        actions_status(ui->actions).phase == ACTIONS_PHASE_SYNCING) {
        return;
    }
    ui->button_down = true;
    ui->long_press_fired = false;
    ui->button_down_since = now_ms;
}

void ui_controller_press_up(ui_controller_t *ui, uint32_t now_ms)
{
    if (!ui->button_down) {
        return;
    }
    const bool send_short_press = !ui->long_press_fired;
    ui->button_down = false;
    if (send_short_press) {
        ui_controller_short_press(ui, now_ms);
    }
}

void ui_controller_swipe_metric(ui_controller_t *ui, int direction)
{
    if (ui->screen != UI_SCREEN_EDIT || ui->editing_value ||
        ui->delete_confirmation || ui->add_confirmation) {
        return;
    }
    int next = (ui->edit_metric_index + direction) % 5;
    if (next < 0) {
        next += 5;
    }
    ui->edit_metric_index = (uint8_t)next;
    rebuild_view(ui);
}

void ui_controller_add_step(ui_controller_t *ui)
{
    if (ui->screen != UI_SCREEN_EDIT || ui->edit_metric_index != 4) {
        return;
    }
    if (ui->delete_confirmation || ui->add_confirmation) {
        ui_controller_cancel_delete(ui);
        return;
    }
    if (ui->edit_draft.step_count >= RECIPE_MAX_STEPS) {
        ui->edit_step_limit = EDIT_STEP_LIMIT_FULL;
        rebuild_view(ui);
        return;
    }
    ui->edit_step_limit = EDIT_STEP_LIMIT_NONE;
    ui->add_confirmation = true;
    rebuild_view(ui);
}

void ui_controller_delete_step(ui_controller_t *ui)
{
    if (ui->screen != UI_SCREEN_EDIT || ui->edit_metric_index != 4) {
        return;
    }
    if (ui->delete_confirmation || ui->add_confirmation) {
        ui_controller_cancel_delete(ui);
        return;
    }
    if (ui->edit_draft.step_count <= 1) {
        ui->edit_step_limit = EDIT_STEP_LIMIT_MINIMUM;
        rebuild_view(ui);
        return;
    }
    ui->edit_step_limit = EDIT_STEP_LIMIT_NONE;
    ui->delete_confirmation = true;
    rebuild_view(ui);
}

void ui_controller_cancel_delete(ui_controller_t *ui)
{
    if (!ui->delete_confirmation && !ui->add_confirmation) {
        return;
    }
    ui->delete_confirmation = false;
    ui->add_confirmation = false;
    rebuild_view(ui);
}

const ui_view_data_t *ui_controller_view_data(const ui_controller_t *ui)
{
    return &ui->view;
}
