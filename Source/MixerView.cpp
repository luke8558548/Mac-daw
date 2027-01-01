#include "MixerView.h"
#include "TabLogicLookAndFeel.h"
#include "ProQ4CurveReader.h"
#include "AudioTakesAndFades.h"
#include "TrackIcons.h"
#include "ProStudioDsp.h"
#include "ChannelStripPresets.h"
#include "ProLogicBeaters.h"

#include <cmath>

namespace
{
    juce::String mixerFormatDb (double db)
    {
        if (db <= -59.5) return "-inf";
        const double clean = (std::abs (db) < 0.05) ? 0.0 : db;
        return (clean > 0.05 ? "+" : "") + juce::String (clean, 1) + " dB";
    }
}

MixerView::Strip::Strip (te::Edit& e, te::AudioTrack& t, int index)
    : edit (e),
      track (&t),
      trackIndex (index),
      isAuxBus (TrackSendsState::isAuxBusTrack (t)),
      auxBusIdx (TrackSendsState::getAuxBusIndex (t)),
      accent (isAuxBus ? TrackSendsState::busColour (auxBusIdx) : TabLogicTheme::colourForTrack (t, index))
{
    nameLabel.setText (isAuxBus ? ("AUX " + juce::String (auxBusIdx + 1) + ": " + t.getName())
                                : t.getName(),
                       juce::dontSendNotification);
    nameLabel.setJustificationType (juce::Justification::centredLeft);
    nameLabel.setFont (TabLogicTheme::uiFont (11.0f, true));
    nameLabel.setColour (juce::Label::textColourId, isAuxBus ? accent : TabLogicTheme::kCreamText);
    nameLabel.setColour (juce::Label::outlineWhenEditingColourId, TabLogicTheme::kAmberTape);
    nameLabel.setColour (juce::Label::backgroundWhenEditingColourId, TabLogicTheme::kForestBg.darker (0.25f));
    nameLabel.setEditable (false, true, false);
    nameLabel.setTooltip ("Double-click to rename track");
    nameLabel.onEditorShow = [this]
    {
        if (auto* ed = nameLabel.getCurrentTextEditor())
        {
            ed->setText (track->getName(), false);
            ed->selectAll();
        }
    };
    nameLabel.onTextChange = [this]
    {
        const auto cleaned = nameLabel.getText().trim();
        if (cleaned.isNotEmpty() && cleaned != track->getName())
        {
            track->setName (cleaned);
            if (isAuxBus)
                nameLabel.setText ("AUX " + juce::String (auxBusIdx + 1) + ": " + cleaned, juce::dontSendNotification);
            if (onChange) onChange();
        }
        else
        {
            nameLabel.setText (isAuxBus ? ("AUX " + juce::String (auxBusIdx + 1) + ": " + track->getName())
                                        : track->getName(),
                               juce::dontSendNotification);
        }
    };
    addAndMakeVisible (nameLabel);

    auxInputBadge.setText ("In: Bus " + juce::String (auxBusIdx + 1), juce::dontSendNotification);
    auxInputBadge.setJustificationType (juce::Justification::centred);
    auxInputBadge.setFont (TabLogicTheme::lcdFont (8.8f));
    auxInputBadge.setColour (juce::Label::textColourId, accent.brighter (0.25f));
    auxInputBadge.setColour (juce::Label::backgroundColourId, TabLogicTheme::kPanelDark);
    auxInputBadge.setVisible (isAuxBus);
    addAndMakeVisible (auxInputBadge);

    // Green MIDI FX slot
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

    // Purple Instrument slot OR Teal Audio Input slot (adapts automatically to track type!)
    instSlot.kind = TabLogicPluginSlots::SlotKind::Instrument;
    instSlot.onOpenGui = [this]
    {
        if (! isAuxBus && onSelect) onSelect (trackIndex);
        if (TabLogicPluginSlots::isAudioTrack (*track))
        {
            if (instSlot.onOpenMenu) instSlot.onOpenMenu();
            return;
        }
        if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*track))
        {
            inst->showWindowExplicitly();
            if (inst->windowState != nullptr && inst->windowState->pluginWindow != nullptr)
                inst->windowState->pluginWindow->toFront (true);
        }
    };
    instSlot.onToggleBypass = [this]
    {
        if (! TabLogicPluginSlots::isAudioTrack (*track))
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
        if (TabLogicPluginSlots::isAudioTrack (*track))
        {
            TabLogicPluginSlots::showAudioInputMenu (&instSlot, edit, *track, [this]
            {
                refreshPluginSlots();
                if (onChange) onChange();
            });
            return;
        }
        TabLogicPluginSlots::showPluginSlotMenu (
            &instSlot, edit, *track, TabLogicPluginSlots::SlotKind::Instrument,
            TabLogicPluginSlots::getTrackInstrument (*track),
            [this] (TabLogicPluginSlots::SlotKind k) { if (onBrowsePlugins) onBrowsePlugins (trackIndex, k); },
            [this] { refreshPluginSlots(); if (onChange) onChange(); });
    };
    addAndMakeVisible (instSlot);

    // 5 Dynamic Audio FX slots with direct vertical Drag-to-Reorder!
    for (int s = 0; s < 5; ++s)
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
        slot.onReorderDelta = [this, s] (int delta)
        {
            if (TabLogicPluginSlots::reorderTrackAudioFx (edit, *track, s, delta))
            {
                refreshPluginSlots();
                if (onChange) onChange();
            }
        };
        slot.onOptionCopyDelta = [this, s] (int delta)
        {
            if (TabLogicPluginSlots::duplicateTrackAudioFx (edit, *track, s, delta))
            {
                refreshPluginSlots();
                if (onChange) onChange();
            }
        };
        slot.onExternalDrop = [this, s] (juce::Point<int> screenPos, bool copyMode)
        {
            if (onExternalFxDrop) onExternalFxDrop (s, screenPos, copyMode);
        };
        slot.onRightClickMenu = [this, s, &slot]
        {
            if (! isAuxBus && onSelect) onSelect (trackIndex);
            auto fxs = TabLogicPluginSlots::getTrackAudioFx (*track);
            auto* existing = (s < fxs.size()) ? fxs[s] : nullptr;
            TabLogicPluginSlots::showOccupiedSlotContextMenu (
                &slot, edit, track, TabLogicPluginSlots::SlotKind::AudioFx, s, existing,
                [&slot] { if (slot.onOpenMenu) slot.onOpenMenu(); },
                [this] { refreshPluginSlots(); if (onChange) onChange(); });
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

    // Creative Colour-Coded Bus Send Knobs directly BELOW Pan on the channel strip!
    busKnobBank.bind (track);
    busKnobBank.onSendChanged = [this] { if (onChange) onChange(); };
    busKnobBank.onAuxBusCreated = [this]
    {
        if (onChange) onChange();
        if (onRequestRebuild)
            juce::MessageManager::callAsync ([cb = onRequestRebuild] { if (cb) cb(); });
    };
    addAndMakeVisible (busKnobBank);

    outputRow.bind (&t);
    outputRow.onChanged = [this] { if (onChange) onChange(); };
    outputRow.onAuxCreated = [this]
    {
        if (onChange) onChange();
        if (onRequestRebuild)
            juce::MessageManager::callAsync ([cb = onRequestRebuild] { if (cb) cb(); });
    };
    addAndMakeVisible (outputRow);

    // Consistent Circular Studio Pan Knob (matching Inspector & Grid View!)
    panWheel.setHorizontalBarMode (false);
    if (auto* vp = t.getVolumePlugin())
        panWheel.setPan (vp->getPan(), false);
    panWheel.onPanChanged = [this] (float p)
    {
        if (auto* vp = track->getVolumePlugin())
            vp->setPan (p);
        if (onChange) onChange();
    };
    addAndMakeVisible (panWheel);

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
    dbLabel.setFont (TabLogicTheme::lcdFont (9.2f));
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
    if (isAuxBus)
    {
        soloBtn.setButtonText ("S*");
        soloBtn.setTooltip ("Solo (Solo-Safe enabled: stays audible when other tracks are soloed)");
    }
    soloBtn.onClick = [this] { track->setSolo (soloBtn.getToggleState()); if (onChange) onChange(); };
    addAndMakeVisible (soloBtn);

    armBtn.setClickingTogglesState (true);
    armBtn.setToggleState (TabLogicAudioRecording::isTrackArmed (edit, t), juce::dontSendNotification);
    armBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kRecordRed);
    armBtn.onClick = [this]
    {
        TabLogicAudioRecording::setTrackArmed (edit, *track, armBtn.getToggleState());
        if (onChange) onChange();
    };
    armBtn.setVisible (! isAuxBus);
    addAndMakeVisible (armBtn);

    monBtn.setClickingTogglesState (true);
    monBtn.setToggleState (static_cast<bool> (t.state.getProperty ("inputMonitoring", false)), juce::dontSendNotification);
    monBtn.setTooltip ("Software Input Monitoring (I)");
    monBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd97b29));
    monBtn.onClick = [this]
    {
        const bool on = monBtn.getToggleState();
        track->state.setProperty ("inputMonitoring", on, nullptr);
        if (auto* ctx = edit.getCurrentPlaybackContext())
            for (auto* inInst : ctx->getAllInputs())
                if (inInst->getTargets().contains (track->itemID))
                    inInst->getInputDevice().setMonitorMode (on ? te::InputDevice::MonitorMode::on
                                                                : te::InputDevice::MonitorMode::automatic);
        if (onChange) onChange();
    };
    monBtn.setVisible (! isAuxBus);
    addAndMakeVisible (monBtn);

    refreshPluginSlots();
}

