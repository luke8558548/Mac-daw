#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

class PluginHostView : public juce::Component,
                       private juce::ListBoxModel
{
public:
    PluginHostView (te::Engine& engineToUse, te::Edit& editToUse);
    ~PluginHostView() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem (int rowNumber, juce::Graphics& g,
                           int width, int height, bool rowIsSelected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;

    // Actions
    void scanPlugins();
    void refreshFilteredList();
    void loadSelectedPlugin();
    void openActivePluginGUI();
    void saveEditState();
    void loadEditState();
    void openAudioSettings();
    void toggleTransport();
    void setStatus (const juce::String& text);
    te::AudioTrack* getTestTrack();
    te::ExternalPlugin::Ptr getActiveExternalPlugin();

    te::Engine& engine;
    te::Edit& edit;

    juce::File deadMansPedalFile;
    juce::File pluginListFile;
    juce::File stateSnapshotFile;

    juce::TextButton scanButton       { "Scan AU + VST3" };
    juce::TextButton audioSetButton   { "Audio Device..." };
    juce::TextButton playButton       { "Play / Stop" };
    juce::TextEditor searchBox;
    juce::ListBox pluginListBox       { "Plugins", this };

    juce::TextButton loadButton       { "Load on Track 1" };
    juce::TextButton guiButton        { "Open Plugin GUI" };
    juce::TextButton saveStateButton  { "Save State (.xml)" };
    juce::TextButton loadStateButton  { "Load State (.xml)" };

    juce::Label activePluginLabel;
    juce::Label statusLabel;

    juce::Array<juce::PluginDescription> filteredPlugins;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginHostView)
};
