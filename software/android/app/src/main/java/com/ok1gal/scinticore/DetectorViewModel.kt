package com.ok1gal.scinticore

import android.app.Application
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.*
import java.io.File
import android.net.Uri
import android.content.Context
import android.bluetooth.BluetoothDevice
import android.util.Log

class DetectorViewModel(application: Application) : AndroidViewModel(application) {
    private val prefs = application.getSharedPreferences("scinticore_prefs", Context.MODE_PRIVATE)

    private val db = AppDatabase.getDatabase(application)
    private val dao = db.detectorDao()

    private val locationTracker = LocationTracker(application)
    val currentLocation = locationTracker.locationFlow

    private val _uiState = MutableStateFlow(DetectorState())
    val uiState: StateFlow<DetectorState> = _uiState.asStateFlow()

    private val _discoveredDevices = MutableStateFlow<List<BluetoothDevice>>(emptyList())
    // Throttle UI updates for discovered devices during scanning to prevent lag
    @OptIn(kotlinx.coroutines.FlowPreview::class)
    val discoveredDevices: StateFlow<List<BluetoothDevice>> = _discoveredDevices.asStateFlow()
        .debounce(500)
        .stateIn(viewModelScope, SharingStarted.Lazily, emptyList())

    private val _viewedPathId = MutableStateFlow<Long?>(null)
    val viewedPathId = _viewedPathId.asStateFlow()

    val allPaths: StateFlow<List<PathEntity>> = dao.getAllPaths()
        .stateIn(viewModelScope, SharingStarted.Lazily, emptyList())

    val viewedPath: StateFlow<PathEntity?> = combine(allPaths, _viewedPathId) { paths, id ->
        paths.find { it.id == id }
    }.stateIn(viewModelScope, SharingStarted.Lazily, null)

    @OptIn(kotlinx.coroutines.ExperimentalCoroutinesApi::class)
    val historyLogs: StateFlow<List<LogEntryEntity>> = _viewedPathId.flatMapLatest { pathId ->
        if (pathId != null) dao.getLogsForPath(pathId)
        else flowOf(emptyList())
    }.stateIn(viewModelScope, SharingStarted.WhileSubscribed(5000), emptyList())

    @OptIn(kotlinx.coroutines.ExperimentalCoroutinesApi::class)
    fun getLastLogForPath(pathId: Long): StateFlow<LogEntryEntity?> = dao.getLastLogForPath(pathId)
        .stateIn(viewModelScope, SharingStarted.Lazily, null)

    @OptIn(kotlinx.coroutines.ExperimentalCoroutinesApi::class)
    fun getLogCountForPath(pathId: Long): StateFlow<Int> = dao.getLogCountForPath(pathId)
        .stateIn(viewModelScope, SharingStarted.Lazily, 0)

    private var bleManager: ScintillatorBleManager? = null
    private var foregroundService: RadiationForegroundService? = null
    
    // Track observation jobs to clean up when manager changes
    private var observationJob: Job? = null

    private val _mapColorSource = MutableStateFlow("Dose")
    val mapColorSource = _mapColorSource.asStateFlow()

