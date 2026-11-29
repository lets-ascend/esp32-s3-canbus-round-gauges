/**
 * @file hal_macos_sdl.cpp
 * @brief Native Apple Silicon macOS Simulator HAL (SDL2 + LVGL 8.4)
 *        - Renders 360x360 circular-masked DFR1221 IPS pod inside a 420x436 CNC bezel window
 *        - Maps mouse drag/swipe, click, double-click, triple-click, and 700ms long-press
 *        - Synthesizes realistic 50 Hz 1 Mbps CAN frames (0x610..0x617) for a Pikes Peak
 *          compound-turbo (GTB2056VK + S257SX-E) 2004 VW Passat B5.5 TDI ("Mayo")
 *        - Keyboard shortcuts:
 *            [1..8] Switch active simulated pod (Pod 0..7)
 *            [N]    Toggle VW B5.5 Indigo Night Mode (#080D29 / #FF1E1E)
 *            [A]    Toggle Critical Red Strobe Alarm
 *            [S]    Toggle automated Pikes Peak WOT 6-gear dyno/hillclimb sweep
 *            [D]    Toggle Top-Bezel Pod Setup Quick-Drawer
 *            [R]    Reset Peak-Hold registers
 */

#ifdef MAYO_TARGET_MACOS_SIM

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <lvgl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "board_pins.h"
#include "mayo_hal.h"
#include "mayo_can_1mbps.h"
#include "mayo_state.h"
#include "ui/ui_gauges.h"

// ============================================================================
// WINDOW & VIEWPORT CONSTANTS
// ============================================================================
static constexpr int kWinWidth   = 420;
static constexpr int kWinHeight  = 420;
static constexpr int kPadX       = (kWinWidth - MAYO_DISP_WIDTH) / 2;   // 30
static constexpr int kPadY       = (kWinHeight - MAYO_DISP_HEIGHT) / 2; // 30

// ============================================================================
// SDL2 + LVGL STATE
// ============================================================================
static SDL_Window   *s_window     = nullptr;
static SDL_Renderer *s_renderer   = nullptr;
static SDL_Texture  *s_texture    = nullptr;
static uint32_t      s_argb_fb[kWinWidth * kWinHeight];

static lv_disp_draw_buf_t s_draw_buf;
static lv_color_t         s_lv_buf1[MAYO_DISP_WIDTH * MAYO_DISP_HEIGHT];
static lv_color_t         s_lv_buf2[MAYO_DISP_WIDTH * MAYO_DISP_HEIGHT];
static lv_disp_drv_t      s_disp_drv;
static lv_indev_drv_t     s_indev_drv;
static lv_indev_t        *s_pointer_indev = nullptr;

// Mouse pointer state
static int16_t s_mouse_x       = MAYO_DISP_RADIUS;
static int16_t s_mouse_y       = MAYO_DISP_RADIUS;
static bool    s_mouse_pressed = false;

// Simulation controls
static bool     s_running          = true;
static bool     s_wot_sweep_active = true;   // Start with lively Pikes Peak sweep; toggle with [S]
static bool     s_manual_crit_alm  = false;  // Toggled with [A]
static uint8_t  s_sim_susp_mode    = MAYO_SUSP_MODE_ATTACK;
static uint32_t s_last_sdl_tick    = 0;
static uint32_t s_last_can_50hz_ms = 0;
static uint32_t s_autoclose_ms     = 0;

