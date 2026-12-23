#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
 * Play screen — purple performance surface matching tablet DAW:
 *   Top #312541 -> Bottom #1d1528, border #633b9b.
 *   8 diatonic chord pads in G major for fast songwriting/capture.
 */
class PlayView : public juce::Component
{
public:
    explicit PlayView (te::Edit& editToUse);
    ~PlayView() override;

    void setTrackIndex (int idx);
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void triggerChordPad (int padIndex);

    te::Edit& edit;
    int selectedTrackIdx = 0;
    juce::OwnedArray<juce::TextButton> pads;
    juce::Label titleLabel;
    juce::Label hintLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlayView)
};
