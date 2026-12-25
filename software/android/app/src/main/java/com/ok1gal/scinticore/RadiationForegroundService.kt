package com.ok1gal.scinticore

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.bluetooth.BluetoothManager
import android.content.Context
import android.content.Intent
import android.location.Location
import android.os.Binder
import android.os.IBinder
import android.util.Log
import androidx.core.app.NotificationCompat
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.collectLatest
import java.util.Locale

class RadiationForegroundService : Service() {

    companion object {
        const val ACTION_MUTE_ALARM = "com.ok1gal.scinticore.ACTION_MUTE_ALARM"
        const val ACTION_UNMUTE_ALARM = "com.ok1gal.scinticore.ACTION_UNMUTE_ALARM"
        const val NOTIFICATION_ID = 1
        const val ALARM_NOTIFICATION_ID = 2
        private const val CHANNEL_ID = "RadiationServiceChannel"
        private const val ALARM_CHANNEL_ID = "RadiationAlarmChannel"
    }

    private var bleManager: ScintillatorBleManager? = null
    private val serviceScope = CoroutineScope(Dispatchers.IO + Job())
    private var statsJob: Job? = null
    private var loggingJob: Job? = null
    
    private lateinit var locationTracker: LocationTracker
    private lateinit var db: AppDatabase
    private lateinit var dao: DetectorDao

    private var logIntervalSeconds = 1
    private var useAveraging = false

    // Alarm handling
    private lateinit var alarmController: AlarmController
    private var doseAlarm = AlarmState(AlarmType.DOSE)
    private var cpsAlarm = AlarmState(AlarmType.CPS)
    private var tempAlarm = AlarmState(AlarmType.TEMPERATURE)
    private var alarmMuteDurationSeconds = 300
    private var onAlarmTriggeredListener: ((AlarmType, Long) -> Unit)? = null
    private var onMuteStateChangedListener: ((Boolean, Long?) -> Unit)? = null

    private var currentDoseRate: Float = 0f
    private var currentCps: Int = 0
    private var currentTemp: Float = 0f

    // State for location filtering
    private var lastLoggedLocation: Location? = null

    private val binder = LocalBinder()

    inner class LocalBinder : Binder() {
        fun getService(): RadiationForegroundService = this@RadiationForegroundService
    }

    override fun onCreate() {
        super.onCreate()
        createNotificationChannel()
        bleManager = ScintillatorBleManager(this)
        locationTracker = LocationTracker(this)
        locationTracker.startTracking()
        
        db = AppDatabase.getDatabase(this)
        dao = db.detectorDao()

        val prefs = getSharedPreferences("scinticore_prefs", MODE_PRIVATE)
        logIntervalSeconds = prefs.getInt("log_interval", 1)
        useAveraging = prefs.getBoolean("use_averaging", false)
        alarmMuteDurationSeconds = prefs.getInt("alarm_mute_duration_seconds", 300)

        alarmController = AlarmController(this)
        doseAlarm = AlarmState(
            type = AlarmType.DOSE,
            enabled = prefs.getBoolean("dose_alarm_enabled", false),
            threshold = prefs.getFloat("dose_alarm_threshold", AlarmType.DOSE.defaultThreshold),
            lastTriggeredTimestamp = prefs.getLong("dose_alarm_triggered", -1L).let { if (it == -1L) null else it }
        )
        cpsAlarm = AlarmState(
            type = AlarmType.CPS,
            enabled = prefs.getBoolean("cps_alarm_enabled", false),
            threshold = prefs.getFloat("cps_alarm_threshold", AlarmType.CPS.defaultThreshold),
            lastTriggeredTimestamp = prefs.getLong("cps_alarm_triggered", -1L).let { if (it == -1L) null else it }
        )
        tempAlarm = AlarmState(
            type = AlarmType.TEMPERATURE,
            enabled = prefs.getBoolean("temp_alarm_enabled", false),
            threshold = prefs.getFloat("temp_alarm_threshold", AlarmType.TEMPERATURE.defaultThreshold),
            lastTriggeredTimestamp = prefs.getLong("temp_alarm_triggered", -1L).let { if (it == -1L) null else it }
        )

        alarmController.onAlarmTriggered = { type, timestamp ->
            prefs.edit().putLong("${type.id}_alarm_triggered", timestamp).apply()
            when (type) {
                AlarmType.DOSE -> doseAlarm = doseAlarm.copy(lastTriggeredTimestamp = timestamp)
                AlarmType.CPS -> cpsAlarm = cpsAlarm.copy(lastTriggeredTimestamp = timestamp)
                AlarmType.TEMPERATURE -> tempAlarm = tempAlarm.copy(lastTriggeredTimestamp = timestamp)
            }
            onAlarmTriggeredListener?.invoke(type, timestamp)
            updateAlarmNotification()
        }

        alarmController.onMuteStateChanged = { isMuted, mutedUntil ->
            onMuteStateChangedListener?.invoke(isMuted, mutedUntil)
            updateAlarmNotification()
        }
        
        startLoggingLoop()
    }

