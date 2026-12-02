/**
 * @file hal_esp32s3.cpp
 * @brief Production Hardware Abstraction Layer for DFRobot DFR1221
 *        (ESP32-S3R8 240MHz, 8MB OPI PSRAM, 16MB QIO Flash, 1.85" 360x360 QSPI ST77916,
 *         CST816S Capacitive Touch, TCA9554 IO Expander)
 *        + Core 0 Native ESP-IDF TWAI 1 Mbps CAN Bus (0x610..0x617 HW Acceptance Filter
 *          & Automatic Bus-Off Recovery)
 *        + Core 1 LVGL 8.4 PSRAM Double-Buffered Render Engine & Staggered Backlight Cascade.
 */

#ifdef MAYO_TARGET_ESP32S3

#include <Arduino.h>
#include <Preferences.h>
#include <lvgl.h>
#include <atomic>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <driver/twai.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <esp_log.h>

#include <esp_display_panel.hpp>
#include <esp_io_expander.hpp>

#include "board_pins.h"
#include "mayo_hal.h"
#include "mayo_can_1mbps.h"
#include "mayo_state.h"
#include "ui/ui_gauges.h"

using namespace esp_panel::drivers;

static const char *TAG = "MAYO_S3_HAL";

// ============================================================================
// HARDWARE DRIVER INSTANCES
// ============================================================================
static Preferences              s_prefs;
static esp_expander::TCA95XX_8BIT *s_expander  = nullptr;
static BusQSPI                 *s_qspi_bus     = nullptr;
static LCD_ST77916             *s_lcd          = nullptr;
static BusI2C                  *s_touch_bus    = nullptr;
static TouchCST816S            *s_touch        = nullptr;
static BacklightPWM_LEDC       *s_backlight    = nullptr;

// LVGL PSRAM double buffers + descriptors
static lv_disp_draw_buf_t       s_draw_buf;
static lv_disp_drv_t            s_disp_drv;
static lv_indev_drv_t           s_indev_drv;
static lv_color_t              *s_psram_buf1   = nullptr;
static lv_color_t              *s_psram_buf2   = nullptr;
static esp_timer_handle_t       s_lv_tick_tmr  = nullptr;
static SemaphoreHandle_t        s_tp_irq_sem   = nullptr;

// Core 0 TWAI CAN TX Queue & Task
static QueueHandle_t            s_can_tx_queue = nullptr;
static std::atomic<bool>        s_can_reinit_requested{false};
static TaskHandle_t             s_twai_task_h  = nullptr;

// Staggered boot backlight state
static bool                     s_bl_cascaded  = false;
static uint32_t                 s_boot_ms      = 0;
static uint32_t                 s_bl_unlock_ms = 0;

// ============================================================================
// ST77916 QSPI DMA FLUSH & CST816S TOUCH CALLBACKS
// ============================================================================
IRAM_ATTR static bool on_lcd_draw_finish_isr(void *user_data) {
    lv_disp_drv_t *drv = static_cast<lv_disp_drv_t *>(user_data);
    if (drv) {
        lv_disp_flush_ready(drv);
    }
    return false;
}

static void esp32_disp_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    LCD *lcd = static_cast<LCD *>(drv->user_data);
    if (!lcd) {
        lv_disp_flush_ready(drv);
        return;
    }

    const int w = area->x2 - area->x1 + 1;
    const int h = area->y2 - area->y1 + 1;
    if (!lcd->drawBitmap(area->x1, area->y1, w, h, reinterpret_cast<const uint8_t *>(color_p))) {
        lv_disp_flush_ready(drv);
    }
}

static void esp32_rounder_cb(lv_disp_drv_t *drv, lv_area_t *area) {
    (void)drv;
    // Align QSPI column/row windows to even pixel boundaries required by ST77916
    area->x1 &= ~1;
    area->y1 &= ~1;
    area->x2 |= 1;
    area->y2 |= 1;
}

