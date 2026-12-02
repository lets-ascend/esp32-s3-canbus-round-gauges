# Hardware Engineering Package — `52 mm` CAN Gauge System (`Rev 1.0`)

Complete hardware architecture, schematic netlist, signal-conditioning sensor hub, wiring harness, and DigiKey/LCSC BOMs for building the physical **12-Pod `1 Mbps` CAN Gauge Cluster** around the Orient Display **`AFI240240A0R-1.3INTM`** (`1.3"` `240×240` `500-nit` Anti-Glare IPS) inside industry-standard **`52 mm` (`2-1/16"`)** housings.

---

## System Architecture

```mermaid
flowchart LR
    subgraph Engine["Vehicle Sensors & Optional ECU"]
        SENS["0.5-4.5V Pressure (Boost/Oil/EMP/Fuel/Prop/N2O)\nK-Type EGT • NTC Temps • WMI Flow • 12V Flags"]
        ECU["Optional OEM/Standalone ECU CAN + CAN Wideband"]
    end

    subgraph Hub["CAN Sensor Hub / S32K312 Gateway (120Ω End A)"]
        COND["Protected 5V_SENS • ADS1115 • MAX31856 • ICM-42688-P • TLP291-4"]
        HUBMCU["Dual-CAN MCU (CAN1 ECU <-> CAN2 1 Mbps Subnet @ 50 Hz)"]
        COND --> HUBMCU
    end

    SENS --> COND
    ECU <-->|"CAN1"| HUBMCU

    subgraph Cabin["4-Wire 12V + 1 Mbps CAN Daisy-Chain (Molex Micro-Fit 3.0)"]
        P0["Pod 0..10\n52mm Gauge Pods\n(SW_TERM = OFF)"]
        P11["Pod 11\n52mm Gauge Pod\n(SW_TERM = ON, 120Ω End B)"]
        SW["Cockpit Switch Pod\nGuarded [! ANOM] + Mode\n(TX 0x62B)"]
        P0 --> P11 --> SW
    end

    HUBMCU <==>|"+12V_IGN, GND, CAN_H, CAN_L\n0x610..0x618 RX / 0x620..0x62B TX"| P0
```

---

## Key Architecture Decisions

| Decision Area | Selected Solution | Why |
| :--- | :--- | :--- |
| **Display Panel** | Orient **`AFI240240A0R-1.3INTM`** (`1.3"`, `240×240`, `GC9A01` SPI) | **`500 nits` + Anti-Glare** at **`$9.17`/unit** (`$110.04` for 12 pods vs `~$369` for `DLC-T1.3CDS#1-OT` at `300–350 nits`) |
| **`52 mm` Fitment** | `51.6 mm` OD barrel + CNC `6061-T6` sun-hood bezel (`32.4 mm` aperture) | Centers `1.3"` active circle cleanly in any `52 mm` (`2-1/16"`) dash/A-pillar pod while hiding the `35.6×38.1 mm` glass & FPC |
| **Pod MCU** | Espressif **`ESP32-S3-MINI-1-N8`** (`8 MB` Flash, `512 KB` SRAM) | Dual-core (`Core 0` TWAI CAN, `Core 1` LVGL + `SPI2` DMA); `240×240` double-buffered strips fit in fast internal SRAM |
| **Pod Power** | Direct `12 V` Automotive (`LMR36506MSC5RPERQ1` `65 V` Buck + `SMBJ18CA` + `60 V` PTC) | Single 4-wire daisy-chain (`+12V_IGN`, `GND`, `CAN_H`, `CAN_L`); local pod fault never kills downstream pods |
| **CAN Transceiver** | TI **`TCAN1042HVDRQ1`** + **`ACT45B-510-2P-TL003`** + **`SZNUP2105LT1G`** | AEC-Q100 `±70 V` bus fault protection, `5 V` bus drive + `3.3 V` `VIO`, `SW_TERM` DIP for `120 Ω` split termination |
| **Driver Input** | Rear/Bezel Tactile Button (`GPIO4`) + External CAN Switch Pod | Reliable with racing gloves; eliminates fragile on-glass touch on a `32.4 mm` screen |

