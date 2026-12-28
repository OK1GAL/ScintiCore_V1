# ScintiCore WIM BLE GATT Protocol Specification

This document defines the Bluetooth Low Energy (BLE) GATT service, characteristics, binary data formats, and streaming mechanics implemented by the **ScintiCore Wireless Interface Module (WIM V2)** on the **ESP32-C6** ([firmware/wim/main/ble_task.c](../../firmware/wim/main/ble_task.c)) and consumed by the **ScintiCore Android App** ([software/android/.../ScintillatorBleManager.kt](../../software/android/app/src/main/java/com/ok1gal/scinticore/ScintillatorBleManager.kt)).

---

## 1. GAP & Link Layer Parameters

| Parameter | Value |
| --- | --- |
| **BLE Stack** | ESP-IDF NimBLE (BLE 5.0) |
| **GAP Device Name** | `ScintiCore` (included as Complete Local Name in advertising packet) |
| **Advertising Mode** | General Discoverable, Undirected Connectable (`BREDR_UNSUP`) |
| **Recommended ATT MTU** | `512` bytes (client should initiate MTU exchange immediately on connect) |
| **Security** | LE Secure Connections **Just Works** bonding (`NO_INPUT_OUTPUT`, no MITM, no PIN). Pairing is optional: no characteristic requires encryption. Bonding keys are persisted in NVS, so a bond survives WIM power cycles. If a phone re-pairs while the WIM still holds an old bond, the WIM discards its old record and accepts the new pairing. |
| **Byte Order** | **Little-Endian** for all multi-byte integers and IEEE-754 floats |
| **Base 128-bit UUID** | `555aXXXX-0000-467a-9538-01f0652c74e8` |

> [!NOTE]
> NimBLE stores 128-bit UUIDs in reversed (little-endian) byte order in C source (`0xe8, 0x74, 0x2c, 0x65, ...`). All UUIDs listed below are in standard RFC 4122 big-endian string notation as seen by Android, iOS, Web Bluetooth, and `bleak`.

---

## 2. GATT Service Overview

**Primary Service UUID:** `555a0001-0000-467a-9538-01f0652c74e8`

| Characteristic | UUID | Properties | Payload Size | Description |
| :--- | :--- | :---: | :---: | --- |
| **Live Telemetry** | `555a0002-0000-467a-9538-01f0652c74e8` | `NOTIFY` | 7 B | 1 Hz push of CPS, dose rate, and battery % |
| **Hardware Stats** | `555a0003-0000-467a-9538-01f0652c74e8` | `READ` | 8 B | Detector temperature and SiPM bias voltage |
| **Detector Config** | `555a0004-0000-467a-9538-01f0652c74e8` | `READ`, `WRITE` | 12 B | DPU peripherals, energy calibration, indicator divider |
| **UI & Audio Config** | `555a0005-0000-467a-9538-01f0652c74e8` | `READ`, `WRITE` | 5 B | WIM buzzer, clicker, OLED log/sleep, BLE click stream |
| **Detector Command** | `555a0006-0000-467a-9538-01f0652c74e8` | `WRITE` | 1 B | One-shot commands (clear spectrum) |
| **Spectrum Request** | `555a0007-0000-467a-9538-01f0652c74e8` | `WRITE` | 4 B | Request transfer of a channel range `[start, len]` |
| **Spectrum Data** | `555a0008-0000-467a-9538-01f0652c74e8` | `NOTIFY` | `4 + 4×N` B | Chunked 32-bit histogram channel notifications |
| **Power Control** | `555a0009-0000-467a-9538-01f0652c74e8` | `WRITE` | 1 B | Remote graceful shutdown trigger |
| **Click Stream** | `555a000a-0000-467a-9538-01f0652c74e8` | `NOTIFY` | 1 B | Real-time per-pulse audio click notifications |

---

## 3. Characteristic Specifications

### 3.1 Live Telemetry (`555a0002-0000-467a-9538-01f0652c74e8`)
- **Properties:** `NOTIFY`
- **Rate:** Pushed automatically at **1 Hz** whenever a client is connected.
- **Length:** 7 bytes

| Offset | Size | Type | Field | Units / Range |
| :---: | :---: | :---: | --- | --- |
| `0` | 2 B | `uint16_t` | `cps` | Counts per second (`0..65535`) |
| `2` | 4 B | `float32` | `equivalent_dose_usvh` | Equivalent dose rate (`µSv/h`) |
| `6` | 1 B | `uint8_t` | `battery_percentage` | Li-Ion battery state of charge (`0..100` %) |

---

### 3.2 Hardware Stats (`555a0003-0000-467a-9538-01f0652c74e8`)
- **Properties:** `READ`
- **Length:** 8 bytes

