#include "ui_gauges.h"
#include "ui_theme.h"
#include "ui_fonts_motorsport.h"
#include "board_pins.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ============================================================================
// CONSTANTS & GEOMETRY (360x360 ROUND SAFE ZONE, R = 180)
// ============================================================================
static constexpr int kDispSize      = MAYO_DISP_WIDTH;   // 360
static constexpr int kCenter        = MAYO_DISP_RADIUS;  // 180
static constexpr int kOuterArcDia   = 324;               // R = 162, inside tick ring R=166..175
static constexpr int kInnerArcDia   = 282;               // R = 141 concentric inner stage
static constexpr int kArcStartDeg   = 135;
static constexpr int kArcSweepDeg   = 270;
static constexpr int kDialPodCount  = 8;                 // Tiles 0..7 are 270-deg radial dials
static constexpr int kGTrailLen     = 16;

// ============================================================================
// CUSTOM DIAL SCALE & PEAK OVERLAY CONFIG
// ============================================================================
struct DialScaleSpec {
    int32_t  min_val;
    int32_t  max_val;
    int32_t  warn_start;     // >= warn_start ticks turn amber (INT32_MAX to disable)
    int32_t  crit_start;     // >= crit_start ticks turn crimson (INT32_MAX to disable)
    int32_t  low_crit_end;   // <= low_crit_end ticks turn crimson (INT32_MIN to disable)
    uint8_t  major_count;    // Number of major intervals across 270 deg
    uint8_t  minor_per_maj;  // Subdivisions per major interval
    int32_t  peak_val;       // Current peak-hold value in same units
    bool     show_peak;
};

// ============================================================================
// WIDGET REFERENCES ACROSS ALL 12 PODS
// ============================================================================
struct MayoUiObjects {
    lv_obj_t *scr                              = nullptr;
    lv_obj_t *tileview                         = nullptr;
    lv_obj_t *tiles[MAYO_POD_COUNT]            = {};
    lv_obj_t *dial_overlays[kDialPodCount]     = {}; // Tiles 0..7 custom radial scale & peak layers
    DialScaleSpec dial_specs[kDialPodCount]    = {};

    // Per-pod 6-o'clock Momentary Anomaly Tag buttons on Tiles 0..10
    lv_obj_t *tile_anom_btns[11]               = {};
    lv_obj_t *tile_anom_lbls[11]               = {};

    // Page indicator dots at top arc (12 pods)
    lv_obj_t *page_dots[MAYO_POD_COUNT]        = {};

    // Tile 0: Compound Boost
    lv_obj_t *t0_arc_total      = nullptr;
    lv_obj_t *t0_arc_lp         = nullptr;
    lv_obj_t *t0_title          = nullptr;
    lv_obj_t *t0_val_total      = nullptr;
    lv_obj_t *t0_peak_badge     = nullptr;
    lv_obj_t *t0_peak_lbl       = nullptr;
    lv_obj_t *t0_lp_lbl         = nullptr;
    lv_obj_t *t0_bot_pill       = nullptr;
    lv_obj_t *t0_bot_lbl        = nullptr;

    // Tile 1: Dual EGT
    lv_obj_t *t1_arc_hp         = nullptr;
    lv_obj_t *t1_arc_lp         = nullptr;
    lv_obj_t *t1_title          = nullptr;
    lv_obj_t *t1_val_hp         = nullptr;
    lv_obj_t *t1_peak_badge     = nullptr;
    lv_obj_t *t1_peak_lbl       = nullptr;
    lv_obj_t *t1_delta_lbl      = nullptr;
    lv_obj_t *t1_bot_pill       = nullptr;
    lv_obj_t *t1_bot_lbl        = nullptr;

    // Tile 2: Engine Vitals
    lv_obj_t *t2_arc_oil        = nullptr;
    lv_obj_t *t2_title          = nullptr;
    lv_obj_t *t2_val_oil        = nullptr;
    lv_obj_t *t2_peak_lbl       = nullptr;
    lv_obj_t *t2_card_left      = nullptr;
    lv_obj_t *t2_oil_t_lbl      = nullptr;
    lv_obj_t *t2_card_right     = nullptr;
    lv_obj_t *t2_clt_t_lbl      = nullptr;
    lv_obj_t *t2_batt_pill      = nullptr;
    lv_obj_t *t2_batt_lbl       = nullptr;

    // Tile 3: Diesel Fuel & Wideband
    lv_obj_t *t3_arc_lambda     = nullptr;
    lv_obj_t *t3_title          = nullptr;
    lv_obj_t *t3_val_lambda     = nullptr;
    lv_obj_t *t3_sub_state      = nullptr;
    lv_obj_t *t3_card_left      = nullptr;
    lv_obj_t *t3_tandem_lbl     = nullptr;
    lv_obj_t *t3_card_right     = nullptr;
    lv_obj_t *t3_lift_lbl       = nullptr;
    lv_obj_t *t3_fuel_pill      = nullptr;
    lv_obj_t *t3_fuel_t_lbl     = nullptr;

    // Tile 4: Dedicated Water-Methanol (WMI)
    lv_obj_t *t4_arc_flow       = nullptr;
    lv_obj_t *t4_arc_duty       = nullptr;
    lv_obj_t *t4_title          = nullptr;
    lv_obj_t *t4_peak_badge     = nullptr;
    lv_obj_t *t4_peak_lbl       = nullptr;
    lv_obj_t *t4_val_flow       = nullptr;
    lv_obj_t *t4_duty_lbl       = nullptr;
    lv_obj_t *t4_bot_pill       = nullptr;
    lv_obj_t *t4_bot_lbl        = nullptr;

    // Tile 5: Dedicated Propane (C3H8)
    lv_obj_t *t5_arc_psi        = nullptr;
    lv_obj_t *t5_arc_duty       = nullptr;
    lv_obj_t *t5_title          = nullptr;
    lv_obj_t *t5_peak_badge     = nullptr;
    lv_obj_t *t5_peak_lbl       = nullptr;
    lv_obj_t *t5_val_psi        = nullptr;
    lv_obj_t *t5_duty_lbl       = nullptr;
    lv_obj_t *t5_bot_pill       = nullptr;
    lv_obj_t *t5_bot_lbl        = nullptr;

    // Tile 6: Dedicated Nitrous (N2O)
    lv_obj_t *t6_arc_psi        = nullptr;
    lv_obj_t *t6_arc_duty       = nullptr;
    lv_obj_t *t6_title          = nullptr;
    lv_obj_t *t6_peak_badge     = nullptr;
    lv_obj_t *t6_peak_lbl       = nullptr;
    lv_obj_t *t6_val_psi        = nullptr;
    lv_obj_t *t6_sol_lbl        = nullptr;
    lv_obj_t *t6_n2o_pill       = nullptr;
    lv_obj_t *t6_n2o_lbl        = nullptr;

    // Tile 7: Exhaust Manifold Backpressure / Turbo Drive (EMP)
    lv_obj_t *t7_arc_emp        = nullptr;
    lv_obj_t *t7_arc_boost      = nullptr;
    lv_obj_t *t7_title          = nullptr;
    lv_obj_t *t7_peak_badge     = nullptr;
    lv_obj_t *t7_peak_lbl       = nullptr;
    lv_obj_t *t7_val_emp        = nullptr;
    lv_obj_t *t7_ratio_lbl      = nullptr;
    lv_obj_t *t7_bot_pill       = nullptr;
    lv_obj_t *t7_bot_lbl        = nullptr;

    // Tile 8: Audi RS4 01E Drivetrain
    lv_obj_t *t8_ring_canvas    = nullptr;
    lv_obj_t *t8_arc_trans      = nullptr;
    lv_obj_t *t8_arc_diff       = nullptr;
    lv_obj_t *t8_title          = nullptr;
    lv_obj_t *t8_gear_box       = nullptr;
    lv_obj_t *t8_gear_lbl       = nullptr;
    lv_obj_t *t8_mph_lbl        = nullptr;
    lv_obj_t *t8_trans_lbl      = nullptr;
    lv_obj_t *t8_diff_lbl       = nullptr;
    lv_obj_t *t8_slip_bar       = nullptr;
    lv_obj_t *t8_slip_lbl       = nullptr;

    // Tile 9: Audi R8 4-Corner Mag-Ride
    lv_obj_t *t9_chassis_canvas = nullptr;
    lv_obj_t *t9_title          = nullptr;
    lv_obj_t *t9_corner_lbl[4]  = {}; // FL, FR, RL, RR text
    lv_obj_t *t9_mode_btn       = nullptr;
    lv_obj_t *t9_mode_lbl       = nullptr;
    uint8_t   t9_coil_20ma[4]   = {};
    int8_t    t9_ride_mm[4]     = {};

    // Tile 10: Orin Race Master
    lv_obj_t *t10_delta_pill    = nullptr;
    lv_obj_t *t10_delta_lbl     = nullptr;
    lv_obj_t *t10_g_canvas      = nullptr;
    lv_obj_t *t10_lat_lbl       = nullptr;
    lv_obj_t *t10_lon_lbl       = nullptr;
    lv_obj_t *t10_peak_g_lbl    = nullptr;
    lv_obj_t *t10_mark_btn      = nullptr;
    lv_obj_t *t10_mark_lbl      = nullptr;
    int16_t   t10_trail_lat[kGTrailLen] = {};
    int16_t   t10_trail_lon[kGTrailLen] = {};
    uint8_t   t10_trail_head    = 0;
    uint32_t  t10_last_trail_ms = 0;
    uint32_t  t10_mark_flash_until_ms = 0;

    // Tile 11: Dedicated Momentary Anomaly Logger Pad
    lv_obj_t *t11_ring_canvas   = nullptr;
    lv_obj_t *t11_title         = nullptr;
    lv_obj_t *t11_status_pill   = nullptr;
    lv_obj_t *t11_status_lbl    = nullptr;
    lv_obj_t *t11_pad_btns[4]   = {};
    lv_obj_t *t11_pad_lbls[4]   = {};
    lv_obj_t *t11_bot_pill      = nullptr;
    lv_obj_t *t11_bot_lbl       = nullptr;

    // Top-Layer Overlays (lv_layer_top)
    lv_obj_t *top_swipe_zone    = nullptr;
    lv_obj_t *peak_flash_ring   = nullptr;
    lv_obj_t *peak_flash_pill   = nullptr;
    uint32_t  peak_flash_until_ms = 0;

    // Momentary Anomaly Active / Logged Top Feedback Banner
    lv_obj_t *anom_ring         = nullptr;
    lv_obj_t *anom_pill         = nullptr;
    lv_obj_t *anom_lbl          = nullptr;

    // Global 6 Hz Perimeter Warning Strobe
    lv_obj_t *strobe_ring       = nullptr;
    lv_obj_t *strobe_pill       = nullptr;
    lv_obj_t *strobe_lbl        = nullptr;

    // Pod Setup Quick-Drawer (3x4 role selector P0..P11)
    lv_obj_t *drawer_panel      = nullptr;
    lv_obj_t *drawer_role_btns[MAYO_POD_COUNT] = {};
    lv_obj_t *drawer_role_lbls[MAYO_POD_COUNT] = {};
    lv_obj_t *drawer_theme_btns[3] = {};
    lv_obj_t *drawer_theme_lbls[3] = {};
    lv_obj_t *drawer_bri_slider = nullptr;
    lv_obj_t *drawer_bri_lbl    = nullptr;
    lv_obj_t *drawer_can_lbl    = nullptr;
    bool      drawer_open       = false;
};

// ============================================================================
// DIRTY-FLAG CACHE (AVOIDS UNNECESSARY LVGL INVALIDATIONS ON CORE 1)
// ============================================================================
struct MayoUiDirtyCache {
    bool              initialized = false;
    bool              night_mode  = false;
    uint8_t           active_tile = 0xFF;
    uint8_t           pod_role    = 0xFF;
    MayoThemePref     theme_pref  = MAYO_THEME_AUTO_CAN;
    uint8_t           brightness  = 0xFF;
    MayoAlarmCode     alarm       = MAYO_ALARM_NONE;
    bool              strobe_on   = false;
    bool              mark_flash  = false;
    bool              peak_flash  = false;

    mayo_can_boost_air_t   boost_air{};
    mayo_can_egt_rpm_t     egt_rpm{};
    mayo_can_vitals_t      vitals{};
    mayo_can_fuel_t        fuel{};
    mayo_can_injectables_t injectables{};
    mayo_can_drivetrain_t  drivetrain{};
    mayo_can_magride_t     magride{};
    mayo_can_racemaster_t  racemaster{};
    mayo_can_turbo_emp_t   turbo_emp{};

    uint16_t peak_boost_total_x10 = 0xFFFF;
    uint16_t peak_egt_hp_f        = 0xFFFF;
    uint16_t peak_oil_psi_x10     = 0xFFFF;
    uint16_t peak_wmi_flow_cc     = 0xFFFF;
    uint16_t peak_propane_psi     = 0xFFFF;
    uint16_t peak_nitrous_psi     = 0xFFFF;
    uint16_t peak_emp_psi_x10     = 0xFFFF;
    uint16_t peak_speed_mph_x10   = 0xFFFF;
    uint16_t peak_total_g_x100    = 0xFFFF;

    bool     anom_held            = false;
    bool     anom_flash           = false;
    uint8_t  anom_subsys          = 0xFF;
    uint16_t anom_count           = 0xFFFF;
    uint16_t anom_tenths          = 0xFFFF;
};

static MayoUiObjects    s_ui;
static MayoUiDirtyCache s_cache;
static bool             s_night_active = false;
static uint8_t          s_active_tile  = 0;

// Subsystem codes mapped to the 4 dedicated pads on Pod 11
static const uint8_t kPod11Subsys[4] = {
    MAYO_ANOM_BOOST_SURGE,
    MAYO_ANOM_WMI_FLOW,
    MAYO_ANOM_DRIVETRAIN,
    MAYO_ANOM_GENERAL_KNOCK
};

// Gesture tracking for top-bezel pull-down & drawer push-up
static lv_point_t s_swipe_start = {0, 0};
static bool       s_swipe_armed = false;
static lv_point_t s_drawer_drag_start = {0, 0};
static bool       s_drawer_drag_armed = false;

// Forward declarations
static void apply_active_palette(bool night_mode);
static void trigger_peak_reset_feedback();

static inline int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static uint32_t ui_millis_fallback() {
    return lv_tick_get();
}

// ============================================================================
// CUSTOM VECTOR RENDERING: RADIAL PERIMETER SCALES + PEAK MARKERS
// ============================================================================
static float value_to_angle_rad(int32_t val, int32_t min_v, int32_t max_v) {
    if (max_v <= min_v) return static_cast<float>(kArcStartDeg * M_PI / 180.0);
    float norm = static_cast<float>(clamp_i32(val, min_v, max_v) - min_v) /
                 static_cast<float>(max_v - min_v);
    float deg = static_cast<float>(kArcStartDeg) + norm * static_cast<float>(kArcSweepDeg);
    return static_cast<float>(deg * (M_PI / 180.0));
}

