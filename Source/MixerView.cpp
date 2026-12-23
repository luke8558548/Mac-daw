#include "MixerView.h"
#include "TabLogicLookAndFeel.h"

#include <cmath>

namespace
{
    juce::String mixerFormatDb (double db)
    {
        if (db <= -59.5) return "-inf";
        return (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB";
    }

    juce::String mixerFormatPan (float pan)
    {
        if (std::abs (pan) < 0.03f) return "PAN  C";
        const int pct = juce::jlimit (1, 100, juce::roundToInt (std::abs (pan) * 100.0f));
        return pan < 0.0f ? ("PAN  L" + juce::String (pct)) : ("PAN  R" + juce::String (pct));
    }

    void drawStripEqThumb (juce::Graphics& g, juce::Rectangle<float> area, const RevampEqState& eq)
    {
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (area, 4.0f);
        g.setColour (TabLogicTheme::kGridSub);
        g.drawHorizontalLine (static_cast<int> (area.getCentreY()), area.getX() + 2.0f, area.getRight() - 2.0f);

        juce::Path curve;
        constexpr int steps = 32;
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
            const float x = area.getX() + 3.0f + norm * (area.getWidth() - 6.0f);
            const float y = area.getCentreY() - static_cast<float> (db / 24.0) * (area.getHeight() * 0.42f);
            if (s == 0) curve.startNewSubPath (x, y);
            else        curve.lineTo (x, y);
        }

        g.setColour (eq.enabled ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream.withAlpha (0.4f));
        g.strokePath (curve, juce::PathStrokeType (1.5f));
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);
    }
}

