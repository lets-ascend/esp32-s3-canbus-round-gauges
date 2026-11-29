#pragma once

/**
 * @file mayo_state.h
 * @brief Thread-safe telemetry store, peak-hold tracker, safety alarm evaluator,
 *        and UI command dispatch shared across ESP32-S3 (Core 0/1) and macOS SDL2.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <mutex>
#include "mayo_can_1mbps.h"

// ============================================================================
// SAFETY THRESHOLDS & TIMING
// ============================================================================
#define MAYO_EGT_WARN_F                 1250U
#define MAYO_EGT_REDLINE_F              1500U
#define MAYO_EGT_STROBE_ALARM_F         1550U
#define MAYO_OIL_MIN_PSI_X10            150U    // 15.0 PSI
#define MAYO_OIL_ALARM_MIN_RPM          1200U
#define MAYO_CAN_TIMEOUT_MS             1000U   // >1000ms triggers NO CAN BUS strobe
#define MAYO_STROBE_PERIOD_HALF_MS      83U     // ~6.02 Hz synchronized strobe

// ============================================================================
// THEME & ALARM ENUMERATIONS
// ============================================================================
enum MayoThemePref : uint8_t {
    MAYO_THEME_AUTO_CAN      = 0,  // Follows 0x617 Bit0 (Headlights)
    MAYO_THEME_DAYLIGHT_RACE = 1,  // High-contrast obsidian/white race mode
    MAYO_THEME_VW_B55_NIGHT  = 2   // Authentic VW B5.5 Indigo #080D29 / Crimson #FF1E1E
};

enum MayoAlarmCode : uint8_t {
    MAYO_ALARM_NONE        = 0,
    MAYO_ALARM_NO_CAN_BUS  = 1,
    MAYO_ALARM_HIGH_EGT    = 2,
    MAYO_ALARM_LOW_OIL_PSI = 3,
    MAYO_ALARM_WMI_FAULT   = 4,
    MAYO_ALARM_GLOBAL_CRIT = 5
};

// ============================================================================
// SNAPSHOT TELEMETRY + PEAK-HOLD + POD SETTINGS
// ============================================================================
struct MayoTelemetrySnapshot {
    // Live CAN frames (0x610 .. 0x617)
    mayo_can_boost_air_t   boost_air;
    mayo_can_egt_rpm_t     egt_rpm;
    mayo_can_vitals_t      vitals;
    mayo_can_fuel_t        fuel;
    mayo_can_injectables_t injectables;
    mayo_can_drivetrain_t  drivetrain;
    mayo_can_magride_t     magride;
    mayo_can_racemaster_t  racemaster;

    // Peak-hold registers (reset via 700ms long-press or Setup Drawer)
    uint16_t peak_boost_total_x10;
    uint16_t peak_boost_lp_x10;
    uint16_t peak_egt_hp_f;
    uint16_t peak_egt_lp_f;
    uint16_t peak_rpm;
    uint16_t peak_oil_psi_x10;
    int16_t  peak_oil_temp_f;
    uint16_t peak_tandem_psi_x10;
    uint16_t peak_wmi_flow_cc;
    int16_t  peak_trans_01e_f;
    int16_t  peak_rear_diff_f;
    uint16_t peak_speed_mph_x10;
    uint16_t peak_total_g_x100;   // Hypotenuse sqrt(lat^2 + lon^2) * 100

    // Bus diagnostics & timestamps
    uint32_t last_rx_ms;
    uint32_t rx_frame_count;
    uint32_t tx_frame_count;
    bool     has_received_any;
    bool     can_bus_off;

    // Persistent Pod Configuration
    uint8_t       pod_role;       // 0..7 (sets boot default tile + CAN TX 0x620+role)
    uint8_t       brightness_pct; // 20..100 %
    MayoThemePref theme_pref;

    // Evaluated runtime flags
    bool          night_mode_active;
    MayoAlarmCode active_alarm;
};

// ============================================================================
// UI -> HAL CALLBACKS
// ============================================================================
struct MayoHalCallbacks {
    void (*on_tx_cmd)(mayo_pod_cmd_type_t cmd_type, uint16_t cmd_val);
    void (*on_save_pod_role)(uint8_t new_role);
    void (*on_set_brightness)(uint8_t pct);
    void (*on_save_theme_pref)(MayoThemePref pref);
};

// ============================================================================
// THREAD-SAFE STATE STORE
// ============================================================================
class MayoStateStore {
public:
    MayoStateStore() {
        resetDefaults();
    }

    void resetDefaults() {
        std::lock_guard<std::mutex> lock(mutex_);
        memset(&snap_, 0, sizeof(snap_));

        // Realistic key-on idle baseline prior to first CAN frame
        snap_.boost_air.baro_kpa_x10  = 715;   // 71.5 kPa (Pikes Peak Start Line 9,390 ft)
        snap_.boost_air.iat_f_x10     = 680;   // 68.0 F
        snap_.egt_rpm.egt_hp_f        = 310;
        snap_.egt_rpm.egt_lp_f        = 265;
        snap_.egt_rpm.interstage_f    = 92;
        snap_.egt_rpm.rpm             = 0;
        snap_.vitals.oil_psi_x10      = 0;
        snap_.vitals.oil_temp_f       = 175;
        snap_.vitals.coolant_f        = 182;
        snap_.vitals.batt_mv          = 13850;
        snap_.fuel.lambda_x1000       = 1350;  // 1.350 lambda
        snap_.fuel.tandem_psi_x10     = 0;
        snap_.fuel.lift_psi_x10       = 85;    // 8.5 PSI lift prime
        snap_.fuel.fuel_temp_f        = 74;
        snap_.injectables.wmi_tank_pct = 94;
        snap_.injectables.propane_psi  = 185;
        snap_.injectables.nitrous_psi  = 960;
        snap_.drivetrain.trans_01e_f   = 148;
        snap_.drivetrain.rear_diff_f   = 134;
        snap_.drivetrain.gear          = MAYO_GEAR_NEUTRAL;
        for (int i = 0; i < 4; ++i) {
            snap_.magride.coil_20ma[i] = 14;   // 280 mA street baseline
            snap_.magride.ride_mm[i]   = 0;
        }
        snap_.racemaster.susp_ai_mode = MAYO_SUSP_MODE_STREET;

        snap_.pod_role       = 0;
        snap_.brightness_pct = 90;
        snap_.theme_pref     = MAYO_THEME_AUTO_CAN;
        resetPeaksUnlocked();
    }

    void setCallbacks(const MayoHalCallbacks &cb) {
        callbacks_ = cb;
    }

    /** Ingest any 8-byte 1 Mbps CAN frame (called from Core 0 TWAI task or SDL physics engine) */
    void ingestCanFrame(uint32_t can_id, const uint8_t *data, uint8_t dlc, uint32_t now_ms) {
        if (!data || dlc < 8) {
            return;
        }
        if (can_id < MAYO_CAN_RX_BASE_ID || can_id > MAYO_CAN_RX_MAX_ID) {
            return;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        snap_.last_rx_ms       = now_ms;
        snap_.has_received_any = true;
        snap_.can_bus_off      = false;
        snap_.rx_frame_count++;

        switch (can_id) {
            case MAYO_CAN_ID_BOOST_AIR: {
                memcpy(&snap_.boost_air, data, 8);
                if (snap_.boost_air.boost_total_x10 > snap_.peak_boost_total_x10) {
                    snap_.peak_boost_total_x10 = snap_.boost_air.boost_total_x10;
                }
                if (snap_.boost_air.boost_lp_x10 > snap_.peak_boost_lp_x10) {
                    snap_.peak_boost_lp_x10 = snap_.boost_air.boost_lp_x10;
                }
                break;
            }
            case MAYO_CAN_ID_EGT_RPM: {
                memcpy(&snap_.egt_rpm, data, 8);
                if (snap_.egt_rpm.egt_hp_f > snap_.peak_egt_hp_f) {
                    snap_.peak_egt_hp_f = snap_.egt_rpm.egt_hp_f;
                }
                if (snap_.egt_rpm.egt_lp_f > snap_.peak_egt_lp_f) {
                    snap_.peak_egt_lp_f = snap_.egt_rpm.egt_lp_f;
                }
                if (snap_.egt_rpm.rpm > snap_.peak_rpm) {
                    snap_.peak_rpm = snap_.egt_rpm.rpm;
                }
                break;
            }
            case MAYO_CAN_ID_VITALS: {
                memcpy(&snap_.vitals, data, 8);
                if (snap_.vitals.oil_psi_x10 > snap_.peak_oil_psi_x10) {
                    snap_.peak_oil_psi_x10 = snap_.vitals.oil_psi_x10;
                }
                if (snap_.vitals.oil_temp_f > snap_.peak_oil_temp_f) {
                    snap_.peak_oil_temp_f = snap_.vitals.oil_temp_f;
                }
                break;
            }
            case MAYO_CAN_ID_FUEL: {
                memcpy(&snap_.fuel, data, 8);
                if (snap_.fuel.tandem_psi_x10 > snap_.peak_tandem_psi_x10) {
                    snap_.peak_tandem_psi_x10 = snap_.fuel.tandem_psi_x10;
                }
                break;
            }
            case MAYO_CAN_ID_INJECTABLES: {
                memcpy(&snap_.injectables, data, 8);
                if (snap_.injectables.wmi_flow_cc_min > snap_.peak_wmi_flow_cc) {
                    snap_.peak_wmi_flow_cc = snap_.injectables.wmi_flow_cc_min;
                }
                break;
            }
            case MAYO_CAN_ID_DRIVETRAIN: {
                memcpy(&snap_.drivetrain, data, 8);
                if (snap_.drivetrain.trans_01e_f > snap_.peak_trans_01e_f) {
                    snap_.peak_trans_01e_f = snap_.drivetrain.trans_01e_f;
                }
                if (snap_.drivetrain.rear_diff_f > snap_.peak_rear_diff_f) {
                    snap_.peak_rear_diff_f = snap_.drivetrain.rear_diff_f;
                }
                if (snap_.drivetrain.speed_mph_x10 > snap_.peak_speed_mph_x10) {
                    snap_.peak_speed_mph_x10 = snap_.drivetrain.speed_mph_x10;
                }
                break;
            }
            case MAYO_CAN_ID_MAGRIDE: {
                memcpy(&snap_.magride, data, 8);
                break;
            }
            case MAYO_CAN_ID_RACE_MASTER: {
                memcpy(&snap_.racemaster, data, 8);
                int32_t lat = snap_.racemaster.lat_g_x100;
                int32_t lon = snap_.racemaster.lon_g_x100;
                uint32_t sq = static_cast<uint32_t>(lat * lat + lon * lon);
                // Integer square root for combined G * 100
                uint32_t g_comb = isqrt32(sq);
                if (g_comb > snap_.peak_total_g_x100) {
                    snap_.peak_total_g_x100 = static_cast<uint16_t>(g_comb);
                }
                break;
            }
            default:
                break;
        }
    }

    /** Produce an atomic snapshot for the 60 FPS LVGL UI thread */
    MayoTelemetrySnapshot snapshot(uint32_t now_ms) {
        std::lock_guard<std::mutex> lock(mutex_);

        // Resolve Night Mode
        if (snap_.theme_pref == MAYO_THEME_VW_B55_NIGHT) {
            snap_.night_mode_active = true;
        } else if (snap_.theme_pref == MAYO_THEME_DAYLIGHT_RACE) {
            snap_.night_mode_active = false;
        } else {
            snap_.night_mode_active = (snap_.racemaster.sys_flags & MAYO_SYS_FLAG_HEADLIGHTS) != 0;
        }

        // Resolve Priority Safety Alarms
        const bool can_timed_out = (!snap_.has_received_any && now_ms > MAYO_CAN_TIMEOUT_MS) ||
                                   (snap_.has_received_any && (now_ms - snap_.last_rx_ms) > MAYO_CAN_TIMEOUT_MS) ||
                                   snap_.can_bus_off;

        if (can_timed_out) {
            snap_.active_alarm = MAYO_ALARM_NO_CAN_BUS;
        } else if (snap_.egt_rpm.egt_hp_f >= MAYO_EGT_STROBE_ALARM_F ||
                   snap_.egt_rpm.egt_lp_f >= MAYO_EGT_STROBE_ALARM_F) {
            snap_.active_alarm = MAYO_ALARM_HIGH_EGT;
        } else if (snap_.egt_rpm.rpm > MAYO_OIL_ALARM_MIN_RPM &&
                   snap_.vitals.oil_psi_x10 < MAYO_OIL_MIN_PSI_X10) {
            snap_.active_alarm = MAYO_ALARM_LOW_OIL_PSI;
        } else if ((snap_.racemaster.sys_flags & MAYO_SYS_FLAG_WMI_FAULT) != 0) {
            snap_.active_alarm = MAYO_ALARM_WMI_FAULT;
        } else if ((snap_.racemaster.sys_flags & MAYO_SYS_FLAG_CRIT_ALARM) != 0) {
            snap_.active_alarm = MAYO_ALARM_GLOBAL_CRIT;
        } else {
            snap_.active_alarm = MAYO_ALARM_NONE;
        }

        return snap_;
    }

    void resetPeaks(bool emit_can_ack = true) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            resetPeaksUnlocked();
        }
        if (emit_can_ack && callbacks_.on_tx_cmd) {
            callbacks_.on_tx_cmd(MAYO_CMD_ACK_MUTE_PEAK, 0);
        }
    }

    void setPodRole(uint8_t role, bool persist = true) {
        uint8_t clamped = static_cast<uint8_t>(role % MAYO_POD_COUNT);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.pod_role = clamped;
        }
        if (persist && callbacks_.on_save_pod_role) {
            callbacks_.on_save_pod_role(clamped);
        }
    }

    uint8_t getPodRole() {
        std::lock_guard<std::mutex> lock(mutex_);
        return snap_.pod_role;
    }

    void setBrightnessPct(uint8_t pct, bool apply_hw = true) {
        if (pct < 20) pct = 20;
        if (pct > 100) pct = 100;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.brightness_pct = pct;
        }
        if (apply_hw && callbacks_.on_set_brightness) {
            callbacks_.on_set_brightness(pct);
        }
    }

    uint8_t getBrightnessPct() {
        std::lock_guard<std::mutex> lock(mutex_);
        return snap_.brightness_pct;
    }

    void setThemePref(MayoThemePref pref, bool persist = true) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.theme_pref = pref;
        }
        if (persist && callbacks_.on_save_theme_pref) {
            callbacks_.on_save_theme_pref(pref);
        }
    }

    MayoThemePref getThemePref() {
        std::lock_guard<std::mutex> lock(mutex_);
        return snap_.theme_pref;
    }

    void setBusOff(bool bus_off) {
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.can_bus_off = bus_off;
    }

    void notifyTxSent() {
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.tx_frame_count++;
    }

    void sendCommand(mayo_pod_cmd_type_t cmd, uint16_t val = 0) {
        if (callbacks_.on_tx_cmd) {
            callbacks_.on_tx_cmd(cmd, val);
        }
    }

    static const char *alarmText(MayoAlarmCode code) {
        switch (code) {
            case MAYO_ALARM_NO_CAN_BUS:  return "NO CAN BUS";
            case MAYO_ALARM_HIGH_EGT:    return "HIGH EGT";
            case MAYO_ALARM_LOW_OIL_PSI: return "LOW OIL PSI";
            case MAYO_ALARM_WMI_FAULT:   return "WMI FAULT";
            case MAYO_ALARM_GLOBAL_CRIT: return "CRIT ALARM";
            default:                     return "";
        }
    }