static void dial_scale_draw_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    lv_draw_ctx_t *draw_ctx = lv_event_get_draw_ctx(e);
    const DialScaleSpec *spec = static_cast<const DialScaleSpec *>(lv_event_get_user_data(e));
    if (!draw_ctx || !spec) return;

    const MayoPalette &pal = ui_theme_get_palette(s_night_active);
    const int cx = obj->coords.x1 + kCenter;
    const int cy = obj->coords.y1 + kCenter;

    // 1. Subtle precision perimeter hairline circle (R = 177)
    lv_draw_rect_dsc_t ring_dsc;
    lv_draw_rect_dsc_init(&ring_dsc);
    ring_dsc.bg_opa       = LV_OPA_TRANSP;
    ring_dsc.border_color = pal.dial_bezel_ring;
    ring_dsc.border_width = 2;
    ring_dsc.border_opa   = LV_OPA_70;
    ring_dsc.radius       = LV_RADIUS_CIRCLE;
    lv_area_t ring_area = {
        static_cast<lv_coord_t>(cx - 178),
        static_cast<lv_coord_t>(cy - 178),
        static_cast<lv_coord_t>(cx + 177),
        static_cast<lv_coord_t>(cy + 177)
    };
    lv_draw_rect(draw_ctx, &ring_dsc, &ring_area);

    // 2. Radial major + minor perimeter ticks (R = 165..175)
    const int total_ticks = spec->major_count * spec->minor_per_maj;
    lv_draw_line_dsc_t tick_dsc;
    lv_draw_line_dsc_init(&tick_dsc);
    tick_dsc.round_start = 1;
    tick_dsc.round_end   = 1;

    for (int i = 0; i <= total_ticks; ++i) {
        const bool is_major = (i % spec->minor_per_maj) == 0;
        const float frac = static_cast<float>(i) / static_cast<float>(total_ticks);
        const int32_t v = spec->min_val + static_cast<int32_t>(frac * (spec->max_val - spec->min_val));
        const float rad = static_cast<float>((kArcStartDeg + frac * kArcSweepDeg) * (M_PI / 180.0));
        const float cs = cosf(rad);
        const float sn = sinf(rad);

        const float r_outer = 175.0f;
        const float r_inner = is_major ? 165.0f : 170.0f;

        if (v >= spec->crit_start || v <= spec->low_crit_end) {
            tick_dsc.color = pal.crit_red;
            tick_dsc.opa   = LV_OPA_COVER;
        } else if (v >= spec->warn_start) {
            tick_dsc.color = pal.warn_amber;
            tick_dsc.opa   = LV_OPA_90;
        } else {
            tick_dsc.color = is_major ? pal.tick_major : pal.tick_minor;
            tick_dsc.opa   = is_major ? LV_OPA_COVER : LV_OPA_80;
        }
        tick_dsc.width = is_major ? 2 : 1;

        lv_point_t p1 = {
            static_cast<lv_coord_t>(lroundf(cx + cs * r_inner)),
            static_cast<lv_coord_t>(lroundf(cy + sn * r_inner))
        };
        lv_point_t p2 = {
            static_cast<lv_coord_t>(lroundf(cx + cs * r_outer)),
            static_cast<lv_coord_t>(lroundf(cy + sn * r_outer))
        };
        lv_draw_line(draw_ctx, &tick_dsc, &p1, &p2);
    }

    // 3. Radial Peak-Hold Needle Tick across the outer arc (R = 145..165)
    if (spec->show_peak && spec->peak_val > spec->min_val) {
        const float pk_rad = value_to_angle_rad(spec->peak_val, spec->min_val, spec->max_val);
        const float cs = cosf(pk_rad);
        const float sn = sinf(pk_rad);

        lv_draw_line_dsc_t pk_dsc;
        lv_draw_line_dsc_init(&pk_dsc);
        pk_dsc.color       = pal.peak_marker;
        pk_dsc.width       = 4;
        pk_dsc.opa         = LV_OPA_COVER;
        pk_dsc.round_start = 1;
        pk_dsc.round_end   = 1;

        lv_point_t p1 = {
            static_cast<lv_coord_t>(lroundf(cx + cs * 145.0f)),
            static_cast<lv_coord_t>(lroundf(cy + sn * 145.0f))
        };
        lv_point_t p2 = {
            static_cast<lv_coord_t>(lroundf(cx + cs * 165.0f)),
            static_cast<lv_coord_t>(lroundf(cy + sn * 165.0f))
        };
        lv_draw_line(draw_ctx, &pk_dsc, &p1, &p2);
    }
}

/** Subtle 360-degree perimeter bezel ring + cardinal ticks for non-270-arc tiles (Tiles 8..11) */
static void bezel_ring_draw_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    lv_draw_ctx_t *draw_ctx = lv_event_get_draw_ctx(e);
    if (!draw_ctx) return;

    const MayoPalette &pal = ui_theme_get_palette(s_night_active);
    const int cx = obj->coords.x1 + kCenter;
    const int cy = obj->coords.y1 + kCenter;

    lv_draw_rect_dsc_t ring_dsc;
    lv_draw_rect_dsc_init(&ring_dsc);
    ring_dsc.bg_opa       = LV_OPA_TRANSP;
    ring_dsc.border_color = pal.dial_bezel_ring;
    ring_dsc.border_width = 2;
    ring_dsc.border_opa   = LV_OPA_70;
    ring_dsc.radius       = LV_RADIUS_CIRCLE;
    lv_area_t ring_area = {
        static_cast<lv_coord_t>(cx - 178),
        static_cast<lv_coord_t>(cy - 178),
        static_cast<lv_coord_t>(cx + 177),
        static_cast<lv_coord_t>(cy + 177)
    };
    lv_draw_rect(draw_ctx, &ring_dsc, &ring_area);

    lv_draw_line_dsc_t tick_dsc;
    lv_draw_line_dsc_init(&tick_dsc);
    tick_dsc.opa = LV_OPA_60;

    for (int deg = 0; deg < 360; deg += 15) {
        const float rad = static_cast<float>(deg * (M_PI / 180.0));
        const float r_in = (deg % 45 == 0) ? 169.0f : 173.0f;
        tick_dsc.width = (deg % 45 == 0) ? 2 : 1;
        tick_dsc.color = (deg % 45 == 0) ? pal.tick_major : pal.tick_minor;
        lv_point_t p1 = {
            static_cast<lv_coord_t>(lroundf(cx + cosf(rad) * r_in)),
            static_cast<lv_coord_t>(lroundf(cy + sinf(rad) * r_in))
        };
        lv_point_t p2 = {
            static_cast<lv_coord_t>(lroundf(cx + cosf(rad) * 176.0f)),
            static_cast<lv_coord_t>(lroundf(cy + sinf(rad) * 176.0f))
        };
        lv_draw_line(draw_ctx, &tick_dsc, &p1, &p2);
    }
}

// ============================================================================
// TILE 9 CUSTOM VECTOR RENDERER: B5.5 PASSAT WAGON + 4-CORNER MAG-RIDE BARS
// ============================================================================
static void magride_chassis_draw_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    lv_draw_ctx_t *draw_ctx = lv_event_get_draw_ctx(e);
    if (!draw_ctx) return;

    bezel_ring_draw_cb(e);

    const MayoPalette &pal = ui_theme_get_palette(s_night_active);
    const int ox = obj->coords.x1;
    const int oy = obj->coords.y1;
    const int cx = ox + kCenter;
    const int cy = oy + kCenter - 10;

    // 1. Top-down 2004 VW Passat B5.5 Wagon Silhouette
    lv_draw_rect_dsc_t body_dsc;
    lv_draw_rect_dsc_init(&body_dsc);
    body_dsc.bg_color     = pal.card_bg;
    body_dsc.bg_opa       = LV_OPA_COVER;
    body_dsc.border_color = pal.arc_secondary;
    body_dsc.border_width = 2;
    body_dsc.radius       = 18;
    lv_area_t body_area = {
        static_cast<lv_coord_t>(cx - 32),
        static_cast<lv_coord_t>(cy - 70),
        static_cast<lv_coord_t>(cx + 32),
        static_cast<lv_coord_t>(cy + 70)
    };
    lv_draw_rect(draw_ctx, &body_dsc, &body_area);

    lv_draw_rect_dsc_t cabin_dsc;
    lv_draw_rect_dsc_init(&cabin_dsc);
    cabin_dsc.bg_color     = pal.dial_bg;
    cabin_dsc.bg_opa       = LV_OPA_80;
    cabin_dsc.border_color = pal.tick_major;
    cabin_dsc.border_width = 1;
    cabin_dsc.radius       = 8;
    lv_area_t cabin_area = {
        static_cast<lv_coord_t>(cx - 23),
        static_cast<lv_coord_t>(cy - 34),
        static_cast<lv_coord_t>(cx + 23),
        static_cast<lv_coord_t>(cy + 56)
    };
    lv_draw_rect(draw_ctx, &cabin_dsc, &cabin_area);

    lv_draw_line_dsc_t line_dsc;
    lv_draw_line_dsc_init(&line_dsc);
    line_dsc.color = pal.tick_major;
    line_dsc.width = 2;
    line_dsc.opa   = LV_OPA_70;

    lv_point_t fa1 = {static_cast<lv_coord_t>(cx - 42), static_cast<lv_coord_t>(cy - 42)};
    lv_point_t fa2 = {static_cast<lv_coord_t>(cx + 42), static_cast<lv_coord_t>(cy - 42)};
    lv_draw_line(draw_ctx, &line_dsc, &fa1, &fa2);

    lv_point_t ra1 = {static_cast<lv_coord_t>(cx - 42), static_cast<lv_coord_t>(cy + 42)};
    lv_point_t ra2 = {static_cast<lv_coord_t>(cx + 42), static_cast<lv_coord_t>(cy + 42)};
    lv_draw_line(draw_ctx, &line_dsc, &ra1, &ra2);

    lv_point_t ds1 = {static_cast<lv_coord_t>(cx), static_cast<lv_coord_t>(cy - 42)};
    lv_point_t ds2 = {static_cast<lv_coord_t>(cx), static_cast<lv_coord_t>(cy + 42)};
    lv_draw_line(draw_ctx, &line_dsc, &ds1, &ds2);

    lv_draw_rect_dsc_t tire_dsc;
    lv_draw_rect_dsc_init(&tire_dsc);
    tire_dsc.bg_color     = pal.arc_track;
    tire_dsc.bg_opa       = LV_OPA_COVER;
    tire_dsc.border_color = pal.text_secondary;
    tire_dsc.border_width = 1;
    tire_dsc.radius       = 3;

    const int tire_dx[4] = {-42, +34, -42, +34};
    const int tire_dy[4] = {-54, -54, +30, +30};
    for (int i = 0; i < 4; ++i) {
        lv_area_t ta = {
            static_cast<lv_coord_t>(cx + tire_dx[i]),
            static_cast<lv_coord_t>(cy + tire_dy[i]),
            static_cast<lv_coord_t>(cx + tire_dx[i] + 8),
            static_cast<lv_coord_t>(cy + tire_dy[i] + 22)
        };
        lv_draw_rect(draw_ctx, &tire_dsc, &ta);
    }

    // 2. Four Vertical Bi-Directional Ride-Height + Damper mA Bar Pairs
    const int pair_x[4] = {98, 239, 98, 239};
    const int pair_y[4] = {88,  88, 176, 176};
    const int bar_h     = 58;

    lv_draw_rect_dsc_t track_dsc;
    lv_draw_rect_dsc_init(&track_dsc);
    track_dsc.bg_color     = pal.arc_track;
    track_dsc.bg_opa       = LV_OPA_COVER;
    track_dsc.border_color = pal.card_border;
    track_dsc.border_width = 1;
    track_dsc.radius       = 3;

    lv_draw_rect_dsc_t fill_dsc;
    lv_draw_rect_dsc_init(&fill_dsc);
    fill_dsc.bg_opa = LV_OPA_COVER;
    fill_dsc.radius = 2;

    for (int c = 0; c < 4; ++c) {
        const int bx = ox + pair_x[c];
        const int by = oy + pair_y[c];
        const int mid_y = by + bar_h / 2;

        const int rh_x = (c % 2 == 0) ? bx : (bx + 14);
        const int ma_x = (c % 2 == 0) ? (bx + 14) : bx;

        lv_area_t rh_track = {
            static_cast<lv_coord_t>(rh_x),
            static_cast<lv_coord_t>(by),
            static_cast<lv_coord_t>(rh_x + 9),
            static_cast<lv_coord_t>(by + bar_h)
        };
        lv_area_t ma_track = {
            static_cast<lv_coord_t>(ma_x),
            static_cast<lv_coord_t>(by),
            static_cast<lv_coord_t>(ma_x + 9),
            static_cast<lv_coord_t>(by + bar_h)
        };
        lv_draw_rect(draw_ctx, &track_dsc, &rh_track);
        lv_draw_rect(draw_ctx, &track_dsc, &ma_track);

        int32_t mm = clamp_i32(s_ui.t9_ride_mm[c], -30, 30);
        int32_t dy_px = (mm * (bar_h / 2 - 2)) / 30;
        fill_dsc.bg_color = (abs(mm) > 20) ? pal.warn_amber : pal.arc_secondary;
        lv_area_t rh_fill;
        rh_fill.x1 = static_cast<lv_coord_t>(rh_x + 1);
        rh_fill.x2 = static_cast<lv_coord_t>(rh_x + 8);
        if (dy_px >= 0) {
            rh_fill.y1 = static_cast<lv_coord_t>(mid_y - dy_px);
            rh_fill.y2 = static_cast<lv_coord_t>(mid_y);
        } else {
            rh_fill.y1 = static_cast<lv_coord_t>(mid_y);
            rh_fill.y2 = static_cast<lv_coord_t>(mid_y - dy_px);
        }
        lv_draw_rect(draw_ctx, &fill_dsc, &rh_fill);

        lv_point_t z1 = {static_cast<lv_coord_t>(rh_x - 2), static_cast<lv_coord_t>(mid_y)};
        lv_point_t z2 = {static_cast<lv_coord_t>(rh_x + 11), static_cast<lv_coord_t>(mid_y)};
        line_dsc.color = pal.text_primary;
        line_dsc.width = 1;
        lv_draw_line(draw_ctx, &line_dsc, &z1, &z2);

        int32_t ma_pct = clamp_i32(s_ui.t9_coil_20ma[c], 0, 100);
        int32_t ma_px  = (ma_pct * (bar_h - 2)) / 100;
        fill_dsc.bg_color = (ma_pct >= 75) ? pal.crit_red : pal.arc_primary;
        if (ma_px > 0) {
            lv_area_t ma_fill = {
                static_cast<lv_coord_t>(ma_x + 1),
                static_cast<lv_coord_t>(by + bar_h - 1 - ma_px),
                static_cast<lv_coord_t>(ma_x + 8),
                static_cast<lv_coord_t>(by + bar_h - 1)
            };
            lv_draw_rect(draw_ctx, &fill_dsc, &ma_fill);
        }
    }
}

// ============================================================================
// TILE 10 CUSTOM VECTOR RENDERER: 2D G-FORCE FRICTION CIRCLE (1.5G RINGS + TRAIL)
// ============================================================================
static void g_circle_draw_cb(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    lv_draw_ctx_t *draw_ctx = lv_event_get_draw_ctx(e);
    if (!draw_ctx) return;

    bezel_ring_draw_cb(e);

    const MayoPalette &pal = ui_theme_get_palette(s_night_active);
    const int cx = obj->coords.x1 + kCenter;
    const int cy = obj->coords.y1 + kCenter - 6;
    const int max_r = 70; // 1.50G outer ring radius

    lv_draw_rect_dsc_t ring_dsc;
    lv_draw_rect_dsc_init(&ring_dsc);
    ring_dsc.bg_color = pal.card_bg;
    ring_dsc.radius   = LV_RADIUS_CIRCLE;

    const int radii[3] = {70, 46, 23};
    for (int i = 0; i < 3; ++i) {
        ring_dsc.bg_opa       = (i == 0) ? LV_OPA_60 : LV_OPA_TRANSP;
        ring_dsc.border_color = (i == 0) ? pal.arc_secondary : pal.tick_minor;
        ring_dsc.border_width = (i == 0) ? 2 : 1;
        ring_dsc.border_opa   = LV_OPA_90;
        lv_area_t ra = {
            static_cast<lv_coord_t>(cx - radii[i]),
            static_cast<lv_coord_t>(cy - radii[i]),
            static_cast<lv_coord_t>(cx + radii[i]),
            static_cast<lv_coord_t>(cy + radii[i])
        };
        lv_draw_rect(draw_ctx, &ring_dsc, &ra);
    }

    lv_draw_line_dsc_t ch_dsc;
    lv_draw_line_dsc_init(&ch_dsc);
    ch_dsc.color = pal.tick_minor;
    ch_dsc.width = 1;
    ch_dsc.opa   = LV_OPA_70;
    lv_point_t h1 = {static_cast<lv_coord_t>(cx - max_r), static_cast<lv_coord_t>(cy)};
    lv_point_t h2 = {static_cast<lv_coord_t>(cx + max_r), static_cast<lv_coord_t>(cy)};
    lv_point_t v1 = {static_cast<lv_coord_t>(cx), static_cast<lv_coord_t>(cy - max_r)};
    lv_point_t v2 = {static_cast<lv_coord_t>(cx), static_cast<lv_coord_t>(cy + max_r)};
    lv_draw_line(draw_ctx, &ch_dsc, &h1, &h2);
    lv_draw_line(draw_ctx, &ch_dsc, &v1, &v2);

    lv_draw_rect_dsc_t dot_dsc;
    lv_draw_rect_dsc_init(&dot_dsc);
    dot_dsc.radius = LV_RADIUS_CIRCLE;
    dot_dsc.border_width = 0;

    for (int k = 1; k <= kGTrailLen; ++k) {
        const uint8_t idx = static_cast<uint8_t>((s_ui.t10_trail_head + k) % kGTrailLen);
        int32_t lat = clamp_i32(s_ui.t10_trail_lat[idx], -165, 165);
        int32_t lon = clamp_i32(s_ui.t10_trail_lon[idx], -165, 165);
        const int px = cx + (lat * max_r) / 150;
        const int py = cy - (lon * max_r) / 150;

        const bool is_head = (k == kGTrailLen);
        const int r = is_head ? 7 : (2 + (k * 3) / kGTrailLen);
        dot_dsc.bg_color = is_head ? pal.arc_primary : pal.arc_secondary;
        dot_dsc.bg_opa   = is_head ? static_cast<lv_opa_t>(LV_OPA_COVER)
                                   : static_cast<lv_opa_t>(25 + (k * 160) / kGTrailLen);

        if (is_head) {
            lv_draw_rect_dsc_t halo_dsc = dot_dsc;
            halo_dsc.bg_opa       = LV_OPA_30;
            halo_dsc.border_color = pal.text_primary;
            halo_dsc.border_width = 2;
            halo_dsc.border_opa   = LV_OPA_COVER;
            lv_area_t ha = {
                static_cast<lv_coord_t>(px - 11),
                static_cast<lv_coord_t>(py - 11),
                static_cast<lv_coord_t>(px + 11),
                static_cast<lv_coord_t>(py + 11)
            };
            lv_draw_rect(draw_ctx, &halo_dsc, &ha);
        }

        lv_area_t da = {
            static_cast<lv_coord_t>(px - r),
            static_cast<lv_coord_t>(py - r),
            static_cast<lv_coord_t>(px + r),
            static_cast<lv_coord_t>(py + r)
        };
        lv_draw_rect(draw_ctx, &dot_dsc, &da);
    }
}

