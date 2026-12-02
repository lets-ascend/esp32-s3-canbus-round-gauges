# 52 mm Universal CAN Gauge Pod — Hardware Design Specification (`Rev 1.0`)

**Target Display:** Orient Display **`AFI240240A0R-1.3INTM`** (`1.3"` Round `240×240` IPS, `500 nits`, Anti-Glare, `GC9A01`)  
**Target MCU:** Espressif **`ESP32-S3-MINI-1-N8`** (`240 MHz` Dual-Core LX7, `8 MB` Flash, `512 KB` SRAM)  
**Target Bus:** Isolated `1 Mbps` Classical CAN (`TCAN1042HVDRQ1`), Direct `12V` Automotive Input (`LMR36506MSC5RPERQ1`)  
**Mechanical Form Factor:** Industry-Standard **`52.0 mm` (`2-1/16"`)** Gauge Cup & Anodized Sun-Hood Bezel

> **Firmware Target Compatibility Note:** This specification and [`SCHEMATIC_NETLIST_AND_PINOUT.md`](SCHEMATIC_NETLIST_AND_PINOUT.md) describe the custom `52 mm` Rev 1.0 production PCB (`MAYO_BOARD_POD_52MM_REV1` in [`include/board_pins.h`](../include/board_pins.h)). The current default PlatformIO target (`[env:dfr1221_s3]`) builds for the DFRobot `DFR1221` dev prototype (`ESP32-S3R8`, `360×360` ST77916 QSPI Touch, `GPIO43`/`GPIO44` CAN).

---

## 1. Display Subsystem (`AFI240240A0R-1.3INTM`)

### 1.1 Panel Selection Rationale
Three `1.3"` round `240×240` IPS modules were evaluated against automotive cockpit visibility, `52 mm` pod packaging, and 12-pod cluster BOM cost:

| Parameter | **`AFI240240A0R-1.3INTM`** (Selected) | `DLC-T1.3CDS#1-OT` | `DLC-T1.3CDS#1` |
| :--- | :--- | :--- | :--- |
| **Active Area / Resolution** | `32.40 mm` Ø / `240×240` RGB | `32.40 mm` Ø / `240×240` RGB | `32.40 mm` Ø / `240×240` RGB |
| **Outline Dimensions** | `35.60 × 38.10 × 1.57 mm` | `47.50 × 47.50 × 2.68 mm` | `35.60 × 37.74 mm` |
| **Luminance / Finish** | **`500 cd/m²` (nits), Anti-Glare** | `300–350 cd/m²` (glossy cover glass) | `300–350 cd/m²` |
| **Driver IC / Interface** | `GC9A01` / 4-Line SPI or 8-bit MCU | `GC9A01` / 4-Line SPI | `GC9A01` / 4-Line SPI |
| **Touch Panel** | None (uses tactile button + CAN pod) | Capacitive (`FT3267` I²C) | None |
| **Operating Temp** | `-20°C` to `+70°C` | `-20°C` to `+70°C` | `-20°C` to `+70°C` |
| **Est. Qty-1 Price (12-Pod Cost)** | **`$9.17` (`$110.04`)** | `~$30.77` (`~$369.24`) | `~$17.97` (`~$215.64`) |

The `AFI240240A0R-1.3INTM` delivers **+43% to +67% higher luminance** with an **anti-glare polarizer** at **less than 1/3 the cost** of the `-OT` touch module. Replacing fragile on-glass touch on a `32.4 mm` circle with a rear/bezel tactile switch plus an external glove-friendly CAN switch pod also improves race-gloved usability.

### 1.2 Display Interface & Power Architecture
* **Bus Mode:** **4-Wire SPI (`SPI2_HOST` @ `40–80 MHz` DMA)**. Although the `GC9A01` on `AFI240240A0R-1.3INTM` supports both 4-line SPI and 8-bit parallel MCU mode, 4-line SPI at `40 MHz`–`80 MHz` transfers a full `240×240×16-bit` (`115.2 KB`) frame in **`~11.5–23 ms`** (and partial dirty-region updates in `< 3 ms`), leaving plenty of GPIOs free on `ESP32-S3-MINI-1-N8`.
* **Analog Core Rail (`VCI = 2.8 V`):** Orient Display specifies `VCI` at `2.8 V` typical (`2.5–3.3 V` range). Dedicated `AP2112K-2.8TRG1` (`2.8 V / 600 mA` SOT-23-5) provides a clean low-noise `2.8 V` rail, with an optional `0 Ω` DNP jumper (`R_VCI_3V3`) to `3.3 V` if desired.
* **Logic I/O Rail (`IOVCC = 3.3 V`):** Connected to `3.3 V` so SPI signals (`CS`, `SCK`, `MOSI`, `DC`, `RST`) match the `ESP32-S3` `3.3 V` GPIO domain directly without level shifters.
  > **PRE-FAB VERIFICATION GATE:** Before finalizing the KiCad schematic/PCB, download the official Orient Display `AFI240240A0R-1.3INTM` PDF datasheet and confirm: (1) exact FPC pin count & pitch (`0.5 mm` vs `0.8 mm`), (2) top-contact vs bottom-contact ZIF orientation, (3) Pin 1 numbering direction, and (4) `IOVCC` absolute max rating `>= 3.3 V` (if `IOVCC` is strictly `1.8 V–2.8 V`, add a `TXB0106` / `SN74AXC4T774` level shifter or drop `VCI`/`IOVCC` appropriately).
