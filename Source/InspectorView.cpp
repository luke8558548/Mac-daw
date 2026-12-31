#include "InspectorView.h"
#include "TabLogicLookAndFeel.h"
#include "ProQ4CurveReader.h"
#include "AudioTakesAndFades.h"
#include "ProsodyPluginRacks.h"
#include "LogicPluginMapperDialog.h"
#include "TrackIcons.h"
#include "ProStudioDsp.h"
#include "ProLogicBeaters.h"

#include <cmath>

namespace
{
    juce::String formatDb (double db)
    {
        if (db <= -59.5) return "-inf";
        if (std::abs (db) < 0.05) db = 0.0;
        return (db > 0.05 ? "+" : "") + juce::String (db, 1);
    }
}

InspectorView::InspectorView (te::Edit& editToUse)
    : edit (editToUse)
{
    headerTitle.setFont (TabLogicTheme::uiFont (12.5f, true));
    headerTitle.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
    headerTitle.setColour (juce::Label::outlineWhenEditingColourId, TabLogicTheme::kAmberTape);
    headerTitle.setColour (juce::Label::backgroundWhenEditingColourId, TabLogicTheme::kForestBg.darker (0.25f));
    headerTitle.setEditable (false, true, false);
    headerTitle.setTooltip ("Double-click to rename track");
    headerTitle.onEditorShow = [this]
    {
        if (auto* t = getSelectedTrack())
            if (auto* ed = headerTitle.getCurrentTextEditor())
            {
                ed->setText (t->getName(), false);
                ed->selectAll();
            }
    };
    headerTitle.onTextChange = [this]
    {
        if (auto* t = getSelectedTrack())
        {
            const auto cleaned = headerTitle.getText().trim();
            if (cleaned.isNotEmpty() && cleaned != t->getName())
            {
                t->setName (cleaned);
                trackStripTitle.setText (cleaned, juce::dontSendNotification);
                if (onMixChanged) onMixChanged();
            }
            headerTitle.setText ("T" + juce::String (selectedTrackIdx + 1) + "  " + t->getName(),
                                 juce::dontSendNotification);
        }
    };
    addAndMakeVisible (headerTitle);

    // Logic Pro Channel Strip "Setting" preset & 1-Click Studio Racks menu
    settingBtn.setButtonText ("Racks");
    settingBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    settingBtn.setTooltip ("1-Click Studio Racks (Melodyne, Neural DSP, UADx, SSL, Keyscape) & Channel Strip Presets");
    settingBtn.onClick = [this] { openSettingPresetMenu(); };
    addAndMakeVisible (settingBtn);

    // Logic Pro Compact Region Inspector Card (Clip Gain, Loop, Reverse, Fade right in Inspector!)
    regionNameLabel.setFont (TabLogicTheme::uiFont (9.4f, true));
    regionNameLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
    addChildComponent (regionNameLabel);

    regionLoopBtn.setClickingTogglesState (true);
    regionLoopBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    regionLoopBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kForestAccent);
    regionLoopBtn.setTooltip ("Loop Selected Region (L)");
    regionLoopBtn.onClick = [this]
    {
        if (inspectedClip != nullptr)
        {
            if (regionLoopBtn.getToggleState())
            {
                const auto len = inspectedClip->getPosition().getLength();
                inspectedClip->setLoopRange ({ te::TimePosition::fromSeconds (0.0), len });
                inspectedClip->setLength (len * 2.0, true);
            }
            else
            {
                inspectedClip->disableLooping();
            }
            if (onMixChanged) onMixChanged();
        }
    };
    addChildComponent (regionLoopBtn);

    regionRevBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    regionRevBtn.setTooltip ("Reverse Selected Audio or MIDI Region");
    regionRevBtn.onClick = [this]
    {
        if (inspectedClip != nullptr && onReverseClip)
            onReverseClip (*inspectedClip);
    };
    addChildComponent (regionRevBtn);

    regionFadeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    regionFadeBtn.setTooltip ("Apply Smooth 0.25s Fade In & Out to Region");
    regionFadeBtn.onClick = [this]
    {
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (inspectedClip))
        {
            const bool had = (wc->getFadeIn().inSeconds() > 0.02 || wc->getFadeOut().inSeconds() > 0.02);
            wc->setFadeIn (had ? te::TimeDuration{} : te::TimeDuration::fromSeconds (0.25));
            wc->setFadeOut (had ? te::TimeDuration{} : te::TimeDuration::fromSeconds (0.25));
            if (onMixChanged) onMixChanged();
        }
        else if (auto* mc = dynamic_cast<te::MidiClip*> (inspectedClip))
        {
            const bool had = (TabLogicMidiFades::getFadeInSec (*mc) > 0.02 || TabLogicMidiFades::getFadeOutSec (*mc) > 0.02);
            TabLogicMidiFades::applyFades (*mc, had ? 0.0 : 0.25, had ? 0.0 : 0.25, TabLogicMidiFades::CurveType::SmoothSCurve);
            if (onMixChanged) onMixChanged();
        }
    };
    addChildComponent (regionFadeBtn);

    regionNormBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    regionNormBtn.setTooltip ("Non-Destructive Peak Normalize Audio Region to -1.0 dB");
    regionNormBtn.onClick = [this]
    {
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (inspectedClip))
        {
            juce::String msg;
            if (ProsodyProStudio::normalizeAudioClipPeak (*wc, -1.0f, msg))
            {
                refreshFromEdit();
                if (onMixChanged) onMixChanged();
            }
            if (onStatusMessage && msg.isNotEmpty())
                onStatusMessage (msg);
        }
    };
    addChildComponent (regionNormBtn);

    regionDelBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.45f));
    regionDelBtn.setTooltip ("Delete Selected Audio or MIDI Region (Backspace)");
    regionDelBtn.onClick = [this]
    {
        if (onDeleteClip) onDeleteClip();
    };
    addChildComponent (regionDelBtn);

    regionGainSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    regionGainSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    regionGainSlider.setRange (-24.0, 12.0, 0.5);
    regionGainSlider.setDoubleClickReturnValue (true, 0.0);
    regionGainSlider.setSliderSnapsToMousePosition (false);
    regionGainSlider.setVelocityBasedMode (true);
    regionGainSlider.setVelocityModeParameters (0.45, 1, 0.08, false);
    regionGainSlider.setMouseDragSensitivity (260);
    regionGainSlider.setTooltip ("Region Clip Gain (Audio dB / MIDI Velocity Offset)");
    regionGainSlider.onValueChange = [this]
    {
        if (isSyncingControls || inspectedClip == nullptr) return;
        const float v = static_cast<float> (regionGainSlider.getValue());
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (inspectedClip))
        {
            wc->setGainDB (v);
            regionGainLabel.setText ((v > 0.05f ? "+" : "") + juce::String (v, 1) + "dB", juce::dontSendNotification);
            if (onMixChanged) onMixChanged();
        }
        else if (auto* mc = dynamic_cast<te::MidiClip*> (inspectedClip))
        {
            const int prevOff = static_cast<int> (mc->state.getProperty ("clipVelOffset", 0));
            const int nextOff = juce::roundToInt (v * 2.0f);
            const int delta = nextOff - prevOff;
            if (delta != 0)
            {
                for (auto* n : mc->getSequence().getNotes())
                    n->setVelocity (juce::jlimit (1, 127, n->getVelocity() + delta), nullptr);
                mc->state.setProperty ("clipVelOffset", nextOff, nullptr);
            }
            regionGainLabel.setText ("Vel " + juce::String (nextOff > 0 ? "+" : "") + juce::String (nextOff), juce::dontSendNotification);
            if (onMixChanged) onMixChanged();
        }
    };
    addChildComponent (regionGainSlider);

    regionGainLabel.setFont (TabLogicTheme::lcdFont (8.6f));
    regionGainLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
    regionGainLabel.setJustificationType (juce::Justification::centredRight);
    addChildComponent (regionGainLabel);

    masterLufsLabel.setFont (TabLogicTheme::lcdFont (8.4f));
    masterLufsLabel.setColour (juce::Label::textColourId, juce::Colour (0xff66d687));
    masterLufsLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (masterLufsLabel);

    // Always-visible Logic Pro 11-style Mastering Assistant button on Stereo Out strip!
    masterAssistBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.30f));
    masterAssistBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kCreamText);
    masterAssistBtn.setTooltip ("Mastering Assistant: Open Broadcast LUFS/RTA Suite, AI Mastering, or Ozone 12 (Right-click for quick actions)");
    auto showMasterAssistMenu = [this]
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
        juce::Component::SafePointer<InspectorView> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&masterAssistBtn), [safeThis] (int id)
        {
            if (safeThis != nullptr && id > 0 && safeThis->onOpenMasteringAssistant)
                safeThis->onOpenMasteringAssistant (id);
        });
    };
    masterAssistBtn.onRightClick = showMasterAssistMenu;
    masterAssistBtn.onClick = [this, showMasterAssistMenu]
    {
        if (juce::ModifierKeys::getCurrentModifiers().isAltDown()) { showMasterAssistMenu(); return; }
        if (onOpenMasteringAssistant) onOpenMasteringAssistant (1);
    };
    addAndMakeVisible (masterAssistBtn);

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

    // Purple Instrument slot OR Teal Audio Input slot (automatically adapts to Track Type!)
    instSlot.kind = TabLogicPluginSlots::SlotKind::Instrument;
    instSlot.onOpenGui = [this]
    {
        if (auto* t = getSelectedTrack())
        {
            if (TabLogicPluginSlots::isAudioTrack (*t))
            {
                if (instSlot.onOpenMenu) instSlot.onOpenMenu();
                return;
            }
            if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*t))
            {
                inst->showWindowExplicitly();
                if (inst->windowState != nullptr && inst->windowState->pluginWindow != nullptr)
                    inst->windowState->pluginWindow->toFront (true);
            }
        }
    };
    instSlot.onToggleBypass = [this]
    {
        if (auto* t = getSelectedTrack())
            if (! TabLogicPluginSlots::isAudioTrack (*t))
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
            if (TabLogicPluginSlots::isAudioTrack (*t))
            {
                TabLogicPluginSlots::showAudioInputMenu (&instSlot, edit, *t, [this]
                {
                    refreshFromEdit();
                    if (onMixChanged) onMixChanged();
                });
                return;
            }
            TabLogicPluginSlots::showPluginSlotMenu (
                &instSlot, edit, *t, TabLogicPluginSlots::SlotKind::Instrument,
                TabLogicPluginSlots::getTrackInstrument (*t),
                [this] (TabLogicPluginSlots::SlotKind k) { if (onOpenPluginBrowser) onOpenPluginBrowser (selectedTrackIdx, k); },
                [this] { refreshFromEdit(); if (onMixChanged) onMixChanged(); });
        }
    };
    addAndMakeVisible (instSlot);

    // 5 Dynamic Audio FX slots with direct vertical Drag-to-Reorder (Instrument locked at top!)
    for (int s = 0; s < 5; ++s)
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
        slot.onReorderDelta = [this, s] (int delta)
        {
            if (auto* t = getSelectedTrack())
                if (TabLogicPluginSlots::reorderTrackAudioFx (edit, *t, s, delta))
                {
                    refreshFromEdit();
                    if (onMixChanged) onMixChanged();
                }
        };
        slot.onOptionCopyDelta = [this, s] (int delta)
        {
            if (auto* t = getSelectedTrack())
                if (TabLogicPluginSlots::duplicateTrackAudioFx (edit, *t, s, delta))
                {
                    refreshFromEdit();
                    if (onMixChanged) onMixChanged();
                }
        };
        slot.onRightClickMenu = [this, s, &slot]
        {
            if (auto* t = getSelectedTrack())
            {
                auto fxs = TabLogicPluginSlots::getTrackAudioFx (*t);
                auto* existing = (s < fxs.size()) ? fxs[s] : nullptr;
                TabLogicPluginSlots::showOccupiedSlotContextMenu (
                    &slot, edit, t, TabLogicPluginSlots::SlotKind::AudioFx, s, existing,
                    [&slot] { if (slot.onOpenMenu) slot.onOpenMenu(); },
                    [this] { refreshFromEdit(); if (onMixChanged) onMixChanged(); });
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

    // Creative Colour-Coded Bus Send Knobs directly BELOW Pan on the channel strip!
    // Clicking any assigned Bus Knob switches the right side of the Inspector to that Aux Bus Strip!
    busKnobBank.onSendChanged = [this] { if (onMixChanged) onMixChanged(); };
    busKnobBank.onAuxBusCreated = [this] { refreshFromEdit(); if (onMixChanged) onMixChanged(); };
    busKnobBank.onBusSelected = [this] (int busIdx) { setFocusedAuxBus (busIdx); };
    addAndMakeVisible (busKnobBank);

    outputRow.onChanged    = [this] { if (onMixChanged) onMixChanged(); };
    outputRow.onAuxCreated = [this] { if (onMixChanged) onMixChanged(); };
    addAndMakeVisible (outputRow);

    groupBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    groupBtn.setTooltip ("Multi-Track Group (Phase-Locked Drums / Stereo Guitars Editing + Linked Volume / Mute / Solo)");
    groupBtn.onClick = [this] { openTrackGroupMenu(); };
    addAndMakeVisible (groupBtn);

    rightStripBackBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    rightStripBackBtn.setTooltip ("Return right channel strip to Stereo Out (Master)");
    rightStripBackBtn.onClick = [this] { setFocusedAuxBus (-1); };
    addChildComponent (rightStripBackBtn);

    // Right Strip Audio FX insert slots (controls Stereo Out Master FX OR Clicked Aux Bus FX!)
    for (int s = 0; s < 3; ++s)
    {
        auto& slot = masterFxSlots[static_cast<size_t> (s)];
        slot.kind = TabLogicPluginSlots::SlotKind::AudioFx;
        slot.onOpenGui = [this, s]
        {
            auto fxs = (getFocusedAuxTrack() != nullptr)
                           ? TabLogicPluginSlots::getTrackAudioFx (*getFocusedAuxTrack())
                           : TabLogicPluginSlots::getMasterAudioFx (edit);
            if (s < fxs.size())
            {
                fxs[s]->showWindowExplicitly();
                if (fxs[s]->windowState != nullptr && fxs[s]->windowState->pluginWindow != nullptr)
                    fxs[s]->windowState->pluginWindow->toFront (true);
            }
        };
        slot.onToggleBypass = [this, s]
        {
            auto fxs = (getFocusedAuxTrack() != nullptr)
                           ? TabLogicPluginSlots::getTrackAudioFx (*getFocusedAuxTrack())
                           : TabLogicPluginSlots::getMasterAudioFx (edit);
            if (s < fxs.size())
            {
                fxs[s]->setEnabled (! fxs[s]->isEnabled());
                refreshFromEdit();
                if (onMixChanged) onMixChanged();
            }
        };
        slot.onOpenMenu = [this, s, &slot]
        {
            if (auto* auxTr = getFocusedAuxTrack())
            {
                auto fxs = TabLogicPluginSlots::getTrackAudioFx (*auxTr);
                auto* existing = (s < fxs.size()) ? fxs[s] : nullptr;
                TabLogicPluginSlots::showPluginSlotMenu (
                    &slot, edit, *auxTr, TabLogicPluginSlots::SlotKind::AudioFx, existing,
                    [this] (TabLogicPluginSlots::SlotKind k) { if (onOpenPluginBrowser) onOpenPluginBrowser (selectedTrackIdx, k); },
                    [this] { refreshFromEdit(); if (onMixChanged) onMixChanged(); });
            }
            else
            {
                auto fxs = TabLogicPluginSlots::getMasterAudioFx (edit);
                auto* existing = (s < fxs.size()) ? fxs[s] : nullptr;
                TabLogicPluginSlots::showMasterPluginSlotMenu (&slot, edit, existing, [this]
                {
                    refreshFromEdit();
                    if (onMixChanged) onMixChanged();
                });
            }
        };
        addAndMakeVisible (slot);
    }

    auxPanWheel.onPanChanged = [this] (float pan)
    {
        if (isSyncingControls) return;
        if (auto* auxTr = getFocusedAuxTrack())
            if (auto* vp = auxTr->getVolumePlugin())
                vp->setPan (pan);
        if (onMixChanged) onMixChanged();
    };
    addChildComponent (auxPanWheel);

    auxMuteBtn.setClickingTogglesState (true);
    auxMuteBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.15f));
    auxMuteBtn.onClick = [this] { if (auto* auxTr = getFocusedAuxTrack()) auxTr->setMute (auxMuteBtn.getToggleState()); if (onMixChanged) onMixChanged(); };
    addChildComponent (auxMuteBtn);

    auxSoloBtn.setClickingTogglesState (true);
    auxSoloBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kPurplePlay);
    auxSoloBtn.setTooltip ("Aux Solo (Solo-Safe enabled: stays audible when other tracks are soloed)");
    auxSoloBtn.onClick = [this] { if (auto* auxTr = getFocusedAuxTrack()) auxTr->setSolo (auxSoloBtn.getToggleState()); if (onMixChanged) onMixChanged(); };
    addChildComponent (auxSoloBtn);

    auto styleSmallLabel = [] (juce::Label& l)
    {
        l.setJustificationType (juce::Justification::centred);
        l.setFont (TabLogicTheme::uiFont (9.8f, true));
        l.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    };
    styleSmallLabel (trackStripTitle);
    styleSmallLabel (masterStripTitle);
    addAndMakeVisible (trackStripTitle);
    addAndMakeVisible (masterStripTitle);

    trackPanWheel.onPanChanged = [this] (float pan)
    {
        if (isSyncingControls) return;
        if (auto* t = getSelectedTrack())
            if (auto* vp = t->getVolumePlugin())
                vp->setPan (pan);
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (trackPanWheel);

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
            {
                const float prevDb = vp->getVolumeDb();
                const float nextDb = static_cast<float> (trackFader.getValue());
                vp->setVolumeDb (nextDb);
                ProsodyTrackGroups::propagateVolumeDelta (edit, *t, nextDb - prevDb);
            }
        trackDbLabel.setText (formatDb (trackFader.getValue()), juce::dontSendNotification);
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (trackFader);
    addAndMakeVisible (trackMeter);

    setupFader (masterFader);
    masterFader.onValueChange = [this]
    {
        if (isSyncingControls) return;
        if (auto* auxTr = getFocusedAuxTrack())
        {
            if (auto* vp = auxTr->getVolumePlugin())
                vp->setVolumeDb (static_cast<float> (masterFader.getValue()));
            masterDbLabel.setText (formatDb (masterFader.getValue()), juce::dontSendNotification);
            if (onMixChanged) onMixChanged();
            return;
        }
        if (auto mp = edit.getMasterVolumePlugin())
            mp->setVolumeDb (static_cast<float> (masterFader.getValue()));
        masterDbLabel.setText (formatDb (masterFader.getValue()), juce::dontSendNotification);
    };
    addAndMakeVisible (masterFader);
    addAndMakeVisible (masterMeter);

    for (auto* l : { &trackDbLabel, &masterDbLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setFont (TabLogicTheme::lcdFont (9.4f));
        l->setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
        addAndMakeVisible (*l);
    }

    // Logic Pro Peak-Hold dB badges (click to reset peak hold!)
    auto stylePeakBtn = [] (juce::TextButton& b, const juce::String& tip)
    {
        b.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestBg.darker (0.25f));
        b.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff5ae07c));
        b.setTooltip (tip);
    };
    stylePeakBtn (trackPeakBtn,  "Channel Peak Hold (dBFS) - Click to reset");
    stylePeakBtn (masterPeakBtn, "Stereo Out Peak Hold (dBFS) - Click to reset");
    trackPeakBtn.onClick  = [this] { trackPeakHoldDb  = -60.0f; trackPeakBtn.setButtonText ("-inf"); };
    masterPeakBtn.onClick = [this] { masterPeakHoldDb = -60.0f; masterPeakBtn.setButtonText ("-inf"); };
    addAndMakeVisible (trackPeakBtn);
    addAndMakeVisible (masterPeakBtn);

    // Pre-Insert Input Gain Trim (-24..+24 dB) & Phase Invert (Ø)
    trimSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    trimSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    trimSlider.setRange (-24.0, 24.0, 0.5);
    trimSlider.setDoubleClickReturnValue (true, 0.0);
    trimSlider.setTooltip ("Pre-Insert Input Gain Trim (-24 to +24 dB, Double-click for 0.0 dB)");
    trimSlider.onValueChange = [this]
    {
        if (isSyncingControls) return;
        if (auto* t = getSelectedTrack())
        {
            const float v = static_cast<float> (trimSlider.getValue());
            ProsodyProStudio::setTrimDb (edit, *t, v);
            trimLabel.setText ((v > 0.05f ? "+" : "") + juce::String (v, 1), juce::dontSendNotification);
            if (onMixChanged) onMixChanged();
        }
    };
    addAndMakeVisible (trimSlider);

    trimLabel.setJustificationType (juce::Justification::centredRight);
    trimLabel.setFont (TabLogicTheme::lcdFont (8.2f));
    trimLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (trimLabel);

    phaseBtn.setClickingTogglesState (true);
    phaseBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    phaseBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.18f));
    phaseBtn.setTooltip ("Phase Invert / Polarity Flip (Ø) — Pre-Insert");
    phaseBtn.onClick = [this]
    {
        if (auto* t = getSelectedTrack())
        {
            const bool inv = phaseBtn.getToggleState();
            ProsodyProStudio::setPhaseInverted (edit, *t, inv);
            if (onStatusMessage)
                onStatusMessage (t->getName() + (inv ? " Phase Inverted (Ø ON)" : " Phase Normal (Ø OFF)"));
            if (onMixChanged) onMixChanged();
        }
    };
    addAndMakeVisible (phaseBtn);

    // Master Control Room: MONO Check & DIM (-20 dB)
    monoBtn.setClickingTogglesState (true);
    monoBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    monoBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.15f));
    monoBtn.setTooltip ("Control Room MONO Check (sums Stereo Out L+R to Mono)");
    monoBtn.onClick = [this]
    {
        const bool m = monoBtn.getToggleState();
        ProsodyProStudio::setMasterMono (edit, m);
        if (onStatusMessage)
            onStatusMessage (m ? "Control Room: MONO Check ON" : "Control Room: Stereo Output");
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (monoBtn);

    dimBtn.setClickingTogglesState (true);
    dimBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    dimBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2c7aa8));
    dimBtn.setTooltip ("Control Room DIM (-20 dB monitor attenuation without moving Master Fader)");
    dimBtn.onClick = [this]
    {
        const bool d = dimBtn.getToggleState();
        ProsodyProStudio::setMasterDim (edit, d);
        if (onStatusMessage)
            onStatusMessage (d ? "Control Room: DIM ON (-20 dB)" : "Control Room: DIM OFF");
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (dimBtn);

    // Logic Pro Stereo Out "Bnc" (Bounce Stereo Mix to WAV) button!
    masterBncBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark.brighter (0.06f));
    masterBncBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kCreamText);
    masterBncBtn.setTooltip ("Bounce Stereo Out Mix to 24-bit WAV (Logic Pro Bnc)");
    masterBncBtn.onClick = [this] { if (onBounceMix) onBounceMix(); };
    addAndMakeVisible (masterBncBtn);

    muteBtn.setClickingTogglesState (true);
    muteBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.15f));
    muteBtn.onClick = [this]
    {
        if (auto* t = getSelectedTrack())
        {
            const bool m = muteBtn.getToggleState();
            t->setMute (m);
            ProsodyTrackGroups::propagateMute (edit, *t, m);
        }
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (muteBtn);

    soloBtn.setClickingTogglesState (true);
    soloBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kPurplePlay);
    soloBtn.onClick = [this]
    {
        if (auto* t = getSelectedTrack())
        {
            const bool s = soloBtn.getToggleState();
            t->setSolo (s);
            ProsodyTrackGroups::propagateSolo (edit, *t, s);
        }
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (soloBtn);

    armBtn.setClickingTogglesState (true);
    armBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kRecordRed);
    armBtn.onClick = [this]
    {
        if (auto* t = getSelectedTrack())
            TabLogicAudioRecording::setTrackArmed (edit, *t, armBtn.getToggleState());
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (armBtn);

    // Logic Pro Input Monitoring ('I') toggle!
    monBtn.setClickingTogglesState (true);
    monBtn.setTooltip ("Software Input Monitoring (I)");
    monBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd97b29));
    monBtn.onClick = [this]
    {
        if (auto* t = getSelectedTrack())
        {
            const bool on = monBtn.getToggleState();
            t->state.setProperty ("inputMonitoring", on, nullptr);
            if (auto* ctx = edit.getCurrentPlaybackContext())
                for (auto* inInst : ctx->getAllInputs())
                    if (inInst->getTargets().contains (t->itemID))
                        inInst->getInputDevice().setMonitorMode (on ? te::InputDevice::MonitorMode::on
                                                                    : te::InputDevice::MonitorMode::automatic);
        }
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (monBtn);

    refreshFromEdit();
    startTimerHz (8);
}

