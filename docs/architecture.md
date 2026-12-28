# ScintiCore V1 System Architecture

ScintiCore V1 is a modular, pocket-sized open-source **scintillation dosimeter and 4096-channel gamma spectrometer**. All primary stack modules share a unified **60.96 × 30.48 mm** (2.4″ × 1.2″) PCB form factor with aligned M3 corner mounting holes and 14-pin 0.5 mm FPC interconnects.

---

## 1. High-Level Block Diagram

```mermaid
flowchart TB
    subgraph HEAD["Detector Head (Interchangeable)"]
        CRYSTAL["Scintillator Crystal<br/>(CsI(Tl), LYSO, NaI(Tl), etc.)"]
        SIPM["SiPM Array<br/>1× AFBR-S4N44P014M or<br/>9× MicroFC-60035"]
        SENS["TMP102 Temp (0x48)<br/>ZD24C128A EEPROM (0x52)"]
        CRYSTAL -->|"Optical Photons"| SIPM
    end

    subgraph AFE["Analog Front-End — AFE v1"]
        HV["HV SiPM Bias PSU<br/>LT3482 (up to 45.34 V)<br/>DAC8411 + LM4040 3.0 V Ref"]
        AMP["Preamplifier<br/>OPA357 + Gain Trim R44"]
        PK["Fast Peak-and-Hold<br/>2× OPA357 + BAT54S + 470 pF<br/>2N7002 Active Reset"]
        COMP["Trigger Comparator<br/>TLV3201 + Threshold R33"]
        HV -->|"Bias (SIPM_V)"| SIPM
        SIPM -->|"Current Pulse"| AMP
        AMP --> PK
        AMP -->|"RAW_SIGNAL / PEAK (SW1)"| COMP
    end

    subgraph DPU["Digital Processing Unit — DPU v1"]
        RP["Raspberry Pi RP2040<br/>Core 1: IRQ + 12-bit ADC MCA + PIO<br/>Core 0: Temp Comp + UART + USB CLI"]
        MEM["W25Q128JV 16 MB Flash<br/>M24C64 EEPROM (0x50)"]
        MUX["CD74HC4051 8:1 MUX<br/>Bias / Threshold / 3VREF"]
        HAPT["Vibrator, Buzzer, LEDs<br/>4 kHz Click Output (PULSE_LED)"]
        PK -->|"PEAK → ADC0"| RP
        COMP -->|"INT → GPIO18"| RP
        RP -->|"DETECTOR_RESET"| PK
        RP -->|"SPI-like DAC Control"| HV
        RP <-->|"I2C0 (400 kHz)"| SENS
        RP <-->|"I2C0"| MEM
        MUX -->|"ADC2"| RP
    end

    subgraph WIM["Wireless Interface Module — WIM v2"]
        ESP["ESP32-C6-MINI-1<br/>NimBLE BLE 5.0 GATT Server"]
        PWR["Li-Ion Power Path<br/>DW01A + MCP73831 + TPS22917<br/>Dual TPS63020 (3.3 V & 5 V)"]
        AUD["SN74LVC1G32 OR-Gate<br/>PAM8904 + 4 kHz Piezo"]
    end

    subgraph UI["OLED Display & UI — v1"]
        OLED["1.3″ 128×64 SH1107 OLED<br/>TPS61040 Boost (+VDISP)"]
        BTN["Multi-Function Button (SW2)<br/>4× Yellow Pulse LEDs"]
    end

    subgraph OPT["Alternative / External Clients"]
        APP["ScintiCore Android App<br/>BLE Telemetry, Spectrum, GPS Map"]
        RS485["RS-485 Interface Board<br/>SIT3088E + M12 8-Pin Probe"]
    end

    DPU <==>|"FPC2: UART0 + PULSE_LED + 3V3/5V"| WIM
    DPU -.->|"Alternative to WIM"| RS485
    WIM <==>|"FPC1: I2C + DISP_EN + BTN + PULSE"| UI
    ESP <==>|"BLE 5.0 GATT"| APP
```

