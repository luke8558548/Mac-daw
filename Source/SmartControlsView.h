#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "EqWindow.h"
#include "TrackSends.h"

#include <array>
#include <functional>

namespace te = tracktion;

/**
 * Logic Pro–style Smart Controls Console ('B' shortcut):
 *  - 8 rotary macro knobs bound to either:
 *      (a) Any loaded VST3/AU Instrument or Audio FX on the selected track (first 8 automatable DSP params), OR
 *      (b) The track's Channel Strip (Volume, Pan, Bus 1 Reverb, Bus 2 Delay, + 4-band Revamp EQ tone knobs).
 *  - Live bidirectional sync (reads plugin/strip changes at 10 Hz without fighting user drag).
 */
class SmartControlsView : public juce::Component,
                          private juce::Timer
{
public:
    explicit SmartControlsView (te::Edit& editToUse)
        : edit (editToUse)
    {
        titleLabel.setText ("SMART CONTROLS", juce::dontSendNotification);
        titleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
        titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        addAndMakeVisible (titleLabel);

        targetSelector.onChange = [this]
        {
            selectedTargetIndex = juce::jmax (0, targetSelector.getSelectedId() - 1);
            rebindKnobs();
        };
        addAndMakeVisible (targetSelector);

        openGuiBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
        openGuiBtn.onClick = [this]
        {
            if (activePlugin != nullptr)
            {
                activePlugin->showWindowExplicitly();
                if (activePlugin->windowState != nullptr && activePlugin->windowState->pluginWindow != nullptr)
                    activePlugin->windowState->pluginWindow->toFront (true);
            }
        };
        addAndMakeVisible (openGuiBtn);

        for (int i = 0; i < 8; ++i)
        {
            auto& cell = cells[static_cast<size_t> (i)];
            cell.knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            cell.knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            cell.knob.setRange (0.0, 1.0, 0.001);
            cell.knob.onValueChange = [this, i] { handleKnobChanged (i); };
            addAndMakeVisible (cell.knob);

            cell.nameLabel.setJustificationType (juce::Justification::centred);
            cell.nameLabel.setFont (TabLogicTheme::uiFont (10.5f, true));
            cell.nameLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
            addAndMakeVisible (cell.nameLabel);

            cell.valueLabel.setJustificationType (juce::Justification::centred);
            cell.valueLabel.setFont (TabLogicTheme::lcdFont (9.5f));
            cell.valueLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
            addAndMakeVisible (cell.valueLabel);
        }

        setTrackIndex (0);
        startTimerHz (60);
    }

    ~SmartControlsView() override
    {
        stopTimer();
    }

    void setTrackIndex (int idx)
    {
        selectedTrackIdx = juce::jmax (0, idx);
        refreshTargets();
    }

    void refreshTargets()
    {
        targetSelector.clear (juce::dontSendNotification);
        trackPlugins.clear();

        auto* track = getSelectedTrack();
        if (track == nullptr)
        {
            boundCount = 0;
            activePlugin = nullptr;
            return;
        }

        int id = 1;
        for (auto* p : track->pluginList)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            {
                trackPlugins.add (ext);
                const juce::String kind = ext->desc.isInstrument ? "[Inst] " : "[FX] ";
                targetSelector.addItem (kind + ext->getName(), id++);
            }
        }
        // Always include built-in Channel Strip macros
        targetSelector.addItem ("Channel Strip (Mix + Tone)", id++);

        // Default to first plugin if present, else Channel Strip
        if (selectedTargetIndex >= targetSelector.getNumItems())
            selectedTargetIndex = 0;
        targetSelector.setSelectedId (selectedTargetIndex + 1, juce::dontSendNotification);
        rebindKnobs();
    }

    int getBoundControlCount() const noexcept { return boundCount; }
    juce::String getActiveTargetName() const  { return targetSelector.getText(); }

    void setKnobNormalised (int idx, double norm)
    {
        if (idx < 0 || idx >= 8) return;
        cells[static_cast<size_t> (idx)].knob.setValue (juce::jlimit (0.0, 1.0, norm), juce::sendNotificationSync);
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (TabLogicTheme::kForestBg);
        g.fillRoundedRectangle (b, 8.0f);

        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRect (0.0f, 0.0f, b.getWidth(), 36.0f);
        TabLogicTheme::drawTapeThread (g, 0.0f, 34.0f, b.getWidth());

        // Hardware Console Faceplate Deck (Logic Pro Smart Controls inspired brushed-metal dual modules!)
        auto deck = b.withTrimmedTop (42.0f).reduced (10.0f, 8.0f);
        juce::ColourGradient deckGrad (TabLogicTheme::kPanelBg.darker (0.14f), deck.getX(), deck.getY(),
                                       TabLogicTheme::kPanelDark.darker (0.18f), deck.getX(), deck.getBottom(), false);
        g.setGradientFill (deckGrad);
        g.fillRoundedRectangle (deck, 8.0f);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (deck, 8.0f, 1.0f);

        // Two tactile grouped console bays: Left (Mix & Space / Macro 1-4) & Right (4-Band Tone / Macro 5-8)
        auto inner = deck.reduced (10.0f, 8.0f);
        const float halfW = (inner.getWidth() - 10.0f) * 0.5f;
        auto leftBay  = inner.withWidth (halfW);
        auto rightBay = inner.withTrimmedLeft (halfW + 10.0f);

        auto drawModuleBay = [&g] (juce::Rectangle<float> r, const juce::String& hdr, juce::Colour accent)
        {
            g.setColour (juce::Colour (0xff121815));
            g.fillRoundedRectangle (r, 6.5f);
            g.setColour (accent.withAlpha (0.42f));
            g.fillRoundedRectangle (r.withHeight (3.0f), 1.5f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.68f));
            g.drawRoundedRectangle (r.reduced (0.5f), 6.5f, 0.9f);

            g.setColour (accent.withAlpha (0.90f));
            g.setFont (TabLogicTheme::uiFont (8.8f, true));
            g.drawText (hdr, r.reduced (10.0f, 6.0f).withHeight (13.0f).toNearestInt(), juce::Justification::centredLeft);
        };

        const bool isStripMode = (activePlugin == nullptr);
        drawModuleBay (leftBay,  isStripMode ? "MIX & SPACE" : "MACROS 1 - 4", TabLogicTheme::kAmberTape);
        drawModuleBay (rightBay, isStripMode ? "4-BAND CONSOLE EQ" : "MACROS 5 - 8", juce::Colour (0xff5cd4f2));

        // Live Inline Mini EQ Curve preview right inside the 4-Band Console EQ bay header!
        if (isStripMode && rightBay.getWidth() > 220.0f)
        {
            auto eqPreview = juce::Rectangle<float> (rightBay.getRight() - 126.0f, rightBay.getY() + 6.0f, 116.0f, 16.0f);
            g.setColour (juce::Colour (0xff0b100e));
            g.fillRoundedRectangle (eqPreview, 3.0f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.45f));
            g.drawRoundedRectangle (eqPreview, 3.0f, 0.7f);
            const float midY = eqPreview.getCentreY();
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.20f));
            g.drawHorizontalLine (static_cast<int> (midY), eqPreview.getX() + 2.0f, eqPreview.getRight() - 2.0f);

            const float g0 = (static_cast<float> (cells[4].knob.getValue()) - 0.5f) * 2.0f;
            const float g1 = (static_cast<float> (cells[5].knob.getValue()) - 0.5f) * 2.0f;
            const float g2 = (static_cast<float> (cells[6].knob.getValue()) - 0.5f) * 2.0f;
            const float g3 = (static_cast<float> (cells[7].knob.getValue()) - 0.5f) * 2.0f;
            juce::Path curve;
            for (int px = 0; px <= 24; ++px)
            {
                const float u = static_cast<float> (px) / 24.0f;
                const float w0 = std::exp (-std::pow ((u - 0.12f) / 0.22f, 2.0f));
                const float w1 = std::exp (-std::pow ((u - 0.38f) / 0.20f, 2.0f));
                const float w2 = std::exp (-std::pow ((u - 0.65f) / 0.20f, 2.0f));
                const float w3 = std::exp (-std::pow ((u - 0.90f) / 0.22f, 2.0f));
                const float sum = juce::jlimit (-1.0f, 1.0f, g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3);
                const float cx = eqPreview.getX() + 3.0f + u * (eqPreview.getWidth() - 6.0f);
                const float cy = midY - sum * 5.5f;
                if (px == 0) curve.startNewSubPath (cx, cy);
                else         curve.lineTo (cx, cy);
            }
            g.setColour (juce::Colour (0xff5cd4f2));
            g.strokePath (curve, juce::PathStrokeType (1.35f));
        }

        // Calibrated hardware dial ticks + 60fps glowing activity halos around each knob!
        for (int i = 0; i < 8; ++i)
        {
            auto kb = cells[static_cast<size_t> (i)].knob.getBounds().toFloat();
            if (kb.isEmpty()) continue;
            const float cx = kb.getCentreX(), cy = kb.getCentreY();
            const float rOuter = kb.getWidth() * 0.5f + 5.0f;
            const float rInner = kb.getWidth() * 0.5f + 1.5f;
            for (int t = 0; t <= 10; ++t)
            {
                const float ang = juce::MathConstants<float>::pi * (0.75f + 1.50f * (static_cast<float> (t) / 10.0f));
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (t == 5 ? 0.55f : 0.24f));
                g.drawLine (cx + std::cos (ang) * rInner, cy + std::sin (ang) * rInner,
                            cx + std::cos (ang) * rOuter, cy + std::sin (ang) * rOuter,
                            t == 5 ? 1.4f : 0.9f);
            }

            const float glow = cells[static_cast<size_t> (i)].activityGlow;
            if (glow > 0.02f)
            {
                auto halo = kb.expanded (4.0f);
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.28f * glow));
                g.fillEllipse (halo);
                g.setColour (TabLogicTheme::kLcdText.withAlpha (0.60f * glow));
                g.drawEllipse (halo, 1.4f);
            }
        }
    }

    void resized() override
    {
        auto a = getLocalBounds();
        auto bar = a.removeFromTop (36).reduced (10, 6);
        titleLabel.setBounds (bar.removeFromLeft (124));
        targetSelector.setBounds (bar.removeFromLeft (260));
        bar.removeFromLeft (8);
        openGuiBtn.setVisible (activePlugin != nullptr);
        if (activePlugin != nullptr)
            openGuiBtn.setBounds (bar.removeFromLeft (112));

        auto inner = a.reduced (20, 16);
        const int halfW = (inner.getWidth() - 10) / 2;
        auto leftBay  = inner.removeFromLeft (halfW).reduced (8, 8).withTrimmedTop (18);
        inner.removeFromLeft (10);
        auto rightBay = inner.reduced (8, 8).withTrimmedTop (18);

        auto layoutBay = [this] (juce::Rectangle<int> bay, int startIdx)
        {
            const int cw = juce::jmax (56, bay.getWidth() / 4);
            for (int k = 0; k < 4; ++k)
            {
                auto cellArea = bay.removeFromLeft (cw).reduced (6, 2);
                auto& cell = cells[static_cast<size_t> (startIdx + k)];
                cell.nameLabel.setBounds (cellArea.removeFromTop (18));
                cell.valueLabel.setBounds (cellArea.removeFromBottom (18));
                const int knobSize = juce::jmin (cellArea.getWidth() - 8, cellArea.getHeight() - 8, 78);
                cell.knob.setBounds (cellArea.withSizeKeepingCentre (knobSize, knobSize));
            }
        };
        layoutBay (leftBay, 0);
        layoutBay (rightBay, 4);
    }

    std::function<void ()> onMixChanged;

