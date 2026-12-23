#include "InspectorView.h"
#include "TabLogicLookAndFeel.h"

#include <cmath>

namespace
{
    void drawMiniEqCurve (juce::Graphics& g, juce::Rectangle<float> area, const RevampEqState& eq)
    {
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (area, 5.0f);

        g.setColour (TabLogicTheme::kGridSub);
        g.drawHorizontalLine (static_cast<int> (area.getCentreY()), area.getX() + 3.0f, area.getRight() - 3.0f);

        juce::Path curve;
        constexpr int steps = 48;
        for (int s = 0; s <= steps; ++s)
        {
            const float norm = static_cast<float> (s) / static_cast<float> (steps);
            const double freq = 20.0 * std::pow (1000.0, norm);
            double db = 0.0;

            if (eq.enabled)
            {
                for (int i = 0; i < 7; ++i)
                {
                    const auto& b = eq.bands[static_cast<size_t> (i)];
                    if (! b.enabled) continue;
                    if (b.isFilter)
                    {
                        if (i == 0 && freq < b.frequencyHz) db -= 18.0 * std::log2 (b.frequencyHz / freq);
                        else if (i == 6 && freq > b.frequencyHz) db -= 18.0 * std::log2 (freq / b.frequencyHz);
                    }
                    else
                    {
                        const double dist = std::log2 (freq / b.frequencyHz);
                        db += b.gainDb * std::exp (-dist * dist * 1.6);
                    }
                }
            }

            db = juce::jlimit (-24.0, 24.0, db);
            const float x = area.getX() + 4.0f + norm * (area.getWidth() - 8.0f);
            const float y = area.getCentreY() - static_cast<float> (db / 24.0) * (area.getHeight() * 0.42f);
            if (s == 0) curve.startNewSubPath (x, y);
            else        curve.lineTo (x, y);
        }

        g.setColour (eq.enabled ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream.withAlpha (0.45f));
        g.strokePath (curve, juce::PathStrokeType (1.8f));

        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::uiFont (9.5f, true));
        g.drawText (eq.enabled ? "EQ  (ON)" : "EQ  (Click)", area.toNearestInt().reduced (6, 2),
                    juce::Justification::topLeft);

        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (area.reduced (0.5f), 5.0f, 1.0f);
    }

    juce::String formatDb (double db)
    {
        if (db <= -59.5) return "-inf";
        return (db > 0.05 ? "+" : "") + juce::String (db, 1);
    }

    juce::String formatPan (float pan)
    {
        if (std::abs (pan) < 0.03f) return "PAN  C";
        const int pct = juce::jlimit (1, 100, juce::roundToInt (std::abs (pan) * 100.0f));
        return pan < 0.0f ? ("PAN  L" + juce::String (pct)) : ("PAN  R" + juce::String (pct));
    }
}

