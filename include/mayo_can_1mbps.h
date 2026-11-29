#pragma once

/**
 * @file mayo_can_1mbps.h
 * @brief Shared 1 Mbps Classical CAN (TWAI / FlexCAN2) binary wire protocol
 *        between NXP S32K312 safety gateway (50 Hz TX) and the 12 DFR1221 ESP32-S3 pods.
 *
 * Byte Order: Little-Endian (native ARM Cortex-M7 S32K312 & Xtensa LX7 ESP32-S3 & ARM64 macOS)
 * Alignment : Strictly packed 1-byte aligned, 8 bytes per CAN 2.0A standard frame.
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// CAN ARBITRATION IDs (11-bit Standard IDs, 1 Mbps)
// ============================================================================
#define MAYO_CAN_BAUDRATE               1000000UL
#define MAYO_CAN_RX_BASE_ID             0x610U
#define MAYO_CAN_RX_MAX_ID              0x618U
#define MAYO_CAN_RX_FILTER_MASK         0x7F0U   // Hardware SJA1000 filter matches 0x610 .. 0x61F

#define MAYO_CAN_ID_BOOST_AIR           0x610U   // Compound Boost, Baro, IAT
#define MAYO_CAN_ID_EGT_RPM             0x611U   // HP/LP Pre-Turbo EGT, Interstage, RPM
#define MAYO_CAN_ID_VITALS              0x612U   // Oil PSI, Oil Temp, Coolant, Battery
#define MAYO_CAN_ID_FUEL                0x613U   // Wideband Lambda, Tandem/Lift PSI, Fuel Temp
#define MAYO_CAN_ID_INJECTABLES         0x614U   // WMI Flow/Duty/Tank, Propane PSI, Nitrous PSI
#define MAYO_CAN_ID_DRIVETRAIN          0x615U   // 01E Trans, Rear Diff, MPH, Gear, Slip
#define MAYO_CAN_ID_MAGRIDE             0x616U   // Audi R8 4-Corner Damper mA & Ride Height
#define MAYO_CAN_ID_RACE_MASTER         0x617U   // G-Forces, Sector Delta, AI Mode, Sys Flags
#define MAYO_CAN_ID_TURBO_EMP           0x618U   // Exhaust Backpressure (EMP), Prop/N2O Duty, Altitude

#define MAYO_CAN_TX_BASE_ID             0x620U   // Pod TX ID = 0x620 + pod_role (0x620 .. 0x62B)
#define MAYO_POD_COUNT                  12U

// ============================================================================
// ENUMERATIONS & BITFLAGS
// ============================================================================

// 0x615 gear encoding
typedef enum : uint8_t {
    MAYO_GEAR_NEUTRAL = 0,
    MAYO_GEAR_1       = 1,
    MAYO_GEAR_2       = 2,
    MAYO_GEAR_3       = 3,
    MAYO_GEAR_4       = 4,
    MAYO_GEAR_5       = 5,
    MAYO_GEAR_6       = 6,
    MAYO_GEAR_REVERSE = 7
} mayo_gear_t;

// 0x617 susp_ai_mode encoding
typedef enum : uint8_t {
    MAYO_SUSP_MODE_STREET  = 0,
    MAYO_SUSP_MODE_ATTACK  = 1,
    MAYO_SUSP_MODE_ORIN_RL = 2,
    MAYO_SUSP_MODE_COUNT   = 3
} mayo_susp_mode_t;

// 0x617 sys_flags bitmask
#define MAYO_SYS_FLAG_HEADLIGHTS        (1U << 0) // Bit0: VW B5.5 Headlight/Illum active
#define MAYO_SYS_FLAG_N2O_ARMED         (1U << 1) // Bit1: Nitrous solenoid stage armed
#define MAYO_SYS_FLAG_WMI_FAULT         (1U << 2) // Bit2: Water-Meth flow/level fault
#define MAYO_SYS_FLAG_CRIT_ALARM        (1U << 3) // Bit3: S32K312 Global Critical Alarm
#define MAYO_SYS_FLAG_PROP_ACTIVE       (1U << 4) // Bit4: Propane vapor stage active

// 0x620+role TX command types
typedef enum : uint8_t {
    MAYO_CMD_NONE            = 0,
    MAYO_CMD_STEP_MAGRIDE    = 1, // Step Mag-Ride Mode (STREET -> ATTACK -> ORIN-RL)
    MAYO_CMD_DROP_LOG_MARKER = 2, // Drop Jetson Orin Telemetry Log Marker
    MAYO_CMD_ACK_MUTE_PEAK   = 3, // Acknowledge / Mute Local Peak & Reset Hold
    MAYO_CMD_ANOMALY_MOMENT  = 4  // Momentary Individual Anomaly Tag (cmd_val = (subsys<<8)|dur_50ms, 0=press)
} mayo_pod_cmd_type_t;

// Subsystem codes tagged by Momentary Anomaly Buttons (0..11 match Pod IDs + specific categories)
typedef enum : uint8_t {
    MAYO_ANOM_BOOST_SURGE   = 0,  // Pod 0: Boost / VNT / Wastegate anomaly
    MAYO_ANOM_EGT_SPIKE     = 1,  // Pod 1: HP/LP EGT thermal anomaly
    MAYO_ANOM_OIL_COOLANT   = 2,  // Pod 2: Engine vitals / pressure dip
    MAYO_ANOM_FUEL_LAMBDA   = 3,  // Pod 3: PD Injector / Tandem / AFR hiccup
    MAYO_ANOM_WMI_FLOW      = 4,  // Pod 4: Water-Methanol flow dip / quench issue
    MAYO_ANOM_PROPANE       = 5,  // Pod 5: Propane rail / regulator anomaly
    MAYO_ANOM_NITROUS       = 6,  // Pod 6: Nitrous bottle / solenoid hit anomaly
    MAYO_ANOM_EMP_TURBO     = 7,  // Pod 7: Exhaust backpressure / compound staging
    MAYO_ANOM_DRIVETRAIN    = 8,  // Pod 8: 01E syncro / clutch / Torsen slip
    MAYO_ANOM_MAGRIDE_SUSP  = 9,  // Pod 9: Damper / bottoming / handling anomaly
    MAYO_ANOM_RACE_SECTOR   = 10, // Pod 10: Track surface / GPS / grip anomaly
    MAYO_ANOM_GENERAL_KNOCK = 11  // Pod 11: Combustion knock / harsh NVH event
} mayo_anomaly_subsys_t;

// ============================================================================
// PACKED 8-BYTE WIRE FRAMES
// ============================================================================
#pragma pack(push, 1)

/** 0x610 — Boost & Air (50 Hz) */
typedef struct {
    uint16_t boost_total_x10;   // 0..700  -> 0.0 - 70.0 PSI (Compound Total Manifold)
    uint16_t boost_lp_x10;      // 0..450  -> 0.0 - 45.0 PSI (BorgWarner S257SX-E LP Stage)
    uint16_t baro_kpa_x10;      // 500..1050 -> 50.0 - 105.0 kPa (Pikes Peak altitude baro)
    int16_t  iat_f_x10;         // -400..3000 -> -40.0 - 300.0 degF
} mayo_can_boost_air_t;

