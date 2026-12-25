package com.ok1gal.scinticore

enum class AlarmType(
    val id: String,
    val displayName: String,
    val unit: String,
    val defaultThreshold: Float,
    val minRange: Float,
    val maxRange: Float
) {
    DOSE("dose", "Dose Rate", "μSv/h", 1.0f, 0.0f, 100.0f),
    CPS("cps", "Counts Per Second", "CPS", 100.0f, 0.0f, 5000.0f),
    TEMPERATURE("temperature", "Temperature", "°C", 40.0f, -20.0f, 80.0f)
}

data class AlarmState(
    val type: AlarmType,
    val enabled: Boolean = false,
    val threshold: Float = type.defaultThreshold,
    val lastTriggeredTimestamp: Long? = null,
    val mutedUntilTimestamp: Long? = null
)
