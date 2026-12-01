# End-to-End CAN Sensor Hub, Signal Conditioning & Wiring Harness Architecture

Because the 12 cockpit gauge pods are **pure CAN bus display nodes**, none of your engine-bay sensors (boost, EGT, oil pressure, fuel, WMI, propane, nitrous, Mag-Ride) wire directly to the dash gauges. Instead, all physical sensors wire into one central **CAN Sensor Hub** mounted under the dash or on the cabin side of the firewall.

---

## 1. How Raw Vehicle Sensors Become `1 Mbps` CAN Data

```text
  [ Engine Bay / Chassis Sensors ]        [ Optional OEM / Standalone ECU CAN1 ]
    • 0.5–4.5V Pressure Sensors             • Haltech / Link / MoTeC / OEM VAG
    • K-Type Pre-Turbo EGT Probes           • 14Point7 Spartan 3 Lite Wideband
    • 1/8" NPT NTC Temp Sensors                       │
    • WMI Flow Pulse / 12V Switches                   │ (CAN1 @ 500k / 1M)
                  │                                   ▼
                  └──────────────► [ CAN SENSOR HUB / S32K312 ]
                                     • Reads ADCs, MAX31856, IMU, GNSS
                                     • Scales to engineering units
                                     • Broadcasts 0x610..0x618 @ 50 Hz
                                                      │
                        (Isolated 1 Mbps Display Bus, CAN2, 120Ω End A)
                                                      │
         ┌────────────────────────────────────────────┴───────────────────────────────────────────┐
         ▼                                            ▼                                           ▼
     [ Pod 0 ] ──► [ Pod 1 ] ──► ... ──► [ Pod 10 ] ──► [ Pod 11 (120Ω End B) ] ──► [ Cockpit Switch Pod ]
   (+12V, GND,     4-Wire Molex Micro-Fit 3.0 Daisy-Chain (TX 0x620..0x62B)           (TX 0x62B Anomaly)
    CANH, CANL)
```

### Two Integration Topologies
1. **ECU Bridge + Aux Sensor Mode (Recommended for ECU-Equipped Cars):**
   * `CAN1` taps your existing ECU CAN bus (e.g., Haltech, Link, MoTeC, MaxxECU, RusEFI, or OEM VAG CAN) plus a CAN wideband controller (**14Point7 Spartan 3 Lite CAN**).
   * The Hub reads `RPM`, `Coolant`, `IAT`, `Baro`, `Lambda`, `Speed`, and `Gear` from `CAN1`, samples extra analog/EGT/chemical sensors (`LP Boost`, `EMP`, `HP/LP EGT`, `WMI Flow`, `Propane`, `N2O`), and merges everything into **`0x610`–`0x618` at `50 Hz`** on **`CAN2`**.
2. **100% Standalone Sensor Hub Mode (Mechanical / Older Engines):**
   * Every sensor wires directly into the Hub's `Deutsch DT04-12P` engine-bay connectors. No OEM or aftermarket ECU is required.

### 1.3 Three Standard Enthusiast Integration Paths
For step-by-step vehicle installation, fuse-tap power wiring, and termination rules across all three setups, see [`docs/ENTHUSIAST_INTEGRATION_GUIDE.md`](../docs/ENTHUSIAST_INTEGRATION_GUIDE.md):
* **Path A — Stock OBD-II CAN (`2008+` ISO 15765-4 `500 kbps`):** Uses `SAE-J1962M-RA-PIGTAIL` (`Pin 6 CAN_H`, `Pin 14 CAN_L`, `Pin 4/5 GND`) + `Littelfuse 0FHA0200Z` (`5 A` switched `+12V_IGN` fuse-tap) + `Molex 19193-0047` `M6` ground lug. Pods can run the built-in `MAYO_CAN_PROFILE_OBD2_500K` Mode 01 poller directly (with `SW_TERM = OFF` since the OEM OBD-II bus already has two `120 Ω` terminators) or bridge through the Dual-CAN Hub onto the `1 Mbps` pod subnet (`SW_TERM = ON` on Pod 11).
* **Path B — Aftermarket Standalone ECU CAN (`Haltech`, `Link G4X`, `MoTeC`, `MaxxECU`, `Holley`, `RusEFI`):** Adapts the ECU CAN port via `Deutsch DTM06-4S` (or Link `CANJST4`) to the 4-wire Molex Micro-Fit 3.0 pod trunk + `0FHA0200Z` switched `+12V_IGN`, using firmware profiles `MAYO_CAN_PROFILE_HALTECH_V2`, `LINK_GENERIC`, or `NATIVE_1M`.
* **Path C — Classic / Mechanical / Multi-Stage Builds (`CAN Sensor Hub`):** Wires physical `0.5–4.5 V` pressure sensors, ungrounded K-type EGTs, `1/8" NPT` NTCs, CAN wideband, and `12 V` status inputs into the Hub's `Deutsch DT04-12PA/PB` plugs and broadcasts `0x610`–`0x618` @ `50 Hz`.

