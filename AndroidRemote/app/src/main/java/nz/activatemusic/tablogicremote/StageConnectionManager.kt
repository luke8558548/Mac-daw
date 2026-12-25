package nz.activatemusic.tablogicremote

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ParcelUuid
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.io.ByteArrayOutputStream
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.HttpURLConnection
import java.net.InetAddress
import java.net.URL
import java.net.URLEncoder
import org.json.JSONObject
import java.util.UUID

/**
 * Dual-transport stage controller link:
 *  1. Primary: Bluetooth Low Energy (BLE GATT) — ZERO Wi-Fi required!
 *     Connects directly to TabLogic Live on macOS with high connection priority (~10ms).
 *  2. Fallback: USB-C (adb reverse / USB tethering) or Local Hotspot HTTP (port 8765).
 */
@SuppressLint("MissingPermission")
class StageConnectionManager(private val context: Context) {

    companion object {
        val SERVICE_UUID: UUID = UUID.fromString("7A810001-4C55-4B45-4441-574C49564500")
        val CMD_CHAR_UUID: UUID = UUID.fromString("7A810002-4C55-4B45-4441-574C49564500")
        val STATE_CHAR_UUID: UUID = UUID.fromString("7A810003-4C55-4B45-4441-574C49564500")
        val CCCD_UUID: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")
    }

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private val mainHandler = Handler(Looper.getMainLooper())

    private val _mode = MutableStateFlow(TransportMode.BLUETOOTH_BLE)
    val mode: StateFlow<TransportMode> = _mode.asStateFlow()

    private val _connected = MutableStateFlow(false)
    val connected: StateFlow<Boolean> = _connected.asStateFlow()

    private val _scanning = MutableStateFlow(false)
    val scanning: StateFlow<Boolean> = _scanning.asStateFlow()

    private val _statusText = MutableStateFlow("Tap Connect (Bluetooth)")
    val statusText: StateFlow<String> = _statusText.asStateFlow()

    private val _discovered = MutableStateFlow<List<DiscoveredBleMac>>(emptyList())
    val discovered: StateFlow<List<DiscoveredBleMac>> = _discovered.asStateFlow()

    private val _httpUrl = MutableStateFlow("http://127.0.0.1:8765")
    val httpUrl: StateFlow<String> = _httpUrl.asStateFlow()

    private val _state = MutableStateFlow(StageState())
    val state: StateFlow<StageState> = _state.asStateFlow()

    private var gatt: BluetoothGatt? = null
    private var cmdChar: BluetoothGattCharacteristic? = null
    private var lastDeviceAddress: String? = null
    private var autoReconnectEnabled = false
    private val rxFrameBuf = ByteArrayOutputStream()
    private var rxInFrame = false
    private var httpPollJob: Job? = null
    private val lastSliderSentAt = HashMap<String, Long>()

    private fun bluetoothAdapter(): BluetoothAdapter? {
        val mgr = context.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager
        return mgr?.adapter
    }

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            val dev = result.device ?: return
            val name = result.scanRecord?.deviceName ?: dev.name ?: ""
            val hasSvc = result.scanRecord?.serviceUuids?.any { it.uuid == SERVICE_UUID } == true
            if (!hasSvc && !name.contains("Prosody", ignoreCase = true) && !name.contains("TabLogic", ignoreCase = true)) return

            val displayName = name.ifBlank { "Prosody Stage (Mac)" }
            val current = _discovered.value.toMutableList()
            val idx = current.indexOfFirst { it.address == dev.address }
            val entry = DiscoveredBleMac(displayName, dev.address, result.rssi)
            if (idx >= 0) current[idx] = entry else current.add(entry)
            _discovered.value = current.sortedByDescending { it.rssi }

