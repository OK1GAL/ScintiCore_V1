# ScintiCore DPU Firmware (RP2040)

Firmware for the **ScintiCore Digital Processing Unit (DPU v1)** running on the dual-core **Raspberry Pi RP2040** microcontroller using the Raspberry Pi Pico C/C++ SDK (`v2.2.0`).

---

## Key Features

- **Dual-Core Architecture (`SiPMDetector.c`):**
  - **Core 1 (Real-Time Acquisition):** Rising-edge GPIO interrupt on `INT` (`GPIO18`) reads 12-bit `PEAK` voltage on `ADC0` (`GPIO26`), filters out RP2040 ADC DNL errata bins (`511`, `1535`, `2559`, `3583`), pulses `DETECTOR_RESET` (`GPIO19`) for `10 µs`, accumulates a 4096-channel `uint32_t` spectrum, and runs a hardware **PIO edge counter** (`pulse_counter.pio`) on `INT` plus non-blocking 4 kHz resonant click burst synthesis on `PULSE_LED` (`GPIO15`).
  - **Core 0 (Control & Communications):** Closed-loop SiPM temperature compensation (`TMP102` + `DAC8411`), HV bias tolerance monitoring (`CD74HC4051` analog MUX), binary UART/RS-485 host protocol (`serial_comm.c`), USB-CDC debug & calibration CLI (`debug.c`), and haptic/buzzer feedback.
- **Dual I2C EEPROM Persistence (`eeprom.c`):**
  - **SiPM Carrier EEPROM (`0x52`):** Stores SiPM bias parameters, tempco, energy calibration, intrinsic activity subtraction, and dose-rate conversion factors.
  - **DPU Board EEPROM (`0x50`):** Stores board ID, buzzer/vibrator/LED toggles, debug mask, and pulse indicator divider.

---

## Building & Flashing

### Prerequisites
- **Raspberry Pi Pico SDK** (`v2.2.0` recommended; `PICO_SDK_PATH` environment variable set, or Raspberry Pi Pico VS Code extension)
- `arm-none-eabi-gcc` (`14.2` or compatible), `cmake` (`>= 3.13`), `ninja` or `make`

### Build Commands

```bash
cd firmware/dpu
mkdir -p build && cd build
cmake ..
make -j$(nproc)
```

This produces `SiPMDetector.uf2` (for USB BOOTSEL drag-and-drop flashing) and `SiPMDetector.elf` (for SWD debugging via `U5`).

### Flashing via USB-C (`USBC1`)
1. Hold the **`BOOT`** button (`SW1`) on the DPU while plugging in USB-C (or press **`RESET`** `SW2` while holding `BOOT`).
2. Copy `build/SiPMDetector.uf2` onto the mounted `RPI-RP2` mass storage drive.
3. Open a serial terminal (`115200 8N1`) on the newly enumerated USB-CDC port and type `help` to verify.

---

## Source File Overview

| File | Responsibility |
| :--- | :--- |
| `SiPMDetector.c` | `main()` and `core1_entry()` startup and superloops |
| `detector.c` | Peak-hold IRQ handler, 4096-ch histogram, energy & dose-rate integration, PIO pulse counter |
| `pulse_counter.pio` | RP2040 PIO hardware rising-edge counter on `INT` |
| `BIAS.c` / `DAC8411.c` | Temperature-compensated HV bias control and bit-banged 24-bit `DAC8411` driver |
| `TMP102.c` | I2C driver for the `TMP102` (`0x48`) SiPM temperature sensor |
| `eeprom.c` | I2C EEPROM read/write helpers and built-in detector head presets |
| `serial_comm.c` | Binary UART / RS-485 protocol handler (see [DPU Serial Protocol](../../docs/protocols/dpu_serial_protocol.md)) |
| `debug.c` | Interactive USB-CDC CLI and configurable 1 Hz telemetry printout |
| `hw_ifc.c` | GPIO, ADC MUX, PWM buzzer, vibrator, and non-blocking 4 kHz `PULSE_LED` driver |
| `header.h` | Shared pin definitions, data structures, and EEPROM address maps |

For complete protocol documentation and calibration instructions, see:
- [DPU Serial Protocol Specification](../../docs/protocols/dpu_serial_protocol.md)
- [Calibration & Custom Crystal Guide](../../docs/calibration_guide.md)
