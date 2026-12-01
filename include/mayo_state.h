#pragma once

/**
 * @file mayo_state.h
 * @brief Thread-safe telemetry store, peak-hold tracker, momentary anomaly logger,
 *        safety alarm evaluator, and UI command dispatch for all 12 pods.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <mutex>
#include "mayo_can_1mbps.h"
#include "mayo_can_profiles.h"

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
// SNAPSHOT TELEMETRY + PEAK-HOLD + MOMENTARY ANOMALY LOGGING + POD SETTINGS
// ============================================================================
struct MayoTelemetrySnapshot {
    // Live CAN frames (0x610 .. 0x618)
    mayo_can_boost_air_t   boost_air;
    mayo_can_egt_rpm_t     egt_rpm;
    mayo_can_vitals_t      vitals;
    mayo_can_fuel_t        fuel;
    mayo_can_injectables_t injectables;
    mayo_can_drivetrain_t  drivetrain;
    mayo_can_magride_t     magride;
    mayo_can_racemaster_t  racemaster;
    mayo_can_turbo_emp_t   turbo_emp;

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
    uint16_t peak_propane_psi;
    uint16_t peak_nitrous_psi;
    uint16_t peak_emp_psi_x10;
    int16_t  peak_trans_01e_f;
    int16_t  peak_rear_diff_f;
    uint16_t peak_speed_mph_x10;
    uint16_t peak_total_g_x100;
    uint8_t  peak_grip_pct;

    // Momentary Individual Anomaly Logger state
    bool     anomaly_moment_held;      // True while driver holds any momentary anomaly button
    uint8_t  anomaly_active_subsys;    // 0..11 subsystem currently being flagged
    uint32_t anomaly_press_start_ms;   // Monotonic start timestamp of current momentary press
    uint16_t anomaly_total_count;      // Total anomalies logged this session
    uint8_t  last_anomaly_subsys;      // Most recently logged subsystem
    uint16_t last_anomaly_dur_ms;      // Duration (ms) of most recent momentary press
    uint32_t last_anomaly_release_ms;  // Timestamp for brief "LOGGED!" confirmation flash

    // Bus diagnostics & timestamps
    uint32_t last_rx_ms;
    uint32_t rx_frame_count;
    uint32_t tx_frame_count;
    bool     has_received_any;
    bool     can_bus_off;

    // Persistent Pod Configuration
    uint8_t        pod_role;       // 0..11 (sets boot default tile + CAN TX 0x620+role)
    uint8_t        brightness_pct; // 20..100 %
    MayoThemePref  theme_pref;
    MayoCanProfile can_profile;    // 0=Native 1M, 1=OBD2 500k, 2=Haltech V2, 3=Link Generic

    // Evaluated runtime flags
    bool          night_mode_active;
    MayoAlarmCode active_alarm;
};

// ============================================================================
// UI -> HAL CALLBACKS
// ============================================================================
struct MayoHalCallbacks {
    void (*on_tx_cmd)(mayo_pod_cmd_type_t cmd_type, uint16_t cmd_val) = nullptr;
    void (*on_save_pod_role)(uint8_t new_role)                         = nullptr;
    void (*on_set_brightness)(uint8_t pct)                             = nullptr;
    void (*on_save_theme_pref)(MayoThemePref pref)                     = nullptr;
    void (*on_save_can_profile)(uint8_t new_profile)                   = nullptr;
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

        snap_.boost_air.baro_kpa_x10   = 715;   // 71.5 kPa (Pikes Peak Start Line 9,390 ft)
        snap_.boost_air.iat_f_x10      = 680;
        snap_.egt_rpm.egt_hp_f         = 310;
        snap_.egt_rpm.egt_lp_f         = 265;
        snap_.egt_rpm.interstage_f     = 92;
        snap_.vitals.oil_temp_f        = 175;
        snap_.vitals.coolant_f         = 182;
        snap_.vitals.batt_mv           = 13850;
        snap_.fuel.lambda_x1000        = 1350;
        snap_.fuel.lift_psi_x10        = 85;
        snap_.fuel.fuel_temp_f         = 74;
        snap_.injectables.wmi_tank_pct = 94;
        snap_.injectables.propane_psi  = 185;
        snap_.injectables.nitrous_psi  = 960;
        snap_.turbo_emp.emp_psi_x10    = 18;
        snap_.turbo_emp.altitude_ft    = 9390;
        snap_.turbo_emp.bottle_temp_f  = 86;
        snap_.drivetrain.trans_01e_f   = 148;
        snap_.drivetrain.rear_diff_f   = 134;
        snap_.drivetrain.gear          = MAYO_GEAR_NEUTRAL;
        for (int i = 0; i < 4; ++i) {
            snap_.magride.coil_20ma[i] = 14;
            snap_.magride.ride_mm[i]   = 0;
        }
        snap_.racemaster.susp_ai_mode  = MAYO_SUSP_MODE_STREET;

        snap_.pod_role       = 0;
        snap_.brightness_pct = 92;
        snap_.theme_pref     = MAYO_THEME_AUTO_CAN;
        snap_.can_profile    = MAYO_CAN_PROFILE_NATIVE_1M;
        resetPeaksUnlocked();
    }

    void setCallbacks(const MayoHalCallbacks &cb) {
        callbacks_ = cb;
    }

    /** Ingest any 8-byte CAN frame across Native 1M, OBD-II 500k, Haltech V2, or Link Generic */
    void ingestCanFrame(uint32_t can_id, const uint8_t *data, uint8_t dlc, uint32_t now_ms) {
        if (!data || dlc < 8) return;

        std::lock_guard<std::mutex> lock(mutex_);
        bool matched = false;

        if (can_id >= MAYO_CAN_RX_BASE_ID && can_id <= MAYO_CAN_RX_MAX_ID) {
            switch (can_id) {
                case MAYO_CAN_ID_BOOST_AIR:   memcpy(&snap_.boost_air, data, 8);   matched = true; break;
                case MAYO_CAN_ID_EGT_RPM:     memcpy(&snap_.egt_rpm, data, 8);     matched = true; break;
                case MAYO_CAN_ID_VITALS:      memcpy(&snap_.vitals, data, 8);      matched = true; break;
                case MAYO_CAN_ID_FUEL:        memcpy(&snap_.fuel, data, 8);        matched = true; break;
                case MAYO_CAN_ID_INJECTABLES: memcpy(&snap_.injectables, data, 8); matched = true; break;
                case MAYO_CAN_ID_DRIVETRAIN:  memcpy(&snap_.drivetrain, data, 8);  matched = true; break;
                case MAYO_CAN_ID_MAGRIDE:     memcpy(&snap_.magride, data, 8);     matched = true; break;
                case MAYO_CAN_ID_RACE_MASTER: memcpy(&snap_.racemaster, data, 8);  matched = true; break;
                case MAYO_CAN_ID_TURBO_EMP:   memcpy(&snap_.turbo_emp, data, 8);   matched = true; break;
                default: break;
            }
        } else if (snap_.can_profile == MAYO_CAN_PROFILE_OBD2_500K ||
                   (can_id >= MAYO_OBD2_RX_BASE_ID && can_id <= MAYO_OBD2_RX_MAX_ID)) {
            mayo_can_decoded_state_t tmp = exportDecodedStateUnlocked();
            if (mayo_obd2_decode_response(can_id, data, dlc, &tmp)) {
                importDecodedStateUnlocked(tmp);
                matched = true;
            }
        } else if (snap_.can_profile == MAYO_CAN_PROFILE_HALTECH_V2) {
            mayo_can_decoded_state_t tmp = exportDecodedStateUnlocked();
            if (mayo_haltech_decode_frame(can_id, data, dlc, &tmp)) {
                importDecodedStateUnlocked(tmp);
                matched = true;
            }
        } else if (snap_.can_profile == MAYO_CAN_PROFILE_LINK_GENERIC) {
            mayo_can_decoded_state_t tmp = exportDecodedStateUnlocked();
            if (mayo_link_decode_frame(can_id, data, dlc, &tmp)) {
                importDecodedStateUnlocked(tmp);
                matched = true;
            }
        }

        if (!matched) return;

        snap_.last_rx_ms       = now_ms;
        snap_.has_received_any = true;
        snap_.can_bus_off      = false;
        snap_.rx_frame_count++;
        updatePeaksUnlocked();
    }

    /** Momentary Anomaly Button PRESSED: emits immediate rising-edge CAN tag (dur=0) */
    void beginAnomalyMoment(uint8_t subsys, uint32_t now_ms) {
        uint8_t clamped_sub = static_cast<uint8_t>(subsys % MAYO_POD_COUNT);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (snap_.anomaly_moment_held && snap_.anomaly_active_subsys == clamped_sub) {
                return;
            }
            snap_.anomaly_moment_held    = true;
            snap_.anomaly_active_subsys  = clamped_sub;
            snap_.anomaly_press_start_ms = now_ms;
        }
        if (callbacks_.on_tx_cmd) {
            uint16_t val = static_cast<uint16_t>(clamped_sub) << 8; // low byte 0x00 = rising edge
            callbacks_.on_tx_cmd(MAYO_CMD_ANOMALY_MOMENT, val);
        }
    }

    /** Momentary Anomaly Button RELEASED: emits falling-edge CAN tag with exact hold duration */
    void endAnomalyMoment(uint32_t now_ms) {
        uint8_t  subsys = 0;
        uint16_t dur_ms = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!snap_.anomaly_moment_held) {
                return;
            }
            subsys = snap_.anomaly_active_subsys;
            uint32_t raw_dur = (now_ms >= snap_.anomaly_press_start_ms)
                                   ? (now_ms - snap_.anomaly_press_start_ms) : 50U;
            if (raw_dur < 50U)    raw_dur = 50U;
            if (raw_dur > 12750U) raw_dur = 12750U;
            dur_ms = static_cast<uint16_t>(raw_dur);

            snap_.anomaly_moment_held     = false;
            snap_.anomaly_total_count++;
            snap_.last_anomaly_subsys     = subsys;
            snap_.last_anomaly_dur_ms     = dur_ms;
            snap_.last_anomaly_release_ms = now_ms;
        }
        if (callbacks_.on_tx_cmd) {
            uint8_t dur_50ms = static_cast<uint8_t>((dur_ms + 25U) / 50U);
            if (dur_50ms == 0) dur_50ms = 1;
            uint16_t val = (static_cast<uint16_t>(subsys) << 8) | dur_50ms;
            callbacks_.on_tx_cmd(MAYO_CMD_ANOMALY_MOMENT, val);
        }
    }

    MayoTelemetrySnapshot snapshot(uint32_t now_ms) {
        std::lock_guard<std::mutex> lock(mutex_);

        if (snap_.theme_pref == MAYO_THEME_VW_B55_NIGHT) {
            snap_.night_mode_active = true;
        } else if (snap_.theme_pref == MAYO_THEME_DAYLIGHT_RACE) {
            snap_.night_mode_active = false;
        } else {
            snap_.night_mode_active = (snap_.racemaster.sys_flags & MAYO_SYS_FLAG_HEADLIGHTS) != 0;
        }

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

    void setCanProfile(MayoCanProfile prof, bool persist = true) {
        MayoCanProfile clamped = (prof < MAYO_CAN_PROFILE_COUNT) ? prof : MAYO_CAN_PROFILE_NATIVE_1M;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.can_profile = clamped;
        }
        if (persist && callbacks_.on_save_can_profile) {
            callbacks_.on_save_can_profile(static_cast<uint8_t>(clamped));
        }
    }

    MayoCanProfile getCanProfile() {
        std::lock_guard<std::mutex> lock(mutex_);
        return snap_.can_profile;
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
            case MAYO_ALARM_LOW_OIL_PSI: return "LOW OIL";
            case MAYO_ALARM_WMI_FAULT:   return "WMI FAULT";
            case MAYO_ALARM_GLOBAL_CRIT: return "CRIT ALARM";
            default:                     return "";
        }
    }

    static uint8_t computeGripPct(int16_t lat_g_x100, int16_t lon_g_x100, uint8_t wheel_slip_pct) {
        int32_t lat = lat_g_x100;
        int32_t lon = lon_g_x100;
        uint32_t g_comb = isqrt32(static_cast<uint32_t>(lat * lat + lon * lon));
        // 1.50G (150) = 100% combined tire envelope + 2% per 1% wheel slip
        uint32_t pct = (g_comb * 100U + 75U) / 150U + static_cast<uint32_t>(wheel_slip_pct) * 2U;
        return (pct > 100U) ? 100U : static_cast<uint8_t>(pct);
    }

    static const char *subsysShortName(uint8_t subsys) {
        static const char *kNames[MAYO_POD_COUNT] = {
            "BOOST", "EGT", "OIL/CLT", "FUEL",
            "WMI", "PROPANE", "NITROUS", "EMP/DP",
            "01E/AWD", "MAGRIDE", "GRIP/RL", "KNOCK"
        };
        return kNames[subsys % MAYO_POD_COUNT];
    }

