package nz.activatemusic.tablogicremote

import org.json.JSONObject

data class StudioTrackState(
    val index: Int,
    val name: String,
    val colourHex: String = "#46B5D8",
    val isMidi: Boolean = true,
    val iconKey: String = "midi",
    val volDb: Float = 0f,       // -60..+6 dB
    val pan: Float = 0f,         // -1..+1
    val mute: Boolean = false,
    val solo: Boolean = false,
    val recArm: Boolean = false,
    val inputMon: Boolean = false,
    val send1Db: Float = -60f,   // Bus 1 Reverb
    val send2Db: Float = -60f,   // Bus 2 Delay
    val peak: Float = 0f,        // 0..1 live meter
    val eqOn: Boolean = false,
    val fxOn: Boolean = false,
    val fxCount: Int = 0
)

data class StudioMidiNote(
    val index: Int,
    val pitch: Int,              // 24..108
    val start: Float,            // beats (clip-relative)
    val len: Float,              // beats
    val vel: Int                 // 1..127
)

data class StudioSessionState(
    val songTitle: String = "Prosody Studio",
    val songKey: String = "G major",
    val bpm: Float = 120f,
    val playing: Boolean = false,
    val recording: Boolean = false,
    val looping: Boolean = false,
    val clickOn: Boolean = false,
    val countInOn: Boolean = false,
    val bar: Int = 1,
    val beat: Int = 1,
    val playheadBeat: Float = 0f,
    val selectedTrackIdx: Int = 0,
    val masterVolDb: Float = 0f,
    val masterMute: Boolean = false,
    val masterMono: Boolean = false,
    val masterDim: Boolean = false,
    val activeMixSnap: Int = -1,
    val jarvisActive: Boolean = false,
    val masterPeakL: Float = 0f,
    val masterPeakR: Float = 0f,
    val manifestStemType: String = "stem",
    val undeclaredDifferences: Int = 0,
    val manifestWarnings: List<String> = emptyList(),
    val tracks: List<StudioTrackState> = emptyList(),
    val clipName: String = "Keys Region",
    val clipStartBeat: Float = 0f,
    val clipLenBeats: Float = 16f,
    val notes: List<StudioMidiNote> = emptyList(),
    val isDemo: Boolean = true
) {
    companion object {
        fun demo(): StudioSessionState = StudioSessionState(
            songTitle = "Sunday Studio Mix (Preview)",
            songKey = "G major",
            bpm = 124f,
            bar = 1,
            beat = 1,
            selectedTrackIdx = 0,
            masterVolDb = 0f,
            tracks = listOf(
                StudioTrackState(0, "Grand Piano", "#46B5D8", true,  -1.2f, -0.08f, send1Db = -14f, send2Db = -24f, eqOn = true,  fxOn = true,  fxCount = 2),
                StudioTrackState(1, "Warm Pad",    "#9B66E0", true,  -4.5f,  0.12f, send1Db = -10f,                 eqOn = true,  fxOn = true,  fxCount = 1),
                StudioTrackState(2, "Bass Synth",  "#E08B3E", true,  -2.0f,  0.00f,                                 eqOn = true,  fxOn = false, fxCount = 1),
                StudioTrackState(3, "Drums Kit",   "#D96357", true,  -0.5f,  0.00f, send1Db = -20f,                 eqOn = true,  fxOn = true,  fxCount = 2),
                StudioTrackState(4, "Lead Vocal",  "#46C77C", false,  0.0f,  0.00f, send1Db = -12f, send2Db = -16f, eqOn = true,  fxOn = true,  fxCount = 3),
                StudioTrackState(5, "Electric L",  "#E5C14B", false, -3.5f, -0.45f, send1Db = -15f, send2Db = -14f, eqOn = false, fxOn = true,  fxCount = 2),
                StudioTrackState(6, "Electric R",  "#36C9B8", false, -3.5f,  0.45f, send1Db = -15f, send2Db = -14f, eqOn = false, fxOn = true,  fxCount = 2),
                StudioTrackState(7, "Acoustic",    "#B56EF5", false, -4.0f,  0.20f, send1Db = -18f,                 eqOn = true,  fxOn = false, fxCount = 1)
            ),
            clipName = "Grand Piano — Demo Chord Progression",
            clipStartBeat = 0f,
            clipLenBeats = 16f,
            notes = listOf(
                StudioMidiNote(0,  55, 0.0f, 3.5f, 88),
                StudioMidiNote(1,  59, 0.0f, 3.5f, 96),
                StudioMidiNote(2,  62, 0.0f, 3.5f, 102),
                StudioMidiNote(3,  67, 0.5f, 1.5f, 112),
                StudioMidiNote(4,  66, 2.0f, 1.5f, 92),
                StudioMidiNote(5,  52, 4.0f, 3.5f, 84),
                StudioMidiNote(6,  55, 4.0f, 3.5f, 90),
                StudioMidiNote(7,  59, 4.0f, 3.5f, 98),
                StudioMidiNote(8,  64, 4.5f, 2.0f, 114),
                StudioMidiNote(9,  48, 8.0f, 3.5f, 86),
                StudioMidiNote(10, 55, 8.0f, 3.5f, 94),
                StudioMidiNote(11, 60, 8.0f, 3.5f, 106),
                StudioMidiNote(12, 64, 8.5f, 2.5f, 118),
                StudioMidiNote(13, 50, 12.0f, 3.5f, 92),
                StudioMidiNote(14, 57, 12.0f, 3.5f, 100),
                StudioMidiNote(15, 62, 12.0f, 3.5f, 108)
            ),
            isDemo = true
        )

        fun fromJson(raw: String, fallback: StudioSessionState): StudioSessionState {
            return try {
                val o = JSONObject(raw)
                val tArr = o.optJSONArray("tracks")
                val tracks = if (tArr != null) {
                    List(tArr.length()) { idx ->
                        val t = tArr.getJSONObject(idx)
                        StudioTrackState(
                            index = t.optInt("i", idx),
                            name = t.optString("name", "Track ${idx + 1}"),
                            colourHex = t.optString("color", "#46B5D8"),
                            isMidi = t.optBoolean("midi", true),
                            iconKey = t.optString("icon", if (t.optBoolean("midi", true)) "midi" else "waveform"),
                            volDb = t.optDouble("volDb", 0.0).toFloat(),
                            pan = t.optDouble("pan", 0.0).toFloat(),
                            mute = t.optBoolean("mute", false),
                            solo = t.optBoolean("solo", false),
                            recArm = t.optBoolean("arm", false),
                            inputMon = t.optBoolean("mon", false),
                            send1Db = t.optDouble("s1", -60.0).toFloat(),
                            send2Db = t.optDouble("s2", -60.0).toFloat(),
                            peak = t.optDouble("peak", 0.0).toFloat(),
                            eqOn = t.optBoolean("eqOn", false),
                            fxOn = t.optBoolean("fxOn", false),
                            fxCount = t.optInt("fxCnt", 0)
                        )
                    }
                } else fallback.tracks

                val nArr = o.optJSONArray("notes")
                val notes = if (nArr != null) {
                    List(nArr.length()) { idx ->
                        val n = nArr.getJSONObject(idx)
                        StudioMidiNote(
                            index = n.optInt("i", idx),
                            pitch = n.optInt("p", 60),
                            start = n.optDouble("s", 0.0).toFloat(),
                            len = n.optDouble("l", 0.5).toFloat(),
                            vel = n.optInt("v", 100)
                        )
                    }
                } else emptyList()

                val manObj = o.optJSONObject("manifest")
                val mStemType = manObj?.optString("stemType", "stem") ?: "stem"
                val mDiffs = manObj?.optInt("undeclaredDifferences", 0) ?: 0
                val mWarnArr = manObj?.optJSONArray("warnings")
                val mWarnings = if (mWarnArr != null) {
                    List(mWarnArr.length()) { i -> mWarnArr.optString(i, "") }.filter { it.isNotBlank() }
                } else emptyList()

                StudioSessionState(
                    songTitle = o.optString("song", fallback.songTitle),
                    songKey = o.optString("key", fallback.songKey),
                    bpm = o.optDouble("bpm", fallback.bpm.toDouble()).toFloat(),
                    playing = o.optBoolean("playing", fallback.playing),
                    recording = o.optBoolean("recording", fallback.recording),
                    looping = o.optBoolean("loop", fallback.looping),
                    clickOn = o.optBoolean("click", fallback.clickOn),
                    countInOn = o.optBoolean("countIn", fallback.countInOn),
                    bar = o.optInt("bar", fallback.bar),
                    beat = o.optInt("beat", fallback.beat),
                    playheadBeat = o.optDouble("playheadBeat", fallback.playheadBeat.toDouble()).toFloat(),
                    selectedTrackIdx = o.optInt("selTrack", fallback.selectedTrackIdx),
                    masterVolDb = o.optDouble("masterVolDb", fallback.masterVolDb.toDouble()).toFloat(),
                    masterMute = o.optBoolean("masterMute", fallback.masterMute),
                    masterMono = o.optBoolean("mono", fallback.masterMono),
                    masterDim = o.optBoolean("dim", fallback.masterDim),
                    activeMixSnap = o.optInt("mixSnap", fallback.activeMixSnap),
                    jarvisActive = o.optBoolean("jarvisActive", fallback.jarvisActive),
                    masterPeakL = o.optDouble("masterPeakL", 0.0).toFloat(),
                    masterPeakR = o.optDouble("masterPeakR", 0.0).toFloat(),
                    manifestStemType = mStemType,
                    undeclaredDifferences = mDiffs,
                    manifestWarnings = mWarnings,
                    tracks = tracks,
                    clipName = o.optString("clipName", ""),
                    clipStartBeat = o.optDouble("clipStartBeat", 0.0).toFloat(),
                    clipLenBeats = o.optDouble("clipLenBeats", 16.0).toFloat().coerceAtLeast(4f),
                    notes = notes,
                    isDemo = false
                )
            } catch (_: Exception) {
                fallback
            }
        }
    }
}
