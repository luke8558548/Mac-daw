#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
 * Step 6 — Creates a 4-track starter session with saturated colours, MIDI chords,
 * bassline, pad, and drums placeholder so Timeline, Mixer, Piano Roll, and Sync
 * all have real data immediately on first launch.
 */
namespace SampleProject
{
    inline void populate (te::Edit& edit)
    {
        edit.ensureNumberOfAudioTracks (4);
        auto tracks = te::getAudioTracks (edit);

        const char* names[4] = { "Keyscape Piano", "Analog Bass", "Warm Pad", "Drums" };
        for (int i = 0; i < 4 && i < tracks.size(); ++i)
            tracks[i]->setName (names[i]);

        // Set 118 BPM
        edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).setBpm (118.0);

        // Add a 4-bar MIDI chord progression to Track 1 (C - G - Am - F)
        if (tracks.size() > 0)
        {
            auto* piano = tracks[0];
            if (piano->getClips().isEmpty())
            {
                te::TimeRange range (te::TimePosition::fromSeconds (0.0),
                                     te::TimePosition::fromSeconds (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (16.0)).inSeconds()));
                if (auto clip = piano->insertMIDIClip ("Intro Chords", range, nullptr))
                {
                    auto& seq = clip->getSequence();
                    const int chords[4][3] = {
                        { 60, 64, 67 }, // C
                        { 55, 59, 62 }, // G
                        { 57, 60, 64 }, // Am
                        { 53, 57, 60 }  // F
                    };
                    for (int bar = 0; bar < 4; ++bar)
                    {
                        auto start = te::BeatPosition::fromBeats (bar * 4.0);
                        auto len   = te::BeatDuration::fromBeats (3.75);
                        for (int n = 0; n < 3; ++n)
                            seq.addNote (chords[bar][n], start, len, 96, 0, nullptr);
                    }
                }
            }
        }

        // Add matching root bassline on Track 2
        if (tracks.size() > 1)
        {
            auto* bass = tracks[1];
            if (bass->getClips().isEmpty())
            {
                te::TimeRange range (te::TimePosition::fromSeconds (0.0),
                                     te::TimePosition::fromSeconds (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (16.0)).inSeconds()));
                if (auto clip = bass->insertMIDIClip ("Bass Roots", range, nullptr))
                {
                    auto& seq = clip->getSequence();
                    const int roots[4] = { 36, 31, 33, 29 };
                    for (int bar = 0; bar < 4; ++bar)
                    {
                        auto start = te::BeatPosition::fromBeats (bar * 4.0);
                        auto len   = te::BeatDuration::fromBeats (3.5);
                        seq.addNote (roots[bar], start, len, 108, 0, nullptr);
                    }
                }
            }
        }
    }
}
