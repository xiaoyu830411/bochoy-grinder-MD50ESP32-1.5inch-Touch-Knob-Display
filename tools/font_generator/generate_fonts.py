"""Offline generator for the project's static LVGL fonts."""

from dataclasses import dataclass


NUMERIC_CHARACTERS = "0123456789./-…"
FONT_SIZES = {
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
    "ui_font_mono_61": 61,
    "ui_font_mono_77": 77,
    "ui_font_mono_79": 79,
    "ui_font_mono_89": 89,
}

@dataclass(frozen=True)
class Glyph:
    codepoint: int
    advance: int
    width: int
    height: int
    offset_x: int
    offset_y: int
    bitmap: bytes


def common_chinese():
    characters = []
    for high in range(0xB0, 0xD8):
        for low in range(0xA1, 0xFF):
            try:
                characters.append(bytes((high, low)).decode("gb2312"))
            except UnicodeDecodeError:
                pass
    return "".join(characters)


def rasterize_font(path, size, characters, font_index=0):
    from PIL import Image, ImageDraw, ImageFont

    font = ImageFont.truetype(str(path), size, index=font_index)
    ascent, descent = font.getmetrics()
    glyphs = []
    for character in sorted(set(characters)):
        left, top, right, bottom = font.getbbox(character, anchor="ls")
        width = max(0, right - left)
        height = max(0, bottom - top)
        if character.isspace():
            left = bottom = width = height = 0
        image = Image.new("L", (width, height))
        if width and height:
            draw = ImageDraw.Draw(image)
            draw.text((-left, -top), character, font=font, fill=255,
                      anchor="ls")
        glyphs.append(Glyph(
            codepoint=ord(character),
            advance=round(font.getlength(character) * 16),
            width=width,
            height=height,
            offset_x=left,
            offset_y=-bottom,
            bitmap=image.tobytes(),
        ))
    return glyphs, ascent + descent, descent


def emit_font(name, glyphs, line_height, base_line):
    ordered = sorted(glyphs, key=lambda glyph: glyph.codepoint)
    bitmap = b"".join(glyph.bitmap for glyph in ordered)
    glyph_lines = []
    offset = 0
    for glyph in ordered:
        glyph_lines.append(
            "    {.codepoint = 0x%08x, .bitmap_offset = %d, .advance = %d, "
            ".width = %d, .height = %d, .offset_x = %d, .offset_y = %d},"
            % (glyph.codepoint, offset, glyph.advance, glyph.width,
               glyph.height, glyph.offset_x, glyph.offset_y)
        )
        offset += len(glyph.bitmap)
    byte_values = ["0x%02x" % value for value in bitmap]
    bitmap_lines = [
        "    " + ", ".join(byte_values[index:index + 12]) + ","
        for index in range(0, len(byte_values), 12)
    ]
    return "\n".join([
        '#include "device_font.h"',
        "",
        "static const device_font_glyph_t %s_glyphs[] = {" % name,
        *glyph_lines,
        "};",
        "",
        "static const uint8_t %s_bitmaps[] = {" % name,
        *bitmap_lines,
        "};",
        "",
        "static const device_font_dsc_t %s_dsc = {" % name,
        "    .glyphs = %s_glyphs," % name,
        "    .glyph_count = %d," % len(ordered),
        "    .bitmaps = %s_bitmaps," % name,
        "};",
        "",
        "const lv_font_t %s = {" % name,
        "    .get_glyph_dsc = device_font_get_glyph_dsc,",
        "    .get_glyph_bitmap = device_font_get_glyph_bitmap,",
        "    .line_height = %d," % line_height,
        "    .base_line = %d," % base_line,
        "    .dsc = &%s_dsc," % name,
        "};",
        "",
    ])


