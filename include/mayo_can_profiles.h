#pragma once

/**
 * @file mayo_can_profiles.h
 * @brief Multi-profile CAN bus decoder & OBD-II Mode 01 poller for standard car
 *        enthusiast integration:
 *          - NATIVE_1M    : 1 Mbps ASCEND Sensor Hub / Active Bridge / S32K312 (0x610..0x618)
 *          - OBD2_500K    : 500 kbps ISO 15765-4 11-bit OBD-II (0x7DF TX -> 0x7E8..0x7EF RX)
 *          - HALTECH_V2   : 1 Mbps Haltech Elite / Nexus / Rebel CAN V2 (Big-Endian)
 *          - LINK_GENERIC : 1 Mbps Link G4X / G4+ Generic Dash (Little-Endian)
 */

#include <stdint.h>
#include <stdbool.h>
#include "mayo_can_1mbps.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// CAN PROFILE ENUMERATION & METADATA
// ============================================================================
typedef enum : uint8_t {
    MAYO_CAN_PROFILE_NATIVE_1M    = 0,
    MAYO_CAN_PROFILE_OBD2_500K    = 1,
    MAYO_CAN_PROFILE_HALTECH_V2   = 2,
    MAYO_CAN_PROFILE_LINK_GENERIC = 3,
    MAYO_CAN_PROFILE_COUNT        = 4
} MayoCanProfile;

#define MAYO_OBD2_TX_BROADCAST_ID       0x7DFU
#define MAYO_OBD2_RX_BASE_ID            0x7E8U
#define MAYO_OBD2_RX_MAX_ID             0x7EFU
#define MAYO_OBD2_RX_FILTER_MASK        0x7F8U

static inline uint32_t mayo_can_profile_baudrate(MayoCanProfile prof) {
    return (prof == MAYO_CAN_PROFILE_OBD2_500K) ? 500000UL : MAYO_CAN_BAUDRATE;
}

static inline const char *mayo_can_profile_name(MayoCanProfile prof) {
    switch (prof) {
        case MAYO_CAN_PROFILE_NATIVE_1M:    return "NATIVE_1M";
        case MAYO_CAN_PROFILE_OBD2_500K:    return "OBD2_500K";
        case MAYO_CAN_PROFILE_HALTECH_V2:   return "HALTECH_V2";
        case MAYO_CAN_PROFILE_LINK_GENERIC: return "LINK_GENERIC";
        default:                            return "UNKNOWN";
    }
}

#ifdef __cplusplus
} // extern "C"
#endif

// ============================================================================
// TELEMETRY AGGREGATE USED BY ALL CAN PROFILE DECODERS
// ============================================================================
typedef struct {
    mayo_can_boost_air_t   boost_air;
    mayo_can_egt_rpm_t     egt_rpm;
    mayo_can_vitals_t      vitals;
    mayo_can_fuel_t        fuel;
    mayo_can_injectables_t injectables;
    mayo_can_drivetrain_t  drivetrain;
    mayo_can_magride_t     magride;
    mayo_can_racemaster_t  racemaster;
    mayo_can_turbo_emp_t   turbo_emp;
} mayo_can_decoded_state_t;

// ============================================================================
// INLINE ENDIAN & UNIT HELPERS
// ============================================================================
static inline uint16_t mayo_rd_be_u16(const uint8_t *d) {
    return static_cast<uint16_t>((static_cast<uint16_t>(d[0]) << 8U) | static_cast<uint16_t>(d[1]));
}

static inline int16_t mayo_rd_be_i16(const uint8_t *d) {
    return static_cast<int16_t>(mayo_rd_be_u16(d));
}

static inline uint16_t mayo_rd_le_u16(const uint8_t *d) {
    return static_cast<uint16_t>(static_cast<uint16_t>(d[0]) | (static_cast<uint16_t>(d[1]) << 8U));
}

static inline int16_t mayo_rd_le_i16(const uint8_t *d) {
    return static_cast<int16_t>(mayo_rd_le_u16(d));
}

