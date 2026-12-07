#include "device_font.h"
#include "host_test.h"

static const device_font_glyph_t glyphs[] = {
    {.codepoint = 'A', .bitmap_offset = 2, .advance = 168, .width = 7,
     .height = 10, .offset_x = -1, .offset_y = 1},
    {.codepoint = 0x4e2d, .bitmap_offset = 72, .advance = 256, .width = 14,
     .height = 14, .offset_x = 1, .offset_y = -2},
};
static const uint8_t bitmaps[268] = {0};
static const device_font_dsc_t dsc = {
    .glyphs = glyphs,
    .glyph_count = sizeof(glyphs) / sizeof(glyphs[0]),
    .bitmaps = bitmaps,
};
static const lv_font_t font = {.dsc = &dsc};

static void descriptor_reports_the_metrics_of_a_known_glyph(void)
{
    lv_font_glyph_dsc_t output = {0};

    HOST_TEST_ASSERT_TRUE(device_font_get_glyph_dsc(&font, &output, 'A', 0));
    HOST_TEST_ASSERT_EQ_INT(11, output.adv_w);
    HOST_TEST_ASSERT_EQ_INT(7, output.box_w);
    HOST_TEST_ASSERT_EQ_INT(10, output.box_h);
    HOST_TEST_ASSERT_EQ_INT(-1, output.ofs_x);
    HOST_TEST_ASSERT_EQ_INT(1, output.ofs_y);
    HOST_TEST_ASSERT_EQ_INT(8, output.bpp);
    HOST_TEST_ASSERT_EQ_INT(0, output.is_placeholder);
}

static void descriptor_finds_a_non_ascii_glyph_after_the_first_entry(void)
{
    lv_font_glyph_dsc_t output = {0};

    HOST_TEST_ASSERT_TRUE(device_font_get_glyph_dsc(&font, &output, 0x4e2d, 0));
    HOST_TEST_ASSERT_EQ_INT(16, output.adv_w);
    HOST_TEST_ASSERT_EQ_INT(14, output.box_w);
    HOST_TEST_ASSERT_EQ_INT(-2, output.ofs_y);
}

static void missing_glyphs_are_reported_to_the_lvgl_fallback_chain(void)
{
    lv_font_glyph_dsc_t output = {0};

    HOST_TEST_ASSERT_TRUE(!device_font_get_glyph_dsc(&font, &output, 'Z', 0));
}

static void bitmap_points_to_the_selected_glyphs_uncompressed_pixels(void)
{
    HOST_TEST_ASSERT_TRUE(device_font_get_glyph_bitmap(&font, 'A') == &bitmaps[2]);
    HOST_TEST_ASSERT_TRUE(device_font_get_glyph_bitmap(&font, 0x4e2d) ==
                          &bitmaps[72]);
    HOST_TEST_ASSERT_TRUE(device_font_get_glyph_bitmap(&font, 'Z') == NULL);
}

int main(void)
{
    HOST_TEST_RUN(descriptor_reports_the_metrics_of_a_known_glyph);
    HOST_TEST_RUN(descriptor_finds_a_non_ascii_glyph_after_the_first_entry);
    HOST_TEST_RUN(missing_glyphs_are_reported_to_the_lvgl_fallback_chain);
    HOST_TEST_RUN(bitmap_points_to_the_selected_glyphs_uncompressed_pixels);
    return host_test_report("device_font");
}
