#include "ui_view.h"

#include "input_mapper.h"
#include "ui_fonts.h"
#include "ui_icons.h"

#include <string.h>

#define UI_SCREEN_SIZE 466
#define UI_SAFE_INSET 68
#define UI_SAFE_SIZE 330
#define UI_ACTION_Y 258
#define UI_ACTION_HEIGHT 44
#define UI_EDIT_BACKGROUND 0x302a1c
#define UI_EDIT_TEXT 0xf5ead2
#define UI_EDIT_MUTED 0xcbbf9f
#define UI_EDIT_ACCENT 0xf2b84b
#define UI_EDIT_SELECTED_TEXT 0x302a1c

static const uint32_t tone_colors[] = {
    0x6b7280, 0xf59e0b, 0x86efac, 0x22c55e, 0x3b82f6, 0xef4444,
};

static lv_color_t color(uint32_t rgb)
{
    return lv_color_hex(rgb);
}

static lv_color_t tone(ui_tone_t value)
{
    if ((unsigned)value >= sizeof(tone_colors) / sizeof(tone_colors[0])) {
        value = UI_TONE_GRAY;
    }
    return color(tone_colors[value]);
}

static lv_obj_t *container(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                           lv_coord_t width, lv_coord_t height)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return object;
}

static lv_obj_t *text(lv_obj_t *parent, const char *value, lv_coord_t x,
                      lv_coord_t y, lv_coord_t width, lv_coord_t height,
                      const lv_font_t *font, lv_color_t text_color,
                      lv_text_align_t alignment, bool wrap)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_clear_flag(label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_size(label, width, height);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, text_color, 0);
    lv_obj_set_style_text_align(label, alignment, 0);
    lv_obj_set_style_text_line_space(label, 2, 0);
    lv_label_set_long_mode(label, wrap ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_DOT);
    lv_label_set_text(label, value);
    return label;
}

static lv_obj_t *icon(lv_obj_t *parent, const lv_img_dsc_t *source,
                      lv_coord_t x, lv_coord_t y, lv_color_t icon_color)
{
    lv_obj_t *image = lv_img_create(parent);
    lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    lv_img_set_src(image, source);
    lv_obj_set_pos(image, x, y);
    lv_obj_set_style_img_recolor(image, icon_color, 0);
    lv_obj_set_style_img_recolor_opa(image, LV_OPA_COVER, 0);
    return image;
}