---

## 2. Signal Acquisition Pipeline

1. **Scintillation & Photodetection:** A gamma photon deposits energy in the scintillator crystal, emitting a flash of optical photons converted into a current pulse by the reverse-biased Silicon Photomultiplier (SiPM).
2. **Temperature-Compensated HV Bias:** The AFE's `LT3482` boost converter generates up to `45.34 V`, programmed via a 16-bit `DAC8411` (`45 µV/LSB` DAC → `1.68 mV/LSB` HV output, `26.9 mV` relative accuracy) referenced to a precision `LM4040AIM3-3.0` (`3.000 V`). Every `bias_corr_interval` (default `10 s`), the DPU reads the SiPM carrier's `TMP102` temperature sensor and adjusts the bias voltage to keep overvoltage ($V_{\text{ov}}$) and SiPM gain constant across ambient temperature swings.
3. **Shaping & Peak-Hold:** `U7` (`OPA357`) amplifies the SiPM pulse (adjustable via `R44` 5 kΩ trimpot). The pulse enters an active precision peak-and-hold stage (`U14`, `U15` `OPA357`, `BAT54S` Schottky diode `D2`, `470 pF` hold capacitor `C31`).
4. **Triggering & Digitization:** When the signal crosses the `TLV3201` comparator (`U13`) threshold (`INT_LEVEL`, set by `R33`, selectable via `SW1` between `RAW_SIGNAL` and `PEAK`), `INT` (`GPIO18`) triggers an interrupt on **RP2040 Core 1**:
   - Core 1 reads `PEAK` on RP2040 `ADC0` (`GPIO26`, 12-bit, `4096` channels).
   - Known RP2040 ADC DNL errata codes (`511`, `1535`, `2559`, `3583`) are rejected to avoid artificial histogram spikes.
   - Core 1 asserts `DETECTOR_RESET` (`GPIO19`) for `10 µs`, discharging `C31` via `Q11` (`2N7002`) so the peak-hold is ready for the next photon.
   - Simultaneously, a dedicated RP2040 **PIO state machine** (`pulse_counter.pio`) counts every rising edge on `INT` in hardware for dead-time / saturation diagnostics.
5. **Energy & Dosimetry Integration:** Once per second, Core 1 sums the calibrated photon energies `histogram_kev[sample]` into `energy_per_second_kev`, subtracts any configured crystal self-activity (`intrinsic_kevs`), and converts to absorbed dose rate (`nGy/s`) and equivalent dose rate (`µSv/h`).
6. **Wireless & Standalone UI:** The WIM (`ESP32-C6`) polls the DPU over UART (`115200` bps default, up to `2 Mbps`), drives the `1.3″ SH1107` OLED display, mixes hardware 4 kHz click bursts (`PULSE_LED`) with UI beeps into the `PAM8904` piezo amplifier, and exposes the full live telemetry, spectrum, config, and real-time click stream over BLE 5.0 GATT.

---

## 3. Power Architecture & Theoretical Power Budget

