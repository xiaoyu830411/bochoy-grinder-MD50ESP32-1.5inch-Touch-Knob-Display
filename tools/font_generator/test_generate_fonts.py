import re
import unittest
from pathlib import Path

import generate_fonts
from generate_fonts import Glyph, common_chinese, emit_font, rasterize_font


PROJECT = Path(__file__).resolve().parents[2]
JETBRAINS = PROJECT / "tools/font_generator/assets/JetBrainsMono-Regular.ttf"


class FontGeneratorTests(unittest.TestCase):
    def test_common_chinese_contains_the_3755_gb2312_level_one_ideographs(self):
        characters = common_chinese()
        self.assertEqual(3755, len(characters))
        self.assertEqual(3755, len(set(characters)))
        self.assertIn("一", characters)
        self.assertIn("座", characters)

    def test_generator_uses_source_han_sans_instead_of_pingfang(self):
        source = (PROJECT / "tools/font_generator/generate_fonts.py").read_text(
            encoding="utf-8")
        self.assertNotIn("pingfang", source.lower())
        self.assertIn("SourceHanSansSC-Regular.otf", source)
        self.assertIn("SourceHanSansSC-Medium.otf", source)
        self.assertIn('"components/ui_view/fonts"', source)

    def test_bundled_fonts_include_their_copyright_and_ofl_licenses(self):
        assets = PROJECT / "tools/font_generator/assets"
        for name in (
            "SourceHanSansSC-Regular.otf",
            "SourceHanSansSC-Medium.otf",
            "JetBrainsMono-Regular.ttf",
            "SourceHanSans-LICENSE.txt",
            "JetBrainsMono-OFL.txt",
        ):
            with self.subTest(asset=name):
                self.assertTrue((assets / name).is_file(), name)
        for name in ("SourceHanSans-LICENSE.txt", "JetBrainsMono-OFL.txt"):
            with self.subTest(license=name):
                license_text = (assets / name).read_text(encoding="utf-8")
                self.assertIn("SIL OPEN FONT LICENSE", license_text.upper())
                self.assertIn("Copyright", license_text)

    def test_generator_uses_the_bundled_jetbrains_mono_font(self):
        source = (PROJECT / "tools/font_generator/generate_fonts.py").read_text(
            encoding="utf-8")
        self.assertIn('assets / "JetBrainsMono-Regular.ttf"', source)
        self.assertNotIn("Fleet.app", source)

    def test_build_compiles_only_fonts_from_the_current_manifest(self):
        source = (PROJECT / "components/ui_view/CMakeLists.txt").read_text(
            encoding="utf-8")
        self.assertNotIn("file(GLOB UI_FONT_SOURCES", source)
        for name in generate_fonts.FONT_SIZES:
            with self.subTest(font=name):
                self.assertIn('"fonts/%s.c"' % name, source)

    def test_generated_cjk_fonts_cover_the_current_language_packs(self):
        language_source = "".join((PROJECT / path).read_text(encoding="utf-8")
                                  for path in (
            "components/i18n/lang/zh.txt",
            "components/i18n/lang/en.txt",
        ))
        required = {ord(character) for character in language_source}
        for name in generate_fonts.FONT_SIZES:
            if not name.startswith("ui_font_cjk_"):
                continue
            with self.subTest(font=name):
                source = (PROJECT / "components/ui_view/fonts" /
                          (name + ".c")).read_text(encoding="utf-8")
                actual = {int(value, 16) for value in
                          re.findall(r"\.codepoint = 0x([0-9a-f]+)", source)}
                missing = required - actual
                self.assertFalse(
                    missing,
                    "%s misses %s" % (
                        name,
                        " ".join("U+%04X(%s)" % (codepoint, chr(codepoint))
                                 for codepoint in sorted(missing)),
                    ),
                )

    def test_emit_font_sorts_glyphs_by_unicode_codepoint(self):
        glyphs = [
            Glyph(0x4E2D, 256, 1, 1, 0, 0, b"\x80"),
            Glyph(0x41, 160, 1, 1, 0, 0, b"\xff"),
        ]
        output = emit_font("ui_font_test", glyphs, 18, 4)
        self.assertIn(".codepoint = 0x00000041", output)
        self.assertIn(".codepoint = 0x00004e2d", output)
        self.assertLess(output.index(".codepoint = 0x00000041"),
                        output.index(".codepoint = 0x00004e2d"))
        self.assertIn("const lv_font_t ui_font_test", output)
        self.assertIn(".line_height = 18", output)
        self.assertIn(".base_line = 4", output)

    def test_emit_font_stores_bitmaps_contiguously_in_sorted_glyph_order(self):
        glyphs = [
            Glyph(0x4E2D, 256, 2, 1, 0, 0, b"\x11\x22"),
            Glyph(0x41, 160, 1, 2, 0, 0, b"\xaa\xbb"),
        ]
        output = emit_font("ui_font_test", glyphs, 18, 4)
        self.assertIn(".bitmap_offset = 0", output)
        self.assertIn(".bitmap_offset = 2", output)
        self.assertLess(output.index("0xaa, 0xbb"), output.index("0x11, 0x22"))

    def test_large_numeric_character_set_contains_the_pending_ellipsis(self):
        self.assertIn("…", getattr(generate_fonts, "NUMERIC_CHARACTERS", ""))

    def test_generated_large_numeric_fonts_contain_the_pending_ellipsis(self):
        for size in (61, 77, 79, 89):
            with self.subTest(size=size):
                source = (PROJECT / "components/ui_view/fonts" /
                          ("ui_font_mono_%d.c" % size)).read_text(encoding="utf-8")
                self.assertIn(".codepoint = 0x00002026", source)

    def test_non_numeric_font_sizes_use_the_larger_readability_tiers(self):
        sizes = getattr(generate_fonts, "FONT_SIZES", {})
        expected = {
            "ui_font_cjk_12": 14,
            "ui_font_cjk_14": 16,
            "ui_font_cjk_15": 17,
            "ui_font_cjk_15_medium": 17,
            "ui_font_cjk_18": 20,
            "ui_font_cjk_20": 22,
            "ui_font_cjk_26_medium": 28,
            "ui_font_cjk_30_medium": 32,
            "ui_font_cjk_33_medium": 35,
            "ui_font_cjk_42_medium": 44,
            "ui_font_mono_13": 15,
            "ui_font_mono_14": 16,
            "ui_font_mono_16": 18,
        }
        for name, size in expected.items():
            with self.subTest(font=name):
                self.assertEqual(size, sizes.get(name))

    def test_central_numeric_font_sizes_stay_unchanged(self):
        sizes = getattr(generate_fonts, "FONT_SIZES", {})
        for name, size in {
            "ui_font_mono_61": 61,
            "ui_font_mono_77": 77,
            "ui_font_mono_79": 79,
            "ui_font_mono_89": 89,
        }.items():
            with self.subTest(font=name):
                self.assertEqual(size, sizes.get(name))

    @unittest.skipUnless(JETBRAINS.exists(), "local JetBrains Mono font not installed")
    def test_rasterize_font_uses_baseline_relative_metrics_and_eighth_bit_pixels(self):
        glyphs, line_height, base_line = rasterize_font(JETBRAINS, 16, "A ")
        by_codepoint = {item.codepoint: item for item in glyphs}
        self.assertIn(ord("A"), by_codepoint)
        self.assertIn(ord(" "), by_codepoint)
        glyph = by_codepoint[ord("A")]
        space = by_codepoint[ord(" ")]
        self.assertGreater(glyph.advance, 0)
        self.assertGreater(glyph.width, 0)
        self.assertGreater(glyph.height, 0)
        self.assertEqual(0, glyph.offset_y)
        self.assertEqual(glyph.width * glyph.height, len(glyph.bitmap))
        self.assertGreater(max(glyph.bitmap), 0)
        self.assertGreater(line_height, 0)
        self.assertGreaterEqual(base_line, 0)
        self.assertEqual(0, space.width)
        self.assertEqual(b"", space.bitmap)


if __name__ == "__main__":
    unittest.main()