* **Backlight Drive (`LEDA` / `LEDK`, `2×1` White LEDs, `~40 mA`):**
  * `LEDA` powered from the `5.0 V` buck rail through a precision `47 Ω 1% 0805` current-limiting resistor (`(5.0 V - 3.1 V_f) / 47 Ω ≈ 40.4 mA`, `0.077 W` dissipation — well within `1/4 W` `0805` rating).
  * `LEDK` switched to `GND` via low-side N-channel MOSFET **`2N7002K-7`** (`60 V / 380 mA`, SOT-23) driven by `GPIO5` (`LEDC` PWM at **`20 kHz`**, 10-bit resolution).
  * Supports the firmware's `role × 45 ms` (`0–495 ms`) staggered boot cascade and smooth night-mode dimming (`20%–100%`) triggered by CAN frame `0x617` Bit 0 (`MAYO_SYS_FLAG_HEADLIGHTS`).

---

## 2. MCU Core (`ESP32-S3-MINI-1-N8`)

* **Dual-Core Partitioning (Matches Existing Firmware Architecture):**
  * **Core 0:** Native ESP-IDF TWAI `1 Mbps` CAN task with SJA1000 hardware acceptance filter (`0x610..0x61F` via mask `0x7F0`) and automatic Bus-Off self-healing recovery.
  * **Core 1:** LVGL `8.4` render engine + `SPI2_HOST` DMA flush + `20 kHz` LEDC backlight PWM + debounced button/gesture handler.
* **RAM & Flash Budget Without External PSRAM:**
  * Moving from `360×360` (`259.2 KB` full frame) to **`240×240` (`115.2 KB` full frame)** allows LVGL double-buffered DMA strip rendering directly inside the `ESP32-S3-MINI-1-N8`'s **`512 KB` internal SRAM** (e.g., `2× 240 × 40 × 2 B = 38.4 KB` total draw buffer) — faster than external SPI/OPI PSRAM and eliminates PSRAM pin conflicts.
  * If future firmware requires a full-frame `240×240` PSRAM canvas, `ESP32-S3-MINI-1-N4R2` (`4 MB` Flash / `2 MB` Quad PSRAM) is footprint-compatible.
* **Native USB-C (`USB4105-GF-A`):**
  * Wired directly to `GPIO19` (`USB_D-`) and `GPIO20` (`USB_D+`) with `5.1 kΩ` `CC1`/`CC2` pulldowns and `USBLC6-2SC6` ESD array.
  * Eliminates an external USB-to-UART bridge IC and permits direct field firmware updates and `115200`-baud serial diagnostics from the rear of the pod.

---

## 3. Direct 12V Automotive Power Front-End (ISO 7637-2)

Each pod accepts raw vehicle ignition power (`+12V_IGN`, `9 V–16 V` nominal, `6 V` cold crank, up to `60 V` load-dump transients) on a **4-wire daisy-chain bus**.

### 3.1 Bus Pass-Through vs. Local Tap Topology
```text
J_IN (Pin 1: +12V_BUS) ══════[ >=2.5mm Copper Pour, >5A ]══════ J_OUT (Pin 1: +12V_BUS)
                            │
                            ├──[ F1: 1812L050/60MR (60V 500mA PTC) ]
                            ├──[ D1: B360A-13-F (60V 3A Schottky) ]
                            ├──[ D2: SMBJ18CA (Bidirectional TVS, 29.2V Clamp) ]
                            ├──[ FB1: BLM21PG221SN1D + 2x 4.7uF 100V X7R ]
                            │
                            ▼
                      LMR36506MSC5RPERQ1 (65V In -> Fixed 5.0V / 600mA Buck)
                            ├──► 5.0V_SYS (TCAN1042HV VCC + LCD Backlight)
                            ├──► TLV75533PDBVR -> 3.3V_SYS (ESP32-S3 + CAN VIO + LCD IOVCC)
                            └──► AP2112K-2.8TRG1 -> 2.8V_LCD (LCD VCI)
```
* **Why tap after the pass-through:** A local short on Pod #3 trips only Pod #3's `1812L050/60MR` (`60 V / 500 mA` PTC) — Pods #4 through #11 keep running uninterrupted.
* **60V-Rated Front-End:** Using `1812L050/60MR` (`60 V`), `B360A-13-F` (`60 V`), `SMBJ18CA` (`29.2 V` clamp), `100 V` X7R input capacitors, and TI **`LMR36506MSC5RPERQ1`** (`3 V–65 V` operating, `70 V` transient) keeps every single component on the raw `+12V_IGN` side safely above worst-case alternator load-dump and reverse-battery faults.

