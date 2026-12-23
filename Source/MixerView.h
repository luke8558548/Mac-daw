#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "LevelMeterBar.h"
#include "EqWindow.h"
#include "TrackSends.h"

#include <functional>

namespace te = tracktion;

/**
 * Logic Pro–style Console Mixer:
 *  - Horizontally scrollable channel strips (one per AudioTrack)
 *  - Each strip has: Track colour bar, Name, Instrument badge, clickable 7-band EQ thumbnail,
 *    Audio FX badge, Bus 1/2 sends, Pan knob, long Vertical Fader + live stereo LevelMeterBar,
 *    dB readout, and M / S / R buttons.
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

    std::function<void (int trackIdx)> onTrackSelected;
    std::function<void (int trackIdx)> onOpenEqForTrack;
    std::function<void ()>             onMixChanged;

private:
    struct Strip : public juce::Component
    {
        te::AudioTrack* track = nullptr;
        int trackIndex = 0;
        bool isSelected = false;
        juce::Colour accent;

        juce::Label nameLabel;
        juce::Label instLabel;
        juce::Rectangle<int> eqThumbBounds;
        juce::Slider send1Knob;
        juce::Slider send2Knob;
        juce::Slider panKnob;
        juce::Slider fader;
        LevelMeterBar meter { true };
        juce::Label dbLabel;
        juce::TextButton muteBtn { "M" };
        juce::TextButton soloBtn { "S" };
        juce::TextButton armBtn  { "R" };

        std::function<void (int)> onSelect;
        std::function<void (int)> onOpenEq;
        std::function<void ()>    onChange;

        Strip (te::AudioTrack& t, int index);
        ~Strip() override;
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
