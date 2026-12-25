# ScintiCore DPU Serial Protocol Specification

This document specifies the binary UART / RS-485 communication protocol implemented by the **ScintiCore Digital Processing Unit (DPU)** ([firmware/dpu/serial_comm.c](../../firmware/dpu/serial_comm.c)), as well as the secondary USB-CDC diagnostic/calibration console and I2C EEPROM memory maps.

---

## 1. Physical Layer & Framing

| Parameter | Value |
| --- | --- |
| **Interface** | 3.3 V TTL UART (`UART0` on RP2040: `GPIO0 = TX`, `GPIO1 = RX`) via `FPC2` |
| **RS-485 Support** | Half-duplex via optional RS-485 Interface Board (`GPIO2` = `RS485_DIR_PIN`, active-high TX enable) |
| **Default Baud Rate** | `115200` bps (configurable at runtime via `$SBR`) |
| **Data Format** | `8` data bits, `No` parity, `1` stop bit (`8N1`), no hardware flow control |
| **Byte Order** | **Little-Endian** for all multi-byte integers and IEEE-754 floats |
| **Turnaround Delay** | DPU waits `5 ms` before asserting `RS485_DIR_PIN = 1`, transmits synchronously, drains TX FIFO, and de-asserts `RS485_DIR_PIN = 0` |

### Preset Baud Rates (`$SBR`)

| Index | Baud Rate (bps) | Notes |
| :---: | ---: | --- |
| `0` | `9600` | Long-cable RS-485 |
| `1` | `57600` | Moderate-speed link |
| `2` | `115200` | **Default on boot** |
| `3` | `921600` | High-speed board-to-board UART |
| `4` | `2000000` | Maximum-speed histogram transfer |

---

## 2. Packet Structure

### 2.1 Standard Frame (16 Bytes)

All host-to-DPU requests and all standard DPU-to-host responses use a fixed **16-byte** frame:

| Byte Offset | Size | Field | Description |
| :---: | :---: | --- | --- |
| `0` | 1 B | Sync | ASCII `'$'` (`0x24`) — frame start delimiter |
| `1..3` | 3 B | Header | 3-character uppercase ASCII command ID (e.g., `RCS`, `RDS`) |
| `4..13` | 10 B | Payload | Command arguments / response data; unused bytes padded with `'X'` (`0x58`) |
| `14` | 1 B | Checksum | 8-bit additive checksum (`uint8_t`) |
| `15` | 1 B | Terminator | ASCII newline `'\n'` (`0x0A`) |

### 2.2 Bulk Histogram Response Frame (518 Bytes — `$RHB` Only)

When the host requests a 128-channel histogram block via `$RHB`, the DPU responds with a **518-byte** frame:

| Byte Offset | Size | Field | Description |
| :---: | :---: | --- | --- |
| `0..3` | 4 B | Header | ASCII `"$RHB"` |
| `4..515` | 512 B | Data | `128 × uint32_t` (little-endian) bin counts for channels `[128*block .. 128*block + 127]` |
| `516` | 1 B | Checksum | 8-bit additive checksum of bytes `0..515` |
| `517` | 1 B | Terminator | ASCII newline `'\n'` (`0x0A`) |

> [!NOTE]
> **Checksum Implementation Note (Firmware v0.1):**
> In the current DPU firmware (`serial_comm.c`), the UART RX ISR synchronizes on `'$'` and reads the next 15 bytes without rejecting frames on checksum mismatch. Additionally, `tx_checksum()` in `serial_comm.c` leaves its local accumulator uninitialized and is called with `size = 16` for standard 16-byte responses. Hosts should validate the 4-byte `$CMD` header and `\n` terminator rather than strictly dropping frames on byte 14 until checksum validation is tightened in a future firmware revision.

---

## 3. Command Reference

### 3.1 Telemetry & Status Commands

