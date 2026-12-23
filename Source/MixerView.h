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
 * Logic Pro–style Console Mixer:
 *  - Horizontally scrollable channel strips (one per AudioTrack)
 *  - Each channel strip has:
 *      - Colour bar + Track Name
 *      - Clickable 7-band Revamp EQ thumbnail
 *      - Dedicated Instrument slot (+ Inst -> hierarchical Instrument menu / GUI / Bypass)
 *      - 3 Dedicated Audio FX insert slots (+ FX 1..3 -> hierarchical FX menu / GUI / Bypass)
 *      - Bus 1 / Bus 2 Sends + Pan knob
 *      - Long Vertical Fader + Live Stereo LevelMeterBar + dB readout + M / S / R
 *  - Pinned Stereo Out Master Strip on the right.
 */
class MixerView : public juce::Component
{
public:
    explicit MixerView (te::Edit& editToUse);
    ~MixerView() override;

    void setSelectedTrackIndex (int idx);
    void rebuildStrips();
    void paint (juce::Graphics& g) override;
    void resized() override;

    std::function<void (int trackIdx)>                                 onTrackSelected;
    std::function<void (int trackIdx)>                                 onOpenEqForTrack;
    std::function<void (int trackIdx, TabLogicPluginSlots::SlotKind)>  onOpenPluginBrowser;
    std::function<void ()>                                             onMixChanged;

private:
    struct Strip : public juce::Component
    {
        te::Edit& edit;
        te::AudioTrack* track = nullptr;
        int trackIndex = 0;
        bool isSelected = false;
        juce::Colour accent;

        juce::Label nameLabel;
        juce::Rectangle<int> eqThumbBounds;
        TabLogicPluginSlots::SlotButton instSlot;
        std::array<TabLogicPluginSlots::SlotButton, 3> fxSlots;
        juce::Slider send1Knob;
        juce::Slider send2Knob;
        juce::Slider panKnob;
        juce::Slider fader;
        LevelMeterBar meter { true };
        juce::Label dbLabel;
        juce::TextButton muteBtn { "M" };
        juce::TextButton soloBtn { "S" };
        juce::TextButton armBtn  { "R" };

        std::function<void (int)>                                 onSelect;
        std::function<void (int)>                                 onOpenEq;
        std::function<void (int, TabLogicPluginSlots::SlotKind)>  onBrowsePlugins;
        std::function<void ()>                                    onChange;

        Strip (te::Edit& e, te::AudioTrack& t, int index);
        ~Strip() override;
        void refreshPluginSlots();
        void paint (juce::Graphics& g) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent& e) override;
    };

    struct MasterStrip : public juce::Component
    {
        te::Edit& edit;
        juce::Label titleLabel { {}, "Stereo Out" };
        juce::Label subLabel   { {}, "Master" };
        juce::Slider fader;
        LevelMeterBar meter { true };
        juce::Label dbLabel;

        explicit MasterStrip (te::Edit& e);
        ~MasterStrip() override;
        void paint (juce::Graphics& g) override;
        void resized() override;
    };

    te::Edit& edit;
    int selectedTrackIdx = 0;
    juce::Viewport viewport;
    juce::Component stripContainer;
    juce::OwnedArray<Strip> strips;
    std::unique_ptr<MasterStrip> masterStrip;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerView)
};