static bool on_touch_int_isr(void *user_data) {
    (void)user_data;
    BaseType_t woken = pdFALSE;
    if (s_tp_irq_sem) {
        xSemaphoreGiveFromISR(s_tp_irq_sem, &woken);
    }
    if (woken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
    return false;
}

static void esp32_touch_read_cb(lv_indev_drv_t *indev_drv, lv_indev_data_t *data) {
    Touch *tp = static_cast<Touch *>(indev_drv->user_data);
    data->state = LV_INDEV_STATE_RELEASED;
    if (!tp) {
        return;
    }

    TouchPoint pt;
    int count = tp->readPoints(&pt, 1, 0);
    if (count > 0 && pt.x >= 0 && pt.y >= 0) {
        data->point.x = static_cast<lv_coord_t>(pt.x);
        data->point.y = static_cast<lv_coord_t>(pt.y);
        data->state   = LV_INDEV_STATE_PRESSED;
    }
}

static void lvgl_tick_timer_cb(void *arg) {
    (void)arg;
    lv_tick_inc(2);
}

// ============================================================================
// NVS PERSISTENCE & HAL CALLBACKS
// ============================================================================
static void load_nvs_settings() {
    s_prefs.begin("mayo_hmi", true);
    uint8_t role     = s_prefs.getUChar("pod_role", 0);
    uint8_t bri      = s_prefs.getUChar("bri_pct", 90);
    uint8_t theme    = s_prefs.getUChar("theme", static_cast<uint8_t>(MAYO_THEME_AUTO_CAN));
    uint8_t can_prof = s_prefs.getUChar("can_prof", static_cast<uint8_t>(MAYO_CAN_PROFILE_NATIVE_1M));
    s_prefs.end();

    mayoState().setPodRole(role % MAYO_POD_COUNT, false);
    mayoState().setBrightnessPct(bri, false);
    if (theme <= static_cast<uint8_t>(MAYO_THEME_VW_B55_NIGHT)) {
        mayoState().setThemePref(static_cast<MayoThemePref>(theme), false);
    }
    if (can_prof < static_cast<uint8_t>(MAYO_CAN_PROFILE_COUNT)) {
        mayoState().setCanProfile(static_cast<MayoCanProfile>(can_prof), false);
    }
}

static void esp_on_save_pod_role(uint8_t new_role) {
    s_prefs.begin("mayo_hmi", false);
    s_prefs.putUChar("pod_role", new_role);
    s_prefs.end();
    ESP_LOGI(TAG, "Saved pod_role=%u (TX ID 0x%03X)", new_role, MAYO_CAN_TX_BASE_ID + new_role);
}

static void esp_on_set_brightness(uint8_t pct) {
    if (s_backlight && s_bl_cascaded) {
        s_backlight->setBrightness(pct);
    }
    s_prefs.begin("mayo_hmi", false);
    s_prefs.putUChar("bri_pct", pct);
    s_prefs.end();
}

static void esp_on_save_theme_pref(MayoThemePref pref) {
    s_prefs.begin("mayo_hmi", false);
    s_prefs.putUChar("theme", static_cast<uint8_t>(pref));
    s_prefs.end();
}

static void esp_on_save_can_profile(uint8_t new_profile) {
    s_prefs.begin("mayo_hmi", false);
    s_prefs.putUChar("can_prof", new_profile);
    s_prefs.end();
    s_can_reinit_requested.store(true, std::memory_order_release);
    ESP_LOGI(TAG, "Saved can_profile=%u (%s) — scheduled live TWAI re-init", new_profile,
             mayo_can_profile_name(static_cast<MayoCanProfile>(new_profile)));
}

static void esp_on_tx_cmd(mayo_pod_cmd_type_t cmd_type, uint16_t cmd_val) {
    if (!s_can_tx_queue) return;

    uint8_t role = mayoState().getPodRole();
    mayo_can_pod_cmd_t payload{};
    payload.pod_id    = role;
    payload.cmd_type  = static_cast<uint8_t>(cmd_type);
    payload.cmd_val   = cmd_val;
    payload.uptime_ms = mayo_hal_millis();

    twai_message_t msg{};
    msg.identifier       = MAYO_CAN_TX_BASE_ID + role;
    msg.extd             = 0;
    msg.rtr              = 0;
    msg.data_length_code = sizeof(mayo_can_pod_cmd_t);
    memcpy(msg.data, &payload, sizeof(payload));

    xQueueSend(s_can_tx_queue, &msg, 0);
}

// ============================================================================
// CORE 0: 1 Mbps ESP-IDF TWAI CAN TASK (HW FILTER 0x610..0x617 + BUS-OFF RECOVERY)
// ============================================================================
static bool init_twai_1mbps_driver() {
    twai_general_config_t g_config = TWAI_GENERAL_CONFIG_DEFAULT(
        MAYO_PIN_CAN_TX,
        MAYO_PIN_CAN_RX,
        TWAI_MODE_NORMAL
    );
    g_config.rx_queue_len = 32;
    g_config.tx_queue_len = 16;
    g_config.alerts_enabled = TWAI_ALERT_BUS_OFF |
                              TWAI_ALERT_BUS_RECOVERED |
                              TWAI_ALERT_RECOVERY_IN_PROGRESS |
                              TWAI_ALERT_ERR_PASS |
                              TWAI_ALERT_RX_QUEUE_FULL;

    const MayoCanProfile prof = mayoState().getCanProfile();
    twai_timing_config_t t_config = (prof == MAYO_CAN_PROFILE_OBD2_500K)
                                        ? twai_timing_config_t(TWAI_TIMING_CONFIG_500KBITS())
                                        : twai_timing_config_t(TWAI_TIMING_CONFIG_1MBITS());

    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    if (prof == MAYO_CAN_PROFILE_NATIVE_1M) {
        // SJA1000 Single Acceptance Filter for Standard 11-bit IDs 0x610 .. 0x61F
        f_config.acceptance_code = (static_cast<uint32_t>(MAYO_CAN_RX_BASE_ID) << 21);
        f_config.acceptance_mask = ~(static_cast<uint32_t>(MAYO_CAN_RX_FILTER_MASK) << 21);
        f_config.single_filter   = true;
    } else if (prof == MAYO_CAN_PROFILE_OBD2_500K) {
        // SJA1000 Single Acceptance Filter for OBD-II ECU Responses 0x7E8 .. 0x7EF
        f_config.acceptance_code = (static_cast<uint32_t>(MAYO_OBD2_RX_BASE_ID) << 21);
        f_config.acceptance_mask = ~(static_cast<uint32_t>(MAYO_OBD2_RX_FILTER_MASK) << 21);
        f_config.single_filter   = true;
    }

    esp_err_t err = twai_driver_install(&g_config, &t_config, &f_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "twai_driver_install failed: 0x%x", err);
        return false;
    }

    err = twai_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "twai_start failed: 0x%x", err);
        twai_driver_uninstall();
        return false;
    }

    ESP_LOGI(TAG, "TWAI started (%s @ %lu bps) TX=%d RX=%d",
             mayo_can_profile_name(prof),
             static_cast<unsigned long>(mayo_can_profile_baudrate(prof)),
             static_cast<int>(MAYO_PIN_CAN_TX), static_cast<int>(MAYO_PIN_CAN_RX));
    return true;
}

