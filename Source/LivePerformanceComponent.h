#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "ArrangementMarkers.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"
#include "LevelMeterBar.h"
#include "SessionSync.h"
#include "SampleProject.h"
#include "TabLogicUIBehaviour.h"

#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace te = tracktion;

/**
 * Real-time built-in Warm Ambient Tonic Drone Pad synthesizer (12 keys C..B).
 * Uses 6 detuned warm saw/sine voices (root, octave, fifth, high fifth, sub)
 * through a smooth resonant low-pass warmth filter with click-free crossfade!
 */
class LiveAmbientDroneEngine : public juce::AudioIODeviceCallback
{
public:
    void setEnabled (bool on)          { enabled.store (on, std::memory_order_relaxed); }
    bool isEnabled() const noexcept    { return enabled.load (std::memory_order_relaxed); }
    void setKeyIndex (int pc0to11)     { targetKey.store (juce::jlimit (0, 11, pc0to11), std::memory_order_relaxed); }
    int  getKeyIndex() const noexcept  { return targetKey.load (std::memory_order_relaxed); }
    void setLevel (float gain0to1)     { targetLevel.store (juce::jlimit (0.0f, 1.0f, gain0to1), std::memory_order_relaxed); }
    void setWarmth (float cutoff0to1)  { targetWarmth.store (juce::jlimit (0.0f, 1.0f, cutoff0to1), std::memory_order_relaxed); }

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        sampleRate = (device != nullptr && device->getCurrentSampleRate() > 8000.0)
                         ? device->getCurrentSampleRate() : 48000.0;
        lpL = lpR = lp2L = lp2R = 0.0;
    }

    void audioDeviceStopped() override {}

    void audioDeviceIOCallbackWithContext (const float* const* /*inputChannelData*/,
                                           int /*numInputChannels*/,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        if (numOutputChannels <= 0 || outputChannelData == nullptr)
            return;

        // Tracktion runs its own callback on the same device; we ADD our gentle pad into outputs
        // only when active/fading, never zeroing Tracktion's audio!
        const bool wantOn = enabled.load (std::memory_order_relaxed);
        const float goalAmp = wantOn ? (targetLevel.load (std::memory_order_relaxed) * 0.22f) : 0.0f;
        if (currentAmp < 1e-5f && goalAmp < 1e-5f)
            return;

        const int pc = targetKey.load (std::memory_order_relaxed);
        // Base root in C2..B2 range (MIDI 36..47)
        const double rootHz = 440.0 * std::pow (2.0, (static_cast<double> (36 + pc) - 69.0) / 12.0);
        const double freqs[6] = {
            rootHz * 1.000,         // Sub root
            rootHz * 2.000 * 0.997, // Main root L detune
            rootHz * 2.000 * 1.003, // Main root R detune
            rootHz * 3.000 * 0.998, // Perfect 5th L
            rootHz * 3.000 * 1.002, // Perfect 5th R
            rootHz * 4.000          // High octave shimmer
        };
        const double pansL[6] = { 0.70, 0.85, 0.45, 0.80, 0.45, 0.65 };
        const double pansR[6] = { 0.70, 0.45, 0.85, 0.45, 0.80, 0.65 };
        const double gains[6] = { 0.26, 0.24, 0.24, 0.16, 0.16, 0.10 };

        const float warmth = targetWarmth.load (std::memory_order_relaxed);
        const double cutoffHz = 180.0 + std::pow (static_cast<double> (warmth), 2.0) * 2600.0;
        const double alpha = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * cutoffHz / sampleRate);
        const double ampStep = 1.0 / (sampleRate * 0.45); // smooth 450 ms stage crossfade!

        float* outL = outputChannelData[0];
        float* outR = (numOutputChannels > 1 && outputChannelData[1] != nullptr) ? outputChannelData[1] : outL;

        for (int s = 0; s < numSamples; ++s)
        {
            if (currentAmp < goalAmp) currentAmp = juce::jmin (goalAmp, currentAmp + static_cast<float> (ampStep));
            else if (currentAmp > goalAmp) currentAmp = juce::jmax (goalAmp, currentAmp - static_cast<float> (ampStep));

            // Slow breathing LFO (0.14 Hz)
            lfoPhase += 0.14 / sampleRate;
            if (lfoPhase >= 1.0) lfoPhase -= 1.0;
            const double breathe = 0.86 + 0.14 * std::sin (lfoPhase * juce::MathConstants<double>::twoPi);

            double sumL = 0.0, sumR = 0.0;
            for (int v = 0; v < 6; ++v)
            {
                phases[v] += freqs[v] / sampleRate;
                if (phases[v] >= 1.0) phases[v] -= 1.0;
                // Warm soft-saw + fundamental blend
                const double ph = phases[v];
                const double saw = 2.0 * ph - 1.0;
                const double sine = std::sin (ph * juce::MathConstants<double>::twoPi);
                const double sig = (0.55 * sine + 0.45 * saw) * gains[v];
                sumL += sig * pansL[v];
                sumR += sig * pansR[v];
            }

            // 2-pole warm low-pass filter
            lpL  += alpha * (sumL - lpL);
            lp2L += alpha * (lpL  - lp2L);
            lpR  += alpha * (sumR - lpR);
            lp2R += alpha * (lpR  - lp2R);

            const float env = currentAmp * static_cast<float> (breathe);
            if (outL != nullptr) outL[s] += static_cast<float> (lp2L) * env;
            if (outR != nullptr && outR != outL) outR[s] += static_cast<float> (lp2R) * env;
        }
    }

private:
    std::atomic<bool> enabled { false };
    std::atomic<int> targetKey { 7 }; // G default
    std::atomic<float> targetLevel { 0.65f };
    std::atomic<float> targetWarmth { 0.42f };

    double sampleRate = 48000.0;
    float currentAmp = 0.0f;
    double lfoPhase = 0.0;
    double phases[6] = { 0.0, 0.17, 0.31, 0.53, 0.71, 0.89 };
    double lpL = 0.0, lpR = 0.0, lp2L = 0.0, lp2R = 0.0;
};

/**
 * Per-layer real-time Keyboard Split & Expression Pedal Swell filter plugin
 * inserted at slot 0 of each Live Keys Rack layer!
 */
class LiveKeysLayerFilterPlugin : public te::Plugin
{
public:
    static const char* xmlTypeName;

    LiveKeysLayerFilterPlugin (te::PluginCreationInfo info) : te::Plugin (info)
    {
        lowNote.referTo (state, "lowNote", nullptr, 21);   // A0
        highNote.referTo (state, "highNote", nullptr, 108); // C8
        transposeSt.referTo (state, "transposeSt", nullptr, 0);
        respondToExpression.referTo (state, "respondToExpression", nullptr, false);
        layerMuted.referTo (state, "layerMuted", nullptr, false);
    }