    init {
        // Load All Persistent Settings
        val interval = prefs.getInt("log_interval", 1)
        val averaging = prefs.getBoolean("use_averaging", false)
        val logScale = prefs.getBoolean("use_log_scale", false)
        val smoothing = prefs.getBoolean("use_smoothing", false)
        val smoothingFactor = prefs.getInt("smoothing_factor", 1)
        val colorSource = prefs.getString("map_color_source", "Dose") ?: "Dose"
        val muteDurationSeconds = prefs.getInt("alarm_mute_duration_seconds", 300)

        val doseAlarm = AlarmState(
            type = AlarmType.DOSE,
            enabled = prefs.getBoolean("dose_alarm_enabled", false),
            threshold = prefs.getFloat("dose_alarm_threshold", AlarmType.DOSE.defaultThreshold),
            lastTriggeredTimestamp = prefs.getLong("dose_alarm_triggered", -1L).let { if (it == -1L) null else it }
        )
        val cpsAlarm = AlarmState(
            type = AlarmType.CPS,
            enabled = prefs.getBoolean("cps_alarm_enabled", false),
            threshold = prefs.getFloat("cps_alarm_threshold", AlarmType.CPS.defaultThreshold),
            lastTriggeredTimestamp = prefs.getLong("cps_alarm_triggered", -1L).let { if (it == -1L) null else it }
        )
        val tempAlarm = AlarmState(
            type = AlarmType.TEMPERATURE,
            enabled = prefs.getBoolean("temp_alarm_enabled", false),
            threshold = prefs.getFloat("temp_alarm_threshold", AlarmType.TEMPERATURE.defaultThreshold),
            lastTriggeredTimestamp = prefs.getLong("temp_alarm_triggered", -1L).let { if (it == -1L) null else it }
        )
        
        _uiState.update { it.copy(
            logIntervalSeconds = interval,
            useAveraging = averaging,
            useLogScale = logScale,
            useSmoothing = smoothing,
            smoothingFactor = smoothingFactor,
            doseAlarm = doseAlarm,
            cpsAlarm = cpsAlarm,
            tempAlarm = tempAlarm,
            alarmMuteDurationSeconds = muteDurationSeconds
        ) }
        
        _mapColorSource.value = colorSource

        viewModelScope.launch {
            dao.getAllPaths().collect { paths ->
                Log.d("VM_DEBUG", "Found ${paths.size} paths in database")
                val active = paths.find { it.isRecording }
                _uiState.update { it.copy(isLoggingActive = active != null) }
                // Follow the active path if we aren't viewing something else
                if (active != null && (_viewedPathId.value == null || _uiState.value.isLoggingActive)) {
                    _viewedPathId.value = active.id
                }
            }
        }
        locationTracker.startTracking()
    }

    fun setForegroundService(service: RadiationForegroundService?) {
        this.foregroundService = service
        val newManager = service?.getBleManager()

        if (service != null) {
            service.setOnAlarmTriggeredListener { type, timestamp ->
                updateAlarmTriggered(type, timestamp)
            }
            service.setOnMuteStateChangedListener { isMuted, mutedUntil ->
                _uiState.update { it.copy(alarmMutedUntilTimestamp = if (isMuted) mutedUntil else null) }
            }
            syncAlarmsWithService()
        }
        
        // If the manager instance actually changed, re-establish observations
        if (newManager != null && newManager != this.bleManager) {
            Log.d("VM_SYNC", "Switching to new BLE Manager instance")
            this.bleManager = newManager
            observationJob?.cancel()
            observationJob = viewModelScope.launch {
                observeBleManager(newManager)
            }
        } else if (service == null) {
            this.bleManager = null
        }
    }

    private suspend fun observeBleManager(manager: ScintillatorBleManager) {
        coroutineScope {
            launch {
                manager.telemetryFlow.collect { telemetry ->
                    _uiState.update { state ->
                        val newDoseHistory = (state.doseHistory + telemetry.doseRate).takeLast(120)
                        val newCpsHistory = (state.cpsHistory + telemetry.cps).takeLast(120)
                        state.copy(
                            cps = telemetry.cps,
                            doseRate = telemetry.doseRate,
                            batteryPercentage = telemetry.batteryPercentage,
                            doseHistory = newDoseHistory,
                            cpsHistory = newCpsHistory
                        )
                    }
                }
            }
            launch {
                manager.spectrumFlow.collect { spectrum ->
                    _uiState.update { it.copy(spectrum = spectrum) }
                }
            }
            launch {
                manager.statsFlow.collect { stats ->
                    _uiState.update { it.copy(
                        temperature = stats.temperature,
                        biasVoltage = stats.biasVoltage
                    ) }
                }
            }
            launch {
                manager.configFlow.collect { config ->
                    _uiState.update { it.copy(deviceConfig = config) }
                }
            }
            launch {
                manager.isConnectedFlow.collect { isConnected ->
                    _uiState.update { it.copy(isConnected = isConnected) }
                }
            }
        }
    }