static void deinit_twai_driver() {
    twai_stop();
    twai_driver_uninstall();
}

static void can_twai_core0_task(void *arg) {
    (void)arg;
    bool driver_ok = init_twai_1mbps_driver();
    bool recovering = false;
    uint8_t obd2_cursor = 0;
    uint32_t last_obd2_poll_ms = 0;

    for (;;) {
        if (s_can_reinit_requested.exchange(false, std::memory_order_acq_rel)) {
            if (driver_ok) {
                deinit_twai_driver();
            }
            recovering = false;
            obd2_cursor = 0;
            last_obd2_poll_ms = 0;
            mayoState().setBusOff(false);
            driver_ok = init_twai_1mbps_driver();
            continue;
        }

        if (!driver_ok) {
            vTaskDelay(pdMS_TO_TICKS(500));
            driver_ok = init_twai_1mbps_driver();
            continue;
        }

        // 1. Check TWAI Bus-Off & Error Alerts for automatic self-healing recovery
        uint32_t alerts = 0;
        if (twai_read_alerts(&alerts, 0) == ESP_OK && alerts != 0) {
            if (alerts & TWAI_ALERT_BUS_OFF) {
                ESP_LOGW(TAG, "TWAI Bus-Off detected! Initiating automatic recovery...");
                mayoState().setBusOff(true);
                recovering = true;
                twai_initiate_recovery();
            }
            if (alerts & TWAI_ALERT_BUS_RECOVERED) {
                ESP_LOGI(TAG, "TWAI Bus recovered — restarting controller");
                if (twai_start() == ESP_OK) {
                    recovering = false;
                    mayoState().setBusOff(false);
                }
            }
            if (alerts & TWAI_ALERT_RX_QUEUE_FULL) {
                ESP_LOGW(TAG, "TWAI RX queue overrun");
            }
        }

        if (recovering) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        // 2. Transmit any pending Pod -> S32K312 command frames (0x620 + pod_role)
        twai_message_t tx_msg;
        while (xQueueReceive(s_can_tx_queue, &tx_msg, 0) == pdTRUE) {
            if (twai_transmit(&tx_msg, pdMS_TO_TICKS(5)) == ESP_OK) {
                mayoState().notifyTxSent();
            }
        }

        // 2b. If operating directly on a stock 500 kbps OBD-II bus, poll next Mode 01 PID every 25ms
        if (mayoState().getCanProfile() == MAYO_CAN_PROFILE_OBD2_500K) {
            const uint32_t now_ms = mayo_hal_millis();
            if ((now_ms - last_obd2_poll_ms) >= 25U) {
                last_obd2_poll_ms = now_ms;
                twai_message_t req{};
                const uint8_t pid = mayo_obd2_next_query_pid(&obd2_cursor);
                req.identifier       = mayo_obd2_build_query_frame(pid, req.data);
                req.extd             = 0;
                req.rtr              = 0;
                req.data_length_code = 8;
                twai_transmit(&req, pdMS_TO_TICKS(2));
            }
        }

        // 3. Receive incoming 50 Hz S32K312 frames (blocks up to 4ms on Core 0, zero polling spin)
        twai_message_t rx_msg;
        if (twai_receive(&rx_msg, pdMS_TO_TICKS(4)) == ESP_OK) {
            if (!rx_msg.extd && !rx_msg.rtr && rx_msg.data_length_code == 8) {
                mayoState().ingestCanFrame(rx_msg.identifier, rx_msg.data,
                                           rx_msg.data_length_code, mayo_hal_millis());
            }
            // Drain burst of remaining 50 Hz frames immediately with 0 timeout
            while (twai_receive(&rx_msg, 0) == ESP_OK) {
                if (!rx_msg.extd && !rx_msg.rtr && rx_msg.data_length_code == 8) {
                    mayoState().ingestCanFrame(rx_msg.identifier, rx_msg.data,
                                               rx_msg.data_length_code, mayo_hal_millis());
                }
            }
        }
    }
}

