package nz.activatemusic.tablogicremote

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.ColorMatrix
import android.graphics.ColorMatrixColorFilter
import android.graphics.Paint
import android.graphics.pdf.PdfRenderer
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.DocumentsContract
import android.view.KeyEvent
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.ContextCompat
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.withContext

// Botanical Analog + Nord Stage 4 Palette matching TabLogic Live on macOS
private val BgDeepForest   = Color(0xFF101513)
private val CardBg         = Color(0xFF1A221F)
private val CardDark       = Color(0xFF131917)
private val HeaderBg       = Color(0xFF202A25)
private val WalnutEdge     = Color(0xFF5D4631)
private val WalnutBright   = Color(0xFF8A6845)
private val AmberTape      = Color(0xFFCFAC77)
private val LcdText        = Color(0xFFF3D08D)
private val CreamText      = Color(0xFFEBE5D5)
private val MutedCream     = Color(0xFFA7A090)
private val PlayGreen      = Color(0xFF519824)
private val NordRed        = Color(0xFFB83C32)
private val CyanAccent     = Color(0xFF46B5D8)
private val PurpleAccent   = Color(0xFF9B66E0)
private val OrangeAccent   = Color(0xFFE08B3E)
private val EmeraldAccent  = Color(0xFF46C77C)
private val GoldAccent     = Color(0xFFE5C14B)

private val LayerColors = listOf(CyanAccent, PurpleAccent, OrangeAccent, EmeraldAccent)
private val FxColors    = listOf(CyanAccent, Color(0xFFD96357), AmberTape, EmeraldAccent, Color(0xFFB56EF5), GoldAccent)
private val FxTitles    = listOf("MODULATION", "AMP / DRIVE", "STAGE EQ", "DELAY", "REVERB", "COMPRESSOR")
private val MacroNames  = listOf("BRIGHT", "SWELL", "WARMTH", "DRIVE", "MOD", "DELAY", "REVERB", "DRONE")
private val MacroColors = listOf(Color(0xFFE6C754), PurpleAccent, OrangeAccent, Color(0xFFD96357), CyanAccent, EmeraldAccent, Color(0xFFB56EF5), Color(0xFF36C9B8))
private val DroneKeys   = listOf("C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B")

data class ChartFileItem(val name: String, val uri: Uri)

private fun scanPdfChartsInFolder(ctx: Context, treeUri: Uri): List<ChartFileItem> {
    val results = mutableListOf<ChartFileItem>()
    try {
        val docId = DocumentsContract.getTreeDocumentId(treeUri)
        val childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, docId)
        val projection = arrayOf(
            DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE
        )
        ctx.contentResolver.query(childrenUri, projection, null, null, null)?.use { cursor ->
            while (cursor.moveToNext()) {
                val id = cursor.getString(0) ?: continue
                val name = cursor.getString(1) ?: continue
                val mime = cursor.getString(2) ?: ""
                if (mime == "application/pdf" || name.endsWith(".pdf", ignoreCase = true)) {
                    val fileUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, id)
                    results.add(ChartFileItem(name.removeSuffix(".pdf").removeSuffix(".PDF"), fileUri))
                }
            }
        }
    } catch (_: Exception) {}
    return results.sortedBy { it.name.lowercase() }
}

private fun findBestChartForSong(songTitle: String, charts: List<ChartFileItem>): ChartFileItem? {
    if (songTitle.isBlank() || charts.isEmpty()) return null
    val normSong = songTitle.lowercase().replace(Regex("[^a-z0-9 ]"), " ").trim()
    val tokens = normSong.split(Regex("\\s+")).filter { it.length >= 2 }
    if (tokens.isEmpty()) return null

    var best: ChartFileItem? = null
    var bestScore = 0
    for (c in charts) {
        val normChart = c.name.lowercase().replace(Regex("[^a-z0-9 ]"), " ")
        var score = 0
        if (normChart.contains(normSong)) score += 10
        for (tk in tokens) {
            if (normChart.contains(tk)) score += 3
        }
        if (score > bestScore) {
            bestScore = score
            best = c
        }
    }
    return if (bestScore >= 3) best else null
}

class MainActivity : ComponentActivity() {
    private lateinit var conn: StageConnectionManager
    private val pageTurnEvents = MutableSharedFlow<Int>(extraBufferCapacity = 8)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // Never dim or sleep the Samsung Fold / Tab Ultra during a live set!
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        conn = StageConnectionManager(applicationContext)

        setContent {
            MaterialTheme(
                colorScheme = darkColorScheme(
                    primary = AmberTape,
                    background = BgDeepForest,
                    surface = CardBg,
                    onBackground = CreamText,
                    onSurface = CreamText
                )
            ) {
                Surface(modifier = Modifier.fillMaxSize(), color = BgDeepForest) {
                    TabLogicRemoteRoot(conn, pageTurnEvents)
                }
            }
        }
    }

    /** Bluetooth / USB Page-Turn Pedal support (AirTurn, PageFlip, Donner, keyboard arrows)! */
    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (event.action == KeyEvent.ACTION_DOWN) {
            when (event.keyCode) {
                KeyEvent.KEYCODE_PAGE_DOWN, KeyEvent.KEYCODE_DPAD_RIGHT, KeyEvent.KEYCODE_SPACE, KeyEvent.KEYCODE_ENTER -> {
                    pageTurnEvents.tryEmit(1)
                    return true
                }
                KeyEvent.KEYCODE_PAGE_UP, KeyEvent.KEYCODE_DPAD_LEFT -> {
                    pageTurnEvents.tryEmit(-1)
                    return true
                }
            }
        }
        return super.dispatchKeyEvent(event)
    }

    override fun onDestroy() {
        super.onDestroy()
        conn.release()
    }
}