### 3.2 Pod Power Budget (`13.8 V` Vehicle Bus)
| Load Rail | Typical Current | Peak Current (Wi-Fi/BLE + 100% BL) |
| :--- | :--- | :--- |
| `3.3 V` (`ESP32-S3` active + `TCAN1042HV` VIO) | `~110 mA` (`0.36 W`) | `~240 mA` (`0.79 W`) |
| `2.8 V` (`AFI240240A0R-1.3INTM` logic/panel) | `~15 mA` (`0.04 W`) | `~25 mA` (`0.07 W`) |
| `5.0 V` (Backlight `2×1` LEDs + `TCAN1042HV` VCC) | `~55 mA` (`0.28 W`) | `~105 mA` (`0.53 W`) |
| **Total 5.0 V Buck Load (incl. LDO losses)** | **`~180 mA` (`0.90 W`)** | **`~370 mA` (`1.85 W`)** |
| **Input Current @ `13.8 V` (~85% Buck Eff.)** | **`~77 mA` (`1.06 W`)** | **`~158 mA` (`2.18 W`)** |
| **All 12 Pods Combined @ `13.8 V`** | **`~0.92 A` (`12.7 W`)** | **`~1.90 A` (`26.2 W`)** |

* **Fuse Sizing:** A single **`5 A` Mini Blade Fuse** at the vehicle `+12V_IGN` tap comfortably protects the entire 12-pod cluster + External Cockpit Switch Pod (`< 2.1 A` combined peak) with `> 2.3×` headroom.
* **Staggered Inrush Control:** Firmware keeps `GPIO5` backlight PWM at `0%` for `pod_role × 45 ms` (`0 ms` on Pod 0 up to `495 ms` on Pod 11), spreading startup current across half a second.

---

## 4. `1 Mbps` Automotive CAN Bus Interface

* **Transceiver:** **TI `TCAN1042HVDRQ1`** (AEC-Q100, `±70 V` bus fault protected, `5.0 V` `VCC` for full differential drive swing, `3.3 V` `VIO` for direct ESP32-S3 interface, `STB` pin pulled low via `10 kΩ` or controlled by `GPIO8`).
* **EMI & ESD:** **TDK `ACT45B-510-2P-TL003`** (`51 µH` automotive CAN common-mode choke) + **onsemi `SZNUP2105LT1G`** (`44 V` dual CAN TVS array) placed within `5 mm` of the Molex headers.
* **Selectable Split Termination (`SW_TERM`):**
  * Two `60.4 Ω 1% 0805` resistors in series across `CAN_H` and `CAN_L` with a `4.7 nF 100 V X7R` capacitor from the center tap to `GND` (`RC` common-mode noise sink).
  * Enabled via 2-position SMD DIP switch **`SW_TERM` (`219-2MST`)**: **OFF** on Pods `0..10`, **ON** on **Pod `11`** (End B of the linear bus; the Sensor Hub provides End A `120 Ω`).
* **Daisy-Chain Connectors:** Two **Molex Micro-Fit 3.0 4-Pin Right-Angle Headers (`43650-0400`)** (`J_IN` and `J_OUT`) positioned at the bottom/rear edge of the PCB so `CAN_H`/`CAN_L` pass directly across `< 15 mm` of PCB trace with zero long stub.

---

## 5. Tactile User Input (`GPIO4` + Optional Bezel Extension)

Since `AFI240240A0R-1.3INTM` has no touchscreen, every pod includes a rear tactile switch (`SW_USER` = `PTS645SM43SMTR92 LFS`) plus a `2-pin` solder pad / JST-SH header (`J_EXT_BTN`) wired in parallel to `GPIO4` (`10 kΩ` pull-up + `100 nF` debounce + ESD diode) so you can mount a flush front-bezel micro-switch if desired:

