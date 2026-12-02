/**
 * @file hal_macos_sdl.cpp
 * @brief Showroom & Test-Bench macOS Simulator HAL (SDL2 + LVGL 8.4)
 *
 * View Modes:
 *   1. 12-Pod Live Cockpit Cluster (4x3) + Control Deck (1180x784, default)
 *   2. Single-Pod (1x1) + Interactive Control Deck (560x636, press [V] / [Tab] / [Space])
 *   3. Pure 1:1 Hardware Bezel Only (420x420, press [H] to toggle HUD)
 *
 * Interactive Test-Bench Features:
 *   - All 12 gauges live simultaneously (dedicated WMI, Propane, Nitrous, EMP & Anomaly Pad)
 *   - True Momentary Anomaly Logging: hold [X], hold [X] HOLD ANOMALY button, or hold [! ANOM]
 *     on any gauge face / Pod 12 pad to log rising-edge + millisecond duration over 1 Mbps CAN
 *   - Hover-activated alternate-view preview on any pod (Indigo -> Auto Dim -> Setup -> 6Hz Strobe)
 *   - Click-and-drag Manual Throttle / Boost Load Scrub Bar (0..100%) + One-click Fault Injectors
 */

#ifdef MAYO_TARGET_MACOS_SIM

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <lvgl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <vector>

#include "board_pins.h"
#include "mayo_hal.h"
#include "mayo_can_1mbps.h"
#include "mayo_state.h"
#include "ui/ui_gauges.h"

// ============================================================================
// VIEWPORT LAYOUT DIMENSIONS
// ============================================================================
enum SimViewMode : uint8_t {
    SIM_VIEW_SINGLE_DECK   = 0, // 560 x 636: 360x360 pod + full clickable control deck
    SIM_VIEW_COCKPIT_12POD = 1, // 1180 x 784: All 12 pods live in 4x3 grid + control deck
    SIM_VIEW_PURE_BEZEL    = 2  // 420 x 420: Pure 1:1 round hardware bezel only
};

static constexpr int kSingleW  = 560;
static constexpr int kSingleH  = 636;
static constexpr int kSinglePodX = (kSingleW - MAYO_DISP_WIDTH) / 2; // 100
static constexpr int kSinglePodY = 48;

static constexpr int kCockpitW = 1180;
static constexpr int kCockpitH = 784;
static constexpr int kCockpitPodDia = 162; // 4x3 grid fits 13"/14"/16" MacBook screens cleanly

static constexpr int kPureW    = 420;
static constexpr int kPureH    = 420;
static constexpr int kPurePad  = 30;

static constexpr int kMaxFbW   = kCockpitW;
static constexpr int kMaxFbH   = kCockpitH;

// ============================================================================
// CRISP EMBEDDED 5x7 MOTORSPORT BITMAP FONT (ZERO EXTERNAL FONT DEPENDENCY)
// ============================================================================
struct Glyph5x7 {
    char    ch;
    uint8_t rows[7]; // 5-bit row mask (bit 4 = leftmost pixel)
};