@Composable
fun TabLogicRemoteRoot(conn: StageConnectionManager, pageTurnFlow: SharedFlow<Int>) {
    val ctx = LocalContext.current
    val stage by conn.state.collectAsState()
    val connected by conn.connected.collectAsState()
    val scanning by conn.scanning.collectAsState()
    val status by conn.statusText.collectAsState()
    val mode by conn.mode.collectAsState()
    val discovered by conn.discovered.collectAsState()
    val savedHttpUrl by conn.httpUrl.collectAsState()

    var showConnectSheet by remember { mutableStateOf(false) }
    val prefs = remember { ctx.getSharedPreferences("prosody_remote_prefs", Context.MODE_PRIVATE) }
    var showStartupMenu by remember { mutableStateOf(prefs.getBoolean("show_welcome_on_launch", true)) }
    var showWelcomeOnLaunchPref by remember { mutableStateOf(prefs.getBoolean("show_welcome_on_launch", true)) }
    // Dark Venue Stage Dimmer: 0 = 100% full bright, 1 = 60% dim, 2 = 30% stealth dark
    var dimLevel by remember { mutableIntStateOf(0) }
    // Stage Safety Lock: prevents accidental Panic or Song Prev/Next bumps mid-chorus!
    var stageLocked by remember { mutableStateOf(false) }
    // Tab Ultra 14.6" / Fold Split-Screen PDF Chord Chart Viewer + Auto-Linked Chart Folder!
    var showChartsSplit by remember { mutableStateOf(false) }
    var chartPdfUri by remember { mutableStateOf<Uri?>(null) }
    var chartNightMode by remember { mutableStateOf(true) }
    var chartFolderUri by remember {
        mutableStateOf(prefs.getString("chart_folder_uri", null)?.let { Uri.parse(it) })
    }
    var chartFolderFiles by remember { mutableStateOf<List<ChartFileItem>>(emptyList()) }
    var autoLinkCharts by remember { mutableStateOf(true) }

    LaunchedEffect(chartFolderUri) {
        val tree = chartFolderUri ?: return@LaunchedEffect
        chartFolderFiles = withContext(Dispatchers.IO) { scanPdfChartsInFolder(ctx, tree) }
        if (chartPdfUri == null && chartFolderFiles.isNotEmpty()) {
            chartPdfUri = findBestChartForSong(stage.songTitle, chartFolderFiles)?.uri ?: chartFolderFiles.first().uri
        }
    }

    // Automatically flip to the matching PDF Chord Chart when Prosody Stage changes Songs!
    LaunchedEffect(stage.songTitle, chartFolderFiles, autoLinkCharts) {
        if (autoLinkCharts && chartFolderFiles.isNotEmpty()) {
            val matched = findBestChartForSong(stage.songTitle, chartFolderFiles)
            if (matched != null) {
                chartPdfUri = matched.uri
            }
        }
    }

    val pdfPickerLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri ->
        if (uri != null) {
            try {
                ctx.contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION)
            } catch (_: Exception) {}
            chartPdfUri = uri
            showChartsSplit = true
        }
    }

    val folderPickerLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenDocumentTree()
    ) { treeUri ->
        if (treeUri != null) {
            try {
                ctx.contentResolver.takePersistableUriPermission(treeUri, Intent.FLAG_GRANT_READ_URI_PERMISSION)
            } catch (_: Exception) {}
            prefs.edit().putString("chart_folder_uri", treeUri.toString()).apply()
            chartFolderUri = treeUri
            showChartsSplit = true
        }
    }

    val requiredPerms = remember {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
        } else {
            arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)
        }
    }

    val permLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { grants ->
        if (grants.values.all { it }) {
            conn.startBleScanAndConnect()
        }
    }

    fun startBluetoothWithPermissions() {
        val allGranted = requiredPerms.all {
            ContextCompat.checkSelfPermission(ctx, it) == PackageManager.PERMISSION_GRANTED
        }
        if (allGranted) conn.startBleScanAndConnect()
        else permLauncher.launch(requiredPerms)
    }

    // Automatically request Bluetooth and scan on first open!
    LaunchedEffect(Unit) {
        val allGranted = requiredPerms.all {
            ContextCompat.checkSelfPermission(ctx, it) == PackageManager.PERMISSION_GRANTED
        }
        if (allGranted) conn.startBleScanAndConnect()
    }

    BoxWithConstraints(
        modifier = Modifier
            .fillMaxSize()
            .background(BgDeepForest)
            .windowInsetsPadding(WindowInsets.safeDrawing)
    ) {
        val isTabUltra = maxWidth >= 840.dp        // Samsung Galaxy Tab S12 Ultra (14.6" full stage desk)
        val isFoldUnfolded = maxWidth in 540.dp..839.dp // Samsung Galaxy Z Fold unfolded (hinge-aware dual pane)

        Column(modifier = Modifier.fillMaxSize()) {
            TopStageHeader(
                stage = stage,
                connected = connected,
                scanning = scanning,
                status = status,
                compact = !isTabUltra && !isFoldUnfolded,
                dimLevel = dimLevel,
                stageLocked = stageLocked,
                chartsActive = showChartsSplit,
                onCycleDim = { dimLevel = (dimLevel + 1) % 3 },
                onToggleLock = { stageLocked = !stageLocked },
                onToggleCharts = { showChartsSplit = !showChartsSplit },
                onOpenHub = { showStartupMenu = true },
                onCmd = { c, a, b -> conn.sendCommand(c, a, b) },
                onConnectionClick = { showConnectSheet = true }
            )

            when {
                // =============================================================
                // TAB ULTRA 14.6" / FOLD SPLIT-SCREEN: PDF CHORD CHARTS + LIVE STAGE!
                // =============================================================
                showChartsSplit && (isTabUltra || isFoldUnfolded) -> {
                    var rightDeckTab by remember { mutableIntStateOf(0) } // 0=Stage & Drone, 1=FX & Macros
                    Row(
                        modifier = Modifier
                            .fillMaxSize()
                            .padding(8.dp),
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        // LEFT 53%: Native PDF Chord Chart Viewer (Auto-linked to Open Heaven 26 - Charts + Pedal turn!)
                        PdfChordChartPane(
                            pdfUri = chartPdfUri,
                            folderCharts = chartFolderFiles,
                            autoLink = autoLinkCharts,
                            nightMode = chartNightMode,
                            pageTurnFlow = pageTurnFlow,
                            onSelectChart = { chartPdfUri = it },
                            onToggleAutoLink = { autoLinkCharts = !autoLinkCharts },
                            onToggleNight = { chartNightMode = !chartNightMode },
                            onPickPdf = { pdfPickerLauncher.launch(arrayOf("application/pdf")) },
                            onPickFolder = { folderPickerLauncher.launch(null) },
                            modifier = Modifier
                                .weight(0.53f)
                                .fillMaxHeight()
                        )

                        // RIGHT 47%: Full Live Stage Controls right beside your Chart!
                        Column(
                            modifier = Modifier
                                .weight(0.47f)
                                .fillMaxHeight()
                                .verticalScroll(rememberScrollState()),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            SceneBarCard(stage.sceneMode) { conn.sendCommand("scene", it.toString()) }
                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                StageTogglePill("STAGE + DRONE", rightDeckTab == 0, AmberTape, Modifier.weight(1f)) { rightDeckTab = 0 }
                                StageTogglePill("FX + MACROS", rightDeckTab == 1, PurpleAccent, Modifier.weight(1f)) { rightDeckTab = 1 }
                            }
                            if (rightDeckTab == 0) {
                                PresetsAndSectionsCard(stage, conn)
                                LayersMixerCard(stage, conn)
                                DronePadCard(stage, conn)
                            } else {
                                NordFxRackCard(stage, conn, columns = if (isTabUltra) 2 else 1)
                                MacrosCard(stage, conn, columns = if (isTabUltra) 4 else 2)
                            }
                        }
                    }
                }

                // =============================================================
                // SAMSUNG TAB ULTRA (14.6" FULL STAGE CONSOLE — ALL CONTROLS LIVE)
                // =============================================================
                isTabUltra -> {
                    Row(
                        modifier = Modifier
                            .fillMaxSize()
                            .padding(10.dp),
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        // LEFT 48%: Scenes, Setlist/Sections, 4 Layer On/Off + Volume Faders, Drone
                        Column(
                            modifier = Modifier
                                .weight(0.48f)
                                .fillMaxHeight()
                                .verticalScroll(rememberScrollState()),
                            verticalArrangement = Arrangement.spacedBy(10.dp)
                        ) {
                            SceneBarCard(stage.sceneMode) { conn.sendCommand("scene", it.toString()) }
                            PresetsAndSectionsCard(stage, conn)
                            LayersMixerCard(stage, conn)
                            DronePadCard(stage, conn)
                        }

                        // RIGHT 52%: 6 Nord/Plugin FX Modules + 8 Ableton Macros
                        Column(
                            modifier = Modifier
                                .weight(0.52f)
                                .fillMaxHeight()
                                .verticalScroll(rememberScrollState()),
                            verticalArrangement = Arrangement.spacedBy(10.dp)
                        ) {
                            NordFxRackCard(stage, conn, columns = 2)
                            MacrosCard(stage, conn, columns = 4)
                        }
                    }
                }

                // =============================================================
                // SAMSUNG FOLD UNFOLDED (HINGE-AWARE DUAL PANE — GREAT FOR FLEX MODE)
                // =============================================================
                isFoldUnfolded -> {
                    var leftTab by remember { mutableIntStateOf(0) } // 0=Mix & Drone, 1=Songs & Pads
                    Row(
                        modifier = Modifier
                            .fillMaxSize()
                            .padding(8.dp),
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        // Left Half (Left of Fold Hinge)
                        Column(
                            modifier = Modifier
                                .weight(0.49f)
                                .fillMaxHeight()
                                .verticalScroll(rememberScrollState()),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            SceneBarCard(stage.sceneMode) { conn.sendCommand("scene", it.toString()) }
                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                StageTogglePill("MIX & DRONE", leftTab == 0, AmberTape, Modifier.weight(1f)) { leftTab = 0 }
                                StageTogglePill("SONGS & PADS", leftTab == 1, CyanAccent, Modifier.weight(1f)) { leftTab = 1 }
                            }
                            if (leftTab == 0) {
                                LayersMixerCard(stage, conn)
                                DronePadCard(stage, conn)
                            } else {
                                PresetsAndSectionsCard(stage, conn)
                            }
                        }

                        // Right Half (Right of Fold Hinge — Dedicated Effects & Macros!)
                        Column(
                            modifier = Modifier
                                .weight(0.51f)
                                .fillMaxHeight()
                                .verticalScroll(rememberScrollState()),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            NordFxRackCard(stage, conn, columns = 2)
                            MacrosCard(stage, conn, columns = 2)
                        }
                    }
                }

                // =============================================================
                // SAMSUNG FOLD COVER SCREEN (COMPACT ONE-HANDED 4-TAB REMOTE)
                // =============================================================
                else -> {
                    var activeTab by remember { mutableIntStateOf(0) }
                    Column(modifier = Modifier.fillMaxSize()) {
                        Box(modifier = Modifier.padding(horizontal = 8.dp, vertical = 6.dp)) {
                            SceneBarCard(stage.sceneMode) { conn.sendCommand("scene", it.toString()) }
                        }
                        Column(
                            modifier = Modifier
                                .weight(1f)
                                .fillMaxWidth()
                                .verticalScroll(rememberScrollState())
                                .padding(horizontal = 8.dp),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            when (activeTab) {
                                0 -> {
                                    PresetsAndSectionsCard(stage, conn)
                                    DronePadCard(stage, conn)
                                }
                                1 -> LayersMixerCard(stage, conn)
                                2 -> NordFxRackCard(stage, conn, columns = 1)
                                else -> MacrosCard(stage, conn, columns = 2)
                            }
                            Spacer(Modifier.height(8.dp))
                        }
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .background(HeaderBg)
                                .border(1.dp, WalnutEdge)
                                .padding(6.dp),
                            horizontalArrangement = Arrangement.spacedBy(6.dp)
                        ) {
                            val tabs = listOf("STAGE", "MIX", "EFFECTS", "MACROS")
                            tabs.forEachIndexed { idx, label ->
                                StageTogglePill(label, activeTab == idx, AmberTape, Modifier.weight(1f)) { activeTab = idx }
                            }
                        }
                    }
                }
            }
        }

        // Pure visual Dark Venue Stage Dimmer overlay (does NOT intercept any touch gestures)
        if (dimLevel > 0) {
            val dimAlpha = if (dimLevel == 1) 0.42f else 0.70f
            Canvas(modifier = Modifier.fillMaxSize()) {
                drawRect(color = Color.Black.copy(alpha = dimAlpha))
            }
        }

        // Prosody Remote Opening Launch Menu (Samsung Tab S12 Ultra & Fold)
        if (showStartupMenu) {
            RemoteOpeningMenuOverlay(
                stage = stage,
                connected = connected,
                scanning = scanning,
                status = status,
                chartsCount = chartFolderFiles.size,
                showOnLaunch = showWelcomeOnLaunchPref,
                onToggleShowOnLaunch = { enabled ->
                    showWelcomeOnLaunchPref = enabled
                    prefs.edit().putBoolean("show_welcome_on_launch", enabled).apply()
                },
                onLaunchConsole = {
                    showChartsSplit = false
                    showStartupMenu = false
                },
                onLaunchChartsSplit = {
                    showChartsSplit = true
                    showStartupMenu = false
                },
                onConnectBle = { startBluetoothWithPermissions() },
                onPickChartFolder = {
                    showStartupMenu = false
                    folderPickerLauncher.launch(null)
                },
                onOpenConnectionSheet = { showConnectSheet = true },
                onDismiss = { showStartupMenu = false }
            )
        }
    }

    if (showConnectSheet) {
        ConnectionDialog(
            mode = mode,
            connected = connected,
            scanning = scanning,
            status = status,
            discovered = discovered,
            initialHttpUrl = savedHttpUrl,
            onScanBle = { startBluetoothWithPermissions() },
            onSelectBleDevice = { conn.connectToBleAddress(it.address) },
            onDisconnectBle = { conn.disconnectBle(true) },
            onConnectHttp = { conn.connectHttp(it) },
            onDismiss = { showConnectSheet = false }
        )
    }
}

