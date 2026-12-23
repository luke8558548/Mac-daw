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
 * Logic Pro–style Left Track Inspector featuring:
 *  - Track title + clickable 7-band Revamp EQ curve thumbnail
 *  - Green MIDI FX slot (Arpeggiator, Chord Trigger, Transposer, Velocity)
 *  - Purple Instrument slot + 3 Audio FX insert slots
 *  - Clear Logic Pro SENDS section ("+ Send 1", "+ Send 2" -> Bus 1 Reverb, Bus 2 Delay, Bus 3 Chorus, Bus 4 Aux)
 *  - Explicitly labeled PAN knob (with live C / L / R readout) + Dual Channel Strips (Track + Stereo Out).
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
    void updatePanLabel (float pan);
    te::AudioTrack* getSelectedTrack() const;

    te::Edit& edit;
    int selectedTrackIdx = 0;
    bool isSyncingControls = false;

    juce::Label headerTitle;
    juce::Rectangle<int> eqThumbBounds;

    // Logic Pro MIDI FX + Instrument + 3 Audio FX insert slots
    TabLogicPluginSlots::SlotButton midiFxSlot;
    TabLogicPluginSlots::SlotButton instSlot;
    std::array<TabLogicPluginSlots::SlotButton, 3> fxSlots;

    // Clear Logic Pro Sends section
    juce::Label sendsSectionLabel { {}, "SENDS" };
    TabLogicSendSlotRow sendRow1;
    TabLogicSendSlotRow sendRow2;

    // Selected track strip (explicit PAN label + readout!)
    juce::Label trackStripTitle;
    juce::Label panLabel { {}, "PAN  C" };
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
