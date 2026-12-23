#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TimelineView.h"
#include "InspectorView.h"
#include "PlayView.h"
#include "PianoRollView.h"
#include "MixerView.h"
#include "PluginHostView.h"
#include "LibraryView.h"
#include "SmartControlsView.h"
#include "MidiFxPlugin.h"
#include "TunerCard.h"
#include "TabLogicUIBehaviour.h"

#include <atomic>
#include <set>

namespace te = tracktion;

class MainComponent : public juce::Component,
                      public juce::MenuBarModel,
                      private juce::AudioIODeviceCallback,
                      private juce::Timer
{
public:
    enum class BottomPane { None, PianoRoll, SmartControls, Mixer, Play, Plugins, Library };

    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    bool keyPressed (const juce::KeyPress& key) override;
    bool keyStateChanged (bool isKeyDown) override;

    // Native macOS MenuBarModel (File | Edit | Track | View | Transport | Plugins)
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu   getMenuForIndex (int topLevelMenuIndex, const juce::String& menuName) override;
    void              menuItemSelected (int menuItemID, int topLevelMenuIndex) override;

    // Public helpers (also verified by SelfTest)
    void selectTrack (int trackIdx);
    void addNewTrack();
    void toggleInspector();
    void setBottomPane (BottomPane pane);
    void toggleBottomPane (BottomPane pane);
    void toggleCycle();
    void toggleClick();
    void toggleMusicalTyping();
    void adjustBpm (double delta);
    void setBpm (double newBpm);
    double getBpm() const;
    void sendMidiPanic();
    bool captureRecentMidiNotes();
    int  getSelectedTrackIndex() const noexcept { return selectedTrackIdx; }
    bool isInspectorVisible() const noexcept    { return showInspector; }
    bool isMusicalTypingEnabled() const noexcept{ return musicalTypingEnabled; }
    BottomPane getBottomPane() const noexcept   { return activeBottomPane; }

private:
    struct DockSplitter : public juce::Component
    {
        std::function<void (int deltaY)> onDragDelta;
        int startScreenY = 0;

        DockSplitter()
        {
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour (TabLogicTheme::kHeaderBg);
            g.fillRect (b);
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.55f));
            g.fillRoundedRectangle (b.getCentreX() - 24.0f, b.getCentreY() - 1.5f, 48.0f, 3.0f, 1.5f);
        }

        void mouseDown (const juce::MouseEvent& e) override { startScreenY = e.getScreenY(); }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            const int dy = e.getScreenY() - startScreenY;
            startScreenY = e.getScreenY();
            if (onDragDelta && dy != 0)
                onDragDelta (dy);
        }
    };

    // AudioIODeviceCallback — taps live mono input into TunerCard (zeros output!)
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    void timerCallback() override;
    void routeMidiInputsToSelectedTrack();
    void releaseAllMusicalTypingNotes();
    void updateToolbarStates();
    void onRewindToStart();
    void onPlayToggle();
    void onRecordToggle();
    void onSaveAndSync();
    void onPullTabletMix();
    void onImportMediaFile();
    void onBounceMixToWav();
    void openEqWindow (int trackIdx);
    void showInlineBpmEditor();
    void showKeySignatureMenu();
    juce::Rectangle<int> getLcdBpmBounds() const;
    juce::Rectangle<int> getLcdKeyBounds() const;
    juce::Rectangle<int> getLcdPosBounds() const;

    TabLogicLookAndFeel lookAndFeel;
    te::Engine engine { "TabLogicDAW", std::make_unique<TabLogicUIBehaviour>(), nullptr };
    std::unique_ptr<te::Edit> edit;
    std::atomic<double> audioSampleRate { 48000.0 };

    // Clean, minimal Logic Pro Control Bar (secondary commands live in native macOS Menu Bar!)
    juce::TextButton inspToggleBtn { "Insp" };
    juce::TextButton editToggleBtn { "Edit" };
    juce::TextButton mixToggleBtn  { "Mix" };
    juce::TextButton playToggleBtn { "Play" };

    // Center Transport + wide recessed Logic Pro LCD
    juce::TextButton rewindBtn   { "|<" };
    juce::TextButton playBtn     { "Play" };
    juce::TextButton recBtn      { "Rec" };
    juce::TextButton cycleBtn    { "Cycle" };
    juce::TextButton clickBtn    { "Click" };
    juce::Rectangle<int> lcdBounds;

    // Right utilities (clean & breathable!)
    TunerCard tunerCard;
    juce::TextButton saveSyncBtn { "Sync" };

    // Bottom Dock header
    juce::Rectangle<int> dockHeaderBounds;
    juce::Label dockTitleLabel;
    juce::TextButton dockHideBtn { "Hide" };
    DockSplitter dockSplitter;

    // Status bar
    juce::Label syncStatusLabel;
    juce::Label shortcutHintLabel;

    // Workspace panes
    std::unique_ptr<InspectorView>     inspectorView;
    std::unique_ptr<TimelineView>      timelineView;
    std::unique_ptr<PianoRollView>     pianoRollView;
    std::unique_ptr<SmartControlsView> smartControlsView;
    std::unique_ptr<MixerView>         mixerView;
    std::unique_ptr<PlayView>          playView;
    std::unique_ptr<PluginHostView>    pluginHostView;
    std::unique_ptr<LibraryView>       libraryView;
    std::unique_ptr<juce::FileChooser> activeFileChooser;

    // Musical Typing & Capture Recording state (Logic Pro Cmd+K & Shift+R)
    struct CapturedMidiNote { int note; int velocity; double timeSec; };
    bool musicalTypingEnabled = false;
    int  musicalTypingOctave = 4; // C4 = MIDI 60
    std::set<int> heldTypingNotes;
    std::vector<CapturedMidiNote> recentLiveNotes;
    te::MPESourceID typingMidiSourceId = te::createUniqueMPESourceID();
    juce::String selectedMidiInputName = "All MIDI Ins";

    // Logic Pro LCD drag-tempo / drag-playhead / inline BPM edit state
    enum class LcdDragMode { None, DragBpm, DragPlayhead };
    LcdDragMode lcdDragMode = LcdDragMode::None;
    int lcdDragStartY = 0;
    double lcdDragStartVal = 120.0;
    bool lcdDragMoved = false;
    std::unique_ptr<juce::TextEditor> bpmInlineEditor;
    juce::String currentMusicalKey = "G major";

    int selectedTrackIdx = 0;
    bool showInspector = true;
    BottomPane activeBottomPane = BottomPane::PianoRoll;
    float bottomDockRatio = 0.42f;
    juce::File syncRootDir;
    juce::String currentSongName = "Sample_Session";

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