def main():
    import argparse
    import os
    from pathlib import Path

    project = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path,
                        default=project / "components/ui_view/fonts")
    arguments = parser.parse_args()
    assets = Path(__file__).resolve().parent / "assets"
    cjk_regular = Path(os.environ.get(
        "SOURCE_HAN_SANS_REGULAR_OTF",
        assets / "SourceHanSansSC-Regular.otf",
    ))
    cjk_medium = Path(os.environ.get(
        "SOURCE_HAN_SANS_MEDIUM_OTF",
        assets / "SourceHanSansSC-Medium.otf",
    ))
    jetbrains = Path(os.environ.get(
        "JETBRAINS_TTF",
        assets / "JetBrainsMono-Regular.ttf",
    ))
    language_source = "".join((project / path).read_text(encoding="utf-8")
                              for path in (
        "components/i18n/lang/zh.txt",
        "components/i18n/lang/en.txt",
    ))
    source = language_source + (project / "components/recipe_seed/recipe_seed.c").read_text(
        encoding="utf-8")
    ascii_characters = "".join(chr(codepoint) for codepoint in range(0x20, 0x7F))
    symbols = "−—…·"
    dynamic = ascii_characters + common_chinese() + source + symbols
    static = ascii_characters + language_source + symbols
    specifications = [
        ("ui_font_cjk_12", cjk_regular, FONT_SIZES["ui_font_cjk_12"], dynamic, 0),
        ("ui_font_cjk_14", cjk_regular, FONT_SIZES["ui_font_cjk_14"], static, 0),
        ("ui_font_cjk_15", cjk_regular, FONT_SIZES["ui_font_cjk_15"], dynamic, 0),
        ("ui_font_cjk_15_medium", cjk_medium, FONT_SIZES["ui_font_cjk_15_medium"], static, 0),
        ("ui_font_cjk_18", cjk_regular, FONT_SIZES["ui_font_cjk_18"], dynamic, 0),
        ("ui_font_cjk_20", cjk_medium, FONT_SIZES["ui_font_cjk_20"], dynamic, 0),
        ("ui_font_cjk_26_medium", cjk_medium, FONT_SIZES["ui_font_cjk_26_medium"], static, 0),
        ("ui_font_cjk_30_medium", cjk_medium, FONT_SIZES["ui_font_cjk_30_medium"], static, 0),
        ("ui_font_cjk_33_medium", cjk_medium, FONT_SIZES["ui_font_cjk_33_medium"], static, 0),
        ("ui_font_cjk_42_medium", cjk_medium, FONT_SIZES["ui_font_cjk_42_medium"], static, 0),
        ("ui_font_mono_13", jetbrains, FONT_SIZES["ui_font_mono_13"], ascii_characters + symbols, 0),
        ("ui_font_mono_14", jetbrains, FONT_SIZES["ui_font_mono_14"], ascii_characters + symbols, 0),
        ("ui_font_mono_16", jetbrains, FONT_SIZES["ui_font_mono_16"], ascii_characters + symbols, 0),
        ("ui_font_mono_61", jetbrains, FONT_SIZES["ui_font_mono_61"], NUMERIC_CHARACTERS, 0),
        ("ui_font_mono_77", jetbrains, FONT_SIZES["ui_font_mono_77"], NUMERIC_CHARACTERS, 0),
        ("ui_font_mono_79", jetbrains, FONT_SIZES["ui_font_mono_79"], NUMERIC_CHARACTERS, 0),
        ("ui_font_mono_89", jetbrains, FONT_SIZES["ui_font_mono_89"], NUMERIC_CHARACTERS, 0),
    ]
    arguments.output_dir.mkdir(parents=True, exist_ok=True)
    for name, path, size, characters, font_index in specifications:
        glyphs, line_height, base_line = rasterize_font(
            path, size, characters, font_index)
        output = emit_font(name, glyphs, line_height, base_line)
        destination = arguments.output_dir / (name + ".c")
        destination.write_text(output, encoding="utf-8")
        bitmap_size = sum(len(glyph.bitmap) for glyph in glyphs)
        print("%s: %d glyphs, %d bitmap bytes" %
              (name, len(glyphs), bitmap_size))


if __name__ == "__main__":
    main()