@Composable
private fun TopStageHeader(
    stage: StageState,
    connected: Boolean,
    scanning: Boolean,
    status: String,
    compact: Boolean,
    dimLevel: Int,
    stageLocked: Boolean,
    chartsActive: Boolean,
    onCycleDim: () -> Unit,
    onToggleLock: () -> Unit,
    onToggleCharts: () -> Unit,
    onOpenHub: () -> Unit,
    onCmd: (String, String, String) -> Unit,
    onConnectionClick: () -> Unit
) {
    val haptic = LocalHapticFeedback.current
    val tapTimes = remember { mutableStateListOf<Long>() }
    fun handleTapTempo() {
        val now = System.currentTimeMillis()
        if (tapTimes.isNotEmpty() && now - tapTimes.last() > 2200L) tapTimes.clear()
        tapTimes.add(now)
        if (tapTimes.size > 5) tapTimes.removeAt(0)
        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
        if (tapTimes.size >= 2) {
            val diffs = (1 until tapTimes.size).map { tapTimes[it] - tapTimes[it - 1] }
            val avgMs = diffs.average()
            if (avgMs in 260.0..1500.0) {
                val bpm = (60000.0 / avgMs).toInt().coerceIn(40, 220)
                onCmd("bpm", bpm.toString(), "")
            }
        }
    }

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .background(Brush.verticalGradient(listOf(HeaderBg, CardDark)))
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 10.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            // PLAY / STOP
            StageActionButton(
                text = if (stage.playing) "STOP" else "PLAY",
                bg = if (stage.playing) AmberTape.copy(alpha = 0.85f) else PlayGreen,
                fg = if (stage.playing) Color.Black else Color.White,
                onClick = {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onCmd("play", "", "")
                }
            )

            if (!compact) {
                StageActionButton("<", CardBg, if (stageLocked) MutedCream.copy(alpha = 0.35f) else CreamText) {
                    if (!stageLocked) {
                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        onCmd("prev", "", "")
                    }
                }
                StageActionButton(">", CardBg, if (stageLocked) MutedCream.copy(alpha = 0.35f) else CreamText) {
                    if (!stageLocked) {
                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        onCmd("next", "", "")
                    }
                }
            }

            // OLED Song / BPM / Key / Live Chord Display
            Row(
                modifier = Modifier
                    .weight(1f)
                    .clip(RoundedCornerShape(8.dp))
                    .background(Color(0xFF14110C))
                    .border(1.dp, WalnutBright.copy(alpha = 0.7f), RoundedCornerShape(8.dp))
                    .padding(horizontal = 10.dp, vertical = 5.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = stage.songTitle,
                        color = LcdText,
                        fontWeight = FontWeight.Bold,
                        fontSize = if (compact) 13.sp else 15.sp,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                    Text(
                        text = "${stage.bpm} BPM  |  ${stage.songKey}",
                        color = AmberTape,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 11.sp,
                        maxLines = 1
                    )
                }
                if (stage.liveChord.isNotEmpty()) {
                    Box(
                        modifier = Modifier
                            .clip(RoundedCornerShape(6.dp))
                            .background(AmberTape.copy(alpha = 0.22f))
                            .border(1.dp, AmberTape.copy(alpha = 0.7f), RoundedCornerShape(6.dp))
                            .padding(horizontal = 8.dp, vertical = 3.dp)
                    ) {
                        Text(
                            text = stage.liveChord,
                            color = LcdText,
                            fontFamily = FontFamily.Monospace,
                            fontWeight = FontWeight.ExtraBold,
                            fontSize = 13.sp
                        )
                    }
                }
            }

            if (!compact) {
                StageActionButton("HUB", CardDark, AmberTape) { onOpenHub() }
                StageTogglePill("CHARTS", chartsActive, CyanAccent) {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    onToggleCharts()
                }
                StageActionButton("TAP", Color(0xFF24342D), LcdText) { handleTapTempo() }
                StageTogglePill("CLICK", stage.clickOn, EmeraldAccent) {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    onCmd("click", "", "")
                }
                StageTogglePill(
                    text = when (dimLevel) { 1 -> "DIM 60%"; 2 -> "DIM 30%"; else -> "DIM" },
                    active = dimLevel > 0,
                    accent = PurpleAccent
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    onCycleDim()
                }
                StageTogglePill(if (stageLocked) "LOCKED" else "LOCK", stageLocked, AmberTape) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onToggleLock()
                }
            } else {
                StageTogglePill(
                    text = when (dimLevel) { 1 -> "60%"; 2 -> "30%"; else -> "DIM" },
                    active = dimLevel > 0,
                    accent = PurpleAccent
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    onCycleDim()
                }
            }

            // Bluetooth / Connection Pill
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(8.dp))
                    .background(if (connected) Color(0xFF1B4B5C) else CardBg)
                    .border(1.dp, if (connected) CyanAccent else WalnutBright, RoundedCornerShape(8.dp))
                    .clickable { onConnectionClick() }
                    .padding(horizontal = 10.dp, vertical = 8.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                Box(
                    modifier = Modifier
                        .size(8.dp)
                        .clip(CircleShape)
                        .background(if (connected) Color(0xFF4CFF9B) else if (scanning) AmberTape else NordRed)
                )
                Text(
                    text = if (compact) (if (connected) "BLE" else "LINK") else (if (connected) "BT LIVE" else status.take(14)),
                    color = CreamText,
                    fontWeight = FontWeight.Bold,
                    fontSize = 11.sp
                )
            }

            StageActionButton("PANIC", if (stageLocked) CardDark else NordRed, if (stageLocked) MutedCream else Color.White) {
                if (!stageLocked) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onCmd("panic", "", "")
                }
            }
        }
        // Signature Amber Tape Thread
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(2.dp)
                .background(Brush.horizontalGradient(listOf(WalnutEdge, AmberTape, WalnutEdge)))
        )
    }
}