---

## Hardware Target Matrix (Dev Prototype vs. Custom Rev 1.0 PCB)

| Hardware Target | MCU & Display | Input & CAN Pinout (`include/board_pins.h`) | Status |
| :--- | :--- | :--- | :--- |
| **Dev Prototype (`[env:dfr1221_s3]`)** | DFRobot **`DFR1221`** (`ESP32-S3R8`, `1.85"` `360×360` `ST77916` QSPI IPS) | `CST816S` capacitive touch (`GPIO4` INT, `GPIO10/11` I²C); `TWAI` CAN `GPIO43` TX / `GPIO44` RX | **Default firmware build target today** |
| **Custom `52 mm` Rev 1.0 PCB (`MAYO_BOARD_POD_52MM_REV1`)** | **`ESP32-S3-MINI-1-N8`** + Orient **`AFI240240A0R-1.3INTM`** (`1.3"` `240×240` `GC9A01` SPI2) | Rear/Bezel tactile button (`GPIO4`, no touch); `TCAN1042HV` CAN `GPIO6` TX / `GPIO7` RX / `GPIO8` STB | **Schematic/BOM ready; gated on Orient FPC datasheet** |

---

## Cost & Power Budget Roll-Up

### Estimated BOM Cost (Qty-1 / Small-Batch Prototype Pricing)
| Subsystem | BOM File | Est. Cost |
| :--- | :--- | :---: |
| **1× `52 mm` Gauge Pod** (Electronics + Display + 4L PCB) | [`BOM_POD_52MM.csv`](BOM_POD_52MM.csv) | **`$31.50`** |
| **1× `52 mm` Housing Allowance** (CNC Bezel + ASA/PA12-CF Cup + Lens) | [`BOM_POD_52MM.csv`](BOM_POD_52MM.csv) | **`$14.00`** |
| **Complete `52 mm` Pod Total (×1 / ×12 Pods)** | [`BOM_POD_52MM.csv`](BOM_POD_52MM.csv) | **`$45.50` / `$546.00`** |
| **CAN Sensor Hub** (`Dual CAN`, `3× ADS1115`, `2× MAX31856`, `IMU`, `Deutsch`) | [`BOM_SENSOR_HUB_AND_HARNESS.csv`](BOM_SENSOR_HUB_AND_HARNESS.csv) | **`$123.50`** |
| **External Cockpit Anomaly / Mode Switch Pod** (`ESP32-C3` + IP67 Switches) | [`BOM_SENSOR_HUB_AND_HARNESS.csv`](BOM_SENSOR_HUB_AND_HARNESS.csv) | **`$35.12`** |
| **12-Pod Daisy-Chain Wiring Harness** (Molex Micro-Fit 3.0, TXL, Fuse) | [`BOM_SENSOR_HUB_AND_HARNESS.csv`](BOM_SENSOR_HUB_AND_HARNESS.csv) | **`$87.40`** |
| **Enthusiast Install Kit** (`OBD-II` Plug, `0FHA0200Z` `5A` Fuse-Tap, `DTM06-4S`, `M6` Lugs) | [`BOM_SENSOR_HUB_AND_HARNESS.csv`](BOM_SENSOR_HUB_AND_HARNESS.csv) | **`$20.64`** |
| **Core Hardware Total (12 Pods + Sensor Hub + Switch Pod + Harness + Kit)** | *Excludes external engine-bay sensors* | **`$812.66`** |
| **Reference External Sensors** (Wideband + `2×` EGT + `7×` Pressure + `6×` NTC) | [`BOM_SENSOR_HUB_AND_HARNESS.csv`](BOM_SENSOR_HUB_AND_HARNESS.csv) | **`$718.00`** |
| **Turnkey Grand Total (with all reference sensors)** | Both BOM CSVs | **`$1,530.66`** |

