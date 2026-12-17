#ifndef UI_VIEW_H
#define UI_VIEW_H

#include "app_runtime.h"
#include "lvgl.h"

#include <stdbool.h>
#include <stdint.h>

typedef void (*ui_view_input_callback_t)(const app_input_t *input, void *context);

typedef struct ui_view ui_view_t;

typedef struct {
    ui_view_t *view;
    app_input_type_t type;
} ui_view_event_binding_t;

struct ui_view {
    ui_view_input_callback_t input_callback;
    void *input_context;
    ui_view_event_binding_t primary_binding;
    ui_view_event_binding_t secondary_binding;
    ui_view_data_t previous;
    ui_view_data_t stable;
    bool has_previous;
    lv_obj_t *root;
    lv_obj_t *spinner;
    lv_obj_t *pulse;
    lv_obj_t *elapsed_number;
    lv_obj_t *elapsed_unit;
    lv_obj_t *edit_number;
    lv_obj_t *connection_text;
    lv_obj_t *connection_icon;
    lv_coord_t press_x;
    lv_coord_t press_y;
    bool tracking_press;
};

void ui_view_init(ui_view_t *view, ui_view_input_callback_t callback,
                  void *context);
void ui_view_render(ui_view_t *view, const ui_view_data_t *data,
                    uint32_t now_ms);

#endif
