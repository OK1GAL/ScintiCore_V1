# ScintiCore V1 Physical Assembly Guide

> [!NOTE]
> **Work in Progress — Coming Soon**
> Detailed step-by-step mechanical assembly instructions, enclosure assembly photos, crystal-wrapping walkthrough, and fastener BOM will be added here alongside the 3D-printed enclosure files in [`hardware/enclosure/`](../hardware/enclosure/).

---

## Planned Sections

### 1. Required Mechanical Hardware & Consumables *(TBD)*
- M3 standoffs / spacers and screws for the unified `60.96 × 30.48 mm` PCB stack
- 14-pin 0.5 mm pitch FPC ribbon cables (LCSC `C2857705` — lengths TBD per stack spacing)
- 1.27 mm jumpers for AFE v1 (`J1–J4`, LCSC `C2758458`)
- Single-cell Li-Ion / LiPo pouch cell with 3-pin JST SH (`1.0 mm`) mating pigtail *(exact dimensions TBD for enclosure)*
- Optical coupling medium (silicone optical grease / optical silicone pad)
- White PTFE (Teflon) reflector tape & matte black light-tight electrical / aluminum foil tape

### 2. Scintillator Crystal Preparation & Optical Coupling *(TBD)*
- Cleaning SiPM optical window and crystal face
- Wrapping crystal faces in multiple layers of white PTFE reflector tape (leaving coupling face open)
- Applying optical coupling grease / pad without air bubbles
- Securing crystal to Detector Carrier (`1× AFBR` or `9× MicroFC` alignment ring)
- Verifying light-tightness (checking dark-count baseline under bright ambient light vs. dark room)

### 3. PCB Stack Assembly & FPC Routing *(TBD)*
Planned stack order (bottom to top):
1. **Detector Carrier** (`1× AFBR v2` or `9× MicroFC v1`) + Scintillator Crystal
2. **Analog Front-End (`AFE v1`)** — mates to Detector Carrier via 2×5 `2.54 mm` header (`H1`)
3. **Digital Processing Unit (`DPU v1`)** — connects to AFE via dual 14-pin FPC (`FPC1` ↔ `FPC1`, `FPC3` ↔ `FPC2`)
4. **Wireless Interface Module (`WIM v2`)** — connects to DPU via 14-pin FPC (`WIM FPC2` ↔ `DPU FPC2`)
   - *Alternative (Fixed/Remote Probe):* Replace WIM + OLED UI with the **RS-485 Interface Board (`rs485_interface_v1`)**
5. **OLED Display & User Interface (`OLED UI v1`)** — connects to WIM via 14-pin FPC (`WIM FPC1` ↔ `OLED FPC1`)

### 4. Enclosure Installation & Final Inspection *(TBD)*
- Installing the assembled stack and Li-Ion battery into the 3D-printed housing ([`hardware/enclosure/`](../hardware/enclosure/))
- Verifying USB-C port access, tactile button actuation (`SW2`), OLED window alignment, and pulse LED light-pipe visibility
- First power-on smoke test and transition to the [Calibration Guide](calibration_guide.md)