MixerView::Strip::~Strip()
{
    meter.setMeasurer (nullptr);
}

void MixerView::Strip::refreshPluginSlots()
{
    if (track == nullptr) return;

    if (auto* mfx = TabLogicMidiFx::getTrackMidiFx (*track))
        midiFxSlot.setSlotState (mfx->getShortLabel(), true, ! mfx->isEnabled());
    else
        midiFxSlot.setSlotState ("+ MIDI FX", false, false);

    if (! isAuxBus && TabLogicPluginSlots::isAudioTrack (*track))
    {
        instSlot.kind = TabLogicPluginSlots::SlotKind::AudioInput;
        const auto inLbl = TabLogicPluginSlots::getTrackAudioInputLabel (edit, *track);
        instSlot.setSlotState (inLbl, ! inLbl.contains ("None"), false);
    }
    else
    {
        instSlot.kind = TabLogicPluginSlots::SlotKind::Instrument;
        if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*track))
            instSlot.setSlotState (inst->getName(), true, ! inst->isEnabled());
        else
            instSlot.setSlotState ("+ Inst", false, false);
    }

    auto fxs = TabLogicPluginSlots::getTrackAudioFx (*track);
    visibleFxSlots = juce::jlimit (1, 5, fxs.size() + 1);
    for (int s = 0; s < 5; ++s)
    {
        auto& slot = fxSlots[static_cast<size_t> (s)];
        if (s < fxs.size())
        {
            slot.setSlotState (fxs[s]->getName(), true, ! fxs[s]->isEnabled());
            slot.bindMixPlugin (fxs[s]);
        }
        else
            slot.setSlotState ("+ FX", false, false);
    }

    busKnobBank.refreshFromTrack();
    outputRow.refreshFromTrack();
    resized();
}

