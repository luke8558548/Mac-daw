#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"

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
    enum ArpStyle  { ArpUp = 0, ArpDown = 1, ArpUpDown = 2, ArpDownUp = 3, ArpRandom = 4, ArpAsPlayed = 5 };

    explicit TabLogicMidiFxPlugin (te::PluginCreationInfo info)
        : te::Plugin (info)
    {
        auto* um = getUndoManager();
        modeVal.referTo      (state, "midiFxMode",      um, static_cast<int> (ModeArp));
        chordKindVal.referTo (state, "midiFxChord",     um, static_cast<int> (ChordMajor));
        arpStyleVal.referTo  (state, "midiFxArpStyle",  um, static_cast<int> (ArpUp));
        arpDivVal.referTo    (state, "midiFxArpDiv",    um, 2); // 1=1/4, 2=1/8, 3=1/8T, 4=1/16, 6=1/16T, 8=1/32
        arpOctavesVal.referTo (state, "midiFxArpOct",   um, 1); // 1..4 octaves
        arpGateVal.referTo    (state, "midiFxArpGate",  um, 75); // 15..100 %
        arpSwingVal.referTo   (state, "midiFxArpSwing", um, 50); // 50..72 %
        arpLatchVal.referTo   (state, "midiFxArpLatch", um, false);
        arpGrooveVal.referTo  (state, "midiFxArpGroove", um, 0); // 0=Flat, 1=Downbeat, 2=Pulse, 3=Crescendo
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
                const int d = arpDivVal.get();
                const juce::String rate = (d == 1) ? "1/4" : (d == 2) ? "1/8" : (d == 3) ? "1/8T"
                                        : (d == 4) ? "1/16" : (d == 6) ? "1/16T" : "1/32";
                static const char* kDirs[6] = { "Up", "Dn", "U/D", "D/U", "Rnd", "Ord" };
                const juce::String dir = kDirs[juce::jlimit (0, 5, arpStyleVal.get())];
                const juce::String oct = arpOctavesVal.get() > 1 ? (" " + juce::String (arpOctavesVal.get()) + "o") : "";
                const juce::String ltc = arpLatchVal.get() ? " [L]" : "";
                return "Arp " + rate + " " + dir + oct + ltc;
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
                                          arpOctavesVal, arpGateVal, arpSwingVal, arpLatchVal, arpGrooveVal,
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
            const bool latchOn = arpLatchVal.get();

            for (const auto& m : midi)
            {
                if (m.isNoteOn())
                {
                    const int nn = m.getNoteNumber();
                    // In Latch mode, pressing a fresh chord after lifting all keys replaces the latched chord!
                    if (latchOn && physicalHeldNotes.empty())
                    {
                        heldNotes.clear();
                        heldOrderNotes.clear();
                        arpStepIdx = 0;
                    }
                    if (std::find (physicalHeldNotes.begin(), physicalHeldNotes.end(), nn) == physicalHeldNotes.end())
                        physicalHeldNotes.push_back (nn);
                    if (std::find (heldNotes.begin(), heldNotes.end(), nn) == heldNotes.end())
                    {
                        heldNotes.push_back (nn);
                        std::sort (heldNotes.begin(), heldNotes.end());
                        heldOrderNotes.push_back (nn);
                    }
                    lastChannel = m.getChannel();
                    lastVelocity = m.getVelocity();
                    lastSourceId = m.mpeSourceID;
                }
                else if (m.isNoteOff())
                {
                    const int nn = m.getNoteNumber();
                    physicalHeldNotes.erase (std::remove (physicalHeldNotes.begin(), physicalHeldNotes.end(), nn), physicalHeldNotes.end());
                    if (! latchOn)
                    {
                        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), nn), heldNotes.end());
                        heldOrderNotes.erase (std::remove (heldOrderNotes.begin(), heldOrderNotes.end(), nn), heldOrderNotes.end());
                        if (heldNotes.empty() && currentArpNote >= 0)
                        {
                            out.addMidiMessage (juce::MidiMessage::noteOff (lastChannel, currentArpNote), m.getTimeStamp(), lastSourceId);
                            currentArpNote = -1;
                            arpNoteActive = false;
                            arpStepIdx = 0;
                            arpPhaseSec = 0.0;
                        }
                    }
                }
                else
                {
                    out.add (m);
                }
            }

            if (midi.isAllNotesOff)
            {
                if (currentArpNote >= 0 && arpNoteActive)
                    out.addMidiMessage (juce::MidiMessage::noteOff (lastChannel, currentArpNote), 0.0, lastSourceId);
                currentArpNote = -1;
                arpNoteActive = false;
                heldNotes.clear();
                heldOrderNotes.clear();
                physicalHeldNotes.clear();
            }

            if (! heldNotes.empty() && fc.bufferNumSamples > 0)
            {
                const double bpm = juce::jmax (20.0, edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
                const double div = static_cast<double> (juce::jmax (1, arpDivVal.get()));
                const double baseStepSec = (60.0 / bpm) / div;
                const double swingFrac = juce::jlimit (0.50, 0.72, static_cast<double> (arpSwingVal.get()) / 100.0);
                const bool isOddStep = ((arpStepIdx % 2) == 1);
                const double stepSec = baseStepSec * (isOddStep ? (2.0 * (1.0 - swingFrac)) : (2.0 * swingFrac));
                const double gateFrac = juce::jlimit (0.15, 0.98, static_cast<double> (arpGateVal.get()) / 100.0);
                const double gateSec  = stepSec * gateFrac;
                const double blockSec = static_cast<double> (fc.bufferNumSamples) / juce::jmax (8000.0, currentSampleRate);

                // Gate-length note-off cleanly before next step
                if (arpNoteActive && currentArpNote >= 0 && arpPhaseSec >= gateSec && arpPhaseSec < stepSec)
                {
                    out.addMidiMessage (juce::MidiMessage::noteOff (lastChannel, currentArpNote), 0.0, lastSourceId);
                    arpNoteActive = false;
                }

                // Trigger immediately on first press, then step every stepSec
                if (currentArpNote < 0 || arpPhaseSec >= stepSec)
                {
                    if (arpPhaseSec >= stepSec)
                        arpPhaseSec = std::fmod (arpPhaseSec, stepSec);

                    if (currentArpNote >= 0 && arpNoteActive)
                        out.addMidiMessage (juce::MidiMessage::noteOff (lastChannel, currentArpNote), 0.0, lastSourceId);

                    // Build octave-expanded pool (1..4 octaves)
                    const int octs = juce::jlimit (1, 4, arpOctavesVal.get());
                    const auto& basePool = (arpStyleVal.get() == ArpAsPlayed && ! heldOrderNotes.empty()) ? heldOrderNotes : heldNotes;
                    std::vector<int> pool;
                    pool.reserve (basePool.size() * static_cast<size_t> (octs));
                    for (int o = 0; o < octs; ++o)
                        for (int n : basePool)
                            if (n + o * 12 <= 127)
                                pool.push_back (n + o * 12);

                    if (! pool.empty())
                    {
                        const int sz = static_cast<int> (pool.size());
                        int pick = 0;
                        const int st = arpStyleVal.get();
                        if (st == ArpDown)
                        {
                            pick = (sz - 1) - (arpStepIdx % sz);
                        }
                        else if (st == ArpUpDown && sz > 1)
                        {
                            const int cycle = (sz - 1) * 2;
                            const int pos = arpStepIdx % cycle;
                            pick = pos < sz ? pos : (cycle - pos);
                        }
                        else if (st == ArpDownUp && sz > 1)
                        {
                            const int cycle = (sz - 1) * 2;
                            const int pos = arpStepIdx % cycle;
                            pick = pos < sz ? (sz - 1 - pos) : (pos - (sz - 1));
                        }
                        else if (st == ArpRandom)
                        {
                            arpRng = arpRng * 1664525u + 1013904223u;
                            pick = static_cast<int> ((arpRng >> 16) % static_cast<uint32_t> (sz));
                        }
                        else
                        {
                            pick = arpStepIdx % sz;
                        }

                        // Groove velocity shaping
                        int vel = static_cast<int> (lastVelocity);
                        const int gv = arpGrooveVal.get();
                        if (gv == 1)      vel = (arpStepIdx % 4 == 0) ? juce::jmin (127, vel + 18) : juce::jmax (30, vel - 12);
                        else if (gv == 2) vel = (arpStepIdx % 2 == 0) ? juce::jmin (127, vel + 12) : juce::jmax (28, vel - 18);
                        else if (gv == 3) vel = juce::jlimit (35, 127, vel - 22 + (arpStepIdx % 8) * 6);

                        currentArpNote = pool[static_cast<size_t> (juce::jlimit (0, sz - 1, pick))];
                        out.addMidiMessage (juce::MidiMessage::noteOn (lastChannel, currentArpNote, static_cast<juce::uint8> (vel)), 0.0, lastSourceId);
                        arpNoteActive = true;
                        ++arpStepIdx;
                    }
                }
                arpPhaseSec += blockSec;
            }

            midi.swapWith (out);
        }
    }

    juce::CachedValue<int> modeVal, chordKindVal, arpStyleVal, arpDivVal,
                           arpOctavesVal, arpGateVal, arpSwingVal, arpGrooveVal,
                           transposeVal, velFixedVal, velOffsetVal;
    juce::CachedValue<bool> arpLatchVal;