static void line(lv_obj_t *parent, lv_coord_t y)
{
    lv_obj_t *object = container(parent, 0, y, UI_SAFE_SIZE, 1);
    lv_obj_set_style_bg_color(object, color(0x25292f), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
}

static void number_unit_readout(lv_obj_t *parent, lv_coord_t y,
                                lv_coord_t height, const lv_font_t *number_font,
                                const lv_font_t *unit_font, const char *number,
                                const char *unit, lv_color_t text_color,
                                lv_obj_t **number_label, lv_obj_t **unit_label)
{
    lv_obj_t *row = container(parent, 0, y, UI_SAFE_SIZE, height);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 7, 0);
    *number_label = lv_label_create(row);
    lv_obj_clear_flag(*number_label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_font(*number_label, number_font, 0);
    lv_obj_set_style_text_color(*number_label, text_color, 0);
    lv_label_set_text(*number_label, number);
    *unit_label = lv_label_create(row);
    lv_obj_clear_flag(*unit_label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_font(*unit_label, unit_font, 0);
    lv_obj_set_style_text_color(*unit_label, text_color, 0);
    lv_label_set_text(*unit_label, unit);
}

static void recipe_header(lv_obj_t *safe, const ui_view_data_t *data)
{
    text(safe, data->recipe_name, 0, 0, UI_SAFE_SIZE, 30, &ui_font_cjk_20,
         color(0xa5adba), LV_TEXT_ALIGN_CENTER, false);
    if (data->step_position[0] != '\0') {
        text(safe, data->step_position, 0, 29, UI_SAFE_SIZE, 21,
             &ui_font_mono_14, color(0x9aa3af), LV_TEXT_ALIGN_CENTER, false);
    }
}

static void send_input(ui_view_t *view, app_input_type_t type, int value)
{
    if (view->input_callback != NULL) {
        const app_input_t input = {.type = type, .value = value};
        view->input_callback(&input, view->input_context);
    }
}

static void action_event(lv_event_t *event)
{
    const ui_view_event_binding_t *binding = lv_event_get_user_data(event);
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        send_input(binding->view, binding->type, 0);
    }
}

static lv_obj_t *action_button(ui_view_t *view, lv_obj_t *safe,
                               const ui_view_data_t *data, bool secondary)
{
    ui_view_event_binding_t *binding = secondary ? &view->secondary_binding
                                                 : &view->primary_binding;
    binding->view = view;
    binding->type = APP_INPUT_ACTION;
    if (secondary) {
        binding->type = data->add_confirmation || data->delete_confirmation
                            ? APP_INPUT_CANCEL_DELETE : APP_INPUT_DELETE_STEP;
    }
    const bool enabled = secondary ? data->secondary_action_enabled
                                   : data->action_enabled;
    const bool edit_screen = data->screen == UI_SCREEN_EDIT;
    const char *label = secondary ? data->secondary_action : data->action;
    const lv_coord_t y = secondary ? 215 : UI_ACTION_Y;
    const lv_coord_t height = secondary ? 34 : UI_ACTION_HEIGHT;
    lv_obj_t *button = container(safe, 0, y, UI_SAFE_SIZE, height);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(button, secondary ? 17 : 23, 0);
    lv_obj_set_style_bg_color(button, secondary
        ? color(edit_screen ? UI_EDIT_BACKGROUND : 0x0c1220) : tone(data->tone), 0);
    lv_obj_set_style_bg_opa(button, enabled ? LV_OPA_COVER : 158, 0);
    if (secondary) {
        lv_obj_set_style_border_width(button, 1, 0);
        lv_obj_set_style_border_color(button,
            edit_screen ? color(UI_EDIT_ACCENT) : tone(data->tone), 0);
    }
    if (!enabled) {
        lv_obj_add_state(button, LV_STATE_DISABLED);
    }
    lv_color_t label_color = secondary || data->tone == UI_TONE_GRAY
                                 ? color(0xffffff) : color(0x050810);
    if (secondary) {
        label_color = edit_screen ? color(UI_EDIT_ACCENT) : tone(data->tone);
    }
    text(button, label, 10, secondary ? 7 : 11, UI_SAFE_SIZE - 20,
         secondary ? 20 : 24, &ui_font_cjk_15_medium, label_color,
         LV_TEXT_ALIGN_CENTER, false);
    lv_obj_add_event_cb(button, action_event, LV_EVENT_CLICKED, binding);
    return button;
}

static void common_controls(ui_view_t *view, lv_obj_t *safe,
                            const ui_view_data_t *data)
{
    if (data->action[0] != '\0') {
        action_button(view, safe, data, false);
    }
    if (data->secondary_action[0] != '\0') {
        action_button(view, safe, data, true);
    }
    text(safe, data->hint, 0, 307, UI_SAFE_SIZE, 23, &ui_font_cjk_12,
         data->screen == UI_SCREEN_EDIT ? color(UI_EDIT_MUTED) : color(0x858e9b),
         LV_TEXT_ALIGN_CENTER, true);
}

static void root_event(lv_event_t *event)
{
    ui_view_t *view = lv_event_get_user_data(event);
    lv_indev_t *indev = lv_indev_get_act();
    if (indev == NULL) {
        return;
    }
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        view->tracking_press = true;
        view->press_x = point.x;
        view->press_y = point.y;
        break;
    case LV_EVENT_RELEASED: {
        const lv_coord_t delta_x = point.x - view->press_x;
        const lv_coord_t delta_y = point.y - view->press_y;
        const bool tracking = view->tracking_press;
        view->tracking_press = false;
        app_input_t input;
        const bool confirmation = view->previous.add_confirmation ||
                                  view->previous.delete_confirmation;
        if (tracking && view->previous.screen == UI_SCREEN_EDIT &&
            !view->previous.editing_value &&
            input_mapper_swipe(delta_x, delta_y, &input) &&
            ((input.type == APP_INPUT_SWIPE && !confirmation) ||
             (input.type != APP_INPUT_SWIPE && view->previous.metric_index == 4))) {
            send_input(view, input.type, input.value);
        }
        break;
    }
    default:
        break;
    }
}