@Composable
private fun SceneBarCard(activeScene: Int, onSelect: (Int) -> Unit) {
    val haptic = LocalHapticFeedback.current
    ConsoleCard(title = "NORD LAYER SCENES") {
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            SceneButton("SCENE A", activeScene == 0, Color(0xFF275D73), CyanAccent, Modifier.weight(1f)) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress); onSelect(0)
            }
            SceneButton("BOTH  A + B", activeScene == 2, Color(0xFF8C6223), AmberTape, Modifier.weight(1.15f)) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress); onSelect(2)
            }
            SceneButton("SCENE B", activeScene == 1, Color(0xFF8F2D26), Color(0xFFFF7A70), Modifier.weight(1f)) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress); onSelect(1)
            }
        }
    }
}

@Composable
private fun SceneButton(label: String, active: Boolean, activeBg: Color, borderCol: Color, modifier: Modifier, onClick: () -> Unit) {
    Box(
        modifier = modifier
            .height(46.dp)
            .clip(RoundedCornerShape(8.dp))
            .background(if (active) activeBg else CardDark)
            .border(if (active) 2.dp else 1.dp, if (active) borderCol else WalnutEdge, RoundedCornerShape(8.dp))
            .clickable { onClick() },
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = label,
            color = if (active) Color.White else MutedCream,
            fontWeight = FontWeight.ExtraBold,
            fontSize = 13.sp,
            letterSpacing = 0.5.sp
        )
    }
}

@Composable
private fun PresetsAndSectionsCard(stage: StageState, conn: StageConnectionManager) {
    val haptic = LocalHapticFeedback.current
    ConsoleCard(title = "SETLIST SONGS, PATCHES  &  SECTIONS") {
        // Songs strip
        LazyRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            itemsIndexed(stage.songs) { idx, name ->
                val sel = idx == stage.songIdx
                Box(
                    modifier = Modifier
                        .clip(RoundedCornerShape(7.dp))
                        .background(if (sel) HeaderBg else CardDark)
                        .border(if (sel) 1.5.dp else 1.dp, if (sel) AmberTape else WalnutEdge, RoundedCornerShape(7.dp))
                        .clickable {
                            haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                            conn.sendCommand("song", idx.toString())
                        }
                        .padding(horizontal = 12.dp, vertical = 9.dp)
                ) {
                    Text(
                        text = "${idx + 1}. $name",
                        color = if (sel) LcdText else CreamText,
                        fontWeight = FontWeight.Bold,
                        fontSize = 12.sp
                    )
                }
            }
        }
        // Song Patches strip + 1-Tap Prev/Next Patch Step (synced with Mac Up/Down Setlist stepping!)
        if (stage.patches.isNotEmpty()) {
            Spacer(Modifier.height(7.dp))
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                StageActionButton("▲ PREV", CardDark, CyanAccent) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    conn.sendCommand("stepPatch", "-1")
                }
                LazyRow(
                    horizontalArrangement = Arrangement.spacedBy(6.dp),
                    modifier = Modifier.weight(1f)
                ) {
                    itemsIndexed(stage.patches) { idx, pName ->
                        val sel = idx == stage.patchIdx
                        Box(
                            modifier = Modifier
                                .clip(RoundedCornerShape(7.dp))
                                .background(if (sel) Color(0xFF244D60) else CardDark)
                                .border(if (sel) 1.5.dp else 1.dp, if (sel) CyanAccent else WalnutEdge, RoundedCornerShape(7.dp))
                                .clickable {
                                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                    conn.sendCommand("patch", idx.toString())
                                }
                                .padding(horizontal = 11.dp, vertical = 8.dp)
                        ) {
                            Text(
                                text = pName,
                                color = if (sel) Color.White else CreamText,
                                fontWeight = FontWeight.ExtraBold,
                                fontSize = 11.sp
                            )
                        }
                    }
                }
                StageActionButton("NEXT ▼", Color(0xFF1C4659), Color.White) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    conn.sendCommand("stepPatch", "1")
                }
            }
        }
        Spacer(Modifier.height(8.dp))
        // Quantized Section Jump Pads
        val padColors = listOf(CyanAccent, EmeraldAccent, OrangeAccent, PurpleAccent, GoldAccent, Color(0xFFE05D7E))
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            stage.sections.take(6).forEachIndexed { idx, name ->
                val act = idx == stage.activeSec
                val col = padColors[idx % padColors.size]
                Box(
                    modifier = Modifier
                        .weight(1f)
                        .height(48.dp)
                        .clip(RoundedCornerShape(7.dp))
                        .background(if (act) col.copy(alpha = 0.35f) else CardDark)
                        .border(if (act) 2.dp else 1.dp, if (act) col else WalnutEdge, RoundedCornerShape(7.dp))
                        .clickable {
                            haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                            conn.sendCommand("sec", idx.toString())
                        },
                    contentAlignment = Alignment.Center
                ) {
                    Text(
                        text = name.uppercase(),
                        color = if (act) Color.White else CreamText,
                        fontWeight = FontWeight.Bold,
                        fontSize = 11.sp,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }
            }
        }
    }
}

@Composable
private fun FatStageFader(
    value: Float,
    accent: Color,
    enabled: Boolean = true,
    height: Dp = 32.dp,
    showUnityTick: Boolean = false,
    onChange: (Float) -> Unit,
    onChangeFinished: (Float) -> Unit = {}
) {
    val haptic = LocalHapticFeedback.current
    var latestVal by remember { mutableFloatStateOf(value) }
    var lastDetent by remember { mutableStateOf(false) }
    LaunchedEffect(value) { latestVal = value }

    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(height)
            .clip(RoundedCornerShape(7.dp))
            .background(BgDeepForest)
            .border(1.dp, if (enabled) accent.copy(alpha = 0.45f) else WalnutEdge, RoundedCornerShape(7.dp))
            .pointerInput(enabled) {
                detectTapGestures { offset ->
                    val norm = (offset.x / size.width.coerceAtLeast(1)).coerceIn(0f, 1f)
                    latestVal = norm
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    onChange(norm)
                    onChangeFinished(norm)
                }
            }
            .pointerInput(enabled) {
                detectHorizontalDragGestures(
                    onDragEnd = { onChangeFinished(latestVal) },
                    onDragCancel = { onChangeFinished(latestVal) },
                    onHorizontalDrag = { change, _ ->
                        change.consume()
                        val norm = (change.position.x / size.width.coerceAtLeast(1)).coerceIn(0f, 1f)
                        val nearUnity = showUnityTick && kotlin.math.abs(norm - 0.909f) < 0.025f
                        if (nearUnity && !lastDetent) {
                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        }
                        lastDetent = nearUnity
                        latestVal = norm
                        onChange(norm)
                    }
                )
            }
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            val w = size.width
            val h = size.height
            val fillW = (w * value.coerceIn(0f, 1f)).coerceAtLeast(0f)
            val fillCol = if (enabled) accent else MutedCream.copy(alpha = 0.35f)

            // Glowing fill gradient bar
            if (fillW > 2f) {
                drawRoundRect(
                    brush = Brush.horizontalGradient(
                        listOf(fillCol.copy(alpha = 0.35f), fillCol.copy(alpha = 0.85f)),
                        startX = 0f,
                        endX = fillW
                    ),
                    size = Size(fillW, h),
                    cornerRadius = CornerRadius(12f, 12f)
                )
            }

            // Optional 0 dB unity reference tick (at ~90.9% for -60..+6 dB range)
            if (showUnityTick) {
                val ux = w * 0.909f
                drawLine(
                    color = CreamText.copy(alpha = 0.45f),
                    start = Offset(ux, 4f),
                    end = Offset(ux, h - 4f),
                    strokeWidth = 2f
                )
            }

            // Tactile metallic thumb indicator line
            val thumbX = fillW.coerceIn(6f, (w - 6f).coerceAtLeast(6f))
            drawRoundRect(
                color = if (enabled) Color.White else MutedCream,
                topLeft = Offset(thumbX - 3f, 3f),
                size = Size(6f, h - 6f),
                cornerRadius = CornerRadius(4f, 4f)
            )
        }
    }
}