private:
    void resetArpState()
    {
        heldNotes.clear();
        heldOrderNotes.clear();
        physicalHeldNotes.clear();
        currentArpNote = -1;
        arpNoteActive = false;
        arpStepIdx = 0;
        arpPhaseSec = 0.0;
    }

    double currentSampleRate = 48000.0;
    std::vector<int> heldNotes;
    std::vector<int> heldOrderNotes;
    std::vector<int> physicalHeldNotes;
    int currentArpNote = -1;
    bool arpNoteActive = false;
    int arpStepIdx = 0;
    double arpPhaseSec = 0.0;
    uint32_t arpRng = 0x13579bdfu;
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

    /** Logic Pro–style Interactive Arpeggiator Control Panel (CallOutBox). */
    class ArpeggiatorPopover : public juce::Component
    {
    public:
        ArpeggiatorPopover (TabLogicMidiFxPlugin& fxPlugin, std::function<void ()> onChangedCb)
            : fx (fxPlugin), onChanged (std::move (onChangedCb))
        {
            titleLabel.setText ("PROSODY ARPEGGIATOR  (LOGIC MIDI FX)", juce::dontSendNotification);
            titleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
            titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
            addAndMakeVisible (titleLabel);

            latchBtn.setClickingTogglesState (true);
            latchBtn.setToggleState (fx.arpLatchVal.get(), juce::dontSendNotification);
            latchBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kPlayBtnTop.darker (0.15f));
            latchBtn.setTooltip ("Latch: hold chord hands-free until next chord is played");
            latchBtn.onClick = [this] { fx.arpLatchVal = latchBtn.getToggleState(); notify(); };
            addAndMakeVisible (latchBtn);

            static const char* kDirs[6] = { "Up", "Down", "Up/Dn", "Dn/Up", "Rand", "Played" };
            for (int i = 0; i < 6; ++i)
            {
                auto* b = new juce::TextButton (kDirs[i]);
                b->onClick = [this, i] { fx.arpStyleVal = i; syncStyles(); notify(); };
                dirBtns.add (b);
                addAndMakeVisible (b);
            }

            static const std::pair<const char*, int> kRates[6] = {
                { "1/4", 1 }, { "1/8", 2 }, { "1/8T", 3 }, { "1/16", 4 }, { "1/16T", 6 }, { "1/32", 8 }
            };
            for (int i = 0; i < 6; ++i)
            {
                auto* b = new juce::TextButton (kRates[i].first);
                const int dv = kRates[i].second;
                b->onClick = [this, dv] { fx.arpDivVal = dv; syncStyles(); notify(); };
                rateBtns.add (b);
                addAndMakeVisible (b);
            }

            for (int o = 1; o <= 4; ++o)
            {
                auto* b = new juce::TextButton (juce::String (o) + " Oct");
                b->onClick = [this, o] { fx.arpOctavesVal = o; syncStyles(); notify(); };
                octBtns.add (b);
                addAndMakeVisible (b);
            }

            static const char* kGrooves[4] = { "Flat", "Downbeat", "Pulse", "Build" };
            for (int g = 0; g < 4; ++g)
            {
                auto* b = new juce::TextButton (kGrooves[g]);
                b->onClick = [this, g] { fx.arpGrooveVal = g; syncStyles(); notify(); };
                grooveBtns.add (b);
                addAndMakeVisible (b);
            }

            auto setupSlider = [this] (juce::Slider& sl, juce::Label& lb, const juce::String& title, double lo, double hi, double val, std::function<void (int)> onCh)
            {
                lb.setText (title, juce::dontSendNotification);
                lb.setFont (TabLogicTheme::lcdFont (8.8f));
                lb.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
                addAndMakeVisible (lb);

                sl.setSliderStyle (juce::Slider::LinearHorizontal);
                sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 18);
                sl.setRange (lo, hi, 1.0);
                sl.setValue (val, juce::dontSendNotification);
                sl.setTextValueSuffix ("%");
                sl.onValueChange = [this, &sl, onCh] { onCh (static_cast<int> (sl.getValue())); notify(); };
                addAndMakeVisible (sl);
            };
            setupSlider (gateSlider,  gateLabel,  "GATE",  15.0, 98.0, fx.arpGateVal.get(),  [this] (int v) { fx.arpGateVal = v; });
            setupSlider (swingSlider, swingLabel, "SWING", 50.0, 72.0, fx.arpSwingVal.get(), [this] (int v) { fx.arpSwingVal = v; });

            syncStyles();
            setSize (380, 232);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (TabLogicTheme::kPanelBg);
            TabLogicTheme::drawTapeThread (g, 0.0f, 0.0f, static_cast<float> (getWidth()));
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (12, 10);
            auto top = a.removeFromTop (24);
            latchBtn.setBounds (top.removeFromRight (74));
            titleLabel.setBounds (top);

            auto layoutRow = [] (juce::Rectangle<int> row, juce::OwnedArray<juce::TextButton>& btns)
            {
                if (btns.isEmpty()) return;
                const int w = (row.getWidth() - (btns.size() - 1) * 4) / btns.size();
                for (auto* b : btns) { b->setBounds (row.removeFromLeft (w)); row.removeFromLeft (4); }
            };

            a.removeFromTop (8);
            layoutRow (a.removeFromTop (24), dirBtns);
            a.removeFromTop (6);
            layoutRow (a.removeFromTop (24), rateBtns);
            a.removeFromTop (6);
            layoutRow (a.removeFromTop (22), octBtns);
            a.removeFromTop (6);
            layoutRow (a.removeFromTop (22), grooveBtns);
            a.removeFromTop (10);

            auto gRow = a.removeFromTop (24);
            gateLabel.setBounds (gRow.removeFromLeft (46));
            gateSlider.setBounds (gRow);
            a.removeFromTop (6);
            auto sRow = a.removeFromTop (24);
            swingLabel.setBounds (sRow.removeFromLeft (46));
            swingSlider.setBounds (sRow);
        }

    private:
        void notify() { if (onChanged) onChanged(); }
        void syncStyles()
        {
            const int st = fx.arpStyleVal.get();
            for (int i = 0; i < dirBtns.size(); ++i)
                dirBtns[i]->setColour (juce::TextButton::buttonColourId, i == st ? TabLogicTheme::kMenuActive : TabLogicTheme::kPanelDark);

            static const int kDivs[6] = { 1, 2, 3, 4, 6, 8 };
            const int dv = fx.arpDivVal.get();
            for (int i = 0; i < rateBtns.size(); ++i)
                rateBtns[i]->setColour (juce::TextButton::buttonColourId, kDivs[i] == dv ? juce::Colour (0xff275d73) : TabLogicTheme::kPanelDark);

            const int oc = fx.arpOctavesVal.get();
            for (int i = 0; i < octBtns.size(); ++i)
                octBtns[i]->setColour (juce::TextButton::buttonColourId, (i + 1) == oc ? TabLogicTheme::kAmberTape.darker (0.28f) : TabLogicTheme::kPanelDark);

            const int gv = fx.arpGrooveVal.get();
            for (int i = 0; i < grooveBtns.size(); ++i)
                grooveBtns[i]->setColour (juce::TextButton::buttonColourId, i == gv ? TabLogicTheme::kForestAccent.darker (0.15f) : TabLogicTheme::kPanelDark);
        }

        TabLogicMidiFxPlugin& fx;
        std::function<void ()> onChanged;
        juce::Label titleLabel, gateLabel, swingLabel;
        juce::TextButton latchBtn { "LATCH" };
        juce::OwnedArray<juce::TextButton> dirBtns, rateBtns, octBtns, grooveBtns;
        juce::Slider gateSlider, swingSlider;
    };

    inline void showMidiFxMenu (juce::Component* target,
                                te::Edit& edit,
                                te::AudioTrack& track,
                                std::function<void ()> onChanged)
    {
        auto* existing = getTrackMidiFx (track);
        juce::PopupMenu m;
        m.addSectionHeader ("LOGIC MIDI FX");

        m.addItem (9, "Open Arpeggiator Panel (Latch, Octaves, Gate, Swing)...");
        m.addSeparator();

        juce::PopupMenu arpMenu;
        arpMenu.addItem (10, "Arpeggiator  1/4 Up");
        arpMenu.addItem (11, "Arpeggiator  1/8 Up");
        arpMenu.addItem (12, "Arpeggiator  1/16 Up");
        arpMenu.addItem (13, "Arpeggiator  1/8 Down");
        arpMenu.addItem (14, "Arpeggiator  1/8 Up/Down");
        arpMenu.addItem (15, "Arpeggiator  1/16 Up/Down (2 Oct)");
        arpMenu.addItem (16, "Arpeggiator  1/16 Random (2 Oct + Latch)");
        m.addSubMenu ("Arpeggiator Presets", arpMenu);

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
        auto anchorRect = target != nullptr ? target->getScreenBounds() : juce::Rectangle<int> (240, 240, 40, 22);
        auto opts = target != nullptr ? juce::PopupMenu::Options().withTargetComponent (target)
                                      : juce::PopupMenu::Options();
        m.showMenuAsync (opts, [&edit, safeTrack, anchorRect, onChanged] (int id)
        {
            if (safeTrack == nullptr || id == 0) return;

            if (id == 9)
            {
                if (auto* fx = ensureTrackMidiFx (edit, *safeTrack))
                {
                    fx->setEnabled (true);
                    fx->modeVal = TabLogicMidiFxPlugin::ModeArp;
                    if (onChanged) onChanged();
                    auto pop = std::make_unique<ArpeggiatorPopover> (*fx, onChanged);
                    juce::CallOutBox::launchAsynchronously (std::move (pop), anchorRect, nullptr);
                }
                return;
            }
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
                if (id >= 10 && id <= 16)
                {
                    fx->modeVal = TabLogicMidiFxPlugin::ModeArp;
                    fx->arpDivVal   = (id == 10) ? 1 : ((id == 12 || id == 15 || id == 16) ? 4 : 2);
                    fx->arpStyleVal = (id == 13) ? TabLogicMidiFxPlugin::ArpDown
                                    : ((id == 14 || id == 15) ? TabLogicMidiFxPlugin::ArpUpDown
                                    : ((id == 16) ? TabLogicMidiFxPlugin::ArpRandom : TabLogicMidiFxPlugin::ArpUp));
                    fx->arpOctavesVal = (id == 15 || id == 16) ? 2 : 1;
                    fx->arpLatchVal   = (id == 16);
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