InspectorView::~InspectorView()
{
    stopTimer();
    trackMeter.setMeasurer (nullptr);
    masterMeter.setMeasurer (nullptr);
}

void InspectorView::saveCurrentChannelStripPreset()
{
    auto* t = getSelectedTrack();
    if (t == nullptr) return;

    juce::Component::SafePointer<InspectorView> safeThis (this);
    TabLogicChannelStripPresets::showSavePresetDialog (*t, [safeThis] (const juce::String& msg)
    {
        if (safeThis != nullptr && safeThis->onStatusMessage)
            safeThis->onStatusMessage (msg);
    });
}

void InspectorView::loadChannelStripPresetFromFile()
{
    auto* t = getSelectedTrack();
    if (t == nullptr) return;

    juce::Component::SafePointer<InspectorView> safeThis (this);
    TabLogicChannelStripPresets::showLoadPresetFileChooser (edit, *t, [safeThis] (const juce::String& msg)
    {
        if (safeThis == nullptr) return;
        safeThis->refreshFromEdit();
        if (safeThis->onMixChanged) safeThis->onMixChanged();
        if (safeThis->onStatusMessage) safeThis->onStatusMessage (msg);
    });
}

void InspectorView::openTrackGroupMenu()
{
    auto* t = getSelectedTrack();
    if (t == nullptr) return;
    const int curG = ProsodyTrackGroups::getTrackGroup (*t);

    juce::PopupMenu m;
    m.addSectionHeader ("MULTI-TRACK GROUP  (" + t->getName() + ")");
    m.addItem (100, "No Group (Independent)", true, curG == 0);
    m.addSeparator();
    for (int g = 1; g <= ProsodyTrackGroups::kMaxGroups; ++g)
        m.addItem (100 + g, ProsodyTrackGroups::defaultGroupName (g), true, curG == g);

    if (curG > 0)
    {
        const auto gs = ProsodyTrackGroups::getGroupSettings (edit, curG);
        m.addSeparator();
        m.addSectionHeader (ProsodyTrackGroups::defaultGroupName (curG) + " LINK OPTIONS");
        m.addItem (201, "Phase-Locked Editing (Split / Move / Trim)", true, gs.linkEditing);
        m.addItem (202, "Link Volume Faders", true, gs.linkVolume);
        m.addItem (203, "Link Mute & Solo", true, gs.linkMuteSolo);
    }

    juce::Component::SafePointer<InspectorView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&groupBtn), [safeThis, t, curG] (int id)
    {
        if (safeThis == nullptr || id <= 0) return;
        if (id >= 100 && id <= 108)
        {
            const int nextG = id - 100;
            ProsodyTrackGroups::setTrackGroup (*t, nextG);
            if (safeThis->onStatusMessage)
                safeThis->onStatusMessage (nextG > 0
                    ? ("Assigned '" + t->getName() + "' to " + ProsodyTrackGroups::defaultGroupName (nextG) + " (Phase-Locked)")
                    : ("Removed '" + t->getName() + "' from track group"));
        }
        else if (curG > 0 && id >= 201 && id <= 203)
        {
            auto gs = ProsodyTrackGroups::getGroupSettings (safeThis->edit, curG);
            if (id == 201) gs.linkEditing  = ! gs.linkEditing;
            if (id == 202) gs.linkVolume   = ! gs.linkVolume;
            if (id == 203) gs.linkMuteSolo = ! gs.linkMuteSolo;
            ProsodyTrackGroups::setGroupSettings (safeThis->edit, curG, gs);
        }
        safeThis->refreshFromEdit();
        if (safeThis->onMixChanged) safeThis->onMixChanged();
    });
}

