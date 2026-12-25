#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"
#include "FlexWarpEngine.h"
#include "FlexPitchEngine.h"
#include "AudioStemMidiEngine.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace te = tracktion;

/**
 * Logic Pro–Grade Unified Audio Track Editor for Prosody Studio:
 *  Mirrors Logic Pro's Audio Track Editor & Piano Roll twin architecture:
 *   - Calm Top Bar: [ i ] Inspector toggle | [ Audio | Flex Time | Flex Pitch | Melodyne ] | [ Edit Tools ] | [ Catch ] | Zoom
 *   - Collapsible Left Local Inspector (192 px): Region Position/Length/Gain/Fades + Mode-Specific Controls
 *   - Real Bar/Beat Timeline Ruler with Cycle highlight, playhead scrub, trackpad pinch-zoom & two-finger pan
 *   - Direct Region Manipulation right inside the Editor:
 *       * Drag Region Header left/right to MOVE the audio clip in time (snaps to 1/4 beat; Cmd for free nudge!)
 *       * Drag Left/Right Region edges to TRIM non-destructively
 *       * Drag Fade In / Fade Out corner triangles
 *   - Built-in Flex Time Editor (Signalsmith Stretch): click waveform to pin Warp Marker (magnetic transient snap),
 *     drag left/right with Logic amber/cyan compression/stretch shading, double-click to remove, 1-click Quantize!
 *   - Built-in Flex Pitch Editor: YIN pitch blobs on synced piano-roll grid, drag vertically, Key Snap, Apply/Reset
 *   - Built-in Melodyne Dock: auto-inserts Melodyne in Slot 1 & docks its real GUI right inside the Editor!
 */