static inline int16_t mayo_c_to_f(int32_t temp_c) {
    int32_t f = (temp_c * 9 + (temp_c >= 0 ? 2 : -2)) / 5 + 32;
    if (f < -40) f = -40;
    if (f > 2200) f = 2200;
    return static_cast<int16_t>(f);
}

static inline uint16_t mayo_kelvin_x10_to_u16_f(uint16_t k_x10) {
    int32_t c_x10 = static_cast<int32_t>(k_x10) - 2731;
    int32_t f = (c_x10 * 9 + (c_x10 >= 0 ? 25 : -25)) / 50 + 32;
    if (f < 0) f = 0;
    if (f > 2500) f = 2500;
    return static_cast<uint16_t>(f);
}

static inline int16_t mayo_kelvin_x10_to_i16_f(uint16_t k_x10) {
    int32_t c_x10 = static_cast<int32_t>(k_x10) - 2731;
    int32_t f = (c_x10 * 9 + (c_x10 >= 0 ? 25 : -25)) / 50 + 32;
    if (f < -40) f = -40;
    if (f > 2200) f = 2200;
    return static_cast<int16_t>(f);
}

static inline uint16_t mayo_kpa_x10_abs_to_gauge_psi_x10(uint16_t abs_kpa_x10, uint16_t baro_kpa_x10) {
    uint16_t baro = (baro_kpa_x10 >= 400U && baro_kpa_x10 <= 1150U) ? baro_kpa_x10 : 1013U;
    if (abs_kpa_x10 <= baro) return 0U;
    uint32_t diff_kpa_x10 = static_cast<uint32_t>(abs_kpa_x10 - baro);
    return static_cast<uint16_t>((diff_kpa_x10 * 145UL + 500UL) / 1000UL);
}

static inline uint16_t mayo_kpa_to_psi_x10(uint16_t kpa) {
    return static_cast<uint16_t>((static_cast<uint32_t>(kpa) * 145UL + 50UL) / 100UL);
}

// ============================================================================
// OBD-II ISO 15765-4 MODE 01 POLLER & DECODER (500 kbps)
// ============================================================================
static inline uint8_t mayo_obd2_next_query_pid(uint8_t *cursor) {
    static const uint8_t kFastPids[4] = { 0x0C, 0x0B, 0x0D, 0x24 }; // RPM, MAP, Speed, Wideband
    static const uint8_t kSlowPids[8] = { 0x05, 0x0F, 0x5C, 0x33, 0x42, 0x0A, 0x44, 0x78 };

    uint8_t c = cursor ? *cursor : 0U;
    uint8_t slot = static_cast<uint8_t>(c % 20U);
    uint8_t pid;
    if ((slot % 5U) == 4U) {
        uint8_t slow_idx = static_cast<uint8_t>((c / 5U) % 8U);
        pid = kSlowPids[slow_idx];
    } else {
        uint8_t fast_idx = static_cast<uint8_t>((slot - (slot / 5U)) % 4U);
        pid = kFastPids[fast_idx];
    }
    if (cursor) {
        *cursor = static_cast<uint8_t>((c + 1U) % 40U);
    }
    return pid;
}

static inline uint32_t mayo_obd2_build_query_frame(uint8_t pid, uint8_t out_data[8]) {
    out_data[0] = 0x02U;
    out_data[1] = 0x01U;
    out_data[2] = pid;
    out_data[3] = 0xCCU;
    out_data[4] = 0xCCU;
    out_data[5] = 0xCCU;
    out_data[6] = 0xCCU;
    out_data[7] = 0xCCU;
    return MAYO_OBD2_TX_BROADCAST_ID;
}

