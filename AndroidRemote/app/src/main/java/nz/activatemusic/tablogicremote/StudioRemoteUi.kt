package nz.activatemusic.tablogicremote

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectVerticalDragGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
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
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.roundToInt

// Botanical Analog Studio Palette (matches Prosody Studio on macOS)
private val StBgForest    = Color(0xFF101513)
private val StCardBg      = Color(0xFF1A221F)
private val StCardDark    = Color(0xFF131917)
private val StHeaderBg    = Color(0xFF202A25)
private val StWalnutEdge  = Color(0xFF5D4631)
private val StWalnutHi    = Color(0xFF8A6845)
private val StAmber       = Color(0xFFCFAC77)
private val StLcd         = Color(0xFFF3D08D)
private val StCream       = Color(0xFFEBE5D5)
private val StMuted       = Color(0xFFA7A090)
private val StGreen       = Color(0xFF519824)
private val StEmerald     = Color(0xFF46C77C)
private val StRed         = Color(0xFFC83C34)
private val StCyan        = Color(0xFF46B5D8)
private val StPurple      = Color(0xFF9B66E0)
private val StOrange      = Color(0xFFE08B3E)

private enum class StudioSubTab { MIXER, EDITOR, BOOTH }
private enum class MixerBankFilter { ALL, BANK1, BANK2, MIDI, AUDIO }
private enum class EditorTool { DRAW, MOVE, ERASE }

private fun trackIconGlyph(iconKey: String): String = when (iconKey.lowercase()) {
    "drums", "kick", "snare", "hihat", "percussion", "drummachine" -> "🥁"
    "bass", "upright_bass", "synth_bass" -> "🎸"
    "acoustic_guitar", "electric_guitar", "guitar_amp", "ukulele" -> "🎸"
    "piano", "electric_piano", "organ", "midi" -> "🎹"
    "synth", "pad" -> "🎛"
    "vocal_mic", "stage_mic", "choir", "podcast" -> "🎙"
    "strings", "cello" -> "🎻"
    "brass", "sax", "woodwind" -> "🎺"
    "reverb", "delay", "fx" -> "✨"
    "bus", "stack" -> "🔀"
    else -> "〰"
}

private fun parseTrackColor(hex: String): Color {
    return try {
        val clean = hex.removePrefix("#")
        val v = clean.toLong(16)
        if (clean.length == 6) Color((0xFF000000L or v).toInt()) else Color(v.toInt())
    } catch (_: Exception) {
        StCyan
    }
}

private fun velocityColor(vel: Int): Color = when {
    vel < 48  -> Color(0xFF3A86E8) // pp: Studio Blue
    vel < 76  -> Color(0xFF33C7A8) // mp: Teal / Emerald
    vel < 104 -> Color(0xFFE6B640) // f: Golden Amber
    else      -> Color(0xFFEA4C43) // ff: Vivid Red
}

private fun midiPitchName(pitch: Int): String {
    val names = arrayOf("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
    return "${names[((pitch % 12) + 12) % 12]}${(pitch / 12) - 1}"
}

private fun isBlackKey(pitch: Int): Boolean {
    val pc = ((pitch % 12) + 12) % 12
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10
}

private fun magneticDbSnap(rawDb: Float): Float {
    val clamped = rawDb.coerceIn(-60f, 6f)
    if (abs(clamped - 0f) < 1.15f) return 0f
    for (mark in floatArrayOf(-6f, -12f, -24f)) {
        if (abs(clamped - mark) < 0.75f) return mark
    }
    return (clamped * 10f).roundToInt() / 10f
}

private fun formatDb(db: Float): String = when {
    db <= -59.5f -> "-inf"
    db > 0.05f   -> "+${String.format("%.1f", db)}"
    else         -> String.format("%.1f", db)
}

@Composable
fun StudioRemoteRoot(
    studioConn: StudioConnectionManager,
    compact: Boolean
) {
    val session by studioConn.session.collectAsState()
    val connected by studioConn.connected.collectAsState()
    val status by studioConn.statusText.collectAsState()
    val savedUrl by studioConn.baseUrl.collectAsState()

    var activeTab by remember { mutableStateOf(StudioSubTab.MIXER) }
    var showConnectDialog by remember { mutableStateOf(false) }
    var showManifestDetails by remember { mutableStateOf(false) }
    var dismissedWarningKey by remember { mutableStateOf("") }

    val hasManifestAlert = session.manifestWarnings.isNotEmpty() || session.undeclaredDifferences > 0
    val warningKey = "${session.undeclaredDifferences}:${session.manifestWarnings.joinToString("|")}"

    Column(modifier = Modifier.fillMaxSize().background(StBgForest)) {
        // Top Studio Transport & Sub-Tab Bar
        StudioTransportHeader(
            session = session,
            connected = connected,
            status = status,
            activeTab = activeTab,
            compact = compact,
            onSelectTab = { activeTab = it },
            onCmd = { c, a, b, d, e -> studioConn.sendCommand(c, a, b, d, e) },
            onOpenConnect = { showConnectDialog = true }
        )

        // Argus Verified Manifest Warning Banner (surfaces raw fallback / missing stems / undeclared diffs cleanly)
        if (hasManifestAlert && dismissedWarningKey != warningKey) {
            val isError = session.undeclaredDifferences > 0
            val bannerAccent = if (isError) StRed else StAmber
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(bannerAccent.copy(alpha = 0.16f))
                    .border(0.8.dp, bannerAccent.copy(alpha = 0.55f))
                    .clickable { showManifestDetails = true }
                    .padding(horizontal = 10.dp, vertical = 5.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Text(
                    text = if (isError) "⚠ VERIFY DIFF (${session.undeclaredDifferences})"
                           else "⚠ ${session.manifestWarnings.size} SYNC WARNING(S) • ${session.manifestStemType.uppercase()}",
                    color = bannerAccent,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold
                )
                Text(
                    text = session.manifestWarnings.firstOrNull() ?: "Tap for verification details",
                    color = StCream,
                    fontSize = 11.sp,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                Text(
                    text = "DISMISS",
                    color = StMuted,
                    fontSize = 10.sp,
                    fontWeight = FontWeight.SemiBold,
                    modifier = Modifier.clickable { dismissedWarningKey = warningKey }
                )
            }
        }

        if (showManifestDetails) {
            AlertDialog(
                onDismissRequest = { showManifestDetails = false },
                containerColor = StCardBg,
                titleContentColor = StLcd,
                textContentColor = StCream,
                title = {
                    Text(
                        text = "Session Manifest (${session.manifestStemType})",
                        fontWeight = FontWeight.Bold,
                        fontSize = 15.sp
                    )
                },
                text = {
                    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        Text(
                            text = "Undeclared Differences: ${session.undeclaredDifferences}",
                            color = if (session.undeclaredDifferences == 0) StEmerald else StRed,
                            fontWeight = FontWeight.SemiBold,
                            fontSize = 12.sp
                        )
                        session.manifestWarnings.forEach { w ->
                            Text(text = "• $w", color = StCream, fontSize = 12.sp)
                        }
                    }
                },
                confirmButton = {
                    TextButton(onClick = { showManifestDetails = false }) {
                        Text("OK", color = StAmber, fontWeight = FontWeight.Bold)
                    }
                }
            )
        }

        Box(modifier = Modifier.weight(1f).fillMaxWidth()) {
            when (activeTab) {
                StudioSubTab.MIXER -> StudioMixerScreen(
                    session = session,
                    compact = compact,
                    studioConn = studioConn
                )
                StudioSubTab.EDITOR -> StudioPianoRollScreen(
                    session = session,
                    compact = compact,
                    studioConn = studioConn
                )
                StudioSubTab.BOOTH -> StudioBoothScreen(
                    session = session,
                    compact = compact,
                    studioConn = studioConn
                )
            }
        }
    }

    if (showConnectDialog) {
        StudioConnectDialog(
            currentUrl = savedUrl,
            connected = connected,
            status = status,
            onAutoDiscover = { onFound -> studioConn.discoverNow(onFound) },
            onConnect = { url ->
                studioConn.connectToUrl(url)
                showConnectDialog = false
            },
            onDismiss = { showConnectDialog = false }
        )
    }
}

@Composable
private fun StudioTransportHeader(
    session: StudioSessionState,
    connected: Boolean,
    status: String,
    activeTab: StudioSubTab,
    compact: Boolean,
    onSelectTab: (StudioSubTab) -> Unit,
    onCmd: (String, String, String, String, String) -> Unit,
    onOpenConnect: () -> Unit
) {
    val haptic = LocalHapticFeedback.current
    Column(modifier = Modifier.fillMaxWidth().background(StHeaderBg)) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 8.dp, vertical = 6.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            // MIXER | EDITOR Sub-Tab Capsule
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(8.dp))
                    .background(StCardDark)
                    .border(1.dp, StWalnutEdge, RoundedCornerShape(8.dp))
                    .padding(2.dp),
                horizontalArrangement = Arrangement.spacedBy(2.dp)
            ) {
                StudioPillBtn(
                    text = "MIXER",
                    active = activeTab == StudioSubTab.MIXER,
                    accent = StAmber,
                    onClick = { onSelectTab(StudioSubTab.MIXER) }
                )
                StudioPillBtn(
                    text = "EDITOR",
                    active = activeTab == StudioSubTab.EDITOR,
                    accent = StCyan,
                    onClick = { onSelectTab(StudioSubTab.EDITOR) }
                )
                StudioPillBtn(
                    text = "BOOTH",
                    active = activeTab == StudioSubTab.BOOTH,
                    accent = StRed,
                    onClick = { onSelectTab(StudioSubTab.BOOTH) }
                )
            }

            // Hardware Transport
            StudioIconChip("⏮", false, StCardDark, StCream) {
                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                onCmd("rewind", "", "", "", "")
            }
            StudioIconChip(
                text = if (session.playing) "■" else "▶",
                active = session.playing,
                activeBg = StGreen,
                fg = Color.White
            ) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                onCmd("play", "", "", "", "")
            }
            StudioIconChip(
                text = "●",
                active = session.recording,
                activeBg = StRed,
                fg = if (session.recording) Color.White else StRed
            ) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                onCmd("rec", "", "", "", "")
            }
            if (!compact) {
                StudioPillBtn("LOOP", session.looping, StAmber) { onCmd("loop", "", "", "", "") }
                StudioPillBtn("CLICK", session.clickOn, StEmerald) { onCmd("click", "", "", "", "") }
                StudioPillBtn("✦ CAP", false, StCyan) {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onCmd("captureMidi", "", "", "", "")
                }
                StudioIconChip("↶", false, StCardDark, StMuted) { onCmd("undo", "", "", "", "") }
                StudioIconChip("↷", false, StCardDark, StMuted) { onCmd("redo", "", "", "", "") }
            }

            // Center OLED Bar / Beat / BPM LCD
            Box(
                modifier = Modifier
                    .weight(1f)
                    .clip(RoundedCornerShape(8.dp))
                    .background(Color(0xFF0C120F))
                    .border(1.dp, StWalnutEdge, RoundedCornerShape(8.dp))
                    .padding(horizontal = 10.dp, vertical = 5.dp),
                contentAlignment = Alignment.Center
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Text(
                        text = "${session.bar}.${session.beat}",
                        color = StLcd,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.ExtraBold,
                        fontSize = 15.sp
                    )
                    Text(
                        text = "${session.bpm.roundToInt()} BPM",
                        color = StAmber,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.Bold,
                        fontSize = 12.sp
                    )
                    if (!compact) {
                        Text(
                            text = session.songTitle,
                            color = StCream,
                            fontWeight = FontWeight.SemiBold,
                            fontSize = 12.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                }
            }

            // Connection Status Pill
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(8.dp))
                    .background(if (connected) Color(0xFF1A4633) else StCardDark)
                    .border(1.dp, if (connected) StEmerald else StWalnutHi, RoundedCornerShape(8.dp))
                    .clickable { onOpenConnect() }
                    .padding(horizontal = 10.dp, vertical = 7.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                Box(
                    modifier = Modifier
                        .size(8.dp)
                        .clip(CircleShape)
                        .background(if (connected) StEmerald else StAmber)
                )
                Text(
                    text = if (connected) "STUDIO LIVE" else if (compact) "LINK" else "DEMO · LINK",
                    color = StCream,
                    fontWeight = FontWeight.Bold,
                    fontSize = 11.sp
                )
            }
        }
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(2.dp)
                .background(Brush.horizontalGradient(listOf(StWalnutEdge, StAmber, StWalnutEdge)))
        )
    }
}