    fun setOnAlarmTriggeredListener(listener: ((AlarmType, Long) -> Unit)?) {
        this.onAlarmTriggeredListener = listener
    }

    fun setOnMuteStateChangedListener(listener: ((Boolean, Long?) -> Unit)?) {
        this.onMuteStateChangedListener = listener
    }

    fun updateAlarmSettings(doseAlarm: AlarmState, cpsAlarm: AlarmState, tempAlarm: AlarmState, muteDurationSeconds: Int) {
        this.doseAlarm = doseAlarm
        this.cpsAlarm = cpsAlarm
        this.tempAlarm = tempAlarm
        this.alarmMuteDurationSeconds = muteDurationSeconds
        updateAlarmNotification()
    }

    fun muteAlarms(durationSeconds: Int = alarmMuteDurationSeconds) {
        alarmController.mute(durationSeconds)
        val mutedUntil = alarmController.getMutedUntilTimestamp()
        onMuteStateChangedListener?.invoke(true, mutedUntil)
        updateAlarmNotification()
    }

    fun unmuteAlarms() {
        alarmController.unmute()
        onMuteStateChangedListener?.invoke(false, null)
        updateAlarmNotification()
    }

    fun updateLoggingSettings(interval: Int, averaging: Boolean) {
        logIntervalSeconds = interval
        useAveraging = averaging
        startLoggingLoop()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_MUTE_ALARM -> {
                muteAlarms(alarmMuteDurationSeconds)
            }
            ACTION_UNMUTE_ALARM -> {
                unmuteAlarms()
            }
            else -> {
                val deviceAddress = intent?.getStringExtra("DEVICE_ADDRESS")
                val notification = createNotification("Disconnected")
                startForeground(NOTIFICATION_ID, notification)

                if (deviceAddress != null) {
                    connectToDevice(deviceAddress)
                }
            }
        }

