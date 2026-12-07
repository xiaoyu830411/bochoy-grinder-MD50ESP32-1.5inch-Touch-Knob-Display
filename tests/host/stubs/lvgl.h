#ifndef TESTS_HOST_STUBS_LVGL_H
#define TESTS_HOST_STUBS_LVGL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef int16_t lv_coord_t;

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

#endif
