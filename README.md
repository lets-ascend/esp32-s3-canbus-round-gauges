# MAYO-8POD-HMI — Pikes Peak 2004 VW Passat B5.5 TDI 8-Gauge Cluster

Production dual-target **LVGL 8.4** + **1 Mbps Classical CAN (TWAI)** firmware and native Apple Silicon **macOS SDL2 Simulator** for the 8-pod **DFRobot DFR1221** circular touchscreen cockpit cluster in **"Mayo"** (2004 VW Passat B5.5 Compound-Turbo 1.9L PD TDI hill-climb build).

---

## 1. Hardware & Dual-Target Architecture

| Component | Specification |
| :--- | :--- |
| **Display Pods (x8)** | DFRobot **DFR1221** — ESP32-S3R8 (240 MHz dual-core Xtensa LX7, **8 MB Octal PSRAM**, **16 MB QIO Flash**) |
| **Round IPS Panel** | 1.85" **360x360** Sitronix **ST77916** QSPI @ 80 MHz (`RGB565` PSRAM double-buffered) |
| **Capacitive Touch** | **CST816S** I2C (`400 kHz`) + **TCA9554** (`0x20`) IO Expander hardware reset |
| **CAN Subnet** | Isolated **1 Mbps Classical CAN** (`GPIO_NUM_43` TX / `GPIO_NUM_44` RX, configurable in `include/board_pins.h`) |
| **Safety Gateway** | **NXP S32K312** (`FlexCAN2`) broadcasting `0x610..0x617` at **50 Hz**; receiving pod commands at `0x620 + pod_role` |
| **ESP32-S3 Core Split** | **Core 0:** Native ESP-IDF `driver/twai.h` (HW acceptance filter `0x610..0x617` + auto Bus-Off recovery)<br>**Core 1:** LVGL 8.4 60 FPS UI with dirty-flag delta checking + `role * 65 ms` staggered backlight cascade |

---

## 2. Quick Start: Build & Run Commands

### A. Native Apple Silicon macOS Simulator (`[env:macos_sim]`)

Ensure SDL2 is installed via Homebrew:

```bash
brew install sdl2
```

Compile and launch the 360x360 circular-bezel simulator:

```bash
# Build native macOS binary
pio run -e macos_sim

# Launch interactive 360x360 round pod simulator
./.pio/build/macos_sim/program
```

#### Simulator Controls & Touch Gestures
- **`Keys 1`–`8`**: Switch active simulated pod (`Pod 0`–`Pod 7`, sets `0x620 + role` TX ID and scrolls to tile)
- **`Key N`** (or **Triple-Click**): Toggle authentic **VW B5.5 Indigo Night Mode** (`#080D29` Indigo / `#FF1E1E` Crimson) vs **Daylight Motorsport**
- **`Key A`**: Toggle **Critical Red 6 Hz Warning Strobe** (`HIGH EGT` / `CRIT ALARM`)
- **`Key S`**: Toggle automated **Pikes Peak 6-Gear Compound-Turbo WOT Sweep** vs staging-line idle
- **`Key D`** (or **Pull Down from Top Bezel**): Open/close translucent **Pod Setup Quick-Drawer**
- **`Key R`** (or **700 ms Long-Press** on any gauge): Reset Peak-Hold values and transmit `0x620+role` `ACK_MUTE_PEAK`
- **Mouse Drag Left / Right**: Smooth 60 FPS horizontal pan across all 8 gauge tiles

---

### B. ESP32-S3 DFR1221 Production Firmware (`[env:dfr1221_s3]`)

```bash
# Compile production firmware (16MB QIO Flash + 8MB Octal PSRAM)
pio run -e dfr1221_s3

# Flash a connected DFR1221 unit over USB-C
pio run -e dfr1221_s3 -t upload

# Open 115200-baud USB CDC serial monitor
pio device monitor -e dfr1221_s3
```

> **Assigning Pod Roles (`Pod 0`–`Pod 7`):** Every DFR1221 flashes the **exact same binary**. After flashing, swipe down from the top bezel to open **Pod Setup**, tap **`P0`..`P7`**, and the pod permanently stores its role in ESP32-S3 NVS (`Preferences`), setting its boot tile, `role * 65 ms` backlight stagger, and `0x620 + role` CAN TX ID.

---

## 3. 1 Mbps CAN Protocol Summary (`include/mayo_can_1mbps.h`)

| CAN ID | Rate | Dir | 8-Byte Packed Payload (Little-Endian) |
| :--- | :--- | :--- | :--- |
| `0x610` | 50 Hz | RX | `boost_total_x10`, `boost_lp_x10`, `baro_kpa_x10`, `iat_f_x10` |
| `0x611` | 50 Hz | RX | `egt_hp_f`, `egt_lp_f`, `interstage_f`, `rpm` |
| `0x612` | 50 Hz | RX | `oil_psi_x10`, `oil_temp_f`, `coolant_f`, `batt_mv` |
| `0x613` | 50 Hz | RX | `lambda_x1000`, `tandem_psi_x10`, `lift_psi_x10`, `fuel_temp_f` |
| `0x614` | 50 Hz | RX | `wmi_duty_pct`, `wmi_tank_pct`, `wmi_flow_cc_min`, `propane_psi`, `nitrous_psi` |
| `0x615` | 50 Hz | RX | `trans_01e_f`, `rear_diff_f`, `speed_mph_x10`, `gear`, `wheel_slip_pct` |
| `0x616` | 50 Hz | RX | `coil_20ma[4]` (`FL,FR,RL,RR`), `ride_mm[4]` (`FL,FR,RL,RR`) |
| `0x617` | 50 Hz | RX | `lat_g_x100`, `lon_g_x100`, `sector_delta_cs`, `susp_ai_mode`, `sys_flags` |
| `0x620+r` | Event | TX | `pod_id`, `cmd_type` (`1`=Step Mag-Ride, `2`=Mark Orin Log, `3`=Ack/Reset Peak), `cmd_val`, `uptime_ms` |
