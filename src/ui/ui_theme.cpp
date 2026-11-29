#include "ui_theme.h"

static MayoPalette s_day_palette;
static MayoPalette s_night_palette;
static bool s_initialized = false;

static void build_palettes() {
    if (s_initialized) {
        return;
    }

    // -------------------------------------------------------------------------
    // 1. DAYLIGHT MOTORSPORT HIGH-CONTRAST PALETTE (Porsche / MoTeC Matte Carbon)
    // -------------------------------------------------------------------------
    s_day_palette.dial_bg         = lv_color_hex(0x07080B);
    s_day_palette.dial_bezel_ring = lv_color_hex(0x1B2230);
    s_day_palette.card_bg         = lv_color_hex(0x10141E);
    s_day_palette.card_border     = lv_color_hex(0x252F42);
    s_day_palette.arc_track       = lv_color_hex(0x181F2C);
    s_day_palette.arc_primary     = lv_color_hex(0x00D8FF); // Crisp Motorsport Cyan
    s_day_palette.arc_secondary   = lv_color_hex(0x3B82F6); // Cobalt LP / Secondary stage
    s_day_palette.tick_major      = lv_color_hex(0xB8C4D9);
    s_day_palette.tick_minor      = lv_color_hex(0x364156);
    s_day_palette.peak_marker     = lv_color_hex(0xFFB800); // MoTeC Peak Amber
    s_day_palette.text_primary    = lv_color_hex(0xF8FAFC);
    s_day_palette.text_secondary  = lv_color_hex(0xCBD5E1);
    s_day_palette.text_muted      = lv_color_hex(0x7A8BA6);
    s_day_palette.ok_green        = lv_color_hex(0x00E676);
    s_day_palette.warn_amber      = lv_color_hex(0xFFB300);
    s_day_palette.crit_red        = lv_color_hex(0xFF1E1E);
    s_day_palette.drawer_bg       = lv_color_hex(0x0B0E16);

    // -------------------------------------------------------------------------
    // 2. VW B5.5 PASSAT INDIGO NIGHT PALETTE (#080D29 Indigo / #FF1E1E Crimson)
    // -------------------------------------------------------------------------
    s_night_palette.dial_bg         = lv_color_hex(0x080D29); // Authentic B5.5 Indigo Blue
    s_night_palette.dial_bezel_ring = lv_color_hex(0x1D327A);
    s_night_palette.card_bg         = lv_color_hex(0x0C153E);
    s_night_palette.card_border     = lv_color_hex(0x25429E);
    s_night_palette.arc_track       = lv_color_hex(0x121F54);
    s_night_palette.arc_primary     = lv_color_hex(0xFF1E1E); // Authentic B5.5 Crimson Needle Red
    s_night_palette.arc_secondary   = lv_color_hex(0x3A66FF); // Illuminated Wolfsburg Indigo
    s_night_palette.tick_major      = lv_color_hex(0x5980FF); // Backlit Indigo Dial Ticks
    s_night_palette.tick_minor      = lv_color_hex(0x233B8F);
    s_night_palette.peak_marker     = lv_color_hex(0xFF5252);
    s_night_palette.text_primary    = lv_color_hex(0xE2EAFF);
    s_night_palette.text_secondary  = lv_color_hex(0x9BB4FF);
    s_night_palette.text_muted      = lv_color_hex(0xFF4A4A); // B5.5 red unit callouts
    s_night_palette.ok_green        = lv_color_hex(0x00E676);
    s_night_palette.warn_amber      = lv_color_hex(0xFFAB00);
    s_night_palette.crit_red        = lv_color_hex(0xFF1E1E);
    s_night_palette.drawer_bg       = lv_color_hex(0x060A20);

    s_initialized = true;
}

void ui_theme_init() {
    build_palettes();
    lv_disp_t *disp = lv_disp_get_default();
    if (disp) {
        lv_theme_t *th = lv_theme_default_init(
            disp,
            s_day_palette.arc_primary,
            s_day_palette.crit_red,
            true,
            &lv_font_montserrat_14
        );
        lv_disp_set_theme(disp, th);
    }
}

const MayoPalette &ui_theme_get_palette(bool night_mode) {
    build_palettes();
    return night_mode ? s_night_palette : s_day_palette;
}

lv_color_t ui_theme_egt_color(uint16_t egt_f, bool night_mode) {
    build_palettes();
    const MayoPalette &p = night_mode ? s_night_palette : s_day_palette;
    if (egt_f >= 1500U) {
        return p.crit_red;     // Crimson >= 1500F
    }
    if (egt_f >= 1250U) {
        return p.warn_amber;   // Amber 1250 - 1499F
    }
    return p.ok_green;         // Green < 1250F
}