InspectorView::InspectorView (te::Edit& editToUse)
    : edit (editToUse)
{
    headerTitle.setFont (TabLogicTheme::uiFont (13.0f, true));
    headerTitle.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
    addAndMakeVisible (headerTitle);

    // Green Logic Pro MIDI FX slot
    midiFxSlot.kind = TabLogicPluginSlots::SlotKind::MidiFx;
    midiFxSlot.onOpenGui = [this] { if (midiFxSlot.onOpenMenu) midiFxSlot.onOpenMenu(); };
    midiFxSlot.onToggleBypass = [this]
    {
        if (auto* t = getSelectedTrack())
            if (auto* fx = TabLogicMidiFx::getTrackMidiFx (*t))
            {
                fx->setEnabled (! fx->isEnabled());
                refreshFromEdit();
                if (onMixChanged) onMixChanged();
            }
    };
    midiFxSlot.onOpenMenu = [this]
    {
        if (auto* t = getSelectedTrack())
        {
            TabLogicMidiFx::showMidiFxMenu (&midiFxSlot, edit, *t, [this]
            {
                refreshFromEdit();
                if (onMixChanged) onMixChanged();
            });
        }
    };
    addAndMakeVisible (midiFxSlot);

    // Purple Instrument slot
    instSlot.kind = TabLogicPluginSlots::SlotKind::Instrument;
    instSlot.onOpenGui = [this]
    {
        if (auto* t = getSelectedTrack())
            if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*t))
            {
                inst->showWindowExplicitly();
                if (inst->windowState != nullptr && inst->windowState->pluginWindow != nullptr)
                    inst->windowState->pluginWindow->toFront (true);
            }
    };
    instSlot.onToggleBypass = [this]
    {
        if (auto* t = getSelectedTrack())
            if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*t))
            {
                inst->setEnabled (! inst->isEnabled());
                refreshFromEdit();
                if (onMixChanged) onMixChanged();
            }
    };
    instSlot.onOpenMenu = [this]
    {
        if (auto* t = getSelectedTrack())
        {
            TabLogicPluginSlots::showPluginSlotMenu (
                &instSlot, edit, *t, TabLogicPluginSlots::SlotKind::Instrument,
                TabLogicPluginSlots::getTrackInstrument (*t),
                [this] (TabLogicPluginSlots::SlotKind k) { if (onOpenPluginBrowser) onOpenPluginBrowser (selectedTrackIdx, k); },
                [this] { refreshFromEdit(); if (onMixChanged) onMixChanged(); });
        }
    };
    addAndMakeVisible (instSlot);

    // 3 Audio FX insert slots
    for (int s = 0; s < 3; ++s)
    {
        auto& slot = fxSlots[static_cast<size_t> (s)];
        slot.kind = TabLogicPluginSlots::SlotKind::AudioFx;
        slot.onOpenGui = [this, s]
        {
            if (auto* t = getSelectedTrack())
            {
                auto fxs = TabLogicPluginSlots::getTrackAudioFx (*t);
                if (s < fxs.size())
                {
                    fxs[s]->showWindowExplicitly();
                    if (fxs[s]->windowState != nullptr && fxs[s]->windowState->pluginWindow != nullptr)
                        fxs[s]->windowState->pluginWindow->toFront (true);
                }
            }
        };
        slot.onToggleBypass = [this, s]
        {
            if (auto* t = getSelectedTrack())
            {
                auto fxs = TabLogicPluginSlots::getTrackAudioFx (*t);
                if (s < fxs.size())
                {
                    fxs[s]->setEnabled (! fxs[s]->isEnabled());
                    refreshFromEdit();
                    if (onMixChanged) onMixChanged();
                }
            }
        };
        slot.onOpenMenu = [this, s, &slot]
        {
            if (auto* t = getSelectedTrack())
            {
                auto fxs = TabLogicPluginSlots::getTrackAudioFx (*t);
                auto* existing = (s < fxs.size()) ? fxs[s] : nullptr;
                TabLogicPluginSlots::showPluginSlotMenu (
                    &slot, edit, *t, TabLogicPluginSlots::SlotKind::AudioFx, existing,
                    [this] (TabLogicPluginSlots::SlotKind k) { if (onOpenPluginBrowser) onOpenPluginBrowser (selectedTrackIdx, k); },
                    [this] { refreshFromEdit(); if (onMixChanged) onMixChanged(); });
            }
        };
        addAndMakeVisible (slot);
    }

    // Clear SENDS section with Logic Pro "+ Send" rows
    sendsSectionLabel.setFont (TabLogicTheme::uiFont (9.0f, true));
    sendsSectionLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (sendsSectionLabel);

    auto wireSendRow = [this] (TabLogicSendSlotRow& row)
    {
        row.onSendChanged = [this] { if (onMixChanged) onMixChanged(); };
        row.onAuxBusCreated = [this] { if (onMixChanged) onMixChanged(); };
        addAndMakeVisible (row);
    };
    wireSendRow (sendRow1);
    wireSendRow (sendRow2);

    auto styleSmallLabel = [] (juce::Label& l)
    {
        l.setJustificationType (juce::Justification::centred);
        l.setFont (TabLogicTheme::uiFont (10.0f, false));
        l.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    };
    styleSmallLabel (trackStripTitle);
    styleSmallLabel (masterStripTitle);
    addAndMakeVisible (trackStripTitle);
    addAndMakeVisible (masterStripTitle);

    panLabel.setJustificationType (juce::Justification::centred);
    panLabel.setFont (TabLogicTheme::lcdFont (9.0f));
    panLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberCenter);
    addAndMakeVisible (panLabel);

    trackPanKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    trackPanKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    trackPanKnob.setRange (-1.0, 1.0, 0.01);
    trackPanKnob.setDoubleClickReturnValue (true, 0.0);
    trackPanKnob.setTooltip ("Stereo Pan (double-click to center)");
    trackPanKnob.onValueChange = [this]
    {
        if (isSyncingControls) return;
        const float pan = static_cast<float> (trackPanKnob.getValue());
        if (auto* t = getSelectedTrack())
            if (auto* vp = t->getVolumePlugin())
                vp->setPan (pan);
        updatePanLabel (pan);
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (trackPanKnob);

    auto setupFader = [] (juce::Slider& f)
    {
        f.setSliderStyle (juce::Slider::LinearVertical);
        f.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        f.setRange (-60.0, 6.0, 0.1);
        f.setSkewFactorFromMidPoint (-12.0);
        f.setDoubleClickReturnValue (true, 0.0);
    };
    setupFader (trackFader);
    trackFader.onValueChange = [this]
    {
        if (isSyncingControls) return;
        if (auto* t = getSelectedTrack())
            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb (static_cast<float> (trackFader.getValue()));
        trackDbLabel.setText (formatDb (trackFader.getValue()), juce::dontSendNotification);
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (trackFader);
    addAndMakeVisible (trackMeter);

    setupFader (masterFader);
    masterFader.onValueChange = [this]
    {
        if (isSyncingControls) return;
        if (auto mp = edit.getMasterVolumePlugin())
            mp->setVolumeDb (static_cast<float> (masterFader.getValue()));
        masterDbLabel.setText (formatDb (masterFader.getValue()), juce::dontSendNotification);
    };
    addAndMakeVisible (masterFader);
    addAndMakeVisible (masterMeter);

    for (auto* l : { &trackDbLabel, &masterDbLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setFont (TabLogicTheme::lcdFont (10.0f));
        l->setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
        addAndMakeVisible (*l);
    }

    muteBtn.setClickingTogglesState (true);
    muteBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.15f));
    muteBtn.onClick = [this] { if (auto* t = getSelectedTrack()) t->setMute (muteBtn.getToggleState()); if (onMixChanged) onMixChanged(); };
    addAndMakeVisible (muteBtn);

    soloBtn.setClickingTogglesState (true);
    soloBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kPurplePlay);
    soloBtn.onClick = [this] { if (auto* t = getSelectedTrack()) t->setSolo (soloBtn.getToggleState()); if (onMixChanged) onMixChanged(); };
    addAndMakeVisible (soloBtn);

    armBtn.setClickingTogglesState (true);
    armBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kRecordRed);
    armBtn.onClick = [this]
    {
        if (auto* t = getSelectedTrack())
            for (auto* input : edit.getAllInputDevices())
                input->setRecordingEnabled (t->itemID, armBtn.getToggleState());
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (armBtn);

    refreshFromEdit();
    startTimerHz (8);
}