// =========================================================================
// 1. LOGIC REMOTE–STYLE TOUCH MIXER CONSOLE (MAIN WINDOW)
// =========================================================================
@Composable
private fun StudioMixerScreen(
    session: StudioSessionState,
    compact: Boolean,
    studioConn: StudioConnectionManager
) {
    val stripW = if (compact) 86.dp else 102.dp
    var bankFilter by remember { mutableStateOf(MixerBankFilter.ALL) }
    val filteredTracks = remember(session.tracks, bankFilter) {
        when (bankFilter) {
            MixerBankFilter.ALL -> session.tracks
            MixerBankFilter.BANK1 -> session.tracks.filter { it.index in 0..7 }
            MixerBankFilter.BANK2 -> session.tracks.filter { it.index >= 8 }
            MixerBankFilter.MIDI -> session.tracks.filter { it.isMidi }
            MixerBankFilter.AUDIO -> session.tracks.filter { !it.isMidi }
        }
    }

    Column(modifier = Modifier.fillMaxSize().padding(8.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        // Bank Jump & Track Filter Strip (effortless navigation on 16+ track church recordings!)
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(8.dp))
                .background(StCardDark)
                .border(1.dp, StWalnutEdge.copy(alpha = 0.7f), RoundedCornerShape(8.dp))
                .padding(horizontal = 8.dp, vertical = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            Text("BANK", color = StAmber, fontWeight = FontWeight.ExtraBold, fontSize = 10.sp)
            StudioPillBtn("ALL (${session.tracks.size})", bankFilter == MixerBankFilter.ALL, StAmber) { bankFilter = MixerBankFilter.ALL }
            StudioPillBtn("1-8", bankFilter == MixerBankFilter.BANK1, StCyan) { bankFilter = MixerBankFilter.BANK1 }
            if (session.tracks.size > 8) {
                StudioPillBtn("9-16+", bankFilter == MixerBankFilter.BANK2, StCyan) { bankFilter = MixerBankFilter.BANK2 }
            }
            StudioPillBtn("MIDI", bankFilter == MixerBankFilter.MIDI, StPurple) { bankFilter = MixerBankFilter.MIDI }
            StudioPillBtn("AUDIO", bankFilter == MixerBankFilter.AUDIO, StEmerald) { bankFilter = MixerBankFilter.AUDIO }

            Spacer(Modifier.weight(1f))

            // Mix Snapshots (A / B / C) + Control Room (MONO / DIM) + Blue J.A.R.V.I.S. Orb!
            StudioPillBtn("A", session.activeMixSnap == 0, StAmber) { studioConn.sendCommand("mixSnap", "0") }
            StudioPillBtn("B", session.activeMixSnap == 1, StAmber) { studioConn.sendCommand("mixSnap", "1") }
            StudioPillBtn("C", session.activeMixSnap == 2, StAmber) { studioConn.sendCommand("mixSnap", "2") }
            StudioPillBtn("MONO", session.masterMono, StOrange) { studioConn.sendCommand("mono") }
            StudioPillBtn("DIM",  session.masterDim,  StCyan)   { studioConn.sendCommand("dim") }

            // Blue J.A.R.V.I.S. Active Orb indicator
            Box(
                modifier = Modifier
                    .size(16.dp)
                    .clip(CircleShape)
                    .background(
                        Brush.radialGradient(
                            if (session.jarvisActive) listOf(Color.White, Color(0xFF4CE8FF), Color(0xFF1496F5))
                            else listOf(Color(0xFF4CE8FF).copy(alpha = 0.45f), Color(0xFF0B3A66))
                        )
                    )
                    .border(1.dp, Color(0xFF4CE8FF).copy(alpha = if (session.jarvisActive) 1f else 0.45f), CircleShape)
            )
        }

        Row(
            modifier = Modifier.weight(1f).fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            // Horizontally scrollable channel strips
            LazyRow(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxHeight(),
                horizontalArrangement = Arrangement.spacedBy(7.dp)
            ) {
                items(filteredTracks, key = { it.index }) { track ->
                MixerChannelStripCard(
                    track = track,
                    selected = track.index == session.selectedTrackIdx,
                    width = stripW,
                    onSelect = { studioConn.sendCommand("sel", track.index.toString()) },
                    onVolChange = { db ->
                        studioConn.sendCommand("tvol", track.index.toString(), String.format("%.1f", db), throttleKey = "tvol_${track.index}")
                    },
                    onVolCommit = { db ->
                        studioConn.sendCommand("tvol", track.index.toString(), String.format("%.1f", db))
                    },
                    onPanChange = { p ->
                        studioConn.sendCommand("tpan", track.index.toString(), String.format("%.2f", p), throttleKey = "tpan_${track.index}")
                    },
                    onSendChange = { slot, db ->
                        studioConn.sendCommand("tsend", track.index.toString(), slot.toString(), String.format("%.1f", db), throttleKey = "ts_${track.index}_$slot")
                    },
                    onMute = { studioConn.sendCommand("tmute", track.index.toString()) },
                    onSolo = { studioConn.sendCommand("tsolo", track.index.toString()) },
                    onArm  = { studioConn.sendCommand("tarm", track.index.toString()) },
                    onMon  = { studioConn.sendCommand("tmon", track.index.toString()) },
                    onToggleEq = { studioConn.sendCommand("teq", track.index.toString()) },
                    onToggleFx = { studioConn.sendCommand("tfx", track.index.toString()) }
                )
            }
        }

        // Pinned Master Output Strip (always reachable on the right!)
        MasterChannelStripCard(
            volDb = session.masterVolDb,
            muted = session.masterMute,
            peakL = session.masterPeakL,
            peakR = session.masterPeakR,
            width = if (compact) 92.dp else 112.dp,
            onVolChange = { db ->
                studioConn.sendCommand("mvol", String.format("%.1f", db), throttleKey = "mvol")
            },
            onVolCommit = { db ->
                studioConn.sendCommand("mvol", String.format("%.1f", db))
            },
            onMute = { studioConn.sendCommand("mmute") }
        )
        }
    }
}

