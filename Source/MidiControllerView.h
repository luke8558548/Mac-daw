#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <vector>

namespace te = tracktion;

/**
 * Real-time Tracktion Engine MIDI Keyboard, Sustain/Volume Pedal & Live VST Parameter Mapper plugin!
 * Hosted transparently at the start of a track's plugin list (before the VST3/AU instrument) so:
 *  - Velocity Curves (Linear / Roland Weighted Boost / Synth Punch / Fixed 100) + Offset + Octave/Transpose
 *  - Sustain Pedal (CC64) Polarity Invert (lifesaver switching between Roland & Nektar pedals!)
 *  - Expression / Volume Pedal (CC11 / CC7 / CC1) Remapping + Min Floor / Max Ceiling + Invert
 *  - 8 Live Hardware CC -> VST3/AU Parameter Mappings with 1-Click MIDI Learn!
 * all run live with zero latency during performance and recording.
 */
class TabLogicMidiControlPlugin : public te::Plugin
{
public:
    enum VelCurve    { CurveLinear = 0, CurveWeightedSoft = 1, CurveHardPunch = 2, CurveFixed100 = 3 };
    enum PedalTarget { PedalPassThrough = 0, PedalToCC11 = 1, PedalToCC7 = 2, PedalToCC1 = 3, PedalToTrackVol = 4 };
    static constexpr int kNumMappings = 8;

    struct MappingSlotState
    {
        std::atomic<int>   ccNumber { -1 }; // -1 = unmapped
        std::atomic<float> minVal   { 0.0f };
        std::atomic<float> maxVal   { 1.0f };
        std::atomic<bool>  invert   { false };
        std::atomic<float> lastNorm { 0.0f };
        std::atomic<bool>  dirty    { false };
        juce::String targetPluginName;
        juce::String targetParamName;
    };

    explicit TabLogicMidiControlPlugin (te::PluginCreationInfo info)
        : te::Plugin (info)
    {
        auto* um = getUndoManager();
        profileNameVal.referTo  (state, "midiProfile",      um, juce::String ("Nektar + Vol Pedal"));
        velCurveVal.referTo     (state, "velCurve",         um, static_cast<int> (CurveLinear));
        velOffsetVal.referTo    (state, "velOffset",        um, 0);
        octaveShiftVal.referTo  (state, "octaveShift",      um, 0);
        transposeVal.referTo    (state, "semiTranspose",    um, 0);
        sustainEnableVal.referTo(state, "sustainEnable",    um, true);
        sustainInvertVal.referTo(state, "sustainInvert",    um, false);
        pedalSourceCcVal.referTo(state, "pedalSourceCc",    um, 11); // CC11 Expression (or CC7 Volume)
        pedalTargetVal.referTo  (state, "pedalTarget",      um, static_cast<int> (PedalPassThrough));
        pedalMinPctVal.referTo  (state, "pedalMinPct",      um, 0);
        pedalMaxPctVal.referTo  (state, "pedalMaxPct",      um, 100);
        pedalInvertVal.referTo  (state, "pedalInvert",      um, false);

        loadMappingsFromState();
    }

    ~TabLogicMidiControlPlugin() override
    {
        notifyListenersOfDeletion();
    }

    static const char* getPluginName() { return "MIDI Control"; }
    static constexpr const char* xmlTypeName = "tablogicMidiCtrl";

    static void registerWithEngine (te::Engine& eng)
    {
        eng.getPluginManager().createBuiltInType<TabLogicMidiControlPlugin>();
    }

    juce::String getName() const override { return "MIDI Control"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getShortName (int) override { return "MIDI Ctrl"; }
    juce::String getSelectableDescription() override { return "TabLogic MIDI Controller & Pedal Mapper"; }
    BusLayout getBusses() const override { return {}; }
    int getNumOutputChannelsGivenInputs (int) override { return 0; }
    void getChannelNames (juce::StringArray*, juce::StringArray*) override {}
    bool canBeAddedToClip() override { return false; }
    bool takesMidiInput() override { return true; }
    bool takesAudioInput() override { return false; }
    double getLatencySeconds() override { return 0.0; }

    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    void reset() override {}

    void restorePluginStateFromValueTree (const juce::ValueTree& v) override
    {
        te::copyPropertiesToCachedValues (v, profileNameVal, velCurveVal, velOffsetVal, octaveShiftVal,
                                          transposeVal, sustainEnableVal, sustainInvertVal,
                                          pedalSourceCcVal, pedalTargetVal, pedalMinPctVal,
                                          pedalMaxPctVal, pedalInvertVal);
        loadMappingsFromState();
    }

    static int shapeVelocity (int inVel, int curve, int offset) noexcept
    {
        if (inVel <= 0) return 0;
        if (curve == CurveFixed100) return juce::jlimit (1, 127, 100 + offset);

        const double x = juce::jlimit (0.0, 1.0, static_cast<double> (inVel) / 127.0);
        double y = x;
        if (curve == CurveWeightedSoft)
            y = std::pow (x, 0.70); // Gentle lift for weighted hammer-action keyboards (Roland!)
        else if (curve == CurveHardPunch)
            y = std::pow (x, 1.38); // More dynamic headroom for light synth keys

        return juce::jlimit (1, 127, juce::roundToInt (y * 127.0) + offset);
    }

    void saveMappingsToState()
    {
        auto mapTree = state.getOrCreateChildWithName ("CC_MAPPINGS", nullptr);
        mapTree.removeAllChildren (nullptr);
        for (int i = 0; i < kNumMappings; ++i)
        {
            const auto& m = mappings[static_cast<size_t> (i)];
            juce::ValueTree c ("MAP");
            c.setProperty ("slot",   i, nullptr);
            c.setProperty ("cc",     m.ccNumber.load(), nullptr);
            c.setProperty ("min",    m.minVal.load(), nullptr);
            c.setProperty ("max",    m.maxVal.load(), nullptr);
            c.setProperty ("invert", m.invert.load(), nullptr);
            c.setProperty ("plugin", m.targetPluginName, nullptr);
            c.setProperty ("param",  m.targetParamName, nullptr);
            mapTree.addChild (c, -1, nullptr);
        }
    }

    void loadMappingsFromState()
    {
        auto mapTree = state.getChildWithName ("CC_MAPPINGS");
        if (! mapTree.isValid()) return;
        for (int i = 0; i < mapTree.getNumChildren(); ++i)
        {
            auto c = mapTree.getChild (i);
            const int s = static_cast<int> (c.getProperty ("slot", -1));
            if (s < 0 || s >= kNumMappings) continue;
            auto& m = mappings[static_cast<size_t> (s)];
            m.ccNumber.store (static_cast<int> (c.getProperty ("cc", -1)));
            m.minVal.store   (static_cast<float> (c.getProperty ("min", 0.0f)));
            m.maxVal.store   (static_cast<float> (c.getProperty ("max", 1.0f)));
            m.invert.store   (static_cast<bool> (c.getProperty ("invert", false)));
            m.targetPluginName = c.getProperty ("plugin", "").toString();
            m.targetParamName  = c.getProperty ("param", "").toString();
        }
    }

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.bufferForMidiMessages == nullptr || ! isEnabled())
            return;