/** 0x611 — Dual EGT & RPM (50 Hz) */
typedef struct {
    uint16_t egt_hp_f;          // 200..1800 degF (GTB2056VK HP Pre-Turbo)
    uint16_t egt_lp_f;          // 200..1800 degF (S257SX-E LP Pre-Turbo)
    int16_t  interstage_f;      // -40..600  degF (Interstage Charge Air Temp)
    uint16_t rpm;               // 0..6000 RPM (1.9L PD TDI Race Head)
} mayo_can_egt_rpm_t;

/** 0x612 — Engine Vitals (50 Hz) */
typedef struct {
    uint16_t oil_psi_x10;       // 0..1200 -> 0.0 - 120.0 PSI
    int16_t  oil_temp_f;        // -40..340 degF
    int16_t  coolant_f;         // -40..280 degF
    uint16_t batt_mv;           // 8000..16500 mV
} mayo_can_vitals_t;

/** 0x613 — Fuel & Wideband (50 Hz) */
typedef struct {
    uint16_t lambda_x1000;      // 650..1600 -> 0.650 - 1.600 Lambda
    uint16_t tandem_psi_x10;    // 0..1500 -> 0.0 - 150.0 PSI (PD Tandem Pump)
    uint16_t lift_psi_x10;      // 0..300  -> 0.0 - 30.0 PSI (Lift Pump)
    int16_t  fuel_temp_f;       // -40..220 degF (Peltier Return Cooler)
} mayo_can_fuel_t;