- **Battery & USB Power Path (WIM v2):**
  - Single-cell Li-Ion / LiPo battery connects to `J3` (3-pin JST SH 1.0 mm) and is protected by `DW01A` + `FS8205A` (`U5`, `Q1`).
  - USB-C (`J2`, with `USBLC6-2SC6` ESD protection) charges the cell via `MCP73831` (`U7`) and provides seamless power-path ORing (`AO3401A` `Q2` + Schottky `D3`).
  - Soft-power latching is handled by `TPS22917` (`U9`, `8.4 ms` soft-start with `2.2 nF` `C23`): pressing the UI button (`PON_BTN`) boots the ESP32-C6, which latches `PON` (`GPIO5`) high until a graceful shutdown (`10 s` button hold, OLED menu, or BLE `0x69` command) releases it.
  - **USB behavior (soft-off):** `Q2` (`AO3401A`) ORs `USB_IN_VBUS` directly onto `VDD`, bypassing `TPS22917`, so releasing `PON` cannot remove power while USB is plugged in (and plugging in USB boots the ESP32-C6 by itself). The firmware compensates in software: a power-on reset with VBUS present (`GPIO4` high) immediately enters deep sleep (`PM_BootCheck()`), and a shutdown with USB attached releases `PON` and then enters the same deep sleep (`PM_EnterSoftOff()`). `5V_BB_EN`, `DISP_PSU_EN`, `STATUS_LED` and `PON` are driven low and held; only the power button (`GPIO3`) wakes the device. The `+3V3` regulator (`U6`) and everything on it remain powered while USB is attached; a true hardware off would require gating `Q2` with `PON`.
  - Two `TPS63020` buck-boost regulators (`U6`, `U8`) generate regulated `+3V3` and switchable `+5V_BB` (`5V_BB_EN` on `GPIO18`, `5V_BB_PGOOD` on `GPIO19`). Both regulators have `PS/SYNC` tied high (`VINA`), forcing low-ripple fixed-frequency `2.4 MHz` PWM mode.
- **Detector Stack Power:**
  - **Both AFE v1 and DPU v1 run directly from `+3V3`** without requiring `+5V`.
  - The DPU's `AMS1117-3.3` LDO (`U6`) and USB-C port (`USBC1`) are intended for standalone USB debugging, flashing, and calibration without the WIM attached.
- **Display Boost (OLED UI v1):**
  - `TPS61040` (`U5`, `R5 = 1.5 MΩ`, `R6 = 220 kΩ`, `R7 = 15 kΩ`) + `AO3401A` (`Q1`) generates `~9.1 V` `+VDISP` for the SH1107 panel under `DISP_PSU_EN` control, allowing true display power-off during battery sleep mode (`30 s` inactivity timeout when unplugged from USB).

### 3.1 Theoretical Current Consumption — Detector Core (`+3V3` Rail)

Calculated from component datasheets and exact schematic resistor values (standard operation: `J2 = 650 kHz`, `J4 = DAC`, `J1`/`J3` open, DPU vibrator & buzzer off):

| Module | Subsystem / Component | Basis | Typical (`3.3 V`) | Max (`3.3 V`) |
| :--- | :--- | :--- | ---: | ---: |
| **Detector Carrier** | `TMP102` + `ZD24C128A` | 4 Hz temp polling + EEPROM standby | `0.01 mA` | `0.02 mA` |
| *(9× MicroFC only)* | `LED4` + `R3 = 2.4 kΩ` | Emerald power LED ($V_f \approx 2.7\text{ V}$) | `0.25 mA` | `0.50 mA` |
| **AFE v1** | `3× OPA357AIDBVR` (`U7, U14, U15`) | `4.9 mA` typ / `6.0 mA` max per op-amp | `14.70 mA` | `18.00 mA` |
| **AFE v1** | `LT3482` (`U8`) + HV dividers + SiPM | `~3.3 mA` active $I_Q$ + `4–9 mW` HV load (`R2/R3`, `R27–R29`, SiPM dark current @ `25.5–38 V`, $\eta \approx 50\text{–}60\%$) | `5.5–8.8 mA` | `13.50 mA` |
| **AFE v1** | `LM4040-3.0` (`R20 = 1 kΩ`) + `DAC8411` + `TLV3201` + `LED5` (`3.3 kΩ`) | `0.30 mA` ref branch (includes `DAC8411` & dividers) + `40 µA` comp + `0.18 mA` power LED | `0.55 mA` | `0.90 mA` |
| **DPU v1** | `RP2040` (`U2`) | Dual Cortex-M0+ active @ `125 MHz` (polling loops) + 12-bit ADC + PIO0 + UART0 + I2C0 | `24.0–30.0 mA` | `40.00 mA` |
| **DPU v1** | `W25Q128JV` (`U1`) + `M24C64` + `CD74HC4051` | Cached XIP flash reads + standby EEPROM/MUX | `0.5–2.0 mA` | `10.10 mA` |
| **DPU v1** | `AMS1117-3.3` (`U6`, back-fed on `3.3 V`) | Internal output divider quiescent sink when `VOUT` is tied to `+3V3` | `3.0–5.0 mA` | `10.00 mA` |
| **DPU v1** | `LED1–LED6` (`3.3 kΩ` each) | `~0.39 mA` per lit LED (`LED6` power + activity) | `0.6–1.2 mA` | `2.40 mA` |
| **Detector Core Total** | **Carrier + AFE v1 + DPU v1** | **Steady-state (DPU buzzer/vibrator OFF)** | **`~49–63 mA`** | **`~95 mA`** |