#### `$RUS` — Read Unit Status (Heartbeat / Ping)
- **Request:** `$RUS` + `10 × 'X'` + `[chk]` + `\n`
- **Response:** `$RUS` + `10 × 'X'` + `[chk]` + `\n`
- **Purpose:** Verifies that the DPU is powered and responsive on the serial bus.

#### `$RCS` — Read Counts Per Second (CPS)
- **Request:** `$RCS` + `10 × 'X'` + `[chk]` + `\n`
- **Response:**
  - `B4..B5`: `uint16_t` (LE) — gamma counts integrated over the most recent 1-second window.
  - `B6..B13`: `'X'` padding.

#### `$RDT` — Read Detector Temperature
- **Request:** `$RDT` + `10 × 'X'` + `[chk]` + `\n`
- **Response:**
  - `B4..B7`: `uint32_t` (LE) — TMP102 temperature in millidegrees Celsius, offset-encoded around `0x7FFFFFFF` (`2147483647`):
    $$\text{raw} = \texttt{0x7FFFFFFF} + \lfloor T_{\text{°C}} \times 1000 \rfloor$$
    $$T_{\text{°C}} = \frac{\text{raw} - 2147483647}{1000.0}$$
  - `B8..B13`: `'X'` padding.

#### `$RBV` — Read SiPM Bias Voltage
- **Request:**
  - `B4`: Mode selector:
    - `0x00` — Return active DAC setpoint (`current_bias_voltage`)
    - `0x01` (any non-zero) — Return live ADC-measured bias voltage (`read_bias_adc_uv()`)
  - `B5..B13`: `'X'` padding.
- **Response:**
  - `B4..B7`: `uint32_t` (LE) — bias voltage in microvolts (µV). Divide by `1,000,000` for Volts.
  - `B8..B13`: `'X'` padding.

#### `$RIL` — Read Comparator Interrupt Threshold Level
- **Request:** `$RIL` + `10 × 'X'` + `[chk]` + `\n`
- **Response:**
  - `B4..B5`: `uint16_t` (LE) — raw 12-bit RP2040 ADC reading (`0..4095`, `806 µV/LSB`) of the AFE comparator threshold (`INT_LEVEL`, sampled via CD74HC4051 MUX channel 6).
  - `B6..B13`: `'X'` padding.

#### `$RDE` — Read Deposited Energy Rate
- **Request:** `$RDE` + `10 × 'X'` + `[chk]` + `\n`
- **Response:**
  - `B4..B7`: `uint32_t` (LE) — net deposited energy rate in `keV/s` (after subtracting `intrinsic_kevs` for self-radioactive crystals such as LYSO).
  - `B8..B13`: `'X'` padding.

#### `$RDG` — Read Absorbed Dose Rate (Air/Crystal Kerma)
- **Request:** `$RDG` + `10 × 'X'` + `[chk]` + `\n`
- **Response:**
  - `B4..B7`: `float32` (IEEE-754 LE) — absorbed dose rate in `nGy/s`, computed as `energy_per_second_kev * nGys_coeff`.
  - `B8..B13`: `'X'` padding.

#### `$RDS` — Read Equivalent Dose Rate
- **Request:** `$RDS` + `10 × 'X'` + `[chk]` + `\n`
- **Response:**
  - `B4..B7`: `float32` (IEEE-754 LE) — equivalent dose rate in `µSv/h`, computed as `energy_per_second_kev * uSvh_coeff`.
  - `B8..B13`: `'X'` padding.

#### `$RST` — Read Detector Head Type
- **Request:** `$RST` + `10 × 'X'` + `[chk]` + `\n`
- **Response:**
  - `B4`: `uint8_t` detector type ID stored in the SiPM Carrier EEPROM:
    - `0` — `Undefined`
    - `1` — `Custom`
    - `2` — `AFBR + LYSO`
    - `3` — `AFBR + CsI`
    - `4` — `MicroFC + CsI`
  - `B5..B13`: `'X'` padding.

---

### 3.2 Gamma Spectrum (4096-Channel Histogram) Commands