/** 0x614 — Dedicated Injectables Primary Telemetry (50 Hz) */
typedef struct {
    uint8_t  wmi_duty_pct;      // 0..100 %
    uint8_t  wmi_tank_pct;      // 0..100 %
    uint16_t wmi_flow_cc_min;   // 0..2500 cc/min
    uint16_t propane_psi;       // 0..300 PSI
    uint16_t nitrous_psi;       // 0..1400 PSI
} mayo_can_injectables_t;

/** 0x615 — 01E Drivetrain (50 Hz) */
typedef struct {
    int16_t  trans_01e_f;       // -40..320 degF (Audi RS4 01E 6-speed)
    int16_t  rear_diff_f;       // -40..320 degF (Torsen/Wavetrac Rear Diff)
    uint16_t speed_mph_x10;     // 0..2000 -> 0.0 - 200.0 MPH
    uint8_t  gear;              // 0=N, 1..6=1st..6th, 7=R
    uint8_t  wheel_slip_pct;    // 0..100 %
} mayo_can_drivetrain_t;

/** 0x616 — Audi R8 4-Corner Mag-Ride Suspension (50 Hz) */
typedef struct {
    uint8_t  coil_20ma[4];      // [FL, FR, RL, RR] in 20mA steps (0..100 -> 0..2000 mA)
    int8_t   ride_mm[4];        // [FL, FR, RL, RR] ride height delta mm (-50..+50 mm)
} mayo_can_magride_t;

/** 0x617 — Orin Race Master (50 Hz) */
typedef struct {
    int16_t  lat_g_x100;        // -200..+200 -> -2.00G .. +2.00G
    int16_t  lon_g_x100;        // -200..+200 -> -2.00G .. +2.00G
    int16_t  sector_delta_cs;   // Centiseconds (-999..+999 -> -9.99s .. +9.99s)
    uint8_t  susp_ai_mode;      // 0=STREET, 1=ATTACK, 2=ORIN-RL
    uint8_t  sys_flags;         // Bit0=Headlights, Bit1=N2O_Armed, Bit2=WMI_Fault, Bit3=Crit, Bit4=PropActive
} mayo_can_racemaster_t;

/** 0x618 — Turbo Exhaust Drive Pressure (EMP), Injectable Stage Duties & Altitude (50 Hz) */
typedef struct {
    uint16_t emp_psi_x10;       // 0..1000 -> 0.0 - 100.0 PSI Exhaust Manifold Backpressure
    uint8_t  propane_duty_pct;  // 0..100 % Propane vapor injector duty
    uint8_t  n2o_duty_pct;      // 0..100 % Progressive Nitrous solenoid duty
    uint16_t altitude_ft;       // 0..14500 ft (Pikes Peak summit = 14,115 ft)
    int16_t  bottle_temp_f;     // -20..160 degF (N2O / Propane bottle heater temp)
} mayo_can_turbo_emp_t;

/** 0x620 + pod_role — Pod -> S32K312 Command & Anomaly Frame */
typedef struct {
    uint8_t  pod_id;            // 0..11
    uint8_t  cmd_type;          // mayo_pod_cmd_type_t (1..4)
    uint16_t cmd_val;           // Mode request OR Anomaly ((subsys << 8) | dur_50ms)
    uint32_t uptime_ms;         // Pod local monotonic uptime in ms
} mayo_can_pod_cmd_t;

#pragma pack(pop)

#ifdef __cplusplus
} // extern "C"

static_assert(sizeof(mayo_can_boost_air_t)   == 8, "0x610 payload must be 8 bytes");
static_assert(sizeof(mayo_can_egt_rpm_t)     == 8, "0x611 payload must be 8 bytes");
static_assert(sizeof(mayo_can_vitals_t)      == 8, "0x612 payload must be 8 bytes");
static_assert(sizeof(mayo_can_fuel_t)        == 8, "0x613 payload must be 8 bytes");
static_assert(sizeof(mayo_can_injectables_t) == 8, "0x614 payload must be 8 bytes");
static_assert(sizeof(mayo_can_drivetrain_t)  == 8, "0x615 payload must be 8 bytes");
static_assert(sizeof(mayo_can_magride_t)     == 8, "0x616 payload must be 8 bytes");
static_assert(sizeof(mayo_can_racemaster_t)  == 8, "0x617 payload must be 8 bytes");
static_assert(sizeof(mayo_can_turbo_emp_t)   == 8, "0x618 payload must be 8 bytes");
static_assert(sizeof(mayo_can_pod_cmd_t)     == 8, "0x620+role payload must be 8 bytes");
#endif