static const Glyph5x7 kFont5x7[] = {
    {' ', {0x00,0x00,0x00,0x00,0x00,0x00,0x00}},
    {'!', {0x04,0x04,0x04,0x04,0x04,0x00,0x04}},
    {'#', {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A}},
    {'%', {0x19,0x19,0x02,0x04,0x08,0x13,0x13}},
    {'(', {0x02,0x04,0x08,0x08,0x08,0x04,0x02}},
    {')', {0x08,0x04,0x02,0x02,0x02,0x04,0x08}},
    {'+', {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}},
    {',', {0x00,0x00,0x00,0x00,0x04,0x04,0x08}},
    {'-', {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}},
    {'.', {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}},
    {'/', {0x01,0x02,0x02,0x04,0x08,0x08,0x10}},
    {':', {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}},
    {'<', {0x02,0x04,0x08,0x10,0x08,0x04,0x02}},
    {'=', {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}},
    {'>', {0x08,0x04,0x02,0x01,0x02,0x04,0x08}},
    {'[', {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}},
    {']', {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}},
    {'_', {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}},
    {'|', {0x04,0x04,0x04,0x04,0x04,0x04,0x04}},
    {'0', {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}},
    {'1', {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}},
    {'2', {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}},
    {'3', {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}},
    {'4', {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}},
    {'5', {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}},
    {'6', {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}},
    {'7', {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}},
    {'8', {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}},
    {'9', {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}},
    {'A', {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'B', {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}},
    {'C', {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}},
    {'D', {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}},
    {'E', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}},
    {'F', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}},
    {'G', {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}},
    {'H', {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'I', {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}},
    {'J', {0x07,0x02,0x02,0x02,0x12,0x12,0x0C}},
    {'K', {0x11,0x12,0x14,0x18,0x14,0x12,0x11}},
    {'L', {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}},
    {'M', {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}},
    {'N', {0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
    {'O', {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'P', {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}},
    {'Q', {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}},
    {'R', {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}},
    {'S', {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}},
    {'T', {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}},
    {'U', {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'V', {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}},
    {'W', {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}},
    {'X', {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}},
    {'Y', {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}},
    {'Z', {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}},
};

static const uint8_t *lookup_glyph(char c) {
    char up = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    for (const auto &g : kFont5x7) {
        if (g.ch == up) return g.rows;
    }
    return kFont5x7[0].rows;
}

// ============================================================================
// SIMULATOR GLOBAL STATE
// ============================================================================
static SDL_Window   *s_window        = nullptr;
static SDL_Renderer *s_renderer      = nullptr;
static SDL_Texture  *s_texture       = nullptr;
static int           s_win_w         = kCockpitW;
static int           s_win_h         = kCockpitH;
static SimViewMode   s_view_mode     = SIM_VIEW_COCKPIT_12POD;
static SimViewMode   s_prev_non_pure = SIM_VIEW_COCKPIT_12POD;

// ARGB8888 window canvas + per-pod 360x360 ARGB8888 offscreen cache
static uint32_t s_win_fb[kMaxFbW * kMaxFbH];
static uint32_t s_pod_argb[MAYO_POD_COUNT][MAYO_DISP_WIDTH * MAYO_DISP_HEIGHT];
static uint8_t  s_rendering_pod     = 0;
static uint8_t  s_rendering_bri_pct = 95;
static char     s_pod_stage_tag[MAYO_POD_COUNT][32] = {};
static uint32_t s_pod_stage_col[MAYO_POD_COUNT]     = {};

// LVGL buffers & drivers
static lv_disp_draw_buf_t s_draw_buf;
static lv_color_t         s_lv_buf1[MAYO_DISP_WIDTH * MAYO_DISP_HEIGHT];
static lv_color_t         s_lv_buf2[MAYO_DISP_WIDTH * MAYO_DISP_HEIGHT];
static lv_disp_drv_t      s_disp_drv;
static lv_indev_drv_t     s_indev_drv;
static lv_indev_t        *s_pointer_indev = nullptr;

// Pointer, Hover-Activation & Momentary Anomaly state
static int16_t  s_mouse_x              = MAYO_DISP_RADIUS;
static int16_t  s_mouse_y              = MAYO_DISP_RADIUS;
static bool     s_mouse_pressed        = false;
static bool     s_dragging_load        = false;
static bool     s_deck_anom_held       = false;
static bool     s_key_anom_held        = false;
static int      s_hovered_pod          = -1;   // -1 = none, 0..11 = cursor inside pod bezel
static uint32_t s_hover_enter_ms       = 0;
static uint32_t s_hover_pause_until_ms = 0;

// Showroom / Test-Bench Controls
static bool     s_running           = true;
static bool     s_wot_sweep_active  = true;   // [S] Automated Pikes Peak WOT vs Manual Load
static float    s_manual_load       = 0.72f;  // 0.0 .. 1.0 manual throttle/boost scrubber
static bool     s_auto_tour         = false;  // [P] Background stagger wave
static uint32_t s_last_tour_ms      = 0;

// Fault injectors
static bool     s_fault_high_egt    = false;  // [A] >= 1625F EGT strobe
static bool     s_fault_low_oil     = false;  // [O] 10.8 PSI @ >2400 RPM strobe
static bool     s_fault_wmi         = false;  // [W] WMI flow fault bit strobe
static bool     s_fault_can_drop    = false;  // [C] Halts 50Hz CAN -> >1000ms NO CAN BUS strobe

static uint8_t  s_sim_susp_mode     = MAYO_SUSP_MODE_ORIN_RL;
static uint32_t s_last_sdl_tick     = 0;
static uint32_t s_last_can_50hz_ms  = 0;
static uint32_t s_autoclose_ms      = 0;

// Live CAN TX monitor banner
static uint32_t s_last_tx_flash_ms  = 0;
static char     s_last_tx_summary[64] = "READY";

// ============================================================================
// CLICKABLE ON-SCREEN BUTTON REGISTRY
// ============================================================================
enum DeckBtnId : uint8_t {
    BTN_POD_0 = 0, BTN_POD_1, BTN_POD_2, BTN_POD_3,
    BTN_POD_4, BTN_POD_5, BTN_POD_6, BTN_POD_7,
    BTN_POD_8, BTN_POD_9, BTN_POD_10, BTN_POD_11,
    BTN_TAB_SINGLE,
    BTN_TAB_12POD,
    BTN_VIEW_MODE,
    BTN_NIGHT_MODE,
    BTN_WOT_SWEEP,
    BTN_AUTO_TOUR,
    BTN_MOMENT_ANOM,
    BTN_FAULT_EGT,
    BTN_FAULT_OIL,
    BTN_FAULT_WMI,
    BTN_FAULT_CAN,
    BTN_DRAWER,
    BTN_STEP_MAG,
    BTN_MARK_LOG,
    BTN_RESET_PEAKS,
    BTN_LOAD_SLIDER
};

struct DeckButton {
    DeckBtnId id;
    int       x, y, w, h;
    char      label[36];
    bool      active;
    uint32_t  active_rgb;
};

static std::vector<DeckButton> s_deck_btns;
static SDL_Rect s_cockpit_pod_rects[MAYO_POD_COUNT];

// ============================================================================
// 2D FRAMEBUFFER DRAWING PRIMITIVES
// ============================================================================
static inline void put_px(int x, int y, uint32_t argb) {
    if (x >= 0 && x < s_win_w && y >= 0 && y < s_win_h) {
        s_win_fb[y * s_win_w + x] = argb;
    }
}

static void fill_rect(int x, int y, int w, int h, uint32_t argb) {
    int x2 = x + w;
    int y2 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x2 > s_win_w) x2 = s_win_w;
    if (y2 > s_win_h) y2 = s_win_h;
    for (int py = y; py < y2; ++py) {
        uint32_t *row = &s_win_fb[py * s_win_w];
        for (int px = x; px < x2; ++px) {
            row[px] = argb;
        }
    }
}

static void draw_rounded_box(int x, int y, int w, int h, int r, uint32_t fill_argb, uint32_t border_argb) {
    for (int py = y; py < y + h; ++py) {
        for (int px = x; px < x + w; ++px) {
            int dx = 0, dy = 0;
            if (px < x + r)          dx = (x + r) - px;
            else if (px >= x + w - r) dx = px - (x + w - r - 1);
            if (py < y + r)          dy = (y + r) - py;
            else if (py >= y + h - r) dy = py - (y + h - r - 1);

            int d2 = dx * dx + dy * dy;
            if (d2 <= r * r) {
                bool is_border = (px == x || px == x + w - 1 || py == y || py == y + h - 1) ||
                                 (dx > 0 && dy > 0 && d2 >= (r - 1) * (r - 1));
                put_px(px, py, is_border ? border_argb : fill_argb);
            }
        }
    }
}

static int text_width_px(const char *s, int scale = 1) {
    int len = static_cast<int>(strlen(s));
    return (len > 0) ? (len * 6 * scale - scale) : 0;
}

static void draw_text(int x, int y, const char *s, uint32_t argb, int scale = 1) {
    int cx = x;
    for (const char *p = s; *p; ++p) {
        const uint8_t *rows = lookup_glyph(*p);
        for (int ry = 0; ry < 7; ++ry) {
            uint8_t bits = rows[ry];
            for (int rx = 0; rx < 5; ++rx) {
                if (bits & (1U << (4 - rx))) {
                    for (int sy = 0; sy < scale; ++sy) {
                        for (int sx = 0; sx < scale; ++sx) {
                            put_px(cx + rx * scale + sx, y + ry * scale + sy, argb);
                        }
                    }
                }
            }
        }
        cx += 6 * scale;
    }
}

static void draw_text_centered(int box_x, int box_y, int box_w, int box_h,
                               const char *s, uint32_t argb, int scale = 1) {
    int tw = text_width_px(s, scale);
    int th = 7 * scale;
    draw_text(box_x + (box_w - tw) / 2, box_y + (box_h - th) / 2, s, argb, scale);
}

// ============================================================================
// BLITTING CIRCULAR PODS + MACHINED CNC ALUMINUM BEZELS
// ============================================================================
static inline uint32_t rgb565_to_argb8888(uint16_t c, uint8_t bri_pct) {
    uint32_t r5 = (c >> 11) & 0x1FU;
    uint32_t g6 = (c >> 5)  & 0x3FU;
    uint32_t b5 =  c        & 0x1FU;

    uint32_t r8 = (r5 * 527U + 23U) >> 6;
    uint32_t g8 = (g6 * 259U + 33U) >> 6;
    uint32_t b8 = (b5 * 527U + 23U) >> 6;

    uint32_t scale = 75U + (static_cast<uint32_t>(bri_pct) * 180U) / 100U;
    r8 = (r8 * scale) >> 8;
    g8 = (g8 * scale) >> 8;
    b8 = (b8 * scale) >> 8;

    return (0xFFU << 24) | (r8 << 16) | (g8 << 8) | b8;
}

static void sdl_disp_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    const uint8_t bri = s_rendering_bri_pct;
    uint32_t *dst_pod = s_pod_argb[s_rendering_pod % MAYO_POD_COUNT];

    for (int32_t y = area->y1; y <= area->y2; ++y) {
        uint32_t *row = &dst_pod[y * MAYO_DISP_WIDTH];
        for (int32_t x = area->x1; x <= area->x2; ++x) {
            row[x] = rgb565_to_argb8888(color_p->full, bri);
            color_p++;
        }
    }
    lv_disp_flush_ready(drv);
}

/** Composite one 360x360 pod at arbitrary destination diameter with CNC aluminum bezel */
static void blit_pod_with_bezel(uint8_t pod_idx, int dst_x, int dst_y, int dst_dia, bool focused_ring) {
    const uint32_t *src = s_pod_argb[pod_idx % MAYO_POD_COUNT];
    const float rad_screen = dst_dia * 0.5f;
    const float bezel_w    = (dst_dia >= 340) ? 16.0f : 8.0f;
    const float rad_outer  = rad_screen + bezel_w;
    const float cx         = dst_x + rad_screen;
    const float cy         = dst_y + rad_screen;

    const int min_x = static_cast<int>(floorf(cx - rad_outer - 3.0f));
    const int max_x = static_cast<int>(ceilf(cx + rad_outer + 3.0f));
    const int min_y = static_cast<int>(floorf(cy - rad_outer - 3.0f));
    const int max_y = static_cast<int>(ceilf(cy + rad_outer + 3.0f));

    for (int py = min_y; py <= max_y; ++py) {
        if (py < 0 || py >= s_win_h) continue;
        const float dy = (py + 0.5f) - cy;
        for (int px = min_x; px <= max_x; ++px) {
            if (px < 0 || px >= s_win_w) continue;
            const float dx = (px + 0.5f) - cx;
            const float dist = sqrtf(dx * dx + dy * dy);

            if (dist <= rad_screen) {
                if (dst_dia == MAYO_DISP_WIDTH) {
                    int sx = px - dst_x;
                    int sy = py - dst_y;
                    if (sx >= 0 && sx < MAYO_DISP_WIDTH && sy >= 0 && sy < MAYO_DISP_HEIGHT) {
                        put_px(px, py, src[sy * MAYO_DISP_WIDTH + sx]);
                    }
                } else {
                    // 2x2 supersampled downsample from 360x360 -> dst_dia for crisp arcs & DIN text
                    float u0 = ((px - dst_x) + 0.25f) * (360.0f / dst_dia);
                    float v0 = ((py - dst_y) + 0.25f) * (360.0f / dst_dia);
                    float u1 = ((px - dst_x) + 0.75f) * (360.0f / dst_dia);
                    float v1 = ((py - dst_y) + 0.75f) * (360.0f / dst_dia);
                    int x0 = static_cast<int>(u0); if (x0 < 0) x0 = 0; if (x0 > 359) x0 = 359;
                    int y0 = static_cast<int>(v0); if (y0 < 0) y0 = 0; if (y0 > 359) y0 = 359;
                    int x1 = static_cast<int>(u1); if (x1 < 0) x1 = 0; if (x1 > 359) x1 = 359;
                    int y1 = static_cast<int>(v1); if (y1 < 0) y1 = 0; if (y1 > 359) y1 = 359;

                    uint32_t c00 = src[y0 * 360 + x0];
                    uint32_t c10 = src[y0 * 360 + x1];
                    uint32_t c01 = src[y1 * 360 + x0];
                    uint32_t c11 = src[y1 * 360 + x1];

                    uint32_t r = (((c00 >> 16) & 0xFF) + ((c10 >> 16) & 0xFF) +
                                  ((c01 >> 16) & 0xFF) + ((c11 >> 16) & 0xFF)) >> 2;
                    uint32_t g = (((c00 >> 8) & 0xFF) + ((c10 >> 8) & 0xFF) +
                                  ((c01 >> 8) & 0xFF) + ((c11 >> 8) & 0xFF)) >> 2;
                    uint32_t b = ((c00 & 0xFF) + (c10 & 0xFF) + (c01 & 0xFF) + (c11 & 0xFF)) >> 2;
                    put_px(px, py, (0xFFU << 24) | (r << 16) | (g << 8) | b);
                }
            } else if (dist <= rad_outer) {
                float ring_t = (dist - rad_screen) / bezel_w;
                if (focused_ring && ring_t > 0.74f) {
                    put_px(px, py, 0xFF00D8FFU);
                } else {
                    float spec = 0.58f + 0.42f * (-dx - dy) / (dist + 1.0f);
                    int shade = static_cast<int>((34.0f + 30.0f * sinf(ring_t * 3.14159f)) * spec);
                    if (shade < 14) shade = 14;
                    if (shade > 92) shade = 92;
                    uint32_t col = (0xFFU << 24) |
                                   (static_cast<uint32_t>(shade) << 16) |
                                   (static_cast<uint32_t>(shade + 2) << 8) |
                                   static_cast<uint32_t>(shade + 6);
                    put_px(px, py, col);
                }
            }
        }
    }
}

// ============================================================================
// INTERACTIVE SHOWROOM CONTROL DECK & KEYBOARD LEGEND RENDERER
// ============================================================================
static const char *kPodShortNames[MAYO_POD_COUNT] = {
    "1 BOOST", "2 EGT",   "3 OIL",   "4 FUEL",
    "5 WMI",   "6 PROP",  "7 N2O",   "8 EMP",
    "9 01E",   "0 MAG",   "- GRIP",  "= ANOM"
};

static void init_cockpit_pod_rects() {
    const int cols = 4;
    const int cell_w = kCockpitW / cols; // 295
    const int row_y[3] = {44, 245, 446};
    for (uint8_t p = 0; p < MAYO_POD_COUNT; ++p) {
        int c = p % cols;
        int r = p / cols;
        int px = c * cell_w + (cell_w - kCockpitPodDia) / 2;
        int py = row_y[r];
        s_cockpit_pod_rects[p] = {px, py, kCockpitPodDia, kCockpitPodDia};
    }
}

static void window_to_canvas(int wx, int wy, int &cx, int &cy) {
    int ww = s_win_w;
    int wh = s_win_h;
    if (s_window) {
        SDL_GetWindowSize(s_window, &ww, &wh);
    }
    cx = (ww > 0) ? (wx * s_win_w) / ww : wx;
    cy = (wh > 0) ? (wy * s_win_h) / wh : wy;
}

static void set_view_mode(SimViewMode next_mode) {
    if (s_view_mode == next_mode) return;
    if (next_mode != SIM_VIEW_PURE_BEZEL) {
        s_prev_non_pure = next_mode;
    }
    s_view_mode   = next_mode;
    s_hovered_pod = -1;

    if (s_view_mode == SIM_VIEW_SINGLE_DECK) {
        s_win_w = kSingleW;
        s_win_h = kSingleH;
    } else if (s_view_mode == SIM_VIEW_COCKPIT_12POD) {
        s_win_w = kCockpitW;
        s_win_h = kCockpitH;
    } else {
        s_win_w = kPureW;
        s_win_h = kPureH;
    }

    if (s_window && s_renderer) {
        if (s_texture) {
            SDL_DestroyTexture(s_texture);
            s_texture = nullptr;
        }
        SDL_SetWindowSize(s_window, s_win_w, s_win_h);
        SDL_SetWindowPosition(s_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        s_texture = SDL_CreateTexture(
            s_renderer,
            SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_STREAMING,
            s_win_w,
            s_win_h
        );
    }
}

static void build_and_draw_control_deck(const MayoTelemetrySnapshot &snap, uint32_t now_ms) {
    s_deck_btns.clear();
    if (s_view_mode == SIM_VIEW_PURE_BEZEL) {
        return;
    }

    // Top Showroom Bar with Prominent [SINGLE GAUGE] | [ALL 12 GAUGES] View Toggle Tabs
    fill_rect(0, 0, s_win_w, 36, 0xFF0D1119U);
    fill_rect(0, 35, s_win_w, 1, 0xFF253147U);

    uint32_t tab_accent = snap.night_mode_active ? 0xFFFF1E1EU : 0xFF00D8FFU;
    DeckButton t_single{};
    t_single.id         = BTN_TAB_SINGLE;
    t_single.x          = 10;
    t_single.y          = 5;
    t_single.w          = 166;
    t_single.h          = 26;
    snprintf(t_single.label, sizeof(t_single.label), "SINGLE GAUGE [1x1]");
    t_single.active     = (s_view_mode == SIM_VIEW_SINGLE_DECK);
    t_single.active_rgb = tab_accent;
    s_deck_btns.push_back(t_single);

    DeckButton t_all12{};
    t_all12.id         = BTN_TAB_12POD;
    t_all12.x          = 182;
    t_all12.y          = 5;
    t_all12.w          = 180;
    t_all12.h          = 26;
    snprintf(t_all12.label, sizeof(t_all12.label), "ALL 12 GAUGES [4x3]");
    t_all12.active     = (s_view_mode == SIM_VIEW_COCKPIT_12POD);
    t_all12.active_rgb = tab_accent;
    s_deck_btns.push_back(t_all12);

    if (s_view_mode == SIM_VIEW_COCKPIT_12POD) {
        char hdr[136];
        if (snap.anomaly_moment_held) {
            uint32_t el = (now_ms >= snap.anomaly_press_start_ms) ? (now_ms - snap.anomaly_press_start_ms) : 0U;
            snprintf(hdr, sizeof(hdr), "MOMENTARY ANOMALY HELD: %s (%ums) -- RELEASE TO COMMIT CAN EVENT",
                     MayoStateStore::subsysShortName(snap.anomaly_active_subsys),
                     static_cast<unsigned>(el));
        } else if (s_hovered_pod >= 0) {
            snprintf(hdr, sizeof(hdr), "HOVERING POD %d (%s) -- CYCLING VIEWS | CLICK [! ANOM] TO TAG | DBL-CLICK ZOOM",
                     s_hovered_pod + 1, kPodShortNames[s_hovered_pod] + 2);
        } else {
            snprintf(hdr, sizeof(hdr), "12-POD CLUSTER: DEDICATED WMI + PROPANE + N2O + EMP + ANOMALY PAD | HOLD [X] = ANOMALY");
        }
        draw_text_centered(368, 0, s_win_w - 564, 36, hdr,
                           snap.anomaly_moment_held ? 0xFFFFB300U :
                           (s_hovered_pod >= 0)     ? 0xFF00E676U : 0xFFCBD5E1U, 1);
    }

    // Live CAN TX Indicator Pill on Top-Right
    const bool tx_hot = (s_last_tx_flash_ms > 0) && ((now_ms - s_last_tx_flash_ms) < 950U);
    int tx_w = 184;
    draw_rounded_box(s_win_w - tx_w - 10, 6, tx_w, 24, 6,
                     tx_hot ? 0xFF063B25U : 0xFF141B27U,
                     tx_hot ? 0xFF00E676U : 0xFF28354AU);
    char tx_txt[84];
    snprintf(tx_txt, sizeof(tx_txt), "TX: %s", s_last_tx_summary);
    draw_text_centered(s_win_w - tx_w - 10, 6, tx_w, 24, tx_txt,
                       tx_hot ? 0xFF00E676U : 0xFF94A3B8U, 1);

    // Deck Panel Area
    const int deck_y = (s_view_mode == SIM_VIEW_COCKPIT_12POD) ? 638 : 428;
    const int deck_h = s_win_h - deck_y;
    fill_rect(0, deck_y, s_win_w, deck_h, 0xFF0B0E16U);
    fill_rect(0, deck_y, s_win_w, 1, 0xFF253147U);

    const int pad_x   = 12;
    const int avail_w = s_win_w - pad_x * 2;

    char anom_btn_lbl[36];
    if (snap.anomaly_moment_held) {
        uint32_t tenths = (now_ms >= snap.anomaly_press_start_ms)
                              ? ((now_ms - snap.anomaly_press_start_ms) / 100U) : 0U;
        snprintf(anom_btn_lbl, sizeof(anom_btn_lbl), "[X] LOGGING %u.%us!",
                 static_cast<unsigned>(tenths / 10U), static_cast<unsigned>(tenths % 10U));
    } else if (snap.anomaly_total_count > 0) {
        snprintf(anom_btn_lbl, sizeof(anom_btn_lbl), "[X] HOLD ANOM (#%u)",
                 static_cast<unsigned>(snap.anomaly_total_count));
    } else {
        snprintf(anom_btn_lbl, sizeof(anom_btn_lbl), "[X] HOLD: ANOMALY");
    }

    if (s_view_mode == SIM_VIEW_COCKPIT_12POD) {
        // --- 12-POD WIDE DECK ---
        // Row 1: All 12 Pod Selectors [1 BOOST] .. [= ANOM]
        const int r1_y = deck_y + 6;
        const int pod_gap = 4;
        const int pod_bw  = (avail_w - pod_gap * 11) / 12;
        for (uint8_t i = 0; i < MAYO_POD_COUNT; ++i) {
            DeckButton b{};
            b.id         = static_cast<DeckBtnId>(BTN_POD_0 + i);
            b.x          = pad_x + i * (pod_bw + pod_gap);
            b.y          = r1_y;
            b.w          = pod_bw;
            b.h          = 24;
            snprintf(b.label, sizeof(b.label), "[%s]", kPodShortNames[i]);
            b.active     = (snap.pod_role == i);
            b.active_rgb = snap.night_mode_active ? 0xFFFF1E1EU : 0xFF00D8FFU;
            s_deck_btns.push_back(b);
        }

        // Row 2: View Mode, Night Theme, WOT Sweep, Stagger Wave, Momentary Anomaly Button
        const int r2_y   = r1_y + 28;
        const int r2_gap = 6;
        const int r2_bw  = (avail_w - r2_gap * 4) / 5;
        const struct {
            DeckBtnId id; const char *lbl; bool act; uint32_t col;
        } r2_defs[5] = {
            {BTN_VIEW_MODE,   "[V] 1-POD FOCUS", true, 0xFF00D8FFU},
            {BTN_NIGHT_MODE,  "[N] DAY / INDIGO", (!s_auto_tour && snap.night_mode_active), 0xFF3A66FFU},
            {BTN_WOT_SWEEP,   s_wot_sweep_active ? "[S] WOT SWEEP: ON" : "[S] MANUAL LOAD",
                              s_wot_sweep_active, 0xFF00E676U},
            {BTN_AUTO_TOUR,   s_auto_tour ? "[P] STAGGER: ON" : "[P] STAGGER WAVE",
                              s_auto_tour, 0xFFFFB300U},
            {BTN_MOMENT_ANOM, anom_btn_lbl, snap.anomaly_moment_held, 0xFFFF1E1EU}
        };
        for (int i = 0; i < 5; ++i) {
            DeckButton b{};
            b.id         = r2_defs[i].id;
            b.x          = pad_x + i * (r2_bw + r2_gap);
            b.y          = r2_y;
            b.w          = r2_bw;
            b.h          = 26;
            snprintf(b.label, sizeof(b.label), "%s", r2_defs[i].lbl);
            b.active     = r2_defs[i].act;
            b.active_rgb = r2_defs[i].col;
            s_deck_btns.push_back(b);
        }

        // Row 3: Interactive Click/Drag Throttle & Boost Load Scrubber
        const int r3_y = r2_y + 30;
        DeckButton sl{};
        sl.id = BTN_LOAD_SLIDER;
        sl.x  = pad_x;
        sl.y  = r3_y;
        sl.w  = avail_w;
        sl.h  = 24;
        sl.active = !s_wot_sweep_active;
        sl.active_rgb = 0xFF00D8FFU;
        s_deck_btns.push_back(sl);

        draw_rounded_box(sl.x, sl.y, sl.w, sl.h, 6, 0xFF121824U,
                         (!s_wot_sweep_active) ? 0xFF00D8FFU : 0xFF283448U);
        float disp_load = s_wot_sweep_active
            ? (static_cast<float>(snap.boost_air.boost_total_x10) / 665.0f)
            : s_manual_load;
        if (disp_load < 0.0f) disp_load = 0.0f;
        if (disp_load > 1.0f) disp_load = 1.0f;
        int fill_w = static_cast<int>((sl.w - 6) * disp_load);
        if (fill_w > 4) {
            uint32_t bar_col = snap.night_mode_active ? 0xFFAA1828U : 0xFF086988U;
            draw_rounded_box(sl.x + 3, sl.y + 3, fill_w, sl.h - 6, 4, bar_col, bar_col);
        }
        char sl_txt[136];
        snprintf(sl_txt, sizeof(sl_txt),
                 "%s %u%% (%u.%u PSI | EMP %u.%u | WMI %ucc | %u RPM) -- DRAG OR UP/DOWN ARROWS",
                 s_wot_sweep_active ? "AUTO WOT:" : "MANUAL LOAD:",
                 static_cast<unsigned>(disp_load * 100.0f),
                 static_cast<unsigned>(snap.boost_air.boost_total_x10 / 10U),
                 static_cast<unsigned>(snap.boost_air.boost_total_x10 % 10U),
                 static_cast<unsigned>(snap.turbo_emp.emp_psi_x10 / 10U),
                 static_cast<unsigned>(snap.turbo_emp.emp_psi_x10 % 10U),
                 static_cast<unsigned>(snap.injectables.wmi_flow_cc_min),
                 static_cast<unsigned>(snap.egt_rpm.rpm));
        draw_text_centered(sl.x, sl.y, sl.w, sl.h, sl_txt, 0xFFF8FAFCU, 1);

        // Row 4: 8 Fault Injectors & Pod Action Triggers
        const int r4_y = r3_y + 28;
        const int gap8 = 6;
        const int bw8  = (avail_w - gap8 * 7) / 8;
        const struct {
            DeckBtnId id; const char *lbl; bool act; uint32_t col;
        } row8[8] = {
            {BTN_FAULT_EGT,   "[A] HIGH EGT",   s_fault_high_egt, 0xFFFF1E1EU},
            {BTN_FAULT_OIL,   "[O] LOW OIL",    s_fault_low_oil,  0xFFFF1E1EU},
            {BTN_FAULT_WMI,   "[W] WMI FAULT",  s_fault_wmi,      0xFFFF1E1EU},
            {BTN_FAULT_CAN,   "[C] DROP CAN",   s_fault_can_drop, 0xFFFF1E1EU},
            {BTN_DRAWER,      "[D] POD SETUP",  ui_gauges_is_drawer_open(), 0xFF00D8FFU},
            {BTN_STEP_MAG,    "[G] MAG-RIDE",   false,            0xFFFFB300U},
            {BTN_MARK_LOG,    "[L] MARK LOG",   false,            0xFF00E676U},
            {BTN_RESET_PEAKS, "[R] RST PEAKS",  false,            0xFF00E676U},
        };
        for (int i = 0; i < 8; ++i) {
            DeckButton b{};
            b.id = row8[i].id;
            b.x  = pad_x + i * (bw8 + gap8);
            b.y  = r4_y;
            b.w  = bw8;
            b.h  = 25;
            snprintf(b.label, sizeof(b.label), "%s", row8[i].lbl);
            b.active = row8[i].act;
            b.active_rgb = row8[i].col;
            s_deck_btns.push_back(b);
        }
    } else {
        // --- COMPACT SINGLE-POD [1x1] DECK (6x2 Pod Grid + Momentary Anomaly + Controls) ---
        const int r1_y = deck_y + 6;
        const int p_gap = 4;
        const int p_bw  = (avail_w - p_gap * 5) / 6;
        for (uint8_t i = 0; i < MAYO_POD_COUNT; ++i) {
            int col = i % 6;
            int row = i / 6;
            DeckButton b{};
            b.id         = static_cast<DeckBtnId>(BTN_POD_0 + i);
            b.x          = pad_x + col * (p_bw + p_gap);
            b.y          = r1_y + row * 26;
            b.w          = p_bw;
            b.h          = 23;
            snprintf(b.label, sizeof(b.label), "[%s]", kPodShortNames[i]);
            b.active     = (ui_gauges_get_active_tile() == i);
            b.active_rgb = snap.night_mode_active ? 0xFFFF1E1EU : 0xFF00D8FFU;
            s_deck_btns.push_back(b);
        }

        const int r2_y = r1_y + 54;
        const int gap4 = 5;
        const int bw4  = (avail_w - gap4 * 3) / 4;
        const struct {
            DeckBtnId id; const char *lbl; bool act; uint32_t col;
        } r2_single[4] = {
            {BTN_VIEW_MODE,   "[V] 12-PODS", false, 0xFF00D8FFU},
            {BTN_NIGHT_MODE,  "[N] INDIGO",  (!s_auto_tour && snap.night_mode_active), 0xFF3A66FFU},
            {BTN_WOT_SWEEP,   s_wot_sweep_active ? "[S] WOT:ON" : "[S] MANUAL", s_wot_sweep_active, 0xFF00E676U},
            {BTN_MOMENT_ANOM, anom_btn_lbl, snap.anomaly_moment_held, 0xFFFF1E1EU}
        };
        for (int i = 0; i < 4; ++i) {
            DeckButton b{};
            b.id = r2_single[i].id;
            b.x  = pad_x + i * (bw4 + gap4);
            b.y  = r2_y;
            b.w  = bw4;
            b.h  = 25;
            snprintf(b.label, sizeof(b.label), "%s", r2_single[i].lbl);
            b.active = r2_single[i].act;
            b.active_rgb = r2_single[i].col;
            s_deck_btns.push_back(b);
        }

        const int r3_y = r2_y + 29;
        DeckButton sl{};
        sl.id = BTN_LOAD_SLIDER;
        sl.x  = pad_x;
        sl.y  = r3_y;
        sl.w  = avail_w;
        sl.h  = 23;
        sl.active = !s_wot_sweep_active;
        sl.active_rgb = 0xFF00D8FFU;
        s_deck_btns.push_back(sl);

        draw_rounded_box(sl.x, sl.y, sl.w, sl.h, 6, 0xFF121824U,
                         (!s_wot_sweep_active) ? 0xFF00D8FFU : 0xFF283448U);
        float disp_load = s_wot_sweep_active
            ? (static_cast<float>(snap.boost_air.boost_total_x10) / 665.0f)
            : s_manual_load;
        if (disp_load < 0.0f) disp_load = 0.0f;
        if (disp_load > 1.0f) disp_load = 1.0f;
        int fill_w = static_cast<int>((sl.w - 6) * disp_load);
        if (fill_w > 4) {
            uint32_t bar_col = snap.night_mode_active ? 0xFFAA1828U : 0xFF086988U;
            draw_rounded_box(sl.x + 3, sl.y + 3, fill_w, sl.h - 6, 4, bar_col, bar_col);
        }
        char sl_txt[96];
        snprintf(sl_txt, sizeof(sl_txt), "%s %u%% (%u.%u PSI | %u RPM)",
                 s_wot_sweep_active ? "AUTO WOT:" : "MANUAL:",
                 static_cast<unsigned>(disp_load * 100.0f),
                 static_cast<unsigned>(snap.boost_air.boost_total_x10 / 10U),
                 static_cast<unsigned>(snap.boost_air.boost_total_x10 % 10U),
                 static_cast<unsigned>(snap.egt_rpm.rpm));
        draw_text_centered(sl.x, sl.y, sl.w, sl.h, sl_txt, 0xFFF8FAFCU, 1);

        const int r4_y = r3_y + 27;
        const struct {
            DeckBtnId id; const char *lbl; bool act; uint32_t col;
        } faults[4] = {
            {BTN_FAULT_EGT, "[A] HIGH EGT",  s_fault_high_egt, 0xFFFF1E1EU},
            {BTN_FAULT_OIL, "[O] LOW OIL",   s_fault_low_oil,  0xFFFF1E1EU},
            {BTN_FAULT_WMI, "[W] WMI FAULT", s_fault_wmi,      0xFFFF1E1EU},
            {BTN_FAULT_CAN, "[C] DROP CAN",  s_fault_can_drop, 0xFFFF1E1EU},
        };
        const struct {
            DeckBtnId id; const char *lbl; bool act; uint32_t col;
        } actions[4] = {
            {BTN_DRAWER,      "[D] SETUP",    ui_gauges_is_drawer_open(), 0xFF00D8FFU},
            {BTN_STEP_MAG,    "[G] MAG-MODE", false, 0xFFFFB300U},
            {BTN_MARK_LOG,    "[L] MARK LOG", false, 0xFF00E676U},
            {BTN_RESET_PEAKS, "[R] PEAKS",    false, 0xFF00E676U},
        };
        for (int i = 0; i < 4; ++i) {
            DeckButton bf{};
            bf.id = faults[i].id;
            bf.x  = pad_x + i * (bw4 + gap4);
            bf.y  = r4_y;
            bf.w  = bw4;
            bf.h  = 24;
            snprintf(bf.label, sizeof(bf.label), "%s", faults[i].lbl);
            bf.active = faults[i].act;
            bf.active_rgb = faults[i].col;
            s_deck_btns.push_back(bf);

            DeckButton ba{};
            ba.id = actions[i].id;
            ba.x  = pad_x + i * (bw4 + gap4);
            ba.y  = r4_y + 27;
            ba.w  = bw4;
            ba.h  = 24;
            snprintf(ba.label, sizeof(ba.label), "%s", actions[i].lbl);
            ba.active = actions[i].act;
            ba.active_rgb = actions[i].col;
            s_deck_btns.push_back(ba);
        }
    }

    // Draw all registered pill buttons (except slider already drawn)
    for (const auto &b : s_deck_btns) {
        if (b.id == BTN_LOAD_SLIDER) continue;
        const bool is_anom_idle = (b.id == BTN_MOMENT_ANOM && !b.active);
        uint32_t bg     = b.active ? b.active_rgb : (is_anom_idle ? 0xFF280D14U : 0xFF151C28U);
        uint32_t border = b.active ? 0xFFFFFFFFU  : (is_anom_idle ? 0xFFFF3B3BU : 0xFF2B3952U);
        uint32_t fg     = b.active
            ? ((b.active_rgb == 0xFF00D8FFU || b.active_rgb == 0xFF00E676U || b.active_rgb == 0xFFFFB300U)
                ? 0xFF05080EU : 0xFFFFFFFFU)
            : (is_anom_idle ? 0xFFFF9A9AU : 0xFFCBD5E1U);
        draw_rounded_box(b.x, b.y, b.w, b.h, 6, bg, border);
        draw_text_centered(b.x, b.y, b.w, b.h, b.label, fg, 1);
    }

    // Bottom Touch Gesture Legend Footer
    const char *footer = (s_view_mode == SIM_VIEW_COCKPIT_12POD)
        ? "TOUCH UX: HOLD [! ANOM] ON ANY POD OR HOLD [X] = LOG ANOMALY  |  HOLD POD 700MS = PEAKS  |  DBL-CLICK = 1x1  |  [H] BEZEL"
        : "HOLD [! ANOM] OR [X] = MOMENTARY ANOMALY  |  DRAG L/R = SWIPE  |  PULL TOP = SETUP  |  [H] PURE BEZEL";
    draw_text_centered(0, s_win_h - 16, s_win_w, 14, footer, 0xFF64748BU, 1);
}

// ============================================================================
// FULL WINDOW COMPOSITOR
// ============================================================================
static void present_frame(const MayoTelemetrySnapshot &snap, uint32_t now_ms) {
    fill_rect(0, 0, s_win_w, s_win_h, snap.night_mode_active ? 0xFF050816U : 0xFF07080BU);

    if (s_view_mode == SIM_VIEW_PURE_BEZEL) {
        blit_pod_with_bezel(ui_gauges_get_active_tile(), kPurePad, kPurePad, MAYO_DISP_WIDTH,
                            (s_hovered_pod >= 0));
    } else if (s_view_mode == SIM_VIEW_SINGLE_DECK) {
        uint8_t act = ui_gauges_get_active_tile();
        blit_pod_with_bezel(act, kSinglePodX, kSinglePodY, MAYO_DISP_WIDTH, (s_hovered_pod >= 0));
        build_and_draw_control_deck(snap, now_ms);
    } else {
        // 12-Pod 4x3 Live Cockpit Grid + Under-Bezel Menu/Theme State Pills
        init_cockpit_pod_rects();
        const int cols = 4;
        const int cell_w = kCockpitW / cols;
        for (uint8_t p = 0; p < MAYO_POD_COUNT; ++p) {
            int c = p % cols;
            const SDL_Rect &rc = s_cockpit_pod_rects[p];
            const bool is_hot = (s_hovered_pod == static_cast<int>(p)) ||
                                (p == snap.pod_role && s_hovered_pod < 0);
            blit_pod_with_bezel(p, rc.x, rc.y, kCockpitPodDia, is_hot);

            int pill_w = 196;
            int pill_x = c * cell_w + (cell_w - pill_w) / 2;
            int pill_y = rc.y + kCockpitPodDia + 10;
            uint32_t bcol = s_pod_stage_col[p] ? s_pod_stage_col[p] : 0xFF2B3952U;
            uint32_t bg   = (s_hovered_pod == static_cast<int>(p)) ? 0xFF162238U : 0xFF101521U;
            draw_rounded_box(pill_x, pill_y, pill_w, 15, 5, bg, bcol);
            draw_text_centered(pill_x, pill_y, pill_w, 15, s_pod_stage_tag[p], 0xFFE2E8F0U, 1);
        }
        build_and_draw_control_deck(snap, now_ms);
    }

    if (s_renderer && s_texture) {
        SDL_UpdateTexture(s_texture, nullptr, s_win_fb, s_win_w * static_cast<int>(sizeof(uint32_t)));
        SDL_RenderClear(s_renderer);
        SDL_RenderCopy(s_renderer, s_texture, nullptr, nullptr);
        SDL_RenderPresent(s_renderer);
    }
}

// ============================================================================
// LVGL POINTER + HAL CALLBACKS
// ============================================================================
static void sdl_pointer_read_cb(lv_indev_drv_t *drv, lv_indev_data_t *data) {
    (void)drv;
    data->point.x = s_mouse_x;
    data->point.y = s_mouse_y;
    data->state   = s_mouse_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void update_window_title() {
    if (!s_window) return;
    MayoTelemetrySnapshot snap = mayoState().snapshot(mayo_hal_millis());
    char title[168];
    snprintf(title, sizeof(title),
             "Mayo B5.5 TDI 12-Pod HMI | %s | Pod %u (TX 0x%03X) | %s",
             (s_view_mode == SIM_VIEW_COCKPIT_12POD) ? "12-POD LIVE COCKPIT [4x3]" : "SINGLE POD [1x1]",
             static_cast<unsigned>(snap.pod_role),
             static_cast<unsigned>(MAYO_CAN_TX_BASE_ID + snap.pod_role),
             snap.night_mode_active ? "VW B5.5 INDIGO" : "DAYLIGHT RACE");
    SDL_SetWindowTitle(s_window, title);
}

static void sim_on_tx_cmd(mayo_pod_cmd_type_t cmd_type, uint16_t cmd_val) {
    uint8_t role = mayoState().getPodRole();
    uint32_t tx_id = MAYO_CAN_TX_BASE_ID + role;

    mayo_can_pod_cmd_t pkt{};
    pkt.pod_id    = role;
    pkt.cmd_type  = static_cast<uint8_t>(cmd_type);
    pkt.cmd_val   = cmd_val;
    pkt.uptime_ms = mayo_hal_millis();

    char desc[48];
    if (cmd_type == MAYO_CMD_ANOMALY_MOMENT) {
        uint8_t sub   = static_cast<uint8_t>((cmd_val >> 8) & 0xFFU);
        uint8_t dur50 = static_cast<uint8_t>(cmd_val & 0xFFU);
        if (dur50 == 0) {
            snprintf(desc, sizeof(desc), "ANOM_ON(%s)", MayoStateStore::subsysShortName(sub));
        } else {
            snprintf(desc, sizeof(desc), "ANOM(%s %ums)",
                     MayoStateStore::subsysShortName(sub),
                     static_cast<unsigned>(dur50) * 50U);
        }
    } else {
        const char *cmd_name = (cmd_type == MAYO_CMD_STEP_MAGRIDE)    ? "MAGRIDE" :
                               (cmd_type == MAYO_CMD_DROP_LOG_MARKER) ? "MARK_LOG" : "ACK_PEAK";
        snprintf(desc, sizeof(desc), "%s(%u)", cmd_name, static_cast<unsigned>(cmd_val));
    }

    snprintf(s_last_tx_summary, sizeof(s_last_tx_summary), "0x%03X %s",
             static_cast<unsigned>(tx_id), desc);
    s_last_tx_flash_ms = pkt.uptime_ms;

    const uint8_t *b = reinterpret_cast<const uint8_t *>(&pkt);
    printf("[CAN1 1Mbps TX] 0x%03X [8] %02X %02X %02X %02X %02X %02X %02X %02X  (%s)\n",
           static_cast<unsigned>(tx_id),
           b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
           desc);
    fflush(stdout);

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

static void sim_on_save_can_profile(uint8_t new_profile) {
    printf("[SIM NVS] Saved can_profile = %u (%s)\n",
           static_cast<unsigned>(new_profile),
           mayo_can_profile_name(static_cast<MayoCanProfile>(new_profile)));
    update_window_title();
}

// ============================================================================
// REALISTIC PIKES PEAK COMPOUND-TURBO TDI PHYSICS ENGINE (50 Hz, 0x610..0x618)
// ============================================================================
static void step_pikes_peak_physics_50hz(uint32_t now_ms) {
    if (s_fault_can_drop) {
        return;
    }

    const float t = now_ms * 0.001f;

    mayo_can_boost_air_t   f610{};
    mayo_can_egt_rpm_t     f611{};
    mayo_can_vitals_t      f612{};
    mayo_can_fuel_t        f613{};
    mayo_can_injectables_t f614{};
    mayo_can_drivetrain_t  f615{};
    mayo_can_magride_t     f616{};
    mayo_can_racemaster_t  f617{};
    mayo_can_turbo_emp_t   f618{};

    uint8_t gear = 1;
    float throttle = 0.0f;
    float rpm_f    = 920.0f;
    float boost_tot = 1.2f;
    bool braking_zone = false;

    if (s_wot_sweep_active) {
        const float cycle = fmodf(t, 28.0f);
        float gear_prog = 0.0f;
        if (cycle < 4.0f)       { gear = 2; gear_prog = cycle / 4.0f; }
        else if (cycle < 8.5f)  { gear = 3; gear_prog = (cycle - 4.0f) / 4.5f; }
        else if (cycle < 14.0f) { gear = 4; gear_prog = (cycle - 8.5f) / 5.5f; }
        else if (cycle < 20.5f) { gear = 5; gear_prog = (cycle - 14.0f) / 6.5f; }
        else if (cycle < 25.0f) { gear = 6; gear_prog = (cycle - 20.5f) / 4.5f; }
        else {
            gear = 3;
            gear_prog = 0.35f;
            braking_zone = true;
        }

        throttle = braking_zone ? 0.05f : (0.78f + 0.22f * sinf(gear_prog * 3.14159f * 0.85f));
        rpm_f = braking_zone
            ? (4300.0f - (cycle - 25.0f) * 520.0f)
            : (2550.0f + gear_prog * 2550.0f);
        boost_tot = braking_zone
            ? (8.0f + 4.0f * cosf((cycle - 25.0f) * 1.5f))
            : (18.0f + throttle * (34.0f + gear * 2.6f) * (0.45f + 0.55f * sinf(gear_prog * 1.45f)));
    } else {
        throttle  = s_manual_load;
        gear      = (throttle < 0.06f) ? 0 : static_cast<uint8_t>(1 + static_cast<int>(throttle * 4.99f));
        rpm_f     = 920.0f + throttle * 4380.0f + 18.0f * sinf(t * 11.0f);
        boost_tot = 1.2f + powf(throttle, 1.25f) * 65.3f;
    }

    if (boost_tot > 66.5f) boost_tot = 66.5f;
    float boost_lp = boost_tot * 0.56f;
    float climb_frac = fmodf(t * 0.025f, 1.0f); // Climbs Pikes Peak 9,390 -> 14,115 ft
    float baro_kpa = 71.5f - climb_frac * 11.8f;

    float egt_hp = braking_zone
        ? (960.0f - 180.0f)
        : (365.0f + boost_tot * 17.8f + throttle * 110.0f);
    if (s_fault_high_egt) {
        egt_hp = 1635.0f;
    }
    float egt_lp = egt_hp - (95.0f + boost_lp * 2.4f);
    if (egt_lp < 250.0f) egt_lp = 250.0f;

    f610.boost_total_x10 = static_cast<uint16_t>(boost_tot * 10.0f);
    f610.boost_lp_x10    = static_cast<uint16_t>(boost_lp * 10.0f);
    f610.baro_kpa_x10    = static_cast<uint16_t>(baro_kpa * 10.0f);
    f610.iat_f_x10       = static_cast<int16_t>((76.0f + boost_tot * 0.45f) * 10.0f);

    f611.egt_hp_f        = static_cast<uint16_t>(egt_hp);
    f611.egt_lp_f        = static_cast<uint16_t>(egt_lp);
    f611.interstage_f    = static_cast<int16_t>(98.0f + boost_lp * 3.8f);
    f611.rpm             = static_cast<uint16_t>(rpm_f);

    if (s_fault_low_oil) {
        if (f611.rpm < 2200U) f611.rpm = 2400U;
        f612.oil_psi_x10 = 108U;
    } else {
        f612.oil_psi_x10 = static_cast<uint16_t>(260.0f + (rpm_f * 0.115f));
    }
    f612.oil_temp_f      = static_cast<int16_t>(204.0f + throttle * 18.0f);
    f612.coolant_f       = static_cast<int16_t>(190.0f + throttle * 10.0f);
    f612.batt_mv         = static_cast<uint16_t>(14080 + static_cast<int>(35.0f * sinf(t * 1.7f)));

    float lambda = braking_zone ? 1.55f : (1.42f - throttle * 0.64f);
    if (lambda < 0.72f) lambda = 0.72f;
    f613.lambda_x1000    = static_cast<uint16_t>(lambda * 1000.0f);
    f613.tandem_psi_x10  = static_cast<uint16_t>((38.0f + rpm_f * 0.017f) * 10.0f);
    f613.lift_psi_x10    = static_cast<uint16_t>((9.8f - throttle * 1.2f) * 10.0f);
    f613.fuel_temp_f     = static_cast<int16_t>(76.0f + throttle * 9.0f);

    float wmi_pct = (boost_tot > 20.0f && !braking_zone) ? ((boost_tot - 20.0f) * 2.25f) : 0.0f;
    if (wmi_pct > 100.0f) wmi_pct = 100.0f;
    float prop_pct = (boost_tot > 26.0f && !braking_zone) ? ((boost_tot - 26.0f) * 2.2f) : 0.0f;
    if (prop_pct > 92.0f) prop_pct = 92.0f;
    float n2o_pct  = (boost_tot > 40.0f && !braking_zone) ? ((boost_tot - 40.0f) * 3.1f) : 0.0f;
    if (n2o_pct > 85.0f) n2o_pct = 85.0f;

    f614.wmi_duty_pct    = s_fault_wmi ? 0U : static_cast<uint8_t>(wmi_pct);
    f614.wmi_tank_pct    = s_fault_wmi ? 3U : static_cast<uint8_t>(92U - (static_cast<uint32_t>(t) / 20U) % 40U);
    f614.wmi_flow_cc_min = s_fault_wmi ? 0U : static_cast<uint16_t>(wmi_pct * 16.4f);
    f614.propane_psi     = static_cast<uint16_t>(196.0f - prop_pct * 0.22f);
    f614.nitrous_psi     = static_cast<uint16_t>(985.0f - n2o_pct * 0.45f + 12.0f * sinf(t * 0.08f));

    float mph = (gear == 0) ? 0.0f : ((rpm_f * gear) / 235.0f);
    f615.trans_01e_f     = static_cast<int16_t>(168.0f + throttle * 24.0f);
    f615.rear_diff_f     = static_cast<int16_t>(154.0f + throttle * 20.0f);
    f615.speed_mph_x10   = static_cast<uint16_t>(mph * 10.0f);
    f615.gear            = gear;
    f615.wheel_slip_pct  = (boost_tot > 48.0f) ? static_cast<uint8_t>(5 + (now_ms / 90) % 10) : 0U;

    float lat_g = (0.35f + 0.85f * throttle) * sinf(t * 0.9f);
    float lon_g = braking_zone ? -1.24f : (throttle * 0.78f);

    int base_coil = (s_sim_susp_mode == MAYO_SUSP_MODE_STREET)  ? 18 :
                    (s_sim_susp_mode == MAYO_SUSP_MODE_ATTACK)  ? 46 : 64;
    float roll_mm  = lat_g * 14.0f;
    float pitch_mm = lon_g * 12.0f;
    float rh[4] = {+pitch_mm - roll_mm, +pitch_mm + roll_mm, -pitch_mm - roll_mm, -pitch_mm + roll_mm};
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
    if (boost_tot > 40.0f && !braking_zone) flags |= MAYO_SYS_FLAG_N2O_ARMED;
    if (prop_pct > 1.0f)                    flags |= MAYO_SYS_FLAG_PROP_ACTIVE;
    if (s_fault_wmi)                        flags |= MAYO_SYS_FLAG_WMI_FAULT;
    if (s_fault_high_egt)                   flags |= MAYO_SYS_FLAG_CRIT_ALARM;
    f617.sys_flags = flags;

    // 0x618: Compound Exhaust Manifold Drive Pressure (EMP = ~1.14x..1.28x Boost) + Stage Duties + Altitude
    float emp_psi = boost_tot * (1.13f + 0.14f * throttle);
    if (emp_psi > 96.0f) emp_psi = 96.0f;
    f618.emp_psi_x10      = static_cast<uint16_t>(emp_psi * 10.0f);
    f618.propane_duty_pct = static_cast<uint8_t>(prop_pct);
    f618.n2o_duty_pct     = static_cast<uint8_t>(n2o_pct);
    f618.altitude_ft      = static_cast<uint16_t>(9390.0f + climb_frac * 4725.0f);
    f618.bottle_temp_f    = static_cast<int16_t>(86.0f + 3.0f * sinf(t * 0.12f));

    MayoStateStore &st = mayoState();
    st.ingestCanFrame(MAYO_CAN_ID_BOOST_AIR,   reinterpret_cast<const uint8_t *>(&f610), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_EGT_RPM,     reinterpret_cast<const uint8_t *>(&f611), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_VITALS,      reinterpret_cast<const uint8_t *>(&f612), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_FUEL,        reinterpret_cast<const uint8_t *>(&f613), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_INJECTABLES, reinterpret_cast<const uint8_t *>(&f614), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_DRIVETRAIN,  reinterpret_cast<const uint8_t *>(&f615), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_MAGRIDE,     reinterpret_cast<const uint8_t *>(&f616), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_RACE_MASTER, reinterpret_cast<const uint8_t *>(&f617), 8, now_ms);
    st.ingestCanFrame(MAYO_CAN_ID_TURBO_EMP,   reinterpret_cast<const uint8_t *>(&f618), 8, now_ms);
}

// ============================================================================
// CONTROL DECK ACTIONS & MOUSE / KEYBOARD DISPATCH
// ============================================================================
static void toggle_indigo_night_mode() {
    s_auto_tour = false;
    MayoThemePref cur = mayoState().getThemePref();
    MayoThemePref next = (cur == MAYO_THEME_VW_B55_NIGHT)
        ? MAYO_THEME_DAYLIGHT_RACE
        : MAYO_THEME_VW_B55_NIGHT;
    mayoState().setThemePref(next, true);
    update_window_title();
}

static void update_load_from_mouse(int mx) {
    for (const auto &b : s_deck_btns) {
        if (b.id == BTN_LOAD_SLIDER) {
            float norm = static_cast<float>(mx - b.x) / static_cast<float>(b.w);
            if (norm < 0.0f) norm = 0.0f;
            if (norm > 1.0f) norm = 1.0f;
            s_wot_sweep_active = false;
            s_manual_load = norm;
            break;
        }
    }
}

static void handle_deck_button_press(DeckBtnId id, int mx) {
    if (id >= BTN_POD_0 && id <= BTN_POD_11) {
        uint8_t pod = static_cast<uint8_t>(id - BTN_POD_0);
        s_auto_tour = false;
        mayoState().setPodRole(pod, true);
        ui_gauges_select_tile(pod, (s_view_mode == SIM_VIEW_COCKPIT_12POD) ? LV_ANIM_OFF : LV_ANIM_ON);
        update_window_title();
        return;
    }

    switch (id) {
        case BTN_TAB_SINGLE:
            set_view_mode(SIM_VIEW_SINGLE_DECK);
            update_window_title();
            break;
        case BTN_TAB_12POD:
            set_view_mode(SIM_VIEW_COCKPIT_12POD);
            update_window_title();
            break;
        case BTN_VIEW_MODE:
            set_view_mode((s_view_mode == SIM_VIEW_COCKPIT_12POD)
                              ? SIM_VIEW_SINGLE_DECK : SIM_VIEW_COCKPIT_12POD);
            update_window_title();
            break;
        case BTN_NIGHT_MODE:
            toggle_indigo_night_mode();
            break;
        case BTN_WOT_SWEEP:
            s_wot_sweep_active = !s_wot_sweep_active;
            break;
        case BTN_AUTO_TOUR:
            s_auto_tour = !s_auto_tour;
            s_last_tour_ms = mayo_hal_millis();
            break;
        case BTN_MOMENT_ANOM: {
            s_deck_anom_held = true;
            uint8_t sub = (s_view_mode == SIM_VIEW_COCKPIT_12POD)
                              ? mayoState().getPodRole()
                              : ui_gauges_get_active_tile();
            mayoState().beginAnomalyMoment(sub, mayo_hal_millis());
            break;
        }
        case BTN_FAULT_EGT:
            s_fault_high_egt = !s_fault_high_egt;
            break;
        case BTN_FAULT_OIL:
            s_fault_low_oil = !s_fault_low_oil;
            break;
        case BTN_FAULT_WMI:
            s_fault_wmi = !s_fault_wmi;
            break;
        case BTN_FAULT_CAN:
            s_fault_can_drop = !s_fault_can_drop;
            break;
        case BTN_DRAWER:
            s_auto_tour = false;
            ui_gauges_set_drawer_open(!ui_gauges_is_drawer_open(), true);
            break;
        case BTN_STEP_MAG: {
            uint8_t next_m = static_cast<uint8_t>((s_sim_susp_mode + 1U) % MAYO_SUSP_MODE_COUNT);
            mayoState().sendCommand(MAYO_CMD_STEP_MAGRIDE, next_m);
            break;
        }
        case BTN_MARK_LOG:
            mayoState().sendCommand(MAYO_CMD_DROP_LOG_MARKER, 1);
            break;
        case BTN_RESET_PEAKS:
            mayoState().resetPeaks(true);
            break;
        case BTN_LOAD_SLIDER:
            s_dragging_load = true;
            update_load_from_mouse(mx);
            break;
        default:
            break;
    }
}

static void set_hovered_pod(int new_pod) {
    if (s_hovered_pod != new_pod) {
        s_hovered_pod    = new_pod;
        s_hover_enter_ms = mayo_hal_millis();
    }
}

static bool map_window_to_pod_coords(int wx, int wy, bool select_on_hit, int clicks) {
    if (s_view_mode == SIM_VIEW_SINGLE_DECK || s_view_mode == SIM_VIEW_PURE_BEZEL) {
        int ox = (s_view_mode == SIM_VIEW_PURE_BEZEL) ? kPurePad : kSinglePodX;
        int oy = (s_view_mode == SIM_VIEW_PURE_BEZEL) ? kPurePad : kSinglePodY;
        int lx = wx - ox;
        int ly = wy - oy;
        int dx = lx - MAYO_DISP_RADIUS;
        int dy = ly - MAYO_DISP_RADIUS;
        if (dx * dx + dy * dy <= MAYO_DISP_RADIUS * MAYO_DISP_RADIUS) {
            s_mouse_x = static_cast<int16_t>(lx);
            s_mouse_y = static_cast<int16_t>(ly);
            set_hovered_pod(static_cast<int>(ui_gauges_get_active_tile()));
            if (select_on_hit) {
                s_hover_pause_until_ms = mayo_hal_millis() + 3000U;
            }
            return true;
        }
        set_hovered_pod(-1);
        return false;
    }

    // 12-Pod Cockpit mode: circular hit-test inside any of the 12 pods
    for (uint8_t p = 0; p < MAYO_POD_COUNT; ++p) {
        const SDL_Rect &rc = s_cockpit_pod_rects[p];
        int cx = rc.x + rc.w / 2;
        int cy = rc.y + rc.h / 2;
        int r  = rc.w / 2 + 8;
        int dx = wx - cx;
        int dy = wy - cy;
        if (dx * dx + dy * dy <= r * r) {
            int lx = ((wx - rc.x) * MAYO_DISP_WIDTH) / rc.w;
            int ly = ((wy - rc.y) * MAYO_DISP_HEIGHT) / rc.h;
            if (lx < 0) lx = 0; if (lx > 359) lx = 359;
            if (ly < 0) ly = 0; if (ly > 359) ly = 359;
            s_mouse_x = static_cast<int16_t>(lx);
            s_mouse_y = static_cast<int16_t>(ly);
            set_hovered_pod(static_cast<int>(p));

            if (select_on_hit) {
                s_hover_pause_until_ms = mayo_hal_millis() + 3000U;
                mayoState().setPodRole(p, true);
                ui_gauges_select_tile(p, LV_ANIM_OFF);
                if (clicks >= 2 && s_mouse_y < 120) {
                    set_view_mode(SIM_VIEW_SINGLE_DECK);
                }
                update_window_title();
            }
            return true;
        }
    }
    set_hovered_pod(-1);
    return false;
}

static int keycode_to_pod_index(SDL_Keycode key) {
    if (key >= SDLK_1 && key <= SDLK_9) return static_cast<int>(key - SDLK_1); // 0..8
    if (key == SDLK_0)                  return 9;
    if (key == SDLK_MINUS)              return 10;
    if (key == SDLK_EQUALS)             return 11;
    return -1;
}

static void pump_sdl_events() {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_QUIT:
                s_running = false;
                break;

            case SDL_WINDOWEVENT:
                if (ev.window.event == SDL_WINDOWEVENT_LEAVE) {
                    set_hovered_pod(-1);
                } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    if (s_deck_anom_held || s_key_anom_held) {
                        s_deck_anom_held = false;
                        s_key_anom_held  = false;
                        mayoState().endAnomalyMoment(mayo_hal_millis());
                    }
                    s_mouse_pressed = false;
                }
                break;

            case SDL_MOUSEMOTION: {
                int cx = 0, cy = 0;
                window_to_canvas(ev.motion.x, ev.motion.y, cx, cy);
                if (s_dragging_load) {
                    update_load_from_mouse(cx);
                } else if (!s_mouse_pressed) {
                    map_window_to_pod_coords(cx, cy, false, 0);
                } else if (s_view_mode != SIM_VIEW_COCKPIT_12POD) {
                    map_window_to_pod_coords(cx, cy, false, 0);
                }
                break;
            }

            case SDL_MOUSEBUTTONDOWN:
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    int mx = 0, my = 0;
                    window_to_canvas(ev.button.x, ev.button.y, mx, my);

                    bool hit_deck = false;
                    for (const auto &b : s_deck_btns) {
                        if (mx >= b.x && mx < b.x + b.w && my >= b.y && my < b.y + b.h) {
                            handle_deck_button_press(b.id, mx);
                            hit_deck = true;
                            break;
                        }
                    }

                    if (!hit_deck && map_window_to_pod_coords(mx, my, true, ev.button.clicks)) {
                        s_mouse_pressed = true;
                        if (ev.button.clicks == 2 && s_view_mode != SIM_VIEW_COCKPIT_12POD && s_mouse_y < 60) {
                            ui_gauges_set_drawer_open(!ui_gauges_is_drawer_open(), true);
                        } else if (ev.button.clicks >= 3) {
                            toggle_indigo_night_mode();
                        }
                    }
                }
                break;

            case SDL_MOUSEBUTTONUP:
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    if (s_deck_anom_held) {
                        s_deck_anom_held = false;
                        mayoState().endAnomalyMoment(mayo_hal_millis());
                    }
                    s_dragging_load = false;
                    s_mouse_pressed = false;
                }
                break;

            case SDL_KEYDOWN: {
                SDL_Keycode key = ev.key.keysym.sym;
                int pod_key = keycode_to_pod_index(key);
                if (key == SDLK_ESCAPE || key == SDLK_q) {
                    if (ui_gauges_is_drawer_open()) {
                        ui_gauges_set_drawer_open(false, true);
                    } else {
                        s_running = false;
                    }
                } else if (pod_key >= 0 && pod_key < static_cast<int>(MAYO_POD_COUNT)) {
                    uint8_t pod = static_cast<uint8_t>(pod_key);
                    s_auto_tour = false;
                    mayoState().setPodRole(pod, true);
                    ui_gauges_select_tile(pod, (s_view_mode == SIM_VIEW_COCKPIT_12POD) ? LV_ANIM_OFF : LV_ANIM_ON);
                    update_window_title();
                } else if (key == SDLK_x) {
                    if (ev.key.repeat == 0 && !s_key_anom_held) {
                        s_key_anom_held = true;
                        uint8_t sub = (s_view_mode == SIM_VIEW_COCKPIT_12POD)
                                          ? mayoState().getPodRole()
                                          : ui_gauges_get_active_tile();
                        mayoState().beginAnomalyMoment(sub, mayo_hal_millis());
                    }
                } else if (key == SDLK_v || key == SDLK_TAB || key == SDLK_SPACE) {
                    set_view_mode((s_view_mode == SIM_VIEW_COCKPIT_12POD)
                                      ? SIM_VIEW_SINGLE_DECK : SIM_VIEW_COCKPIT_12POD);
                    update_window_title();
                } else if (key == SDLK_h) {
                    set_view_mode((s_view_mode == SIM_VIEW_PURE_BEZEL)
                                      ? s_prev_non_pure : SIM_VIEW_PURE_BEZEL);
                    update_window_title();
                } else if (key == SDLK_n) {
                    toggle_indigo_night_mode();
                } else if (key == SDLK_s) {
                    s_wot_sweep_active = !s_wot_sweep_active;
                } else if (key == SDLK_p) {
                    s_auto_tour = !s_auto_tour;
                    s_last_tour_ms = mayo_hal_millis();
                } else if (key == SDLK_a) {
                    s_fault_high_egt = !s_fault_high_egt;
                } else if (key == SDLK_o) {
                    s_fault_low_oil = !s_fault_low_oil;
                } else if (key == SDLK_w) {
                    s_fault_wmi = !s_fault_wmi;
                } else if (key == SDLK_c) {
                    s_fault_can_drop = !s_fault_can_drop;
                } else if (key == SDLK_d) {
                    s_auto_tour = false;
                    ui_gauges_set_drawer_open(!ui_gauges_is_drawer_open(), true);
                } else if (key == SDLK_g) {
                    uint8_t next_m = static_cast<uint8_t>((s_sim_susp_mode + 1U) % MAYO_SUSP_MODE_COUNT);
                    mayoState().sendCommand(MAYO_CMD_STEP_MAGRIDE, next_m);
                } else if (key == SDLK_l) {
                    mayoState().sendCommand(MAYO_CMD_DROP_LOG_MARKER, 1);
                } else if (key == SDLK_r) {
                    mayoState().resetPeaks(true);
                } else if (key == SDLK_UP) {
                    s_wot_sweep_active = false;
                    s_manual_load += 0.05f;
                    if (s_manual_load > 1.0f) s_manual_load = 1.0f;
                } else if (key == SDLK_DOWN) {
                    s_wot_sweep_active = false;
                    s_manual_load -= 0.05f;
                    if (s_manual_load < 0.0f) s_manual_load = 0.0f;
                } else if (key == SDLK_LEFT) {
                    s_auto_tour = false;
                    uint8_t cur = ui_gauges_get_active_tile();
                    uint8_t nxt = (cur + MAYO_POD_COUNT - 1U) % MAYO_POD_COUNT;
                    mayoState().setPodRole(nxt, true);
                    ui_gauges_select_tile(nxt, (s_view_mode == SIM_VIEW_COCKPIT_12POD) ? LV_ANIM_OFF : LV_ANIM_ON);
                    update_window_title();
                } else if (key == SDLK_RIGHT) {
                    s_auto_tour = false;
                    uint8_t cur = ui_gauges_get_active_tile();
                    uint8_t nxt = (cur + 1U) % MAYO_POD_COUNT;
                    mayoState().setPodRole(nxt, true);
                    ui_gauges_select_tile(nxt, (s_view_mode == SIM_VIEW_COCKPIT_12POD) ? LV_ANIM_OFF : LV_ANIM_ON);
                    update_window_title();
                }
                break;
            }

            case SDL_KEYUP:
                if (ev.key.keysym.sym == SDLK_x && s_key_anom_held) {
                    s_key_anom_held = false;
                    mayoState().endAnomalyMoment(mayo_hal_millis());
                }
                break;

            default:
                break;
        }
    }
}

