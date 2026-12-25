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
 * Logic Pro–Inspired Unified Audio Editor for Prosody Studio:
 *  Clean, calm 3-mode segmented bar:  [ Waveform | Flex Pitch | Melodyne ]
 *   1. Waveform   — Stereo waveform, interactive Fade handles, Clip Gain, Transients,
 *                   and a single clean "Tools" deep-dive menu (Normalize, Strip Silence,
 *                   Reverse, Audio-to-MIDI, 4-Stem Split).
 *   2. Flex Pitch — Instant Logic-style Pitch Blobs with real YIN pitch contour curves:
 *                   drag blobs up/down (Option+Drag for micro-cents), double-click to center,
 *                   adjust Correct % & Musical Key Snap, and click Apply (non-destructive!).
 *   3. Melodyne   — Auto-inserts Celemony Melodyne in Slot 1 (pre-EQ) and docks its native
 *                   editor right inside the Audio Editor (just like Flex Pitch / ARA!),
 *                   with 1-click "Pop Out" and "Auto-Tune Pro" quick switch.
 */
class AudioEditorView : public juce::Component,
                        private juce::Timer
{
public:
    enum class EditorMode { Waveform = 0, FlexPitch = 1, MelodyneDock = 2 };

    explicit AudioEditorView (te::Edit& editToUse)
        : edit (editToUse)
    {
        formatMgr.registerBasicFormats();

        // Clean 3-mode Logic-style segmented switcher
        auto setupModeBtn = [this] (juce::TextButton& b, EditorMode m, const juce::String& tip)
        {
            b.setTooltip (tip);
            b.onClick = [this, m] { setEditorMode (m); };
            addAndMakeVisible (b);
        };
        setupModeBtn (modeWaveBtn,     EditorMode::Waveform,     "Audio Waveform, Fades, Gain & Stem/MIDI Tools");
        setupModeBtn (modeFlexBtn,     EditorMode::FlexPitch,    "Logic-style Flex Pitch blobs: drag notes, key snap & non-destructive pitch correction");
        setupModeBtn (modeMelodyneBtn, EditorMode::MelodyneDock, "Dock Celemony Melodyne right inside the Editor (auto-inserted in Slot 1)");

        titleLabel.setFont (TabLogicTheme::uiFont (11.2f, true));
        titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
        addAndMakeVisible (titleLabel);

        // --- WAVEFORM CONTROLS ---
        gainLabel.setText ("Gain:", juce::dontSendNotification);
        gainLabel.setFont (TabLogicTheme::uiFont (10.0f, true));
        gainLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addAndMakeVisible (gainLabel);

        gainSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        gainSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        gainSlider.setRange (-24.0, 12.0, 0.1);
        gainSlider.setDoubleClickReturnValue (true, 0.0);
        gainSlider.setTooltip ("Pre-FX Audio Clip Gain (-24 dB to +12 dB, double-click for 0.0 dB)");
        gainSlider.onValueChange = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                wc->setGainDB (static_cast<float> (gainSlider.getValue()));
                updateGainReadout();
                repaint();
            }
        };
        addAndMakeVisible (gainSlider);

        gainValLabel.setFont (TabLogicTheme::lcdFont (9.6f));
        gainValLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        addAndMakeVisible (gainValLabel);

        toolsMenuBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        toolsMenuBtn.setTooltip ("Audio Edit Tools: Normalize, Strip Silence, Reverse, Transients, Audio-to-MIDI & 4-Stem Split");
        toolsMenuBtn.onClick = [this] { openWaveformToolsMenu(); };
        addAndMakeVisible (toolsMenuBtn);

        // --- FLEX PITCH CONTROLS ---
        correctLabel.setText ("Pitch:", juce::dontSendNotification);
        correctLabel.setFont (TabLogicTheme::uiFont (10.0f, true));
        correctLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addChildComponent (correctLabel);

        correctSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        correctSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        correctSlider.setRange (0.0, 100.0, 1.0);
        correctSlider.setValue (85.0, juce::dontSendNotification);
        correctSlider.setTooltip ("Pitch Correction Strength (0% = natural, 100% = dead-center)");
        correctSlider.onValueChange = [this]
        {
            pitchCorrectPct = static_cast<float> (correctSlider.getValue());
            correctValLabel.setText (juce::String (juce::roundToInt (pitchCorrectPct)) + "%", juce::dontSendNotification);
            repaint (waveBounds);
        };
        addChildComponent (correctSlider);

        correctValLabel.setText ("85%", juce::dontSendNotification);
        correctValLabel.setFont (TabLogicTheme::lcdFont (9.6f));
        correctValLabel.setColour (juce::Label::textColourId, juce::Colour (0xff5cd4f2));
        addChildComponent (correctValLabel);

        keySnapBtn.setClickingTogglesState (true);
        keySnapBtn.setToggleState (true, juce::dontSendNotification);
        keySnapBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        keySnapBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff276e57));
        keySnapBtn.setTooltip ("Snap Pitch Blobs to Session Musical Key");
        keySnapBtn.onClick = [this]
        {
            snapToKey = keySnapBtn.getToggleState();
            ProsodyFlexPitch::snapBlobsToKey (pitchBlobs, songKey, snapToKey);
            repaint (waveBounds);
        };
        addChildComponent (keySnapBtn);

        applyPitchBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.20f));
        applyPitchBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff121714));
        applyPitchBtn.setTooltip ("Render Flex Pitch edits non-destructively onto this Audio Clip");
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
        addChildComponent (applyPitchBtn);

        resetPitchBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        resetPitchBtn.setTooltip ("Restore original untouched audio & reset dragged pitch blobs");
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
        addChildComponent (resetPitchBtn);

        // --- MELODYNE DOCK CONTROLS ---
        melodynePopOutBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        melodynePopOutBtn.setTooltip ("Open Melodyne in a separate floating window (for dual screens)");
        melodynePopOutBtn.onClick = [this]
        {
            detachEmbeddedMelodyne();
            if (onOpenMelodyne) onOpenMelodyne();
        };
        addChildComponent (melodynePopOutBtn);

        autoTuneQuickBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3c2e63));
        autoTuneQuickBtn.setTooltip ("Insert or open Antares Auto-Tune Pro on this track");
        autoTuneQuickBtn.onClick = [this] { openAutoTuneOnCurrentTrack(); };
        addChildComponent (autoTuneQuickBtn);

        melodyneViewport.setScrollBarsShown (true, true);
        melodyneViewport.setScrollBarThickness (8);
        addChildComponent (melodyneViewport);

        zoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        zoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        zoomSlider.setRange (1.0, 8.0, 0.1);
        zoomSlider.setValue (1.0, juce::dontSendNotification);
        zoomSlider.setTooltip ("Horizontal Zoom");
        zoomSlider.onValueChange = [this] { zoomFactor = static_cast<float> (zoomSlider.getValue()); repaint(); };
        addAndMakeVisible (zoomSlider);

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
            repaint (waveBounds);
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
        if (editorMode == EditorMode::FlexPitch)
            analyzeFlexPitchIfNeeded (false);
        else if (editorMode == EditorMode::MelodyneDock)
            ensureMelodyneDocked();
        updateModeVisibility();
        resized();
        repaint();
    }

    EditorMode getEditorMode() const noexcept { return editorMode; }
    int getDetectedPitchBlobCount() const noexcept { return static_cast<int> (pitchBlobs.size()); }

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
            pitchAnalyzedClip = nullptr;
        explicitClip = wc;
        refreshFromTrack();
    }

    void refreshFromTrack()
    {
        if (auto* wc = getActiveWaveClip())
        {
            titleLabel.setText (wc->getName(), juce::dontSendNotification);
            gainSlider.setValue (wc->getGainDB(), juce::dontSendNotification);
            updateGainReadout();
            rebuildWaveformCache();
            if (editorMode == EditorMode::FlexPitch)
                analyzeFlexPitchIfNeeded (false);
        }
        else
        {
            titleLabel.setText ("Select an Audio Clip", juce::dontSendNotification);
            gainValLabel.setText ("--", juce::dontSendNotification);
            peaksL.clear();
            peaksR.clear();
            transientNorms.clear();
            pitchBlobs.clear();
            pitchAnalyzedClip = nullptr;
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

    /** Computes true peak of clip and sets non-destructive Clip Gain so peak hits targetDb (e.g. -1.0 dBFS). */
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

    /** Trims leading & trailing silence below thresholdDb non-destructively via clip start/offset/length! */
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
        auto top = getLocalBounds().removeFromTop (36).reduced (10, 5);

        // Clean 3-mode segmented pill bar
        modeWaveBtn.setBounds     (top.removeFromLeft (78)); top.removeFromLeft (2);
        modeFlexBtn.setBounds     (top.removeFromLeft (78)); top.removeFromLeft (2);
        modeMelodyneBtn.setBounds (top.removeFromLeft (82)); top.removeFromLeft (12);

        titleLabel.setBounds (top.removeFromLeft (140));
        top.removeFromLeft (8);

        if (editorMode == EditorMode::Waveform)
        {
            gainLabel.setBounds    (top.removeFromLeft (36));
            gainSlider.setBounds   (top.removeFromLeft (96));
            gainValLabel.setBounds (top.removeFromLeft (46));
            top.removeFromLeft (8);
            toolsMenuBtn.setBounds (top.removeFromLeft (86));
            zoomSlider.setBounds   (top.removeFromRight (juce::jmin (100, top.getWidth())));
        }
        else if (editorMode == EditorMode::FlexPitch)
        {
            correctLabel.setBounds    (top.removeFromLeft (38));
            correctSlider.setBounds   (top.removeFromLeft (96));
            correctValLabel.setBounds (top.removeFromLeft (38));
            top.removeFromLeft (8);
            keySnapBtn.setBounds      (top.removeFromLeft (96));
            top.removeFromLeft (6);
            applyPitchBtn.setBounds   (top.removeFromLeft (64));
            top.removeFromLeft (4);
            resetPitchBtn.setBounds   (top.removeFromLeft (54));
            zoomSlider.setBounds      (top.removeFromRight (juce::jmin (90, top.getWidth())));
        }
        else // MelodyneDock
        {
            melodynePopOutBtn.setBounds (top.removeFromRight (82));
            top.removeFromRight (6);
            autoTuneQuickBtn.setBounds  (top.removeFromRight (104));
        }

        waveBounds = getLocalBounds().withTrimmedTop (38).reduced (10, 6);
        melodyneViewport.setBounds (waveBounds);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg);

        // Calm Top Toolbar Strip
        auto tb = getLocalBounds().removeFromTop (36).toFloat();
        g.setColour (TabLogicTheme::kHeaderBg);
        g.fillRect (tb);
        g.setColour (TabLogicTheme::kWalnutRail);
        g.drawHorizontalLine (35, 0.0f, tb.getWidth());

        auto wb = waveBounds.toFloat();
        TabLogicTheme::fillConsoleCard (g, wb, 8.0f);

        if (editorMode == EditorMode::MelodyneDock)
        {
            if (embeddedMelodyneEditor == nullptr)
            {
                g.setColour (TabLogicTheme::kAmberTape);
                g.setFont (TabLogicTheme::uiFont (13.0f, true));
                g.drawText ("Melodyne In-Place Pitch Editor (Slot 1)",
                            waveBounds.reduced (20).withHeight (26).withY (waveBounds.getCentreY() - 28),
                            juce::Justification::centred);
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.82f));
                g.setFont (TabLogicTheme::uiFont (11.2f, false));
                g.drawText (melodyneStatusText.isNotEmpty()
                                ? melodyneStatusText
                                : "Select an Audio Track to dock Melodyne here, or use Flex Pitch for instant Logic-style pitch blobs.",
                            waveBounds.reduced (30).withY (waveBounds.getCentreY() + 2).withHeight (40),
                            juce::Justification::centred, true);
            }
            TabLogicTheme::drawConsoleCardFrame (g, wb, 8.0f);
            return;
        }

        auto* wc = getActiveWaveClip();
        if (wc == nullptr || peaksL.empty())
        {
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.75f));
            g.setFont (TabLogicTheme::uiFont (12.5f, false));
            g.drawText (editorMode == EditorMode::FlexPitch
                            ? "Select or double-click an Audio Clip to edit Pitch Blobs (drag notes vertically, snap to key, or switch to Melodyne)."
                            : "Select or double-click an Audio Clip on the Timeline to edit waveform, fades, Flex Pitch, Melodyne, or 4-Stem Split.",
                        waveBounds.reduced (24), juce::Justification::centred, true);
            TabLogicTheme::drawConsoleCardFrame (g, wb, 8.0f);
            return;
        }

        if (editorMode == EditorMode::FlexPitch)
        {
            paintFlexPitchView (g, wb, *wc);
            TabLogicTheme::drawConsoleCardFrame (g, wb, 8.0f);
            return;
        }

        // --- WAVEFORM MODE ---
        const auto inner = wb.reduced (8.0f, 10.0f);
        const float midY = inner.getCentreY();
        const float halfH = inner.getHeight() * 0.44f;
        const float gainLin = juce::Decibels::decibelsToGain (wc->getGainDB());
        const float visW = inner.getWidth() * zoomFactor;

        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.35f));
        g.drawHorizontalLine (static_cast<int> (midY), inner.getX(), inner.getRight());
        for (int b = 1; b < 16; ++b)
        {
            const float gx = inner.getX() + (static_cast<float> (b) / 16.0f) * inner.getWidth();
            g.setColour (TabLogicTheme::kGridSub);
            g.drawVerticalLine (static_cast<int> (gx), inner.getY(), inner.getBottom());
        }

        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (inner.toNearestInt());

        const int nBins = static_cast<int> (peaksL.size());
        const double clipLenSec = juce::jmax (0.05, wc->getPosition().getLength().inSeconds());
        const double fadeInSec  = wc->getFadeIn().inSeconds();
        const double fadeOutSec = wc->getFadeOut().inSeconds();

        juce::Path wavePath;
        wavePath.startNewSubPath (inner.getX(), midY);
        for (int i = 0; i < nBins; ++i)
        {
            const float frac = static_cast<float> (i) / static_cast<float> (juce::jmax (1, nBins - 1));
            const float x = inner.getX() + frac * visW;
            const double tSec = static_cast<double> (frac) * clipLenSec;
            float fadeEnv = 1.0f;
            if (fadeInSec > 0.001 && tSec < fadeInSec) fadeEnv *= static_cast<float> (tSec / fadeInSec);
            if (fadeOutSec > 0.001 && (clipLenSec - tSec) < fadeOutSec) fadeEnv *= static_cast<float> ((clipLenSec - tSec) / fadeOutSec);
            const float amp = juce::jlimit (0.0f, 1.0f, peaksL[static_cast<size_t> (i)] * gainLin * fadeEnv);
            wavePath.lineTo (x, midY - amp * halfH);
        }
        for (int i = nBins - 1; i >= 0; --i)
        {
            const float frac = static_cast<float> (i) / static_cast<float> (juce::jmax (1, nBins - 1));
            const float x = inner.getX() + frac * visW;
            const double tSec = static_cast<double> (frac) * clipLenSec;
            float fadeEnv = 1.0f;
            if (fadeInSec > 0.001 && tSec < fadeInSec) fadeEnv *= static_cast<float> (tSec / fadeInSec);
            if (fadeOutSec > 0.001 && (clipLenSec - tSec) < fadeOutSec) fadeEnv *= static_cast<float> ((clipLenSec - tSec) / fadeOutSec);
            const float amp = juce::jlimit (0.0f, 1.0f, peaksR[static_cast<size_t> (i)] * gainLin * fadeEnv);
            wavePath.lineTo (x, midY + amp * halfH);
        }
        wavePath.closeSubPath();

        juce::ColourGradient wg (juce::Colour (0xff46b5d8).withAlpha (0.85f), inner.getX(), inner.getY(),
                                 juce::Colour (0xff36c9b8).withAlpha (0.72f), inner.getX(), inner.getBottom(), false);
        g.setGradientFill (wg);
        g.fillPath (wavePath);
        g.setColour (TabLogicTheme::kCreamText.withAlpha (0.55f));
        g.strokePath (wavePath, juce::PathStrokeType (1.0f));

        if (showTransients)
        {
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.62f));
            for (float tf : transientNorms)
            {
                const float tx = inner.getX() + tf * visW;
                g.drawVerticalLine (static_cast<int> (tx), inner.getY() + 4.0f, inner.getBottom() - 4.0f);
            }
        }

        const float fiX = inner.getX() + static_cast<float> (fadeInSec / clipLenSec) * visW;
        const float foX = inner.getX() + static_cast<float> ((clipLenSec - fadeOutSec) / clipLenSec) * visW;
        g.setColour (TabLogicTheme::kAmberTape);
        if (fadeInSec > 0.002)
            g.drawLine (inner.getX(), inner.getBottom(), fiX, inner.getY(), 1.8f);
        if (fadeOutSec > 0.002)
            g.drawLine (foX, inner.getY(), inner.getX() + visW, inner.getBottom(), 1.8f);

        fadeInHandleRect  = { juce::jlimit (inner.getX(), inner.getRight() - 12.0f, fiX - 5.0f), inner.getY(), 12.0f, 12.0f };
        fadeOutHandleRect = { juce::jlimit (inner.getX(), inner.getRight() - 12.0f, foX - 7.0f), inner.getY(), 12.0f, 12.0f };
        g.setColour (TabLogicTheme::kLcdText);
        g.fillRoundedRectangle (fadeInHandleRect, 3.0f);
        g.fillRoundedRectangle (fadeOutHandleRect, 3.0f);

        const double playSec = edit.getTransport().getPosition().inSeconds();
        const double clipStart = wc->getPosition().getStart().inSeconds();
        if (playSec >= clipStart && playSec <= clipStart + clipLenSec)
        {
            const float px = inner.getX() + static_cast<float> ((playSec - clipStart) / clipLenSec) * visW;
            g.setColour (TabLogicTheme::kAmberTape);
            g.drawLine (px, inner.getY(), px, inner.getBottom(), 2.0f);
        }

        TabLogicTheme::drawConsoleCardFrame (g, wb, 8.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (editorMode == EditorMode::MelodyneDock)
            return;

        if (editorMode == EditorMode::FlexPitch)
        {
            draggedBlobIdx = -1;
            for (int i = 0; i < static_cast<int> (blobHitRects.size()); ++i)
            {
                if (blobHitRects[static_cast<size_t> (i)].expanded (2.0f).contains (e.position))
                {
                    selectedBlobIdx = i;
                    draggedBlobIdx = i;
                    blobDragStartY = e.position.y;
                    blobOrigTargetMidi = pitchBlobs[static_cast<size_t> (i)].targetMidi;
                    blobOrigFineCents  = pitchBlobs[static_cast<size_t> (i)].fineCents;
                    repaint (waveBounds);
                    return;
                }
            }
            selectedBlobIdx = -1;
            // Click empty grid in Flex Pitch -> jump playhead to audition
            if (auto* wc = getActiveWaveClip())
            {
                auto pitchGrid = waveBounds.toFloat().reduced (6.0f).withTrimmedLeft (44.0f);
                if (pitchGrid.contains (e.position))
                {
                    const float frac = juce::jlimit (0.0f, 1.0f, (e.position.x - pitchGrid.getX()) / juce::jmax (10.0f, pitchGrid.getWidth() * zoomFactor));
                    edit.getTransport().setPosition (te::TimePosition::fromSeconds (
                        wc->getPosition().getStart().inSeconds() + static_cast<double> (frac) * wc->getPosition().getLength().inSeconds()));
                }
            }
            repaint (waveBounds);
            return;
        }

        if (fadeInHandleRect.expanded (6.0f).contains (e.position))  { dragKind = 1; return; }
        if (fadeOutHandleRect.expanded (6.0f).contains (e.position)) { dragKind = 2; return; }
        dragKind = 0;

        if (auto* wc = getActiveWaveClip())
        {
            const auto inner = waveBounds.toFloat().reduced (8.0f, 10.0f);
            if (inner.contains (e.position))
            {
                const float frac = juce::jlimit (0.0f, 1.0f, (e.position.x - inner.getX()) / juce::jmax (10.0f, inner.getWidth() * zoomFactor));
                const double targetSec = wc->getPosition().getStart().inSeconds() + static_cast<double> (frac) * wc->getPosition().getLength().inSeconds();
                edit.getTransport().setPosition (te::TimePosition::fromSeconds (targetSec));
                repaint();
            }
        }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (editorMode != EditorMode::FlexPitch)
            return;
        // Double-click any Pitch Blob -> snap dead-center to 0 cents (Logic Flex Pitch / Melodyne behavior!)
        for (int i = 0; i < static_cast<int> (blobHitRects.size()); ++i)
        {
            if (blobHitRects[static_cast<size_t> (i)].expanded (3.0f).contains (e.position))
            {
                auto& b = pitchBlobs[static_cast<size_t> (i)];
                b.targetMidi = snapToKey ? ProsodyFlexPitch::snapMidiToScaleMask (b.detectedMidi, ProsodyFlexPitch::scaleMaskFromKeyString (songKey))
                                         : juce::roundToInt (b.detectedMidi);
                b.fineCents = 0.0f;
                selectedBlobIdx = i;
                if (onStatusMessage)
                    onStatusMessage ("Centered note to " + ProsodyFlexPitch::midiNoteLabel (b.targetMidi) + " (0c) - click Apply to render");
                repaint (waveBounds);
                return;
            }
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (editorMode == EditorMode::FlexPitch && draggedBlobIdx >= 0 && draggedBlobIdx < static_cast<int> (pitchBlobs.size()))
        {
            auto& b = pitchBlobs[static_cast<size_t> (draggedBlobIdx)];
            const float dy = blobDragStartY - e.position.y; // up = higher pitch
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
            repaint (waveBounds);
            return;
        }

        if (dragKind == 0) return;
        auto* wc = getActiveWaveClip();
        if (wc == nullptr) return;
        const auto inner = waveBounds.toFloat().reduced (8.0f, 10.0f);
        const double clipLen = juce::jmax (0.05, wc->getPosition().getLength().inSeconds());
        const float frac = juce::jlimit (0.0f, 1.0f, (e.position.x - inner.getX()) / juce::jmax (10.0f, inner.getWidth() * zoomFactor));
        if (dragKind == 1)
            wc->setFadeIn (te::TimeDuration::fromSeconds (juce::jlimit (0.0, clipLen * 0.45, static_cast<double> (frac) * clipLen)));
        else if (dragKind == 2)
            wc->setFadeOut (te::TimeDuration::fromSeconds (juce::jlimit (0.0, clipLen * 0.45, static_cast<double> (1.0f - frac) * clipLen)));
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragKind = 0;
        draggedBlobIdx = -1;
    }

private:
    void timerCallback() override
    {
        if (edit.getTransport().isPlaying() && editorMode != EditorMode::MelodyneDock)
            repaint (waveBounds);
    }

    void updateModeVisibility()
    {
        auto styleSeg = [] (juce::TextButton& b, bool active, juce::Colour onCol)
        {
            b.setColour (juce::TextButton::buttonColourId, active ? onCol : TabLogicTheme::kPanelDark);
            b.setColour (juce::TextButton::textColourOffId, active ? TabLogicTheme::kLcdText : TabLogicTheme::kMutedCream);
        };
        styleSeg (modeWaveBtn,     editorMode == EditorMode::Waveform,     TabLogicTheme::kMenuActive);
        styleSeg (modeFlexBtn,     editorMode == EditorMode::FlexPitch,    juce::Colour (0xff275d73));
        styleSeg (modeMelodyneBtn, editorMode == EditorMode::MelodyneDock, juce::Colour (0xff8c4820));

        const bool isWave = (editorMode == EditorMode::Waveform);
        const bool isFlex = (editorMode == EditorMode::FlexPitch);
        const bool isMel  = (editorMode == EditorMode::MelodyneDock);

        gainLabel.setVisible (isWave);
        gainSlider.setVisible (isWave);
        gainValLabel.setVisible (isWave);
        toolsMenuBtn.setVisible (isWave);

        correctLabel.setVisible (isFlex);
        correctSlider.setVisible (isFlex);
        correctValLabel.setVisible (isFlex);
        keySnapBtn.setVisible (isFlex);
        applyPitchBtn.setVisible (isFlex);
        resetPitchBtn.setVisible (isFlex);

        melodynePopOutBtn.setVisible (isMel);
        autoTuneQuickBtn.setVisible (isMel);
        melodyneViewport.setVisible (isMel && embeddedMelodyneEditor != nullptr);

        zoomSlider.setVisible (! isMel);
    }

    void openWaveformToolsMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("AUDIO CLIP TOOLS");
        m.addItem (1, "Normalize Clip Gain (-1.0 dBFS)");
        m.addItem (2, "Strip Leading & Trailing Silence (-42 dBFS)");
        m.addItem (3, "Reverse Audio Clip");
        m.addItem (4, "Show Detected Transients", true, showTransients);
        m.addSeparator();
        m.addSectionHeader ("AUDIO INTELLIGENCE");
        m.addItem (10, "Extract Melody to MIDI Track");
        m.addItem (11, "Extract Chords to MIDI Track");
        m.addItem (12, "Split into 4 Stems (Vocals / Drums / Bass / Keys-Other)");
        m.addSeparator();
        m.addSectionHeader ("PITCH EDITING");
        m.addItem (20, "Switch to Flex Pitch (Blobs & Key Snap)");
        m.addItem (21, "Dock Melodyne in Editor (Slot 1)");
        m.addItem (22, "Load / Open Antares Auto-Tune Pro");

        juce::Component::SafePointer<AudioEditorView> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&toolsMenuBtn), [safeThis] (int id)
        {
            if (safeThis == nullptr || id <= 0) return;
            auto* wc = safeThis->getActiveWaveClip();
            if (id == 4)  { safeThis->showTransients = ! safeThis->showTransients; safeThis->repaint(); return; }
            if (id == 20) { safeThis->setEditorMode (EditorMode::FlexPitch); return; }
            if (id == 21) { safeThis->setEditorMode (EditorMode::MelodyneDock); return; }
            if (id == 22) { safeThis->openAutoTuneOnCurrentTrack(); return; }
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
            // Center pitch viewport neatly around median detected note!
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

    void paintFlexPitchView (juce::Graphics& g, juce::Rectangle<float> wb, te::WaveAudioClip& wc)
    {
        auto inner = wb.reduced (6.0f);
        auto keyCol = inner.removeFromLeft (44.0f);
        const int numRows = juce::jmax (12, flexHighMidi - flexLowMidi + 1);
        const float rowH = inner.getHeight() / static_cast<float> (numRows);
        lastPitchRowH = rowH;

        const uint16_t keyMask = ProsodyFlexPitch::scaleMaskFromKeyString (songKey);

        // Piano-roll pitch rows + crisp left key labels
        for (int m = flexLowMidi; m <= flexHighMidi; ++m)
        {
            const float y = inner.getBottom() - static_cast<float> (m - flexLowMidi + 1) * rowH;
            const int pc = ((m % 12) + 12) % 12;
            const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
            const bool inKey = ((keyMask & (1u << pc)) != 0);

            g.setColour (isBlack ? TabLogicTheme::kPanelDark.withAlpha (0.60f)
                                 : (snapToKey && inKey ? TabLogicTheme::kForestAccent.withAlpha (0.08f)
                                                       : TabLogicTheme::kForestBg.withAlpha (0.45f)));
            g.fillRect (inner.getX(), y, inner.getWidth(), rowH);
            g.setColour (TabLogicTheme::kGridSub.withAlpha (0.55f));
            g.drawHorizontalLine (static_cast<int> (y + rowH), inner.getX(), inner.getRight());

            // Left key swatch
            g.setColour (isBlack ? juce::Colour (0xff1a221e) : juce::Colour (0xffd8d2c5));
            g.fillRect (keyCol.getX(), y + 0.5f, keyCol.getWidth() - 2.0f, juce::jmax (2.0f, rowH - 1.0f));
            if (snapToKey && inKey && rowH >= 8.0f)
            {
                g.setColour (TabLogicTheme::kForestAccent);
                g.fillEllipse (keyCol.getX() + 3.0f, y + rowH * 0.5f - 2.0f, 4.0f, 4.0f);
            }
            if (pc == 0 || rowH >= 12.0f)
            {
                g.setColour (isBlack ? juce::Colours::white.withAlpha (0.90f) : TabLogicTheme::kForestBg);
                g.setFont (TabLogicTheme::lcdFont (juce::jlimit (7.5f, 9.5f, rowH * 0.65f)));
                g.drawText (ProsodyFlexPitch::midiNoteLabel (m), static_cast<int> (keyCol.getX()) + 6,
                            static_cast<int> (y), static_cast<int> (keyCol.getWidth()) - 10,
                            static_cast<int> (rowH), juce::Justification::centredRight);
            }
        }

        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (inner.toNearestInt());

        const double clipLenSec = juce::jmax (0.05, wc.getPosition().getLength().inSeconds());
        const float visW = inner.getWidth() * zoomFactor;
        auto midiToCenterY = [&] (float mFloat) -> float
        {
            return inner.getBottom() - (mFloat - static_cast<float> (flexLowMidi) + 0.5f) * rowH;
        };

        blobHitRects.clear();
        if (pitchBlobs.empty())
        {
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.78f));
            g.setFont (TabLogicTheme::uiFont (11.5f, false));
            g.drawText ("No monophonic vocal/melody pitch blobs detected — try Melodyne mode for polyphonic material.",
                        inner.toNearestInt(), juce::Justification::centred, true);
        }
        else
        {
            for (int i = 0; i < static_cast<int> (pitchBlobs.size()); ++i)
            {
                const auto& b = pitchBlobs[static_cast<size_t> (i)];
                const float x1 = inner.getX() + static_cast<float> (b.startSec / clipLenSec) * visW;
                const float x2 = inner.getX() + static_cast<float> (b.endSec   / clipLenSec) * visW;
                const float bw = juce::jmax (14.0f, x2 - x1);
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

                // Luminous Logic Flex Pitch / Melodyne Blob body
                juce::ColourGradient bg (blobCol.brighter (0.14f).withAlpha (0.86f), br.getX(), br.getY(),
                                         blobCol.darker (0.24f).withAlpha (0.86f),   br.getX(), br.getBottom(), false);
                g.setGradientFill (bg);
                g.fillRoundedRectangle (br, 5.5f);
                g.setColour (sel ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText.withAlpha (0.55f));
                g.drawRoundedRectangle (br, 5.5f, sel ? 1.8f : 1.0f);

                // Real Melodyne-style pitch-drift curve line inside blob!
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

                // Note name + cent deviation badge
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

        // Playhead
        const double playSec = edit.getTransport().getPosition().inSeconds();
        const double clipStart = wc.getPosition().getStart().inSeconds();
        if (playSec >= clipStart && playSec <= clipStart + clipLenSec)
        {
            const float px = inner.getX() + static_cast<float> ((playSec - clipStart) / clipLenSec) * visW;
            g.setColour (TabLogicTheme::kAmberTape);
            g.drawLine (px, inner.getY(), px, inner.getBottom(), 2.0f);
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
        transientNorms.clear();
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

        float prevE = 0.0f;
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

            const float curE = 0.5f * (pL + pR);
            if (curE > 0.14f && curE > prevE * 1.65f && (transientNorms.empty() || (static_cast<float> (b) / bins - transientNorms.back()) > 0.025f))
                transientNorms.push_back (static_cast<float> (b) / static_cast<float> (bins));
            prevE = prevE * 0.65f + curE * 0.35f;
        }
    }

    te::Edit& edit;
    juce::AudioFormatManager formatMgr;
    EditorMode editorMode = EditorMode::Waveform;
    int trackIdx = 0;
    te::WaveAudioClip* explicitClip = nullptr;
    te::WaveAudioClip* pitchAnalyzedClip = nullptr;
    float zoomFactor = 1.0f;
    bool showTransients = true;
    int dragKind = 0;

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

    // Docked Melodyne state (safe ref-counted plugin pointer + owned AudioProcessorEditor)
    te::ExternalPlugin::Ptr dockedMelodynePlugin;
    std::unique_ptr<juce::AudioProcessorEditor> embeddedMelodyneEditor;
    juce::Viewport melodyneViewport;
    juce::String melodyneStatusText;

    // Clean, calm toolbar controls
    juce::TextButton modeWaveBtn     { "Waveform" };
    juce::TextButton modeFlexBtn     { "Flex Pitch" };
    juce::TextButton modeMelodyneBtn { "Melodyne" };
    juce::Label      titleLabel;

    juce::Label      gainLabel, gainValLabel;
    juce::Slider     gainSlider, zoomSlider;
    juce::TextButton toolsMenuBtn { "Edit Tools" };

    juce::Label      correctLabel, correctValLabel;
    juce::Slider     correctSlider;
    juce::TextButton keySnapBtn    { "Key: G major" };
    juce::TextButton applyPitchBtn { "Apply" };
    juce::TextButton resetPitchBtn { "Reset" };

    juce::TextButton melodynePopOutBtn { "Pop Out" };
    juce::TextButton autoTuneQuickBtn  { "Auto-Tune Pro" };

    juce::Rectangle<int> waveBounds;
    juce::Rectangle<float> fadeInHandleRect, fadeOutHandleRect;
    std::vector<float> peaksL, peaksR;
    std::vector<float> transientNorms;
};
