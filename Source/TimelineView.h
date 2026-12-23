#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

class TimelineView : public juce::Component,
                     private juce::Timer
{
public:
    explicit TimelineView (te::Edit& editToUse);
    ~TimelineView() override;

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    float timeToX (double seconds, float areaX, float areaW) const;

    te::Edit& edit;
    double viewLengthSec = 16.0;
    const float headerWidth = 176.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimelineView)
};