void MixerView::Strip::paint (juce::Graphics& g)
{
    if (! isAuxBus && track != nullptr)
        accent = TabLogicTheme::colourForTrack (*track, trackIndex);

    auto b = getLocalBounds().toFloat();
    if (isAuxBus)
    {
        // Visually distinct Aux Bus Chassis (deep slate-indigo + bright Bus header rail + soft ambient wash!)
        juce::ColourGradient bg (juce::Colour (0xff1d2430), b.getX(), b.getY(),
                                 juce::Colour (0xff121720), b.getX(), b.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (b, 7.0f);

        juce::ColourGradient auxGlow (accent.withAlpha (0.18f), b.getX(), b.getY() + 4.0f,
                                      accent.withAlpha (0.0f),  b.getX(), b.getY() + 72.0f, false);
        g.setGradientFill (auxGlow);
        g.fillRoundedRectangle (b.withHeight (juce::jmin (74.0f, b.getHeight())), 7.0f);

        g.setColour (accent.withAlpha (0.92f));
        g.fillRoundedRectangle (b.removeFromTop (6.0f), 2.5f);
    }
    else
    {
        juce::ColourGradient bg (isSelected ? TabLogicTheme::kHeaderBg.brighter (0.06f) : TabLogicTheme::kPanelBg.brighter (0.02f),
                                 b.getX(), b.getY(),
                                 isSelected ? TabLogicTheme::kPanelBg : TabLogicTheme::kPanelDark,
                                 b.getX(), b.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (b, 7.0f);

        // Soft studio track-colour ambient glow washing gently down from the top colour rail
        juce::ColourGradient glow (accent.withAlpha (isSelected ? 0.17f : 0.11f), b.getX(), b.getY() + 3.0f,
                                   accent.withAlpha (0.0f),                      b.getX(), b.getY() + 76.0f, false);
        g.setGradientFill (glow);
        g.fillRoundedRectangle (b.withHeight (juce::jmin (78.0f, b.getHeight())), 7.0f);

        g.setColour (accent);
        g.fillRoundedRectangle (b.removeFromTop (4.0f), 2.0f);
    }

    if (! iconBounds.isEmpty() && track != nullptr)
        ProsodyTrackIcons::drawTrackIconBadge (g, ProsodyTrackIcons::resolveIconForTrack (*track),
                                               iconBounds.toFloat(), accent, false);

    if (! eqThumbBounds.isEmpty() && track != nullptr)
        TabLogicProQ4::drawEqThumbnail (g, eqThumbBounds.toFloat(), RevampEqState::loadFromTrack (*track),
                                        TabLogicPluginSlots::getTrackProQ4 (*track), false);

    // Calibrated Console Fader dB Scale Ticks (+6, 0, -6, -12, -24, -48) beside fader travel!
    if (fader.getHeight() >= 70)
    {
        const auto fb = fader.getBounds().toFloat();
        const float topY = fb.getY() + 10.0f;
        const float botY = fb.getBottom() - 10.0f;
        const float span = juce::jmax (10.0f, botY - topY);
        const double marks[6] = { 6.0, 0.0, -6.0, -12.0, -24.0, -48.0 };
        const char*  lbls[6]  = { "+6", "0", "-6", "-12", "-24", "-48" };
        g.setFont (TabLogicTheme::lcdFont (6.8f));
        for (int mi = 0; mi < 6; ++mi)
        {
            const float prop = static_cast<float> (fader.valueToProportionOfLength (marks[mi]));
            const float y = botY - prop * span;
            const bool isUnity = (std::abs (marks[mi]) < 0.1);
            g.setColour (isUnity ? TabLogicTheme::kAmberTape.withAlpha (0.85f)
                                 : TabLogicTheme::kCreamText.withAlpha (0.28f));
            g.drawHorizontalLine (static_cast<int> (y), fb.getX() + 1.0f, fb.getX() + (isUnity ? 8.0f : 5.5f));
            g.setColour (isUnity ? TabLogicTheme::kAmberTape.withAlpha (0.90f)
                                 : TabLogicTheme::kMutedCream.withAlpha (0.50f));
            g.drawText (lbls[mi], static_cast<int> (fb.getX() + 8.0f), static_cast<int> (y) - 5, 20, 10,
                        juce::Justification::centredLeft, false);
        }
    }

    // Logic Pro–style Yellow Gain-Reduction (GR) Meter beside stereo level meter when a Compressor is active!
    if (track != nullptr && meter.getHeight() >= 50)
    {
        bool hasActiveComp = false;
        for (auto* p : TabLogicPluginSlots::getTrackAudioFx (*track))
        {
            if (p == nullptr || ! p->isEnabled()) continue;
            const auto low = p->getName().toLowerCase();
            if (low.contains ("comp") || low.contains ("1176") || low.contains ("la-2a")
                || low.contains ("la-6176") || low.contains ("ssl") || low.contains ("distressor")
                || low.contains ("pro-c") || low.contains ("limit") || low.contains ("2500"))
            {
                hasActiveComp = true;
                break;
            }
        }
        if (hasActiveComp)
        {
            const auto mb = meter.getBounds().toFloat();
            juce::Rectangle<float> grBar (mb.getX() - 5.0f, mb.getY(), 3.2f, mb.getHeight());
            g.setColour (TabLogicTheme::kForestBg.darker (0.4f));
            g.fillRoundedRectangle (grBar, 1.4f);
            float grNorm = 0.0f;
            const float pkDb = meter.getCurrentPeakDb();
            if (pkDb > -24.0f)
                grNorm = juce::jlimit (0.0f, 0.85f, (pkDb + 24.0f) / 28.0f);
            if (grNorm > 0.02f)
            {
                g.setColour (juce::Colour (0xfff2c94c));
                g.fillRoundedRectangle (grBar.withHeight (grBar.getHeight() * grNorm), 1.4f);
            }
        }
    }

    g.setColour (isSelected ? TabLogicTheme::kAmberTape.withAlpha (0.85f)
                            : (isAuxBus ? accent.withAlpha (0.72f) : TabLogicTheme::kWalnutEdge));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 7.0f, isSelected ? 1.5f : (isAuxBus ? 1.25f : 1.0f));
}

void MixerView::Strip::resized()
{
    const bool tight = (getHeight() < 370);
    auto a = getLocalBounds().reduced (5, 3);
    a.removeFromTop (isAuxBus ? 4 : 3);
    auto hdrRow = a.removeFromTop (16);
    iconBounds = hdrRow.removeFromLeft (16);
    hdrRow.removeFromLeft (3);
    nameLabel.setBounds (hdrRow);
    a.removeFromTop (2);

    if (isAuxBus)
    {
        auxInputBadge.setVisible (true);
        auxInputBadge.setBounds (a.removeFromTop (14));
        a.removeFromTop (2);
    }
    else
    {
        auxInputBadge.setVisible (false);
    }

    if (getHeight() >= 385)
    {
        eqThumbBounds = a.removeFromTop (17);
        a.removeFromTop (2);
    }
    else
    {
        eqThumbBounds = {};
    }

    const bool hasMidiFx = (! isAuxBus && track != nullptr && TabLogicMidiFx::getTrackMidiFx (*track) != nullptr);
    midiFxSlot.setVisible (hasMidiFx);
    if (hasMidiFx)
    {
        midiFxSlot.setBounds (a.removeFromTop (15));
        a.removeFromTop (1);
    }

    instSlot.setVisible (! isAuxBus);
    if (! isAuxBus)
    {
        instSlot.setBounds (a.removeFromTop (tight ? 16 : 18));
        a.removeFromTop (2);
    }

    // Dynamic Audio FX expansion: compact 500-series rack-stack slots so full strip fits cleanly without scrolling!
    const int fxH = tight ? 15 : 17;
    for (int s = 0; s < 5; ++s)
    {
        auto& slot = fxSlots[static_cast<size_t> (s)];
        const bool show = (s < visibleFxSlots);
        slot.setVisible (show);
        if (show)
        {
            slot.setBounds (a.removeFromTop (fxH).reduced (3, 0));
            a.removeFromTop (1);
        }
    }

    // Output Routing pill -> Colour-Coded Bus Send Knobs -> Consistent Circular Pan Knob above Tall Fader!
    const bool showSends = ! isAuxBus;
    outputRow.setVisible (showSends);
    busKnobBank.setVisible (showSends);
    if (showSends)
    {
        a.removeFromTop (1);
        outputRow.setBounds (a.removeFromTop (14));
        a.removeFromTop (2);
        const int sendH = tight ? (busKnobBank.getVisibleSlotCount() > 2 ? 58 : 34)
                                : (busKnobBank.getVisibleSlotCount() > 2 ? 68 : 38);
        busKnobBank.setBounds (a.removeFromTop (sendH));
        a.removeFromTop (2);
    }

    // Consistent Circular Studio Pan Knob right above the tall Volume Fader!
    panWheel.setBounds (a.removeFromTop (tight ? 26 : 30));
    a.removeFromTop (2);

    // Bottom M / S / R / I + dB Readout (ALWAYS visible without vertical scrolling!)
    auto btnRow = a.removeFromBottom (tight ? 16 : 18);
    if (isAuxBus)
    {
        const int bw = (btnRow.getWidth() - 4) / 2;
        muteBtn.setBounds (btnRow.removeFromLeft (bw));
        btnRow.removeFromLeft (4);
        soloBtn.setBounds (btnRow);
    }
    else
    {
        const int bw = (btnRow.getWidth() - 6) / 4;
        muteBtn.setBounds (btnRow.removeFromLeft (bw));
        btnRow.removeFromLeft (2);
        soloBtn.setBounds (btnRow.removeFromLeft (bw));
        btnRow.removeFromLeft (2);
        armBtn.setBounds (btnRow.removeFromLeft (bw));
        btnRow.removeFromLeft (2);
        monBtn.setBounds (btnRow);
    }

    a.removeFromBottom (2);
    dbLabel.setBounds (a.removeFromBottom (13));
    a.removeFromBottom (2);

    // Generous, tall Volume Fader + Peak-Hold/Clip Stereo Meter!
    meter.setBounds (a.removeFromRight (16).reduced (1, 1));
    fader.setBounds (a);
}

void MixerView::Strip::mouseDown (const juce::MouseEvent& e)
{
    if (! isAuxBus && onSelect) onSelect (trackIndex);

    if (! iconBounds.isEmpty() && iconBounds.contains (e.getPosition()) && track != nullptr
        && e.mods.isPopupMenu())
    {
        juce::Component::SafePointer<Strip> safeThis (this);
        ProsodyTrackIcons::showIconPicker (*track, localAreaToGlobal (iconBounds), [safeThis]
        {
            if (safeThis == nullptr) return;
            safeThis->repaint();
            if (safeThis->onChange) safeThis->onChange();
        });
        return;
    }

    // Right-click anywhere else on a Mixer Strip -> Logic Pro Channel Strip Setting menu!
    if (e.mods.isPopupMenu() && track != nullptr && ! eqThumbBounds.contains (e.getPosition()))
    {
        juce::PopupMenu m;
        m.addSectionHeader ("CHANNEL STRIP  (" + track->getName() + ")");
        m.addItem (1, "Copy Channel Strip Setting");
        m.addItem (2, "Paste Channel Strip Setting", TabLogicChannelStripPresets::hasClipboard());
        m.addSeparator();
        m.addItem (3, "Save Channel Strip Preset As...");
        m.addItem (4, "Load Channel Strip Preset (.tlcst)...");
        m.addSeparator();
        m.addItem (5, "Bypass / Enable All Audio FX");
        m.addItem (6, "Change Track Icon...");

        juce::Component::SafePointer<Strip> safeThis (this);
        auto safeTrack = te::AudioTrack::Ptr (track);
        m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, safeTrack] (int id)
        {
            if (safeThis == nullptr || safeTrack == nullptr || id == 0) return;
            if (id == 1)
            {
                TabLogicChannelStripPresets::copyTrackToClipboard (*safeTrack);
            }
            else if (id == 2)
            {
                juce::String msg;
                TabLogicChannelStripPresets::pasteClipboardToTrack (safeThis->edit, *safeTrack, &msg);
                safeThis->refreshPluginSlots();
                if (safeThis->onChange) safeThis->onChange();
            }
            else if (id == 3)
            {
                TabLogicChannelStripPresets::showSavePresetDialog (*safeTrack, nullptr);
            }
            else if (id == 4)
            {
                TabLogicChannelStripPresets::showLoadPresetFileChooser (safeThis->edit, *safeTrack, [safeThis] (const juce::String&)
                {
                    if (safeThis == nullptr) return;
                    safeThis->refreshPluginSlots();
                    if (safeThis->onChange) safeThis->onChange();
                });
            }
            else if (id == 5)
            {
                TabLogicPluginSlots::toggleBypassAllAudioFx (*safeTrack);
                safeThis->refreshPluginSlots();
                if (safeThis->onChange) safeThis->onChange();
            }
            else if (id == 6)
            {
                ProsodyTrackIcons::showIconPicker (*safeTrack, safeThis->localAreaToGlobal (safeThis->iconBounds), [safeThis]
                {
                    if (safeThis == nullptr) return;
                    safeThis->repaint();
                    if (safeThis->onChange) safeThis->onChange();
                });
            }
        });
        return;
    }

    if (eqThumbBounds.contains (e.getPosition()) && track != nullptr)
    {
        if (e.mods.isAltDown())
        {
            if (auto* pq = TabLogicPluginSlots::getTrackProQ4 (*track))
            {
                pq->setEnabled (! pq->isEnabled());
                refreshPluginSlots();
                if (onChange) onChange();
            }
            return;
        }
        if (e.mods.isPopupMenu() && ! isAuxBus && onOpenEq)
        {
            onOpenEq (trackIndex);
            return;
        }
        if (TabLogicPluginSlots::openOrInsertProQ4 (edit, *track, true, nullptr) != nullptr)
        {
            refreshPluginSlots();
            if (onChange) onChange();
        }
        else if (! isAuxBus && onOpenEq)
        {
            onOpenEq (trackIndex);
        }
    }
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
    subLabel.setFont (TabLogicTheme::uiFont (9.2f, false));
    subLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (subLabel);

    addAuxBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent.darker (0.25f));
    addAuxBtn.setTooltip ("Create an Empty Aux Bus or a Go-To Reverb / Delay Preset Bus");
    addAuxBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.addSectionHeader ("CREATE EMPTY AUX BUS (1 - 16)");
        for (int b = 0; b < 8; ++b)
        {
            juce::PopupMenu::Item item ("Bus " + juce::String (b + 1) + "  (Empty Aux)");
            item.itemID = 1 + b;
            item.image = TrackSendsState::makeBusSwatchIcon (b, 10);
            m.addItem (std::move (item));
        }
        juce::PopupMenu moreBuses;
        for (int b = 8; b < TrackSendsState::kNumBuses; ++b)
        {
            juce::PopupMenu::Item item ("Bus " + juce::String (b + 1) + "  (Empty Aux)");
            item.itemID = 1 + b;
            item.image = TrackSendsState::makeBusSwatchIcon (b, 10);
            moreBuses.addItem (std::move (item));
        }
        m.addSubMenu ("Bus 9 - 16...", moreBuses);
        m.addSeparator();
        m.addSectionHeader ("GO-TO REVERB / DELAY PRESETS");
        auto addPre = [&m] (int id, int busIdx, const char* title)
        {
            juce::PopupMenu::Item item (title);
            item.itemID = id;
            item.image = TrackSendsState::makeBusSwatchIcon (busIdx, 10);
            m.addItem (std::move (item));
        };
        addPre (120, 0, "Bus 1: Valhalla VintageVerb");
        addPre (121, 0, "Bus 1: UADx Capitol Chambers");
        addPre (122, 0, "Bus 1: Arturia Rev PLATE-140");
        addPre (123, 1, "Bus 2: Soundtoys EchoBoy Jr");
        addPre (124, 1, "Bus 2: UADx Galaxy Tape Echo");

        juce::Component::SafePointer<MasterStrip> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addAuxBtn), [safeThis] (int id)
        {
            if (safeThis == nullptr || id == 0) return;
            if (id >= 1 && id <= TrackSendsState::kNumBuses)
            {
                TrackSendsState::ensureAuxBusTrack (safeThis->edit, id - 1);
                safeThis->edit.restartPlayback();
            }
            else if (id >= 120 && id <= 124)
            {
                struct BusPreset { int bus; const char* shortNm; const char* needle; };
                static const BusPreset kPresets[5] = {
                    { 0, "VintageVerb", "ValhallaVintageVerb" },
                    { 0, "Chambers",    "UADx Capitol Chambers" },
                    { 0, "PLATE-140",   "Rev PLATE-140" },
                    { 1, "EchoBoy Jr",  "EchoBoy Jr" },
                    { 1, "Galaxy Echo", "UADx Galaxy Tape" }
                };
                const auto& pr = kPresets[id - 120];
                TrackSendsState::ensureAuxBusWithPreset (safeThis->edit, pr.bus, pr.shortNm, pr.needle);
            }
            if (safeThis->onAuxAdded) safeThis->onAuxAdded();
        });
    };
    addAndMakeVisible (addAuxBtn);

    // Always-visible Logic Pro 11-style Mastering Assistant slot on Stereo Out Master Strip!
    masterAssistBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.28f));
    masterAssistBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kCreamText);
    masterAssistBtn.setTooltip ("Mastering Assistant: Open Broadcast LUFS/RTA Suite, AI Mastering, or Ozone 12 (Right-click for menu)");
    auto showMasterMenu = [this]
    {
        juce::PopupMenu m;
        m.addSectionHeader ("MASTERING ASSISTANT (STEREO OUT)");
        m.addItem (1, "Open Broadcast Mastering Suite (LUFS / RTA / Phase)");
        m.addItem (2, "Open AI Mastering Assistant (Chat + Auto-Master)");
        m.addItem (3, "Load / Open iZotope Ozone on Stereo Out");
        m.addSeparator();
        m.addItem (4, "Pre-Master Headroom Trim (-6 dBFS)");
        m.addItem (5, "Insert UAD Mastering Glue (API 2500 + Ampex ATR-102)");
        m.addItem (6, "Load / Toggle Reference Track A/B");
        juce::Component::SafePointer<MasterStrip> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&masterAssistBtn), [safeThis] (int id)
        {
            if (safeThis != nullptr && id > 0 && safeThis->onOpenMasteringAssistant)
                safeThis->onOpenMasteringAssistant (id);
        });
    };
    masterAssistBtn.onRightClick = showMasterMenu;
    masterAssistBtn.onClick = [this, showMasterMenu]
    {
        if (juce::ModifierKeys::getCurrentModifiers().isAltDown()) { showMasterMenu(); return; }
        if (onOpenMasteringAssistant) onOpenMasteringAssistant (1);
    };
    addAndMakeVisible (masterAssistBtn);

    // Master Bus (Stereo Out) Audio FX Insert Slots!
    for (int s = 0; s < 2; ++s)
    {
        auto& slot = masterFxSlots[static_cast<size_t> (s)];
        slot.kind = TabLogicPluginSlots::SlotKind::AudioFx;
        slot.onOpenGui = [this, s]
        {
            auto fxs = TabLogicPluginSlots::getMasterAudioFx (edit);
            if (s < fxs.size())
            {
                fxs[s]->showWindowExplicitly();
                if (fxs[s]->windowState != nullptr && fxs[s]->windowState->pluginWindow != nullptr)
                    fxs[s]->windowState->pluginWindow->toFront (true);
            }
        };
        slot.onToggleBypass = [this, s]
        {
            auto fxs = TabLogicPluginSlots::getMasterAudioFx (edit);
            if (s < fxs.size())
            {
                fxs[s]->setEnabled (! fxs[s]->isEnabled());
                refreshMasterSlots();
                if (onMasterFxChanged) onMasterFxChanged();
            }
        };
        slot.onOpenMenu = [this, s, &slot]
        {
            auto fxs = TabLogicPluginSlots::getMasterAudioFx (edit);
            auto* existing = (s < fxs.size()) ? fxs[s] : nullptr;
            TabLogicPluginSlots::showMasterPluginSlotMenu (&slot, edit, existing, [this]
            {
                refreshMasterSlots();
                if (onMasterFxChanged) onMasterFxChanged();
            });
        };
        addAndMakeVisible (slot);
    }
    refreshMasterSlots();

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

    if (auto* lm = ProsodyProStudio::ensureMasterLevelMeter (edit))
        meter.setMeasurer (&lm->measurer);
    addAndMakeVisible (meter);

    dbLabel.setJustificationType (juce::Justification::centred);
    dbLabel.setFont (TabLogicTheme::lcdFont (9.5f));
    dbLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
    addAndMakeVisible (dbLabel);

    monoBtn.setClickingTogglesState (true);
    monoBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelBg);
    monoBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.15f));
    monoBtn.setTooltip ("Control Room MONO Check (sums L+R to Mono)");
    monoBtn.onClick = [this]
    {
        ProsodyProStudio::setMasterMono (edit, monoBtn.getToggleState());
        if (onMasterFxChanged) onMasterFxChanged();
    };
    addAndMakeVisible (monoBtn);

    dimBtn.setClickingTogglesState (true);
    dimBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelBg);
    dimBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2c7aa8));
    dimBtn.setTooltip ("Control Room DIM (-20 dB monitor attenuation)");
    dimBtn.onClick = [this]
    {
        ProsodyProStudio::setMasterDim (edit, dimBtn.getToggleState());
        if (onMasterFxChanged) onMasterFxChanged();
    };
    addAndMakeVisible (dimBtn);
}