// ============================================================================
// SHARED WIDGET HELPERS & MOMENTARY ANOMALY CALLBACK
// ============================================================================
static lv_obj_t *make_fullscreen_draw_layer(lv_obj_t *parent, lv_event_cb_t draw_cb, void *user_data) {
    lv_obj_t *layer = lv_obj_create(parent);
    lv_obj_remove_style_all(layer);
    lv_obj_set_size(layer, kDispSize, kDispSize);
    lv_obj_center(layer);
    lv_obj_clear_flag(layer, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(layer, draw_cb, LV_EVENT_DRAW_MAIN_END, user_data);
    return layer;
}

static lv_obj_t *make_concentric_arc(lv_obj_t *parent, int dia, int width, int32_t min_v, int32_t max_v) {
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_size(arc, dia, dia);
    lv_obj_center(arc);
    lv_arc_set_rotation(arc, kArcStartDeg);
    lv_arc_set_bg_angles(arc, 0, kArcSweepDeg);
    lv_arc_set_range(arc, static_cast<int16_t>(min_v), static_cast<int16_t>(max_v));
    lv_arc_set_value(arc, static_cast<int16_t>(min_v));
    lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_arc_width(arc, width, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    return arc;
}

static lv_obj_t *make_pill_card(lv_obj_t *parent, int w, int h, int x_ofs, int y_ofs, int radius = 14) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, w, h);
    lv_obj_align(card, LV_ALIGN_CENTER, x_ofs, y_ofs);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, radius, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, const char *init_txt,
                            lv_align_t align, int x_ofs, int y_ofs) {
    lv_obj_t *lbl = lv_label_create(parent);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_letter_space(lbl, 1, 0);
    lv_label_set_text(lbl, init_txt);
    lv_obj_align(lbl, align, x_ofs, y_ofs);
    return lbl;
}

/**
 * True Momentary Anomaly Button Handler:
 *   - LV_EVENT_PRESSED  -> immediate CAN rising-edge tag (dur=0) + live millisecond timer
 *   - LV_EVENT_RELEASED / LV_EVENT_PRESS_LOST -> falling-edge CAN tag with exact hold duration
 */
static void anomaly_momentary_btn_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    uintptr_t subsys = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
    if (code == LV_EVENT_PRESSED) {
        mayoState().beginAnomalyMoment(static_cast<uint8_t>(subsys), ui_millis_fallback());
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        mayoState().endAnomalyMoment(ui_millis_fallback());
    }
}

static void add_tile_momentary_anom_btn(lv_obj_t *tile, uint8_t pod_idx, int y_ofs = +144) {
    lv_obj_t *btn = lv_btn_create(tile);
    lv_obj_set_size(btn, 112, 28);
    lv_obj_align(btn, LV_ALIGN_CENTER, 0, y_ofs);
    lv_obj_set_style_radius(btn, 14, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(btn, anomaly_momentary_btn_cb, LV_EVENT_ALL,
                        reinterpret_cast<void *>(static_cast<uintptr_t>(pod_idx)));

    lv_obj_t *lbl = make_label(btn, &ui_font_din_18, "! ANOM", LV_ALIGN_CENTER, 0, 0);
    s_ui.tile_anom_btns[pod_idx] = btn;
    s_ui.tile_anom_lbls[pod_idx] = lbl;
}

// ============================================================================
// EVENT CALLBACKS: GESTURES, LONG PRESS, TACTILE BUTTONS, SETUP DRAWER
// ============================================================================
static void tile_long_press_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_LONG_PRESSED) {
        if (!s_ui.drawer_open) {
            mayoState().resetPeaks(true);
            trigger_peak_reset_feedback();
        }
    }
}

static void tileview_changed_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) return;
    lv_obj_t *active_obj = lv_tileview_get_tile_act(s_ui.tileview);
    for (uint8_t i = 0; i < MAYO_POD_COUNT; ++i) {
        if (s_ui.tiles[i] == active_obj) {
            s_active_tile = i;
            break;
        }
    }
}

static void top_bezel_gesture_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev) return;

    lv_point_t pt;
    lv_indev_get_point(indev, &pt);

    if (code == LV_EVENT_PRESSED) {
        s_swipe_start = pt;
        s_swipe_armed = true;
    } else if (code == LV_EVENT_PRESSING && s_swipe_armed) {
        if ((pt.y - s_swipe_start.y) > 22 && abs(pt.x - s_swipe_start.x) < 60) {
            s_swipe_armed = false;
            ui_gauges_set_drawer_open(true, true);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        s_swipe_armed = false;
    } else if (code == LV_EVENT_SHORT_CLICKED) {
        if (abs(pt.x - kCenter) < 48 && pt.y < 24) {
            ui_gauges_set_drawer_open(!s_ui.drawer_open, true);
        }
    }
}

static void drawer_drag_close_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev) return;

    lv_point_t pt;
    lv_indev_get_point(indev, &pt);

    if (code == LV_EVENT_PRESSED) {
        s_drawer_drag_start = pt;
        s_drawer_drag_armed = true;
    } else if (code == LV_EVENT_PRESSING && s_drawer_drag_armed) {
        if ((s_drawer_drag_start.y - pt.y) > 32) {
            s_drawer_drag_armed = false;
            ui_gauges_set_drawer_open(false, true);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        s_drawer_drag_armed = false;
    }
}

static void magride_mode_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        MayoTelemetrySnapshot snap = mayoState().snapshot(ui_millis_fallback());
        uint8_t next_mode = static_cast<uint8_t>((snap.racemaster.susp_ai_mode + 1U) % MAYO_SUSP_MODE_COUNT);
        mayoState().sendCommand(MAYO_CMD_STEP_MAGRIDE, next_mode);
    }
}

static void mark_log_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        mayoState().sendCommand(MAYO_CMD_DROP_LOG_MARKER, 1);
        s_ui.t10_mark_flash_until_ms = ui_millis_fallback() + 650U;
    }
}

static void drawer_role_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    uintptr_t role = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
    mayoState().setPodRole(static_cast<uint8_t>(role), true);
    ui_gauges_select_tile(static_cast<uint8_t>(role), LV_ANIM_ON);
}

static void drawer_theme_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    uintptr_t pref = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
    mayoState().setThemePref(static_cast<MayoThemePref>(pref), true);
}

static void drawer_bri_slider_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) return;
    int32_t v = lv_slider_get_value(s_ui.drawer_bri_slider);
    mayoState().setBrightnessPct(static_cast<uint8_t>(v), true);
}

static void drawer_reset_peaks_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    mayoState().resetPeaks(true);
    trigger_peak_reset_feedback();
}

static void drawer_close_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    ui_gauges_set_drawer_open(false, true);
}

static void trigger_peak_reset_feedback() {
    s_ui.peak_flash_until_ms = ui_millis_fallback() + 450U;
}

static void drawer_anim_y_cb(void *var, int32_t y) {
    lv_obj_set_y(static_cast<lv_obj_t *>(var), static_cast<lv_coord_t>(y));
}

static void drawer_hide_ready_cb(lv_anim_t *a) {
    lv_obj_add_flag(static_cast<lv_obj_t *>(a->var), LV_OBJ_FLAG_HIDDEN);
}

// ============================================================================
// BUILD INDIVIDUAL TILES (0 .. 11)
// ============================================================================
static void build_tile_0_boost(lv_obj_t *tile) {
    s_ui.dial_specs[0] = {0, 700, 480, 580, INT32_MIN, 7, 4, 0, true};
    s_ui.dial_overlays[0] = make_fullscreen_draw_layer(tile, dial_scale_draw_cb, &s_ui.dial_specs[0]);

    s_ui.t0_arc_total  = make_concentric_arc(tile, kOuterArcDia, 16, 0, 700);
    s_ui.t0_arc_lp     = make_concentric_arc(tile, kInnerArcDia, 9,  0, 450);
    s_ui.t0_title      = make_label(tile, &ui_font_din_18, "BOOST PSI", LV_ALIGN_CENTER, 0, -98);

    s_ui.t0_peak_badge = make_pill_card(tile, 134, 28, 0, -68, 14);
    s_ui.t0_peak_lbl   = make_label(s_ui.t0_peak_badge, &ui_font_din_22, "PK 0.0", LV_ALIGN_CENTER, 0, 0);

    s_ui.t0_val_total  = make_label(tile, &ui_font_din_92, "0.0", LV_ALIGN_CENTER, 0, -8);
    s_ui.t0_lp_lbl     = make_label(tile, &ui_font_din_22, "LP 0.0 PSI", LV_ALIGN_CENTER, 0, +50);

    s_ui.t0_bot_pill   = make_pill_card(tile, 186, 32, 0, +92, 16);
    s_ui.t0_bot_lbl    = make_label(s_ui.t0_bot_pill, &ui_font_din_22, "71.5kPa  68F", LV_ALIGN_CENTER, 0, 0);

    add_tile_momentary_anom_btn(tile, 0);
}

static void build_tile_1_egt(lv_obj_t *tile) {
    s_ui.dial_specs[1] = {200, 1800, 1250, 1500, INT32_MIN, 8, 4, 200, true};
    s_ui.dial_overlays[1] = make_fullscreen_draw_layer(tile, dial_scale_draw_cb, &s_ui.dial_specs[1]);

    s_ui.t1_arc_hp     = make_concentric_arc(tile, kOuterArcDia, 16, 200, 1800);
    s_ui.t1_arc_lp     = make_concentric_arc(tile, kInnerArcDia, 9,  200, 1800);
    s_ui.t1_title      = make_label(tile, &ui_font_din_18, "EGT DEG F", LV_ALIGN_CENTER, 0, -98);

    s_ui.t1_peak_badge = make_pill_card(tile, 138, 28, 0, -68, 14);
    s_ui.t1_peak_lbl   = make_label(s_ui.t1_peak_badge, &ui_font_din_22, "PK 310", LV_ALIGN_CENTER, 0, 0);

    s_ui.t1_val_hp     = make_label(tile, &ui_font_din_92, "310", LV_ALIGN_CENTER, 0, -8);
    s_ui.t1_delta_lbl  = make_label(tile, &ui_font_din_22, "LP 265  +45F", LV_ALIGN_CENTER, 0, +50);

    s_ui.t1_bot_pill   = make_pill_card(tile, 186, 32, 0, +92, 16);
    s_ui.t1_bot_lbl    = make_label(s_ui.t1_bot_pill, &ui_font_din_22, "0 RPM  92F", LV_ALIGN_CENTER, 0, 0);

    add_tile_momentary_anom_btn(tile, 1);
}

static void build_tile_2_vitals(lv_obj_t *tile) {
    s_ui.dial_specs[2] = {0, 1000, INT32_MAX, INT32_MAX, 150, 5, 4, 0, true};
    s_ui.dial_overlays[2] = make_fullscreen_draw_layer(tile, dial_scale_draw_cb, &s_ui.dial_specs[2]);

    s_ui.t2_arc_oil    = make_concentric_arc(tile, kOuterArcDia, 16, 0, 1000);
    s_ui.t2_title      = make_label(tile, &ui_font_din_22, "OIL PSI", LV_ALIGN_CENTER, 0, -104);
    s_ui.t2_peak_lbl   = make_label(tile, &ui_font_din_18, "PK 0.0", LV_ALIGN_CENTER, 0, -78);

    s_ui.t2_val_oil    = make_label(tile, &ui_font_din_92, "0.0", LV_ALIGN_CENTER, 0, -22);

    s_ui.t2_card_left  = make_pill_card(tile, 118, 38, -62, +50, 12);
    s_ui.t2_oil_t_lbl  = make_label(s_ui.t2_card_left, &ui_font_din_22, "OIL 175", LV_ALIGN_CENTER, 0, 0);

    s_ui.t2_card_right = make_pill_card(tile, 118, 38, +62, +50, 12);
    s_ui.t2_clt_t_lbl  = make_label(s_ui.t2_card_right, &ui_font_din_22, "CLT 182", LV_ALIGN_CENTER, 0, 0);

    s_ui.t2_batt_pill  = make_pill_card(tile, 172, 30, 0, +96, 15);
    s_ui.t2_batt_lbl   = make_label(s_ui.t2_batt_pill, &ui_font_din_22, "13.9 V", LV_ALIGN_CENTER, 0, 0);

    add_tile_momentary_anom_btn(tile, 2);
}

static void build_tile_3_fuel(lv_obj_t *tile) {
    s_ui.dial_specs[3] = {650, 1600, INT32_MAX, INT32_MAX, 800, 5, 4, 650, false};
    s_ui.dial_overlays[3] = make_fullscreen_draw_layer(tile, dial_scale_draw_cb, &s_ui.dial_specs[3]);

    s_ui.t3_arc_lambda = make_concentric_arc(tile, kOuterArcDia, 16, 650, 1600);
    s_ui.t3_title      = make_label(tile, &ui_font_din_22, "LAMBDA", LV_ALIGN_CENTER, 0, -104);
    s_ui.t3_sub_state  = make_label(tile, &ui_font_din_18, "LEAN", LV_ALIGN_CENTER, 0, -78);

    s_ui.t3_val_lambda = make_label(tile, &ui_font_din_92, "1.35", LV_ALIGN_CENTER, 0, -22);

    s_ui.t3_card_left  = make_pill_card(tile, 118, 38, -62, +50, 12);
    s_ui.t3_tandem_lbl = make_label(s_ui.t3_card_left, &ui_font_din_22, "TDM 0P", LV_ALIGN_CENTER, 0, 0);

    s_ui.t3_card_right = make_pill_card(tile, 118, 38, +62, +50, 12);
    s_ui.t3_lift_lbl   = make_label(s_ui.t3_card_right, &ui_font_din_22, "LFT 8.5", LV_ALIGN_CENTER, 0, 0);

    s_ui.t3_fuel_pill  = make_pill_card(tile, 174, 30, 0, +96, 15);
    s_ui.t3_fuel_t_lbl = make_label(s_ui.t3_fuel_pill, &ui_font_din_22, "FUEL 74F", LV_ALIGN_CENTER, 0, 0);

    add_tile_momentary_anom_btn(tile, 3);
}

static void build_tile_4_wmi(lv_obj_t *tile) {
    // Dedicated Water-Methanol Pod: Outer 0..2000 cc/min, Inner 0..100% Pump Duty
    s_ui.dial_specs[4] = {0, 2000, 1550, 1800, INT32_MIN, 5, 4, 0, true};
    s_ui.dial_overlays[4] = make_fullscreen_draw_layer(tile, dial_scale_draw_cb, &s_ui.dial_specs[4]);

    s_ui.t4_arc_flow   = make_concentric_arc(tile, kOuterArcDia, 16, 0, 2000);
    s_ui.t4_arc_duty   = make_concentric_arc(tile, kInnerArcDia, 9,  0, 100);
    s_ui.t4_title      = make_label(tile, &ui_font_din_18, "WMI CC/MIN", LV_ALIGN_CENTER, 0, -98);

    s_ui.t4_peak_badge = make_pill_card(tile, 142, 28, 0, -68, 14);
    s_ui.t4_peak_lbl   = make_label(s_ui.t4_peak_badge, &ui_font_din_22, "PK 0", LV_ALIGN_CENTER, 0, 0);

    s_ui.t4_val_flow   = make_label(tile, &ui_font_din_92, "0", LV_ALIGN_CENTER, 0, -8);
    s_ui.t4_duty_lbl   = make_label(tile, &ui_font_din_22, "DUTY 0%", LV_ALIGN_CENTER, 0, +50);

    s_ui.t4_bot_pill   = make_pill_card(tile, 186, 32, 0, +92, 16);
    s_ui.t4_bot_lbl    = make_label(s_ui.t4_bot_pill, &ui_font_din_22, "TANK 94%  OK", LV_ALIGN_CENTER, 0, 0);

    add_tile_momentary_anom_btn(tile, 4);
}

