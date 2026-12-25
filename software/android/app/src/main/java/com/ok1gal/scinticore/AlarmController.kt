package com.ok1gal.scinticore

import android.content.Context
import android.media.AudioManager
import android.media.ToneGenerator
import android.os.Build
import android.os.VibrationEffect
import android.os.Vibrator
import android.os.VibratorManager
import android.util.Log

class AlarmController(private val context: Context) {

    private var toneGenerator: ToneGenerator? = try {
        ToneGenerator(AudioManager.STREAM_ALARM, 100)
    } catch (e: Exception) {
        Log.e("AlarmController", "Failed to initialize ToneGenerator", e)
        null
    }

    private val lastFeedbackTimestamps = mutableMapOf<AlarmType, Long>()
    private val cooldownMs: Long = 2000 // Minimum time between consecutive alarm sound/vibrate feedback
    private var mutedUntilTimestamp: Long? = null

    var onAlarmTriggered: ((AlarmType, Long) -> Unit)? = null
    var onMuteStateChanged: ((Boolean, Long?) -> Unit)? = null

    fun mute(durationSeconds: Int) {
        val mutedUntil = System.currentTimeMillis() + (durationSeconds * 1000L)
        mutedUntilTimestamp = mutedUntil
        onMuteStateChanged?.invoke(true, mutedUntil)
    }

    fun unmute() {
        mutedUntilTimestamp = null
        onMuteStateChanged?.invoke(false, null)
    }

    fun isMuted(): Boolean {
        val until = mutedUntilTimestamp ?: return false
        return if (System.currentTimeMillis() < until) {
            true
        } else {
            mutedUntilTimestamp = null
            onMuteStateChanged?.invoke(false, null)
            false
        }
    }

    fun getMutedUntilTimestamp(): Long? = if (isMuted()) mutedUntilTimestamp else null

    fun checkTelemetry(doseRate: Float, cps: Int, doseAlarm: AlarmState, cpsAlarm: AlarmState) {
        if (doseAlarm.enabled && doseRate >= doseAlarm.threshold) {
            triggerAlarm(doseAlarm.type)
        }
        if (cpsAlarm.enabled && cps >= cpsAlarm.threshold) {
            triggerAlarm(cpsAlarm.type)
        }
    }

    fun checkStats(temperature: Float, tempAlarm: AlarmState) {
        if (tempAlarm.enabled && temperature >= tempAlarm.threshold) {
            triggerAlarm(tempAlarm.type)
        }
    }

    fun triggerAlarm(type: AlarmType) {
        val currentTime = System.currentTimeMillis()
        val lastFeedback = lastFeedbackTimestamps[type] ?: 0L

        // Always notify trigger timestamp update
        onAlarmTriggered?.invoke(type, currentTime)

        // Only play audio/vibration feedback if not muted and cooldown has elapsed
        if (!isMuted() && (currentTime - lastFeedback >= cooldownMs)) {
            lastFeedbackTimestamps[type] = currentTime
            playAlarmFeedback()
        }
    }

    private fun playAlarmFeedback() {
        // Sound feedback
        try {
            toneGenerator?.startTone(ToneGenerator.TONE_CDMA_EMERGENCY_RINGBACK, 400)
        } catch (e: Exception) {
            Log.e("AlarmController", "Failed to play alarm tone", e)
        }

        // Vibration feedback
        try {
            val vibrator = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                val vibratorManager = context.getSystemService(Context.VIBRATOR_MANAGER_SERVICE) as VibratorManager
                vibratorManager.defaultVibrator
            } else {
                @Suppress("DEPRECATION")
                context.getSystemService(Context.VIBRATOR_SERVICE) as Vibrator
            }

            if (vibrator.hasVibrator()) {
                vibrator.vibrate(VibrationEffect.createOneShot(500, VibrationEffect.DEFAULT_AMPLITUDE))
            }
        } catch (e: Exception) {
            Log.e("AlarmController", "Failed to trigger vibration", e)
        }
    }

    fun release() {
        try {
            toneGenerator?.release()
            toneGenerator = null
        } catch (e: Exception) {
            Log.e("AlarmController", "Failed to release ToneGenerator", e)
        }
    }
}