// ============================================================================
// DISPLAY, IO EXPANDER, TOUCH & PSRAM INITIALIZATION (CORE 1)
// ============================================================================
static bool init_dfr1221_panel_and_touch() {
    // 1. Backlight PWM kept dark (0%) during init to avoid power-on garbage & stagger inrush
    s_backlight = new BacklightPWM_LEDC(MAYO_PIN_LCD_BL, MAYO_LCD_BL_ON_LEVEL);
    if (s_backlight->begin()) {
        s_backlight->setBrightness(0);
    }

    // 2. Initialize TCA9554 (TCA95XX_8BIT) IO Expander on shared I2C0 (SCL=10, SDA=11)
    s_expander = new esp_expander::TCA95XX_8BIT(
        MAYO_PIN_I2C_SCL,
        MAYO_PIN_I2C_SDA,
        MAYO_IO_EXPANDER_I2C_ADDR
    );
    if (s_expander->init() && s_expander->begin()) {
        // Hardware reset pulse for ST77916 LCD (EXPIO1) and CST816S Touch (EXPIO0)
        s_expander->pinMode(MAYO_EXPIO_LCD_RST, OUTPUT);
        s_expander->pinMode(MAYO_EXPIO_TP_RST, OUTPUT);
        s_expander->digitalWrite(MAYO_EXPIO_LCD_RST, LOW);
        s_expander->digitalWrite(MAYO_EXPIO_TP_RST, LOW);
        vTaskDelay(pdMS_TO_TICKS(25));
        s_expander->digitalWrite(MAYO_EXPIO_LCD_RST, HIGH);
        s_expander->digitalWrite(MAYO_EXPIO_TP_RST, HIGH);
        vTaskDelay(pdMS_TO_TICKS(100));
    } else {
        ESP_LOGW(TAG, "TCA9554 IO Expander not detected at 0x%02X — continuing with direct pins",
                 MAYO_IO_EXPANDER_I2C_ADDR);
    }

    // 3. ST77916 360x360 QSPI Display (80 MHz)
    s_qspi_bus = new BusQSPI(
        MAYO_PIN_LCD_CS,
        MAYO_PIN_LCD_SCK,
        MAYO_PIN_LCD_D0,
        MAYO_PIN_LCD_D1,
        MAYO_PIN_LCD_D2,
        MAYO_PIN_LCD_D3
    );
    s_qspi_bus->configQSPI_FreqHz(MAYO_LCD_QSPI_CLK_HZ);

    s_lcd = new LCD_ST77916(s_qspi_bus, MAYO_DISP_WIDTH, MAYO_DISP_HEIGHT, 16, MAYO_PIN_LCD_RST_DIRECT);
    s_lcd->init();
    s_lcd->reset();
    if (!s_lcd->begin()) {
        ESP_LOGE(TAG, "ST77916 LCD begin() failed");
        return false;
    }
    s_lcd->invertColor(true);
    s_lcd->setDisplayOnOff(true);

    // 4. CST816S Capacitive Touch on shared I2C0 host (already initialized by TCA9554 if present)
    BusI2C::ControlPanelFullConfig tp_io_cfg = ESP_PANEL_TOUCH_I2C_CONTROL_PANEL_CONFIG(CST816S);
    if (s_expander && s_expander->getDeviceHandle() != nullptr) {
        s_touch_bus = new BusI2C(MAYO_I2C_HOST_ID, tp_io_cfg);
    } else {
        s_touch_bus = new BusI2C(MAYO_PIN_I2C_SCL, MAYO_PIN_I2C_SDA, tp_io_cfg);
    }

    s_touch = new TouchCST816S(s_touch_bus, MAYO_DISP_WIDTH, MAYO_DISP_HEIGHT,
                               MAYO_PIN_TP_RST_DIRECT, MAYO_PIN_TP_INT);
    if (s_touch->init() && s_touch->begin()) {
        if (s_touch->isInterruptEnabled()) {
            s_tp_irq_sem = xSemaphoreCreateBinary();
            s_touch->attachInterruptCallback(on_touch_int_isr, nullptr);
        }
    } else {
        ESP_LOGW(TAG, "CST816S touch init warning — UI will run without touch");
    }

    return true;
}