    static const char* getPluginName()                { return "Live Keys Layer Zone"; }
    juce::String getName() const override             { return getPluginName(); }
    juce::String getPluginType() override             { return xmlTypeName; }
    juce::String getSelectableDescription() override  { return getPluginName(); }
    BusLayout getBusses() const override              { return {}; }
    bool takesMidiInput() override                    { return true; }
    bool takesAudioInput() override                   { return true; }
    bool isSynth() override                           { return false; }
    bool producesAudioWhenNoAudioInput() override     { return false; }
    double getTailLength() const override             { return 0.0; }
    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override                      {}
    void restorePluginStateFromValueTree (const juce::ValueTree&) override {}

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.bufferForMidiMessages == nullptr)
            return;

        const int lo = juce::jlimit (0, 127, lowNote.get());
        const int hi = juce::jlimit (lo, 127, highNote.get());
        const int tr = juce::jlimit (-12, 12, transposeSt.get());
        const bool muted = layerMuted.get();
        const bool exprOn = respondToExpression.get();

        te::MidiMessageArray out;
        for (const auto& m : *fc.bufferForMidiMessages)
        {
            if (m.isNoteOn())
            {
                if (muted) continue;
                const int n = m.getNoteNumber();
                if (n < lo || n > hi) continue;
                const int shifted = juce::jlimit (0, 127, n + tr);
                auto nm = juce::MidiMessage::noteOn (m.getChannel(), shifted, m.getVelocity());
                nm.setTimeStamp (m.getTimeStamp());
                out.addMidiMessage (nm, m.getTimeStamp(), m.mpeSourceID);
            }
            else if (m.isNoteOff())
            {
                // Always pass note-offs through (prevents stuck notes when muting a layer mid-chord!)
                const int shifted = juce::jlimit (0, 127, m.getNoteNumber() + tr);
                auto nm = juce::MidiMessage::noteOff (m.getChannel(), shifted, m.getVelocity());
                nm.setTimeStamp (m.getTimeStamp());
                out.addMidiMessage (nm, m.getTimeStamp(), m.mpeSourceID);
            }
            else if (m.isController() && (m.getControllerNumber() == 11 || m.getControllerNumber() == 7))
            {
                if (exprOn)
                    out.addMidiMessage (m, m.getTimeStamp(), m.mpeSourceID);
            }
            else
            {
                out.addMidiMessage (m, m.getTimeStamp(), m.mpeSourceID);
            }
        }
        fc.bufferForMidiMessages->swapWith (out);
    }

    juce::CachedValue<int>  lowNote, highNote, transposeSt;
    juce::CachedValue<bool> respondToExpression, layerMuted;
};

inline const char* LiveKeysLayerFilterPlugin::xmlTypeName = "TabLogicLiveKeysLayer";

/**
 * TabLogic Live (Phase 1 Performance Prototype)
 * Combines:
 *  - Stage Setlist powered directly by your TabLogicDAW .lukedaw songs
 *  - Ableton/Playback-style Quantized Bar-1 Section Jump & Spontaneous Loop Pads
 *  - Live Backing Track Stem Faders & Mutes + Click + Tap Tempo + Key Transpose
 *  - MainStage/Sunday Keys-style 4-Layer Live Keys Rack (Real VST3/AU plugins + Splits + Expression Swell)
 *  - Built-In Lush 12-Key Ambient Tonic Drone Pad!
 */
