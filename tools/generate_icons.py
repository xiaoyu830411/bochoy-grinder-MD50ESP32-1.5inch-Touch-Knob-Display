"""Convert checked-in Lucide SVGs to LVGL alpha images using macOS tools."""

from pathlib import Path


def emit_icon(name, width, height, alpha):
    values = ["0x%02x" % value for value in alpha]
    lines = [
        "    " + ", ".join(values[index:index + 16]) + ","
        for index in range(0, len(values), 16)
    ]
    return "\n".join([
        '#include "lvgl.h"',
        "",
        "static const uint8_t %s_data[] = {" % name,
        *lines,
        "};",
        "",
        "const lv_img_dsc_t %s = {" % name,
        "    .header.cf = LV_IMG_CF_ALPHA_8BIT,",
        "    .header.always_zero = 0,",
        "    .header.reserved = 0,",
        "    .header.w = %d," % width,
        "    .header.h = %d," % height,
        "    .data_size = %d," % len(alpha),
        "    .data = %s_data," % name,
        "};",
        "",
    ])


def emit_color_icon(name, width, height, alpha):
    pixels = b"".join(bytes((0xff, 0xff, value)) for value in alpha)
    return emit_icon(name, width, height, pixels).replace(
        "LV_IMG_CF_ALPHA_8BIT", "LV_IMG_CF_TRUE_COLOR_ALPHA")


def scale_svg(source):
    return (source.replace('width="24"', 'width="512"')
            .replace('height="24"', 'height="512"'))


def main():
    import subprocess
    import tempfile
    from PIL import Image

    project = Path(__file__).resolve().parent.parent
    source_dir = project / "components/ui_view/icons"
    specifications = [
        ("bluetooth", 15), ("bluetooth", 28), ("bluetooth-off", 15),
        ("check", 10), ("check", 11), ("check", 15), ("check", 22),
        ("check", 24), ("chevron-right", 14), ("circle-alert", 48),
        ("gauge", 28), ("loader-circle", 35), ("loader-circle", 36),
        ("rotate-ccw", 28), ("settings", 54), ("shield-alert", 28),
        ("wifi", 28),
    ]
    with tempfile.TemporaryDirectory(prefix="bochoy-icons-") as temporary:
        for icon, size in specifications:
            source = source_dir / (icon + ".svg")
            scaled_source = Path(temporary) / source.name
            scaled_source.write_text(
                scale_svg(source.read_text(encoding="utf-8")), encoding="utf-8")
            subprocess.run(["qlmanage", "-t", "-s", "512", "-o", temporary,
                            str(scaled_source)], check=True, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
            rendered = Image.open(Path(temporary) / (source.name + ".png"))
            luminance = rendered.convert("L")
            alpha = luminance.point(lambda value: 255 - value).resize(
                (size, size), Image.Resampling.LANCZOS)
            name = "ui_icon_%s_%d" % (icon.replace("-", "_"), size)
            emit = emit_color_icon if icon == "loader-circle" else emit_icon
            output = emit(name, size, size, alpha.tobytes())
            (source_dir / (name + ".c")).write_text(output, encoding="utf-8")
            print("%s: %d alpha bytes" % (name, len(alpha.tobytes())))


if __name__ == "__main__":
    main()