| Offset | Size | Type | Field | Units |
| :---: | :---: | :---: | --- | --- |
| `0` | 4 B | `float32` | `temperature` | SiPM carrier temperature (`°C`) |
| `4` | 4 B | `float32` | `bias` | SiPM bias voltage (`V`) |

> [!NOTE]
> In the current WIM firmware (`detector.c`), `temperature` is refreshed continuously via `$RDT` every second, while live bias polling via `$RBV` is not yet scheduled inside `detector_refresh_task()` (so `bias` currently reports `0.0f` unless updated in `detector.c`).

---

### 3.3 Detector Configuration (`555a0004-0000-467a-9538-01f0652c74e8`)
- **Properties:** `READ`, `WRITE`
- **Length:** 12 bytes

| Offset | Size | Type | Field | Description |
| :---: | :---: | :---: | --- | --- |
| `0` | 1 B | `uint8_t` | `buzzer` | DPU onboard buzzer flag (`0/1`; unused in WIM stack — WIM uses its own piezo via `555a0005`) |
| `1` | 1 B | `uint8_t` | `vibrator` | DPU coin vibrator flag (`0/1`; currently unused in WIM stack) |
| `2` | 4 B | `float32` | `en_mult` | Energy calibration slope (`keV / channel`) |
| `6` | 4 B | `int32_t` | `en_offset` | Energy calibration offset (`keV`) |
| `10` | 2 B | `uint16_t` | `indicator_divider` | Pulse indicator divider (`N` counts per click/flash) |

**Write Behavior:**
- If `en_mult` or `en_offset` differs from the cached value, WIM asynchronously forwards `$SEO` and `$SEM` to the DPU (persisting them to the SiPM Carrier EEPROM).
- If `indicator_divider` differs from the cached value, WIM asynchronously forwards `$SID` to the DPU (persisting it to the DPU EEPROM).

---

### 3.4 UI & Audio Configuration (`555a0005-0000-467a-9538-01f0652c74e8`)
- **Properties:** `READ`, `WRITE`
- **Length:** 5 bytes (persisted immediately to ESP32-C6 NVS flash on write)

| Offset | Size | Type | Field | Description |
| :---: | :---: | :---: | --- | --- |
| `0` | 1 B | `uint8_t` | `beep_enabled` | WIM UI button feedback beeps (`0/1`) |
| `1` | 1 B | `uint8_t` | `click_enable` | WIM piezo speaker gamma click audio (`0/1`) |
| `2` | 1 B | `uint8_t` | `histogram_log` | OLED spectrum display scale (`0` = linear, `1` = logarithmic) |
| `3` | 1 B | `uint8_t` | `display_sleep` | OLED auto-sleep after 30 s inactivity on battery (`0/1`) |
| `4` | 1 B | `uint8_t` | `ble_clicks_enabled` | Enable real-time notifications on Click Stream (`555a000a`) (`0/1`) |

---

### 3.5 Detector Command (`555a0006-0000-467a-9538-01f0652c74e8`)
- **Properties:** `WRITE`
- **Length:** 1 byte

| Value | Action |
| :---: | --- |
| `0x01` | Queue `$SCH` command to clear the 4096-channel spectrum on the DPU |

---

### 3.6 Spectrum Request (`555a0007-0000-467a-9538-01f0652c74e8`)
- **Properties:** `WRITE`
- **Length:** 4 bytes

| Offset | Size | Type | Field | Description |
| :---: | :---: | :---: | --- | --- |
| `0` | 2 B | `uint16_t` | `start_idx` | Starting channel index (`0..4095`) |
| `2` | 2 B | `uint16_t` | `length` | Number of consecutive channels to transmit (e.g., `4096` = `0x00, 0x10` for full spectrum) |

**Example (Full 4096-channel request):**
```text
00 00 00 10   // start_idx = 0, length = 4096
```

---

### 3.7 Spectrum Data (`555a0008-0000-467a-9538-01f0652c74e8`)
- **Properties:** `NOTIFY`
- **Length:** `4 + (chunk_size × 4)` bytes

| Offset | Size | Type | Field | Description |
| :---: | :---: | :---: | --- | --- |
| `0` | 2 B | `uint16_t` | `current_start` | Channel index of the first count in this packet |
| `2` | 2 B | `uint16_t` | `chunk_size` | Number of 32-bit channel values in this packet (`N`) |
| `4` | `4×N` B | `uint32_t[N]` | `counts` | Channel counts for `[current_start .. current_start + N - 1]` |

