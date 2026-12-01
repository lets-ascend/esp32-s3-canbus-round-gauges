# 52 mm Gauge Pod — Schematic Netlist, Pinout & PCB Layout Guide (`Rev 1.0`)

This document is the schematic-capture and PCB layout blueprint for the **52 mm Universal CAN Gauge Pod** (`46.5 mm` circular 4-layer FR4 PCB) built around `ESP32-S3-MINI-1-N8` and `AFI240240A0R-1.3INTM`.

---

## 1. Pre-Fab Datasheet Verification Gate (Mandatory Before KiCad Lock)

Before generating Gerbers for the first prototype run, download the official Orient Display PDF for **`AFI240240A0R-1.3INTM`** (`https://orientdisplay.com/product/1-3-round-ips-240x240-500-nits-afi240240a0r-1-3intm/`) and verify these 5 physical parameters against `J_DISP` in your schematic:

1. **Exact FPC Pin Count & Pitch:** Confirm total pin count (typically `10-pin` or `13-pin`) and pitch (`0.50 mm` vs `0.80 mm`).
2. **Pin 1 Side & Contact Face:** Confirm whether exposed gold FPC fingers face **down** (bottom-contact ZIF) or **up** (top-contact ZIF) when the display active glass faces forward.
3. **Pin-by-Pin Order:** Map `GND`, `LEDK`, `LEDA`, `VCI`, `IOVCC`, `CS`, `SCL`/`SCK`, `SDA`/`MOSI`, `D/C` (`RS`), `RESET`, and optional `TE` / `IM0..IM3` strap pins (`IM[3:0]` must select **4-wire SPI**!).
4. **`IOVCC` Max Voltage:** Confirm `IOVCC` accepts **`3.3 V`** (`V_IOVCC max >= 3.3 V`). If Orient caps `IOVCC` at `2.8 V`, tie `IOVCC` to `2.8V_LCD` and insert a 4-channel level translator (`SN74AXC4T774` / `TXU0304`) on `CS`, `SCK`, `MOSI`, `DC`, `RST`.
5. **Backlight Forward Current/Voltage:** Confirm `2×1` white LED nominal `I_f` (`~40 mA`) and `V_f` (`~3.0–3.2 V`) to finalize `R_BL` (`47 Ω 1% 0805` from `5.0 V`).

---

## 2. `ESP32-S3-MINI-1-N8` GPIO Pin Assignment Matrix

All peripheral pins avoid ESP32-S3 strapping pins (`GPIO0`, `GPIO3`, `GPIO45`, `GPIO46`) and avoid USB OTG (`GPIO19`/`GPIO20`), ensuring glitch-free cold-crank booting and zero conflict with native USB flashing.