> [!NOTE]
> - **AFE v1 alone** draws **`~20.8–24.0 mA` typical** (closely matching the `~20 mA` bench measurement noted on the schematic), dominated by the three wideband `OPA357` amplifiers (`14.7 mA`) and the `LT3482` HV boost stage (`5.5–8.8 mA`).
> - The legacy `< 150 mA` note on the DPU schematic represents a conservative upper envelope that includes headroom for transient pulses if the DPU's onboard buzzer (`~28 mA` peak via `R7 = 100 Ω`) and coin vibration motor (`~60–80 mA` peak) were enabled simultaneously.

### 3.2 Full Pocket Unit Battery Budget (`3.7 V` Nominal Li-Ion)

| Subsystem | Operating State | Typical Draw | Notes |
| :--- | :--- | ---: | :--- |
| **Detector Core** (`Carrier + AFE + DPU`) | Active spectroscopy | `~49–63 mA` @ `3.3 V` | `~162–208 mW` |
| **WIM v2** (`ESP32-C6` + `LED1` + `PAM8904`) | BLE 5.0 connected, 1 Hz telemetry | `~38–58 mA` @ `3.3 V` | `~125–190 mW` (`~130 mA` brief RF TX peaks) |
| **OLED UI v1** (`SH1107` via `TPS61040` + LEDs) | Screen **ON** (~25% pixels lit) | `~18–35 mA` @ `3.7 V` | `~65–130 mW` (`+VDISP ≈ 9.1 V`); pulse LEDs `< 0.5 mA` avg at background |
| **OLED UI v1** | Screen **ASLEEP** (30 s timeout) | `< 0.5 mA` @ `3.7 V` | `+VDISP` shut down via `DISP_PSU_EN` |
| **WIM `TPS63020` (`U6` `+3V3`) conversion** | Forced-PWM ($\eta \approx 88\text{–}90\%$) | `~10–15 mA` loss | Total `3.3 V` load (`87–121 mA`) → `~88–124 mA` from `3.7 V` |
| **WIM `TPS63020` (`U8` `+5V_BB`)** | If disabled (`BB_5V_EN = 0`) | `0 mA` | *Current `io_init.c` sets `BB_5V_EN = 1`, adding `~15–20 mA` forced-PWM overhead (see [Known Issues](known_issues.md))* |
| **Full Pocket Unit Total (`3.7 V` Battery)** | **OLED Asleep** (`BB_5V_EN = 0`) | **`~90–125 mA`** | **~8–11 h** on a `1000 mAh` cell |
| **Full Pocket Unit Total (`3.7 V` Battery)** | **OLED Active** (`BB_5V_EN = 0`) | **`~110–160 mA`** | **~6–9 h** on a `1000 mAh` cell |

---

## 4. Board-to-Board Interconnect Pinouts

All inter-board ribbon links use **14-pin 0.5 mm pitch FPC connectors** (`XUNPU FPC-05F-14PH15`, LCSC `C2856818`, mating FPC cable LCSC `C2857705`).

### 4.1 Detector Head ↔ AFE (`H1` / `J1` — 2×5 2.54 mm Header)

