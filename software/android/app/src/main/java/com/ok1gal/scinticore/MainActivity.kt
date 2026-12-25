package com.ok1gal.scinticore

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.ServiceConnection
import android.graphics.Paint
import android.graphics.Canvas
import android.graphics.Point
import android.os.Build
import android.os.Bundle
import android.os.IBinder
import android.view.MotionEvent
import android.widget.Toast
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothDevice
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.*
import androidx.compose.material.icons.automirrored.filled.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.compose.ui.zIndex
import androidx.lifecycle.lifecycleScope
import com.github.mikephil.charting.charts.LineChart
import com.github.mikephil.charting.data.Entry
import com.github.mikephil.charting.data.LineData
import com.github.mikephil.charting.data.LineDataSet
import com.github.mikephil.charting.formatter.ValueFormatter
import com.github.mikephil.charting.highlight.Highlight
import com.github.mikephil.charting.listener.OnChartValueSelectedListener
import com.ok1gal.scinticore.ui.theme.ScintiCoreTheme
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.flow.filter
import kotlinx.coroutines.flow.first
import no.nordicsemi.android.support.v18.scanner.BluetoothLeScannerCompat
import no.nordicsemi.android.support.v18.scanner.ScanCallback
import no.nordicsemi.android.support.v18.scanner.ScanResult
import no.nordicsemi.android.support.v18.scanner.ScanSettings
import org.osmdroid.config.Configuration
import org.osmdroid.tileprovider.tilesource.TileSourceFactory
import org.osmdroid.util.GeoPoint
import org.osmdroid.util.BoundingBox
import org.osmdroid.views.MapView
import org.osmdroid.views.overlay.Overlay
import java.util.Locale
import java.text.DateFormat
import java.text.SimpleDateFormat
import java.util.Date
import kotlin.math.*

class MainActivity : ComponentActivity() {
    private val viewModel: DetectorViewModel by viewModels()

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            result.device.let { viewModel.addDiscoveredDevice(it) }
        }
    }

    private var isScanning = false
    private var scanJob: Job? = null

    private fun startScan() {
        if (isScanning) return
        val scanner = BluetoothLeScannerCompat.getScanner()
        val settings = ScanSettings.Builder()
            .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
            .setReportDelay(0)
            .build()
        try {
            scanner.startScan(null, settings, scanCallback)
            isScanning = true
            viewModel.setScanningState(true)
            scanJob?.cancel()
            scanJob = lifecycleScope.launch {
                delay(10000)
                scanner.stopScan(scanCallback)
                isScanning = false
                viewModel.setScanningState(false)
            }
        } catch (e: Exception) {
            e.printStackTrace()
            isScanning = false
            viewModel.setScanningState(false)
        }
    }

    private val requestPermissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { permissions ->
        if (permissions.all { it.value }) {
            autoReconnect()
        } else {
            Toast.makeText(this, "Permissions required", Toast.LENGTH_LONG).show()
        }
    }

    private val serviceConnection = object : ServiceConnection {
        override fun onServiceConnected(name: android.content.ComponentName?, service: IBinder?) {
            val binder = service as RadiationForegroundService.LocalBinder
            viewModel.setForegroundService(binder.getService())
        }
        override fun onServiceDisconnected(name: android.content.ComponentName?) {
            viewModel.setForegroundService(null)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        Configuration.getInstance().userAgentValue = packageName
        checkPermissions()
        enableEdgeToEdge()
        setContent {
            ScintiCoreTheme {
                MainLayout(viewModel, onConnect = { device ->
                    viewModel.setLastConnectedDevice(device.address, try { device.name } catch (e: SecurityException) { null })
                    startDetectorService(device.address)
                }, onScan = {
                    startScan()
                })
            }
        }
    }

    private fun autoReconnect() {
        val lastAddress = viewModel.getLastConnectedAddress()
        if (lastAddress != null) {
            startDetectorService(lastAddress)
        }
    }

    private fun checkPermissions() {
        val permissions = mutableListOf(
            Manifest.permission.ACCESS_FINE_LOCATION,
            Manifest.permission.ACCESS_COARSE_LOCATION
        )
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            permissions.add(Manifest.permission.BLUETOOTH_SCAN)
            permissions.add(Manifest.permission.BLUETOOTH_CONNECT)
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            permissions.add(Manifest.permission.POST_NOTIFICATIONS)
        }
        requestPermissionLauncher.launch(permissions.toTypedArray())
    }

    private fun startDetectorService(address: String) {
        val serviceIntent = Intent(this, RadiationForegroundService::class.java).apply {
            putExtra("DEVICE_ADDRESS", address)
        }
        startForegroundService(serviceIntent)
        bindService(serviceIntent, serviceConnection, BIND_AUTO_CREATE)
    }

    override fun onDestroy() {
        super.onDestroy()
        if (isScanning) {
            BluetoothLeScannerCompat.getScanner().stopScan(scanCallback)
        }
        try { unbindService(serviceConnection) } catch (e: Exception) {}
    }
}

@Composable
fun MainLayout(viewModel: DetectorViewModel, onConnect: (BluetoothDevice) -> Unit, onScan: () -> Unit) {
    val uiState by viewModel.uiState.collectAsState()
    var selectedTab by remember { mutableIntStateOf(0) }

    Scaffold(
        modifier = Modifier.fillMaxSize(),
        topBar = {
            TopStatusBar(
                batteryPercentage = uiState.batteryPercentage,
                temperature = uiState.temperature,
                viewModel = viewModel
            )
        },
        bottomBar = {
            NavigationBar {
                NavigationBarItem(
                    selected = selectedTab == 0,
                    onClick = { selectedTab = 0 },
                    icon = { Icon(Icons.Default.Home, contentDescription = "Dashboard") },
                    label = { Text("Dash") }
                )
                NavigationBarItem(
                    selected = selectedTab == 1,
                    onClick = { selectedTab = 1 },
                    icon = { Icon(Icons.Default.Insights, contentDescription = "Spectrum") },
                    label = { Text("Spectrum") }
                )
                NavigationBarItem(
                    selected = selectedTab == 2,
                    onClick = { selectedTab = 2 },
                    icon = { Icon(Icons.Default.Explore, contentDescription = "Log Browser") },
                    label = { Text("Browser") }
                )
                NavigationBarItem(
                    selected = selectedTab == 3,
                    onClick = { selectedTab = 3 },
                    icon = { Icon(Icons.AutoMirrored.Filled.List, contentDescription = "Logging") },
                    label = { Text("Log") }
                )
                NavigationBarItem(
                    selected = selectedTab == 4,
                    onClick = { selectedTab = 4 },
                    icon = { Icon(Icons.Default.Settings, contentDescription = "Settings") },
                    label = { Text("Set") }
                )
            }
        }
    ) { innerPadding ->
        Column(modifier = Modifier.padding(innerPadding).fillMaxSize()) {
            when (selectedTab) {
                0 -> DashboardScreen(uiState, viewModel)
                1 -> SpectrumScreen(viewModel)
                2 -> LogBrowserScreen(viewModel)
                3 -> LoggingScreen(viewModel, onSessionSelected = { selectedTab = 2 })
                4 -> SettingsScreen(viewModel, onConnect, onScan)
            }
        }
    }
}