// ============================================================================
// HEADLESS SHOWCASE ASSET EXPORTER (MAYO_EXPORT_DIR)
// ============================================================================
static void save_pod_bmp(uint8_t pod_idx, const char *path) {
    s_view_mode = SIM_VIEW_PURE_BEZEL;
    s_win_w = kPureW;
    s_win_h = kPureH;
    fill_rect(0, 0, kPureW, kPureH, 0xFF07080BU);
    blit_pod_with_bezel(pod_idx, kPurePad, kPurePad, MAYO_DISP_WIDTH, false);

    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormatFrom(
        s_win_fb, kPureW, kPureH, 32, kPureW * static_cast<int>(sizeof(uint32_t)),
        SDL_PIXELFORMAT_ARGB8888
    );
    if (surf) {
        SDL_SaveBMP(surf, path);
        SDL_FreeSurface(surf);
    }
}

static void save_cockpit_bmp(MayoThemePref pref, uint32_t sim_t, const char *path) {
    s_view_mode = SIM_VIEW_COCKPIT_12POD;
    s_win_w     = kCockpitW;
    s_win_h     = kCockpitH;
    s_hovered_pod = -1;
    s_auto_tour   = false;
    mayoState().setThemePref(pref, false);
    mayoState().setPodRole(0, false);

    MayoTelemetrySnapshot base_snap = mayoState().snapshot(sim_t);
    for (uint8_t p = 0; p < MAYO_POD_COUNT; ++p) {
        MayoTelemetrySnapshot pod_snap = base_snap;
        pod_snap.pod_role = p;
        snprintf(s_pod_stage_tag[p], sizeof(s_pod_stage_tag[p]),
                 "P%u: %s", static_cast<unsigned>(p + 1U), kPodShortNames[p] + 2);
        s_pod_stage_col[p] = base_snap.night_mode_active ? 0xFF25429EU : 0xFF2B3952U;

        s_rendering_pod     = p;
        s_rendering_bri_pct = pod_snap.brightness_pct;
        ui_gauges_select_tile(p, LV_ANIM_OFF);
        ui_gauges_set_drawer_open(false, false);
        ui_gauges_update(pod_snap, sim_t);
        lv_refr_now(nullptr);
    }

    present_frame(base_snap, sim_t);

    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormatFrom(
        s_win_fb, kCockpitW, kCockpitH, 32, kCockpitW * static_cast<int>(sizeof(uint32_t)),
        SDL_PIXELFORMAT_ARGB8888
    );
    if (surf) {
        SDL_SaveBMP(surf, path);
        SDL_FreeSurface(surf);
    }
}

