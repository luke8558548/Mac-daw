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

private val LayerColors = listOf(
    CyanAccent, PurpleAccent, OrangeAccent, EmeraldAccent,
    AmberTape, Color(0xFFE06B8B), Color(0xFF5FA8F5), Color(0xFF9CD15A)
)
private val FxColors    = listOf(CyanAccent, Color(0xFFD96357), AmberTape, EmeraldAccent, Color(0xFFB56EF5), GoldAccent)
private val FxTitles    = listOf("MODULATION", "AMP / DRIVE", "STAGE EQ", "DELAY", "REVERB", "COMPRESSOR")
private val MacroNames  = listOf("BRIGHT", "SWELL", "WARMTH", "DRIVE", "MOD", "DELAY", "REVERB", "DRONE")
private val MacroColors = listOf(Color(0xFFE6C754), PurpleAccent, OrangeAccent, Color(0xFFD96357), CyanAccent, EmeraldAccent, Color(0xFFB56EF5), Color(0xFF36C9B8))
private val DroneKeys   = listOf("C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B")

data class ChartFileItem(val name: String, val uri: Uri)

data class RemoteLayoutConfig(
    val scenarioId: String = "keys_live",
    val scenarioName: String = "KEYS LIVE",
    val showScenes: Boolean = true,
    val showSongsPatches: Boolean = true,
    val showLayers: Boolean = true,
    val showSimpleFx: Boolean = true,
    val showFullFx: Boolean = false,
    val showDrone: Boolean = false,
    val showMacros: Boolean = false,
    val showTracks: Boolean = false,
    val showChartsSplit: Boolean = false,
    val bigStageMode: Boolean = true
)

private val BuiltInScenarios = listOf(
    RemoteLayoutConfig(
        scenarioId = "keys_live",
        scenarioName = "KEYS LIVE",
        showScenes = true,
        showSongsPatches = true,
        showLayers = true,
        showSimpleFx = true,
        showFullFx = false,
        showDrone = false,
        showMacros = false,
        showTracks = false,
        showChartsSplit = false,
        bigStageMode = true
    ),
    RemoteLayoutConfig(
        scenarioId = "worship_drone",
        scenarioName = "WORSHIP + DRONE",
        showScenes = true,
        showSongsPatches = true,
        showLayers = true,
        showSimpleFx = true,
        showFullFx = false,
        showDrone = true,
        showMacros = false,
        showTracks = false,
        showChartsSplit = false,
        bigStageMode = true
    ),
    RemoteLayoutConfig(
        scenarioId = "charts_keys",
        scenarioName = "CHARTS + KEYS",
        showScenes = true,
        showSongsPatches = true,
        showLayers = true,
        showSimpleFx = true,
        showFullFx = false,
        showDrone = false,
        showMacros = false,
        showTracks = false,
        showChartsSplit = true,
        bigStageMode = false
    ),
    RemoteLayoutConfig(
        scenarioId = "full_tracks",
        scenarioName = "FULL RIG + TRACKS",
        showScenes = true,
        showSongsPatches = true,
        showLayers = true,
        showSimpleFx = false,
        showFullFx = true,
        showDrone = true,
        showMacros = true,
        showTracks = true,
        showChartsSplit = false,
        bigStageMode = false
    )
)

private fun saveLayoutConfig(prefs: android.content.SharedPreferences, prefix: String, cfg: RemoteLayoutConfig) {
    prefs.edit()
        .putString("${prefix}_id", cfg.scenarioId)
        .putString("${prefix}_name", cfg.scenarioName)
        .putBoolean("${prefix}_scenes", cfg.showScenes)
        .putBoolean("${prefix}_songs", cfg.showSongsPatches)
        .putBoolean("${prefix}_layers", cfg.showLayers)
        .putBoolean("${prefix}_simpleFx", cfg.showSimpleFx)
        .putBoolean("${prefix}_fullFx", cfg.showFullFx)
        .putBoolean("${prefix}_drone", cfg.showDrone)
        .putBoolean("${prefix}_macros", cfg.showMacros)
        .putBoolean("${prefix}_tracks", cfg.showTracks)
        .putBoolean("${prefix}_charts", cfg.showChartsSplit)
        .putBoolean("${prefix}_big", cfg.bigStageMode)
        .apply()
}

private fun loadLayoutConfig(prefs: android.content.SharedPreferences, prefix: String, fallback: RemoteLayoutConfig = BuiltInScenarios.first()): RemoteLayoutConfig {
    if (!prefs.contains("${prefix}_id")) return fallback
    return RemoteLayoutConfig(
        scenarioId = prefs.getString("${prefix}_id", fallback.scenarioId) ?: fallback.scenarioId,
        scenarioName = prefs.getString("${prefix}_name", fallback.scenarioName) ?: fallback.scenarioName,
        showScenes = prefs.getBoolean("${prefix}_scenes", fallback.showScenes),
        showSongsPatches = prefs.getBoolean("${prefix}_songs", fallback.showSongsPatches),
        showLayers = prefs.getBoolean("${prefix}_layers", fallback.showLayers),
        showSimpleFx = prefs.getBoolean("${prefix}_simpleFx", fallback.showSimpleFx),
        showFullFx = prefs.getBoolean("${prefix}_fullFx", fallback.showFullFx),
        showDrone = prefs.getBoolean("${prefix}_drone", fallback.showDrone),
        showMacros = prefs.getBoolean("${prefix}_macros", fallback.showMacros),
        showTracks = prefs.getBoolean("${prefix}_tracks", fallback.showTracks),
        showChartsSplit = prefs.getBoolean("${prefix}_charts", fallback.showChartsSplit),
        bigStageMode = prefs.getBoolean("${prefix}_big", fallback.bigStageMode)
    )
}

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
    private lateinit var studioConn: StudioConnectionManager
    private val pageTurnEvents = MutableSharedFlow<Int>(extraBufferCapacity = 8)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // Never dim or sleep the Samsung Fold / Tab Ultra during a live set!
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        conn = StageConnectionManager(applicationContext)
        studioConn = StudioConnectionManager(applicationContext)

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
                    TabLogicRemoteRoot(conn, studioConn, pageTurnEvents)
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
        studioConn.release()
    }
}