#### `$RHG` — Read Single Histogram Channel
- **Request:**
  - `B4..B5`: `uint16_t` (LE) — channel index `0..4095` (clamped to `4095`).
  - `B6..B13`: `'X'` padding.
- **Response:**
  - `B4..B7`: `uint32_t` (LE) — accumulated counts in the requested channel.
  - `B8..B13`: `'X'` padding.

#### `$RHB` — Read 128-Channel Histogram Block (Fast Bulk Transfer)
The 4096-channel spectrum is divided into **32 blocks** (`block_num = 0..31`) of **128 bins** each.
- **Request (16 bytes):**
  - `B4`: `uint8_t` — block index `0..31`.
  - `B5..B13`: `'X'` padding.
- **Response (518 bytes):**
  - `B0..B3`: `"$RHB"`
  - `B4..B515`: `128 × uint32_t` (LE) counts for channels `block_num * 128` through `block_num * 128 + 127`.
  - `B516`: checksum, `B517`: `'\n'`.

#### `$SCH` — Clear Histogram (Recommended)
- **Request:** `$SCH` + `10 × 'X'` + `[chk]` + `\n`
- **Response:** `$SCH` + `10 × 'X'` + `[chk]` + `\n`
- **Behavior:** Sends ACK and zeroes all 4096 histogram bins.

#### `$SRH` — Clear Histogram (Legacy Alias)
- **Request:** `$SRH` + `10 × 'X'` + `[chk]` + `\n`
- **Response:** `$SRH` + `[B4 unchanged]` + `9 × 'X'` + `[chk]` + `\n`
- **Behavior:** Zeroes all 4096 bins. Prefer `$SCH` for new clients.

---

### 3.3 Calibration & Configuration Commands

#### `$REO` / `$SEO` — Read / Set Energy Calibration Offset
Linear energy calibration maps ADC channel $i \in [0, 4095]$ to photon energy:
$$E(i) = \text{energy\_offset} + \text{energy\_mult} \times i \quad [\text{keV}]$$

- **`$REO` Request:** `$REO` + `10 × 'X'` + `[chk]` + `\n`
- **`$REO` Response:** `B4..B5 = uint16_t` (LE) `energy_offset` (keV).
- **`$SEO` Request:** `B4..B5 = uint16_t` (LE) new `energy_offset` (keV); `B6..B13 = 'X'`.
- **`$SEO` Response:** `B4 = 0x01` (EEPROM write OK) or `0x00` (failed). Immediately persists to SiPM EEPROM (`0x52`) and recalculates `histogram_kev[4096]`.

#### `$REM` / `$SEM` — Read / Set Energy Calibration Multiplier
Transferred as a fixed-point `uint32_t` scaled by `1000` (i.e., `eV / channel`):
$$\text{wire\_val} = \lfloor \text{energy\_mult} \times 1000 \rfloor$$

- **`$REM` Request:** `$REM` + `10 × 'X'` + `[chk]` + `\n`
- **`$REM` Response:** `B4..B7 = uint32_t` (LE) `energy_mult * 1000`.
- **`$SEM` Request:** `B4..B7 = uint32_t` (LE) `energy_mult * 1000`; `B8..B13 = 'X'`.
- **`$SEM` Response:** `B4 = 0x01` (OK) or `0x00` (failed). Persists to SiPM EEPROM (`0x52`) and recalculates `histogram_kev[4096]`.

#### `$RID` / `$SID` — Read / Set Pulse Indicator Divider
Sets how many detected gamma counts trigger one pulse feedback event (click burst on `PULSE_LED`, onboard buzzer/vibrator if enabled).
- **`$RID` Request:** `$RID` + `10 × 'X'` + `[chk]` + `\n`
- **`$RID` Response:** `B4..B5 = uint16_t` (LE) divider (`1` = every pulse, `10` = every 10th pulse, etc.).
- **`$SID` Request:** `B4..B5 = uint16_t` (LE) new divider; `B6..B13 = 'X'`.
- **`$SID` Response:** `B4 = 0x01` (OK) or `0x00` (failed). Persists to DPU EEPROM (`0x50`).

