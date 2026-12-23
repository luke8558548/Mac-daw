#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "LevelMeterBar.h"
#include "EqWindow.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"

#include <array>
#include <functional>

namespace te = tracktion;

/**
 * Logic Pro–style Left Track Inspector featuring:
 *  - Track title + Add Track button
 *  - Live clickable 7-band Revamp EQ curve thumbnail
 *  - Dedicated Instrument slot + 3 Audio FX insert slots with hierarchical
 *    Manufacturer -> Plugin popup menus, left-click GUI, Option-click Bypass!
 *  - Aux Sends (Bus 1 Reverb, Bus 2 Delay)
 *  - Dual side-by-side Channel Strips: Selected Track + Stereo Out Master.
 */
class InspectorView : public juce::Component,
                      private juce::Timer
{
public:
    explicit InspectorView (te::Edit& editToUse);
    ~InspectorView() override;

    void setSelectedTrackIndex (int idx);
    void refreshFromEdit();

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;

    std::function<void (int trackIdx)>                                 onOpenEqForTrack;
    std::function<void (int trackIdx, TabLogicPluginSlots::SlotKind)>  onOpenPluginBrowser;
    std::function<void ()>                                             onAddTrack;
    std::function<void ()>                                             onMixChanged;

private:
    void timerCallback() override;
    te::AudioTrack* getSelectedTrack() const;

    te::Edit& edit;
    int selectedTrackIdx = 0;
    bool isSyncingControls = false;

    juce::Label headerTitle;
    juce::TextButton addTrackBtn { "+ Track" };

    juce::Rectangle<int> eqThumbBounds;

    // Logic Pro Instrument + 3 Audio FX insert slots
    TabLogicPluginSlots::SlotButton instSlot;
    std::array<TabLogicPluginSlots::SlotButton, 3> fxSlots;

    // Sends
    juce::Label send1Label { {}, "Bus 1" };
    juce::Label send2Label { {}, "Bus 2" };
    juce::Slider send1Knob;
    juce::Slider send2Knob;

    // Selected track strip
    juce::Label trackStripTitle;
    juce::Slider trackPanKnob;
    juce::Slider trackFader;
    LevelMeterBar trackMeter { true };
    juce::Label trackDbLabel;
    juce::TextButton muteBtn { "M" };
    juce::TextButton soloBtn { "S" };
    juce::TextButton armBtn  { "R" };

    // Stereo Out master strip
    juce::Label masterStripTitle { {}, "Stereo Out" };
    juce::Slider masterFader;
    LevelMeterBar masterMeter { true };
    juce::Label masterDbLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InspectorView)
};