---

## 2. Complete `include/mayo_can_1mbps.h` Channel-to-Sensor Mapping

Every single field in [`include/mayo_can_1mbps.h`](../include/mayo_can_1mbps.h) maps cleanly to physical hardware inputs on the Sensor Hub:

| CAN ID (`50 Hz`) | Signal Field | Physical Sensor Type | Conditioning Hardware on Hub |
| :--- | :--- | :--- | :--- |
| **`0x610`** | `boost_total_x10` | `0.5–4.5 V` 7-bar (`100 PSI`) SS MAP | `10 kΩ / 20 kΩ` `0.1%` divider + `BAT54S` -> `ADS1115 #1 Ch0` |
| **`0x610`** | `boost_lp_x10` | `0.5–4.5 V` 4–5 bar LP Stage MAP | `10 kΩ / 20 kΩ` `0.1%` divider + `BAT54S` -> `ADS1115 #1 Ch1` |
| **`0x610`** | `baro_kpa_x10` | Onboard I²C Baro (`BMP388`) or ECU `CAN1` | Hub PCB I²C bus (Pikes Peak `50–105 kPa`) |
| **`0x610`** | `iat_f_x10` | Fast-response NTC (`1/8" NPT`) | `2.49 kΩ 0.1%` pull-up to `5V_SENS` -> `ADS1115 #3 Ch0` |
| **`0x611`** | `egt_hp_f` | Ungrounded K-Type Inconel 600 Probe | **`MAX31856MUD+` #1** (SPI + CJC + `100 Ω`/`10 nF` RF filter) |
| **`0x611`** | `egt_lp_f` | Ungrounded K-Type Inconel 600 Probe | **`MAX31856MUD+` #2** (SPI + CJC + `100 Ω`/`10 nF` RF filter) |
| **`0x611`** | `interstage_f` | Fast-response NTC (Interstage pipe) | `2.49 kΩ 0.1%` pull-up to `5V_SENS` -> `ADS1115 #3 Ch1` |
| **`0x611`** | `rpm` | ECU `CAN1` or Crank/Cam Hall/VR tach | `10 kΩ` + `5.1 V` Zener + `SN74LVC1G14` -> MCU `PCNT` |
| **`0x612`** | `oil_psi_x10` | `0.5–4.5 V` `150 PSI` SS Pressure | `10 kΩ / 20 kΩ` divider + `BAT54S` -> `ADS1115 #1 Ch2` |
| **`0x612`** | `oil_temp_f` | `1/8" NPT` Fluid NTC | `2.49 kΩ 0.1%` pull-up to `5V_SENS` -> `ADS1115 #3 Ch2` |
| **`0x612`** | `coolant_f` | ECU `CAN1` or `1/8" NPT` Fluid NTC | `2.49 kΩ 0.1%` pull-up to `5V_SENS` -> `ADS1115 #3 Ch3` |
| **`0x612`** | `batt_mv` | Hub `+12V_IGN` Sense | `100 kΩ / 15 kΩ` `0.1%` divider -> Hub `ADC` |
| **`0x613`** | `lambda_x1000` | Bosch `LSU 4.9` + CAN Wideband | **14Point7 Spartan 3 Lite CAN** / AEM `30-0310` on `CAN1` |
| **`0x613`** | `tandem_psi_x10` | `0.5–4.5 V` `150 PSI` Fuel Pressure | `10 kΩ / 20 kΩ` divider + `BAT54S` -> `ADS1115 #1 Ch3` |
| **`0x613`** | `lift_psi_x10` | `0.5–4.5 V` `30 PSI` Lift Pressure | `10 kΩ / 20 kΩ` divider + `BAT54S` -> `ADS1115 #2 Ch0` |
| **`0x613`** | `fuel_temp_f` | Inline `1/8" NPT` Fuel NTC | `2.49 kΩ 0.1%` pull-up -> Hub `ADC` (or I²C mux) |
| **`0x614`** | `wmi_duty_pct` | WMI Pump PWM / SSR Control Tap | `10 kΩ` + `5.1 V` Zener + `SN74LVC1G14` -> Timer Capture |
| **`0x614`** | `wmi_tank_pct` | Tank Float / Resistive Level Sender | `TLP291-4` Opto (Low-Level Fault) or Voltage Divider |
| **`0x614`** | `wmi_flow_cc_min` | Turbine / Hall Inline WMI Flow Sensor | `10 kΩ` + `5.1 V` Zener + `SN74LVC1G14` -> MCU `PCNT` |
| **`0x614`** | `propane_psi` | `0.5–4.5 V` `300 PSI` Rail Sensor | `10 kΩ / 20 kΩ` divider + `BAT54S` -> `ADS1115 #2 Ch1` |
| **`0x614`** | `nitrous_psi` | `0.5–4.5 V` `1500 PSI` Bottle Sensor | `10 kΩ / 20 kΩ` divider + `BAT54S` -> `ADS1115 #2 Ch2` |
| **`0x615`** | `trans_01e_f` | `M12` / `1/8" NPT` Gearbox NTC | `2.49 kΩ 0.1%` pull-up -> Hub `ADC` |
| **`0x615`** | `rear_diff_f` | `M12` / `1/8" NPT` Diff NTC | `2.49 kΩ 0.1%` pull-up -> Hub `ADC` |
| **`0x615`** | `speed_mph_x10` | ECU/ABS `CAN1` or `10 Hz` GNSS | `u-blox MAX-M10S` or Hall VSS -> `PCNT` |
| **`0x615`** | `gear` / `wheel_slip_pct` | ECU `CAN1` / Orin / Gear Ratio Calc | Computed from `RPM / MPH` ratio or `CAN1` |
| **`0x616`** | `coil_20ma[4]` | Mag-Ride Damper Current (`FL,FR,RL,RR`) | `S32K312` / Orin `CAN1` or `INA240` current shunts |
| **`0x616`** | `ride_mm[4]` | `4×` Hall Ride-Height Sensors (`0.5–4.5V`) | Protected `0–5 V` ADC inputs on Hub / `S32K312` |
| **`0x617`** | `lat_g_x100`, `lon_g_x100` | Onboard 6-Axis IMU | **`TDK ICM-42688-P`** on Hub SPI/I²C |
| **`0x617`** | `sector_delta_cs` | Jetson Orin / `10 Hz` GNSS | `u-blox MAX-M10S` UART or Orin `CAN1` |
| **`0x617`** | `susp_ai_mode` | `S32K312` / Orin (updated via `0x620+r`) | State machine driven by `MAYO_CMD_STEP_MAGRIDE` (`cmd=1`) |
| **`0x617`** | `sys_flags` (Bits `0..4`) | Headlight `58d`, N2O Arm, WMI, Crit, Prop | **`TLP291-4`** 4-Channel Galvanic Optocoupler |
| **`0x618`** | `emp_psi_x10` | `0.5–4.5 V` `150 PSI` SS Sensor + Pigtail | **`ADS1115 #2 Ch3`** *(use 18" coiled copper/SS cooler tube!)* |
| **`0x618`** | `propane_duty_pct` / `n2o_duty_pct` | Solenoid Low-Side PWM Tap | `SN74LVC1G14` / Opto Duty Capture or ECU `CAN1` |
| **`0x618`** | `altitude_ft` / `bottle_temp_f` | Baro/`MAX-M10S` + Bottle Heater NTC | Computed `altitude_ft` + Bottle NTC divider |

---

## 3. Signal Conditioning Circuit Recipes (Sensor Hub)

### 3.1 Protected `5.0 V_SENS` Excitation Rail
* **Never power engine-bay sensors directly from the MCU's `5.0 V` rail.** A pinched harness wire in the engine bay shorting `5V_SENS` to `+12 V` or `GND` would destroy the MCU and all gauges.
* Use **`TPS7B6950QDBVRQ1`** (AEC-Q100, `40 V` input, `150 mA`, thermal + short-circuit protected) to feed all external `0.5–4.5 V` pressure sensors and NTC pull-ups.

### 3.2 `0–5 V` Analog Input Protection (`ADS1115IDGSR`)
```text
Sensor Signal (0.5–4.5V) ──[ 10 kΩ 0.1% ]──┬──[ 20 kΩ 0.1% ]── GND
                                           │
                          ┌────────────────┼────────────────┐
                          │                │                │
                     [BAT54S Clamp]    [100 nF]      To ADS1115 AINx
                     (to 3.3V / GND)    (to GND)     (Max 3.33V @ 5.0V)
```
* Scales `0.5–4.5 V` cleanly into `0.333–3.000 V` inside the `ADS1115` `±4.096 V` PGA range.
* If a sensor wire shorts to `+14.4 V` battery, `10 kΩ` limits clamp current to `< 1.1 mA`, safely shunted by `BAT54S` into `3.3 V`.

### 3.3 NTC Thermistor Input
* Connect one leg of the `1/8" NPT` NTC sensor to **`GND_SENS`** (dedicated clean analog ground return at the Hub) and the signal leg through a **`2.49 kΩ 0.1%`** precision resistor to **`5.0 V_SENS`**, then tap into the same `10 kΩ / 20 kΩ` protected `ADS1115` input stage.

### 3.4 Pre-Turbo EGT K-Type Interface (`MAX31856MUD+`)
* Always specify **ungrounded** K-type probes (`Inconel 600` sheath) so exhaust-manifold chassis voltage drops cannot inject ground-loop offsets.
* Place `100 Ω` series resistors on `T+` and `T-`, a `10 nF` X7R differential cap across `T+`/`T-`, and `1 nF` common-mode caps from each lead to `GND` directly at the `MAX31856MUD+` pins.

### 3.5 `12V` Digital Switch & Headlight Dimmer Input (`TLP291-4`)
* Wire vehicle `Terminal 58d` (VW B5.5 dash illumination), `N2O Arm`, `Propane Active`, and `WMI Fault` through `2.2 kΩ 1/2 W` + `1N4148` reverse diode into the **`TLP291-4`** LED inputs -> clean isolated `3.3 V` GPIO interrupts on the Hub.

---

## 4. External Cockpit Anomaly & Mode Switch Module (`0x620 + 11`)

For 100+ MPH track driving with gloves, relying on small behind-dash pod buttons for momentary anomaly tagging is impractical. Build one compact **Steering-Wheel / Center-Console Switch Pod** that plugs into the exact same 4-wire Molex daisy-chain bus:

* **Electronics:** `ESP32-C3-MINI-1-N4` + `LMR36506MSC5RPERQ1` (`5 V` buck) + `TLV75533PDBVR` (`3.3 V`) + `TCAN1042HVDRQ1` (`1 Mbps` CAN) + Molex `43650-0400`.
* **3 Heavy-Duty IP67 Momentary Switches:**
  1. **Guarded Red `[! ANOM]` Switch:** Press sends `MAYO_CMD_ANOMALY_MOMENT` (`cmd_type = 4`, `cmd_val = (active_subsys << 8) | 0x00`) immediately on rising edge; release sends `(active_subsys << 8) | dur_50ms` (`50 ms` resolution up to `12.75 s`).
  2. **`MAG-RIDE` Step Switch:** Sends `MAYO_CMD_STEP_MAGRIDE` (`cmd_type = 1`) to toggle `STREET -> ATTACK -> ORIN-RL`.
  3. **`PEAK / LOG` Switch:** Short click drops a Jetson Orin log marker (`MAYO_CMD_DROP_LOG_MARKER`, `cmd_type = 2`); hold resets peaks (`MAYO_CMD_ACK_MUTE_PEAK`, `cmd_type = 3`).

---

## 5. 12-Pod Wiring Harness & CAN Bus Design Rules

| Parameter | Specification | Engineering Reason |
| :--- | :--- | :--- |
| **Cabin Daisy-Chain Connector** | **Molex Micro-Fit 3.0 4-Pin** (`43645-0400` plug + `43030-0007` crimps) | Positive-locking latch, `5–8.5 A` per pin, keyed against reverse polarity |
| **Pinout Standard (All Pods)** | `Pin 1: +12V_IGN` (Red) • `Pin 2: GND` (Blk) • `Pin 3: CAN_H` (Yel) • `Pin 4: CAN_L` (Grn) | Identical cable assemblies between every pod (`Hub -> P0 -> P1 ... -> P11`) |
| **Power Wire Gauge** | **`20 AWG` TXL/GXL** (`125°C` automotive cross-linked PE) | Rated `> 11 A` (`< 2 A` actual 12-pod load); minimal voltage drop |
| **CAN Bus Wire** | **`22 AWG` Twisted Pair** (`~1 twist/inch`) | Maintains `~100–120 Ω` differential impedance at `1 Mbps` |
| **Termination Check** | **`120 Ω` at Sensor Hub (End A)** + **`120 Ω` on Pod 11 `SW_TERM=ON` (End B)** | Measure **`60.0 Ω ± 2 Ω`** across `CAN_H`/`CAN_L` with power OFF before powering up |
| **Max Stub Length** | **`< 30 cm`** cable stub (`< 15 mm` on pod PCB) | Required by ISO 11898-2 for clean edges at `1 Mbps` |
| **Main Fuse Protection** | **`5 A` Mini Blade Fuse** on `+12V_IGN` feed to Sensor Hub/Pods | Protects entire `20 AWG` daisy-chain harness against dead shorts |