@Composable
private fun LayersMixerCard(stage: StageState, conn: StageConnectionManager) {
    val haptic = LocalHapticFeedback.current
    ConsoleCard(title = "KEYS STACK LAYERS  (ON / MUTE & FAT FADERS)") {
        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            for (i in 0..3) {
                val on = stage.layerOn.getOrElse(i) { false }
                val vol = stage.layerVols.getOrElse(i) { 85 }
                val accent = LayerColors[i]
                val db = (-60.0 + (vol / 100.0) * 66.0)
                val dbLabel = if (vol <= 1) "-inf" else String.format("%+.1fdB", db)

                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(8.dp))
                        .background(if (on) HeaderBg else CardDark)
                        .border(1.dp, if (on) accent.copy(alpha = 0.7f) else WalnutEdge, RoundedCornerShape(8.dp))
                        .padding(horizontal = 8.dp, vertical = 7.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(9.dp)
                ) {
                    // ON / M (Mute) Toggle Button matching Prosody Stage desktop!
                    Box(
                        modifier = Modifier
                            .width(50.dp)
                            .height(44.dp)
                            .clip(RoundedCornerShape(7.dp))
                            .background(if (on) accent.copy(alpha = 0.90f) else Color(0xFF4A201E))
                            .border(1.5.dp, if (on) Color.White.copy(alpha = 0.55f) else NordRed, RoundedCornerShape(7.dp))
                            .clickable {
                                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                conn.sendCommand("layer", i.toString())
                            },
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = if (on) "ON" else "M",
                            color = if (on) Color.Black else Color(0xFFFFB2AC),
                            fontWeight = FontWeight.ExtraBold,
                            fontSize = 14.sp
                        )
                    }

                    Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween
                        ) {
                            Text(
                                text = stage.layerNames.getOrElse(i) { "Layer ${i + 1}" },
                                color = if (on) CreamText else MutedCream,
                                fontWeight = FontWeight.Bold,
                                fontSize = 12.sp
                            )
                            Text(
                                text = dbLabel,
                                color = if (on) accent else MutedCream,
                                fontFamily = FontFamily.Monospace,
                                fontWeight = FontWeight.Bold,
                                fontSize = 11.sp
                            )
                        }
                        FatStageFader(
                            value = vol / 100f,
                            accent = accent,
                            enabled = on,
                            height = 32.dp,
                            showUnityTick = true,
                            onChange = { f ->
                                val pct = (f * 100f).toInt().coerceIn(0, 100)
                                conn.sendCommand("lvol", i.toString(), pct.toString(), throttleKey = "lvol_$i")
                            },
                            onChangeFinished = { f ->
                                val pct = (f * 100f).toInt().coerceIn(0, 100)
                                conn.sendCommand("lvol", i.toString(), pct.toString(), forceSend = true)
                            }
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun NordFxRackCard(stage: StageState, conn: StageConnectionManager, columns: Int) {
    // Knob index mapping matching LivePerformanceComponent.h fxval[0..13] (includes H-Delay LoPass & Valhalla HighCut!)
    val knobSpecs = listOf(
        listOf(0 to "RATE", 1 to "DEPTH"),                       // 0: Modulation
        listOf(2 to "DRIVE", 3 to "TONE"),                       // 1: Amp / Drive
        listOf(4 to "LOW", 5 to "MID", 6 to "HIGH"),             // 2: Stage EQ
        listOf(7 to "FDBK", 12 to "LOPASS", 8 to "MIX"),         // 3: Delay (Waves H-Delay LoPass)
        listOf(9 to "DECAY", 13 to "HIGHCUT", 10 to "MIX"),      // 4: Reverb (Valhalla HighCut)
        listOf(11 to "COMP")                                     // 5: Compressor
    )

    ConsoleCard(title = "NORD FX RACK  (BUILT-IN + MY PLUGINS)", topAccent = NordRed) {
        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            val rows = (0 until 6).chunked(columns)
            rows.forEach { rowIndices ->
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    rowIndices.forEach { m ->
                        val on = stage.fxOn.getOrElse(m) { false }
                        val accent = FxColors[m]
                        val activePreset = stage.fxNames.getOrElse(m) { FxTitles[m] }

                        Column(
                            modifier = Modifier
                                .weight(1f)
                                .clip(RoundedCornerShape(8.dp))
                                .background(if (on) HeaderBg else CardDark)
                                .border(1.dp, if (on) accent.copy(alpha = 0.7f) else WalnutEdge, RoundedCornerShape(8.dp))
                                .padding(8.dp),
                            verticalArrangement = Arrangement.spacedBy(5.dp)
                        ) {
                            // Module Header + ON/OFF Power Switch
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.SpaceBetween
                            ) {
                                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                                    Box(
                                        modifier = Modifier
                                            .size(7.dp)
                                            .clip(CircleShape)
                                            .background(if (on) accent else MutedCream.copy(alpha = 0.25f))
                                    )
                                    Text(
                                        text = FxTitles[m],
                                        color = if (on) CreamText else MutedCream,
                                        fontWeight = FontWeight.ExtraBold,
                                        fontSize = 11.sp
                                    )
                                }
                                Box(
                                    modifier = Modifier
                                        .clip(RoundedCornerShape(5.dp))
                                        .background(if (on) accent else BgDeepForest)
                                        .border(1.dp, if (on) Color.White.copy(alpha = 0.4f) else WalnutEdge, RoundedCornerShape(5.dp))
                                        .clickable { conn.sendCommand("fxon", m.toString()) }
                                        .padding(horizontal = 10.dp, vertical = 4.dp)
                                ) {
                                    Text(
                                        text = if (on) "ON" else "OFF",
                                        color = if (on) Color.Black else MutedCream,
                                        fontWeight = FontWeight.ExtraBold,
                                        fontSize = 10.sp
                                    )
                                }
                            }

                            // Preset / Plugin Selector (< Active Plugin/Mode >)
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(6.dp))
                                    .background(BgDeepForest)
                                    .border(1.dp, WalnutEdge, RoundedCornerShape(6.dp)),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Box(
                                    modifier = Modifier
                                        .clickable { conn.sendCommand("fxprev", m.toString()) }
                                        .padding(horizontal = 10.dp, vertical = 6.dp)
                                ) { Text("<", color = AmberTape, fontWeight = FontWeight.Bold, fontSize = 13.sp) }

                                Text(
                                    text = activePreset,
                                    color = if (on) LcdText else MutedCream,
                                    fontWeight = FontWeight.SemiBold,
                                    fontSize = 11.sp,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                    modifier = Modifier.weight(1f)
                                )

                                Box(
                                    modifier = Modifier
                                        .clickable { conn.sendCommand("fxnext", m.toString()) }
                                        .padding(horizontal = 10.dp, vertical = 6.dp)
                                ) { Text(">", color = AmberTape, fontWeight = FontWeight.Bold, fontSize = 13.sp) }
                            }

                            // Parameter Sliders for this FX Module
                            knobSpecs[m].forEach { (knobIdx, label) ->
                                val pct = stage.fxVals.getOrElse(knobIdx) { 50 }
                                Row(
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.spacedBy(6.dp)
                                ) {
                                    Text(
                                        text = label,
                                        color = MutedCream,
                                        fontFamily = FontFamily.Monospace,
                                        fontSize = 10.sp,
                                        modifier = Modifier.width(38.dp)
                                    )
                                    Slider(
                                        value = pct / 100f,
                                        onValueChange = { f ->
                                            val p = (f * 100f).toInt().coerceIn(0, 100)
                                            conn.sendCommand("fxval", knobIdx.toString(), p.toString(), throttleKey = "fx_$knobIdx")
                                        },
                                        onValueChangeFinished = {
                                            val p = stage.fxVals.getOrElse(knobIdx) { 50 }
                                            conn.sendCommand("fxval", knobIdx.toString(), p.toString(), forceSend = true)
                                        },
                                        colors = SliderDefaults.colors(
                                            thumbColor = if (on) accent else MutedCream,
                                            activeTrackColor = if (on) accent else WalnutEdge,
                                            inactiveTrackColor = BgDeepForest
                                        ),
                                        modifier = Modifier
                                            .weight(1f)
                                            .height(26.dp)
                                    )
                                    Text(
                                        text = "$pct%",
                                        color = if (on) accent else MutedCream,
                                        fontFamily = FontFamily.Monospace,
                                        fontSize = 10.sp,
                                        modifier = Modifier.width(30.dp)
                                    )
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun MacrosCard(stage: StageState, conn: StageConnectionManager, columns: Int) {
    ConsoleCard(title = "8 LIVE PERFORMANCE MACROS") {
        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            val rows = (0 until 8).chunked(columns)
            rows.forEach { rowIndices ->
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    rowIndices.forEach { i ->
                        val pct = stage.macros.getOrElse(i) { 50 }
                        val col = MacroColors[i]
                        Column(
                            modifier = Modifier
                                .weight(1f)
                                .clip(RoundedCornerShape(7.dp))
                                .background(CardDark)
                                .border(1.dp, WalnutEdge, RoundedCornerShape(7.dp))
                                .padding(horizontal = 8.dp, vertical = 6.dp),
                            verticalArrangement = Arrangement.spacedBy(4.dp)
                        ) {
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.SpaceBetween
                            ) {
                                Text(MacroNames[i], color = CreamText, fontWeight = FontWeight.Bold, fontSize = 10.sp)
                                Text("$pct%", color = col, fontFamily = FontFamily.Monospace, fontSize = 10.sp)
                            }
                            FatStageFader(
                                value = pct / 100f,
                                accent = col,
                                enabled = true,
                                height = 28.dp,
                                onChange = { f ->
                                    val p = (f * 100f).toInt().coerceIn(0, 100)
                                    conn.sendCommand("macro", i.toString(), p.toString(), throttleKey = "mac_$i")
                                },
                                onChangeFinished = { f ->
                                    val p = (f * 100f).toInt().coerceIn(0, 100)
                                    conn.sendCommand("macro", i.toString(), p.toString(), forceSend = true)
                                }
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun DronePadCard(stage: StageState, conn: StageConnectionManager) {
    val haptic = LocalHapticFeedback.current
    ConsoleCard(
        title = "TONIC DRONE  (FADE + FILTER + VOL)",
        headerExtra = {
            StageTogglePill(if (stage.droneOn) "DRONE ON" else "DRONE OFF", stage.droneOn, CyanAccent) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                conn.sendCommand("droneToggle")
            }
        }
    ) {
        Column(verticalArrangement = Arrangement.spacedBy(7.dp)) {
            // 3 Clean Quick Drone Sounds (Warm | Ambient | Shimmer) synced with Stage PADS-Free-Samples!
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                listOf("WARM", "AMBIENT", "SHIMMER").forEachIndexed { qi, lbl ->
                    StageTogglePill(lbl, stage.droneQuick == qi, AmberTape, Modifier.weight(1f)) {
                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        conn.sendCommand("droneQuick", qi.toString())
                    }
                }
            }

            // Separate Drone Fade-In & Fade-Out quick steppers synced over Bluetooth!
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                val fadeInSteps = listOf(5, 15, 30, 50, 80, 120)
                val fadeOutSteps = listOf(5, 15, 30, 50, 80, 120, 160)
                val inLabel = String.format("IN %.1fs", stage.droneFadeIn / 10f)
                val outLabel = String.format("OUT %.1fs", stage.droneFadeOut / 10f)
                StageTogglePill(inLabel, true, Color(0xFF2B6073), Modifier.weight(1f)) {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    val next = fadeInSteps.firstOrNull { it > stage.droneFadeIn } ?: fadeInSteps.first()
                    conn.sendCommand("droneFadeIn", next.toString())
                }
                StageTogglePill(outLabel, true, Color(0xFF5A457A), Modifier.weight(1f)) {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    val next = fadeOutSteps.firstOrNull { it > stage.droneFadeOut } ?: fadeOutSteps.first()
                    conn.sendCommand("droneFadeOut", next.toString())
                }
            }

            // Fat FILTER & VOL Faders right over Bluetooth!
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                        Text("FILTER", color = MutedCream, fontWeight = FontWeight.Bold, fontSize = 10.sp)
                        Text("${stage.droneFilter}%", color = CyanAccent, fontFamily = FontFamily.Monospace, fontSize = 10.sp)
                    }
                    FatStageFader(
                        value = stage.droneFilter / 100f,
                        accent = CyanAccent,
                        enabled = stage.droneOn,
                        height = 26.dp,
                        onChange = { f ->
                            val p = (f * 100f).toInt().coerceIn(0, 100)
                            conn.sendCommand("droneFilter", p.toString(), throttleKey = "df")
                        },
                        onChangeFinished = { f ->
                            val p = (f * 100f).toInt().coerceIn(0, 100)
                            conn.sendCommand("droneFilter", p.toString(), forceSend = true)
                        }
                    )
                }
                Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                        Text("VOLUME", color = MutedCream, fontWeight = FontWeight.Bold, fontSize = 10.sp)
                        Text("${stage.droneVol}%", color = EmeraldAccent, fontFamily = FontFamily.Monospace, fontSize = 10.sp)
                    }
                    FatStageFader(
                        value = stage.droneVol / 100f,
                        accent = EmeraldAccent,
                        enabled = stage.droneOn,
                        height = 26.dp,
                        onChange = { f ->
                            val p = (f * 100f).toInt().coerceIn(0, 100)
                            conn.sendCommand("droneVol", p.toString(), throttleKey = "dv")
                        },
                        onChangeFinished = { f ->
                            val p = (f * 100f).toInt().coerceIn(0, 100)
                            conn.sendCommand("droneVol", p.toString(), forceSend = true)
                        }
                    )
                }
            }

            // 12-Key Grid (C..B)
            DroneKeys.chunked(6).forEachIndexed { rowIdx, keys ->
                Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    keys.forEachIndexed { colIdx, k ->
                        val ki = rowIdx * 6 + colIdx
                        val active = stage.droneOn && stage.droneKey == ki
                        val selected = stage.droneKey == ki
                        Box(
                            modifier = Modifier
                                .weight(1f)
                                .height(38.dp)
                                .clip(RoundedCornerShape(6.dp))
                                .background(if (active) Color(0xFF2C7C96) else if (selected) HeaderBg else CardDark)
                                .border(1.dp, if (active) CyanAccent else WalnutEdge, RoundedCornerShape(6.dp))
                                .clickable {
                                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                    conn.sendCommand("droneKey", ki.toString())
                                },
                            contentAlignment = Alignment.Center
                        ) {
                            Text(k, color = if (active) Color.White else CreamText, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun PdfChordChartPane(
    pdfUri: Uri?,
    folderCharts: List<ChartFileItem>,
    autoLink: Boolean,
    nightMode: Boolean,
    pageTurnFlow: SharedFlow<Int>,
    onSelectChart: (Uri) -> Unit,
    onToggleAutoLink: () -> Unit,
    onToggleNight: () -> Unit,
    onPickPdf: () -> Unit,
    onPickFolder: () -> Unit,
    modifier: Modifier = Modifier
) {
    val ctx = LocalContext.current
    val haptic = LocalHapticFeedback.current
    var pageIndex by remember(pdfUri) { mutableIntStateOf(0) }
    var pageCount by remember(pdfUri) { mutableIntStateOf(0) }
    var renderedBitmap by remember { mutableStateOf<Bitmap?>(null) }

    // Listen for Bluetooth / Hardware Page-Turn Pedal events!
    LaunchedEffect(pageTurnFlow, pageCount) {
        pageTurnFlow.collect { delta ->
            if (pageCount > 1) {
                pageIndex = (pageIndex + delta).coerceIn(0, pageCount - 1)
            }
        }
    }

    LaunchedEffect(pdfUri, pageIndex, nightMode) {
        if (pdfUri == null) {
            renderedBitmap = null
            pageCount = 0
            return@LaunchedEffect
        }
        val result = withContext(Dispatchers.IO) {
            try {
                ctx.contentResolver.openFileDescriptor(pdfUri, "r")?.use { pfd ->
                    PdfRenderer(pfd).use { renderer ->
                        val count = renderer.pageCount
                        if (count <= 0) return@withContext Pair(0, null as Bitmap?)
                        val idx = pageIndex.coerceIn(0, count - 1)
                        renderer.openPage(idx).use { page ->
                            val scale = 2.1f
                            val w = (page.width * scale).toInt().coerceIn(400, 1800)
                            val h = (page.height * scale).toInt().coerceIn(400, 2400)
                            val bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
                            val c = android.graphics.Canvas(bmp)
                            c.drawColor(android.graphics.Color.WHITE)
                            page.render(bmp, null, null, PdfRenderer.Page.RENDER_MODE_FOR_DISPLAY)

                            if (nightMode) {
                                // Invert to calm dark-slate stage background with warm cream chords!
                                val nightBmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
                                val nc = android.graphics.Canvas(nightBmp)
                                val paint = Paint()
                                val invert = ColorMatrix(
                                    floatArrayOf(
                                        -0.88f, 0f, 0f, 0f, 236f,
                                        0f, -0.88f, 0f, 0f, 232f,
                                        0f, 0f, -0.84f, 0f, 218f,
                                        0f, 0f, 0f, 1f, 0f
                                    )
                                )
                                paint.colorFilter = ColorMatrixColorFilter(invert)
                                nc.drawBitmap(bmp, 0f, 0f, paint)
                                bmp.recycle()
                                Pair(count, nightBmp)
                            } else {
                                Pair(count, bmp)
                            }
                        }
                    }
                }
            } catch (_: Exception) {
                Pair(0, null)
            }
        }
        if (result != null) {
            pageCount = result.first
            renderedBitmap = result.second
        }
    }

    Column(
        modifier = modifier
            .clip(RoundedCornerShape(10.dp))
            .background(CardBg)
            .border(1.dp, WalnutBright, RoundedCornerShape(10.dp))
    ) {
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(3.dp)
                .background(CyanAccent)
        )
        // Chart Toolbar: Load PDF, Night Invert, Prev/Next Page!
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .background(HeaderBg)
                .padding(horizontal = 10.dp, vertical = 7.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Text(
                text = "CHORD CHART",
                color = LcdText,
                fontWeight = FontWeight.ExtraBold,
                fontSize = 11.sp,
                letterSpacing = 0.7.sp
            )
            StageActionButton("FOLDER", Color(0xFF2D5E49), Color.White) { onPickFolder() }
            StageActionButton("PDF", Color(0xFF244D60), Color.White) { onPickPdf() }
            StageTogglePill(if (autoLink) "AUTO" else "MANUAL", autoLink, AmberTape) { onToggleAutoLink() }
            StageTogglePill(if (nightMode) "NIGHT" else "PAPER", nightMode, PurpleAccent) { onToggleNight() }
            Spacer(Modifier.weight(1f))
            if (pageCount > 1) {
                StageActionButton("◀", CardDark, CreamText) {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    if (pageIndex > 0) pageIndex--
                }
                Text(
                    text = "${pageIndex + 1} / $pageCount",
                    color = AmberTape,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    fontSize = 11.sp
                )
                StageActionButton("▶", CardDark, CreamText) {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    if (pageIndex < pageCount - 1) pageIndex++
                }
            }
        }

        // Auto-Scanned PDF Chart Library Strip (tap any chart in your linked folder in 1 tap!)
        if (folderCharts.isNotEmpty()) {
            LazyRow(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(CardDark)
                    .padding(horizontal = 8.dp, vertical = 5.dp),
                horizontalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                itemsIndexed(folderCharts) { _, item ->
                    val active = (item.uri == pdfUri)
                    Box(
                        modifier = Modifier
                            .clip(RoundedCornerShape(6.dp))
                            .background(if (active) Color(0xFF244D60) else BgDeepForest)
                            .border(1.dp, if (active) CyanAccent else WalnutEdge, RoundedCornerShape(6.dp))
                            .clickable {
                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                onSelectChart(item.uri)
                            }
                            .padding(horizontal = 10.dp, vertical = 5.dp)
                    ) {
                        Text(
                            text = item.name,
                            color = if (active) Color.White else MutedCream,
                            fontWeight = if (active) FontWeight.Bold else FontWeight.Normal,
                            fontSize = 11.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                }
            }
        }

        // Rendered PDF Page with tap-left / tap-right quick page turns!
        Box(
            modifier = Modifier
                .weight(1f)
                .fillMaxWidth()
                .background(if (nightMode) Color(0xFF141816) else Color(0xFFF3F1EA))
                .pointerInput(pageCount, pageIndex) {
                    detectTapGestures { offset ->
                        if (pageCount > 1) {
                            if (offset.x < size.width * 0.30f && pageIndex > 0) {
                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                pageIndex--
                            } else if (offset.x > size.width * 0.70f && pageIndex < pageCount - 1) {
                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                pageIndex++
                            }
                        }
                    }
                },
            contentAlignment = Alignment.Center
        ) {
            val bmp = renderedBitmap
            if (bmp != null) {
                Image(
                    bitmap = bmp.asImageBitmap(),
                    contentDescription = "PDF Chord Chart Page",
                    contentScale = ContentScale.Fit,
                    modifier = Modifier
                        .fillMaxSize()
                        .padding(6.dp)
                )
            } else {
                Column(
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(10.dp),
                    modifier = Modifier.padding(24.dp)
                ) {
                    Text(
                        text = "Split-Screen Music Stand",
                        color = LcdText,
                        fontWeight = FontWeight.Bold,
                        fontSize = 18.sp
                    )
                    Text(
                        text = "Load any PDF chord chart from your Samsung Tab Ultra (e.g. Open Heaven 26 - Charts) to read charts side-by-side with live Scenes, Drone, and Layer Faders.",
                        color = MutedCream,
                        fontSize = 13.sp
                    )
                    StageActionButton("LOAD PDF CHORD CHART", AmberTape, Color.Black) { onPickPdf() }
                }
            }
        }
    }
}

@Composable
private fun RemoteOpeningMenuOverlay(
    stage: StageState,
    connected: Boolean,
    scanning: Boolean,
    status: String,
    chartsCount: Int,
    showOnLaunch: Boolean,
    onToggleShowOnLaunch: (Boolean) -> Unit,
    onLaunchConsole: () -> Unit,
    onLaunchChartsSplit: () -> Unit,
    onConnectBle: () -> Unit,
    onPickChartFolder: () -> Unit,
    onOpenConnectionSheet: () -> Unit,
    onDismiss: () -> Unit
) {
    val haptic = LocalHapticFeedback.current
    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Color(0xE80A0F0D))
            .clickable(enabled = false) {}
            .padding(18.dp),
        contentAlignment = Alignment.Center
    ) {
        Column(
            modifier = Modifier
                .widthIn(max = 760.dp)
                .fillMaxWidth()
                .clip(RoundedCornerShape(16.dp))
                .background(CardBg)
                .border(1.5.dp, WalnutBright, RoundedCornerShape(16.dp))
                .padding(20.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp)
        ) {
            // Header
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Column {
                    Text(
                        text = "Prosody Remote",
                        color = LcdText,
                        fontWeight = FontWeight.ExtraBold,
                        fontSize = 24.sp
                    )
                    Text(
                        text = "Bluetooth Stage Desk & PDF Music Stand  |  Zero Wi-Fi Required",
                        color = MutedCream,
                        fontSize = 12.sp
                    )
                }
                StageActionButton("CLOSE", CardDark, CreamText) { onDismiss() }
            }

            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(2.dp)
                    .background(Brush.horizontalGradient(listOf(WalnutEdge, AmberTape, WalnutEdge)))
            )

            // Live Bluetooth / Mac Link Status Banner
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(10.dp))
                    .background(CardDark)
                    .border(1.dp, if (connected) CyanAccent else WalnutEdge, RoundedCornerShape(10.dp))
                    .padding(horizontal = 14.dp, vertical = 11.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                    modifier = Modifier.weight(1f)
                ) {
                    Box(
                        modifier = Modifier
                            .size(11.dp)
                            .clip(CircleShape)
                            .background(if (connected) Color(0xFF4CFF9B) else if (scanning) AmberTape else NordRed)
                    )
                    Column {
                        Text(
                            text = if (connected) "CONNECTED TO PROSODY STAGE" else status,
                            color = if (connected) Color(0xFF4CFF9B) else LcdText,
                            fontWeight = FontWeight.Bold,
                            fontSize = 13.sp
                        )
                        Text(
                            text = "${stage.songTitle}  |  ${stage.bpm} BPM  |  ${stage.songKey}  |  $chartsCount PDF Charts Linked",
                            color = MutedCream,
                            fontFamily = FontFamily.Monospace,
                            fontSize = 11.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    StageActionButton(if (connected) "RESCAN" else "CONNECT BT", Color(0xFF1B4B5C), Color.White) {
                        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                        onConnectBle()
                    }
                    StageActionButton("USB / LINK", HeaderBg, AmberTape) { onOpenConnectionSheet() }
                }
            }

            // 4 Giant Thumb-Friendly Launch Mode Cards (2x2 Grid)
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                RemoteLaunchCard(
                    title = "FULL STAGE CONSOLE",
                    subtitle = "Nord Scenes A/B, Songs & Patches, 4 Fat Layer Faders, Tonic Drone & 6 FX Modules",
                    accent = AmberTape,
                    modifier = Modifier.weight(1f)
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onLaunchConsole()
                }
                RemoteLaunchCard(
                    title = "CHORD CHARTS + STAGE",
                    subtitle = "Split-Screen PDF Music Stand (auto-flips with Songs!) + Live Stage Controls",
                    accent = CyanAccent,
                    modifier = Modifier.weight(1f)
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onLaunchChartsSplit()
                }
            }

            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                RemoteLaunchCard(
                    title = "LINK PDF CHARTS FOLDER",
                    subtitle = "Pick your Open Heaven 26 - Charts folder once for automatic song-to-chart matching",
                    accent = EmeraldAccent,
                    modifier = Modifier.weight(1f)
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onPickChartFolder()
                }
                RemoteLaunchCard(
                    title = "CONNECTION & DEVICES",
                    subtitle = "Switch between zero-Wi-Fi Bluetooth BLE and USB-C / Local Hotspot Link",
                    accent = PurpleAccent,
                    modifier = Modifier.weight(1f)
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onOpenConnectionSheet()
                }
            }

            // Footer: Show on launch toggle
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    modifier = Modifier.clickable { onToggleShowOnLaunch(!showOnLaunch) }
                ) {
                    Checkbox(
                        checked = showOnLaunch,
                        onCheckedChange = { onToggleShowOnLaunch(it) },
                        colors = CheckboxDefaults.colors(checkedColor = AmberTape, checkmarkColor = Color.Black)
                    )
                    Text("Show launch menu on startup", color = MutedCream, fontSize = 12.sp)
                }
                Text("Tap HUB in the top bar anytime to return here", color = MutedCream.copy(alpha = 0.7f), fontSize = 11.sp)
            }
        }
    }
}

@Composable
private fun RemoteLaunchCard(
    title: String,
    subtitle: String,
    accent: Color,
    modifier: Modifier = Modifier,
    onClick: () -> Unit
) {
    Column(
        modifier = modifier
            .heightIn(min = 104.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(CardDark)
            .border(1.3.dp, accent.copy(alpha = 0.78f), RoundedCornerShape(10.dp))
            .clickable { onClick() }
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        Box(
            modifier = Modifier
                .width(34.dp)
                .height(3.5.dp)
                .clip(RoundedCornerShape(2.dp))
                .background(accent)
        )
        Text(title, color = CreamText, fontWeight = FontWeight.ExtraBold, fontSize = 14.sp)
        Text(subtitle, color = MutedCream, fontSize = 11.5.sp, lineHeight = 15.sp)
    }
}

@Composable
private fun ConsoleCard(
    title: String,
    topAccent: Color = WalnutBright,
    headerExtra: (@Composable () -> Unit)? = null,
    content: @Composable ColumnScope.() -> Unit
) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .background(CardBg)
            .border(1.dp, WalnutEdge, RoundedCornerShape(10.dp))
    ) {
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(3.dp)
                .background(topAccent)
        )
        Column(modifier = Modifier.padding(10.dp)) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(bottom = 8.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text(
                    text = title,
                    color = AmberTape,
                    fontWeight = FontWeight.ExtraBold,
                    fontSize = 11.sp,
                    letterSpacing = 0.8.sp
                )
                headerExtra?.invoke()
            }
            content()
        }
    }
}