uint32_t mayo_hal_millis() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
}

bool mayo_hal_init() {
    load_nvs_settings();

    MayoHalCallbacks cbs{};
    cbs.on_tx_cmd           = esp_on_tx_cmd;
    cbs.on_save_pod_role    = esp_on_save_pod_role;
    cbs.on_set_brightness   = esp_on_set_brightness;
    cbs.on_save_theme_pref  = esp_on_save_theme_pref;
    cbs.on_save_can_profile = esp_on_save_can_profile;
    mayoState().setCallbacks(cbs);

    if (!init_dfr1221_panel_and_touch()) {
        return false;
    }

    // Allocate Double-Buffered 360x360 RGB565 Draw Buffers in 8MB Octal PSRAM (MALLOC_CAP_SPIRAM)
    const size_t px_count = static_cast<size_t>(MAYO_DISP_WIDTH) * MAYO_PSRAM_BUF_LINES;
    const size_t buf_bytes = px_count * sizeof(lv_color_t);

    s_psram_buf1 = static_cast<lv_color_t *>(
        heap_caps_malloc(buf_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
    );
    s_psram_buf2 = static_cast<lv_color_t *>(
        heap_caps_malloc(buf_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
    );

    // Fallback to internal DMA SRAM strip if PSRAM is ever disabled in menuconfig
    size_t active_px = px_count;
    if (!s_psram_buf1 || !s_psram_buf2) {
        ESP_LOGW(TAG, "Octal PSRAM alloc fallback to internal DMA SRAM");
        if (s_psram_buf1) heap_caps_free(s_psram_buf1);
        if (s_psram_buf2) heap_caps_free(s_psram_buf2);
        active_px = MAYO_DISP_WIDTH * 36;
        s_psram_buf1 = static_cast<lv_color_t *>(
            heap_caps_malloc(active_px * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA)
        );
        s_psram_buf2 = static_cast<lv_color_t *>(
            heap_caps_malloc(active_px * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA)
        );
    }

    lv_init();

    // 2ms hardware esp_timer tick for deterministic 60 FPS animations & 700ms long-press
    const esp_timer_create_args_t tick_args = {
        .callback        = &lvgl_tick_timer_cb,
        .arg             = nullptr,
        .dispatch_method = ESP_TIMER_TASK,
        .name            = "mayo_lv_tick",
        .skip_unhandled_events = true
    };
    esp_timer_create(&tick_args, &s_lv_tick_tmr);
    esp_timer_start_periodic(s_lv_tick_tmr, 2000); // 2000 us = 2 ms

    lv_disp_draw_buf_init(&s_draw_buf, s_psram_buf1, s_psram_buf2, active_px);
    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res    = MAYO_DISP_WIDTH;
    s_disp_drv.ver_res    = MAYO_DISP_HEIGHT;
    s_disp_drv.flush_cb   = esp32_disp_flush_cb;
    s_disp_drv.rounder_cb = esp32_rounder_cb;
    s_disp_drv.draw_buf   = &s_draw_buf;
    s_disp_drv.user_data  = s_lcd;
    lv_disp_t *disp = lv_disp_drv_register(&s_disp_drv);

    s_lcd->attachDrawBitmapFinishCallback(on_lcd_draw_finish_isr, disp->driver);

    lv_indev_t *ptr_indev = nullptr;
    if (s_touch) {
        lv_indev_drv_init(&s_indev_drv);
        s_indev_drv.type      = LV_INDEV_TYPE_POINTER;
        s_indev_drv.read_cb   = esp32_touch_read_cb;
        s_indev_drv.user_data = s_touch;
        ptr_indev = lv_indev_drv_register(&s_indev_drv);
    }

    // Build all 8 circular gauge tiles on Core 1
    ui_gauges_init(ptr_indev);

    // Render initial clean frame while backlight is still 0%
    uint32_t now = mayo_hal_millis();
    ui_gauges_update(mayoState().snapshot(now), now);
    lv_timer_handler();

    // Schedule Staggered Backlight Cascade: pod_role * 65ms (0ms .. 455ms across Pods 0..7)
    s_boot_ms      = mayo_hal_millis();
    s_bl_unlock_ms = s_boot_ms + static_cast<uint32_t>(mayoState().getPodRole()) * MAYO_BL_CASCADE_STEP_MS;
    s_bl_cascaded  = false;

    // Launch Core 0 TWAI 1 Mbps CAN RX/TX task
    s_can_tx_queue = xQueueCreate(16, sizeof(twai_message_t));
    xTaskCreatePinnedToCore(
        can_twai_core0_task,
        "mayo_twai_1m",
        4096,
        nullptr,
        configMAX_PRIORITIES - 2,
        &s_twai_task_h,
        MAYO_CAN_TWAI_CORE
    );

    return true;
}

bool mayo_hal_step() {
    const uint32_t now_ms = mayo_hal_millis();

    // Complete staggered backlight turn-on cascade once role * 65ms has elapsed
    if (!s_bl_cascaded && now_ms >= s_bl_unlock_ms) {
        s_bl_cascaded = true;
        if (s_backlight) {
            s_backlight->setBrightness(mayoState().getBrightnessPct());
        }
    }

    // Core 1: Dirty-checked LVGL 8.4 render pass
    MayoTelemetrySnapshot snap = mayoState().snapshot(now_ms);
    ui_gauges_update(snap, now_ms);

    uint32_t wait_ms = lv_timer_handler();
    if (wait_ms < 2U)  wait_ms = 2U;
    if (wait_ms > 10U) wait_ms = 10U;
    vTaskDelay(pdMS_TO_TICKS(wait_ms));
    return true;
}

#endif // MAYO_TARGET_ESP32S3
