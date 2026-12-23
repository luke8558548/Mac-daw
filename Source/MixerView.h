#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

class MixerView : public juce::Component
{
public:
    explicit MixerView (te::Edit& editToUse);
    ~MixerView() override;

    void rebuildStrips();
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct Strip : public juce::Component
    {
        te::AudioTrack* track = nullptr;
        juce::Colour accent;
        juce::Label nameLabel;
        juce::Label instLabel;
        juce::Label gainTitle { {}, "Gain" };
        juce::Label panTitle  { {}, "Pan" };
        juce::Slider gainKnob;
        juce::Slider panKnob;
        juce::TextButton muteBtn { "M" };
        juce::TextButton soloBtn { "S" };
        juce::TextButton armBtn  { "R" };

        Strip (te::AudioTrack& t, int index);
        void paint (juce::Graphics& g) override;
        void resized() override;
    };

    te::Edit& edit;
    juce::OwnedArray<Strip> strips;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerView)
};