@Composable
fun TopStatusBar(batteryPercentage: Int, temperature: Float, viewModel: DetectorViewModel) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .background(MaterialTheme.colorScheme.primaryContainer)
            .padding(top = 40.dp, bottom = 12.dp, start = 16.dp, end = 16.dp),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically
    ) {
        val uiState by viewModel.uiState.collectAsState()
        val currentLocation by viewModel.currentLocation.collectAsState()
        
        Column {
            Text(
                text = if (uiState.isConnected) "\ud83d\udd0b $batteryPercentage%" else "\u26a0\ufe0f Disconnected",
                style = MaterialTheme.typography.bodyMedium,
                fontWeight = FontWeight.Bold,
                color = MaterialTheme.colorScheme.onPrimaryContainer
            )
            
            // GPS Status Warning
            currentLocation?.let { loc ->
                if (loc.accuracy > 20f) {
                    Text(
                        text = "\u26a0\ufe0f Poor GPS (${loc.accuracy.toInt()}m)",
                        style = MaterialTheme.typography.labelSmall,
                        color = Color.Red,
                        fontWeight = FontWeight.Bold
                    )
                }
            } ?: Text(
                text = "\u2316 No GPS Fix",
                style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.onPrimaryContainer.copy(alpha = 0.7f)
            )
        }

        Row(
            verticalAlignment = Alignment.CenterVertically,
            modifier = Modifier.clickable { viewModel.fetchHardwareStats() }
        ) {
            Text(
                text = "\ud83c\udf21\ufe0f ${String.format(Locale.US, "%.1f", temperature)} °C",
                style = MaterialTheme.typography.bodyMedium,
                fontWeight = FontWeight.Bold,
                color = MaterialTheme.colorScheme.onPrimaryContainer
            )
        }
    }
}

@Composable
fun DashboardScreen(state: DetectorState, viewModel: DetectorViewModel) {
    val scrollState = rememberScrollState()
    Column(modifier = Modifier.fillMaxSize().padding(16.dp).verticalScroll(scrollState), horizontalAlignment = Alignment.CenterHorizontally) {
        Box(modifier = Modifier.fillMaxWidth()) {
            IconButton(onClick = { viewModel.clearDashboardCharts() }, modifier = Modifier.align(Alignment.TopEnd)) {
                Icon(Icons.Default.DeleteSweep, contentDescription = "Clear Charts", tint = MaterialTheme.colorScheme.error)
            }
        }
        Text(text = "Dose Rate", style = MaterialTheme.typography.headlineSmall, color = MaterialTheme.colorScheme.secondary)
        Text(text = "${String.format(Locale.US, "%.3f", state.doseRate)} uSv/h", fontSize = 42.sp, fontWeight = FontWeight.Black, color = if (state.doseRate > 1.0f) Color.Red else MaterialTheme.colorScheme.primary)
        DashboardChart(data = state.doseHistory, label = "Dose (\u03bcSv/h)", color = android.graphics.Color.YELLOW)
        Spacer(modifier = Modifier.height(24.dp))
        Text(text = "Counts Per Second", style = MaterialTheme.typography.headlineSmall, color = MaterialTheme.colorScheme.secondary)
        Text(text = "${state.cps} CPS", fontSize = 40.sp, fontWeight = FontWeight.Bold, color = MaterialTheme.colorScheme.tertiary)
        DashboardChart(data = state.cpsHistory.map { it.toFloat() }, label = "CPS", color = android.graphics.Color.CYAN)
        Spacer(modifier = Modifier.height(16.dp))
    }
}

@Composable
fun DashboardChart(data: List<Float>, label: String, color: Int) {
    val minVal = data.minOrNull() ?: 0f
    val maxVal = data.maxOrNull() ?: 1f
    val range = if (maxVal > minVal) maxVal - minVal else 1f
    Column(modifier = Modifier.fillMaxWidth()) {
        Row(modifier = Modifier.fillMaxWidth().padding(horizontal = 4.dp), horizontalArrangement = Arrangement.SpaceBetween) {
            Text(text = "Min: ${String.format(Locale.US, "%.2f", minVal)}", style = MaterialTheme.typography.labelSmall)
            Text(text = "Max: ${String.format(Locale.US, "%.2f", maxVal)}", style = MaterialTheme.typography.labelSmall, fontWeight = FontWeight.Bold)
        }
        AndroidView(modifier = Modifier.fillMaxWidth().height(150.dp).background(Color.Black), factory = { ctx ->
            LineChart(ctx).apply {
                description.isEnabled = false; setTouchEnabled(false); legend.isEnabled = false; xAxis.isEnabled = false; axisRight.isEnabled = false
                axisLeft.apply { textColor = android.graphics.Color.WHITE; setDrawGridLines(true); gridColor = android.graphics.Color.DKGRAY }
                setBackgroundColor(android.graphics.Color.BLACK)
            }
        }, update = { chart ->
            val entries = data.mapIndexed { index, value -> Entry(index.toFloat(), value) }
            chart.data = LineData(LineDataSet(entries, label).apply { this.color = color; setDrawCircles(false); setDrawValues(false); lineWidth = 2f; setDrawFilled(true); fillColor = color; fillAlpha = 50 })
            chart.axisLeft.axisMinimum = minVal - (range * 0.05f); chart.axisLeft.axisMaximum = maxVal + (range * 0.05f); chart.invalidate()
        })
    }
}