        auto& midi = *fc.bufferForMidiMessages;
        if (midi.isEmpty())
            return;

        const int curve     = velCurveVal.get();
        const int vOffset   = velOffsetVal.get();
        const int totalSemi = octaveShiftVal.get() * 12 + transposeVal.get();
        const bool susOn    = sustainEnableVal.get();
        const bool susInv   = sustainInvertVal.get();
        const int pedSrcCc  = pedalSourceCcVal.get();
        const int pedTgt    = pedalTargetVal.get();
        const float pedMin  = juce::jlimit (0.0f, 1.0f, static_cast<float> (pedalMinPctVal.get()) * 0.01f);
        const float pedMax  = juce::jlimit (pedMin, 1.0f, static_cast<float> (pedalMaxPctVal.get()) * 0.01f);
        const bool pedInv   = pedalInvertVal.get();

        te::MidiMessageArray out;
        out.isAllNotesOff = midi.isAllNotesOff;

        for (const auto& m : midi)
        {
            if (m.isNoteOn())
            {
                const int note = juce::jlimit (0, 127, m.getNoteNumber() + totalSemi);
                const int vel  = shapeVelocity (m.getVelocity(), curve, vOffset);
                lastNoteNum.store (note, std::memory_order_relaxed);
                lastNoteVel.store (vel,  std::memory_order_relaxed);
                activityCounter.fetch_add (1, std::memory_order_relaxed);
                out.addMidiMessage (juce::MidiMessage::noteOn (m.getChannel(), note, static_cast<juce::uint8> (vel)),
                                    m.getTimeStamp(), m.mpeSourceID);
                continue;
            }

            if (m.isNoteOff())
            {
                const int note = juce::jlimit (0, 127, m.getNoteNumber() + totalSemi);
                out.addMidiMessage (juce::MidiMessage::noteOff (m.getChannel(), note, m.getVelocity()),
                                    m.getTimeStamp(), m.mpeSourceID);
                continue;
            }

            if (m.isController())
            {
                const int cc  = m.getControllerNumber();
                const int val = m.getControllerValue();
                lastCcNum.store (cc,  std::memory_order_relaxed);
                lastCcVal.store (val, std::memory_order_relaxed);
                activityCounter.fetch_add (1, std::memory_order_relaxed);

                // 1. MIDI Learn capture (any incoming CC binds immediately to the armed slot!)
                const int learnIdx = learningSlotIdx.load (std::memory_order_relaxed);
                if (learnIdx >= 0 && learnIdx < kNumMappings)
                {
                    mappings[static_cast<size_t> (learnIdx)].ccNumber.store (cc, std::memory_order_relaxed);
                    learnedCcResult.store (cc, std::memory_order_relaxed);
                    learningSlotIdx.store (-1, std::memory_order_relaxed);
                }

                // 2. Drive any mapped VST3/AU parameter slots matching this CC
                const float norm01 = static_cast<float> (val) / 127.0f;
                for (int s = 0; s < kNumMappings; ++s)
                {
                    auto& sl = mappings[static_cast<size_t> (s)];
                    if (sl.ccNumber.load (std::memory_order_relaxed) == cc)
                    {
                        const float n = sl.invert.load (std::memory_order_relaxed) ? (1.0f - norm01) : norm01;
                        const float mn = sl.minVal.load (std::memory_order_relaxed);
                        const float mx = sl.maxVal.load (std::memory_order_relaxed);
                        sl.lastNorm.store (juce::jlimit (0.0f, 1.0f, mn + n * (mx - mn)), std::memory_order_relaxed);
                        sl.dirty.store (true, std::memory_order_relaxed);
                    }
                }

                // 3. Sustain Pedal (CC64) polarity invert & live status
                if (cc == 64)
                {
                    if (! susOn)
                        continue; // filtered out
                    const int eff = susInv ? (127 - val) : val;
                    lastSustainDown.store (eff >= 64, std::memory_order_relaxed);
                    out.addMidiMessage (juce::MidiMessage::controllerEvent (m.getChannel(), 64, eff),
                                        m.getTimeStamp(), m.mpeSourceID);
                    continue;
                }

                // 4. Volume / Expression Pedal shaping & remapping (Nektar pedal!)
                if (cc == pedSrcCc)
                {
                    const float raw = pedInv ? (1.0f - norm01) : norm01;
                    const float shaped = juce::jlimit (0.0f, 1.0f, pedMin + raw * (pedMax - pedMin));
                    lastPedalVal01.store (shaped, std::memory_order_relaxed);

                    if (pedTgt == PedalToTrackVol)
                    {
                        pendingTrackVolNorm.store (shaped, std::memory_order_relaxed);
                        trackVolPedalDirty.store (true, std::memory_order_relaxed);
                        continue;
                    }

                    const int outCc = (pedTgt == PedalToCC11) ? 11
                                    : (pedTgt == PedalToCC7)  ? 7
                                    : (pedTgt == PedalToCC1)  ? 1
                                                              : cc;
                    const int outVal = juce::jlimit (0, 127, juce::roundToInt (shaped * 127.0f));
                    out.addMidiMessage (juce::MidiMessage::controllerEvent (m.getChannel(), outCc, outVal),
                                        m.getTimeStamp(), m.mpeSourceID);
                    continue;
                }
            }

            out.add (m);
        }