static void build_tile_5_propane(lv_obj_t *tile) {
    // Dedicated Propane Pod: Outer 0..300 PSI, Inner 0..100% Vapor Stage Duty
    s_ui.dial_specs[5] = {0, 300, 230, 265, 80, 6, 4, 185, true};
    s_ui.dial_overlays[5] = make_fullscreen_draw_layer(tile, dial_scale_draw_cb, &s_ui.dial_specs[5]);

    s_ui.t5_arc_psi    = make_concentric_arc(tile, kOuterArcDia, 16, 0, 300);
    s_ui.t5_arc_duty   = make_concentric_arc(tile, kInnerArcDia, 9,  0, 100);
    s_ui.t5_title      = make_label(tile, &ui_font_din_18, "PROPANE PSI", LV_ALIGN_CENTER, 0, -98);

    s_ui.t5_peak_badge = make_pill_card(tile, 142, 28, 0, -68, 14);
    s_ui.t5_peak_lbl   = make_label(s_ui.t5_peak_badge, &ui_font_din_22, "PK 185", LV_ALIGN_CENTER, 0, 0);

    s_ui.t5_val_psi    = make_label(tile, &ui_font_din_92, "185", LV_ALIGN_CENTER, 0, -8);
    s_ui.t5_duty_lbl   = make_label(tile, &ui_font_din_22, "STAGE 0%", LV_ALIGN_CENTER, 0, +50);

    s_ui.t5_bot_pill   = make_pill_card(tile, 186, 32, 0, +92, 16);
    s_ui.t5_bot_lbl    = make_label(s_ui.t5_bot_pill, &ui_font_din_22, "STBY  86F", LV_ALIGN_CENTER, 0, 0);

    add_tile_momentary_anom_btn(tile, 5);
}

static void build_tile_6_nitrous(lv_obj_t *tile) {
    // Dedicated Nitrous Pod: Outer 0..1400 PSI (sweet spot 900-1050), Inner 0..100% Solenoid Duty
    s_ui.dial_specs[6] = {0, 1400, 1100, 1200, 750, 7, 4, 960, true};
    s_ui.dial_overlays[6] = make_fullscreen_draw_layer(tile, dial_scale_draw_cb, &s_ui.dial_specs[6]);

    s_ui.t6_arc_psi    = make_concentric_arc(tile, kOuterArcDia, 16, 0, 1400);
    s_ui.t6_arc_duty   = make_concentric_arc(tile, kInnerArcDia, 9,  0, 100);
    s_ui.t6_title      = make_label(tile, &ui_font_din_18, "NITROUS PSI", LV_ALIGN_CENTER, 0, -98);

    s_ui.t6_peak_badge = make_pill_card(tile, 146, 28, 0, -68, 14);
    s_ui.t6_peak_lbl   = make_label(s_ui.t6_peak_badge, &ui_font_din_22, "PK 960", LV_ALIGN_CENTER, 0, 0);

    s_ui.t6_val_psi    = make_label(tile, &ui_font_din_92, "960", LV_ALIGN_CENTER, 0, -8);
    s_ui.t6_sol_lbl    = make_label(tile, &ui_font_din_22, "SOL 0%  86F", LV_ALIGN_CENTER, 0, +50);

    s_ui.t6_n2o_pill   = make_pill_card(tile, 186, 32, 0, +92, 16);
    s_ui.t6_n2o_lbl    = make_label(s_ui.t6_n2o_pill, &ui_font_din_22, "N2O SAFE", LV_ALIGN_CENTER, 0, 0);

    add_tile_momentary_anom_btn(tile, 6);
}

static void build_tile_7_emp(lv_obj_t *tile) {
    // Exhaust Manifold Drive Pressure (EMP): Outer 0..100.0 PSI, Inner 0..70.0 PSI Boost
    s_ui.dial_specs[7] = {0, 1000, 720, 850, INT32_MIN, 5, 4, 18, true};
    s_ui.dial_overlays[7] = make_fullscreen_draw_layer(tile, dial_scale_draw_cb, &s_ui.dial_specs[7]);

    s_ui.t7_arc_emp    = make_concentric_arc(tile, kOuterArcDia, 16, 0, 1000);
    s_ui.t7_arc_boost  = make_concentric_arc(tile, kInnerArcDia, 9,  0, 700);
    s_ui.t7_title      = make_label(tile, &ui_font_din_18, "EXH EMP PSI", LV_ALIGN_CENTER, 0, -98);

    s_ui.t7_peak_badge = make_pill_card(tile, 142, 28, 0, -68, 14);
    s_ui.t7_peak_lbl   = make_label(s_ui.t7_peak_badge, &ui_font_din_22, "PK 1.8", LV_ALIGN_CENTER, 0, 0);

    s_ui.t7_val_emp    = make_label(tile, &ui_font_din_92, "1.8", LV_ALIGN_CENTER, 0, -8);
    s_ui.t7_ratio_lbl  = make_label(tile, &ui_font_din_22, "DRV 1.15:1", LV_ALIGN_CENTER, 0, +50);

    s_ui.t7_bot_pill   = make_pill_card(tile, 186, 32, 0, +92, 16);
    s_ui.t7_bot_lbl    = make_label(s_ui.t7_bot_pill, &ui_font_din_22, "ALT 9390 FT", LV_ALIGN_CENTER, 0, 0);

    add_tile_momentary_anom_btn(tile, 7);
}