InspectorView::~InspectorView()
{
    stopTimer();
    trackMeter.setMeasurer (nullptr);
    masterMeter.setMeasurer (nullptr);
}

void InspectorView::updatePanLabel (float pan)
{
    panLabel.setText (formatPan (pan), juce::dontSendNotification);
}

te::AudioTrack* InspectorView::getSelectedTrack() const
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (tracks.isEmpty()) return nullptr;
    return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
}

void InspectorView::setSelectedTrackIndex (int idx)
{
    selectedTrackIdx = juce::jmax (0, idx);
    refreshFromEdit();
}

void InspectorView::timerCallback()
{
    if (isVisible())
    {
        if (auto* t = getSelectedTrack())
        {
            if (auto* vp = t->getVolumePlugin())
            {
                if (! trackFader.isMouseButtonDown())
                {
                    isSyncingControls = true;
                    trackFader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
                    trackDbLabel.setText (formatDb (vp->getVolumeDb()), juce::dontSendNotification);
                    isSyncingControls = false;
                }
                if (! trackPanKnob.isMouseButtonDown())
                {
                    isSyncingControls = true;
                    trackPanKnob.setValue (vp->getPan(), juce::dontSendNotification);
                    updatePanLabel (vp->getPan());
                    isSyncingControls = false;
                }
            }
            muteBtn.setToggleState (t->isMuted (false), juce::dontSendNotification);
            soloBtn.setToggleState (t->isSolo (false), juce::dontSendNotification);
        }
        repaint (eqThumbBounds);
    }
}

void InspectorView::refreshFromEdit()
{
    isSyncingControls = true;

    auto* t = getSelectedTrack();
    if (t != nullptr)
    {
        headerTitle.setText ("T" + juce::String (selectedTrackIdx + 1) + "  " + t->getName(),
                             juce::dontSendNotification);
        trackStripTitle.setText (t->getName(), juce::dontSendNotification);

        if (auto* mfx = TabLogicMidiFx::getTrackMidiFx (*t))
            midiFxSlot.setSlotState (mfx->getShortLabel(), true, ! mfx->isEnabled());
        else
            midiFxSlot.setSlotState ("+ MIDI FX", false, false);

        if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*t))
            instSlot.setSlotState (inst->getName(), true, ! inst->isEnabled());
        else
            instSlot.setSlotState ("+ Instrument", false, false);

        auto fxs = TabLogicPluginSlots::getTrackAudioFx (*t);
        for (int s = 0; s < 3; ++s)
        {
            auto& slot = fxSlots[static_cast<size_t> (s)];
            if (s < fxs.size())
                slot.setSlotState (fxs[s]->getName(), true, ! fxs[s]->isEnabled());
            else
                slot.setSlotState ("+ Audio FX " + juce::String (s + 1), false, false);
        }

        sendRow1.bind (t, 0);
        sendRow2.bind (t, 1);

        if (auto* vp = t->getVolumePlugin())
        {
            trackPanKnob.setValue (vp->getPan(), juce::dontSendNotification);
            updatePanLabel (vp->getPan());
            trackFader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
            trackDbLabel.setText (formatDb (vp->getVolumeDb()), juce::dontSendNotification);
        }
        muteBtn.setToggleState (t->isMuted (false), juce::dontSendNotification);
        soloBtn.setToggleState (t->isSolo (false), juce::dontSendNotification);

        if (auto* lm = t->getLevelMeterPlugin())
            trackMeter.setMeasurer (&lm->measurer);
        else
            trackMeter.setMeasurer (nullptr);
    }

    if (auto mp = edit.getMasterVolumePlugin())
    {
        masterFader.setValue (mp->getVolumeDb(), juce::dontSendNotification);
        masterDbLabel.setText (formatDb (mp->getVolumeDb()), juce::dontSendNotification);
    }

    isSyncingControls = false;
    repaint();
}