| Gesture on Pod Button (`GPIO4`) | Action in Firmware | CAN Output |
| :--- | :--- | :--- |
| **Short Click (`< 300 ms`)** | Cycle to next gauge face (`0..11`) | None (local view change) |
| **Double Click** | Toggle Theme (`Auto CAN` / `Daylight` / `VW B5.5 Night`) | Saved to NVS |
| **Hold (`700 ms – 2.5 s`)** | Reset Peak-Hold & Mute Alarm (or Trigger Local Anomaly Tag) | `0x620 + role` (`cmd_type = 3` or `4`) |
| **Very Long Hold (`> 3.5 s`)** | Enter Pod Role Config (`0..11`), short click steps role, hold saves | Saves `pod_role` in NVS (`0x620+role` + `role*45ms`) |

For live **momentary anomaly logging (`cmd_type = 4`)** while driving at 100+ MPH with racing gloves, the dedicated **External Cockpit Anomaly/Mode Switch Pod** (see [`SENSOR_HUB_AND_CAN_ARCHITECTURE.md`](SENSOR_HUB_AND_CAN_ARCHITECTURE.md)) puts a large guarded red button on the steering wheel or center console.

---

## 6. `52 mm` (`2-1/16"`) Mechanical Enclosure & Optical Stackup

### 6.1 How the `1.3"` Panel Centers Inside an Industry-Standard `52 mm` Pod
A `52 mm` automotive gauge hole fits a **`51.6 mm` OD barrel**. Inside that `47.5 mm` ID barrel sits our `46.5 mm` Ø circular PCB and the `35.6 × 38.1 mm` Orient panel. A machined **matte-black anodized aluminum chamfered sun-hood bezel** bridges from the `57.0 mm` outer flange down to the exact `32.4 mm` circular active area — concealing the panel perimeter and FPC tail while creating an anti-glare motorsport shroud:

```text
                       ◄────────── 57.0 mm Bezel Flange OD ──────────►
                           ◄───── 32.4 mm Viewing Aperture ─────►
                        ┌──┐                                    ┌──┐
   Front (Cockpit) ─────┤  ╲  45° Anti-Glare Sun-Hood Bezel     ╱  ├─────
                        │   ╲__________________________________╱   │  1.0mm AR Lens
                        │   │░░░░░ 35.6x38.1mm LCD Module ░░░░░│   │  (1.57mm thick)
                        │   └───────────┬──────┬───────────────┘   │
   Dash Panel (52.0mm) ─┤               │ FPC  │                   ├─
                        │   ┌───────────┴──────┴───────────────┐   │
                        │   │   46.5mm Ø 4-Layer Pod PCB       │   │
                        │   │ [ESP32-S3] [LMR36506] [TCAN1042] │   │
                        │   └────┬──────────────┬─────────┬────┘   │
                        │        │ J_IN/J_OUT   │ USB-C   │ SW_USR │
                        └────────┴──────────────┴─────────┴────────┘
                       ◄───────────── 51.6 mm Barrel OD ─────────────►
                                 Total Depth Behind Bezel: ~32 mm
```

### 6.2 Mechanical Dimension Table
| Feature | Dimension | Notes |
| :--- | :--- | :--- |
| **Front Bezel Flange OD** | `57.0 mm` | `2.5 mm` radial overlap around `52.0 mm` dash cutout |
| **Bezel Viewing Aperture** | `32.4 mm` Ø | Matches `AFI240240A0R-1.3INTM` active area (`±0.15 mm` chamfer) |
| **Bezel Sun-Hood Recess** | `4.5 mm` deep | `45°` matte-black anodized aluminum (`6061-T6`), optional laser-etched ticks |
| **Protective Cover Lens** | `38.0 mm` Ø × `1.0 mm` | Optional AR-coated polycarbonate or borosilicate glass over `0.5 mm` silicone O-ring |
| **Barrel Outer Diameter** | `51.6 mm` | Slip-fits standard `52.0 mm` (`2-1/16"`) dash/A-pillar/triple-pod cups |
| **Barrel Inner Diameter** | `47.5 mm` | `0.5 mm` radial clearance around `46.5 mm` Ø PCB |
| **Circular PCB Diameter** | `46.5 mm` Ø | `3× M2.5` mounting standoffs on `41.5 mm` BCD (`120°` spacing) |
| **Behind-Dash Depth** | `~32.0 mm` | Clears dash crossbars while leaving room for right-angle Micro-Fit plugs |
| **Rear Cutouts** | `USB-C`, `J_IN`, `J_OUT`, `SW_TERM`, `SW_USER` | Recessed rear access cap or sealed grommet slots |
| **Housing Material** | **`ASA`** or **`PA12-CF`** (Carbon Nylon) | Heat deflection `> 100–170°C` for summer windshield sun (**do NOT use PLA or PETG**) |
| **Dash Retention** | Standard `52 mm` U-Bracket (`2× M4`) | Uses two `M4` brass heat-set inserts in the rear cup |