@Composable
fun LogBrowserScreen(viewModel: DetectorViewModel) {
    var viewMode by remember { mutableStateOf("Map") }
    var selectedLog by remember { mutableStateOf<LogEntryEntity?>(null) }
    
    Column(modifier = Modifier.fillMaxSize()) {
        Surface(
            modifier = Modifier.fillMaxWidth().zIndex(1f),
            tonalElevation = 8.dp,
            shadowElevation = 8.dp,
            color = MaterialTheme.colorScheme.surface
        ) {
            Row(
                modifier = Modifier.padding(vertical = 12.dp, horizontal = 16.dp),
                horizontalArrangement = Arrangement.Center,
                verticalAlignment = Alignment.CenterVertically
            ) {
                FilterChip(
                    selected = viewMode == "Map",
                    onClick = { viewMode = "Map" },
                    label = { Text("Map View") },
                    leadingIcon = { Icon(Icons.Default.Map, null, modifier = Modifier.size(18.dp)) }
                )
                Spacer(Modifier.width(16.dp))
                FilterChip(
                    selected = viewMode == "Time",
                    onClick = { viewMode = "Time" },
                    label = { Text("Time View") },
                    leadingIcon = { Icon(Icons.Default.Timeline, null, modifier = Modifier.size(18.dp)) }
                )
            }
        }
        
        Box(modifier = Modifier.weight(1f).clipToBounds()) {
            if (viewMode == "Map") {
                MapScreen(
                    viewModel = viewModel, 
                    selectedLog = selectedLog, 
                    onLogSelected = { selectedLog = it }, 
                    onSwitchToTime = { viewMode = "Time" }
                )
            } else {
                TimeViewScreen(
                    viewModel = viewModel, 
                    selectedLog = selectedLog, 
                    onLogSelected = { selectedLog = it }, 
                    onSwitchToMap = { viewMode = "Map" }
                )
            }
        }
    }
}

@Composable
fun MapScreen(
    viewModel: DetectorViewModel,
    selectedLog: LogEntryEntity?,
    onLogSelected: (LogEntryEntity?) -> Unit,
    onSwitchToTime: () -> Unit
) {
    val allLogs by viewModel.historyLogs.collectAsState()
    val logs = remember(allLogs) { allLogs.filter { it.latitude != null && it.longitude != null } }
    val viewedPath by viewModel.viewedPath.collectAsState()
    val mapColorSource by viewModel.mapColorSource.collectAsState()
    val currentLocation by viewModel.currentLocation.collectAsState()
    
    var mapCentered by remember { mutableStateOf(true) }

    val context = LocalContext.current
    val mapView = remember {
        MapView(context).apply {
            setTileSource(TileSourceFactory.MAPNIK)
            setMultiTouchControls(true)
            controller.setZoom(17.0)
        }
    }

    LaunchedEffect(viewedPath?.id) {
        if (viewedPath != null && viewedPath?.isRecording == false) {
            snapshotFlow { allLogs }
                .filter { it.isNotEmpty() && it.first().pathId == viewedPath?.id }
                .first()
                .let { validLogs ->
                    val points = validLogs.filter { it.latitude != null && it.longitude != null }
                        .map { GeoPoint(it.latitude!!, it.longitude!!) }
                    if (points.size > 1) {
                        try {
                            val boundingBox = BoundingBox.fromGeoPoints(points)
                            mapView.zoomToBoundingBox(boundingBox, true, 100)
                        } catch (e: Exception) { e.printStackTrace() }
                    } else if (points.size == 1) {
                        mapView.controller.setCenter(points[0])
                        mapView.controller.setZoom(17.0)
                    }
                }
        }
    }

    LaunchedEffect(mapCentered) {
        if (!mapCentered && currentLocation != null) {
            mapView.controller.animateTo(GeoPoint(currentLocation!!.latitude, currentLocation!!.longitude))
            mapCentered = true
        }
    }

    LaunchedEffect(selectedLog) {
        if (selectedLog?.latitude != null && selectedLog.longitude != null) {
             mapView.controller.animateTo(GeoPoint(selectedLog.latitude!!, selectedLog.longitude!!))
        }
    }

    val pointPaint = remember { Paint().apply { style = Paint.Style.FILL; isAntiAlias = true } }
    val selectionPaint = remember { Paint().apply { style = Paint.Style.STROKE; strokeWidth = 5f; color = android.graphics.Color.WHITE; isAntiAlias = true } }
    val userPaint = remember { Paint().apply { color = android.graphics.Color.RED; strokeWidth = 4f; style = Paint.Style.STROKE; isAntiAlias = true } }

    Box(modifier = Modifier.fillMaxSize()) {
        AndroidView(
            modifier = Modifier.fillMaxSize(),
            factory = { mapView },
            update = { mv ->
                mv.overlays.clear()
                mv.overlays.add(object : Overlay() {
                    override fun draw(canvas: Canvas, map: MapView, shadow: Boolean) {
                        if (shadow) return
                        val proj = map.projection; val screenPt = Point()
                        logs.forEach { log ->
                            proj.toPixels(GeoPoint(log.latitude!!, log.longitude!!), screenPt)
                            val valRatio = ((if (mapColorSource == "Dose") log.doseRate else log.cps.toFloat()) / (if (mapColorSource == "Dose") 2.0f else 200f)).coerceIn(0f, 1f)
                            pointPaint.color = android.graphics.Color.HSVToColor(255, floatArrayOf((1.0f - valRatio) * 120f, 1f, 1f))
                            canvas.drawCircle(screenPt.x.toFloat(), screenPt.y.toFloat(), 15f, pointPaint)
                            if (selectedLog?.id == log.id) canvas.drawCircle(screenPt.x.toFloat(), screenPt.y.toFloat(), 20f, selectionPaint)
                        }
                    }
                    override fun onSingleTapConfirmed(e: MotionEvent, map: MapView): Boolean {
                        val proj = map.projection; val tapPt = Point(e.x.toInt(), e.y.toInt()); val checkPt = Point()
                        var closest: LogEntryEntity? = null; var minDistance = 50.0
                        logs.forEach { log ->
                            proj.toPixels(GeoPoint(log.latitude!!, log.longitude!!), checkPt)
                            val d = sqrt(((tapPt.x - checkPt.x).toDouble().pow(2.0) + (tapPt.y - checkPt.y).toDouble().pow(2.0)))
                            if (d < minDistance) { minDistance = d; closest = log }
                        }
                        onLogSelected(closest)
                        return closest != null
                    }
                })
                currentLocation?.let { loc ->
                    mv.overlays.add(object : Overlay() {
                        override fun draw(canvas: Canvas, map: MapView, shadow: Boolean) {
                            if (shadow) return
                            val screenPt = Point()
                            map.projection.toPixels(GeoPoint(loc.latitude, loc.longitude), screenPt)
                            val x = screenPt.x.toFloat(); val y = screenPt.y.toFloat(); val size = 30f
                            canvas.drawCircle(x, y, size / 2, userPaint); canvas.drawLine(x - size, y, x + size, y, userPaint); canvas.drawLine(x, y - size, x, y + size, userPaint)
                        }
                    })
                }
                mv.invalidate()
            }
        )
        selectedLog?.let { log ->
            Box(modifier = Modifier.align(Alignment.TopCenter).padding(top = 24.dp)) {
                LogDetailCard(
                    log = log,
                    onDelete = { viewModel.deleteLog(it); onLogSelected(null) },
                    onClose = { onLogSelected(null) },
                    onSwitchView = onSwitchToTime,
                    viewName = "Time View"
                )
            }
        }
        FloatingActionButton(onClick = { mapCentered = false }, modifier = Modifier.align(Alignment.BottomStart).padding(16.dp), containerColor = MaterialTheme.colorScheme.primaryContainer) { Icon(Icons.Default.MyLocation, contentDescription = "Center Me") }
    }
}