    fun setAlarmEnabled(type: AlarmType, enabled: Boolean) {
        _uiState.update { state ->
            when (type) {
                AlarmType.DOSE -> state.copy(doseAlarm = state.doseAlarm.copy(enabled = enabled))
                AlarmType.CPS -> state.copy(cpsAlarm = state.cpsAlarm.copy(enabled = enabled))
                AlarmType.TEMPERATURE -> state.copy(tempAlarm = state.tempAlarm.copy(enabled = enabled))
            }
        }
        prefs.edit().putBoolean("${type.id}_alarm_enabled", enabled).apply()
        syncAlarmsWithService()
    }

    fun setAlarmThreshold(type: AlarmType, threshold: Float) {
        _uiState.update { state ->
            when (type) {
                AlarmType.DOSE -> state.copy(doseAlarm = state.doseAlarm.copy(threshold = threshold))
                AlarmType.CPS -> state.copy(cpsAlarm = state.cpsAlarm.copy(threshold = threshold))
                AlarmType.TEMPERATURE -> state.copy(tempAlarm = state.tempAlarm.copy(threshold = threshold))
            }
        }
        prefs.edit().putFloat("${type.id}_alarm_threshold", threshold).apply()
        syncAlarmsWithService()
    }

    fun setAlarmMuteDuration(seconds: Int) {
        val clamped = seconds.coerceIn(10, 3600)
        _uiState.update { it.copy(alarmMuteDurationSeconds = clamped) }
        prefs.edit().putInt("alarm_mute_duration_seconds", clamped).apply()
        syncAlarmsWithService()
    }

    fun muteAlarms(seconds: Int = uiState.value.alarmMuteDurationSeconds) {
        foregroundService?.muteAlarms(seconds)
    }

    fun unmuteAlarms() {
        foregroundService?.unmuteAlarms()
    }

    fun resetAlarmLastTriggered(type: AlarmType) {
        _uiState.update { state ->
            when (type) {
                AlarmType.DOSE -> state.copy(doseAlarm = state.doseAlarm.copy(lastTriggeredTimestamp = null))
                AlarmType.CPS -> state.copy(cpsAlarm = state.cpsAlarm.copy(lastTriggeredTimestamp = null))
                AlarmType.TEMPERATURE -> state.copy(tempAlarm = state.tempAlarm.copy(lastTriggeredTimestamp = null))
            }
        }
        prefs.edit().remove("${type.id}_alarm_triggered").apply()
        syncAlarmsWithService()
    }

    private fun updateAlarmTriggered(type: AlarmType, timestamp: Long) {
        _uiState.update { state ->
            when (type) {
                AlarmType.DOSE -> state.copy(doseAlarm = state.doseAlarm.copy(lastTriggeredTimestamp = timestamp))
                AlarmType.CPS -> state.copy(cpsAlarm = state.cpsAlarm.copy(lastTriggeredTimestamp = timestamp))
                AlarmType.TEMPERATURE -> state.copy(tempAlarm = state.tempAlarm.copy(lastTriggeredTimestamp = timestamp))
            }
        }
        prefs.edit().putLong("${type.id}_alarm_triggered", timestamp).apply()
    }

    private fun syncAlarmsWithService() {
        val state = uiState.value
        foregroundService?.updateAlarmSettings(
            doseAlarm = state.doseAlarm,
            cpsAlarm = state.cpsAlarm,
            tempAlarm = state.tempAlarm,
            muteDurationSeconds = state.alarmMuteDurationSeconds
        )
    }

    fun updateDeviceConfig(config: DeviceConfig) {
        bleManager?.updateConfig(config)
    }

    fun fetchDeviceConfig() {
        bleManager?.readConfig()
    }

    fun setScanningState(isScanning: Boolean) {
        _uiState.update { it.copy(isScanning = isScanning) }
    }

    fun clearDashboardCharts() {
        _uiState.update { it.copy(doseHistory = emptyList(), cpsHistory = emptyList()) }
    }