MixerView::Strip::Strip (te::Edit& e, te::AudioTrack& t, int index)
    : edit (e),
      track (&t),
      trackIndex (index),
      isAuxBus (TrackSendsState::isAuxBusTrack (t)),
      auxBusIdx (TrackSendsState::getAuxBusIndex (t)),
      accent (isAuxBus ? TrackSendsState::busColour (auxBusIdx) : TabLogicTheme::trackColour (index))
{
    nameLabel.setText (isAuxBus ? ("AUX " + juce::String (auxBusIdx + 1) + " • " + t.getName())
                                : t.getName(),
                       juce::dontSendNotification);
    nameLabel.setJustificationType (juce::Justification::centred);
    nameLabel.setFont (TabLogicTheme::uiFont (11.0f, true));
    nameLabel.setColour (juce::Label::textColourId, isAuxBus ? accent : TabLogicTheme::kCreamText);
    nameLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (nameLabel);

    auxInputBadge.setText ("In: Bus " + juce::String (auxBusIdx + 1), juce::dontSendNotification);
    auxInputBadge.setJustificationType (juce::Justification::centred);
    auxInputBadge.setFont (TabLogicTheme::lcdFont (9.0f));
    auxInputBadge.setColour (juce::Label::textColourId, accent.brighter (0.25f));
    auxInputBadge.setColour (juce::Label::backgroundColourId, TabLogicTheme::kPanelDark);
    auxInputBadge.setVisible (isAuxBus);
    addAndMakeVisible (auxInputBadge);

    // Green MIDI FX slot (musical tracks only)
    midiFxSlot.kind = TabLogicPluginSlots::SlotKind::MidiFx;
    midiFxSlot.onOpenGui = [this] { if (midiFxSlot.onOpenMenu) midiFxSlot.onOpenMenu(); };
    midiFxSlot.onToggleBypass = [this]
    {
        if (auto* fx = TabLogicMidiFx::getTrackMidiFx (*track))
        {
            fx->setEnabled (! fx->isEnabled());
            refreshPluginSlots();
            if (onChange) onChange();
        }
    };
    midiFxSlot.onOpenMenu = [this]
    {
        if (! isAuxBus && onSelect) onSelect (trackIndex);
        TabLogicMidiFx::showMidiFxMenu (&midiFxSlot, edit, *track, [this]
        {
            refreshPluginSlots();
            if (onChange) onChange();
        });
    };
    addAndMakeVisible (midiFxSlot);

    // Purple Instrument slot (musical tracks only)
    instSlot.kind = TabLogicPluginSlots::SlotKind::Instrument;
    instSlot.onOpenGui = [this]
    {
        if (! isAuxBus && onSelect) onSelect (trackIndex);
        if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*track))
        {
            inst->showWindowExplicitly();
            if (inst->windowState != nullptr && inst->windowState->pluginWindow != nullptr)
                inst->windowState->pluginWindow->toFront (true);
        }
    };
    instSlot.onToggleBypass = [this]
    {
        if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*track))
        {
            inst->setEnabled (! inst->isEnabled());
            refreshPluginSlots();
            if (onChange) onChange();
        }
    };
    instSlot.onOpenMenu = [this]
    {
        if (! isAuxBus && onSelect) onSelect (trackIndex);
        TabLogicPluginSlots::showPluginSlotMenu (
            &instSlot, edit, *track, TabLogicPluginSlots::SlotKind::Instrument,
            TabLogicPluginSlots::getTrackInstrument (*track),
            [this] (TabLogicPluginSlots::SlotKind k) { if (onBrowsePlugins) onBrowsePlugins (trackIndex, k); },
            [this] { refreshPluginSlots(); if (onChange) onChange(); });
    };
    addAndMakeVisible (instSlot);

    // 3 Audio FX insert slots (works on BOTH musical tracks AND Aux Return strips!)
    for (int s = 0; s < 3; ++s)
    {
        auto& slot = fxSlots[static_cast<size_t> (s)];
        slot.kind = TabLogicPluginSlots::SlotKind::AudioFx;
        slot.onOpenGui = [this, s]
        {
            if (! isAuxBus && onSelect) onSelect (trackIndex);
            auto fxs = TabLogicPluginSlots::getTrackAudioFx (*track);
            if (s < fxs.size())
            {
                fxs[s]->showWindowExplicitly();
                if (fxs[s]->windowState != nullptr && fxs[s]->windowState->pluginWindow != nullptr)
                    fxs[s]->windowState->pluginWindow->toFront (true);
            }
        };
        slot.onToggleBypass = [this, s]
        {
            auto fxs = TabLogicPluginSlots::getTrackAudioFx (*track);
            if (s < fxs.size())
            {
                fxs[s]->setEnabled (! fxs[s]->isEnabled());
                refreshPluginSlots();
                if (onChange) onChange();
            }
        };
        slot.onOpenMenu = [this, s, &slot]
        {
            if (! isAuxBus && onSelect) onSelect (trackIndex);
            auto fxs = TabLogicPluginSlots::getTrackAudioFx (*track);
            auto* existing = (s < fxs.size()) ? fxs[s] : nullptr;
            TabLogicPluginSlots::showPluginSlotMenu (
                &slot, edit, *track, TabLogicPluginSlots::SlotKind::AudioFx, existing,
                [this] (TabLogicPluginSlots::SlotKind k) { if (onBrowsePlugins) onBrowsePlugins (trackIndex, k); },
                [this] { refreshPluginSlots(); if (onChange) onChange(); });
        };
        addAndMakeVisible (slot);
    }

    // Clear Logic Pro SENDS rows (musical tracks only)
    sendsHeader.setFont (TabLogicTheme::uiFont (8.5f, true));
    sendsHeader.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream.withAlpha (0.8f));
    addAndMakeVisible (sendsHeader);

    auto wireSend = [this] (TabLogicSendSlotRow& row, int slotIdx)
    {
        row.bind (track, slotIdx);
        row.onSendChanged = [this] { if (onChange) onChange(); };
        row.onAuxBusCreated = [this]
        {
            if (onChange) onChange();
            if (onRequestRebuild)
                juce::MessageManager::callAsync ([cb = onRequestRebuild] { if (cb) cb(); });
        };
        addAndMakeVisible (row);
    };
    wireSend (sendRow1, 0);
    wireSend (sendRow2, 1);

    // Explicitly labeled PAN knob!
    panLabel.setJustificationType (juce::Justification::centred);
    panLabel.setFont (TabLogicTheme::lcdFont (8.8f));
    panLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberCenter);
    addAndMakeVisible (panLabel);

    panKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    panKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    panKnob.setRange (-1.0, 1.0, 0.01);
    panKnob.setDoubleClickReturnValue (true, 0.0);
    panKnob.setTooltip ("Stereo Pan (double-click to center)");
    if (auto* vp = t.getVolumePlugin())
    {
        panKnob.setValue (vp->getPan(), juce::dontSendNotification);
        updatePanLabel (vp->getPan());
    }
    panKnob.onValueChange = [this]
    {
        const float p = static_cast<float> (panKnob.getValue());
        if (auto* vp = track->getVolumePlugin())
            vp->setPan (p);
        updatePanLabel (p);
        if (onChange) onChange();
    };
    addAndMakeVisible (panKnob);

    fader.setSliderStyle (juce::Slider::LinearVertical);
    fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    fader.setRange (-60.0, 6.0, 0.1);
    fader.setSkewFactorFromMidPoint (-12.0);
    fader.setDoubleClickReturnValue (true, 0.0);
    if (auto* vp = t.getVolumePlugin())
    {
        fader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
        dbLabel.setText (mixerFormatDb (vp->getVolumeDb()), juce::dontSendNotification);
    }
    fader.onValueChange = [this]
    {
        if (auto* vp = track->getVolumePlugin())
            vp->setVolumeDb (static_cast<float> (fader.getValue()));
        dbLabel.setText (mixerFormatDb (fader.getValue()), juce::dontSendNotification);
        if (onChange) onChange();
    };
    addAndMakeVisible (fader);

    if (auto* lm = t.getLevelMeterPlugin())
        meter.setMeasurer (&lm->measurer);
    addAndMakeVisible (meter);

    dbLabel.setJustificationType (juce::Justification::centred);
    dbLabel.setFont (TabLogicTheme::lcdFont (9.5f));
    dbLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
    addAndMakeVisible (dbLabel);

    muteBtn.setClickingTogglesState (true);
    muteBtn.setToggleState (t.isMuted (false), juce::dontSendNotification);
    muteBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.15f));
    muteBtn.onClick = [this] { track->setMute (muteBtn.getToggleState()); if (onChange) onChange(); };
    addAndMakeVisible (muteBtn);

    soloBtn.setClickingTogglesState (true);
    soloBtn.setToggleState (t.isSolo (false), juce::dontSendNotification);
    soloBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kPurplePlay);
    soloBtn.onClick = [this] { track->setSolo (soloBtn.getToggleState()); if (onChange) onChange(); };
    addAndMakeVisible (soloBtn);

    armBtn.setClickingTogglesState (true);
    armBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kRecordRed);
    armBtn.onClick = [this]
    {
        for (auto* input : track->edit.getAllInputDevices())
            input->setRecordingEnabled (track->itemID, armBtn.getToggleState());
        if (onChange) onChange();
    };
    armBtn.setVisible (! isAuxBus);
    addAndMakeVisible (armBtn);

    refreshPluginSlots();
}

