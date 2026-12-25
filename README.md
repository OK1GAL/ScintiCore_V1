# ScintiCore V1

**An open-source, modular pocket scintillation dosimeter and 4096-channel gamma spectrometer.**

[![Hardware License: CERN-OHL-S v2](https://img.shields.io/badge/Hardware-CERN--OHL--S%20v2-blue.svg)](LICENSE-HARDWARE)
[![Software License: MIT](https://img.shields.io/badge/Software-MIT-green.svg)](LICENSE-SOFTWARE)

ScintiCore V1 combines a temperature-compensated **Silicon Photomultiplier (SiPM)** analog front-end, a dual-core **RP2040 4096-channel multichannel analyzer (MCA)**, an **ESP32-C6 BLE 5.0 wireless & power-management module**, a **1.3″ SH1107 OLED interface**, and an **Android companion app** into a compact **60.96 × 30.48 mm** stackable hardware platform.

Each Detector Carrier includes its own I2C temperature sensor (`TMP102`) and calibration EEPROM (`ZD24C128A`), allowing builders to swap detector heads or **pair ScintiCore with their own SiPM and scintillator crystal** (CsI(Tl), LYSO, NaI(Tl), GAGG, BGO, etc.) and calibrate both spectroscopy and energy-compensated dosimetry independently.

---

## Key Specifications

| Feature | Specification |
| --- | --- |
| **Detector Heads** | Interchangeable SiPM carriers: `9× MicroFC-60035` (18×18 mm array, tested with CsI(Tl)) or `1× AFBR-S4N44P014M` (4×4 mm, tested with LYSO, GSO & BGO), or custom carrier |
| **SiPM Bias Supply** | Programmable `LT3482` boost up to **45.34 V**, 16-bit `DAC8411` (`1.68 mV/LSB`), automatic `TMP102` temperature compensation |
| **MCA Resolution** | **4096 channels** (RP2040 12-bit ADC + active `OPA357` peak-and-hold with `10 µs` MOSFET reset + PIO edge counter) |
| **Dosimetry** | Energy-compensated absorbed (`nGy/s`) & equivalent (`µSv/h`) dose rate via live spectral integration (`keV/s`) + cumulative dose (`µSv`) |
| **Standalone UI** | `1.3″ 128×64` monochrome `SH1107` OLED (Dashboard, Linear/Log Spectrum, 200 s CPS chart), single multi-function button, 4 kHz piezo clicker, 4× pulse LEDs |
| **Wireless & Mobile** | **ESP32-C6 BLE 5.0** GATT server + Android app (live telemetry, spectrum viewer, GPS radiation mapping, CSV/GPX export, alarms, remote BLE click audio) |
| **Industrial Option** | Optional **RS-485 Interface Board** (`SIT3088E` + rugged M12 8-pin connector) for tethered/stationary monitoring without the WIM |
| **Power** | Single-cell Li-Ion/LiPo (`DW01A`, `MCP73831`, `TPS22917`, dual `TPS63020`); theoretical draw `~49–63 mA` @ `3.3 V` (detector core) / `~90–160 mA` @ `3.7 V` (full pocket unit) |
| **Form Factor** | Unified **60.96 × 30.48 mm** (`2.4″ × 1.2″`) modular PCB stack with 14-pin `0.5 mm` FPC interconnects |

---

## Hardware Stack Overview

<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/pcb/detector_9x_microfc_v1_3d.png" alt="9x MicroFC Detector Carrier 3D Render" /><br/>
      <b>Detector Carrier (9× MicroFC-60035)</b><br/>
      <sub>3×3 SiPM array, TMP102 temp sensor &amp; calibration EEPROM</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/pcb/afe_v1_3d.png" alt="Analog Front-End AFE v1 3D Render" /><br/>
      <b>Analog Front-End — AFE v1</b><br/>
      <sub>45 V programmable bias PSU, preamp, peak-hold &amp; comparator</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/pcb/dpu_v1_3d.png" alt="Digital Processing Unit DPU v1 3D Render" /><br/>
      <b>Digital Processing Unit — DPU v1</b><br/>
      <sub>RP2040 dual-core 4096-ch MCA, USB-C CLI &amp; UART/RS-485</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/pcb/wim_v2_3d.png" alt="Wireless Interface Module WIM v2 3D Render" /><br/>
      <b>Wireless Interface Module — WIM v2</b><br/>
      <sub>ESP32-C6 BLE 5.0, Li-Ion power path, dual buck-boost &amp; piezo</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/pcb/oled_ui_v1_3d.png" alt="OLED UI Board v1 3D Render" /><br/>
      <b>OLED Display &amp; UI — v1</b><br/>
      <sub>1.3″ SH1107 OLED, boost PSU, control button &amp; pulse LEDs</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/pcb/rs485_interface_v1_3d.png" alt="RS-485 Interface Board v1 3D Render" /><br/>
      <b>Optional: RS-485 Interface — v1</b><br/>
      <sub>SIT3088E transceiver &amp; M12 8-pin connector for remote probes</sub>
    </td>
  </tr>
</table>

*See the full [Hardware Catalog](hardware/README.md) for the `1× AFBR-S4N44P014M` compact detector carrier, bench test fixtures, bare PCB layouts, BOMs, Gerbers, and Pick-and-Place files.*

---

## System Architecture

```mermaid
flowchart LR
    CRYSTAL["Scintillator Crystal<br/>+ SiPM Carrier<br/>(TMP102 + EEPROM)"]
    -->|"2×5 Header"| AFE["AFE v1<br/>45 V Bias, Preamp,<br/>Peak-Hold, Trigger"]
    -->|"2× FPC-14"| DPU["DPU v1 (RP2040)<br/>4096-Ch MCA, Temp Comp,<br/>Dosimetry, USB-C CLI"]
    DPU <-->|"FPC-14 UART + Clicks"| WIM["WIM v2 (ESP32-C6)<br/>BLE 5.0, Li-Ion PSU,<br/>Audio Mixer"]
    WIM <-->|"FPC-14 I2C + Btn"| OLED["OLED UI v1<br/>1.3″ SH1107 + LEDs"]
    WIM <==>|"BLE GATT"| APP["ScintiCore<br/>Android App"]
    DPU -.->|"Alternative"| RS485["RS-485 Interface<br/>M12 Probe"]
```

---

## Repository Structure

```text
scinticore_v1/
├── hardware/
│   ├── README.md                  # Full hardware catalog, BOM/PCBA guide & board gallery
│   ├── boards/                    # Production schematics, Gerbers, BOMs & Pick-and-Place
│   │   ├── detector_1x_afbr_v2/   # Single 4×4 mm Broadcom AFBR-S4N44P014M SiPM carrier
│   │   ├── detector_9x_microfc_v1/# 3×3 Onsemi MicroFC-60035 SiPM array carrier
│   │   ├── afe_v1/                # Analog Front-End (bias PSU, shaper, peak-hold)
│   │   ├── dpu_v1/                # Digital Processing Unit (RP2040 4096-ch MCA)
│   │   ├── wim_v2/                # Wireless Interface Module (ESP32-C6 + Li-Ion PSU)
│   │   ├── oled_ui_v1/            # 1.3″ SH1107 OLED display, button & pulse LEDs
│   │   └── rs485_interface_v1/    # Optional industrial RS-485 / M12 probe interface
│   ├── test_fixtures/             # Bench bring-up & oscilloscope breakout boards
│   └── enclosure/                 # [Coming Soon] 3D-printed case CAD/STL files
├── firmware/
│   ├── dpu/                       # RP2040 Pico SDK C/PIO firmware
│   └── wim/                       # ESP32-C6 ESP-IDF + NimBLE firmware
├── software/
│   ├── android/                   # Kotlin + Jetpack Compose Android companion app
│   └── tools/                     # Legacy Python/Tkinter DPU serial utility (outdated, limited features)
└── docs/
    ├── architecture.md            # Signal chain, power tree, FPC pinouts & hardware errata
    ├── calibration_guide.md       # DIY SiPM bias, gain, energy & dosimetry calibration guide
    ├── known_issues.md            # Hardware limitations, PCBA caveats & firmware errata
    ├── assembly_guide.md          # [WIP] Physical assembly & crystal coupling instructions
    ├── protocols/
    │   ├── dpu_serial_protocol.md # DPU UART / RS-485 binary protocol, USB CLI & EEPROM maps
    │   └── wim_ble_gatt_protocol.md # WIM BLE 5.0 GATT service & characteristic reference
    ├── sample_spectra/            # [Coming Soon] Reference calibrated gamma spectra
    └── images/pcb/                # 3D assembled & bare PCB renders for all 10 boards
```

---

## Documentation & Guides

- **[System Architecture & Pinouts](docs/architecture.md)** — Detailed signal chain, power budget, all 14-pin FPC interconnect tables, and schematic assembly errata.
- **[Hardware Catalog & Manufacturing Files](hardware/README.md)** — All 7 operational boards + 3 bench test fixtures with 3D renders, layouts, BOMs, and Gerbers.
- **[Known Issues, Limitations & Errata](docs/known_issues.md)** — Hand-assembly / unverified PCBA notice, AFE jumper hazards, single-supply low-energy linearity limits, and audited firmware/app bugs.
- **[Calibration & Custom Crystal Guide](docs/calibration_guide.md)** — Step-by-step instructions to provision any SiPM, tune gain/threshold, perform energy calibration (keV), subtract LYSO intrinsic activity, and compute crystal-mass dose-rate coefficients (`nGy/s`, `µSv/h`).
- **[DPU Serial Protocol Specification](docs/protocols/dpu_serial_protocol.md)** — Complete binary UART / RS-485 command set (`$RUS`–`$SBR`), bulk 518-byte histogram transfer, USB-CDC CLI, and EEPROM memory maps.
- **[WIM BLE GATT Protocol Specification](docs/protocols/wim_ble_gatt_protocol.md)** — Complete 128-bit UUID table, binary payload layouts, dynamic-MTU spectrum streaming, and Python `bleak` example.
- **[Physical Assembly Guide](docs/assembly_guide.md)** *(Work in Progress)* — Mechanical stack-up, crystal optical coupling, and enclosure integration.

---

## Quick Start (Build Your Own)

1. **Fabricate & Assemble PCBs:** Order the core 5 boards from [`hardware/boards/`](hardware/boards/) using the included Gerbers and BOMs. Note that all prototypes were **hand-assembled** (turnkey PCBA has not been verified); review the jumper settings, rework notes, and limitations in [`docs/known_issues.md`](docs/known_issues.md) before assembly.
2. **Flash Firmware:**
   - Build & flash the RP2040 DPU firmware: [`firmware/dpu/README.md`](firmware/dpu/README.md)
   - Build & flash the ESP32-C6 WIM firmware: [`firmware/wim/README.md`](firmware/wim/README.md)
3. **Calibrate for Your Crystal & SiPM:** Connect to the DPU USB-C console (`115200 8N1`) and follow the **[Calibration Guide](docs/calibration_guide.md)** to initialize the EEPROMs, verify HV bias, tune gain/threshold, and calibrate energy and dose rate.
4. **Install the Android App:** Build and install [`software/android/`](software/android/README.md), scan for **`ScintiCore`**, and start logging spectra and GPS radiation surveys.

---

## Roadmap

- [x] Core modular PCB stack (Detector Carriers, AFE v1, DPU v1, WIM v2, OLED UI v1, RS-485 v1)
- [x] RP2040 4096-channel MCA firmware with temperature-compensated SiPM bias & binary UART/RS-485 protocol
- [x] ESP32-C6 BLE 5.0 GATT server, OLED UI, power management & Android companion app
- [ ] 3D-printed pocket enclosure CAD/STL files ([`hardware/enclosure/`](hardware/enclosure/README.md))
- [ ] Illustrated physical assembly & crystal optical-coupling guide ([`docs/assembly_guide.md`](docs/assembly_guide.md))
- [ ] Fresh calibrated reference spectra & FWHM benchmarks ([`docs/sample_spectra/`](docs/sample_spectra/README.md))

---

## License

ScintiCore V1 is dual-licensed:
- **Hardware** (`hardware/`): [CERN Open Hardware Licence Version 2 - Strongly Reciprocal (CERN-OHL-S-2.0)](LICENSE-HARDWARE)
- **Firmware, Software & Documentation** (`firmware/`, `software/`, `docs/`): [MIT License](LICENSE-SOFTWARE)

Designed by **ok1gal**.
