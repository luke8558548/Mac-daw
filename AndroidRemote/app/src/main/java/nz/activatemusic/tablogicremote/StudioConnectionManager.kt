package nz.activatemusic.tablogicremote

import android.content.Context
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.HttpURLConnection
import java.net.InetAddress
import java.net.URL
import java.net.URLEncoder
import org.json.JSONObject
import java.util.concurrent.ConcurrentHashMap

/**
 * Low-latency local Wi-Fi / USB HTTP client for Prosody Studio DAW Remote (port 8766).
 * Auto-probes the saved Mac URL, common local Mac LAN IP, and USB (127.0.0.1:8766),
 * with optimistic local UI updates so faders & piano roll gestures feel instant!
 */
class StudioConnectionManager(context: Context) {

    private val prefs = context.getSharedPreferences("prosody_remote_prefs", Context.MODE_PRIVATE)
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    private val _baseUrl = MutableStateFlow(
        prefs.getString("studio_url", "http://192.168.1.76:8766") ?: "http://192.168.1.76:8766"
    )
    val baseUrl: StateFlow<String> = _baseUrl.asStateFlow()

    private val _connected = MutableStateFlow(false)
    val connected: StateFlow<Boolean> = _connected.asStateFlow()

    private val _statusText = MutableStateFlow("Tap Studio Link to connect Mac")
    val statusText: StateFlow<String> = _statusText.asStateFlow()

    private val _session = MutableStateFlow(StudioSessionState.demo())
    val session: StateFlow<StudioSessionState> = _session.asStateFlow()

    private var pollJob: Job? = null
    private var activePolling = false
    private val lastThrottleMs = ConcurrentHashMap<String, Long>()

    fun setPollingEnabled(enabled: Boolean) {
        if (enabled == activePolling) return
        activePolling = enabled
        if (enabled) startPolling() else stopPolling()
    }

    fun connectToUrl(rawUrl: String) {
        val cleaned = normalizeUrl(rawUrl)
        _baseUrl.value = cleaned
        prefs.edit().putString("studio_url", cleaned).apply()
        _statusText.value = "Connecting to $cleaned..."
        if (activePolling) startPolling()
    }

    /** Broadcasts UDP discovery ping on port 8767 to auto-find Prosody Studio on the local Wi-Fi network. */
    fun discoverNow(onFound: ((String) -> Unit)? = null) {
        _statusText.value = "Scanning Wi-Fi for Mac..."
        scope.launch {
            val found = discoverMacViaUdp(850)
            if (found != null) {
                _baseUrl.value = found
                prefs.edit().putString("studio_url", found).apply()
                _statusText.value = "Found Mac: $found"
                onFound?.invoke(found)
                if (activePolling) startPolling()
            } else {
                _statusText.value = "No Mac replied on Wi-Fi (check Studio is open)"
            }
        }
    }

    private fun discoverMacViaUdp(timeoutMs: Int = 600): String? {
        var sock: DatagramSocket? = null
        return try {
            sock = DatagramSocket().apply {
                broadcast = true
                soTimeout = timeoutMs
            }
            val msg = "PROSODY_STUDIO_DISCOVER".toByteArray(Charsets.UTF_8)
            val bcastAddr = InetAddress.getByName("255.255.255.255")
            sock.send(DatagramPacket(msg, msg.size, bcastAddr, 8767))

            val buf = ByteArray(512)
            val rx = DatagramPacket(buf, buf.size)
            sock.receive(rx)
            val reply = String(rx.data, 0, rx.length, Charsets.UTF_8).trim()
            val senderIp = rx.address?.hostAddress ?: return null
            if (reply.contains("Prosody Studio")) {
                val port = try { JSONObject(reply).optInt("port", 8766) } catch (_: Exception) { 8766 }
                "http://$senderIp:$port"
            } else null
        } catch (_: Exception) {
            null
        } finally {
            try { sock?.close() } catch (_: Exception) {}
        }
    }

    private fun normalizeUrl(raw: String): String {
        var u = raw.trim().trimEnd('/')
        if (u.isEmpty()) return "http://192.168.1.76:8766"
        if (!u.startsWith("http://") && !u.startsWith("https://")) {
            u = "http://$u"
        }
        val afterProto = u.substringAfter("://")
        if (!afterProto.contains(":")) {
            u = "$u:8766"
        }
        return u
    }