private:
    mayo_can_decoded_state_t exportDecodedStateUnlocked() const {
        mayo_can_decoded_state_t s{};
        s.boost_air   = snap_.boost_air;
        s.egt_rpm     = snap_.egt_rpm;
        s.vitals      = snap_.vitals;
        s.fuel        = snap_.fuel;
        s.injectables = snap_.injectables;
        s.drivetrain  = snap_.drivetrain;
        s.magride     = snap_.magride;
        s.racemaster  = snap_.racemaster;
        s.turbo_emp   = snap_.turbo_emp;
        return s;
    }

    void importDecodedStateUnlocked(const mayo_can_decoded_state_t &s) {
        snap_.boost_air   = s.boost_air;
        snap_.egt_rpm     = s.egt_rpm;
        snap_.vitals      = s.vitals;
        snap_.fuel        = s.fuel;
        snap_.injectables = s.injectables;
        snap_.drivetrain  = s.drivetrain;
        snap_.magride     = s.magride;
        snap_.racemaster  = s.racemaster;
        snap_.turbo_emp   = s.turbo_emp;
    }

    void updatePeaksUnlocked() {
        if (snap_.boost_air.boost_total_x10 > snap_.peak_boost_total_x10)
            snap_.peak_boost_total_x10 = snap_.boost_air.boost_total_x10;
        if (snap_.boost_air.boost_lp_x10 > snap_.peak_boost_lp_x10)
            snap_.peak_boost_lp_x10 = snap_.boost_air.boost_lp_x10;
        if (snap_.egt_rpm.egt_hp_f > snap_.peak_egt_hp_f)
            snap_.peak_egt_hp_f = snap_.egt_rpm.egt_hp_f;
        if (snap_.egt_rpm.egt_lp_f > snap_.peak_egt_lp_f)
            snap_.peak_egt_lp_f = snap_.egt_rpm.egt_lp_f;
        if (snap_.egt_rpm.rpm > snap_.peak_rpm)
            snap_.peak_rpm = snap_.egt_rpm.rpm;
        if (snap_.vitals.oil_psi_x10 > snap_.peak_oil_psi_x10)
            snap_.peak_oil_psi_x10 = snap_.vitals.oil_psi_x10;
        if (snap_.vitals.oil_temp_f > snap_.peak_oil_temp_f)
            snap_.peak_oil_temp_f = snap_.vitals.oil_temp_f;
        if (snap_.fuel.tandem_psi_x10 > snap_.peak_tandem_psi_x10)
            snap_.peak_tandem_psi_x10 = snap_.fuel.tandem_psi_x10;
        if (snap_.injectables.wmi_flow_cc_min > snap_.peak_wmi_flow_cc)
            snap_.peak_wmi_flow_cc = snap_.injectables.wmi_flow_cc_min;
        if (snap_.injectables.propane_psi > snap_.peak_propane_psi)
            snap_.peak_propane_psi = snap_.injectables.propane_psi;
        if (snap_.injectables.nitrous_psi > snap_.peak_nitrous_psi)
            snap_.peak_nitrous_psi = snap_.injectables.nitrous_psi;
        if (snap_.turbo_emp.emp_psi_x10 > snap_.peak_emp_psi_x10)
            snap_.peak_emp_psi_x10 = snap_.turbo_emp.emp_psi_x10;
        if (snap_.drivetrain.trans_01e_f > snap_.peak_trans_01e_f)
            snap_.peak_trans_01e_f = snap_.drivetrain.trans_01e_f;
        if (snap_.drivetrain.rear_diff_f > snap_.peak_rear_diff_f)
            snap_.peak_rear_diff_f = snap_.drivetrain.rear_diff_f;
        if (snap_.drivetrain.speed_mph_x10 > snap_.peak_speed_mph_x10)
            snap_.peak_speed_mph_x10 = snap_.drivetrain.speed_mph_x10;

        int32_t lat = snap_.racemaster.lat_g_x100;
        int32_t lon = snap_.racemaster.lon_g_x100;
        uint32_t g_comb = isqrt32(static_cast<uint32_t>(lat * lat + lon * lon));
        if (g_comb > snap_.peak_total_g_x100)
            snap_.peak_total_g_x100 = static_cast<uint16_t>(g_comb);
        uint8_t grip = computeGripPct(snap_.racemaster.lat_g_x100,
                                      snap_.racemaster.lon_g_x100,
                                      snap_.drivetrain.wheel_slip_pct);
        if (grip > snap_.peak_grip_pct)
            snap_.peak_grip_pct = grip;
    }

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
        snap_.peak_propane_psi     = snap_.injectables.propane_psi;
        snap_.peak_nitrous_psi     = snap_.injectables.nitrous_psi;
        snap_.peak_emp_psi_x10     = snap_.turbo_emp.emp_psi_x10;
        snap_.peak_trans_01e_f     = snap_.drivetrain.trans_01e_f;
        snap_.peak_rear_diff_f     = snap_.drivetrain.rear_diff_f;
        snap_.peak_speed_mph_x10   = snap_.drivetrain.speed_mph_x10;
        snap_.peak_total_g_x100    = 0;
        snap_.peak_grip_pct        = 0;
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
    MayoHalCallbacks      callbacks_{};
};

inline MayoStateStore &mayoState() {
    static MayoStateStore instance;
    return instance;
}
