# ScintiCore Android Companion App

Native Android companion application for **ScintiCore V1**, written in **Kotlin + Jetpack Compose** using the Nordic Semiconductor Android BLE Library, OsmDroid maps, Room SQLite, and MPAndroidChart.

---

## Features

- **BLE 5.0 Connection & Foreground Service (`ScintillatorBleManager.kt`, `RadiationForegroundService.kt`):** Maintains persistent background connectivity to `ScintiCore` with automatic MTU 512 negotiation.
- **Live Dashboard:** Real-time dose rate (`µSv/h`), count rate (`CPS`), rolling 120-second charts, detector temperature (`°C`), and battery state of charge.
- **4096-Channel Gamma Spectrometer (`SpectrumScreen`):** Full-resolution spectrum download via BLE chunking, linear & logarithmic Y-axis scaling, configurable moving-average smoothing, and remote hardware spectrum clear.
- **Real-Time Phone Audio Clicker:** Synthesizes a sharp 4 kHz exponential-decay Geiger tick (`SoundPool`) triggered live by WIM BLE click notifications (`555a000a`).
- **GPS Radiation Mapping & Survey Logging (`Database.kt`, `LocationTracker.kt`, `LoggingManager.kt`):**
  - Records timestamped, geotagged survey tracks in a local Room SQLite database with configurable interval and optional averaging.
  - Visualizes survey tracks on offline-capable **OpenStreetMap (OsmDroid)** maps color-coded by Dose Rate or CPS.
  - Exports tracks to **CSV** (semicolon-delimited) and **GPX** (with `<dose>` and `<cps>` trackpoint extensions) via Android Storage Access Framework (SAF).
- **Configurable Alarms (`AlarmController.kt`, `AlarmModels.kt`):** Independent audible/notification thresholds for **Dose Rate (µSv/h)**, **CPS**, and **Temperature (°C)** with configurable mute timer.
- **Remote Hardware Configuration & Calibration:** Adjust energy calibration (`energyMultiplier`, `energyOffset`), indicator CPS divider, DPU buzzer/vibrator, WIM clicks/beeps/OLED sleep/log mode, and trigger remote device power-off.

---

## Building in Android Studio

### Requirements
- **Android Studio** (Ladybug / Meerkat or newer) with JDK 17+
- **Android SDK** (`minSdk = 29` / Android 10+, `compileSdk = 37` / latest installed SDK — adjust `compileSdk` & `targetSdk` in `app/build.gradle.kts` if building against an earlier SDK such as `35` or `36`)

### Build Steps

1. Open `software/android/` in Android Studio (or run Gradle from the command line):
   ```bash
   cd software/android
   ./gradlew assembleDebug
   ```
2. Install the resulting APK from `app/build/outputs/apk/debug/` onto an Android device with Bluetooth LE and Location enabled.
3. Grant **Bluetooth Scan/Connect**, **Notifications**, and **Fine Location** (for GPS mapping) permissions when prompted.

For full BLE GATT details, see [WIM BLE GATT Protocol Specification](../../docs/protocols/wim_ble_gatt_protocol.md).