class AudioEditorView : public juce::Component,
                        private juce::Timer
{
public:
    enum class EditorMode { Waveform = 0, FlexTime = 1, FlexPitch = 2, MelodyneDock = 3 };

    explicit AudioEditorView (te::Edit& editToUse)
        : edit (editToUse)
    {
        formatMgr.registerBasicFormats();

        // Top Bar: Inspector toggle + 4 obvious Logic Pro modes + Edit Tools + Catch + Zoom
        inspToggleBtn.setClickingTogglesState (true);
        inspToggleBtn.setToggleState (true, juce::dontSendNotification);
        inspToggleBtn.setTooltip ("Show / Hide Audio Editor Local Inspector");
        inspToggleBtn.onClick = [this]
        {
            showLocalInspector = inspToggleBtn.getToggleState();
            updateModeVisibility();
            resized();
            repaint();
        };
        addAndMakeVisible (inspToggleBtn);

        auto setupModeBtn = [this] (juce::TextButton& b, EditorMode m, const juce::String& tip)
        {
            b.setTooltip (tip);
            b.onClick = [this, m] { setEditorMode (m); };
            addAndMakeVisible (b);
        };
        setupModeBtn (modeWaveBtn,     EditorMode::Waveform,     "Audio Mode: Move region, trim edges, fade handles, gain & clip tools");
        setupModeBtn (modeFlexTimeBtn, EditorMode::FlexTime,     "Flex Time (Signalsmith): Pin & drag transients on the beat grid or 1-click Quantize");
        setupModeBtn (modeFlexPitchBtn,EditorMode::FlexPitch,    "Flex Pitch: Logic-style pitch blobs on piano grid, drag notes & Key Snap");
        setupModeBtn (modeMelodyneBtn, EditorMode::MelodyneDock, "Melodyne Dock: Auto-inserts Melodyne in Slot 1 right inside this Editor");

        clipBadgeLabel.setFont (TabLogicTheme::uiFont (11.0f, true));
        clipBadgeLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
        addAndMakeVisible (clipBadgeLabel);

        toolsMenuBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        toolsMenuBtn.setTooltip ("Deep-Dive Audio Tools: Normalize, Strip Silence, Reverse, Split, Audio-to-MIDI & 4-Stem Split");
        toolsMenuBtn.onClick = [this] { openWaveformToolsMenu(); };
        addAndMakeVisible (toolsMenuBtn);

        catchBtn.setClickingTogglesState (true);
        catchBtn.setToggleState (true, juce::dontSendNotification);
        catchBtn.setTooltip ("Catch Playhead: auto-scroll editor view during playback");
        catchBtn.onClick = [this] { catchPlayhead = catchBtn.getToggleState(); updateModeVisibility(); };
        addAndMakeVisible (catchBtn);

        zoomLabel.setText ("Zoom", juce::dontSendNotification);
        zoomLabel.setFont (TabLogicTheme::lcdFont (9.2f));
        zoomLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        zoomLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (zoomLabel);

        zoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        zoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        zoomSlider.setRange (24.0, 260.0, 1.0);
        zoomSlider.setSkewFactorFromMidPoint (76.0);
        zoomSlider.setValue (pixelsPerBeat, juce::dontSendNotification);
        zoomSlider.setTooltip ("Horizontal Zoom (Pinch-to-Zoom or Option+Scroll)");
        zoomSlider.onValueChange = [this]
        {
            pixelsPerBeat = zoomSlider.getValue();
            repaint (getCanvasBounds());
        };
        addAndMakeVisible (zoomSlider);

        // =====================================================================
        // LEFT LOCAL INSPECTOR — ALWAYS CLEAN, OBVIOUS & SCANNABLE (LOGIC PRO)
        // =====================================================================
        regionPosLabel.setFont (TabLogicTheme::lcdFont (9.5f));
        regionPosLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
        addAndMakeVisible (regionPosLabel);

        gainLabel.setText ("Clip Gain", juce::dontSendNotification);
        gainLabel.setFont (TabLogicTheme::uiFont (9.8f, false));
        gainLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addAndMakeVisible (gainLabel);

        gainValLabel.setFont (TabLogicTheme::lcdFont (9.8f));
        gainValLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        gainValLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (gainValLabel);

        gainSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        gainSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        gainSlider.setRange (-24.0, 12.0, 0.1);
        gainSlider.setDoubleClickReturnValue (true, 0.0);
        gainSlider.setTooltip ("Pre-FX Audio Clip Gain (-24 dB to +12 dB, double-click for 0 dB)");
        gainSlider.onValueChange = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                wc->setGainDB (static_cast<float> (gainSlider.getValue()));
                updateGainReadout();
                if (onTimelineChanged) onTimelineChanged();
                repaint (getCanvasBounds());
            }
        };
        addAndMakeVisible (gainSlider);

        // Quick Nudge Region Left / Right buttons (-1 beat / +1 beat) right beside drag-to-move!
        auto styleInspBtn = [this] (juce::TextButton& b, const juce::String& tip, juce::Colour col = TabLogicTheme::kPanelDark)
        {
            b.setTooltip (tip);
            b.setColour (juce::TextButton::buttonColourId, col);
            addChildComponent (b);
        };

        styleInspBtn (nudgeLeftBtn,  "Nudge Audio Region earlier by 1 beat (or drag region header in editor)");
        nudgeLeftBtn.onClick = [this] { nudgeActiveClipBeats (-1.0); };
        styleInspBtn (nudgeRightBtn, "Nudge Audio Region later by 1 beat (or drag region header in editor)");
        nudgeRightBtn.onClick = [this] { nudgeActiveClipBeats (1.0); };
        styleInspBtn (quickFadeBtn,  "Toggle smooth 0.25s Fade In & Out on this Audio Region");
        quickFadeBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                const bool had = (wc->getFadeIn().inSeconds() > 0.02 || wc->getFadeOut().inSeconds() > 0.02);
                wc->setFadeIn  (had ? te::TimeDuration{} : te::TimeDuration::fromSeconds (0.25));
                wc->setFadeOut (had ? te::TimeDuration{} : te::TimeDuration::fromSeconds (0.25));
                if (onTimelineChanged) onTimelineChanged();
                repaint (getCanvasBounds());
            }
        };

        // --- AUDIO MODE INSPECTOR ACTIONS ---
        styleInspBtn (normBtn,    "Normalize Clip Gain to -1.0 dBFS peak");
        normBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                juce::String msg;
                if (normalizeWaveClip (*wc, -1.0f, &msg))
                {
                    gainSlider.setValue (wc->getGainDB(), juce::dontSendNotification);
                    updateGainReadout();
                    if (onStatusMessage) onStatusMessage (msg);
                    if (onTimelineChanged) onTimelineChanged();
                    repaint();
                }
            }
        };
        styleInspBtn (stripBtn,   "Trim leading & trailing silence (-42 dBFS) non-destructively");
        stripBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                juce::String msg;
                if (stripSilenceWaveClip (*wc, -42.0f, &msg))
                {
                    rebuildWaveformCache();
                    updateRegionReadout();
                    if (onStatusMessage) onStatusMessage (msg);
                    if (onTimelineChanged) onTimelineChanged();
                    repaint();
                }
            }
        };
        styleInspBtn (revBtn,     "Reverse Audio Region");
        revBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                if (onReverseClip) onReverseClip (*wc);
                rebuildWaveformCache();
                repaint();
            }
        };
        styleInspBtn (splitBtn,   "Split Audio Region at Playhead");
        splitBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                if (auto* tr = dynamic_cast<te::AudioTrack*> (wc->getTrack()))
                {
                    const auto pos = edit.getTransport().getPosition();
                    if (wc->getPosition().getStart() < pos && wc->getPosition().getEnd() > pos)
                    {
                        tr->splitClip (*wc, pos);
                        if (onTimelineChanged) onTimelineChanged();
                        if (onStatusMessage) onStatusMessage ("Split '" + wc->getName() + "' at playhead");
                        repaint();
                    }
                }
            }
        };

        // --- FLEX TIME INSPECTOR CONTROLS ---
        flexAlgoBox.addItem ("Polyphonic (Signalsmith)", 1);
        flexAlgoBox.addItem ("Rhythmic (Drums / Perc)",  2);
        flexAlgoBox.addItem ("Monophonic (Vocal / Bass)",3);
        flexAlgoBox.setSelectedId (1, juce::dontSendNotification);
        flexAlgoBox.setTooltip ("Flex Time Stretch Algorithm");
        flexAlgoBox.onChange = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                TabLogicFlexWarp::enableFlex (*wc, true, TabLogicFlexWarp::getPreferredStudioMode());
                if (onStatusMessage) onStatusMessage ("Flex Time algorithm: " + flexAlgoBox.getText());
            }
        };
        addChildComponent (flexAlgoBox);

        flexGridBox.addItem ("1/4 Note Grid",  1);
        flexGridBox.addItem ("1/8 Note Grid",  2);
        flexGridBox.addItem ("1/16 Note Grid", 3);
        flexGridBox.addItem ("1/8 Triplet",    4);
        flexGridBox.setSelectedId (2, juce::dontSendNotification);
        flexGridBox.setTooltip ("Rhythm Quantize Grid for Flex Time Warp Markers");
        addChildComponent (flexGridBox);

        flexStrengthLabel.setText ("Strength", juce::dontSendNotification);
        flexStrengthLabel.setFont (TabLogicTheme::uiFont (9.6f, false));
        flexStrengthLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addChildComponent (flexStrengthLabel);

        flexStrengthValLabel.setText ("85%", juce::dontSendNotification);
        flexStrengthValLabel.setFont (TabLogicTheme::lcdFont (9.6f));
        flexStrengthValLabel.setColour (juce::Label::textColourId, juce::Colour (0xff36c9b8));
        flexStrengthValLabel.setJustificationType (juce::Justification::centredRight);
        addChildComponent (flexStrengthValLabel);

        flexStrengthSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        flexStrengthSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        flexStrengthSlider.setRange (10.0, 100.0, 5.0);
        flexStrengthSlider.setValue (85.0, juce::dontSendNotification);
        flexStrengthSlider.onValueChange = [this]
        {
            flexQuantStrength = flexStrengthSlider.getValue() * 0.01;
            flexStrengthValLabel.setText (juce::String (juce::roundToInt (flexStrengthSlider.getValue())) + "%", juce::dontSendNotification);
        };
        addChildComponent (flexStrengthSlider);

        styleInspBtn (flexQuantBtn, "Quantize detected audio transients onto the musical grid", juce::Colour (0xff275d73));
        flexQuantBtn.onClick = [this] { quantizeActiveClipFlex(); };

        styleInspBtn (flexFollowBpmBtn, "Lock audio clip tempo to project BPM automatically");
        flexFollowBpmBtn.setClickingTogglesState (true);
        flexFollowBpmBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                TabLogicFlexWarp::setFollowProjectTempo (*wc, flexFollowBpmBtn.getToggleState());
                if (onTimelineChanged) onTimelineChanged();
                if (onStatusMessage)
                    onStatusMessage (flexFollowBpmBtn.getToggleState()
                                         ? ("Flex Follow Tempo ON for '" + wc->getName() + "'")
                                         : ("Flex Follow Tempo OFF for '" + wc->getName() + "'"));
                repaint();
            }
        };

        styleInspBtn (flexResetBtn, "Clear all Flex Warp Markers and restore original timing");
        flexResetBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                TabLogicFlexWarp::resetWarpMarkers (*wc);
                if (onTimelineChanged) onTimelineChanged();
                if (onStatusMessage) onStatusMessage ("Reset Flex Time markers on '" + wc->getName() + "'");
                repaint();
            }
        };

        // --- FLEX PITCH INSPECTOR CONTROLS ---
        correctLabel.setText ("Pitch Correct", juce::dontSendNotification);
        correctLabel.setFont (TabLogicTheme::uiFont (9.6f, false));
        correctLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addChildComponent (correctLabel);

        correctValLabel.setText ("85%", juce::dontSendNotification);
        correctValLabel.setFont (TabLogicTheme::lcdFont (9.6f));
        correctValLabel.setColour (juce::Label::textColourId, juce::Colour (0xff5cd4f2));
        correctValLabel.setJustificationType (juce::Justification::centredRight);
        addChildComponent (correctValLabel);

        correctSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        correctSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        correctSlider.setRange (0.0, 100.0, 1.0);
        correctSlider.setValue (85.0, juce::dontSendNotification);
        correctSlider.setTooltip ("Pitch Correction Strength (0% = natural, 100% = dead-center)");
        correctSlider.onValueChange = [this]
        {
            pitchCorrectPct = static_cast<float> (correctSlider.getValue());
            correctValLabel.setText (juce::String (juce::roundToInt (pitchCorrectPct)) + "%", juce::dontSendNotification);
            repaint (getCanvasBounds());
        };
        addChildComponent (correctSlider);

        styleInspBtn (keySnapBtn, "Snap Pitch Blobs to Session Musical Key");
        keySnapBtn.setClickingTogglesState (true);
        keySnapBtn.setToggleState (true, juce::dontSendNotification);
        keySnapBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff276e57));
        keySnapBtn.onClick = [this]
        {
            snapToKey = keySnapBtn.getToggleState();
            ProsodyFlexPitch::snapBlobsToKey (pitchBlobs, songKey, snapToKey);
            repaint (getCanvasBounds());
        };

        styleInspBtn (applyPitchBtn, "Render Flex Pitch edits non-destructively onto this Audio Clip", TabLogicTheme::kAmberTape.darker (0.20f));
        applyPitchBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff121714));
        applyPitchBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                juce::String msg;
                if (ProsodyFlexPitch::applyPitchCorrectionToClip (*wc, pitchBlobs, pitchCorrectPct, &msg))
                {
                    rebuildWaveformCache();
                    if (onStatusMessage) onStatusMessage (msg);
                    if (onTimelineChanged) onTimelineChanged();
                    repaint();
                }
                else if (onStatusMessage && msg.isNotEmpty())
                    onStatusMessage (msg);
            }
        };

        styleInspBtn (resetPitchBtn, "Restore original untouched audio & reset dragged pitch blobs");
        resetPitchBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                juce::String msg;
                ProsodyFlexPitch::resetPitchCorrectionOnClip (*wc, &msg);
                rebuildWaveformCache();
                analyzeFlexPitchIfNeeded (true);
                if (onStatusMessage) onStatusMessage (msg.isNotEmpty() ? msg : "Reset Flex Pitch blobs");
                if (onTimelineChanged) onTimelineChanged();
                repaint();
            }
        };

        // --- MELODYNE DOCK CONTROLS ---
        styleInspBtn (melodynePopOutBtn, "Open Melodyne in a separate floating window (for dual screens)", juce::Colour (0xff8c4820));
        melodynePopOutBtn.onClick = [this]
        {
            detachEmbeddedMelodyne();
            if (onOpenMelodyne) onOpenMelodyne();
        };

        styleInspBtn (autoTuneQuickBtn, "Insert or open Antares Auto-Tune Pro on this track", juce::Colour (0xff3c2e63));
        autoTuneQuickBtn.onClick = [this] { openAutoTuneOnCurrentTrack(); };

        melodyneViewport.setScrollBarsShown (true, true);
        melodyneViewport.setScrollBarThickness (8);
        addChildComponent (melodyneViewport);

        setSongKey ("G major");
        updateModeVisibility();
        startTimerHz (24);
    }

    ~AudioEditorView() override
    {
        stopTimer();
        detachEmbeddedMelodyne();
    }

    void setSongKey (const juce::String& keyStr)
    {
        songKey = keyStr.trim().isNotEmpty() ? keyStr.trim() : "C major";
        keySnapBtn.setButtonText ("Key: " + songKey);
        if (snapToKey && ! pitchBlobs.empty())
        {
            ProsodyFlexPitch::snapBlobsToKey (pitchBlobs, songKey, true);
            repaint (getCanvasBounds());
        }
    }

    void setEditorMode (EditorMode mode)
    {
        if (editorMode != mode)
        {
            if (editorMode == EditorMode::MelodyneDock && mode != EditorMode::MelodyneDock)
                detachEmbeddedMelodyne();
            editorMode = mode;
        }
        if (editorMode == EditorMode::FlexTime)
        {
            if (auto* wc = getActiveWaveClip())
            {
                if (! TabLogicFlexWarp::isFlexEnabled (*wc))
                    TabLogicFlexWarp::enableFlex (*wc, true);
                rebuildTransientsIfNeeded (wc);
                flexFollowBpmBtn.setToggleState (wc->getAutoTempo(), juce::dontSendNotification);
            }
        }
        else if (editorMode == EditorMode::FlexPitch)
            analyzeFlexPitchIfNeeded (false);
        else if (editorMode == EditorMode::MelodyneDock)
            ensureMelodyneDocked();
        updateModeVisibility();
        resized();
        repaint();
    }

    EditorMode getEditorMode() const noexcept { return editorMode; }
    int getDetectedPitchBlobCount() const noexcept { return static_cast<int> (pitchBlobs.size()); }

    /** Moves the active Audio Region in time (used by Drag-Header, Nudge buttons & SelfTest). */
    bool moveActiveClipToSec (double newStartSec)
    {
        auto* wc = getActiveWaveClip();
        if (wc == nullptr) return false;
        const double clamped = juce::jmax (0.0, newStartSec);
        wc->setStart (te::TimePosition::fromSeconds (clamped), false, true);
        updateRegionReadout();
        if (onTimelineChanged) onTimelineChanged();
        repaint (getCanvasBounds());
        return true;
    }

    void nudgeActiveClipBeats (double deltaBeats)
    {
        auto* wc = getActiveWaveClip();
        if (wc == nullptr) return;
        const double secPerBeat = 60.0 / getBpm();
        const double nextStart = juce::jmax (0.0, wc->getPosition().getStart().inSeconds() + deltaBeats * secPerBeat);
        moveActiveClipToSec (nextStart);
        if (onStatusMessage)
            onStatusMessage ("Moved '" + wc->getName() + "' to " + formatBarBeat (nextStart));
    }

    int quantizeActiveClipFlex()
    {
        auto* wc = getActiveWaveClip();
        if (wc == nullptr) return 0;
        rebuildTransientsIfNeeded (wc);
        static constexpr double kGrids[4] = { 1.0, 0.5, 0.25, 1.0 / 3.0 };
        const double gBeats = kGrids[juce::jlimit (0, 3, flexGridBox.getSelectedId() - 1)];
        const int n = TabLogicFlexWarp::quantizeTransientsToGrid (*wc, transientSrcSec, getBpm(), gBeats, flexQuantStrength);
        if (onTimelineChanged) onTimelineChanged();
        if (onStatusMessage)
            onStatusMessage (n > 0 ? ("Flex Time quantized " + juce::String (n) + " transient(s) on '" + wc->getName() + "'")
                                   : ("Enabled Flex Time on '" + wc->getName() + "' (click waveform to pin custom Warp Markers)"));
        repaint();
        return n;
    }

    void setTrackIndex (int idx)
    {
        if (trackIdx != juce::jmax (0, idx))
            detachEmbeddedMelodyne();
        trackIdx = juce::jmax (0, idx);
        refreshFromTrack();
    }

    void setTargetClip (te::WaveAudioClip* wc)
    {
        if (explicitClip != wc)
        {
            pitchAnalyzedClip = nullptr;
            transientClipRef  = nullptr;
        }
        explicitClip = wc;
        refreshFromTrack();
    }

    void refreshFromTrack()
    {
        if (auto* wc = getActiveWaveClip())
        {
            clipBadgeLabel.setText (wc->getName(), juce::dontSendNotification);
            gainSlider.setValue (wc->getGainDB(), juce::dontSendNotification);
            flexFollowBpmBtn.setToggleState (wc->getAutoTempo(), juce::dontSendNotification);
            updateGainReadout();
            updateRegionReadout();
            rebuildWaveformCache();
            rebuildTransientsIfNeeded (wc);

            // Center viewport neatly so the selected clip is immediately visible on the ruler!
            const double clipStartBeat = wc->getPosition().getStart().inSeconds() * (getBpm() / 60.0);
            if (scrollBeats > clipStartBeat || scrollBeats + 16.0 < clipStartBeat)
                scrollBeats = juce::jmax (0.0, clipStartBeat - 0.5);

            if (editorMode == EditorMode::FlexPitch)
                analyzeFlexPitchIfNeeded (false);
        }
        else
        {
            clipBadgeLabel.setText ("No Audio Clip Selected", juce::dontSendNotification);
            regionPosLabel.setText ("Select an Audio Clip", juce::dontSendNotification);
            gainValLabel.setText ("--", juce::dontSendNotification);
            peaksL.clear();
            peaksR.clear();
            transientSrcSec.clear();
            pitchBlobs.clear();
            pitchAnalyzedClip = nullptr;
            transientClipRef  = nullptr;
        }
        if (editorMode == EditorMode::MelodyneDock)
            ensureMelodyneDocked();
        repaint();
    }

    void detachEmbeddedMelodyne()
    {
        melodyneViewport.setViewedComponent (nullptr, false);
        embeddedMelodyneEditor.reset();
        dockedMelodynePlugin = nullptr;
    }

    static bool normalizeWaveClip (te::WaveAudioClip& wc, float targetDb = -1.0f, juce::String* outMsg = nullptr)
    {
        juce::AudioBuffer<float> buf;
        double sr = 44100.0;
        if (! TabLogicAudioIntelligence::readWaveClipToBuffer (wc, buf, sr))
            return false;
        const float peak = buf.getMagnitude (0, buf.getNumSamples());
        if (peak < 1e-6f)
            return false;
        const float peakDb = juce::Decibels::gainToDecibels (peak);
        const float neededGain = juce::jlimit (-24.0f, 18.0f, targetDb - peakDb);
        wc.setGainDB (neededGain);
        if (outMsg != nullptr)
            *outMsg = "Normalized '" + wc.getName() + "' to " + juce::String (targetDb, 1)
                    + " dBFS (Clip Gain " + (neededGain >= 0.0f ? "+" : "") + juce::String (neededGain, 1) + " dB)";
        return true;
    }

    static bool stripSilenceWaveClip (te::WaveAudioClip& wc, float thresholdDb = -42.0f, juce::String* outMsg = nullptr)
    {
        juce::AudioBuffer<float> buf;
        double sr = 44100.0;
        if (! TabLogicAudioIntelligence::readWaveClipToBuffer (wc, buf, sr))
            return false;

        const float thresh = juce::Decibels::decibelsToGain (thresholdDb);
        const int N = buf.getNumSamples();
        const float* c0 = buf.getReadPointer (0);
        const float* c1 = buf.getNumChannels() > 1 ? buf.getReadPointer (1) : c0;

        int firstNonSilent = 0;
        while (firstNonSilent < N && juce::jmax (std::abs (c0[firstNonSilent]), std::abs (c1[firstNonSilent])) < thresh)
            ++firstNonSilent;

        int lastNonSilent = N - 1;
        while (lastNonSilent > firstNonSilent && juce::jmax (std::abs (c0[lastNonSilent]), std::abs (c1[lastNonSilent])) < thresh)
            --lastNonSilent;

        if (lastNonSilent - firstNonSilent < static_cast<int> (sr * 0.05))
        {
            if (outMsg != nullptr) *outMsg = "Clip is below silence threshold; nothing trimmed.";
            return false;
        }

        const int padSamples = static_cast<int> (sr * 0.015);
        firstNonSilent = juce::jmax (0, firstNonSilent - padSamples);
        lastNonSilent  = juce::jmin (N - 1, lastNonSilent + padSamples);

        const double trimStartSec = static_cast<double> (firstNonSilent) / sr;
        const double newLenSec    = static_cast<double> (lastNonSilent - firstNonSilent) / sr;
        const auto curPos = wc.getPosition();
        const auto newStart = curPos.getStart() + te::TimeDuration::fromSeconds (trimStartSec);
        const auto newOffset = curPos.getOffset() + te::TimeDuration::fromSeconds (trimStartSec);
        wc.setStart (newStart, false, true);
        wc.setOffset (newOffset);
        wc.setLength (te::TimeDuration::fromSeconds (newLenSec), true);

        if (outMsg != nullptr)
            *outMsg = "Stripped silence on '" + wc.getName() + "' (trimmed "
                    + juce::String (trimStartSec, 2) + "s start, length now " + juce::String (newLenSec, 2) + "s)";
        return true;
    }

    std::function<void (te::Clip&)> onReverseClip;
    std::function<void ()> onOpenMelodyne;
    std::function<void ()> onTimelineChanged;
    std::function<void (const juce::String&)> onStatusMessage;

    void resized() override
    {
        auto b = getLocalBounds();
        auto top = b.removeFromTop (kTopBarH).reduced (10, 5);

        inspToggleBtn.setBounds (top.removeFromLeft (26));
        top.removeFromLeft (8);

        // Clean 4-tab Logic Pro Audio Track Editor switcher!
        modeWaveBtn.setBounds      (top.removeFromLeft (66)); top.removeFromLeft (2);
        modeFlexTimeBtn.setBounds  (top.removeFromLeft (82)); top.removeFromLeft (2);
        modeFlexPitchBtn.setBounds (top.removeFromLeft (82)); top.removeFromLeft (2);
        modeMelodyneBtn.setBounds  (top.removeFromLeft (80)); top.removeFromLeft (12);

        // Right utilities (Zoom + Catch + Edit Tools)
        zoomSlider.setBounds   (top.removeFromRight (96));
        top.removeFromRight (4);
        zoomLabel.setBounds    (top.removeFromRight (34));
        top.removeFromRight (8);
        catchBtn.setBounds     (top.removeFromRight (52));
        top.removeFromRight (6);
        toolsMenuBtn.setBounds (top.removeFromRight (82));
        top.removeFromRight (8);
        clipBadgeLabel.setBounds (top);

        // Left Local Inspector (Logic Pro–style clean, uncrowded sidebar!)
        inspectorBounds = {};
        if (showLocalInspector)
        {
            inspectorBounds = b.removeFromLeft (kInspW);
            auto in = inspectorBounds.reduced (10, 8);
            in.removeFromTop (16); // "REGION" header
            regionPosLabel.setBounds (in.removeFromTop (16));
            in.removeFromTop (4);

            auto gRow = in.removeFromTop (14);
            gainLabel.setBounds    (gRow.removeFromLeft (64));
            gainValLabel.setBounds (gRow);
            gainSlider.setBounds   (in.removeFromTop (20));
            in.removeFromTop (4);

            auto nRow = in.removeFromTop (22);
            const int nw = (nRow.getWidth() - 8) / 3;
            nudgeLeftBtn.setBounds  (nRow.removeFromLeft (nw)); nRow.removeFromLeft (4);
            nudgeRightBtn.setBounds (nRow.removeFromLeft (nw)); nRow.removeFromLeft (4);
            quickFadeBtn.setBounds  (nRow);

            in.removeFromTop (14);
            in.removeFromTop (16); // Context section header

            if (editorMode == EditorMode::Waveform)
            {
                auto r1 = in.removeFromTop (24);
                const int bw = (r1.getWidth() - 4) / 2;
                normBtn.setBounds  (r1.removeFromLeft (bw)); r1.removeFromLeft (4);
                stripBtn.setBounds (r1);
                in.removeFromTop (5);
                auto r2 = in.removeFromTop (24);
                revBtn.setBounds   (r2.removeFromLeft (bw)); r2.removeFromLeft (4);
                splitBtn.setBounds (r2);
            }
            else if (editorMode == EditorMode::FlexTime)
            {
                flexAlgoBox.setBounds (in.removeFromTop (24));
                in.removeFromTop (5);
                flexGridBox.setBounds (in.removeFromTop (24));
                in.removeFromTop (5);
                auto sRow = in.removeFromTop (14);
                flexStrengthLabel.setBounds    (sRow.removeFromLeft (64));
                flexStrengthValLabel.setBounds (sRow);
                flexStrengthSlider.setBounds   (in.removeFromTop (18));
                in.removeFromTop (5);
                flexQuantBtn.setBounds (in.removeFromTop (24));
                in.removeFromTop (5);
                auto fRow = in.removeFromTop (22);
                const int fw = (fRow.getWidth() - 4) / 2;
                flexFollowBpmBtn.setBounds (fRow.removeFromLeft (fw)); fRow.removeFromLeft (4);
                flexResetBtn.setBounds     (fRow);
            }
            else if (editorMode == EditorMode::FlexPitch)
            {
                auto cRow = in.removeFromTop (14);
                correctLabel.setBounds    (cRow.removeFromLeft (80));
                correctValLabel.setBounds (cRow);
                correctSlider.setBounds   (in.removeFromTop (20));
                in.removeFromTop (6);
                keySnapBtn.setBounds (in.removeFromTop (24));
                in.removeFromTop (6);
                auto pRow = in.removeFromTop (25);
                const int pw = (pRow.getWidth() - 4) / 2;
                applyPitchBtn.setBounds (pRow.removeFromLeft (pw)); pRow.removeFromLeft (4);
                resetPitchBtn.setBounds (pRow);
            }
            else // MelodyneDock
            {
                melodynePopOutBtn.setBounds (in.removeFromTop (26));
                in.removeFromTop (6);
                autoTuneQuickBtn.setBounds (in.removeFromTop (26));
            }
        }

        canvasBounds = b;
        rulerBounds  = canvasBounds.withHeight (kRulerH);
        editorBounds = canvasBounds.withTrimmedTop (kRulerH);
        melodyneViewport.setBounds (canvasBounds.reduced (6));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg);

        // Top Bar
        auto tb = getLocalBounds().removeFromTop (kTopBarH).toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRect (tb);
        TabLogicTheme::drawTapeThread (g, 0.0f, static_cast<float> (kTopBarH - 2), tb.getWidth());

        // Left Local Inspector Panel
        if (showLocalInspector && ! inspectorBounds.isEmpty())
        {
            g.setColour (TabLogicTheme::kPanelDark);
            g.fillRect (inspectorBounds);
            g.setColour (TabLogicTheme::kWalnutEdge);
            g.drawVerticalLine (inspectorBounds.getRight() - 1, static_cast<float> (kTopBarH), static_cast<float> (getHeight()));

            auto in = inspectorBounds.reduced (10, 8);
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (9.4f, true));
            g.drawText ("AUDIO REGION", in.removeFromTop (16), juce::Justification::centredLeft);

            in.removeFromTop (86);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.55f));
            g.drawHorizontalLine (in.getY(), static_cast<float> (inspectorBounds.getX() + 10), static_cast<float> (inspectorBounds.getRight() - 10));
            in.removeFromTop (6);

            const char* ctxTitle = (editorMode == EditorMode::FlexTime)     ? "FLEX TIME (SIGNALSMITH)"
                                 : (editorMode == EditorMode::FlexPitch)    ? "FLEX PITCH (BLOBS)"
                                 : (editorMode == EditorMode::MelodyneDock) ? "MELODYNE (SLOT 1)"
                                                                            : "QUICK EDIT";
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (9.4f, true));
            g.drawText (ctxTitle, in.removeFromTop (16), juce::Justification::centredLeft);

            // Crisp, readable 2-line workflow tip at the bottom of Inspector!
            const char* tipText = (editorMode == EditorMode::FlexTime)
                                      ? "Click wave to pin Warp Marker.\nDrag left/right to tighten timing.\nDouble-click marker to remove."
                                : (editorMode == EditorMode::FlexPitch)
                                      ? "Drag blobs up/down for pitch.\nOption+Drag for fine cents.\nDouble-click blob to center 0c."
                                : (editorMode == EditorMode::MelodyneDock)
                                      ? "Melodyne is docked in Slot 1\n(pre-EQ & pre-compressor).\nUse Pop Out for dual screens."
                                      : "Drag region header to MOVE.\nDrag left/right edges to TRIM.\nPinch or Opt+Scroll to zoom.";
            auto tipR = inspectorBounds.reduced (10, 8).removeFromBottom (44);
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.68f));
            g.setFont (TabLogicTheme::uiFont (9.0f, false));
            g.drawFittedText (tipText, tipR, juce::Justification::bottomLeft, 3);
        }

        // Melodyne Dock Canvas
        if (editorMode == EditorMode::MelodyneDock)
        {
            if (embeddedMelodyneEditor == nullptr)
            {
                auto cb = canvasBounds.reduced (8).toFloat();
                TabLogicTheme::fillConsoleCard (g, cb, 8.0f);
                g.setColour (TabLogicTheme::kAmberTape);
                g.setFont (TabLogicTheme::uiFont (13.0f, true));
                g.drawText ("Melodyne In-Place Editor (Slot 1)",
                            canvasBounds.reduced (24).withHeight (26).withY (canvasBounds.getCentreY() - 26),
                            juce::Justification::centred);
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.82f));
                g.setFont (TabLogicTheme::uiFont (11.2f, false));
                g.drawText (melodyneStatusText.isNotEmpty()
                                ? melodyneStatusText
                                : "Select an Audio Track to dock Celemony Melodyne here, or switch to Flex Pitch / Flex Time.",
                            canvasBounds.reduced (32).withY (canvasBounds.getCentreY() + 2).withHeight (44),
                            juce::Justification::centred, true);
                TabLogicTheme::drawConsoleCardFrame (g, cb, 8.0f);
            }
            return;
        }

        // Real Logic Pro Bar/Beat Ruler + Grid Background
        const float leftX = (editorMode == EditorMode::FlexPitch)
                                ? static_cast<float> (canvasBounds.getX() + kPitchKeyColW)
                                : static_cast<float> (canvasBounds.getX());
        paintRulerAndGrid (g, leftX);

        auto* wc = getActiveWaveClip();
        if (wc == nullptr)
        {
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.72f));
            g.setFont (TabLogicTheme::uiFont (12.5f, false));
            g.drawText ("Select or record an Audio Clip to edit Waveform, Move Region, Flex Time, Flex Pitch, or Melodyne.",
                        editorBounds.reduced (24), juce::Justification::centred, true);
            return;
        }

        if (editorMode == EditorMode::FlexPitch)
            paintFlexPitchCanvas (g, leftX, *wc);
        else
            paintAudioAndFlexTimeCanvas (g, leftX, *wc);

        // Live Playhead across Ruler & Editor
        const double playBeat = edit.getTransport().getPosition().inSeconds() * (getBpm() / 60.0);
        const float px = beatToX (playBeat, leftX);
        if (px >= leftX && px <= static_cast<float> (canvasBounds.getRight()))
        {
            g.setColour (TabLogicTheme::kAmberTape);
            g.drawLine (px, static_cast<float> (rulerBounds.getY()), px, static_cast<float> (editorBounds.getBottom()), 1.8f);
            juce::Path head;
            head.addTriangle (px - 5.0f, static_cast<float> (rulerBounds.getY()),
                              px + 5.0f, static_cast<float> (rulerBounds.getY()),
                              px, static_cast<float> (rulerBounds.getY() + 8));
            g.fillPath (head);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        if (editorMode == EditorMode::MelodyneDock)
        {
            setMouseCursor (juce::MouseCursor::NormalCursor);
            return;
        }
        auto* wc = getActiveWaveClip();
        if (wc == nullptr || ! editorBounds.contains (e.getPosition()))
        {
            setMouseCursor (juce::MouseCursor::NormalCursor);
            return;
        }

        if (editorMode == EditorMode::FlexTime)
        {
            if (findWarpMarkerAt (e.position) > 0)
            {
                setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
                return;
            }
        }
        if (editorMode != EditorMode::FlexPitch)
        {
            if (fadeInHandleRect.expanded (5.0f).contains (e.position)
                || fadeOutHandleRect.expanded (5.0f).contains (e.position)
                || regionLeftEdgeRect.contains (e.position)
                || regionRightEdgeRect.contains (e.position))
            {
                setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
                return;
            }
            if (regionHeaderRect.contains (e.position))
            {
                setMouseCursor (juce::MouseCursor::DraggingHandCursor);
                return;
            }
        }
        setMouseCursor (juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (editorMode == EditorMode::MelodyneDock)
            return;

        const float leftX = (editorMode == EditorMode::FlexPitch)
                                ? static_cast<float> (canvasBounds.getX() + kPitchKeyColW)
                                : static_cast<float> (canvasBounds.getX());
        dragKind = DragKind::None;
        draggedBlobIdx = -1;
        draggedWarpIdx = -1;

        // 1. Click Bar/Beat Ruler -> scrub playhead!
        if (rulerBounds.contains (e.getPosition()) && e.position.x >= leftX)
        {
            dragKind = DragKind::ScrubPlayhead;
            const double sec = xToBeat (e.position.x, leftX) * (60.0 / getBpm());
            edit.getTransport().setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, sec)));
            repaint (getCanvasBounds());
            return;
        }

        auto* wc = getActiveWaveClip();
        if (wc == nullptr || ! editorBounds.contains (e.getPosition()))
            return;

        // 2. Flex Pitch Blobs interaction
        if (editorMode == EditorMode::FlexPitch)
        {
            for (int i = 0; i < static_cast<int> (blobHitRects.size()); ++i)
            {
                if (blobHitRects[static_cast<size_t> (i)].expanded (2.5f).contains (e.position))
                {
                    selectedBlobIdx    = i;
                    draggedBlobIdx     = i;
                    dragKind           = DragKind::DragPitchBlob;
                    blobDragStartY     = e.position.y;
                    blobOrigTargetMidi = pitchBlobs[static_cast<size_t> (i)].targetMidi;
                    blobOrigFineCents  = pitchBlobs[static_cast<size_t> (i)].fineCents;
                    repaint (getCanvasBounds());
                    return;
                }
            }
            selectedBlobIdx = -1;
            const double sec = xToBeat (e.position.x, leftX) * (60.0 / getBpm());
            edit.getTransport().setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, sec)));
            repaint (getCanvasBounds());
            return;
        }

        // 3. Fade Handles
        if (fadeInHandleRect.expanded (6.0f).contains (e.position))  { dragKind = DragKind::FadeIn;  return; }
        if (fadeOutHandleRect.expanded (6.0f).contains (e.position)) { dragKind = DragKind::FadeOut; return; }

        // 4. Region Header -> MOVE Audio Clip in time (just like Logic Pro Audio Track Editor!)
        if (regionHeaderRect.contains (e.position))
        {
            dragKind = DragKind::MoveRegion;
            dragStartSecOrigin = wc->getPosition().getStart().inSeconds();
            dragLenSecOrigin   = wc->getPosition().getLength().inSeconds();
            dragOffsetOrigin   = wc->getPosition().getOffset().inSeconds();
            dragAnchorSec      = xToBeat (e.position.x, leftX) * (60.0 / getBpm());
            return;
        }

        // 5. Region Left / Right Edges -> TRIM Audio Clip non-destructively!
        if (regionLeftEdgeRect.contains (e.position))
        {
            dragKind = DragKind::TrimLeft;
            dragStartSecOrigin = wc->getPosition().getStart().inSeconds();
            dragLenSecOrigin   = wc->getPosition().getLength().inSeconds();
            dragOffsetOrigin   = wc->getPosition().getOffset().inSeconds();
            dragAnchorSec      = xToBeat (e.position.x, leftX) * (60.0 / getBpm());
            return;
        }
        if (regionRightEdgeRect.contains (e.position))
        {
            dragKind = DragKind::TrimRight;
            dragStartSecOrigin = wc->getPosition().getStart().inSeconds();
            dragLenSecOrigin   = wc->getPosition().getLength().inSeconds();
            dragAnchorSec      = xToBeat (e.position.x, leftX) * (60.0 / getBpm());
            return;
        }

        // 6. Flex Time Mode: click existing Warp Marker OR click waveform body to pin & drag a new Warp Marker!
        if (editorMode == EditorMode::FlexTime && regionBodyRect.contains (e.position))
        {
            const int hitM = findWarpMarkerAt (e.position);
            if (hitM > 0)
            {
                draggedWarpIdx = hitM;
                dragKind = DragKind::DragWarpMarker;
                repaint (getCanvasBounds());
                return;
            }

            // Pin a new Warp Marker (magnetically snapping to nearest transient within 18 px!)
            const double clipStart = wc->getPosition().getStart().inSeconds();
            double relSec = juce::jmax (0.04, xToBeat (e.position.x, leftX) * (60.0 / getBpm()) - clipStart);
            float bestDist = 18.0f;
            for (double ts : transientSrcSec)
            {
                const double ws = wc->getWarpTime()
                                      ? wc->getWarpTimeManager().sourceTimeToWarpTime (te::TimePosition::fromSeconds (ts)).inSeconds()
                                      : ts;
                const float wx = beatToX ((clipStart + ws) * (getBpm() / 60.0), leftX);
                const float d = std::abs (wx - e.position.x);
                if (d < bestDist) { bestDist = d; relSec = ws; }
            }
            const int newIdx = TabLogicFlexWarp::insertWarpMarkerAtWarpSec (*wc, relSec);
            if (newIdx > 0 && newIdx < wc->getWarpTimeManager().getMarkers().size() - 1)
            {
                draggedWarpIdx = newIdx;
                dragKind = DragKind::DragWarpMarker;
                if (onTimelineChanged) onTimelineChanged();
                repaint (getCanvasBounds());
                return;
            }
        }

        // 7. Click empty canvas or waveform in Audio Mode -> scrub playhead
        const double sec = xToBeat (e.position.x, leftX) * (60.0 / getBpm());
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, sec)));
        repaint (getCanvasBounds());
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        auto* wc = getActiveWaveClip();
        if (wc == nullptr) return;

        if (editorMode == EditorMode::FlexTime)
        {
            const int hitM = findWarpMarkerAt (e.position);
            if (hitM > 0)
            {
                TabLogicFlexWarp::removeWarpMarker (*wc, hitM);
                if (onTimelineChanged) onTimelineChanged();
                if (onStatusMessage) onStatusMessage ("Removed Flex Warp Marker");
                repaint (getCanvasBounds());
            }
            return;
        }

        if (editorMode == EditorMode::FlexPitch)
        {
            for (int i = 0; i < static_cast<int> (blobHitRects.size()); ++i)
            {
                if (blobHitRects[static_cast<size_t> (i)].expanded (3.0f).contains (e.position))
                {
                    auto& b = pitchBlobs[static_cast<size_t> (i)];
                    b.targetMidi = snapToKey
                        ? ProsodyFlexPitch::snapMidiToScaleMask (b.detectedMidi, ProsodyFlexPitch::scaleMaskFromKeyString (songKey))
                        : juce::roundToInt (b.detectedMidi);
                    b.fineCents = 0.0f;
                    selectedBlobIdx = i;
                    if (onStatusMessage)
                        onStatusMessage ("Centered note to " + ProsodyFlexPitch::midiNoteLabel (b.targetMidi) + " (0c) - click Apply");
                    repaint (getCanvasBounds());
                    return;
                }
            }
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragKind == DragKind::None) return;

        const float leftX = (editorMode == EditorMode::FlexPitch)
                                ? static_cast<float> (canvasBounds.getX() + kPitchKeyColW)
                                : static_cast<float> (canvasBounds.getX());
        const double bpm = getBpm();
        const double secPerBeat = 60.0 / bpm;

        if (dragKind == DragKind::ScrubPlayhead)
        {
            const double sec = juce::jmax (0.0, xToBeat (e.position.x, leftX) * secPerBeat);
            edit.getTransport().setPosition (te::TimePosition::fromSeconds (sec));
            repaint (getCanvasBounds());
            return;
        }

        auto* wc = getActiveWaveClip();
        if (wc == nullptr) return;

        if (dragKind == DragKind::MoveRegion)
        {
            const double curSec = xToBeat (e.position.x, leftX) * secPerBeat;
            double newStart = juce::jmax (0.0, dragStartSecOrigin + (curSec - dragAnchorSec));
            // Snap cleanly to 1/4 beat unless Cmd is held for sample-free micro-alignment!
            if (! e.mods.isCommandDown())
            {
                const double qSec = secPerBeat * 0.25;
                newStart = std::round (newStart / qSec) * qSec;
            }
            moveActiveClipToSec (newStart);
            return;
        }

        if (dragKind == DragKind::TrimRight)
        {
            const double curSec = xToBeat (e.position.x, leftX) * secPerBeat;
            double newLen = juce::jmax (0.1, dragLenSecOrigin + (curSec - dragAnchorSec));
            if (! e.mods.isCommandDown())
            {
                const double qSec = secPerBeat * 0.25;
                newLen = juce::jmax (qSec, std::round (newLen / qSec) * qSec);
            }
            wc->setLength (te::TimeDuration::fromSeconds (newLen), true);
            updateRegionReadout();
            if (onTimelineChanged) onTimelineChanged();
            repaint (getCanvasBounds());
            return;
        }

        if (dragKind == DragKind::TrimLeft)
        {
            const double curSec = xToBeat (e.position.x, leftX) * secPerBeat;
            double delta = curSec - dragAnchorSec;
            if (! e.mods.isCommandDown())
            {
                const double qSec = secPerBeat * 0.25;
                delta = std::round (delta / qSec) * qSec;
            }
            delta = juce::jlimit (-dragOffsetOrigin, dragLenSecOrigin - 0.1, delta);
            const double newStart = juce::jmax (0.0, dragStartSecOrigin + delta);
            const double actualDelta = newStart - dragStartSecOrigin;
            wc->setStart (te::TimePosition::fromSeconds (newStart), false, true);
            wc->setOffset (te::TimeDuration::fromSeconds (juce::jmax (0.0, dragOffsetOrigin + actualDelta)));
            wc->setLength (te::TimeDuration::fromSeconds (juce::jmax (0.1, dragLenSecOrigin - actualDelta)), true);
            updateRegionReadout();
            if (onTimelineChanged) onTimelineChanged();
            repaint (getCanvasBounds());
            return;
        }

        if (dragKind == DragKind::FadeIn || dragKind == DragKind::FadeOut)
        {
            const double clipStart = wc->getPosition().getStart().inSeconds();
            const double clipLen   = juce::jmax (0.05, wc->getPosition().getLength().inSeconds());
            const double curSec    = xToBeat (e.position.x, leftX) * secPerBeat;
            if (dragKind == DragKind::FadeIn)
                wc->setFadeIn (te::TimeDuration::fromSeconds (juce::jlimit (0.0, clipLen * 0.45, curSec - clipStart)));
            else
                wc->setFadeOut (te::TimeDuration::fromSeconds (juce::jlimit (0.0, clipLen * 0.45, (clipStart + clipLen) - curSec)));
            if (onTimelineChanged) onTimelineChanged();
            repaint (getCanvasBounds());
            return;
        }

        if (dragKind == DragKind::DragWarpMarker && draggedWarpIdx > 0)
        {
            const double clipStart = wc->getPosition().getStart().inSeconds();
            double relSec = juce::jmax (0.02, xToBeat (e.position.x, leftX) * secPerBeat - clipStart);
            if (e.mods.isShiftDown())
            {
                // Shift+Drag snaps Warp Marker magnetically to 1/16 beat grid!
                const double qSec = secPerBeat * 0.25;
                relSec = std::round (relSec / qSec) * qSec;
            }
            TabLogicFlexWarp::moveWarpMarker (*wc, draggedWarpIdx, relSec);
            if (onTimelineChanged) onTimelineChanged();
            repaint (getCanvasBounds());
            return;
        }

        if (dragKind == DragKind::DragPitchBlob && draggedBlobIdx >= 0 && draggedBlobIdx < static_cast<int> (pitchBlobs.size()))
        {
            auto& b = pitchBlobs[static_cast<size_t> (draggedBlobIdx)];
            const float dy = blobDragStartY - e.position.y;
            const float pxPerSemi = juce::jmax (10.0f, lastPitchRowH);
            if (e.mods.isAltDown())
            {
                b.fineCents = juce::jlimit (-50.0f, 50.0f, blobOrigFineCents + (dy / pxPerSemi) * 100.0f);
            }
            else
            {
                const int dSemi = juce::roundToInt (dy / pxPerSemi);
                b.targetMidi = juce::jlimit (36, 96, blobOrigTargetMidi + dSemi);
                b.fineCents = 0.0f;
            }
            repaint (getCanvasBounds());
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragKind = DragKind::None;
        draggedBlobIdx = -1;
        draggedWarpIdx = -1;
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (editorMode == EditorMode::MelodyneDock)
            return;
        const float leftX = (editorMode == EditorMode::FlexPitch)
                                ? static_cast<float> (canvasBounds.getX() + kPitchKeyColW)
                                : static_cast<float> (canvasBounds.getX());
        if (e.mods.isCommandDown() || e.mods.isAltDown())
        {
            const double anchorBeat = xToBeat (e.position.x, leftX);
            const double delta = static_cast<double> (std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? -wheel.deltaX : wheel.deltaY);
            pixelsPerBeat = juce::jlimit (24.0, 260.0, pixelsPerBeat * (1.0 + delta * 0.65));
            zoomSlider.setValue (pixelsPerBeat, juce::dontSendNotification);
            scrollBeats = juce::jmax (0.0, anchorBeat - static_cast<double> (e.position.x - leftX) / pixelsPerBeat);
            repaint (getCanvasBounds());
            return;
        }
        if (std::abs (wheel.deltaX) > 0.001f)
        {
            scrollBeats = juce::jmax (0.0, scrollBeats - static_cast<double> (wheel.deltaX) * (180.0 / pixelsPerBeat));
            repaint (getCanvasBounds());
        }
    }

    void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override
    {
        if (editorMode == EditorMode::MelodyneDock || scaleFactor <= 0.01f)
            return;
        const float leftX = (editorMode == EditorMode::FlexPitch)
                                ? static_cast<float> (canvasBounds.getX() + kPitchKeyColW)
                                : static_cast<float> (canvasBounds.getX());
        const double anchorBeat = xToBeat (e.position.x, leftX);
        pixelsPerBeat = juce::jlimit (24.0, 260.0, pixelsPerBeat * static_cast<double> (scaleFactor));
        zoomSlider.setValue (pixelsPerBeat, juce::dontSendNotification);
        scrollBeats = juce::jmax (0.0, anchorBeat - static_cast<double> (e.position.x - leftX) / pixelsPerBeat);
        repaint (getCanvasBounds());
    }

