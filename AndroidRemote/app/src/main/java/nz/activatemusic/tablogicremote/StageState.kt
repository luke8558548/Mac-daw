package nz.activatemusic.tablogicremote

import org.json.JSONObject

data class StageState(
    val songTitle: String = "Prosody Stage",
    val songKey: String = "G major",
    val bpm: Int = 120,
    val playing: Boolean = false,
    val clickOn: Boolean = false,
    val loopOn: Boolean = false,
    val sceneMode: Int = 0, // 0=Scene A, 1=Scene B, 2=BOTH A+B
    val droneOn: Boolean = false,
    val droneKey: Int = 7,
    val droneQuick: Int = 0,   // 0=Warm, 1=Ambient, 2=Shimmer
    val droneFilter: Int = 78, // 0..100
    val droneVol: Int = 72,    // 0..100
    val droneFadeIn: Int = 30,  // tenths of a second (30 = 3.0s)
    val droneFadeOut: Int = 50, // tenths of a second (50 = 5.0s)
    val liveChord: String = "",
    val songIdx: Int = 0,
    val songs: List<String> = listOf("Sunday Opener"),
    val patchIdx: Int = 0,
    val patches: List<String> = listOf("1. Intro / Verse Piano", "2. Chorus Piano + Pad", "3. Big Bridge Swell"),
    val sections: List<String> = listOf("Intro", "Verse", "Chorus", "Bridge"),
    val activeSec: Int = 0,
    val activeLayers: Int = 4,
    val layerOn: List<Boolean> = listOf(true, false, false, false, false, false, false, false),
    val layerVols: List<Int> = listOf(91, 85, 85, 85, 85, 85, 85, 85),
    val layerNames: List<String> = listOf(
        "1. MAIN PIANO", "2. WARM PAD", "3. SYNTH LEAD", "4. SUB / BASS",
        "5. E-PIANO", "6. STRINGS", "7. ORGAN", "8. EXTRA"
    ),
    val layerFxBus: List<Boolean> = listOf(true, false, true, false, true, false, true, true),
    val layerFxDly: List<Boolean> = listOf(true, false, true, false, false, false, false, true),
    val layerFxRev: List<Boolean> = listOf(true, false, true, false, true, true, true, true),
    val fxOn: List<Boolean> = listOf(false, false, true, false, true, true),
    val fxNames: List<String> = listOf("Nord: Chorus", "Nord: Warm Tube", "Nord: Stage EQ", "Nord: 1/4 Delay", "Nord: Hall", "Nord: Comp"),
    val fxVals: List<Int> = listOf(35, 45, 30, 55, 50, 50, 50, 42, 24, 62, 30, 32, 65, 65),
    val macros: List<Int> = listOf(55, 85, 45, 25, 40, 24, 30, 65),
    val masterVol: Int = 91,
    val masterMute: Boolean = false,
    val transposeSt: Int = 0,
    val mdNotes: String = ""
) {
    companion object {
        fun fromJson(raw: String, fallback: StageState): StageState {
            return try {
                val o = JSONObject(raw)
                fun boolArr(key: String, size: Int, def: List<Boolean>): List<Boolean> {
                    val a = o.optJSONArray(key) ?: return def
                    return List(size) { i -> if (i < a.length()) a.optBoolean(i, def.getOrElse(i) { false }) else def.getOrElse(i) { false } }
                }
                fun intArr(key: String, size: Int, def: List<Int>): List<Int> {
                    val a = o.optJSONArray(key) ?: return def
                    return List(size) { i -> if (i < a.length()) a.optInt(i, def.getOrElse(i) { 50 }) else def.getOrElse(i) { 50 } }
                }
                fun strArr(key: String, def: List<String>): List<String> {
                    val a = o.optJSONArray(key) ?: return def
                    if (a.length() == 0) return def
                    return List(a.length()) { i -> a.optString(i, "") }
                }

                StageState(
                    songTitle = o.optString("song", fallback.songTitle),
                    songKey = o.optString("key", fallback.songKey),
                    bpm = o.optInt("bpm", fallback.bpm),
                    playing = o.optBoolean("playing", fallback.playing),
                    clickOn = o.optBoolean("click", fallback.clickOn),
                    loopOn = o.optBoolean("loop", fallback.loopOn),
                    sceneMode = o.optInt("scene", fallback.sceneMode),
                    droneOn = o.optBoolean("droneOn", fallback.droneOn),
                    droneKey = o.optInt("droneKey", fallback.droneKey),
                    droneQuick = o.optInt("droneQuick", fallback.droneQuick),
                    droneFilter = o.optInt("droneFilter", fallback.droneFilter),
                    droneVol = o.optInt("droneVol", fallback.droneVol),
                    droneFadeIn = o.optInt("droneFadeIn", fallback.droneFadeIn),
                    droneFadeOut = o.optInt("droneFadeOut", fallback.droneFadeOut),
                    liveChord = o.optString("chord", ""),
                    songIdx = o.optInt("songIdx", fallback.songIdx),
                    songs = strArr("songs", fallback.songs),
                    patchIdx = o.optInt("patchIdx", fallback.patchIdx),
                    patches = strArr("patches", fallback.patches),
                    sections = strArr("sections", fallback.sections),
                    activeSec = o.optInt("activeSec", fallback.activeSec),
                    activeLayers = o.optInt("activeLayers", fallback.activeLayers).coerceIn(4, 8),
                    layerOn = boolArr("layers", 8, fallback.layerOn),
                    layerVols = intArr("layerVols", 8, fallback.layerVols),
                    layerNames = strArr("layerNames", fallback.layerNames).let { list ->
                        List(8) { idx -> list.getOrElse(idx) { fallback.layerNames.getOrElse(idx) { "Layer ${idx + 1}" } } }
                    },
                    layerFxBus = boolArr("layerFxBus", 8, fallback.layerFxBus),
                    layerFxDly = boolArr("layerFxDly", 8, fallback.layerFxDly),
                    layerFxRev = boolArr("layerFxRev", 8, fallback.layerFxRev),
                    fxOn = boolArr("fxOn", 6, fallback.fxOn),
                    fxNames = strArr("fxNames", fallback.fxNames).let { if (it.size >= 6) it.take(6) else fallback.fxNames },
                    fxVals = intArr("fxVals", 14, fallback.fxVals),
                    macros = intArr("macros", 8, fallback.macros),
                    masterVol = o.optInt("masterVol", fallback.masterVol),
                    masterMute = o.optBoolean("masterMute", fallback.masterMute),
                    transposeSt = o.optInt("transpose", fallback.transposeSt),
                    mdNotes = o.optString("mdNotes", fallback.mdNotes)
                )
            } catch (_: Exception) {
                fallback
            }
        }
    }
}

enum class TransportMode {
    BLUETOOTH_BLE,
    USB_OR_WIFI_HTTP
}

data class DiscoveredBleMac(
    val name: String,
    val address: String,
    val rssi: Int
)
