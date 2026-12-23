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
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;

private:
    enum class LaneMode { Velocity, Sustain, Mod };
    enum class DragMode { None, MoveNote, ResizeNote, EditVelocity, EditCC };

    void timerCallback() override;
    void updateLaneButtonColours();
    te::AudioTrack* getSelectedTrack() const;
    te::MidiClip* getOrCreateMidiClip() const;
    void splitAtPlayhead();
    void glueTrackClips();

    // Geometry + hit-testing helpers
    juce::Rectangle<float> getGridRect() const;
    juce::Rectangle<float> getLaneRect() const;
    double xToBeat (float x) const;
    float beatToX (double beat) const;
    int yToNoteNumber (float y) const;
    int activeControllerNumber() const;
    te::MidiNote* findNoteAt (te::MidiClip& mc, juce::Point<float> pos, bool& onRightEdge) const;
    void applyLaneEditAt (juce::Point<float> pos, bool eraseMode);

    te::Edit& edit;
    int selectedTrackIdx = 0;
    bool showGhostNotes = true;
    LaneMode laneMode = LaneMode::Velocity;

    // Active drag state
    DragMode dragMode = DragMode::None;
    te::MidiNote* draggedNote = nullptr;
    double dragOriginBeat = 0.0;
    double dragOriginLength = 1.0;
    double dragClickOffsetBeats = 0.0;
    int dragOriginNote = 60;
    juce::Point<float> dragStartPos;
    bool dragHasMoved = false;
    bool createdNoteOnDown = false;

    const int lowestNote = 36;  // C2
    const int highestNote = 84; // C6
    const float keyColW = 54.0f;
    const float topBarH = 40.0f;
    const float laneH = 96.0f;
    const double viewBeats = 16.0;

    juce::TextButton velBtn   { "Velocity" };
    juce::TextButton susBtn   { "Sustain" };
    juce::TextButton modBtn   { "Mod" };
    juce::TextButton ghostBtn { "Ghost Notes" };
    juce::TextButton splitBtn { "Split" };
    juce::TextButton glueBtn  { "Glue" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRollView)
};