// =========================================================================
// 3. VOCAL / ACOUSTIC BOOTH BIG-BUTTON TRACKING MODE (READABLE ACROSS THE ROOM!)
// =========================================================================
@Composable
private fun StudioBoothScreen(
    session: StudioSessionState,
    compact: Boolean,
    studioConn: StudioConnectionManager
) {
    val haptic = LocalHapticFeedback.current
    val selTrack = session.tracks.getOrNull(session.selectedTrackIdx) ?: session.tracks.firstOrNull()

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(if (compact) 10.dp else 18.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        // Giant Vocal-Booth OLED Display
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(14.dp))
                .background(Color(0xFF0A100D))
                .border(2.dp, if (session.recording) StRed else StWalnutHi, RoundedCornerShape(14.dp))
                .padding(vertical = if (compact) 14.dp else 22.dp, horizontal = 18.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            Text(
                text = if (session.recording) "● RECORDING LIVE" else "${session.songTitle}  ·  ${session.songKey}",
                color = if (session.recording) StRed else StAmber,
                fontWeight = FontWeight.ExtraBold,
                fontSize = if (compact) 13.sp else 16.sp,
                letterSpacing = 1.2.sp
            )
            Text(
                text = "BAR ${session.bar}.${session.beat}",
                color = StLcd,
                fontFamily = FontFamily.Monospace,
                fontWeight = FontWeight.Black,
                fontSize = if (compact) 42.sp else 64.sp
            )
            Text(
                text = "${session.bpm.roundToInt()} BPM   |   TRACK: ${selTrack?.name ?: "None"}",
                color = StCream,
                fontFamily = FontFamily.Monospace,
                fontWeight = FontWeight.Bold,
                fontSize = if (compact) 13.sp else 17.sp
            )
        }

        // Giant Primary Booth Transport Pads (PLAY / RECORD / CAPTURE MIDI)
        Row(
            modifier = Modifier.fillMaxWidth().weight(1f),
            horizontalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            BoothBigPad(
                title = if (session.playing) "■ STOP" else "▶ PLAY",
                subtitle = "Space",
                bg = if (session.playing) Color(0xFF8C6523) else StGreen,
                border = Color.White.copy(alpha = 0.35f),
                modifier = Modifier.weight(1f).fillMaxHeight()
            ) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                studioConn.sendCommand("play")
            }
            BoothBigPad(
                title = if (session.recording) "● REC ON" else "● RECORD",
                subtitle = if (selTrack?.recArm == true) "Armed: ${selTrack.name}" else "Tap to Record",
                bg = if (session.recording) StRed else Color(0xFF5A1D1B),
                border = if (session.recording) Color.White else StRed,
                modifier = Modifier.weight(1.25f).fillMaxHeight()
            ) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                studioConn.sendCommand("rec")
            }
            BoothBigPad(
                title = "✦ CAPTURE",
                subtitle = "Save Played MIDI",
                bg = Color(0xFF1A4354),
                border = StCyan,
                modifier = Modifier.weight(1f).fillMaxHeight()
            ) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                studioConn.sendCommand("captureMidi")
            }
        }

        // Secondary Booth Utility Row (Rewind / Count-In / Click / Loop / Arm / Undo)
        Row(
            modifier = Modifier.fillMaxWidth().height(if (compact) 62.dp else 76.dp),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            BoothSmallPad("⏮ BAR 1", false, StAmber, Modifier.weight(1f)) { studioConn.sendCommand("rewind") }
            BoothSmallPad("1234", session.countInOn, StCyan, Modifier.weight(1f)) { studioConn.sendCommand("countin") }
            BoothSmallPad("CLICK", session.clickOn, StEmerald, Modifier.weight(1f)) { studioConn.sendCommand("click") }
            BoothSmallPad("LOOP", session.looping, StAmber, Modifier.weight(1f)) { studioConn.sendCommand("loop") }
            if (selTrack != null) {
                BoothSmallPad("ARM", selTrack.recArm, StRed, Modifier.weight(1f)) {
                    studioConn.sendCommand("tarm", selTrack.index.toString())
                }
            }
            BoothSmallPad("↶ UNDO", false, StPurple, Modifier.weight(1f)) { studioConn.sendCommand("undo") }
        }
    }
}