| `ESP32-S3` Pin | Net Name | Peripheral / Function | Dir | External Hardware / Pulls |
| :--- | :--- | :--- | :---: | :--- |
| `GPIO10` | `LCD_CS` | `SPI2_HOST` (`FSPICS0`) | Out | `J_DISP` CS (`10 kΩ` pull-up to `3.3V_SYS`) |
| `GPIO11` | `LCD_MOSI` | `SPI2_HOST` (`FSPID`, `40–80 MHz`) | Out | `33 Ω` series damping -> `J_DISP` SDA/MOSI |
| `GPIO12` | `LCD_SCK` | `SPI2_HOST` (`FSPICLK`, `40–80 MHz`) | Out | `33 Ω` series damping -> `J_DISP` SCL/SCK |
| `GPIO13` | `LCD_DC` | Display Data/Command (`RS`) | Out | `J_DISP` D/C |
| `GPIO14` | `LCD_RST` | Display Hardware Reset (Active-Low) | Out | `10 kΩ` pull-up to `3.3V_SYS` -> `J_DISP` RES |
| `GPIO9` | `LCD_TE` | Optional Tearing-Effect Input | In | `J_DISP` TE (leave NC if absent on FPC) |
| `GPIO5` | `LCD_BL_PWM` | `LEDC` Channel 0 (`20 kHz` PWM) | Out | `100 Ω` gate resistor + `10 kΩ` pulldown -> `Q1` (`2N7002K-7`) Gate |
| `GPIO4` | `BTN_USER` | Tactile User Button (Active-Low) | In | `10 kΩ` pull-up + `100 nF` to GND + `SW_USER` + `J_EXT_BTN` |
| `GPIO6` | `CAN_TX` | `TWAI` Controller TX (`1 Mbps`) | Out | `U5` (`TCAN1042HVDRQ1`) Pin 1 (`TXD`) |
| `GPIO7` | `CAN_RX` | `TWAI` Controller RX (`1 Mbps`) | In | `U5` (`TCAN1042HVDRQ1`) Pin 4 (`RXD`) |
| `GPIO8` | `CAN_STB` | Transceiver Standby (`0 = Normal`) | Out | `10 kΩ` pulldown to `GND` -> `U5` Pin 8 (`STB`) |
| `GPIO15` | `LED_DIAG` | Rear Heartbeat / CAN Status LED | Out | `470 Ω` -> `LED_DIAG` (`LTST-C191TBKT`) -> `GND` |
| `GPIO16` | `VBAT_ADC` | Local `12V` Bus Voltage Sense (`ADC2`) | In | `100 kΩ` to `+12V_PROT` / `15 kΩ` to `GND` + `100 nF` (`0–24 V` -> `0–3.13 V`) |
| `GPIO19` | `USB_D_N` | Native USB OTG `D-` | I/O | `D4` (`USBLC6-2SC6`) -> `J_USB` (`B7/A7`) |
| `GPIO20` | `USB_D_P` | Native USB OTG `D+` | I/O | `D4` (`USBLC6-2SC6`) -> `J_USB` (`B6/A6`) |
| `GPIO0` | `BOOT_N` | Strapping Boot Mode (`1 = Flash`) | In | `10 kΩ` pull-up to `3.3V_SYS` + `SW_BOOT` to `GND` |
| `EN` | `CHIP_PU` | Module Reset / Enable | In | `10 kΩ` pull-up to `3.3V_SYS` + `1 µF` to `GND` (`RC` POR delay) |
| `GPIO3, 45, 46` | `NC` | Strapping Pins — Kept Unconnected | — | Do not load; preserves internal strapping defaults |

---

## 3. Complete Sheet-by-Sheet Schematic Netlist

### Sheet 1: Daisy-Chain Bus, Automotive Protection & `5.0 V` Buck (`12V_IN` -> `5V_SYS`)
* **Bus Pass-Through:**
  * `J_IN.1` (`+12V_BUS`) <-> `J_OUT.1` (`+12V_BUS`) via `>= 2.5 mm` wide copper pour (`> 5 A` continuous).
  * `J_IN.2` (`GND`) <-> `J_OUT.2` (`GND`) directly tied to the solid L2 `GND` plane.
* **Local Pod Protection Tap:**
  * Net `+12V_BUS` -> `F1` (`1812L050/60MR`, `60 V / 500 mA` PTC) -> Net `+12V_FUSED`.
  * Net `+12V_FUSED` -> `D1` (`B360A-13-F`, Anode to `+12V_FUSED`, Cathode to `+12V_PROT`).
  * Net `+12V_PROT` <-> `D2` (`SMBJ18CA`, bidirectional TVS to `GND`).
  * Net `+12V_PROT` -> `FB1` (`BLM21PG221SN1D`) -> Net `+12V_BUCK_IN`.
  * Decoupling on `+12V_BUCK_IN`: `C_IN1` (`4.7 µF 100V X7R 1206`), `C_IN2` (`4.7 µF 100V X7R 1206`), `C_IN3` (`100 nF 100V X7R 0603`) placed within `2 mm` of `U2` `VIN`/`GND`.
* **Primary `5.0 V` Buck (`U2` = `LMR36506MSC5RPERQ1`, `2×2 mm` 9-VFQFN):**
  * `VIN` = `+12V_BUCK_IN`, `EN` tied to `VIN` via `100 kΩ` (or `100 kΩ` / `22 kΩ` UVLO divider if `> 6.5 V` turn-on threshold is desired).
  * `BOOT` -> `100 nF 16V X7R` to `SW`.
  * `SW` -> `L1` (`10 µH`, `XAL4030-103MEB`) -> Net `5V_SYS`.
  * `FB/VOUT` -> tied directly to `5V_SYS` (fixed `5.0 V` variant).
  * `VCC` (internal LDO) -> `1 µF 16V X7R` to `GND`.
  * Output bulk on `5V_SYS`: `2× 22 µF 10V X7R 0805` + `100 nF 16V X7R`.