MixerView::Strip::~Strip()
{
    meter.setMeasurer (nullptr);
}

void MixerView::Strip::updatePanLabel (float pan)
{
    panLabel.setText (mixerFormatPan (pan), juce::dontSendNotification);
}

void MixerView::Strip::refreshPluginSlots()
{
    if (track == nullptr) return;

    if (auto* mfx = TabLogicMidiFx::getTrackMidiFx (*track))
        midiFxSlot.setSlotState (mfx->getShortLabel(), true, ! mfx->isEnabled());
    else
        midiFxSlot.setSlotState ("+ MIDI FX", false, false);

    if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*track))
        instSlot.setSlotState (inst->getName(), true, ! inst->isEnabled());
    else
        instSlot.setSlotState ("+ Inst", false, false);

    auto fxs = TabLogicPluginSlots::getTrackAudioFx (*track);
    for (int s = 0; s < 3; ++s)
    {
        auto& slot = fxSlots[static_cast<size_t> (s)];
        if (s < fxs.size())
            slot.setSlotState (fxs[s]->getName(), true, ! fxs[s]->isEnabled());
        else
            slot.setSlotState ("+ FX " + juce::String (s + 1), false, false);
    }

    sendRow1.refreshFromTrack();
    sendRow2.refreshFromTrack();
}

