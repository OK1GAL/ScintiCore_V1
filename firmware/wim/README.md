# ScintiCore WIM Firmware (ESP32-C6)

ESP-IDF firmware for the **ScintiCore Wireless Interface Module (WIM v2)** powered by the **ESP32-C6-MINI-1-H4**.

---

## Key Features

- **BLE 5.0 GATT Server (`ble_task.c`):** Built on NimBLE; advertises as `ScintiCore` with 1 Hz live telemetry, dynamic-MTU chunked 4096-channel spectrum downloads, remote configuration, remote power-off, and low-latency hardware-triggered click streaming. See the [WIM BLE GATT Protocol Specification](../../docs/protocols/wim_ble_gatt_protocol.md).
- **DPU UART Bridge (`detector.c`):** Polls CPS, dose rate, temperature, energy calibration, detector type, and rotates through all 32×128-bin histogram blocks over `UART1` (`GPIO20 = RX`, `GPIO21 = TX`). Also integrates cumulative total dose (`live_total_dose` in µSv).
- **Standalone OLED UI (`UI.c`, `UI_task.c`, `sh1107.c`, `graphics.c`, `menu.c`):** Drives the `1.3″ 128×64 SH1107` OLED (`I2C 0x3C`) with live Dashboard (dose rate, CPS, cumulative dose, temp, BLE icon, battery %), real-time Linear/Log Gamma Spectrum, 200-second CPS Trend Chart, Info screen (BT MAC, build date, detector type), and Settings menu persisted in NVS (`nvs_config.c`).
- **Single-Button Ergonomics (`buttons.c`, `UI_task.c`):**
  - **Single Click:** Open Menu / Move cursor down / Toggle edit value / Wake screen
  - **Double Click:** Cycle views (`Dashboard → Spectrum → CPS Chart`) / Select menu item / Cancel pending shutdown
  - **Long Press (`1 s`):** Back / Clear CPS trend history
  - **Shutdown Hold (`10 s`):** Start graceful 3-second power-off countdown
- **Power Management (`power_management.c`):** Calibrated Li-Ion battery voltage & percentage curve (`BAT_ADC_PIN` `GPIO0`), USB VBUS detection (`GPIO4`), 30-second OLED auto-sleep on battery, and `PON_PIN` (`GPIO5`) hardware power latch control. With USB attached `VDD` cannot be cut by the latch, so shutdown (and plugging in USB) results in a deep-sleep soft-off that only the power button wakes.

---

## Building & Flashing

### Prerequisites
- **ESP-IDF v5.3+** (or ESP-IDF v6.0+ matching `driver/i2c_master.h` & `esp_adc/adc_oneshot.h`) with `esp32c6` target support.
- A `.devcontainer` configuration is included if you prefer containerized builds.

### Build & Flash Commands

```bash
cd firmware/wim
idf.py set-target esp32c6
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

> [!TIP]
> On **WIM v2**, you can flash via the onboard **USB-C port (`J2`)** using the ESP32-C6 native USB-Serial/JTAG controller, or via the 6-pin **Tag-Connect `TC2030` (`J1`)** UART0 header (`C6_U0TXD`, `C6_U0RXD`, `C6_IO9` boot strap).

---

## GPIO Pin Mapping (ESP32-C6)

| GPIO | Signal | Function |
| :---: | :--- | --- |
| `0` | `BAT_ADC_PIN` | Battery voltage divider ADC input (`1.4545:1`) |
| `1` | `DISP_PSU_EN_PIN` | Enables OLED `TPS61040` high-voltage boost rail |
| `2` | `STATUS_LED_PIN` | 1 Hz alive indicator LED |
| `3` | `BTN_MID_PIN` | Multi-function UI button input |
| `4` | `USB_V_PRESENT_PIN` | USB VBUS presence sense |
| `5` | `PON_PIN` | Main system power latch (`TPS22917`) |
| `6` / `7` | `I2C_SDA` / `I2C_SCL` | 400 kHz I2C bus to `SH1107` OLED (`0x3C`) |
| `15` | `BB_3V3_PGOOD_PIN` | 3.3 V buck-boost power-good |
| `18` / `19` | `BB_5V_EN` / `BB_5V_PGOOD` | 5 V buck-boost enable & power-good |
| `20` / `21` | `DETECTOR_RX` / `DETECTOR_TX` | `UART1` to DPU (`115200` bps default) |
| `22` | `PULSE_INPUT_PIN` | Rising-edge ISR for BLE real-time click stream |
| `23` | `SPEAKER_PIN` | LEDC PWM output to `SN74LVC1G32` → `PAM8904` piezo driver |