static void export_showcase_frames(const char *out_dir) {
    uint32_t sim_t = 16400U;
    for (int step = 0; step < 36; ++step) {
        sim_t += 50U;
        lv_tick_inc(50);
        step_pikes_peak_physics_50hz(sim_t);
        ui_gauges_update(mayoState().snapshot(sim_t), sim_t);
    }

    // Simulate one logged anomaly so Pod 12 shows a live recorded event in showcase shots
    mayoState().beginAnomalyMoment(MAYO_ANOM_WMI_FLOW, sim_t - 1800U);
    mayoState().endAnomalyMoment(sim_t - 1200U);

    const MayoThemePref modes[2] = {MAYO_THEME_DAYLIGHT_RACE, MAYO_THEME_VW_B55_NIGHT};
    const char *tags[2]          = {"day", "indigo"};

    for (int m = 0; m < 2; ++m) {
        char cpath[512];
        snprintf(cpath, sizeof(cpath), "%s/cockpit_%s.bmp", out_dir, tags[m]);
        save_cockpit_bmp(modes[m], sim_t, cpath);

        for (uint8_t p = 0; p < MAYO_POD_COUNT; ++p) {
            s_rendering_pod = p;
            mayoState().setPodRole(p, false);
            ui_gauges_select_tile(p, LV_ANIM_OFF);
            sim_t += 20U;
            lv_tick_inc(20);
            ui_gauges_update(mayoState().snapshot(sim_t), sim_t);
            lv_refr_now(nullptr);

            char path[512];
            snprintf(path, sizeof(path), "%s/pod_%u_%s.bmp", out_dir, static_cast<unsigned>(p), tags[m]);
            save_pod_bmp(p, path);
        }
    }
}