// ============================================================================
// CNC ALUMINUM CIRCULAR BEZEL COMPOSITOR
// ============================================================================
static void init_bezel_backdrop() {
    const float cx = kWinWidth * 0.5f;
    const float cy = kWinHeight * 0.5f;

    for (int y = 0; y < kWinHeight; ++y) {
        for (int x = 0; x < kWinWidth; ++x) {
            const float dx = (x + 0.5f) - cx;
            const float dy = (y + 0.5f) - cy;
            const float dist = sqrtf(dx * dx + dy * dy);

            uint8_t r = 10, g = 12, b = 16;
            if (dist >= 180.0f && dist <= 198.0f) {
                // Machined chamfered CNC bezel ring around 360px display
                float ring_t = (dist - 180.0f) / 18.0f;
                float spec = 0.55f + 0.45f * (-dx - dy) / (dist + 1.0f);
                int shade = static_cast<int>((36.0f + 28.0f * sinf(ring_t * 3.14159f)) * spec);
                if (shade < 14) shade = 14;
                if (shade > 90) shade = 90;
                r = static_cast<uint8_t>(shade);
                g = static_cast<uint8_t>(shade + 2);
                b = static_cast<uint8_t>(shade + 6);
            } else if (dist > 198.0f) {
                // Dark carbon dash surround
                r = 7; g = 8; b = 11;
            }
            s_argb_fb[y * kWinWidth + x] = (0xFFU << 24) | (r << 16) | (g << 8) | b;
        }
    }
}

static inline uint32_t rgb565_to_argb8888(uint16_t c, uint8_t bri_pct) {
    uint32_t r5 = (c >> 11) & 0x1FU;
    uint32_t g6 = (c >> 5)  & 0x3FU;
    uint32_t b5 =  c        & 0x1FU;

    uint32_t r8 = (r5 * 527U + 23U) >> 6;
    uint32_t g8 = (g6 * 259U + 33U) >> 6;
    uint32_t b8 = (b5 * 527U + 23U) >> 6;

    // Simulate LEDC PWM backlight brightness (20..100%)
    uint32_t scale = 75U + (static_cast<uint32_t>(bri_pct) * 180U) / 100U;
    r8 = (r8 * scale) >> 8;
    g8 = (g8 * scale) >> 8;
    b8 = (b8 * scale) >> 8;

    return (0xFFU << 24) | (r8 << 16) | (g8 << 8) | b8;
}

static void sdl_disp_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    const uint8_t bri = mayoState().getBrightnessPct();
    const float r_max_sq = static_cast<float>(MAYO_DISP_RADIUS * MAYO_DISP_RADIUS);

    for (int32_t y = area->y1; y <= area->y2; ++y) {
        const float dy = (y + 0.5f) - MAYO_DISP_RADIUS;
        for (int32_t x = area->x1; x <= area->x2; ++x) {
            const float dx = (x + 0.5f) - MAYO_DISP_RADIUS;
            const float d2 = dx * dx + dy * dy;
            const uint16_t raw = color_p->full;
            color_p++;

            if (d2 <= r_max_sq) {
                const int wx = kPadX + x;
                const int wy = kPadY + y;
                s_argb_fb[wy * kWinWidth + wx] = rgb565_to_argb8888(raw, bri);
            }
        }
    }

    if (lv_disp_flush_is_last(drv) && s_renderer && s_texture) {
        SDL_UpdateTexture(s_texture, nullptr, s_argb_fb, kWinWidth * static_cast<int>(sizeof(uint32_t)));
        SDL_RenderClear(s_renderer);
        SDL_RenderCopy(s_renderer, s_texture, nullptr, nullptr);
        SDL_RenderPresent(s_renderer);
    }

    lv_disp_flush_ready(drv);
}