void MixerView::Strip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (isAuxBus ? TabLogicTheme::kPanelDark.brighter (0.02f)
                          : (isSelected ? TabLogicTheme::kHeaderBg.brighter (0.04f) : TabLogicTheme::kPanelBg));
    g.fillRoundedRectangle (b, 7.0f);

    g.setColour (accent);
    g.fillRoundedRectangle (b.removeFromTop (4.0f), 2.0f);

    if (! eqThumbBounds.isEmpty() && track != nullptr)
        drawStripEqThumb (g, eqThumbBounds.toFloat(), RevampEqState::loadFromTrack (*track));

    g.setColour (isSelected ? TabLogicTheme::kAmberTape.withAlpha (0.85f)
                            : (isAuxBus ? accent.withAlpha (0.55f) : TabLogicTheme::kWalnutEdge));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 7.0f, isSelected ? 1.5f : 1.0f);
}

void MixerView::Strip::resized()
{
    auto a = getLocalBounds().reduced (6);
    a.removeFromTop (4);
    nameLabel.setBounds (a.removeFromTop (15));
    a.removeFromTop (3);

    if (isAuxBus)
    {
        auxInputBadge.setVisible (true);
        auxInputBadge.setBounds (a.removeFromTop (16));
        a.removeFromTop (3);
    }
    else
    {
        auxInputBadge.setVisible (false);
    }

    if (getHeight() >= 270)
    {
        eqThumbBounds = a.removeFromTop (22);
        a.removeFromTop (3);
    }
    else
    {
        eqThumbBounds = {};
    }

    const bool showMidiFx = (! isAuxBus && getHeight() >= 315);
    midiFxSlot.setVisible (showMidiFx);
    if (showMidiFx)
    {
        midiFxSlot.setBounds (a.removeFromTop (17));
        a.removeFromTop (2);
    }

    instSlot.setVisible (! isAuxBus);
    if (! isAuxBus)
    {
        instSlot.setBounds (a.removeFromTop (18));
        a.removeFromTop (2);
    }

    const int fxCount = (getHeight() >= 335) ? 3 : ((getHeight() >= 275) ? 2 : 1);
    for (int s = 0; s < 3; ++s)
    {
        auto& slot = fxSlots[static_cast<size_t> (s)];
        slot.setVisible (s < fxCount);
        if (s < fxCount)
        {
            slot.setBounds (a.removeFromTop (17));
            a.removeFromTop (2);
        }
    }

    // Clear labeled SENDS rows on musical strips!
    const bool showSends = (! isAuxBus && getHeight() >= 280);
    const bool showSend2 = (showSends && getHeight() >= 340);
    sendsHeader.setVisible (showSends);
    sendRow1.setVisible (showSends);
    sendRow2.setVisible (showSend2);
    if (showSends)
    {
        a.removeFromTop (2);
        sendsHeader.setBounds (a.removeFromTop (11));
        sendRow1.setBounds (a.removeFromTop (20));
        if (showSend2)
        {
            a.removeFromTop (2);
            sendRow2.setBounds (a.removeFromTop (20));
        }
        a.removeFromTop (3);
    }

    // Explicitly labeled PAN knob!
    panLabel.setBounds (a.removeFromTop (12));
    const int panInset = juce::jmax (12, (a.getWidth() - 32) / 2);
    panKnob.setBounds (a.removeFromTop (26).reduced (panInset, 0));
    a.removeFromTop (2);

    auto btnRow = a.removeFromBottom (21);
    if (isAuxBus)
    {
        const int bw = (btnRow.getWidth() - 4) / 2;
        muteBtn.setBounds (btnRow.removeFromLeft (bw));
        btnRow.removeFromLeft (4);
        soloBtn.setBounds (btnRow);
    }
    else
    {
        const int bw = (btnRow.getWidth() - 6) / 3;
        muteBtn.setBounds (btnRow.removeFromLeft (bw));
        btnRow.removeFromLeft (3);
        soloBtn.setBounds (btnRow.removeFromLeft (bw));
        btnRow.removeFromLeft (3);
        armBtn.setBounds (btnRow);
    }

    a.removeFromBottom (2);
    dbLabel.setBounds (a.removeFromBottom (13));
    a.removeFromBottom (2);

    meter.setBounds (a.removeFromRight (16).reduced (1, 3));
    fader.setBounds (a);
}

void MixerView::Strip::mouseDown (const juce::MouseEvent& e)
{
    if (! isAuxBus && onSelect) onSelect (trackIndex);
    if (! isAuxBus && eqThumbBounds.contains (e.getPosition()) && onOpenEq)
        onOpenEq (trackIndex);
}

