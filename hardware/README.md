# ScintiCore V1 Hardware

All ScintiCore V1 PCBs are open-source hardware licensed under **CERN-OHL-S v2** (see [`LICENSE-HARDWARE`](../LICENSE-HARDWARE)). Each board folder contains complete, production-ready manufacturing packages:

- **Schematic** (`*_Schematic.pdf`)
- **Gerbers & Drill Files** (`*_Gerber.zip`)
- **Bill of Materials with LCSC Part Numbers** (`*_BOM.xlsx`)
- **Pick-and-Place Centroid File** (`*_PickAndPlace.xlsx`)

> [!WARNING]
> **Hand-Assembled Prototypes — Turnkey PCBA Not Verified:** All prototype boards were **assembled by hand**. Although the BOMs include LCSC part numbers and EasyEDA Pro Pick-and-Place files are provided, **automated factory PCBA has not been verified**—double-check component rotations, polarities, and DNP rework notes before ordering turnkey assembly. Standard FR-4, `1.6 mm` thickness, 4-layer (AFE, DPU, WIM) or 2-layer (carriers, OLED UI, RS-485, test fixtures), ENIG or HASL finish.

---

## Core Operational Stack

A complete pocket ScintiCore V1 unit consists of **5 boards**: 1 Detector Carrier (choose `1× AFBR` or `9× MicroFC`) + `AFE v1` + `DPU v1` + `WIM v2` + `OLED UI v1`. For stationary or tethered RS-485 probe deployments, `WIM v2` + `OLED UI v1` can be replaced with the **RS-485 Interface Board**.

### 1. Detector Carrier — 9× MicroFC-60035 Array (`detector_9x_microfc_v1`)
- **Purpose:** Large-area 3×3 array of Onsemi `MICROFC-60035-SMT-TR` (6×6 mm) SiPMs in parallel (`~18×18 mm` active window) for high-sensitivity CsI(Tl) crystals, with `TMP102` temperature sensor (`0x48`) and `ZD24C128A` calibration EEPROM (`0x52`).
- **Dimensions:** `60.96 × 33.93 mm`
- **Files:** [`boards/detector_9x_microfc_v1/`](boards/detector_9x_microfc_v1/)

![Detector Carrier 9x MicroFC 3D Render](../docs/images/pcb/detector_9x_microfc_v1_3d.png)

<details>
<summary>View Bare PCB Copper & Silkscreen Layout</summary>

![Detector Carrier 9x MicroFC PCB Layout](../docs/images/pcb/detector_9x_microfc_v1_pcb_layout.png)
</details>

---

### 2. Detector Carrier — 1× AFBR-S4N44P014M (`detector_1x_afbr_v2`)
- **Purpose:** Compact single-channel Broadcom `AFBR-S4N44P014M` (4×4 mm) SiPM carrier with `TMP102` (`0x48`) and `ZD24C128A` EEPROM (`0x52`). **Tested with LYSO, GSO, and BGO crystals** (also compatible with small CsI(Tl) crystals).
- **Dimensions:** `25.40 × 17.14 mm`
- **Files:** [`boards/detector_1x_afbr_v2/`](boards/detector_1x_afbr_v2/)

![Detector Carrier 1x AFBR 3D Render](../docs/images/pcb/detector_1x_afbr_v2_3d.png)

<details>
<summary>View Bare PCB Copper & Silkscreen Layout</summary>

![Detector Carrier 1x AFBR PCB Layout](../docs/images/pcb/detector_1x_afbr_v2_pcb_layout.png)
</details>

---