class LivePerformanceComponent : public juce::Component,
                                 private juce::Timer
{
public:
    struct SetlistSong
    {
        juce::File packageDir;
        juce::String title;
        double bpm = 120.0;
        juce::String key = "G major";
        int sectionCount = 0;
        bool isBuiltInDemo = false;
    };

    LivePerformanceComponent()
    {
        setLookAndFeel (&lookAndFeel);

        // Register custom Live Keys Zone plugin + load shared scanned VST3/AU plugin cache from TabLogicDAW!
        engine.getPluginManager().createBuiltInType<LiveKeysLayerFilterPlugin>();
        loadSharedScannedPlugins();

        // Attach built-in ambient drone synth cleanly onto the shared CoreAudio output
        engine.getDeviceManager().deviceManager.addAudioCallback (&droneEngine);

        // Top Stage Transport controls
        playBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
        playBtn.onClick = [this] { togglePlay(); };
        addAndMakeVisible (playBtn);

        stopBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        stopBtn.onClick = [this] { stopAndRewind(); };
        addAndMakeVisible (stopBtn);

        prevSongBtn.onClick = [this] { loadSongByIndex (currentSongIdx - 1); };
        nextSongBtn.onClick = [this] { loadSongByIndex (currentSongIdx + 1); };
        addAndMakeVisible (prevSongBtn);
        addAndMakeVisible (nextSongBtn);

        clickBtn.setClickingTogglesState (true);
        clickBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        clickBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kForestAccent);
        clickBtn.onClick = [this]
        {
            if (edit != nullptr)
                edit->clickTrackEnabled = clickBtn.getToggleState();
        };
        addAndMakeVisible (clickBtn);

        loopSectionBtn.setClickingTogglesState (true);
        loopSectionBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        loopSectionBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.2f));
        loopSectionBtn.onClick = [this] { toggleActiveSectionLoop(); };
        addAndMakeVisible (loopSectionBtn);

        tapTempoBtn.onClick = [this] { handleTapTempo(); };
        addAndMakeVisible (tapTempoBtn);

        trDownBtn.onClick = [this] { setGlobalTranspose (globalTransposeSt - 1); };
        trUpBtn.onClick   = [this] { setGlobalTranspose (globalTransposeSt + 1); };
        addAndMakeVisible (trDownBtn);
        addAndMakeVisible (trUpBtn);

        panicBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.35f));
        panicBtn.onClick = [this] { sendAllNotesOff(); };
        addAndMakeVisible (panicBtn);

        audioSetupBtn.onClick = [this] { openAudioMidiSettings(); };
        addAndMakeVisible (audioSetupBtn);

        // Setlist sidebar buttons
        addSongBtn.onClick = [this] { browseAndAddSong(); };
        refreshSetlistBtn.onClick = [this] { scanSetlistSongs(); };
        addAndMakeVisible (addSongBtn);
        addAndMakeVisible (refreshSetlistBtn);

        // Ambient Drone Pad controls (12 keys C..B + Power + Level + Warmth)
        droneToggleBtn.setClickingTogglesState (true);
        droneToggleBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        droneToggleBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff275d73));
        droneToggleBtn.onClick = [this]
        {
            droneEngine.setEnabled (droneToggleBtn.getToggleState());
            repaint();
        };
        addAndMakeVisible (droneToggleBtn);

        static const char* kKeys[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        for (int i = 0; i < 12; ++i)
        {
            auto& kb = droneKeyBtns[static_cast<size_t> (i)];
            kb.setButtonText (kKeys[i]);
            kb.onClick = [this, i]
            {
                droneEngine.setKeyIndex (i);
                if (! droneEngine.isEnabled())
                {
                    droneEngine.setEnabled (true);
                    droneToggleBtn.setToggleState (true, juce::dontSendNotification);
                }
                updateDroneKeyStyles();
            };
            addAndMakeVisible (kb);
        }

        droneVolSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        droneVolSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        droneVolSlider.setRange (0.0, 1.0, 0.01);
        droneVolSlider.setValue (0.65, juce::dontSendNotification);
        droneVolSlider.onValueChange = [this] { droneEngine.setLevel (static_cast<float> (droneVolSlider.getValue())); };
        addAndMakeVisible (droneVolSlider);

        droneWarmthSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        droneWarmthSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        droneWarmthSlider.setRange (0.0, 1.0, 0.01);
        droneWarmthSlider.setValue (0.42, juce::dontSendNotification);
        droneWarmthSlider.onValueChange = [this] { droneEngine.setWarmth (static_cast<float> (droneWarmthSlider.getValue())); };
        addAndMakeVisible (droneWarmthSlider);

        // 4 Live Keys Rack Layers (MainStage / Sunday Keys style)
        static const char* kLayerTitles[4] = { "1. MAIN PIANO", "2. WARM PAD", "3. SYNTH LEAD", "4. SUB / BASS" };
        static const juce::uint32 kLayerCols[4] = { 0xff46b5d8, 0xff9b66e0, 0xffe08b3e, 0xff46c77c };
        static const int kDefaultLo[4] = { 21, 36, 48, 21 };
        static const int kDefaultHi[4] = { 108, 108, 108, 59 };
        static const bool kDefaultExpr[4] = { false, true, true, false };

        for (int i = 0; i < 4; ++i)
        {
            auto& L = keysLayers[static_cast<size_t> (i)];
            L.title = kLayerTitles[i];
            L.accent = juce::Colour (kLayerCols[i]);
            L.lowNote = kDefaultLo[i];
            L.highNote = kDefaultHi[i];
            L.exprSwell = kDefaultExpr[i];

            L.enableBtn.setButtonText (i == 0 ? "ON" : "OFF");
            L.enableBtn.setClickingTogglesState (true);
            L.enableBtn.setToggleState (i == 0, juce::dontSendNotification);
            L.enableBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            L.enableBtn.setColour (juce::TextButton::buttonOnColourId, L.accent.darker (0.28f));
            L.enableBtn.onClick = [this, i] { syncKeysLayerToTrack (i); };
            addAndMakeVisible (L.enableBtn);

            L.pluginBtn.setButtonText ("+ Load VST/AU");
            L.pluginBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            L.pluginBtn.onClick = [this, i] { openKeysLayerPluginMenu (i); };
            addAndMakeVisible (L.pluginBtn);

            L.splitBtn.setButtonText (noteLabel (L.lowNote) + "-" + noteLabel (L.highNote));
            L.splitBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            L.splitBtn.setTooltip ("Keyboard Split Range (click to change zone)");
            L.splitBtn.onClick = [this, i] { openKeysLayerSplitMenu (i); };
            addAndMakeVisible (L.splitBtn);

            L.exprBtn.setButtonText ("Expr");
            L.exprBtn.setClickingTogglesState (true);
            L.exprBtn.setToggleState (L.exprSwell, juce::dontSendNotification);
            L.exprBtn.setTooltip ("Respond to Expression / Volume Pedal (CC11/CC7) for smooth swells");
            L.exprBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            L.exprBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.25f));
            L.exprBtn.onClick = [this, i] { syncKeysLayerToTrack (i); };
            addAndMakeVisible (L.exprBtn);

            L.volSlider.setSliderStyle (juce::Slider::LinearVertical);
            L.volSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            L.volSlider.setRange (-60.0, 6.0, 0.1);
            L.volSlider.setSkewFactorFromMidPoint (-12.0);
            L.volSlider.setValue (i == 0 ? 0.0 : -4.0, juce::dontSendNotification);
            L.volSlider.setDoubleClickReturnValue (true, 0.0);
            L.volSlider.onValueChange = [this, i] { syncKeysLayerToTrack (i); };
            addAndMakeVisible (L.volSlider);
            addAndMakeVisible (L.meter);
        }

        updateDroneKeyStyles();
        scanSetlistSongs();
        if (! setlist.empty())
            loadSongByIndex (0);

        setWantsKeyboardFocus (true);
        setSize (1260, 780);
        startTimerHz (24);
    }

    ~LivePerformanceComponent() override
    {
        stopTimer();
        engine.getDeviceManager().deviceManager.removeAudioCallback (&droneEngine);
        for (auto& L : keysLayers) L.meter.setMeasurer (nullptr);
        stemStrips.clear();
        edit.reset();
        setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg.darker (0.16f));

        // Top Stage Header + Walnut-Bronze Rail
        auto hdr = getLocalBounds().removeFromTop (68).toFloat();
        juce::ColourGradient hg (TabLogicTheme::kHeaderBg.brighter (0.05f), 0.0f, 0.0f,
                                 TabLogicTheme::kPanelDark.darker (0.10f), 0.0f, hdr.getBottom(), false);
        g.setGradientFill (hg);
        g.fillRect (hdr);
        g.setColour (TabLogicTheme::kWalnutRail);
        g.fillRect (0.0f, hdr.getBottom() - 3.0f, hdr.getWidth(), 3.0f);
        TabLogicTheme::drawTapeThread (g, 0.0f, hdr.getBottom() - 2.0f, hdr.getWidth());

        // Giant Stage LCD Display (Song Title, Active Section, Bar.Beat, BPM, Key, Transpose)
        if (! stageLcdBounds.isEmpty())
        {
            auto lb = stageLcdBounds.toFloat();
            juce::ColourGradient lg (juce::Colour (0xff15120d), lb.getX(), lb.getY(),
                                     juce::Colour (0xff1f1911), lb.getX(), lb.getBottom(), false);
            g.setGradientFill (lg);
            g.fillRoundedRectangle (lb, 7.0f);
            g.setColour (TabLogicTheme::kWalnutRail.brighter (0.15f));
            g.drawRoundedRectangle (lb.reduced (0.5f), 7.0f, 1.2f);

            const double bpm = getCurrentBpm();
            const double posSec = (edit != nullptr) ? juce::jmax (0.0, edit->getTransport().getPosition().inSeconds()) : 0.0;
            const double beats = posSec * (bpm / 60.0);
            const int bar  = static_cast<int> (std::floor (beats / 4.0)) + 1;
            const int beat = (static_cast<int> (std::floor (beats)) % 4) + 1;

            auto leftZ = lb.reduced (10.0f, 4.0f);
            auto rightZ = leftZ.removeFromRight (165.0f);

            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (14.5f, true));
            const juce::String songTitle = (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
                                               ? setlist[static_cast<size_t> (currentSongIdx)].title
                                               : "TabLogic Live";
            g.drawText (songTitle, leftZ.removeFromTop (20.0f).toNearestInt(), juce::Justification::centredLeft, true);

            const juce::String secStatus = queuedSectionIdx >= 0 && queuedSectionIdx < static_cast<int> (markers.size())
                                               ? ("NEXT -> " + markers[static_cast<size_t> (queuedSectionIdx)].name.toUpperCase())
                                               : (activeSectionIdx >= 0 && activeSectionIdx < static_cast<int> (markers.size())
                                                      ? ("NOW: " + markers[static_cast<size_t> (activeSectionIdx)].name.toUpperCase())
                                                      : "READY");
            g.setColour (queuedSectionIdx >= 0 ? TabLogicTheme::kAmberTape : juce::Colour (0xff46b5d8));
            g.setFont (TabLogicTheme::lcdFont (11.5f));
            g.drawText (secStatus, leftZ.toNearestInt(), juce::Justification::centredLeft, true);

            g.setColour (TabLogicTheme::kLcdText);
            g.setFont (TabLogicTheme::lcdFont (18.0f));
            g.drawText (juce::String (bar).paddedLeft ('0', 3) + "." + juce::String (beat),
                        rightZ.removeFromTop (24.0f).toNearestInt(), juce::Justification::centredRight);

            const juce::String trStr = (globalTransposeSt == 0) ? ""
                                       : ("  (" + juce::String (globalTransposeSt > 0 ? "+" : "") + juce::String (globalTransposeSt) + "st)");
            g.setColour (TabLogicTheme::kAmberCenter);
            g.setFont (TabLogicTheme::lcdFont (10.2f));
            g.drawText (juce::String (bpm, 1) + " BPM  |  " + currentSongKey + trStr,
                        rightZ.toNearestInt(), juce::Justification::centredRight, true);
        }

        // Left Setlist Panel
        paintSetlistPanel (g);

        // Center-Top: Section Jump Pads + Backing Track Stems
        paintSectionPadsPanel (g);
        paintStemsPanel (g);

        // Center-Bottom: 4-Layer Live Keys Rack + 12-Key Ambient Drone Pad
        paintKeysRackPanel (g);
        paintDronePanel (g);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        auto hdr = area.removeFromTop (68).reduced (12, 10);

        // Left transport cluster
        playBtn.setBounds (hdr.removeFromLeft (86));
        hdr.removeFromLeft (6);
        stopBtn.setBounds (hdr.removeFromLeft (56));
        hdr.removeFromLeft (8);
        prevSongBtn.setBounds (hdr.removeFromLeft (38));
        hdr.removeFromLeft (4);
        nextSongBtn.setBounds (hdr.removeFromLeft (38));
        hdr.removeFromLeft (10);

        // Right stage utilities
        audioSetupBtn.setBounds (hdr.removeFromRight (88));
        hdr.removeFromRight (6);
        panicBtn.setBounds (hdr.removeFromRight (64));
        hdr.removeFromRight (8);
        trUpBtn.setBounds (hdr.removeFromRight (30));
        hdr.removeFromRight (2);
        trDownBtn.setBounds (hdr.removeFromRight (30));
        hdr.removeFromRight (8);
        tapTempoBtn.setBounds (hdr.removeFromRight (56));
        hdr.removeFromRight (6);
        loopSectionBtn.setBounds (hdr.removeFromRight (64));
        hdr.removeFromRight (6);
        clickBtn.setBounds (hdr.removeFromRight (56));
        hdr.removeFromRight (10);

        stageLcdBounds = hdr;

        auto ws = area.reduced (10, 10);

        // Left Setlist sidebar
        setlistBounds = ws.removeFromLeft (234);
        ws.removeFromLeft (10);
        {
            auto sb = setlistBounds.reduced (10, 8);
            sb.removeFromTop (22);
            auto btnR = sb.removeFromBottom (26);
            const int bw = (btnR.getWidth() - 6) / 2;
            addSongBtn.setBounds (btnR.removeFromLeft (bw));
            btnR.removeFromLeft (6);
            refreshSetlistBtn.setBounds (btnR);
        }

        // Split remaining stage space: Top = Tracks & Sections (48%), Bottom = Live Keys Rack + Drone Pad (52%)
        auto topStage = ws.removeFromTop (ws.getHeight() * 46 / 100);
        ws.removeFromTop (10);
        auto botStage = ws;

        sectionPadsBounds = topStage.removeFromTop (94);
        topStage.removeFromTop (8);
        stemsBounds = topStage;
        layoutStemStrips();

        // Bottom: 4-Layer Live Keys Rack (left 66%) + Ambient Drone Pad (right 34%)
        droneBounds = botStage.removeFromRight (juce::jlimit (260, 340, botStage.getWidth() * 32 / 100));
        botStage.removeFromRight (10);
        keysRackBounds = botStage;

        // Layout 4 Keys Rack layer columns
        {
            auto kr = keysRackBounds.reduced (10, 8);
            kr.removeFromTop (20);
            const int colW = (kr.getWidth() - 24) / 4;
            for (int i = 0; i < 4; ++i)
            {
                auto col = kr.removeFromLeft (colW).reduced (4, 2);
                if (i < 3) kr.removeFromLeft (8);
                auto& L = keysLayers[static_cast<size_t> (i)];
                L.cardBounds = col;

                auto inner = col.reduced (6, 6);
                inner.removeFromTop (16); // title
                auto topBtns = inner.removeFromTop (24);
                L.enableBtn.setBounds (topBtns.removeFromLeft (46));
                topBtns.removeFromLeft (4);
                L.exprBtn.setBounds (topBtns.removeFromRight (44));
                topBtns.removeFromRight (4);
                L.splitBtn.setBounds (topBtns);

                inner.removeFromTop (5);
                L.pluginBtn.setBounds (inner.removeFromTop (22));
                inner.removeFromTop (6);

                L.meter.setBounds (inner.removeFromRight (16).reduced (1, 2));
                L.volSlider.setBounds (inner);
            }
        }

        // Layout 12-Key Ambient Drone Pad
        {
            auto dr = droneBounds.reduced (10, 8);
            auto dTop = dr.removeFromTop (24);
            droneToggleBtn.setBounds (dTop.removeFromRight (96));
            dr.removeFromTop (8);

            // 3 rows x 4 columns of big stage key pads (C..B)
            const int padAreaH = juce::jmax (96, dr.getHeight() - 56);
            auto padGrid = dr.removeFromTop (padAreaH);
            const int kw = (padGrid.getWidth() - 18) / 4;
            const int kh = (padGrid.getHeight() - 12) / 3;
            for (int r = 0; r < 3; ++r)
            {
                auto row = padGrid.removeFromTop (kh);
                if (r < 2) padGrid.removeFromTop (6);
                for (int c = 0; c < 4; ++c)
                {
                    droneKeyBtns[static_cast<size_t> (r * 4 + c)].setBounds (row.removeFromLeft (kw));
                    if (c < 3) row.removeFromLeft (6);
                }
            }

            dr.removeFromTop (8);
            auto volRow = dr.removeFromTop (20);
            volRow.removeFromLeft (56);
            droneVolSlider.setBounds (volRow);
            dr.removeFromTop (4);
            auto warmRow = dr.removeFromTop (20);
            warmRow.removeFromLeft (56);
            droneWarmthSlider.setBounds (warmRow);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        // Click song in Setlist
        if (setlistBounds.contains (e.getPosition()))
        {
            const int startY = setlistBounds.getY() + 34;
            const int idx = (e.y - startY) / 46;
            if (idx >= 0 && idx < static_cast<int> (setlist.size()))
                loadSongByIndex (idx);
            return;
        }

        // Click any Arrangement Marker Section Pad!
        for (int i = 0; i < static_cast<int> (sectionPadRects.size()); ++i)
        {
            if (sectionPadRects[static_cast<size_t> (i)].contains (e.getPosition()))
            {
                if (e.mods.isPopupMenu())
                {
                    // Right-click pad -> immediately loop that section!
                    activeSectionIdx = i;
                    applySectionLoopRange (i, true);
                }
                else
                {
                    triggerSectionPad (i);
                }
                return;
            }
        }
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::spaceKey) { togglePlay(); return true; }
        if (key == juce::KeyPress::rightKey) { loadSongByIndex (currentSongIdx + 1); return true; }
        if (key == juce::KeyPress::leftKey)  { loadSongByIndex (currentSongIdx - 1); return true; }
        if (key.getTextCharacter() == 't' || key.getTextCharacter() == 'T') { handleTapTempo(); return true; }
        if (key.getTextCharacter() == 'k' || key.getTextCharacter() == 'K') { clickBtn.triggerClick(); return true; }
        if (key.getTextCharacter() == 'l' || key.getTextCharacter() == 'L') { loopSectionBtn.triggerClick(); return true; }
        return false;
    }

