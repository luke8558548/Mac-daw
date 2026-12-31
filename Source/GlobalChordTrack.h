#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TrackSends.h"

#include <algorithm>
#include <set>
#include <vector>

namespace te = tracktion;

/**
 * Logic Pro 11 / Cubase Pro-style Global Chord Track:
 *  - Stores bar-aligned chord symbols ("G", "D/F#", "Em7", "Cadd9") directly in Edit ValueTree ("PROSODY_CHORD_TRACK")
 *  - Auto-detects chords across MIDI clips in the session (triads, 7ths, sus, add9, slash inversions!)
 *  - Provides diatonic chord palettes for any major/minor key + exports concise chord charts for Stage MD Notes!
 */
namespace GlobalChordTrack
{
    struct ChordEvent
    {
        int bar = 1;           // 1-based bar number
        double beatOffset = 0.0; // 0.0 = downbeat, 2.0 = beat 3
        juce::String symbol;   // e.g. "G", "D/F#", "Em7", "Cadd9"
    };

    inline std::vector<ChordEvent> loadFromEdit (te::Edit& edit)
    {
        std::vector<ChordEvent> out;
        auto vt = edit.state.getChildWithName ("PROSODY_CHORD_TRACK");
        if (! vt.isValid()) return out;
        for (int i = 0; i < vt.getNumChildren(); ++i)
        {
            auto c = vt.getChild (i);
            if (! c.hasType ("CHORD")) continue;
            ChordEvent ev;
            ev.bar        = juce::jmax (1, static_cast<int> (c.getProperty ("bar", 1)));
            ev.beatOffset = juce::jlimit (0.0, 3.5, static_cast<double> (c.getProperty ("beat", 0.0)));
            ev.symbol     = c.getProperty ("symbol", "").toString().trim();
            if (ev.symbol.isNotEmpty())
                out.push_back (std::move (ev));
        }
        std::sort (out.begin(), out.end(), [] (const ChordEvent& a, const ChordEvent& b)
        {
            if (a.bar != b.bar) return a.bar < b.bar;
            return a.beatOffset < b.beatOffset;
        });
        return out;
    }

    inline void saveToEdit (te::Edit& edit, const std::vector<ChordEvent>& chords)
    {
        auto vt = edit.state.getOrCreateChildWithName ("PROSODY_CHORD_TRACK", nullptr);
        vt.removeAllChildren (nullptr);
        auto sorted = chords;
        std::sort (sorted.begin(), sorted.end(), [] (const ChordEvent& a, const ChordEvent& b)
        {
            if (a.bar != b.bar) return a.bar < b.bar;
            return a.beatOffset < b.beatOffset;
        });
        for (const auto& ev : sorted)
        {
            if (ev.symbol.trim().isEmpty()) continue;
            juce::ValueTree c ("CHORD");
            c.setProperty ("bar", ev.bar, nullptr);
            c.setProperty ("beat", ev.beatOffset, nullptr);
            c.setProperty ("symbol", ev.symbol.trim(), nullptr);
            vt.addChild (c, -1, nullptr);
        }
    }

    inline void setChordAtBar (te::Edit& edit, int bar, const juce::String& symbol, double beatOffset = 0.0)
    {
        auto list = loadFromEdit (edit);
        list.erase (std::remove_if (list.begin(), list.end(), [bar, beatOffset] (const ChordEvent& e)
        {
            return e.bar == bar && std::abs (e.beatOffset - beatOffset) < 0.25;
        }), list.end());
        if (symbol.trim().isNotEmpty())
            list.push_back ({ juce::jmax (1, bar), beatOffset, symbol.trim() });
        saveToEdit (edit, list);
    }