@Composable
fun TimeViewScreen(
    viewModel: DetectorViewModel,
    selectedLog: LogEntryEntity?,
    onLogSelected: (LogEntryEntity?) -> Unit,
    onSwitchToMap: () -> Unit
) {
    val logs by viewModel.historyLogs.collectAsState()
    val mapColorSource by viewModel.mapColorSource.collectAsState()
    
    Column(modifier = Modifier.fillMaxSize()) {
        AndroidView(
            modifier = Modifier.fillMaxWidth().weight(1f).background(Color.Black),
            factory = { ctx ->
                LineChart(ctx).apply {
                    description.isEnabled = false; setTouchEnabled(true); isDragEnabled = true
                    // Enable independent zooming for X and Y axes
                    isScaleXEnabled = true; isScaleYEnabled = true; setPinchZoom(false)
                    setBackgroundColor(android.graphics.Color.BLACK); legend.textColor = android.graphics.Color.WHITE
                    xAxis.apply {
                        textColor = android.graphics.Color.WHITE; position = com.github.mikephil.charting.components.XAxis.XAxisPosition.BOTTOM
                        valueFormatter = object : ValueFormatter() {
                            override fun getFormattedValue(value: Float): String {
                                val log = logs.getOrNull(value.toInt()) ?: return ""
                                return SimpleDateFormat("HH:mm:ss", Locale.getDefault()).format(Date(log.timestamp))
                            }
                        }
                    }
                    axisLeft.textColor = android.graphics.Color.WHITE; axisRight.isEnabled = false
                    setOnChartValueSelectedListener(object : OnChartValueSelectedListener {
                        override fun onValueSelected(e: Entry?, h: Highlight?) {
                            e?.let { onLogSelected(logs.getOrNull(it.x.toInt())) }
                        }
                        override fun onNothingSelected() { onLogSelected(null) }
                    })
                }
            },
            update = { chart ->
                val entries = logs.mapIndexed { index, log -> Entry(index.toFloat(), if (mapColorSource == "Dose") log.doseRate else log.cps.toFloat()) }
                val dataSet = LineDataSet(entries, if (mapColorSource == "Dose") "Dose Rate" else "CPS").apply {
                    color = android.graphics.Color.CYAN; setDrawCircles(true); circleRadius = 3f; setDrawValues(false); lineWidth = 2f; highLightColor = android.graphics.Color.WHITE
                }
                chart.data = LineData(dataSet)
                selectedLog?.let { sel ->
                    val index = logs.indexOfFirst { it.id == sel.id }
                    if (index != -1) { chart.highlightValue(index.toFloat(), 0); chart.centerViewTo(index.toFloat(), 0f, com.github.mikephil.charting.components.YAxis.AxisDependency.LEFT) }
                } ?: chart.highlightValues(null)
                chart.invalidate()
            }
        )
        selectedLog?.let { log ->
            LogDetailCard(
                log = log,
                onDelete = { viewModel.deleteLog(it); onLogSelected(null) },
                onClose = { onLogSelected(null) },
                onSwitchView = onSwitchToMap,
                viewName = "Map View",
                showSwitchButton = log.latitude != null && log.longitude != null
            )
        }
    }
}