private:
    void resetPeaksUnlocked() {
        snap_.peak_boost_total_x10 = snap_.boost_air.boost_total_x10;
        snap_.peak_boost_lp_x10    = snap_.boost_air.boost_lp_x10;
        snap_.peak_egt_hp_f        = snap_.egt_rpm.egt_hp_f;
        snap_.peak_egt_lp_f        = snap_.egt_rpm.egt_lp_f;
        snap_.peak_rpm             = snap_.egt_rpm.rpm;
        snap_.peak_oil_psi_x10     = snap_.vitals.oil_psi_x10;
        snap_.peak_oil_temp_f      = snap_.vitals.oil_temp_f;
        snap_.peak_tandem_psi_x10  = snap_.fuel.tandem_psi_x10;
        snap_.peak_wmi_flow_cc     = snap_.injectables.wmi_flow_cc_min;
        snap_.peak_trans_01e_f     = snap_.drivetrain.trans_01e_f;
        snap_.peak_rear_diff_f     = snap_.drivetrain.rear_diff_f;
        snap_.peak_speed_mph_x10   = snap_.drivetrain.speed_mph_x10;
        snap_.peak_total_g_x100    = 0;
    }

    static uint32_t isqrt32(uint32_t n) {
        uint32_t x = n;
        uint32_t y = (x + 1U) >> 1U;
        while (y < x) {
            x = y;
            y = (x + n / x) >> 1U;
        }
        return x;
    }

    std::mutex            mutex_;
    MayoTelemetrySnapshot snap_{};
    MayoHalCallbacks      callbacks_{nullptr, nullptr, nullptr, nullptr};
};

/** Global singleton telemetry store */
inline MayoStateStore &mayoState() {
    static MayoStateStore instance;
    return instance;
}
