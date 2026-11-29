#pragma once

/**
 * @file ui_gauges.h
 * @brief 12-Pod 360x360 Circular Motorsport HMI Cluster (LVGL 8.4)
 *        for 2004 VW Passat B5.5 Compound-Turbo TDI ("Mayo").
 */

#include <stdint.h>
#include <stdbool.h>
#include <lvgl.h>
#include "mayo_state.h"

/**
 * @brief Build all 12 circular 360x360 tiles (including dedicated WMI, Propane,
 *        Nitrous, EMP gauges & Momentary Anomaly Logger), top-bezel Setup Quick-Drawer,
 *        700ms long-press peak reset gesture, and 6 Hz global warning strobe.
 * @param pointer_indev Optional pointer input device to tune long-press timing (700ms).
 */
void ui_gauges_init(lv_indev_t *pointer_indev = nullptr);

/**
 * @brief Dirty-checked 60 FPS UI update from atomic telemetry snapshot.
 */
void ui_gauges_update(const MayoTelemetrySnapshot &snap, uint32_t now_ms);

/**
 * @brief Programmatically jump to a specific gauge tile (0..11), e.g., boot role or sim keys.
 */
void ui_gauges_select_tile(uint8_t tile_idx, lv_anim_enable_t anim = LV_ANIM_ON);

/**
 * @brief Return currently visible tile index (0..11).
 */
uint8_t ui_gauges_get_active_tile();

/**
 * @brief Open or close the top-bezel Pod Setup Quick-Drawer.
 */
void ui_gauges_set_drawer_open(bool open, bool animate = true);

/**
 * @brief Query whether the Pod Setup Quick-Drawer is currently open.
 */
bool ui_gauges_is_drawer_open();