@Composable
fun LogDetailCard(
    log: LogEntryEntity,
    onDelete: (LogEntryEntity) -> Unit,
    onClose: () -> Unit,
    onSwitchView: () -> Unit,
    viewName: String,
    showSwitchButton: Boolean = true
) {
    Card(
        modifier = Modifier.padding(16.dp).fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface.copy(alpha = 0.95f)),
        elevation = CardDefaults.cardElevation(defaultElevation = 8.dp)
    ) {
        Column(modifier = Modifier.padding(12.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            Text(text = "Selected Point", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.primary)
            Text(text = "${String.format(Locale.US, "%.3f", log.doseRate)} uSv/h", fontWeight = FontWeight.Bold, style = MaterialTheme.typography.titleLarge)
            Text(text = "${log.cps} CPS", style = MaterialTheme.typography.bodyMedium)
            Text(text = "Accuracy: ${log.accuracy ?: "N/A"}m", style = MaterialTheme.typography.bodySmall)
            log.comment?.let { commentText -> Text(text = commentText, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.secondary) }
            Text(text = DateFormat.getDateTimeInstance().format(Date(log.timestamp)), style = MaterialTheme.typography.labelSmall)
            Row(modifier = Modifier.padding(top = 8.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                if (showSwitchButton) { Button(onClick = onSwitchView) { Icon(Icons.Default.SwapHoriz, null); Spacer(Modifier.width(4.dp)); Text(viewName) } }
                OutlinedButton(onClick = { onDelete(log) }, colors = ButtonDefaults.outlinedButtonColors(contentColor = MaterialTheme.colorScheme.error)) { Icon(Icons.Default.Delete, null); Text("Delete") }
                TextButton(onClick = onClose) { Text("Close") }
            }
        }
    }
}

@Composable
fun LoggingScreen(viewModel: DetectorViewModel, onSessionSelected: () -> Unit) {
    val uiState by viewModel.uiState.collectAsState(); val paths by viewModel.allPaths.collectAsState(); val viewedPathId by viewModel.viewedPathId.collectAsState(); val scope = rememberCoroutineScope(); val context = LocalContext.current
    var showNameDialog by remember { mutableStateOf(false) }; var pathName by remember { mutableStateOf("") }; var showExportDialog by remember { mutableStateOf(false) }; var exportFileName by remember { mutableStateOf("") }; var selectedPathId by remember { mutableStateOf<Long?>(null) }
    Column(modifier = Modifier.fillMaxSize().padding(16.dp)) {
        Text(text = "Path Logging", style = MaterialTheme.typography.headlineMedium); Spacer(modifier = Modifier.height(16.dp))
        Card(modifier = Modifier.fillMaxWidth(), colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant)) {
            Column(modifier = Modifier.padding(16.dp)) {
                Text(text = "New Recording Settings", style = MaterialTheme.typography.titleMedium); Spacer(modifier = Modifier.height(8.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Interval: ${uiState.logIntervalSeconds}s", modifier = Modifier.weight(1f))
                    Slider(value = uiState.logIntervalSeconds.toFloat(), onValueChange = { viewModel.setLoggingSettings(it.toInt(), uiState.useAveraging) }, valueRange = 1f..60f, steps = 59, modifier = Modifier.weight(2f))
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Average values", modifier = Modifier.weight(1f))
                    Switch(checked = uiState.useAveraging, onCheckedChange = { viewModel.setLoggingSettings(uiState.logIntervalSeconds, it) })
                }
                if (!uiState.isLoggingActive) {
                    Button(onClick = { showNameDialog = true }, modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) { Icon(Icons.Default.Add, contentDescription = null); Spacer(Modifier.width(8.dp)); Text("Start New Recording") }
                } else {
                    Button(onClick = { viewModel.stopLogging() }, colors = ButtonDefaults.buttonColors(containerColor = MaterialTheme.colorScheme.error), modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) { Icon(Icons.Default.Stop, contentDescription = null); Spacer(Modifier.width(8.dp)); Text("Stop Current Recording") }
                }
            }
        }
        Spacer(modifier = Modifier.height(24.dp)); Text(text = "Recorded Sessions", style = MaterialTheme.typography.titleLarge); Spacer(modifier = Modifier.height(8.dp))
        
        if (paths.isEmpty()) {
            Box(modifier = Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                Text("No recorded sessions found.", color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        } else {
            LazyColumn(modifier = Modifier.fillMaxSize()) {
                items(paths, key = { it.id }) { path ->
                    var showDetails by remember { mutableStateOf(false) }
                    val isActive = path.isRecording
                    val isSelected = viewedPathId == path.id
                    
                    // Optimization: Use remember to avoid recreating flows on every recompose
                    val lastLog by remember(path.id) { viewModel.getLastLogForPath(path.id) }.collectAsState()
                    val logCount by remember(path.id) { viewModel.getLogCountForPath(path.id) }.collectAsState()
                    
                    Card(
                        modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp).clickable { 
                            viewModel.selectPathForViewing(path.id)
                            onSessionSelected() 
                        }, 
                        colors = CardDefaults.cardColors(
                            containerColor = if (isActive) MaterialTheme.colorScheme.primaryContainer 
                                            else if (isSelected) MaterialTheme.colorScheme.secondaryContainer 
                                            else MaterialTheme.colorScheme.surfaceVariant
                        )
                    ) {
                        Column(modifier = Modifier.padding(16.dp)) {
                            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween, modifier = Modifier.fillMaxWidth()) {
                                Column(modifier = Modifier.weight(1f)) { 
                                    Text(text = if (isActive) "🔴 RECORDING: ${path.name}" else path.name, fontWeight = FontWeight.Bold)
                                    Text(text = DateFormat.getDateTimeInstance().format(Date(path.startTime)), style = MaterialTheme.typography.bodySmall) 
                                }
                                Row {
                                    if (!isActive) { 
                                        IconButton(onClick = { viewModel.resumeLogging(path.id) }) { 
                                            Icon(Icons.Default.PlayArrow, contentDescription = "Resume", tint = Color(0xFF4CAF50)) 
                                        } 
                                    } else { 
                                        IconButton(onClick = { viewModel.stopLogging() }) { 
                                            Icon(Icons.Default.Stop, contentDescription = "Stop", tint = MaterialTheme.colorScheme.error) 
                                        } 
                                    }
                                    IconButton(onClick = { showDetails = !showDetails }) { Icon(Icons.Default.Info, contentDescription = "Info") }
                                    IconButton(onClick = { viewModel.deletePath(path.id) }) { 
                                        Icon(Icons.Default.Delete, contentDescription = "Delete", tint = MaterialTheme.colorScheme.error) 
                                    }
                                    IconButton(onClick = { 
                                        selectedPathId = path.id
                                        val ts = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date())
                                        exportFileName = "scinticore_log_$ts.csv"
                                        showExportDialog = true 
                                    }) { 
                                        Icon(Icons.Default.Download, contentDescription = "Export") 
                                    }
                                }
                            }
                            if (showDetails) { 
                                Spacer(modifier = Modifier.height(8.dp))
                                Text("Created: ${DateFormat.getDateTimeInstance().format(Date(path.startTime))}", style = MaterialTheme.typography.bodySmall)
                                lastLog?.let { 
                                    Text("Last Entry: ${DateFormat.getDateTimeInstance().format(Date(it.timestamp))}", style = MaterialTheme.typography.bodySmall) 
                                }
                                Text("Points: $logCount", style = MaterialTheme.typography.bodySmall)
                                if (isActive) Text("Status: Actively logging...", color = Color.Red, style = MaterialTheme.typography.bodySmall) 
                            }
                        }
                    }
                }
            }
        }
    }
    if (showNameDialog) { AlertDialog(onDismissRequest = { showNameDialog = false }, title = { Text("Name your path") }, text = { TextField(value = pathName, onValueChange = { pathName = it }, label = { Text("Path Name") }) }, confirmButton = { Button(onClick = { if (pathName.isNotBlank()) { viewModel.startNewPath(pathName); showNameDialog = false; pathName = "" } }) { Text("Start") } }) }
    if (showExportDialog && selectedPathId != null) {
        AlertDialog(
            onDismissRequest = { showExportDialog = false },
            title = { Text("Export File Name") },
            text = { TextField(value = exportFileName, onValueChange = { exportFileName = it }, label = { Text("File Name") }, singleLine = true) },
            confirmButton = { Button(onClick = { scope.launch { val file = viewModel.exportPath(selectedPathId!!, "CSV", exportFileName); if (file != null) Toast.makeText(context, "Exported: ${file.name}", Toast.LENGTH_LONG).show() else Toast.makeText(context, "Exported to selected folder", Toast.LENGTH_SHORT).show(); showExportDialog = false } }) { Text("Export") } },
            dismissButton = { TextButton(onClick = { showExportDialog = false }) { Text("Cancel") } }
        )
    }
}