//==============================================================================
MixerView::MasterStrip::MasterStrip (te::Edit& e)
    : edit (e)
{
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
    titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
    addAndMakeVisible (titleLabel);

    subLabel.setJustificationType (juce::Justification::centred);
    subLabel.setFont (TabLogicTheme::uiFont (9.5f, false));
    subLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (subLabel);

    addAuxBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent.darker (0.25f));
    addAuxBtn.setTooltip ("Add Reverb / Delay / Chorus / Custom Aux Bus Return");
    addAuxBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.addSectionHeader ("CREATE AUX BUS RETURN");
        m.addItem (1, "Bus 1 — Reverb (Hall)");
        m.addItem (2, "Bus 2 — Delay (Stereo)");
        m.addItem (3, "Bus 3 — Chorus / Mod");
        m.addItem (4, "Bus 4 — Custom Aux FX");
        juce::Component::SafePointer<MasterStrip> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addAuxBtn), [safeThis] (int id)
        {
            if (safeThis == nullptr || id < 1 || id > TrackSendsState::kNumBuses) return;
            TrackSendsState::ensureAuxBusTrack (safeThis->edit, id - 1);
            safeThis->edit.restartPlayback();
            if (safeThis->onAuxAdded) safeThis->onAuxAdded();
        });
    };
    addAndMakeVisible (addAuxBtn);

    fader.setSliderStyle (juce::Slider::LinearVertical);
    fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    fader.setRange (-60.0, 6.0, 0.1);
    fader.setSkewFactorFromMidPoint (-12.0);
    fader.setDoubleClickReturnValue (true, 0.0);
    if (auto mp = edit.getMasterVolumePlugin())
    {
        fader.setValue (mp->getVolumeDb(), juce::dontSendNotification);
        dbLabel.setText (mixerFormatDb (mp->getVolumeDb()), juce::dontSendNotification);
    }
    fader.onValueChange = [this]
    {
        if (auto mp = edit.getMasterVolumePlugin())
            mp->setVolumeDb (static_cast<float> (fader.getValue()));
        dbLabel.setText (mixerFormatDb (fader.getValue()), juce::dontSendNotification);
    };
    addAndMakeVisible (fader);

    if (auto* lm = edit.getMasterPluginList().findFirstPluginOfType<te::LevelMeterPlugin>())
        meter.setMeasurer (&lm->measurer);
    addAndMakeVisible (meter);

    dbLabel.setJustificationType (juce::Justification::centred);
    dbLabel.setFont (TabLogicTheme::lcdFont (9.5f));
    dbLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
    addAndMakeVisible (dbLabel);
}

MixerView::MasterStrip::~MasterStrip()
{
    meter.setMeasurer (nullptr);
}

void MixerView::MasterStrip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (TabLogicTheme::kPanelDark);
    g.fillRoundedRectangle (b, 7.0f);
    g.setColour (TabLogicTheme::kAmberTape);
    g.fillRoundedRectangle (b.removeFromTop (4.0f), 2.0f);
    g.setColour (TabLogicTheme::kAmberEdge.withAlpha (0.7f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 7.0f, 1.2f);
}

void MixerView::MasterStrip::resized()
{
    auto a = getLocalBounds().reduced (6);
    a.removeFromTop (4);
    titleLabel.setBounds (a.removeFromTop (16));
    subLabel.setBounds (a.removeFromTop (13));
    a.removeFromTop (4);
    addAuxBtn.setBounds (a.removeFromTop (22));
    a.removeFromTop (6);
    a.removeFromBottom (22);
    dbLabel.setBounds (a.removeFromBottom (14));
    a.removeFromBottom (2);
    meter.setBounds (a.removeFromRight (18).reduced (1, 4));
    fader.setBounds (a);
}

//==============================================================================
MixerView::MixerView (te::Edit& editToUse)
    : edit (editToUse)
{
    viewport.setViewedComponent (&stripContainer, false);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);

    auxDivider = std::make_unique<AuxDivider>();
    stripContainer.addChildComponent (*auxDivider);

    masterStrip = std::make_unique<MasterStrip> (edit);
    masterStrip->onAuxAdded = [this] { rebuildStrips(); if (onMixChanged) onMixChanged(); };
    addAndMakeVisible (*masterStrip);

    rebuildStrips();
}