static inline bool mayo_obd2_decode_response(uint32_t can_id,
                                             const uint8_t *data,
                                             uint8_t dlc,
                                             mayo_can_decoded_state_t *state) {
    if (!data || !state || dlc < 8U) return false;
    if (can_id < MAYO_OBD2_RX_BASE_ID || can_id > MAYO_OBD2_RX_MAX_ID) return false;

    const uint8_t pci_len = data[0];
    if (pci_len < 3U || pci_len > 7U) return false;
    if (data[1] != 0x41U) return false; // Mode 01 positive response only

    const uint8_t pid = data[2];
    const uint8_t a = data[3];
    const uint8_t b = data[4];
    const uint8_t c = data[5];

    switch (pid) {
        case 0x0CU: { // Engine RPM: ((A*256)+B)/4
            if (pci_len < 4U) return false;
            uint16_t raw = static_cast<uint16_t>((static_cast<uint16_t>(a) << 8U) | b);
            state->egt_rpm.rpm = static_cast<uint16_t>(raw / 4U);
            return true;
        }
        case 0x0BU: { // Intake Manifold Absolute Pressure (kPa) -> gauge boost PSI x10
            uint16_t map_kpa_x10 = static_cast<uint16_t>(a) * 10U;
            state->boost_air.boost_total_x10 = mayo_kpa_x10_abs_to_gauge_psi_x10(
                map_kpa_x10, state->boost_air.baro_kpa_x10
            );
            return true;
        }
        case 0x33U: { // Absolute Barometric Pressure (kPa)
            state->boost_air.baro_kpa_x10 = static_cast<uint16_t>(a) * 10U;
            if (a <= 101U) {
                uint32_t alt = static_cast<uint32_t>(101U - a) * 280UL;
                state->turbo_emp.altitude_ft = (alt > 14500UL) ? 14500U : static_cast<uint16_t>(alt);
            } else {
                state->turbo_emp.altitude_ft = 0U;
            }
            return true;
        }
        case 0x05U: { // Engine Coolant Temp (degC = A - 40)
            state->vitals.coolant_f = mayo_c_to_f(static_cast<int32_t>(a) - 40);
            return true;
        }
        case 0x0FU: { // Intake Air Temp (degC = A - 40) -> degF x10
            int32_t iat_c = static_cast<int32_t>(a) - 40;
            state->boost_air.iat_f_x10 = static_cast<int16_t>(iat_c * 18 + 320);
            return true;
        }
        case 0x5CU: { // Engine Oil Temp (degC = A - 40)
            state->vitals.oil_temp_f = mayo_c_to_f(static_cast<int32_t>(a) - 40);
            return true;
        }
        case 0x0DU: { // Vehicle Speed (km/h) -> MPH x10
            state->drivetrain.speed_mph_x10 = static_cast<uint16_t>((static_cast<uint32_t>(a) * 621UL + 50UL) / 100UL);
            return true;
        }
        case 0x24U: { // O2 Sensor 1 Equivalence Ratio (lambda = ((A*256)+B)*2 / 65536)
            if (pci_len < 4U) return false;
            uint32_t raw = (static_cast<uint32_t>(a) << 8U) | b;
            state->fuel.lambda_x1000 = static_cast<uint16_t>((raw * 2000UL + 32768UL) / 65536UL);
            return true;
        }
        case 0x44U: { // Commanded Equivalence Ratio (lambda = ((A*256)+B) / 32768)
            if (pci_len < 4U) return false;
            uint32_t raw = (static_cast<uint32_t>(a) << 8U) | b;
            state->fuel.lambda_x1000 = static_cast<uint16_t>((raw * 1000UL + 16384UL) / 32768UL);
            return true;
        }
        case 0x42U: { // Control Module Voltage (mV = (A*256)+B)
            if (pci_len < 4U) return false;
            state->vitals.batt_mv = static_cast<uint16_t>((static_cast<uint16_t>(a) << 8U) | b);
            return true;
        }
        case 0x0AU: { // Fuel Pressure (gauge kPa = A * 3)
            uint16_t psi_x10 = mayo_kpa_to_psi_x10(static_cast<uint16_t>(a) * 3U);
            state->fuel.lift_psi_x10 = psi_x10;
            state->fuel.tandem_psi_x10 = psi_x10;
            return true;
        }
        case 0x78U: { // Exhaust Gas Temperature Bank 1: (((B*256)+C)*0.1 - 40) degC
            if (pci_len < 5U) return false;
            int32_t raw_c_x10 = static_cast<int32_t>((static_cast<uint16_t>(b) << 8U) | c) - 400;
            int32_t egt_f = (raw_c_x10 * 9 + (raw_c_x10 >= 0 ? 25 : -25)) / 50 + 32;
            if (egt_f < 0) egt_f = 0;
            if (egt_f > 2400) egt_f = 2400;
            state->egt_rpm.egt_hp_f = static_cast<uint16_t>(egt_f);
            return true;
        }
        default:
            return false;
    }
}

