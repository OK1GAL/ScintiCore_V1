# Known Issues, Limitations & Errata

This document tracks known hardware limitations, manufacturing caveats, schematic rework notes, and firmware/software bugs in **ScintiCore V1** so builders know what to watch out for before fabricating boards or calibrating a unit.

---

## 1. Manufacturing & Assembly Caveats

### 1.1 Hand-Assembled Prototypes — Turnkey PCBA Not Verified
- All prototype ScintiCore V1 boards were **assembled by hand**.
- Although EasyEDA Pro BOMs (with LCSC part numbers) and Pick-and-Place centroid files are provided for every board, **factory SMT PCBA has not been verified**.
- If you submit these files for automated assembly (e.g., JLCPCB PCBA), carefully inspect the interactive placement preview for **component rotations, pin-1 polarities, through-hole vs. SMD exclusions, and DNP rework parts** before confirming production.

### 1.2 Required Hardware Rework Notes (v1 / v2 PCBs)
- **AFE v1 (`ScintiCore_AFE_v1`):**
  - **Do Not Populate (DNP):** `R21`, `R22` (input bias divider) and `R25`, `R26` (fixed feedback resistors).
  - **Component Substitution:** Populate `R31` with **`100 Ω`** instead of the schematic default `1 kΩ` to ensure fast peak-hold capacitor (`C31`) reset.
- **WIM v2 (`ScintiCore_WIM_v2`):**
  - Solder a **`100 nF`** capacitor in parallel with `R18` (`220 kΩ` on the `PON` latch node) for reliable startup.
- **RS-485 Interface v1 (`ScintiCore_RS485_Interface_v1`):**
  - Populate **either** `R1, R2` (direct UART passthrough) **or** `U1, R3, R4, R5` (RS-485 transceiver) — never both simultaneously.

---

## 2. Hardware Design Limitations & Hazards

### 2.1 Low-Energy Non-Linearity (Single-Supply Op-Amps)
- The analog front-end (`AFE v1`) powers its `OPA357` preamplifier and peak-hold op-amps from a **single-ended `+3.3 V` / `0 V` rail** with no negative supply bias.
- Because the op-amp inputs and outputs sit at ground (`0 V`) at idle without a negative rail, **low-amplitude pulses near `0 V` suffer from output-rail saturation/dead-zone effects and reduced linearity at low photon energies** (typically affecting very low-energy X-rays / low-keV lines).

### 2.2 AFE Jumper `J1` Short-Circuit Hazard
- On `AFE v1`, jumper **`J1`** ties `BIAS_NSHDN` directly to **`+3V3`**.
- **Never populate `J1` while the AFE is connected to the DPU** — the DPU drives `BIAS_NSHDN` from `GPIO20`, and pulling `GPIO20` low with `J1` installed will **short `GPIO20` directly to `+3V3`**.
- `J1` is intended strictly for standalone bench testing of the AFE without a DPU attached.

### 2.3 Unused `LT3482` Current Monitor (`J3` / `MON`)
- The `LT3482`'s integrated photodiode current monitor (`MONIN` / `APD` / `MON`, gated by jumper **`J3`**) is **not used** in normal operation; keep **`J3` disconnected (open)**.
- Recommended operating jumper positions on `AFE v1`:
  - **`J1`:** Open (disconnected)
  - **`J2`:** `2–3` (**`650 kHz`** switching frequency)
  - **`J3`:** Open (disconnected)
  - **`J4`:** `1–2` (**DAC** bias control)

### 2.4 Maximum SiPM Bias Voltage (`45.34 V`)
- The `LT3482` boost feedback network (`R2 = 1 MΩ`, `R3 = 28 kΩ`) caps output voltage at **`45.34 V`**.
- This directly supports ~24–38 V SiPMs (e.g., Onsemi MicroFC / MicroFJ, Broadcom AFBR-S4N), but higher-voltage SiPMs (such as 53 V Hamamatsu MPPCs) require recalculating `R2/R3` and the ADC monitoring divider `R27/R28/R29`.

### 2.5 RP2040 ADC DNL Errata Notches
- The RP2040 internal 12-bit ADC has a known silicon differential non-linearity (DNL) bug at codes **`511`, `1535`, `2559`, and `3583`**.
- The DPU firmware discards samples equal to those four codes (`detector.c`), which avoids tall false spikes but leaves **4 zero-count single-bin notches** in raw 4096-channel spectra.

### 2.6 Power-Efficiency Notes (`AMS1117-3.3` Back-Feed & Forced-PWM `TPS63020`)
- On `DPU v1`, `U6` (`AMS1117-3.3`) has its output tied directly to `+3V3`. When the DPU is powered from the WIM's `+3V3` rail (with USB disconnected), the LDO's internal feedback divider can draw `~3–5 mA` of unnecessary quiescent current from `+3V3` to ground.
- On `WIM v2`, both `TPS63020` buck-boost converters (`U6` `+3V3` and `U8` `+5V_BB`) have `PS/SYNC` tied high (`VINA`), forcing `2.4 MHz` PWM mode. While this minimizes low-frequency switching ripple near the analog front-end, it increases light-load quiescent current (`~12–20 mA` per enabled rail).

### 2.7 Enclosure & Mechanical Documentation Pending
- 3D-printed enclosure files ([`hardware/enclosure/`](../hardware/enclosure/README.md)) and illustrated mechanical/optical assembly instructions ([`docs/assembly_guide.md`](assembly_guide.md)) are still in progress.

---

## 3. DPU Firmware (`firmware/dpu/`) Known Issues

