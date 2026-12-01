# Standard Car Enthusiast Integration & Installation Guide

This guide explains everything a car enthusiast needs to install, wire, terminate, mount, and configure the **52 mm (`2-1/16"`) Round CAN Gauge System** (built around the Orient Display **`AFI240240A0R-1.3INTM`** `1.3"` `240×240` `500-nit` anti-glare IPS display, `ESP32-S3-MINI-1-N8`, `LMR36506MSC5RPERQ1` `65 V` buck, and `TCAN1042HVDRQ1` CAN transceiver).

---

## 1. Choose Your Vehicle Integration Path

| Path | Best For | Install Time | Data Source & Bus Speed | Required Integration Hardware |
| :--- | :--- | :---: | :--- | :--- |
| **Path A: Stock OBD-II CAN** | `2008+` street & track-day cars w/ factory ECU | ~20 min | `500 kbps` ISO 15765-4 OBD-II (`0x7DF` -> `0x7E8..0x7EF`) or Dual-CAN Active Bridge (`1 Mbps`) | `SAE-J1962M-RA-PIGTAIL` OBD-II cable + `Littelfuse 0FHA0200Z` `5A` switched `+12V_IGN` fuse-tap + `19193-0047` `M6` ground lug |
| **Path B: Aftermarket ECU CAN** | Haltech, Link G4X/G4+, MoTeC, MaxxECU, Holley, RusEFI | ~25 min | `1 Mbps` (or `500 kbps` bridged) native ECU CAN frames (`HALTECH_V2`, `LINK_GENERIC`, or `NATIVE_1M`) | `Deutsch DTM06-4S` (or Link `CANJST4`) -> Molex Micro-Fit 3.0 trunk adapter + `0FHA0200Z` `5A` fuse-tap + `M6` ground lug |
| **Path C: Classic / Analog / Multi-Stage** | Older mechanical/carb/TDI builds or custom EGT/WMI/Propane/N2O | 2–4 hrs | Central **ASCEND CAN Sensor Hub** (`0x610`–`0x618` @ `50 Hz`, `1 Mbps`) | CAN Sensor Hub (`DT04-12PA/PB`) + `0.5–4.5 V` pressure / K-type EGT / `1/8" NPT` NTC / CAN wideband sensors + `0FHA0200Z` `5A` fuse-tap |

---

## 2. Universal 4-Wire Cabin Daisy-Chain Pinout

Every 52 mm pod shares the exact same dual **Molex Micro-Fit 3.0 4-Pin** bus (`43650-0400` header on pod PCB; `43645-0400` cable housing + `43030-0007` crimps):

| Pin | Signal | Wire Gauge & Type | Function & Notes |
| :---: | :--- | :--- | :--- |
| **1** | **`+12V_IGN`** | `20 AWG` TXL/GXL (Red) | Switched ignition (`9–16 V` nominal, `65 V` buck / `70 V` load-dump protected). Feeds all pods through a single `5 A` fuse. |
| **2** | **`GND`** | `20 AWG` TXL/GXL (Black) | Clean chassis star ground (`Molex 19193-0047` `M6` ring lug bolted to bare dash/kick-panel metal). |
| **3** | **`CAN_H`** | `22 AWG` Twisted Pair (Yellow) | High-speed CAN differential high (`1 Mbps` or `500 kbps`). Twist `~1 twist/inch` with Pin 4. |
| **4** | **`CAN_L`** | `22 AWG` Twisted Pair (Green) | High-speed CAN differential low. Keep cable stubs `< 30 cm` (`< 15 mm` on PCB). |

> **Power Budget:** Each pod draws `~77 mA` typical (`~158 mA` peak) at `13.8 V`. A full **12-pod cluster + Cockpit Switch Pod** draws `< 2.1 A` peak (`~0.92 A` typical), protected by a single **`5 A` Mini Blade Fuse**.

---

## 3. Switched `+12V_IGN` & Chassis Ground Wiring (Required for All Paths)

> **CRITICAL:** Never power your gauge pods from **OBD-II Pin 16 (`+12V Battery`)**! Pin 16 is always hot even when the key is off and will drain your car's battery overnight.