static void sdl_pointer_read_cb(lv_indev_drv_t *drv, lv_indev_data_t *data) {
    (void)drv;
    data->point.x = s_mouse_x;
    data->point.y = s_mouse_y;
    data->state   = s_mouse_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void update_window_title() {
    if (!s_window) return;
    MayoTelemetrySnapshot snap = mayoState().snapshot(mayo_hal_millis());
    char title[160];
    snprintf(title, sizeof(title),
             "Mayo B5.5 TDI 8-Pod HMI | Pod %u (Tile %u, TX 0x%03X) | %s | %s%s",
             static_cast<unsigned>(snap.pod_role),
             static_cast<unsigned>(ui_gauges_get_active_tile()),
             static_cast<unsigned>(MAYO_CAN_TX_BASE_ID + snap.pod_role),
             snap.night_mode_active ? "VW B5.5 INDIGO" : "DAYLIGHT RACE",
             s_wot_sweep_active ? "WOT PIKES PEAK SWEEP" : "IDLE / CRUISE",
             s_manual_crit_alm ? " [ALARM!]" : "");
    SDL_SetWindowTitle(s_window, title);
}

// ============================================================================
// HAL CALLBACKS (POD -> S32K312 CAN TX + NVS SIMULATION)
// ============================================================================
static void sim_on_tx_cmd(mayo_pod_cmd_type_t cmd_type, uint16_t cmd_val) {
    uint8_t role = mayoState().getPodRole();
    uint32_t tx_id = MAYO_CAN_TX_BASE_ID + role;

    mayo_can_pod_cmd_t pkt{};
    pkt.pod_id    = role;
    pkt.cmd_type  = static_cast<uint8_t>(cmd_type);
    pkt.cmd_val   = cmd_val;
    pkt.uptime_ms = mayo_hal_millis();

    const uint8_t *b = reinterpret_cast<const uint8_t *>(&pkt);
    printf("[CAN1 1Mbps TX] 0x%03X [8] %02X %02X %02X %02X %02X %02X %02X %02X  (Pod=%u Cmd=%u Val=%u)\n",
           static_cast<unsigned>(tx_id),
           b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
           static_cast<unsigned>(role),
           static_cast<unsigned>(cmd_type),
           static_cast<unsigned>(cmd_val));
    fflush(stdout);

    // Loopback Mag-Ride mode step into simulated S32K312 gateway
    if (cmd_type == MAYO_CMD_STEP_MAGRIDE) {
        s_sim_susp_mode = static_cast<uint8_t>(cmd_val % MAYO_SUSP_MODE_COUNT);
    }
    mayoState().notifyTxSent();
}

static void sim_on_save_role(uint8_t new_role) {
    printf("[SIM NVS] Saved permanent pod_role = %u (CAN TX ID = 0x%03X)\n",
           static_cast<unsigned>(new_role),
           static_cast<unsigned>(MAYO_CAN_TX_BASE_ID + new_role));
    update_window_title();
}

static void sim_on_set_brightness(uint8_t pct) {
    (void)pct;
    if (lv_scr_act()) {
        lv_obj_invalidate(lv_scr_act());
    }
}

static void sim_on_save_theme_pref(MayoThemePref pref) {
    printf("[SIM NVS] Saved theme_pref = %u\n", static_cast<unsigned>(pref));
    update_window_title();
}

// ============================================================================
// REALISTIC PIKES PEAK COMPOUND-TURBO TDI PHYSICS ENGINE (50 Hz, 0x610..0x617)
// ============================================================================
static void step_pikes_peak_physics_50hz(uint32_t now_ms) {
    const float t = now_ms * 0.001f;

    mayo_can_boost_air_t   f610{};
    mayo_can_egt_rpm_t     f611{};
    mayo_can_vitals_t      f612{};
    mayo_can_fuel_t        f613{};
    mayo_can_injectables_t f614{};
    mayo_can_drivetrain_t  f615{};
    mayo_can_magride_t     f616{};
    mayo_can_racemaster_t  f617{};

    if (s_wot_sweep_active) {
        // 28-second Pikes Peak Hill-Climb WOT sector cycle through gears 2..6
        const float cycle = fmodf(t, 28.0f);
        uint8_t gear = 2;
        float gear_prog = 0.0f;
        if (cycle < 4.0f)       { gear = 2; gear_prog = cycle / 4.0f; }
        else if (cycle < 8.5f)  { gear = 3; gear_prog = (cycle - 4.0f) / 4.5f; }
        else if (cycle < 14.0f) { gear = 4; gear_prog = (cycle - 8.5f) / 5.5f; }
        else if (cycle < 20.5f) { gear = 5; gear_prog = (cycle - 14.0f) / 6.5f; }
        else if (cycle < 25.0f) { gear = 6; gear_prog = (cycle - 20.5f) / 4.5f; }
        else {
            // Hard hairpin braking zone into Devil's Playground corner!
            gear = 3;
            gear_prog = 0.35f;
        }

        const bool braking_zone = (cycle >= 25.0f);
        const float throttle = braking_zone ? 0.05f : (0.78f + 0.22f * sinf(gear_prog * 3.14159f * 0.85f));

        // RPM: 2450 .. 5150 RPM PD TDI race cam powerband
        float rpm_f = braking_zone
            ? (4300.0f - (cycle - 25.0f) * 520.0f)
            : (2550.0f + gear_prog * 2550.0f);

        // Compound boost: GTB2056VK HP spools instantly, S257SX-E LP builds massive top-end (up to 64.5 PSI total!)
        float boost_tot = braking_zone
            ? (8.0f + 4.0f * cosf((cycle - 25.0f) * 1.5f))
            : (18.0f + throttle * (34.0f + gear * 2.6f) * (0.45f + 0.55f * sinf(gear_prog * 1.45f)));
        if (boost_tot > 66.5f) boost_tot = 66.5f;
        float boost_lp = boost_tot * 0.56f;

        // Pikes Peak altitude climb: 71.5 kPa (Start 9,390 ft) -> 59.8 kPa (Summit 14,115 ft)
        float baro_kpa = 71.5f - (fmodf(t * 0.35f, 11.7f));

        // EGTs: GTB2056VK HP pre-turbo sweeps 820F -> 1525F under heavy load
        float egt_hp = braking_zone
            ? (960.0f - (cycle - 25.0f) * 90.0f)
            : (880.0f + boost_tot * 9.6f + gear * 14.0f);
        if (s_manual_crit_alm) {
            egt_hp = 1625.0f; // Breaches >=1550F strobe threshold
        }
        float egt_lp = egt_hp - (135.0f + boost_lp * 2.1f);

        f610.boost_total_x10 = static_cast<uint16_t>(boost_tot * 10.0f);
        f610.boost_lp_x10    = static_cast<uint16_t>(boost_lp * 10.0f);
        f610.baro_kpa_x10    = static_cast<uint16_t>(baro_kpa * 10.0f);
        f610.iat_f_x10       = static_cast<int16_t>((84.0f + boost_tot * 0.42f) * 10.0f);

        f611.egt_hp_f        = static_cast<uint16_t>(egt_hp);
        f611.egt_lp_f        = static_cast<uint16_t>(egt_lp);
        f611.interstage_f    = static_cast<int16_t>(135.0f + boost_lp * 3.4f);
        f611.rpm             = static_cast<uint16_t>(rpm_f);

        f612.oil_psi_x10     = static_cast<uint16_t>(260.0f + (rpm_f * 0.115f));
        f612.oil_temp_f      = static_cast<int16_t>(212.0f + 8.0f * sinf(t * 0.08f));
        f612.coolant_f       = static_cast<int16_t>(194.0f + 5.0f * sinf(t * 0.06f));
        f612.batt_mv         = static_cast<uint16_t>(14080 + static_cast<int>(40.0f * sinf(t * 1.7f)));

        float lambda = braking_zone ? 1.55f : (1.18f - throttle * 0.34f);
        f613.lambda_x1000    = static_cast<uint16_t>(lambda * 1000.0f);
        f613.tandem_psi_x10  = static_cast<uint16_t>((45.0f + rpm_f * 0.0165f) * 10.0f);
        f613.lift_psi_x10    = static_cast<uint16_t>((9.8f - throttle * 1.1f) * 10.0f);
        f613.fuel_temp_f     = static_cast<int16_t>(79.0f + 4.0f * sinf(t * 0.1f));

        // Progressive WMI + Propane + N2O staging above 32 PSI boost
        float wmi_pct = (boost_tot > 25.0f && !braking_zone) ? ((boost_tot - 25.0f) * 2.4f) : 0.0f;
        if (wmi_pct > 100.0f) wmi_pct = 100.0f;
        f614.wmi_duty_pct    = static_cast<uint8_t>(wmi_pct);
        f614.wmi_tank_pct    = static_cast<uint8_t>(92U - (static_cast<uint32_t>(t) / 20U) % 45U);
        f614.wmi_flow_cc_min = static_cast<uint16_t>(wmi_pct * 14.5f);
        f614.propane_psi     = static_cast<uint16_t>(192.0f - wmi_pct * 0.18f);
        f614.nitrous_psi     = static_cast<uint16_t>(975.0f - 25.0f * sinf(t * 0.05f));

        float mph = (rpm_f * gear) / 235.0f;
        f615.trans_01e_f     = static_cast<int16_t>(178.0f + 10.0f * sinf(t * 0.07f));
        f615.rear_diff_f     = static_cast<int16_t>(164.0f + 8.0f * cosf(t * 0.07f));
        f615.speed_mph_x10   = static_cast<uint16_t>(mph * 10.0f);
        f615.gear            = gear;
        f615.wheel_slip_pct  = braking_zone ? 2U : static_cast<uint8_t>((boost_tot > 52.0f) ? (4 + (now_ms / 90) % 9) : 1);

        // Cornering + pitch dynamics for Friction Circle & Audi R8 Mag-Ride
        float lat_g = 1.18f * sinf(t * 0.85f) * (braking_zone ? 1.12f : 0.78f);
        float lon_g = braking_zone ? -1.24f : (0.35f + 0.42f * throttle * (7 - gear) / 5.0f);

        int base_coil = (s_sim_susp_mode == MAYO_SUSP_MODE_STREET)  ? 18 :
                        (s_sim_susp_mode == MAYO_SUSP_MODE_ATTACK)  ? 46 : 62;

        // Roll & pitch transfer across [FL, FR, RL, RR]
        float roll_mm  = lat_g * 14.0f;
        float pitch_mm = lon_g * 12.0f; // +lon squats rear, -lon dives front
        float rh[4] = {
            +pitch_mm - roll_mm, // FL
            +pitch_mm + roll_mm, // FR
            -pitch_mm - roll_mm, // RL
            -pitch_mm + roll_mm  // RR
        };
        for (int i = 0; i < 4; ++i) {
            int c_val = base_coil + static_cast<int>(fabsf(rh[i]) * 1.4f);
            if (c_val > 98) c_val = 98;
            f616.coil_20ma[i] = static_cast<uint8_t>(c_val);
            f616.ride_mm[i]   = static_cast<int8_t>(rh[i]);
        }

        f617.lat_g_x100      = static_cast<int16_t>(lat_g * 100.0f);
        f617.lon_g_x100      = static_cast<int16_t>(lon_g * 100.0f);
        f617.sector_delta_cs = static_cast<int16_t>(-48.0f + 65.0f * sinf(t * 0.22f));
        f617.susp_ai_mode    = s_sim_susp_mode;

        uint8_t flags = 0;
        if (boost_tot > 42.0f && !braking_zone) {
            flags |= MAYO_SYS_FLAG_N2O_ARMED;
        }
        if (s_manual_crit_alm) {
            flags |= MAYO_SYS_FLAG_CRIT_ALARM;
        }
        f617.sys_flags = flags;
    } else {
        // Warm Pikes Peak Staging Line Idle (920 RPM PD TDI lope)
        float lope = sinf(t * 9.0f);
        f610.boost_total_x10 = static_cast<uint16_t>(12 + 3 * lope);
        f610.boost_lp_x10    = 6;
        f610.baro_kpa_x10    = 715; // 71.5 kPa @ 9,390 ft start line
        f610.iat_f_x10       = 740;

        f611.egt_hp_f        = s_manual_crit_alm ? 1610U : static_cast<uint16_t>(365 + 8 * lope);
        f611.egt_lp_f        = static_cast<uint16_t>(295 + 5 * lope);
        f611.interstage_f    = 96;
        f611.rpm             = static_cast<uint16_t>(920 + 18 * lope);

        f612.oil_psi_x10     = 315;
        f612.oil_temp_f      = 186;
        f612.coolant_f       = 188;
        f612.batt_mv         = 14120;

        f613.lambda_x1000    = 1420;
        f613.tandem_psi_x10  = 385;
        f613.lift_psi_x10    = 96;
        f613.fuel_temp_f     = 76;

        f614.wmi_duty_pct    = 0;
        f614.wmi_tank_pct    = 94;
        f614.wmi_flow_cc_min = 0;
        f614.propane_psi     = 190;
        f614.nitrous_psi     = 965;

        f615.trans_01e_f     = 152;
        f615.rear_diff_f     = 138;
        f615.speed_mph_x10   = 0;
        f615.gear            = MAYO_GEAR_NEUTRAL;
        f615.wheel_slip_pct  = 0;

        uint8_t base_c = (s_sim_susp_mode == MAYO_SUSP_MODE_STREET) ? 15 :
                         (s_sim_susp_mode == MAYO_SUSP_MODE_ATTACK) ? 40 : 52;
        for (int i = 0; i < 4; ++i) {
            f616.coil_20ma[i] = base_c;
            f616.ride_mm[i]   = 0;
        }

        f617.lat_g_x100      = 0;
        f617.lon_g_x100      = 0;
        f617.sector_delta_cs = 0;
        f617.susp_ai_mode    = s_sim_susp_mode;
        f617.sys_flags       = s_manual_crit_alm ? MAYO_SYS_FLAG_CRIT_ALARM : 0;
    }

    // Feed all 8 packed wire frames into the shared CAN parser
    MayoStateStore &st = mayoState();
    st.ingestCanFrame(MAYO_CAN_ID_BOOST_AIR,   reinterpret_cast<const uint8_t *>(&f610), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_EGT_RPM,     reinterpret_cast<const uint8_t *>(&f611), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_VITALS,      reinterpret_cast<const uint8_t *>(&f612), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_FUEL,        reinterpret_cast<const uint8_t *>(&f613), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_INJECTABLES, reinterpret_cast<const uint8_t *>(&f614), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_DRIVETRAIN,  reinterpret_cast<const uint8_t *>(&f615), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_MAGRIDE,     reinterpret_cast<const uint8_t *>(&f616), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_RACE_MASTER, reinterpret_cast<const uint8_t *>(&f617), 8, now_ms);
}

// ============================================================================
// SDL2 EVENT PUMP (KEYBOARD + MULTI-CLICK + DRAG/SWIPE)
// ============================================================================
static void translate_mouse_coords(int wx, int wy) {
    int lx = wx - kPadX;
    int ly = wy - kPadY;
    if (lx < 0) lx = 0;
    if (lx >= MAYO_DISP_WIDTH)  lx = MAYO_DISP_WIDTH - 1;
    if (ly < 0) ly = 0;
    if (ly >= MAYO_DISP_HEIGHT) ly = MAYO_DISP_HEIGHT - 1;
    s_mouse_x = static_cast<int16_t>(lx);
    s_mouse_y = static_cast<int16_t>(ly);
}

static void toggle_indigo_night_mode() {
    MayoThemePref cur = mayoState().getThemePref();
    MayoThemePref next = (cur == MAYO_THEME_VW_B55_NIGHT)
        ? MAYO_THEME_DAYLIGHT_RACE
        : MAYO_THEME_VW_B55_NIGHT;
    mayoState().setThemePref(next, true);
    update_window_title();
}

static void pump_sdl_events() {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_QUIT:
                s_running = false;
                break;

            case SDL_MOUSEMOTION:
                translate_mouse_coords(ev.motion.x, ev.motion.y);
                break;

            case SDL_MOUSEBUTTONDOWN:
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    translate_mouse_coords(ev.button.x, ev.button.y);
                    s_mouse_pressed = true;

                    // Double-click near top arc toggles Pod Setup Quick-Drawer;
                    // Triple-click anywhere toggles Daylight <-> VW B5.5 Indigo Night!
                    if (ev.button.clicks == 2 && s_mouse_y < 60) {
                        ui_gauges_set_drawer_open(!ui_gauges_is_drawer_open(), true);
                    } else if (ev.button.clicks >= 3) {
                        toggle_indigo_night_mode();
                    }
                }
                break;

            case SDL_MOUSEBUTTONUP:
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    translate_mouse_coords(ev.button.x, ev.button.y);
                    s_mouse_pressed = false;
                }
                break;

            case SDL_KEYDOWN: {
                SDL_Keycode key = ev.key.keysym.sym;
                if (key == SDLK_ESCAPE || key == SDLK_q) {
                    if (ui_gauges_is_drawer_open()) {
                        ui_gauges_set_drawer_open(false, true);
                    } else {
                        s_running = false;
                    }
                } else if (key >= SDLK_1 && key <= SDLK_8) {
                    uint8_t pod = static_cast<uint8_t>(key - SDLK_1);
                    mayoState().setPodRole(pod, true);
                    ui_gauges_select_tile(pod, LV_ANIM_ON);
                    update_window_title();
                } else if (key == SDLK_n) {
                    toggle_indigo_night_mode();
                } else if (key == SDLK_a) {
                    s_manual_crit_alm = !s_manual_crit_alm;
                    update_window_title();
                } else if (key == SDLK_s) {
                    s_wot_sweep_active = !s_wot_sweep_active;
                    update_window_title();
                } else if (key == SDLK_d) {
                    ui_gauges_set_drawer_open(!ui_gauges_is_drawer_open(), true);
                } else if (key == SDLK_r) {
                    mayoState().resetPeaks(true);
                } else if (key == SDLK_LEFT) {
                    uint8_t cur = ui_gauges_get_active_tile();
                    ui_gauges_select_tile((cur + MAYO_POD_COUNT - 1U) % MAYO_POD_COUNT, LV_ANIM_ON);
                    update_window_title();
                } else if (key == SDLK_RIGHT) {
                    uint8_t cur = ui_gauges_get_active_tile();
                    ui_gauges_select_tile((cur + 1U) % MAYO_POD_COUNT, LV_ANIM_ON);
                    update_window_title();
                }
                break;
            }

            default:
                break;
        }
    }
}

