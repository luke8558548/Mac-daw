#pragma once

#include <JuceHeader.h>

/**
 * 7-band Revamp EQ plugin window matching lukedaw/1 exact band schema:
 *   highPass, lowShelf, lowBell, midBell, highBell, highShelf, lowPass
 */
class EqPanel : public juce::Component
{
public:
    EqPanel();
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct BandControls
    {
        juce::String label;
        bool isFilter = false;
        juce::ToggleButton enabled { "" };
        juce::Slider freq;
        juce::Slider gainOrQ;
    };

    juce::OwnedArray<BandControls> bands;
    juce::Label titleLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqPanel)
};