1. Locate your cabin fuse box (driver kick panel or dash end-cap).
2. With the ignition key **OFF**, test empty or accessory fuse slots (e.g., cigarette lighter, wiper, or sunroof fuse) with a multimeter—confirm **`0 V` with key OFF** and **`+12 V` with key in `RUN`/Ignition**.
3. Insert the **`Littelfuse 0FHA0200Z`** Add-A-Circuit tap with the OEM fuse in the lower slot and a **`5 A` fuse** in the upper protected lead slot. Connect the red lead to **Pin 1 (`+12V_IGN`)** of the Molex trunk.
4. Crimp **`Molex 19193-0047` (`M6` ring lug)** onto the black `20 AWG` ground wire (**Pin 2 `GND`**) and bolt it to an unpainted chassis ground stud on the dash frame or kick panel.

---

## 4. Path-by-Path Signal Hookup

### Path A: Stock OBD-II Cars (`2008+` ISO 15765-4 `500 kbps` CAN)
1. Plug the right-angle **`SAE-J1962M-RA-PIGTAIL`** into your under-dash OBD-II port:
   * **OBD-II Pin 6** (`CAN_H`) -> Molex **Pin 3 (`CAN_H`)**
   * **OBD-II Pin 14** (`CAN_L`) -> Molex **Pin 4 (`CAN_L`)**
   * **OBD-II Pin 4/5** (`Signal GND`) -> Molex **Pin 2 (`GND`)** (keep OBD-II Pin 16 disconnected!)
2. **Firmware Profile:** Select **`MAYO_CAN_PROFILE_OBD2_500K`** (or select *"Stock Car OBD-II ISO 15765-4"* in ASCEND Studio). Pods poll `0x7DF` Mode 01 PIDs and decode `0x7E8..0x7EF` for **RPM (`0x0C`)**, **Boost/MAP (`0x0B` + `0x33` Baro)**, **Coolant (`0x05`)**, **IAT (`0x0F`)**, **Oil Temp (`0x5C`)**, **Speed (`0x0D`)**, **Wideband Lambda (`0x24` / `0x44`)**, **Fuel Rail (`0x0A`)**, **Battery (`0x42`)**, and **EGT (`0x78`)** where supported by your OEM ECU.
3. **Termination Rule (Important!):** Your vehicle's factory OBD-II bus **already has two `120 Ω` terminators**. If you connect pods **directly** to the OBD-II port (`OBD2_500K`), leave **`SW_TERM = OFF`** on **every pod**. Only enable `SW_TERM = ON` on the last pod if you isolate the pods behind the **Dual-CAN Active Bridge** (`CAN1` = `500 kbps` OBD-II, `CAN2` = `1 Mbps` pod subnet).

### Path B: Aftermarket Standalone ECUs (`Haltech`, `Link G4X`, `MoTeC`, `MaxxECU`, `Holley`, `RusEFI`)
1. Crimp a **`Deutsch DTM06-4S`** plug (or Link `CANJST4` pigtail) onto the start of your Molex Micro-Fit 3.0 trunk (`CAN_H` to `CAN_H`, `CAN_L` to `CAN_L`, `GND` to `GND`). Feed `+12V_IGN` from your `0FHA0200Z` fuse-tap—do not pull pod backlight power from a low-current ECU sensor `5V` or CAN-aux pin.
2. Select the matching CAN profile:
   * **`MAYO_CAN_PROFILE_HALTECH_V2` (`1 Mbps`):** Decodes Haltech CAN V2 frames `0x360`, `0x361`, `0x368`, `0x370`, `0x372`, `0x373`, `0x3E0` out of the box.
   * **`MAYO_CAN_PROFILE_LINK_GENERIC` (`1 Mbps`):** Decodes Link G4X/G4+ Generic Dash frames `0x5F0..0x5F3`.
   * **`MAYO_CAN_PROFILE_NATIVE_1M` (`1 Mbps`):** Use with MoTeC/MaxxECU/RusEFI custom CAN TX templates matching [`include/mayo_can_1mbps.h`](../include/mayo_can_1mbps.h) (`0x610`–`0x618`).
3. Enable **`SW_TERM = ON`** on the last pod (`Pod N`) if your ECU provides one `120 Ω` terminator (or turn ON both ends of the isolated trunk if your ECU has termination disabled).

