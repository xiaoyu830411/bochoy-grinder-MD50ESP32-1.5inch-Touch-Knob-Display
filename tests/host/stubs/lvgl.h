#ifndef TESTS_HOST_STUBS_LVGL_H
#define TESTS_HOST_STUBS_LVGL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef int16_t lv_coord_t;
typedef uint32_t lv_color_t;
typedef int lv_text_align_t;
typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_indev_t lv_indev_t;

typedef struct {
    int code;
    void *user_data;
} lv_event_t;

typedef struct {
    lv_coord_t x;
    lv_coord_t y;
} lv_point_t;

typedef struct {
    struct {
        uint16_t w;
        uint16_t h;
    } header;
} lv_img_dsc_t;

struct _lv_font_t;

typedef struct {
    const struct _lv_font_t *resolved_font;
    uint16_t adv_w;
    uint16_t box_w;
    uint16_t box_h;
    int16_t ofs_x;
    int16_t ofs_y;
    uint8_t bpp: 4;
    uint8_t is_placeholder: 1;
} lv_font_glyph_dsc_t;

typedef struct _lv_font_t {
    bool (*get_glyph_dsc)(const struct _lv_font_t *, lv_font_glyph_dsc_t *,
                          uint32_t letter, uint32_t letter_next);
    const uint8_t *(*get_glyph_bitmap)(const struct _lv_font_t *, uint32_t);
    lv_coord_t line_height;
    lv_coord_t base_line;
    uint8_t subpx: 2;
    int8_t underline_position;
    int8_t underline_thickness;
    const void *dsc;
    const struct _lv_font_t *fallback;
} lv_font_t;

#define LV_FONT_DECLARE(name) extern const lv_font_t name
#define LV_IMG_DECLARE(name) extern const lv_img_dsc_t name

#define LV_OBJ_FLAG_SCROLLABLE 0x01
#define LV_OBJ_FLAG_CLICKABLE 0x02
#define LV_STATE_DISABLED 0x01
#define LV_EVENT_CLICKED 1
#define LV_EVENT_PRESSED 2
#define LV_EVENT_RELEASED 3
#define LV_OPA_COVER 255
#define LV_RADIUS_CIRCLE 0x7fff
#define LV_FLEX_FLOW_ROW 1
#define LV_FLEX_ALIGN_CENTER 1
#define LV_FLEX_ALIGN_END 2
#define LV_TEXT_ALIGN_CENTER 1
#define LV_TEXT_ALIGN_LEFT 2
#define LV_TEXT_ALIGN_RIGHT 3
#define LV_LABEL_LONG_WRAP 1
#define LV_LABEL_LONG_DOT 2

lv_color_t lv_color_hex(uint32_t rgb);
lv_obj_t *lv_scr_act(void);
lv_obj_t *lv_obj_create(lv_obj_t *parent);
lv_obj_t *lv_label_create(lv_obj_t *parent);
lv_obj_t *lv_img_create(lv_obj_t *parent);
void lv_obj_clean(lv_obj_t *object);
void lv_obj_remove_style_all(lv_obj_t *object);
void lv_obj_set_pos(lv_obj_t *object, lv_coord_t x, lv_coord_t y);
void lv_obj_set_size(lv_obj_t *object, lv_coord_t width, lv_coord_t height);
void lv_obj_clear_flag(lv_obj_t *object, int flags);
void lv_obj_add_flag(lv_obj_t *object, int flags);
void lv_obj_add_state(lv_obj_t *object, int state);
void lv_obj_center(lv_obj_t *object);
void lv_obj_set_flex_flow(lv_obj_t *object, int flow);
void lv_obj_set_flex_align(lv_obj_t *object, int main_align, int cross_align,
                           int track_align);
void lv_obj_add_event_cb(lv_obj_t *object, void (*callback)(lv_event_t *),
                         int code, void *user_data);
void lv_obj_set_style_radius(lv_obj_t *object, lv_coord_t value, int selector);
void lv_obj_set_style_bg_color(lv_obj_t *object, lv_color_t value, int selector);
void lv_obj_set_style_bg_opa(lv_obj_t *object, uint8_t value, int selector);
void lv_obj_set_style_border_width(lv_obj_t *object, lv_coord_t value, int selector);
void lv_obj_set_style_border_color(lv_obj_t *object, lv_color_t value, int selector);
void lv_obj_set_style_border_opa(lv_obj_t *object, uint8_t value, int selector);
void lv_obj_set_style_clip_corner(lv_obj_t *object, bool value, int selector);
void lv_obj_set_style_pad_column(lv_obj_t *object, lv_coord_t value, int selector);
void lv_obj_set_style_text_font(lv_obj_t *object, const lv_font_t *value,
                                int selector);
void lv_obj_set_style_text_color(lv_obj_t *object, lv_color_t value, int selector);
void lv_obj_set_style_text_align(lv_obj_t *object, lv_text_align_t value,
                                 int selector);
void lv_obj_set_style_text_line_space(lv_obj_t *object, lv_coord_t value,
                                      int selector);
void lv_obj_set_style_img_recolor(lv_obj_t *object, lv_color_t value, int selector);
void lv_obj_set_style_img_recolor_opa(lv_obj_t *object, uint8_t value, int selector);
void lv_obj_set_style_opa(lv_obj_t *object, uint8_t value, int selector);
void lv_label_set_long_mode(lv_obj_t *label, int mode);
void lv_label_set_text(lv_obj_t *label, const char *value);
const char *lv_label_get_text(const lv_obj_t *label);
void lv_img_set_src(lv_obj_t *image, const void *source);
void lv_img_set_angle(lv_obj_t *image, int16_t angle);
int lv_event_get_code(const lv_event_t *event);
void *lv_event_get_user_data(const lv_event_t *event);
lv_indev_t *lv_indev_get_act(void);
void lv_indev_get_point(const lv_indev_t *indev, lv_point_t *point);

#endif
