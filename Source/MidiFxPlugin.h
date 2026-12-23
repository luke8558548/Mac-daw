#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace te = tracktion;

/**
 * Real-time Logic Pro–style MIDI FX Plugin hosted at the top of a channel strip
 * (before the Instrument plugin):
 *   - Arpeggiator (Up / Down / Up-Down, 1/4, 1/8, 1/16 synced to Edit BPM)
 *   - Chord Trigger (Major, Minor, Maj7, Min7, Sus2, Power)
 *   - Transposer (-24 .. +24 semitones)
 *   - Velocity Processor (Fixed or Offset)
 */
class TabLogicMidiFxPlugin : public te::Plugin
{
public:
    enum Mode      { ModeOff = 0, ModeArp = 1, ModeChord = 2, ModeTranspose = 3, ModeVelocity = 4 };
    enum ChordKind { ChordMajor = 0, ChordMinor = 1, ChordMaj7 = 2, ChordMin7 = 3, ChordSus2 = 4, ChordPower = 5 };
    enum ArpStyle  { ArpUp = 0, ArpDown = 1, ArpUpDown = 2 };

    explicit TabLogicMidiFxPlugin (te::PluginCreationInfo info)
        : te::Plugin (info)
    {
        auto* um = getUndoManager();
        modeVal.referTo      (state, "midiFxMode",      um, static_cast<int> (ModeChord));
        chordKindVal.referTo (state, "midiFxChord",     um, static_cast<int> (ChordMajor));
        arpStyleVal.referTo  (state, "midiFxArpStyle",  um, static_cast<int> (ArpUp));
        arpDivVal.referTo    (state, "midiFxArpDiv",    um, 2); // 1=1/4, 2=1/8, 4=1/16
        transposeVal.referTo (state, "midiFxTranspose", um, 0);
        velFixedVal.referTo  (state, "midiFxVelFixed",  um, 100);
        velOffsetVal.referTo (state, "midiFxVelOffset", um, 0);
    }

    ~TabLogicMidiFxPlugin() override
    {
        notifyListenersOfDeletion();
    }

    static const char* getPluginName() { return "MIDI FX"; }
    static constexpr const char* xmlTypeName = "tablogicMidiFx";

    static void registerWithEngine (te::Engine& eng)
    {
        eng.getPluginManager().createBuiltInType<TabLogicMidiFxPlugin>();
    }

    juce::String getName() const override { return getShortLabel(); }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getShortName (int) override { return getShortLabel(); }
    juce::String getSelectableDescription() override { return "TabLogic MIDI FX"; }
    BusLayout getBusses() const override { return {}; }
    int getNumOutputChannelsGivenInputs (int) override { return 0; }
    void getChannelNames (juce::StringArray*, juce::StringArray*) override {}
    bool canBeAddedToClip() override { return false; }
    bool takesMidiInput() override { return true; }
    bool takesAudioInput() override { return false; }
    double getLatencySeconds() override { return 0.0; }

    juce::String getShortLabel() const
    {
        switch (modeVal.get())
        {
            case ModeArp:
            {
                const juce::String rate = arpDivVal.get() >= 4 ? "1/16" : (arpDivVal.get() >= 2 ? "1/8" : "1/4");
                const juce::String dir  = arpStyleVal.get() == ArpDown ? "Dn" : (arpStyleVal.get() == ArpUpDown ? "U/D" : "Up");
                return "Arp " + rate + " " + dir;
            }
            case ModeChord:
            {
                static const char* names[6] = { "Maj", "Min", "Maj7", "Min7", "Sus2", "5th" };
                return juce::String ("Chord: ") + names[juce::jlimit (0, 5, chordKindVal.get())];
            }
            case ModeTranspose:
            {
                const int st = transposeVal.get();
                return "Transp " + juce::String (st >= 0 ? "+" : "") + juce::String (st);
            }
            case ModeVelocity:
            {
                if (velFixedVal.get() > 0)
                    return "Vel Fix " + juce::String (velFixedVal.get());
                const int off = velOffsetVal.get();
                return "Vel " + juce::String (off >= 0 ? "+" : "") + juce::String (off);
            }
            default:
                return "MIDI FX";
        }
    }