@Composable
private fun BoothBigPad(
    title: String,
    subtitle: String,
    bg: Color,
    border: Color,
    modifier: Modifier,
    onClick: () -> Unit
) {
    Column(
        modifier = modifier
            .clip(RoundedCornerShape(14.dp))
            .background(bg)
            .border(2.dp, border, RoundedCornerShape(14.dp))
            .clickable { onClick() }
            .padding(12.dp),
        verticalArrangement = Arrangement.Center,
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        Text(title, color = Color.White, fontWeight = FontWeight.Black, fontSize = 24.sp, textAlign = TextAlign.Center)
        Spacer(Modifier.height(4.dp))
        Text(subtitle, color = Color.White.copy(alpha = 0.8f), fontWeight = FontWeight.SemiBold, fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

@Composable
private fun BoothSmallPad(label: String, active: Boolean, accent: Color, modifier: Modifier, onClick: () -> Unit) {
    Box(
        modifier = modifier
            .fillMaxHeight()
            .clip(RoundedCornerShape(10.dp))
            .background(if (active) accent.copy(alpha = 0.38f) else StCardBg)
            .border(1.5.dp, if (active) accent else StWalnutEdge, RoundedCornerShape(10.dp))
            .clickable { onClick() },
        contentAlignment = Alignment.Center
    ) {
        Text(label, color = if (active) Color.White else StCream, fontWeight = FontWeight.ExtraBold, fontSize = 13.sp)
    }
}

@Composable
private fun MixerChannelStripCard(
    track: StudioTrackState,
    selected: Boolean,
    width: androidx.compose.ui.unit.Dp,
    onSelect: () -> Unit,
    onVolChange: (Float) -> Unit,
    onVolCommit: (Float) -> Unit,
    onPanChange: (Float) -> Unit,
    onSendChange: (Int, Float) -> Unit,
    onMute: () -> Unit,
    onSolo: () -> Unit,
    onArm: () -> Unit,
    onMon: () -> Unit,
    onToggleEq: () -> Unit,
    onToggleFx: () -> Unit
) {
    val tCol = remember(track.colourHex) { parseTrackColor(track.colourHex) }
    val haptic = LocalHapticFeedback.current

    Column(
        modifier = Modifier
            .width(width)
            .fillMaxHeight()
            .clip(RoundedCornerShape(10.dp))
            .background(if (selected) Color(0xFF202D27) else StCardBg)
            .border(if (selected) 2.dp else 1.dp, if (selected) StAmber else StWalnutEdge, RoundedCornerShape(10.dp))
            .padding(6.dp),
        verticalArrangement = Arrangement.spacedBy(5.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        // Color Cap + Track Header (tap to select)
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(6.dp))
                .background(StCardDark)
                .clickable { onSelect() }
        ) {
            Box(modifier = Modifier.fillMaxWidth().height(5.dp).background(tCol))
            Text(
                text = "${trackIconGlyph(track.iconKey)} ${track.index + 1} ${track.name}",
                color = if (selected) StLcd else StCream,
                fontWeight = FontWeight.Bold,
                fontSize = 11.sp,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(horizontal = 5.dp, vertical = 4.dp)
            )
        }

        // Mini Aux Bus 1 (REV) & Bus 2 (DLY) Send Bars
        MiniSendBar("BUS 1", track.send1Db, Color(0xFF36C9B8)) { onSendChange(0, it) }
        MiniSendBar("BUS 2", track.send2Db, Color(0xFFB56EF5)) { onSendChange(1, it) }

        // Per-Track EQ & Audio FX Bypass Chips (instant A/B from the tablet!)
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            MixerPadBtn("EQ", track.eqOn, StCyan, Modifier.weight(1f)) {
                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove); onToggleEq()
            }
            val fxLabel = if (track.fxCount > 0) "FX${track.fxCount}" else "FX"
            MixerPadBtn(fxLabel, track.fxOn, StEmerald, Modifier.weight(1f)) {
                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove); onToggleFx()
            }
        }

        // Pan Bar with Center Detent + Double-Tap Center
        MiniPanBar(track.pan) { onPanChange(it) }

        // Big 2x2 Tactile M / S / R / I Pads
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            MixerPadBtn("M", track.mute, Color(0xFFC28E2C), Modifier.weight(1f)) {
                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove); onMute()
            }
            MixerPadBtn("S", track.solo, StPurple, Modifier.weight(1f)) {
                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove); onSolo()
            }
        }
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            MixerPadBtn("R", track.recArm, StRed, Modifier.weight(1f)) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress); onArm()
            }
            MixerPadBtn("I", track.inputMon, StOrange, Modifier.weight(1f)) {
                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove); onMon()
            }
        }

        // dB LCD Readout
        Text(
            text = "${formatDb(track.volDb)} dB",
            color = if (abs(track.volDb) < 0.15f) StEmerald else if (track.volDb > 0.1f) StRed else StLcd,
            fontFamily = FontFamily.Monospace,
            fontWeight = FontWeight.Bold,
            fontSize = 11.sp
        )

        // Tall Vertical Magnetic Fader + Live Peak Meter
        Row(
            modifier = Modifier.weight(1f).fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(4.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            VerticalMagneticFader(
                volDb = track.volDb,
                accentColor = tCol,
                modifier = Modifier.weight(1f).fillMaxHeight(),
                onDrag = onVolChange,
                onCommit = onVolCommit
            )
            VerticalPeakMeter(
                peak = track.peak,
                modifier = Modifier.width(10.dp).fillMaxHeight().padding(vertical = 8.dp)
            )
        }
    }
}

@Composable
private fun MasterChannelStripCard(
    volDb: Float,
    muted: Boolean,
    peakL: Float,
    peakR: Float,
    width: androidx.compose.ui.unit.Dp,
    onVolChange: (Float) -> Unit,
    onVolCommit: (Float) -> Unit,
    onMute: () -> Unit
) {
    val haptic = LocalHapticFeedback.current
    Column(
        modifier = Modifier
            .width(width)
            .fillMaxHeight()
            .clip(RoundedCornerShape(10.dp))
            .background(Color(0xFF232018))
            .border(2.dp, StAmber, RoundedCornerShape(10.dp))
            .padding(7.dp),
        verticalArrangement = Arrangement.spacedBy(6.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(6.dp))
                .background(StAmber.copy(alpha = 0.22f))
                .border(1.dp, StAmber, RoundedCornerShape(6.dp))
                .padding(vertical = 6.dp),
            contentAlignment = Alignment.Center
        ) {
            Text("STEREO OUT", color = StLcd, fontWeight = FontWeight.ExtraBold, fontSize = 11.sp, letterSpacing = 0.5.sp)
        }

        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(42.dp)
                .clip(RoundedCornerShape(8.dp))
                .background(if (muted) StRed else Color(0xFF214A2D))
                .border(1.5.dp, if (muted) Color(0xFFFF8880) else StEmerald, RoundedCornerShape(8.dp))
                .clickable {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onMute()
                },
            contentAlignment = Alignment.Center
        ) {
            Text(if (muted) "MUTED" else "ACTIVE", color = Color.White, fontWeight = FontWeight.ExtraBold, fontSize = 12.sp)
        }

        Text(
            text = "${formatDb(volDb)} dB",
            color = if (abs(volDb) < 0.15f) StEmerald else StLcd,
            fontFamily = FontFamily.Monospace,
            fontWeight = FontWeight.ExtraBold,
            fontSize = 12.sp
        )

        Row(
            modifier = Modifier.weight(1f).fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(5.dp)
        ) {
            VerticalMagneticFader(
                volDb = volDb,
                accentColor = StAmber,
                modifier = Modifier.weight(1f).fillMaxHeight(),
                onDrag = onVolChange,
                onCommit = onVolCommit
            )
            Row(
                modifier = Modifier.width(18.dp).fillMaxHeight().padding(vertical = 8.dp),
                horizontalArrangement = Arrangement.spacedBy(2.dp)
            ) {
                VerticalPeakMeter(peakL, Modifier.weight(1f).fillMaxHeight())
                VerticalPeakMeter(peakR, Modifier.weight(1f).fillMaxHeight())
            }
        }
    }
}