#### `$RPS` / `$SPS` — Read / Set DPU Onboard Peripherals (Vibrator & Buzzer)
- **`$RPS` Request:** `$RPS` + `10 × 'X'` + `[chk]` + `\n`
- **`$RPS` Response:** `B4 = vibrator_en` (`0/1`), `B5 = buzzer_en` (`0/1`).
- **`$SPS` Request:**
  - `B4`: desired `vibrator_en` (`0` or `1`)
  - `B5`: desired `buzzer_en` (`0` or `1`)
  - `B9`: apply mask for vibrator (`1` = apply `B4`, `0` = ignore)
  - `B10`: apply mask for buzzer (`1` = apply `B5`, `0` = ignore)
  - Other payload bytes: `'X'`
- **`$SPS` Response:** `B4 = 0x01`. Changes are persisted to DPU EEPROM (`0x50`).

#### `$RCE` / `$SCE` — Read / Set Hardware Click Output (`PULSE_LED` 4 kHz Burst)
Controls whether the DPU outputs 5-cycle 4 kHz resonant click bursts on `GPIO15` (`PULSE_LED`), which feeds the WIM piezo driver and OLED pulse LEDs.
- **`$RCE` Request:** `$RCE` + `10 × 'X'` + `[chk]` + `\n`
- **`$RCE` Response:** `B4 = click_enable` (`0` or `1`).
- **`$SCE` Request:** `B4 = 0` (disable) or non-zero (enable); `B5..B13 = 'X'`.
- **`$SCE` Response:** `B4 = 0x01`. (Runtime setting; not written to EEPROM.)

#### `$SED` — Raw Single-Byte EEPROM Write
- **Request:**
  - `B4`: destination (`0` = DPU EEPROM at I2C `0x50`; `1` = SiPM Carrier EEPROM at I2C `0x52`)
  - `B5..B6`: `uint16_t` (LE) memory address
  - `B7`: `uint8_t` byte value to write
  - `B8..B13`: `'X'`
- **Response:** `B4 = 0x01` (write + readback verified) or `0x00` (failed). Automatically calls `load_config_from_eeprom()`.

#### `$SBR` — Switch UART Baud Rate
- **Request:** `B4 = baud_index` (`0..4`, see Section 1); `B5..B13 = 'X'`.
- **Response (sent at the PREVIOUS baud rate):**
  - On valid index: `B4 = 0x01`, `B5 = baud_index`, `B6..B13 = 'X'`. After TX FIFO drains + `5 ms`, the DPU switches UART0 to the new baud rate.
  - On invalid index: `B4 = 0x00`. Baud rate remains unchanged.

#### `$ERR` — Unsupported Command Response
- Returned whenever an unrecognized 3-letter header is received:
  - `$ERR` + `0xFF` + `9 × 'X'` + `[chk]` + `\n`.

---

## 4. Complete Command Summary Table

