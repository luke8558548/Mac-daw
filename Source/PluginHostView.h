#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

namespace te = tracktion;

class PluginHostView : public juce::Component,
                       private juce::ListBoxModel
{
public:
    enum class CategoryFilter { All, Instruments, AudioFx };

    PluginHostView (te::Engine& engineToUse, te::Edit& editToUse);
    ~PluginHostView() override;

    void setSelectedTrackIndex (int idx);
    void setCategoryFilter (CategoryFilter filter);
    CategoryFilter getCategoryFilter() const noexcept { return categoryFilter; }
    void openAudioSettings();
    void triggerScan();
    void openActivePluginGUI();
    void saveEditState();
    void loadEditState();
    void clearTrackExternalPlugins();

    void paint (juce::Graphics& g) override;
    void resized() override;

    std::function<void ()> onPluginChanged;

private:
    struct ScanJob
    {
        juce::String formatName;
        juce::String fileOrId;
        juce::String displayName;
        int timeoutMs = 15000;
    };

    struct ScanState
    {
        std::atomic<bool> cancel { false };
        std::atomic<bool> running { false };
        std::atomic<int> nextIndex { 0 };
        std::atomic<int> completedCount { 0 };
        std::atomic<int> foundCount { 0 };
        std::atomic<int> failedCount { 0 };
        std::vector<ScanJob> jobs;
        std::thread coordinatorThread;
    };

    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem (int rowNumber, juce::Graphics& g,
                           int width, int height, bool rowIsSelected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;

    // Actions
    void toggleScanPlugins();
    void startAsyncScan();
    void stopAsyncScan();
    void clearBlacklist();
    void saveKnownPluginList();
    void rebuildRoleAndVibePills();
    void refreshFilteredList();
    void loadSelectedPlugin();
    void toggleTransport();
    void setStatus (const juce::String& text);
    te::AudioTrack* getTestTrack();
    te::ExternalPlugin::Ptr getActiveExternalPlugin();

    te::Engine& engine;
    te::Edit& edit;
    int selectedTrackIdx = 0;
    CategoryFilter categoryFilter = CategoryFilter::All;
    juce::String selectedRoleFilter = "All";
    juce::String selectedVibeFilter = "All";
    bool dedupeFormats = true;

    juce::File deadMansPedalFile;
    juce::File pluginListFile;
    juce::File stateSnapshotFile;
    juce::File scanTempDir;

    std::unique_ptr<ScanState> scanState;
    int unsavedScanUpdates = 0;

    juce::TextButton scanButton           { "Scan AU + VST3" };
    juce::TextButton clearBlacklistButton { "Clear Skipped" };
    juce::TextButton filterAllBtn         { "All" };
    juce::TextButton filterInstBtn        { "Instruments" };
    juce::TextButton filterFxBtn          { "Audio FX" };
    juce::TextButton dedupeBtn            { "Best (No Dupes)" };
    juce::TextButton audioSetButton       { "Audio Device..." };
    juce::TextButton playButton           { "Play / Stop" };
    juce::TextEditor searchBox;
    juce::OwnedArray<juce::TextButton> roleFilterBtns;
    juce::OwnedArray<juce::TextButton> vibeFilterBtns;
    juce::ListBox pluginListBox           { "Plugins", this };

    juce::TextButton loadButton           { "Load on Track 1" };
    juce::TextButton guiButton            { "Open Plugin GUI" };
    juce::TextButton saveStateButton      { "Save State (.xml)" };
    juce::TextButton loadStateButton      { "Load State (.xml)" };

    juce::Label activePluginLabel;
    juce::Label statusLabel;

    juce::Array<juce::PluginDescription> filteredPlugins;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginHostView)
};