| Pin | Signal | Pin | Signal |
| :---: | :--- | :---: | :--- |
| 1 | `SCL` (I2C Clock) | 2 | `SDA` (I2C Data) |
| 3 | `GND` | 4 | `+3V3` |
| 5 | `WP` (EEPROM Write Protect) | 6 | `GND` |
| 7 | `SIPM_LED_PIN` | 8 | `GND` |
| 9 | `SIPM_C` (SiPM Cathode / HV Bias) | 10 | `SIPM_A` (SiPM Anode / Signal) |

*(Note: Verify pin-1 orientation between the Detector Carrier `J1`/`H1` and AFE `H1` during assembly — `SIPM_C` carries up to 45 V!)*

### 4.2 AFE ↔ DPU Digital Bus (`AFE FPC1` ↔ `DPU FPC1`)

| Pin | Signal | Direction (ref DPU) | Description |
| :---: | :--- | :---: | --- |
| 1 | `GND` | Power | Ground |
| 2 | `INT` | Input (`GPIO18`) | Comparator pulse trigger (rising edge) |
| 3 | `DETECTOR_RESET` | Output (`GPIO19`) | Peak-hold capacitor reset MOSFET gate |
| 4 | `SIPM_V_ADC` | Analog In (MUX ch 7) | Divided HV bias voltage (`13.2093:1`) |
| 5 | `BIAS_NSHDN` | Output (`GPIO20`) | `LT3482` active-low shutdown (`1` = ON) |
| 6 | `BIAS_CTL_DATA` | Output (`GPIO21`) | `DAC8411` serial data (`DIN`) |
| 7 | `BIAS_CTL_CLK` | Output (`GPIO22`) | `DAC8411` serial clock (`SCLK`) |
| 8 | `BIAS_CTL_SYNC` | Output (`GPIO23`) | `DAC8411` active-low chip select (`SYNC#`) |
| 9 | `SIPM_LED_PIN` | Output (`GPIO24`) | Carrier LED control |
| 10 | `WP` | — | EEPROM write-protect line |
| 11 | `GND` | Power | Ground |
| 12 | `+3V3` | Power | 3.3 V logic supply |
| 13 | `I2C_SCL` | I/O (`GPIO5`) | I2C clock to TMP102 & Carrier EEPROM |
| 14 | `I2C_SDA` | I/O (`GPIO4`) | I2C data to TMP102 & Carrier EEPROM |

### 4.3 AFE ↔ DPU Analog Bus (`AFE FPC2` ↔ `DPU FPC3`)

| Pin | Signal | Direction (ref DPU) | Description |
| :---: | :--- | :---: | --- |
| 1–4 | `GND` | Power | Analog ground shield |
| 5 | `SIPM_V` | Analog | Unfiltered HV bias rail monitor (test/breakout) |
| 6 | `3VREF` | Analog In (MUX ch 4) | Precision `3.000 V` reference (`LM4040`) |
| 7 | `MON` | Analog | `LT3482` current monitor output |
| 8 | NC | — | Unused |
| 9 | `INT_LEVEL` | Analog In (MUX ch 6) | Comparator trigger threshold voltage |
| 10 | `RAW_SIGNAL` | Analog In (`ADC1`) | Preamp output prior to peak-hold |
| 11 | `PEAK` | Analog In (`ADC0`) | Peak-and-hold output (primary MCA input) |
| 12–13 | `+3V3` | Power | 3.3 V analog supply |
| 14 | `GND` | Power | Ground |

### 4.4 DPU ↔ WIM / RS-485 Bus (`DPU FPC2` ↔ `WIM FPC2` / `RS485 FPC1`)

| Pin | Signal | DPU Pin | WIM Pin | Description |
| :---: | :--- | :--- | :--- | --- |
| 1–3 | `GND` | GND | GND | Ground |
| 4 | `TX` | `GPIO0` (`UART0 TX`) | `GPIO20` (`RX`) | DPU → Host UART |
| 5 | `RX` | `GPIO1` (`UART0 RX`) | `GPIO21` (`TX`) | Host → DPU UART |
| 6 | `GPIO2` | `GPIO2` | NC | RS-485 TX/RX direction (`DE/RE#`) |
| 7 | `GPIO3` | `GPIO3` | NC | Spare buffered GPIO |
| 8 | `PULSE_LED` | `GPIO15` | `GPIO22` + OR-gate | 4 kHz click burst & pulse indicator |
| 9–11 | `+3V3` | `+3V3` | `+3V3` | Regulated 3.3 V rail |
| 12 | `GND` | GND | GND | Ground |
| 13–14 | `+5V` / `+5V_BB` | `+5V` | `+5V_BB` | Switched 5 V rail |