private:
    struct ControlCell
    {
        juce::Slider knob;
        juce::Label nameLabel;
        juce::Label valueLabel;
        te::AutomatableParameter::Ptr boundParam;
        float activityGlow = 0.0f;
    };

    te::AudioTrack* getSelectedTrack() const
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return nullptr;
        return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
    }

    void rebindKnobs()
    {
        isSyncing = true;
        boundCount = 0;
        activePlugin = nullptr;

        for (auto& c : cells)
            c.boundParam = nullptr;

        if (selectedTargetIndex >= 0 && selectedTargetIndex < trackPlugins.size())
        {
            activePlugin = trackPlugins[selectedTargetIndex];
            auto allParams = activePlugin->getAutomatableParameters();

            // Prefer plugin's own DSP parameters (after Tracktion's built-in Dry/Wet if > 2 params)
            int startIdx = (allParams.size() > 2) ? 2 : 0;
            for (int i = 0; i < 8; ++i)
            {
                auto& cell = cells[static_cast<size_t> (i)];
                const int pIdx = startIdx + i;
                if (pIdx < allParams.size())
                {
                    auto param = allParams[pIdx];
                    cell.boundParam = param;
                    cell.knob.setEnabled (true);
                    cell.knob.setValue (param->getCurrentNormalisedValue(), juce::dontSendNotification);
                    cell.nameLabel.setText (param->getParameterName(), juce::dontSendNotification);
                    cell.valueLabel.setText (param->getCurrentValueAsString(), juce::dontSendNotification);
                    ++boundCount;
                }
                else
                {
                    cell.knob.setEnabled (false);
                    cell.knob.setValue (0.0, juce::dontSendNotification);
                    cell.nameLabel.setText ("--", juce::dontSendNotification);
                    cell.valueLabel.setText ("", juce::dontSendNotification);
                }
            }
        }
        else
        {
            // Built-in Channel Strip 8-knob console macro mode
            static const char* kStripNames[8] = {
                "Volume", "Pan", "Bus 1 Rev", "Bus 2 Dly",
                "Low Shelf", "Low Mid", "High Mid", "High Shelf"
            };
            boundCount = 8;
            for (int i = 0; i < 8; ++i)
            {
                auto& cell = cells[static_cast<size_t> (i)];
                cell.knob.setEnabled (true);
                cell.nameLabel.setText (kStripNames[i], juce::dontSendNotification);
            }
            syncChannelStripFromTrack();
        }

        isSyncing = false;
        resized();
        repaint();
    }

    void syncChannelStripFromTrack()
    {
        auto* t = getSelectedTrack();
        if (t == nullptr) return;

        auto setCell = [this] (int idx, double norm, const juce::String& txt)
        {
            auto& c = cells[static_cast<size_t> (idx)];
            if (! c.knob.isMouseButtonDown())
                c.knob.setValue (juce::jlimit (0.0, 1.0, norm), juce::dontSendNotification);
            c.valueLabel.setText (txt, juce::dontSendNotification);
        };

        if (auto* vp = t->getVolumePlugin())
        {
            const float rawDb = vp->getVolumeDb();
            const float db = (std::abs (rawDb) < 0.05f) ? 0.0f : rawDb;
            setCell (0, (db + 60.0) / 66.0, db <= -59.5f ? "-inf" : (db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB");
            const float pan = vp->getPan();
            setCell (1, (pan + 1.0) * 0.5, std::abs (pan) < 0.03f ? "C"
                                           : (pan < 0 ? "L" + juce::String (juce::roundToInt (-pan * 100))
                                                      : "R" + juce::String (juce::roundToInt (pan * 100))));
        }

        const auto sends = TrackSendsState::loadFromTrack (*t);
        setCell (2, (sends.slots[0].gainDb + 60.0) / 66.0,
                 sends.slots[0].gainDb <= -59.5 ? "Off" : juce::String (sends.slots[0].gainDb, 1) + " dB");
        setCell (3, (sends.slots[1].gainDb + 60.0) / 66.0,
                 sends.slots[1].gainDb <= -59.5 ? "Off" : juce::String (sends.slots[1].gainDb, 1) + " dB");

        const auto eq = RevampEqState::loadFromTrack (*t);
        const int eqBands[4] = { 1, 2, 4, 5 }; // LowShelf, LowBell, HighBell, HighShelf
        for (int k = 0; k < 4; ++k)
        {
            const double gDb = eq.bands[static_cast<size_t> (eqBands[k])].gainDb;
            setCell (4 + k, (gDb + 18.0) / 36.0, (gDb > 0.05 ? "+" : "") + juce::String (gDb, 1) + " dB");
        }
    }

    void handleKnobChanged (int idx)
    {
        if (isSyncing) return;
        auto& cell = cells[static_cast<size_t> (idx)];
        cell.activityGlow = 1.0f;
        const float norm = static_cast<float> (cell.knob.getValue());

        if (cell.boundParam != nullptr)
        {
            cell.boundParam->setNormalisedParameter (norm, juce::sendNotificationSync);
            cell.valueLabel.setText (cell.boundParam->getCurrentValueAsString(), juce::dontSendNotification);
            return;
        }

        auto* t = getSelectedTrack();
        if (t == nullptr) return;

        if (idx == 0)
        {
            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb (-60.0f + norm * 66.0f);
        }
        else if (idx == 1)
        {
            if (auto* vp = t->getVolumePlugin())
                vp->setPan (norm * 2.0f - 1.0f);
        }
        else if (idx == 2 || idx == 3)
        {
            auto sends = TrackSendsState::loadFromTrack (*t);
            const int slot = idx - 2;
            const double db = -60.0 + static_cast<double> (norm) * 66.0;
            sends.slots[static_cast<size_t> (slot)].gainDb = db;
            sends.slots[static_cast<size_t> (slot)].enabled = (db > -59.5);
            TrackSendsState::saveToTrack (*t, sends);
        }
        else if (idx >= 4 && idx < 8)
        {
            auto eq = RevampEqState::loadFromTrack (*t);
            const int eqBands[4] = { 1, 2, 4, 5 };
            const int bIdx = eqBands[idx - 4];
            eq.enabled = true;
            eq.bands[static_cast<size_t> (bIdx)].enabled = true;
            eq.bands[static_cast<size_t> (bIdx)].gainDb = -18.0 + static_cast<double> (norm) * 36.0;
            RevampEqState::saveToTrack (*t, eq);
        }

        syncChannelStripFromTrack();
        if (onMixChanged) onMixChanged();
    }

    void timerCallback() override
    {
        if (! isVisible()) return;

        bool glowActive = false;
        for (auto& c : cells)
        {
            if (c.activityGlow > 0.01f)
            {
                c.activityGlow *= 0.86f;
                if (c.activityGlow < 0.01f) c.activityGlow = 0.0f;
                glowActive = true;
            }
        }
        if (glowActive) repaint();

        if ((++syncDiv % 6) != 0) return; // Sync Tracktion params at 10 Hz

        isSyncing = true;
        if (activePlugin != nullptr)
        {
            for (auto& c : cells)
            {
                if (c.boundParam != nullptr && ! c.knob.isMouseButtonDown())
                {
                    const float nextV = c.boundParam->getCurrentNormalisedValue();
                    if (std::abs (nextV - static_cast<float> (c.knob.getValue())) > 0.004f)
                        c.activityGlow = juce::jmax (c.activityGlow, 0.75f);
                    c.knob.setValue (nextV, juce::dontSendNotification);
                    c.valueLabel.setText (c.boundParam->getCurrentValueAsString(), juce::dontSendNotification);
                }
            }
        }
        else
        {
            syncChannelStripFromTrack();
        }
        isSyncing = false;
    }

    int syncDiv = 0;

    te::Edit& edit;
    int selectedTrackIdx = 0;
    int selectedTargetIndex = 0;
    int boundCount = 0;
    bool isSyncing = false;

    juce::Array<te::ExternalPlugin*> trackPlugins;
    te::ExternalPlugin* activePlugin = nullptr;

    juce::Label titleLabel;
    juce::ComboBox targetSelector;
    juce::TextButton openGuiBtn { "Open GUI" };
    std::array<ControlCell, 8> cells;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SmartControlsView)
};