        return START_STICKY
    }

    private fun connectToDevice(address: String) {
        val bluetoothManager = getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager
        val adapter = bluetoothManager.adapter
        val device = adapter.getRemoteDevice(address)

        bleManager?.connect(device)
            ?.useAutoConnect(false)
            ?.retry(3, 100)
            ?.enqueue()

        serviceScope.launch {
            bleManager?.telemetryFlow?.collectLatest { telemetry ->
                currentDoseRate = telemetry.doseRate
                currentCps = telemetry.cps
                updateNotification("CPS: ${telemetry.cps} | Dose: ${String.format(Locale.US, "%.3f", telemetry.doseRate)} uSv/h")
                alarmController.checkTelemetry(telemetry.doseRate, telemetry.cps, doseAlarm, cpsAlarm)
                updateAlarmNotification()
            }
        }

        serviceScope.launch {
            bleManager?.statsFlow?.collectLatest { stats ->
                currentTemp = stats.temperature
                alarmController.checkStats(stats.temperature, tempAlarm)
                updateAlarmNotification()
            }
        }

        statsJob?.cancel()
        statsJob = serviceScope.launch {
            while (isActive) {
                delay(60000)
                bleManager?.readHardwareStats()
            }
        }
    }

    private fun updateAlarmNotification() {
        val notificationManager = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager

        val isDoseActive = doseAlarm.enabled && currentDoseRate >= doseAlarm.threshold
        val isCpsActive = cpsAlarm.enabled && currentCps >= cpsAlarm.threshold
        val isTempActive = tempAlarm.enabled && currentTemp >= tempAlarm.threshold

        if (!isDoseActive && !isCpsActive && !isTempActive) {
            notificationManager.cancel(ALARM_NOTIFICATION_ID)
            return
        }

        val activeDetails = mutableListOf<String>()
        if (isDoseActive) activeDetails.add("Dose: ${String.format(Locale.US, "%.3f", currentDoseRate)} uSv/h")
        if (isCpsActive) activeDetails.add("CPS: $currentCps")
        if (isTempActive) activeDetails.add("Temp: ${String.format(Locale.US, "%.1f", currentTemp)} °C")

        val mainIntent = Intent(this, MainActivity::class.java)
        val pendingMainIntent = PendingIntent.getActivity(
            this, 0, mainIntent, PendingIntent.FLAG_IMMUTABLE
        )

        if (alarmController.isMuted()) {
            val mutedUntil = alarmController.getMutedUntilTimestamp() ?: 0L
            val remainingSec = ((mutedUntil - System.currentTimeMillis()) / 1000L).coerceAtLeast(0)

            val unmuteIntent = Intent(this, RadiationForegroundService::class.java).apply { action = ACTION_UNMUTE_ALARM }
            val unmutePendingIntent = PendingIntent.getService(this, 1, unmuteIntent, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)

            val notification = NotificationCompat.Builder(this, ALARM_CHANNEL_ID)
                .setContentTitle("🔕 Alarm Muted (${remainingSec}s remaining)")
                .setContentText("Active: ${activeDetails.joinToString(" | ")}")
                .setSmallIcon(android.R.drawable.stat_sys_warning)
                .setContentIntent(pendingMainIntent)
                .setOngoing(true)
                .setPriority(NotificationCompat.PRIORITY_HIGH)
                .addAction(android.R.drawable.ic_media_play, "Unmute", unmutePendingIntent)
                .build()

            notificationManager.notify(ALARM_NOTIFICATION_ID, notification)
        } else {
            val muteIntent = Intent(this, RadiationForegroundService::class.java).apply { action = ACTION_MUTE_ALARM }
            val mutePendingIntent = PendingIntent.getService(this, 2, muteIntent, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)

            val notification = NotificationCompat.Builder(this, ALARM_CHANNEL_ID)
                .setContentTitle("🚨 RADIATION / TEMP ALARM EXCEEDED")
                .setContentText(activeDetails.joinToString(" | "))
                .setSmallIcon(android.R.drawable.stat_sys_warning)
                .setContentIntent(pendingMainIntent)
                .setOngoing(true)
                .setPriority(NotificationCompat.PRIORITY_HIGH)
                .setDefaults(Notification.DEFAULT_ALL)
                .addAction(android.R.drawable.ic_media_pause, "Mute Alarm (${alarmMuteDurationSeconds}s)", mutePendingIntent)
                .build()

            notificationManager.notify(ALARM_NOTIFICATION_ID, notification)
        }
    }

    private fun startLoggingLoop() {
        loggingJob?.cancel()
        loggingJob = serviceScope.launch {
            val cpsBuffer = mutableListOf<Int>()
            val doseBuffer = mutableListOf<Float>()
            var tickCount = 0

            bleManager?.telemetryFlow?.collect { telemetry ->
                val active = dao.getActivePath()
                if (active != null) {
                    cpsBuffer.add(telemetry.cps)
                    doseBuffer.add(telemetry.doseRate)
                    tickCount++

                    if (tickCount >= logIntervalSeconds) {
                        val loc = locationTracker.locationFlow.value
                        val stats = bleManager?.statsFlow?.value
                        
                        // --- Strict Location Filtering ---
                        var locationToLog: Location? = null
                        if (loc != null) {
                            val currentTime = System.currentTimeMillis()
                            val locationAge = currentTime - loc.time
                            
                            // 1. Accuracy check (under 20 meters)
                            if (loc.accuracy <= 20f) {
                                // 2. Freshness check (under 5 seconds)
                                if (locationAge <= 5000L) {
                                    // 3. Speed check (under 250 km/h)
                                    var speedValid = true
                                    lastLoggedLocation?.let { last ->
                                        val distanceMeters = loc.distanceTo(last)
                                        val timeSeconds = (loc.time - last.time) / 1000.0
                                        if (timeSeconds > 0) {
                                            val speedKmh = (distanceMeters / timeSeconds) * 3.6
                                            if (speedKmh > 250.0) {
                                                Log.w("LOGGING_DEBUG", "Invalidating location: impossible speed ($speedKmh km/h)")
                                                speedValid = false
                                            }
                                        }
                                    }
                                    if (speedValid) locationToLog = loc
                                } else {
                                    Log.w("LOGGING_DEBUG", "Invalidating location: stale location (${locationAge/1000}s old)")
                                }
                            } else {
                                Log.w("LOGGING_DEBUG", "Invalidating location: poor accuracy (${loc.accuracy}m)")
                            }
                        }

                        // --- Data Preparation ---
                        val finalCps: Int
                        val finalDose: Float
                        
                        if (useAveraging && cpsBuffer.isNotEmpty()) {
                            finalCps = cpsBuffer.average().toInt()
                            finalDose = doseBuffer.average().toFloat()
                        } else {
                            finalCps = telemetry.cps
                            finalDose = telemetry.doseRate
                        }

                        val comment = "Temp: ${String.format(Locale.US, "%.1f", stats?.temperature ?: 0f)}C, Batt: ${telemetry.batteryPercentage}%"

                        // --- Database Commit ---
                        // We ALWAYS log a point now, but location can be null
                        Log.d("LOGGING_DEBUG", "Saving log entry for path ${active.id}: $comment (Location: ${locationToLog != null})")
                        dao.insertLog(LogEntryEntity(
                            pathId = active.id,
                            latitude = locationToLog?.latitude,
                            longitude = locationToLog?.longitude,
                            doseRate = finalDose,
                            cps = finalCps,
                            accuracy = loc?.accuracy?.toInt(),
                            comment = comment
                        ))

                        if (locationToLog != null) {
                            lastLoggedLocation = locationToLog
                        }

                        // Reset buffers and timer
                        cpsBuffer.clear()
                        doseBuffer.clear()
                        tickCount = 0
                    }
                } else {
                    lastLoggedLocation = null
                    cpsBuffer.clear()
                    doseBuffer.clear()
                    tickCount = 0
                }
            }
        }
    }

    fun getBleManager(): ScintillatorBleManager? = bleManager

    private fun createNotification(content: String): Notification {
        val notificationIntent = Intent(this, MainActivity::class.java)
        val pendingIntent = PendingIntent.getActivity(
            this, 0, notificationIntent,
            PendingIntent.FLAG_IMMUTABLE
        )

        return NotificationCompat.Builder(this, CHANNEL_ID)
            .setContentTitle("ScintiCore Detector")
            .setContentText(content)
            .setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
            .setContentIntent(pendingIntent)
            .setOngoing(true)
            .build()
    }

    private fun updateNotification(content: String) {
        val notification = createNotification(content)
        val notificationManager = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        notificationManager.notify(NOTIFICATION_ID, notification)
    }

    private fun createNotificationChannel() {
        val manager = getSystemService(NotificationManager::class.java)
        val serviceChannel = NotificationChannel(
            CHANNEL_ID,
            "Radiation Detector Service",
            NotificationManager.IMPORTANCE_LOW
        )
        manager.createNotificationChannel(serviceChannel)

        val alarmChannel = NotificationChannel(
            ALARM_CHANNEL_ID,
            "Radiation Alarms",
            NotificationManager.IMPORTANCE_HIGH
        ).apply {
            enableVibration(true)
            enableLights(true)
        }
        manager.createNotificationChannel(alarmChannel)
    }

    override fun onBind(intent: Intent?): IBinder = binder

    override fun onDestroy() {
        super.onDestroy()
        locationTracker.stopTracking()
        bleManager?.disconnect()?.enqueue()
        alarmController.release()
        serviceScope.cancel()
    }
}
