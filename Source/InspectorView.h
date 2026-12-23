#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "LevelMeterBar.h"
#include "EqWindow.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"
#include "MidiFxPlugin.h"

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
    void refreshFromEdit();
    void applyChannelStripPreset (int presetId);

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;

    std::function<void (int trackIdx)>                                 onOpenEqForTrack;
    std::function<void (int trackIdx, TabLogicPluginSlots::SlotKind)>  onOpenPluginBrowser;
    std::function<void ()>                                             onAddTrack;
    std::function<void ()>                                             onMixChanged;

private:
    void timerCallback() override;
    void openSettingPresetMenu();
    te::AudioTrack* getSelectedTrack() const;

    te::Edit& edit;
    int selectedTrackIdx = 0;
    int visibleFxSlots = 1;
    bool isSyncingControls = false;

    juce::Label headerTitle;
    juce::TextButton settingBtn { "Setting" };
    juce::Rectangle<int> eqThumbBounds;

    // Logic Pro MIDI FX + Instrument + Dynamic Audio FX insert slots
    TabLogicPluginSlots::SlotButton midiFxSlot;
    TabLogicPluginSlots::SlotButton instSlot;
    std::array<TabLogicPluginSlots::SlotButton, 3> fxSlots;

    // Dynamic Sends with compact circular Logic Pro Send Wheels + Track Output Routing
    TabLogicSendSlotRow sendRow1;
    TabLogicSendSlotRow sendRow2;
    TabLogicOutputRow   outputRow;

    // Selected track strip (compact Pan Wheel -> tall generous Fader!)
    juce::Label trackStripTitle;
    TabLogicPanWheel trackPanWheel;
    juce::Slider trackFader;
    LevelMeterBar trackMeter { true };
    juce::Label trackDbLabel;
    juce::TextButton muteBtn { "M" };
    juce::TextButton soloBtn { "S" };
    juce::TextButton armBtn  { "R" };
    juce::TextButton monBtn  { "I" };

    // Stereo Out master strip (with 2 live Master Bus Audio FX insert slots!)
    juce::Label masterStripTitle { {}, "Stereo Out" };
    std::array<TabLogicPluginSlots::SlotButton, 2> masterFxSlots;
    juce::Slider masterFader;
    LevelMeterBar masterMeter { true };
    juce::Label masterDbLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InspectorView)
};