    fun startNewPath(name: String) {
        viewModelScope.launch {
            dao.deactivateAllPaths()
            val newPath = PathEntity(name = name)
            val id = dao.insertPath(newPath)
            _viewedPathId.value = id
        }
    }

    fun stopLogging() {
        viewModelScope.launch {
            dao.deactivateAllPaths()
        }
    }

    fun resumeLogging(pathId: Long) {
        viewModelScope.launch {
            dao.deactivateAllPaths()
            dao.activatePath(pathId)
            _viewedPathId.value = pathId
        }
    }

    fun setLoggingSettings(interval: Int, averaging: Boolean) {
        _uiState.update { it.copy(logIntervalSeconds = interval, useAveraging = averaging) }
        prefs.edit().putInt("log_interval", interval).putBoolean("use_averaging", averaging).apply()
        foregroundService?.updateLoggingSettings(interval, averaging)
    }

    fun setLogScale(enabled: Boolean) {
        _uiState.update { it.copy(useLogScale = enabled) }
        prefs.edit().putBoolean("use_log_scale", enabled).apply()
    }

    fun setSmoothing(enabled: Boolean, factor: Int) {
        _uiState.update { it.copy(useSmoothing = enabled, smoothingFactor = factor) }
        prefs.edit().putBoolean("use_smoothing", enabled).putInt("smoothing_factor", factor).apply()
    }

    fun selectPathForViewing(pathId: Long?) {
        _viewedPathId.value = pathId
    }

    fun deletePath(pathId: Long) {
        viewModelScope.launch {
            dao.deletePath(pathId)
            if (_viewedPathId.value == pathId) {
                _viewedPathId.value = null
            }
        }
    }

    fun deleteLog(log: LogEntryEntity) {
        viewModelScope.launch {
            dao.deleteLog(log)
        }
    }

    fun addDiscoveredDevice(device: BluetoothDevice) {
        if (!_discoveredDevices.value.any { it.address == device.address }) {
            _discoveredDevices.value += device
        }
    }

    fun clearDiscoveredDevices() {
        _discoveredDevices.value = emptyList()
    }

    fun setLastConnectedDevice(address: String, name: String?) {
        prefs.edit().putString("last_device_address", address).putString("last_device_name", name).apply()
    }

    fun getLastConnectedAddress(): String? = prefs.getString("last_device_address", null)
    fun getLastConnectedName(): String? = prefs.getString("last_device_name", null)

    fun requestSpectrum() {
        Log.d("VM_SPECTRUM", "Requesting Full Spectrum (bins 0-4096)")
        bleManager?.requestFullSpectrum()
    }

    fun fetchHardwareStats() {
        bleManager?.readHardwareStats()
    }

    fun reconnect() = bleManager?.disconnect()?.enqueue()
    fun disconnect() = bleManager?.manualDisconnect()

    fun powerOff() {
        bleManager?.powerOff()
    }

    fun clearSpectrum() {
        Log.d("VM_SPECTRUM", "Triggering Hardware Spectrum Clear")
        bleManager?.clearHardwareSpectrum()
    }

    private val loggingManager = LoggingManager(application)
    
    fun setMapColorSource(source: String) {
        _mapColorSource.value = source
        prefs.edit().putString("map_color_source", source).apply()
    }

    fun setExportDirectory(uri: Uri) = loggingManager.setExportDirectory(uri)
    fun getExportDirectory() = loggingManager.getExportDirectory()

    suspend fun exportPath(pathId: Long, type: String, fileName: String? = null): File? {
        val logs = dao.getLogsForPathSync(pathId)
        if (logs.isEmpty()) return null
        val customUri = getExportDirectory()
        return if (type == "CSV") {
            loggingManager.exportToCSV(logs, customUri, fileName)
        } else {
            val markers = logs.filter { it.latitude != null && it.longitude != null }
                .map { MapMarker(it.latitude!!, it.longitude!!, it.doseRate, it.cps) }
            loggingManager.exportToGPX(markers)
        }
    }

    override fun onCleared() {
        super.onCleared()
        locationTracker.stopTracking()
        observationJob?.cancel()
    }
}