@Composable
fun SpectrumScreen(viewModel: DetectorViewModel) {
    val state by viewModel.uiState.collectAsState(); var selectedBin by remember { mutableStateOf<Int?>(null) }; var selectedValue by remember { mutableStateOf<Int?>(null) }; val scrollState = rememberScrollState()
    val procSpectrum = remember(state.spectrum, state.useSmoothing, state.smoothingFactor) { if (state.useSmoothing && state.smoothingFactor > 0) applyMovingAverage(state.spectrum, state.smoothingFactor) else state.spectrum }
    val maxCount = remember(procSpectrum) { procSpectrum.maxOrNull()?.toFloat() ?: 0f }
    Column(modifier = Modifier.fillMaxSize().padding(16.dp).verticalScroll(scrollState)) {
        Text(text = "Gamma Spectrum", style = MaterialTheme.typography.headlineMedium); Row(modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) { Button(onClick = { viewModel.requestSpectrum() }, modifier = Modifier.weight(1f)) { Text("Refresh") }; Button(onClick = { viewModel.clearSpectrum() }, modifier = Modifier.weight(1f), colors = ButtonDefaults.buttonColors(containerColor = MaterialTheme.colorScheme.error)) { Text("Clear") } }
        AndroidView(modifier = Modifier.fillMaxWidth().height(350.dp).background(Color.Black), factory = { ctx ->
            LineChart(ctx).apply {
                description.isEnabled = false; setTouchEnabled(true); setPinchZoom(true); setBackgroundColor(android.graphics.Color.BLACK); legend.textColor = android.graphics.Color.WHITE; xAxis.textColor = android.graphics.Color.WHITE; axisLeft.textColor = android.graphics.Color.WHITE; axisRight.isEnabled = false
                setOnChartValueSelectedListener(object : OnChartValueSelectedListener { override fun onValueSelected(e: Entry?, h: Highlight?) { e?.let { selectedBin = it.x.toInt(); selectedValue = state.spectrum.getOrNull(it.x.toInt()) } }; override fun onNothingSelected() { selectedBin = null; selectedValue = null } })
            }
        }, update = { chart ->
            val entries = if (state.useLogScale && maxCount > 0f) { val logMax = ln(maxCount + 1.0f); procSpectrum.mapIndexed { index, value -> val scaledRatio = ln(value.toFloat() + 1.0f) / logMax; Entry(index.toFloat(), scaledRatio * maxCount) } } else { procSpectrum.mapIndexed { index, value -> Entry(index.toFloat(), value.toFloat()) } }
            chart.data = LineData(LineDataSet(entries, if (state.useLogScale) "Log Scaled" else "Counts").apply { color = android.graphics.Color.GREEN; setDrawCircles(false); setDrawValues(false); lineWidth = 1.5f; fillColor = android.graphics.Color.GREEN; setDrawFilled(true); highLightColor = android.graphics.Color.WHITE; highlightLineWidth = 1f })
            chart.axisLeft.valueFormatter = object : ValueFormatter() { override fun getFormattedValue(value: Float): String { return if (state.useLogScale && maxCount > 0f) { val logMax = ln(maxCount + 1.0f); val ratio = value / maxCount; (exp((ratio * logMax).toDouble()) - 1.0).roundToInt().toString() } else { value.toInt().toString() } } }; chart.invalidate()
        })
        Spacer(modifier = Modifier.height(16.dp)); Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceAround, verticalAlignment = Alignment.CenterVertically) { 
            Column(horizontalAlignment = Alignment.CenterHorizontally) { 
                Text("Bin Index", style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.secondary); 
                Text(text = selectedBin?.toString() ?: "---", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
                if (selectedBin != null) {
                    val energy = state.deviceConfig.energyOffset + (state.deviceConfig.energyMultiplier * selectedBin!!)
                    Text(text = "${String.format(Locale.US, "%.2f", energy)} keV", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.primary)
                }
            }; 
            Column(horizontalAlignment = Alignment.CenterHorizontally) { 
                Text("Counts", style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.secondary); 
                Text(text = selectedValue?.toString() ?: "---", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold, color = Color.Green) 
            } 
        }
        Spacer(modifier = Modifier.height(16.dp)); Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) { Text("Y-Axis Log Scale"); Switch(checked = state.useLogScale, onCheckedChange = { viewModel.setLogScale(it) }) }
        Spacer(modifier = Modifier.height(12.dp)); Column(modifier = Modifier.fillMaxWidth()) { Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) { Text("Spectrum Smoothing"); Switch(checked = state.useSmoothing, onCheckedChange = { viewModel.setSmoothing(it, state.smoothingFactor) }) }; if (state.useSmoothing) { Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(top = 8.dp)) { Text("Factor: ${state.smoothingFactor}", modifier = Modifier.width(80.dp)); Slider(value = state.smoothingFactor.toFloat(), onValueChange = { viewModel.setSmoothing(state.useSmoothing, it.toInt()) }, valueRange = 1f..10f, steps = 8, modifier = Modifier.weight(1f)) } } }
    }
}

fun applyMovingAverage(spectrum: IntArray, factor: Int): IntArray {
    val result = IntArray(spectrum.size)
    for (i in spectrum.indices) {
        var sum = 0L; var count = 0
        for (j in (i - factor)..(i + factor)) { if (j in spectrum.indices) { sum += spectrum[j]; count++ } }
        result[i] = if (count > 0) (sum / count).toInt() else spectrum[i]
    }
    return result
}

