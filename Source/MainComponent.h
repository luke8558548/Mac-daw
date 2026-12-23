#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TimelineView.h"
#include "PlayView.h"
#include "PianoRollView.h"
#include "MixerView.h"
#include "PluginHostView.h"
#include "LibraryView.h"

namespace te = tracktion;

class MainComponent : public juce::Component
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    enum class Screen { Tracks, Play, Edit, Mix, Sound, Library };

    void showScreen (Screen s);
    void onPlayToggle();
    void onRecordToggle();
    void onSaveAndSync();
    void onPullTabletMix();
    void openEqWindow();

    TabLogicLookAndFeel lookAndFeel;
    te::Engine engine { "TabLogicDAW" };
    std::unique_ptr<te::Edit> edit;

    // Navigation (6 focused screens)
    juce::TextButton tabTracks  { "Tracks" };
    juce::TextButton tabPlay    { "Play" };
    juce::TextButton tabEdit    { "Edit" };
    juce::TextButton tabMix     { "Mix" };
    juce::TextButton tabSound   { "Sound" };
    juce::TextButton tabLibrary { "Library" };

    // Top transport + sync controls
    juce::TextButton playBtn      { "Play" };
    juce::TextButton recBtn       { "Rec" };
    juce::TextButton eqBtn        { "EQ" };
    juce::TextButton saveSyncBtn  { "Save & Sync" };
    juce::TextButton pullMixBtn   { "Pull Tablet Mix" };
    juce::Label tempoLabel;
    juce::Label tunerLabel;
    juce::Label syncStatusLabel;

    // All 6 real screens
    std::unique_ptr<TimelineView> timelineView;
    std::unique_ptr<PlayView> playView;
    std::unique_ptr<PianoRollView> pianoRollView;
    std::unique_ptr<MixerView> mixerView;
    std::unique_ptr<PluginHostView> pluginHostView;
    std::unique_ptr<LibraryView> libraryView;

    Screen currentScreen = Screen::Tracks;
    juce::File syncRootDir;
    juce::String currentSongName = "Sample_Session";

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