| Command | Direction | Payload (Request) | Payload (Response) | Resp Size |
| :--- | :--- | :--- | :--- | :---: |
| `$RUS` | Status | `'X'` padding | `'X'` padding | 16 B |
| `$RCS` | Telemetry | `'X'` padding | `uint16` CPS | 16 B |
| `$RDT` | Telemetry | `'X'` padding | `uint32` `0x7FFFFFFF + T*1000` | 16 B |
| `$RBV` | Telemetry | `B4`: `0`=setpoint, `1`=ADC | `uint32` bias (µV) | 16 B |
| `$RIL` | Telemetry | `'X'` padding | `uint16` raw 12-bit ADC | 16 B |
| `$RDE` | Dosimetry | `'X'` padding | `uint32` keV/s | 16 B |
| `$RDG` | Dosimetry | `'X'` padding | `float32` nGy/s | 16 B |
| `$RDS` | Dosimetry | `'X'` padding | `float32` µSv/h | 16 B |
| `$RST` | Info | `'X'` padding | `uint8` detector type ID | 16 B |
| `$RHG` | Spectrum | `uint16` channel `0..4095` | `uint32` bin count | 16 B |
| `$RHB` | Spectrum | `uint8` block `0..31` | `128 × uint32` bin counts | 518 B |
| `$SCH` | Spectrum | `'X'` padding | `'X'` padding (clears bins) | 16 B |
| `$SRH` | Spectrum | `'X'` padding | Legacy clear alias | 16 B |
| `$REO` / `$SEO` | Calibration | None / `uint16` offset (keV) | `uint16` offset / `uint8` ACK | 16 B |
| `$REM` / `$SEM` | Calibration | None / `uint32` `mult*1000` | `uint32` `mult*1000` / `uint8` ACK | 16 B |
| `$RID` / `$SID` | Indicator | None / `uint16` divider | `uint16` divider / `uint8` ACK | 16 B |
| `$RPS` / `$SPS` | Peripherals | None / `B4,B5` + masks `B9,B10` | `B4=vib, B5=buz` / `uint8` ACK | 16 B |
| `$RCE` / `$SCE` | Clicks | None / `uint8` `0/1` | `uint8` `0/1` / `uint8` ACK | 16 B |
| `$SED` | EEPROM | `B4`=dest, `B5..6`=addr, `B7`=val | `uint8` verify status (`0/1`) | 16 B |
| `$SBR` | Link | `B4`=baud index (`0..4`) | `B4`=ACK (`0/1`), `B5`=index | 16 B |
| `$ERR` | Error | — | `B4 = 0xFF` | 16 B |

---

## 5. I2C EEPROM Memory Maps

Both EEPROMs sit on RP2040 `I2C0` (`GPIO4 = SDA`, `GPIO5 = SCL`, 400 kHz) using 16-bit big-endian memory addresses and little-endian stored values.

### 5.1 SiPM Carrier EEPROM (`destination = 1`, I2C `0x52`, ZD24C128A)

| Address | Type | Size | Field | Units / Notes |
| :---: | :---: | :---: | --- | --- |
| `0x0000` | `uint16` | 2 B | `carier_id` | Unique carrier ID (`0xFFFF` = uninitialized) |
| `0x0002` | `uint8` | 1 B | `detector_type` | `0`=Undef, `1`=Custom, `2`=AFBR+LYSO, `3`=AFBR+CsI, `4`=MicroFC+CsI |
| `0x0003` | `uint32` | 4 B | `typical_breakdown` | SiPM breakdown voltage $V_{\text{br}}$ at ref temp (µV) |
| `0x0007` | `uint32` | 4 B | `max_bias` | Hard safety ceiling for bias voltage (µV, max `45000000`) |
| `0x000B` | `uint32` | 4 B | `tempco` | Breakdown temperature coefficient (µV/°C) |
| `0x000F` | `uint32` | 4 B | `overvoltage` | Operating overvoltage $V_{\text{ov}}$ above $V_{\text{br}}$ (µV) |
| `0x0013` | `uint32` | 4 B | `default_bias_temp` | Reference temperature for $V_{\text{br}}$ (m°C, e.g., `25000` = 25.0 °C) |
| `0x0017` | `uint32` | 4 B | `bias_corr_interval` | Temperature compensation period (µs, e.g., `10000000` = 10 s) |
| `0x001B` | `uint16` | 2 B | `energy_offset` | Linear energy calibration intercept (keV) |
| `0x001D` | `uint32` | 4 B | `energy_mult` | Fixed-point slope `keV_per_ch * 1000` (eV/channel) |
| `0x0021` | `uint32` | 4 B | `intrinsic_kevs` | Intrinsic crystal self-activity energy subtraction (keV/s) |
| `0x0025` | `double` | 8 B | `nGys_coeff` | IEEE-754 float64 multiplier: `keV/s → nGy/s` |
| `0x002D` | `double` | 8 B | `uSvh_coeff` | IEEE-754 float64 multiplier: `keV/s → µSv/h` |

