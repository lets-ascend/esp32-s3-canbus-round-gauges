#pragma once

/**
 * @file mayo_hal.h
 * @brief Platform-agnostic Hardware Abstraction Layer (HAL) interface
 *        implemented by hal_macos_sdl.cpp (Simulator) and hal_esp32s3.cpp (DFR1221).
 */

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief Initialize display, touch input, NVS preferences, LVGL core, and 1 Mbps CAN bus.
 * @return true on success
 */
bool mayo_hal_init();

/**
 * @brief Pump platform events, LVGL timer handler, and UI telemetry refresh.
 * @return true while running, false if simulator window requested quit
 */
bool mayo_hal_step();

/**
 * @brief Monotonic millisecond clock since boot.
 */
uint32_t mayo_hal_millis();
