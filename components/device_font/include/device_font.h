#ifndef DEVICE_FONT_H
#define DEVICE_FONT_H

#include "lvgl.h"

typedef struct {
    uint32_t codepoint;
    uint32_t bitmap_offset;
    uint16_t advance;
    uint16_t width;
    uint16_t height;
    int16_t offset_x;
    int16_t offset_y;
} device_font_glyph_t;

typedef struct {
    const device_font_glyph_t *glyphs;
    size_t glyph_count;
    const uint8_t *bitmaps;
} device_font_dsc_t;

bool device_font_get_glyph_dsc(const lv_font_t *font,
                               lv_font_glyph_dsc_t *dsc_out,
                               uint32_t letter, uint32_t letter_next);
const uint8_t *device_font_get_glyph_bitmap(const lv_font_t *font,
                                            uint32_t letter);

#endif