### Power Budget (`13.8 V` Vehicle Bus)
* **Per Pod:** `~1.06 W` typical (`~77 mA` @ `13.8 V`), `~2.18 W` peak (`~158 mA` @ `13.8 V`).
* **All 12 Pods Combined:** `~12.7 W` typical (`~0.92 A`), `~26.2 W` peak (`~1.90 A`).
* **Harness Fusing & Inrush:** Protected by a single **`5 A` Mini Blade Fuse** on `+12V_IGN`; firmware staggers backlight startup by `pod_role × 45 ms` (`0–495 ms`).

---

## Documentation & BOM Index

1. [**`POD_52MM_DESIGN_SPEC.md`**](POD_52MM_DESIGN_SPEC.md) — Display trade study, `ESP32-S3-MINI-1-N8` architecture, `65 V` automotive buck front-end, `1 Mbps` CAN transceiver, tactile UX, and `52 mm` (`2-1/16"`) mechanical stackup.
2. [**`SCHEMATIC_NETLIST_AND_PINOUT.md`**](SCHEMATIC_NETLIST_AND_PINOUT.md) — Complete `ESP32-S3-MINI-1-N8` GPIO pin table, net-by-net schematic blueprint, pre-fab Orient PDF verification checklist, and 4-layer `46.5 mm` Ø PCB layout rules.
3. [**`SENSOR_HUB_AND_CAN_ARCHITECTURE.md`**](SENSOR_HUB_AND_CAN_ARCHITECTURE.md) — How sensors connect to the CAN Sensor Hub, full channel-by-channel wiring matrix for [`include/mayo_can_1mbps.h`](../include/mayo_can_1mbps.h) (`0x610`–`0x618` & `0x620`–`0x62B`), signal conditioning recipes, external cockpit switch pod, and harness termination rules.
4. [**`BOM_POD_52MM.csv`**](BOM_POD_52MM.csv) — DigiKey/LCSC-ready BOM for 1 and 12 units of the `52 mm` gauge pod.
5. [**`BOM_SENSOR_HUB_AND_HARNESS.csv`**](BOM_SENSOR_HUB_AND_HARNESS.csv) — BOM for the CAN Sensor Hub, External Cockpit Switch Pod, 12-pod Molex harness, Enthusiast Install Kit, and reference engine-bay sensors.
6. [**`ENTHUSIAST_INTEGRATION_GUIDE.md`**](../docs/ENTHUSIAST_INTEGRATION_GUIDE.md) — Customer-ready vehicle installation guide covering Stock OBD-II CAN, Aftermarket ECU CAN, Standalone Sensor Hub wiring, switched `12V` fuse-tap, `120 Ω` termination, `52 mm` mounting, and button setup.

---

## Recommended Bring-Up Roadmap

1. **Verify Orient Display Datasheet Gate:** Download the official `AFI240240A0R-1.3INTM` PDF from Orient Display to confirm exact FPC pin count/pitch, contact orientation, Pin 1 side, and `IOVCC` `3.3 V` compatibility (see [`SCHEMATIC_NETLIST_AND_PINOUT.md`](SCHEMATIC_NETLIST_AND_PINOUT.md#1-pre-fab-datasheet-verification-gate-mandatory-before-kicad-lock)).
2. **Prototype Batch (2 Pods + 1 Sensor Hub):** Assemble 2 pods + 1 hub first, confirm `60.0 Ω` unpowered CAN bus termination, flash via rear USB-C, and bench-test `50 Hz` `0x610`–`0x618` frames + `0x620+role` button commands.
3. **Thermal & Sun-Load Check:** Verify `ASA`/`PA12-CF` cup and anodized bezel fit inside a `52 mm` dash pod, test `500-nit` anti-glare daylight legibility, then scale assembly to all 12 pods.