void InspectorView::openSettingPresetMenu()
{
    auto* t = getSelectedTrack();
    if (t == nullptr) return;

    const auto savedPresets = TabLogicChannelStripPresets::listSavedPresets();
    const auto extractedLogic = LogicChannelStripImporter::listExtractedProjectPresets (edit);

    juce::PopupMenu m;
    m.addSectionHeader ("CHANNEL STRIP & MY STUDIO RACKS  (" + t->getName() + ")");
    m.addItem (102, "Copy Channel Strip Setting");
    m.addItem (103, "Paste Channel Strip Setting", TabLogicChannelStripPresets::hasClipboard());
    m.addItem (100, "Save Channel Strip Preset As...");
    m.addItem (101, "Load Channel Strip Preset (.tlcst)...");
    m.addItem (108, "Bypass / Enable All Audio FX on Track");
    m.addItem (109, ProsodyAutoGainBypass::isMatchedBypassActive (*t)
                        ? "Loudness-Matched FX A/B: BYPASSED (Restore FX)"
                        : "Loudness-Matched FX A/B (Auto-Gain Compensated)");
    m.addSeparator();
    if (! extractedLogic.empty())
    {
        const auto projLabel = edit.state.getProperty ("logicImportedProjectName", "Logic Project").toString();
        juce::PopupMenu projSub;
        projSub.addItem (107, "Open Multi-Plugin Track Mapper Table (Slot 1 / 2 / 3)...");
        projSub.addSeparator();
        projSub.addSectionHeader ("1-CLICK RESTORE EXACT LOGIC SETTINGS (FX APPENDS)");
        for (int i = 0; i < static_cast<int> (extractedLogic.size()); ++i)
        {
            const auto& ep = extractedLogic[static_cast<size_t> (i)];
            const juce::String tag = ep.isInstrument ? "[INST] " : "[+FX]  ";
            const juce::String extra = (ep.presetName.isNotEmpty() && ! ep.presetName.equalsIgnoreCase ("Untitled"))
                                           ? ("  (" + ep.presetName + ")")
                                           : ("  [" + ep.manufacturer + "]");
            projSub.addItem (5000 + i, tag + ep.pluginName + extra);
        }
        m.addSubMenu ("From Imported Logic Project: " + projLabel + " (" + juce::String (static_cast<int> (extractedLogic.size())) + ")", projSub);
        m.addSeparator();
    }
    ProsodyPluginRacks::addRacksSubMenu (m, 3000, true);
    m.addSeparator();
    m.addItem (100, "Save Channel Strip Preset As...");
    m.addItem (101, "Open / Load Preset File (.tlcst)...");
    const auto logicStrips = LogicChannelStripImporter::listUserLogicChannelStrips();
    {
        juce::PopupMenu logicSub;
        logicSub.addItem (106, "Browse Any Logic .cst / .patch / .aupreset...");
        if (! logicStrips.empty())
        {
            logicSub.addSeparator();
            std::map<juce::String, std::vector<int>> byCat;
            for (int i = 0; i < static_cast<int> (logicStrips.size()); ++i)
                byCat[logicStrips[static_cast<size_t> (i)].category].push_back (i);
            for (const auto& [cat, idxs] : byCat)
            {
                juce::PopupMenu catMenu;
                for (int idx : idxs)
                    catMenu.addItem (4000 + idx, logicStrips[static_cast<size_t> (idx)].displayName);
                logicSub.addSubMenu ("Logic " + cat + " Strips (" + juce::String (static_cast<int> (idxs.size())) + ")", catMenu);
            }
        }
        m.addSubMenu ("Import Logic Pro Channel Strip (.cst / .patch)", logicSub);
    }
    m.addSeparator();
    m.addItem (102, "Copy Channel Strip Setting");
    m.addItem (103, "Paste Channel Strip Setting", TabLogicChannelStripPresets::hasClipboard());

    // User Saved Channel Strip Presets (1-click recall, grouped cleanly by category!)
    m.addSeparator();
    m.addSectionHeader ("MY SAVED PRESETS (" + juce::String (static_cast<int> (savedPresets.size())) + ")");
    if (savedPresets.empty())
    {
        m.addItem (999, "No saved presets yet - click Save above!", false);
    }
    else
    {
        std::map<juce::String, std::vector<int>> byCategory;
        for (int i = 0; i < static_cast<int> (savedPresets.size()); ++i)
            byCategory[savedPresets[static_cast<size_t> (i)].category].push_back (i);

        // Top-level "User" presets appear directly for instant 1-click loading
        if (auto it = byCategory.find ("User"); it != byCategory.end())
        {
            for (int idx : it->second)
            {
                const auto& pe = savedPresets[static_cast<size_t> (idx)];
                juce::String lbl = pe.name;
                if (pe.pluginCount > 0)
                    lbl += "  [" + juce::String (pe.pluginCount) + " FX]";
                m.addItem (1000 + idx, lbl);
            }
            byCategory.erase (it);
        }

        // Categorized presets (Keys, Vocals, Drums, Bass, Guitars, Synths, Mix Bus, etc.)
        for (const auto& [cat, indices] : byCategory)
        {
            juce::PopupMenu sub;
            for (int idx : indices)
            {
                const auto& pe = savedPresets[static_cast<size_t> (idx)];
                juce::String lbl = pe.name;
                if (pe.pluginCount > 0)
                    lbl += "  [" + juce::String (pe.pluginCount) + " FX]";
                sub.addItem (1000 + idx, lbl);
            }
            m.addSubMenu (cat, sub);
        }
    }

    // Manage Presets submenu (Export, Delete, Reveal in Finder)
    {
        juce::PopupMenu mgmt;
        mgmt.addItem (104, "Export Preset File As (.tlcst)...");
        if (! savedPresets.empty())
        {
            juce::PopupMenu delMenu;
            for (int i = 0; i < static_cast<int> (savedPresets.size()); ++i)
            {
                const auto& pe = savedPresets[static_cast<size_t> (i)];
                delMenu.addItem (2000 + i, pe.category + " / " + pe.name);
            }
            mgmt.addSubMenu ("Delete Saved Preset", delMenu);
        }
        mgmt.addSeparator();
        mgmt.addItem (105, "Reveal Presets Folder in Finder");
        m.addSubMenu ("Manage Presets", mgmt);
    }

    m.addSeparator();
    m.addSectionHeader ("FACTORY & UAD STUDIO CHAINS");
    m.addItem (1, "Warm Studio Piano (EQ + Bus 1 Reverb)");
    m.addItem (2, "Punchy Lead Vocal (HPF + Presence + Bus 1/2)");
    m.addItem (3, "Wide Lush Synth (Bus 1 Reverb + Bus 3 Chorus)");
    m.addItem (4, "UAD Vocal Chain (Pro-Q 4 + UADx 1176 + LA-2A)");
    m.addItem (5, "UAD Analog Strip (Pro-Q 4 + UADx LA-6176)");
    m.addItem (6, "UAD Mastering Glue (UADx API 2500 + Ampex ATR-102)");
    m.addSeparator();
    m.addItem (9, "Reset Channel Strip (EQ, Sends, Pan, Vol)");

    juce::Component::SafePointer<InspectorView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&settingBtn), [safeThis, savedPresets, logicStrips, extractedLogic] (int id)
    {
        if (safeThis == nullptr || id <= 0) return;
        auto* tr = safeThis->getSelectedTrack();
        if (tr == nullptr) return;

        if (id == 100)
        {
            safeThis->saveCurrentChannelStripPreset();
        }
        else if (id == 101)
        {
            safeThis->loadChannelStripPresetFromFile();
        }
        else if (id == 102)
        {
            TabLogicChannelStripPresets::copyTrackToClipboard (*tr);
            if (safeThis->onStatusMessage)
                safeThis->onStatusMessage ("Copied channel strip setting from '" + tr->getName() + "'");
        }
        else if (id == 108)
        {
            const bool nowOn = TabLogicPluginSlots::toggleBypassAllAudioFx (*tr);
            safeThis->refreshFromEdit();
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            if (safeThis->onStatusMessage)
                safeThis->onStatusMessage (tr->getName() + (nowOn ? ": All Audio FX Enabled" : ": All Audio FX Bypassed"));
        }
        else if (id == 109)
        {
            const auto msg = ProsodyAutoGainBypass::toggleLoudnessMatchedFxAB (*tr);
            safeThis->refreshFromEdit();
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            if (safeThis->onStatusMessage) safeThis->onStatusMessage (msg);
        }
        else if (id == 103)
        {
            juce::String msg;
            if (TabLogicChannelStripPresets::pasteClipboardToTrack (safeThis->edit, *tr, &msg))
            {
                safeThis->refreshFromEdit();
                if (safeThis->onMixChanged) safeThis->onMixChanged();
                if (safeThis->onStatusMessage) safeThis->onStatusMessage (msg);
            }
        }
        else if (id == 104)
        {
            TabLogicChannelStripPresets::showExportPresetFileChooser (*tr, [safeThis] (const juce::String& msg)
            {
                if (safeThis != nullptr && safeThis->onStatusMessage)
                    safeThis->onStatusMessage (msg);
            });
        }
        else if (id == 105)
        {
            TabLogicChannelStripPresets::getPresetsDirectory().revealToUser();
        }
        else if (id == 106)
        {
            LogicChannelStripImporter::showImportLogicStripChooser (safeThis->edit, *tr, [safeThis] (const juce::String& msg)
            {
                if (safeThis == nullptr) return;
                safeThis->refreshFromEdit();
                if (safeThis->onMixChanged) safeThis->onMixChanged();
                if (safeThis->onStatusMessage) safeThis->onStatusMessage (msg);
            });
        }
        else if (id == 107)
        {
            LogicPluginMapperDialog::showMapper (safeThis->edit, [safeThis] (const juce::String& msg)
            {
                if (safeThis == nullptr) return;
                safeThis->refreshFromEdit();
                if (safeThis->onMixChanged) safeThis->onMixChanged();
                if (safeThis->onStatusMessage) safeThis->onStatusMessage (msg);
            });
        }
        else if (id >= 4000 && id < 4000 + static_cast<int> (logicStrips.size()))
        {
            const auto& entry = logicStrips[static_cast<size_t> (id - 4000)];
            juce::String msg;
            LogicChannelStripImporter::importLogicChannelStripToTrack (safeThis->edit, *tr, entry.file, &msg);
            safeThis->refreshFromEdit();
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            if (safeThis->onStatusMessage) safeThis->onStatusMessage (msg);
        }
        else if (id >= 5000 && id < 5000 + static_cast<int> (extractedLogic.size()))
        {
            const auto& ep = extractedLogic[static_cast<size_t> (id - 5000)];
            juce::String msg;
            LogicChannelStripImporter::loadSingleAuPresetOntoTrack (safeThis->edit, *tr, ep.presetFile, &msg);
            safeThis->refreshFromEdit();
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            if (safeThis->onStatusMessage) safeThis->onStatusMessage (msg);
        }
        else if (id >= 1000 && id < 2000)
        {
            const int idx = id - 1000;
            if (idx >= 0 && idx < static_cast<int> (savedPresets.size()))
            {
                juce::String msg;
                TabLogicChannelStripPresets::loadTrackPresetFromFile (safeThis->edit, *tr, savedPresets[static_cast<size_t> (idx)].file, &msg);
                safeThis->refreshFromEdit();
                if (safeThis->onMixChanged) safeThis->onMixChanged();
                if (safeThis->onStatusMessage) safeThis->onStatusMessage (msg);
            }
        }
        else if (id >= 2000 && id < 3000)
        {
            const int idx = id - 2000;
            if (idx >= 0 && idx < static_cast<int> (savedPresets.size()))
            {
                const auto& pe = savedPresets[static_cast<size_t> (idx)];
                if (pe.file.deleteFile() && safeThis->onStatusMessage)
                    safeThis->onStatusMessage ("Deleted channel strip preset '" + pe.name + "'");
            }
        }
        else if (id >= 3000 && id < 3200)
        {
            juce::String msg;
            ProsodyPluginRacks::applyRack (safeThis->edit, tr, id - 3000, &msg);
            safeThis->refreshFromEdit();
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
        }
        else
        {
            safeThis->applyChannelStripPreset (id);
        }
    });
}

