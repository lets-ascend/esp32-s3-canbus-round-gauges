<div align="center">

# ESP32-S3 Round CAN Bus Digital Gauges (`12-Pod LVGL 8.4` + `1 Mbps TWAI`)

**Production-grade 12-gauge `360x360` circular touchscreen motorsport HMI & native macOS SDL2 simulator.**  
*Built for "Mayo" — a Pikes Peak Hill-Climb 2004 VW Passat B5.5 Compound-Turbo TDI w/ Dedicated WMI, Propane & Nitrous Stages, Audi R8 Mag-Ride & Jetson Orin.*

[![PlatformIO](https://img.shields.io/badge/PlatformIO-Dual_Target-FF7F00?style=for-the-badge&logo=platformio&logoColor=white)](platformio.ini)
[![ESP32-S3](https://img.shields.io/badge/ESP32--S3R8-240MHz_%7C_8MB_PSRAM-E7352C?style=for-the-badge&logo=espressif&logoColor=white)](src/hal/hal_esp32s3.cpp)
[![LVGL 8.4](https://img.shields.io/badge/LVGL-v8.4_12--Pod_60FPS-00D8FF?style=for-the-badge)](src/ui/ui_gauges.cpp)
[![CAN Bus](https://img.shields.io/badge/CAN_2.0A-1_Mbps_%40_50Hz-00E676?style=for-the-badge)](include/mayo_can_1mbps.h)
[![macOS Sim](https://img.shields.io/badge/macOS_SDL2-4x3_Live_Cockpit-FFFFFF?style=for-the-badge&logo=apple&logoColor=black)](src/hal/hal_macos_sdl.cpp)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue?style=for-the-badge)](LICENSE)

<br/>

### Daylight Motorsport Theme (`#07080B` Matte Carbon / `#00D8FF` Cyan — `4x3` 12-Pod Cluster)
![Daylight Motorsport 12-Pod Cluster](docs/assets/cockpit-daylight-12pod.png)

### Authentic 2004 VW B5.5 Indigo Night Mode (`#080D29` Wolfsburg Indigo / `#FF1E1E` Crimson)
![VW B5.5 Indigo Night Mode 12-Pod Cluster](docs/assets/cockpit-indigo-12pod.png)

</div>

---

## Why This Exists

Tuning circular embedded LVGL gauges by waiting 30 seconds per ESP32 flash cycle is painful—and most hobbyist Arduino CAN gauges drop frames under high bus load, cram critical chemical stages onto tiny unreadable bars, or flicker from unbuffered SPI writes.

This repository solves all of those problems with **100+ MPH German DIN 1451 Bold tabular typography** and a **strict Hardware Abstraction Layer (HAL)** so **100% of the 12-pod LVGL 8.4 instrument cluster, momentary anomaly logger, touch gesture engine, peak-hold math, and 1 Mbps CAN binary parser** compiles cleanly for two targets out of the box:

1. **`[env:macos_sim]` — Native Apple Silicon SDL2 Simulator (`<2s` incremental builds)**
   - Renders all **12 circular `360x360` IPS pods** simultaneously in a `4x3` live cockpit (`[Tab]` / `[V]` toggles `1x1` Single-Pod Focus <-> `4x3` 12-Pod Cockpit) at 60 FPS.
   - Includes a **50 Hz compound-turbo hill-climb physics engine** synthesizing real 8-byte CAN frames (`0x610`–`0x618`) plus **hover-activated alternate-view previews** and **true momentary anomaly logging** (`[X]` or `[! ANOM]`).
2. **`[env:dfr1221_s3]` — ESP32-S3R8 Round Touchscreen Pod (`DFRobot DFR1221` / `Waveshare 1.85"` `ST77916` QSPI)**
   - **Core 0:** Dedicated ESP-IDF `driver/twai.h` task @ **1 Mbps** with SJA1000 **hardware acceptance filtering (`0x610..0x61F`)** and **automatic Bus-Off recovery**.
   - **Core 1:** Double-buffered `RGB565` full-frame PSRAM (`MALLOC_CAP_SPIRAM`) QSPI DMA renderer @ **80 MHz** with **dirty-flag delta checking**.
   - **Single Binary Across All 12 Pods:** Every gauge runs identical firmware. Swipe down from the top bezel to assign **`Pod 0`–`Pod 11`** in ESP32 NVS—setting its boot face, `0x620 + role` (`0x620..0x62B`) CAN TX ID, and `role * 45 ms` staggered power-on backlight cascade.

> **Easy to Adapt to Any ECU:** Swap the 8-byte structs in [`include/mayo_can_1mbps.h`](include/mayo_can_1mbps.h) to match **Haltech, Link, MoTeC, MaxxECU, RusEFI, Speeduino, Megasquirt, or OEM OBD-II / VAG CAN**.

---

## System Architecture

```mermaid
flowchart LR
    subgraph Car["Vehicle & Powertrain ('Mayo' B5.5 TDI)"]
        ECU["Powertrain + Tri-Injectables\nBoost • Dual EGT • EMP • WMI • C3H8 • N2O"]
        SUSP["Audi R8 Mag-Ride\n4-Corner Dampers + Ride Height"]
        ORIN["NVIDIA Jetson Orin\nRL Suspension + Anomaly Logger"]
    end

    GW["NXP S32K312 Safety Gateway\nFlexCAN2 @ 1 Mbps (50 Hz)"]
    ECU --> GW
    SUSP <--> GW
    ORIN <--> GW

    subgraph Subnet["Isolated 1 Mbps CAN Display Subnet (0x610..0x618 RX / 0x620..0x62B TX)"]
        P0["Pod 0..3: Boost • EGT • Vitals • Fuel"]
        P4["Pod 4..7: WMI • Propane • Nitrous • EMP"]
        P8["Pod 8..11: 01E • Mag-Ride • Orin • Anomaly Pad"]
    end

    GW <==>|"1 Mbps TWAI\n50 Hz Broadcast"| Subnet
```

---

## All 12 Dedicated `360x360` Gauge Faces (`DIN 92` 100+ MPH Legibility)

Every pod holds all **12 horizontal tiles** in an `lv_tileview`—and **Water-Methanol, Propane, and Nitrous each get their own dedicated 270° full-sweep dial** so critical chemical injection pressures and flows are unmistakable at 100+ MPH:

| Pod | Instrument Name | Visual & Telemetry Highlights |
| :---: | :--- | :--- |
| **`0`** | **Compound Boost** | Concentric 270° outer Total Boost (`0–70.0 PSI`, `DIN 92`) + inner BorgWarner `S257SX-E` LP Stage (`0–45.0 PSI`), radial peak needle, `BARO kPa` + `IAT °F`, 6-o'clock `[! ANOM]` |
| **`1`** | **Dual Pre-Turbo EGT** | `GTB2056VK` HP EGT (`200–1800°F`, `DIN 92`) with dynamic staging (`Green <1250°F`, `Amber 1250–1499°F`, `Crimson >=1500°F`), inner LP EGT arc, live `ΔT` & `RPM` |
| **`2`** | **Engine Vitals** | `0–100.0 PSI` Oil Pressure arc (`<15 PSI` low-pressure danger zone), peak marker, split cards for `Oil °F`, `Coolant °F`, and `Battery V` |
| **`3`** | **PD Fuel & Wideband** | `0.65–1.60 λ` Wideband Lambda arc (`DIN 92`), mixture badge (`LEAN` / `POWER` / `WOT RICH`), PD Tandem PSI, Lift PSI, Peltier Fuel `°F` |
| **`4`** | **Water-Methanol (`WMI`)** | Dedicated `0–2000 cc/min` WMI flow outer arc (`DIN 92`), inner `0–100%` pump duty arc, radial peak-flow needle, `TANK %` level + instant `FLOW FAULT!` warning |
| **`5`** | **Propane (`C3H8`)** | Dedicated `0–300 PSI` Propane rail/tank pressure outer arc (`DIN 92`), inner `0–100%` vapor stage duty arc, peak PSI needle, `VAPOR ON / STANDBY` + bottle `°F` |
| **`6`** | **Nitrous (`N2O`)** | Dedicated `0–1400 PSI` Nitrous bottle pressure outer arc (`DIN 92`, sweet spot `900–1050 PSI`), inner progressive solenoid duty arc, bottle `°F`, high-visibility `N2O SAFE` / `N2O ARMED` pill |
| **`7`** | **Exhaust Drive (`EMP`)** | `0–100.0 PSI` Exhaust Manifold Backpressure outer arc (`DIN 92`), inner Boost comparison arc, live `EMP:Boost` drive ratio (`DRV x.xx:1`), Pikes Peak `ALT FT` |
| **`8`** | **RS4 01E Drivetrain** | Massive `DIN 92` Gear Indicator (`N, 1–6, R`) framed by opposing `01E Gearbox °F` and `Rear Diff °F` arcs, `MPH`, and Torsen `Wheel Slip %` |
| **`9`** | **Audi R8 Mag-Ride** | Vector top-down B5.5 Passat Wagon chassis + 4 bi-directional ride-height (`mm`) & damper current (`A`) corner bars + interactive **`STREET / ATTACK / ORIN-RL`** button |
| **`10`** | **Traction / Grip Limit (`ORIN-RL`)** | `0–100%` outer grip-limit arc (`Green / Amber / Crimson`), `0–30%` inner wheel-slip arc, radial peak-grip needle, `DIN 92` live `%`, `SLIP %` + combined `G`, and interactive **`ORIN-RL ON / ACT / RL LIMIT! / PASSIVE`** mode pill |
| **`11`** | **Momentary Anomaly Pad** | Dedicated **2x2 race-gloved momentary touch pad** (`BOOST/EGT`, `WMI/N2O/PROP`, `01E/AWD`, `MAGRIDE/KNOCK`) with live millisecond hold timer & session event counter |

---

## True Momentary Individual Anomaly Logger (`cmd_type = 4`)

Drivers often feel or hear a transient misfire, boost flutter, WMI quench dip, or damper bottoming event that doesn't trip a hard ECU fault code. We built **true momentary press-and-hold anomaly tagging** across the entire cluster:

1. **Per-Gauge `[! ANOM]` Momentary Button (`Pods 0..10`):** Positioned in the open 6-o'clock bezel throat of every gauge—press and hold right on the offending gauge (e.g. hold `[! ANOM]` on **Pod 4 WMI** or **Pod 6 Nitrous**) for the duration of the anomaly.
2. **Dedicated 2x2 `ANOMALY PAD` (`Pod 11`):** Large race-gloved momentary subsystem buttons with a live `0.1s` hold counter.
3. **Rising + Falling Edge CAN Frames (`0x620 + role`):**
   - **Press (`LV_EVENT_PRESSED`):** Immediately transmits `cmd_type = 4` with `cmd_val = (subsys << 8) | 0x00` to stamp the exact start of the event in the Jetson Orin / S32K312 log.
   - **Release (`LV_EVENT_RELEASED`):** Transmits `cmd_type = 4` with `cmd_val = (subsys << 8) | dur_50ms` (`50 ms` resolution up to `12.75 s`) and flashes `LOGGED <SUBSYS> #N`.

---

## Quick Start: Try It on macOS in 30 Seconds

No ESP32 hardware required—run the full 12-pod cluster natively on Apple Silicon:

```bash
# 1. Install SDL2 & PlatformIO (if not already installed)
brew install sdl2 platformio

# 2. Clone & build the native macOS simulator
git clone https://github.com/lets-ascend/esp32-s3-canbus-round-gauges.git
cd esp32-s3-canbus-round-gauges
pio run -e macos_sim

# 3. Launch the interactive 12-pod [4x3] showroom!
./.pio/build/macos_sim/program
```

### Interactive Showroom Deck, Keyboard & Mouse Controls

| Input | Action |
| :--- | :--- |
| **`V` / `Tab` / `Space`** | Toggle **12-Pod Live 60 FPS Cockpit (`4x3` grid)** <-> **Single-Pod Focus (`1x1`)** |
| **Hold `X` or `[! ANOM]`** | **Momentary Anomaly Logger:** Hold for event duration; release stamps subsystem + `ms` to CAN |
| **Hover Any Gauge** | Previews that gauge's **4 alternate states** (`B5.5 Indigo` -> `Auto Dim 55%` -> `Setup Menu` -> `6Hz Alarm`) |
| **`1..9`, `0`, `-`, `=`** | Jump directly to `Pod 0`–`Pod 11` (or use `←` / `→` arrows, or double-click a pod top to zoom) |
| **`H`** | Toggle **Pure 1:1 Hardware Bezel** (`420x420` clean bezel for video capture) |
| **`P`** | Toggle **Staggered Illumination Wave** across all 12 pods |
| **`N`** or **Triple-Click** | Toggle **VW B5.5 Indigo Night Mode** (`#080D29` / `#FF1E1E`) vs **Daylight Race** |
| **`S`** or **Drag Load Bar** | Toggle **Auto WOT Hill-Climb Sweep** vs **Manual Throttle/Boost Scrubber** (`↑`/`↓` arrows) |
| **`A` / `O` / `W` / `C`** | Fault Injectors: **`A`** High EGT, **`O`** Low Oil PSI, **`W`** WMI Fault, **`C`** CAN Dropout (6 Hz strobe) |
| **`D` / `G` / `L` / `R`** | **`D`** Setup Drawer (`3x4` `P0..P11`), **`G`** Step Mag-Ride, **`L`** Mark Log, **`R`** Reset Peaks |
| **`Q` / `Esc`** | Close drawer or quit simulator |

---

## Hardware Target: DFRobot DFR1221 / Waveshare 1.85" Round ESP32-S3

```bash
# Compile ESP32-S3 production firmware
pio run -e dfr1221_s3

# Flash over USB-C & monitor 115200-baud diagnostics
pio run -e dfr1221_s3 -t upload
pio device monitor -e dfr1221_s3
```

| Peripheral | Signal | ESP32-S3 Pin / Bus | Notes |
| :--- | :--- | :--- | :--- |
| **ST77916 QSPI LCD** | `CS / SCK / D0..D3` | `GPIO 21 / 40 / 46, 45, 42, 41` | `SPI2_HOST` @ `80 MHz`, PSRAM double-buffered |
| **LCD Backlight** | `BL_PWM` | `GPIO 5` (`LEDC`) | `role * 45 ms` boot cascade (`0–495 ms` across 12 pods) |
| **Touch + Expander** | `SCL / SDA / TP_INT` | `GPIO 10 / 11 / 4` | `I2C_NUM_0` @ `400 kHz` (`TCA9554 @ 0x20`) |
| **1 Mbps CAN (TWAI)** | `CAN_TX / CAN_RX` | `GPIO 43 / GPIO 44` | Pinned to **Core 0**, HW filter `0x610..0x61F` |

---

## 1 Mbps CAN Wire Protocol (`include/mayo_can_1mbps.h`)

All frames use **Standard 11-bit IDs**, **8-byte DLC**, **1-byte packed Little-Endian C structs**, validated at compile time via `static_assert(sizeof(...) == 8)`.

| CAN ID | Rate | Dir | Struct | Packed 8-Byte Fields |
| :--- | :---: | :---: | :--- | :--- |
| `0x610` | 50 Hz | RX | `mayo_can_boost_air_t` | `u16 boost_total_x10`, `u16 boost_lp_x10`, `u16 baro_kpa_x10`, `i16 iat_f_x10` |
| `0x611` | 50 Hz | RX | `mayo_can_egt_rpm_t` | `u16 egt_hp_f`, `u16 egt_lp_f`, `i16 interstage_f`, `u16 rpm` |
| `0x612` | 50 Hz | RX | `mayo_can_vitals_t` | `u16 oil_psi_x10`, `i16 oil_temp_f`, `i16 coolant_f`, `u16 batt_mv` |
| `0x613` | 50 Hz | RX | `mayo_can_fuel_t` | `u16 lambda_x1000`, `u16 tandem_psi_x10`, `u16 lift_psi_x10`, `i16 fuel_temp_f` |
| `0x614` | 50 Hz | RX | `mayo_can_injectables_t` | `u8 wmi_duty_pct`, `u8 wmi_tank_pct`, `u16 wmi_flow_cc_min`, `u16 propane_psi`, `u16 nitrous_psi` |
| `0x615` | 50 Hz | RX | `mayo_can_drivetrain_t` | `i16 trans_01e_f`, `i16 rear_diff_f`, `u16 speed_mph_x10`, `u8 gear`, `u8 wheel_slip_pct` |
| `0x616` | 50 Hz | RX | `mayo_can_magride_t` | `u8 coil_20ma[4]` (`FL,FR,RL,RR`), `i8 ride_mm[4]` (`FL,FR,RL,RR`) |
| `0x617` | 50 Hz | RX | `mayo_can_racemaster_t` | `i16 lat_g_x100`, `i16 lon_g_x100`, `i16 sector_delta_cs`, `u8 susp_ai_mode`, `u8 sys_flags` |
| `0x618` | 50 Hz | RX | `mayo_can_turbo_emp_t` | `u16 emp_psi_x10`, `u8 propane_duty_pct`, `u8 n2o_duty_pct`, `u16 altitude_ft`, `i16 bottle_temp_f` |
| `0x620+r` | Event | TX | `mayo_can_pod_cmd_t` | `u8 pod_id` (`0..11`), `u8 cmd_type` (`1`=Mag, `2`=Mark, `3`=Ack, `4`=MomentAnom), `u16 cmd_val`, `u32 uptime_ms` |

---

## License

Released under the [MIT License](LICENSE). Built for track days, hill climbs, and open-source automotive tinkering—PRs and custom ECU CAN profiles welcome!
