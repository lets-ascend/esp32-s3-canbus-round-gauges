<div align="center">

# ESP32-S3 Round CAN Bus Digital Gauges (`LVGL 8.4` + `1 Mbps TWAI`)

**Production-grade 360x360 circular touchscreen motorsport HMI & native macOS SDL2 simulator.**  
*Built for "Mayo" — a Pikes Peak Hill-Climb 2004 VW Passat B5.5 Compound-Turbo TDI w/ Audi R8 Mag-Ride & Jetson Orin.*

[![PlatformIO](https://img.shields.io/badge/PlatformIO-Dual_Target-FF7F00?style=for-the-badge&logo=platformio&logoColor=white)](platformio.ini)
[![ESP32-S3](https://img.shields.io/badge/ESP32--S3R8-240MHz_%7C_8MB_PSRAM-E7352C?style=for-the-badge&logo=espressif&logoColor=white)](src/hal/hal_esp32s3.cpp)
[![LVGL 8.4](https://img.shields.io/badge/LVGL-v8.4_60FPS-00D8FF?style=for-the-badge)](src/ui/ui_gauges.cpp)
[![CAN Bus](https://img.shields.io/badge/CAN_2.0A-1_Mbps_%40_50Hz-00E676?style=for-the-badge)](include/mayo_can_1mbps.h)
[![macOS Sim](https://img.shields.io/badge/macOS_SDL2-Instant_UI_Sim-FFFFFF?style=for-the-badge&logo=apple&logoColor=black)](src/hal/hal_macos_sdl.cpp)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue?style=for-the-badge)](LICENSE)

<br/>

### Daylight Motorsport Theme (`#07080B` Matte Carbon / `#00D8FF` Cyan)
![Daylight Motorsport 8-Pod Cluster](docs/assets/cockpit-daylight-8pod.png)

### Authentic 2004 VW B5.5 Indigo Night Mode (`#080D29` Wolfsburg Indigo / `#FF1E1E` Crimson)
![VW B5.5 Indigo Night Mode 8-Pod Cluster](docs/assets/cockpit-indigo-8pod.png)

</div>

---

## Why This Exists

Tuning circular embedded LVGL gauges by waiting 30 seconds per ESP32 flash cycle is painful—and most hobbyist Arduino CAN gauges drop frames under high bus load or flicker from unbuffered SPI writes.

This repository solves both problems with a **strict Hardware Abstraction Layer (HAL)** so **100% of the LVGL 8.4 instrument cluster, touch gesture engine, peak-hold math, and 1 Mbps CAN binary parser** compiles cleanly for two targets out of the box:

1. **`[env:macos_sim]` — Native Apple Silicon SDL2 Simulator (`<2s` incremental builds)**
   - Renders a circular-masked `360x360` IPS pod inside a CNC bezel window at 60 FPS.
   - Includes a **50 Hz compound-turbo hill-climb physics engine** synthesizing real 8-byte CAN frames (`0x610`–`0x617`) so you can design dials, test alarms, and tune themes on your laptop with zero hardware attached.
2. **`[env:dfr1221_s3]` — ESP32-S3R8 Round Touchscreen Pod (`DFRobot DFR1221` / `Waveshare 1.85"` `ST77916` QSPI)**
   - **Core 0:** Dedicated ESP-IDF `driver/twai.h` task @ **1 Mbps** with SJA1000 **hardware acceptance filtering** and **automatic Bus-Off recovery**.
   - **Core 1:** Double-buffered `RGB565` full-frame PSRAM (`MALLOC_CAP_SPIRAM`) QSPI DMA renderer @ **80 MHz** with **dirty-flag delta checking** (widgets only redraw when quantized values actually change).
   - **Single Binary Across All 8 Pods:** Every gauge runs identical firmware. Swipe down from the top bezel to assign **`Pod 0`–`Pod 7`** in ESP32 NVS—setting its boot face, `0x620 + role` CAN TX ID, and `role * 65 ms` staggered power-on backlight cascade.

> **Easy to Adapt to Any ECU:** Swap the 8-byte structs in [`include/mayo_can_1mbps.h`](include/mayo_can_1mbps.h) to match **Haltech, Link, MoTeC, MaxxECU, RusEFI, Speeduino, Megasquirt, or OEM OBD-II / VAG CAN**.

---

## System Architecture

```mermaid
flowchart LR
    subgraph Car["Vehicle & Powertrain ('Mayo' B5.5 TDI)"]
        ECU["Powertrain Sensors\nCompound Boost • Dual EGT • Wideband"]
        SUSP["Audi R8 Mag-Ride\n4-Corner Dampers + Ride Height"]
        ORIN["NVIDIA Jetson Orin\nRL Suspension + Telemetry Logger"]
    end

    GW["NXP S32K312 Safety Gateway\nFlexCAN2 @ 1 Mbps (50 Hz)"]
    ECU --> GW
    SUSP <--> GW
    ORIN <--> GW

    subgraph Subnet["Isolated 1 Mbps CAN Display Subnet (0x610..0x617 RX / 0x620+r TX)"]
        P0["Pod 0: Compound Boost"]
        P1["Pod 1: Dual EGT & RPM"]
        P2["Pod 2: Engine Vitals"]
        P3["Pod 3: PD Fuel & Lambda"]
        P4["Pod 4: Tri-Injectables"]
        P5["Pod 5: RS4 01E Drivetrain"]
        P6["Pod 6: R8 Mag-Ride"]
        P7["Pod 7: Orin Race Master"]
    end

    GW <==>|"1 Mbps TWAI\n50 Hz Broadcast"| Subnet
```

---

## All 8 Dedicated 360x360 Gauge Faces

Every pod holds all **8 horizontal tiles** in an `lv_tileview`—so while each physical gauge boots to its assigned role, the driver or crew chief can swipe left/right on **any** pod to inspect any channel:

| Tile / Pod | Instrument Name | Visual & Telemetry Highlights |
| :---: | :--- | :--- |
| **`0`** | **Compound Boost** | Concentric 270° outer Total Boost (`0–70 PSI`) + inner BorgWarner `S257SX-E` LP Stage (`0–45 PSI`), radial peak-hold needle, Pikes Peak `BARO kPa` + `IAT °F` |
| **`1`** | **Dual Pre-Turbo EGT** | `GTB2056VK` HP EGT (`200–1800°F`) with dynamic color staging (`Green <1250°F`, `Amber 1250–1499°F`, `Crimson >=1500°F`), inner LP EGT arc, live `ΔT` & `RPM` |
| **`2`** | **Engine Vitals** | `0–100 PSI` Oil Pressure arc with `<15 PSI` low-pressure danger zone, peak marker, split cards for `Oil °F`, `Coolant °F`, and `Battery V` |
| **`3`** | **PD Fuel & Wideband** | `0.65–1.60 λ` Wideband Lambda arc, dynamic mixture state (`LEAN CRUISE` / `POWER TORQUE` / `WOT RICH SMOKE`), PD Tandem PSI, Lift PSI, Peltier Fuel `°F` |
| **`4`** | **Tri-Injectables** | 3-channel motorsport progress bars for **Water-Methanol** (`%` + `cc/min` + `Tank %`), **Propane** (`PSI`), and **Nitrous** (`PSI` + live `SAFE` / `ARMED` pill) |
| **`5`** | **RS4 01E Drivetrain** | Center Motorsport Gear Indicator (`N, 1–6, R`) framed by opposing left/right temperature arcs for `01E Gearbox °F` and `Rear Diff °F`, `MPH`, and `Wheel Slip %` |
| **`6`** | **Audi R8 Mag-Ride** | Vector top-down B5.5 Passat Wagon chassis flanked by 4 bi-directional ride-height (`mm`) + damper current (`mA`) corner bars + interactive **`STREET / ATTACK / ORIN-RL`** mode button |
| **`7`** | **Orin Race Master** | 2D `1.5G` Friction Circle with 16-point fading G-trail, live Pikes Peak `Sector Δ (+/-0.00s)` banner, and tactile **`MARK LOG`** button (drops CAN marker to Jetson Orin) |

---

## Touch UX & Global 6 Hz Safety Strobe

- **Swipe Left / Right:** 60 FPS horizontal pan across all 8 tiles.
- **Pull Down from Top Bezel:** Slides down a translucent circular **Pod Setup Quick-Drawer**:
  - Assign permanent **Pod Role (`P0`–`P7`)** in ESP32 NVS (`Preferences`).
  - Select **Theme Mode:** `AUTO CAN` (tracks headlight bit) / `DAY RACE` / `B5.5 INDIGO`.
  - Live **LEDC PWM Brightness Slider (`20%–100%`)** + **`RESET ALL PEAKS`**.
- **700 ms Long-Press on Any Dial:** Resets Peak-Hold needles/badges with visual ring confirmation and transmits `ACK_MUTE_PEAK` (`0x620 + role`).
- **Synchronized 6 Hz Red Warning Strobe (`lv_layer_top()`):** A 16 px crimson perimeter ring + floating alert pill (`HIGH EGT`, `LOW OIL PSI`, `WMI FAULT`, `CRIT ALARM`, or `NO CAN BUS` if `last_rx > 1000 ms`) flashes synchronously across all 8 pods when critical thresholds breach.

---

## Quick Start: Try It on macOS in 30 Seconds

No ESP32 hardware required—run the full 8-pod cluster natively on Apple Silicon:

```bash
# 1. Install SDL2 & PlatformIO (if not already installed)
brew install sdl2 platformio

# 2. Clone & build the native macOS simulator
git clone https://github.com/lets-ascend/esp32-s3-canbus-round-gauges.git
cd esp32-s3-canbus-round-gauges
pio run -e macos_sim

# 3. Launch the interactive 360x360 round pod!
./.pio/build/macos_sim/program
```

### Interactive Showroom Deck, Keyboard & Mouse Controls

Every control below is **clickable directly on the Simulator's built-in Showroom Control Deck** as well as keyboard-mapped:

| Input | Action |
| :--- | :--- |
| **`V`** | Toggle **8-Pod Live 60 FPS Cockpit Cluster (`4x2` grid)** <-> **Single-Pod Focus** |
| **`H`** | Toggle **Pure 1:1 Hardware Bezel** (hides control deck for clean screen recordings) |
| **`1` – `8`** or **`←` / `→`** | Switch active pod (`Pod 0`–`Pod 7`, or click/double-click any pod in 8-Pod view) |
| **`P`** | Toggle **Auto-Tour Showroom Mode** (cycles across all 8 pods hands-free) |
| **`N`** or **Triple-Click** | Toggle **VW B5.5 Indigo Night Mode** (`#080D29` / `#FF1E1E`) vs **Daylight Race** |
| **`S`** or **Drag Load Bar** | Toggle **Auto WOT Hill-Climb Sweep** vs **Manual Throttle/Boost Scrubber** (`↑`/`↓` arrows) |
| **`A` / `O` / `W` / `C`** | Fault Injectors: **`A`** High EGT, **`O`** Low Oil PSI, **`W`** WMI Fault, **`C`** CAN Dropout (6 Hz strobe) |
| **`D` / `G` / `L` / `R`** | **`D`** Setup Drawer, **`G`** Step Mag-Ride, **`L`** Mark Orin Log, **`R`** Reset Peaks (or 700 ms hold) |
| **`Q` / `Esc`** | Close drawer or quit simulator |

---

## Hardware Target: DFRobot DFR1221 / Waveshare 1.85" Round ESP32-S3

### Supported Hardware Specs
- **MCU:** `ESP32-S3R8` Dual-Core Xtensa LX7 @ 240 MHz, **8 MB Octal PSRAM (`qio_opi`)**, **16 MB QIO Flash**
- **Display:** 1.85" `360x360` Circular IPS TFT, **Sitronix ST77916** over **80 MHz Quad-SPI (QSPI)**
- **Touch & Reset:** **CST816S** Capacitive Touch + **TCA9554** (`0x20`) I2C IO Expander
- **CAN Transceiver:** Any 3.3V-compatible `1 Mbps` transceiver (`SN65HVD230`, `TCAN332`, or `TJA1051T/3`) wired to `GPIO 43` (TX) & `GPIO 44` (RX) — customizable in [`include/board_pins.h`](include/board_pins.h)

### Build & Flash Production Firmware

```bash
# Compile ESP32-S3 firmware (RAM: 7.4% | Flash: 11.3%)
pio run -e dfr1221_s3

# Flash over USB-C
pio run -e dfr1221_s3 -t upload

# Stream 115200-baud USB CDC telemetry & CAN diagnostics
pio device monitor -e dfr1221_s3
```

### Default Pin Mapping (`include/board_pins.h`)

| Peripheral | Signal | ESP32-S3 Pin / Bus | Notes |
| :--- | :--- | :--- | :--- |
| **ST77916 QSPI LCD** | `CS / SCK / D0..D3` | `GPIO 21 / 40 / 46, 45, 42, 41` | `SPI2_HOST` @ `80 MHz`, DMA callback |
| **LCD Backlight** | `BL_PWM` | `GPIO 5` (`LEDC`) | `role * 65 ms` boot cascade (`20–100%`) |
| **Touch + Expander** | `SCL / SDA / TP_INT` | `GPIO 10 / 11 / 4` | `I2C_NUM_0` @ `400 kHz` (`TCA9554 @ 0x20`) |
| **1 Mbps CAN (TWAI)** | `CAN_TX / CAN_RX` | `GPIO 43 / GPIO 44` | Pinned to **Core 0**, HW filter `0x610..0x617` |

---

## 1 Mbps CAN Wire Protocol (`include/mayo_can_1mbps.h`)

All frames use **Standard 11-bit IDs**, **8-byte DLC**, **1-byte packed Little-Endian C structs**, validated at compile time via `static_assert(sizeof(...) == 8)`.

The ESP32-S3 SJA1000 TWAI controller filters `0x610..0x617` in silicon (`acceptance_code = 0x610 << 21`, `acceptance_mask = ~(0x7F8 << 21)`) so unrelated ECU traffic never interrupts the CPU.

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
| `0x620+r` | Event | TX | `mayo_can_pod_cmd_t` | `u8 pod_id`, `u8 cmd_type` (`1`=MagRide, `2`=LogMark, `3`=AckPeak), `u16 cmd_val`, `u32 uptime_ms` |

---

## Repository Layout

```text
├── platformio.ini             # Dual-env build: [env:macos_sim] & [env:dfr1221_s3]
├── include/
│   ├── board_pins.h           # QSPI ST77916, CST816S, TCA9554, LEDC & TWAI CAN pinout
│   ├── lv_conf.h              # LVGL 8.4 config (16-bit RGB565, 60 FPS, Montserrat fonts)
│   ├── mayo_can_1mbps.h       # Shared packed 8-byte CAN structs (ESP32 <-> NXP S32K312)
│   ├── mayo_state.h           # Thread-safe telemetry store, peak-hold & safety alarms
│   └── mayo_hal.h             # Clean cross-platform HAL contract
├── src/
│   ├── main.cpp               # Unified entry point (macOS main() + ESP32 setup()/loop())
│   ├── ui/
│   │   ├── ui_theme.{h,cpp}   # Daylight Motorsport & VW B5.5 Indigo (#080D29/#FF1E1E)
│   │   └── ui_gauges.{h,cpp}  # All 8 circular 360x360 faces, vector overlays & drawer
│   └── hal/
│       ├── hal_macos_sdl.cpp  # SDL2 circular bezel sim + 50 Hz hill-climb physics
│       └── hal_esp32s3.cpp    # Core 0 TWAI 1 Mbps + Core 1 Octal PSRAM QSPI DMA
└── docs/assets/               # Live-exported 8-pod cluster renders
```

---

## License

Released under the [MIT License](LICENSE). Built for track days, hill climbs, and open-source automotive tinkering—PRs and custom ECU CAN profiles welcome!