@Composable
fun TabLogicRemoteRoot(
    conn: StageConnectionManager,
    studioConn: StudioConnectionManager,
    pageTurnFlow: SharedFlow<Int>
) {
    val ctx = LocalContext.current
    val stage by conn.state.collectAsState()
    val connected by conn.connected.collectAsState()
    val scanning by conn.scanning.collectAsState()
    val status by conn.statusText.collectAsState()
    val mode by conn.mode.collectAsState()
    val discovered by conn.discovered.collectAsState()
    val savedHttpUrl by conn.httpUrl.collectAsState()

    var showConnectSheet by remember { mutableStateOf(false) }
    var showLayoutSheet by remember { mutableStateOf(false) }
    val prefs = remember { ctx.getSharedPreferences("prosody_remote_prefs", Context.MODE_PRIVATE) }
    var activeRemoteMode by remember { mutableStateOf(prefs.getString("remote_mode", "stage") ?: "stage") }
    LaunchedEffect(activeRemoteMode) {
        studioConn.setPollingEnabled(activeRemoteMode == "studio")
    }
    var showStartupMenu by remember { mutableStateOf(prefs.getBoolean("show_welcome_on_launch", true)) }
    var showWelcomeOnLaunchPref by remember { mutableStateOf(prefs.getBoolean("show_welcome_on_launch", true)) }
    var layoutConfig by remember { mutableStateOf(loadLayoutConfig(prefs, "active_layout")) }
    fun updateLayout(next: RemoteLayoutConfig) {
        layoutConfig = next
        saveLayoutConfig(prefs, "active_layout", next)
    }
    // Dark Venue Stage Dimmer: 0 = 100% full bright, 1 = 60% dim, 2 = 30% stealth dark
    var dimLevel by remember { mutableIntStateOf(0) }
    // Stage Safety Lock: prevents accidental Panic or Song Prev/Next bumps mid-chorus!
    var stageLocked by remember { mutableStateOf(false) }
    // Tab Ultra 14.6" / Fold Split-Screen PDF Chord Chart Viewer + Auto-Linked Chart Folder!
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
            updateLayout(layoutConfig.copy(showChartsSplit = true, scenarioId = "charts_keys", scenarioName = "CHARTS + KEYS"))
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
            updateLayout(layoutConfig.copy(showChartsSplit = true, scenarioId = "charts_keys", scenarioName = "CHARTS + KEYS"))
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
            // Top-Level Prosody Mode Switcher: STAGE REMOTE  <->  STUDIO DAW REMOTE
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(Color(0xFF0C110F))
                    .padding(horizontal = 10.dp, vertical = 5.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Text(
                    text = "PROSODY REMOTE",
                    color = AmberTape,
                    fontWeight = FontWeight.ExtraBold,
                    fontSize = 11.sp,
                    letterSpacing = 1.1.sp
                )
                Spacer(Modifier.weight(1f))
                Row(
                    modifier = Modifier
                        .clip(RoundedCornerShape(8.dp))
                        .background(CardDark)
                        .border(1.dp, WalnutEdge, RoundedCornerShape(8.dp))
                        .padding(2.dp),
                    horizontalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    StageTogglePill("STAGE REMOTE", activeRemoteMode == "stage", AmberTape) {
                        activeRemoteMode = "stage"
                        prefs.edit().putString("remote_mode", "stage").apply()
                    }
                    StageTogglePill("STUDIO DAW REMOTE", activeRemoteMode == "studio", CyanAccent) {
                        activeRemoteMode = "studio"
                        prefs.edit().putString("remote_mode", "studio").apply()
                        showStartupMenu = false
                    }
                }
            }

            if (activeRemoteMode == "studio") {
                StudioRemoteRoot(
                    studioConn = studioConn,
                    compact = !isTabUltra && !isFoldUnfolded
                )
            } else {
            TopStageHeader(
                stage = stage,
                connected = connected,
                scanning = scanning,
                status = status,
                compact = !isTabUltra && !isFoldUnfolded,
                dimLevel = dimLevel,
                stageLocked = stageLocked,
                layoutConfig = layoutConfig,
                onCycleDim = { dimLevel = (dimLevel + 1) % 3 },
                onToggleLock = { stageLocked = !stageLocked },
                onOpenLayout = { showLayoutSheet = true },
                onOpenHub = { showStartupMenu = true },
                onCmd = { c, a, b -> conn.sendCommand(c, a, b) },
                onConnectionClick = { showConnectSheet = true }
            )

            // F6: Collapsible Live Stage Cues & Global Song Transpose Banner (synced live from Mac Stage!)
            StageCuesAndTransposeBanner(
                stage = stage,
                compact = !isTabUltra && !isFoldUnfolded,
                onTranspose = { arg -> conn.sendCommand("transpose", arg) }
            )

            val hasLeftPrimary = layoutConfig.showScenes || layoutConfig.showSongsPatches || layoutConfig.showLayers || layoutConfig.showTracks
            val hasRightPrimary = layoutConfig.showSimpleFx || layoutConfig.showFullFx || layoutConfig.showDrone || layoutConfig.showMacros

            when {
                // =============================================================
                // TAB ULTRA 14.6" / FOLD SPLIT-SCREEN: PDF CHORD CHARTS + LIVE STAGE!
                // =============================================================
                layoutConfig.showChartsSplit && (isTabUltra || isFoldUnfolded) -> {
                    var rightDeckTab by remember { mutableIntStateOf(0) } // 0=Keys & Presets, 1=Live FX & Drone
                    Row(
                        modifier = Modifier
                            .fillMaxSize()
                            .padding(8.dp),
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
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
                                .weight(0.52f)
                                .fillMaxHeight()
                        )

                        Column(
                            modifier = Modifier
                                .weight(0.48f)
                                .fillMaxHeight()
                                .verticalScroll(rememberScrollState()),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            if (layoutConfig.showScenes) {
                                SceneBarCard(stage.sceneMode, big = layoutConfig.bigStageMode) { conn.sendCommand("scene", it.toString()) }
                            }
                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                StageTogglePill("KEYS & PRESETS", rightDeckTab == 0, AmberTape, Modifier.weight(1f)) { rightDeckTab = 0 }
                                StageTogglePill("LIVE FX & DRONE", rightDeckTab == 1, PurpleAccent, Modifier.weight(1f)) { rightDeckTab = 1 }
                            }
                            if (rightDeckTab == 0) {
                                if (layoutConfig.showSongsPatches) SongsAndPatchesCard(stage, conn, big = layoutConfig.bigStageMode)
                                if (layoutConfig.showLayers) LayersMixerCard(stage, conn, big = layoutConfig.bigStageMode)
                                if (layoutConfig.showTracks) BackingTracksCard(stage, conn)
                            } else {
                                if (layoutConfig.showSimpleFx && !layoutConfig.showFullFx) {
                                    SimpleLiveFxCard(
                                        stage = stage,
                                        conn = conn,
                                        columns = if (isTabUltra) 2 else 1,
                                        big = layoutConfig.bigStageMode,
                                        onSwitchToFullFx = { updateLayout(layoutConfig.copy(showFullFx = true, showSimpleFx = false)) }
                                    )
                                } else if (layoutConfig.showFullFx) {
                                    NordFxRackCard(
                                        stage = stage,
                                        conn = conn,
                                        columns = if (isTabUltra) 2 else 1,
                                        onSwitchToSimpleFx = { updateLayout(layoutConfig.copy(showSimpleFx = true, showFullFx = false)) }
                                    )
                                }
                                if (layoutConfig.showDrone) DronePadCard(stage, conn)
                                if (layoutConfig.showMacros) MacrosCard(stage, conn, columns = if (isTabUltra) 4 else 2)
                            }
                        }
                    }
                }

                // =============================================================
                // SAMSUNG TAB ULTRA (14.6" CLEAN LIVE STAGE CONSOLE — SCENARIO DRIVEN)
                // =============================================================
                isTabUltra -> {
                    Row(
                        modifier = Modifier
                            .fillMaxSize()
                            .padding(10.dp),
                        horizontalArrangement = Arrangement.spacedBy(12.dp)
                    ) {
                        if (hasLeftPrimary) {
                            Column(
                                modifier = Modifier
                                    .weight(if (hasRightPrimary) 0.50f else 1f)
                                    .fillMaxHeight()
                                    .verticalScroll(rememberScrollState()),
                                verticalArrangement = Arrangement.spacedBy(10.dp)
                            ) {
                                if (layoutConfig.showScenes) {
                                    SceneBarCard(stage.sceneMode, big = layoutConfig.bigStageMode) { conn.sendCommand("scene", it.toString()) }
                                }
                                if (layoutConfig.showSongsPatches) {
                                    SongsAndPatchesCard(stage, conn, big = layoutConfig.bigStageMode)
                                }
                                if (layoutConfig.showLayers) {
                                    LayersMixerCard(stage, conn, big = layoutConfig.bigStageMode)
                                }
                                if (layoutConfig.showTracks) {
                                    BackingTracksCard(stage, conn)
                                }
                            }
                        }

                        if (hasRightPrimary) {
                            Column(
                                modifier = Modifier
                                    .weight(if (hasLeftPrimary) 0.50f else 1f)
                                    .fillMaxHeight()
                                    .verticalScroll(rememberScrollState()),
                                verticalArrangement = Arrangement.spacedBy(10.dp)
                            ) {
                                if (layoutConfig.showSimpleFx && !layoutConfig.showFullFx) {
                                    SimpleLiveFxCard(
                                        stage = stage,
                                        conn = conn,
                                        columns = 2,
                                        big = layoutConfig.bigStageMode,
                                        onSwitchToFullFx = { updateLayout(layoutConfig.copy(showFullFx = true, showSimpleFx = false)) }
                                    )
                                } else if (layoutConfig.showFullFx) {
                                    NordFxRackCard(
                                        stage = stage,
                                        conn = conn,
                                        columns = 2,
                                        onSwitchToSimpleFx = { updateLayout(layoutConfig.copy(showSimpleFx = true, showFullFx = false)) }
                                    )
                                }
                                if (layoutConfig.showDrone) {
                                    DronePadCard(stage, conn)
                                }
                                if (layoutConfig.showMacros) {
                                    MacrosCard(stage, conn, columns = 4)
                                }
                            }
                        }
                    }
                }

                // =============================================================
                // SAMSUNG FOLD UNFOLDED (HINGE-AWARE DUAL PANE — SCENARIO DRIVEN)
                // =============================================================
                isFoldUnfolded -> {
                    Row(
                        modifier = Modifier
                            .fillMaxSize()
                            .padding(8.dp),
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        Column(
                            modifier = Modifier
                                .weight(0.50f)
                                .fillMaxHeight()
                                .verticalScroll(rememberScrollState()),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            if (layoutConfig.showScenes) {
                                SceneBarCard(stage.sceneMode, big = layoutConfig.bigStageMode) { conn.sendCommand("scene", it.toString()) }
                            }
                            if (layoutConfig.showSongsPatches) {
                                SongsAndPatchesCard(stage, conn, big = layoutConfig.bigStageMode)
                            }
                            if (layoutConfig.showLayers) {
                                LayersMixerCard(stage, conn, big = layoutConfig.bigStageMode)
                            }
                            if (layoutConfig.showTracks) {
                                BackingTracksCard(stage, conn)
                            }
                        }

                        Column(
                            modifier = Modifier
                                .weight(0.50f)
                                .fillMaxHeight()
                                .verticalScroll(rememberScrollState()),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            if (layoutConfig.showSimpleFx && !layoutConfig.showFullFx) {
                                SimpleLiveFxCard(
                                    stage = stage,
                                    conn = conn,
                                    columns = 1,
                                    big = layoutConfig.bigStageMode,
                                    onSwitchToFullFx = { updateLayout(layoutConfig.copy(showFullFx = true, showSimpleFx = false)) }
                                )
                            } else if (layoutConfig.showFullFx) {
                                NordFxRackCard(
                                    stage = stage,
                                    conn = conn,
                                    columns = 1,
                                    onSwitchToSimpleFx = { updateLayout(layoutConfig.copy(showSimpleFx = true, showFullFx = false)) }
                                )
                            }
                            if (layoutConfig.showDrone) {
                                DronePadCard(stage, conn)
                            }
                            if (layoutConfig.showMacros) {
                                MacrosCard(stage, conn, columns = 2)
                            }
                        }
                    }
                }

                // =============================================================
                // SAMSUNG FOLD COVER SCREEN (CLEAN ONE-HANDED LIVE REMOTE)
                // =============================================================
                else -> {
                    var activeTab by remember { mutableIntStateOf(0) }
                    Column(modifier = Modifier.fillMaxSize()) {
                        if (layoutConfig.showScenes) {
                            Box(modifier = Modifier.padding(horizontal = 8.dp, vertical = 6.dp)) {
                                SceneBarCard(stage.sceneMode, big = false) { conn.sendCommand("scene", it.toString()) }
                            }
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
                                    if (layoutConfig.showSongsPatches) SongsAndPatchesCard(stage, conn, big = true)
                                    if (layoutConfig.showLayers) LayersMixerCard(stage, conn, big = true)
                                }
                                1 -> {
                                    if (layoutConfig.showFullFx) {
                                        NordFxRackCard(stage, conn, columns = 1) {
                                            updateLayout(layoutConfig.copy(showSimpleFx = true, showFullFx = false))
                                        }
                                    } else {
                                        SimpleLiveFxCard(stage, conn, columns = 1, big = true) {
                                            updateLayout(layoutConfig.copy(showFullFx = true, showSimpleFx = false))
                                        }
                                    }
                                }
                                else -> {
                                    if (layoutConfig.showDrone) DronePadCard(stage, conn)
                                    if (layoutConfig.showTracks) BackingTracksCard(stage, conn)
                                    if (layoutConfig.showMacros) MacrosCard(stage, conn, columns = 2)
                                    if (!layoutConfig.showDrone && !layoutConfig.showTracks && !layoutConfig.showMacros) {
                                        DronePadCard(stage, conn)
                                    }
                                }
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
                            val tabs = listOf("KEYS & PRESETS", "LIVE FX", "DRONE / MORE")
                            tabs.forEachIndexed { idx, label ->
                                StageTogglePill(label, activeTab == idx, AmberTape, Modifier.weight(1f)) { activeTab = idx }
                            }
                        }
                    }
                }
            }
            } // end else stage remote mode
        }

        // Pure visual Dark Venue Stage Dimmer overlay (does NOT intercept any touch gestures)
        if (dimLevel > 0) {
            val dimAlpha = if (dimLevel == 1) 0.42f else 0.70f
            Canvas(modifier = Modifier.fillMaxSize()) {
                drawRect(color = Color.Black.copy(alpha = dimAlpha))
            }
        }

        // Prosody Remote Opening Launch Menu (Scenario-first for Samsung Tab Ultra & Fold)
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
                onSelectScenario = { scenario ->
                    updateLayout(scenario)
                    showStartupMenu = false
                },
                onOpenCustomLayout = {
                    showStartupMenu = false
                    showLayoutSheet = true
                },
                onConnectBle = { startBluetoothWithPermissions() },
                onOpenConnectionSheet = { showConnectSheet = true },
                onDismiss = { showStartupMenu = false }
            )
        }
    }

    if (showLayoutSheet) {
        ScenarioLayoutDialog(
            current = layoutConfig,
            prefs = prefs,
            onApply = { next ->
                updateLayout(next)
            },
            onOpenHub = {
                showLayoutSheet = false
                showStartupMenu = true
            },
            onDismiss = { showLayoutSheet = false }
        )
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
            onAutoDiscoverWifi = { onFound -> conn.discoverStageMacAndConnect(onFound) },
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
    layoutConfig: RemoteLayoutConfig,
    onCycleDim: () -> Unit,
    onToggleLock: () -> Unit,
    onOpenLayout: () -> Unit,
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
        onCmd("tap", "", "")
        if (tapTimes.size >= 2) {
            val diffs = (1 until tapTimes.size).map { tapTimes[it] - tapTimes[it - 1] }
            val avgMs = diffs.average()
            if (avgMs in 260.0..1500.0) {
                val bpm = (60000.0 / avgMs).toInt().coerceIn(40, 220)
                onCmd("bpm", bpm.toString(), "")
            }
        }
    }

    val activePatchLabel = stage.patches.getOrElse(stage.patchIdx) { "" }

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
            horizontalArrangement = Arrangement.spacedBy(7.dp)
        ) {
            // Only show PLAY in top header when Backing Tracks mode is enabled (keeps Live Keys clean!)
            if (layoutConfig.showTracks) {
                StageActionButton(
                    text = if (stage.playing) "STOP" else "PLAY",
                    bg = if (stage.playing) AmberTape.copy(alpha = 0.85f) else PlayGreen,
                    fg = if (stage.playing) Color.Black else Color.White,
                    onClick = {
                        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                        onCmd("play", "", "")
                    }
                )
            }

            // OLED Song / Active Patch / BPM / Key / Live Chord Display
            Row(
                modifier = Modifier
                    .weight(1f)
                    .clip(RoundedCornerShape(8.dp))
                    .background(Color(0xFF14110C))
                    .border(1.dp, WalnutBright.copy(alpha = 0.7f), RoundedCornerShape(8.dp))
                    .padding(horizontal = 12.dp, vertical = 6.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = if (activePatchLabel.isNotEmpty()) "${stage.songTitle}  •  $activePatchLabel" else stage.songTitle,
                        color = LcdText,
                        fontWeight = FontWeight.Bold,
                        fontSize = if (compact) 13.sp else 16.sp,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                    val trTag = if (stage.transposeSt == 0) "" else "  (${if (stage.transposeSt > 0) "+" else ""}${stage.transposeSt}st)"
                    Text(
                        text = "${stage.bpm} BPM  |  KEY ${stage.songKey}$trTag",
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
                            .padding(horizontal = 9.dp, vertical = 4.dp)
                    ) {
                        Text(
                            text = stage.liveChord,
                            color = LcdText,
                            fontFamily = FontFamily.Monospace,
                            fontWeight = FontWeight.ExtraBold,
                            fontSize = 14.sp
                        )
                    }
                }
            }

            // Scenario & Layout Customizer Pill (1 tap to switch or customize!)
            StageTogglePill(
                text = if (compact) "LAYOUT" else "${layoutConfig.scenarioName} ▾",
                active = true,
                accent = AmberTape
            ) {
                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                onOpenLayout()
            }

            if (!compact) {
                StageActionButton("TAP", Color(0xFF24342D), LcdText) { handleTapTempo() }
                if (layoutConfig.showTracks) {
                    StageTogglePill("CLICK", stage.clickOn, EmeraldAccent) {
                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        onCmd("click", "", "")
                    }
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
                StageActionButton("HUB", CardDark, MutedCream) { onOpenHub() }
            }

            // Bluetooth / Connection Pill
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(8.dp))
                    .background(if (connected) Color(0xFF1B4B5C) else CardBg)
                    .border(1.dp, if (connected) CyanAccent else WalnutBright, RoundedCornerShape(8.dp))
                    .clickable { onConnectionClick() }
                    .padding(horizontal = 10.dp, vertical = 9.dp),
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
                    text = if (compact) (if (connected) "BT" else "LINK") else (if (connected) "BT LIVE" else status.take(12)),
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
private fun SceneBarCard(activeScene: Int, big: Boolean = true, onSelect: (Int) -> Unit) {
    val haptic = LocalHapticFeedback.current
    val btnH = if (big) 56.dp else 46.dp
    ConsoleCard(title = "SCENES  (LIVE LAYER GROUPS)") {
        Row(horizontalArrangement = Arrangement.spacedBy(9.dp)) {
            SceneButton("SCENE A", activeScene == 0, Color(0xFF275D73), CyanAccent, btnH, Modifier.weight(1f)) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress); onSelect(0)
            }
            SceneButton("BOTH  A + B", activeScene == 2, Color(0xFF8C6223), AmberTape, btnH, Modifier.weight(1.2f)) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress); onSelect(2)
            }
            SceneButton("SCENE B", activeScene == 1, Color(0xFF8F2D26), Color(0xFFFF7A70), btnH, Modifier.weight(1f)) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress); onSelect(1)
            }
        }
    }
}

