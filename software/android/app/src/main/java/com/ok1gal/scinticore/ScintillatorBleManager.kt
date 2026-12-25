package com.ok1gal.scinticore

import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCharacteristic
import android.content.Context
import android.media.AudioAttributes
import android.media.SoundPool
import android.util.Log
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.*
import no.nordicsemi.android.ble.BleManager
import no.nordicsemi.android.ble.callback.DataReceivedCallback
import no.nordicsemi.android.ble.data.Data
import java.nio.ByteBuffer
import java.util.*
import java.nio.ByteOrder
import java.io.FileOutputStream
import java.io.File
import kotlin.math.PI
import kotlin.math.sin

class ScintillatorBleManager(context: Context) : BleManager(context) {

    private var telemetryCharacteristic: BluetoothGattCharacteristic? = null
    private var statsCharacteristic: BluetoothGattCharacteristic? = null
    private var calibCharacteristic: BluetoothGattCharacteristic? = null
    private var configCharacteristic: BluetoothGattCharacteristic? = null
    private var commandCharacteristic: BluetoothGattCharacteristic? = null
    private var spectrumRequestCharacteristic: BluetoothGattCharacteristic? = null
    private var spectrumDataCharacteristic: BluetoothGattCharacteristic? = null
    private var powerCharacteristic: BluetoothGattCharacteristic? = null
    private var clickStreamCharacteristic: BluetoothGattCharacteristic? = null

    private val masterSpectrum = IntArray(4096)
    private val _spectrumFlow = MutableStateFlow(IntArray(4096))
    val spectrumFlow: StateFlow<IntArray> = _spectrumFlow.asStateFlow()

    private val _telemetryFlow = MutableStateFlow(TelemetryState(0, 0f, 0))
    val telemetryFlow: StateFlow<TelemetryState> = _telemetryFlow.asStateFlow()

    private val _statsFlow = MutableStateFlow(HardwareStatsState(0f, 0f))
    val statsFlow: StateFlow<HardwareStatsState> = _statsFlow.asStateFlow()

    private val _configFlow = MutableStateFlow(DeviceConfig())
    val configFlow: StateFlow<DeviceConfig> = _configFlow.asStateFlow()

    private val _isConnectedFlow = MutableStateFlow(false)
    val isConnectedFlow: StateFlow<Boolean> = _isConnectedFlow.asStateFlow()

    private val scope = CoroutineScope(Dispatchers.IO + SupervisorJob())
    private val _updateTrigger = MutableSharedFlow<Unit>(replay = 0)