### Sheet 2: Downstream LDO Rails (`3.3V_SYS` & `2.8V_LCD`)
* **`3.3V_SYS` LDO (`U3` = `TLV75533PDBVR`, SOT-23-5):**
  * `IN` (`Pin 1`) & `EN` (`Pin 3`) -> `5V_SYS` + `1 µF 10V X7R` to `GND`.
  * `GND` (`Pin 2`) -> `GND`.
  * `OUT` (`Pin 5`) -> `3.3V_SYS` + `10 µF 10V X7R` + `100 nF 16V X7R`.
  * Optional bench-test diode OR-ing: `D_USB_OR` (`BAT54` / `MBR0520`) from USB-C `VBUS_5V` into `U3.IN` (`5V_SYS` diode-OR) allows **flashing and powering the pod via USB-C alone on your desk without a `12V` bench supply**! *(Include a `MBR0520` Schottky on `VBUS_5V` -> `5V_SYS` and a `MBR0520` from `L1` output -> `5V_SYS` or directly into `U3.IN` so USB never back-feeds the `12V` bus.)*
* **`2.8V_LCD` LDO (`U4` = `AP2112K-2.8TRG1`, SOT-23-5):**
  * `VIN` (`Pin 1`) & `EN` (`Pin 3`) -> `5V_SYS` + `1 µF` to `GND`.
  * `VOUT` (`Pin 5`) -> `2.8V_LCD` + `4.7 µF` + `100 nF` -> `J_DISP` `VCI`.
  * `R_VCI_3V3` (`0 Ω 0603`, DNP by default) bridges `3.3V_SYS` <-> `2.8V_LCD` as an assembly option.

### Sheet 3: `1 Mbps` CAN Transceiver & Split Termination (`CAN_1MBPS`)
* **Stub-Free Bus Topology:**
  * `J_IN.3` (`CAN_H`) <-> `J_OUT.3` (`CAN_H`) -> `L2` (`ACT45B-510-2P-TL003` Pin 1->4) -> Net `CANH_INT`.
  * `J_IN.4` (`CAN_L`) <-> `J_OUT.4` (`CAN_L`) -> `L2` (`ACT45B-510-2P-TL003` Pin 2->3) -> Net `CANL_INT`.
  * *(Note: Place `D3` `SZNUP2105LT1G` on the connector side of `L2` for maximum ESD clamping, or verify layout per TI/NXP app note AN12767: TVS on bus side, CMC between TVS and transceiver.)*
* **Selectable `120 Ω` Split Termination:**
  * `CANH_INT` -> `SW_TERM.1A` -> `SW_TERM.1B` -> `R_TERM1` (`60.4 Ω 1% 0805`) -> Net `CAN_SPLIT`.
  * `CANL_INT` -> `SW_TERM.2A` -> `SW_TERM.2B` -> `R_TERM2` (`60.4 Ω 1% 0805`) -> Net `CAN_SPLIT`.
  * `CAN_SPLIT` -> `C_SPLIT` (`4.7 nF 100V X7R 0603`) -> `GND`.
* **Transceiver (`U5` = `TCAN1042HVDRQ1`, SOIC-8):**
  * `Pin 1 (TXD)` <- `GPIO6` (`CAN_TX`)
  * `Pin 2 (GND)` -> `GND`
  * `Pin 3 (VCC)` <- `5V_SYS` + `100 nF` + `1 µF` close to pin
  * `Pin 4 (RXD)` -> `GPIO7` (`CAN_RX`)
  * `Pin 5 (VIO)` <- `3.3V_SYS` + `100 nF` close to pin
  * `Pin 6 (CANL)` <-> `CANL_INT`
  * `Pin 7 (CANH)` <-> `CANH_INT`
  * `Pin 8 (STB)` <- `GPIO8` (`CAN_STB`) + `10 kΩ` pulldown to `GND`