@Composable
private fun SceneButton(label: String, active: Boolean, activeBg: Color, borderCol: Color, height: Dp, modifier: Modifier, onClick: () -> Unit) {
    Box(
        modifier = modifier
            .height(height)
            .clip(RoundedCornerShape(9.dp))
            .background(if (active) activeBg else CardDark)
            .border(if (active) 2.dp else 1.dp, if (active) borderCol else WalnutEdge, RoundedCornerShape(9.dp))
            .clickable { onClick() },
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = label,
            color = if (active) Color.White else MutedCream,
            fontWeight = FontWeight.ExtraBold,
            fontSize = if (height >= 54.dp) 15.sp else 13.sp,
            letterSpacing = 0.6.sp
        )
    }
}

@Composable
private fun SongsAndPatchesCard(stage: StageState, conn: StageConnectionManager, big: Boolean = true) {
    val haptic = LocalHapticFeedback.current
    val chipVert = if (big) 12.dp else 9.dp
    val chipFont = if (big) 13.sp else 12.sp
    ConsoleCard(
        title = "SONGS  &  PRESETS",
        headerExtra = {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                StageActionButton("▲ PREV", CardDark, CyanAccent) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    conn.sendCommand("stepPatch", "-1")
                }
                StageActionButton("NEXT ▼", Color(0xFF1C4659), Color.White) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    conn.sendCommand("stepPatch", "1")
                }
            }
        }
    ) {
        // Songs strip
        LazyRow(horizontalArrangement = Arrangement.spacedBy(7.dp)) {
            itemsIndexed(stage.songs) { idx, name ->
                val sel = idx == stage.songIdx
                Box(
                    modifier = Modifier
                        .clip(RoundedCornerShape(8.dp))
                        .background(if (sel) HeaderBg else CardDark)
                        .border(if (sel) 1.8.dp else 1.dp, if (sel) AmberTape else WalnutEdge, RoundedCornerShape(8.dp))
                        .clickable {
                            haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                            conn.sendCommand("song", idx.toString())
                        }
                        .padding(horizontal = 14.dp, vertical = chipVert)
                ) {
                    Text(
                        text = "${idx + 1}. $name",
                        color = if (sel) LcdText else CreamText,
                        fontWeight = FontWeight.Bold,
                        fontSize = chipFont
                    )
                }
            }
        }
        // Song Presets / Patches strip
        if (stage.patches.isNotEmpty()) {
            Spacer(Modifier.height(8.dp))
            LazyRow(horizontalArrangement = Arrangement.spacedBy(7.dp)) {
                itemsIndexed(stage.patches) { idx, pName ->
                    val sel = idx == stage.patchIdx
                    Box(
                        modifier = Modifier
                            .clip(RoundedCornerShape(8.dp))
                            .background(if (sel) Color(0xFF244D60) else CardDark)
                            .border(if (sel) 1.8.dp else 1.dp, if (sel) CyanAccent else WalnutEdge, RoundedCornerShape(8.dp))
                            .clickable {
                                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                conn.sendCommand("patch", idx.toString())
                            }
                            .padding(horizontal = 14.dp, vertical = chipVert)
                    ) {
                        Text(
                            text = pName,
                            color = if (sel) Color.White else CreamText,
                            fontWeight = FontWeight.ExtraBold,
                            fontSize = chipFont
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun BackingTracksCard(stage: StageState, conn: StageConnectionManager) {
    val haptic = LocalHapticFeedback.current
    val padColors = listOf(CyanAccent, EmeraldAccent, OrangeAccent, PurpleAccent, GoldAccent, Color(0xFFE05D7E))
    ConsoleCard(
        title = "BACKING TRACKS  &  SECTIONS",
        topAccent = PlayGreen,
        headerExtra = {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                StageActionButton(
                    text = if (stage.playing) "STOP" else "PLAY",
                    bg = if (stage.playing) AmberTape else PlayGreen,
                    fg = if (stage.playing) Color.Black else Color.White
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    conn.sendCommand("play")
                }
                StageTogglePill("CLICK", stage.clickOn, EmeraldAccent) {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    conn.sendCommand("click")
                }
            }
        }
    ) {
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
    var lastDetentId by remember { mutableIntStateOf(-1) }
    LaunchedEffect(value) { latestVal = value }

    // Key dB magnetic latch points for -60..+6 dB volume faders:
    //  0 dB = 60/66 (0.9091f) -> strong magnetic latch (+/- 0.036)
    // -6 dB = 54/66 (0.8182f) -> gentle detent (+/- 0.015)
    // -12 dB = 48/66 (0.7273f) -> gentle detent (+/- 0.014)
    // -24 dB = 36/66 (0.5455f) -> gentle detent (+/- 0.012)
    fun applyDbLatch(raw: Float): Pair<Float, Int> {
        if (!showUnityTick) return raw to -1
        val detents = listOf(
            Triple(0, 0.9091f, 0.036f),  // 0 dB strong magnetic lock!
            Triple(1, 0.8182f, 0.015f),  // -6 dB key landmark
            Triple(2, 0.7273f, 0.014f),  // -12 dB key landmark
            Triple(3, 0.5455f, 0.012f)   // -24 dB key landmark
        )
        for ((id, target, radius) in detents) {
            if (kotlin.math.abs(raw - target) <= radius) {
                return target to id
            }
        }
        return raw to -1
    }

    val isAtUnity = showUnityTick && kotlin.math.abs(value - 0.9091f) < 0.015f

    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(height)
            .clip(RoundedCornerShape(8.dp))
            .background(BgDeepForest)
            .border(
                width = if (isAtUnity && enabled) 1.8.dp else 1.dp,
                color = if (isAtUnity && enabled) AmberTape else if (enabled) accent.copy(alpha = 0.45f) else WalnutEdge,
                shape = RoundedCornerShape(8.dp)
            )
            .pointerInput(enabled, showUnityTick) {
                detectTapGestures(
                    onDoubleTap = {
                        val resetVal = if (showUnityTick) 0.9091f else 0.5f
                        latestVal = resetVal
                        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                        onChange(resetVal)
                        onChangeFinished(resetVal)
                    }
                )
            }
            .pointerInput(enabled, showUnityTick) {
                var rawAccum = latestVal
                detectHorizontalDragGestures(
                    onDragStart = { rawAccum = latestVal },
                    onDragEnd = { onChangeFinished(latestVal) },
                    onDragCancel = { onChangeFinished(latestVal) },
                    onHorizontalDrag = { change, dragAmount ->
                        change.consume()
                        // Weighted relative drag (0.58x): smooth, calm precision with zero sudden jump on touch-down!
                        val delta = (dragAmount * 0.58f) / size.width.coerceAtLeast(1)
                        rawAccum = (rawAccum + delta).coerceIn(0f, 1f)
                        val (snapped, detentId) = applyDbLatch(rawAccum)
                        if (detentId != -1 && detentId != lastDetentId) {
                            haptic.performHapticFeedback(
                                if (detentId == 0) HapticFeedbackType.LongPress else HapticFeedbackType.TextHandleMove
                            )
                        }
                        lastDetentId = detentId
                        latestVal = snapped
                        onChange(snapped)
                    }
                )
            }
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            val w = size.width
            val h = size.height
            val fillW = (w * value.coerceIn(0f, 1f)).coerceAtLeast(0f)
            val fillCol = if (enabled) accent else MutedCream.copy(alpha = 0.35f)

            if (fillW > 2f) {
                drawRoundRect(
                    brush = Brush.horizontalGradient(
                        listOf(fillCol.copy(alpha = 0.36f), fillCol.copy(alpha = 0.88f)),
                        startX = 0f,
                        endX = fillW
                    ),
                    size = Size(fillW, h),
                    cornerRadius = CornerRadius(12f, 12f)
                )
            }

            // Visual calibrated dB detent ticks (-24, -12, -6, and bright Champagne Amber 0 dB!)
            if (showUnityTick) {
                val ticks = listOf(0.5455f to false, 0.7273f to false, 0.8182f to false, 0.9091f to true)
                ticks.forEach { (pos, isZero) ->
                    val tx = w * pos
                    drawLine(
                        color = if (isZero) AmberTape.copy(alpha = 0.95f) else CreamText.copy(alpha = 0.38f),
                        start = Offset(tx, if (isZero) 2f else 7f),
                        end = Offset(tx, if (isZero) h - 2f else h - 7f),
                        strokeWidth = if (isZero) 3f else 1.6f
                    )
                }
            }

            val thumbX = fillW.coerceIn(7f, (w - 7f).coerceAtLeast(7f))
            drawRoundRect(
                color = if (isAtUnity && enabled) LcdText else if (enabled) Color.White else MutedCream,
                topLeft = Offset(thumbX - 3.5f, 3f),
                size = Size(7f, h - 6f),
                cornerRadius = CornerRadius(4f, 4f)
            )
        }
    }
}

@Composable
private fun LayersMixerCard(stage: StageState, conn: StageConnectionManager, big: Boolean = true) {
    val haptic = LocalHapticFeedback.current
    val visLayers = stage.activeLayers.coerceIn(4, 8)
    val faderHeight = if (visLayers > 5) 34.dp else if (big) 44.dp else 36.dp
    val btnWidth = if (big) 76.dp else 62.dp
    val btnHeight = if (visLayers > 5) 50.dp else if (big) 60.dp else 52.dp
    ConsoleCard(
        title = "LAYERS ($visLayers)  &  PER-LAYER FX  (0 dB LATCH)",
        headerExtra = {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                if (visLayers > 4) {
                    Box(
                        modifier = Modifier
                            .clip(RoundedCornerShape(6.dp))
                            .background(CardDark)
                            .border(1.dp, WalnutBright, RoundedCornerShape(6.dp))
                            .clickable {
                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                conn.sendCommand("remLayer")
                            }
                            .padding(horizontal = 10.dp, vertical = 4.dp)
                    ) {
                        Text("-", color = CreamText, fontWeight = FontWeight.ExtraBold, fontSize = 12.sp)
                    }
                }
                if (visLayers < 8) {
                    Box(
                        modifier = Modifier
                            .clip(RoundedCornerShape(6.dp))
                            .background(EmeraldAccent.copy(alpha = 0.25f))
                            .border(1.dp, EmeraldAccent, RoundedCornerShape(6.dp))
                            .clickable {
                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                conn.sendCommand("addLayer")
                            }
                            .padding(horizontal = 10.dp, vertical = 4.dp)
                    ) {
                        Text("+ Layer", color = LcdText, fontWeight = FontWeight.Bold, fontSize = 11.sp)
                    }
                }
            }
        }
    ) {
        Column(verticalArrangement = Arrangement.spacedBy(if (visLayers > 5) 7.dp else if (big) 10.dp else 8.dp)) {
            for (i in 0 until visLayers) {
                val on = stage.layerOn.getOrElse(i) { false }
                val vol = stage.layerVols.getOrElse(i) { 85 }
                val fxBus = stage.layerFxBus.getOrElse(i) { i != 1 && i != 3 }
                val fxDly = stage.layerFxDly.getOrElse(i) { i == 0 || i == 2 }
                val fxRev = stage.layerFxRev.getOrElse(i) { i != 1 && i != 3 }
                val accent = LayerColors[i % LayerColors.size]
                val db = (-60.0 + (vol / 100.0) * 66.0)
                val dbLabel = if (vol <= 1) "-inf" else if (kotlin.math.abs(db) < 0.35) "0.0 dB" else String.format("%+.1f dB", db)

                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(10.dp))
                        .background(if (on) HeaderBg else CardDark)
                        .border(1.2.dp, if (on) accent.copy(alpha = 0.72f) else WalnutEdge, RoundedCornerShape(10.dp))
                        .padding(horizontal = 9.dp, vertical = if (visLayers > 5) 6.dp else if (big) 9.dp else 7.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    // GIANT ON / OFF Toggle Switch for easy dark-stage tapping!
                    Box(
                        modifier = Modifier
                            .width(btnWidth)
                            .height(btnHeight)
                            .clip(RoundedCornerShape(9.dp))
                            .background(if (on) accent.copy(alpha = 0.92f) else Color(0xFF4A201E))
                            .border(2.dp, if (on) Color.White.copy(alpha = 0.65f) else NordRed, RoundedCornerShape(9.dp))
                            .clickable {
                                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                conn.sendCommand("layer", i.toString())
                            },
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = if (on) "ON" else "OFF",
                            color = if (on) Color.Black else Color(0xFFFFB2AC),
                            fontWeight = FontWeight.ExtraBold,
                            fontSize = if (big) 16.sp else 14.sp
                        )
                    }

                    Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(5.dp)) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Text(
                                text = stage.layerNames.getOrElse(i) { "Layer ${i + 1}" },
                                color = if (on) CreamText else MutedCream,
                                fontWeight = FontWeight.Bold,
                                fontSize = if (big) 13.5.sp else 12.5.sp
                            )
                            Row(horizontalArrangement = Arrangement.spacedBy(5.dp), verticalAlignment = Alignment.CenterVertically) {
                                // Per-Layer FX Routing Micro-Pills: FX | DLY | REV
                                listOf(
                                    Triple("FX", "bus", fxBus to CyanAccent),
                                    Triple("DLY", "dly", fxDly to EmeraldAccent),
                                    Triple("REV", "rev", fxRev to PurpleAccent)
                                ).forEach { (lbl, code, pair) ->
                                    val (isOn, col) = pair
                                    Box(
                                        modifier = Modifier
                                            .clip(RoundedCornerShape(5.dp))
                                            .background(if (isOn) col.copy(alpha = 0.85f) else CardDark)
                                            .border(1.dp, if (isOn) Color.White.copy(alpha = 0.55f) else WalnutEdge, RoundedCornerShape(5.dp))
                                            .clickable {
                                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                                conn.sendCommand("lfx", i.toString(), code)
                                            }
                                            .padding(horizontal = 7.dp, vertical = 3.dp)
                                    ) {
                                        Text(
                                            text = lbl,
                                            color = if (isOn) Color.Black else MutedCream.copy(alpha = 0.65f),
                                            fontWeight = FontWeight.ExtraBold,
                                            fontSize = 10.sp
                                        )
                                    }
                                }
                                Text(
                                    text = dbLabel,
                                    color = if (kotlin.math.abs(db) < 0.35 && on) LcdText else if (on) accent else MutedCream,
                                    fontFamily = FontFamily.Monospace,
                                    fontWeight = FontWeight.ExtraBold,
                                    fontSize = if (big) 12.5.sp else 11.5.sp
                                )
                            }
                        }
                        FatStageFader(
                            value = vol / 100f,
                            accent = accent,
                            enabled = on,
                            height = faderHeight,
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

            // Dedicated MASTER OUTPUT Fader (Champagne Amber Console Bus!)
            val masterOn = !stage.masterMute
            val mDb = (-60.0 + (stage.masterVol / 100.0) * 66.0)
            val mDbLabel = if (stage.masterMute) "MUTED" else if (stage.masterVol <= 1) "-inf" else if (kotlin.math.abs(mDb) < 0.35) "0.0 dB" else String.format("%+.1f dB", mDb)
            HorizontalDivider(color = WalnutBright.copy(alpha = 0.55f))
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(10.dp))
                    .background(Color(0xFF1D241E))
                    .border(1.8.dp, if (masterOn) AmberTape else NordRed, RoundedCornerShape(10.dp))
                    .padding(horizontal = 9.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Box(
                    modifier = Modifier
                        .width(btnWidth)
                        .height(btnHeight)
                        .clip(RoundedCornerShape(9.dp))
                        .background(if (masterOn) AmberTape else NordRed)
                        .border(2.dp, if (masterOn) LcdText else Color.White.copy(alpha = 0.6f), RoundedCornerShape(9.dp))
                        .clickable {
                            haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                            conn.sendCommand("mmute")
                        },
                    contentAlignment = Alignment.Center
                ) {
                    Text(
                        text = if (masterOn) "MST" else "MUTE",
                        color = if (masterOn) Color.Black else Color.White,
                        fontWeight = FontWeight.ExtraBold,
                        fontSize = if (big) 16.sp else 14.sp
                    )
                }

                Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(5.dp)) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text("MASTER OUTPUT", color = LcdText, fontWeight = FontWeight.ExtraBold, fontSize = if (big) 15.sp else 13.sp)
                        Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                            Box(
                                modifier = Modifier
                                    .clip(RoundedCornerShape(5.dp))
                                    .background(CardDark)
                                    .border(1.dp, WalnutBright, RoundedCornerShape(5.dp))
                                    .clickable {
                                        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                        conn.sendCommand("mvol", "91", "", forceSend = true)
                                    }
                                    .padding(horizontal = 8.dp, vertical = 4.dp)
                            ) {
                                Text("0 dB", color = AmberTape, fontWeight = FontWeight.ExtraBold, fontSize = 11.sp)
                            }
                            Text(
                                text = mDbLabel,
                                color = if (masterOn) LcdText else Color(0xFFFF8F87),
                                fontFamily = FontFamily.Monospace,
                                fontWeight = FontWeight.ExtraBold,
                                fontSize = if (big) 14.sp else 12.sp
                            )
                        }
                    }
                    FatStageFader(
                        value = stage.masterVol / 100f,
                        accent = AmberTape,
                        enabled = masterOn,
                        height = if (big) 48.dp else 40.dp,
                        showUnityTick = true,
                        onChange = { f ->
                            val pct = (f * 100f).toInt().coerceIn(0, 100)
                            conn.sendCommand("mvol", pct.toString(), "", throttleKey = "mvol")
                        },
                        onChangeFinished = { f ->
                            val pct = (f * 100f).toInt().coerceIn(0, 100)
                            conn.sendCommand("mvol", pct.toString(), "", forceSend = true)
                        }
                    )
                }
            }
        }
    }
}