            // Auto-connect immediately to the first matching Mac when scanning!
            if (gatt == null && !_connected.value) {
                stopBleScan()
                connectToBleDevice(dev)
            }
        }

        override fun onScanFailed(errorCode: Int) {
            _scanning.value = false
            _statusText.value = "BLE Scan failed ($errorCode)"
        }
    }

    fun startBleScanAndConnect() {
        _mode.value = TransportMode.BLUETOOTH_BLE
        stopHttpPolling()
        val adapter = bluetoothAdapter()
        if (adapter == null || !adapter.isEnabled) {
            _statusText.value = "Turn on Bluetooth on tablet"
            return
        }
        disconnectBle(disableAutoReconnect = false)
        _discovered.value = emptyList()
        _scanning.value = true
        _statusText.value = "Scanning for Prosody Stage..."
        autoReconnectEnabled = true

        try {
            val scanner = adapter.bluetoothLeScanner
            val filters = listOf(
                ScanFilter.Builder().setServiceUuid(ParcelUuid(SERVICE_UUID)).build()
            )
            val settings = ScanSettings.Builder()
                .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
                .build()
            scanner?.startScan(filters, settings, scanCallback)

            mainHandler.postDelayed({
                if (_scanning.value && !_connected.value) {
                    // Fallback broad scan in case macOS omits UUID in some scan packets
                    try {
                        scanner?.stopScan(scanCallback)
                        scanner?.startScan(emptyList(), settings, scanCallback)
                    } catch (_: Exception) {}
                }
            }, 3500)

            mainHandler.postDelayed({
                if (_scanning.value && !_connected.value) {
                    stopBleScan()
                    _statusText.value = "Mac not found — open Prosody Stage"
                }
            }, 14000)
        } catch (e: Exception) {
            _scanning.value = false
            _statusText.value = "BLE error: ${e.message ?: "check permission"}"
        }
    }

    fun stopBleScan() {
        _scanning.value = false
        try {
            bluetoothAdapter()?.bluetoothLeScanner?.stopScan(scanCallback)
        } catch (_: Exception) {}
    }

    fun connectToBleAddress(address: String) {
        val adapter = bluetoothAdapter() ?: return
        stopBleScan()
        try {
            connectToBleDevice(adapter.getRemoteDevice(address))
        } catch (e: Exception) {
            _statusText.value = "Connect error: ${e.message}"
        }
    }

    private fun connectToBleDevice(device: BluetoothDevice) {
        lastDeviceAddress = device.address
        _statusText.value = "Connecting to ${device.name ?: "Prosody Stage"}..."
        gatt = device.connectGatt(context, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
    }

    fun disconnectBle(disableAutoReconnect: Boolean = true) {
        if (disableAutoReconnect) autoReconnectEnabled = false
        stopBleScan()
        cmdChar = null
        try {
            gatt?.disconnect()
            gatt?.close()
        } catch (_: Exception) {}
        gatt = null
        _connected.value = false
        if (disableAutoReconnect && _mode.value == TransportMode.BLUETOOTH_BLE) {
            _statusText.value = "Disconnected"
        }
    }

    private val gattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                _connected.value = true
                _statusText.value = "Connected via Bluetooth"
                rxInFrame = false
                rxFrameBuf.reset()
                g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH)
                g.requestMtu(512)
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                _connected.value = false
                cmdChar = null
                try { g.close() } catch (_: Exception) {}
                if (gatt == g) gatt = null
                _statusText.value = if (autoReconnectEnabled) "Reconnecting BLE..." else "Disconnected"
                if (autoReconnectEnabled && _mode.value == TransportMode.BLUETOOTH_BLE) {
                    mainHandler.postDelayed({
                        if (autoReconnectEnabled && !_connected.value) {
                            startBleScanAndConnect()
                        }
                    }, 2200)
                }
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            g.discoverServices()
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            val svc = g.getService(SERVICE_UUID)
            if (svc == null) {
                _statusText.value = "TabLogic BLE service missing"
                return
            }
            cmdChar = svc.getCharacteristic(CMD_CHAR_UUID)
            val stateChar = svc.getCharacteristic(STATE_CHAR_UUID)
            if (stateChar != null) {
                g.setCharacteristicNotification(stateChar, true)
                val cccd = stateChar.getDescriptor(CCCD_UUID)
                if (cccd != null) {
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                        g.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
                    } else {
                        @Suppress("DEPRECATION")
                        cccd.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
                        @Suppress("DEPRECATION")
                        g.writeDescriptor(cccd)
                    }
                }
            }
            _statusText.value = "BLE Live Synced"
            mainHandler.postDelayed({ sendCommand("sync") }, 350)
        }

        override fun onCharacteristicChanged(
            g: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray
        ) {
            if (characteristic.uuid == STATE_CHAR_UUID) handleIncomingBleChunk(value)
        }

        @Suppress("DEPRECATION")
        @Deprecated("Legacy API < 33")
        override fun onCharacteristicChanged(g: BluetoothGatt, characteristic: BluetoothGattCharacteristic) {
            if (characteristic.uuid == STATE_CHAR_UUID) {
                characteristic.value?.let { handleIncomingBleChunk(it) }
            }
        }
    }

    private fun handleIncomingBleChunk(bytes: ByteArray) {
        for (b in bytes) {
            when (b.toInt()) {
                0x02 -> { // STX: start of new state snapshot
                    rxFrameBuf.reset()
                    rxInFrame = true
                }
                0x03 -> { // ETX: snapshot complete
                    if (rxInFrame) {
                        val json = rxFrameBuf.toString("UTF-8")
                        _state.value = StageState.fromJson(json, _state.value)
                        rxFrameBuf.reset()
                        rxInFrame = false
                    }
                }
                else -> {
                    if (rxInFrame && rxFrameBuf.size() < 16384) {
                        rxFrameBuf.write(b.toInt())
                    }
                }
            }
        }
    }

    // =========================================================================
    // USB-C / LOCAL WI-FI HTTP FALLBACK
    // =========================================================================
    /** Broadcasts UDP discovery ping on port 8768 to auto-find Prosody Stage on Wi-Fi (zero IP typing!). */
    fun discoverStageMacAndConnect(onFound: ((String) -> Unit)? = null) {
        disconnectBle(disableAutoReconnect = true)
        _mode.value = TransportMode.USB_OR_WIFI_HTTP
        _statusText.value = "Scanning Wi-Fi for Prosody Stage..."
        scope.launch {
            val found = discoverStageMacViaUdp(850)
            if (found != null) {
                _httpUrl.value = found
                _statusText.value = "Found Stage Mac: $found"
                onFound?.invoke(found)
                connectHttp(found)
            } else {
                _statusText.value = "No Stage Mac replied on Wi-Fi"
            }
        }
    }

    private fun discoverStageMacViaUdp(timeoutMs: Int = 650): String? {
        var sock: DatagramSocket? = null
        return try {
            sock = DatagramSocket().apply {
                broadcast = true
                soTimeout = timeoutMs
            }
            val msg = "PROSODY_STAGE_DISCOVER".toByteArray(Charsets.UTF_8)
            sock.send(DatagramPacket(msg, msg.size, InetAddress.getByName("255.255.255.255"), 8768))
            val buf = ByteArray(512)
            val rx = DatagramPacket(buf, buf.size)
            sock.receive(rx)
            val reply = String(rx.data, 0, rx.length, Charsets.UTF_8).trim()
            val senderIp = rx.address?.hostAddress ?: return null
            if (reply.contains("Prosody Stage")) {
                val port = try { JSONObject(reply).optInt("port", 8765) } catch (_: Exception) { 8765 }
                "http://$senderIp:$port"
            } else null
        } catch (_: Exception) {
            null
        } finally {
            try { sock?.close() } catch (_: Exception) {}
        }
    }

    fun connectHttp(baseUrl: String) {
        disconnectBle(disableAutoReconnect = true)
        val clean = baseUrl.trim().trimEnd('/')
        _httpUrl.value = clean
        _mode.value = TransportMode.USB_OR_WIFI_HTTP
        _statusText.value = "Connecting to $clean..."
        stopHttpPolling()
        httpPollJob = scope.launch {
            while (isActive && _mode.value == TransportMode.USB_OR_WIFI_HTTP) {
                try {
                    val conn = (URL("$clean/api/state").openConnection() as HttpURLConnection).apply {
                        connectTimeout = 1500
                        readTimeout = 1500
                    }
                    if (conn.responseCode == 200) {
                        val text = conn.inputStream.bufferedReader().use { it.readText() }
                        _state.value = StageState.fromJson(text, _state.value)
                        _connected.value = true
                        _statusText.value = "USB-C / Wi-Fi Synced"
                    } else {
                        _connected.value = false
                    }
                    conn.disconnect()
                } catch (_: Exception) {
                    _connected.value = false
                    _statusText.value = "Waiting for $clean..."
                }
                delay(500)
            }
        }
    }

    private fun stopHttpPolling() {
        httpPollJob?.cancel()
        httpPollJob = null
    }

    // =========================================================================
    // SEND STAGE COMMANDS (OPTIMISTIC UI + INSTANT BLE / HTTP DISPATCH)
    // =========================================================================
    fun sendCommand(cmd: String, arg1: String = "", arg2: String = "", throttleKey: String? = null, forceSend: Boolean = false) {
        applyOptimisticUpdate(cmd, arg1, arg2)

        if (throttleKey != null && !forceSend) {
            val now = System.currentTimeMillis()
            val prev = lastSliderSentAt[throttleKey] ?: 0L
            if (now - prev < 35L) return
            lastSliderSentAt[throttleKey] = now
        }

        if (_mode.value == TransportMode.BLUETOOTH_BLE) {
            val g = gatt ?: return
            val c = cmdChar ?: return
            val line = buildString {
                append(cmd)
                if (arg1.isNotEmpty()) { append(':'); append(arg1) }
                if (arg2.isNotEmpty()) { append(':'); append(arg2) }
            }
            val payload = line.toByteArray(Charsets.UTF_8)
            try {
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                    g.writeCharacteristic(c, payload, BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE)
                } else {
                    @Suppress("DEPRECATION")
                    c.writeType = BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
                    @Suppress("DEPRECATION")
                    c.value = payload
                    @Suppress("DEPRECATION")
                    g.writeCharacteristic(c)
                }
            } catch (_: Exception) {}
        } else {
            val base = _httpUrl.value
            scope.launch {
                try {
                    val qs = "c=${URLEncoder.encode(cmd, "UTF-8")}&a=${URLEncoder.encode(arg1, "UTF-8")}&b=${URLEncoder.encode(arg2, "UTF-8")}"
                    val conn = (URL("$base/api/cmd?$qs").openConnection() as HttpURLConnection).apply {
                        connectTimeout = 1000
                        readTimeout = 1000
                    }
                    conn.responseCode
                    conn.disconnect()
                } catch (_: Exception) {}
            }
        }
    }

    private fun applyOptimisticUpdate(cmd: String, a1: String, a2: String) {
        val cur = _state.value
        _state.value = when (cmd) {
            "play" -> cur.copy(playing = !cur.playing)
            "stop" -> cur.copy(playing = false)
            "click" -> cur.copy(clickOn = !cur.clickOn)
            "loop" -> cur.copy(loopOn = !cur.loopOn)
            "scene" -> cur.copy(sceneMode = a1.toIntOrNull() ?: cur.sceneMode)
            "sec" -> cur.copy(activeSec = a1.toIntOrNull() ?: cur.activeSec)
            "song" -> {
                val idx = a1.toIntOrNull() ?: cur.songIdx
                cur.copy(songIdx = idx, songTitle = cur.songs.getOrElse(idx) { cur.songTitle })
            }
            "patch" -> {
                val idx = a1.toIntOrNull() ?: cur.patchIdx
                cur.copy(patchIdx = idx)
            }
            "layer" -> {
                val idx = a1.toIntOrNull() ?: -1
                if (idx in 0..3) cur.copy(layerOn = cur.layerOn.toMutableList().also { it[idx] = !it[idx] }) else cur
            }
            "lvol" -> {
                val idx = a1.toIntOrNull() ?: -1
                val v = a2.toIntOrNull() ?: 80
                if (idx in 0..3) cur.copy(layerVols = cur.layerVols.toMutableList().also { it[idx] = v }) else cur
            }
            "fxon" -> {
                val idx = a1.toIntOrNull() ?: -1
                if (idx in 0..5) cur.copy(fxOn = cur.fxOn.toMutableList().also { it[idx] = !it[idx] }) else cur
            }
            "fxval" -> {
                val idx = a1.toIntOrNull() ?: -1
                val v = a2.toIntOrNull() ?: 50
                if (idx in 0..11) cur.copy(fxVals = cur.fxVals.toMutableList().also { it[idx] = v }) else cur
            }
            "macro" -> {
                val idx = a1.toIntOrNull() ?: -1
                val v = a2.toIntOrNull() ?: 50
                if (idx in 0..7) cur.copy(macros = cur.macros.toMutableList().also { it[idx] = v }) else cur
            }
            "droneToggle" -> cur.copy(droneOn = !cur.droneOn)
            "droneKey" -> cur.copy(droneKey = a1.toIntOrNull() ?: cur.droneKey, droneOn = true)
            "droneQuick" -> cur.copy(droneQuick = a1.toIntOrNull() ?: cur.droneQuick)
            "droneFilter" -> cur.copy(droneFilter = a1.toIntOrNull() ?: cur.droneFilter)
            "droneVol" -> cur.copy(droneVol = a1.toIntOrNull() ?: cur.droneVol)
            "bpm" -> cur.copy(bpm = a1.toIntOrNull() ?: cur.bpm)
            else -> cur
        }
    }

    fun release() {
        stopHttpPolling()
        disconnectBle(disableAutoReconnect = true)
    }
}
