package com.ok1gal.scinticore

data class TelemetryState(
    val cps: Int = 0,
    val doseRate: Float = 0.0f,
    val batteryPercentage: Int = 0
)

data class HardwareStatsState(
    val temperature: Float = 0.0f,
    val biasVoltage: Float = 0.0f
)

data class SpectrumChunk(
    val startIndex: Int,
    val chunkSize: Int,
    val data: IntArray
)

data class DeviceConfig(
    val beepEnabled: Boolean = false,
    val clickEnabled: Boolean = false,
    val histogramLog: Boolean = false,
    val displaySleep: Boolean = false,
    val buzzerEnabled: Boolean = false,
    val vibratorEnabled: Boolean = false,
    val energyMultiplier: Float = 1.0f,
    val energyOffset: Int = 0,
    val indicatorDivider: Int = 1,
    val bleClicksEnabled: Boolean = false
)