@Composable
private fun SimpleLiveFxCard(
    stage: StageState,
    conn: StageConnectionManager,
    columns: Int,
    big: Boolean = true,
    onSwitchToFullFx: () -> Unit
) {
    val haptic = LocalHapticFeedback.current
    // 4 Core Live FX modules with big touch-friendly FatStageFaders (Reverb, Delay, Mod/Chorus, Drive)
    val liveModules = listOf(
        Triple(4, "REVERB", listOf(10 to "MIX", 13 to "HIGHCUT", 9 to "DECAY")),
        Triple(3, "DELAY", listOf(8 to "MIX", 12 to "LOPASS", 7 to "FDBK")),
        Triple(0, "MOD / CHORUS", listOf(1 to "DEPTH", 0 to "RATE")),
        Triple(1, "AMP / DRIVE", listOf(2 to "DRIVE", 3 to "TONE"))
    )
    val sliderHeight = if (big) 34.dp else 28.dp

    ConsoleCard(
        title = "LIVE EFFECTS  (SIMPLE STAGE CONTROLS)",
        topAccent = NordRed,
        headerExtra = {
            StageTogglePill("ALL 6 FX ▸", false, AmberTape) { onSwitchToFullFx() }
        }
    ) {
        Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
            liveModules.chunked(columns).forEach { rowItems ->
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    rowItems.forEach { (m, label, knobs) ->
                        val on = stage.fxOn.getOrElse(m) { false }
                        val accent = FxColors[m]
                        val activePreset = stage.fxNames.getOrElse(m) { label }

                        Column(
                            modifier = Modifier
                                .weight(1f)
                                .clip(RoundedCornerShape(10.dp))
                                .background(if (on) HeaderBg else CardDark)
                                .border(1.3.dp, if (on) accent.copy(alpha = 0.78f) else WalnutEdge, RoundedCornerShape(10.dp))
                                .padding(10.dp),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            // Giant 1-Tap ON / OFF Header
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.SpaceBetween
                            ) {
                                Text(
                                    text = label,
                                    color = if (on) CreamText else MutedCream,
                                    fontWeight = FontWeight.ExtraBold,
                                    fontSize = 13.sp
                                )
                                Box(
                                    modifier = Modifier
                                        .widthIn(min = 82.dp)
                                        .height(46.dp)
                                        .clip(RoundedCornerShape(8.dp))
                                        .background(if (on) accent else Color(0xFF3E1C1B))
                                        .border(1.8.dp, if (on) Color.White.copy(alpha = 0.65f) else NordRed, RoundedCornerShape(8.dp))
                                        .clickable {
                                            haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                            conn.sendCommand("fxon", m.toString())
                                        },
                                    contentAlignment = Alignment.Center
                                ) {
                                    Text(
                                        text = if (on) "ON" else "OFF",
                                        color = if (on) Color.Black else Color(0xFFFFB2AC),
                                        fontWeight = FontWeight.ExtraBold,
                                        fontSize = 15.sp
                                    )
                                }
                            }

                            // Clean < Preset / Plugin > selector
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(7.dp))
                                    .background(BgDeepForest)
                                    .border(1.dp, WalnutEdge, RoundedCornerShape(7.dp)),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Box(
                                    modifier = Modifier
                                        .clickable {
                                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                            conn.sendCommand("fxprev", m.toString())
                                        }
                                        .padding(horizontal = 12.dp, vertical = 8.dp)
                                ) { Text("<", color = AmberTape, fontWeight = FontWeight.Bold, fontSize = 14.sp) }

                                Text(
                                    text = activePreset,
                                    color = if (on) LcdText else MutedCream,
                                    fontWeight = FontWeight.SemiBold,
                                    fontSize = 12.sp,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                    modifier = Modifier.weight(1f)
                                )

                                Box(
                                    modifier = Modifier
                                        .clickable {
                                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                            conn.sendCommand("fxnext", m.toString())
                                        }
                                        .padding(horizontal = 12.dp, vertical = 8.dp)
                                ) { Text(">", color = AmberTape, fontWeight = FontWeight.Bold, fontSize = 14.sp) }
                            }

                            // Touch-Friendly FatStageFaders (zero skinny sliders!)
                            knobs.forEach { (knobIdx, paramLabel) ->
                                val pct = stage.fxVals.getOrElse(knobIdx) { 50 }
                                Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                                    Row(
                                        modifier = Modifier.fillMaxWidth(),
                                        horizontalArrangement = Arrangement.SpaceBetween
                                    ) {
                                        Text(paramLabel, color = MutedCream, fontFamily = FontFamily.Monospace, fontWeight = FontWeight.Bold, fontSize = 11.sp)
                                        Text("$pct%", color = if (on) accent else MutedCream, fontFamily = FontFamily.Monospace, fontWeight = FontWeight.Bold, fontSize = 11.sp)
                                    }
                                    FatStageFader(
                                        value = pct / 100f,
                                        accent = accent,
                                        enabled = on,
                                        height = sliderHeight,
                                        onChange = { f ->
                                            val p = (f * 100f).toInt().coerceIn(0, 100)
                                            conn.sendCommand("fxval", knobIdx.toString(), p.toString(), throttleKey = "fx_$knobIdx")
                                        },
                                        onChangeFinished = { f ->
                                            val p = (f * 100f).toInt().coerceIn(0, 100)
                                            conn.sendCommand("fxval", knobIdx.toString(), p.toString(), forceSend = true)
                                        }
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
private fun NordFxRackCard(
    stage: StageState,
    conn: StageConnectionManager,
    columns: Int,
    onSwitchToSimpleFx: () -> Unit = {}
) {
    val haptic = LocalHapticFeedback.current
    // Knob index mapping matching LivePerformanceComponent.h fxval[0..13] (includes H-Delay LoPass & Valhalla HighCut!)
    val knobSpecs = listOf(
        listOf(0 to "RATE", 1 to "DEPTH"),                       // 0: Modulation
        listOf(2 to "DRIVE", 3 to "TONE"),                       // 1: Amp / Drive
        listOf(4 to "LOW", 5 to "MID", 6 to "HIGH"),             // 2: Stage EQ
        listOf(7 to "FDBK", 12 to "LOPASS", 8 to "MIX"),         // 3: Delay (Waves H-Delay LoPass)
        listOf(9 to "DECAY", 13 to "HIGHCUT", 10 to "MIX"),      // 4: Reverb (Valhalla HighCut)
        listOf(11 to "COMP")                                     // 5: Compressor
    )

    ConsoleCard(
        title = "FULL 6-MODULE FX RACK  (MY PLUGINS)",
        topAccent = NordRed,
        headerExtra = {
            StageTogglePill("SIMPLE FX", true, AmberTape) { onSwitchToSimpleFx() }
        }
    ) {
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
                            verticalArrangement = Arrangement.spacedBy(6.dp)
                        ) {
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.SpaceBetween
                            ) {
                                Text(
                                    text = FxTitles[m],
                                    color = if (on) CreamText else MutedCream,
                                    fontWeight = FontWeight.ExtraBold,
                                    fontSize = 11.sp
                                )
                                Box(
                                    modifier = Modifier
                                        .widthIn(min = 72.dp)
                                        .height(40.dp)
                                        .clip(RoundedCornerShape(7.dp))
                                        .background(if (on) accent else Color(0xFF3E1C1B))
                                        .border(1.5.dp, if (on) Color.White.copy(alpha = 0.55f) else NordRed, RoundedCornerShape(7.dp))
                                        .clickable {
                                            haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                            conn.sendCommand("fxon", m.toString())
                                        },
                                    contentAlignment = Alignment.Center
                                ) {
                                    Text(
                                        text = if (on) "ON" else "OFF",
                                        color = if (on) Color.Black else Color(0xFFFFB2AC),
                                        fontWeight = FontWeight.ExtraBold,
                                        fontSize = 13.sp
                                    )
                                }
                            }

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

                            // FatStageFader replaces tiny Material Slider for smooth glass control!
                            knobSpecs[m].forEach { (knobIdx, label) ->
                                val pct = stage.fxVals.getOrElse(knobIdx) { 50 }
                                Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                                    Row(
                                        modifier = Modifier.fillMaxWidth(),
                                        horizontalArrangement = Arrangement.SpaceBetween
                                    ) {
                                        Text(label, color = MutedCream, fontFamily = FontFamily.Monospace, fontSize = 10.sp)
                                        Text("$pct%", color = if (on) accent else MutedCream, fontFamily = FontFamily.Monospace, fontSize = 10.sp)
                                    }
                                    FatStageFader(
                                        value = pct / 100f,
                                        accent = accent,
                                        enabled = on,
                                        height = 26.dp,
                                        onChange = { f ->
                                            val p = (f * 100f).toInt().coerceIn(0, 100)
                                            conn.sendCommand("fxval", knobIdx.toString(), p.toString(), throttleKey = "fx_$knobIdx")
                                        },
                                        onChangeFinished = { f ->
                                            val p = (f * 100f).toInt().coerceIn(0, 100)
                                            conn.sendCommand("fxval", knobIdx.toString(), p.toString(), forceSend = true)
                                        }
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
    onSelectScenario: (RemoteLayoutConfig) -> Unit,
    onOpenCustomLayout: () -> Unit,
    onConnectBle: () -> Unit,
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
                .widthIn(max = 780.dp)
                .fillMaxWidth()
                .clip(RoundedCornerShape(16.dp))
                .background(CardBg)
                .border(1.5.dp, WalnutBright, RoundedCornerShape(16.dp))
                .padding(20.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp)
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Column {
                    Text("Prosody Remote", color = LcdText, fontWeight = FontWeight.ExtraBold, fontSize = 24.sp)
                    Text("Choose Your Live Stage Scenario  |  Bluetooth Zero-Wi-Fi", color = MutedCream, fontSize = 12.sp)
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    StageActionButton("CUSTOMIZE", HeaderBg, AmberTape) { onOpenCustomLayout() }
                    StageActionButton("CLOSE", CardDark, CreamText) { onDismiss() }
                }
            }

            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(2.dp)
                    .background(Brush.horizontalGradient(listOf(WalnutEdge, AmberTape, WalnutEdge)))
            )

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
                            text = "${stage.songTitle}  |  ${stage.bpm} BPM  |  ${stage.songKey}  |  $chartsCount Charts",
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

            // 4 Scenario Launch Cards (2x2 Grid)
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                RemoteLaunchCard(
                    title = "KEYS LIVE  (SIMPLE)",
                    subtitle = "Clean & spacious: Scenes A/B, Songs & Presets, 4 Big Layer Faders + 4 Core Live FX (No Tracks clutter)",
                    accent = AmberTape,
                    modifier = Modifier.weight(1f)
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onSelectScenario(BuiltInScenarios[0])
                }
                RemoteLaunchCard(
                    title = "WORSHIP + DRONE",
                    subtitle = "Scenes, Presets, 4 Layer Faders, Simple Live FX + Tonic Drone Pad (Warm/Ambient/Shimmer + Fade)",
                    accent = CyanAccent,
                    modifier = Modifier.weight(1f)
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onSelectScenario(BuiltInScenarios[1])
                }
            }

            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                RemoteLaunchCard(
                    title = "CHARTS + KEYS",
                    subtitle = "Split-Screen PDF Music Stand (auto-flips with Songs!) + Scenes, Presets, Layers & Quick FX",
                    accent = EmeraldAccent,
                    modifier = Modifier.weight(1f)
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onSelectScenario(BuiltInScenarios[2])
                }
                RemoteLaunchCard(
                    title = "FULL RIG + TRACKS",
                    subtitle = "Everything live: Backing Tracks Play/Click/Sections, All 6 FX Modules, 8 Macros & Drone",
                    accent = PurpleAccent,
                    modifier = Modifier.weight(1f)
                ) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onSelectScenario(BuiltInScenarios[3])
                }
            }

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
                    Text("Show scenario picker on startup", color = MutedCream, fontSize = 12.sp)
                }
                Text("Tap LAYOUT in the top bar anytime to switch or customize", color = MutedCream.copy(alpha = 0.7f), fontSize = 11.sp)
            }
        }
    }
}