@Composable
private fun VerticalMagneticFader(
    volDb: Float,
    accentColor: Color,
    modifier: Modifier,
    onDrag: (Float) -> Unit,
    onCommit: (Float) -> Unit
) {
    val haptic = LocalHapticFeedback.current
    var localDb by remember(volDb) { mutableFloatStateOf(volDb) }
    var lastDetent by remember { mutableFloatStateOf(-999f) }

    Box(
        modifier = modifier
            .pointerInput(Unit) {
                detectTapGestures(
                    onDoubleTap = {
                        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                        localDb = 0f
                        onCommit(0f)
                    }
                )
            }
            .pointerInput(Unit) {
                var rawDbAccum = localDb
                detectVerticalDragGestures(
                    onDragStart = { rawDbAccum = localDb },
                    onDragEnd = { onCommit(localDb) },
                    onVerticalDrag = { change, dragAmount ->
                        change.consume()
                        val h = size.height.toFloat().coerceAtLeast(1f)
                        val usable = (h - 32f).coerceAtLeast(1f)
                        // Weighted relative fader drag (0.58x): smooth console feel, never jumps on touch-down!
                        val deltaDb = (-dragAmount * 0.58f / usable) * 66f
                        rawDbAccum = (rawDbAccum + deltaDb).coerceIn(-60f, 6f)
                        val snapped = magneticDbSnap(rawDbAccum)
                        val isDetent = snapped == 0f || snapped == -6f || snapped == -12f || snapped == -24f
                        if (isDetent && snapped != lastDetent) {
                            lastDetent = snapped
                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        } else if (!isDetent) {
                            lastDetent = -999f
                        }
                        localDb = snapped
                        onDrag(snapped)
                    }
                )
            }
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            val pad = 16f
            val usableH = (size.height - pad * 2f).coerceAtLeast(1f)
            val cx = size.width * 0.5f

            fun dbToY(db: Float): Float {
                val n = ((db + 60f) / 66f).coerceIn(0f, 1f)
                return pad + (1f - n) * usableH
            }

            // Recessed groove
            drawRoundRect(
                color = Color(0xFF0A0E0C),
                topLeft = Offset(cx - 4f, pad),
                size = Size(8f, usableH),
                cornerRadius = CornerRadius(4f, 4f)
            )

            // Calibrated dB tick marks (0 dB bold amber!)
            for (mark in floatArrayOf(6f, 0f, -6f, -12f, -24f, -48f)) {
                val my = dbToY(mark)
                val isZero = mark == 0f
                drawLine(
                    color = if (isZero) StAmber else StMuted.copy(alpha = 0.45f),
                    start = Offset(4f, my),
                    end = Offset(size.width - 4f, my),
                    strokeWidth = if (isZero) 2.2f else 1f
                )
            }

            // Active fill
            val thumbY = dbToY(localDb)
            drawRoundRect(
                color = accentColor.copy(alpha = 0.72f),
                topLeft = Offset(cx - 3.5f, thumbY),
                size = Size(7f, (pad + usableH - thumbY).coerceAtLeast(0f)),
                cornerRadius = CornerRadius(3.5f, 3.5f)
            )

            // Sculpted SSL/Logic Fader Cap
            val capW = (size.width - 6f).coerceIn(28f, 46f)
            val capH = 26f
            val capTop = (thumbY - capH * 0.5f).coerceIn(2f, size.height - capH - 2f)
            drawRoundRect(
                color = Color.Black.copy(alpha = 0.45f),
                topLeft = Offset(cx - capW * 0.5f, capTop + 3f),
                size = Size(capW, capH),
                cornerRadius = CornerRadius(6f, 6f)
            )
            drawRoundRect(
                brush = Brush.verticalGradient(listOf(Color(0xFF56635D), Color(0xFF28312D))),
                topLeft = Offset(cx - capW * 0.5f, capTop),
                size = Size(capW, capH),
                cornerRadius = CornerRadius(6f, 6f)
            )
            drawRoundRect(
                color = if (abs(localDb) < 0.15f) StEmerald else StAmber,
                topLeft = Offset(cx - capW * 0.5f, capTop),
                size = Size(capW, capH),
                cornerRadius = CornerRadius(6f, 6f),
                style = Stroke(width = 1.4f)
            )
            drawLine(
                color = StCream,
                start = Offset(cx - capW * 0.34f, capTop + capH * 0.5f),
                end = Offset(cx + capW * 0.34f, capTop + capH * 0.5f),
                strokeWidth = 2.4f
            )
        }
    }
}

@Composable
private fun VerticalPeakMeter(peak: Float, modifier: Modifier) {
    Canvas(modifier = modifier) {
        drawRoundRect(color = Color(0xFF0A0F0D), cornerRadius = CornerRadius(3f, 3f))
        val p = peak.coerceIn(0f, 1f)
        if (p > 0.01f) {
            val h = size.height * p
            drawRoundRect(
                brush = Brush.verticalGradient(
                    colors = listOf(StRed, Color(0xFFE6B640), StEmerald),
                    startY = 0f,
                    endY = size.height
                ),
                topLeft = Offset(1f, size.height - h),
                size = Size((size.width - 2f).coerceAtLeast(1f), h),
                cornerRadius = CornerRadius(2f, 2f)
            )
        }
    }
}

@Composable
private fun MiniSendBar(label: String, gainDb: Float, accent: Color, onChange: (Float) -> Unit) {
    val norm = ((gainDb + 60f) / 66f).coerceIn(0f, 1f)
    var localDb by remember(gainDb) { mutableFloatStateOf(gainDb) }
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(22.dp)
            .clip(RoundedCornerShape(5.dp))
            .background(StCardDark)
            .border(1.dp, StWalnutEdge.copy(alpha = 0.8f), RoundedCornerShape(5.dp))
            .pointerInput(Unit) {
                detectHorizontalDragGestures { change, dragAmount ->
                    change.consume()
                    val deltaDb = (dragAmount * 0.62f / size.width.toFloat().coerceAtLeast(1f)) * 66f
                    localDb = (localDb + deltaDb).coerceIn(-60f, 6f)
                    onChange(localDb)
                }
            }
            .pointerInput(Unit) {
                detectTapGestures(onDoubleTap = {
                    localDb = -60f
                    onChange(-60f)
                })
            },
        contentAlignment = Alignment.CenterStart
    ) {
        if (norm > 0.02f) {
            Box(
                modifier = Modifier
                    .fillMaxHeight()
                    .fillMaxWidth(norm)
                    .background(accent.copy(alpha = 0.42f))
            )
        }
        Row(
            modifier = Modifier.fillMaxWidth().padding(horizontal = 5.dp),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(label, color = StMuted, fontSize = 8.5.sp, fontWeight = FontWeight.Bold)
            Text(
                if (gainDb <= -59f) "OFF" else "${gainDb.roundToInt()}",
                color = if (gainDb > -59f) accent else StMuted.copy(alpha = 0.6f),
                fontFamily = FontFamily.Monospace,
                fontSize = 8.5.sp,
                fontWeight = FontWeight.Bold
            )
        }
    }
}