MixerView::MasterStrip::~MasterStrip()
{
    meter.setMeasurer (nullptr);
}

void MixerView::MasterStrip::refreshMasterSlots()
{
    auto fxs = TabLogicPluginSlots::getMasterAudioFx (edit);
    bool hasOzone = false;
    for (int s = 0; s < 2; ++s)
    {
        auto& slot = masterFxSlots[static_cast<size_t> (s)];
        if (s < fxs.size())
        {
            if (fxs[s]->getName().containsIgnoreCase ("Ozone"))
                hasOzone = true;
            slot.setSlotState (fxs[s]->getName(), true, ! fxs[s]->isEnabled());
            slot.bindMixPlugin (fxs[s]);
        }
        else
            slot.setSlotState ("+ Master FX", false, false);
    }
    masterAssistBtn.setButtonText (hasOzone ? "Master Assist *" : "Master Assist");
    masterAssistBtn.setColour (juce::TextButton::buttonColourId,
                               hasOzone ? juce::Colour (0xff276e57) : TabLogicTheme::kAmberTape.darker (0.28f));
    monoBtn.setToggleState (ProsodyProStudio::isMasterMono (edit), juce::dontSendNotification);
    dimBtn.setToggleState  (ProsodyProStudio::isMasterDim  (edit), juce::dontSendNotification);
    if (auto* lm = ProsodyProStudio::ensureMasterLevelMeter (edit))
        meter.setMeasurer (&lm->measurer);
    resized();
}