void InspectorView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (TabLogicTheme::kPanelBg);
    g.fillRoundedRectangle (b, 8.0f);

    g.setColour (TabLogicTheme::trackColour (selectedTrackIdx));
    g.fillRoundedRectangle (b.removeFromTop (4.0f), 2.0f);

    if (! eqThumbBounds.isEmpty())
    {
        auto* t = getSelectedTrack();
        const auto eq = t != nullptr ? RevampEqState::loadFromTrack (*t) : RevampEqState::makeDefault();
        drawMiniEqCurve (g, eqThumbBounds.toFloat(), eq);
    }

    const int divX = getWidth() / 2 + 12;
    g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.6f));
    g.drawVerticalLine (divX, static_cast<float> (trackStripTitle.getY()), static_cast<float> (getHeight() - 10));

    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 8.0f, 1.0f);
}

void InspectorView::resized()
{
    auto a = getLocalBounds().reduced (10);
    a.removeFromTop (4);

    headerTitle.setBounds (a.removeFromTop (20));

    a.removeFromTop (5);
    eqThumbBounds = a.removeFromTop (40);

    a.removeFromTop (5);
    midiFxSlot.setBounds (a.removeFromTop (19));
    a.removeFromTop (3);
    instSlot.setBounds (a.removeFromTop (21));
    for (int s = 0; s < 3; ++s)
    {
        a.removeFromTop (3);
        fxSlots[static_cast<size_t> (s)].setBounds (a.removeFromTop (19));
    }

    a.removeFromTop (6);
    sendsSectionLabel.setBounds (a.removeFromTop (12));
    a.removeFromTop (2);
    sendRow1.setBounds (a.removeFromTop (22));
    a.removeFromTop (3);
    sendRow2.setBounds (a.removeFromTop (22));

    a.removeFromTop (6);

    auto leftStrip = a.removeFromLeft (a.getWidth() / 2 + 6);
    a.removeFromLeft (8);
    auto rightStrip = a;

    trackStripTitle.setBounds (leftStrip.removeFromTop (15));
    panLabel.setBounds (leftStrip.removeFromTop (12));
    trackPanKnob.setBounds (leftStrip.removeFromTop (30).reduced (24, 0));
    auto msrRow = leftStrip.removeFromBottom (22);
    const int bw = (msrRow.getWidth() - 6) / 3;
    muteBtn.setBounds (msrRow.removeFromLeft (bw));
    msrRow.removeFromLeft (3);
    soloBtn.setBounds (msrRow.removeFromLeft (bw));
    msrRow.removeFromLeft (3);
    armBtn.setBounds (msrRow);
    leftStrip.removeFromBottom (3);
    trackDbLabel.setBounds (leftStrip.removeFromBottom (14));
    leftStrip.removeFromBottom (2);
    trackMeter.setBounds (leftStrip.removeFromRight (16).reduced (1, 4));
    trackFader.setBounds (leftStrip);

    masterStripTitle.setBounds (rightStrip.removeFromTop (15));
    rightStrip.removeFromTop (42);
    rightStrip.removeFromBottom (25);
    masterDbLabel.setBounds (rightStrip.removeFromBottom (14));
    rightStrip.removeFromBottom (2);
    masterMeter.setBounds (rightStrip.removeFromRight (16).reduced (1, 4));
    masterFader.setBounds (rightStrip);
}

void InspectorView::mouseDown (const juce::MouseEvent& e)
{
    if (eqThumbBounds.contains (e.getPosition()))
        if (onOpenEqForTrack)
            onOpenEqForTrack (selectedTrackIdx);
}
