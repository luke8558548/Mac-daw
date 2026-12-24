#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"
#include "FlexWarpEngine.h"
#include "AudioStemMidiEngine.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace te = tracktion;

/**
 * Logic Pro–style Dedicated Audio Waveform Editor Pane for Prosody Studio:
 *  - High-resolution dual-channel waveform display with beat ruler & live scrolling playhead
 *  - Interactive Fade-In / Fade-Out corner handles & visual gain curve
 *  - Detected Transient markers overlay
 *  - 1-click Normalize (-1 dBFS), Strip Silence, Reverse, Flex Time, Melodyne, Audio-to-MIDI & 4-Stem Splitter!
 */
class AudioEditorView : public juce::Component,
                        private juce::Timer
{
public:
    explicit AudioEditorView (te::Edit& editToUse)
        : edit (editToUse)
    {
        formatMgr.registerBasicFormats();

        titleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
        titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
        addAndMakeVisible (titleLabel);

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

        gainValLabel.setFont (TabLogicTheme::lcdFont (9.8f));
        gainValLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        addAndMakeVisible (gainValLabel);

        auto styleBtn = [this] (juce::TextButton& b, const juce::String& tip, juce::Colour col = TabLogicTheme::kPanelDark)
        {
            b.setTooltip (tip);
            b.setColour (juce::TextButton::buttonColourId, col);
            addAndMakeVisible (b);
        };

        styleBtn (normalizeBtn, "Normalize Clip Gain to -1.0 dBFS peak");
        normalizeBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                juce::String msg;
                if (normalizeWaveClip (*wc, -1.0f, &msg))
                {
                    gainSlider.setValue (wc->getGainDB(), juce::dontSendNotification);
                    updateGainReadout();
                    if (onStatusMessage) onStatusMessage (msg);
                    repaint();
                }
            }
        };

        styleBtn (stripBtn, "Trim leading & trailing silence below -42 dBFS non-destructively");
        stripBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                juce::String msg;
                if (stripSilenceWaveClip (*wc, -42.0f, &msg))
                {
                    rebuildWaveformCache();
                    if (onStatusMessage) onStatusMessage (msg);
                    if (onTimelineChanged) onTimelineChanged();
                    repaint();
                }
            }
        };

        styleBtn (reverseBtn, "Reverse Audio Clip");
        reverseBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                if (onReverseClip) onReverseClip (*wc);
                rebuildWaveformCache();
                repaint();
            }
        };

        styleBtn (transientsBtn, "Show/Hide detected audio transients", TabLogicTheme::kMenuActive);
        transientsBtn.setClickingTogglesState (true);
        transientsBtn.setToggleState (true, juce::dontSendNotification);
        transientsBtn.onClick = [this] { showTransients = transientsBtn.getToggleState(); repaint(); };

        styleBtn (melodyneBtn, "Open Melodyne on this track (Slot 1)", juce::Colour (0xff275d73));
        melodyneBtn.onClick = [this] { if (onOpenMelodyne) onOpenMelodyne(); };

        styleBtn (toMidiBtn, "Extract Melody or Chords from this Audio Clip to a new MIDI track", juce::Colour (0xff4e3278));
        toMidiBtn.onClick = [this]
        {
            juce::PopupMenu m;
            m.addItem (1, "Extract Melody to MIDI Track");
            m.addItem (2, "Extract Chords to MIDI Track");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&toMidiBtn), [this] (int r)
            {
                if (r == 1 || r == 2)
                {
                    if (auto* wc = getActiveWaveClip())
                    {
                        juce::String msg;
                        TabLogicAudioIntelligence::extractMidiFromWaveClip (edit, *wc, r == 2, &msg);
                        if (onStatusMessage) onStatusMessage (msg);
                        if (onTimelineChanged) onTimelineChanged();
                    }
                }
            });
        };

        styleBtn (stemsBtn, "Split this Audio Clip into 4 Stems (Vocals / Drums / Bass / Keys-Other)", juce::Colour (0xff2d5e49));
        stemsBtn.onClick = [this]
        {
            if (auto* wc = getActiveWaveClip())
            {
                juce::String msg;
                TabLogicAudioIntelligence::splitStemsFromWaveClip (edit, *wc, &msg);
                if (onStatusMessage) onStatusMessage (msg);
                if (onTimelineChanged) onTimelineChanged();
            }
        };

        zoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        zoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        zoomSlider.setRange (1.0, 8.0, 0.1);
        zoomSlider.setValue (1.0, juce::dontSendNotification);
        zoomSlider.setTooltip ("Waveform Horizontal Zoom");
        zoomSlider.onValueChange = [this] { zoomFactor = static_cast<float> (zoomSlider.getValue()); repaint(); };
        addAndMakeVisible (zoomSlider);

        startTimerHz (24);
    }

    ~AudioEditorView() override { stopTimer(); }

    void setTrackIndex (int idx)
    {
        trackIdx = juce::jmax (0, idx);
        refreshFromTrack();
    }

    void setTargetClip (te::WaveAudioClip* wc)
    {
        explicitClip = wc;
        refreshFromTrack();
    }

    void refreshFromTrack()
    {
        if (auto* wc = getActiveWaveClip())
        {
            titleLabel.setText ("AUDIO: " + wc->getName(), juce::dontSendNotification);
            gainSlider.setValue (wc->getGainDB(), juce::dontSendNotification);
            updateGainReadout();
            rebuildWaveformCache();
        }
        else
        {
            titleLabel.setText ("AUDIO EDITOR  (Select an Audio Track / Clip)", juce::dontSendNotification);
            gainValLabel.setText ("--", juce::dontSendNotification);
            peaksL.clear();
            peaksR.clear();
            transientNorms.clear();
        }
        repaint();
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
        auto top = getLocalBounds().removeFromTop (34).reduced (8, 4);
        titleLabel.setBounds (top.removeFromLeft (180));
        top.removeFromLeft (6);
        gainLabel.setBounds (top.removeFromLeft (36));
        gainSlider.setBounds (top.removeFromLeft (90));
        gainValLabel.setBounds (top.removeFromLeft (46));
        top.removeFromLeft (6);

        normalizeBtn.setBounds  (top.removeFromLeft (72)); top.removeFromLeft (4);
        stripBtn.setBounds      (top.removeFromLeft (80)); top.removeFromLeft (4);
        reverseBtn.setBounds    (top.removeFromLeft (56)); top.removeFromLeft (4);
        transientsBtn.setBounds (top.removeFromLeft (68)); top.removeFromLeft (4);
        melodyneBtn.setBounds   (top.removeFromLeft (68)); top.removeFromLeft (4);
        toMidiBtn.setBounds     (top.removeFromLeft (54)); top.removeFromLeft (4);
        stemsBtn.setBounds      (top.removeFromLeft (62));

        zoomSlider.setBounds (top.removeFromRight (juce::jmin (90, top.getWidth())));
        waveBounds = getLocalBounds().withTrimmedTop (36).reduced (10, 6);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg);

        // Top Toolbar Strip
        auto tb = getLocalBounds().removeFromTop (34).toFloat();
        g.setColour (TabLogicTheme::kHeaderBg);
        g.fillRect (tb);
        g.setColour (TabLogicTheme::kWalnutRail);
        g.drawHorizontalLine (33, 0.0f, tb.getWidth());

        auto wb = waveBounds.toFloat();
        TabLogicTheme::fillConsoleCard (g, wb, 8.0f);

        auto* wc = getActiveWaveClip();
        if (wc == nullptr || peaksL.empty())
        {
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.75f));
            g.setFont (TabLogicTheme::uiFont (13.0f, false));
            g.drawText ("Select or double-click an Audio Clip on the Timeline to edit its waveform, fades, transients, Melodyne, or 4-Stem Split.",
                        waveBounds.reduced (20), juce::Justification::centred, true);
            TabLogicTheme::drawConsoleCardFrame (g, wb, 8.0f);
            return;
        }

        const auto inner = wb.reduced (8.0f, 10.0f);
        const float midY = inner.getCentreY();
        const float halfH = inner.getHeight() * 0.44f;
        const float gainLin = juce::Decibels::decibelsToGain (wc->getGainDB());
        const float visW = inner.getWidth() * zoomFactor;

        // Beat Grid & 0dB center line
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.35f));
        g.drawHorizontalLine (static_cast<int> (midY), inner.getX(), inner.getRight());
        for (int b = 1; b < 16; ++b)
        {
            const float gx = inner.getX() + (static_cast<float> (b) / 16.0f) * inner.getWidth();
            g.setColour (TabLogicTheme::kGridSub);
            g.drawVerticalLine (static_cast<int> (gx), inner.getY(), inner.getBottom());
        }

        // Waveform Stereo Fill (L top half in Luminous Cyan, R bottom half in Botanical Emerald/Amber!)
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

        // Detected Transients Overlay
        if (showTransients)
        {
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.62f));
            for (float tf : transientNorms)
            {
                const float tx = inner.getX() + tf * visW;
                g.drawVerticalLine (static_cast<int> (tx), inner.getY() + 4.0f, inner.getBottom() - 4.0f);
            }
        }

        // Interactive Fade-In & Fade-Out Handles!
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

        // Live Playhead inside Audio Editor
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
        if (fadeInHandleRect.expanded (6.0f).contains (e.position))  { dragKind = 1; return; }
        if (fadeOutHandleRect.expanded (6.0f).contains (e.position)) { dragKind = 2; return; }
        dragKind = 0;

        // Click anywhere in waveform to jump playhead straight to that moment!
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

    void mouseDrag (const juce::MouseEvent& e) override
    {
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

    void mouseUp (const juce::MouseEvent&) override { dragKind = 0; }

private:
    void timerCallback() override
    {
        if (edit.getTransport().isPlaying())
            repaint (waveBounds);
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
    int trackIdx = 0;
    te::WaveAudioClip* explicitClip = nullptr;
    float zoomFactor = 1.0f;
    bool showTransients = true;
    int dragKind = 0;

    juce::Label titleLabel, gainLabel, gainValLabel;
    juce::Slider gainSlider, zoomSlider;
    juce::TextButton normalizeBtn { "Normalize" }, stripBtn { "Strip Silence" }, reverseBtn { "Reverse" };
    juce::TextButton transientsBtn { "Transients" }, melodyneBtn { "Melodyne" }, toMidiBtn { "-> MIDI" }, stemsBtn { "4 Stems" };

    juce::Rectangle<int> waveBounds;
    juce::Rectangle<float> fadeInHandleRect, fadeOutHandleRect;
    std::vector<float> peaksL, peaksR;
    std::vector<float> transientNorms;
};