void MixerView::MasterStrip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    juce::ColourGradient bg (TabLogicTheme::kPanelBg.brighter (0.03f), b.getX(), b.getY(),
                             TabLogicTheme::kPanelDark.darker (0.08f), b.getX(), b.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (b, 7.0f);

    juce::ColourGradient glow (TabLogicTheme::kAmberTape.withAlpha (0.16f), b.getX(), b.getY() + 3.0f,
                               TabLogicTheme::kAmberTape.withAlpha (0.0f),  b.getX(), b.getY() + 72.0f, false);
    g.setGradientFill (glow);
    g.fillRoundedRectangle (b.withHeight (juce::jmin (74.0f, b.getHeight())), 7.0f);

    g.setColour (TabLogicTheme::kAmberTape);
    g.fillRoundedRectangle (b.removeFromTop (4.0f), 2.0f);
    g.setColour (TabLogicTheme::kAmberEdge.withAlpha (0.75f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 7.0f, 1.2f);
}

void MixerView::MasterStrip::resized()
{
    auto a = getLocalBounds().reduced (6, 5);
    a.removeFromTop (4);
    titleLabel.setBounds (a.removeFromTop (15));
    subLabel.setBounds (a.removeFromTop (12));
    a.removeFromTop (4);
    addAuxBtn.setBounds (a.removeFromTop (21));
    a.removeFromTop (3);
    masterAssistBtn.setBounds (a.removeFromTop (21));
    a.removeFromTop (4);
    const int visMaster = juce::jlimit (1, 2, TabLogicPluginSlots::getMasterAudioFx (edit).size() + 1);
    for (int s = 0; s < 2; ++s)
    {
        const bool show = (s < visMaster);
        masterFxSlots[static_cast<size_t> (s)].setVisible (show);
        if (show)
        {
            masterFxSlots[static_cast<size_t> (s)].setBounds (a.removeFromTop (16));
            a.removeFromTop (2);
        }
    }
    a.removeFromTop (3);
    auto crRow = a.removeFromBottom (18);
    const int crW = (crRow.getWidth() - 4) / 2;
    monoBtn.setBounds (crRow.removeFromLeft (crW));
    crRow.removeFromLeft (4);
    dimBtn.setBounds (crRow);
    a.removeFromBottom (3);
    dbLabel.setBounds (a.removeFromBottom (14));
    a.removeFromBottom (3);
    meter.setBounds (a.removeFromRight (20).reduced (1, 1));
    fader.setBounds (a);
}

//==============================================================================
MixerView::MixerView (te::Edit& editToUse)
    : edit (editToUse)
{
    auto setupFilterBtn = [this] (juce::TextButton& b, ViewFilter f)
    {
        b.onClick = [this, f] { setViewFilter (f); };
        addAndMakeVisible (b);
    };
    setupFilterBtn (filterAllBtn,     ViewFilter::All);
    setupFilterBtn (filterAudioBtn,   ViewFilter::AudioOnly);
    setupFilterBtn (filterInstBtn,    ViewFilter::InstOnly);
    setupFilterBtn (filterBusesBtn,   ViewFilter::BusesOnly);
    setupFilterBtn (filterGuitarsBtn, ViewFilter::Guitars);
    setupFilterBtn (filterKeysBtn,    ViewFilter::Keys);
    setupFilterBtn (filterDrumsBtn,   ViewFilter::Drums);
    setupFilterBtn (filterVocalsBtn,  ViewFilter::Vocals);

    popOutBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    popOutBtn.setTooltip ("Open Mixer in a separate window for dual-monitor setups (Cmd+2)");
    popOutBtn.onClick = [this] { if (onPopOutMixer) onPopOutMixer(); };
    addAndMakeVisible (popOutBtn);

    // Logic-Beating Instant Mix Snapshots (Mix A / B / C): Click to Save/Recall, Shift+Click to Overwrite!
    auto setupSnapBtn = [this] (juce::TextButton& b, int slotIdx)
    {
        b.setTooltip ("Mix Snapshot " + juce::String (ProsodyMixSnapshots::slotLetter (slotIdx))
                      + ": Click to Save or Recall full console mix; Shift+Click to Overwrite snapshot");
        b.onClick = [this, slotIdx]
        {
            if (juce::ModifierKeys::currentModifiers.isShiftDown())
                ProsodyMixSnapshots::captureSnapshot (edit, slotIdx);
            else
                ProsodyMixSnapshots::recallSnapshot (edit, slotIdx);
            refreshMixSnapshotButtons();
            rebuildStrips();
            if (onMixChanged) onMixChanged();
        };
        addAndMakeVisible (b);
    };
    setupSnapBtn (mixSnapABtn, 0);
    setupSnapBtn (mixSnapBBtn, 1);
    setupSnapBtn (mixSnapCBtn, 2);
    refreshMixSnapshotButtons();

    viewport.setViewedComponent (&stripContainer, false);
    viewport.setScrollBarsShown (true, true);
    viewport.setScrollBarThickness (7);
    addAndMakeVisible (viewport);

    auxDivider = std::make_unique<AuxDivider>();
    stripContainer.addChildComponent (*auxDivider);

    masterStrip = std::make_unique<MasterStrip> (edit);
    masterStrip->onAuxAdded = [this] { rebuildStrips(); if (onMixChanged) onMixChanged(); };
    masterStrip->onMasterFxChanged = [this] { if (onMixChanged) onMixChanged(); };
    masterStrip->onOpenMasteringAssistant = [this] (int id) { if (onOpenMasteringAssistant) onOpenMasteringAssistant (id); };
    addAndMakeVisible (*masterStrip);

    setViewFilter (ViewFilter::All);
    startTimerHz (15);
}

void MixerView::setViewFilter (ViewFilter f)
{
    viewFilter = f;
    auto mark = [] (juce::TextButton& b, bool on, juce::Colour onCol)
    {
        b.setColour (juce::TextButton::buttonColourId, on ? onCol : TabLogicTheme::kPanelDark);
        b.setColour (juce::TextButton::textColourOffId, on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream);
    };
    mark (filterAllBtn,     viewFilter == ViewFilter::All,       TabLogicTheme::kMenuActive);
    mark (filterAudioBtn,   viewFilter == ViewFilter::AudioOnly, TabLogicTheme::kMenuActive);
    mark (filterInstBtn,    viewFilter == ViewFilter::InstOnly,  TabLogicTheme::kPlaySurfaceBdr);
    mark (filterBusesBtn,   viewFilter == ViewFilter::BusesOnly, juce::Colour (0xff275d73));
    mark (filterGuitarsBtn, viewFilter == ViewFilter::Guitars,   juce::Colour (0xff8c5124));
    mark (filterKeysBtn,    viewFilter == ViewFilter::Keys,      TabLogicTheme::kForestAccent);
    mark (filterDrumsBtn,   viewFilter == ViewFilter::Drums,     juce::Colour (0xff8f3d35));
    mark (filterVocalsBtn,  viewFilter == ViewFilter::Vocals,    juce::Colour (0xff8c3f58));
    rebuildStrips();
}

MixerView::~MixerView()
{
    stopTimer();
    strips.clear();
    auxDivider.reset();
    masterStrip.reset();
}

void MixerView::timerCallback()
{
    if (! isVisible())
        return;

    if (isDetachedWindow && viewFilter == ViewFilter::All)
    {
        const int expectedCount = TrackSendsState::getMusicalTracks (edit).size()
                                + TrackSendsState::getAuxBusTracks (edit).size();
        if (expectedCount != strips.size())
        {
            rebuildStrips();
            return;
        }
    }

    for (auto* s : strips)
    {
        if (s == nullptr || s->track == nullptr) continue;
        if (! s->eqThumbBounds.isEmpty() && TabLogicPluginSlots::getTrackProQ4 (*s->track) != nullptr)
            s->repaint (s->eqThumbBounds);

        if (isDetachedWindow && ! s->fader.isMouseButtonDown())
        {
            if (auto* vp = s->track->getVolumePlugin())
            {
                const double db = static_cast<double> (vp->getVolumeDb());
                if (std::abs (s->fader.getValue() - db) > 0.15)
                {
                    s->fader.setValue (db, juce::dontSendNotification);
                    s->dbLabel.setText (mixerFormatDb (db), juce::dontSendNotification);
                }
            }
        }
    }

    if (isDetachedWindow && masterStrip != nullptr && ! masterStrip->fader.isMouseButtonDown())
    {
        if (auto mp = edit.getMasterVolumePlugin())
        {
            const double db = static_cast<double> (mp->getVolumeDb());
            if (std::abs (masterStrip->fader.getValue() - db) > 0.15)
            {
                masterStrip->fader.setValue (db, juce::dontSendNotification);
                masterStrip->dbLabel.setText (mixerFormatDb (db), juce::dontSendNotification);
            }
        }
    }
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
    stripWidthPx = juce::jlimit (102, 176, px);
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

    if (std::abs (wheel.deltaX) > 0.001f)
    {
        const int curX = viewport.getViewPositionX();
        viewport.setViewPosition (juce::jmax (0, curX - juce::roundToInt (wheel.deltaX * 260.0f)),
                                  viewport.getViewPositionY());
    }
    if (std::abs (wheel.deltaY) > 0.001f && stripContainer.getHeight() > viewport.getHeight())
    {
        const int curY = viewport.getViewPositionY();
        viewport.setViewPosition (viewport.getViewPositionX(),
                                  juce::jmax (0, curY - juce::roundToInt (wheel.deltaY * 200.0f)));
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
        s->onExternalFxDrop = [this, t] (int fxIdx, juce::Point<int> screenPos, bool copyMode)
        {
            handleCrossTrackFxDrop (t, fxIdx, screenPos, copyMode);
        };
        strips.add (s);
        stripContainer.addAndMakeVisible (s);
    };

    auto matchesTrackFilter = [this] (te::AudioTrack* t) -> bool
    {
        if (t == nullptr) return false;
        if (viewFilter == ViewFilter::All || viewFilter == ViewFilter::TracksOnly) return true;
        if (viewFilter == ViewFilter::BusesOnly) return false;
        const bool isAud = TabLogicPluginSlots::isAudioTrack (*t);
        if (viewFilter == ViewFilter::AudioOnly) return isAud;
        if (viewFilter == ViewFilter::InstOnly)  return ! isAud;
        const auto nm = t->getName().toLowerCase();
        if (viewFilter == ViewFilter::Guitars)
            return nm.contains ("guitar") || nm.contains ("gtr") || nm.contains ("acoustic")
                || nm.contains ("mesa") || nm.contains ("morgan") || nm.contains ("plini") || nm.contains ("tone king");
        if (viewFilter == ViewFilter::Keys)
            return nm.contains ("key") || nm.contains ("piano") || nm.contains ("pad") || nm.contains ("synth")
                || nm.contains ("labs") || nm.contains ("moog") || nm.contains ("ba-1") || nm.contains ("organ") || nm.contains ("string");
        if (viewFilter == ViewFilter::Drums)
            return nm.contains ("drum") || nm.contains ("kick") || nm.contains ("snare") || nm.contains ("perc") || nm.contains ("hat") || nm.contains ("bass");
        if (viewFilter == ViewFilter::Vocals)
            return nm.contains ("vox") || nm.contains ("vocal") || nm.contains ("bgv") || nm.contains ("choir") || nm.contains ("lead");
        return true;
    };

    if (viewFilter != ViewFilter::BusesOnly)
        for (int i = 0; i < musical.size(); ++i)
            if (matchesTrackFilter (musical[i]))
                addStrip (musical[i], i);
    if (viewFilter == ViewFilter::All || viewFilter == ViewFilter::BusesOnly)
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
    auto topBar = a.removeFromTop (24).reduced (4, 2);
    auto placeFilter = [&topBar] (juce::TextButton& b, int w)
    {
        b.setBounds (topBar.removeFromLeft (w));
        topBar.removeFromLeft (3);
    };
    placeFilter (filterAllBtn,     38);
    placeFilter (filterAudioBtn,   48);
    placeFilter (filterInstBtn,    42);
    placeFilter (filterBusesBtn,   48);
    topBar.removeFromLeft (6);
    placeFilter (filterGuitarsBtn, 56);
    placeFilter (filterKeysBtn,    44);
    placeFilter (filterDrumsBtn,   50);
    placeFilter (filterVocalsBtn,  52);
    popOutBtn.setVisible (onPopOutMixer != nullptr);
    if (onPopOutMixer != nullptr)
    {
        popOutBtn.setBounds (topBar.removeFromRight (74));
        topBar.removeFromRight (6);
    }
    mixSnapCBtn.setBounds (topBar.removeFromRight (46));
    topBar.removeFromRight (3);
    mixSnapBBtn.setBounds (topBar.removeFromRight (46));
    topBar.removeFromRight (3);
    mixSnapABtn.setBounds (topBar.removeFromRight (46));

    a.removeFromTop (2);
    masterStrip->setBounds (a.removeFromRight (118));
    a.removeFromRight (8);
    viewport.setBounds (a);

    const int gap = 7;
    const int auxStripW = juce::jmax (92, stripWidthPx - 24); // Sleeker, narrower Aux Bus strips so they stand out!
    bool hasAux = false;
    int totalStripsW = 0;
    for (auto* s : strips)
    {
        if (s->isAuxBus) hasAux = true;
        totalStripsW += (s->isAuxBus ? auxStripW : stripWidthPx) + gap;
    }

    const int dividerW = hasAux ? 22 : 0;
    const int totalW = juce::jmax (a.getWidth(), totalStripsW + dividerW + 4);

    // Logic Pro fit-to-height: whole channel strip fits cleanly WITHOUT vertical scrolling!
    const int horizScrollH = (totalW > a.getWidth()) ? 10 : 0;
    const int stripH = juce::jmax (280, a.getHeight() - horizScrollH);
    viewport.setScrollBarsShown (stripH > a.getHeight(), totalW > a.getWidth());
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
        const int w = s->isAuxBus ? auxStripW : stripWidthPx;
        // Slightly recessed top offset on Aux Bus strips so Bus strips visually stand apart!
        const int topOff = s->isAuxBus ? 8 : 0;
        s->setBounds (x, topOff, w, stripH - topOff);
        x += w + gap;
    }
    if (! placedDivider)
        auxDivider->setVisible (false);
}

