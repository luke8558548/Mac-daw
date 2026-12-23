# TabLogicDAW <-> Tablet DAW Sync Contract (`session.json` v1)

Share this file directly with **Muse** so the macOS DAW and the tablet DAW read and write the exact same folder layout and JSON schema.

## Folder layout (per song)

```text
~/Music/TabLogicSync/<SongName>/
├── session.json
├── mac_project.tracktionedit     # Full Mac Edit XML + AU/VST3 chunk states intact
├── stems/
│   ├── 01_Keyscape_Piano.wav     # 24-bit WAV @ 48 kHz
│   ├── 02_Analog_Bass.wav
│   └── ...
└── midi/
    ├── 01_Keyscape_Piano.mid     # Standard MIDI File (960 TPQ)
    └── ...
```

## Example `session.json`

```json
{
  "schemaVersion": 1,
  "app": "TabLogicDAW",
  "songName": "Sample_Session",
  "savedAt": "2026-12-23T12:35:00+13:00",
  "tempo": 118.0,
  "key": "C major",
  "sampleRate": 48000,
  "bitDepth": 24,
  "macProjectFile": "mac_project.tracktionedit",
  "tracks": [
    {
      "index": 0,
      "name": "Keyscape Piano",
      "colour": "#D97A3A",
      "gainDb": 0.0,
      "pan": 0.0,
      "mute": false,
      "solo": false,
      "stemPath": "stems/01_Keyscape_Piano.wav",
      "midiPath": "midi/01_Keyscape_Piano.mid",
      "instrumentName": "Keyscape",
      "plugins": [
        { "name": "Keyscape", "type": "external", "format": "AudioUnit", "manufacturer": "Spectrasonics", "isInstrument": true }
      ],
      "regions": [
        { "name": "Intro Chords", "type": "midi", "startSec": 0.0, "endSec": 8.135 }
      ]
    }
  ]
}
```

## Questions to confirm with Muse
1. Exact `session.json` field names already expected by `android-app/` (especially `eq` 8-band array and `compressor` params from Milestones 3–5).
2. Whether `gainDb` is dB (`-36.0` to `+6.0`) or linear (`0.0` to `2.0`), and `pan` is `-1.0..+1.0`.
3. Sync transport path (Dropbox / local folder / `Tablet_Return_<Song>` naming).