void InspectorView::applyChannelStripPreset (int presetId)
{
    auto* t = getSelectedTrack();
    if (t == nullptr) return;

    auto eq = RevampEqState::makeDefault();
    TrackSendsState sends;

    if (presetId == 1) // Warm Studio Piano
    {
        eq.enabled = true;
        eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 65.0;  // gentle HPF
        eq.bands[1].enabled = true; eq.bands[1].gainDb = 1.5;        // warm low shelf
        eq.bands[5].enabled = true; eq.bands[5].gainDb = 2.0;        // silky air
        sends.slots[0] = { 0, TrackSendsState::defaultBusName (0), -11.0, true };
    }
    else if (presetId == 2) // Punchy Lead Vocal
    {
        eq.enabled = true;
        eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 95.0;  // clean vocal HPF
        eq.bands[2].enabled = true; eq.bands[2].gainDb = -2.0;       // de-mud
        eq.bands[4].enabled = true; eq.bands[4].gainDb = 3.0;        // vocal presence
        eq.bands[5].enabled = true; eq.bands[5].gainDb = 2.5;        // air
        sends.slots[0] = { 0, TrackSendsState::defaultBusName (0), -12.0, true };
        sends.slots[1] = { 1, TrackSendsState::defaultBusName (1), -15.0, true };
    }
    else if (presetId == 3) // Wide Lush Synth
    {
        eq.enabled = true;
        eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 80.0;
        eq.bands[5].enabled = true; eq.bands[5].gainDb = 1.5;
        sends.slots[0] = { 0, TrackSendsState::defaultBusName (0), -9.0, true };
        sends.slots[1] = { 2, TrackSendsState::defaultBusName (2), -10.0, true };
    }
    else if (presetId == 4 || presetId == 5 || presetId == 6) // 1-Click UAD Studio Chains!
    {
        auto loadUad = [&] (const char* needle)
        {
            juce::PluginDescription d;
            if (TabLogicPluginSlots::findPluginByQuery (edit.engine, needle, false, d, true))
                TabLogicPluginSlots::loadPluginIntoSlot (edit, *t, d, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, false, nullptr);
        };
        if (presetId == 4)
        {
            TabLogicPluginSlots::openOrInsertProQ4 (edit, *t, false, nullptr);
            loadUad ("UADx 1176 FET");
            loadUad ("UADx LA-2A Tube");
            sends.slots[0] = { 0, TrackSendsState::defaultBusName (0), -12.0, true };
        }
        else if (presetId == 5)
        {
            TabLogicPluginSlots::openOrInsertProQ4 (edit, *t, false, nullptr);
            loadUad ("UADx LA-6176");
        }
        else
        {
            loadUad ("UADx API 2500");
            loadUad ("UADx Ampex ATR-102");
        }
    }
    else if (presetId == 9) // Reset
    {
        if (auto* vp = t->getVolumePlugin())
        {
            vp->setVolumeDb (0.0f);
            vp->setPan (0.0f);
        }
    }

    RevampEqState::saveToTrack (*t, eq);
    TrackSendsState::saveToTrack (*t, sends);
    refreshFromEdit();
    if (onMixChanged) onMixChanged();
}