    void initialise (const te::PluginInitialisationInfo& info) override
    {
        currentSampleRate = info.sampleRate > 1000.0 ? info.sampleRate : 48000.0;
        resetArpState();
    }

    void deinitialise() override
    {
        resetArpState();
    }

    void reset() override
    {
        resetArpState();
    }

    void restorePluginStateFromValueTree (const juce::ValueTree& v) override
    {
        te::copyPropertiesToCachedValues (v, modeVal, chordKindVal, arpStyleVal, arpDivVal,
                                          transposeVal, velFixedVal, velOffsetVal);
    }

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.bufferForMidiMessages == nullptr || ! isEnabled())
            return;

        const int mode = modeVal.get();
        if (mode == ModeOff)
            return;

        auto& midi = *fc.bufferForMidiMessages;

        if (mode == ModeTranspose)
        {
            const int st = transposeVal.get();
            if (st != 0)
                midi.addToNoteNumbers (st);
            return;
        }

        if (mode == ModeVelocity)
        {
            const int fixed = velFixedVal.get();
            const int offset = velOffsetVal.get();
            te::MidiMessageArray out;
            out.isAllNotesOff = midi.isAllNotesOff;
            for (const auto& m : midi)
            {
                if (m.isNoteOn())
                {
                    const int v = fixed > 0 ? juce::jlimit (1, 127, fixed)
                                            : juce::jlimit (1, 127, static_cast<int> (m.getVelocity()) + offset);
                    out.addMidiMessage (juce::MidiMessage::noteOn (m.getChannel(), m.getNoteNumber(), static_cast<juce::uint8> (v)),
                                        m.getTimeStamp(), m.mpeSourceID);
                }
                else
                {
                    out.add (m);
                }
            }
            midi.swapWith (out);
            return;
        }

        if (mode == ModeChord)
        {
            static const int kChords[6][4] = {
                { 0, 4, 7, -1 },  // Major
                { 0, 3, 7, -1 },  // Minor
                { 0, 4, 7, 11 },  // Maj7
                { 0, 3, 7, 10 },  // Min7
                { 0, 2, 7, -1 },  // Sus2
                { 0, 7, 12, -1 }  // Power
            };
            const int ck = juce::jlimit (0, 5, chordKindVal.get());

            te::MidiMessageArray out;
            out.isAllNotesOff = midi.isAllNotesOff;
            for (const auto& m : midi)
            {
                if (m.isNoteOn() || m.isNoteOff())
                {
                    for (int k = 0; k < 4; ++k)
                    {
                        const int iv = kChords[ck][k];
                        if (iv < 0) break;
                        const int nn = m.getNoteNumber() + iv;
                        if (nn < 0 || nn > 127) continue;
                        if (m.isNoteOn())
                            out.addMidiMessage (juce::MidiMessage::noteOn (m.getChannel(), nn, m.getVelocity()),
                                                m.getTimeStamp(), m.mpeSourceID);
                        else
                            out.addMidiMessage (juce::MidiMessage::noteOff (m.getChannel(), nn),
                                                m.getTimeStamp(), m.mpeSourceID);
                    }
                }
                else
                {
                    out.add (m);
                }
            }
            midi.swapWith (out);
            return;
        }

        if (mode == ModeArp)
        {
            te::MidiMessageArray out;
            out.isAllNotesOff = midi.isAllNotesOff;

            for (const auto& m : midi)
            {
                if (m.isNoteOn())
                {
                    const int nn = m.getNoteNumber();
                    if (std::find (heldNotes.begin(), heldNotes.end(), nn) == heldNotes.end())
                    {
                        heldNotes.push_back (nn);
                        std::sort (heldNotes.begin(), heldNotes.end());
                    }
                    lastChannel = m.getChannel();
                    lastVelocity = m.getVelocity();
                    lastSourceId = m.mpeSourceID;
                }
                else if (m.isNoteOff())
                {
                    heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), m.getNoteNumber()), heldNotes.end());
                    if (heldNotes.empty() && currentArpNote >= 0)
                    {
                        out.addMidiMessage (juce::MidiMessage::noteOff (lastChannel, currentArpNote), m.getTimeStamp(), lastSourceId);
                        currentArpNote = -1;
                        arpStepIdx = 0;
                        arpPhaseSec = 0.0;
                    }
                }
                else
                {
                    out.add (m);
                }
            }

            if (midi.isAllNotesOff)
            {
                if (currentArpNote >= 0)
                {
                    out.addMidiMessage (juce::MidiMessage::noteOff (lastChannel, currentArpNote), 0.0, lastSourceId);
                    currentArpNote = -1;
                }
                heldNotes.clear();
            }

            if (! heldNotes.empty() && fc.bufferNumSamples > 0)
            {
                const double bpm = juce::jmax (20.0, edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
                const double div = static_cast<double> (juce::jmax (1, arpDivVal.get()));
                const double stepSec = (60.0 / bpm) / div;
                const double blockSec = static_cast<double> (fc.bufferNumSamples) / juce::jmax (8000.0, currentSampleRate);

                // Trigger immediately on first press, then step every stepSec
                if (currentArpNote < 0 || arpPhaseSec >= stepSec)
                {
                    if (arpPhaseSec >= stepSec)
                        arpPhaseSec = std::fmod (arpPhaseSec, stepSec);

                    if (currentArpNote >= 0)
                        out.addMidiMessage (juce::MidiMessage::noteOff (lastChannel, currentArpNote), 0.0, lastSourceId);

                    const int sz = static_cast<int> (heldNotes.size());
                    int pick = 0;
                    if (arpStyleVal.get() == ArpDown)
                    {
                        pick = (sz - 1) - (arpStepIdx % sz);
                    }
                    else if (arpStyleVal.get() == ArpUpDown && sz > 1)
                    {
                        const int cycle = (sz - 1) * 2;
                        const int pos = arpStepIdx % cycle;
                        pick = pos < sz ? pos : (cycle - pos);
                    }
                    else
                    {
                        pick = arpStepIdx % sz;
                    }

                    currentArpNote = heldNotes[static_cast<size_t> (juce::jlimit (0, sz - 1, pick))];
                    out.addMidiMessage (juce::MidiMessage::noteOn (lastChannel, currentArpNote, lastVelocity), 0.0, lastSourceId);
                    ++arpStepIdx;
                }
                arpPhaseSec += blockSec;
            }

            midi.swapWith (out);
        }
    }

    juce::CachedValue<int> modeVal, chordKindVal, arpStyleVal, arpDivVal,
                           transposeVal, velFixedVal, velOffsetVal;