#### Dynamic MTU Chunking & Pacing
When a spectrum request is pending, `ble_app_task` automatically adapts each notification to the negotiated ATT MTU:
$$\text{max\_channels} = \min\!\left(125,\; \max\!\left(1,\; \left\lfloor\frac{\text{MTU} - 7}{4}\right\rfloor\right)\right)$$
- Subtract `3` bytes for the BLE ATT Notification header and `4` bytes for `(current_start, chunk_size)`.
- At `MTU = 512`, `max_channels = 125` (`504` bytes/packet → **33 packets** for all 4096 bins).
- A `15 ms` inter-packet delay (`vTaskDelay(pdMS_TO_TICKS(15))`) prevents NimBLE mbuf exhaustion, delivering a complete 4096-channel spectrum in **~0.5 seconds**.

---

### 3.8 Power Control (`555a0009-0000-467a-9538-01f0652c74e8`)
- **Properties:** `WRITE`
- **Length:** 1 byte

| Value | Action |
| :---: | --- |
| `0x69` | Initiate graceful 3-second shutdown (`PM_STATE_GO_TO_OFF`). Displays `"TURNING OFF"` countdown on the OLED and then de-asserts `PON_PIN` (GPIO5), cutting main battery power via `TPS22917`. |

---

### 3.9 Real-Time Click Stream (`555a000a-0000-467a-9538-01f0652c74e8`)
- **Properties:** `NOTIFY`
- **Length:** 1 byte (constant dummy payload `0x01`)
- **Mechanism:**
  - The DPU outputs a 5-cycle 4 kHz resonant pulse burst (`~1.25 ms` total duration) on `PULSE_LED` for every Nth gamma event (per `indicator_divider`).
  - The WIM monitors `PULSE_INPUT_PIN` (`GPIO22`) on rising edges via an IRAM ISR (`pulse_isr_handler`) with a **3 ms lockout filter** so each 4 kHz burst produces exactly **one** BLE notification.
  - Only active when `ble_clicks_enabled == 1` (characteristic `555a0005`, byte 4) and a client is subscribed.
  - At high count rates, increase `indicator_divider` (via `555a0004`) to keep BLE notification traffic well below link saturation.

---

## 4. Typical Client Session Sequence

```mermaid
sequenceDiagram
    participant App as Mobile / PC Client
    participant WIM as WIM V2 (ESP32-C6)
    participant DPU as DPU (RP2040)

    App->>WIM: Connect ("ScintiCore") & Request MTU 512
    WIM-->>App: MTU Negotiated (e.g. 512)
    App->>WIM: Enable NOTIFY on Telemetry (0002), Spectrum Data (0008), Clicks (000a)
    App->>WIM: READ Hardware Stats (0003), Detector Config (0004), UI Config (0005)
    WIM-->>App: Initial stats & config payloads

    loop Every 1 s
        WIM->>DPU: UART $RCS, $RDS, $RDT, $RHB (block rotation)
        DPU-->>WIM: Live telemetry + 128-bin block
        WIM-->>App: NOTIFY Telemetry (0002): CPS, uSv/h, Battery %
    end

    App->>WIM: WRITE Spectrum Request (0007): start=0, len=4096
    loop 33 chunks (~15 ms spacing @ MTU 512)
        WIM-->>App: NOTIFY Spectrum Data (0008): [start, count, uint32[]]
    end

    App->>WIM: WRITE Detector Command (0006): 0x01 (Clear)
    WIM->>DPU: UART $SCH
    DPU-->>WIM: $SCH ACK
```

---

## 5. Minimal Python (`bleak`) Client Example

```python
import asyncio
import struct
from bleak import BleakClient, BleakScanner

SVC_UUID      = "555a0001-0000-467a-9538-01f0652c74e8"
TELEM_UUID    = "555a0002-0000-467a-9538-01f0652c74e8"
SPEC_REQ_UUID = "555a0007-0000-467a-9538-01f0652c74e8"
SPEC_DAT_UUID = "555a0008-0000-467a-9538-01f0652c74e8"

spectrum = [0] * 4096

def on_telemetry(_, data: bytearray):
    cps, dose_usvh, batt = struct.unpack("<HfB", data[:7])
    print(f"CPS: {cps:5d} | Dose: {dose_usvh:7.3f} uSv/h | Battery: {batt:3d}%")

def on_spectrum(_, data: bytearray):
    start, count = struct.unpack_from("<HH", data, 0)
    vals = struct.unpack_from(f"<{count}I", data, 4)
    spectrum[start:start + count] = vals
    if start + count >= 4096:
        print(f"Full 4096-ch spectrum received (total counts: {sum(spectrum)})")

async def main():
    dev = await BleakScanner.find_device_by_name("ScintiCore")
    if not dev:
        raise RuntimeError("ScintiCore not found")
    async with BleakClient(dev) as client:
        await client.start_notify(TELEM_UUID, on_telemetry)
        await client.start_notify(SPEC_DAT_UUID, on_spectrum)
        await client.write_gatt_char(SPEC_REQ_UUID, struct.pack("<HH", 0, 4096))
        await asyncio.sleep(10)

asyncio.run(main())
```