@Composable
private fun MiniPanBar(pan: Float, onChange: (Float) -> Unit) {
    val haptic = LocalHapticFeedback.current
    var localPan by remember(pan) { mutableFloatStateOf(pan) }
    val panText = when {
        abs(pan) < 0.04f -> "C"
        pan < 0f         -> "L${(abs(pan) * 100).roundToInt()}"
        else             -> "R${(pan * 100).roundToInt()}"
    }
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(24.dp)
            .clip(RoundedCornerShape(5.dp))
            .background(StCardDark)
            .border(1.dp, StWalnutEdge, RoundedCornerShape(5.dp))
            .pointerInput(Unit) {
                detectTapGestures(onDoubleTap = {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    localPan = 0f
                    onChange(0f)
                })
            }
            .pointerInput(Unit) {
                var rawPanAccum = localPan
                detectHorizontalDragGestures(
                    onDragStart = { rawPanAccum = localPan },
                    onHorizontalDrag = { change, dragAmount ->
                        change.consume()
                        val delta = (dragAmount * 0.62f / size.width.toFloat().coerceAtLeast(1f)) * 2f
                        rawPanAccum = (rawPanAccum + delta).coerceIn(-1f, 1f)
                        val snapped = if (abs(rawPanAccum) < 0.08f) 0f else rawPanAccum
                        localPan = snapped
                        onChange(snapped)
                    }
                )
            }
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            val mid = size.width * 0.5f
            val x = ((pan + 1f) * 0.5f) * size.width
            drawLine(StAmber.copy(alpha = 0.5f), Offset(mid, 3f), Offset(mid, size.height - 3f), 1.2f)
            val left = minOf(mid, x)
            drawRect(
                color = StEmerald.copy(alpha = 0.45f),
                topLeft = Offset(left, 3f),
                size = Size(abs(x - mid), size.height - 6f)
            )
            drawCircle(StCream, 4.5f, Offset(x.coerceIn(5f, size.width - 5f), size.height * 0.5f))
        }
        Text(
            text = panText,
            color = StLcd,
            fontFamily = FontFamily.Monospace,
            fontSize = 9.sp,
            fontWeight = FontWeight.Bold,
            modifier = Modifier.align(Alignment.Center)
        )
    }
}

@Composable
private fun MixerPadBtn(label: String, active: Boolean, onColor: Color, modifier: Modifier, onClick: () -> Unit) {
    Box(
        modifier = modifier
            .height(38.dp)
            .clip(RoundedCornerShape(6.dp))
            .background(if (active) onColor else StCardDark)
            .border(1.dp, if (active) Color.White.copy(alpha = 0.6f) else StWalnutEdge, RoundedCornerShape(6.dp))
            .clickable { onClick() },
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = label,
            color = if (active) Color.White else StMuted,
            fontWeight = FontWeight.ExtraBold,
            fontSize = 12.sp
        )
    }
}