### 4.5 WIM ↔ OLED UI Bus (`WIM FPC1` ↔ `OLED FPC1`)

| Pin | Signal | WIM Pin | Description |
| :---: | :--- | :--- | --- |
| 1–3 | `GND` | GND | Ground |
| 4 | `PON_BTN` | `SW1` / `BTN_MID` (`GPIO3`) + `PON` wake | Multi-function UI & power-on button |
| 5–7 | NC | — | Reserved |
| 8 | `PULSE_LED` | `GPIO22` | Drives 4× yellow pulse LEDs on OLED board |
| 9 | `DISP_PSU_EN` | `GPIO1` | Enables `TPS61040` `+VDISP` OLED boost rail |
| 10 | `I2C_SCL` | `GPIO7` | OLED I2C clock (`SH1107` @ `0x3C`) |
| 11 | `I2C_SDA` | `GPIO6` | OLED I2C data |
| 12 | `+3V3` | `+3V3` | Logic supply |
| 13 | `VDD` | Switched battery/USB rail | Power input for `TPS61040` & pulse LEDs |
| 14 | `+VBAT` | Battery positive | Pull-up source for `PON_BTN` (`SW2`) |

---

## 5. Known Hardware Errata & Schematic Notes

The following build notes are documented directly on the v1/v2 schematics and must be observed during PCB assembly:

- **AFE v1 (`ScintiCore_AFE_v1_Schematic.pdf`):**
  - **Do Not Populate (DNP):** `R21`, `R22` (210 kΩ input bias divider) — *removed*.
  - **Do Not Populate (DNP):** `R25`, `R26` (1 kΩ feedback resistors) — *removed* (gain is set by `R44` 5 kΩ trimpot + `R24` 1 kΩ).
  - **Component Value Change:** `R31` (peak-hold reset series resistor, schematic default `1 kΩ`) — **modify to `100 Ω`** for faster peak-capacitor discharge during the `10 µs` reset pulse.
  - **Jumper Configuration (`1.27 mm` jumpers, LCSC `C2758458`):**
    - **`J1` (`BIAS_NSHDN` → `+3V3`):** **Keep open when connected to DPU** (populating `J1` can short DPU `GPIO20` to `+3V3`; bench-test use only).
    - **`J2` (`LT3482 FSET`):** Set to **`2–3` (`650 kHz`)** for typical operation (`1–2` selects `1.1 MHz`).
    - **`J3` (`LT3482` current monitor `MONIN`):** **Keep open** — the integrated current monitor inside `LT3482` is unused.
    - **`J4` (`BIAS_CTRL`):** Set to **`1–2` (`DAC`)** for DPU control (`2–3` selects manual trimpot `R40`).
    - **`U16` (2×2 `1.27 mm` header):** Default `1–2` and `3–4` to connect `SIPM_C` and `SIPM_A` from `H1` to the bias filter and preamp.
  - **Single-Supply Amplifier Limitation:** The `OPA357` stages run between `0 V` and `+3.3 V` with no negative rail, causing reduced linearity at low photon energies. See [Known Issues & Limitations](known_issues.md) for full hardware and firmware details.
- **WIM v2 (`ScintiCore_WIM_v2_Schematic.pdf`):**
  - **Startup Stabilization:** Add a `100 nF` capacitor in parallel with `R18` (`220 kΩ` on `PON` node) to ensure clean power-on latching.
  - **Soft-Start Timing:** `C23 = 2.2 nF` on `TPS22917` `CT` pin yields an `8.4 ms` rail ramp time.
