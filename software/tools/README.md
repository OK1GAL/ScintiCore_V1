# ScintiCore Desktop Tools

## `dpu_diagnostics.py` *(Legacy)*

> [!WARNING]
> **Legacy Utility:** `dpu_diagnostics.py` is an **extremely old** early development tool and is missing a lot of functionality added to newer DPU firmware revisions (such as dose-rate readouts, energy calibration commands, baud-rate switching, and modern EEPROM fields). For calibration and configuration, prefer the **DPU USB-CDC console CLI** (see [Calibration Guide](../../docs/calibration_guide.md)) or the **ScintiCore Android App** (via WIM BLE).

A lightweight Python/Tkinter desktop diagnostic utility for talking directly to the **ScintiCore DPU** over a USB-to-UART or USB-to-RS485 adapter (`115200 8N1`) using the [DPU Serial Protocol](../../docs/protocols/dpu_serial_protocol.md).

### Capabilities
- Live readout of CPS, temperature (`TMP102`), DAC bias setpoint, ADC-measured bias voltage, and buzzer/vibrator states
- Toggle onboard vibrator and buzzer (`$SPS`)
- Read single histogram channels (`$RHG`) or download & plot the full 4096-channel spectrum via 32×128-bin blocks (`$RHB`)
- Export captured 4096-channel spectra to CSV
- Low-level 8/16/32-bit EEPROM writes (`$SED`) and default EEPROM provisioning

### Usage

Install dependencies and run:

```bash
pip install pyserial matplotlib numpy
python3 software/tools/dpu_diagnostics.py
```

*(Requires `tkinter`, e.g. `sudo apt install python3-tk` on Debian/Ubuntu. Connect via a 3.3 V USB-UART adapter to the DPU `FPC2` breakout or RS-485 interface.)*