static void build_shell(ui_view_t *view, const ui_view_data_t *data,
                        lv_obj_t **safe_out)
{
    lv_obj_t *screen = lv_scr_act();
    const lv_color_t background = color(
        data->screen == UI_SCREEN_EDIT ? UI_EDIT_BACKGROUND : 0x000000);
    lv_obj_clean(screen);
    lv_obj_set_style_bg_color(screen, background, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    view->spinner = NULL;
    view->pulse = NULL;
    view->elapsed_number = NULL;
    view->elapsed_unit = NULL;
    view->edit_number = NULL;
    view->connection_text = NULL;
    view->tracking_press = false;

    view->root = container(screen, 3, 0, UI_SCREEN_SIZE, UI_SCREEN_SIZE);
    lv_obj_set_style_radius(view->root, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(view->root, true, 0);
    lv_obj_set_style_bg_color(view->root, background, 0);
    lv_obj_set_style_bg_opa(view->root, LV_OPA_COVER, 0);
    lv_obj_add_flag(view->root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(view->root, root_event, LV_EVENT_PRESSED, view);
    lv_obj_add_event_cb(view->root, root_event, LV_EVENT_RELEASED, view);

    lv_obj_t *outer = container(view->root, 3, 3, UI_SCREEN_SIZE - 6,
                                UI_SCREEN_SIZE - 6);
    lv_obj_set_style_radius(outer, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(outer, 3, 0);
    lv_obj_set_style_border_color(outer, tone(data->tone), 0);

    lv_obj_t *inner = container(view->root, 9, 9, UI_SCREEN_SIZE - 18,
                                UI_SCREEN_SIZE - 18);
    lv_obj_set_style_radius(inner, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(inner, 1, 0);
    lv_obj_set_style_border_color(inner, tone(data->tone), 0);
    lv_obj_set_style_border_opa(inner, 71, 0);

    *safe_out = container(view->root, UI_SAFE_INSET, UI_SAFE_INSET,
                          UI_SAFE_SIZE, UI_SAFE_SIZE);
    lv_obj_t *connection = container(view->root, 168, 399, 130, 25);
    view->connection_icon = icon(connection,
        data->grinder_connected ? &ui_icon_bluetooth_15 : &ui_icon_bluetooth_off_15,
        57, 5, data->grinder_connected ? color(0x3b82f6) : color(0xef4444));
}

static void build_home(ui_view_t *view, lv_obj_t *safe,
                       const ui_view_data_t *data)
{
    if (data->home_settings_entry) {
        text(safe, data->status, 0, 0, UI_SAFE_SIZE, 30, &ui_font_cjk_18,
             color(0xa5adba), LV_TEXT_ALIGN_CENTER, false);
        icon(safe, &ui_icon_settings_54, 138, 63, color(0xc4cbd5));
        text(safe, data->title, 0, 128, UI_SAFE_SIZE, 55,
             &ui_font_cjk_42_medium, color(0xc4cbd5), LV_TEXT_ALIGN_CENTER, false);
        text(safe, data->caption, 0, 188, UI_SAFE_SIZE, 24, &ui_font_cjk_15,
             color(0x8e97a4), LV_TEXT_ALIGN_CENTER, false);
    } else if (data->spinner) {
        recipe_header(safe, data);
        view->spinner = icon(safe, &ui_icon_loader_circle_35, 148, 59,
                             tone(data->tone));
        text(safe, data->title, 0, 105, UI_SAFE_SIZE, 39,
             &ui_font_cjk_26_medium, color(0xffffff), LV_TEXT_ALIGN_CENTER, false);
        text(safe, data->caption, 0, 147, UI_SAFE_SIZE, 24, &ui_font_cjk_14,
             color(0x98a3b2), LV_TEXT_ALIGN_CENTER, false);
        for (uint8_t i = 0; i < data->sync_stage_count; ++i) {
            const lv_coord_t x = (lv_coord_t)(i * 110);
            lv_color_t stage_color = color(0x697586);
            if (i < data->sync_stage) {
                stage_color = color(0x22c55e);
            } else if (i == data->sync_stage) {
                stage_color = tone(data->tone);
            }
            if (i < data->sync_stage) {
                icon(safe, &ui_icon_check_10, x + 5, 207, stage_color);
            }
            text(safe, data->sync_stage_labels[i], x + 18, 202, 88, 20,
                 &ui_font_cjk_12, stage_color, LV_TEXT_ALIGN_CENTER, false);
        }
    } else if (data->title[0] != '\0') {
        recipe_header(safe, data);
        icon(safe, &ui_icon_circle_alert_48, 141, 56, color(0xef4444));
        text(safe, data->title, 0, 111, UI_SAFE_SIZE, 46,
             &ui_font_cjk_33_medium, color(0xffffff), LV_TEXT_ALIGN_CENTER, false);
        text(safe, data->caption, 15, 159, UI_SAFE_SIZE - 30, 62,
             &ui_font_cjk_15, color(0xc1c6ce), LV_TEXT_ALIGN_CENTER, true);
    } else {
        recipe_header(safe, data);
        text(safe, data->metric_label, 0, 48, UI_SAFE_SIZE, 19,
             &ui_font_cjk_15, color(0x8f97a4), LV_TEXT_ALIGN_CENTER, false);
        text(safe, data->home_readout_value, 0, 65, UI_SAFE_SIZE, 101,
             &ui_font_mono_89,
             data->home_readout_pending ? color(0x6b7280) : color(0xffffff),
             LV_TEXT_ALIGN_CENTER, false);
        text(safe, data->parameter_text, 0, 169, UI_SAFE_SIZE, 20,
             &ui_font_cjk_14, color(0xa3abb7), LV_TEXT_ALIGN_CENTER, false);
        text(safe, data->caption, 0, 192, UI_SAFE_SIZE, 48,
             &ui_font_cjk_14, tone(data->tone), LV_TEXT_ALIGN_CENTER, true);
    }
    common_controls(view, safe, data);
}

static void build_running(ui_view_t *view, lv_obj_t *safe,
                          const ui_view_data_t *data)
{
    recipe_header(safe, data);
    text(safe, data->step_ordinal, 0, 48, UI_SAFE_SIZE, 25, &ui_font_cjk_18,
         color(0xb5c6dd), LV_TEXT_ALIGN_CENTER, false);
    number_unit_readout(safe, 67, 94, &ui_font_mono_77,
                        &ui_font_cjk_15_medium, data->elapsed_number,
                        data->elapsed_unit, color(0xffffff),
                        &view->elapsed_number, &view->elapsed_unit);
    text(safe, data->caption, 0, 165, UI_SAFE_SIZE, 23, &ui_font_cjk_14,
         color(0x3b82f6), LV_TEXT_ALIGN_CENTER, false);
    text(safe, data->parameter_text, 0, 193, UI_SAFE_SIZE, 20,
         &ui_font_cjk_14, color(0xa3abb7), LV_TEXT_ALIGN_CENTER, false);
    common_controls(view, safe, data);
}

static void build_preparing(ui_view_t *view, lv_obj_t *safe,
                            const ui_view_data_t *data)
{
    recipe_header(safe, data);
    text(safe, data->step_ordinal, 0, 48, UI_SAFE_SIZE, 25, &ui_font_cjk_18,
         color(0xb5c6dd), LV_TEXT_ALIGN_CENTER, false);
    view->spinner = icon(safe, &ui_icon_loader_circle_36, 147, 78,
                         tone(data->tone));
    text(safe, data->title, 0, 119, UI_SAFE_SIZE, 62,
         &ui_font_cjk_26_medium, color(0xffffff), LV_TEXT_ALIGN_CENTER, true);
    text(safe, data->caption, 0, 184, UI_SAFE_SIZE, 25, &ui_font_cjk_14,
         color(0x98a3b2), LV_TEXT_ALIGN_CENTER, false);
    text(safe, data->parameter_text, 0, 209, UI_SAFE_SIZE, 20,
         &ui_font_cjk_14, color(0xa3abb7), LV_TEXT_ALIGN_CENTER, false);
    common_controls(view, safe, data);
}

static void build_waiting(ui_view_t *view, lv_obj_t *safe,
                          const ui_view_data_t *data)
{
    recipe_header(safe, data);
    text(safe, data->step_ordinal, 0, 48, UI_SAFE_SIZE, 26, &ui_font_cjk_18,
         color(0x22c55e), LV_TEXT_ALIGN_CENTER, false);
    text(safe, data->grind_value, 0, 76, UI_SAFE_SIZE, 74, &ui_font_mono_61,
         color(0xffffff), LV_TEXT_ALIGN_CENTER, false);
    text(safe, data->metric_label, 0, 150, UI_SAFE_SIZE, 22, &ui_font_cjk_14,
         color(0x7f8997), LV_TEXT_ALIGN_CENTER, false);
    text(safe, data->parameter_text, 0, 183, UI_SAFE_SIZE, 20,
         &ui_font_cjk_14, color(0xa3abb7), LV_TEXT_ALIGN_CENTER, false);
    common_controls(view, safe, data);
}

static void build_complete(ui_view_t *view, lv_obj_t *safe,
                           const ui_view_data_t *data)
{
    recipe_header(safe, data);
    icon(safe, &ui_icon_check_24, 153, 47, tone(data->tone));
    text(safe, data->title, 0, 74, UI_SAFE_SIZE, 41,
         &ui_font_cjk_30_medium, color(0xffffff), LV_TEXT_ALIGN_CENTER, false);
    common_controls(view, safe, data);
}

static void build_edit(ui_view_t *view, lv_obj_t *safe,
                       const ui_view_data_t *data)
{
    const bool steps_page = data->metric_index == 4;
    text(safe, data->title, 0, 0, UI_SAFE_SIZE, 30, &ui_font_cjk_18,
         color(UI_EDIT_TEXT), LV_TEXT_ALIGN_CENTER, false);
    if (data->add_confirmation || data->delete_confirmation) {
        text(safe, data->caption, 0, 82, UI_SAFE_SIZE, 62,
             &ui_font_cjk_33_medium, color(UI_EDIT_TEXT), LV_TEXT_ALIGN_CENTER,
             false);
        common_controls(view, safe, data);
        return;
    }
    if (data->step_tab_count > 0) {
        const lv_coord_t width = UI_SAFE_SIZE / data->step_tab_count;
        for (uint8_t i = 0; i < data->step_tab_count; ++i) {
            const lv_coord_t x = i * width + (width - 32) / 2;
            lv_obj_t *tab = container(safe, x, 30, 32, 32);
            lv_obj_set_style_radius(tab, LV_RADIUS_CIRCLE, 0);
            if (i == data->step_index) {
                lv_obj_set_style_bg_color(tab, color(UI_EDIT_ACCENT), 0);
                lv_obj_set_style_bg_opa(tab, LV_OPA_COVER, 0);
                lv_obj_set_style_border_width(tab, 2, 0);
                lv_obj_set_style_border_color(tab, color(UI_EDIT_ACCENT), 0);
            }
            lv_obj_t *step_label = text(
                tab, data->step_tab_labels[i], 0, 0, 32, 25,
                &ui_font_cjk_18,
                i == data->step_index ? color(UI_EDIT_SELECTED_TEXT)
                                      : color(UI_EDIT_MUTED),
                LV_TEXT_ALIGN_CENTER, false);
            lv_obj_center(step_label);
        }
    }
    text(safe, data->metric_label, 0, 66, UI_SAFE_SIZE, 25,
         &ui_font_cjk_18, color(UI_EDIT_MUTED), LV_TEXT_ALIGN_CENTER, false);
    if (!steps_page) {
        const char *value = data->editing_value && !data->edit_value_visible
                                ? "" : data->metric_value;
        lv_obj_t *unit_label;
        number_unit_readout(safe, 88, 91, &ui_font_mono_79,
                            &ui_font_cjk_20, value, data->metric_unit,
                            data->editing_value ? color(UI_EDIT_ACCENT)
                                                : color(UI_EDIT_TEXT),
                            &view->edit_number, &unit_label);
    }
    text(safe, data->caption, 0, steps_page ? 126 : 179, UI_SAFE_SIZE,
         steps_page ? 52 : 26,
         steps_page ? &ui_font_cjk_15 : &ui_font_cjk_14,
         data->save_failed ? color(0xef4444) : color(UI_EDIT_ACCENT),
         LV_TEXT_ALIGN_CENTER, steps_page);
    const lv_coord_t tabs_y = steps_page ? 196 : 207;
    const lv_coord_t tab_width = UI_SAFE_SIZE / data->metric_tab_count;
    for (uint8_t i = 0; i < data->metric_tab_count; ++i) {
        lv_obj_t *dot = container(safe, i * tab_width + 4, tabs_y + 7, 5, 5);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, i == data->metric_index
                                      ? color(UI_EDIT_ACCENT) : color(0xa39a88), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        text(safe, data->metric_tabs[i], i * tab_width + 12, tabs_y,
             tab_width - 13, 22, &ui_font_cjk_12,
             i == data->metric_index ? color(UI_EDIT_TEXT) : color(UI_EDIT_MUTED),
             LV_TEXT_ALIGN_LEFT, false);
    }
    common_controls(view, safe, data);
}

static void build_settings(ui_view_t *view, lv_obj_t *safe,
                           const ui_view_data_t *data)
{
    text(safe, data->title, 0, 0, UI_SAFE_SIZE, 28, &ui_font_cjk_18,
         color(0xe0e4e9), LV_TEXT_ALIGN_CENTER, false);
    text(safe, data->step_position, 0, 28, UI_SAFE_SIZE, 22, &ui_font_mono_13,
         color(0x858e9b), LV_TEXT_ALIGN_CENTER, false);
    for (uint8_t i = 0; i < data->settings_count; ++i) {
        const lv_coord_t y = (lv_coord_t)(52 + i * 34);
        lv_obj_t *row = container(safe, 0, y, UI_SAFE_SIZE, 33);
        if (i == data->settings_index) {
            lv_obj_set_style_radius(row, 5, 0);
            lv_obj_set_style_bg_color(row, color(0x191d23), 0);
            lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        }
        line(safe, y + 32);
        text(row, data->settings_items[i], 9, 7, 284, 22, &ui_font_cjk_15,
             i == data->settings_index ? color(0xffffff) : color(0x858e9a),
             LV_TEXT_ALIGN_LEFT, false);
        if (i == data->settings_index) {
            icon(row, &ui_icon_chevron_right_14, 308, 9, color(0x6b7280));
        }
    }
    common_controls(view, safe, data);
}

static const lv_img_dsc_t *subpage_icon(ui_screen_t screen)
{
    switch (screen) {
    case UI_SCREEN_WIFI:
        return &ui_icon_wifi_28;
    case UI_SCREEN_BIND:
        return &ui_icon_bluetooth_28;
    case UI_SCREEN_INFO:
        return &ui_icon_gauge_28;
    case UI_SCREEN_SAFETY:
        return &ui_icon_shield_alert_28;
    default:
        return &ui_icon_rotate_ccw_28;
    }
}

static void wifi_status(ui_view_t *view, lv_obj_t *safe,
                        const ui_view_data_t *data, bool ready)
{
    const bool confirmation = data->detail_count == 0 && data->caption[0] == '\0' &&
                              data->action[0] != '\0';
    const lv_coord_t y = confirmation ? 164 : (ready ? 278 : 228);
    const lv_coord_t height = confirmation ? 48 : 24;
    const lv_font_t *font = confirmation ? &ui_font_cjk_30_medium : &ui_font_cjk_14;
    lv_obj_t *row = container(safe, 0, y, UI_SAFE_SIZE, height);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 7, 0);
    view->pulse = container(row, 0, 0, 6, 6);
    lv_obj_set_style_radius(view->pulse, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(view->pulse, tone(data->tone), 0);
    lv_obj_set_style_bg_opa(view->pulse, LV_OPA_COVER, 0);
    lv_obj_t *label = lv_label_create(row);
    lv_obj_clear_flag(label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, tone(data->tone), 0);
    lv_label_set_text(label, data->status);
}

static void build_subpage(ui_view_t *view, lv_obj_t *safe,
                          const ui_view_data_t *data)
{
    const lv_img_dsc_t *source = subpage_icon(data->screen);
    const lv_coord_t icon_x = (UI_SAFE_SIZE - source->header.w) / 2;
    icon(safe, source, icon_x, 17,
         data->screen == UI_SCREEN_SAFETY ? color(0xf59e0b) : color(0x3b82f6));
    text(safe, data->title, 0, 50, UI_SAFE_SIZE, 42,
         &ui_font_cjk_26_medium, color(0xffffff), LV_TEXT_ALIGN_CENTER, false);
    text(safe, data->subtitle, 0, 94, UI_SAFE_SIZE, 24, &ui_font_cjk_14,
         color(0x8d97a4), LV_TEXT_ALIGN_CENTER, false);
    if (data->screen == UI_SCREEN_WIFI) {
        line(safe, 119);
        if (data->detail_count == 0 && data->caption[0] != '\0') {
            text(safe, data->caption, 0, 124, UI_SAFE_SIZE, 128,
                 &ui_font_cjk_18, color(0xd6d9df), LV_TEXT_ALIGN_CENTER, true);
        }
        const bool ready = data->detail_count == UI_DETAIL_COUNT_MAX;
        for (uint8_t i = 0; i < data->detail_count; ++i) {
            if (ready) {
                static const lv_coord_t label_y[] = {120, 166, 222};
                static const lv_coord_t value_y[] = {134, 184, 240};
                static const lv_coord_t value_height[] = {33, 42, 33};
                static const lv_font_t *const value_fonts[] = {
                    &ui_font_cjk_20,
                    &ui_font_cjk_26_medium,
                    &ui_font_cjk_20,
                };
                text(safe, data->detail_labels[i], 0, label_y[i], UI_SAFE_SIZE,
                     30, &ui_font_cjk_18, color(0x858f9c),
                     LV_TEXT_ALIGN_CENTER, false);
                text(safe, data->detail_values[i], 0, value_y[i], UI_SAFE_SIZE,
                     value_height[i], value_fonts[i], color(0xe0e4ea),
                     LV_TEXT_ALIGN_CENTER, false);
            } else {
                const lv_coord_t y = (lv_coord_t)(122 + i * 49);
                text(safe, data->detail_labels[i], 0, y, UI_SAFE_SIZE,
                     22, &ui_font_cjk_12, color(0x858f9c),
                     LV_TEXT_ALIGN_CENTER, false);
                text(safe, data->detail_values[i], 0, y + 22,
                     UI_SAFE_SIZE, 25, &ui_font_mono_16,
                     color(0xe0e4ea), LV_TEXT_ALIGN_CENTER, false);
            }
        }
        if (data->detail_count > 0 &&
            data->detail_count != UI_DETAIL_COUNT_MAX) {
            line(safe, 224);
        }
        if (data->status[0] != '\0') {
            wifi_status(view, safe, data, ready);
        }
    } else if (data->screen == UI_SCREEN_SAFETY) {
        text(safe, data->caption, 8, 124, UI_SAFE_SIZE - 16, 99,
             &ui_font_cjk_18, color(0xd6d9df), LV_TEXT_ALIGN_CENTER, true);
    } else if (data->screen == UI_SCREEN_OTA) {
        icon(safe, &ui_icon_check_22, 154, 121, color(0x22c55e));
        text(safe, data->status, 0, 149, UI_SAFE_SIZE, 30,
             &ui_font_cjk_20, color(0xffffff), LV_TEXT_ALIGN_CENTER, false);
        text(safe, data->caption, 0, 183, UI_SAFE_SIZE, 22,
             &ui_font_cjk_14, color(0x838e9b), LV_TEXT_ALIGN_CENTER, false);
    } else {
        line(safe, 120);
        for (uint8_t i = 0; i < data->detail_count; ++i) {
            const lv_coord_t y = (lv_coord_t)(128 + i * 29);
            text(safe, data->detail_labels[i], 8, y, 125, 23,
                 &ui_font_cjk_14, color(0x7e8998), LV_TEXT_ALIGN_LEFT, false);
            text(safe, data->detail_values[i], 136, y, 186, 23,
                 &ui_font_cjk_14, color(0xd4dae2), LV_TEXT_ALIGN_RIGHT, false);
        }
        line(safe, 128 + data->detail_count * 29);
    }
    common_controls(view, safe, data);
}

static void build_language(ui_view_t *view, lv_obj_t *safe,
                           const ui_view_data_t *data)
{
    text(safe, data->title, 0, 22, UI_SAFE_SIZE, 43,
         &ui_font_cjk_26_medium, color(0xffffff), LV_TEXT_ALIGN_CENTER, false);
    for (uint8_t i = 0; i < data->language_count; ++i) {
        lv_obj_t *row = container(safe, 0, 79 + i * 55, UI_SAFE_SIZE, 45);
        lv_obj_set_style_radius(row, 12, 0);
        if (i == data->language_index) {
            lv_obj_set_style_bg_color(row, color(0x191d23), 0);
            lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(row, 1, 0);
            lv_obj_set_style_border_color(row, color(0x6b7280), 0);
        }
        text(row, data->language_options[i], 16, 10, 260, 27,
             &ui_font_cjk_18, i == data->language_index
                                ? color(0xffffff) : color(0x858e9a),
             LV_TEXT_ALIGN_LEFT, false);
        if (i == data->language_index) {
            icon(row, &ui_icon_check_15, 300, 15, color(0xffffff));
        }
    }
    if (data->save_failed) {
        text(safe, data->caption, 0, 194, UI_SAFE_SIZE, 23, &ui_font_cjk_14,
             color(0xef4444), LV_TEXT_ALIGN_CENTER, false);
    }
    common_controls(view, safe, data);
}

static void build_page(ui_view_t *view, const ui_view_data_t *data)
{
    lv_obj_t *safe;
    build_shell(view, data, &safe);
    switch (data->screen) {
    case UI_SCREEN_HOME:
        build_home(view, safe, data);
        break;
    case UI_SCREEN_RUNNING:
        build_running(view, safe, data);
        break;
    case UI_SCREEN_PREPARING:
        build_preparing(view, safe, data);
        break;
    case UI_SCREEN_WAITING:
        build_waiting(view, safe, data);
        break;
    case UI_SCREEN_COMPLETE:
        build_complete(view, safe, data);
        break;
    case UI_SCREEN_EDIT:
        build_edit(view, safe, data);
        break;
    case UI_SCREEN_SETTINGS:
        build_settings(view, safe, data);
        break;
    case UI_SCREEN_LANGUAGE:
        build_language(view, safe, data);
        break;
    default:
        build_subpage(view, safe, data);
        break;
    }
}

void ui_view_init(ui_view_t *view, ui_view_input_callback_t callback,
                  void *context)
{
    memset(view, 0, sizeof(*view));
    view->input_callback = callback;
    view->input_context = context;
}

void ui_view_render(ui_view_t *view, const ui_view_data_t *data,
                    uint32_t now_ms)
{
    if (data == NULL) {
        return;
    }
    memcpy(&view->stable, data, sizeof(view->stable));
    memset(view->stable.elapsed_number, 0, sizeof(view->stable.elapsed_number));
    memset(view->stable.elapsed_unit, 0, sizeof(view->stable.elapsed_unit));
    memset(view->stable.elapsed_value, 0, sizeof(view->stable.elapsed_value));
    memset(view->stable.metric_value, 0, sizeof(view->stable.metric_value));
    view->stable.edit_value_visible = false;
    if (data->screen == UI_SCREEN_EDIT) {
        memset(view->stable.grind_value, 0, sizeof(view->stable.grind_value));
        memset(view->stable.motor_value, 0, sizeof(view->stable.motor_value));
        memset(view->stable.feed_value, 0, sizeof(view->stable.feed_value));
        view->stable.has_reference_dose = false;
        memset(view->stable.reference_dose_value, 0,
               sizeof(view->stable.reference_dose_value));
        memset(view->stable.parameter_text, 0, sizeof(view->stable.parameter_text));
    }
    if (!view->has_previous ||
        memcmp(&view->stable, &view->previous, sizeof(view->stable)) != 0) {
        view->previous = view->stable;
        view->has_previous = true;
        build_page(view, data);
    }
    if (view->edit_number != NULL) {
        const char *value = data->editing_value && !data->edit_value_visible
                                ? "" : data->metric_value;
        if (strcmp(lv_label_get_text(view->edit_number), value) != 0) {
            lv_label_set_text(view->edit_number, value);
        }
    }
    if (view->elapsed_number != NULL &&
        strcmp(lv_label_get_text(view->elapsed_number), data->elapsed_number) != 0) {
        lv_label_set_text(view->elapsed_number, data->elapsed_number);
    }
    if (view->elapsed_unit != NULL &&
        strcmp(lv_label_get_text(view->elapsed_unit), data->elapsed_unit) != 0) {
        lv_label_set_text(view->elapsed_unit, data->elapsed_unit);
    }
    if (view->spinner != NULL) {
        lv_img_set_angle(view->spinner, (int16_t)((now_ms % 1200u) * 3u));
    }
    if (view->pulse != NULL) {
        const uint32_t phase = now_ms % 1500u;
        const uint8_t opacity = phase < 750u
                                    ? (uint8_t)(255u - phase * 179u / 750u)
                                    : (uint8_t)(76u + (phase - 750u) * 179u / 750u);
        lv_obj_set_style_opa(view->pulse, opacity, 0);
    }
}
