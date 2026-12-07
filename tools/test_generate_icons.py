import unittest

import generate_icons
from generate_icons import emit_icon


class IconGeneratorTests(unittest.TestCase):
    def test_emit_icon_writes_an_lvgl_alpha8_descriptor_and_all_mask_bytes(self):
        output = emit_icon("ui_icon_test", 2, 2, bytes((0, 255, 128, 0)))
        self.assertIn("0x00, 0xff, 0x80, 0x00", output)
        self.assertIn("const lv_img_dsc_t ui_icon_test", output)
        self.assertIn(".header.cf = LV_IMG_CF_ALPHA_8BIT", output)
        self.assertIn(".header.w = 2", output)
        self.assertIn(".header.h = 2", output)
        self.assertIn(".data_size = 4", output)
        self.assertIn(".data = ui_icon_test_data", output)

    def test_scaled_svg_expands_the_canvas_without_changing_the_original_geometry(self):
        source = '''<svg width="24" height="24" viewBox="0 0 24 24">
  <path d="M2 8.82a15 15 0 0 1 20 0" />
</svg>'''
        scaled = generate_icons.scale_svg(source)
        self.assertIn('width="512"', scaled)
        self.assertIn('height="512"', scaled)
        self.assertIn('viewBox="0 0 24 24"', scaled)
        self.assertIn('<path d="M2 8.82a15 15 0 0 1 20 0" />', scaled)

    def test_color_icon_writes_white_rgb565_pixels_and_separate_alpha_bytes(self):
        output = generate_icons.emit_color_icon("ui_icon_spinner", 2, 2,
                                                bytes((0, 255, 128, 0)))
        self.assertIn(".header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA", output)
        self.assertIn(".data_size = 12", output)
        self.assertIn("0xff, 0xff, 0x00, 0xff, 0xff, 0xff", output)
        self.assertIn("0xff, 0xff, 0x80, 0xff, 0xff, 0x00", output)


if __name__ == "__main__":
    unittest.main()