### Sheet 4: USB-C Flash/Debug (`USB4105-GF-A`)
* `VBUS` (`A4/B4/A9/B9`) -> `D4` (`USBLC6-2SC6` Pin 5) + `1 µF` -> `MBR0520` Schottky -> `3.3V` LDO input (`U3.IN`) for bus-less bench flashing.
* `CC1` (`A5`) -> `5.1 kΩ 1%` -> `GND`; `CC2` (`B5`) -> `5.1 kΩ 1%` -> `GND`.
* `D+` (`A6/B6`) -> `D4` -> `GPIO20` (`USB_D_P`); `D-` (`A7/B7`) -> `D4` -> `GPIO19` (`USB_D_N`).
* `SHIELD` pads -> `1 MΩ // 4.7 nF 100V` to `GND` (or direct chassis/GND stitch).

### Sheet 5: Display FPC (`J_DISP`) & Backlight MOSFET (`Q1`)
* `J_DISP.LEDA` <- `5V_SYS` -> `R_BL` (`47 Ω 1% 0805`) -> `LEDA` (`~40 mA`).
* `J_DISP.LEDK` -> `Q1` (`2N7002K-7`) Drain (`Pin 3`).
* `Q1` Source (`Pin 2`) -> `GND`; `Q1` Gate (`Pin 1`) <- `100 Ω` <- `GPIO5` (`LCD_BL_PWM`) + `10 kΩ` to `GND`.
* `J_DISP.VCI` <- `2.8V_LCD` + `1 µF` + `100 nF`.
* `J_DISP.IOVCC` <- `3.3V_SYS` + `100 nF` *(subject to Section 1 Gate #4 check)*.
* `J_DISP.IM[x]` strap pins -> Hard-strapped per Orient datasheet for **4-line SPI**.

---

## 4. 4-Layer `46.5 mm` Ø Circular PCB Layout & DFM Rules

* **Board Outline:** `46.50 mm` diameter circle, `1.6 mm` FR4 (`Tg150+` recommended for dash heat), **ENIG** finish (for `0.5 mm` FPC ZIF + `2×2 mm` QFN flatness).
* **4-Layer Stackup:**
  * **L1 (Top — Cockpit-Facing):** `J_DISP` FPC slot/ZIF, minimal passives (keeps display flush on PCB front face; route FPC slot if panel folds behind PCB).
  * **L2 (Inner GND):** Unbroken solid `GND` reference plane (critical for `80 MHz` SPI signal integrity and `2.2 MHz` buck EMI).
  * **L3 (Inner Power):** Split `5V_SYS` & `3.3V_SYS` planes + `+12V_BUS` pass-through pour (`>= 2.5 mm` width).
  * **L4 (Bottom — Rear-Facing):** `ESP32-S3-MINI-1-N8`, `LMR36506`, `TLV75533`, `AP2112K-2.8`, `TCAN1042HV`, `J_IN`, `J_OUT`, `J_USB`, `SW_USER`, `SW_TERM`, `SW_BOOT`.
* **Critical Layout Constraints:**
  1. **ESP32-S3 Antenna Keepout:** Position `ESP32-S3-MINI-1-N8` with its PCB antenna edge flush against the `46.5 mm` perimeter and clear all copper on L1/L2/L3/L4 underneath the antenna keepout zone (`>= 5 mm` clear of `J_IN`/`J_OUT` metal shells).
  2. **`LMR36506` Hot Loop:** Place `4.7 µF` input caps (`C_IN1/C_IN2`) and `L1` (`XAL4030`) directly adjacent to `VIN`/`SW`/`GND` on L4 with `4×` `0.3 mm` thermal vias stitching `GND` to L2.
  3. **CAN Differential Pair:** Route `CANH_INT` and `CANL_INT` tightly coupled (`0.25 mm` trace / `0.20 mm` gap, `~120 Ω` diff impedance over L2/L3 reference) directly from `J_IN`/`J_OUT` through `D3` -> `L2` -> `U5` (`< 15 mm` total stub length).
  4. **Mounting Holes:** `3×` `2.7 mm` unplated/plated holes for `M2.5` screws on a `41.5 mm` bolt circle diameter (`BCD`), `4.0 mm` copper keepout around screw heads.