    // High-performance SoundPool for overlapping geiger clicks
    private val soundPool: SoundPool = SoundPool.Builder()
        .setMaxStreams(10)
        .setAudioAttributes(AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_ASSISTANCE_SONIFICATION)
            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
            .build())
        .build()
    private var clickSoundId: Int = -1

    init {
        // Generate a 4kHz sharp "Technical Click" in memory
        val sampleRate = 44100
        val durationMs = 5 // Very short (about 20 cycles at 4kHz)
        val numSamples = (sampleRate * durationMs / 1000)
        val pcmData = ShortArray(numSamples)
        
        for (i in 0 until numSamples) {
            val angle = 2.0 * PI * i / (sampleRate / 4000.0)
            // Exponential decay envelope for a "pluck/tick" feel
            val envelope = Math.exp(-6.0 * i / numSamples)
            pcmData[i] = (sin(angle) * Short.MAX_VALUE * envelope).toInt().toShort()
        }

        // Convert PCM to a temporary WAV file to load into SoundPool
        try {
            val tempFile = File(context.cacheDir, "geiger_tick.wav")
            writeWavFile(tempFile, sampleRate, pcmData)
            clickSoundId = soundPool.load(tempFile.absolutePath, 1)
        } catch (e: Exception) {
            Log.e("BLE_AUDIO", "Failed to generate click sound", e)
        }

        setConnectionObserver(object : no.nordicsemi.android.ble.observer.ConnectionObserver {
            override fun onDeviceConnecting(device: BluetoothDevice) {}
            override fun onDeviceConnected(device: BluetoothDevice) {
                _isConnectedFlow.value = true
            }
            override fun onDeviceFailedToConnect(device: BluetoothDevice, reason: Int) {
                _isConnectedFlow.value = false
            }
            override fun onDeviceReady(device: BluetoothDevice) {}
            override fun onDeviceDisconnecting(device: BluetoothDevice) {}
            override fun onDeviceDisconnected(device: BluetoothDevice, reason: Int) {
                _isConnectedFlow.value = false
            }
        })

        @OptIn(FlowPreview::class)
        scope.launch {
            _updateTrigger.debounce(300).collect {
                _spectrumFlow.value = masterSpectrum.copyOf()
            }
        }
    }

    private fun writeWavFile(file: File, sampleRate: Int, pcmData: ShortArray) {
        val fos = FileOutputStream(file)
        val totalAudioLen = pcmData.size * 2
        val totalDataLen = totalAudioLen + 36
        val byteRate = sampleRate * 2

        val header = ByteArray(44)
        header[0] = 'R'.toByte(); header[1] = 'I'.toByte(); header[2] = 'F'.toByte(); header[3] = 'F'.toByte()
        header[4] = (totalDataLen and 0xff).toByte(); header[5] = ((totalDataLen shr 8) and 0xff).toByte()
        header[6] = ((totalDataLen shr 16) and 0xff).toByte(); header[7] = ((totalDataLen shr 24) and 0xff).toByte()
        header[8] = 'W'.toByte(); header[9] = 'A'.toByte(); header[10] = 'V'.toByte(); header[11] = 'E'.toByte()
        header[12] = 'f'.toByte(); header[13] = 'm'.toByte(); header[14] = 't'.toByte(); header[15] = ' '.toByte()
        header[16] = 16; header[17] = 0; header[18] = 0; header[19] = 0 // subchunk1size: 16
        header[20] = 1; header[21] = 0 // audioformat: 1 (PCM)
        header[22] = 1; header[23] = 0 // channels: 1
        header[24] = (sampleRate and 0xff).toByte(); header[25] = ((sampleRate shr 8) and 0xff).toByte()
        header[26] = ((sampleRate shr 16) and 0xff).toByte(); header[27] = ((sampleRate shr 24) and 0xff).toByte()
        header[28] = (byteRate and 0xff).toByte(); header[29] = ((byteRate shr 8) and 0xff).toByte()
        header[30] = ((byteRate shr 16) and 0xff).toByte(); header[31] = ((byteRate shr 24) and 0xff).toByte()
        header[32] = 2; header[33] = 0 // blockalign: 2
        header[34] = 16; header[35] = 0 // bitspersample: 16
        header[36] = 'd'.toByte(); header[37] = 'a'.toByte(); header[38] = 't'.toByte(); header[39] = 'a'.toByte()
        header[40] = (totalAudioLen and 0xff).toByte(); header[41] = ((totalAudioLen shr 8) and 0xff).toByte()
        header[42] = ((totalAudioLen shr 16) and 0xff).toByte(); header[43] = ((totalAudioLen shr 24) and 0xff).toByte()

        fos.write(header)
        val pcmBuffer = ByteBuffer.allocate(pcmData.size * 2).order(ByteOrder.LITTLE_ENDIAN)
        for (sample in pcmData) pcmBuffer.putShort(sample)
        fos.write(pcmBuffer.array())
        fos.close()
    }

    companion object {
        val SERVICE_UUID: UUID = UUID.fromString("555a0001-0000-467a-9538-01f0652c74e8")
        val TELEMETRY_CHAR_UUID: UUID = UUID.fromString("555a0002-0000-467a-9538-01f0652c74e8")
        val STATS_CHAR_UUID: UUID = UUID.fromString("555a0003-0000-467a-9538-01f0652c74e8")
        val CALIB_CHAR_UUID: UUID = UUID.fromString("555a0004-0000-467a-9538-01f0652c74e8")
        val CONFIG_CHAR_UUID: UUID = UUID.fromString("555a0005-0000-467a-9538-01f0652c74e8")
        val COMMAND_CHAR_UUID: UUID = UUID.fromString("555a0006-0000-467a-9538-01f0652c74e8")
        val SPECTRUM_REQ_CHAR_UUID: UUID = UUID.fromString("555a0007-0000-467a-9538-01f0652c74e8")
        val SPECTRUM_DATA_CHAR_UUID: UUID = UUID.fromString("555a0008-0000-467a-9538-01f0652c74e8")
        val POWER_CHAR_UUID: UUID = UUID.fromString("555a0009-0000-467a-9538-01f0652c74e8")
        val CLICK_CHAR_UUID: UUID = UUID.fromString("555a000a-0000-467a-9538-01f0652c74e8")
    }

    override fun getGattCallback(): BleManagerGattCallback = ScintillatorGattCallback()

    private inner class ScintillatorGattCallback : BleManagerGattCallback() {
        override fun initialize() {
            requestMtu(512).enqueue()
            
            if (telemetryCharacteristic != null) {
                setNotificationCallback(telemetryCharacteristic).with(telemetryDataCallback)
                enableNotifications(telemetryCharacteristic).enqueue()
            }
            
            if (spectrumDataCharacteristic != null) {
                setNotificationCallback(spectrumDataCharacteristic).with(spectrumDataCallback)
                enableNotifications(spectrumDataCharacteristic).enqueue()
            }

            if (clickStreamCharacteristic != null) {
                setNotificationCallback(clickStreamCharacteristic).with(clickDataCallback)
                enableNotifications(clickStreamCharacteristic).enqueue()
            }
            
            if (statsCharacteristic != null) readCharacteristic(statsCharacteristic).with(statsDataCallback).enqueue()
            if (calibCharacteristic != null) readCharacteristic(calibCharacteristic).with(calibDataCallback).enqueue()
            if (configCharacteristic != null) readCharacteristic(configCharacteristic).with(configDataCallback).enqueue()
        }

        override fun isRequiredServiceSupported(gatt: BluetoothGatt): Boolean {
            var service = gatt.getService(SERVICE_UUID)
            if (service == null) {
                service = gatt.getService(UUID.fromString("555a0000-0000-467a-9538-01f0652c74e8"))
            }

            if (service != null) {
                telemetryCharacteristic = service.getCharacteristic(TELEMETRY_CHAR_UUID)
                statsCharacteristic = service.getCharacteristic(STATS_CHAR_UUID)
                calibCharacteristic = service.getCharacteristic(CALIB_CHAR_UUID)
                configCharacteristic = service.getCharacteristic(CONFIG_CHAR_UUID)
                commandCharacteristic = service.getCharacteristic(COMMAND_CHAR_UUID)
                spectrumRequestCharacteristic = service.getCharacteristic(SPECTRUM_REQ_CHAR_UUID)
                spectrumDataCharacteristic = service.getCharacteristic(SPECTRUM_DATA_CHAR_UUID)
                powerCharacteristic = service.getCharacteristic(POWER_CHAR_UUID)
                clickStreamCharacteristic = service.getCharacteristic(CLICK_CHAR_UUID)
            }
            
            return telemetryCharacteristic != null
        }

        override fun onServicesInvalidated() {
            telemetryCharacteristic = null
            statsCharacteristic = null
            calibCharacteristic = null
            configCharacteristic = null
            commandCharacteristic = null
            spectrumRequestCharacteristic = null
            spectrumDataCharacteristic = null
            powerCharacteristic = null
            clickStreamCharacteristic = null
        }
    }

    fun requestFullSpectrum() {
        if (spectrumRequestCharacteristic == null) return
        val payload = byteArrayOf(0x00, 0x00, 0x00, 0x10) // 0, 4096 in LE
        writeCharacteristic(spectrumRequestCharacteristic, Data(payload), BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT).enqueue()
    }

    private val telemetryDataCallback = DataReceivedCallback { _, data ->
        if (data.size() >= 7) {
            val bytes = data.value ?: return@DataReceivedCallback
            val cps = data.getIntValue(Data.FORMAT_UINT16_LE, 0) ?: 0
            val dose = ByteBuffer.wrap(bytes, 2, 4).order(ByteOrder.LITTLE_ENDIAN).float
            val batt = data.getIntValue(Data.FORMAT_UINT8, 6) ?: 0
            if (dose.isFinite()) _telemetryFlow.value = TelemetryState(cps, dose, batt)
        }
    }

    private val statsDataCallback = DataReceivedCallback { _, data ->
        if (data.size() >= 8) {
            val bytes = data.value ?: return@DataReceivedCallback
            val temp = ByteBuffer.wrap(bytes, 0, 4).order(ByteOrder.LITTLE_ENDIAN).float
            val bias = ByteBuffer.wrap(bytes, 4, 4).order(ByteOrder.LITTLE_ENDIAN).float
            if (temp.isFinite() && bias.isFinite()) _statsFlow.value = HardwareStatsState(temp, bias)
        }
    }

    private val calibDataCallback = DataReceivedCallback { _, data ->
        if (data.size() >= 12) {
            val raw = data.value ?: return@DataReceivedCallback
            val buzzer = raw[0] == 0x01.toByte()
            val vibrator = raw[1] == 0x01.toByte()
            val mult = ByteBuffer.wrap(raw, 2, 4).order(ByteOrder.LITTLE_ENDIAN).float
            val offset = ByteBuffer.wrap(raw, 6, 4).order(ByteOrder.LITTLE_ENDIAN).int
            val divider = ByteBuffer.wrap(raw, 10, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF
            _configFlow.update { it.copy(
                buzzerEnabled = buzzer, 
                vibratorEnabled = vibrator, 
                energyMultiplier = mult, 
                energyOffset = offset,
                indicatorDivider = divider
            ) }
        }
    }

    private val configDataCallback = DataReceivedCallback { _, data ->
        if (data.size() >= 5) {
            val beep = data.getIntValue(Data.FORMAT_UINT8, 0) == 1
            val click = data.getIntValue(Data.FORMAT_UINT8, 1) == 1
            val hist = data.getIntValue(Data.FORMAT_UINT8, 2) == 1
            val sleep = data.getIntValue(Data.FORMAT_UINT8, 3) == 1
            val bleClick = data.getIntValue(Data.FORMAT_UINT8, 4) == 1
            _configFlow.update { it.copy(
                beepEnabled = beep, 
                clickEnabled = click, 
                histogramLog = hist, 
                displaySleep = sleep, 
                bleClicksEnabled = bleClick
            ) }
        }
    }

    private val clickDataCallback = DataReceivedCallback { _, _ ->
        if (clickSoundId != -1) {
            soundPool.play(clickSoundId, 1f, 1f, 1, 0, 1f)
        }
    }

    private val spectrumDataCallback = DataReceivedCallback { _, data ->
        val raw = data.value ?: return@DataReceivedCallback
        if (raw.size >= 4) {
            val buffer = ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN)
            val startIndex = buffer.short.toInt() and 0xFFFF
            val chunkSize = buffer.short.toInt() and 0xFFFF
            for (i in 0 until chunkSize) {
                val targetIndex = startIndex + i
                if (targetIndex < 4096 && buffer.remaining() >= 4) {
                    masterSpectrum[targetIndex] = buffer.int
                }
            }
            scope.launch { _updateTrigger.emit(Unit) }
        }
    }

    fun updateConfig(config: DeviceConfig) {
        val payloadConfig = byteArrayOf(
            if (config.beepEnabled) 0x01 else 0x00,
            if (config.clickEnabled) 0x01 else 0x00,
            if (config.histogramLog) 0x01 else 0x00,
            if (config.displaySleep) 0x01 else 0x00,
            if (config.bleClicksEnabled) 0x01 else 0x00
        )
        writeCharacteristic(configCharacteristic, Data(payloadConfig), BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT)
            .done { readConfig() }.enqueue()

        val payloadCalib = ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN).apply {
            put(if (config.buzzerEnabled) 0x01.toByte() else 0x00.toByte())
            put(if (config.vibratorEnabled) 0x01.toByte() else 0x00.toByte())
            putFloat(config.energyMultiplier)
            putInt(config.energyOffset)
            putShort(config.indicatorDivider.toShort())
        }.array()
        writeCharacteristic(calibCharacteristic, Data(payloadCalib), BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT)
            .done { readConfig() }.enqueue()
    }

    fun readConfig() {
        readCharacteristic(calibCharacteristic).with(calibDataCallback).enqueue()
        readCharacteristic(configCharacteristic).with(configDataCallback).enqueue()
    }

    fun clearHardwareSpectrum() {
        if (commandCharacteristic == null) return
        writeCharacteristic(commandCharacteristic, Data(byteArrayOf(0x01)), BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT).enqueue()
        masterSpectrum.fill(0)
        _spectrumFlow.value = masterSpectrum.copyOf()
    }

    fun powerOff() {
        if (powerCharacteristic == null) return
        writeCharacteristic(powerCharacteristic, Data(byteArrayOf(0x69)), BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT).enqueue()
    }

    fun readHardwareStats() {
        readCharacteristic(statsCharacteristic).with(statsDataCallback).enqueue()
    }

    fun manualDisconnect() {
        disconnect().enqueue()
    }

    fun cleanup() {
        scope.cancel()
        soundPool.release()
    }
}
