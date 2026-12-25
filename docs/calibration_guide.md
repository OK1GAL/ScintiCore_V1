# ScintiCore V1 Calibration & Custom Crystal Guide

A core design goal of **ScintiCore V1** is that anyone can pair the electronics with **their own SiPM and scintillator crystal** (e.g., CsI(Tl), LYSO, NaI(Tl), BGO, GAGG, or plastic scintillator) and calibrate both **gamma spectroscopy (keV)** and **dose rate (µSv/h & nGy/s)** independently.

All crystal- and SiPM-specific parameters are stored inside the **I2C EEPROM (`0x52`) on the Detector Carrier board**, making detector heads hot-swappable (when powered off) without reflashing firmware.

---

## 1. Prerequisites

- Assembled **Detector Carrier + AFE v1 + DPU v1** connected via FPC cables (`FPC1` & `FPC2/FPC3`).
- Scintillator crystal optically coupled to the SiPM and wrapped in light-tight enclosure/tape (see [Assembly Guide](assembly_guide.md)).
- USB-C cable connected to the **DPU (`USBC1`)** for the interactive serial console (`115200 8N1`, e.g., `minicom`, `screen`, `PuTTY`, or VS Code Serial Monitor).
- *(Optional but helpful)* Oscilloscope with U.FL-to-BNC cables (or the [U.FL-to-BNC Testpoint Breakout](../hardware/test_fixtures/ufl_bnc_breakout_v1/)) for inspecting analog pulse shapes.
- One or more gamma check sources for energy calibration (see Section 5).

> [!CAUTION]
> **SiPM High-Voltage & Jumper Safety:**
> - The AFE boost supply (`LT3482`) can output up to **45.34 V**. Exceeding your SiPM's absolute maximum reverse voltage can permanently damage the sensor! Always configure `typical_breakdown`, `max_bias`, and `overvoltage` **before** connecting the Detector Carrier (or before installing jumper `U16` `1–2` on the AFE).
> - **Never populate `J1` on the AFE while connected to the DPU** — `J1` ties `BIAS_NSHDN` directly to `+3V3` and can short DPU `GPIO20` to `+3V3`. `J1` is strictly for standalone bench testing without a DPU.

---

## 2. Step 1 — Configure SiPM Bias & Temperature Compensation

### 2.1 Built-In Carrier Presets

Connect to the DPU USB-C console (`115200 8N1`), press Enter, and initialize the DPU and SiPM EEPROMs:

```text
defaultmeaseeprom 1
```

After reboot, if you are using one of the built-in SiPM + crystal combinations, run:

```text
defaultsipmeeprom <CARRIER_ID> <TYPE>
```

| `TYPE` | Preset Name | $V_{\text{br}}$ (25 °C) | $V_{\text{ov}}$ | `max_bias` | Tempco | Intrinsic |
| :---: | :--- | :---: | :---: | :---: | :---: | :---: |
| `2` | **AFBR-S4N44P014M + LYSO** | `32.5 V` | `5.0 V` | `45.0 V` | `30.0 mV/°C` | `40,000 keV/s` |
| `3` | **AFBR-S4N44P014M + CsI(Tl)** | `32.5 V` | `5.0 V` | `45.0 V` | `30.0 mV/°C` | `0 keV/s` |
| `4` | **9× MicroFC-60035 + CsI(Tl)** | `24.5 V` | `1.0 V` | `30.0 V` | `21.5 mV/°C` | `0 keV/s` |

Verify the stored settings at any time with:

```text
printconf
```

### 2.2 Configuring a Custom SiPM (Any Manufacturer)

Look up four parameters in your SiPM datasheet (typically specified at $T_{\text{ref}} = 21\text{–}25\text{ °C}$):

| Parameter | Datasheet Symbol | EEPROM Units | Example: Onsemi MicroFJ-60035 | Example: Hamamatsu S13360-6050 |
| :--- | :--- | :--- | :---: | :---: |
| Breakdown voltage | $V_{\text{br}}$ | `µV` (`uint32`) | `24,500,000` (24.5 V) | `53,000,000` *(exceeds 45 V AFE limit!)* |
| Operating overvoltage | $V_{\text{ov}}$ | `µV` (`uint32`) | `2,500,000` (2.5 V) | — |
| Maximum safe bias | $V_{\text{max}}$ | `µV` (`uint32`) | `30,000,000` (30.0 V) | — |
| Breakdown tempco | $\Delta V_{\text{br}}/\Delta T$ | `µV/°C` (`uint32`) | `21,500` (21.5 mV/°C) | — |
| Reference temperature | $T_{\text{ref}}$ | `m°C` (`uint32`) | `21,000` (21.0 °C) | — |

