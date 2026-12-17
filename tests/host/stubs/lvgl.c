#include "lvgl_test_double.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_OBJECT_CAPACITY 4096
#define TEST_TEXT_CAPACITY 256

typedef enum {
    TEST_OBJECT_CONTAINER,
    TEST_OBJECT_LABEL,
    TEST_OBJECT_IMAGE
} test_object_kind_t;

struct _lv_obj_t {
    test_object_kind_t kind;
    bool deleted;
    const lv_font_t *font;
    char text[TEST_TEXT_CAPACITY];
};

static lv_obj_t test_objects[TEST_OBJECT_CAPACITY];
static size_t test_object_count;
static lv_obj_t test_screen;
static int test_screen_clean_count;

static lv_obj_t *allocate_object(test_object_kind_t kind)
{
    if (test_object_count >= TEST_OBJECT_CAPACITY) {
        abort();
    }
    lv_obj_t *object = &test_objects[test_object_count++];
    memset(object, 0, sizeof(*object));
    object->kind = kind;
    return object;
}

void lvgl_test_reset(void)
{
    memset(test_objects, 0, sizeof(test_objects));
    memset(&test_screen, 0, sizeof(test_screen));
    test_object_count = 0;
    test_screen_clean_count = 0;
}

int lvgl_test_screen_clean_count(void)
{
    return test_screen_clean_count;
}

lv_obj_t *lvgl_test_find_active_label_by_font(const lv_font_t *font)
{
    for (size_t i = 0; i < test_object_count; ++i) {
        lv_obj_t *object = &test_objects[i];
        if (!object->deleted && object->kind == TEST_OBJECT_LABEL &&
            object->font == font) {
            return object;
        }
    }
    return NULL;
}

lv_color_t lv_color_hex(uint32_t rgb)
{
    return rgb;
}

lv_obj_t *lv_scr_act(void)
{
    return &test_screen;
}

lv_obj_t *lv_obj_create(lv_obj_t *parent)
{
    (void)parent;
    return allocate_object(TEST_OBJECT_CONTAINER);
}

lv_obj_t *lv_label_create(lv_obj_t *parent)
{
    (void)parent;
    return allocate_object(TEST_OBJECT_LABEL);
}

lv_obj_t *lv_img_create(lv_obj_t *parent)
{
    (void)parent;
    return allocate_object(TEST_OBJECT_IMAGE);
}

void lv_obj_clean(lv_obj_t *object)
{
    (void)object;
    ++test_screen_clean_count;
    for (size_t i = 0; i < test_object_count; ++i) {
        test_objects[i].deleted = true;
    }
}

void lv_label_set_text(lv_obj_t *label, const char *value)
{
    snprintf(label->text, sizeof(label->text), "%s", value == NULL ? "" : value);
}

const char *lv_label_get_text(const lv_obj_t *label)
{
    return label->text;
}

void lv_obj_set_style_text_font(lv_obj_t *object, const lv_font_t *value,
                                int selector)
{
    (void)selector;
    object->font = value;
}

int lv_event_get_code(const lv_event_t *event)
{
    return event->code;
}

void *lv_event_get_user_data(const lv_event_t *event)
{
    return event->user_data;
}

lv_indev_t *lv_indev_get_act(void)
{
    return NULL;
}

#define NO_ARGS(name) \
    void name(void) { }
#define IGNORE_OBJECT(name) \
    void name(lv_obj_t *object) { (void)object; }
#define IGNORE_OBJECT_COLOR(name) \
    void name(lv_obj_t *object, lv_color_t value, int selector) \
    { (void)object; (void)value; (void)selector; }
#define IGNORE_OBJECT_COORD(name) \
    void name(lv_obj_t *object, lv_coord_t value, int selector) \
    { (void)object; (void)value; (void)selector; }
#define IGNORE_OBJECT_OPA(name) \
    void name(lv_obj_t *object, uint8_t value, int selector) \
    { (void)object; (void)value; (void)selector; }

void lv_obj_remove_style_all(lv_obj_t *object) { (void)object; }
void lv_obj_set_pos(lv_obj_t *object, lv_coord_t x, lv_coord_t y)
{ (void)object; (void)x; (void)y; }
void lv_obj_set_size(lv_obj_t *object, lv_coord_t width, lv_coord_t height)
{ (void)object; (void)width; (void)height; }
void lv_obj_clear_flag(lv_obj_t *object, int flags)
{ (void)object; (void)flags; }
void lv_obj_add_flag(lv_obj_t *object, int flags)
{ (void)object; (void)flags; }
void lv_obj_add_state(lv_obj_t *object, int state)
{ (void)object; (void)state; }
void lv_obj_center(lv_obj_t *object) { (void)object; }
void lv_obj_set_flex_flow(lv_obj_t *object, int flow)
{ (void)object; (void)flow; }
void lv_obj_set_flex_align(lv_obj_t *object, int main_align, int cross_align,
                           int track_align)
{ (void)object; (void)main_align; (void)cross_align; (void)track_align; }
void lv_obj_add_event_cb(lv_obj_t *object, void (*callback)(lv_event_t *),
                         int code, void *user_data)
{ (void)object; (void)callback; (void)code; (void)user_data; }
IGNORE_OBJECT_COORD(lv_obj_set_style_radius)
IGNORE_OBJECT_COLOR(lv_obj_set_style_bg_color)
IGNORE_OBJECT_OPA(lv_obj_set_style_bg_opa)
IGNORE_OBJECT_COORD(lv_obj_set_style_border_width)
IGNORE_OBJECT_COLOR(lv_obj_set_style_border_color)
IGNORE_OBJECT_OPA(lv_obj_set_style_border_opa)
void lv_obj_set_style_clip_corner(lv_obj_t *object, bool value, int selector)
{ (void)object; (void)value; (void)selector; }
IGNORE_OBJECT_COORD(lv_obj_set_style_pad_column)
IGNORE_OBJECT_COLOR(lv_obj_set_style_text_color)
void lv_obj_set_style_text_align(lv_obj_t *object, lv_text_align_t value,
                                 int selector)
{ (void)object; (void)value; (void)selector; }
IGNORE_OBJECT_COORD(lv_obj_set_style_text_line_space)
IGNORE_OBJECT_COLOR(lv_obj_set_style_img_recolor)
IGNORE_OBJECT_OPA(lv_obj_set_style_img_recolor_opa)
IGNORE_OBJECT_OPA(lv_obj_set_style_opa)
void lv_label_set_long_mode(lv_obj_t *label, int mode)
{ (void)label; (void)mode; }
void lv_img_set_src(lv_obj_t *image, const void *source)
{ (void)image; (void)source; }
void lv_img_set_angle(lv_obj_t *image, int16_t angle)
{ (void)image; (void)angle; }
void lv_indev_get_point(const lv_indev_t *indev, lv_point_t *point)
{ (void)indev; (void)point; }