private:
    enum class DragKind { None, ScrubPlayhead, MoveRegion, TrimLeft, TrimRight, FadeIn, FadeOut, DragWarpMarker, DragPitchBlob };

    static constexpr int kTopBarH      = 34;
    static constexpr int kRulerH       = 22;
    static constexpr int kInspW        = 192;
    static constexpr int kPitchKeyColW = 46;

    double getBpm() const
    {
        return juce::jmax (20.0, edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
    }

    float beatToX (double beat, float leftX) const noexcept
    {
        return leftX + static_cast<float> ((beat - scrollBeats) * pixelsPerBeat);
    }

    double xToBeat (float x, float leftX) const noexcept
    {
        return juce::jmax (0.0, scrollBeats + static_cast<double> (x - leftX) / juce::jmax (1.0, pixelsPerBeat));
    }

    juce::Rectangle<int> getCanvasBounds() const noexcept { return canvasBounds; }

    juce::String formatBarBeat (double sec) const
    {
        const double beats = juce::jmax (0.0, sec * (getBpm() / 60.0));
        const int bar = static_cast<int> (std::floor (beats / 4.0)) + 1;
        const double beatInBar = std::fmod (beats, 4.0) + 1.0;
        return "Bar " + juce::String (bar) + "." + juce::String (beatInBar, 1);
    }

    void updateRegionReadout()
    {
        if (auto* wc = getActiveWaveClip())
        {
            const double st = wc->getPosition().getStart().inSeconds();
            const double lenBars = wc->getPosition().getLength().inSeconds() * (getBpm() / 60.0) / 4.0;
            regionPosLabel.setText (formatBarBeat (st) + "  |  " + juce::String (lenBars, 1) + " bars",
                                    juce::dontSendNotification);
        }
    }

    void timerCallback() override
    {
        if (! isVisible() || editorMode == EditorMode::MelodyneDock)
            return;

        if (edit.getTransport().isPlaying())
        {
            if (catchPlayhead)
            {
                const double playBeat = edit.getTransport().getPosition().inSeconds() * (getBpm() / 60.0);
                const double visBeats = static_cast<double> (juce::jmax (100, canvasBounds.getWidth())) / pixelsPerBeat;
                if (playBeat < scrollBeats || playBeat > scrollBeats + visBeats * 0.85)
                    scrollBeats = juce::jmax (0.0, playBeat - visBeats * 0.15);
            }
            repaint (getCanvasBounds());
        }
    }

    void updateModeVisibility()
    {
        auto styleSeg = [] (juce::TextButton& b, bool active, juce::Colour onCol)
        {
            b.setColour (juce::TextButton::buttonColourId, active ? onCol : TabLogicTheme::kPanelDark);
            b.setColour (juce::TextButton::textColourOffId, active ? TabLogicTheme::kLcdText : TabLogicTheme::kMutedCream);
        };
        styleSeg (inspToggleBtn,    showLocalInspector,                   TabLogicTheme::kMenuActive);
        styleSeg (modeWaveBtn,      editorMode == EditorMode::Waveform,   TabLogicTheme::kMenuActive);
        styleSeg (modeFlexTimeBtn,  editorMode == EditorMode::FlexTime,   juce::Colour (0xff1f6960));
        styleSeg (modeFlexPitchBtn, editorMode == EditorMode::FlexPitch,  juce::Colour (0xff275d73));
        styleSeg (modeMelodyneBtn,  editorMode == EditorMode::MelodyneDock, juce::Colour (0xff8c4820));
        styleSeg (catchBtn,         catchPlayhead,                        TabLogicTheme::kAmberTape.darker (0.28f));

        const bool insp = showLocalInspector;
        const bool isWave = (editorMode == EditorMode::Waveform);
        const bool isFT   = (editorMode == EditorMode::FlexTime);
        const bool isFP   = (editorMode == EditorMode::FlexPitch);
        const bool isMel  = (editorMode == EditorMode::MelodyneDock);

        for (auto* c : std::initializer_list<juce::Component*> { &regionPosLabel, &gainLabel, &gainValLabel, &gainSlider,
                                                                 &nudgeLeftBtn, &nudgeRightBtn, &quickFadeBtn })
            c->setVisible (insp);

        for (auto* c : std::initializer_list<juce::Component*> { &normBtn, &stripBtn, &revBtn, &splitBtn })
            c->setVisible (insp && isWave);

        for (auto* c : std::initializer_list<juce::Component*> { &flexAlgoBox, &flexGridBox, &flexStrengthLabel,
                                                                 &flexStrengthValLabel, &flexStrengthSlider,
                                                                 &flexQuantBtn, &flexFollowBpmBtn, &flexResetBtn })
            c->setVisible (insp && isFT);

        for (auto* c : std::initializer_list<juce::Component*> { &correctLabel, &correctValLabel, &correctSlider,
                                                                 &keySnapBtn, &applyPitchBtn, &resetPitchBtn })
            c->setVisible (insp && isFP);

        melodynePopOutBtn.setVisible (insp && isMel);
        autoTuneQuickBtn.setVisible  (insp && isMel);
        melodyneViewport.setVisible  (isMel && embeddedMelodyneEditor != nullptr);

        zoomSlider.setVisible (! isMel);
        zoomLabel.setVisible  (! isMel);
        catchBtn.setVisible   (! isMel);
    }

    int findWarpMarkerAt (juce::Point<float> pos) const
    {
        for (int i = 0; i < static_cast<int> (warpPinHitX.size()); ++i)
            if (std::abs (pos.x - warpPinHitX[static_cast<size_t> (i)].second) <= 8.0f
                && regionBodyRect.expanded (0.0f, 4.0f).contains (pos))
                return warpPinHitX[static_cast<size_t> (i)].first;
        return -1;
    }

    void paintRulerAndGrid (juce::Graphics& g, float leftX)
    {
        // Ruler background
        g.setColour (TabLogicTheme::kHeaderBg);
        g.fillRect (canvasBounds.getX(), rulerBounds.getY(), canvasBounds.getWidth(), kRulerH);

        // Cycle bar highlight
        const double bpm = getBpm();
        const auto lr = edit.getTransport().getLoopRange();
        if (lr.getLength().inSeconds() > 0.05)
        {
            const float lx1 = juce::jmax (leftX, beatToX (lr.getStart().inSeconds() * (bpm / 60.0), leftX));
            const float lx2 = juce::jmin (static_cast<float> (canvasBounds.getRight()), beatToX (lr.getEnd().inSeconds() * (bpm / 60.0), leftX));
            if (lx2 > lx1)
            {
                g.setColour (edit.getTransport().looping ? TabLogicTheme::kAmberTape.withAlpha (0.55f)
                                                         : TabLogicTheme::kAmberTape.withAlpha (0.18f));
                g.fillRect (lx1, static_cast<float> (rulerBounds.getY()), lx2 - lx1, 5.0f);
            }
        }

        // Bar / Beat vertical grid lines
        const double visBeats = (static_cast<double> (canvasBounds.getRight()) - static_cast<double> (leftX)) / juce::jmax (1.0, pixelsPerBeat);
        const int subPerBeat = (pixelsPerBeat >= 80.0) ? 4 : (pixelsPerBeat >= 40.0 ? 2 : 1);
        const int firstSub = juce::jmax (0, static_cast<int> (std::floor (scrollBeats * subPerBeat)));
        const int lastSub  = static_cast<int> (std::ceil ((scrollBeats + visBeats + 1.0) * subPerBeat));
        const int barSubs  = 4 * subPerBeat;

        for (int sub = firstSub; sub <= lastSub; ++sub)
        {
            const double beat = static_cast<double> (sub) / static_cast<double> (subPerBeat);
            const float x = beatToX (beat, leftX);
            if (x < leftX - 1.0f || x > static_cast<float> (canvasBounds.getRight()) + 1.0f)
                continue;

            if (sub % barSubs == 0)
            {
                g.setColour (TabLogicTheme::kGridBar);
                g.fillRect (x, static_cast<float> (rulerBounds.getY() + 4), 1.3f, static_cast<float> (canvasBounds.getHeight() - 4));
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::lcdFont (10.0f));
                g.drawText (juce::String (sub / barSubs + 1), static_cast<int> (x) + 4,
                            rulerBounds.getY() + 4, 34, kRulerH - 4, juce::Justification::centredLeft);
            }
            else if (sub % subPerBeat == 0)
            {
                g.setColour (TabLogicTheme::kGridBeat);
                g.drawVerticalLine (static_cast<int> (x), static_cast<float> (rulerBounds.getBottom() - 5), static_cast<float> (editorBounds.getBottom()));
            }
            else
            {
                g.setColour (TabLogicTheme::kGridSub);
                g.drawVerticalLine (static_cast<int> (x), static_cast<float> (editorBounds.getY()), static_cast<float> (editorBounds.getBottom()));
            }
        }

        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawHorizontalLine (rulerBounds.getBottom() - 1, static_cast<float> (canvasBounds.getX()), static_cast<float> (canvasBounds.getRight()));
    }

    void paintAudioAndFlexTimeCanvas (juce::Graphics& g, float leftX, te::WaveAudioClip& wc)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (editorBounds);

        const double bpm = getBpm();
        const double clipStartSec = wc.getPosition().getStart().inSeconds();
        const double clipLenSec   = juce::jmax (0.05, wc.getPosition().getLength().inSeconds());
        const float rx1 = beatToX (clipStartSec * (bpm / 60.0), leftX);
        const float rx2 = beatToX ((clipStartSec + clipLenSec) * (bpm / 60.0), leftX);
        const float rw  = juce::jmax (24.0f, rx2 - rx1);

        auto regBox = juce::Rectangle<float> (rx1, static_cast<float> (editorBounds.getY() + 8),
                                              rw, static_cast<float> (juce::jmax (60, editorBounds.getHeight() - 16)));
        regionHeaderRect    = regBox.withHeight (20.0f);
        regionBodyRect      = regBox.withTrimmedTop (20.0f);
        regionLeftEdgeRect  = { regBox.getX() - 4.0f, regBox.getY() + 18.0f, 10.0f, regBox.getHeight() - 18.0f };
        regionRightEdgeRect = { regBox.getRight() - 6.0f, regBox.getY() + 18.0f, 10.0f, regBox.getHeight() - 18.0f };

        // Region Card Body
        const juce::Colour accent = (editorMode == EditorMode::FlexTime) ? juce::Colour (0xff36c9b8) : juce::Colour (0xff46b5d8);
        g.setColour (TabLogicTheme::kPanelDark.brighter (0.04f));
        g.fillRoundedRectangle (regBox, 6.0f);

        // Movable Logic Pro Region Header Bar!
        juce::ColourGradient hdrG (accent.darker (0.28f), regionHeaderRect.getX(), regionHeaderRect.getY(),
                                   accent.darker (0.48f), regionHeaderRect.getX(), regionHeaderRect.getBottom(), false);
        g.setGradientFill (hdrG);
        g.fillRoundedRectangle (regionHeaderRect, 5.0f);
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (10.2f, true));
        const juce::String hdrText = wc.getName()
            + (editorMode == EditorMode::FlexTime ? "   [FLEX TIME - Drag header to move  |  Click wave to warp]"
                                                  : "   [Drag header to move  |  Drag edges to trim]");
        g.drawText (hdrText, regionHeaderRect.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);

        // Flex Time Compression/Expansion Stretch Shading (Exact Logic Pro Amber/Cyan visual feedback!)
        warpPinHitX.clear();
        if (editorMode == EditorMode::FlexTime && wc.getWarpTime())
        {
            const auto& markers = wc.getWarpTimeManager().getMarkers();
            for (int m = 0; m + 1 < markers.size(); ++m)
            {
                const double srcSpan  = markers[m + 1]->sourceTime.inSeconds() - markers[m]->sourceTime.inSeconds();
                const double warpSpan = markers[m + 1]->warpTime.inSeconds()   - markers[m]->warpTime.inSeconds();
                if (srcSpan > 0.01 && warpSpan > 0.01)
                {
                    const double ratio = warpSpan / srcSpan;
                    if (std::abs (ratio - 1.0) > 0.03)
                    {
                        const float sx1 = beatToX ((clipStartSec + markers[m]->warpTime.inSeconds()) * (bpm / 60.0), leftX);
                        const float sx2 = beatToX ((clipStartSec + markers[m + 1]->warpTime.inSeconds()) * (bpm / 60.0), leftX);
                        // Compressed (<1.0) = warm amber; Stretched (>1.0) = cool cyan (Logic Pro Flex Time colors!)
                        const juce::Colour tint = (ratio < 1.0) ? TabLogicTheme::kAmberTape.withAlpha (0.22f)
                                                                : juce::Colour (0xff36c9b8).withAlpha (0.22f);
                        g.setColour (tint);
                        g.fillRect (sx1, regionBodyRect.getY(), juce::jmax (1.0f, sx2 - sx1), regionBodyRect.getHeight());
                    }
                }
            }
        }

        // Stereo Waveform inside Region Body
        const float midY  = regionBodyRect.getCentreY();
        const float halfH = regionBodyRect.getHeight() * 0.43f;
        const float gainLin = juce::Decibels::decibelsToGain (wc.getGainDB());
        const double fadeInSec  = wc.getFadeIn().inSeconds();
        const double fadeOutSec = wc.getFadeOut().inSeconds();

        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.35f));
        g.drawHorizontalLine (static_cast<int> (midY), regionBodyRect.getX(), regionBodyRect.getRight());

        if (! peaksL.empty())
        {
            const int nBins = static_cast<int> (peaksL.size());
            juce::Path wavePath;
            wavePath.startNewSubPath (regionBodyRect.getX(), midY);
            for (int i = 0; i < nBins; ++i)
            {
                const float frac = static_cast<float> (i) / static_cast<float> (juce::jmax (1, nBins - 1));
                const float x = regionBodyRect.getX() + frac * regionBodyRect.getWidth();
                const double tSec = static_cast<double> (frac) * clipLenSec;
                float fEnv = 1.0f;
                if (fadeInSec > 0.001 && tSec < fadeInSec) fEnv *= static_cast<float> (tSec / fadeInSec);
                if (fadeOutSec > 0.001 && (clipLenSec - tSec) < fadeOutSec) fEnv *= static_cast<float> ((clipLenSec - tSec) / fadeOutSec);
                const float amp = juce::jlimit (0.0f, 1.0f, peaksL[static_cast<size_t> (i)] * gainLin * fEnv);
                wavePath.lineTo (x, midY - amp * halfH);
            }
            for (int i = nBins - 1; i >= 0; --i)
            {
                const float frac = static_cast<float> (i) / static_cast<float> (juce::jmax (1, nBins - 1));
                const float x = regionBodyRect.getX() + frac * regionBodyRect.getWidth();
                const double tSec = static_cast<double> (frac) * clipLenSec;
                float fEnv = 1.0f;
                if (fadeInSec > 0.001 && tSec < fadeInSec) fEnv *= static_cast<float> (tSec / fadeInSec);
                if (fadeOutSec > 0.001 && (clipLenSec - tSec) < fadeOutSec) fEnv *= static_cast<float> ((clipLenSec - tSec) / fadeOutSec);
                const float amp = juce::jlimit (0.0f, 1.0f, peaksR[static_cast<size_t> (i)] * gainLin * fEnv);
                wavePath.lineTo (x, midY + amp * halfH);
            }
            wavePath.closeSubPath();

            juce::ColourGradient wg (accent.withAlpha (0.85f), regionBodyRect.getX(), regionBodyRect.getY(),
                                     accent.darker (0.22f).withAlpha (0.72f), regionBodyRect.getX(), regionBodyRect.getBottom(), false);
            g.setGradientFill (wg);
            g.fillPath (wavePath);
            g.setColour (TabLogicTheme::kCreamText.withAlpha (0.48f));
            g.strokePath (wavePath, juce::PathStrokeType (1.0f));
        }

        // Transient Guides & Interactive Flex Time Warp Marker Pins!
        if (editorMode == EditorMode::FlexTime || showTransients)
        {
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (editorMode == EditorMode::FlexTime ? 0.36f : 0.22f));
            for (double ts : transientSrcSec)
            {
                const double ws = wc.getWarpTime()
                                      ? wc.getWarpTimeManager().sourceTimeToWarpTime (te::TimePosition::fromSeconds (ts)).inSeconds()
                                      : ts;
                if (ws <= 0.01 || ws >= clipLenSec - 0.01) continue;
                const float tx = beatToX ((clipStartSec + ws) * (bpm / 60.0), leftX);
                g.drawDashedLine ({ tx, regionBodyRect.getY() + 3.0f, tx, regionBodyRect.getBottom() - 3.0f },
                                  std::array<float, 2> { 3.0f, 3.0f }.data(), 2, 1.0f);
            }
        }

        if (editorMode == EditorMode::FlexTime && wc.getWarpTime())
        {
            const auto& markers = wc.getWarpTimeManager().getMarkers();
            for (int m = 1; m < markers.size() - 1; ++m)
            {
                const double ws = markers[m]->warpTime.inSeconds();
                const float wx = beatToX ((clipStartSec + ws) * (bpm / 60.0), leftX);
                warpPinHitX.push_back ({ m, wx });

                const bool active = (m == draggedWarpIdx);
                const juce::Colour pinCol = active ? TabLogicTheme::kLcdText : TabLogicTheme::kAmberTape;
                g.setColour (pinCol.withAlpha (0.35f));
                g.fillRect (wx - 2.5f, regionBodyRect.getY(), 5.0f, regionBodyRect.getHeight());
                g.setColour (pinCol);
                g.fillRect (wx - 0.9f, regionBodyRect.getY(), 1.8f, regionBodyRect.getHeight());

                juce::Path topH, botH;
                topH.addTriangle (wx - 5.5f, regionBodyRect.getY(), wx + 5.5f, regionBodyRect.getY(), wx, regionBodyRect.getY() + 8.5f);
                botH.addTriangle (wx - 5.5f, regionBodyRect.getBottom(), wx + 5.5f, regionBodyRect.getBottom(), wx, regionBodyRect.getBottom() - 8.5f);
                g.fillPath (topH);
                g.fillPath (botH);
            }
        }

        // Fade Curves & Corner Handles
        const float fiX = beatToX ((clipStartSec + fadeInSec) * (bpm / 60.0), leftX);
        const float foX = beatToX ((clipStartSec + clipLenSec - fadeOutSec) * (bpm / 60.0), leftX);
        g.setColour (TabLogicTheme::kAmberTape);
        if (fadeInSec > 0.002)
            g.drawLine (regionBodyRect.getX(), regionBodyRect.getBottom(), fiX, regionBodyRect.getY(), 1.8f);
        if (fadeOutSec > 0.002)
            g.drawLine (foX, regionBodyRect.getY(), regionBodyRect.getRight(), regionBodyRect.getBottom(), 1.8f);

        fadeInHandleRect  = { juce::jlimit (regionBodyRect.getX(), regionBodyRect.getCentreX(), fiX - 5.0f), regionBodyRect.getY(), 11.0f, 11.0f };
        fadeOutHandleRect = { juce::jlimit (regionBodyRect.getCentreX(), regionBodyRect.getRight() - 11.0f, foX - 6.0f), regionBodyRect.getY(), 11.0f, 11.0f };
        g.setColour (TabLogicTheme::kLcdText);
        g.fillRoundedRectangle (fadeInHandleRect, 3.0f);
        g.fillRoundedRectangle (fadeOutHandleRect, 3.0f);

        // Crisp Region Border
        g.setColour (accent.brighter (0.15f));
        g.drawRoundedRectangle (regBox, 6.0f, 1.4f);
    }

    void paintFlexPitchCanvas (juce::Graphics& g, float leftX, te::WaveAudioClip& wc)
    {
        auto keyCol = juce::Rectangle<float> (static_cast<float> (canvasBounds.getX()),
                                              static_cast<float> (editorBounds.getY()),
                                              static_cast<float> (kPitchKeyColW),
                                              static_cast<float> (editorBounds.getHeight()));
        auto grid = editorBounds.toFloat().withLeft (leftX);

        const int numRows = juce::jmax (12, flexHighMidi - flexLowMidi + 1);
        const float rowH = grid.getHeight() / static_cast<float> (numRows);
        lastPitchRowH = rowH;
        const uint16_t keyMask = ProsodyFlexPitch::scaleMaskFromKeyString (songKey);

        for (int m = flexLowMidi; m <= flexHighMidi; ++m)
        {
            const float y = grid.getBottom() - static_cast<float> (m - flexLowMidi + 1) * rowH;
            const int pc = ((m % 12) + 12) % 12;
            const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
            const bool inKey = ((keyMask & (1u << pc)) != 0);

            g.setColour (isBlack ? TabLogicTheme::kPanelDark.withAlpha (0.52f)
                                 : (snapToKey && inKey ? TabLogicTheme::kForestAccent.withAlpha (0.08f)
                                                       : TabLogicTheme::kForestBg.withAlpha (0.35f)));
            g.fillRect (grid.getX(), y, grid.getWidth(), rowH);
            g.setColour (TabLogicTheme::kGridSub.withAlpha (0.45f));
            g.drawHorizontalLine (static_cast<int> (y + rowH), grid.getX(), grid.getRight());

            g.setColour (isBlack ? juce::Colour (0xff1a221e) : juce::Colour (0xffd8d2c5));
            g.fillRect (keyCol.getX(), y + 0.5f, keyCol.getWidth() - 2.0f, juce::jmax (2.0f, rowH - 1.0f));
            if (snapToKey && inKey && rowH >= 8.0f)
            {
                g.setColour (TabLogicTheme::kForestAccent);
                g.fillEllipse (keyCol.getX() + 3.0f, y + rowH * 0.5f - 2.0f, 4.0f, 4.0f);
            }
            if (pc == 0 || rowH >= 12.0f)
            {
                g.setColour (isBlack ? juce::Colours::white.withAlpha (0.92f) : TabLogicTheme::kForestBg);
                g.setFont (TabLogicTheme::lcdFont (juce::jlimit (7.5f, 9.5f, rowH * 0.62f)));
                g.drawText (ProsodyFlexPitch::midiNoteLabel (m), static_cast<int> (keyCol.getX()) + 6,
                            static_cast<int> (y), static_cast<int> (keyCol.getWidth()) - 10,
                            static_cast<int> (rowH), juce::Justification::centredRight);
            }
        }

        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (grid.toNearestInt());

        const double bpm = getBpm();
        const double clipStartSec = wc.getPosition().getStart().inSeconds();
        auto midiToCenterY = [&] (float mFloat) -> float
        {
            return grid.getBottom() - (mFloat - static_cast<float> (flexLowMidi) + 0.5f) * rowH;
        };

        blobHitRects.clear();
        if (pitchBlobs.empty())
        {
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.78f));
            g.setFont (TabLogicTheme::uiFont (11.5f, false));
            g.drawText ("No monophonic vocal/melody pitch blobs detected — try Melodyne tab for polyphonic audio.",
                        grid.toNearestInt(), juce::Justification::centred, true);
            return;
        }

        for (int i = 0; i < static_cast<int> (pitchBlobs.size()); ++i)
        {
            const auto& b = pitchBlobs[static_cast<size_t> (i)];
            const float x1 = beatToX ((clipStartSec + b.startSec) * (bpm / 60.0), leftX);
            const float x2 = beatToX ((clipStartSec + b.endSec)   * (bpm / 60.0), leftX);
            const float bw = juce::jmax (16.0f, x2 - x1);
            const float corrMidi = b.getCorrectedMidi (pitchCorrectPct);
            const float cy = midiToCenterY (corrMidi);
            const float bh = juce::jmax (12.0f, rowH * 0.88f);
            juce::Rectangle<float> br (x1, cy - bh * 0.5f, bw, bh);
            blobHitRects.push_back (br);

            const bool sel = (i == selectedBlobIdx);
            const float centsOff = (corrMidi - std::round (corrMidi)) * 100.0f;
            const juce::Colour blobCol = sel ? TabLogicTheme::kAmberTape
                                             : (std::abs (centsOff) < 8.0f ? juce::Colour (0xff36c9b8)
                                                                           : juce::Colour (0xff589be8));
            juce::ColourGradient bg (blobCol.brighter (0.14f).withAlpha (0.88f), br.getX(), br.getY(),
                                     blobCol.darker (0.24f).withAlpha (0.88f),   br.getX(), br.getBottom(), false);
            g.setGradientFill (bg);
            g.fillRoundedRectangle (br, 5.5f);
            g.setColour (sel ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText.withAlpha (0.55f));
            g.drawRoundedRectangle (br, 5.5f, sel ? 1.8f : 1.0f);

            if (b.contourMidi.size() >= 2)
            {
                const float delta = b.getDeltaSemitones (pitchCorrectPct);
                juce::Path curve;
                for (size_t k = 0; k < b.contourMidi.size(); ++k)
                {
                    const float frac = static_cast<float> (k) / static_cast<float> (b.contourMidi.size() - 1);
                    const float px = br.getX() + 3.0f + frac * (br.getWidth() - 6.0f);
                    const float py = midiToCenterY (b.contourMidi[k] + delta);
                    if (k == 0) curve.startNewSubPath (px, py);
                    else        curve.lineTo (px, py);
                }
                g.setColour (juce::Colour (0xfffff5d6).withAlpha (0.92f));
                g.strokePath (curve, juce::PathStrokeType (1.55f));
            }

            if (bw >= 30.0f)
            {
                const int dispMidi = juce::roundToInt (corrMidi);
                const int cInt = juce::roundToInt (centsOff);
                const juce::String lbl = ProsodyFlexPitch::midiNoteLabel (dispMidi)
                    + (bw >= 58.0f ? (" " + juce::String (cInt >= 0 ? "+" : "") + juce::String (cInt) + "c") : "");
                g.setColour (TabLogicTheme::kForestBg.darker (0.55f));
                g.setFont (TabLogicTheme::uiFont (9.2f, true));
                g.drawText (lbl, br.reduced (4.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);
            }
        }
    }

    void openWaveformToolsMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("AUDIO EDITING");
        m.addItem (1, "Normalize Clip Gain (-1.0 dBFS)");
        m.addItem (2, "Strip Leading & Trailing Silence (-42 dBFS)");
        m.addItem (3, "Reverse Audio Clip");
        m.addItem (4, "Show Detected Transient Guides", true, showTransients);
        m.addSeparator();
        m.addSectionHeader ("AUDIO INTELLIGENCE");
        m.addItem (10, "Extract Melody to MIDI Track");
        m.addItem (11, "Extract Chords to MIDI Track");
        m.addItem (12, "Split into 4 Stems (Vocals / Drums / Bass / Keys-Other)");
        m.addSeparator();
        m.addSectionHeader ("PITCH & TIME");
        m.addItem (20, "Open Flex Time (Warp Markers & Quantize)");
        m.addItem (21, "Open Flex Pitch (Logic Pitch Blobs)");
        m.addItem (22, "Dock Melodyne in Editor (Slot 1)");
        m.addItem (23, "Load / Open Antares Auto-Tune Pro");

        juce::Component::SafePointer<AudioEditorView> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&toolsMenuBtn), [safeThis] (int id)
        {
            if (safeThis == nullptr || id <= 0) return;
            auto* wc = safeThis->getActiveWaveClip();
            if (id == 4)  { safeThis->showTransients = ! safeThis->showTransients; safeThis->repaint(); return; }
            if (id == 20) { safeThis->setEditorMode (EditorMode::FlexTime); return; }
            if (id == 21) { safeThis->setEditorMode (EditorMode::FlexPitch); return; }
            if (id == 22) { safeThis->setEditorMode (EditorMode::MelodyneDock); return; }
            if (id == 23) { safeThis->openAutoTuneOnCurrentTrack(); return; }
            if (wc == nullptr) return;

            juce::String msg;
            if (id == 1 && normalizeWaveClip (*wc, -1.0f, &msg))
            {
                safeThis->gainSlider.setValue (wc->getGainDB(), juce::dontSendNotification);
                safeThis->updateGainReadout();
            }
            else if (id == 2 && stripSilenceWaveClip (*wc, -42.0f, &msg))
            {
                safeThis->rebuildWaveformCache();
                safeThis->updateRegionReadout();
                if (safeThis->onTimelineChanged) safeThis->onTimelineChanged();
            }
            else if (id == 3)
            {
                if (safeThis->onReverseClip) safeThis->onReverseClip (*wc);
                safeThis->rebuildWaveformCache();
            }
            else if (id == 10 || id == 11)
            {
                TabLogicAudioIntelligence::extractMidiFromWaveClip (safeThis->edit, *wc, id == 11, &msg);
                if (safeThis->onTimelineChanged) safeThis->onTimelineChanged();
            }
            else if (id == 12)
            {
                TabLogicAudioIntelligence::splitStemsFromWaveClip (safeThis->edit, *wc, &msg);
                if (safeThis->onTimelineChanged) safeThis->onTimelineChanged();
            }
            if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
            safeThis->repaint();
        });
    }

    void openAutoTuneOnCurrentTrack()
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return;
        auto* t = tracks[juce::jlimit (0, tracks.size() - 1, trackIdx)];
        for (auto* p : TabLogicPluginSlots::getTrackAudioFx (*t))
            if (p->getName().containsIgnoreCase ("Auto-Tune"))
            {
                TabLogicPluginSlots::showPluginGuiWhenReady (te::ExternalPlugin::Ptr (p));
                return;
            }
        juce::PluginDescription d;
        if (TabLogicPluginSlots::findPluginByQuery (edit.engine, "Auto-Tune Pro", false, d, true)
            || TabLogicPluginSlots::findPluginByQuery (edit.engine, "Auto-Tune", false, d, true))
        {
            TabLogicPluginSlots::loadPluginIntoSlot (edit, *t, d, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, true, nullptr);
            if (onTimelineChanged) onTimelineChanged();
            if (onStatusMessage) onStatusMessage ("Loaded " + d.name + " on " + t->getName());
        }
        else if (onStatusMessage)
            onStatusMessage ("Auto-Tune not in plugin scan cache yet - run Plugins -> Scan AU + VST3.");
    }

    void ensureMelodyneDocked()
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) { melodyneStatusText = "No track selected."; return; }
        auto* t = tracks[juce::jlimit (0, tracks.size() - 1, trackIdx)];

        juce::String err;
        auto* mel = TabLogicPluginSlots::openOrInsertMelodyne (edit, *t, false, &err);
        if (mel == nullptr)
        {
            detachEmbeddedMelodyne();
            melodyneStatusText = err.isNotEmpty()
                ? err
                : "Melodyne not scanned yet — run Plugins -> Scan AU + VST3, or use Flex Pitch right now!";
            melodyneViewport.setVisible (false);
            return;
        }

        if (dockedMelodynePlugin.get() == mel && embeddedMelodyneEditor != nullptr)
        {
            melodyneViewport.setVisible (true);
            return;
        }

        detachEmbeddedMelodyne();
        dockedMelodynePlugin = mel;

        if (auto* inst = mel->getAudioPluginInstance())
        {
            if (auto* ed = inst->createEditorAndMakeActive())
            {
                embeddedMelodyneEditor.reset (ed);
                melodyneViewport.setViewedComponent (embeddedMelodyneEditor.get(), false);
                melodyneViewport.setVisible (true);
                melodyneStatusText = "Melodyne docked in Slot 1 on " + t->getName();
                if (onTimelineChanged) onTimelineChanged();
                if (onStatusMessage) onStatusMessage ("Docked " + mel->getName() + " inside Audio Editor (Slot 1 on " + t->getName() + ")");
                return;
            }
        }
        melodyneStatusText = "Melodyne loaded in Slot 1 on " + t->getName() + " — click 'Pop Out' to open its window.";
        melodyneViewport.setVisible (false);
    }

    void rebuildTransientsIfNeeded (te::WaveAudioClip* wc)
    {
        if (wc == nullptr) { transientSrcSec.clear(); transientClipRef = nullptr; return; }
        if (transientClipRef == wc && ! transientSrcSec.empty()) return;
        transientSrcSec = TabLogicFlexWarp::detectTransients (wc->getCurrentSourceFile(), formatMgr, 0.58f);
        transientClipRef = wc;
    }

    void analyzeFlexPitchIfNeeded (bool force)
    {
        auto* wc = getActiveWaveClip();
        if (wc == nullptr) { pitchBlobs.clear(); pitchAnalyzedClip = nullptr; return; }
        if (! force && pitchAnalyzedClip == wc && ! pitchBlobs.empty())
            return;

        juce::AudioBuffer<float> buf;
        double sr = 44100.0;
        if (TabLogicAudioIntelligence::readWaveClipToBuffer (*wc, buf, sr))
        {
            pitchBlobs = ProsodyFlexPitch::analyzeBuffer (buf, sr);
            ProsodyFlexPitch::snapBlobsToKey (pitchBlobs, songKey, snapToKey);
            pitchAnalyzedClip = wc;
            if (! pitchBlobs.empty())
            {
                float minM = 127.0f, maxM = 0.0f;
                for (const auto& b : pitchBlobs)
                {
                    minM = juce::jmin (minM, b.detectedMidi);
                    maxM = juce::jmax (maxM, b.detectedMidi);
                }
                flexLowMidi  = juce::jlimit (28, 84, static_cast<int> (std::floor (minM)) - 3);
                flexHighMidi = juce::jlimit (flexLowMidi + 12, 96, static_cast<int> (std::ceil (maxM)) + 3);
            }
        }
    }

    te::WaveAudioClip* getActiveWaveClip() const
    {
        if (explicitClip != nullptr)
            return explicitClip;
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (trackIdx < 0 || trackIdx >= tracks.size())
            return nullptr;
        for (auto* c : tracks[trackIdx]->getClips())
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                return wc;
        return nullptr;
    }

    void updateGainReadout()
    {
        const float db = static_cast<float> (gainSlider.getValue());
        gainValLabel.setText ((db >= 0.05f ? "+" : "") + juce::String (db, 1) + "dB", juce::dontSendNotification);
    }

    void rebuildWaveformCache()
    {
        peaksL.clear();
        peaksR.clear();
        auto* wc = getActiveWaveClip();
        if (wc == nullptr) return;

        juce::AudioBuffer<float> buf;
        double sr = 44100.0;
        if (! TabLogicAudioIntelligence::readWaveClipToBuffer (*wc, buf, sr))
            return;

        const int N = buf.getNumSamples();
        const int bins = 512;
        peaksL.assign (static_cast<size_t> (bins), 0.0f);
        peaksR.assign (static_cast<size_t> (bins), 0.0f);
        const float* c0 = buf.getReadPointer (0);
        const float* c1 = buf.getNumChannels() > 1 ? buf.getReadPointer (1) : c0;

        for (int b = 0; b < bins; ++b)
        {
            const int s0 = static_cast<int> (static_cast<int64_t> (b) * N / bins);
            const int s1 = juce::jmin (N, static_cast<int> (static_cast<int64_t> (b + 1) * N / bins));
            float pL = 0.0f, pR = 0.0f;
            for (int i = s0; i < s1; ++i)
            {
                pL = juce::jmax (pL, std::abs (c0[i]));
                pR = juce::jmax (pR, std::abs (c1[i]));
            }
            peaksL[static_cast<size_t> (b)] = pL;
            peaksR[static_cast<size_t> (b)] = pR;
        }
    }

    te::Edit& edit;
    juce::AudioFormatManager formatMgr;
    EditorMode editorMode = EditorMode::Waveform;
    int trackIdx = 0;
    te::WaveAudioClip* explicitClip = nullptr;
    te::WaveAudioClip* pitchAnalyzedClip = nullptr;
    te::WaveAudioClip* transientClipRef = nullptr;

    // Synced Logic Pro Bar/Beat Timeline state
    bool   showLocalInspector = true;
    bool   catchPlayhead = true;
    bool   showTransients = true;
    double pixelsPerBeat = 84.0;
    double scrollBeats = 0.0;
    double flexQuantStrength = 0.85;

    // Interactive Drag State (Move Region / Trim / Fade / Warp Marker / Pitch Blob)
    DragKind dragKind = DragKind::None;
    double dragStartSecOrigin = 0.0;
    double dragLenSecOrigin = 0.0;
    double dragOffsetOrigin = 0.0;
    double dragAnchorSec = 0.0;
    int draggedWarpIdx = -1;
    std::vector<std::pair<int, float>> warpPinHitX;

    // Flex Pitch state
    juce::String songKey { "G major" };
    float pitchCorrectPct = 85.0f;
    bool snapToKey = true;
    int flexLowMidi = 48;
    int flexHighMidi = 72;
    float lastPitchRowH = 14.0f;
    int selectedBlobIdx = -1;
    int draggedBlobIdx = -1;
    float blobDragStartY = 0.0f;
    int blobOrigTargetMidi = 60;
    float blobOrigFineCents = 0.0f;
    std::vector<ProsodyFlexPitch::PitchBlob> pitchBlobs;
    std::vector<juce::Rectangle<float>> blobHitRects;

    // Docked Melodyne state
    te::ExternalPlugin::Ptr dockedMelodynePlugin;
    std::unique_ptr<juce::AudioProcessorEditor> embeddedMelodyneEditor;
    juce::Viewport melodyneViewport;
    juce::String melodyneStatusText;

    // Top Bar Controls
    juce::TextButton inspToggleBtn    { "i" };
    juce::TextButton modeWaveBtn      { "Audio" };
    juce::TextButton modeFlexTimeBtn  { "Flex Time" };
    juce::TextButton modeFlexPitchBtn { "Flex Pitch" };
    juce::TextButton modeMelodyneBtn  { "Melodyne" };
    juce::Label      clipBadgeLabel;
    juce::TextButton toolsMenuBtn     { "Edit Tools" };
    juce::TextButton catchBtn         { "Catch" };
    juce::Label      zoomLabel;
    juce::Slider     zoomSlider;

    // Left Local Inspector Controls
    juce::Label      regionPosLabel;
    juce::Label      gainLabel, gainValLabel;
    juce::Slider     gainSlider;
    juce::TextButton nudgeLeftBtn  { "< Beat" };
    juce::TextButton nudgeRightBtn { "Beat >" };
    juce::TextButton quickFadeBtn  { "Fade" };

    juce::TextButton normBtn  { "Normalize" };
    juce::TextButton stripBtn { "Strip Sil" };
    juce::TextButton revBtn   { "Reverse" };
    juce::TextButton splitBtn { "Split" };

    juce::ComboBox   flexAlgoBox, flexGridBox;
    juce::Label      flexStrengthLabel, flexStrengthValLabel;
    juce::Slider     flexStrengthSlider;
    juce::TextButton flexQuantBtn     { "Quantize Audio" };
    juce::TextButton flexFollowBpmBtn { "Follow BPM" };
    juce::TextButton flexResetBtn     { "Reset Flex" };

    juce::Label      correctLabel, correctValLabel;
    juce::Slider     correctSlider;
    juce::TextButton keySnapBtn    { "Key: G major" };
    juce::TextButton applyPitchBtn { "Apply" };
    juce::TextButton resetPitchBtn { "Reset" };

    juce::TextButton melodynePopOutBtn { "Pop Out Window" };
    juce::TextButton autoTuneQuickBtn  { "Auto-Tune Pro" };

    // Layout & Hit Rects
    juce::Rectangle<int>   inspectorBounds, canvasBounds, rulerBounds, editorBounds;
    juce::Rectangle<float> regionHeaderRect, regionBodyRect, regionLeftEdgeRect, regionRightEdgeRect;
    juce::Rectangle<float> fadeInHandleRect, fadeOutHandleRect;
    std::vector<float>     peaksL, peaksR;
    std::vector<double>    transientSrcSec;
};
