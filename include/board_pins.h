#pragma once

/**
 * @file board_pins.h
 * @brief Hardware pinout & peripheral configuration for DFRobot DFR1221
 *        (ESP32-S3R8, 1.85" 360x360 ST77916 QSPI IPS, CST816S Touch, TCA9554 IO Expander)
 *        + Isolated 1 Mbps TWAI CAN Display Subnet to NXP S32K312.
 */

#ifdef MAYO_TARGET_ESP32S3
#include <driver/gpio.h>
#endif

// ============================================================================
// DISPLAY GEOMETRY & BUFFERING
// ============================================================================
#if defined(MAYO_BOARD_POD_52MM_REV1)
// Custom 52 mm Production Rev 1.0 PCB (ESP32-S3-MINI-1-N8 + Orient AFI240240A0R-1.3INTM)
#define MAYO_DISP_WIDTH                 240
#define MAYO_DISP_HEIGHT                240
#define MAYO_DISP_RADIUS                120
#define MAYO_DISP_IS_GC9A01_SPI         1

// SPI2 Display Bus (GC9A01)
#define MAYO_LCD_SPI_HOST_ID            1     // SPI2_HOST
#define MAYO_LCD_SPI_CLK_HZ             (80 * 1000 * 1000)
#define MAYO_PIN_LCD_CS                 10
#define MAYO_PIN_LCD_MOSI               11
#define MAYO_PIN_LCD_SCK                12
#define MAYO_PIN_LCD_DC                 13
#define MAYO_PIN_LCD_RST                14
#define MAYO_PIN_LCD_TE                 9

// Backlight PWM (LEDC) & User Controls
#define MAYO_PIN_LCD_BL                 5
#define MAYO_LCD_BL_ON_LEVEL            1
#define MAYO_BL_CASCADE_STEP_MS         45U
#define MAYO_PIN_BTN_USER               4
#define MAYO_PIN_LED_DIAG               15
#define MAYO_PIN_VBAT_ADC               16

// Isolated Classical CAN (ESP-IDF TWAI + TCAN1042HVDRQ1)
#ifdef MAYO_TARGET_ESP32S3
#ifndef MAYO_PIN_CAN_TX
#define MAYO_PIN_CAN_TX                 GPIO_NUM_6
#endif
#ifndef MAYO_PIN_CAN_RX
#define MAYO_PIN_CAN_RX                 GPIO_NUM_7
#endif
#ifndef MAYO_PIN_CAN_STB
#define MAYO_PIN_CAN_STB                GPIO_NUM_8
#endif
#endif

#define MAYO_CAN_TWAI_CORE              0
#define MAYO_LVGL_UI_CORE               1

#else
// Default Dev Prototype: DFRobot DFR1221 (ESP32-S3R8, 1.85" 360x360 ST77916 QSPI IPS)
#define MAYO_DISP_WIDTH                 360
#define MAYO_DISP_HEIGHT                360
#define MAYO_DISP_RADIUS                180
#define MAYO_PSRAM_BUF_LINES            360   // Full-frame 360x360x2B (259.2 KB x 2) in 8MB OPI PSRAM

// ============================================================================
// ST77916 QSPI DISPLAY BUS (SPI2_HOST @ 80 MHz)
// ============================================================================
#define MAYO_LCD_QSPI_HOST_ID           1     // SPI2_HOST
#define MAYO_LCD_QSPI_CLK_HZ            (80 * 1000 * 1000)
#define MAYO_PIN_LCD_CS                 21
#define MAYO_PIN_LCD_SCK                40
#define MAYO_PIN_LCD_D0                 46
#define MAYO_PIN_LCD_D1                 45
#define MAYO_PIN_LCD_D2                 42
#define MAYO_PIN_LCD_D3                 41
#define MAYO_PIN_LCD_RST_DIRECT         (-1)  // Controlled via TCA9554 EXPIO1 (set >=0 if direct wired)

// ============================================================================
// BACKLIGHT PWM (LEDC) & CASCADE STAGGER
// ============================================================================
#define MAYO_PIN_LCD_BL                 5
#define MAYO_LCD_BL_ON_LEVEL            1
#define MAYO_BL_CASCADE_STEP_MS         45U   // Staggered turn-on: role * 45ms (0..495ms across 12 pods) reduces 5V bus inrush

// ============================================================================
// SHARED I2C BUS: CST816S CAPACITIVE TOUCH + TCA9554 IO EXPANDER
// ============================================================================
#define MAYO_I2C_HOST_ID                0     // I2C_NUM_0
#define MAYO_I2C_CLK_HZ                 (400 * 1000)
#define MAYO_PIN_I2C_SCL                10
#define MAYO_PIN_I2C_SDA                11

// TCA9554 (TCA95XX_8BIT) IO Expander lines on DFR1221 / 1.85" Round Module
#define MAYO_IO_EXPANDER_I2C_ADDR       0x20
#define MAYO_EXPIO_TP_RST               0     // EXPIO0 -> CST816S Reset
#define MAYO_EXPIO_LCD_RST              1     // EXPIO1 -> ST77916 Reset

// CST816S Touch Interrupt
#define MAYO_PIN_TP_INT                 4
#define MAYO_PIN_TP_RST_DIRECT          (-1)  // Handled by TCA9554 EXPIO0

// ============================================================================
// 1 Mbps CLASSICAL CAN (ESP-IDF TWAI) — PINNED TO CORE 0
// ============================================================================
#ifdef MAYO_TARGET_ESP32S3
#ifndef MAYO_PIN_CAN_TX
#define MAYO_PIN_CAN_TX                 GPIO_NUM_43
#endif
#ifndef MAYO_PIN_CAN_RX
#define MAYO_PIN_CAN_RX                 GPIO_NUM_44
#endif
#endif

#define MAYO_CAN_TWAI_CORE              0
#define MAYO_LVGL_UI_CORE               1
#endif