MixerView::~MixerView()
{
    strips.clear();
    auxDivider.reset();
    masterStrip.reset();
}

void MixerView::setSelectedTrackIndex (int idx)
{
    selectedTrackIdx = juce::jmax (0, idx);
    for (auto* s : strips)
    {
        s->isSelected = (! s->isAuxBus && s->trackIndex == selectedTrackIdx);
        s->repaint();
    }
}

void MixerView::setStripWidth (int px)
{
    stripWidthPx = juce::jlimit (98, 176, px);
    resized();
}

void MixerView::mouseMagnify (const juce::MouseEvent&, float scaleFactor)
{
    setStripWidth (juce::roundToInt (static_cast<float> (stripWidthPx) * scaleFactor));
}

void MixerView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (e.mods.isCommandDown() || e.mods.isAltDown())
    {
        const float delta = (std::abs (wheel.deltaY) > std::abs (wheel.deltaX)) ? wheel.deltaY : wheel.deltaX;
        setStripWidth (juce::roundToInt (static_cast<float> (stripWidthPx) * (1.0f + delta * 0.6f)));
        return;
    }

    // Natural two-finger trackpad horizontal scroll across channel strips!
    const float hDelta = (std::abs (wheel.deltaX) > 0.001f) ? wheel.deltaX : wheel.deltaY;
    if (std::abs (hDelta) > 0.001f)
    {
        const int curX = viewport.getViewPositionX();
        viewport.setViewPosition (juce::jmax (0, curX - juce::roundToInt (hDelta * 260.0f)), 0);
    }
}

void MixerView::rebuildStrips()
{
    strips.clear();

    auto musical = TrackSendsState::getMusicalTracks (edit);
    auto auxBuses = TrackSendsState::getAuxBusTracks (edit);

    auto addStrip = [this] (te::AudioTrack* t, int idx)
    {
        auto* s = new Strip (edit, *t, idx);
        s->isSelected = (! s->isAuxBus && idx == selectedTrackIdx);
        s->onSelect = [this] (int ti)
        {
            setSelectedTrackIndex (ti);
            if (onTrackSelected) onTrackSelected (ti);
        };
        s->onOpenEq = [this] (int ti) { if (onOpenEqForTrack) onOpenEqForTrack (ti); };
        s->onBrowsePlugins = [this] (int ti, TabLogicPluginSlots::SlotKind kind) { if (onOpenPluginBrowser) onOpenPluginBrowser (ti, kind); };
        s->onChange = [this] { if (onMixChanged) onMixChanged(); };
        s->onRequestRebuild = [this] { rebuildStrips(); };
        strips.add (s);
        stripContainer.addAndMakeVisible (s);
    };

    for (int i = 0; i < musical.size(); ++i)
        addStrip (musical[i], i);
    for (int i = 0; i < auxBuses.size(); ++i)
        addStrip (auxBuses[i], musical.size() + i);

    resized();
}

void MixerView::paint (juce::Graphics& g)
{
    g.fillAll (TabLogicTheme::kForestBg);
}

void MixerView::resized()
{
    auto a = getLocalBounds();
    masterStrip->setBounds (a.removeFromRight (118));
    a.removeFromRight (8);
    viewport.setBounds (a);

    const int gap = 8;
    bool hasAux = false;
    for (auto* s : strips)
        if (s->isAuxBus) { hasAux = true; break; }

    const int dividerW = hasAux ? 22 : 0;
    const int totalW = juce::jmax (a.getWidth(), strips.size() * (stripWidthPx + gap) + dividerW);
    const int stripH = juce::jmax (180, a.getHeight() - (totalW > a.getWidth() ? 10 : 0));
    stripContainer.setSize (totalW, stripH);

    int x = 0;
    bool placedDivider = false;
    for (auto* s : strips)
    {
        if (s->isAuxBus && ! placedDivider)
        {
            auxDivider->setVisible (true);
            auxDivider->setBounds (x, 0, dividerW, stripH);
            x += dividerW + 4;
            placedDivider = true;
        }
        s->setBounds (x, 0, stripWidthPx, stripH);
        x += stripWidthPx + gap;
    }
    if (! placedDivider)
        auxDivider->setVisible (false);
}