| Severity | File / Function | Description |
| :---: | :--- | :--- |
| **High** | `BIAS.c` — `handle_BIAS_temp_correction()` | **Temperature compensation sign & unsigned cast bug:** Computes `temp_difference = (default_bias_temp / 1000.f) - TMP102_readTempC()`, which is inverted relative to positive SiPM breakdown tempco ($+21.5\text{ to }+30\text{ mV/°C}$), and casts `(temp_difference * tempco)` to `(uint32_t)` — when $T > T_{\text{ref}}$ (`temp_difference < 0`), casting a negative float to `uint32_t` is undefined behavior / underflows and can clamp bias to `max_bias`. Should use signed `(int32_t)((T_meas - T_ref) * tempco)`. |
| **Medium** | `serial_comm.c` — `tx_checksum()` & RX ISR | `tx_checksum()` leaves its local `uint8_t checksum` accumulator **uninitialized** and is called with `size = 16` (summing the stale checksum and `\n` bytes) for standard frames. The RX side also does not validate incoming checksums, and `uart_rx_irq_handler()` blocks inside the ISR polling `uart_getc()` for 15 bytes after `'$'`. |
| **Medium** | `detector.c` — `handle_detector()` | High-count-rate saturation fallback using the hardware PIO pulse counter (`hw_counted_cps` / `detector_saturated`) is currently disabled (`if (0)`). At very high count rates, peak-hold reset + ISR overhead will cause dead-time losses without automatic PIO fallback. |
| **Low** | `serial_comm.c` — `$SRH` & `$SBR` | Legacy `$SRH` writes `rx_buffer[4] = 1` instead of `tx_buffer[4] = 1` (use `$SCH` instead). `$SBR` sends `send_payload(16)` without writing checksum byte `14` or `'\n'` byte `15`. |
| **Low** | `BIAS.c` — `read_bias_adc_uv()` | Multiplies ADC microvolts by integer `13` instead of the exact divider ratio `13.2093` (`bias_resistor_divider_ratio`), introducing a ~`1.6%` low bias readback error (~`0.4–0.6 V` at 30–38 V). |
| **Low** | `header.h` / `detector.c` | `energy_offset` is stored as unsigned `uint16_t` (keV), so negative linear-fit intercepts cannot be stored directly and must be clamped to `0`. `get_kev_per_secong_avg()` has a typo (`=+` instead of `+=`) and `energy_per_second_kev / counts_per_second` can produce `NaN` at 0 CPS (currently unused in dose calculation). |
| **Low** | `debug.c` & `hw_ifc.c` | CLI `defaultsipmeeprom` / `defaultmeaseeprom` do not guard against `strtok()` returning `NULL` if invoked without arguments; `setovervoltage` prints `"Setting intrinsic energy to: ..."`; `$SCE` (`clicks_enable`) is runtime-only and not saved to EEPROM. |

---

## 4. WIM Firmware (`firmware/wim/`) Known Issues

| Severity | File / Function | Description |
| :---: | :--- | :--- |
| **Medium** | `io_init.c` — `io_init_power_management()` | Sets `gpio_set_level(BB_5V_EN_PIN, 1)` despite the comment `// Keep 5V rail off by default`. Leaving `+5V_BB` enabled keeps WIM's forced-PWM `TPS63020` (`U8`) running (`~15–20 mA` wasted battery current) and back-powers the DPU's `AMS1117-3.3` LDO in parallel with WIM's `+3V3` rail. |
| **Medium** | `detector.c` — `DetectorReadBias()` | Never scheduled in `detector_refresh_task()`, and contains copy-paste bugs (checks `"$RDT"` instead of `"$RBV"`, leaves request byte `4` as `'X'`, and decodes payload using the temperature `0x7FFFFFFF` offset formula). As a result, BLE Hardware Stats (`555a0003`) currently reports `bias = 0.0 V`. |
| **Medium** | `detector.c` — `detector_refresh_task()` | Polls only **1 of 32** histogram blocks every second (`115200` baud; `Detector_SetPresetBaud()` is commented out), so refreshing the WIM's cached 4096-channel spectrum from the DPU takes **32 seconds** per full sweep. |
| **Low** | `detector.c` — `DetectorReadPeripheral()` | Currently unused helper (the WIM drives its own piezo buzzer and the DPU vibrator is not used), but returns `tx_buffer[4/5] + 1` instead of `rx_buffer[4/5] + 1` if called in the future. |
| **Low** | `power_management.c` — `PM_SetState()` | `PM_STATE_LOW_POWER` cuts `+VDISP` power via `SH_set_VDISP_power(..., 0)` but calls `SH1107_SoftwareWakeup()` instead of `SH1107_SoftwareSleep()`. |

---

## 5. Android App & Desktop Tools Known Issues

- **Android SDK Version (`software/android/app/build.gradle.kts`):** Configured with `compileSdk = 37` and `targetSdk = 37`. Depending on your Android Studio installation, you may need to lower these to your latest installed stable SDK (e.g., `35` or `36`).
- **Spectrum X-Axis & Isotope ID (`MainActivity.kt`):** The live spectrum plot displays raw bin indices (`0..4095`) on the X-axis; calibrated energy (`keV`) is displayed when tapping a specific bin. Automated photopeak fitting and isotope library overlays are not yet implemented.
- **Desktop Utility (`software/tools/dpu_diagnostics.py`):** **Extremely old legacy tool** from early development that is missing a large portion of current DPU functionality (no UI controls for `$RDS`/`$RDG`/`$RDE` dose readouts, `$SEO`/`$SEM` energy calibration, `$SID`/`$RID`, `$SCE`/`$RCE`, or `$SBR` baud switching) and scans Linux/macOS `/dev/tty[A-Za-z]*` ports directly (Windows users must adjust port discovery for `COMx`). Use the DPU USB-CDC CLI or Android companion app instead for full configuration.