@Composable
fun SettingsScreen(viewModel: DetectorViewModel, onConnect: (BluetoothDevice) -> Unit, onScan: () -> Unit) {
    val uiState by viewModel.uiState.collectAsState(); val mapColorSource by viewModel.mapColorSource.collectAsState(); val context = LocalContext.current; val exportUri = viewModel.getExportDirectory()
    var expanded by remember { mutableStateOf(false) }
    val lastConnectedAddress = viewModel.getLastConnectedAddress(); val lastConnectedName = viewModel.getLastConnectedName(); val discDevicesRaw by viewModel.discoveredDevices.collectAsState()
    
    val bluetoothManager = remember { context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager }
    val bondedDevices = remember { try { bluetoothManager.adapter.bondedDevices.toList() } catch (e: SecurityException) { emptyList() } }
    
    val allDevices = remember(discDevicesRaw, bondedDevices) { 
        (discDevicesRaw + bondedDevices)
            .distinctBy { it.address }
            .sortedWith(compareByDescending<BluetoothDevice> { 
                try { it.name?.contains("ScintiCore", ignoreCase = true) ?: false } catch (e: SecurityException) { false } 
            }.thenBy { try { it.name ?: "" } catch (e: SecurityException) { "" } }) 
    }

    // Fetch config once when entering settings
    LaunchedEffect(Unit) {
        viewModel.fetchDeviceConfig()
    }

    val openDirectoryLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri -> uri?.let { context.contentResolver.takePersistableUriPermission(it, Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION); viewModel.setExportDirectory(it) } }
    val scrollState = rememberScrollState()
    Column(modifier = Modifier.fillMaxSize().padding(16.dp).verticalScroll(scrollState)) {
        Text(text = "Settings", style = MaterialTheme.typography.headlineMedium); Text(text = "Connection", style = MaterialTheme.typography.titleMedium)
        @OptIn(ExperimentalMaterial3Api::class)
        ExposedDropdownMenuBox(expanded = expanded, onExpandedChange = { expanded = !expanded }, modifier = Modifier.fillMaxWidth().padding(vertical = 12.dp)) {
            TextField(value = if (lastConnectedAddress != null) "${lastConnectedName ?: "Unknown"} ($lastConnectedAddress)" else "Select Device", onValueChange = {}, readOnly = true, trailingIcon = { ExposedDropdownMenuDefaults.TrailingIcon(expanded = expanded) }, modifier = Modifier.menuAnchor(ExposedDropdownMenuAnchorType.PrimaryNotEditable).fillMaxWidth())
            ExposedDropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
                if (allDevices.isEmpty()) { DropdownMenuItem(text = { Text("No devices found. Scan or Pair in Settings.") }, onClick = {}) }
                else { allDevices.forEach { device -> DropdownMenuItem(text = { Text("${try { device.name ?: "Unknown" } catch (e: SecurityException) { "Error" }} (${device.address})") }, onClick = { expanded = false; onConnect(device) }) } }
            }
        }
        Button(onClick = { viewModel.clearDiscoveredDevices(); onScan() }, modifier = Modifier.fillMaxWidth()) { Text(if (uiState.isScanning) "Scanning..." else "Scan for BLE Devices") }
        if (uiState.isConnected) { 
            Button(onClick = { viewModel.disconnect() }, modifier = Modifier.fillMaxWidth().padding(top = 8.dp), colors = ButtonDefaults.buttonColors(containerColor = MaterialTheme.colorScheme.error)) { Text("Disconnect from Detector") } 
            Button(onClick = { viewModel.powerOff() }, modifier = Modifier.fillMaxWidth().padding(top = 8.dp), colors = ButtonDefaults.buttonColors(containerColor = Color.Red)) { Text("Power Off Detector") }
        }
        
        Spacer(modifier = Modifier.height(24.dp)); Text(text = "Hardware Configuration", style = MaterialTheme.typography.titleMedium)
        Card(modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp), colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant)) {
            Column(modifier = Modifier.padding(16.dp)) {
                val config = uiState.deviceConfig
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                    Text("Audio Beep", modifier = Modifier.weight(1f))
                    Switch(checked = config.beepEnabled, onCheckedChange = { viewModel.updateDeviceConfig(config.copy(beepEnabled = it)) })
                }
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                    Text("Geiger Click", modifier = Modifier.weight(1f))
                    Switch(checked = config.clickEnabled, onCheckedChange = { viewModel.updateDeviceConfig(config.copy(clickEnabled = it)) })
                }
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                    Text("Histogram Log", modifier = Modifier.weight(1f))
                    Switch(checked = config.histogramLog, onCheckedChange = { viewModel.updateDeviceConfig(config.copy(histogramLog = it)) })
                }
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                    Text("Display Auto-Sleep", modifier = Modifier.weight(1f))
                    Switch(checked = config.displaySleep, onCheckedChange = { viewModel.updateDeviceConfig(config.copy(displaySleep = it)) })
                }
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                    Text("BLE Clicks", modifier = Modifier.weight(1f))
                    Switch(checked = config.bleClicksEnabled, onCheckedChange = { viewModel.updateDeviceConfig(config.copy(bleClicksEnabled = it)) })
                }
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                    Text("Audio Buzzer", modifier = Modifier.weight(1f))
                    Switch(checked = config.buzzerEnabled, onCheckedChange = { viewModel.updateDeviceConfig(config.copy(buzzerEnabled = it)) })
                }
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                    Text("Vibration Alert", modifier = Modifier.weight(1f))
                    Switch(checked = config.vibratorEnabled, onCheckedChange = { viewModel.updateDeviceConfig(config.copy(vibratorEnabled = it)) })
                }
                
                Spacer(modifier = Modifier.height(8.dp))
                Text("Calibration & Indicators", style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary)
                var multText by remember(config.energyMultiplier) { mutableStateOf(config.energyMultiplier.toString()) }
                var offsetText by remember(config.energyOffset) { mutableStateOf(config.energyOffset.toString()) }
                var divText by remember(config.indicatorDivider) { mutableStateOf(config.indicatorDivider.toString()) }
                
                OutlinedTextField(
                    value = multText, 
                    onValueChange = { multText = it }, 
                    label = { Text("Multiplier (Gain)") }, 
                    modifier = Modifier.fillMaxWidth(),
                    singleLine = true,
                    trailingIcon = { TextButton(onClick = { multText.toFloatOrNull()?.let { viewModel.updateDeviceConfig(config.copy(energyMultiplier = it)) } }) { Text("Set") } }
                )
                OutlinedTextField(
                    value = offsetText, 
                    onValueChange = { offsetText = it }, 
                    label = { Text("Offset (Intercept)") }, 
                    modifier = Modifier.fillMaxWidth(),
                    singleLine = true,
                    trailingIcon = { TextButton(onClick = { offsetText.toIntOrNull()?.let { viewModel.updateDeviceConfig(config.copy(energyOffset = it)) } }) { Text("Set") } }
                )
                OutlinedTextField(
                    value = divText, 
                    onValueChange = { divText = it }, 
                    label = { Text("Indicator Divider") }, 
                    modifier = Modifier.fillMaxWidth(),
                    singleLine = true,
                    trailingIcon = { TextButton(onClick = { divText.toIntOrNull()?.let { viewModel.updateDeviceConfig(config.copy(indicatorDivider = it)) } }) { Text("Set") } }
                )

                Button(onClick = { viewModel.fetchDeviceConfig() }, modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) { Text("Refresh From Device") }
            }
        }

        Spacer(modifier = Modifier.height(24.dp))
        Text(text = "Export Settings", style = MaterialTheme.typography.titleMedium)
        Button(onClick = { openDirectoryLauncher.launch(null) }, modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp)) { Text("Select Export Folder") }
        Text(text = "Current: ${exportUri?.path ?: "Internal Documents"}", style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        Spacer(modifier = Modifier.height(24.dp))
        Text(text = "Map Visualization", style = MaterialTheme.typography.titleMedium)
        Row(modifier = Modifier.fillMaxWidth().padding(vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) { Text("Color points by: ", modifier = Modifier.weight(1f)); RadioButton(selected = mapColorSource == "Dose", onClick = { viewModel.setMapColorSource("Dose") }); Text("Dose"); Spacer(modifier = Modifier.width(8.dp)); RadioButton(selected = mapColorSource == "CPS", onClick = { viewModel.setMapColorSource("CPS") }); Text("CPS") }

        AlarmSettingsSection(viewModel = viewModel, uiState = uiState)
    }
}

