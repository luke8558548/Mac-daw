#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "LevelMeterBar.h"
#include "EqWindow.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"
#include "MidiFxPlugin.h"
#include "ChannelStripPresets.h"
#include "StudioProWorkflows.h"

#include <array>
#include <functional>

namespace te = tracktion;

/**
 * Logic Pro 11–style Left Track Inspector featuring:
 *  - Track title + Channel Strip Setting preset menu (Warm Piano, Punchy Vocal, Wide Synth, Reset)
 *  - Live clickable 7-band Revamp EQ curve thumbnail
 *  - Green MIDI FX slot + Purple Instrument slot + Dynamic Audio FX slots (filled + 1 empty)
 *  - Dynamic Sends with compact circular Logic Pro Ring-Arc Send Wheels
 *  - Compact inline Logic Pro Pan Wheel + M / S / R / I (Input Monitor)
 *  - Tall, spacious dual Channel Strip Faders (Selected Track + Stereo Out) with Peak-Hold/Clip meters!
 */
class InspectorView : public juce::Component,
                      private juce::Timer
{
public:
    explicit InspectorView (te::Edit& editToUse);
    ~InspectorView() override;

    void setSelectedTrackIndex (int idx);
    void setSelectedClip (te::Clip* clip);
    void setFocusedAuxBus (int busIndex);
    int  getFocusedAuxBus() const noexcept { return focusedAuxBusIdx; }
    void refreshFromEdit();
    void applyChannelStripPreset (int presetId);
    void saveCurrentChannelStripPreset();
    void loadChannelStripPresetFromFile();

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;

    std::function<void (int trackIdx)>                                 onOpenEqForTrack;
    std::function<void (int trackIdx, TabLogicPluginSlots::SlotKind)>  onOpenPluginBrowser;
    std::function<void ()>                                             onAddTrack;
    std::function<void ()>                                             onMixChanged;
    std::function<void (te::Clip&)>                                    onReverseClip;
    std::function<void ()>                                             onDeleteClip;
    std::function<void (int actionId)>                                 onOpenMasteringAssistant;
    std::function<void ()>                                             onBounceMix;
    std::function<void (const juce::String&)>                          onStatusMessage;

    bool hasMasterAssistButton() const noexcept { return masterAssistBtn.isVisible(); }

private:
    void timerCallback() override;
    void openSettingPresetMenu();
    void openTrackGroupMenu();
    te::AudioTrack* getSelectedTrack() const;
    te::AudioTrack* getFocusedAuxTrack() const;

    te::Edit& edit;
    int selectedTrackIdx = 0;
    te::Clip* inspectedClip = nullptr;
    int focusedAuxBusIdx = -1; // -1 = Stereo Out, 0..15 = Bus 1..16 Aux Strip!
    int visibleFxSlots = 1;
    bool isSyncingControls = false;
    float smoothedMasterLufs = -60.0f;
    float trackPeakHoldDb    = -60.0f;
    float masterPeakHoldDb   = -60.0f;

    juce::Rectangle<int> iconBounds;
    juce::Label headerTitle;
    juce::TextButton settingBtn { "Setting" };

    // Logic Pro Compact Region Inspector Card (Gain, Loop, Reverse, Fade!)
    juce::Rectangle<int> regionCardBounds;
    juce::Label      regionNameLabel;
    juce::TextButton regionLoopBtn { "Loop" };
    juce::TextButton regionRevBtn  { "Rev" };
    juce::TextButton regionFadeBtn { "Fade" };
    juce::TextButton regionNormBtn { "Norm" };
    juce::TextButton regionDelBtn  { "Del" };
    juce::Slider     regionGainSlider;
    juce::Label      regionGainLabel;

    juce::Rectangle<int> eqThumbBounds;
    juce::Rectangle<int> dynBadgeBounds;

    // Logic Pro MIDI FX + Instrument/Audio Input + Dynamic Audio FX insert slots (up to 5, drag-to-reorder!)
    TabLogicPluginSlots::SlotButton midiFxSlot;
    TabLogicPluginSlots::SlotButton instSlot;
    std::array<TabLogicPluginSlots::SlotButton, 5> fxSlots;

    // Track Output Routing & Logic Multi-Track Group slot (above channel strips)
    TabLogicOutputRow   outputRow;
    juce::TextButton    groupBtn { "Group" };

    // Selected track strip (Pre-Insert Input Trim + Phase Ø -> Bus Knobs -> Pan Wheel -> Tall Fader!)
    juce::Label trackStripTitle;
    juce::Slider     trimSlider;
    juce::Label      trimLabel { {}, "0.0" };
    juce::TextButton phaseBtn  { juce::String::fromUTF8 ("\xc3\x98") };
    TabLogicPanWheel trackPanWheel;
    TabLogicBusKnobBank busKnobBank;
    ProsodyVolumeSlider trackFader;
    LevelMeterBar trackMeter { true };
    juce::Label trackDbLabel;
    juce::TextButton trackPeakBtn { "-inf" };
    juce::TextButton muteBtn { "M" };
    juce::TextButton soloBtn { "S" };
    juce::TextButton armBtn  { "R" };
    juce::TextButton monBtn  { "I" };

    // Right strip: Stereo Out OR Clicked Aux Bus Strip (Logic Pro Dual Channel Strip Inspector!)
    juce::Label masterStripTitle { {}, "Stereo Out" };
    juce::Label masterLufsLabel  { {}, "-inf LUFS" };
    TabLogicRightClickButton masterAssistBtn { "Mastering" };
    juce::TextButton rightStripBackBtn { "St Out" };
    std::array<TabLogicPluginSlots::SlotButton, 3> masterFxSlots;
    TabLogicPanWheel auxPanWheel;
    ProsodyVolumeSlider masterFader;
    LevelMeterBar masterMeter { true };
    juce::Label masterDbLabel;
    juce::TextButton masterPeakBtn { "-inf" };
    juce::TextButton monoBtn       { "MONO" };
    juce::TextButton dimBtn        { "DIM" };
    juce::TextButton masterBncBtn  { "Bnc" };
    juce::TextButton auxMuteBtn { "M" };
    juce::TextButton auxSoloBtn { "S*" };
    juce::Rectangle<int> rightStripBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InspectorView)
};