private:
    void resetArpState()
    {
        heldNotes.clear();
        currentArpNote = -1;
        arpStepIdx = 0;
        arpPhaseSec = 0.0;
    }

    double currentSampleRate = 48000.0;
    std::vector<int> heldNotes;
    int currentArpNote = -1;
    int arpStepIdx = 0;
    double arpPhaseSec = 0.0;
    int lastChannel = 1;
    juce::uint8 lastVelocity = 100;
    te::MPESourceID lastSourceId = te::createUniqueMPESourceID();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TabLogicMidiFxPlugin)
};

namespace TabLogicMidiFx
{
    inline TabLogicMidiFxPlugin* getTrackMidiFx (te::AudioTrack& track)
    {
        return track.pluginList.findFirstPluginOfType<TabLogicMidiFxPlugin>();
    }

    inline TabLogicMidiFxPlugin* ensureTrackMidiFx (te::Edit& edit, te::AudioTrack& track)
    {
        if (auto* existing = getTrackMidiFx (track))
            return existing;

        if (auto created = edit.getPluginCache().createNewPlugin (TabLogicMidiFxPlugin::xmlTypeName, {}))
        {
            track.pluginList.insertPlugin (*created, 0, nullptr);
            edit.restartPlayback();
            return dynamic_cast<TabLogicMidiFxPlugin*> (created.get());
        }
        return nullptr;
    }