te::AudioTrack* InspectorView::getSelectedTrack() const
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (tracks.isEmpty()) return nullptr;
    return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
}

te::AudioTrack* InspectorView::getFocusedAuxTrack() const
{
    if (focusedAuxBusIdx < 0)
        return nullptr;
    for (auto* t : TrackSendsState::getAuxBusTracks (edit))
        if (TrackSendsState::getAuxBusIndex (*t) == focusedAuxBusIdx)
            return t;
    return nullptr;
}

void InspectorView::setFocusedAuxBus (int busIndex)
{
    if (busIndex >= 0 && busIndex < TrackSendsState::kNumBuses)
    {
        TrackSendsState::ensureAuxBusTrack (edit, busIndex);
        focusedAuxBusIdx = busIndex;
    }
    else
    {
        focusedAuxBusIdx = -1;
    }
    busKnobBank.setFocusedBusIndex (focusedAuxBusIdx);
    refreshFromEdit();
}

void InspectorView::setSelectedTrackIndex (int idx)
{
    selectedTrackIdx = juce::jmax (0, idx);
    inspectedClip = nullptr;
    if (auto* t = getSelectedTrack())
        if (! t->getClips().isEmpty())
            inspectedClip = t->getClips().getFirst();
    // Clicking any track immediately shows Stereo Out on the right strip;
    // Aux Bus only opens when you explicitly click a Bus send knob!
    focusedAuxBusIdx = -1;
    refreshFromEdit();
}

