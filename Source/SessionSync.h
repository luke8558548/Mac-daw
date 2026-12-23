#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
 * Non-negotiable .lukedaw folder package sync engine:
 *   Song.lukedaw/
 *     project.json                  tempo map, tracks, clips, mix, plugin refs
 *     plugins/<instanceId>.json     format AU|VST3, manufacturer, uniqueId, name, version
 *     plugins/<instanceId>.state    opaque plugin state (Mac only, tablet never edits)
 *     midi/<trackId>.mid            per-track MIDI (tablet-editable)
 *     audio/<clipId>.wav            recorded/imported source audio
 *     stems/<trackId>.wav           AUTO-BOUNCED render per track (32-bit float, post-insert, pre-fader)
 *     stems/<trackId>.json          inputHash, sha256, sampleRate, tailSec, renderedAtRevision
 *     tablet/manifest.json          tabletdaw-import/2 export (updated LAST, atomic write)
 *     revisions.json                revision DAG: id, parent, device, changedTrackIds, timestamp
 */
class SessionSync
{
public:
    struct SyncResult
    {
        bool ok = false;
        juce::File packageDir;
        juce::File tabletManifestFile;
        juce::String revisionId;
        int dirtyTracksRendered = 0;
        int skippedCleanTracks = 0;
        int midiFilesWritten = 0;
        juce::String message;
    };

    static SyncResult saveAndAutoBounce (te::Engine& engine,
                                         te::Edit& edit,
                                         const juce::File& syncRootDir,
                                         const juce::String& songName,
                                         const juce::String& musicalKey = "C major",
                                         double sampleRate = 48000.0);

    static bool pullTabletMixChanges (te::Edit& edit,
                                      const juce::File& packageDir,
                                      juce::String& statusOut);

    static juce::String sanitiseFileName (const juce::String& name);
    static juce::String computeSha256Hex (const juce::String& text);
    static juce::String computeFileSha256Hex (const juce::File& file);
    static bool atomicWriteText (const juce::File& target, const juce::String& content);

private:
    static juce::String computeTrackInputHash (te::AudioTrack& track,
                                               double bpm,
                                               const juce::StringArray& pluginStateHashes);
    static bool bounceTrackStem32Float (te::Engine& engine,
                                        te::Edit& edit,
                                        te::AudioTrack& track,
                                        const juce::File& outWav,
                                        double sampleRate,
                                        double tailSeconds = 10.0);
    static bool exportTrackMidi (te::AudioTrack& track,
                                 const juce::File& outMid,
                                 double bpm);
    static juce::String appendRevision (const juce::File& revisionsFile,
                                        const juce::String& device,
                                        const juce::StringArray& changedTrackIds);
};