// ============================================================================
// HALTECH CAN V2 DECODER (1 Mbps, Big-Endian)
// ============================================================================
static inline bool mayo_haltech_decode_frame(uint32_t can_id,
                                             const uint8_t *data,
                                             uint8_t dlc,
                                             mayo_can_decoded_state_t *state) {
    if (!data || !state || dlc < 8U) return false;

    switch (can_id) {
        case 0x360U: { // RPM (u16), MAP 0.1 kPa abs (u16), TPS 0.1% (u16)
            state->egt_rpm.rpm = mayo_rd_be_u16(&data[0]);
            uint16_t map_kpa_x10 = mayo_rd_be_u16(&data[2]);
            state->boost_air.boost_total_x10 = mayo_kpa_x10_abs_to_gauge_psi_x10(
                map_kpa_x10, state->boost_air.baro_kpa_x10
            );
            return true;
        }
        case 0x361U: { // Fuel Press 0.1 kPa abs (u16), Oil Press 0.1 kPa abs (u16)
            uint16_t fuel_kpa_x10 = mayo_rd_be_u16(&data[0]);
            uint16_t oil_kpa_x10  = mayo_rd_be_u16(&data[2]);
            state->fuel.tandem_psi_x10 = mayo_kpa_x10_abs_to_gauge_psi_x10(fuel_kpa_x10, 1013U);
            state->vitals.oil_psi_x10  = mayo_kpa_x10_abs_to_gauge_psi_x10(oil_kpa_x10, 1013U);
            return true;
        }
        case 0x368U: { // Wideband Sensor 1..4 in 0.001 Lambda
            state->fuel.lambda_x1000 = mayo_rd_be_u16(&data[0]);
            return true;
        }
        case 0x370U: { // Vehicle Speed 0.1 km/h (u16), Gear (i16 @ bytes 6..7)
            uint16_t kmh_x10 = mayo_rd_be_u16(&data[0]);
            state->drivetrain.speed_mph_x10 = static_cast<uint16_t>((static_cast<uint32_t>(kmh_x10) * 621UL + 500UL) / 1000UL);
            int16_t g = mayo_rd_be_i16(&data[6]);
            if (g < 0) state->drivetrain.gear = MAYO_GEAR_REVERSE;
            else if (g == 0) state->drivetrain.gear = MAYO_GEAR_NEUTRAL;
            else if (g <= 6) state->drivetrain.gear = static_cast<uint8_t>(g);
            return true;
        }
        case 0x372U: { // Battery 0.1 V (u16), Baro 0.1 kPa (u16 @ bytes 6..7)
            state->vitals.batt_mv = static_cast<uint16_t>(mayo_rd_be_u16(&data[0]) * 100U);
            state->boost_air.baro_kpa_x10 = mayo_rd_be_u16(&data[6]);
            return true;
        }
        case 0x373U: { // EGT 1 & EGT 2 in 0.1 Kelvin
            state->egt_rpm.egt_hp_f = mayo_kelvin_x10_to_u16_f(mayo_rd_be_u16(&data[0]));
            state->egt_rpm.egt_lp_f = mayo_kelvin_x10_to_u16_f(mayo_rd_be_u16(&data[2]));
            return true;
        }
        case 0x3E0U: { // Coolant, Air, Fuel, Oil Temp in 0.1 Kelvin
            state->vitals.coolant_f    = mayo_kelvin_x10_to_i16_f(mayo_rd_be_u16(&data[0]));
            int16_t iat_f              = mayo_kelvin_x10_to_i16_f(mayo_rd_be_u16(&data[2]));
            state->boost_air.iat_f_x10 = static_cast<int16_t>(iat_f * 10);
            state->fuel.fuel_temp_f    = mayo_kelvin_x10_to_i16_f(mayo_rd_be_u16(&data[4]));
            state->vitals.oil_temp_f   = mayo_kelvin_x10_to_i16_f(mayo_rd_be_u16(&data[6]));
            return true;
        }
        default:
            return false;
    }
}