void InspectorView::setSelectedClip (te::Clip* clip)
{
    inspectedClip = clip;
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
                if (! trackPanWheel.isDragging())
                    trackPanWheel.setPan (vp->getPan(), false);
            }
            muteBtn.setToggleState (t->isMuted (false), juce::dontSendNotification);
            soloBtn.setToggleState (t->isSolo (false), juce::dontSendNotification);
        }
        if (auto* auxTr = getFocusedAuxTrack())
        {
            if (auto* vp = auxTr->getVolumePlugin())
            {
                if (! masterFader.isMouseButtonDown())
                {
                    isSyncingControls = true;
                    masterFader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
                    masterDbLabel.setText (formatDb (vp->getVolumeDb()), juce::dontSendNotification);
                    isSyncingControls = false;
                }
                if (! auxPanWheel.isDragging())
                    auxPanWheel.setPan (vp->getPan(), false);
            }
            auxMuteBtn.setToggleState (auxTr->isMuted (false), juce::dontSendNotification);
            auxSoloBtn.setToggleState (auxTr->isSolo (false), juce::dontSendNotification);
        }
        {
            const float trPk = trackMeter.getCurrentPeakDb();
            if (trPk > trackPeakHoldDb) trackPeakHoldDb = trPk;
            trackPeakBtn.setButtonText (trackPeakHoldDb <= -58.0f ? "-inf" : juce::String (trackPeakHoldDb, 1));
            trackPeakBtn.setColour (juce::TextButton::textColourOffId,
                                    trackPeakHoldDb > -0.1f ? TabLogicTheme::kRecordRed
                                                            : (trackPeakHoldDb > -3.0f ? TabLogicTheme::kAmberTape
                                                                                       : juce::Colour (0xff5ae07c)));

            const float peakDb = masterMeter.getCurrentPeakDb();
            if (peakDb > masterPeakHoldDb) masterPeakHoldDb = peakDb;
            masterPeakBtn.setButtonText (masterPeakHoldDb <= -58.0f ? "-inf" : juce::String (masterPeakHoldDb, 1));
            masterPeakBtn.setColour (juce::TextButton::textColourOffId,
                                     masterPeakHoldDb > -0.1f ? TabLogicTheme::kRecordRed
                                                              : (masterPeakHoldDb > -3.0f ? TabLogicTheme::kAmberTape
                                                                                          : juce::Colour (0xff5ae07c)));

            const float targetLufs = (peakDb <= -58.0f) ? -60.0f : (peakDb - 3.0f);
            smoothedMasterLufs = smoothedMasterLufs * 0.86f + targetLufs * 0.14f;
            if (smoothedMasterLufs <= -55.0f)
            {
                masterLufsLabel.setText ("-inf LUFS", juce::dontSendNotification);
                masterLufsLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream.withAlpha (0.6f));
            }
            else
            {
                masterLufsLabel.setText (juce::String (smoothedMasterLufs, 1) + " LUFS", juce::dontSendNotification);
                masterLufsLabel.setColour (juce::Label::textColourId,
                                           peakDb > -1.0f ? TabLogicTheme::kRecordRed
                                                          : (smoothedMasterLufs > -10.5f ? TabLogicTheme::kAmberTape
                                                                                         : juce::Colour (0xff66d687)));
            }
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
        if (inspectedClip != nullptr && inspectedClip->getTrack() != t)
            inspectedClip = nullptr;
        if (inspectedClip == nullptr && ! t->getClips().isEmpty())
            inspectedClip = t->getClips().getFirst();

        if (inspectedClip != nullptr)
        {
            regionNameLabel.setText ("REG: " + inspectedClip->getName(), juce::dontSendNotification);
            regionLoopBtn.setToggleState (inspectedClip->isLooping(), juce::dontSendNotification);
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (inspectedClip))
            {
                regionGainSlider.setValue (wc->getGainDB(), juce::dontSendNotification);
                const float g = wc->getGainDB();
                regionGainLabel.setText ((g > 0.05f ? "+" : "") + juce::String (g, 1) + "dB", juce::dontSendNotification);
            }
            else
            {
                const int off = static_cast<int> (inspectedClip->state.getProperty ("clipVelOffset", 0));
                regionGainSlider.setValue (static_cast<double> (off) * 0.5, juce::dontSendNotification);
                regionGainLabel.setText ("Vel " + juce::String (off > 0 ? "+" : "") + juce::String (off), juce::dontSendNotification);
            }
        }
        if (! headerTitle.isBeingEdited())
        {
            const double latMs = TabLogicPluginSlots::getTrackLatencyMs (*t);
            const juce::String latBadge = (latMs >= 1.0) ? ("  [" + juce::String (latMs, 1) + "ms]") : "";
            headerTitle.setText ("T" + juce::String (selectedTrackIdx + 1) + "  " + t->getName() + latBadge,
                                 juce::dontSendNotification);
        }
        if (! trackStripTitle.isBeingEdited())
            trackStripTitle.setText (t->getName(), juce::dontSendNotification);

        const float trimVal = ProsodyProStudio::getTrimDb (*t);
        trimSlider.setValue (trimVal, juce::dontSendNotification);
        trimLabel.setText ((trimVal > 0.05f ? "+" : "") + juce::String (trimVal, 1), juce::dontSendNotification);
        phaseBtn.setToggleState (ProsodyProStudio::isPhaseInverted (*t), juce::dontSendNotification);
        monoBtn.setToggleState (ProsodyProStudio::isMasterMono (edit), juce::dontSendNotification);
        dimBtn.setToggleState  (ProsodyProStudio::isMasterDim  (edit), juce::dontSendNotification);

        if (auto* mfx = TabLogicMidiFx::getTrackMidiFx (*t))
            midiFxSlot.setSlotState (mfx->getShortLabel(), true, ! mfx->isEnabled());
        else
            midiFxSlot.setSlotState ("+ MIDI FX", false, false);

        if (TabLogicPluginSlots::isAudioTrack (*t))
        {
            instSlot.kind = TabLogicPluginSlots::SlotKind::AudioInput;
            const auto inLbl = TabLogicPluginSlots::getTrackAudioInputLabel (edit, *t);
            instSlot.setSlotState (inLbl, ! inLbl.contains ("None"), false);
            instSlot.setTooltip ("Audio Input Source (click to switch preamp/interface channel)");
        }
        else
        {
            instSlot.kind = TabLogicPluginSlots::SlotKind::Instrument;
            if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*t))
            {
                const double iLat = TabLogicPluginSlots::getPluginLatencyMs (inst);
                instSlot.setSlotState (inst->getName(), true, ! inst->isEnabled());
                instSlot.setTooltip (inst->getName() + " [" + inst->desc.pluginFormatName + "]"
                                     + "  |  Latency: " + juce::String (iLat, 1) + " ms");
            }
            else
            {
                instSlot.setSlotState ("+ Instrument", false, false);
                instSlot.setTooltip ("Click to load VST3 / AU Software Instrument");
            }
        }

        auto fxs = TabLogicPluginSlots::getTrackAudioFx (*t);
        visibleFxSlots = juce::jlimit (1, 5, fxs.size() + 1);
        for (int s = 0; s < 5; ++s)
        {
            auto& slot = fxSlots[static_cast<size_t> (s)];
            if (s < fxs.size())
            {
                juce::String fxDisp = fxs[s]->getName();
                const auto scName = ProsodySidechainRouter::getPluginSidechainName (edit, *fxs[s]);
                if (scName.isNotEmpty())
                    fxDisp += " [SC: " + scName.substring (0, 8) + "]";
                const double fLat = TabLogicPluginSlots::getPluginLatencyMs (fxs[s]);
                slot.setSlotState (fxDisp, true, ! fxs[s]->isEnabled());
                slot.setTooltip (fxs[s]->getName() + " [" + fxs[s]->desc.pluginFormatName + "]"
                                 + "  |  Latency: " + juce::String (fLat, 1) + " ms"
                                 + "  (Drag sideways for Wet/Dry Mix, drag up/down to reorder)");
                slot.bindMixPlugin (fxs[s]);
            }
            else
            {
                slot.setSlotState ("+ Audio FX", false, false);
                slot.setTooltip ("Click to add Guitar Amp, EQ, Compressor, Reverb, Delay or Vocal FX");
            }
        }

        busKnobBank.bind (t);
        outputRow.bind (t);
        const int grp = ProsodyTrackGroups::getTrackGroup (*t);
        groupBtn.setButtonText (ProsodyTrackGroups::shortBadge (grp));
        groupBtn.setColour (juce::TextButton::buttonColourId,
                            grp > 0 ? TrackSendsState::busColour (grp - 1).darker (0.45f) : TabLogicTheme::kPanelDark);

        if (auto* vp = t->getVolumePlugin())
        {
            trackPanWheel.setPan (vp->getPan(), false);
            trackFader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
            trackDbLabel.setText (formatDb (vp->getVolumeDb()), juce::dontSendNotification);
        }
        muteBtn.setToggleState (t->isMuted (false), juce::dontSendNotification);
        soloBtn.setToggleState (t->isSolo (false), juce::dontSendNotification);
        armBtn.setToggleState (TabLogicAudioRecording::isTrackArmed (edit, *t), juce::dontSendNotification);
        monBtn.setToggleState (static_cast<bool> (t->state.getProperty ("inputMonitoring", false)), juce::dontSendNotification);

        if (auto* lm = t->getLevelMeterPlugin())
            trackMeter.setMeasurer (&lm->measurer);
        else
            trackMeter.setMeasurer (nullptr);
    }

    busKnobBank.setFocusedBusIndex (focusedAuxBusIdx);
    if (auto* auxTr = getFocusedAuxTrack())
    {
        const auto busCol = TrackSendsState::busColour (focusedAuxBusIdx);
        masterStripTitle.setText ("AUX " + juce::String (focusedAuxBusIdx + 1) + ": " + auxTr->getName(),
                                  juce::dontSendNotification);
        masterStripTitle.setColour (juce::Label::textColourId, busCol.brighter (0.15f));

        auto auxFxs = TabLogicPluginSlots::getTrackAudioFx (*auxTr);
        for (int s = 0; s < 3; ++s)
        {
            auto& slot = masterFxSlots[static_cast<size_t> (s)];
            if (s < auxFxs.size())
            {
                slot.setSlotState (auxFxs[s]->getName(), true, ! auxFxs[s]->isEnabled());
                slot.bindMixPlugin (auxFxs[s]);
            }
            else
                slot.setSlotState ("+ Bus FX", false, false);
        }

        if (auto* vp = auxTr->getVolumePlugin())
        {
            auxPanWheel.setPan (vp->getPan(), false);
            masterFader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
            masterDbLabel.setText (formatDb (vp->getVolumeDb()), juce::dontSendNotification);
        }
        auxMuteBtn.setToggleState (auxTr->isMuted (false), juce::dontSendNotification);
        auxSoloBtn.setToggleState (auxTr->isSolo (false), juce::dontSendNotification);

        if (auto* lm = auxTr->getLevelMeterPlugin())
            masterMeter.setMeasurer (&lm->measurer);
        else
            masterMeter.setMeasurer (nullptr);
    }
    else
    {
        focusedAuxBusIdx = -1;
        busKnobBank.setFocusedBusIndex (-1);
        masterStripTitle.setText ("Stereo Out", juce::dontSendNotification);
        masterStripTitle.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);

        auto masterFxs = TabLogicPluginSlots::getMasterAudioFx (edit);
        bool hasOzone = false;
        for (int s = 0; s < 3; ++s)
        {
            auto& slot = masterFxSlots[static_cast<size_t> (s)];
            if (s < masterFxs.size())
            {
                if (masterFxs[s]->getName().containsIgnoreCase ("Ozone"))
                    hasOzone = true;
                slot.setSlotState (masterFxs[s]->getName(), true, ! masterFxs[s]->isEnabled());
                slot.bindMixPlugin (masterFxs[s]);
            }
            else
                slot.setSlotState ("+ Master FX", false, false);
        }
        masterAssistBtn.setButtonText (hasOzone ? "Mastering *" : "Mastering");
        masterAssistBtn.setColour (juce::TextButton::buttonColourId,
                                   hasOzone ? juce::Colour (0xff276e57) : TabLogicTheme::kAmberTape.darker (0.30f));

        if (auto mp = edit.getMasterVolumePlugin())
        {
            masterFader.setValue (mp->getVolumeDb(), juce::dontSendNotification);
            masterDbLabel.setText (formatDb (mp->getVolumeDb()), juce::dontSendNotification);
        }
        if (auto* lm = edit.getMasterPluginList().findFirstPluginOfType<te::LevelMeterPlugin>())
            masterMeter.setMeasurer (&lm->measurer);
        else
            masterMeter.setMeasurer (nullptr);
    }

    isSyncingControls = false;
    resized();
    repaint();
}