// ============================================================================
// PUBLIC HAL IMPLEMENTATION
// ============================================================================
uint32_t mayo_hal_millis() {
    return SDL_GetTicks();
}

static void save_argb_bmp(const char *path) {
    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormatFrom(
        s_argb_fb,
        kWinWidth,
        kWinHeight,
        32,
        kWinWidth * static_cast<int>(sizeof(uint32_t)),
        SDL_PIXELFORMAT_ARGB8888
    );
    if (surf) {
        SDL_SaveBMP(surf, path);
        SDL_FreeSurface(surf);
    }
}

static void export_showcase_frames(const char *out_dir) {
    // Advance physics along a 5th-gear Pikes Peak WOT pull so peak markers & G-trails populate
    uint32_t sim_t = 15200U;
    for (int step = 0; step < 36; ++step) {
        sim_t += 50U;
        lv_tick_inc(50);
        step_pikes_peak_physics_50hz(sim_t);
        ui_gauges_update(mayoState().snapshot(sim_t), sim_t);
    }

    const MayoThemePref modes[2] = {MAYO_THEME_DAYLIGHT_RACE, MAYO_THEME_VW_B55_NIGHT};
    const char *tags[2]          = {"day", "indigo"};

    for (int m = 0; m < 2; ++m) {
        mayoState().setThemePref(modes[m], false);
        for (uint8_t p = 0; p < MAYO_POD_COUNT; ++p) {
            mayoState().setPodRole(p, false);
            ui_gauges_select_tile(p, LV_ANIM_OFF);
            sim_t += 20U;
            lv_tick_inc(20);
            ui_gauges_update(mayoState().snapshot(sim_t), sim_t);
            lv_refr_now(nullptr);

            char path[512];
            snprintf(path, sizeof(path), "%s/pod_%u_%s.bmp", out_dir, static_cast<unsigned>(p), tags[m]);
            save_argb_bmp(path);
        }
    }
}