private:
    struct KeysLayerUi
    {
        juce::String title;
        juce::Colour accent;
        juce::Rectangle<int> cardBounds;
        int lowNote = 21;
        int highNote = 108;
        bool exprSwell = false;
        juce::TextButton enableBtn, pluginBtn, splitBtn, exprBtn;
        juce::Slider volSlider;
        LevelMeterBar meter { true };
    };

    struct StemStrip : public juce::Component
    {
        te::AudioTrack* track = nullptr;
        juce::String name;
        juce::Colour accent;
        juce::TextButton muteBtn { "M" };
        juce::Slider fader;
        LevelMeterBar meter { true };

        StemStrip (te::AudioTrack& t, int idx)
            : track (&t), name (t.getName()), accent (TabLogicTheme::colourForTrack (t, idx))
        {
            muteBtn.setClickingTogglesState (true);
            muteBtn.setToggleState (t.isMuted (false), juce::dontSendNotification);
            muteBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            muteBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.2f));
            muteBtn.onClick = [this] { if (track) track->setMute (muteBtn.getToggleState()); };
            addAndMakeVisible (muteBtn);

            fader.setSliderStyle (juce::Slider::LinearVertical);
            fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            fader.setRange (-60.0, 6.0, 0.1);
            fader.setSkewFactorFromMidPoint (-12.0);
            fader.setDoubleClickReturnValue (true, 0.0);
            if (auto* vp = t.getVolumePlugin())
                fader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
            fader.onValueChange = [this]
            {
                if (track != nullptr)
                    if (auto* vp = track->getVolumePlugin())
                        vp->setVolumeDb (static_cast<float> (fader.getValue()));
            };
            addAndMakeVisible (fader);

            if (auto* lm = t.getLevelMeterPlugin())
                meter.setMeasurer (&lm->measurer);
            addAndMakeVisible (meter);
        }

        ~StemStrip() override { meter.setMeasurer (nullptr); }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour (TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (b, 5.0f);
            g.setColour (accent);
            g.fillRoundedRectangle (b.withHeight (3.5f), 2.0f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (10.0f, true));
            g.drawText (name, 4, 6, getWidth() - 8, 14, juce::Justification::centred, true);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.75f));
            g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 0.9f);
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (5, 5);
            a.removeFromTop (18);
            muteBtn.setBounds (a.removeFromBottom (20));
            a.removeFromBottom (4);
            meter.setBounds (a.removeFromRight (14).reduced (1, 2));
            fader.setBounds (a);
        }
    };

    static juce::String noteLabel (int midiNote)
    {
        static const char* kN[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        return juce::String (kN[midiNote % 12]) + juce::String ((midiNote / 12) - 1);
    }

    void loadSharedScannedPlugins()
    {
        auto pluginCacheFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                   .getChildFile ("TabLogicDAW/known_plugins.xml");
        if (pluginCacheFile.existsAsFile())
            if (auto xml = juce::XmlDocument::parse (pluginCacheFile))
                engine.getPluginManager().knownPluginList.recreateFromXml (*xml);
    }

    static juce::File getLukeDawSyncRoot()
    {
        auto icloud = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                          .getChildFile ("Library/Mobile Documents/com~apple~CloudDocs/LukeDAW");
        if (icloud.isDirectory())
            return icloud;
        auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory)
                         .getChildFile ("LukeDAW");
        music.createDirectory();
        return music;
    }

    void scanSetlistSongs()
    {
        setlist.clear();
        const auto syncDir = getLukeDawSyncRoot();
        if (syncDir.isDirectory())
        {
            juce::Array<juce::File> pkgs;
            syncDir.findChildFiles (pkgs, juce::File::findDirectories, false, "*.lukedaw");
            for (const auto& pkg : pkgs)
            {
                SetlistSong s;
                s.packageDir = pkg;
                s.title = pkg.getFileNameWithoutExtension().replaceCharacter ('_', ' ');
                const auto projFile = pkg.getChildFile ("project.json");
                if (projFile.existsAsFile())
                {
                    const auto v = juce::JSON::parse (projFile.loadFileAsString());
                    if (auto* obj = v.getDynamicObject())
                    {
                        if (obj->hasProperty ("title")) s.title = obj->getProperty ("title").toString();
                        if (obj->hasProperty ("tempo")) s.bpm = static_cast<double> (obj->getProperty ("tempo"));
                        if (obj->hasProperty ("key"))   s.key = obj->getProperty ("key").toString();
                        if (auto* mks = obj->getProperty ("markers").getArray())
                            s.sectionCount = mks->size();
                    }
                }
                setlist.push_back (std::move (s));
            }
        }

        if (setlist.empty())
        {
            SetlistSong demo;
            demo.title = "Sunday Opener (Demo Live Set)";
            demo.bpm = 120.0;
            demo.key = "G major";
            demo.sectionCount = 4;
            demo.isBuiltInDemo = true;
            setlist.push_back (demo);
        }
        repaint();
    }

    void loadSongByIndex (int idx)
    {
        if (setlist.empty()) return;
        idx = juce::jlimit (0, static_cast<int> (setlist.size()) - 1, idx);
        currentSongIdx = idx;
        const auto& song = setlist[static_cast<size_t> (idx)];

        // Safely tear down previous Edit
        for (auto& L : keysLayers) L.meter.setMeasurer (nullptr);
        stemStrips.clear();
        keysLayerTracks.fill (nullptr);
        queuedSectionIdx = -1;
        activeSectionIdx = 0;

        if (edit != nullptr)
            edit->getTransport().stop (false, false);
        edit.reset();

        // Load real .lukedaw session if present, else build starter live demo
        if (! song.isBuiltInDemo && song.packageDir.isDirectory())
        {
            const auto editFile = song.packageDir.getChildFile ("mac_project.tracktionedit");
            if (editFile.existsAsFile())
            {
                edit = te::loadEditFromFile (engine, editFile);
            }
        }

        if (edit == nullptr)
        {
            auto tempFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("TabLogicLive_Active.tracktionedit");
            edit = te::createEmptyEdit (engine, tempFile);
            SampleProject::populate (*edit);
            ArrangementMarkers::addMarkerAtBar (*edit, 1,  "Intro",  "#46b5d8");
            ArrangementMarkers::addMarkerAtBar (*edit, 5,  "Verse",  "#46c77c");
            ArrangementMarkers::addMarkerAtBar (*edit, 13, "Chorus", "#e08b3e");
            ArrangementMarkers::addMarkerAtBar (*edit, 21, "Bridge", "#9b66e0");
        }

        currentSongKey = song.key.isNotEmpty() ? song.key : "G major";
        if (song.bpm >= 40.0 && song.bpm <= 240.0 && edit->tempoSequence.getNumTempos() > 0)
            edit->tempoSequence.getTempo (0)->setBpm (song.bpm);

        // Sync ambient drone key automatically to the loaded song's key!
        static const char* kKeys[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        for (int k = 0; k < 12; ++k)
            if (currentSongKey.startsWithIgnoreCase (kKeys[k]))
                droneEngine.setKeyIndex (k);
        updateDroneKeyStyles();

        // Load arrangement markers (if song has none, create clean default 4-section pads)
        markers = ArrangementMarkers::loadFromEdit (*edit);
        if (markers.empty())
        {
            ArrangementMarkers::addMarkerAtBar (*edit, 1,  "Intro",  "#46b5d8");
            ArrangementMarkers::addMarkerAtBar (*edit, 5,  "Verse",  "#46c77c");
            ArrangementMarkers::addMarkerAtBar (*edit, 13, "Chorus", "#e08b3e");
            ArrangementMarkers::addMarkerAtBar (*edit, 21, "Bridge", "#9b66e0");
            markers = ArrangementMarkers::loadFromEdit (*edit);
        }

        // Build Stem Fader Strips for the song's backing tracks
        auto songTracks = TrackSendsState::getMusicalTracks (*edit);
        for (int i = 0; i < songTracks.size(); ++i)
        {
            auto* strip = new StemStrip (*songTracks[i], i);
            stemStrips.add (strip);
            addAndMakeVisible (strip);
        }

        // Create 4 dedicated Live Keys Rack instrument tracks routed to all hardware MIDI keyboards!
        ensureLiveKeysRackTracks();
        routeAllMidiToKeysRack();

        edit->clickTrackEnabled = clickBtn.getToggleState();
        edit->getTransport().ensureContextAllocated();
        edit->getTransport().setPosition (te::TimePosition::fromSeconds (0.0));

        layoutStemStrips();
        repaint();
    }

    void ensureLiveKeysRackTracks()
    {
        if (edit == nullptr) return;
        for (int i = 0; i < 4; ++i)
        {
            auto all = te::getAudioTracks (*edit);
            te::TrackInsertPoint tip (nullptr, all.isEmpty() ? nullptr : all.getLast());
            auto tr = edit->insertNewAudioTrack (tip, nullptr);
            if (tr == nullptr) continue;
            tr->state.setProperty ("isLiveKeysLayer", true, nullptr);
            tr->setName (keysLayers[static_cast<size_t> (i)].title);

            if (auto z = edit->getPluginCache().createNewPlugin (LiveKeysLayerFilterPlugin::xmlTypeName, {}))
                tr->pluginList.insertPlugin (*z, 0, nullptr);

            keysLayerTracks[static_cast<size_t> (i)] = tr.get();
            if (auto* lm = tr->getLevelMeterPlugin())
                keysLayers[static_cast<size_t> (i)].meter.setMeasurer (&lm->measurer);

            syncKeysLayerToTrack (i);
        }
    }

    void routeAllMidiToKeysRack()
    {
        if (edit == nullptr) return;
        edit->getTransport().ensureContextAllocated();
        if (auto* ctx = edit->getCurrentPlaybackContext())
        {
            for (auto* inInst : ctx->getAllInputs())
            {
                if (! inInst->getInputDevice().isMidi()) continue;
                for (int i = 0; i < 4; ++i)
                {
                    if (auto* tr = keysLayerTracks[static_cast<size_t> (i)])
                    {
                        (void) inInst->setTarget (tr->itemID, true, &edit->getUndoManager(), 0);
                        inInst->setRecordingEnabled (tr->itemID, false);
                    }
                }
            }
        }
    }

    void syncKeysLayerToTrack (int idx)
    {
        if (idx < 0 || idx >= 4) return;
        auto* tr = keysLayerTracks[static_cast<size_t> (idx)];
        auto& L  = keysLayers[static_cast<size_t> (idx)];
        const bool on = L.enableBtn.getToggleState();
        L.enableBtn.setButtonText (on ? "ON" : "OFF");

        if (tr == nullptr) return;
        if (auto* vp = tr->getVolumePlugin())
            vp->setVolumeDb (static_cast<float> (L.volSlider.getValue()));

        if (auto* zone = tr->pluginList.findFirstPluginOfType<LiveKeysLayerFilterPlugin>())
        {
            zone->lowNote = L.lowNote;
            zone->highNote = L.highNote;
            zone->transposeSt = globalTransposeSt;
            zone->respondToExpression = L.exprBtn.getToggleState();
            zone->layerMuted = ! on;
        }
    }

    void openKeysLayerPluginMenu (int idx)
    {
        auto* tr = keysLayerTracks[static_cast<size_t> (idx)];
        if (tr == nullptr || edit == nullptr) return;
        auto* existing = TabLogicPluginSlots::getTrackInstrument (*tr);
        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        TabLogicPluginSlots::showPluginSlotMenu (
            &keysLayers[static_cast<size_t> (idx)].pluginBtn, *edit, *tr,
            TabLogicPluginSlots::SlotKind::Instrument, existing,
            nullptr,
            [safeThis, idx]
            {
                if (safeThis == nullptr) return;
                if (auto* t = safeThis->keysLayerTracks[static_cast<size_t> (idx)])
                {
                    if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*t))
                        safeThis->keysLayers[static_cast<size_t> (idx)].pluginBtn.setButtonText (inst->getName());
                    else
                        safeThis->keysLayers[static_cast<size_t> (idx)].pluginBtn.setButtonText ("+ Load VST/AU");
                    safeThis->routeAllMidiToKeysRack();
                }
            });
    }

    void openKeysLayerSplitMenu (int idx)
    {
        juce::PopupMenu m;
        m.addSectionHeader ("KEYBOARD SPLIT ZONE");
        m.addItem (1, "Full Keyboard  (A0 - C8)");
        m.addItem (2, "Left Hand / Bass  (A0 - B3)");
        m.addItem (3, "Right Hand / Keys  (C3 - C8)");
        m.addItem (4, "Upper Lead / Shimmer  (C4 - C8)");
        m.addItem (5, "Mid Pad Zone  (C2 - C6)");

        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&keysLayers[static_cast<size_t> (idx)].splitBtn),
                         [safeThis, idx] (int id)
        {
            if (safeThis == nullptr || id == 0) return;
            auto& L = safeThis->keysLayers[static_cast<size_t> (idx)];
            if (id == 1)      { L.lowNote = 21; L.highNote = 108; }
            else if (id == 2) { L.lowNote = 21; L.highNote = 59; }
            else if (id == 3) { L.lowNote = 48; L.highNote = 108; }
            else if (id == 4) { L.lowNote = 60; L.highNote = 108; }
            else if (id == 5) { L.lowNote = 36; L.highNote = 84; }
            L.splitBtn.setButtonText (noteLabel (L.lowNote) + "-" + noteLabel (L.highNote));
            safeThis->syncKeysLayerToTrack (idx);
        });
    }

    void triggerSectionPad (int idx)
    {
        if (edit == nullptr || idx < 0 || idx >= static_cast<int> (markers.size())) return;
        auto& transport = edit->getTransport();
        if (! transport.isPlaying())
        {
            jumpToSectionNow (idx);
        }
        else
        {
            // Quantized Bar-1 Jump on the next downbeat!
            queuedSectionIdx = idx;
            repaint();
        }
    }

    void jumpToSectionNow (int idx)
    {
        if (edit == nullptr || idx < 0 || idx >= static_cast<int> (markers.size())) return;
        const double beat = static_cast<double> (markers[static_cast<size_t> (idx)].bar - 1) * 4.0;
        const auto pos = edit->tempoSequence.toTime (te::BeatPosition::fromBeats (beat));
        edit->getTransport().setPosition (pos);
        activeSectionIdx = idx;
        queuedSectionIdx = -1;
        if (loopSectionBtn.getToggleState())
            applySectionLoopRange (idx, true);
        repaint();
    }

    void applySectionLoopRange (int idx, bool enableLoop)
    {
        if (edit == nullptr || idx < 0 || idx >= static_cast<int> (markers.size())) return;
        const int startBar = markers[static_cast<size_t> (idx)].bar;
        const int endBar = ArrangementMarkers::getSectionEndBar (markers, idx, 4);
        const auto t1 = edit->tempoSequence.toTime (te::BeatPosition::fromBeats (static_cast<double> (startBar - 1) * 4.0));
        const auto t2 = edit->tempoSequence.toTime (te::BeatPosition::fromBeats (static_cast<double> (endBar - 1) * 4.0));
        edit->getTransport().setLoopRange ({ t1, t2 });
        edit->getTransport().looping = enableLoop;
        loopSectionBtn.setToggleState (enableLoop, juce::dontSendNotification);
        repaint();
    }

    void toggleActiveSectionLoop()
    {
        if (edit == nullptr) return;
        const bool on = loopSectionBtn.getToggleState();
        if (on && activeSectionIdx >= 0 && activeSectionIdx < static_cast<int> (markers.size()))
            applySectionLoopRange (activeSectionIdx, true);
        else
            edit->getTransport().looping = false;
    }

    void togglePlay()
    {
        if (edit == nullptr) return;
        auto& tr = edit->getTransport();
        if (tr.isPlaying()) tr.stop (false, false);
        else                tr.play (false);
        playBtn.setButtonText (tr.isPlaying() ? "STOP" : "PLAY");
        playBtn.setColour (juce::TextButton::buttonColourId,
                           tr.isPlaying() ? TabLogicTheme::kAmberTape.darker (0.2f) : TabLogicTheme::kPlayBtnTop);
    }

    void stopAndRewind()
    {
        if (edit == nullptr) return;
        edit->getTransport().stop (false, false);
        edit->getTransport().setPosition (te::TimePosition::fromSeconds (0.0));
        queuedSectionIdx = -1;
        playBtn.setButtonText ("PLAY");
        playBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
        repaint();
    }

    void handleTapTempo()
    {
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (lastTapSec > 0.0 && (now - lastTapSec) < 2.2 && (now - lastTapSec) > 0.22)
        {
            const double bpm = juce::jlimit (40.0, 220.0, 60.0 / (now - lastTapSec));
            if (edit != nullptr && edit->tempoSequence.getNumTempos() > 0)
                edit->tempoSequence.getTempo (0)->setBpm (std::round (bpm * 2.0) * 0.5);
        }
        lastTapSec = now;
        repaint();
    }

    void setGlobalTranspose (int st)
    {
        globalTransposeSt = juce::jlimit (-12, 12, st);
        for (int i = 0; i < 4; ++i)
            syncKeysLayerToTrack (i);
        // Also transpose backing audio clips cleanly via Signalsmith Stretch!
        if (edit != nullptr)
        {
            for (auto* t : TrackSendsState::getMusicalTracks (*edit))
                for (auto* c : t->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        wc->setPitchChange (static_cast<float> (globalTransposeSt));
        }
        repaint();
    }

    void sendAllNotesOff()
    {
        droneEngine.setEnabled (false);
        droneToggleBtn.setToggleState (false, juce::dontSendNotification);
        if (edit != nullptr)
        {
            edit->getTransport().stop (false, false);
            for (auto* t : te::getAudioTracks (*edit))
                for (int ch = 1; ch <= 16; ++ch)
                    t->injectLiveMidiMessage (juce::MidiMessage::allNotesOff (ch), te::MPESourceID{});
        }
        playBtn.setButtonText ("PLAY");
        playBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
    }

    void openAudioMidiSettings()
    {
        auto* comp = new juce::AudioDeviceSelectorComponent (
            engine.getDeviceManager().deviceManager, 0, 2, 2, 8, true, false, true, false);
        comp->setSize (520, 420);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (comp);
        o.dialogTitle = "TabLogic Live - Audio & MIDI Setup";
        o.dialogBackgroundColour = TabLogicTheme::kPanelBg;
        o.useNativeTitleBar = true;
        o.launchAsync();
    }

    void browseAndAddSong()
    {
        chooser = std::make_unique<juce::FileChooser> (
            "Add .lukedaw Song to Setlist", getLukeDawSyncRoot(), "*.lukedaw");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
        {
            auto dir = fc.getResult();
            if (dir.isDirectory())
            {
                SetlistSong s;
                s.packageDir = dir;
                s.title = dir.getFileNameWithoutExtension().replaceCharacter ('_', ' ');
                setlist.push_back (s);
                loadSongByIndex (static_cast<int> (setlist.size()) - 1);
            }
        });
    }

    double getCurrentBpm() const
    {
        if (edit == nullptr) return 120.0;
        return edit->tempoSequence.getBpmAt (edit->getTransport().getPosition());
    }

    void updateDroneKeyStyles()
    {
        const int curK = droneEngine.getKeyIndex();
        const bool on = droneEngine.isEnabled();
        for (int i = 0; i < 12; ++i)
        {
            const bool isCur = (i == curK);
            droneKeyBtns[static_cast<size_t> (i)].setColour (
                juce::TextButton::buttonColourId,
                isCur ? (on ? juce::Colour (0xff2c7c96) : TabLogicTheme::kMenuActive)
                      : TabLogicTheme::kPanelDark);
        }
    }

    void layoutStemStrips()
    {
        if (stemsBounds.isEmpty() || stemStrips.isEmpty()) return;
        auto r = stemsBounds.reduced (10, 8);
        r.removeFromTop (18);
        const int n = stemStrips.size();
        const int gap = 8;
        const int sw = juce::jlimit (64, 118, (r.getWidth() - (n - 1) * gap) / juce::jmax (1, n));
        for (int i = 0; i < n; ++i)
        {
            stemStrips[i]->setBounds (r.removeFromLeft (sw));
            r.removeFromLeft (gap);
        }
    }

    void paintSetlistPanel (juce::Graphics& g)
    {
        auto b = setlistBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (10.5f, true));
        g.drawText ("STAGE SETLIST", setlistBounds.getX() + 10, setlistBounds.getY() + 8, 160, 16, juce::Justification::centredLeft);

        int y = setlistBounds.getY() + 34;
        for (int i = 0; i < static_cast<int> (setlist.size()); ++i)
        {
            if (y + 42 > setlistBounds.getBottom() - 36) break;
            const auto& s = setlist[static_cast<size_t> (i)];
            const bool sel = (i == currentSongIdx);
            juce::Rectangle<float> row (static_cast<float> (setlistBounds.getX() + 8), static_cast<float> (y),
                                        static_cast<float> (setlistBounds.getWidth() - 16), 40.0f);
            g.setColour (sel ? TabLogicTheme::kHeaderBg.brighter (0.14f) : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (row, 5.5f);
            g.setColour (sel ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (row, 5.5f, sel ? 1.5f : 0.8f);

            g.setColour (sel ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (11.5f, true));
            g.drawText (juce::String (i + 1) + ". " + s.title, row.toNearestInt().reduced (8, 4).withHeight (17),
                        juce::Justification::centredLeft, true);
            g.setColour (TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::lcdFont (9.2f));
            g.drawText (juce::String (s.bpm, 0) + " BPM  |  " + s.key,
                        row.toNearestInt().reduced (8, 4).withTrimmedTop (18), juce::Justification::centredLeft, true);
            y += 46;
        }
        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void paintSectionPadsPanel (juce::Graphics& g)
    {
        auto b = sectionPadsBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (10.2f, true));
        g.drawText ("LIVE SECTION PADS  (Click = Quantized Bar-1 Jump  |  Right-Click = Loop Section)",
                    sectionPadsBounds.getX() + 10, sectionPadsBounds.getY() + 6,
                    sectionPadsBounds.getWidth() - 20, 16, juce::Justification::centredLeft);

        sectionPadRects.clear();
        if (! markers.empty())
        {
            auto r = sectionPadsBounds.reduced (10, 8).withTrimmedTop (18);
            const int n = static_cast<int> (markers.size());
            const int gap = 8;
            const int pw = juce::jmax (74, (r.getWidth() - (n - 1) * gap) / n);
            for (int i = 0; i < n; ++i)
            {
                auto pr = r.removeFromLeft (pw);
                r.removeFromLeft (gap);
                sectionPadRects.push_back (pr);

                const auto& mk = markers[static_cast<size_t> (i)];
                const auto col = ArrangementMarkers::colourFromHex (mk.colourHex);
                const bool isAct = (i == activeSectionIdx);
                const bool isQueued = (i == queuedSectionIdx);

                juce::ColourGradient pg (col.darker (isAct ? 0.15f : 0.65f), static_cast<float> (pr.getX()), static_cast<float> (pr.getY()),
                                         col.darker (isAct ? 0.42f : 0.80f), static_cast<float> (pr.getX()), static_cast<float> (pr.getBottom()), false);
                g.setGradientFill (pg);
                g.fillRoundedRectangle (pr.toFloat(), 6.0f);

                // Vibrant top strip
                g.setColour (isQueued ? TabLogicTheme::kAmberTape : col);
                g.fillRoundedRectangle (pr.toFloat().withHeight (4.5f), 2.5f);

                g.setColour (isQueued ? TabLogicTheme::kAmberTape : (isAct ? TabLogicTheme::kCreamText : col.withAlpha (0.65f)));
                g.drawRoundedRectangle (pr.toFloat().reduced (0.5f), 6.0f, (isAct || isQueued) ? 2.0f : 1.0f);

                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (13.0f, true));
                g.drawText (mk.name.toUpperCase(), pr.reduced (4, 6).withHeight (22), juce::Justification::centred, true);

                g.setColour (isQueued ? TabLogicTheme::kAmberTape : TabLogicTheme::kCreamText.withAlpha (0.72f));
                g.setFont (TabLogicTheme::lcdFont (9.2f));
                g.drawText (isQueued ? "QUEUED BAR 1" : ("Bar " + juce::String (mk.bar)),
                            pr.reduced (4, 4).withTrimmedTop (26), juce::Justification::centred);
            }
        }
        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void paintStemsPanel (juce::Graphics& g)
    {
        auto b = stemsBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (10.2f, true));
        g.drawText ("BACKING TRACK STEMS", stemsBounds.getX() + 10, stemsBounds.getY() + 6, 200, 16, juce::Justification::centredLeft);
        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void paintKeysRackPanel (juce::Graphics& g)
    {
        auto b = keysRackBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (10.2f, true));
        g.drawText ("LIVE KEYS RACK  (4 Split / Layer VST3 & AU Slots + Expression Swell)",
                    keysRackBounds.getX() + 10, keysRackBounds.getY() + 6,
                    keysRackBounds.getWidth() - 20, 16, juce::Justification::centredLeft);

        for (int i = 0; i < 4; ++i)
        {
            const auto& L = keysLayers[static_cast<size_t> (i)];
            auto cb = L.cardBounds.toFloat();
            const bool on = L.enableBtn.getToggleState();
            g.setColour (on ? TabLogicTheme::kHeaderBg : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (cb, 6.0f);
            g.setColour (on ? L.accent : L.accent.withAlpha (0.35f));
            g.fillRoundedRectangle (cb.withHeight (3.5f), 2.0f);
            g.setColour (on ? L.accent.withAlpha (0.72f) : TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (cb.reduced (0.5f), 6.0f, 1.0f);

            g.setColour (on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::uiFont (9.8f, true));
            g.drawText (L.title, L.cardBounds.reduced (6, 4).withHeight (14), juce::Justification::centredLeft, true);
        }
        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void paintDronePanel (juce::Graphics& g)
    {
        auto b = droneBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (10.2f, true));
        g.drawText ("AMBIENT DRONE PAD", droneBounds.getX() + 10, droneBounds.getY() + 10, 150, 16, juce::Justification::centredLeft);

        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::uiFont (9.5f, true));
        g.drawText ("LEVEL",  droneBounds.getX() + 10, droneVolSlider.getY(),    52, 20, juce::Justification::centredLeft);
        g.drawText ("WARMTH", droneBounds.getX() + 10, droneWarmthSlider.getY(), 52, 20, juce::Justification::centredLeft);

        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void timerCallback() override
    {
        if (edit == nullptr) return;
        auto& tr = edit->getTransport();
        if (tr.isPlaying())
        {
            const double curBeat = edit->tempoSequence.toBeats (tr.getPosition()).inBeats();
            const int curBar = static_cast<int> (std::floor (curBeat / 4.0)) + 1;

            // Execute quantized Bar-1 section jump smoothly when crossing into a new bar!
            if (queuedSectionIdx >= 0 && curBar != lastTrackedBar && lastTrackedBar > 0)
            {
                jumpToSectionNow (queuedSectionIdx);
            }
            else
            {
                // Track active section automatically as playhead crosses markers
                for (int i = static_cast<int> (markers.size()); --i >= 0;)
                {
                    if (curBar >= markers[static_cast<size_t> (i)].bar)
                    {
                        activeSectionIdx = i;
                        break;
                    }
                }
            }
            lastTrackedBar = curBar;
        }
        else
        {
            lastTrackedBar = -1;
        }
        repaint (stageLcdBounds);
        repaint (sectionPadsBounds);
    }

    TabLogicLookAndFeel lookAndFeel;
    te::Engine engine { "TabLogicLive", std::make_unique<TabLogicUIBehaviour>(), nullptr };
    std::unique_ptr<te::Edit> edit;
    LiveAmbientDroneEngine droneEngine;

    // Transport & Stage Header
    juce::TextButton playBtn        { "PLAY" };
    juce::TextButton stopBtn        { "STOP" };
    juce::TextButton prevSongBtn    { "<" };
    juce::TextButton nextSongBtn    { ">" };
    juce::TextButton clickBtn       { "CLICK" };
    juce::TextButton loopSectionBtn { "LOOP" };
    juce::TextButton tapTempoBtn    { "TAP" };
    juce::TextButton trDownBtn      { "-st" };
    juce::TextButton trUpBtn        { "+st" };
    juce::TextButton panicBtn       { "PANIC" };
    juce::TextButton audioSetupBtn  { "Audio/MIDI" };
    juce::Rectangle<int> stageLcdBounds;

    // Setlist
    std::vector<SetlistSong> setlist;
    int currentSongIdx = -1;
    juce::String currentSongKey = "G major";
    juce::TextButton addSongBtn { "+ Song" };
    juce::TextButton refreshSetlistBtn { "Refresh" };
    juce::Rectangle<int> setlistBounds;

    // Sections & Stems
    std::vector<ArrangementMarkers::Marker> markers;
    std::vector<juce::Rectangle<int>> sectionPadRects;
    int activeSectionIdx = 0;
    int queuedSectionIdx = -1;
    int lastTrackedBar = -1;
    juce::Rectangle<int> sectionPadsBounds, stemsBounds;
    juce::OwnedArray<StemStrip> stemStrips;

    // 4-Layer Live Keys Rack
    std::array<KeysLayerUi, 4> keysLayers;
    std::array<te::AudioTrack*, 4> keysLayerTracks { nullptr, nullptr, nullptr, nullptr };
    juce::Rectangle<int> keysRackBounds;

    // 12-Key Ambient Tonic Drone Pad
    juce::TextButton droneToggleBtn { "DRONE ON" };
    std::array<juce::TextButton, 12> droneKeyBtns;
    juce::Slider droneVolSlider, droneWarmthSlider;
    juce::Rectangle<int> droneBounds;

    int globalTransposeSt = 0;
    double lastTapSec = 0.0;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LivePerformanceComponent)
};