@Composable
fun AlarmSettingsSection(viewModel: DetectorViewModel, uiState: DetectorState) {
    Spacer(modifier = Modifier.height(24.dp))
    Text(text = "Alarm Settings", style = MaterialTheme.typography.titleMedium)
    Spacer(modifier = Modifier.height(8.dp))
    
    // Alarm Mute Duration Card
    Card(
        modifier = Modifier.fillMaxWidth().padding(bottom = 12.dp),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant)
    ) {
        Column(modifier = Modifier.padding(16.dp)) {
            Text(
                text = "Alarm Mute (Snooze) Duration",
                fontWeight = FontWeight.Bold,
                style = MaterialTheme.typography.titleSmall
            )
            Text(
                text = "Tapping 'Mute Alarm' in notification will silence alerts for this duration.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )

            Spacer(modifier = Modifier.height(8.dp))

            var textVal by remember(uiState.alarmMuteDurationSeconds) {
                mutableStateOf(uiState.alarmMuteDurationSeconds.toString())
            }

            OutlinedTextField(
                value = textVal,
                onValueChange = { input ->
                    textVal = input
                    val parsed = input.toIntOrNull()
                    if (parsed != null && parsed in 10..3600) {
                        viewModel.setAlarmMuteDuration(parsed)
                    }
                },
                label = { Text("Mute Duration (Seconds)") },
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )

            Spacer(modifier = Modifier.height(8.dp))

            Slider(
                value = uiState.alarmMuteDurationSeconds.toFloat().coerceIn(10f, 3600f),
                onValueChange = { newVal ->
                    viewModel.setAlarmMuteDuration(newVal.toInt())
                },
                valueRange = 10f..3600f,
                modifier = Modifier.fillMaxWidth()
            )

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text("10s", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Text("600s (5m)", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Text("3600s (1h)", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }
    }

    AlarmControlCard(
        alarmState = uiState.doseAlarm,
        onEnabledChange = { viewModel.setAlarmEnabled(AlarmType.DOSE, it) },
        onThresholdChange = { viewModel.setAlarmThreshold(AlarmType.DOSE, it) },
        onResetTriggered = { viewModel.resetAlarmLastTriggered(AlarmType.DOSE) }
    )
    
    Spacer(modifier = Modifier.height(12.dp))
    
    AlarmControlCard(
        alarmState = uiState.cpsAlarm,
        onEnabledChange = { viewModel.setAlarmEnabled(AlarmType.CPS, it) },
        onThresholdChange = { viewModel.setAlarmThreshold(AlarmType.CPS, it) },
        onResetTriggered = { viewModel.resetAlarmLastTriggered(AlarmType.CPS) }
    )
    
    Spacer(modifier = Modifier.height(12.dp))
    
    AlarmControlCard(
        alarmState = uiState.tempAlarm,
        onEnabledChange = { viewModel.setAlarmEnabled(AlarmType.TEMPERATURE, it) },
        onThresholdChange = { viewModel.setAlarmThreshold(AlarmType.TEMPERATURE, it) },
        onResetTriggered = { viewModel.resetAlarmLastTriggered(AlarmType.TEMPERATURE) }
    )
}

@Composable
fun AlarmControlCard(
    alarmState: AlarmState,
    onEnabledChange: (Boolean) -> Unit,
    onThresholdChange: (Float) -> Unit,
    onResetTriggered: () -> Unit
) {
    Card(
        modifier = Modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant)
    ) {
        Column(modifier = Modifier.padding(16.dp)) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween,
                modifier = Modifier.fillMaxWidth()
            ) {
                Column {
                    Text(
                        text = "${alarmState.type.displayName} Alarm",
                        fontWeight = FontWeight.Bold,
                        style = MaterialTheme.typography.titleSmall
                    )
                    Text(
                        text = "Unit: ${alarmState.type.unit}",
                        style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                Switch(
                    checked = alarmState.enabled,
                    onCheckedChange = onEnabledChange
                )
            }

            Spacer(modifier = Modifier.height(12.dp))

            var textValue by remember(alarmState.threshold) {
                mutableStateOf(
                    if (alarmState.type == AlarmType.CPS) {
                        alarmState.threshold.toInt().toString()
                    } else {
                        String.format(Locale.US, "%.2f", alarmState.threshold)
                    }
                )
            }

            Row(
                verticalAlignment = Alignment.CenterVertically,
                modifier = Modifier.fillMaxWidth()
            ) {
                OutlinedTextField(
                    value = textValue,
                    onValueChange = { input ->
                        textValue = input
                        val parsed = input.toFloatOrNull()
                        if (parsed != null && parsed >= 0f) {
                            onThresholdChange(parsed)
                        }
                    },
                    label = { Text("Alarm Value (${alarmState.type.unit})") },
                    keyboardOptions = KeyboardOptions(
                        keyboardType = KeyboardType.Number
                    ),
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth()
                )
            }

            Spacer(modifier = Modifier.height(8.dp))

            val currentSliderVal = alarmState.threshold.coerceIn(alarmState.type.minRange, alarmState.type.maxRange)
            Slider(
                value = currentSliderVal,
                onValueChange = { newVal ->
                    onThresholdChange(newVal)
                },
                valueRange = alarmState.type.minRange..alarmState.type.maxRange,
                modifier = Modifier.fillMaxWidth()
            )

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text(
                    text = "Min: ${alarmState.type.minRange.toInt()}",
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
                Text(
                    text = "Max: ${alarmState.type.maxRange.toInt()}",
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }

            Spacer(modifier = Modifier.height(12.dp))

            val lastTriggeredText = remember(alarmState.lastTriggeredTimestamp) {
                alarmState.lastTriggeredTimestamp?.let { ts ->
                    SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.getDefault()).format(Date(ts))
                } ?: "Never"
            }

            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween,
                modifier = Modifier.fillMaxWidth()
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = "Last Triggered:",
                        style = MaterialTheme.typography.labelMedium,
                        color = MaterialTheme.colorScheme.secondary
                    )
                    Text(
                        text = lastTriggeredText,
                        style = MaterialTheme.typography.bodyMedium,
                        fontWeight = FontWeight.SemiBold,
                        color = if (alarmState.lastTriggeredTimestamp != null) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                if (alarmState.lastTriggeredTimestamp != null) {
                    TextButton(onClick = onResetTriggered) {
                        Text("Reset")
                    }
                }
            }
        }
    }
}