### 5.2 DPU Board EEPROM (`destination = 0`, I2C `0x50`, M24C64)

| Address | Type | Size | Field | Notes |
| :---: | :---: | :---: | --- | --- |
| `0x0000` | `uint16` | 2 B | `board_id` | Unique DPU board ID (`0xFFFF` = uninitialized) |
| `0x0002` | `uint8` | 1 B | `buzzer_en` | DPU onboard buzzer enable (`0/1`) |
| `0x0003` | `uint8` | 1 B | `vibrator_en` | DPU coin vibration motor enable (`0/1`) |
| `0x0004` | `uint64` | 8 B | `debug_mask` | Bitmask controlling periodic USB debug output |
| `0x000C` | `uint8` | 1 B | `debug_print_en` | Periodic USB debug output enable (`0/1`) |
| `0x000D` | `uint8` | 1 B | `LEDs_en` | Status / UART / pulse LEDs enable (`0/1`) |
| `0x000E` | `uint16` | 2 B | `indicator_cps_divder` | Counts per pulse indicator trigger |

---

## 6. USB-CDC Interactive Debug & Calibration CLI

Connecting a PC to the DPU's **USB-C port (`USBC1`)** exposes a virtual serial terminal (`115200 8N1`, newline-terminated ASCII commands) used for initial board provisioning, EEPROM initialization, and crystal calibration:

| Command | Arguments | Description |
| :--- | :--- | --- |
| `help` | — | Print all commands and debug mask bit meanings |
| `printconf` | — | Dump full active SiPM Carrier and DPU configurations |
| `debugstart` / `debugstop` | — | Start or stop 1 Hz live telemetry output (`Ctrl+C` also stops) |
| `printdbgmask` / `setdbgmask` | `<uint64>` | View or set 1 Hz debug printout bitmask (see below) |
| `defaultsipmeeprom` | `<ID> <TYPE>` | Write preset SiPM EEPROM (`TYPE`: `2`=AFBR+LYSO, `3`=AFBR+CsI, `4`=MicroFC+CsI) and reboot |
| `defaultmeaseeprom` | `<ID>` | Write default DPU EEPROM config and reboot |
| `setovervoltage` | `<uV>` | Set SiPM overvoltage in µV (updates DAC immediately & saves to EEPROM) |
| `setenoffset` | `<keV>` | Set linear energy calibration offset (keV) |
| `setenmult` | `<float>` | Set linear energy calibration slope (keV/channel) |
| `setintren` | `<keV/s>` | Set intrinsic crystal activity subtraction (keV/s) |
| `setngyscoeff` | `<double>` | Set absorbed dose conversion factor (`keV/s → nGy/s`) |
| `setusvhcoeff` | `<double>` | Set equivalent dose conversion factor (`keV/s → µSv/h`) |
| `setinddiv` | `<uint16>` | Set indicator CPS divider |
| `setbuzzer` / `setvibrator` / `setleds` | `<0\|1>` | Toggle DPU onboard peripherals |
| `writeeeprom` / `readeeprom` | `<dest> <addr> [val]` | Low-level single-byte EEPROM read/write (`dest`: `0`=DPU, `1`=SiPM) |

**Debug Mask Bits (`setdbgmask`):**
- Bit 0 (`1`): `internal_errors` bitfield
- Bit 1 (`2`): SiPM Carrier ID & detector type
- Bit 2 (`4`): Bias setpoint, DAC target, live TMP102 temperature, and ADC-measured bias
- Bit 3 (`8`): IRQ CPS and hardware PIO edge-counter CPS
- Bit 4 (`16`): Firmware build date/time
- Bit 5 (`32`): `keV/s`, `nGy/s`, equivalent `µSv/h`, effective `µSv/h`, tissue weighting factor
- Bit 6 (`64`): Intrinsic `keV/s`, energy multiplier, and energy offset
