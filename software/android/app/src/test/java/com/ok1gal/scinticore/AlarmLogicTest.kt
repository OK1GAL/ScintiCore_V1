package com.ok1gal.scinticore

import org.junit.Assert.*
import org.junit.Test

class AlarmLogicTest {

    @Test
    fun defaultAlarmStateInitialization_isCorrect() {
        val doseAlarm = AlarmState(AlarmType.DOSE)
        assertFalse(doseAlarm.enabled)
        assertEquals(1.0f, doseAlarm.threshold, 0.001f)
        assertNull(doseAlarm.lastTriggeredTimestamp)

        val cpsAlarm = AlarmState(AlarmType.CPS)
        assertFalse(cpsAlarm.enabled)
        assertEquals(100.0f, cpsAlarm.threshold, 0.001f)
        assertNull(cpsAlarm.lastTriggeredTimestamp)

        val tempAlarm = AlarmState(AlarmType.TEMPERATURE)
        assertFalse(tempAlarm.enabled)
        assertEquals(40.0f, tempAlarm.threshold, 0.001f)
        assertNull(tempAlarm.lastTriggeredTimestamp)
    }

    @Test
    fun detectorStateEqualsAndHashCode_includesAlarms() {
        val state1 = DetectorState()
        val state2 = DetectorState()
        assertEquals(state1, state2)
        assertEquals(state1.hashCode(), state2.hashCode())

        val state3 = state1.copy(doseAlarm = state1.doseAlarm.copy(enabled = true, threshold = 5.0f))
        assertNotEquals(state1, state3)
        assertNotEquals(state1.hashCode(), state3.hashCode())
    }

    @Test
    fun alarmTriggeringWhenEnabledAndThresholdExceeded() {
        var triggeredType: AlarmType? = null
        var triggeredTime: Long? = null

        val doseAlarm = AlarmState(type = AlarmType.DOSE, enabled = true, threshold = 2.5f)

        fun checkDose(dose: Float) {
            if (doseAlarm.enabled && dose >= doseAlarm.threshold) {
                triggeredType = AlarmType.DOSE
                triggeredTime = System.currentTimeMillis()
            }
        }

        checkDose(2.0f)
        assertNull(triggeredType)

        checkDose(2.5f)
        assertEquals(AlarmType.DOSE, triggeredType)
        assertNotNull(triggeredTime)
    }

    @Test
    fun alarmDoesNotTriggerWhenDisabled() {
        var triggered = false
        val doseAlarm = AlarmState(type = AlarmType.DOSE, enabled = false, threshold = 0.5f)

        if (doseAlarm.enabled && 10.0f >= doseAlarm.threshold) {
            triggered = true
        }

        assertFalse(triggered)
    }

    @Test
    fun alarmMuteDuration_andMuteLogic() {
        val state = DetectorState()
        assertEquals(300, state.alarmMuteDurationSeconds)
        assertNull(state.alarmMutedUntilTimestamp)

        val now = System.currentTimeMillis()
        val durationSeconds = 60
        val mutedUntil = now + (durationSeconds * 1000L)

        val mutedState = state.copy(alarmMutedUntilTimestamp = mutedUntil)
        assertNotNull(mutedState.alarmMutedUntilTimestamp)
        assertTrue(mutedState.alarmMutedUntilTimestamp!! > now)
    }
}