> [!IMPORTANT]
> The `AFE v1` boost converter (`LT3482` + `R2/R3`) has a hardware ceiling of **45.34 V**, making it directly compatible with ~24–38 V SiPM families (Onsemi C-Series / J-Series, Broadcom AFBR-S4N, Ketek, etc.). Higher-voltage SiPMs (e.g., 53 V Hamamatsu MPPCs) require modifying the `R2/R3` feedback divider and `R27/R28/R29` ADC sense divider on AFE v1.

You can either:
1. Edit/add a custom `sipm_config` struct in [`firmware/dpu/eeprom.c`](../firmware/dpu/eeprom.c) and flash, **or**
2. Write individual bytes via the USB CLI (`writeeeprom 1 <addr> <byte>`) or the Python tool [`software/tools/dpu_diagnostics.py`](../software/tools/dpu_diagnostics.py) using the [SiPM EEPROM Memory Map](protocols/dpu_serial_protocol.md#51-sipm-carrier-eeprom-destination--1-i2c-0x52-zd24c128a), and adjust overvoltage live with:
   ```text
   setovervoltage 2500000
   ```

### 2.3 Verifying the Bias Supply

1. Set the AFE v1 jumpers to their standard operating positions:
   - **`J1`:** **Disconnected (open)** — DPU `GPIO20` controls `#SHDN`.
   - **`J2`:** **`2–3` (`650 kHz`)** — `LT3482` switching frequency.
   - **`J3`:** **Disconnected (open)** — `LT3482` integrated current monitor is unused.
   - **`J4`:** **`1–2` (`DAC`)** — `DAC8411` controls `BIAS_CTRL`.
   - Keep `U16` (`1–2` / `3–4`) open (or the Detector Carrier unplugged) while verifying HV voltage for the first time.
2. Open the USB console and run `debugstart`. Observe `DBG02`:
   ```text
   DBG02: Current set BIAS(uV): 25500000  Current bias correction interval(us): 10000000
   DBG02: Current set BIAS to DAC(uV): 25543000  Current temp(°C): 23.000000
   DBG02: Current set BIAS from ADC(uV): 25480000
   ```
3. Confirm that **DAC setpoint** and **ADC measured bias** agree within `< 0.5–0.7 V` (`internal_errors` bit 4 = `0`), and verify `SIPM_V` with a multimeter before connecting the SiPM carrier / `U16` jumpers.

> [!WARNING]
> **Known Firmware Bug in `BIAS.c`:** See [Known Issues & Limitations](known_issues.md#3-dpu-firmware-firmwaredpu-known-issues) regarding the temperature compensation sign and unsigned `(uint32_t)` cast when ambient temperature exceeds `default_bias_temp` (`25 °C`). Fix or verify this in `firmware/dpu/BIAS.c` before operating significantly above `25 °C`.

---

## 3. Step 2 — Analog Gain & Trigger Threshold Tuning

Because different crystals have very different light yields (e.g., CsI(Tl) ≈ 54,000 ph/MeV vs. LYSO ≈ 32,000 ph/MeV vs. BGO ≈ 8,200 ph/MeV), you must set the AFE gain (`R44`) and comparator threshold (`R33`) so your target energy range (`0` to `~1.5–3.0 MeV`) fits cleanly across the RP2040's `0–3.3 V` (`0–4095` channel) ADC range without clipping.

### 3.1 Trigger Source Selection (`SW1` on AFE v1)
- `SW1` selects whether the `TLV3201` comparator (`U13`) triggers on **`RAW_SIGNAL`** or **`PEAK`**.
- **Recommended:** Trigger on **`RAW_SIGNAL`** (lower jitter, fast rise time) for normal spectroscopy; switch to `PEAK` only if experimenting with slow-decay shaping.

### 3.2 Tuning with an Oscilloscope (Fastest)
Connect U.FL test points `JP2` (`RAW_SIGNAL`), `JP4` (`PEAK`), `JP5` (`INT_LEVEL`), and `JP6` (`INT`) via the [U.FL-to-BNC Adapter](../hardware/test_fixtures/ufl_bnc_breakout_v1/):
1. Place a known medium-to-high energy source near the crystal (e.g., **Cs-137** at `661.7 keV`, or thorium/potassium background).
2. Adjust **`R44` (5 kΩ gain trimpot)** and/or **`setovervoltage`** until:
   - `661.7 keV` (Cs-137) pulses peak at roughly **`0.7–1.1 V`** (giving a full-scale dynamic range of **~2.0–3.0 MeV** at `3.3 V`), **or**
   - `661.7 keV` peaks around **`1.4–1.6 V`** if you want maximum resolution up to **~1.5 MeV**.
   - Ensure the highest-energy pulses of interest stay comfortably below **`3.1 V`** (to avoid saturating the OPA357 / RP2040 ADC at bin `4095`).
3. Remove the source (background only) and adjust **`R33` (50 kΩ threshold trimpot)** while watching `INT` (`JP6`) and `PEAK` (`JP4`):
   - Lower `R33` until dark-count / electronic noise triggers rapidly, then slowly raise `R33` just above the noise floor (typically `30–80 mV`, depending on SiPM area and overvoltage).
   - Verify `DETECTOR_RESET` cleanly resets `PEAK` back to `0 V` within `~10–15 µs` after each `INT` edge.

### 3.3 Tuning Without an Oscilloscope
1. Connect the Android app (via WIM) or [`software/tools/dpu_diagnostics.py`](../software/tools/dpu_diagnostics.py) over UART to view the live 4096-channel spectrum and CPS.
2. With no source present, raise `R33` until the low-channel noise wall disappears and background CPS stabilizes at a realistic value (e.g., `~5–40 CPS` for a small CsI(Tl) crystal, or `~40–300 CPS` per cm³ for LYSO due to Lu-176 self-activity).
3. Place a known source (e.g., **Cs-137** 662 keV, **Am-241** 59.5 keV, or **LYSO** self-activity peaks at 202 & 307 keV) on the detector, clear the spectrum, accumulate for 2–5 minutes, and adjust `R44` until the photopeak lands at your desired ADC channel (e.g., bin `~900–1300` for Cs-137 `662 keV`).

---

## 4. Step 3 — Energy Calibration (Channel → keV)

The DPU maps every ADC channel $i \in [0, 4095]$ to energy via a linear calibration model:

$$E(i) = \text{energy\_offset} + \text{energy\_mult} \times i \quad [\text{keV}]$$

### 4.1 Accessible Reference Gamma Lines

| Source | Common Availability | Prominent Photopeak Energies (keV) |
| :--- | :--- | :--- |
| **Am-241** | Ionization smoke detector capsule (exempt check source) | `59.5 keV` (plus Np L X-rays ~`14–21 keV`) |
| **Lu-176** | Built-in self-activity of **LYSO / LSO** crystals (no external source needed!) | `88.3 keV`, `201.8 keV`, `306.8 keV` (and sum peaks) |
| **Cs-137** | Standard exempt laboratory check source | `32 keV` (Ba X-ray), **`661.7 keV`** |
| **K-40** | Potassium chloride salt substitute ("NoSalt") — long overnight run | **`1460.8 keV`** |
| **Th-232** | Thoriated TIG welding electrodes (2% WT20) / antique lantern mantles | `238.6 keV` (Pb-212), `583.2 keV`, `911.2 keV`, `2614.5 keV` (Tl-208) |
| **U-238 / Ra-226** | Uranium glass / natural autunite or uraninite mineral specimens | `186.2 keV`, `295.2 keV`, `351.9 keV`, `609.3 keV`, `1120.3 keV`, `1764.5 keV` |

> [!NOTE]
> **Low-Energy Non-Linearity:** Because the AFE v1 `OPA357` amplifiers run on a single `+3.3 V / 0 V` supply with no negative rail, linearity degrades at very low energies near zero volts (see [Known Issues & Limitations](known_issues.md#21-low-energy-non-linearity-single-supply-op-amps)). For best linear calibration across the middle and upper spectrum, prefer anchor peaks above `~60–100 keV` (e.g., `202 / 307 keV`, `661.7 keV`, `1460.8 keV`).

### 4.2 Two-Point Calibration Calculation

1. Acquire a spectrum containing at least **two well-separated photopeaks** $(c_1, E_1)$ and $(c_2, E_2)$, where $c_1, c_2$ are the Gaussian centroid bin numbers (`0..4095`) and $E_1, E_2$ are their known energies in `keV`.
2. Compute the slope (`energy_mult`, in `keV/channel`) and intercept (`energy_offset`, in `keV`):

$$\text{energy\_mult} = \frac{E_2 - E_1}{c_2 - c_1}$$

$$\text{energy\_offset} = E_1 - \text{energy\_mult} \times c_1$$

**Worked Example:**
Suppose Am-241 (`59.5 keV`) peaks at channel `c_1 = 80` and Cs-137 (`661.7 keV`) peaks at channel `c_2 = 1980`:
- $\text{energy\_mult} = (661.7 - 59.5) / (1980 - 80) = 602.2 / 1900 = \mathbf{0.3169\text{ keV/ch}}$
- $\text{energy\_offset} = 59.5 - 0.3169 \times 80 = \mathbf{34\text{ keV}}$ (note: `energy_offset` is stored as an unsigned `uint16_t` integer in keV; if your linear fit gives a slightly negative intercept, clamp to `0` and refit $\text{energy\_mult} = E_2 / c_2$).

3. Save the calibration via the DPU USB console **or** via the Android App (*Settings → Energy Calibration*):
   ```text
   setenoffset 34
   setenmult 0.3169
   ```
4. Confirm with `printconf` — both values are persisted in the SiPM Carrier EEPROM (`0x52`).

---

## 5. Step 4 — Intrinsic Crystal Activity Subtraction (LYSO / LaBr3 Only)

Non-radioactive crystals (**CsI(Tl)**, **NaI(Tl)**, **GAGG**, **BGO**) have zero intrinsic background:
```text
setintren 0
```

Self-radioactive crystals such as **LYSO** (containing $^{176}\text{Lu}$) emit continuous internal beta + gamma decays that would otherwise create a large false dose-rate floor. To subtract it:
1. Place the detector in a low-background environment (or inside lead shielding if available).
2. Enable `DBG05` on the USB console (`setdbgmask 32` then `debugstart`) and temporarily set `setintren 0`.
3. Average the reported `keV/s` value over 1–2 minutes (for example, `40000 keV/s`).
4. Set that baseline as the intrinsic subtraction floor:
   ```text
   setintren 40000
   ```
The DPU will subtract `intrinsic_kevs` from `energy_per_second_kev` (clamped at `0`) before computing `nGy/s` and `µSv/h`.

---

## 6. Step 5 — Energy-Compensated Dosimetry Calibration (`nGy/s` & `µSv/h`)

Unlike a Geiger-Müller tube (which counts pulses blindly and severely over-responds to low-energy X-rays), **ScintiCore integrates the true deposited energy per second** (`keV/s`) across the entire spectrum, giving an inherently energy-compensated absorbed dose rate directly from first principles!

### 6.1 First-Principles Calculation from Crystal Mass

By definition, absorbed dose rate in the crystal is deposited energy per unit time divided by crystal mass $m_{\text{crystal}}$ (in kilograms):

$$\dot{D}\;[\text{Gy/s}] = \frac{\dot{E}\;[\text{J/s}]}{m_{\text{crystal}}\;[\text{kg}]}$$

Since $1\text{ keV} = 1.6021766 \times 10^{-16}\text{ J}$ and $1\text{ Gy} = 10^9\text{ nGy}$:

$$\texttt{nGys\_coeff} = \frac{1.6021766 \times 10^{-7}}{m_{\text{crystal}}\;[\text{kg}]} = \frac{1.6021766 \times 10^{-4}}{m_{\text{crystal}}\;[\text{g}]} \quad \left[\frac{\text{nGy/s}}{\text{keV/s}}\right]$$

For gamma radiation (radiation weighting factor $w_R = 1$), $1\text{ nGy/s} = 3.6\text{ nSv/h} = 0.0036\text{ µSv/h}$:

$$\texttt{uSvh\_coeff} = 3.6 \times \texttt{nGys\_coeff} \quad \left[\frac{\text{µSv/h}}{\text{keV/s}}\right]$$

*(Wait: check unit scaling! $1\text{ nGy/s} \times 3600\text{ s/h} = 3600\text{ nGy/h} = 3.6\text{ µGy/h} = 3.6\text{ µSv/h}$! That's why `uSvh_coeff = 3.6 * nGys_coeff`!)*

**Reference Verification (Built-In `9× MicroFC + CsI(Tl)` Preset in `eeprom.c`):**
- Crystal density of CsI(Tl): $\rho = 4.51\text{ g/cm}^3$.
- For a crystal of mass $m \approx 66.4\text{ g}$ (e.g., `~14.7 cm³` CsI(Tl)):
  - $\texttt{nGys\_coeff} = 1.6022 \times 10^{-4} / 66.4 = \mathbf{2.412 \times 10^{-6}}$
  - $\texttt{uSvh\_coeff} = 3.6 \times 2.412 \times 10^{-6} = \mathbf{8.683 \times 10^{-6}}$
- These match the exact default coefficients in [`firmware/dpu/eeprom.c`](../firmware/dpu/eeprom.c)!

**Quick-Reference Crystal Densities:**

| Scintillator | Density $\rho$ ($\text{g/cm}^3$) | Notes |
| :--- | :---: | --- |
| **CsI(Tl)** | `4.51` | High light yield, slightly hygroscopic, ideal for SiPMs; tested on `9× MicroFC` & `1× AFBR` |
| **LYSO(Ce)** | `7.10` | Very dense/fast; intrinsic Lu-176 self-activity (`setintren` required); tested on `1× AFBR` |
| **GSO(Ce)** | `6.71` | Fast decay, non-hygroscopic, radiation-hard, no self-activity; tested on `1× AFBR` |
| **BGO** | `7.13` | High stopping power, lower light yield, non-hygroscopic; tested on `1× AFBR` |
| **NaI(Tl)** | `3.67` | Classic spectrometer crystal, strongly hygroscopic (needs hermetic can) |
| **GAGG(Ce)** | `6.63` | High light yield, non-hygroscopic, zero self-activity |

Apply your calculated coefficients via the USB CLI:
```text
setngyscoeff 2.412e-6
setusvhcoeff 8.683e-6
```

### 6.2 Empirical Cross-Calibration Against a Reference Dosimeter

Because high-Z crystals (CsI, LYSO) absorb low-energy photons more strongly per gram than human tissue/air (photoelectric cross-section $\propto Z^{4\text{–}5}$), the raw crystal-mass coefficient gives an excellent starting point that can be refined empirically:

1. Place ScintiCore alongside a calibrated reference dosimeter (e.g., Radiacode, Polimaster, Automess, or calibrated Cs-137 beam) at a fixed distance from a Cs-137 source (giving e.g. `5–20 µSv/h`, well above background).
2. Record the steady-state **reference dose rate** $D_{\text{ref}}$ (`µSv/h`) and ScintiCore's reported **dose rate** $D_{\text{meas}}$ (`µSv/h`).
3. Scale both coefficients by the correction ratio $k = D_{\text{ref}} / D_{\text{meas}}$:
   $$\texttt{uSvh\_coeff}_{\text{new}} = \texttt{uSvh\_coeff}_{\text{old}} \times \frac{D_{\text{ref}}}{D_{\text{meas}}}, \qquad \texttt{nGys\_coeff}_{\text{new}} = \frac{\texttt{uSvh\_coeff}_{\text{new}}}{3.6}$$
4. Save the updated values with `setngyscoeff` and `setusvhcoeff`, and verify against both natural background (`~0.08–0.15 µSv/h` indoors/outdoors depending on location) and your check source.

---

## 7. Calibration Checklist

- [ ] DPU EEPROM initialized (`defaultmeaseeprom <ID>`)
- [ ] SiPM Carrier EEPROM provisioned (`V_br`, `V_ov`, `max_bias`, `tempco`, `T_ref`)
- [ ] HV bias verified via `DBG02` (DAC setpoint vs. ADC readback within `< 0.5 V`)
- [ ] Analog gain (`R44`) tuned so target energy range (`0–2 MeV` or `0–3 MeV`) fits within channels `0..4095`
- [ ] Comparator threshold (`R33`) raised cleanly above electronic/dark-count noise floor
- [ ] Two-point energy calibration saved (`setenoffset`, `setenmult`) and verified on a third check peak
- [ ] Intrinsic self-activity baseline subtracted if using LYSO/LSO (`setintren`)
- [ ] Dose-rate coefficients (`setngyscoeff`, `setusvhcoeff`) computed from crystal mass and cross-checked