// =========================================================================
// 2. LOGIC PRO FOR IPAD–STYLE TOUCH PIANO ROLL EDITOR
// =========================================================================
@Composable
private fun StudioPianoRollScreen(
    session: StudioSessionState,
    compact: Boolean,
    studioConn: StudioConnectionManager
) {
    val haptic = LocalHapticFeedback.current
    val density = LocalDensity.current

    var activeTool by remember { mutableStateOf(EditorTool.DRAW) }
    var gridBeats by remember { mutableFloatStateOf(0.25f) } // 1/16 default
    var pxPerBeat by remember { mutableFloatStateOf(if (compact) 58f else 84f) }
    var rowH by remember { mutableFloatStateOf(if (compact) 24f else 28f) }
    var scrollBeat by remember { mutableFloatStateOf(0f) }
    var topPitch by remember { mutableIntStateOf(76) } // E5 at top -> C3..E5 right away!
    var showVelLane by remember { mutableStateOf(true) }
    var selectedNoteIdx by remember { mutableIntStateOf(-1) }

    Column(modifier = Modifier.fillMaxSize().padding(8.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        // Track selector strip + Editor Toolbar
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(9.dp))
                .background(StCardBg)
                .border(1.dp, StWalnutEdge, RoundedCornerShape(9.dp))
                .padding(horizontal = 8.dp, vertical = 6.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            // Tool Segmented Capsule: DRAW | MOVE | ERASE
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(7.dp))
                    .background(StCardDark)
                    .border(1.dp, StWalnutEdge, RoundedCornerShape(7.dp))
                    .padding(2.dp),
                horizontalArrangement = Arrangement.spacedBy(2.dp)
            ) {
                StudioPillBtn("✎ DRAW",  activeTool == EditorTool.DRAW,  StEmerald) { activeTool = EditorTool.DRAW }
                StudioPillBtn("✥ MOVE",  activeTool == EditorTool.MOVE,  StCyan)    { activeTool = EditorTool.MOVE }
                StudioPillBtn("✕ ERASE", activeTool == EditorTool.ERASE, StRed)     { activeTool = EditorTool.ERASE }
            }

            // Grid Division
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(7.dp))
                    .background(StCardDark)
                    .padding(2.dp),
                horizontalArrangement = Arrangement.spacedBy(2.dp)
            ) {
                StudioPillBtn("1/4",  gridBeats == 1.0f,  StAmber) { gridBeats = 1.0f }
                StudioPillBtn("1/8",  gridBeats == 0.5f,  StAmber) { gridBeats = 0.5f }
                StudioPillBtn("1/16", gridBeats == 0.25f, StAmber) { gridBeats = 0.25f }
            }

            // Pro Functions
            StudioPillBtn("Q QUANT", false, StGreen) {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                studioConn.sendCommand("quantize", gridBeats.toString())
            }
            if (!compact) {
                StudioPillBtn("LEGATO", false, StPurple) { studioConn.sendCommand("legato") }
                StudioPillBtn("HUMAN", false, StOrange)  { studioConn.sendCommand("humanize") }
            }
            StudioPillBtn("-OCT", false, StMuted) { studioConn.sendCommand("transpose", "-12") }
            StudioPillBtn("+OCT", false, StMuted) { studioConn.sendCommand("transpose", "12") }
            StudioPillBtn("VEL", showVelLane, StAmber) { showVelLane = !showVelLane }

            Spacer(Modifier.weight(1f))

            if (!compact) {
                // H-Zoom quick controls
                StudioIconChip("−", false, StCardDark, StCream) { pxPerBeat = (pxPerBeat * 0.8f).coerceIn(36f, 160f) }
                StudioIconChip("+", false, StCardDark, StCream) { pxPerBeat = (pxPerBeat * 1.25f).coerceIn(36f, 160f) }
                Text(
                    text = session.clipName.ifBlank { "MIDI Clip" },
                    color = StLcd,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis
                )
            }
        }

        // Quick Track Selector Row
        LazyRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            itemsIndexed(session.tracks) { _, tr ->
                val isSel = tr.index == session.selectedTrackIdx
                val col = parseTrackColor(tr.colourHex)
                Box(
                    modifier = Modifier
                        .clip(RoundedCornerShape(7.dp))
                        .background(if (isSel) col.copy(alpha = 0.26f) else StCardDark)
                        .border(if (isSel) 1.6.dp else 1.dp, if (isSel) col else StWalnutEdge, RoundedCornerShape(7.dp))
                        .clickable { studioConn.sendCommand("sel", tr.index.toString()) }
                        .padding(horizontal = 10.dp, vertical = 5.dp)
                ) {
                    Text(
                        text = "${tr.index + 1}. ${tr.name}",
                        color = if (isSel) Color.White else StMuted,
                        fontSize = 11.sp,
                        fontWeight = if (isSel) FontWeight.Bold else FontWeight.Medium
                    )
                }
            }
        }

        // Main Piano Roll: Left Auditionable Keyboard + Touch Canvas Grid
        val keyW = 54.dp
        val rowHPx = with(density) { rowH.dp.toPx() }
        val pxPerBeatPx = with(density) { pxPerBeat.dp.toPx() }

        Row(
            modifier = Modifier
                .weight(1f)
                .fillMaxWidth()
                .clip(RoundedCornerShape(10.dp))
                .background(Color(0xFF0E1411))
                .border(1.dp, StWalnutEdge, RoundedCornerShape(10.dp))
        ) {
            // Auditionable Left Piano Keyboard
            Box(
                modifier = Modifier
                    .width(keyW)
                    .fillMaxHeight()
                    .background(Color(0xFF151C19))
                    .pointerInput(topPitch, rowHPx) {
                        detectTapGestures { offset ->
                            val rowIdx = floor(offset.y / rowHPx).toInt()
                            val pitch = (topPitch - rowIdx).coerceIn(24, 108)
                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                            studioConn.sendCommand("previewNote", pitch.toString(), "106")
                        }
                    }
            ) {
                Canvas(modifier = Modifier.fillMaxSize()) {
                    val visibleRows = (size.height / rowHPx).toInt() + 2
                    for (r in 0 until visibleRows) {
                        val pitch = topPitch - r
                        if (pitch < 24 || pitch > 108) continue
                        val y = r * rowHPx
                        val black = isBlackKey(pitch)
                        drawRect(
                            color = if (black) Color(0xFF1A201D) else Color(0xFFDCD6C6),
                            topLeft = Offset(0f, y),
                            size = Size(if (black) size.width * 0.68f else size.width, rowHPx - 1f)
                        )
                        if (pitch % 12 == 0) {
                            drawLine(StAmber, Offset(0f, y + rowHPx - 1f), Offset(size.width, y + rowHPx - 1f), 1.5f)
                        }
                    }
                }
                // C-octave labels
                Column(modifier = Modifier.fillMaxSize()) {
                    // Overlay labels cleanly on C notes
                }
            }

            // Scrollable / Touch-Editable Piano Roll Canvas
            var draggingNote by remember { mutableStateOf<StudioMidiNote?>(null) }
            var resizingNote by remember { mutableStateOf(false) }
            var dragPitch by remember { mutableIntStateOf(60) }
            var dragStart by remember { mutableFloatStateOf(0f) }
            var dragLen by remember { mutableFloatStateOf(0.5f) }

            Box(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxHeight()
                    .pointerInput(activeTool, gridBeats, scrollBeat, topPitch, session.notes, pxPerBeatPx, rowHPx) {
                        detectTapGestures { pos ->
                            val clickedBeat = scrollBeat + pos.x / pxPerBeatPx
                            val clickedPitch = (topPitch - floor(pos.y / rowHPx).toInt()).coerceIn(24, 108)
                            val hit = session.notes.firstOrNull { n ->
                                n.pitch == clickedPitch && clickedBeat >= n.start && clickedBeat <= n.start + n.len
                            }
                            when (activeTool) {
                                EditorTool.DRAW -> {
                                    if (hit != null) {
                                        selectedNoteIdx = hit.index
                                    } else {
                                        val snappedBeat = (floor(clickedBeat / gridBeats) * gridBeats).coerceAtLeast(0f)
                                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                        studioConn.sendCommand("noteAdd", clickedPitch.toString(), String.format("%.3f", snappedBeat), String.format("%.3f", gridBeats), "104")
                                    }
                                }
                                EditorTool.ERASE -> {
                                    if (hit != null) {
                                        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                        studioConn.sendCommand("noteDel", hit.index.toString())
                                    }
                                }
                                EditorTool.MOVE -> {
                                    selectedNoteIdx = hit?.index ?: -1
                                    if (hit != null) {
                                        studioConn.sendCommand("previewNote", hit.pitch.toString(), hit.vel.toString())
                                    }
                                }
                            }
                        }
                    }
                    .pointerInput(activeTool, gridBeats, scrollBeat, topPitch, session.notes, pxPerBeatPx, rowHPx) {
                        detectDragGestures(
                            onDragStart = { startPos ->
                                val clickedBeat = scrollBeat + startPos.x / pxPerBeatPx
                                val clickedPitch = (topPitch - floor(startPos.y / rowHPx).toInt()).coerceIn(24, 108)
                                val hit = session.notes.firstOrNull { n ->
                                    n.pitch == clickedPitch && clickedBeat >= n.start && clickedBeat <= n.start + n.len
                                }
                                if (hit != null && activeTool == EditorTool.MOVE) {
                                    draggingNote = hit
                                    selectedNoteIdx = hit.index
                                    dragPitch = hit.pitch
                                    dragStart = hit.start
                                    dragLen = hit.len
                                    val noteEndPx = (hit.start + hit.len - scrollBeat) * pxPerBeatPx
                                    resizingNote = (noteEndPx - startPos.x) < 28f
                                } else {
                                    draggingNote = null
                                    resizingNote = false
                                }
                            },
                            onDragEnd = {
                                val dn = draggingNote
                                if (dn != null) {
                                    if (resizingNote) {
                                        studioConn.sendCommand("noteResize", dn.index.toString(), String.format("%.3f", dragLen))
                                    } else {
                                        studioConn.sendCommand("noteMove", dn.index.toString(), dragPitch.toString(), String.format("%.3f", dragStart))
                                    }
                                }
                                draggingNote = null
                                resizingNote = false
                            },
                            onDrag = { change, dragAmount ->
                                change.consume()
                                val dn = draggingNote
                                if (dn != null) {
                                    if (resizingNote) {
                                        val curBeat = scrollBeat + change.position.x / pxPerBeatPx
                                        val rawLen = (curBeat - dn.start).coerceAtLeast(gridBeats)
                                        dragLen = (Math.round(rawLen / gridBeats) * gridBeats).coerceAtLeast(gridBeats)
                                    } else {
                                        val curBeat = scrollBeat + change.position.x / pxPerBeatPx
                                        val curPitch = (topPitch - floor(change.position.y / rowHPx).toInt()).coerceIn(24, 108)
                                        dragPitch = curPitch
                                        dragStart = (Math.round(curBeat / gridBeats) * gridBeats).coerceAtLeast(0f)
                                    }
                                } else {
                                    // Pan piano roll canvas smoothly!
                                    scrollBeat = (scrollBeat - dragAmount.x / pxPerBeatPx).coerceIn(0f, 64f)
                                    if (abs(dragAmount.y) > rowHPx * 0.45f) {
                                        val step = if (dragAmount.y > 0f) 1 else -1
                                        topPitch = (topPitch + step).coerceIn(42, 104)
                                    }
                                }
                            }
                        )
                    }
            ) {
                Canvas(modifier = Modifier.fillMaxSize()) {
                    val visibleRows = (size.height / rowHPx).toInt() + 2
                    for (r in 0 until visibleRows) {
                        val pitch = topPitch - r
                        if (pitch < 24 || pitch > 108) continue
                        val y = r * rowHPx
                        val black = isBlackKey(pitch)
                        drawRect(
                            color = if (black) Color(0xFF101714) else Color(0xFF161F1B),
                            topLeft = Offset(0f, y),
                            size = Size(size.width, rowHPx)
                        )
                        drawLine(
                            color = if (pitch % 12 == 0) StAmber.copy(alpha = 0.25f) else Color(0xFF23302A),
                            start = Offset(0f, y + rowHPx),
                            end = Offset(size.width, y + rowHPx),
                            strokeWidth = if (pitch % 12 == 0) 1.2f else 0.7f
                        )
                    }

                    // Vertical Bar / Beat / Grid lines
                    val totalVisibleBeats = (size.width / pxPerBeatPx) + 2f
                    val firstBeat = floor(scrollBeat).toInt()
                    val lastBeat = firstBeat + totalVisibleBeats.toInt()
                    for (b in firstBeat..lastBeat) {
                        val x = (b - scrollBeat) * pxPerBeatPx
                        val isBar = b % 4 == 0
                        drawLine(
                            color = if (isBar) StAmber.copy(alpha = 0.40f) else Color(0xFF24332C),
                            start = Offset(x, 0f),
                            end = Offset(x, size.height),
                            strokeWidth = if (isBar) 1.6f else 0.9f
                        )
                        if (gridBeats < 1f) {
                            var sub = gridBeats
                            while (sub < 0.99f) {
                                val sx = (b + sub - scrollBeat) * pxPerBeatPx
                                drawLine(Color(0xFF1B2621), Offset(sx, 0f), Offset(sx, size.height), 0.6f)
                                sub += gridBeats
                            }
                        }
                    }

                    // Draw Velocity-Coloured MIDI Notes
                    for (n in session.notes) {
                        val isDraggingThis = draggingNote?.index == n.index
                        val p = if (isDraggingThis) dragPitch else n.pitch
                        val st = if (isDraggingThis) dragStart else n.start
                        val ln = if (isDraggingThis) dragLen else n.len
                        val row = topPitch - p
                        val y = row * rowHPx + 2f
                        if (y + rowHPx < 0f || y > size.height) continue
                        val x = (st - scrollBeat) * pxPerBeatPx
                        val w = (ln * pxPerBeatPx).coerceAtLeast(10f)
                        if (x + w < 0f || x > size.width) continue

                        val col = velocityColor(n.vel)
                        val isSel = n.index == selectedNoteIdx
                        drawRoundRect(
                            color = col,
                            topLeft = Offset(x, y),
                            size = Size(w - 1.5f, rowHPx - 4f),
                            cornerRadius = CornerRadius(5f, 5f)
                        )
                        drawRoundRect(
                            color = if (isSel) Color.White else Color.White.copy(alpha = 0.32f),
                            topLeft = Offset(x, y),
                            size = Size(w - 1.5f, rowHPx - 4f),
                            cornerRadius = CornerRadius(5f, 5f),
                            style = Stroke(width = if (isSel) 2.2f else 0.9f)
                        )
                    }

                    // Playhead line
                    val phX = (session.playheadBeat - session.clipStartBeat - scrollBeat) * pxPerBeatPx
                    if (phX in 0f..size.width) {
                        drawLine(StAmber, Offset(phX, 0f), Offset(phX, size.height), 2.4f)
                    }
                }
            }
        }

        // Swipeable Bottom Velocity Stalk Lane (Logic Pro for iPad!)
        if (showVelLane) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(86.dp)
                    .clip(RoundedCornerShape(9.dp))
                    .background(StCardDark)
                    .border(1.dp, StWalnutEdge, RoundedCornerShape(9.dp))
            ) {
                Box(
                    modifier = Modifier.width(keyW).fillMaxHeight().background(StHeaderBg),
                    contentAlignment = Alignment.Center
                ) {
                    Text("VEL\n1-127", color = StAmber, fontSize = 10.sp, fontWeight = FontWeight.Bold, textAlign = TextAlign.Center)
                }
                Box(
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                        .pointerInput(session.notes, scrollBeat, pxPerBeatPx) {
                            detectVerticalDragGestures { change, _ ->
                                change.consume()
                                val beat = scrollBeat + change.position.x / pxPerBeatPx
                                val nearest = session.notes.minByOrNull { abs(it.start - beat) }
                                if (nearest != null && abs(nearest.start - beat) < 0.75f) {
                                    val v = ((1f - (change.position.y / size.height.toFloat().coerceAtLeast(1f))) * 126f + 1f)
                                        .roundToInt().coerceIn(1, 127)
                                    studioConn.sendCommand("noteVel", nearest.index.toString(), v.toString(), throttleKey = "nvel_${nearest.index}")
                                }
                            }
                        }
                        .pointerInput(session.notes, scrollBeat, pxPerBeatPx) {
                            detectTapGestures { pos ->
                                val beat = scrollBeat + pos.x / pxPerBeatPx
                                val nearest = session.notes.minByOrNull { abs(it.start - beat) }
                                if (nearest != null && abs(nearest.start - beat) < 0.75f) {
                                    val v = ((1f - (pos.y / size.height.toFloat().coerceAtLeast(1f))) * 126f + 1f)
                                        .roundToInt().coerceIn(1, 127)
                                    studioConn.sendCommand("noteVel", nearest.index.toString(), v.toString())
                                }
                            }
                        }
                ) {
                    Canvas(modifier = Modifier.fillMaxSize()) {
                        drawLine(StWalnutEdge.copy(alpha = 0.4f), Offset(0f, size.height * 0.5f), Offset(size.width, size.height * 0.5f), 1f)
                        for (n in session.notes) {
                            val x = (n.start - scrollBeat) * pxPerBeatPx + 6f
                            if (x < 0f || x > size.width) continue
                            val topY = (1f - n.vel / 127f) * (size.height - 14f) + 7f
                            val col = velocityColor(n.vel)
                            drawLine(col, Offset(x, size.height - 4f), Offset(x, topY), 3f)
                            drawCircle(col, 5.5f, Offset(x, topY))
                            drawCircle(Color.White.copy(alpha = 0.75f), 2.2f, Offset(x, topY))
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun StudioConnectDialog(
    currentUrl: String,
    connected: Boolean,
    status: String,
    onAutoDiscover: ((String) -> Unit) -> Unit,
    onConnect: (String) -> Unit,
    onDismiss: () -> Unit
) {
    var urlText by remember(currentUrl) { mutableStateOf(currentUrl) }
    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = StCardBg,
        titleContentColor = StLcd,
        textContentColor = StCream,
        title = { Text("Connect to Prosody Studio (Mac)", fontWeight = FontWeight.Bold) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(
                    text = "Status: $status\nTap AUTO-FIND MAC for zero-typing Wi-Fi discovery (UDP 8767), or enter your Mac's local address (port 8766).",
                    fontSize = 12.sp,
                    color = StMuted
                )
                Button(
                    onClick = { onAutoDiscover { found -> urlText = found } },
                    modifier = Modifier.fillMaxWidth(),
                    colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF234D66))
                ) {
                    Text("AUTO-FIND MAC ON WI-FI", color = Color.White, fontWeight = FontWeight.ExtraBold, fontSize = 12.sp)
                }
                OutlinedTextField(
                    value = urlText,
                    onValueChange = { urlText = it },
                    label = { Text("Mac Studio URL (Wi-Fi or USB)") },
                    singleLine = true,
                    colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = StAmber,
                        unfocusedBorderColor = StWalnutEdge,
                        focusedTextColor = StCream,
                        unfocusedTextColor = StCream
                    )
                )
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    StudioPillBtn("LAN (192.168.1.76)", false, StCyan) { urlText = "http://192.168.1.76:8766" }
                    StudioPillBtn("USB (127.0.0.1)", false, StEmerald) { urlText = "http://127.0.0.1:8766" }
                }
            }
        },
        confirmButton = {
            Button(
                onClick = { onConnect(urlText) },
                colors = ButtonDefaults.buttonColors(containerColor = StGreen)
            ) {
                Text(if (connected) "Reconnect" else "Connect", color = Color.White, fontWeight = FontWeight.Bold)
            }
        },
        dismissButton = {
            TextButton(onClick = onDismiss) {
                Text("Close", color = StMuted)
            }
        }
    )
}

@Composable
private fun StudioPillBtn(text: String, active: Boolean, accent: Color, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .clip(RoundedCornerShape(6.dp))
            .background(if (active) accent.copy(alpha = 0.28f) else StCardDark)
            .border(1.dp, if (active) accent else StWalnutEdge.copy(alpha = 0.7f), RoundedCornerShape(6.dp))
            .clickable { onClick() }
            .padding(horizontal = 9.dp, vertical = 6.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = text,
            color = if (active) Color.White else StCream.copy(alpha = 0.85f),
            fontWeight = FontWeight.Bold,
            fontSize = 11.sp
        )
    }
}

@Composable
private fun StudioIconChip(text: String, active: Boolean, activeBg: Color, fg: Color, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .clip(RoundedCornerShape(7.dp))
            .background(if (active) activeBg else StCardDark)
            .border(1.dp, if (active) Color.White.copy(alpha = 0.5f) else StWalnutEdge, RoundedCornerShape(7.dp))
            .clickable { onClick() }
            .padding(horizontal = 10.dp, vertical = 6.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(text = text, color = fg, fontWeight = FontWeight.ExtraBold, fontSize = 13.sp)
    }
}