        midi.swapWith (out);
    }

    // Persisted CachedValues
    juce::CachedValue<juce::String> profileNameVal;
    juce::CachedValue<int>  velCurveVal, velOffsetVal, octaveShiftVal, transposeVal;
    juce::CachedValue<bool> sustainEnableVal, sustainInvertVal;
    juce::CachedValue<int>  pedalSourceCcVal, pedalTargetVal, pedalMinPctVal, pedalMaxPctVal;
    juce::CachedValue<bool> pedalInvertVal;

    // Lock-free live telemetry & VST mapping state
    std::array<MappingSlotState, kNumMappings> mappings;
    std::atomic<int>   learningSlotIdx { -1 };
    std::atomic<int>   learnedCcResult { -1 };
    std::atomic<int>   lastNoteNum { -1 };
    std::atomic<int>   lastNoteVel { 0 };
    std::atomic<int>   lastCcNum   { -1 };
    std::atomic<int>   lastCcVal   { 0 };
    std::atomic<int>   activityCounter { 0 };
    std::atomic<bool>  lastSustainDown { false };
    std::atomic<float> lastPedalVal01  { 1.0f };
    std::atomic<float> pendingTrackVolNorm { 0.8f };
    std::atomic<bool>  trackVolPedalDirty  { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TabLogicMidiControlPlugin)
};

namespace TabLogicMidiControl
{
    inline TabLogicMidiControlPlugin* getTrackController (te::AudioTrack& track)
    {
        for (auto* p : track.pluginList)
            if (auto* mc = dynamic_cast<TabLogicMidiControlPlugin*> (p))
                return mc;
        return nullptr;
    }

    inline TabLogicMidiControlPlugin* ensureTrackController (te::Edit& edit, te::AudioTrack& track)
    {
        if (auto* existing = getTrackController (track))
            return existing;
        if (auto plug = edit.getPluginCache().createNewPlugin (TabLogicMidiControlPlugin::xmlTypeName, {}))
        {
            track.pluginList.insertPlugin (*plug, 0, nullptr);
            return dynamic_cast<TabLogicMidiControlPlugin*> (plug.get());
        }
        return nullptr;
    }

    inline void applyHardwareProfile (TabLogicMidiControlPlugin& ctrl, int profileId)
    {
        if (profileId == 1) // Nektar + Sustain + Vol Pedal
        {
            ctrl.profileNameVal   = "Nektar + Vol Pedal";
            ctrl.velCurveVal      = TabLogicMidiControlPlugin::CurveLinear;
            ctrl.velOffsetVal     = 0;
            ctrl.sustainEnableVal = true;
            ctrl.sustainInvertVal = false;
            ctrl.pedalSourceCcVal = 11; // Expression/Volume pedal
            ctrl.pedalTargetVal   = TabLogicMidiControlPlugin::PedalToCC11;
            ctrl.pedalMinPctVal   = 15; // Musical floor so heel-down stays warm
            ctrl.pedalMaxPctVal   = 100;
            ctrl.pedalInvertVal   = false;
        }
        else if (profileId == 2) // Roland Weighted + Sustain
        {
            ctrl.profileNameVal   = "Roland Weighted";
            ctrl.velCurveVal      = TabLogicMidiControlPlugin::CurveWeightedSoft;
            ctrl.velOffsetVal     = 8; // Gentle lift for weighted hammer-action keys!
            ctrl.sustainEnableVal = true;
            ctrl.sustainInvertVal = false;
            ctrl.pedalSourceCcVal = 11;
            ctrl.pedalTargetVal   = TabLogicMidiControlPlugin::PedalPassThrough;
            ctrl.pedalMinPctVal   = 0;
            ctrl.pedalMaxPctVal   = 100;
            ctrl.pedalInvertVal   = false;
        }
        else // Neutral Linear
        {
            ctrl.profileNameVal   = "Linear Default";
            ctrl.velCurveVal      = TabLogicMidiControlPlugin::CurveLinear;
            ctrl.velOffsetVal     = 0;
            ctrl.octaveShiftVal   = 0;
            ctrl.transposeVal     = 0;
            ctrl.sustainEnableVal = true;
            ctrl.sustainInvertVal = false;
            ctrl.pedalSourceCcVal = 11;
            ctrl.pedalTargetVal   = TabLogicMidiControlPlugin::PedalPassThrough;
            ctrl.pedalMinPctVal   = 0;
            ctrl.pedalMaxPctVal   = 100;
            ctrl.pedalInvertVal   = false;
        }
    }
}

/**
 * Dedicated Bottom-Dock Hardware MIDI, Pedal & Live VST Mapping Console!
 * Replaces Chord Pads with a live keyboardist's command center built for Nektar + Roland rigs.
 */