    private fun startPolling() {
        pollJob?.cancel()
        pollJob = scope.launch {
            var failCount = 0
            val fallbackCandidates = listOf("http://192.168.1.76:8766", "http://127.0.0.1:8766")
            while (isActive && activePolling) {
                val target = _baseUrl.value
                val json = fetchGet("$target/api/state", 650)
                if (json != null && json.startsWith("{")) {
                    failCount = 0
                    _connected.value = true
                    _statusText.value = "Studio Live"
                    _session.value = StudioSessionState.fromJson(json, _session.value)
                    delay(120)
                } else {
                    failCount++
                    if (failCount >= 3) {
                        _connected.value = false
                        _statusText.value = "Demo Mode (Mac offline)"
                        // Auto-discover Mac via UDP (port 8767) & probe fallback candidates gently when offline
                        if (failCount == 3 || failCount % 5 == 0) {
                            val udpFound = discoverMacViaUdp(550)
                            if (udpFound != null) {
                                _baseUrl.value = udpFound
                                prefs.edit().putString("studio_url", udpFound).apply()
                                _statusText.value = "Auto-Found Mac ($udpFound)"
                            } else {
                                for (cand in fallbackCandidates) {
                                    if (cand == target) continue
                                    val probe = fetchGet("$cand/api/ping", 350)
                                    if (probe != null && probe.contains("Prosody Studio")) {
                                        _baseUrl.value = cand
                                        prefs.edit().putString("studio_url", cand).apply()
                                        break
                                    }
                                }
                            }
                        }
                    }
                    delay(if (failCount > 3) 900L else 300L)
                }
            }
        }
    }

    private fun stopPolling() {
        pollJob?.cancel()
        pollJob = null
    }

    fun sendCommand(
        cmd: String,
        a: String = "",
        b: String = "",
        d: String = "",
        e: String = "",
        throttleKey: String? = null
    ) {
        if (throttleKey != null) {
            val now = System.currentTimeMillis()
            val prev = lastThrottleMs[throttleKey] ?: 0L
            if (now - prev < 40L) return
            lastThrottleMs[throttleKey] = now
        }

        // Optimistic local update so Demo mode AND Live mode feel zero-latency!
        applyOptimisticUpdate(cmd, a, b, d, e)

        if (!_connected.value) return
        val base = _baseUrl.value
        scope.launch {
            val sb = StringBuilder("$base/api/cmd?c=${enc(cmd)}")
            if (a.isNotEmpty()) sb.append("&a=${enc(a)}")
            if (b.isNotEmpty()) sb.append("&b=${enc(b)}")
            if (d.isNotEmpty()) sb.append("&d=${enc(d)}")
            if (e.isNotEmpty()) sb.append("&e=${enc(e)}")
            fetchGet(sb.toString(), 650)
        }
    }

