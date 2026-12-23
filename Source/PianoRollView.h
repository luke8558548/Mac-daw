#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

class PianoRollView : public juce::Component,
                      private juce::Timer
{
public:
    explicit PianoRollView (te::Edit& editToUse);
    ~PianoRollView() override;

    void setTrackIndex (int idx);
    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;

private:
    enum class LaneMode { Velocity, Sustain, Mod };

    void timerCallback() override;
    te::AudioTrack* getSelectedTrack() const;
    te::MidiClip* getOrCreateMidiClip() const;
    void splitAtPlayhead();
    void glueTrackClips();

    te::Edit& edit;
    int selectedTrackIdx = 0;
    bool showGhostNotes = true;
    LaneMode laneMode = LaneMode::Velocity;

    const int lowestNote = 36;  // C2
    const int highestNote = 84; // C6
    const float keyColW = 54.0f;
    const float topBarH = 40.0f;
    const float laneH = 92.0f;
    const double viewBeats = 16.0;

    juce::TextButton velBtn   { "Velocity" };
    juce::TextButton susBtn   { "Sustain" };
    juce::TextButton modBtn   { "Mod" };
    juce::TextButton ghostBtn { "Ghost Notes" };
    juce::TextButton splitBtn { "Split" };
    juce::TextButton glueBtn  { "Glue" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRollView)
};