class MidiControllerView : public juce::Component,
                           private juce::Timer
{
public:
    explicit MidiControllerView (te::Edit& editToUse)
        : edit (editToUse)
    {
        auto styleHdr = [] (juce::Label& l, const juce::String& txt)
        {
            l.setText (txt, juce::dontSendNotification);
            l.setFont (TabLogicTheme::uiFont (10.2f, true));
            l.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        };
        auto styleSub = [] (juce::Label& l, const juce::String& txt)
        {
            l.setText (txt, juce::dontSendNotification);
            l.setFont (TabLogicTheme::uiFont (9.5f, false));
            l.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        };

        styleHdr (kbHdr,     "KEYBOARD & VELOCITY");
        styleHdr (pedalHdr,  "SUSTAIN & VOLUME PEDALS");
        styleHdr (mapHdr,    "VST PARAMETER MIDI LEARN (CC -> VST)");
        addAndMakeVisible (kbHdr);
        addAndMakeVisible (pedalHdr);
        addAndMakeVisible (mapHdr);

        // Hardware Profile Quick Presets (Nektar vs Roland Weighted vs Linear)
        nektarBtn.setTooltip ("Configure for Nektar MIDI keyboard + Sustain + Volume/Expression Pedal");
        rolandBtn.setTooltip ("Configure for Roland weighted hammer-action keyboard + Sustain Pedal");
        linearBtn.setTooltip ("Reset to flat linear MIDI pass-through");
        nektarBtn.onClick = [this] { applyProfile (1); };
        rolandBtn.onClick = [this] { applyProfile (2); };
        linearBtn.onClick = [this] { applyProfile (3); };
        addAndMakeVisible (nektarBtn);
        addAndMakeVisible (rolandBtn);
        addAndMakeVisible (linearBtn);

        styleSub (midiInLbl, "MIDI Input");
        addAndMakeVisible (midiInLbl);
        midiInBox.onChange = [this]
        {
            if (isSyncing) return;
            if (onMidiInputSelected)
                onMidiInputSelected (midiInBox.getText());
        };
        addAndMakeVisible (midiInBox);

        styleSub (curveLbl, "Touch Curve");
        addAndMakeVisible (curveLbl);
        curveBox.addItem ("Linear (Standard)", 1);
        curveBox.addItem ("Roland Weighted (Soft Boost)", 2);
        curveBox.addItem ("Synth Punch (Hard)", 3);
        curveBox.addItem ("Fixed Velocity (100)", 4);
        curveBox.onChange = [this]
        {
            if (isSyncing) return;
            if (auto* c = ensureController()) { c->velCurveVal = curveBox.getSelectedId() - 1; repaint(); }
        };
        addAndMakeVisible (curveBox);

        styleSub (velOffLbl, "Vel Boost");
        addAndMakeVisible (velOffLbl);
        velOffSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        velOffSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, 16);
        velOffSlider.setRange (-40, 40, 1);
        velOffSlider.setDoubleClickReturnValue (true, 0);
        velOffSlider.onValueChange = [this]
        {
            if (isSyncing) return;
            if (auto* c = ensureController()) { c->velOffsetVal = static_cast<int> (velOffSlider.getValue()); repaint(); }
        };
        addAndMakeVisible (velOffSlider);

        styleSub (octLbl, "Octave / Key");
        addAndMakeVisible (octLbl);
        octDownBtn.onClick = [this] { adjustOctave (-1); };
        octUpBtn.onClick   = [this] { adjustOctave (+1); };
        octValLbl.setJustificationType (juce::Justification::centred);
        octValLbl.setFont (TabLogicTheme::lcdFont (10.2f));
        octValLbl.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
        addAndMakeVisible (octDownBtn);
        addAndMakeVisible (octValLbl);
        addAndMakeVisible (octUpBtn);

        semiDownBtn.onClick = [this] { adjustTranspose (-1); };
        semiUpBtn.onClick   = [this] { adjustTranspose (+1); };
        semiValLbl.setJustificationType (juce::Justification::centred);
        semiValLbl.setFont (TabLogicTheme::lcdFont (10.2f));
        semiValLbl.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        addAndMakeVisible (semiDownBtn);
        addAndMakeVisible (semiValLbl);
        addAndMakeVisible (semiUpBtn);

        // Middle Column: Sustain & Volume/Expression Pedal controls
        sustainEnableBtn.setClickingTogglesState (true);
        sustainEnableBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kForestAccent);
        sustainEnableBtn.onClick = [this]
        {
            if (isSyncing) return;
            if (auto* c = ensureController()) c->sustainEnableVal = sustainEnableBtn.getToggleState();
        };
        addAndMakeVisible (sustainEnableBtn);

        sustainInvertBtn.setClickingTogglesState (true);
        sustainInvertBtn.setTooltip ("Flip Sustain Pedal polarity (instant fix for Roland vs Nektar pedals!)");
        sustainInvertBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.25f));
        sustainInvertBtn.onClick = [this]
        {
            if (isSyncing) return;
            if (auto* c = ensureController()) c->sustainInvertVal = sustainInvertBtn.getToggleState();
        };
        addAndMakeVisible (sustainInvertBtn);

        styleSub (pedalSrcLbl, "Pedal In");
        styleSub (pedalTgtLbl, "Send To");
        styleSub (pedalRngLbl, "Min / Max %");
        addAndMakeVisible (pedalSrcLbl);
        addAndMakeVisible (pedalTgtLbl);
        addAndMakeVisible (pedalRngLbl);

        pedalSrcBox.addItem ("CC11 Expression", 11);
        pedalSrcBox.addItem ("CC7 Volume",      7);
        pedalSrcBox.addItem ("CC1 Mod Wheel",   1);
        pedalSrcBox.addItem ("CC4 Foot Ctrl",   4);
        pedalSrcBox.onChange = [this]
        {
            if (isSyncing) return;
            if (auto* c = ensureController()) c->pedalSourceCcVal = pedalSrcBox.getSelectedId();
        };
        addAndMakeVisible (pedalSrcBox);

        pedalTgtBox.addItem ("Pass Through (As-Is)",     1);
        pedalTgtBox.addItem ("CC11 Expression (VST)",    2);
        pedalTgtBox.addItem ("CC7 Channel Volume (VST)", 3);
        pedalTgtBox.addItem ("CC1 Mod Wheel (Filter)",   4);
        pedalTgtBox.addItem ("DAW Track Fader Volume",   5);
        pedalTgtBox.onChange = [this]
        {
            if (isSyncing) return;
            if (auto* c = ensureController()) c->pedalTargetVal = pedalTgtBox.getSelectedId() - 1;
        };
        addAndMakeVisible (pedalTgtBox);

        pedalMinSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        pedalMinSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 32, 16);
        pedalMinSlider.setRange (0, 95, 1);
        pedalMinSlider.onValueChange = [this]
        {
            if (isSyncing) return;
            if (auto* c = ensureController()) c->pedalMinPctVal = static_cast<int> (pedalMinSlider.getValue());
        };
        addAndMakeVisible (pedalMinSlider);

        pedalMaxSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        pedalMaxSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 32, 16);
        pedalMaxSlider.setRange (5, 100, 1);
        pedalMaxSlider.onValueChange = [this]
        {
            if (isSyncing) return;
            if (auto* c = ensureController()) c->pedalMaxPctVal = static_cast<int> (pedalMaxSlider.getValue());
        };
        addAndMakeVisible (pedalMaxSlider);

        pedalInvertBtn.setClickingTogglesState (true);
        pedalInvertBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.25f));
        pedalInvertBtn.onClick = [this]
        {
            if (isSyncing) return;
            if (auto* c = ensureController()) c->pedalInvertVal = pedalInvertBtn.getToggleState();
        };
        addAndMakeVisible (pedalInvertBtn);

        midiMonitorLbl.setFont (TabLogicTheme::lcdFont (9.4f));
        midiMonitorLbl.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
        midiMonitorLbl.setText ("MIDI Monitor: Ready (play keys or press pedal)", juce::dontSendNotification);
        addAndMakeVisible (midiMonitorLbl);

        // Right Column: 6 Live Hardware CC -> VST Parameter Mapping Rows with 1-Click MIDI Learn!
        clearMapsBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        clearMapsBtn.onClick = [this]
        {
            if (auto* c = ensureController())
            {
                c->learningSlotIdx.store (-1);
                for (auto& sl : c->mappings)
                {
                    sl.ccNumber.store (-1);
                    sl.targetPluginName.clear();
                    sl.targetParamName.clear();
                }
                c->saveMappingsToState();
                refreshFromTrack();
            }
        };
        addAndMakeVisible (clearMapsBtn);

        for (int i = 0; i < kVisibleRows; ++i)
        {
            auto& row = mapRows[static_cast<size_t> (i)];
            row.learnBtn.setButtonText ("Learn");
            row.learnBtn.onClick = [this, i]
            {
                if (auto* c = ensureController())
                {
                    const int cur = c->learningSlotIdx.load();
                    c->learningSlotIdx.store (cur == i ? -1 : i);
                    updateLearnButtonStates();
                }
            };
            addAndMakeVisible (row.learnBtn);

            row.ccBox.addItem ("--", 1000);
            static constexpr int kCommonCCs[10] = { 1, 7, 11, 64, 71, 74, 16, 17, 18, 19 };
            for (int cc : kCommonCCs)
                row.ccBox.addItem ("CC" + juce::String (cc), cc + 1);
            for (int cc = 20; cc <= 31; ++cc)
                row.ccBox.addItem ("CC" + juce::String (cc), cc + 1);
            row.ccBox.onChange = [this, i]
            {
                if (isSyncing) return;
                if (auto* c = ensureController())
                {
                    const int id = mapRows[static_cast<size_t> (i)].ccBox.getSelectedId();
                    c->mappings[static_cast<size_t> (i)].ccNumber.store (id == 1000 ? -1 : (id - 1));
                    c->saveMappingsToState();
                }
            };
            addAndMakeVisible (row.ccBox);

            row.paramBox.onChange = [this, i]
            {
                if (isSyncing) return;
                if (auto* c = ensureController())
                {
                    const int selIdx = mapRows[static_cast<size_t> (i)].paramBox.getSelectedId() - 2;
                    auto& sl = c->mappings[static_cast<size_t> (i)];
                    if (selIdx >= 0 && selIdx < static_cast<int> (availableParams.size()))
                    {
                        sl.targetPluginName = availableParams[static_cast<size_t> (selIdx)].pluginName;
                        sl.targetParamName  = availableParams[static_cast<size_t> (selIdx)].paramName;
                    }
                    else
                    {
                        sl.targetPluginName.clear();
                        sl.targetParamName.clear();
                    }
                    c->saveMappingsToState();
                }
            };
            addAndMakeVisible (row.paramBox);

            row.clearBtn.setButtonText ("X");
            row.clearBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            row.clearBtn.onClick = [this, i]
            {
                if (auto* c = ensureController())
                {
                    auto& sl = c->mappings[static_cast<size_t> (i)];
                    sl.ccNumber.store (-1);
                    sl.targetPluginName.clear();
                    sl.targetParamName.clear();
                    c->saveMappingsToState();
                    refreshFromTrack();
                }
            };
            addAndMakeVisible (row.clearBtn);
        }

        refreshFromTrack();
        startTimerHz (30);
    }

    ~MidiControllerView() override
    {
        stopTimer();
    }

    void setTrackIndex (int idx)
    {
        selectedTrackIdx = juce::jmax (0, idx);
        refreshFromTrack();
    }

    void setSelectedMidiInputName (const juce::String& name)
    {
        selectedMidiInputName = name;
        refreshMidiInputList();
    }

    void refreshFromTrack()
    {
        isSyncing = true;
        refreshMidiInputList();
        rebuildAvailableParams();

        auto* t = getSelectedTrack();
        auto* c = (t != nullptr) ? TabLogicMidiControl::getTrackController (*t) : nullptr;

        const juce::String prof = c != nullptr ? c->profileNameVal.get() : "Nektar + Vol Pedal";
        nektarBtn.setColour (juce::TextButton::buttonColourId,
                             prof.containsIgnoreCase ("Nektar") ? TabLogicTheme::kPlaySurfaceBdr : TabLogicTheme::kPanelDark);
        rolandBtn.setColour (juce::TextButton::buttonColourId,
                             prof.containsIgnoreCase ("Roland") ? TabLogicTheme::kForestAccent : TabLogicTheme::kPanelDark);
        linearBtn.setColour (juce::TextButton::buttonColourId,
                             prof.containsIgnoreCase ("Linear") ? TabLogicTheme::kMenuActive : TabLogicTheme::kPanelDark);

        curveBox.setSelectedId ((c != nullptr ? c->velCurveVal.get() : 0) + 1, juce::dontSendNotification);
        velOffSlider.setValue (c != nullptr ? c->velOffsetVal.get() : 0, juce::dontSendNotification);
        const int oct = c != nullptr ? c->octaveShiftVal.get() : 0;
        const int st  = c != nullptr ? c->transposeVal.get()   : 0;
        octValLbl.setText ("Oct " + juce::String (oct >= 0 ? "+" : "") + juce::String (oct), juce::dontSendNotification);
        semiValLbl.setText ("Key " + juce::String (st >= 0 ? "+" : "") + juce::String (st), juce::dontSendNotification);

        sustainEnableBtn.setToggleState (c != nullptr ? c->sustainEnableVal.get() : true, juce::dontSendNotification);
        sustainInvertBtn.setToggleState (c != nullptr ? c->sustainInvertVal.get() : false, juce::dontSendNotification);
        pedalSrcBox.setSelectedId (c != nullptr ? c->pedalSourceCcVal.get() : 11, juce::dontSendNotification);
        pedalTgtBox.setSelectedId ((c != nullptr ? c->pedalTargetVal.get() : 0) + 1, juce::dontSendNotification);
        pedalMinSlider.setValue (c != nullptr ? c->pedalMinPctVal.get() : 0, juce::dontSendNotification);
        pedalMaxSlider.setValue (c != nullptr ? c->pedalMaxPctVal.get() : 100, juce::dontSendNotification);
        pedalInvertBtn.setToggleState (c != nullptr ? c->pedalInvertVal.get() : false, juce::dontSendNotification);

        for (int i = 0; i < kVisibleRows; ++i)
        {
            auto& row = mapRows[static_cast<size_t> (i)];
            const int cc = (c != nullptr) ? c->mappings[static_cast<size_t> (i)].ccNumber.load() : -1;
            if (cc >= 0)
            {
                if (row.ccBox.indexOfItemId (cc + 1) < 0)
                    row.ccBox.addItem ("CC" + juce::String (cc), cc + 1);
                row.ccBox.setSelectedId (cc + 1, juce::dontSendNotification);
            }
            else
            {
                row.ccBox.setSelectedId (1000, juce::dontSendNotification);
            }

            row.paramBox.clear (juce::dontSendNotification);
            row.paramBox.addItem ("-- Choose VST Parameter --", 1);
            int matchId = 1;
            const juce::String wantPlug = (c != nullptr) ? c->mappings[static_cast<size_t> (i)].targetPluginName : "";
            const juce::String wantPar  = (c != nullptr) ? c->mappings[static_cast<size_t> (i)].targetParamName  : "";

            for (size_t p = 0; p < availableParams.size(); ++p)
            {
                const int itemId = static_cast<int> (p) + 2;
                row.paramBox.addItem (availableParams[p].displayName, itemId);
                if (wantPar.isNotEmpty()
                    && availableParams[p].pluginName == wantPlug
                    && availableParams[p].paramName == wantPar)
                    matchId = itemId;
            }
            row.paramBox.setSelectedId (matchId, juce::dontSendNotification);
        }

        updateLearnButtonStates();
        isSyncing = false;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg);

        auto drawCard = [&g] (juce::Rectangle<int> r)
        {
            if (r.isEmpty()) return;
            g.setColour (TabLogicTheme::kPanelBg);
            g.fillRoundedRectangle (r.toFloat(), 7.0f);
            g.setColour (TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 7.0f, 1.0f);
        };
        drawCard (leftCard);
        drawCard (midCard);
        drawCard (rightCard);

        auto* t = getSelectedTrack();
        auto* c = (t != nullptr) ? TabLogicMidiControl::getTrackController (*t) : nullptr;

        // Draw Velocity Curve preview graph inside Left Card with crisp calibration gridlines
        if (! curvePreviewRect.isEmpty())
        {
            auto r = curvePreviewRect.toFloat();
            g.setColour (TabLogicTheme::kForestBg.darker (0.28f));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (TabLogicTheme::kGridSub.withAlpha (0.55f));
            for (int k = 1; k < 4; ++k)
            {
                const float gx = r.getX() + r.getWidth()  * (static_cast<float> (k) / 4.0f);
                const float gy = r.getY() + r.getHeight() * (static_cast<float> (k) / 4.0f);
                g.drawVerticalLine   (static_cast<int> (gx), r.getY(), r.getBottom());
                g.drawHorizontalLine (static_cast<int> (gy), r.getX(), r.getRight());
            }
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.24f));
            g.drawLine (r.getX(), r.getBottom(), r.getRight(), r.getY(), 0.9f); // linear ref diagonal

            const int curve  = c != nullptr ? c->velCurveVal.get()  : 0;
            const int offset = c != nullptr ? c->velOffsetVal.get() : 0;
            juce::Path p;
            for (int s = 0; s <= 32; ++s)
            {
                const int inV = juce::jlimit (1, 127, juce::roundToInt (static_cast<double> (s) * 127.0 / 32.0));
                const int outV = TabLogicMidiControlPlugin::shapeVelocity (inV, curve, offset);
                const float x = r.getX() + (static_cast<float> (s) / 32.0f) * r.getWidth();
                const float y = r.getBottom() - (static_cast<float> (outV) / 127.0f) * r.getHeight();
                if (s == 0) p.startNewSubPath (x, y);
                else p.lineTo (x, y);
            }
            g.setColour (TabLogicTheme::kAmberTape);
            g.strokePath (p, juce::PathStrokeType (2.0f));
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.55f));
            g.setFont (TabLogicTheme::lcdFont (7.6f));
            g.drawText ("OUT", r.reduced (4, 2).withHeight (10).toNearestInt(), juce::Justification::centredLeft);
            g.drawText ("IN",  r.reduced (4, 2).removeFromBottom (10).toNearestInt(), juce::Justification::centredRight);
            g.setColour (TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (r, 4.0f, 0.8f);
        }

        // Draw Live Sustain LED & Volume/Expression Pedal Level Meter inside Middle Card
        if (! sustainLedRect.isEmpty())
        {
            const bool down = (c != nullptr) && c->lastSustainDown.load (std::memory_order_relaxed);
            auto sr = sustainLedRect.toFloat();
            g.setColour (down ? TabLogicTheme::kForestAccent : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (sr, 4.0f);
            g.setColour (down ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (sr, 4.0f, 0.9f);
            g.setColour (down ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::lcdFont (8.8f));
            g.drawText (down ? "PEDAL DOWN" : "PEDAL UP", sr.toNearestInt(), juce::Justification::centred);
        }

        if (! pedalMeterRect.isEmpty())
        {
            const float val = (c != nullptr) ? c->lastPedalVal01.load (std::memory_order_relaxed) : 1.0f;
            auto pr = pedalMeterRect.toFloat();
            g.setColour (TabLogicTheme::kForestBg.darker (0.3f));
            g.fillRoundedRectangle (pr, 3.5f);
            g.setColour (juce::Colour (0xff36c9b8));
            g.fillRoundedRectangle (pr.withWidth (juce::jmax (3.0f, pr.getWidth() * val)), 3.5f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (8.4f));
            g.drawText ("Pedal " + juce::String (juce::roundToInt (val * 100.0f)) + "%",
                        pr.toNearestInt(), juce::Justification::centred);
        }

        // Draw live CC activity bars beside each VST mapping row
        for (int i = 0; i < kVisibleRows; ++i)
        {
            const auto& br = mapRows[static_cast<size_t> (i)].meterRect;
            if (br.isEmpty()) continue;
            const float v = (c != nullptr) ? c->mappings[static_cast<size_t> (i)].lastNorm.load (std::memory_order_relaxed) : 0.0f;
            const bool mapped = (c != nullptr) && c->mappings[static_cast<size_t> (i)].ccNumber.load (std::memory_order_relaxed) >= 0;
            g.setColour (TabLogicTheme::kForestBg.darker (0.28f));
            g.fillRoundedRectangle (br.toFloat(), 3.0f);
            if (mapped && v > 0.005f)
            {
                g.setColour (TabLogicTheme::kAmberTape);
                g.fillRoundedRectangle (br.toFloat().withWidth (juce::jmax (2.0f, static_cast<float> (br.getWidth()) * v)), 3.0f);
            }
        }
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (8, 6);
        const int gap = 8;
        const int leftW = juce::jlimit (220, 290, a.getWidth() / 4);
        const int midW  = juce::jlimit (240, 310, a.getWidth() / 4 + 20);

        leftCard = a.removeFromLeft (leftW);
        a.removeFromLeft (gap);
        midCard = a.removeFromLeft (midW);
        a.removeFromLeft (gap);
        rightCard = a;

        // Left Card: Hardware Profiles + MIDI Input + Velocity Curve + Octave/Key
        {
            auto c = leftCard.reduced (10, 8);
            kbHdr.setBounds (c.removeFromTop (15));
            c.removeFromTop (4);

            auto profRow = c.removeFromTop (22);
            const int pw = (profRow.getWidth() - 8) / 3;
            nektarBtn.setBounds (profRow.removeFromLeft (pw));
            profRow.removeFromLeft (4);
            rolandBtn.setBounds (profRow.removeFromLeft (pw));
            profRow.removeFromLeft (4);
            linearBtn.setBounds (profRow);
            c.removeFromTop (6);

            auto r1 = c.removeFromTop (21);
            midiInLbl.setBounds (r1.removeFromLeft (68));
            midiInBox.setBounds (r1);
            c.removeFromTop (5);

            auto r2 = c.removeFromTop (21);
            curveLbl.setBounds (r2.removeFromLeft (68));
            curveBox.setBounds (r2);
            c.removeFromTop (5);

            auto r3 = c.removeFromTop (20);
            velOffLbl.setBounds (r3.removeFromLeft (68));
            velOffSlider.setBounds (r3);
            c.removeFromTop (5);

            auto r4 = c.removeFromTop (21);
            octLbl.setBounds (r4.removeFromLeft (68));
            octDownBtn.setBounds (r4.removeFromLeft (22));
            octValLbl.setBounds (r4.removeFromLeft (44));
            octUpBtn.setBounds (r4.removeFromLeft (22));
            r4.removeFromLeft (6);
            semiDownBtn.setBounds (r4.removeFromLeft (22));
            semiValLbl.setBounds (r4.removeFromLeft (44));
            semiUpBtn.setBounds (r4.removeFromLeft (22));
            c.removeFromTop (6);

            curvePreviewRect = c;
        }

        // Middle Card: Sustain Pedal + Expression/Volume Pedal + Live MIDI Monitor
        {
            auto c = midCard.reduced (10, 8);
            pedalHdr.setBounds (c.removeFromTop (15));
            c.removeFromTop (5);

            auto sRow = c.removeFromTop (22);
            sustainEnableBtn.setBounds (sRow.removeFromLeft (72));
            sRow.removeFromLeft (4);
            sustainInvertBtn.setBounds (sRow.removeFromLeft (98));
            sRow.removeFromLeft (6);
            sustainLedRect = sRow;
            c.removeFromTop (7);

            auto p1 = c.removeFromTop (21);
            pedalSrcLbl.setBounds (p1.removeFromLeft (60));
            pedalSrcBox.setBounds (p1);
            c.removeFromTop (5);

            auto p2 = c.removeFromTop (21);
            pedalTgtLbl.setBounds (p2.removeFromLeft (60));
            pedalTgtBox.setBounds (p2);
            c.removeFromTop (5);

            auto p3 = c.removeFromTop (20);
            pedalRngLbl.setBounds (p3.removeFromLeft (60));
            const int half = (p3.getWidth() - 4) / 2;
            pedalMinSlider.setBounds (p3.removeFromLeft (half));
            p3.removeFromLeft (4);
            pedalMaxSlider.setBounds (p3);
            c.removeFromTop (6);

            auto p4 = c.removeFromTop (20);
            pedalInvertBtn.setBounds (p4.removeFromLeft (86));
            p4.removeFromLeft (6);
            pedalMeterRect = p4;
            c.removeFromTop (6);

            midiMonitorLbl.setBounds (c.removeFromBottom (18));
        }

        // Right Card: 6 Live VST Parameter MIDI Learn Mapping Rows
        {
            auto c = rightCard.reduced (10, 8);
            auto hdr = c.removeFromTop (18);
            clearMapsBtn.setBounds (hdr.removeFromRight (64));
            mapHdr.setBounds (hdr);
            c.removeFromTop (6);

            const int rowH = juce::jlimit (20, 26, (c.getHeight() - (kVisibleRows - 1) * 4) / kVisibleRows);
            for (int i = 0; i < kVisibleRows; ++i)
            {
                auto r = c.removeFromTop (rowH);
                auto& mr = mapRows[static_cast<size_t> (i)];
                mr.learnBtn.setBounds (r.removeFromLeft (56));
                r.removeFromLeft (4);
                mr.ccBox.setBounds (r.removeFromLeft (66));
                r.removeFromLeft (4);
                mr.clearBtn.setBounds (r.removeFromRight (22));
                r.removeFromRight (4);
                mr.meterRect = r.removeFromRight (48).reduced (0, 3);
                r.removeFromRight (5);
                mr.paramBox.setBounds (r);
                c.removeFromTop (4);
            }
        }
    }

    std::function<void (const juce::String&)> onMidiInputSelected;
    std::function<void ()> onMixChanged;

private:
    static constexpr int kVisibleRows = 6;

    struct ParamOption
    {
        juce::String pluginName;
        juce::String paramName;
        juce::String displayName;
        te::AutomatableParameter* param = nullptr;
    };

    struct MapRow
    {
        juce::TextButton learnBtn;
        juce::ComboBox   ccBox;
        juce::ComboBox   paramBox;
        juce::TextButton clearBtn;
        juce::Rectangle<int> meterRect;
    };

    te::AudioTrack* getSelectedTrack() const
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return nullptr;
        return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
    }

    TabLogicMidiControlPlugin* ensureController()
    {
        auto* t = getSelectedTrack();
        if (t == nullptr) return nullptr;
        return TabLogicMidiControl::ensureTrackController (edit, *t);
    }

    void applyProfile (int profileId)
    {
        if (auto* c = ensureController())
        {
            TabLogicMidiControl::applyHardwareProfile (*c, profileId);
            refreshFromTrack();
        }
    }

    void adjustOctave (int delta)
    {
        if (auto* c = ensureController())
        {
            c->octaveShiftVal = juce::jlimit (-2, 2, c->octaveShiftVal.get() + delta);
            refreshFromTrack();
        }
    }

    void adjustTranspose (int delta)
    {
        if (auto* c = ensureController())
        {
            c->transposeVal = juce::jlimit (-12, 12, c->transposeVal.get() + delta);
            refreshFromTrack();
        }
    }

    void refreshMidiInputList()
    {
        midiInBox.clear (juce::dontSendNotification);
        midiInBox.addItem ("All MIDI Ins", 1);
        int id = 2;
        int selId = 1;
        for (auto* inInst : edit.getAllInputDevices())
        {
            if (inInst->getInputDevice().isMidi())
            {
                const auto nm = inInst->getInputDevice().getName();
                if (nm != "All MIDI Ins")
                {
                    midiInBox.addItem (nm, id);
                    if (nm == selectedMidiInputName) selId = id;
                    ++id;
                }
            }
        }
        midiInBox.setSelectedId (selId, juce::dontSendNotification);
    }

    void rebuildAvailableParams()
    {
        availableParams.clear();
        auto* t = getSelectedTrack();
        if (t == nullptr) return;

        // Track Volume & Pan always available
        if (auto* vp = t->getVolumePlugin())
        {
            if (vp->volParam != nullptr) availableParams.push_back ({ "Track", "Volume", "Track: Volume", vp->volParam.get() });
            if (vp->panParam != nullptr) availableParams.push_back ({ "Track", "Pan",    "Track: Pan",    vp->panParam.get() });
        }

        // All parameters from loaded Instrument + Audio FX VST3/AU plugins!
        auto addPluginParams = [this] (te::ExternalPlugin* ext)
        {
            if (ext == nullptr) return;
            const auto pName = ext->getName();
            int added = 0;
            for (auto* ap : ext->getAutomatableParameters())
            {
                if (ap == nullptr) continue;
                const auto nm = ap->getParameterName().trim();
                if (nm.isEmpty()) continue;
                availableParams.push_back ({ pName, nm, pName + ": " + nm, ap });
                if (++added >= 48) break;
            }
        };

        if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*t))
            addPluginParams (inst);
        for (auto* fx : TabLogicPluginSlots::getTrackAudioFx (*t))
            addPluginParams (fx);
    }

    void updateLearnButtonStates()
    {
        auto* t = getSelectedTrack();
        auto* c = (t != nullptr) ? TabLogicMidiControl::getTrackController (*t) : nullptr;
        const int learning = (c != nullptr) ? c->learningSlotIdx.load (std::memory_order_relaxed) : -1;
        for (int i = 0; i < kVisibleRows; ++i)
        {
            const bool isL = (learning == i);
            mapRows[static_cast<size_t> (i)].learnBtn.setButtonText (isL ? "Move..." : "Learn");
            mapRows[static_cast<size_t> (i)].learnBtn.setColour (
                juce::TextButton::buttonColourId,
                isL ? TabLogicTheme::kAmberTape.darker (0.18f) : TabLogicTheme::kPanelDark);
        }
    }

    void timerCallback() override
    {
        auto* t = getSelectedTrack();
        auto* c = (t != nullptr) ? TabLogicMidiControl::getTrackController (*t) : nullptr;
        if (c == nullptr) return;

        // 1. Apply any newly learned CC into the dropdown & persist!
        const int learned = c->learnedCcResult.exchange (-1, std::memory_order_relaxed);
        if (learned >= 0)
        {
            c->saveMappingsToState();
            refreshFromTrack();
        }

        // 2. Dispatch live mapped CC values safely to target VST3/AU parameters on message thread!
        bool anyDirty = false;
        for (int i = 0; i < kVisibleRows; ++i)
        {
            auto& sl = c->mappings[static_cast<size_t> (i)];
            if (sl.dirty.exchange (false, std::memory_order_relaxed))
            {
                anyDirty = true;
                const float norm = sl.lastNorm.load (std::memory_order_relaxed);
                for (const auto& opt : availableParams)
                {
                    if (opt.param != nullptr && opt.pluginName == sl.targetPluginName && opt.paramName == sl.targetParamName)
                    {
                        opt.param->setNormalisedParameter (norm, juce::sendNotificationAsync);
                        break;
                    }
                }
            }
        }

        // 3. Dispatch Volume/Expression Pedal -> Track Fader Volume if mapped!
        if (c->trackVolPedalDirty.exchange (false, std::memory_order_relaxed))
        {
            anyDirty = true;
            const float norm = c->pendingTrackVolNorm.load (std::memory_order_relaxed);
            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb (-60.0f + norm * 66.0f);
            if (onMixChanged) onMixChanged();
        }

        // 4. Update live MIDI Activity Monitor text
        const int cnt = c->activityCounter.load (std::memory_order_relaxed);
        if (cnt != lastActivitySeen || anyDirty)
        {
            lastActivitySeen = cnt;
            const int ln = c->lastNoteNum.load (std::memory_order_relaxed);
            const int lv = c->lastNoteVel.load (std::memory_order_relaxed);
            const int lc = c->lastCcNum.load   (std::memory_order_relaxed);
            const int lcv= c->lastCcVal.load   (std::memory_order_relaxed);
            juce::String txt = "Live MIDI: ";
            if (ln >= 0) txt += juce::MidiMessage::getMidiNoteName (ln, true, true, 3) + " (vel " + juce::String (lv) + ")";
            if (lc >= 0) txt += (ln >= 0 ? "  |  " : "") + ("CC" + juce::String (lc) + " = " + juce::String (lcv));
            midiMonitorLbl.setText (txt, juce::dontSendNotification);
            if (isVisible()) repaint();
        }
    }

    te::Edit& edit;
    int selectedTrackIdx = 0;
    bool isSyncing = false;
    int lastActivitySeen = -1;
    juce::String selectedMidiInputName = "All MIDI Ins";

    juce::Rectangle<int> leftCard, midCard, rightCard;
    juce::Rectangle<int> curvePreviewRect, sustainLedRect, pedalMeterRect;

    juce::Label kbHdr, pedalHdr, mapHdr;
    juce::TextButton nektarBtn { "Nektar" };
    juce::TextButton rolandBtn { "Roland" };
    juce::TextButton linearBtn { "Linear" };
    juce::Label midiInLbl, curveLbl, velOffLbl, octLbl;
    juce::ComboBox midiInBox, curveBox;
    juce::Slider velOffSlider;
    juce::TextButton octDownBtn { "-" }, octUpBtn { "+" };
    juce::Label octValLbl { {}, "Oct +0" };
    juce::TextButton semiDownBtn { "-" }, semiUpBtn { "+" };
    juce::Label semiValLbl { {}, "Key +0" };

    juce::TextButton sustainEnableBtn { "Sustain" };
    juce::TextButton sustainInvertBtn { "Invert Polarity" };
    juce::Label pedalSrcLbl, pedalTgtLbl, pedalRngLbl;
    juce::ComboBox pedalSrcBox, pedalTgtBox;
    juce::Slider pedalMinSlider, pedalMaxSlider;
    juce::TextButton pedalInvertBtn { "Invert Pedal" };
    juce::Label midiMonitorLbl;

    juce::TextButton clearMapsBtn { "Reset All" };
    std::array<MapRow, kVisibleRows> mapRows;
    std::vector<ParamOption> availableParams;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiControllerView)
};