### 3. Analog Front-End — AFE (`afe_v1`)
- **Purpose:** Programmable HV SiPM bias supply (`LT3482` up to `45.34 V`, controlled by 16-bit `DAC8411` + `LM4040` 3.0 V ref), adjustable-gain preamplifier (`OPA357` + `R44`), active peak-and-hold (`2× OPA357`, `BAT54S`, `470 pF`, `2N7002` active reset), fast trigger comparator (`TLV3201` + `R33` threshold + `SW1` source select), and 8× U.FL RF test points (`JP1–JP8`).
- **Dimensions:** `60.96 × 30.48 mm`
- **Assembly & Jumper Notes:**
  - Do **not** populate `R21`, `R22`, `R25`, `R26`; replace `R31` (`1 kΩ`) with `100 Ω` (see [Architecture & Errata](../docs/architecture.md#5-known-hardware-errata--schematic-notes) and [Known Issues](../docs/known_issues.md)).
  - **Recommended Operating Jumpers** (1.27 mm jumpers, LCSC `C2758458`; FPC cables LCSC `C2857705`):
    - **`J1` (`BIAS_NSHDN` → `+3V3`):** **MUST remain open (unpopulated)** when connected to the DPU—installing `J1` can short DPU `GPIO20` to `+3V3`. Use only for standalone bench testing without a DPU.
    - **`J2` (`LT3482 FSET`):** **`2–3` (`650 kHz`)** (alternative `1–2` = `1.1 MHz`).
    - **`J3` (`LT3482` current monitor `MONIN`):** **Open (disconnected)** — the integrated `LT3482` current monitor is not used.
    - **`J4` (`BIAS_CTRL` source):** **`1–2` (`DAC`)** (alternative `2–3` = manual trimpot `R40`).
- **Files:** [`boards/afe_v1/`](boards/afe_v1/)

![Analog Front-End AFE 3D Render](../docs/images/pcb/afe_v1_3d.png)

<details>
<summary>View Bare PCB Copper & Silkscreen Layout</summary>

![Analog Front-End AFE PCB Layout](../docs/images/pcb/afe_v1_pcb_layout.png)
</details>

---

### 4. Digital Processing Unit — DPU (`dpu_v1`)
- **Purpose:** Dual-core **Raspberry Pi RP2040** 4096-channel multichannel analyzer (MCA), PIO hardware pulse counter, temperature-compensated bias controller, `W25Q128JV` 16 MB Flash, `M24C64` board EEPROM (`0x50`), `CD74HC4051` 8:1 diagnostic analog MUX, USB-C CLI (`USBC1`), UART/RS-485 host link, onboard coin vibrator (`LCM1027A2445F`), buzzer, and status LEDs.
- **Dimensions:** `60.96 × 30.48 mm`
- **Files:** [`boards/dpu_v1/`](boards/dpu_v1/)

![Digital Processing Unit DPU 3D Render](../docs/images/pcb/dpu_v1_3d.png)

<details>
<summary>View Bare PCB Copper & Silkscreen Layout</summary>

![Digital Processing Unit DPU PCB Layout](../docs/images/pcb/dpu_v1_pcb_layout.png)
</details>

---

### 5. Wireless Interface Module — WIM (`wim_v2`)
- **Purpose:** **ESP32-C6-MINI-1-H4** BLE 5.0 GATT server, single-cell Li-Ion battery management (`DW01A` + `FS8205A` protection, `MCP73831` USB-C charger, `TPS22917` soft-start latch + `AO3401A` USB power-path), dual `TPS63020` buck-boost converters (`+3V3` & `+5V_BB`), and hardware-mixed piezo click/alarm audio (`SN74LVC1G32` + `PAM8904` + 4 kHz piezo).
- **Dimensions:** `60.96 × 30.48 mm` (with recessed top RF antenna keepout)
- **Assembly Note:** Add a `100 nF` capacitor in parallel with `R18` (`220 kΩ`). Programming via Tag-Connect `TC2030` (`J1`) or USB-C (`J2`).
- **Files:** [`boards/wim_v2/`](boards/wim_v2/)

![Wireless Interface Module WIM 3D Render](../docs/images/pcb/wim_v2_3d.png)

<details>
<summary>View Bare PCB Copper & Silkscreen Layout</summary>

![Wireless Interface Module WIM PCB Layout](../docs/images/pcb/wim_v2_pcb_layout.png)
</details>

---

### 6. OLED Display & User Interface (`oled_ui_v1`)
- **Purpose:** Front-panel user interface featuring a `1.3″ 128×64` monochrome **SH1107** OLED (`N130-6428TSWOG01-H13`), `TPS61040` switchable boost supply (`+VDISP`), single multi-function tactile switch (`SW2`, `SKHMQLE010`), and 4× high-visibility yellow pulse indicator LEDs (`XL-C4040UYC`).
- **Dimensions:** `60.96 × 30.48 mm`
- **Files:** [`boards/oled_ui_v1/`](boards/oled_ui_v1/)

![OLED Display and UI Board 3D Render](../docs/images/pcb/oled_ui_v1_3d.png)

<details>
<summary>View Bare PCB Copper & Silkscreen Layout</summary>

![OLED Display and UI Board PCB Layout](../docs/images/pcb/oled_ui_v1_pcb_layout.png)
</details>

---

### 7. Optional: RS-485 Industrial Probe Interface (`rs485_interface_v1`)
- **Purpose:** Replaces the WIM + OLED UI when using the ScintiCore detector head + AFE + DPU as a tethered/stationary radiation monitor. Features a `SIT3088E` half-duplex RS-485 transceiver, `3× SN74LVC1G125` line buffers, power/pulse 5 mm LEDs, and a rugged **M12 8-pin** circular connector (`PS2`).
- **Dimensions:** `60.96 × 30.48 mm`
- **Assembly Note:** As marked on the PCB silkscreen, populate *either* `R1, R2` (direct TTL UART passthrough) *or* `U1, R3, R4, R5` (RS-485 transceiver mode) — **never both simultaneously**.
- **Files:** [`boards/rs485_interface_v1/`](boards/rs485_interface_v1/)

![RS-485 Interface Board 3D Render](../docs/images/pcb/rs485_interface_v1_3d.png)

<details>
<summary>View Bare PCB Copper & Silkscreen Layout</summary>

![RS-485 Interface Board PCB Layout](../docs/images/pcb/rs485_interface_v1_pcb_layout.png)
</details>

---

## Bench & Development Test Fixtures

Optional helper boards for bringing up, probing, and characterizing the AFE and DPU on the bench:

| Fixture | Dimensions | Purpose | Files |
| :--- | :---: | :--- | :--- |
| **AFE Bench Testboard** | `60.96 × 30.48 mm` | Breaks out `AFE FPC1/FPC2` to a 2×10 `2.54 mm` header, 8× vertical SMB RF jacks (`SIPM_V`, `RAW`, `PEAK`, `INT`, `RST`, `MON`, `3VREF`, `SIPM_V_ADC`), and manual `DETECTOR_RESET` button | [`test_fixtures/afe_testboard_v1/`](test_fixtures/afe_testboard_v1/) |
| **DPU UART/GPIO Breakout** | `36.20 × 16.51 mm` | Breaks out `DPU FPC2` (UART TX/RX, GPIO2/3, PULSE, 3V3, 5V) to a 2×5 `2.54 mm` header + pulse LED | [`test_fixtures/dpu_breakout_v1/`](test_fixtures/dpu_breakout_v1/) |
| **6-Ch U.FL-to-BNC Adapter** | `30.48 × 99.69 mm` | Adapts 6× AFE U.FL RF test points (`JP1–JP8`) to standard oscilloscope BNC jacks, probe test loops (`RH-5001`), and 2-pin headers | [`test_fixtures/ufl_bnc_breakout_v1/`](test_fixtures/ufl_bnc_breakout_v1/) |

<details>
<summary>View 3D Renders of Bench & Development Test Fixtures</summary>

![AFE Bench Testboard 3D Render](../docs/images/pcb/afe_testboard_v1_3d.png)

![DPU UART Breakout 3D Render](../docs/images/pcb/dpu_breakout_v1_3d.png)

![U.FL to BNC Adapter 3D Render](../docs/images/pcb/ufl_bnc_breakout_v1_3d.png)
</details>

---

## 3D-Printed Enclosure

See [`enclosure/`](enclosure/README.md) — CAD/STL files for the pocket housing and crystal chamber are planned for an upcoming release.