@Composable
private fun ScenarioLayoutDialog(
    current: RemoteLayoutConfig,
    prefs: android.content.SharedPreferences,
    onApply: (RemoteLayoutConfig) -> Unit,
    onOpenHub: () -> Unit,
    onDismiss: () -> Unit
) {
    val haptic = LocalHapticFeedback.current
    var draft by remember(current) { mutableStateOf(current) }
    var savedSlotMsg by remember { mutableStateOf("") }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = CardBg,
        title = {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text("Live Scenarios & Custom Layout", color = LcdText, fontWeight = FontWeight.ExtraBold, fontSize = 18.sp)
                StageActionButton("HUB", CardDark, MutedCream) { onOpenHub() }
            }
        },
        text = {
            Column(
                modifier = Modifier.verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Text("1-TAP SCENARIOS", color = AmberTape, fontWeight = FontWeight.ExtraBold, fontSize = 11.sp)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    BuiltInScenarios.take(2).forEach { sc ->
                        StageTogglePill(sc.scenarioName, draft.scenarioId == sc.scenarioId, AmberTape, Modifier.weight(1f)) {
                            haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                            draft = sc
                            onApply(sc)
                        }
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    BuiltInScenarios.drop(2).forEach { sc ->
                        StageTogglePill(sc.scenarioName, draft.scenarioId == sc.scenarioId, CyanAccent, Modifier.weight(1f)) {
                            haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                            draft = sc
                            onApply(sc)
                        }
                    }
                }

                // 2 Saved Custom User Slots (My Rig 1 / My Rig 2)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    StageTogglePill("LOAD MY RIG 1", draft.scenarioId == "my_rig_1", EmeraldAccent, Modifier.weight(1f)) {
                        val loaded = loadLayoutConfig(prefs, "slot_rig_1", draft.copy(scenarioId = "my_rig_1", scenarioName = "MY RIG 1"))
                        draft = loaded
                        onApply(loaded)
                        savedSlotMsg = "Loaded My Rig 1"
                    }
                    StageTogglePill("LOAD MY RIG 2", draft.scenarioId == "my_rig_2", PurpleAccent, Modifier.weight(1f)) {
                        val loaded = loadLayoutConfig(prefs, "slot_rig_2", draft.copy(scenarioId = "my_rig_2", scenarioName = "MY RIG 2"))
                        draft = loaded
                        onApply(loaded)
                        savedSlotMsg = "Loaded My Rig 2"
                    }
                }

                HorizontalDivider(color = WalnutEdge)
                Text("SHOW / HIDE PANELS (LIVE PREVIEW)", color = AmberTape, fontWeight = FontWeight.ExtraBold, fontSize = 11.sp)

                fun togglePanel(updater: (RemoteLayoutConfig) -> RemoteLayoutConfig) {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    val next = updater(draft).copy(scenarioId = "custom", scenarioName = "CUSTOM")
                    draft = next
                    onApply(next)
                }

                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    StageTogglePill("SCENES A/B", draft.showScenes, CyanAccent, Modifier.weight(1f)) {
                        togglePanel { it.copy(showScenes = !it.showScenes) }
                    }
                    StageTogglePill("SONGS & PRESETS", draft.showSongsPatches, AmberTape, Modifier.weight(1f)) {
                        togglePanel { it.copy(showSongsPatches = !it.showSongsPatches) }
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    StageTogglePill("4 LAYER FADERS", draft.showLayers, EmeraldAccent, Modifier.weight(1f)) {
                        togglePanel { it.copy(showLayers = !it.showLayers) }
                    }
                    StageTogglePill("TONIC DRONE", draft.showDrone, CyanAccent, Modifier.weight(1f)) {
                        togglePanel { it.copy(showDrone = !it.showDrone) }
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    StageTogglePill("SIMPLE LIVE FX (4)", draft.showSimpleFx && !draft.showFullFx, NordRed, Modifier.weight(1f)) {
                        togglePanel { it.copy(showSimpleFx = !(it.showSimpleFx && !it.showFullFx), showFullFx = false) }
                    }
                    StageTogglePill("FULL FX RACK (6)", draft.showFullFx, NordRed, Modifier.weight(1f)) {
                        togglePanel { it.copy(showFullFx = !it.showFullFx, showSimpleFx = false) }
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    StageTogglePill("BACKING TRACKS", draft.showTracks, PlayGreen, Modifier.weight(1f)) {
                        togglePanel { it.copy(showTracks = !it.showTracks) }
                    }
                    StageTogglePill("8 MACROS", draft.showMacros, PurpleAccent, Modifier.weight(1f)) {
                        togglePanel { it.copy(showMacros = !it.showMacros) }
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    StageTogglePill("PDF CHORD SPLIT", draft.showChartsSplit, CyanAccent, Modifier.weight(1f)) {
                        togglePanel { it.copy(showChartsSplit = !it.showChartsSplit) }
                    }
                    StageTogglePill("BIG STAGE FADERS", draft.bigStageMode, AmberTape, Modifier.weight(1f)) {
                        togglePanel { it.copy(bigStageMode = !it.bigStageMode) }
                    }
                }

                HorizontalDivider(color = WalnutEdge)
                Text("SAVE THIS CUSTOM LAYOUT TO A SLOT", color = AmberTape, fontWeight = FontWeight.ExtraBold, fontSize = 11.sp)
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    StageActionButton("SAVE → MY RIG 1", Color(0xFF1F4E3D), Color.White) {
                        val toSave = draft.copy(scenarioId = "my_rig_1", scenarioName = "MY RIG 1")
                        saveLayoutConfig(prefs, "slot_rig_1", toSave)
                        draft = toSave
                        onApply(toSave)
                        savedSlotMsg = "Saved to My Rig 1!"
                    }
                    StageActionButton("SAVE → MY RIG 2", Color(0xFF3E2D59), Color.White) {
                        val toSave = draft.copy(scenarioId = "my_rig_2", scenarioName = "MY RIG 2")
                        saveLayoutConfig(prefs, "slot_rig_2", toSave)
                        draft = toSave
                        onApply(toSave)
                        savedSlotMsg = "Saved to My Rig 2!"
                    }
                }
                if (savedSlotMsg.isNotEmpty()) {
                    Text(savedSlotMsg, color = EmeraldAccent, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                }
            }
        },
        confirmButton = {
            TextButton(onClick = onDismiss) { Text("Done", color = AmberTape, fontWeight = FontWeight.Bold) }
        }
    )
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
    onAutoDiscoverWifi: ((String) -> Unit) -> Unit,
    onConnectHttp: (String) -> Unit,
    onDismiss: () -> Unit
) {
    var urlText by remember(initialHttpUrl) { mutableStateOf(initialHttpUrl) }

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

                // Fallback: Auto-Find Wi-Fi Mac (UDP 8768) or USB-C Cable
                Text("2. WI-FI AUTO-FIND / USB-C FALLBACK", color = AmberTape, fontWeight = FontWeight.Bold, fontSize = 11.sp)
                Button(
                    onClick = { onAutoDiscoverWifi { found -> urlText = found } },
                    colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF234D66)),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text("AUTO-FIND STAGE MAC ON WI-FI", color = Color.White, fontWeight = FontWeight.ExtraBold)
                }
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