@Composable
private fun StageActionButton(text: String, bg: Color, fg: Color, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .clip(RoundedCornerShape(7.dp))
            .background(bg)
            .border(1.dp, WalnutBright.copy(alpha = 0.6f), RoundedCornerShape(7.dp))
            .clickable { onClick() }
            .padding(horizontal = 12.dp, vertical = 9.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(text, color = fg, fontWeight = FontWeight.ExtraBold, fontSize = 12.sp)
    }
}

@Composable
private fun StageTogglePill(
    text: String,
    active: Boolean,
    accent: Color,
    modifier: Modifier = Modifier,
    onClick: () -> Unit
) {
    Box(
        modifier = modifier
            .clip(RoundedCornerShape(7.dp))
            .background(if (active) accent.copy(alpha = 0.28f) else CardDark)
            .border(1.dp, if (active) accent else WalnutEdge, RoundedCornerShape(7.dp))
            .clickable { onClick() }
            .padding(horizontal = 10.dp, vertical = 8.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(text, color = if (active) Color.White else MutedCream, fontWeight = FontWeight.Bold, fontSize = 11.sp)
    }
}

@Composable
private fun ConnectionDialog(
    mode: TransportMode,
    connected: Boolean,
    scanning: Boolean,
    status: String,
    discovered: List<DiscoveredBleMac>,
    initialHttpUrl: String,
    onScanBle: () -> Unit,
    onSelectBleDevice: (DiscoveredBleMac) -> Unit,
    onDisconnectBle: () -> Unit,
    onConnectHttp: (String) -> Unit,
    onDismiss: () -> Unit
) {
    var urlText by remember { mutableStateOf(initialHttpUrl) }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = { Text("Connect to Prosody Stage (Mac)", color = LcdText, fontWeight = FontWeight.Bold) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text("Status: $status", color = if (connected) EmeraldAccent else AmberTape, fontSize = 12.sp)

                // Primary: Bluetooth Low Energy (No Wi-Fi needed!)
                Text("1. BLUETOOTH (NO WI-FI REQUIRED)", color = AmberTape, fontWeight = FontWeight.Bold, fontSize = 11.sp)
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Button(
                        onClick = onScanBle,
                        colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF275D73)),
                        modifier = Modifier.weight(1f)
                    ) {
                        Text(if (scanning) "Scanning..." else "Scan & Connect BT", color = Color.White)
                    }
                    if (connected && mode == TransportMode.BLUETOOTH_BLE) {
                        OutlinedButton(onClick = onDisconnectBle, border = BorderStroke(1.dp, NordRed)) {
                            Text("Disconnect", color = NordRed)
                        }
                    }
                }

                if (discovered.isNotEmpty()) {
                    discovered.forEach { dev ->
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(6.dp))
                                .background(CardDark)
                                .border(1.dp, CyanAccent.copy(alpha = 0.5f), RoundedCornerShape(6.dp))
                                .clickable { onSelectBleDevice(dev) }
                                .padding(10.dp),
                            horizontalArrangement = Arrangement.SpaceBetween
                        ) {
                            Text(dev.name, color = CreamText, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                            Text("${dev.rssi} dBm", color = CyanAccent, fontSize = 11.sp)
                        }
                    }
                }

                HorizontalDivider(color = WalnutEdge)

                // Fallback: USB-C Cable (adb reverse / tether) or Wi-Fi Hotspot
                Text("2. USB-C CABLE / HOTSPOT FALLBACK", color = AmberTape, fontWeight = FontWeight.Bold, fontSize = 11.sp)
                OutlinedTextField(
                    value = urlText,
                    onValueChange = { urlText = it },
                    label = { Text("Mac URL (e.g. http://127.0.0.1:8765)", fontSize = 11.sp) },
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth()
                )
                Button(
                    onClick = { onConnectHttp(urlText) },
                    colors = ButtonDefaults.buttonColors(containerColor = WalnutBright),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text("Connect via USB-C / Local URL", color = Color.White)
                }
            }
        },
        confirmButton = {
            TextButton(onClick = onDismiss) { Text("Close", color = AmberTape) }
        }
    )
}
