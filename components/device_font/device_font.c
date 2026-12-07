#include "device_font.h"

static const device_font_glyph_t *find_glyph(const lv_font_t *font,
                                              uint32_t letter)
{
    const device_font_dsc_t *dsc = font->dsc;
    size_t first = 0;
    size_t last = dsc->glyph_count;

    while (first < last) {
        const size_t middle = first + (last - first) / 2;
        const device_font_glyph_t *glyph = &dsc->glyphs[middle];
        if (glyph->codepoint < letter) {
            first = middle + 1;
        } else {
            last = middle;
        }
    }
    return first < dsc->glyph_count && dsc->glyphs[first].codepoint == letter
        ? &dsc->glyphs[first] : NULL;
}

bool device_font_get_glyph_dsc(const lv_font_t *font,
                               lv_font_glyph_dsc_t *dsc_out,
                               uint32_t letter, uint32_t letter_next)
{
    const device_font_glyph_t *glyph = find_glyph(font, letter);
    (void)letter_next;
    if (glyph == NULL) {
        return false;
    }
    *dsc_out = (lv_font_glyph_dsc_t){
        .resolved_font = font,
        .adv_w = (glyph->advance + 8u) >> 4,
        .box_w = glyph->width,
        .box_h = glyph->height,
        .ofs_x = glyph->offset_x,
        .ofs_y = glyph->offset_y,
        .bpp = 8,
        .is_placeholder = 0,
    };
    return true;
}

const uint8_t *device_font_get_glyph_bitmap(const lv_font_t *font,
                                            uint32_t letter)
{
    const device_font_dsc_t *dsc = font->dsc;
    const device_font_glyph_t *glyph = find_glyph(font, letter);
    return glyph == NULL ? NULL : dsc->bitmaps + glyph->bitmap_offset;
}