// =========================================================================
// F6: COLLAPSIBLE LIVE STAGE CUES & GLOBAL SONG TRANSPOSE BANNER
// =========================================================================
@Composable
private fun StageCuesAndTransposeBanner(
    stage: StageState,
    compact: Boolean,
    onTranspose: (String) -> Unit
) {
    val hasNotes = stage.mdNotes.isNotBlank()
    val hasTranspose = stage.transposeSt != 0
    var expanded by remember(stage.songTitle, hasNotes) { mutableStateOf(hasNotes || hasTranspose) }
    val haptic = LocalHapticFeedback.current

    val trLabel = when {
        stage.transposeSt > 0 -> "+${stage.transposeSt} st"
        stage.transposeSt < 0 -> "${stage.transposeSt} st"
        else -> "0 st"
    }

    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 8.dp, vertical = 3.dp)
            .clip(RoundedCornerShape(8.dp))
            .background(if (hasNotes || hasTranspose) Color(0xFF19221D) else Color(0xFF131A16))
            .border(
                width = 1.dp,
                color = if (hasNotes || hasTranspose) AmberTape.copy(alpha = 0.55f) else WalnutEdge.copy(alpha = 0.6f),
                shape = RoundedCornerShape(8.dp)
            )
            .clickable { expanded = !expanded }
            .padding(horizontal = 10.dp, vertical = if (expanded) 7.dp else 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Box(
            modifier = Modifier
                .clip(RoundedCornerShape(4.dp))
                .background(if (hasNotes) AmberTape.copy(alpha = 0.22f) else WalnutEdge.copy(alpha = 0.45f))
                .padding(horizontal = 6.dp, vertical = 2.dp)
        ) {
            Text(
                text = if (expanded) "CUES ▾" else "CUES ▸",
                color = if (hasNotes) LcdText else MutedCream,
                fontWeight = FontWeight.ExtraBold,
                fontSize = 10.sp
            )
        }

        Text(
            text = if (hasNotes) stage.mdNotes else "No MD cues set for ${stage.songTitle} (edit in Prosody Stage Menu)",
            color = if (hasNotes) CreamText else MutedCream.copy(alpha = 0.7f),
            fontSize = if (compact) 11.sp else 13.sp,
            fontWeight = if (hasNotes) FontWeight.SemiBold else FontWeight.Normal,
            maxLines = if (expanded) 3 else 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f)
        )

        // 1-Tap Global Song Transpose (shifts Keys + Drone Key together on Mac Stage!)
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            Box(
                modifier = Modifier
                    .clip(RoundedCornerShape(5.dp))
                    .background(Color(0xFF23302A))
                    .border(1.dp, WalnutBright.copy(alpha = 0.7f), RoundedCornerShape(5.dp))
                    .clickable {
                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        onTranspose("-1")
                    }
                    .padding(horizontal = 8.dp, vertical = 4.dp)
            ) {
                Text("-1", color = CreamText, fontWeight = FontWeight.ExtraBold, fontSize = 11.sp)
            }
            Box(
                modifier = Modifier
                    .clip(RoundedCornerShape(5.dp))
                    .background(if (hasTranspose) AmberTape.copy(alpha = 0.28f) else Color(0xFF151C19))
                    .border(1.dp, if (hasTranspose) AmberTape else WalnutEdge, RoundedCornerShape(5.dp))
                    .clickable {
                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        onTranspose("0")
                    }
                    .padding(horizontal = 8.dp, vertical = 4.dp)
            ) {
                Text(
                    text = "TR $trLabel",
                    color = if (hasTranspose) LcdText else MutedCream,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    fontSize = 11.sp
                )
            }
            Box(
                modifier = Modifier
                    .clip(RoundedCornerShape(5.dp))
                    .background(Color(0xFF23302A))
                    .border(1.dp, WalnutBright.copy(alpha = 0.7f), RoundedCornerShape(5.dp))
                    .clickable {
                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        onTranspose("+1")
                    }
                    .padding(horizontal = 8.dp, vertical = 4.dp)
            ) {
                Text("+1", color = CreamText, fontWeight = FontWeight.ExtraBold, fontSize = 11.sp)
            }
        }
    }
}