    inline void showMidiFxMenu (juce::Component* target,
                                te::Edit& edit,
                                te::AudioTrack& track,
                                std::function<void ()> onChanged)
    {
        auto* existing = getTrackMidiFx (track);
        juce::PopupMenu m;
        m.addSectionHeader ("LOGIC MIDI FX");

        juce::PopupMenu arpMenu;
        arpMenu.addItem (10, "Arpeggiator  1/4 Up");
        arpMenu.addItem (11, "Arpeggiator  1/8 Up");
        arpMenu.addItem (12, "Arpeggiator  1/16 Up");
        arpMenu.addItem (13, "Arpeggiator  1/8 Down");
        arpMenu.addItem (14, "Arpeggiator  1/8 Up/Down");
        arpMenu.addItem (15, "Arpeggiator  1/16 Up/Down");
        m.addSubMenu ("Arpeggiator", arpMenu);

        juce::PopupMenu chordMenu;
        chordMenu.addItem (20, "Major Triad");
        chordMenu.addItem (21, "Minor Triad");
        chordMenu.addItem (22, "Major 7th (Maj7)");
        chordMenu.addItem (23, "Minor 7th (Min7)");
        chordMenu.addItem (24, "Suspended 2nd (Sus2)");
        chordMenu.addItem (25, "Power Chord (5th + Oct)");
        m.addSubMenu ("Chord Trigger", chordMenu);

        juce::PopupMenu transMenu;
        transMenu.addItem (30, "+12  (+1 Octave)");
        transMenu.addItem (31, "-12  (-1 Octave)");
        transMenu.addItem (32, "+7   (Fifth Up)");
        transMenu.addItem (33, "+5   (Fourth Up)");
        transMenu.addItem (34, "+2   (Whole Step Up)");
        transMenu.addItem (35, "-2   (Whole Step Down)");
        m.addSubMenu ("Transposer", transMenu);

        juce::PopupMenu velMenu;
        velMenu.addItem (40, "Fixed Velocity: 100");
        velMenu.addItem (41, "Fixed Velocity: 120 (Hard)");
        velMenu.addItem (42, "Soft Touch (-25)");
        velMenu.addItem (43, "Punchy Boost (+25)");
        m.addSubMenu ("Velocity Processor", velMenu);

        if (existing != nullptr)
        {
            m.addSeparator();
            m.addItem (90, existing->isEnabled() ? "Bypass MIDI FX" : "Enable MIDI FX");
            m.addItem (91, "No MIDI FX (Remove)");
        }

        auto safeTrack = te::AudioTrack::Ptr (&track);
        auto opts = target != nullptr ? juce::PopupMenu::Options().withTargetComponent (target)
                                      : juce::PopupMenu::Options();
        m.showMenuAsync (opts, [&edit, safeTrack, onChanged] (int id)
        {
            if (safeTrack == nullptr || id == 0) return;

            if (id == 90)
            {
                if (auto* fx = getTrackMidiFx (*safeTrack))
                    fx->setEnabled (! fx->isEnabled());
            }
            else if (id == 91)
            {
                if (auto* fx = getTrackMidiFx (*safeTrack))
                {
                    fx->deleteFromParent();
                    edit.restartPlayback();
                }
            }
            else if (auto* fx = ensureTrackMidiFx (edit, *safeTrack))
            {
                fx->setEnabled (true);
                if (id >= 10 && id <= 15)
                {
                    fx->modeVal = TabLogicMidiFxPlugin::ModeArp;
                    fx->arpDivVal   = (id == 10) ? 1 : ((id == 12 || id == 15) ? 4 : 2);
                    fx->arpStyleVal = (id == 13) ? TabLogicMidiFxPlugin::ArpDown
                                    : ((id == 14 || id == 15) ? TabLogicMidiFxPlugin::ArpUpDown
                                                              : TabLogicMidiFxPlugin::ArpUp);
                }
                else if (id >= 20 && id <= 25)
                {
                    fx->modeVal = TabLogicMidiFxPlugin::ModeChord;
                    fx->chordKindVal = id - 20;
                }
                else if (id >= 30 && id <= 35)
                {
                    static const int sts[6] = { 12, -12, 7, 5, 2, -2 };
                    fx->modeVal = TabLogicMidiFxPlugin::ModeTranspose;
                    fx->transposeVal = sts[id - 30];
                }
                else if (id >= 40 && id <= 43)
                {
                    fx->modeVal = TabLogicMidiFxPlugin::ModeVelocity;
                    if (id == 40)      { fx->velFixedVal = 100; fx->velOffsetVal = 0; }
                    else if (id == 41) { fx->velFixedVal = 120; fx->velOffsetVal = 0; }
                    else if (id == 42) { fx->velFixedVal = 0;   fx->velOffsetVal = -25; }
                    else               { fx->velFixedVal = 0;   fx->velOffsetVal = 25; }
                }
            }

            if (onChanged) onChanged();
        });
    }
}