static void build_tile_8_drivetrain(lv_obj_t *tile) {
    s_ui.t8_ring_canvas = make_fullscreen_draw_layer(tile, bezel_ring_draw_cb, nullptr);

    // Left opposing arc: Audi RS4 01E Gearbox Temp
    s_ui.t8_arc_trans = lv_arc_create(tile);
    lv_obj_set_size(s_ui.t8_arc_trans, 322, 322);
    lv_obj_center(s_ui.t8_arc_trans);
    lv_arc_set_rotation(s_ui.t8_arc_trans, 132);
    lv_arc_set_bg_angles(s_ui.t8_arc_trans, 0, 96);
    lv_arc_set_mode(s_ui.t8_arc_trans, LV_ARC_MODE_REVERSE);
    lv_arc_set_range(s_ui.t8_arc_trans, 60, 280);
    lv_arc_set_value(s_ui.t8_arc_trans, 148);
    lv_obj_remove_style(s_ui.t8_arc_trans, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(s_ui.t8_arc_trans, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_arc_width(s_ui.t8_arc_trans, 14, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_ui.t8_arc_trans, 14, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_ui.t8_arc_trans, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(s_ui.t8_arc_trans, true, LV_PART_INDICATOR);

    // Right opposing arc: Rear Diff Temp
    s_ui.t8_arc_diff = lv_arc_create(tile);
    lv_obj_set_size(s_ui.t8_arc_diff, 322, 322);
    lv_obj_center(s_ui.t8_arc_diff);
    lv_arc_set_rotation(s_ui.t8_arc_diff, 312);
    lv_arc_set_bg_angles(s_ui.t8_arc_diff, 0, 96);
    lv_arc_set_mode(s_ui.t8_arc_diff, LV_ARC_MODE_REVERSE);
    lv_arc_set_range(s_ui.t8_arc_diff, 60, 280);
    lv_arc_set_value(s_ui.t8_arc_diff, 134);
    lv_obj_remove_style(s_ui.t8_arc_diff, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(s_ui.t8_arc_diff, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_arc_width(s_ui.t8_arc_diff, 14, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_ui.t8_arc_diff, 14, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_ui.t8_arc_diff, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(s_ui.t8_arc_diff, true, LV_PART_INDICATOR);

    s_ui.t8_title   = make_label(tile, &ui_font_din_18, "01E DRIVETRAIN", LV_ALIGN_CENTER, 0, -124);
    s_ui.t8_mph_lbl = make_label(tile, &ui_font_din_32, "0 MPH", LV_ALIGN_CENTER, 0, -88);

    s_ui.t8_gear_box = make_pill_card(tile, 102, 108, 0, -8, 18);
    lv_obj_set_style_border_width(s_ui.t8_gear_box, 2, 0);
    s_ui.t8_gear_lbl = make_label(s_ui.t8_gear_box, &ui_font_din_92, "N", LV_ALIGN_CENTER, 0, 0);

    s_ui.t8_trans_lbl = make_label(tile, &ui_font_din_22, "01E\n148F", LV_ALIGN_CENTER, -100, -8);
    lv_obj_set_style_text_align(s_ui.t8_trans_lbl, LV_TEXT_ALIGN_CENTER, 0);

    s_ui.t8_diff_lbl  = make_label(tile, &ui_font_din_22, "DIF\n134F", LV_ALIGN_CENTER, +100, -8);
    lv_obj_set_style_text_align(s_ui.t8_diff_lbl, LV_TEXT_ALIGN_CENTER, 0);

    s_ui.t8_slip_bar = lv_bar_create(tile);
    lv_obj_set_size(s_ui.t8_slip_bar, 180, 11);
    lv_obj_align(s_ui.t8_slip_bar, LV_ALIGN_CENTER, 0, +70);
    lv_bar_set_range(s_ui.t8_slip_bar, 0, 50);
    lv_bar_set_value(s_ui.t8_slip_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_radius(s_ui.t8_slip_bar, 5, LV_PART_MAIN);
    lv_obj_set_style_radius(s_ui.t8_slip_bar, 5, LV_PART_INDICATOR);

    s_ui.t8_slip_lbl = make_label(tile, &ui_font_din_22, "SLIP 0%  PK 0", LV_ALIGN_CENTER, 0, +98);

    add_tile_momentary_anom_btn(tile, 8);
}

static void build_tile_9_magride(lv_obj_t *tile) {
    s_ui.t9_chassis_canvas = make_fullscreen_draw_layer(tile, magride_chassis_draw_cb, nullptr);
    s_ui.t9_title = make_label(tile, &ui_font_din_22, "R8 MAG-RIDE", LV_ALIGN_CENTER, 0, -124);

    const int lbl_x[4] = {-118, +118, -118, +118};
    const int lbl_y[4] = { -60,  -60,  +28,  +28};
    const char *init_c[4] = {"0.3A\n+0", "0.3A\n+0", "0.3A\n+0", "0.3A\n+0"};
    for (int i = 0; i < 4; ++i) {
        s_ui.t9_corner_lbl[i] = make_label(tile, &ui_font_din_22, init_c[i],
                                           LV_ALIGN_CENTER, lbl_x[i], lbl_y[i]);
        lv_obj_set_style_text_align(s_ui.t9_corner_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
    }

    s_ui.t9_mode_btn = lv_btn_create(tile);
    lv_obj_set_size(s_ui.t9_mode_btn, 182, 36);
    lv_obj_align(s_ui.t9_mode_btn, LV_ALIGN_CENTER, 0, +102);
    lv_obj_set_style_radius(s_ui.t9_mode_btn, 18, 0);
    lv_obj_set_style_border_width(s_ui.t9_mode_btn, 2, 0);
    lv_obj_add_event_cb(s_ui.t9_mode_btn, magride_mode_btn_cb, LV_EVENT_CLICKED, nullptr);

    s_ui.t9_mode_lbl = make_label(s_ui.t9_mode_btn, &ui_font_din_22, "STREET", LV_ALIGN_CENTER, 0, 0);

    add_tile_momentary_anom_btn(tile, 9);
}

static void build_tile_10_racemaster(lv_obj_t *tile) {
    s_ui.t10_g_canvas = make_fullscreen_draw_layer(tile, g_circle_draw_cb, nullptr);

    s_ui.t10_delta_pill = make_pill_card(tile, 196, 40, 0, -116, 20);
    lv_obj_set_style_border_width(s_ui.t10_delta_pill, 2, 0);
    s_ui.t10_delta_lbl  = make_label(s_ui.t10_delta_pill, &ui_font_din_32, "-0.00s", LV_ALIGN_CENTER, 0, 0);

    s_ui.t10_lat_lbl = make_label(tile, &ui_font_din_22, "LAT\n+0.0G", LV_ALIGN_CENTER, -118, -10);
    lv_obj_set_style_text_align(s_ui.t10_lat_lbl, LV_TEXT_ALIGN_CENTER, 0);

    s_ui.t10_lon_lbl = make_label(tile, &ui_font_din_22, "LON\n+0.0G", LV_ALIGN_CENTER, +118, -22);
    lv_obj_set_style_text_align(s_ui.t10_lon_lbl, LV_TEXT_ALIGN_CENTER, 0);

    s_ui.t10_peak_g_lbl = make_label(tile, &ui_font_din_18, "PK 0.0G", LV_ALIGN_CENTER, +116, +34);

    s_ui.t10_mark_btn = lv_btn_create(tile);
    lv_obj_set_size(s_ui.t10_mark_btn, 182, 36);
    lv_obj_align(s_ui.t10_mark_btn, LV_ALIGN_CENTER, 0, +102);
    lv_obj_set_style_radius(s_ui.t10_mark_btn, 18, 0);
    lv_obj_set_style_border_width(s_ui.t10_mark_btn, 2, 0);
    lv_obj_add_event_cb(s_ui.t10_mark_btn, mark_log_btn_cb, LV_EVENT_CLICKED, nullptr);

    s_ui.t10_mark_lbl = make_label(s_ui.t10_mark_btn, &ui_font_din_22, "MARK LOG", LV_ALIGN_CENTER, 0, 0);

    add_tile_momentary_anom_btn(tile, 10);
}

static void build_tile_11_anomaly_pad(lv_obj_t *tile) {
    s_ui.t11_ring_canvas = make_fullscreen_draw_layer(tile, bezel_ring_draw_cb, nullptr);
    s_ui.t11_title       = make_label(tile, &ui_font_din_22, "ANOMALY PAD", LV_ALIGN_CENTER, 0, -124);

    s_ui.t11_status_pill = make_pill_card(tile, 232, 34, 0, -86, 17);
    lv_obj_set_style_border_width(s_ui.t11_status_pill, 2, 0);
    s_ui.t11_status_lbl  = make_label(s_ui.t11_status_pill, &ui_font_din_22, "READY | TAGS: 0", LV_ALIGN_CENTER, 0, 0);

    // 2x2 Tactile Race-Gloved Momentary Anomaly Subsystem Pads
    const int pad_x[4] = {-64, +64, -64, +64};
    const int pad_y[4] = {-20, -20, +46, +46};
    const char *pad_txt[4] = {
        "BOOST\nEGT",
        "WMI / N2O\nPROP",
        "01E / AWD\nTRANS",
        "MAGRIDE\nKNOCK"
    };

    for (int i = 0; i < 4; ++i) {
        lv_obj_t *btn = lv_btn_create(tile);
        lv_obj_set_size(btn, 118, 56);
        lv_obj_align(btn, LV_ALIGN_CENTER, pad_x[i], pad_y[i]);
        lv_obj_set_style_radius(btn, 14, 0);
        lv_obj_set_style_border_width(btn, 2, 0);
        lv_obj_clear_flag(btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(btn, anomaly_momentary_btn_cb, LV_EVENT_ALL,
                            reinterpret_cast<void *>(static_cast<uintptr_t>(kPod11Subsys[i])));

        lv_obj_t *lbl = make_label(btn, &ui_font_din_18, pad_txt[i], LV_ALIGN_CENTER, 0, 0);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        s_ui.t11_pad_btns[i] = btn;
        s_ui.t11_pad_lbls[i] = lbl;
    }

    s_ui.t11_bot_pill = make_pill_card(tile, 214, 30, 0, +112, 15);
    s_ui.t11_bot_lbl  = make_label(s_ui.t11_bot_pill, &ui_font_din_18, "HOLD PAD = LOG", LV_ALIGN_CENTER, 0, 0);
}

// ============================================================================
// TOP-LAYER OVERLAYS: PAGE DOTS, SWIPE HANDLE, ANOMALY FLASH, 6Hz STROBE, DRAWER
// ============================================================================
static void build_top_overlays() {
    lv_obj_t *top = lv_layer_top();

    // 1. Subtle 12-dot circular arc indicator along top bezel
    for (int i = 0; i < static_cast<int>(MAYO_POD_COUNT); ++i) {
        const float deg = -120.25f + i * 5.5f; // Centered around -90 deg (12 o'clock)
        const float rad = static_cast<float>(deg * (M_PI / 180.0));
        const int dx = static_cast<int>(lroundf(cosf(rad) * 156.0f));
        const int dy = static_cast<int>(lroundf(sinf(rad) * 156.0f));

        lv_obj_t *dot = lv_obj_create(top);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 5, 5);
        lv_obj_align(dot, LV_ALIGN_CENTER, dx, dy);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        s_ui.page_dots[i] = dot;
    }

    // 2. Invisible Top-Bezel Pull-Down Gesture Zone (y = 0..42, width = 200)
    s_ui.top_swipe_zone = lv_obj_create(top);
    lv_obj_remove_style_all(s_ui.top_swipe_zone);
    lv_obj_set_size(s_ui.top_swipe_zone, 200, 42);
    lv_obj_align(s_ui.top_swipe_zone, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_add_flag(s_ui.top_swipe_zone, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(s_ui.top_swipe_zone, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_ui.top_swipe_zone, top_bezel_gesture_cb, LV_EVENT_ALL, nullptr);

    // 3. Long-Press Peak Reset Confirmation Ring + Pill
    s_ui.peak_flash_ring = lv_obj_create(top);
    lv_obj_remove_style_all(s_ui.peak_flash_ring);
    lv_obj_set_size(s_ui.peak_flash_ring, kDispSize, kDispSize);
    lv_obj_center(s_ui.peak_flash_ring);
    lv_obj_set_style_radius(s_ui.peak_flash_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(s_ui.peak_flash_ring, 10, 0);
    lv_obj_set_style_border_color(s_ui.peak_flash_ring, lv_color_hex(0x00E676), 0);
    lv_obj_set_style_border_opa(s_ui.peak_flash_ring, LV_OPA_90, 0);
    lv_obj_clear_flag(s_ui.peak_flash_ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_ui.peak_flash_ring, LV_OBJ_FLAG_HIDDEN);

    s_ui.peak_flash_pill = make_pill_card(top, 198, 42, 0, 0, 21);
    lv_obj_set_style_bg_color(s_ui.peak_flash_pill, lv_color_hex(0x062819), 0);
    lv_obj_set_style_border_color(s_ui.peak_flash_pill, lv_color_hex(0x00E676), 0);
    lv_obj_set_style_border_width(s_ui.peak_flash_pill, 2, 0);
    lv_obj_t *pf_lbl = make_label(s_ui.peak_flash_pill, &ui_font_din_22, "PEAKS RESET", LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_text_color(pf_lbl, lv_color_hex(0x00E676), 0);
    lv_obj_add_flag(s_ui.peak_flash_pill, LV_OBJ_FLAG_HIDDEN);

    // 4. Momentary Anomaly Capture Ring + Live Hold Timer Pill
    s_ui.anom_ring = lv_obj_create(top);
    lv_obj_remove_style_all(s_ui.anom_ring);
    lv_obj_set_size(s_ui.anom_ring, kDispSize, kDispSize);
    lv_obj_center(s_ui.anom_ring);
    lv_obj_set_style_radius(s_ui.anom_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_ui.anom_ring, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_ui.anom_ring, 10, 0);
    lv_obj_set_style_border_color(s_ui.anom_ring, lv_color_hex(0xFFB300), 0);
    lv_obj_set_style_border_opa(s_ui.anom_ring, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_ui.anom_ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_ui.anom_ring, LV_OBJ_FLAG_HIDDEN);

    s_ui.anom_pill = make_pill_card(top, 236, 40, 0, -112, 20);
    lv_obj_set_style_bg_color(s_ui.anom_pill, lv_color_hex(0x2E1C04), 0);
    lv_obj_set_style_border_color(s_ui.anom_pill, lv_color_hex(0xFFB300), 0);
    lv_obj_set_style_border_width(s_ui.anom_pill, 2, 0);
    s_ui.anom_lbl = make_label(s_ui.anom_pill, &ui_font_din_22, "HOLD ANOM 0.1s", LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_text_color(s_ui.anom_lbl, lv_color_hex(0xFFB300), 0);
    lv_obj_add_flag(s_ui.anom_pill, LV_OBJ_FLAG_HIDDEN);

    // 5. Global Synchronized 6 Hz Perimeter Warning Strobe
    s_ui.strobe_ring = lv_obj_create(top);
    lv_obj_remove_style_all(s_ui.strobe_ring);
    lv_obj_set_size(s_ui.strobe_ring, kDispSize, kDispSize);
    lv_obj_center(s_ui.strobe_ring);
    lv_obj_set_style_radius(s_ui.strobe_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_ui.strobe_ring, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_ui.strobe_ring, 16, 0);
    lv_obj_set_style_border_color(s_ui.strobe_ring, lv_color_hex(0xFF1E1E), 0);
    lv_obj_set_style_border_opa(s_ui.strobe_ring, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_ui.strobe_ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_ui.strobe_ring, LV_OBJ_FLAG_HIDDEN);

    s_ui.strobe_pill = make_pill_card(top, 234, 48, 0, -90, 24);
    lv_obj_set_style_bg_color(s_ui.strobe_pill, lv_color_hex(0xFF1E1E), 0);
    lv_obj_set_style_border_color(s_ui.strobe_pill, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(s_ui.strobe_pill, 2, 0);
    s_ui.strobe_lbl = make_label(s_ui.strobe_pill, &ui_font_din_32, "HIGH EGT", LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_text_color(s_ui.strobe_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_add_flag(s_ui.strobe_pill, LV_OBJ_FLAG_HIDDEN);

    // 6. Translucent Circular Pod Setup Quick-Drawer (360x360, 3x4 Role Grid P0..P11)
    s_ui.drawer_panel = lv_obj_create(top);
    lv_obj_remove_style_all(s_ui.drawer_panel);
    lv_obj_set_size(s_ui.drawer_panel, kDispSize, kDispSize);
    lv_obj_set_pos(s_ui.drawer_panel, 0, -kDispSize);
    lv_obj_set_style_radius(s_ui.drawer_panel, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_ui.drawer_panel, lv_color_hex(0x090D18), 0);
    lv_obj_set_style_bg_opa(s_ui.drawer_panel, LV_OPA_90, 0);
    lv_obj_set_style_border_width(s_ui.drawer_panel, 3, 0);
    lv_obj_set_style_border_color(s_ui.drawer_panel, lv_color_hex(0x2D4066), 0);
    lv_obj_add_flag(s_ui.drawer_panel, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_ui.drawer_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_ui.drawer_panel, drawer_drag_close_cb, LV_EVENT_ALL, nullptr);

    lv_obj_t *dr_title = make_label(s_ui.drawer_panel, &ui_font_din_22, "POD SETUP", LV_ALIGN_CENTER, 0, -142);
    lv_obj_set_style_text_color(dr_title, lv_color_hex(0xF8FAFC), 0);

    s_ui.drawer_can_lbl = make_label(s_ui.drawer_panel, &ui_font_din_18, "ROLE P0  TX 0x620", LV_ALIGN_CENTER, 0, -118);
    lv_obj_set_style_text_color(s_ui.drawer_can_lbl, lv_color_hex(0x94A3B8), 0);

    // 3x4 Grid of Permanent Pod Role buttons (P0..P11)
    for (uintptr_t r = 0; r < MAYO_POD_COUNT; ++r) {
        const int col = static_cast<int>(r % 4);
        const int row = static_cast<int>(r / 4);
        const int bx  = -90 + col * 60;
        const int by  = -88 + row * 29;

        lv_obj_t *btn = lv_btn_create(s_ui.drawer_panel);
        lv_obj_set_size(btn, 54, 26);
        lv_obj_align(btn, LV_ALIGN_CENTER, bx, by);
        lv_obj_set_style_radius(btn, 7, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_add_event_cb(btn, drawer_role_btn_cb, LV_EVENT_CLICKED, reinterpret_cast<void *>(r));

        char buf[8];
        snprintf(buf, sizeof(buf), "P%u", static_cast<unsigned>(r));
        lv_obj_t *lbl = make_label(btn, &ui_font_din_18, buf, LV_ALIGN_CENTER, 0, 0);
        s_ui.drawer_role_btns[r] = btn;
        s_ui.drawer_role_lbls[r] = lbl;
    }

    // 3-Way Theme Mode Selector: AUTO / DAY / INDIGO
    const char *t_names[3] = {"AUTO", "DAY", "INDIGO"};
    const int   t_xs[3]    = {-90, 0, +90};
    for (uintptr_t t = 0; t < 3; ++t) {
        lv_obj_t *btn = lv_btn_create(s_ui.drawer_panel);
        lv_obj_set_size(btn, 84, 28);
        lv_obj_align(btn, LV_ALIGN_CENTER, t_xs[t], +6);
        lv_obj_set_style_radius(btn, 8, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_add_event_cb(btn, drawer_theme_btn_cb, LV_EVENT_CLICKED, reinterpret_cast<void *>(t));

        lv_obj_t *lbl = make_label(btn, &ui_font_din_18, t_names[t], LV_ALIGN_CENTER, 0, 0);
        s_ui.drawer_theme_btns[t] = btn;
        s_ui.drawer_theme_lbls[t] = lbl;
    }

    // Brightness Slider (20% - 100%)
    s_ui.drawer_bri_lbl = make_label(s_ui.drawer_panel, &ui_font_din_18, "BRIGHT 92%", LV_ALIGN_CENTER, 0, +34);
    lv_obj_set_style_text_color(s_ui.drawer_bri_lbl, lv_color_hex(0xCBD5E1), 0);

    s_ui.drawer_bri_slider = lv_slider_create(s_ui.drawer_panel);
    lv_obj_set_size(s_ui.drawer_bri_slider, 206, 12);
    lv_obj_align(s_ui.drawer_bri_slider, LV_ALIGN_CENTER, 0, +56);
    lv_slider_set_range(s_ui.drawer_bri_slider, 20, 100);
    lv_slider_set_value(s_ui.drawer_bri_slider, 92, LV_ANIM_OFF);
    lv_obj_add_event_cb(s_ui.drawer_bri_slider, drawer_bri_slider_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    // Reset All Peaks + Close buttons
    lv_obj_t *rst_btn = lv_btn_create(s_ui.drawer_panel);
    lv_obj_set_size(rst_btn, 164, 28);
    lv_obj_align(rst_btn, LV_ALIGN_CENTER, 0, +88);
    lv_obj_set_style_radius(rst_btn, 14, 0);
    lv_obj_set_style_bg_color(rst_btn, lv_color_hex(0x3B1219), 0);
    lv_obj_set_style_border_color(rst_btn, lv_color_hex(0xFF4747), 0);
    lv_obj_set_style_border_width(rst_btn, 1, 0);
    lv_obj_add_event_cb(rst_btn, drawer_reset_peaks_btn_cb, LV_EVENT_CLICKED, nullptr);
    make_label(rst_btn, &ui_font_din_18, "RESET PEAKS", LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *cls_btn = lv_btn_create(s_ui.drawer_panel);
    lv_obj_set_size(cls_btn, 114, 28);
    lv_obj_align(cls_btn, LV_ALIGN_CENTER, 0, +124);
    lv_obj_set_style_radius(cls_btn, 14, 0);
    lv_obj_set_style_bg_color(cls_btn, lv_color_hex(0x1E293B), 0);
    lv_obj_add_event_cb(cls_btn, drawer_close_btn_cb, LV_EVENT_CLICKED, nullptr);
    make_label(cls_btn, &ui_font_din_18, "CLOSE", LV_ALIGN_CENTER, 0, 0);
}

// ============================================================================
// DYNAMIC PALETTE APPLICATION (DAYLIGHT MOTORSPORT vs VW B5.5 INDIGO NIGHT)
// ============================================================================
static void style_pill(lv_obj_t *pill, const MayoPalette &pal) {
    if (!pill) return;
    lv_obj_set_style_bg_color(pill, pal.card_bg, 0);
    lv_obj_set_style_border_color(pill, pal.card_border, 0);
}

static void apply_active_palette(bool night_mode) {
    s_night_active = night_mode;
    const MayoPalette &pal = ui_theme_get_palette(night_mode);

    lv_obj_set_style_bg_color(s_ui.scr, pal.dial_bg, 0);
    lv_obj_set_style_bg_color(s_ui.tileview, pal.dial_bg, 0);
    for (int i = 0; i < static_cast<int>(MAYO_POD_COUNT); ++i) {
        lv_obj_set_style_bg_color(s_ui.tiles[i], pal.dial_bg, 0);
    }

    // Per-tile 6-o'clock Momentary [! ANOM] buttons (Tiles 0..10)
    for (int i = 0; i < 11; ++i) {
        if (!s_ui.tile_anom_btns[i]) continue;
        lv_obj_set_style_bg_color(s_ui.tile_anom_btns[i], lv_color_hex(0x260B10), 0);
        lv_obj_set_style_border_color(s_ui.tile_anom_btns[i], pal.crit_red, 0);
        lv_obj_set_style_text_color(s_ui.tile_anom_lbls[i], lv_color_hex(0xFF8A8A), 0);
    }

    // Tile 0: Compound Boost
    lv_obj_set_style_arc_color(s_ui.t0_arc_total, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t0_arc_total, pal.arc_primary, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_ui.t0_arc_lp, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t0_arc_lp, pal.arc_secondary, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_ui.t0_title, pal.text_muted, 0);
    lv_obj_set_style_text_color(s_ui.t0_val_total, pal.text_primary, 0);
    lv_obj_set_style_text_color(s_ui.t0_lp_lbl, pal.arc_secondary, 0);
    style_pill(s_ui.t0_peak_badge, pal);
    lv_obj_set_style_text_color(s_ui.t0_peak_lbl, pal.peak_marker, 0);
    style_pill(s_ui.t0_bot_pill, pal);
    lv_obj_set_style_text_color(s_ui.t0_bot_lbl, pal.text_secondary, 0);

    // Tile 1: Dual EGT
    lv_obj_set_style_arc_color(s_ui.t1_arc_hp, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t1_arc_hp, ui_theme_egt_color(s_cache.egt_rpm.egt_hp_f, night_mode), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_ui.t1_arc_lp, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t1_arc_lp, pal.arc_secondary, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_ui.t1_title, pal.text_muted, 0);
    lv_obj_set_style_text_color(s_ui.t1_val_hp, pal.text_primary, 0);
    lv_obj_set_style_text_color(s_ui.t1_delta_lbl, pal.text_secondary, 0);
    style_pill(s_ui.t1_peak_badge, pal);
    lv_obj_set_style_text_color(s_ui.t1_peak_lbl, pal.peak_marker, 0);
    style_pill(s_ui.t1_bot_pill, pal);
    lv_obj_set_style_text_color(s_ui.t1_bot_lbl, pal.text_secondary, 0);

    // Tile 2: Engine Vitals
    lv_obj_set_style_arc_color(s_ui.t2_arc_oil, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t2_arc_oil, pal.arc_primary, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_ui.t2_title, pal.text_muted, 0);
    lv_obj_set_style_text_color(s_ui.t2_peak_lbl, pal.peak_marker, 0);
    lv_obj_set_style_text_color(s_ui.t2_val_oil, pal.text_primary, 0);
    style_pill(s_ui.t2_card_left, pal);
    style_pill(s_ui.t2_card_right, pal);
    style_pill(s_ui.t2_batt_pill, pal);
    lv_obj_set_style_text_color(s_ui.t2_oil_t_lbl, pal.text_secondary, 0);
    lv_obj_set_style_text_color(s_ui.t2_clt_t_lbl, pal.text_secondary, 0);
    lv_obj_set_style_text_color(s_ui.t2_batt_lbl, pal.text_primary, 0);

    // Tile 3: Diesel Fuel & Wideband
    lv_obj_set_style_arc_color(s_ui.t3_arc_lambda, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t3_arc_lambda, pal.arc_primary, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_ui.t3_title, pal.text_muted, 0);
    lv_obj_set_style_text_color(s_ui.t3_sub_state, pal.arc_secondary, 0);
    lv_obj_set_style_text_color(s_ui.t3_val_lambda, pal.text_primary, 0);
    style_pill(s_ui.t3_card_left, pal);
    style_pill(s_ui.t3_card_right, pal);
    style_pill(s_ui.t3_fuel_pill, pal);
    lv_obj_set_style_text_color(s_ui.t3_tandem_lbl, pal.text_secondary, 0);
    lv_obj_set_style_text_color(s_ui.t3_lift_lbl, pal.text_secondary, 0);
    lv_obj_set_style_text_color(s_ui.t3_fuel_t_lbl, pal.text_primary, 0);

    // Tile 4: Water-Methanol (WMI)
    lv_obj_set_style_arc_color(s_ui.t4_arc_flow, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t4_arc_flow, pal.arc_primary, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_ui.t4_arc_duty, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t4_arc_duty, pal.ok_green, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_ui.t4_title, pal.text_muted, 0);
    style_pill(s_ui.t4_peak_badge, pal);
    lv_obj_set_style_text_color(s_ui.t4_peak_lbl, pal.peak_marker, 0);
    lv_obj_set_style_text_color(s_ui.t4_val_flow, pal.text_primary, 0);
    lv_obj_set_style_text_color(s_ui.t4_duty_lbl, pal.arc_secondary, 0);
    style_pill(s_ui.t4_bot_pill, pal);
    lv_obj_set_style_text_color(s_ui.t4_bot_lbl, pal.ok_green, 0);

    // Tile 5: Propane (C3H8)
    lv_obj_set_style_arc_color(s_ui.t5_arc_psi, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t5_arc_psi, pal.warn_amber, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_ui.t5_arc_duty, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t5_arc_duty, pal.arc_primary, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_ui.t5_title, pal.text_muted, 0);
    style_pill(s_ui.t5_peak_badge, pal);
    lv_obj_set_style_text_color(s_ui.t5_peak_lbl, pal.peak_marker, 0);
    lv_obj_set_style_text_color(s_ui.t5_val_psi, pal.text_primary, 0);
    lv_obj_set_style_text_color(s_ui.t5_duty_lbl, pal.warn_amber, 0);
    style_pill(s_ui.t5_bot_pill, pal);
    lv_obj_set_style_text_color(s_ui.t5_bot_lbl, pal.text_secondary, 0);

    // Tile 6: Nitrous (N2O)
    lv_obj_set_style_arc_color(s_ui.t6_arc_psi, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t6_arc_psi, pal.arc_secondary, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_ui.t6_arc_duty, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t6_arc_duty, pal.crit_red, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_ui.t6_title, pal.text_muted, 0);
    style_pill(s_ui.t6_peak_badge, pal);
    lv_obj_set_style_text_color(s_ui.t6_peak_lbl, pal.peak_marker, 0);
    lv_obj_set_style_text_color(s_ui.t6_val_psi, pal.text_primary, 0);
    lv_obj_set_style_text_color(s_ui.t6_sol_lbl, pal.text_secondary, 0);
    style_pill(s_ui.t6_n2o_pill, pal);
    lv_obj_set_style_text_color(s_ui.t6_n2o_lbl, pal.ok_green, 0);

    // Tile 7: Exhaust Manifold Backpressure (EMP)
    lv_obj_set_style_arc_color(s_ui.t7_arc_emp, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t7_arc_emp, pal.arc_primary, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_ui.t7_arc_boost, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t7_arc_boost, pal.arc_secondary, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_ui.t7_title, pal.text_muted, 0);
    style_pill(s_ui.t7_peak_badge, pal);
    lv_obj_set_style_text_color(s_ui.t7_peak_lbl, pal.peak_marker, 0);
    lv_obj_set_style_text_color(s_ui.t7_val_emp, pal.text_primary, 0);
    lv_obj_set_style_text_color(s_ui.t7_ratio_lbl, pal.ok_green, 0);
    style_pill(s_ui.t7_bot_pill, pal);
    lv_obj_set_style_text_color(s_ui.t7_bot_lbl, pal.text_secondary, 0);

    // Tile 8: 01E Drivetrain
    lv_obj_set_style_arc_color(s_ui.t8_arc_trans, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t8_arc_trans, pal.arc_primary, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_ui.t8_arc_diff, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ui.t8_arc_diff, pal.arc_secondary, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_ui.t8_title, pal.text_muted, 0);
    lv_obj_set_style_text_color(s_ui.t8_mph_lbl, pal.text_secondary, 0);
    style_pill(s_ui.t8_gear_box, pal);
    lv_obj_set_style_border_color(s_ui.t8_gear_box, pal.arc_primary, 0);
    lv_obj_set_style_text_color(s_ui.t8_gear_lbl, pal.text_primary, 0);
    lv_obj_set_style_text_color(s_ui.t8_trans_lbl, pal.text_secondary, 0);
    lv_obj_set_style_text_color(s_ui.t8_diff_lbl, pal.text_secondary, 0);
    lv_obj_set_style_bg_color(s_ui.t8_slip_bar, pal.arc_track, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_ui.t8_slip_bar, pal.warn_amber, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_ui.t8_slip_lbl, pal.text_muted, 0);

    // Tile 9: R8 Mag-Ride
    lv_obj_set_style_text_color(s_ui.t9_title, pal.text_muted, 0);
    for (int i = 0; i < 4; ++i) {
        lv_obj_set_style_text_color(s_ui.t9_corner_lbl[i], pal.text_secondary, 0);
    }
    lv_obj_set_style_bg_color(s_ui.t9_mode_btn, pal.card_bg, 0);
    lv_obj_set_style_border_color(s_ui.t9_mode_btn, pal.arc_primary, 0);
    lv_obj_set_style_text_color(s_ui.t9_mode_lbl, pal.text_primary, 0);

    // Tile 10: Orin Race Master
    lv_obj_set_style_text_color(s_ui.t10_lat_lbl, pal.text_secondary, 0);
    lv_obj_set_style_text_color(s_ui.t10_lon_lbl, pal.text_secondary, 0);
    lv_obj_set_style_text_color(s_ui.t10_peak_g_lbl, pal.peak_marker, 0);
    lv_obj_set_style_bg_color(s_ui.t10_mark_btn, pal.card_bg, 0);
    lv_obj_set_style_border_color(s_ui.t10_mark_btn, pal.arc_primary, 0);
    lv_obj_set_style_text_color(s_ui.t10_mark_lbl, pal.text_primary, 0);

    // Tile 11: Momentary Anomaly Pad
    lv_obj_set_style_text_color(s_ui.t11_title, pal.text_muted, 0);
    style_pill(s_ui.t11_status_pill, pal);
    lv_obj_set_style_border_color(s_ui.t11_status_pill, pal.arc_primary, 0);
    lv_obj_set_style_text_color(s_ui.t11_status_lbl, pal.text_primary, 0);
    const lv_color_t pad_borders[4] = {pal.arc_primary, pal.ok_green, pal.warn_amber, pal.crit_red};
    for (int i = 0; i < 4; ++i) {
        lv_obj_set_style_bg_color(s_ui.t11_pad_btns[i], pal.card_bg, 0);
        lv_obj_set_style_border_color(s_ui.t11_pad_btns[i], pad_borders[i], 0);
        lv_obj_set_style_text_color(s_ui.t11_pad_lbls[i], pal.text_primary, 0);
    }
    style_pill(s_ui.t11_bot_pill, pal);
    lv_obj_set_style_text_color(s_ui.t11_bot_lbl, pal.text_secondary, 0);

    // Quick-Drawer surface
    lv_obj_set_style_bg_color(s_ui.drawer_panel, pal.drawer_bg, 0);
    lv_obj_set_style_border_color(s_ui.drawer_panel, pal.card_border, 0);

    // Invalidate custom vector layers
    for (int i = 0; i < kDialPodCount; ++i) {
        if (s_ui.dial_overlays[i]) lv_obj_invalidate(s_ui.dial_overlays[i]);
    }
    if (s_ui.t8_ring_canvas)    lv_obj_invalidate(s_ui.t8_ring_canvas);
    if (s_ui.t9_chassis_canvas) lv_obj_invalidate(s_ui.t9_chassis_canvas);
    if (s_ui.t10_g_canvas)      lv_obj_invalidate(s_ui.t10_g_canvas);
    if (s_ui.t11_ring_canvas)   lv_obj_invalidate(s_ui.t11_ring_canvas);
}

// ============================================================================
// PUBLIC API: INIT, SELECT TILE, DRAWER, 60 FPS DIRTY-CHECKED UPDATE
// ============================================================================
void ui_gauges_init(lv_indev_t *pointer_indev) {
    ui_theme_init();

    if (pointer_indev && pointer_indev->driver) {
        pointer_indev->driver->long_press_time = 700;
        pointer_indev->driver->scroll_limit    = 12;
    }

    s_ui.scr = lv_scr_act();
    lv_obj_remove_style_all(s_ui.scr);
    lv_obj_set_size(s_ui.scr, kDispSize, kDispSize);
    lv_obj_set_style_bg_opa(s_ui.scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_ui.scr, LV_OBJ_FLAG_SCROLLABLE);

    // 12-Tile Horizontal Tileview (360x360 per pod)
    s_ui.tileview = lv_tileview_create(s_ui.scr);
    lv_obj_remove_style_all(s_ui.tileview);
    lv_obj_set_size(s_ui.tileview, kDispSize, kDispSize);
    lv_obj_center(s_ui.tileview);
    lv_obj_set_style_bg_opa(s_ui.tileview, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(s_ui.tileview, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(s_ui.tileview, tileview_changed_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    for (uint8_t i = 0; i < MAYO_POD_COUNT; ++i) {
        lv_obj_t *t = lv_tileview_add_tile(s_ui.tileview, i, 0, LV_DIR_HOR);
        lv_obj_set_size(t, kDispSize, kDispSize);
        lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
        lv_obj_set_scrollbar_mode(t, LV_SCROLLBAR_MODE_OFF);
        lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(t, tile_long_press_cb, LV_EVENT_LONG_PRESSED, nullptr);
        s_ui.tiles[i] = t;
    }

    build_tile_0_boost(s_ui.tiles[0]);
    build_tile_1_egt(s_ui.tiles[1]);
    build_tile_2_vitals(s_ui.tiles[2]);
    build_tile_3_fuel(s_ui.tiles[3]);
    build_tile_4_wmi(s_ui.tiles[4]);
    build_tile_5_propane(s_ui.tiles[5]);
    build_tile_6_nitrous(s_ui.tiles[6]);
    build_tile_7_emp(s_ui.tiles[7]);
    build_tile_8_drivetrain(s_ui.tiles[8]);
    build_tile_9_magride(s_ui.tiles[9]);
    build_tile_10_racemaster(s_ui.tiles[10]);
    build_tile_11_anomaly_pad(s_ui.tiles[11]);

    build_top_overlays();
    apply_active_palette(false);

    uint8_t boot_role = mayoState().getPodRole();
    ui_gauges_select_tile(boot_role, LV_ANIM_OFF);
    s_cache.initialized = false;
}

void ui_gauges_select_tile(uint8_t tile_idx, lv_anim_enable_t anim) {
    uint8_t idx = static_cast<uint8_t>(tile_idx % MAYO_POD_COUNT);
    if (s_ui.tileview && s_ui.tiles[idx]) {
        s_active_tile = idx;
        lv_obj_set_tile_id(s_ui.tileview, idx, 0, anim);
    }
}

uint8_t ui_gauges_get_active_tile() {
    return s_active_tile;
}

void ui_gauges_set_drawer_open(bool open, bool animate) {
    if (!s_ui.drawer_panel || s_ui.drawer_open == open) {
        return;
    }
    s_ui.drawer_open = open;
    lv_anim_del(s_ui.drawer_panel, drawer_anim_y_cb);

    if (open) {
        lv_obj_clear_flag(s_ui.drawer_panel, LV_OBJ_FLAG_HIDDEN);
        if (animate) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, s_ui.drawer_panel);
            lv_anim_set_values(&a, lv_obj_get_y(s_ui.drawer_panel), 0);
            lv_anim_set_time(&a, 210);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
            lv_anim_set_exec_cb(&a, drawer_anim_y_cb);
            lv_anim_start(&a);
        } else {
            lv_obj_set_y(s_ui.drawer_panel, 0);
        }
    } else {
        if (animate) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, s_ui.drawer_panel);
            lv_anim_set_values(&a, lv_obj_get_y(s_ui.drawer_panel), -kDispSize);
            lv_anim_set_time(&a, 180);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
            lv_anim_set_exec_cb(&a, drawer_anim_y_cb);
            lv_anim_set_ready_cb(&a, drawer_hide_ready_cb);
            lv_anim_start(&a);
        } else {
            lv_obj_set_y(s_ui.drawer_panel, -kDispSize);
            lv_obj_add_flag(s_ui.drawer_panel, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

bool ui_gauges_is_drawer_open() {
    return s_ui.drawer_open;
}

void ui_gauges_update(const MayoTelemetrySnapshot &snap, uint32_t now_ms) {
    const bool first = !s_cache.initialized;
    const MayoPalette &pal = ui_theme_get_palette(snap.night_mode_active);

    // 1. Theme switch check
    if (first || snap.night_mode_active != s_cache.night_mode) {
        apply_active_palette(snap.night_mode_active);
        s_cache.night_mode = snap.night_mode_active;
    }

    // 2. Top bezel page dots update
    if (first || s_active_tile != s_cache.active_tile || snap.night_mode_active != s_night_active) {
        for (uint8_t i = 0; i < MAYO_POD_COUNT; ++i) {
            const bool act = (i == s_active_tile);
            lv_obj_set_size(s_ui.page_dots[i], act ? 8 : 5, act ? 8 : 5);
            lv_obj_set_style_bg_color(s_ui.page_dots[i], act ? pal.arc_primary : pal.tick_minor, 0);
        }
        s_cache.active_tile = s_active_tile;
    }

    // 3. Tile 0 — Compound Boost (0x610)
    const bool boost_changed = (memcmp(&snap.boost_air, &s_cache.boost_air, sizeof(snap.boost_air)) != 0);
    if (first || boost_changed || snap.peak_boost_total_x10 != s_cache.peak_boost_total_x10) {
        lv_arc_set_value(s_ui.t0_arc_total, clamp_i32(snap.boost_air.boost_total_x10, 0, 700));
        lv_arc_set_value(s_ui.t0_arc_lp,    clamp_i32(snap.boost_air.boost_lp_x10, 0, 450));

        if (s_ui.dial_specs[0].peak_val != snap.peak_boost_total_x10) {
            s_ui.dial_specs[0].peak_val = snap.peak_boost_total_x10;
            lv_obj_invalidate(s_ui.dial_overlays[0]);
        }

        lv_label_set_text_fmt(s_ui.t0_val_total, "%u.%u",
                              static_cast<unsigned>(snap.boost_air.boost_total_x10 / 10U),
                              static_cast<unsigned>(snap.boost_air.boost_total_x10 % 10U));
        lv_label_set_text_fmt(s_ui.t0_peak_lbl, "PK %u.%u",
                              static_cast<unsigned>(snap.peak_boost_total_x10 / 10U),
                              static_cast<unsigned>(snap.peak_boost_total_x10 % 10U));
        lv_label_set_text_fmt(s_ui.t0_lp_lbl, "LP %u.%u PSI",
                              static_cast<unsigned>(snap.boost_air.boost_lp_x10 / 10U),
                              static_cast<unsigned>(snap.boost_air.boost_lp_x10 % 10U));

        int16_t iat_whole = snap.boost_air.iat_f_x10 / 10;
        lv_label_set_text_fmt(s_ui.t0_bot_lbl, "%u.%ukPa  %dF",
                              static_cast<unsigned>(snap.boost_air.baro_kpa_x10 / 10U),
                              static_cast<unsigned>(snap.boost_air.baro_kpa_x10 % 10U),
                              static_cast<int>(iat_whole));
        s_cache.peak_boost_total_x10 = snap.peak_boost_total_x10;
    }

    // 4. Tile 1 — Dual EGT & RPM (0x611)
    if (first || memcmp(&snap.egt_rpm, &s_cache.egt_rpm, sizeof(snap.egt_rpm)) != 0 ||
        snap.peak_egt_hp_f != s_cache.peak_egt_hp_f) {

        lv_arc_set_value(s_ui.t1_arc_hp, clamp_i32(snap.egt_rpm.egt_hp_f, 200, 1800));
        lv_arc_set_value(s_ui.t1_arc_lp, clamp_i32(snap.egt_rpm.egt_lp_f, 200, 1800));

        lv_color_t egt_col = ui_theme_egt_color(snap.egt_rpm.egt_hp_f, snap.night_mode_active);
        lv_obj_set_style_arc_color(s_ui.t1_arc_hp, egt_col, LV_PART_INDICATOR);
        lv_obj_set_style_text_color(s_ui.t1_val_hp,
                                    (snap.egt_rpm.egt_hp_f >= 1500U) ? pal.crit_red : pal.text_primary, 0);

        if (s_ui.dial_specs[1].peak_val != snap.peak_egt_hp_f) {
            s_ui.dial_specs[1].peak_val = snap.peak_egt_hp_f;
            lv_obj_invalidate(s_ui.dial_overlays[1]);
        }

        int32_t dt = static_cast<int32_t>(snap.egt_rpm.egt_hp_f) - static_cast<int32_t>(snap.egt_rpm.egt_lp_f);
        lv_label_set_text_fmt(s_ui.t1_val_hp, "%u", static_cast<unsigned>(snap.egt_rpm.egt_hp_f));
        lv_label_set_text_fmt(s_ui.t1_peak_lbl, "PK %u", static_cast<unsigned>(snap.peak_egt_hp_f));
        lv_label_set_text_fmt(s_ui.t1_delta_lbl, "LP %u  %+dF",
                              static_cast<unsigned>(snap.egt_rpm.egt_lp_f),
                              static_cast<int>(dt));
        lv_label_set_text_fmt(s_ui.t1_bot_lbl, "%u RPM  %dF",
                              static_cast<unsigned>(snap.egt_rpm.rpm),
                              static_cast<int>(snap.egt_rpm.interstage_f));

        s_cache.egt_rpm       = snap.egt_rpm;
        s_cache.peak_egt_hp_f = snap.peak_egt_hp_f;
    }

    // 5. Tile 2 — Engine Vitals (0x612)
    if (first || memcmp(&snap.vitals, &s_cache.vitals, sizeof(snap.vitals)) != 0 ||
        snap.peak_oil_psi_x10 != s_cache.peak_oil_psi_x10) {

        lv_arc_set_value(s_ui.t2_arc_oil, clamp_i32(snap.vitals.oil_psi_x10, 0, 1000));
        bool low_oil = (snap.vitals.oil_psi_x10 < MAYO_OIL_MIN_PSI_X10);
        lv_obj_set_style_arc_color(s_ui.t2_arc_oil, low_oil ? pal.crit_red : pal.arc_primary, LV_PART_INDICATOR);

        if (s_ui.dial_specs[2].peak_val != snap.peak_oil_psi_x10) {
            s_ui.dial_specs[2].peak_val = snap.peak_oil_psi_x10;
            lv_obj_invalidate(s_ui.dial_overlays[2]);
        }

        lv_label_set_text_fmt(s_ui.t2_val_oil, "%u.%u",
                              static_cast<unsigned>(snap.vitals.oil_psi_x10 / 10U),
                              static_cast<unsigned>(snap.vitals.oil_psi_x10 % 10U));
        lv_label_set_text_fmt(s_ui.t2_peak_lbl, "PK %u.%u",
                              static_cast<unsigned>(snap.peak_oil_psi_x10 / 10U),
                              static_cast<unsigned>(snap.peak_oil_psi_x10 % 10U));
        lv_label_set_text_fmt(s_ui.t2_oil_t_lbl, "OIL %d", static_cast<int>(snap.vitals.oil_temp_f));
        lv_label_set_text_fmt(s_ui.t2_clt_t_lbl, "CLT %d", static_cast<int>(snap.vitals.coolant_f));
        lv_label_set_text_fmt(s_ui.t2_batt_lbl,  "%u.%01u V",
                              static_cast<unsigned>(snap.vitals.batt_mv / 1000U),
                              static_cast<unsigned>((snap.vitals.batt_mv % 1000U) / 100U));

        s_cache.vitals           = snap.vitals;
        s_cache.peak_oil_psi_x10 = snap.peak_oil_psi_x10;
    }

    // 6. Tile 3 — Diesel Fuel & Wideband (0x613)
    if (first || memcmp(&snap.fuel, &s_cache.fuel, sizeof(snap.fuel)) != 0) {
        uint16_t lam = static_cast<uint16_t>(clamp_i32(snap.fuel.lambda_x1000, 650, 1600));
        lv_arc_set_value(s_ui.t3_arc_lambda, lam);

        const char *mix_txt = (lam < 820) ? "WOT RICH" :
                              (lam < 1050) ? "POWER" : "LEAN";
        lv_color_t mix_col = (lam < 800) ? pal.crit_red :
                             (lam < 1000) ? pal.warn_amber : pal.ok_green;
        lv_label_set_text(s_ui.t3_sub_state, mix_txt);
        lv_obj_set_style_text_color(s_ui.t3_sub_state, mix_col, 0);

        lv_label_set_text_fmt(s_ui.t3_val_lambda, "%u.%02u",
                              static_cast<unsigned>(lam / 1000U),
                              static_cast<unsigned>((lam % 1000U) / 10U));
        lv_label_set_text_fmt(s_ui.t3_tandem_lbl, "TDM %uP",
                              static_cast<unsigned>(snap.fuel.tandem_psi_x10 / 10U));
        lv_label_set_text_fmt(s_ui.t3_lift_lbl, "LFT %u.%u",
                              static_cast<unsigned>(snap.fuel.lift_psi_x10 / 10U),
                              static_cast<unsigned>(snap.fuel.lift_psi_x10 % 10U));
        lv_label_set_text_fmt(s_ui.t3_fuel_t_lbl, "FUEL %dF",
                              static_cast<int>(snap.fuel.fuel_temp_f));

        s_cache.fuel = snap.fuel;
    }

    // 7. Dedicated Injectables (Tiles 4, 5, 6) + Turbo Drive EMP (Tile 7)
    const bool inj_changed = (memcmp(&snap.injectables, &s_cache.injectables, sizeof(snap.injectables)) != 0);
    const bool emp_changed = (memcmp(&snap.turbo_emp, &s_cache.turbo_emp, sizeof(snap.turbo_emp)) != 0);
    const uint8_t sys_f    = snap.racemaster.sys_flags;
    const uint8_t prev_f   = s_cache.racemaster.sys_flags;

    // 7A. Tile 4 — Water-Methanol (WMI)
    if (first || inj_changed || snap.peak_wmi_flow_cc != s_cache.peak_wmi_flow_cc ||
        ((sys_f ^ prev_f) & MAYO_SYS_FLAG_WMI_FAULT) != 0) {

        const bool wmi_fault = (sys_f & MAYO_SYS_FLAG_WMI_FAULT) != 0;
        lv_arc_set_value(s_ui.t4_arc_flow, clamp_i32(snap.injectables.wmi_flow_cc_min, 0, 2000));
        lv_arc_set_value(s_ui.t4_arc_duty, clamp_i32(snap.injectables.wmi_duty_pct, 0, 100));
        lv_obj_set_style_arc_color(s_ui.t4_arc_flow, wmi_fault ? pal.crit_red : pal.arc_primary, LV_PART_INDICATOR);

        if (s_ui.dial_specs[4].peak_val != snap.peak_wmi_flow_cc) {
            s_ui.dial_specs[4].peak_val = snap.peak_wmi_flow_cc;
            lv_obj_invalidate(s_ui.dial_overlays[4]);
        }

        lv_label_set_text_fmt(s_ui.t4_val_flow, "%u",
                              static_cast<unsigned>(snap.injectables.wmi_flow_cc_min));
        lv_obj_set_style_text_color(s_ui.t4_val_flow, wmi_fault ? pal.crit_red : pal.text_primary, 0);
        lv_label_set_text_fmt(s_ui.t4_peak_lbl, "PK %u",
                              static_cast<unsigned>(snap.peak_wmi_flow_cc));

        if (wmi_fault) {
            lv_label_set_text(s_ui.t4_duty_lbl, "FLOW FAULT!");
            lv_obj_set_style_text_color(s_ui.t4_duty_lbl, pal.crit_red, 0);
        } else {
            lv_label_set_text_fmt(s_ui.t4_duty_lbl, "DUTY %u%%",
                                  static_cast<unsigned>(snap.injectables.wmi_duty_pct));
            lv_obj_set_style_text_color(s_ui.t4_duty_lbl, pal.arc_secondary, 0);
        }

        uint8_t tank = snap.injectables.wmi_tank_pct;
        lv_label_set_text_fmt(s_ui.t4_bot_lbl, "TANK %u%%  %s",
                              static_cast<unsigned>(tank),
                              (wmi_fault || tank < 12U) ? "LOW" : "OK");
        lv_obj_set_style_text_color(s_ui.t4_bot_lbl,
                                    (wmi_fault || tank < 12U) ? pal.crit_red :
                                    (tank < 28U) ? pal.warn_amber : pal.ok_green, 0);

        s_cache.peak_wmi_flow_cc = snap.peak_wmi_flow_cc;
    }

    // 7B. Tile 5 — Propane (C3H8)
    if (first || inj_changed || emp_changed || snap.peak_propane_psi != s_cache.peak_propane_psi ||
        ((sys_f ^ prev_f) & MAYO_SYS_FLAG_PROP_ACTIVE) != 0) {

        const uint16_t p_psi = snap.injectables.propane_psi;
        const uint8_t  p_dty = snap.turbo_emp.propane_duty_pct;
        const bool     p_on  = (sys_f & MAYO_SYS_FLAG_PROP_ACTIVE) != 0 || p_dty > 0;

        lv_arc_set_value(s_ui.t5_arc_psi,  clamp_i32(p_psi, 0, 300));
        lv_arc_set_value(s_ui.t5_arc_duty, clamp_i32(p_dty, 0, 100));

        lv_color_t p_col = (p_psi < 80U || p_psi > 265U) ? pal.crit_red : pal.warn_amber;
        lv_obj_set_style_arc_color(s_ui.t5_arc_psi, p_col, LV_PART_INDICATOR);

        if (s_ui.dial_specs[5].peak_val != snap.peak_propane_psi) {
            s_ui.dial_specs[5].peak_val = snap.peak_propane_psi;
            lv_obj_invalidate(s_ui.dial_overlays[5]);
        }

        lv_label_set_text_fmt(s_ui.t5_val_psi, "%u", static_cast<unsigned>(p_psi));
        lv_label_set_text_fmt(s_ui.t5_peak_lbl, "PK %u", static_cast<unsigned>(snap.peak_propane_psi));
        lv_label_set_text_fmt(s_ui.t5_duty_lbl, "STAGE %u%%", static_cast<unsigned>(p_dty));
        lv_label_set_text_fmt(s_ui.t5_bot_lbl, "%s  %dF",
                              p_on ? "VAPOR ON" : "STANDBY",
                              static_cast<int>(snap.turbo_emp.bottle_temp_f));
        lv_obj_set_style_text_color(s_ui.t5_bot_lbl, p_on ? pal.ok_green : pal.text_secondary, 0);

        s_cache.peak_propane_psi = snap.peak_propane_psi;
    }

    // 7C. Tile 6 — Nitrous (N2O)
    if (first || inj_changed || emp_changed || snap.peak_nitrous_psi != s_cache.peak_nitrous_psi ||
        ((sys_f ^ prev_f) & MAYO_SYS_FLAG_N2O_ARMED) != 0) {

        const uint16_t n_psi = snap.injectables.nitrous_psi;
        const uint8_t  n_dty = snap.turbo_emp.n2o_duty_pct;
        const bool     armed = (sys_f & MAYO_SYS_FLAG_N2O_ARMED) != 0;

        lv_arc_set_value(s_ui.t6_arc_psi,  clamp_i32(n_psi, 0, 1400));
        lv_arc_set_value(s_ui.t6_arc_duty, clamp_i32(n_dty, 0, 100));

        lv_color_t n_col = (n_psi < 750U || n_psi >= 1200U) ? pal.crit_red :
                           (n_psi >= 1100U || n_psi < 860U) ? pal.warn_amber : pal.ok_green;
        lv_obj_set_style_arc_color(s_ui.t6_arc_psi, n_col, LV_PART_INDICATOR);

        if (s_ui.dial_specs[6].peak_val != snap.peak_nitrous_psi) {
            s_ui.dial_specs[6].peak_val = snap.peak_nitrous_psi;
            lv_obj_invalidate(s_ui.dial_overlays[6]);
        }

        lv_label_set_text_fmt(s_ui.t6_val_psi, "%u", static_cast<unsigned>(n_psi));
        lv_label_set_text_fmt(s_ui.t6_peak_lbl, "PK %u", static_cast<unsigned>(snap.peak_nitrous_psi));
        lv_label_set_text_fmt(s_ui.t6_sol_lbl, "SOL %u%%  %dF",
                              static_cast<unsigned>(n_dty),
                              static_cast<int>(snap.turbo_emp.bottle_temp_f));

        if (armed) {
            lv_label_set_text(s_ui.t6_n2o_lbl, "N2O ARMED");
            lv_obj_set_style_bg_color(s_ui.t6_n2o_pill, pal.crit_red, 0);
            lv_obj_set_style_border_color(s_ui.t6_n2o_pill, lv_color_hex(0xFFFFFF), 0);
            lv_obj_set_style_text_color(s_ui.t6_n2o_lbl, lv_color_hex(0xFFFFFF), 0);
        } else {
            lv_label_set_text(s_ui.t6_n2o_lbl, "N2O SAFE");
            style_pill(s_ui.t6_n2o_pill, pal);
            lv_obj_set_style_text_color(s_ui.t6_n2o_lbl, pal.ok_green, 0);
        }

        s_cache.peak_nitrous_psi = snap.peak_nitrous_psi;
    }

    // 7D. Tile 7 — Exhaust Manifold Drive Pressure (EMP / Altitude)
    if (first || emp_changed || boost_changed || snap.peak_emp_psi_x10 != s_cache.peak_emp_psi_x10) {
        const uint16_t emp_x10 = snap.turbo_emp.emp_psi_x10;
        const uint16_t bst_x10 = snap.boost_air.boost_total_x10;

        lv_arc_set_value(s_ui.t7_arc_emp,   clamp_i32(emp_x10, 0, 1000));
        lv_arc_set_value(s_ui.t7_arc_boost, clamp_i32(bst_x10, 0, 700));

        lv_color_t emp_col = (emp_x10 >= 850U) ? pal.crit_red :
                             (emp_x10 >= 720U) ? pal.warn_amber : pal.arc_primary;
        lv_obj_set_style_arc_color(s_ui.t7_arc_emp, emp_col, LV_PART_INDICATOR);

        if (s_ui.dial_specs[7].peak_val != snap.peak_emp_psi_x10) {
            s_ui.dial_specs[7].peak_val = snap.peak_emp_psi_x10;
            lv_obj_invalidate(s_ui.dial_overlays[7]);
        }

        lv_label_set_text_fmt(s_ui.t7_val_emp, "%u.%u",
                              static_cast<unsigned>(emp_x10 / 10U),
                              static_cast<unsigned>(emp_x10 % 10U));
        lv_label_set_text_fmt(s_ui.t7_peak_lbl, "PK %u.%u",
                              static_cast<unsigned>(snap.peak_emp_psi_x10 / 10U),
                              static_cast<unsigned>(snap.peak_emp_psi_x10 % 10U));

        uint32_t denom = (bst_x10 >= 20U) ? bst_x10 : 20U;
        uint32_t ratio_x100 = (static_cast<uint32_t>(emp_x10) * 100U) / denom;
        if (ratio_x100 > 999U) ratio_x100 = 999U;
        lv_label_set_text_fmt(s_ui.t7_ratio_lbl, "DRV %u.%02u:1",
                              static_cast<unsigned>(ratio_x100 / 100U),
                              static_cast<unsigned>(ratio_x100 % 100U));
        lv_obj_set_style_text_color(s_ui.t7_ratio_lbl,
                                    (ratio_x100 > 145U) ? pal.crit_red :
                                    (ratio_x100 > 128U) ? pal.warn_amber : pal.ok_green, 0);

        lv_label_set_text_fmt(s_ui.t7_bot_lbl, "ALT %u FT",
                              static_cast<unsigned>(snap.turbo_emp.altitude_ft));

        s_cache.peak_emp_psi_x10 = snap.peak_emp_psi_x10;
    }

    s_cache.boost_air   = snap.boost_air;
    s_cache.injectables = snap.injectables;
    s_cache.turbo_emp   = snap.turbo_emp;

    // 8. Tile 8 — 01E Drivetrain (0x615)
    if (first || memcmp(&snap.drivetrain, &s_cache.drivetrain, sizeof(snap.drivetrain)) != 0 ||
        snap.peak_speed_mph_x10 != s_cache.peak_speed_mph_x10) {

        lv_arc_set_value(s_ui.t8_arc_trans, clamp_i32(snap.drivetrain.trans_01e_f, 60, 280));
        lv_arc_set_value(s_ui.t8_arc_diff,  clamp_i32(snap.drivetrain.rear_diff_f, 60, 280));

        const char *gear_str = "N";
        char gear_num[4] = {};
        if (snap.drivetrain.gear >= 1 && snap.drivetrain.gear <= 6) {
            snprintf(gear_num, sizeof(gear_num), "%u", static_cast<unsigned>(snap.drivetrain.gear));
            gear_str = gear_num;
        } else if (snap.drivetrain.gear == MAYO_GEAR_REVERSE) {
            gear_str = "R";
        }
        lv_label_set_text(s_ui.t8_gear_lbl, gear_str);

        lv_label_set_text_fmt(s_ui.t8_mph_lbl, "%u MPH",
                              static_cast<unsigned>((snap.drivetrain.speed_mph_x10 + 5U) / 10U));
        lv_label_set_text_fmt(s_ui.t8_trans_lbl, "01E\n%dF", static_cast<int>(snap.drivetrain.trans_01e_f));
        lv_label_set_text_fmt(s_ui.t8_diff_lbl,  "DIF\n%dF", static_cast<int>(snap.drivetrain.rear_diff_f));
        lv_bar_set_value(s_ui.t8_slip_bar, clamp_i32(snap.drivetrain.wheel_slip_pct, 0, 50), LV_ANIM_OFF);
        lv_label_set_text_fmt(s_ui.t8_slip_lbl, "SLIP %u%%  PK %u",
                              static_cast<unsigned>(snap.drivetrain.wheel_slip_pct),
                              static_cast<unsigned>(snap.peak_speed_mph_x10 / 10U));

        s_cache.drivetrain         = snap.drivetrain;
        s_cache.peak_speed_mph_x10 = snap.peak_speed_mph_x10;
    }

    // 9. Tile 9 — Audi R8 4-Corner Mag-Ride (0x616 + susp_ai_mode)
    if (first || memcmp(&snap.magride, &s_cache.magride, sizeof(snap.magride)) != 0 ||
        snap.racemaster.susp_ai_mode != s_cache.racemaster.susp_ai_mode) {

        memcpy(s_ui.t9_coil_20ma, snap.magride.coil_20ma, 4);
        memcpy(s_ui.t9_ride_mm,   snap.magride.ride_mm,   4);
        lv_obj_invalidate(s_ui.t9_chassis_canvas);

        for (int i = 0; i < 4; ++i) {
            unsigned ma = static_cast<unsigned>(snap.magride.coil_20ma[i]) * 20U;
            lv_label_set_text_fmt(s_ui.t9_corner_lbl[i], "%u.%uA\n%+d",
                                  ma / 1000U, (ma % 1000U) / 100U,
                                  static_cast<int>(snap.magride.ride_mm[i]));
        }

        const char *m_str = "STREET";
        lv_color_t  m_col = pal.arc_secondary;
        if (snap.racemaster.susp_ai_mode == MAYO_SUSP_MODE_ATTACK) {
            m_str = "ATTACK";
            m_col = pal.warn_amber;
        } else if (snap.racemaster.susp_ai_mode >= MAYO_SUSP_MODE_ORIN_RL) {
            m_str = "ORIN-RL";
            m_col = pal.ok_green;
        }
        lv_label_set_text(s_ui.t9_mode_lbl, m_str);
        lv_obj_set_style_border_color(s_ui.t9_mode_btn, m_col, 0);

        s_cache.magride = snap.magride;
    }

    // 10. Tile 10 — Orin Race Master (0x617)
    const bool mark_flash_now = (now_ms < s_ui.t10_mark_flash_until_ms);
    if ((now_ms - s_ui.t10_last_trail_ms) >= 45U) {
        s_ui.t10_last_trail_ms = now_ms;
        s_ui.t10_trail_head = static_cast<uint8_t>((s_ui.t10_trail_head + 1U) % kGTrailLen);
        s_ui.t10_trail_lat[s_ui.t10_trail_head] = snap.racemaster.lat_g_x100;
        s_ui.t10_trail_lon[s_ui.t10_trail_head] = snap.racemaster.lon_g_x100;
        lv_obj_invalidate(s_ui.t10_g_canvas);
    }

    if (first || memcmp(&snap.racemaster, &s_cache.racemaster, sizeof(snap.racemaster)) != 0 ||
        snap.peak_total_g_x100 != s_cache.peak_total_g_x100 || mark_flash_now != s_cache.mark_flash) {

        int32_t d_cs = snap.racemaster.sector_delta_cs;
        char sign_ch = (d_cs <= 0) ? '-' : '+';
        uint32_t abs_cs = static_cast<uint32_t>(abs(d_cs));
        lv_label_set_text_fmt(s_ui.t10_delta_lbl, "%c%u.%02us",
                              sign_ch,
                              static_cast<unsigned>(abs_cs / 100U),
                              static_cast<unsigned>(abs_cs % 100U));

        const bool ahead = (d_cs <= 0);
        lv_obj_set_style_bg_color(s_ui.t10_delta_pill, ahead ? lv_color_hex(0x062A1B) : lv_color_hex(0x360B11), 0);
        lv_obj_set_style_border_color(s_ui.t10_delta_pill, ahead ? pal.ok_green : pal.crit_red, 0);
        lv_obj_set_style_text_color(s_ui.t10_delta_lbl, ahead ? pal.ok_green : pal.crit_red, 0);

        int32_t lat_tenths = (abs(snap.racemaster.lat_g_x100) + 5) / 10;
        int32_t lon_tenths = (abs(snap.racemaster.lon_g_x100) + 5) / 10;
        uint32_t pk_tenths = (snap.peak_total_g_x100 + 5U) / 10U;
        lv_label_set_text_fmt(s_ui.t10_lat_lbl, "LAT\n%c%d.%dG",
                              (snap.racemaster.lat_g_x100 < 0) ? '-' : '+',
                              static_cast<int>(lat_tenths / 10), static_cast<int>(lat_tenths % 10));
        lv_label_set_text_fmt(s_ui.t10_lon_lbl, "LON\n%c%d.%dG",
                              (snap.racemaster.lon_g_x100 < 0) ? '-' : '+',
                              static_cast<int>(lon_tenths / 10), static_cast<int>(lon_tenths % 10));
        lv_label_set_text_fmt(s_ui.t10_peak_g_lbl, "PK %u.%uG",
                              static_cast<unsigned>(pk_tenths / 10U),
                              static_cast<unsigned>(pk_tenths % 10U));

        if (mark_flash_now) {
            lv_label_set_text(s_ui.t10_mark_lbl, "MARKED!");
            lv_obj_set_style_bg_color(s_ui.t10_mark_btn, pal.ok_green, 0);
            lv_obj_set_style_border_color(s_ui.t10_mark_btn, lv_color_hex(0xFFFFFF), 0);
            lv_obj_set_style_text_color(s_ui.t10_mark_lbl, lv_color_hex(0x04120B), 0);
        } else {
            lv_label_set_text(s_ui.t10_mark_lbl, "MARK LOG");
            lv_obj_set_style_bg_color(s_ui.t10_mark_btn, pal.card_bg, 0);
            lv_obj_set_style_border_color(s_ui.t10_mark_btn, pal.arc_primary, 0);
            lv_obj_set_style_text_color(s_ui.t10_mark_lbl, pal.text_primary, 0);
        }

        lv_obj_invalidate(s_ui.t10_g_canvas);
        s_cache.racemaster        = snap.racemaster;
        s_cache.peak_total_g_x100 = snap.peak_total_g_x100;
        s_cache.mark_flash        = mark_flash_now;
    }

    // 11. Tile 11 + Per-Pod Momentary Anomaly State & Top Feedback Banner
    const bool anom_held_now  = snap.anomaly_moment_held;
    const bool anom_flash_now = !anom_held_now && (snap.anomaly_total_count > 0) &&
                                ((now_ms - snap.last_anomaly_release_ms) < 750U);
    uint16_t hold_tenths = 0;
    if (anom_held_now) {
        uint32_t el = (now_ms >= snap.anomaly_press_start_ms) ? (now_ms - snap.anomaly_press_start_ms) : 0U;
        hold_tenths = static_cast<uint16_t>(el / 100U);
    }

    if (first || anom_held_now != s_cache.anom_held || anom_flash_now != s_cache.anom_flash ||
        snap.anomaly_active_subsys != s_cache.anom_subsys ||
        snap.anomaly_total_count != s_cache.anom_count ||
        hold_tenths != s_cache.anom_tenths) {

        // Highlight individual gauge [! ANOM] button if its pod is currently held
        for (uint8_t i = 0; i < 11; ++i) {
            const bool pod_held = anom_held_now && (snap.anomaly_active_subsys == i);
            lv_obj_set_style_bg_color(s_ui.tile_anom_btns[i],
                                      pod_held ? pal.crit_red : lv_color_hex(0x260B10), 0);
            lv_obj_set_style_border_color(s_ui.tile_anom_btns[i],
                                          pod_held ? lv_color_hex(0xFFFFFF) : pal.crit_red, 0);
            lv_obj_set_style_text_color(s_ui.tile_anom_lbls[i],
                                        pod_held ? lv_color_hex(0xFFFFFF) : lv_color_hex(0xFF8A8A), 0);
            lv_label_set_text(s_ui.tile_anom_lbls[i], pod_held ? "HOLD..." : "! ANOM");
        }

        // Update Pod 11 2x2 pads + status banner
        const lv_color_t pad_borders[4] = {pal.arc_primary, pal.ok_green, pal.warn_amber, pal.crit_red};
        for (int i = 0; i < 4; ++i) {
            const bool p_act = anom_held_now && (snap.anomaly_active_subsys == kPod11Subsys[i]);
            lv_obj_set_style_bg_color(s_ui.t11_pad_btns[i], p_act ? pal.crit_red : pal.card_bg, 0);
            lv_obj_set_style_border_color(s_ui.t11_pad_btns[i],
                                          p_act ? lv_color_hex(0xFFFFFF) : pad_borders[i], 0);
        }

        if (anom_held_now) {
            const char *sname = MayoStateStore::subsysShortName(snap.anomaly_active_subsys);
            lv_label_set_text_fmt(s_ui.t11_status_lbl, "HOLD %s %u.%us",
                                  sname,
                                  static_cast<unsigned>(hold_tenths / 10U),
                                  static_cast<unsigned>(hold_tenths % 10U));
            lv_obj_set_style_bg_color(s_ui.t11_status_pill, pal.crit_red, 0);
            lv_obj_set_style_border_color(s_ui.t11_status_pill, lv_color_hex(0xFFFFFF), 0);
            lv_obj_set_style_text_color(s_ui.t11_status_lbl, lv_color_hex(0xFFFFFF), 0);
            lv_label_set_text(s_ui.t11_bot_lbl, "RELEASE = STAMP");
        } else if (snap.anomaly_total_count > 0) {
            const char *sname = MayoStateStore::subsysShortName(snap.last_anomaly_subsys);
            uint32_t last_t = (snap.last_anomaly_dur_ms + 50U) / 100U;
            lv_label_set_text_fmt(s_ui.t11_status_lbl, "%s %u.%us  #%u",
                                  sname,
                                  static_cast<unsigned>(last_t / 10U),
                                  static_cast<unsigned>(last_t % 10U),
                                  static_cast<unsigned>(snap.anomaly_total_count));
            style_pill(s_ui.t11_status_pill, pal);
            lv_obj_set_style_border_color(s_ui.t11_status_pill, pal.ok_green, 0);
            lv_obj_set_style_text_color(s_ui.t11_status_lbl, pal.ok_green, 0);
            lv_label_set_text(s_ui.t11_bot_lbl, "HOLD PAD = LOG");
        } else {
            lv_label_set_text(s_ui.t11_status_lbl, "READY | TAGS: 0");
            style_pill(s_ui.t11_status_pill, pal);
            lv_obj_set_style_border_color(s_ui.t11_status_pill, pal.arc_primary, 0);
            lv_obj_set_style_text_color(s_ui.t11_status_lbl, pal.text_primary, 0);
            lv_label_set_text(s_ui.t11_bot_lbl, "HOLD PAD = LOG");
        }

        // Top-layer momentary feedback ring & banner
        if (anom_held_now) {
            const char *sname = MayoStateStore::subsysShortName(snap.anomaly_active_subsys);
            lv_label_set_text_fmt(s_ui.anom_lbl, "ANOM %s %u.%us",
                                  sname,
                                  static_cast<unsigned>(hold_tenths / 10U),
                                  static_cast<unsigned>(hold_tenths % 10U));
            lv_obj_set_style_border_color(s_ui.anom_ring, pal.warn_amber, 0);
            lv_obj_set_style_bg_color(s_ui.anom_pill, lv_color_hex(0x2E1C04), 0);
            lv_obj_set_style_border_color(s_ui.anom_pill, pal.warn_amber, 0);
            lv_obj_set_style_text_color(s_ui.anom_lbl, pal.warn_amber, 0);
            lv_obj_clear_flag(s_ui.anom_ring, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(s_ui.anom_pill, LV_OBJ_FLAG_HIDDEN);
        } else if (anom_flash_now) {
            const char *sname = MayoStateStore::subsysShortName(snap.last_anomaly_subsys);
            lv_label_set_text_fmt(s_ui.anom_lbl, "LOGGED %s #%u",
                                  sname,
                                  static_cast<unsigned>(snap.anomaly_total_count));
            lv_obj_set_style_border_color(s_ui.anom_ring, pal.ok_green, 0);
            lv_obj_set_style_bg_color(s_ui.anom_pill, lv_color_hex(0x062819), 0);
            lv_obj_set_style_border_color(s_ui.anom_pill, pal.ok_green, 0);
            lv_obj_set_style_text_color(s_ui.anom_lbl, pal.ok_green, 0);
            lv_obj_clear_flag(s_ui.anom_ring, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(s_ui.anom_pill, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_ui.anom_ring, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_ui.anom_pill, LV_OBJ_FLAG_HIDDEN);
        }

        s_cache.anom_held   = anom_held_now;
        s_cache.anom_flash  = anom_flash_now;
        s_cache.anom_subsys = snap.anomaly_active_subsys;
        s_cache.anom_count  = snap.anomaly_total_count;
        s_cache.anom_tenths = hold_tenths;
    }

    // 12. Pod Setup Quick-Drawer state sync
    if (first || snap.pod_role != s_cache.pod_role || snap.theme_pref != s_cache.theme_pref ||
        snap.brightness_pct != s_cache.brightness) {

        for (uint8_t r = 0; r < MAYO_POD_COUNT; ++r) {
            const bool sel = (r == snap.pod_role);
            lv_obj_set_style_bg_color(s_ui.drawer_role_btns[r], sel ? pal.arc_primary : pal.card_bg, 0);
            lv_obj_set_style_border_color(s_ui.drawer_role_btns[r], sel ? pal.text_primary : pal.card_border, 0);
            lv_obj_set_style_text_color(s_ui.drawer_role_lbls[r],
                                        sel ? lv_color_hex(0x05070B) : pal.text_secondary, 0);
        }

        for (uint8_t t = 0; t < 3; ++t) {
            const bool sel = (t == static_cast<uint8_t>(snap.theme_pref));
            lv_obj_set_style_bg_color(s_ui.drawer_theme_btns[t], sel ? pal.arc_secondary : pal.card_bg, 0);
            lv_obj_set_style_border_color(s_ui.drawer_theme_btns[t], sel ? pal.text_primary : pal.card_border, 0);
            lv_obj_set_style_text_color(s_ui.drawer_theme_lbls[t], pal.text_primary, 0);
        }

        if (!lv_slider_is_dragged(s_ui.drawer_bri_slider)) {
            lv_slider_set_value(s_ui.drawer_bri_slider, snap.brightness_pct, LV_ANIM_OFF);
        }
        lv_label_set_text_fmt(s_ui.drawer_bri_lbl, "BRIGHT %u%%",
                              static_cast<unsigned>(snap.brightness_pct));
        lv_label_set_text_fmt(s_ui.drawer_can_lbl, "ROLE P%u  TX 0x%03X",
                              static_cast<unsigned>(snap.pod_role),
                              static_cast<unsigned>(MAYO_CAN_TX_BASE_ID + snap.pod_role));

        s_cache.pod_role   = snap.pod_role;
        s_cache.theme_pref = snap.theme_pref;
        s_cache.brightness = snap.brightness_pct;
    }

    // 13. Long-press Peak Reset visual flash
    const bool peak_flash_now = (now_ms < s_ui.peak_flash_until_ms);
    if (first || peak_flash_now != s_cache.peak_flash) {
        if (peak_flash_now) {
            lv_obj_clear_flag(s_ui.peak_flash_ring, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(s_ui.peak_flash_pill, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_ui.peak_flash_ring, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_ui.peak_flash_pill, LV_OBJ_FLAG_HIDDEN);
        }
        s_cache.peak_flash = peak_flash_now;
    }

    // 14. Global Synchronized 6 Hz Warning Strobe (83ms half-period)
    const bool strobe_phase = ((now_ms / MAYO_STROBE_PERIOD_HALF_MS) & 1U) == 0U;
    const bool strobe_vis   = (snap.active_alarm != MAYO_ALARM_NONE) && strobe_phase;
    if (first || snap.active_alarm != s_cache.alarm || strobe_vis != s_cache.strobe_on) {
        if (snap.active_alarm != MAYO_ALARM_NONE && snap.active_alarm != s_cache.alarm) {
            lv_label_set_text(s_ui.strobe_lbl, MayoStateStore::alarmText(snap.active_alarm));
        }
        if (strobe_vis) {
            lv_obj_clear_flag(s_ui.strobe_ring, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(s_ui.strobe_pill, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_ui.strobe_ring, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_ui.strobe_pill, LV_OBJ_FLAG_HIDDEN);
        }
        s_cache.alarm     = snap.active_alarm;
        s_cache.strobe_on = strobe_vis;
    }

    s_cache.initialized = true;
}