    private fun applyOptimisticUpdate(cmd: String, a: String, b: String, d: String, e: String) {
        val cur = _session.value
        when (cmd) {
            "play" -> _session.value = cur.copy(playing = !cur.playing)
            "stop" -> _session.value = cur.copy(playing = false, recording = false)
            "rec" -> _session.value = cur.copy(recording = !cur.recording, playing = !cur.recording || cur.playing)
            "rewind" -> _session.value = cur.copy(bar = 1, beat = 1, playheadBeat = 0f)
            "loop" -> _session.value = cur.copy(looping = !cur.looping)
            "click" -> _session.value = cur.copy(clickOn = !cur.clickOn)
            "sel" -> {
                val idx = a.toIntOrNull() ?: return
                if (idx in cur.tracks.indices) _session.value = cur.copy(selectedTrackIdx = idx)
            }
            "tvol" -> {
                val idx = a.toIntOrNull() ?: return
                val db = b.toFloatOrNull() ?: return
                _session.value = cur.copy(tracks = cur.tracks.map { if (it.index == idx) it.copy(volDb = db) else it })
            }
            "tpan" -> {
                val idx = a.toIntOrNull() ?: return
                val pan = b.toFloatOrNull() ?: return
                _session.value = cur.copy(tracks = cur.tracks.map { if (it.index == idx) it.copy(pan = pan) else it })
            }
            "tmute" -> {
                val idx = a.toIntOrNull() ?: return
                _session.value = cur.copy(tracks = cur.tracks.map { if (it.index == idx) it.copy(mute = !it.mute) else it })
            }
            "tsolo" -> {
                val idx = a.toIntOrNull() ?: return
                _session.value = cur.copy(tracks = cur.tracks.map { if (it.index == idx) it.copy(solo = !it.solo) else it })
            }
            "tarm" -> {
                val idx = a.toIntOrNull() ?: return
                _session.value = cur.copy(tracks = cur.tracks.map { if (it.index == idx) it.copy(recArm = !it.recArm) else it })
            }
            "tmon" -> {
                val idx = a.toIntOrNull() ?: return
                _session.value = cur.copy(tracks = cur.tracks.map { if (it.index == idx) it.copy(inputMon = !it.inputMon) else it })
            }
            "teq" -> {
                val idx = a.toIntOrNull() ?: return
                _session.value = cur.copy(tracks = cur.tracks.map { if (it.index == idx) it.copy(eqOn = !it.eqOn) else it })
            }
            "tfx" -> {
                val idx = a.toIntOrNull() ?: return
                _session.value = cur.copy(tracks = cur.tracks.map { if (it.index == idx) it.copy(fxOn = !it.fxOn) else it })
            }
            "tsend" -> {
                val idx = a.toIntOrNull() ?: return
                val slot = b.toIntOrNull() ?: 0
                val db = d.toFloatOrNull() ?: return
                _session.value = cur.copy(tracks = cur.tracks.map {
                    if (it.index == idx) {
                        if (slot == 0) it.copy(send1Db = db) else it.copy(send2Db = db)
                    } else it
                })
            }
            "mvol" -> {
                val db = a.toFloatOrNull() ?: return
                _session.value = cur.copy(masterVolDb = db, masterMute = db <= -59.5f)
            }
            "mmute" -> {
                val nextMute = !cur.masterMute
                _session.value = cur.copy(masterMute = nextMute, masterVolDb = if (nextMute) -60f else 0f)
            }
            "noteAdd" -> {
                val pitch = a.toIntOrNull() ?: return
                val start = b.toFloatOrNull() ?: return
                val len = d.toFloatOrNull() ?: 0.5f
                val vel = e.toIntOrNull() ?: 100
                val next = cur.notes + StudioMidiNote(cur.notes.size, pitch, start, len, vel)
                _session.value = cur.copy(notes = next)
            }
            "noteMove" -> {
                val ni = a.toIntOrNull() ?: return
                val pitch = b.toIntOrNull() ?: return
                val start = d.toFloatOrNull() ?: return
                _session.value = cur.copy(notes = cur.notes.map { if (it.index == ni) it.copy(pitch = pitch, start = start) else it })
            }
            "noteResize" -> {
                val ni = a.toIntOrNull() ?: return
                val len = b.toFloatOrNull() ?: return
                _session.value = cur.copy(notes = cur.notes.map { if (it.index == ni) it.copy(len = len) else it })
            }
            "noteVel" -> {
                val ni = a.toIntOrNull() ?: return
                val vel = b.toIntOrNull() ?: return
                _session.value = cur.copy(notes = cur.notes.map { if (it.index == ni) it.copy(vel = vel) else it })
            }
            "noteDel" -> {
                val ni = a.toIntOrNull() ?: return
                val filtered = cur.notes.filterNot { it.index == ni }.mapIndexed { idx, n -> n.copy(index = idx) }
                _session.value = cur.copy(notes = filtered)
            }
            "quantize" -> {
                val grid = a.toFloatOrNull()?.coerceAtLeast(0.125f) ?: 0.25f
                _session.value = cur.copy(notes = cur.notes.map {
                    it.copy(start = (Math.round(it.start / grid) * grid).coerceAtLeast(0f))
                })
            }
            "transpose" -> {
                val semi = a.toIntOrNull() ?: return
                _session.value = cur.copy(notes = cur.notes.map {
                    it.copy(pitch = (it.pitch + semi).coerceIn(24, 108))
                })
            }
        }
    }

    private fun enc(v: String): String = try { URLEncoder.encode(v, "UTF-8") } catch (_: Exception) { v }

    private fun fetchGet(urlStr: String, timeoutMs: Int): String? {
        var conn: HttpURLConnection? = null
        return try {
            conn = (URL(urlStr).openConnection() as HttpURLConnection).apply {
                requestMethod = "GET"
                connectTimeout = timeoutMs
                readTimeout = timeoutMs
                useCaches = false
            }
            if (conn.responseCode in 200..299) {
                conn.inputStream.bufferedReader().use { it.readText() }
            } else null
        } catch (_: Exception) {
            null
        } finally {
            try { conn?.disconnect() } catch (_: Exception) {}
        }
    }

    fun release() {
        activePolling = false
        pollJob?.cancel()
        scope.cancel()
    }
}