bool mayo_hal_init() {
    const char *autoclose_env = getenv("MAYO_SIM_AUTOCLOSE_MS");
    if (autoclose_env && atoi(autoclose_env) > 0) {
        s_autoclose_ms = static_cast<uint32_t>(atoi(autoclose_env));
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "[HAL SDL2] SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

    s_window = SDL_CreateWindow(
        "Mayo B5.5 TDI 8-Pod HMI",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        kWinWidth,
        kWinHeight,
        SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI
    );
    if (!s_window) {
        fprintf(stderr, "[HAL SDL2] SDL_CreateWindow failed: %s\n", SDL_GetError());
        return false;
    }

    s_renderer = SDL_CreateRenderer(s_window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!s_renderer) {
        s_renderer = SDL_CreateRenderer(s_window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!s_renderer) {
        fprintf(stderr, "[HAL SDL2] SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_RenderSetLogicalSize(s_renderer, kWinWidth, kWinHeight);

    s_texture = SDL_CreateTexture(
        s_renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        kWinWidth,
        kWinHeight
    );
    if (!s_texture) {
        fprintf(stderr, "[HAL SDL2] SDL_CreateTexture failed: %s\n", SDL_GetError());
        return false;
    }

    init_bezel_backdrop();

    // Initialize LVGL 8.4
    lv_init();

    lv_disp_draw_buf_init(&s_draw_buf, s_lv_buf1, s_lv_buf2, MAYO_DISP_WIDTH * MAYO_DISP_HEIGHT);
    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res  = MAYO_DISP_WIDTH;
    s_disp_drv.ver_res  = MAYO_DISP_HEIGHT;
    s_disp_drv.flush_cb = sdl_disp_flush_cb;
    s_disp_drv.draw_buf = &s_draw_buf;
    lv_disp_drv_register(&s_disp_drv);

    lv_indev_drv_init(&s_indev_drv);
    s_indev_drv.type    = LV_INDEV_TYPE_POINTER;
    s_indev_drv.read_cb = sdl_pointer_read_cb;
    s_pointer_indev     = lv_indev_drv_register(&s_indev_drv);

    // Register HAL callbacks into shared telemetry store
    MayoHalCallbacks cbs{};
    cbs.on_tx_cmd          = sim_on_tx_cmd;
    cbs.on_save_pod_role   = sim_on_save_role;
    cbs.on_set_brightness  = sim_on_set_brightness;
    cbs.on_save_theme_pref = sim_on_save_theme_pref;
    mayoState().setCallbacks(cbs);

    // Prime initial 50 Hz CAN telemetry frame before building UI
    s_last_sdl_tick = SDL_GetTicks();
    step_pikes_peak_physics_50hz(s_last_sdl_tick);

    ui_gauges_init(s_pointer_indev);
    update_window_title();

    const char *export_dir = getenv("MAYO_EXPORT_DIR");
    if (export_dir && export_dir[0] != '\0') {
        export_showcase_frames(export_dir);
        s_running = false;
        return true;
    }

    printf("======================================================================\n");
    printf(" MAYO-8POD-HMI macOS Simulator (360x360 Circular ST77916 IPS Pod)\n");
    printf(" Shortcuts: [1-8] Switch Pod  [N] B5.5 Indigo Night  [A] Crit Alarm\n");
    printf("            [S] WOT Sweep     [D] Setup Drawer       [R] Reset Peaks\n");
    printf(" Touch UX : Drag L/R = Tileview | Pull Top Bezel = Setup Drawer\n");
    printf("            Hold 700ms = Reset Peaks | Triple-Click = Toggle Night\n");
    printf("======================================================================\n");

    return true;
}

bool mayo_hal_step() {
    if (!s_running) {
        return false;
    }

    const uint32_t now_ms = SDL_GetTicks();
    const uint32_t elapsed = now_ms - s_last_sdl_tick;
    if (elapsed > 0) {
        lv_tick_inc(elapsed);
        s_last_sdl_tick = now_ms;
    }

    pump_sdl_events();

    // Synthesize 50 Hz (20 ms period) 1 Mbps CAN bus frames from NXP S32K312
    if ((now_ms - s_last_can_50hz_ms) >= 20U) {
        s_last_can_50hz_ms = now_ms;
        step_pikes_peak_physics_50hz(now_ms);
    }

    MayoTelemetrySnapshot snap = mayoState().snapshot(now_ms);
    ui_gauges_update(snap, now_ms);
    lv_timer_handler();

    if (s_autoclose_ms > 0 && now_ms >= s_autoclose_ms) {
        s_running = false;
    }

    SDL_Delay(4);
    return s_running;
}

#endif // MAYO_TARGET_MACOS_SIM