    inline juce::String detectChordFromPitchSet (const std::vector<int>& midiNotes)
    {
        if (midiNotes.size() < 3) return {};
        std::set<int> pcs;
        int lowest = 128;
        for (int n : midiNotes)
        {
            pcs.insert (((n % 12) + 12) % 12);
            lowest = juce::jmin (lowest, n);
        }
        if (pcs.size() < 3) return {};

        static const char* kNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        struct Def { const char* sfx; std::initializer_list<int> ivs; };
        static const Def kDefs[] = {
            { "maj9", { 0, 2, 4, 7, 11 } }, { "m9", { 0, 2, 3, 7, 10 } },
            { "add9", { 0, 2, 4, 7 } },     { "maj7", { 0, 4, 7, 11 } },
            { "m7",   { 0, 3, 7, 10 } },    { "7", { 0, 4, 7, 10 } },
            { "sus4", { 0, 5, 7 } },        { "sus2", { 0, 2, 7 } },
            { "dim",  { 0, 3, 6 } },        { "aug", { 0, 4, 8 } },
            { "m",    { 0, 3, 7 } },        { "", { 0, 4, 7 } }
        };
        const int bassPc = lowest % 12;
        auto matchRoot = [&] (int root) -> juce::String
        {
            std::set<int> rel;
            for (int pc : pcs) rel.insert ((pc - root + 12) % 12);
            for (const auto& d : kDefs)
            {
                if (rel.size() != d.ivs.size()) continue;
                bool ok = true;
                for (int iv : d.ivs) if (rel.count (iv) == 0) { ok = false; break; }
                if (ok)
                {
                    juce::String nm = juce::String (kNames[root]) + d.sfx;
                    if (root != bassPc) nm += "/" + juce::String (kNames[bassPc]);
                    return nm;
                }
            }
            return {};
        };
        if (auto m = matchRoot (bassPc); m.isNotEmpty()) return m;
        for (int pc : pcs) if (pc != bassPc) if (auto m = matchRoot (pc); m.isNotEmpty()) return m;
        return {};
    }

    /** Scans all musical MIDI tracks bar-by-bar and auto-populates the Global Chord Track! */
    inline int autoDetectChordsFromMidiTracks (te::Edit& edit)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        std::map<int, std::vector<int>> notesPerBar; // 1-based bar -> MIDI pitches sounding on downbeat

        for (auto* tr : tracks)
        {
            if (tr->isMuted (false)) continue;
            for (auto* c : tr->getClips())
            {
                if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                {
                    const double clipStartBeat = edit.tempoSequence.toBeats (mc->getPosition().getStart()).inBeats();
                    for (auto* n : mc->getSequence().getNotes())
                    {
                        const double absBeat = clipStartBeat + n->getStartBeat().inBeats();
                        const int bar = juce::jmax (1, static_cast<int> (std::floor (absBeat / 4.0)) + 1);
                        notesPerBar[bar].push_back (n->getNoteNumber());
                    }
                }
            }
        }

        std::vector<ChordEvent> detected;
        for (const auto& [bar, pitches] : notesPerBar)
        {
            const auto sym = detectChordFromPitchSet (pitches);
            if (sym.isNotEmpty())
                detected.push_back ({ bar, 0.0, sym });
        }
        if (! detected.empty())
            saveToEdit (edit, detected);
        return static_cast<int> (detected.size());
    }

    /** Returns the 7 diatonic chords for a key (e.g. "G major" -> G, Am, Bm, C, D, Em, F#dim). */
    inline juce::StringArray diatonicChordsForKey (const juce::String& keyStr)
    {
        static const char* kNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        int root = 7; // G default
        const auto s = keyStr.trim();
        for (int i = 0; i < 12; ++i)
            if (s.startsWithIgnoreCase (kNames[i])) { root = i; break; }
        const bool isMin = s.containsIgnoreCase ("min");
        static constexpr int kMajSteps[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static const char*   kMajQual[7]  = { "", "m", "m", "", "", "m", "dim" };
        static constexpr int kMinSteps[7] = { 0, 2, 3, 5, 7, 8, 10 };
        static const char*   kMinQual[7]  = { "m", "dim", "", "m", "m", "", "" };
        juce::StringArray out;
        for (int i = 0; i < 7; ++i)
        {
            const int pc = (root + (isMin ? kMinSteps[i] : kMajSteps[i])) % 12;
            out.add (juce::String (kNames[pc]) + (isMin ? kMinQual[i] : kMajQual[i]));
        }
        return out;
    }

    inline juce::String formatChordChartForStage (te::Edit& edit)
    {
        const auto list = loadFromEdit (edit);
        if (list.empty()) return {};
        juce::StringArray parts;
        for (const auto& ev : list)
            parts.add ("B" + juce::String (ev.bar) + ":" + ev.symbol);
        return "CHORDS: " + parts.joinIntoString (" | ");
    }
}
