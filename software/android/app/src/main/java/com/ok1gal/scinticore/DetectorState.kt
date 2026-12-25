package com.ok1gal.scinticore

data class DetectorState(
    val batteryPercentage: Int = 0,
    val temperature: Float = 0f,
    val biasVoltage: Float = 0f,
    val cps: Int = 0,
    val doseRate: Float = 0f,
    val spectrum: IntArray = IntArray(4096),
    val isLoggingActive: Boolean = false,
    val logIntervalSeconds: Int = 1,
    val useAveraging: Boolean = false,
    val useLogScale: Boolean = false,
    val useSmoothing: Boolean = false,
    val smoothingFactor: Int = 1,
    val doseHistory: List<Float> = emptyList(),
    val cpsHistory: List<Int> = emptyList(),
    val isConnected: Boolean = false,
    val isScanning: Boolean = false,
    val deviceConfig: DeviceConfig = DeviceConfig(),
    val doseAlarm: AlarmState = AlarmState(AlarmType.DOSE),
    val cpsAlarm: AlarmState = AlarmState(AlarmType.CPS),
    val tempAlarm: AlarmState = AlarmState(AlarmType.TEMPERATURE),
    val alarmMuteDurationSeconds: Int = 300,
    val alarmMutedUntilTimestamp: Long? = null
) {
    override fun equals(other: Any?): Boolean {
        if (this === other) return true
        if (javaClass != other?.javaClass) return false
        other as DetectorState
        if (batteryPercentage != other.batteryPercentage) return false
        if (temperature != other.temperature) return false
        if (biasVoltage != other.biasVoltage) return false
        if (cps != other.cps) return false
        if (doseRate != other.doseRate) return false
        if (!spectrum.contentEquals(other.spectrum)) return false
        if (isLoggingActive != other.isLoggingActive) return false
        if (logIntervalSeconds != other.logIntervalSeconds) return false
        if (useAveraging != other.useAveraging) return false
        if (useLogScale != other.useLogScale) return false
        if (useSmoothing != other.useSmoothing) return false
        if (smoothingFactor != other.smoothingFactor) return false
        if (doseHistory != other.doseHistory) return false
        if (cpsHistory != other.cpsHistory) return false
        if (isConnected != other.isConnected) return false
        if (isScanning != other.isScanning) return false
        if (deviceConfig != other.deviceConfig) return false
        if (doseAlarm != other.doseAlarm) return false
        if (cpsAlarm != other.cpsAlarm) return false
        if (tempAlarm != other.tempAlarm) return false
        if (alarmMuteDurationSeconds != other.alarmMuteDurationSeconds) return false
        if (alarmMutedUntilTimestamp != other.alarmMutedUntilTimestamp) return false
        return true
    }

    override fun hashCode(): Int {
        var result = batteryPercentage
        result = 31 * result + temperature.hashCode()
        result = 31 * result + biasVoltage.hashCode()
        result = 31 * result + cps
        result = 31 * result + doseRate.hashCode()
        result = 31 * result + spectrum.contentHashCode()
        result = 31 * result + isLoggingActive.hashCode()
        result = 31 * result + logIntervalSeconds
        result = 31 * result + useAveraging.hashCode()
        result = 31 * result + useLogScale.hashCode()
        result = 31 * result + useSmoothing.hashCode()
        result = 31 * result + smoothingFactor
        result = 31 * result + doseHistory.hashCode()
        result = 31 * result + cpsHistory.hashCode()
        result = 31 * result + isConnected.hashCode()
        result = 31 * result + isScanning.hashCode()
        result = 31 * result + deviceConfig.hashCode()
        result = 31 * result + doseAlarm.hashCode()
        result = 31 * result + cpsAlarm.hashCode()
        result = 31 * result + tempAlarm.hashCode()
        result = 31 * result + alarmMuteDurationSeconds.hashCode()
        result = 31 * result + (alarmMutedUntilTimestamp?.hashCode() ?: 0)
        return result
    }
}

data class MapMarker(
    val latitude: Double,
    val longitude: Double,
    val doseRate: Float,
    val cps: Int
)