void InspectorView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    juce::ColourGradient bg (TabLogicTheme::kPanelBg.brighter (0.02f), b.getX(), b.getY(),
                             TabLogicTheme::kPanelDark, b.getX(), b.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (b, 8.0f);

    auto* topTrack = getSelectedTrack();
    const auto topCol = topTrack != nullptr ? TabLogicTheme::colourForTrack (*topTrack, selectedTrackIdx)
                                            : TabLogicTheme::trackColour (selectedTrackIdx);
    // Soft ambient track-colour wash matching the Mixer channel strips
    juce::ColourGradient topGlow (topCol.withAlpha (0.14f), b.getX(), b.getY() + 3.0f,
                                  topCol.withAlpha (0.0f),  b.getX(), b.getY() + 72.0f, false);
    g.setGradientFill (topGlow);
    g.fillRoundedRectangle (b.withHeight (juce::jmin (74.0f, b.getHeight())), 8.0f);

    g.setColour (topCol);
    g.fillRoundedRectangle (b.removeFromTop (4.0f), 2.0f);

    if (! iconBounds.isEmpty() && topTrack != nullptr)
        ProsodyTrackIcons::drawTrackIconBadge (g, ProsodyTrackIcons::resolveIconForTrack (*topTrack),
                                               iconBounds.toFloat(), topCol, false);

    if (! regionCardBounds.isEmpty())
    {
        auto rb = regionCardBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (rb, 5.0f);
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.85f));
        g.drawRoundedRectangle (rb, 5.0f, 0.9f);
    }

    dynBadgeBounds = {};
    if (! eqThumbBounds.isEmpty())
    {
        auto* t = getSelectedTrack();
        const auto eq = t != nullptr ? RevampEqState::loadFromTrack (*t) : RevampEqState::makeDefault();
        auto* proQ = t != nullptr ? TabLogicPluginSlots::getTrackProQ4 (*t) : nullptr;
        TabLogicProQ4::drawEqThumbnail (g, eqThumbBounds.toFloat(), eq, proQ, true);

        // Subtle DYN badge when a studio compressor/limiter is loaded (1-click opens its GUI!)
        if (t != nullptr)
        {
            te::ExternalPlugin* dynPlug = nullptr;
            for (auto* p : TabLogicPluginSlots::getTrackAudioFx (*t))
            {
                const auto nm = p->getName().toLowerCase();
                if (nm.contains ("1176") || nm.contains ("la-2a") || nm.contains ("la-6176")
                    || nm.contains ("2500") || nm.contains ("comp") || nm.contains ("cla-")
                    || nm.contains ("ssl") || nm.contains ("fairchild") || nm.contains ("distressor")
                    || nm.contains ("pro-c") || nm.contains ("tube-tech") || nm.contains ("limiter"))
                {
                    dynPlug = p;
                    break;
                }
            }
            if (dynPlug != nullptr)
            {
                const bool active = dynPlug->isEnabled();
                dynBadgeBounds = juce::Rectangle<int> (eqThumbBounds.getRight() - 36, eqThumbBounds.getY() + 4, 32, 13);
                g.setColour (active ? juce::Colour (0xff36c9b8).darker (0.55f) : TabLogicTheme::kPanelDark);
                g.fillRoundedRectangle (dynBadgeBounds.toFloat(), 3.0f);
                g.setColour (active ? juce::Colour (0xff36c9b8).withAlpha (0.85f) : TabLogicTheme::kWalnutEdge);
                g.drawRoundedRectangle (dynBadgeBounds.toFloat(), 3.0f, 0.8f);
                g.setColour (active ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.5f));
                g.setFont (TabLogicTheme::lcdFont (8.0f));
                g.drawText ("DYN", dynBadgeBounds, juce::Justification::centred);
            }
        }
    }

    // Subtle tinted backdrop + colour accent strip when right side is inspecting an Aux Bus!
    if (focusedAuxBusIdx >= 0 && ! rightStripBounds.isEmpty())
    {
        const auto busCol = TrackSendsState::busColour (focusedAuxBusIdx);
        auto rb = rightStripBounds.toFloat().expanded (3.0f, 2.0f);
        g.setColour (busCol.darker (0.82f).withAlpha (0.45f));
        g.fillRoundedRectangle (rb, 6.0f);
        g.setColour (busCol.withAlpha (0.85f));
        g.fillRoundedRectangle (rb.withHeight (3.0f), 1.5f);
        g.setColour (busCol.withAlpha (0.38f));
        g.drawRoundedRectangle (rb, 6.0f, 0.9f);
    }

    const int divX = getWidth() / 2 + 12;
    g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.65f));
    g.drawVerticalLine (divX, static_cast<float> (trackStripTitle.getY()), static_cast<float> (getHeight() - 10));

    TabLogicTheme::drawConsoleCardFrame (g, getLocalBounds().toFloat(), 8.0f);
}

void InspectorView::resized()
{
    auto a = getLocalBounds().reduced (10);
    a.removeFromTop (4);

    auto topRow = a.removeFromTop (20);
    iconBounds = topRow.removeFromLeft (20);
    topRow.removeFromLeft (5);
    settingBtn.setBounds (topRow.removeFromRight (52));
    topRow.removeFromRight (4);
    headerTitle.setBounds (topRow);

    // Compact Logic-style Region Inspector Card when a clip is selected!
    const bool showRegion = (inspectedClip != nullptr && getHeight() >= 520);
    for (auto* c : std::initializer_list<juce::Component*> { &regionNameLabel, &regionLoopBtn, &regionRevBtn, &regionFadeBtn, &regionNormBtn, &regionDelBtn, &regionGainSlider, &regionGainLabel })
        c->setVisible (showRegion);
    regionCardBounds = {};
    if (showRegion)
    {
        a.removeFromTop (4);
        regionCardBounds = a.removeFromTop (40);
        auto rc = regionCardBounds.reduced (5, 3);
        auto r1 = rc.removeFromTop (16);
        regionDelBtn.setBounds  (r1.removeFromRight (24)); r1.removeFromRight (2);
        regionNormBtn.setBounds (r1.removeFromRight (30)); r1.removeFromRight (2);
        regionFadeBtn.setBounds (r1.removeFromRight (28)); r1.removeFromRight (2);
        regionRevBtn.setBounds  (r1.removeFromRight (24)); r1.removeFromRight (2);
        regionLoopBtn.setBounds (r1.removeFromRight (28)); r1.removeFromRight (3);
        regionNameLabel.setBounds (r1);
        rc.removeFromTop (2);
        auto r2 = rc;
        regionGainLabel.setBounds (r2.removeFromRight (46));
        r2.removeFromRight (4);
        regionGainSlider.setBounds (r2);
    }

    a.removeFromTop (5);
    const int eqH = juce::jlimit (50, 74, getHeight() / 10);
    eqThumbBounds = a.removeFromTop (eqH);

    // Only show MIDI FX slot if explicitly added from MIDI menu (keeps channel strip clean!)
    auto* curT = getSelectedTrack();
    const bool hasMidiFx = (curT != nullptr && TabLogicMidiFx::getTrackMidiFx (*curT) != nullptr);
    midiFxSlot.setVisible (hasMidiFx);
    if (hasMidiFx)
    {
        a.removeFromTop (4);
        midiFxSlot.setBounds (a.removeFromTop (18));
    }
    a.removeFromTop (5);
    instSlot.setBounds (a.removeFromTop (24));
    a.removeFromTop (2);

    // Logic Pro Dynamic FX Expansion: show filled FX + 1 empty slot (up to 5, drag-to-reorder!)
    for (int s = 0; s < 5; ++s)
    {
        const bool show = (s < visibleFxSlots);
        fxSlots[static_cast<size_t> (s)].setVisible (show);
        if (show)
        {
            a.removeFromTop (3);
            fxSlots[static_cast<size_t> (s)].setBounds (a.removeFromTop (22).reduced (10, 0));
        }
    }

    // Output routing + Logic Multi-Track Group slot side-by-side (clean & compact!)
    a.removeFromTop (4);
    auto outGrpRow = a.removeFromTop (18);
    groupBtn.setBounds (outGrpRow.removeFromRight (56));
    outGrpRow.removeFromRight (4);
    outputRow.setBounds (outGrpRow);

    a.removeFromTop (6);

    // Dual Channel Strips: when inspecting an Aux Bus on the right, make the Bus strip slightly narrower!
    const bool showingAux = (getFocusedAuxTrack() != nullptr);
    const int leftW = showingAux ? (a.getWidth() * 55 / 100) : (a.getWidth() / 2 + 6);
    auto leftStrip = a.removeFromLeft (leftW);
    a.removeFromLeft (8);
    auto rightStrip = a;

    trackStripTitle.setBounds (leftStrip.removeFromTop (14));
    leftStrip.removeFromTop (2);
    auto trimRow = leftStrip.removeFromTop (16);
    phaseBtn.setBounds (trimRow.removeFromRight (18));
    trimRow.removeFromRight (2);
    trimLabel.setBounds (trimRow.removeFromRight (26));
    trimRow.removeFromRight (2);
    trimSlider.setBounds (trimRow);
    leftStrip.removeFromTop (3);
    busKnobBank.setBounds (leftStrip.removeFromTop (busKnobBank.getPreferredHeight()));
    leftStrip.removeFromTop (4);

    auto msrRow = leftStrip.removeFromBottom (21);
    const int bw = (msrRow.getWidth() - 9) / 4;
    muteBtn.setBounds (msrRow.removeFromLeft (bw));
    msrRow.removeFromLeft (3);
    soloBtn.setBounds (msrRow.removeFromLeft (bw));
    msrRow.removeFromLeft (3);
    armBtn.setBounds (msrRow.removeFromLeft (bw));
    msrRow.removeFromLeft (3);
    monBtn.setBounds (msrRow);

    leftStrip.removeFromBottom (3);
    auto trReadoutRow = leftStrip.removeFromBottom (16);
    trackDbLabel.setBounds (trReadoutRow.removeFromLeft (trReadoutRow.getWidth() / 2));
    trReadoutRow.removeFromLeft (2);
    trackPeakBtn.setBounds (trReadoutRow);
    leftStrip.removeFromBottom (2);
    // Generous, longer Console Volume Fader with larger Centered Pan Knob sitting directly above it!
    if (leftStrip.getHeight() > 364)
        leftStrip.removeFromTop (leftStrip.getHeight() - 364);
    trackPanWheel.setBounds (leftStrip.removeFromTop (44));
    leftStrip.removeFromTop (4);
    trackMeter.setBounds (leftStrip.removeFromRight (16).reduced (1, 3));
    trackFader.setBounds (leftStrip);

    rightStripBounds = rightStrip;

    if (showingAux)
    {
        masterLufsLabel.setVisible (false);
        masterAssistBtn.setVisible (false);
        rightStrip.removeFromTop (3);
        masterStripTitle.setBounds (rightStrip.removeFromTop (14));
        rightStrip.removeFromTop (2);
        rightStripBackBtn.setVisible (true);
        rightStripBackBtn.setBounds (rightStrip.removeFromTop (15));
        rightStrip.removeFromTop (3);

        const int visAuxSlots = juce::jlimit (1, 3, TabLogicPluginSlots::getTrackAudioFx (*getFocusedAuxTrack()).size() + 1);
        for (int s = 0; s < 3; ++s)
        {
            const bool show = (s < visAuxSlots);
            masterFxSlots[static_cast<size_t> (s)].setVisible (show);
            if (show)
            {
                masterFxSlots[static_cast<size_t> (s)].setBounds (rightStrip.removeFromTop (16));
                rightStrip.removeFromTop (2);
            }
        }
        auxPanWheel.setVisible (true);

        auto auxMsRow = rightStrip.removeFromBottom (21);
        const int abw = (auxMsRow.getWidth() - 4) / 2;
        auxMuteBtn.setVisible (true);
        auxSoloBtn.setVisible (true);
        auxMuteBtn.setBounds (auxMsRow.removeFromLeft (abw));
        auxMsRow.removeFromLeft (4);
        auxSoloBtn.setBounds (auxMsRow);
        monoBtn.setVisible (false);
        dimBtn.setVisible (false);
        masterBncBtn.setVisible (false);
        rightStrip.removeFromBottom (3);
    }
    else
    {
        rightStripBackBtn.setVisible (false);
        auxPanWheel.setVisible (false);
        auxMuteBtn.setVisible (false);
        auxSoloBtn.setVisible (false);
        masterLufsLabel.setVisible (true);
        masterAssistBtn.setVisible (true);
        monoBtn.setVisible (true);
        dimBtn.setVisible (true);
        masterBncBtn.setVisible (true);

        masterStripTitle.setBounds (rightStrip.removeFromTop (14));
        masterLufsLabel.setBounds  (rightStrip.removeFromTop (12));
        rightStrip.removeFromTop (3);
        masterAssistBtn.setBounds  (rightStrip.removeFromTop (19));
        rightStrip.removeFromTop (3);
        const int visMasterSlots = juce::jlimit (1, 2, TabLogicPluginSlots::getMasterAudioFx (edit).size() + 1);
        for (int s = 0; s < 3; ++s)
        {
            const bool show = (s < visMasterSlots);
            masterFxSlots[static_cast<size_t> (s)].setVisible (show);
            if (show)
            {
                masterFxSlots[static_cast<size_t> (s)].setBounds (rightStrip.removeFromTop (16));
                rightStrip.removeFromTop (2);
            }
        }
        masterBncBtn.setBounds (rightStrip.removeFromBottom (21));
        rightStrip.removeFromBottom (3);
        auto crRow = rightStrip.removeFromBottom (17);
        const int crW = (crRow.getWidth() - 3) / 2;
        monoBtn.setBounds (crRow.removeFromLeft (crW));
        crRow.removeFromLeft (3);
        dimBtn.setBounds (crRow);
        rightStrip.removeFromBottom (3);
    }

    auto mReadoutRow = rightStrip.removeFromBottom (16);
    masterDbLabel.setBounds (mReadoutRow.removeFromLeft (mReadoutRow.getWidth() / 2));
    mReadoutRow.removeFromLeft (2);
    masterPeakBtn.setBounds (mReadoutRow);
    rightStrip.removeFromBottom (2);
    if (showingAux)
    {
        if (rightStrip.getHeight() > 364)
            rightStrip.removeFromTop (rightStrip.getHeight() - 364);
        auxPanWheel.setBounds (rightStrip.removeFromTop (44));
        rightStrip.removeFromTop (4);
    }
    else if (rightStrip.getHeight() > 316)
    {
        rightStrip.removeFromTop (rightStrip.getHeight() - 316);
    }
    masterMeter.setBounds (rightStrip.removeFromRight (16).reduced (1, 3));
    masterFader.setBounds (rightStrip);
}