void MixerView::refreshMixSnapshotButtons()
{
    const int active = ProsodyMixSnapshots::getActiveSlot (edit);
    juce::TextButton* btns[3] = { &mixSnapABtn, &mixSnapBBtn, &mixSnapCBtn };
    for (int i = 0; i < 3; ++i)
    {
        const bool has = ProsodyMixSnapshots::hasSnapshot (edit, i);
        const bool isAct = (active == i && has);
        btns[i]->setButtonText (juce::String ("Mix ") + ProsodyMixSnapshots::slotLetter (i) + (has ? "*" : ""));
        btns[i]->setColour (juce::TextButton::buttonColourId,
                            isAct ? TabLogicTheme::kAmberTape.darker (0.28f)
                                  : (has ? TabLogicTheme::kMenuActive : TabLogicTheme::kPanelDark));
        btns[i]->setColour (juce::TextButton::textColourOffId,
                            isAct ? TabLogicTheme::kLcdText : (has ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream));
    }
}

void MixerView::handleCrossTrackFxDrop (te::AudioTrack* srcTrack, int fxSlotIdx, juce::Point<int> screenPos, bool copyMode)
{
    if (srcTrack == nullptr) return;
    auto srcFxs = TabLogicPluginSlots::getTrackAudioFx (*srcTrack);
    if (fxSlotIdx < 0 || fxSlotIdx >= srcFxs.size()) return;
    auto* srcPlug = srcFxs[fxSlotIdx];
    if (srcPlug == nullptr) return;

    // Find which Mixer Strip the drop landed on
    te::AudioTrack* dstTrack = nullptr;
    for (auto* s : strips)
    {
        if (s != nullptr && s->getScreenBounds().contains (screenPos))
        {
            dstTrack = s->track;
            break;
        }
    }

    if (dstTrack == srcTrack)
        return;

    srcPlug->flushPluginStateToValueTree();
    auto copyTree = srcPlug->state.createCopy();
    copyTree.removeProperty (te::IDs::id, nullptr);

    // Dropped onto empty Mixer background -> auto-create a dedicated Aux Bus with this plugin & wire a Send!
    if (dstTrack == nullptr)
    {
        const auto existingAux = TrackSendsState::getAuxBusTracks (edit);
        const int nextBusIdx = juce::jlimit (0, TrackSendsState::kNumBuses - 1, existingAux.size());
        auto* auxBus = TrackSendsState::ensureAuxBusTrack (edit, nextBusIdx);
        if (auxBus == nullptr) return;
        auxBus->setName (srcPlug->getName().substring (0, 14));
        if (auto newPlug = edit.getPluginCache().createNewPlugin (copyTree))
        {
            auxBus->pluginList.insertPlugin (newPlug, 0, nullptr);
            if (! copyMode)
                srcPlug->deleteFromParent();

            // Wire first free send slot on srcTrack to the new Aux Bus
            auto st = TrackSendsState::loadFromTrack (*srcTrack);
            for (int sl = 0; sl < TrackSendsState::kMaxSendSlots; ++sl)
            {
                if (st.slots[static_cast<size_t> (sl)].busIndex < 0)
                {
                    st.slots[static_cast<size_t> (sl)].busIndex = nextBusIdx;
                    st.slots[static_cast<size_t> (sl)].busName = auxBus->getName();
                    st.slots[static_cast<size_t> (sl)].enabled = true;
                    st.slots[static_cast<size_t> (sl)].gainDb = -10.0;
                    break;
                }
            }
            TrackSendsState::saveToTrack (*srcTrack, st);
            edit.restartPlayback();
            rebuildStrips();
            if (onMixChanged) onMixChanged();
        }
        return;
    }

    // Dropped onto another track's strip -> Copy or Move plugin (with exact settings!)
    if (auto newPlug = edit.getPluginCache().createNewPlugin (copyTree))
    {
        auto* vp = dstTrack->getVolumePlugin();
        const int insertIdx = (vp != nullptr) ? juce::jmax (0, dstTrack->pluginList.indexOf (vp))
                                              : dstTrack->pluginList.size();
        dstTrack->pluginList.insertPlugin (newPlug, insertIdx, nullptr);
        if (! copyMode)
            srcPlug->deleteFromParent();
        edit.restartPlayback();
        rebuildStrips();
        if (onMixChanged) onMixChanged();
    }
}