// ============================================================================
// PUBLIC HAL IMPLEMENTATION
// ============================================================================
uint32_t mayo_hal_millis() {
    return SDL_GetTicks();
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

    s_win_w = kCockpitW;
    s_win_h = kCockpitH;
    s_window = SDL_CreateWindow(
        "Mayo B5.5 TDI 12-Pod HMI Showroom",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        s_win_w,
        s_win_h,
        SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE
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
    init_cockpit_pod_rects();
    s_texture = SDL_CreateTexture(
        s_renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        s_win_w,
        s_win_h
    );
    if (!s_texture) {
        fprintf(stderr, "[HAL SDL2] SDL_CreateTexture failed: %s\n", SDL_GetError());
        return false;
    }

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

    MayoHalCallbacks cbs{};
    cbs.on_tx_cmd           = sim_on_tx_cmd;
    cbs.on_save_pod_role    = sim_on_save_role;
    cbs.on_set_brightness   = sim_on_set_brightness;
    cbs.on_save_theme_pref  = sim_on_save_theme_pref;
    cbs.on_save_can_profile = sim_on_save_can_profile;
    mayoState().setCallbacks(cbs);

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
    printf(" MAYO-12POD-HMI Interactive Showroom & Test-Bench Simulator\n");
    printf(" Views    : [V / Tab] 12-Pod Live Cockpit [4x3] <-> Single Pod [1x1]\n");
    printf(" Pods     : [1..9, 0, -, =] or Left/Right Arrows | [P] Stagger Wave\n");
    printf(" Anomaly  : Hold [X] or Hold [! ANOM] on any Gauge / Pod 12 Pad\n");
    printf(" Themes   : [N] VW B5.5 Indigo Night   | [D] Pod Setup Quick-Drawer\n");
    printf(" Throttle : [S] Auto WOT Sweep <-> Drag Load Bar or Up/Down Arrows\n");
    printf(" Alarms   : [A] High EGT | [O] Low Oil | [W] WMI Fault | [C] Drop CAN\n");
    printf(" Commands : [G] Step Mag-Ride | [L] Mark Orin Log | [R] Reset Peaks\n");
    printf("======================================================================\n");

    return true;
}

static void compute_pod_stagger_state(
    const MayoTelemetrySnapshot &base_snap,
    uint8_t pod_idx,
    uint32_t now_ms,
    bool manual_drawer_open,
    MayoTelemetrySnapshot &out_snap,
    bool &out_open_drawer)
{
    out_snap          = base_snap;
    out_snap.pod_role = pod_idx;
    out_open_drawer   = manual_drawer_open;

    const bool is_hovered = (s_hovered_pod == static_cast<int>(pod_idx)) &&
                            !s_mouse_pressed &&
                            !base_snap.anomaly_moment_held &&
                            (now_ms >= s_hover_pause_until_ms);

    // 1. HOVER ACTIVATION: Stays 100% on THIS gauge while cycling its 4 alternate modes!
    if (is_hovered) {
        const uint32_t h_elapsed = now_ms - s_hover_enter_ms;
        const uint32_t stage     = (h_elapsed / 1500U) % 4U;

        if (stage == 0) {
            bool flip_night = !base_snap.night_mode_active;
            out_snap.theme_pref        = flip_night ? MAYO_THEME_VW_B55_NIGHT : MAYO_THEME_DAYLIGHT_RACE;
            out_snap.night_mode_active = flip_night;
            out_snap.brightness_pct    = flip_night ? 92 : 100;
            snprintf(s_pod_stage_tag[pod_idx], sizeof(s_pod_stage_tag[pod_idx]),
                     "HOVER 1/4: %s", flip_night ? "B5.5 INDIGO" : "DAYLIGHT");
            s_pod_stage_col[pod_idx] = flip_night ? 0xFFFF1E1EU : 0xFF00D8FFU;
        } else if (stage == 1) {
            out_snap.theme_pref        = MAYO_THEME_AUTO_CAN;
            out_snap.night_mode_active = false;
            out_snap.brightness_pct    = 55;
            snprintf(s_pod_stage_tag[pod_idx], sizeof(s_pod_stage_tag[pod_idx]),
                     "HOVER 2/4: AUTO DIM 55%%");
            s_pod_stage_col[pod_idx] = 0xFF00E676U;
        } else if (stage == 2) {
            out_open_drawer = true;
            uint32_t sub = ((h_elapsed % 1500U) * 3U) / 1500U;
            out_snap.theme_pref        = static_cast<MayoThemePref>(sub);
            out_snap.night_mode_active = (sub == 2);
            out_snap.brightness_pct    = (sub == 0) ? 62 : ((sub == 1) ? 100 : 86);
            snprintf(s_pod_stage_tag[pod_idx], sizeof(s_pod_stage_tag[pod_idx]),
                     "HOVER 3/4: SETUP MENU");
            s_pod_stage_col[pod_idx] = 0xFFFFB300U;
        } else {
            static const MayoAlarmCode kPodDemoAlarms[MAYO_POD_COUNT] = {
                MAYO_ALARM_HIGH_EGT,    MAYO_ALARM_HIGH_EGT,
                MAYO_ALARM_LOW_OIL_PSI, MAYO_ALARM_LOW_OIL_PSI,
                MAYO_ALARM_WMI_FAULT,   MAYO_ALARM_GLOBAL_CRIT,
                MAYO_ALARM_GLOBAL_CRIT, MAYO_ALARM_HIGH_EGT,
                MAYO_ALARM_GLOBAL_CRIT, MAYO_ALARM_GLOBAL_CRIT,
                MAYO_ALARM_NO_CAN_BUS,  MAYO_ALARM_GLOBAL_CRIT
            };
            out_snap.active_alarm   = kPodDemoAlarms[pod_idx % MAYO_POD_COUNT];
            out_snap.brightness_pct = 100;
            snprintf(s_pod_stage_tag[pod_idx], sizeof(s_pod_stage_tag[pod_idx]),
                     "HOVER 4/4: 6Hz ALARM!");
            s_pod_stage_col[pod_idx] = 0xFFFF1E1EU;
        }
        return;
    }

    // 2. UNHOVERED NORMAL STATE
    if (!s_auto_tour) {
        snprintf(s_pod_stage_tag[pod_idx], sizeof(s_pod_stage_tag[pod_idx]),
                 "P%u: %s",
                 static_cast<unsigned>(pod_idx + 1U),
                 kPodShortNames[pod_idx] + 2);
        s_pod_stage_col[pod_idx] = base_snap.night_mode_active ? 0xFF25429EU : 0xFF2B3952U;
        return;
    }

    // 3. OPTIONAL [P] BACKGROUND STAGGER WAVE ACROSS ALL 12 PODS
    static const uint32_t kPhaseOffsets[MAYO_POD_COUNT] = {
        0U, 5100U, 10200U, 15300U,
        2550U, 7650U, 12750U, 17850U,
        1300U, 6400U, 11500U, 16600U
    };
    const uint32_t period = (s_view_mode == SIM_VIEW_SINGLE_DECK) ? 10400U : 20000U;
    const uint32_t slot   = (now_ms + kPhaseOffsets[pod_idx % MAYO_POD_COUNT]) % period;

    const uint32_t t_day_end  = (period * 31U) / 100U;
    const uint32_t t_menu_end = (period * 44U) / 100U;
    const uint32_t t_ind_end  = (period * 76U) / 100U;

    if (slot < t_day_end) {
        out_snap.theme_pref        = MAYO_THEME_DAYLIGHT_RACE;
        out_snap.night_mode_active = false;
        out_snap.brightness_pct    = 100;
        snprintf(s_pod_stage_tag[pod_idx], sizeof(s_pod_stage_tag[pod_idx]),
                 "P%u: DAYLIGHT 100%%", static_cast<unsigned>(pod_idx + 1U));
        s_pod_stage_col[pod_idx] = 0xFF00D8FFU;
    } else if (slot < t_menu_end) {
        out_open_drawer = true;
        uint32_t menu_span = t_menu_end - t_day_end;
        uint32_t sub = ((slot - t_day_end) * 3U) / (menu_span ? menu_span : 1U);
        out_snap.theme_pref        = static_cast<MayoThemePref>(sub);
        out_snap.night_mode_active = (sub == 2);
        out_snap.brightness_pct    = (sub == 1) ? 100 : 78;
        snprintf(s_pod_stage_tag[pod_idx], sizeof(s_pod_stage_tag[pod_idx]),
                 "P%u: SETUP MENU", static_cast<unsigned>(pod_idx + 1U));
        s_pod_stage_col[pod_idx] = 0xFFFFB300U;
    } else if (slot < t_ind_end) {
        out_snap.theme_pref        = MAYO_THEME_VW_B55_NIGHT;
        out_snap.night_mode_active = true;
        out_snap.brightness_pct    = 84;
        snprintf(s_pod_stage_tag[pod_idx], sizeof(s_pod_stage_tag[pod_idx]),
                 "P%u: B5.5 INDIGO 84%%", static_cast<unsigned>(pod_idx + 1U));
        s_pod_stage_col[pod_idx] = 0xFF3A66FFU;
    } else {
        out_snap.theme_pref        = MAYO_THEME_AUTO_CAN;
        out_snap.night_mode_active = false;
        out_snap.brightness_pct    = 58;
        snprintf(s_pod_stage_tag[pod_idx], sizeof(s_pod_stage_tag[pod_idx]),
                 "P%u: AUTO DIM 58%%", static_cast<unsigned>(pod_idx + 1U));
        s_pod_stage_col[pod_idx] = 0xFF00E676U;
    }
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

    if (s_auto_tour && s_view_mode != SIM_VIEW_COCKPIT_12POD && (now_ms - s_last_tour_ms) >= 10400U) {
        s_last_tour_ms = now_ms;
        uint8_t nxt = static_cast<uint8_t>((ui_gauges_get_active_tile() + 1U) % MAYO_POD_COUNT);
        mayoState().setPodRole(nxt, false);
        ui_gauges_select_tile(nxt, LV_ANIM_ON);
        update_window_title();
    }

    if ((now_ms - s_last_can_50hz_ms) >= 20U) {
        s_last_can_50hz_ms = now_ms;
        step_pikes_peak_physics_50hz(now_ms);
    }

    MayoTelemetrySnapshot snap = mayoState().snapshot(now_ms);

    if (s_view_mode == SIM_VIEW_COCKPIT_12POD) {
        const uint8_t focus_pod = (s_hovered_pod >= 0)
            ? static_cast<uint8_t>(s_hovered_pod)
            : snap.pod_role;
        static bool s_manual_drawer = false;

        // 1. Process LVGL pointer input & timers on the hovered/focused pod first
        MayoTelemetrySnapshot focus_snap;
        bool focus_drawer = false;
        compute_pod_stagger_state(snap, focus_pod, now_ms, s_manual_drawer,
                                  focus_snap, focus_drawer);

        s_rendering_pod     = focus_pod;
        s_rendering_bri_pct = focus_snap.brightness_pct;
        ui_gauges_select_tile(focus_pod, LV_ANIM_OFF);
        ui_gauges_set_drawer_open(focus_drawer, false);
        ui_gauges_update(focus_snap, now_ms);
        lv_timer_handler();
        if (!s_auto_tour && s_hovered_pod < 0) {
            s_manual_drawer = ui_gauges_is_drawer_open();
        }
        lv_refr_now(nullptr);

        // Re-snapshot in case lv_timer_handler() triggered a momentary anomaly press/release!
        MayoTelemetrySnapshot latest_snap = mayoState().snapshot(now_ms);

        // 2. Render each of the other 11 pods on its own dedicated gauge face
        for (uint8_t p = 0; p < MAYO_POD_COUNT; ++p) {
            if (p == focus_pod) continue;
            MayoTelemetrySnapshot pod_snap;
            bool pod_drawer = false;
            compute_pod_stagger_state(latest_snap, p, now_ms, false, pod_snap, pod_drawer);

            // Only show top-layer momentary anomaly ring on the pod being flagged + Pod 12
            if (pod_snap.anomaly_moment_held &&
                pod_snap.anomaly_active_subsys != p && p != 11U) {
                pod_snap.anomaly_moment_held = false;
            }
            if (!pod_snap.anomaly_moment_held &&
                pod_snap.last_anomaly_subsys != p && p != 11U) {
                pod_snap.last_anomaly_release_ms = 0;
            }

            s_rendering_pod     = p;
            s_rendering_bri_pct = pod_snap.brightness_pct;
            ui_gauges_select_tile(p, LV_ANIM_OFF);
            ui_gauges_set_drawer_open(pod_drawer, false);
            ui_gauges_update(pod_snap, now_ms);
            lv_refr_now(nullptr);
        }

        // Restore focus pod state for next frame's pointer hit-testing
        s_rendering_pod     = focus_pod;
        s_rendering_bri_pct = focus_snap.brightness_pct;
        ui_gauges_select_tile(focus_pod, LV_ANIM_OFF);
        ui_gauges_set_drawer_open(focus_drawer, false);
        snap = latest_snap;
    } else {
        static bool s_single_manual_drawer = false;
        if (s_hovered_pod < 0 && !s_auto_tour) {
            s_single_manual_drawer = ui_gauges_is_drawer_open();
        }
        uint8_t act_pod = ui_gauges_get_active_tile();
        MayoTelemetrySnapshot single_snap;
        bool single_drawer = false;
        compute_pod_stagger_state(snap, act_pod, now_ms, s_single_manual_drawer,
                                  single_snap, single_drawer);

        s_rendering_pod     = act_pod;
        s_rendering_bri_pct = single_snap.brightness_pct;
        if (s_hovered_pod >= 0 || s_auto_tour) {
            ui_gauges_set_drawer_open(single_drawer, false);
        }
        ui_gauges_update(single_snap, now_ms);
        lv_timer_handler();
        snap = mayoState().snapshot(now_ms);
    }

    present_frame(snap, now_ms);

    if (s_autoclose_ms > 0 && now_ms >= s_autoclose_ms) {
        s_running = false;
    }

    SDL_Delay(4);
    return s_running;
}

#endif // MAYO_TARGET_MACOS_SIM