### Path C: Classic / Mechanical / Multi-Stage Builds (`CAN Sensor Hub`)
1. Mount the **ASCEND CAN Sensor Hub** inside the cabin near the firewall grommet (`M6` ground lug to chassis, `0FHA0200Z` `5 A` `+12V_IGN` feed).
2. Route your engine-bay sensors through the firewall into the Hub's two IP68 **`Deutsch DT04-12PA / DT04-12PB`** connectors (full channel matrix in [`hardware/SENSOR_HUB_AND_CAN_ARCHITECTURE.md`](../hardware/SENSOR_HUB_AND_CAN_ARCHITECTURE.md)):
   * **`0.5–4.5 V` Pressure Sensors** (Boost, LP Boost, Oil, EMP, Fuel, Propane, N2O): Powered exclusively from the Hub's short-to-battery protected **`5.0V_SENS` (`TPS7B6950QDBVRQ1`)** rail. *For exhaust manifold backpressure (EMP), always fit an 18" coiled copper/stainless cooling pigtail between the manifold and transducer.*
   * **Pre-Turbo EGTs (`2× MAX31856MUD+`):** Use **ungrounded** Inconel 600 K-type thermocouple probes so chassis ground loops never skew readings.
   * **Fluid/Air Temps (`1/8" NPT` NTC):** Wire 2-wire Bosch/AEM NTCs to `GND_SENS` and Hub pull-up inputs.
   * **Wideband Lambda:** Connect a `14Point7 Spartan 3 Lite CAN` or `AEM X-Series` controller onto Hub `CAN1`.
   * **Automatic Night Dimming:** Tap your dash dimmer / headlight wire (`Terminal 58d`, `+12 V` when headlights are ON) into the Hub's `TLP291-4` opto-isolated input (`0x617` Bit 0) so all pods automatically shift into **VW B5.5 Indigo Night Mode** at night.
3. Daisy-chain `Hub CAN2` -> `Pod 0` -> ... -> `Pod N` using Molex Micro-Fit 3.0 cables, with **`SW_TERM = ON` on the final pod**.

---

## 5. Mandatory `120 Ω` CAN Termination & Multimeter Check (Before Power-On!)

High-speed `1 Mbps` CAN requires **exactly two `120 Ω` terminations**—one at each physical end of the bus—producing **`60.0 Ω`** total loop resistance.

1. Set the rear 2-position DIP switch **`SW_TERM` (`219-2MST`)** to **OFF** on Pods `0..N-1`.
2. Set **`SW_TERM` = ON** **only on the final pod** at the far end of the daisy-chain (unless tapping directly onto a factory OBD-II bus with `OBD2_500K`, where all pods stay **OFF**).
3. **With ignition OFF and the battery/USB disconnected**, probe `Pin 3 (CAN_H)` and `Pin 4 (CAN_L)` on any pod plug with an ohmmeter:
   * **`~60 Ω` (`58–62 Ω`):** Correct! Both end terminators are active.
   * **`~120 Ω`:** Missing one end terminator (toggle `SW_TERM = ON` on the final pod).
   * **`~40 Ω` or lower:** Too many terminators enabled (ensure intermediate pods have `SW_TERM = OFF`).

---

## 6. `52 mm` (`2-1/16"`) Mounting, Controls & First-Boot Setup

1. **Mounting:** The pod's `51.6 mm` OD barrel (`ASA` or `PA12-CF` high-temp housing, `~32 mm` behind-dash depth) slides straight into any standard `52 mm` (`2-1/16"`) A-pillar, vent, or dash pod. The `57.0 mm` matte-black anodized `6061-T6` sun-hood bezel clamps against the dash face using the rear `M4` U-bracket (`2×` brass heat-set studs).
2. **Rear / Bezel Tactile Button (`GPIO4`) Gestures:**
   * **Short Click (`< 300 ms`):** Cycle through the 12 gauge faces.
   * **Double Click:** Toggle theme (`Auto CAN` / `Daylight Race` / `VW B5.5 Night`).
   * **Hold (`700 ms – 2.5 s`):** Reset peak-hold needles & mute active alarm (`0x620 + role`).
   * **Long Hold (`> 3.5 s`):** Enter **Pod Role Setup (`P0..P11`)**—short click to step role, hold to save to NVS flash (sets boot face, `0x620 + role` TX ID, and `role × 45 ms` staggered backlight cascade).
3. **Optional Steering-Wheel / Console Switch Pod:** Plug the `ESP32-C3` Cockpit Switch Pod anywhere into the 4-wire Molex trunk for race-gloved **`[! ANOM]` momentary anomaly tagging (`0x62B`)**, **Mag-Ride mode stepping**, and **Peak Reset**.
4. **USB-C Bench Updates:** Every pod has a rear `USB-C` port (`USB4105-GF-A` wired to `ESP32-S3` native USB `GPIO19`/`20`) for flashing updated firmware or custom thresholds via PlatformIO without removing the pod from the dash.
