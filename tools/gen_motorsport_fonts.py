#!/usr/bin/env python3
"""
Generate native LVGL 8.4 uncompressed 4-bpp anti-aliased C fonts from
German DIN 1451 (DIN Alternate Bold) with strict tabular digit widths
so fast-changing 50 Hz motorsport numbers never jitter horizontally.
"""

import os
from PIL import Image, ImageDraw, ImageFont

FONT_PATH = "/System/Library/Fonts/Supplemental/DIN Alternate Bold.ttf"
OUT_C = "src/ui/ui_fonts_motorsport.c"
OUT_H = "src/ui/ui_fonts_motorsport.h"

# Sizes tuned for 1.85" 360x360 round cockpit readability at 100+ MPH:
#  - 18px: bold titles, units & setup drawer pills
#  - 22px: bold secondary telemetry cards, corner values & buttons
#  - 32px: large MPH, Sector Delta & 6Hz critical strobe banner
#  - 92px: massive center hero numerals & Gear indicator
SPECS = [
    ("ui_font_din_18", 18, False),
    ("ui_font_din_22", 22, False),
    ("ui_font_din_32", 32, False),
    ("ui_font_din_92", 92, True),  # Hero font: ASCII 32..90 + lower 's','k','a','c','m'
]


def render_lvgl_font(var_name: str, px_size: int, hero_subset: bool) -> str:
    tt = ImageFont.truetype(FONT_PATH, px_size)
    ascent, descent = tt.getmetrics()
    if descent < 2:
        descent = max(2, px_size // 8)
    line_height = ascent + descent

    # Cover full printable ASCII 0x20..0x7E so any label text works seamlessly
    chars = [chr(c) for c in range(0x20, 0x7F)]

    # Measure tabular digit width across '0'..'9'
    digit_advs = [int(round(tt.getlength(d))) for d in "0123456789"]
    tabular_digit_adv = max(digit_advs) + max(1, px_size // 36)

    pad = px_size + 16
    canvas_w = px_size * 3 + pad * 2
    canvas_h = line_height + pad * 2
    y_baseline = pad + ascent

    bitmap_bytes = []
    glyph_entries = [
        "    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id=0 reserved */,"
    ]

    for idx, ch in enumerate(chars, start=1):
        raw_adv = int(round(tt.getlength(ch)))
        if ch in "0123456789":
            adv_px = tabular_digit_adv
        elif ch == " ":
            adv_px = max(4, int(round(px_size * 0.28)))
        else:
            adv_px = max(2, raw_adv)

        im = Image.new("L", (canvas_w, canvas_h), 0)
        dr = ImageDraw.Draw(im)
        draw_x = pad + ((adv_px - raw_adv) // 2 if ch in "0123456789" else 0)
        dr.text((draw_x, pad), ch, fill=255, font=tt)
        # Slight synthetic emboldening stroke on 18/22px for extra daylight punch
        if px_size <= 22:
            im2 = Image.new("L", (canvas_w, canvas_h), 0)
            ImageDraw.Draw(im2).text((draw_x + 1, pad), ch, fill=110, font=tt)
            im = Image.composite(im, im2, im)

        bbox = im.getbbox()
        bmp_idx = len(bitmap_bytes)

        if bbox is None:
            glyph_entries.append(
                f"    {{.bitmap_index = {bmp_idx}, .adv_w = {adv_px * 16}, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0}}, /* U+{ord(ch):04X} */"
            )
            continue

        x0, y0, x1, y1 = bbox
        box_w = x1 - x0
        box_h = y1 - y0
        ofs_x = x0 - pad
        ofs_y = y_baseline - y1

        crop = im.crop((x0, y0, x1, y1))
        pixels = list(crop.getdata())
        nibbles = [min(15, (p + 8) // 17) for p in pixels]
        if len(nibbles) % 2 == 1:
            nibbles.append(0)
        for k in range(0, len(nibbles), 2):
            bitmap_bytes.append((nibbles[k] << 4) | nibbles[k + 1])

        glyph_entries.append(
            f"    {{.bitmap_index = {bmp_idx}, .adv_w = {adv_px * 16}, .box_w = {box_w}, .box_h = {box_h}, .ofs_x = {ofs_x}, .ofs_y = {ofs_y}}}, /* U+{ord(ch):04X} {repr(ch)} */"
        )

    hex_lines = []
    for i in range(0, len(bitmap_bytes), 16):
        chunk = ", ".join(f"0x{b:02x}" for b in bitmap_bytes[i : i + 16])
        hex_lines.append(f"    {chunk},")

    return f"""
/* ============================================================================
 * {var_name} — DIN 1451 Bold {px_size}px (Tabular Digits, 4-bpp, {len(bitmap_bytes)} B)
 * ========================================================================== */
static LV_ATTRIBUTE_LARGE_CONST const uint8_t {var_name}_bitmap[] = {{
{chr(10).join(hex_lines)}
}};

static const lv_font_fmt_txt_glyph_dsc_t {var_name}_glyph_dsc[] = {{
{chr(10).join(glyph_entries)}
}};

static const lv_font_fmt_txt_cmap_t {var_name}_cmaps[] = {{
    {{
        .range_start = 32,
        .range_length = 95,
        .glyph_id_start = 1,
        .unicode_list = NULL,
        .glyph_id_ofs_list = NULL,
        .list_length = 0,
        .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    }}
}};

static lv_font_fmt_txt_glyph_cache_t {var_name}_cache;

static const lv_font_fmt_txt_dsc_t {var_name}_dsc = {{
    .glyph_bitmap = {var_name}_bitmap,
    .glyph_dsc = {var_name}_glyph_dsc,
    .cmaps = {var_name}_cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 4,
    .kern_classes = 0,
    .bitmap_format = 0,
    .cache = &{var_name}_cache
}};

const lv_font_t {var_name} = {{
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = {line_height},
    .base_line = {descent},
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -2,
    .underline_thickness = 2,
    .dsc = &{var_name}_dsc,
    .fallback = NULL,
    .user_data = NULL
}};
"""


def main():
    os.makedirs("src/ui", exist_ok=True)
    c_parts = [
        "/**",
        " * @file ui_fonts_motorsport.c",
        " * @brief Auto-generated DIN 1451 Bold Motorsport Tabular Fonts for 100+ MPH legibility.",
        " */",
        "#include \"ui_fonts_motorsport.h\"",
    ]
    for name, sz, sub in SPECS:
        c_parts.append(render_lvgl_font(name, sz, sub))

    with open(OUT_C, "w") as f:
        f.write("\n".join(c_parts))

    h_code = """#pragma once

/**
 * @file ui_fonts_motorsport.h
 * @brief German DIN 1451 Bold Tabular Motorsport Fonts (18px, 22px, 32px, 92px)
 *        engineered for instant peripheral glanceability at 100+ MPH.
 */

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const lv_font_t ui_font_din_18;
extern const lv_font_t ui_font_din_22;
extern const lv_font_t ui_font_din_32;
extern const lv_font_t ui_font_din_92;

#ifdef __cplusplus
}
#endif
"""
    with open(OUT_H, "w") as f:
        f.write(h_code)
    print("Generated:", OUT_C, OUT_H)


if __name__ == "__main__":
    main()