// ============================================================================
// LINK G4X / G4+ GENERIC DASH DECODER (1 Mbps, Little-Endian)
// ============================================================================
static inline bool mayo_link_decode_frame(uint32_t can_id,
                                          const uint8_t *data,
                                          uint8_t dlc,
                                          mayo_can_decoded_state_t *state) {
    if (!data || !state || dlc < 8U) return false;

    switch (can_id) {
        case 0x5F0U: { // RPM (u16), MAP kPa abs (u16), MGP gauge kPa (i16), TPS 0.1% (u16)
            state->egt_rpm.rpm = mayo_rd_le_u16(&data[0]);
            uint16_t map_kpa = mayo_rd_le_u16(&data[2]);
            int16_t  mgp_kpa = mayo_rd_le_i16(&data[4]);
            if (mgp_kpa > 0) {
                state->boost_air.boost_total_x10 = mayo_kpa_to_psi_x10(static_cast<uint16_t>(mgp_kpa));
            } else {
                state->boost_air.boost_total_x10 = mayo_kpa_x10_abs_to_gauge_psi_x10(
                    static_cast<uint16_t>(map_kpa * 10U), state->boost_air.baro_kpa_x10
                );
            }
            return true;
        }
        case 0x5F1U: { // ECT degC (i16), IAT degC (i16), Batt 0.01V (u16), Baro kPa (u16)
            state->vitals.coolant_f        = mayo_c_to_f(mayo_rd_le_i16(&data[0]));
            state->boost_air.iat_f_x10     = static_cast<int16_t>(mayo_rd_le_i16(&data[2]) * 18 + 320);
            state->vitals.batt_mv          = static_cast<uint16_t>(mayo_rd_le_u16(&data[4]) * 10U);
            uint16_t baro_kpa              = mayo_rd_le_u16(&data[6]);
            if (baro_kpa >= 40U && baro_kpa <= 120U) {
                state->boost_air.baro_kpa_x10 = static_cast<uint16_t>(baro_kpa * 10U);
            }
            return true;
        }
        case 0x5F2U: { // Oil Press gauge kPa (u16), Oil Temp degC (i16), Fuel Press kPa (u16), Lambda 0.001 (u16)
            state->vitals.oil_psi_x10  = mayo_kpa_to_psi_x10(mayo_rd_le_u16(&data[0]));
            state->vitals.oil_temp_f   = mayo_c_to_f(mayo_rd_le_i16(&data[2]));
            state->fuel.tandem_psi_x10 = mayo_kpa_to_psi_x10(mayo_rd_le_u16(&data[4]));
            state->fuel.lambda_x1000   = mayo_rd_le_u16(&data[6]);
            return true;
        }
        case 0x5F3U: { // Wheel Speed 0.1 km/h (u16), Gear (i16), EGT1 degC (u16), EGT2 degC (u16)
            uint16_t kmh_x10 = mayo_rd_le_u16(&data[0]);
            state->drivetrain.speed_mph_x10 = static_cast<uint16_t>((static_cast<uint32_t>(kmh_x10) * 621UL + 500UL) / 1000UL);
            int16_t g = mayo_rd_le_i16(&data[2]);
            if (g < 0) state->drivetrain.gear = MAYO_GEAR_REVERSE;
            else if (g == 0) state->drivetrain.gear = MAYO_GEAR_NEUTRAL;
            else if (g <= 6) state->drivetrain.gear = static_cast<uint8_t>(g);
            uint16_t egt1_c = mayo_rd_le_u16(&data[4]);
            uint16_t egt2_c = mayo_rd_le_u16(&data[6]);
            if (egt1_c > 0U) state->egt_rpm.egt_hp_f = static_cast<uint16_t>(mayo_c_to_f(egt1_c));
            if (egt2_c > 0U) state->egt_rpm.egt_lp_f = static_cast<uint16_t>(mayo_c_to_f(egt2_c));
            return true;
        }
        default:
            return false;
    }
}
