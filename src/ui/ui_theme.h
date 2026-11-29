#pragma once

/**
 * @file ui_theme.h
 * @brief Motorsport Daylight High-Contrast & Authentic 2004 VW B5.5 Passat
 *        Indigo Blue (#080D29) / Crimson Red (#FF1E1E) Night Mode theme engine.
 */

#include <lvgl.h>
#include <stdbool.h>

struct MayoPalette {
    lv_color_t dial_bg;           // Primary 360x360 dial surface (#07080B Day / #080D29 VW Indigo Night)
    lv_color_t dial_bezel_ring;   // Subtle inner perimeter ring
    lv_color_t card_bg;           // Recessed sub-card / pill surface
    lv_color_t card_border;       // Hairline card border
    lv_color_t arc_track;         // Unfilled arc track
    lv_color_t arc_primary;       // Primary outer arc / needle (#00D4FF Day / #FF1E1E VW Crimson Night)
    lv_color_t arc_secondary;     // Inner concentric arc (#38BDF8 Day / #2E5BFF VW Indigo Glow)
    lv_color_t tick_major;        // Major radial scale tick
    lv_color_t tick_minor;        // Minor radial scale tick
    lv_color_t peak_marker;       // Peak-hold marker & badge accent
    lv_color_t text_primary;      // Primary numeric readout
    lv_color_t text_secondary;    // Secondary numeric / sub-readout
    lv_color_t text_muted;        // Units & caption labels
    lv_color_t ok_green;          // Safe / ahead delta / armed confirmation
    lv_color_t warn_amber;        // Caution threshold (e.g. EGT 1250-1500F)
    lv_color_t crit_red;          // Critical / redline (#FF1E1E)
    lv_color_t drawer_bg;         // Translucent Quick-Drawer surface
};

/** Initialize LVGL base dark theme and shared font helpers */
void ui_theme_init();

/** Return active palette for Daylight Race (false) or VW B5.5 Indigo Night (true) */
const MayoPalette &ui_theme_get_palette(bool night_mode);

/** Dynamic EGT color interpolation: Green (<1250F), Amber (1250-1499F), Crimson (>=1500F) */
lv_color_t ui_theme_egt_color(uint16_t egt_f, bool night_mode);