void InspectorView::mouseDown (const juce::MouseEvent& e)
{
    if (! iconBounds.isEmpty() && iconBounds.contains (e.getPosition()))
    {
        if (auto* t = getSelectedTrack())
        {
            juce::Component::SafePointer<InspectorView> safeThis (this);
            ProsodyTrackIcons::showIconPicker (*t, localAreaToGlobal (iconBounds), [safeThis]
            {
                if (safeThis == nullptr) return;
                safeThis->repaint();
                if (safeThis->onMixChanged) safeThis->onMixChanged();
            });
            return;
        }
    }

    if (! dynBadgeBounds.isEmpty() && dynBadgeBounds.contains (e.getPosition()))
    {
        if (auto* t = getSelectedTrack())
        {
            for (auto* p : TabLogicPluginSlots::getTrackAudioFx (*t))
            {
                const auto nm = p->getName().toLowerCase();
                if (nm.contains ("1176") || nm.contains ("la-2a") || nm.contains ("la-6176")
                    || nm.contains ("2500") || nm.contains ("comp") || nm.contains ("cla-")
                    || nm.contains ("ssl") || nm.contains ("fairchild") || nm.contains ("distressor")
                    || nm.contains ("pro-c") || nm.contains ("tube-tech") || nm.contains ("limiter"))
                {
                    if (e.mods.isAltDown())
                    {
                        p->setEnabled (! p->isEnabled());
                        refreshFromEdit();
                        if (onMixChanged) onMixChanged();
                    }
                    else
                    {
                        p->showWindowExplicitly();
                        if (p->windowState != nullptr && p->windowState->pluginWindow != nullptr)
                            p->windowState->pluginWindow->toFront (true);
                    }
                    return;
                }
            }
        }
    }

    if (! eqThumbBounds.contains (e.getPosition()))
        return;

    auto* t = getSelectedTrack();
    if (t == nullptr) return;

    // Option-click EQ thumbnail -> instant Bypass/Enable Pro-Q 4 (exact Logic Pro shortcut!)
    if (e.mods.isAltDown())
    {
        if (auto* pq = TabLogicPluginSlots::getTrackProQ4 (*t))
        {
            pq->setEnabled (! pq->isEnabled());
            refreshFromEdit();
            if (onMixChanged) onMixChanged();
        }
        return;
    }

    // Right-click EQ thumbnail -> Pro-Q 4 / UAD Pultec / Built-in Revamp EQ options
    if (e.mods.isPopupMenu())
    {
        auto* pq = TabLogicPluginSlots::getTrackProQ4 (*t);
        juce::PopupMenu m;
        m.addSectionHeader ("CHANNEL EQ (PRO-Q 4)");
        m.addItem (1, pq != nullptr ? "Open FabFilter Pro-Q 4" : "Insert & Open FabFilter Pro-Q 4");
        if (pq != nullptr)
        {
            m.addItem (2, pq->isEnabled() ? "Bypass Pro-Q 4" : "Enable Pro-Q 4");
            m.addItem (3, "Remove Pro-Q 4");
        }
        m.addSeparator();
        m.addItem (4, "Insert UADx Pultec EQ");
        m.addItem (5, "Open 7-Band Revamp EQ (Tablet Sync)");

        juce::Component::SafePointer<InspectorView> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safeThis] (int id)
        {
            if (safeThis == nullptr) return;
            auto* tr = safeThis->getSelectedTrack();
            if (tr == nullptr) return;
            if (id == 1)
            {
                TabLogicPluginSlots::openOrInsertProQ4 (safeThis->edit, *tr, true, nullptr);
                safeThis->refreshFromEdit();
                if (safeThis->onMixChanged) safeThis->onMixChanged();
            }
            else if (id == 2)
            {
                if (auto* p = TabLogicPluginSlots::getTrackProQ4 (*tr))
                {
                    p->setEnabled (! p->isEnabled());
                    safeThis->refreshFromEdit();
                    if (safeThis->onMixChanged) safeThis->onMixChanged();
                }
            }
            else if (id == 3)
            {
                if (auto* p = TabLogicPluginSlots::getTrackProQ4 (*tr))
                {
                    p->deleteFromParent();
                    safeThis->edit.restartPlayback();
                    safeThis->refreshFromEdit();
                    if (safeThis->onMixChanged) safeThis->onMixChanged();
                }
            }
            else if (id == 4)
            {
                juce::PluginDescription d;
                if (TabLogicPluginSlots::findPluginByQuery (safeThis->edit.engine, "UADx Pultec", false, d, true))
                {
                    TabLogicPluginSlots::loadPluginIntoSlot (safeThis->edit, *tr, d, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, true, nullptr);
                    safeThis->refreshFromEdit();
                    if (safeThis->onMixChanged) safeThis->onMixChanged();
                }
            }
            else if (id == 5 && safeThis->onOpenEqForTrack)
            {
                safeThis->onOpenEqForTrack (safeThis->selectedTrackIdx);
            }
        });
        return;
    }

    // Left-click EQ thumbnail -> Logic-style 1-click FabFilter Pro-Q 4! (Fallback to Revamp EQ if not installed)
    if (TabLogicPluginSlots::openOrInsertProQ4 (edit, *t, true, nullptr) != nullptr)
    {
        refreshFromEdit();
        if (onMixChanged) onMixChanged();
    }
    else if (onOpenEqForTrack)
    {
        onOpenEqForTrack (selectedTrackIdx);
    }
}
