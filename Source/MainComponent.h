#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TimelineView.h"
#include "InspectorView.h"
#include "MidiControllerView.h"
#include "PianoRollView.h"
#include "MixerView.h"
#include "PluginHostView.h"
#include "SmartControlsView.h"
#include "MidiFxPlugin.h"
#include "NewTrackDialog.h"
#include "MusicalTypingWindow.h"
#include "TunerCard.h"
#include "TabLogicUIBehaviour.h"
#include "AiAssistantView.h"
#include "SampleBrowserView.h"
#include "StudioToStageExporter.h"
#include "AudioEditorView.h"
#include "MasteringSuiteView.h"
#include "LiveStageRigSerializer.h"
#include "StudioWelcomeOverlay.h"
#include "ClickSettings.h"
#include "StudioRemoteServer.h"
#include "StudioMidiMapper.h"

#include <atomic>
#include <set>

namespace te = tracktion;

class MainComponent : public juce::Component,
                      public juce::MenuBarModel,
                      public juce::DragAndDropContainer,
                      private juce::AudioIODeviceCallback,
                      private juce::MidiInputCallback,
                      private juce::ValueTree::Listener,
                      private juce::Timer
{
public:
    enum class BottomPane { None, PianoRoll, AudioEditor, SmartControls, Mixer, Play, Plugins, Mastering, AiStudio };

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
    void showNewTrackDialog();
    void toggleInspector();
    void setBottomPane (BottomPane pane);
    void toggleBottomPane (BottomPane pane);
    void toggleSmartEditor();
    void toggleCycle();
    void toggleClick();
    void toggleCountIn();
    void setCountInMode (te::Edit::CountIn mode);
    void toggleLowLatencyMode();
    void toggleMusicalTyping();
    bool isCountInEnabled() const;
    bool isLowLatencyModeEnabled() const noexcept { return lowLatencyMode; }
    void adjustBpm (double delta);
    void setBpm (double newBpm);
    double getBpm() const;
    void sendMidiPanic();
    bool captureRecentMidiNotes();
    void newProject (const juce::String& name = {});
    void loadVisualAuditSession();
    void enableVisualAuditLoopAndIo()
    {
        if (edit != nullptr)
        {
            const double spb = 4.0 * (60.0 / juce::jmax (20.0, getBpm()));
            edit->getTransport().setLoopRange ({ te::TimePosition::fromSeconds (1.0 * spb),
                                                 te::TimePosition::fromSeconds (5.0 * spb) });
            edit->getTransport().looping = true;
        }
        if (timelineView != nullptr && ! timelineView->isInlineIoColumnsVisible())
            timelineView->toggleInlineIoColumns();
    }
    void createProjectFromTemplate (StudioWelcomeOverlay::TemplateId tpl);
    void openWelcomeHub();
    void showWelcomeHubIfEnabled();
    void triggerJarvisLogicMigration (const juce::String& songNameOrPath, bool autoStart = true);
    void requestCloseWithSavePrompt (std::function<void()> onConfirmQuit);
    bool isSessionDirty() const noexcept { return hasUnsavedChanges; }
    void markSessionClean();
    bool openSessionPackage (const juce::File& packageDir);
    std::vector<juce::File> getRecentSessions() const;
    juce::String getCurrentSongName() const noexcept { return currentSongName; }
    int  getSelectedTrackIndex() const noexcept { return selectedTrackIdx; }
    bool isInspectorVisible() const noexcept    { return showInspector; }
    bool isMusicalTypingEnabled() const noexcept{ return musicalTypingEnabled; }
    bool isMusicalTypingWindowOpen() const noexcept { return musicalTypingWindow != nullptr && musicalTypingWindow->isVisible(); }
    BottomPane getBottomPane() const noexcept   { return activeBottomPane; }

private:
    /** Crisp vector icon button for Logic Pro–grade Control Bar & Transport. */
    struct StudioIconButton : public juce::Button
    {
        enum class Icon { Inspector, PianoRoll, SmartControls, Mixer, MidiDin, AiSparkle, Rewind, Play, Record, CaptureMidi, Cycle, CountIn, Metronome };

        Icon icon;
        juce::Colour activeColour = TabLogicTheme::kMenuActive;
        bool isPlayingState = false;
        std::function<void ()> onRightClick;

        StudioIconButton (const juce::String& name, Icon ic, juce::Colour onCol = TabLogicTheme::kMenuActive)
            : juce::Button (name), icon (ic), activeColour (onCol)
        {
            setTooltip (name);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu() && onRightClick)
            {
                onRightClick();
                return;
            }
            juce::Button::mouseDown (e);
        }

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            auto b = getLocalBounds().toFloat().reduced (1.0f);
            const bool active = getToggleState();

            juce::Colour bg = active ? activeColour : TabLogicTheme::kPanelBg;
            if (down) bg = bg.brighter (0.16f);
            else if (highlighted) bg = bg.brighter (0.08f);

            juce::ColourGradient grad (bg.brighter (0.09f), b.getX(), b.getY(),
                                       bg.darker (0.10f),   b.getX(), b.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (b, 5.0f);

            g.setColour (juce::Colours::white.withAlpha (active ? 0.14f : 0.06f));
            g.drawHorizontalLine (static_cast<int> (b.getY() + 1.0f), b.getX() + 3.0f, b.getRight() - 3.0f);

            g.setColour (active ? activeColour.brighter (0.35f).withAlpha (0.85f)
                                : TabLogicTheme::kCreamText.withAlpha (0.15f));
            g.drawRoundedRectangle (b, 5.0f, 0.9f);

            const float cx = b.getCentreX();
            const float cy = b.getCentreY();
            const juce::Colour fg = active ? TabLogicTheme::kCreamText : TabLogicTheme::kCreamText.withAlpha (0.82f);

            switch (icon)
            {
                case Icon::Inspector:
                {
                    g.setColour (fg);
                    g.drawRoundedRectangle (cx - 7.5f, cy - 5.5f, 15.0f, 11.0f, 2.0f, 1.3f);
                    g.fillRect (cx - 7.5f, cy - 5.5f, 5.0f, 11.0f);
                    break;
                }
                case Icon::PianoRoll:
                {
                    // Unmistakable Logic-style Piano Keys + MIDI Notes icon!
                    g.setColour (fg);
                    g.drawRoundedRectangle (cx - 8.0f, cy - 5.5f, 16.0f, 11.0f, 2.0f, 1.25f);
                    // Mini vertical piano keyboard strip on left
                    g.fillRect (cx - 8.0f, cy - 5.5f, 4.2f, 11.0f);
                    g.setColour (bg);
                    g.fillRect (cx - 8.0f, cy - 2.6f, 2.5f, 1.4f);
                    g.fillRect (cx - 8.0f, cy + 1.0f, 2.5f, 1.4f);
                    // Crisp horizontal MIDI note bars on right
                    g.setColour (fg);
                    g.fillRoundedRectangle (cx - 2.4f, cy - 3.0f, 5.2f, 2.2f, 0.8f);
                    g.fillRoundedRectangle (cx + 1.0f, cy + 0.8f, 5.5f, 2.2f, 0.8f);
                    break;
                }
                case Icon::SmartControls:
                {
                    juce::Path arc;
                    arc.addCentredArc (cx, cy + 0.5f, 6.0f, 6.0f, 0.0f,
                                       juce::MathConstants<float>::pi * 1.25f,
                                       juce::MathConstants<float>::pi * 2.75f, true);
                    g.setColour (fg);
                    g.strokePath (arc, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    g.drawLine (cx, cy + 0.5f, cx + 3.2f, cy - 3.2f, 1.6f);
                    break;
                }
                case Icon::Mixer:
                {
                    g.setColour (fg);
                    const float xs[3]  = { cx - 5.0f, cx, cx + 5.0f };
                    const float kys[3] = { cy - 2.0f, cy + 2.0f, cy - 1.0f };
                    for (int i = 0; i < 3; ++i)
                    {
                        g.drawLine (xs[i], cy - 5.5f, xs[i], cy + 5.5f, 1.2f);
                        g.fillRect (xs[i] - 2.0f, kys[i] - 1.5f, 4.0f, 3.0f);
                    }
                    break;
                }
                case Icon::MidiDin:
                {
                    // Crisp 5-pin MIDI hardware DIN connector icon!
                    g.setColour (fg);
                    g.drawEllipse (cx - 6.0f, cy - 6.0f, 12.0f, 12.0f, 1.3f);
                    static constexpr float px[5] = { -3.2f, -2.0f, 0.0f, 2.0f, 3.2f };
                    static constexpr float py[5] = {  0.5f, -2.2f, -3.2f, -2.2f, 0.5f };
                    for (int i = 0; i < 5; ++i)
                        g.fillEllipse (cx + px[i] - 0.9f, cy + py[i] - 0.9f, 1.8f, 1.8f);
                    break;
                }
                case Icon::AiSparkle:
                {
                    // 4-point luminous AI studio star + mini satellite sparkle
                    juce::Path star;
                    star.startNewSubPath (cx, cy - 6.2f);
                    star.quadraticTo (cx, cy, cx + 6.2f, cy);
                    star.quadraticTo (cx, cy, cx, cy + 6.2f);
                    star.quadraticTo (cx, cy, cx - 6.2f, cy);
                    star.quadraticTo (cx, cy, cx, cy - 6.2f);
                    star.closeSubPath();
                    g.setColour (active ? TabLogicTheme::kLcdText : juce::Colour (0xff5cd4f2));
                    g.fillPath (star);
                    g.fillEllipse (cx + 3.8f, cy - 5.2f, 2.2f, 2.2f);
                    break;
                }
                case Icon::CountIn:
                {
                    // Iconic Logic Pro "1234" Count-In badge!
                    g.setColour (active ? TabLogicTheme::kCreamText : fg);
                    g.setFont (TabLogicTheme::lcdFont (9.2f));
                    g.drawText ("1234", getLocalBounds(), juce::Justification::centred);
                    break;
                }
                case Icon::Rewind:
                {
                    g.setColour (fg);
                    g.fillRect (cx - 6.0f, cy - 5.0f, 2.0f, 10.0f);
                    juce::Path tri;
                    tri.addTriangle (cx + 5.5f, cy - 5.0f, cx + 5.5f, cy + 5.0f, cx - 3.0f, cy);
                    g.fillPath (tri);
                    break;
                }
                case Icon::Play:
                {
                    g.setColour (TabLogicTheme::kCreamText);
                    if (isPlayingState)
                    {
                        g.fillRoundedRectangle (cx - 4.5f, cy - 4.5f, 9.0f, 9.0f, 1.5f);
                    }
                    else
                    {
                        juce::Path tri;
                        tri.addTriangle (cx - 4.5f, cy - 5.5f, cx - 4.5f, cy + 5.5f, cx + 6.0f, cy);
                        g.fillPath (tri);
                    }
                    break;
                }
                case Icon::Record:
                {
                    g.setColour (active ? TabLogicTheme::kCreamText : TabLogicTheme::kRecordRed);
                    g.fillEllipse (cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);
                    break;
                }
                case Icon::Cycle:
                {
                    // Clean Logic Pro double-arrow Cycle Loop symbol
                    g.setColour (active ? TabLogicTheme::kForestBg.darker (0.2f) : TabLogicTheme::kAmberTape);
                    juce::Path p;
                    p.startNewSubPath (cx - 6.0f, cy + 0.5f);
                    p.lineTo (cx - 6.0f, cy - 3.2f);
                    p.lineTo (cx + 4.2f, cy - 3.2f);
                    p.startNewSubPath (cx + 6.0f, cy - 0.5f);
                    p.lineTo (cx + 6.0f, cy + 3.2f);
                    p.lineTo (cx - 4.2f, cy + 3.2f);
                    g.strokePath (p, juce::PathStrokeType (1.55f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    juce::Path a1, a2;
                    a1.addTriangle (cx + 3.0f, cy - 5.8f, cx + 7.2f, cy - 3.2f, cx + 3.0f, cy - 0.6f);
                    a2.addTriangle (cx - 3.0f, cy + 0.6f, cx - 7.2f, cy + 3.2f, cx - 3.0f, cy + 5.8f);
                    g.fillPath (a1);
                    g.fillPath (a2);
                    break;
                }
                case Icon::CaptureMidi:
                {
                    // Iconic Logic Pro Capture MIDI symbol (pulsing ring + center dot inside brackets!)
                    const auto col = active ? TabLogicTheme::kAmberTape : fg;
                    g.setColour (col);
                    g.drawEllipse (cx - 5.5f, cy - 5.5f, 11.0f, 11.0f, 1.4f);
                    g.setColour (active ? TabLogicTheme::kRecordRed.brighter (0.15f) : col);
                    g.fillEllipse (cx - 2.3f, cy - 2.3f, 4.6f, 4.6f);
                    break;
                }
                case Icon::Metronome:
                {
                    g.setColour (fg);
                    juce::Path body;
                    body.startNewSubPath (cx - 5.5f, cy + 5.5f);
                    body.lineTo (cx - 2.2f, cy - 5.5f);
                    body.lineTo (cx + 2.2f, cy - 5.5f);
                    body.lineTo (cx + 5.5f, cy + 5.5f);
                    body.closeSubPath();
                    g.strokePath (body, juce::PathStrokeType (1.35f));
                    g.setColour (active ? TabLogicTheme::kAmberTape : fg);
                    g.drawLine (cx, cy + 4.0f, cx + 3.8f, cy - 4.0f, 1.5f);
                    break;
                }
            }
        }
    };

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

    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;
    void openDetachedMixerWindow();
    void handleMasteringAssistantAction (int actionId);
    void openCommandPalette();
    void openQuickTrackJump();
    void saveAsStudioTemplate();
    void showStudioRemoteInfoDialog();
    void publishStudioRemoteSnapshot();
    void handleStudioRemoteCommand (const StudioRemoteServer::ParsedCommand& pc);
    void handleTouchLanMixImport (const juce::String& jsonBody);
    void setFocusMode (int modeIndex); // 0=WRITE, 1=MIX, 2=MASTER
    void loadReferenceTrack();
    void toggleReferenceAB();
    void timerCallback() override;
    void routeMidiInputsToSelectedTrack();
    void releaseAllMusicalTypingNotes();
    void syncMusicalTypingWindow();
    void updateToolbarStates();
    void onRewindToStart();
    void onPlayToggle();
    void onRecordToggle();
    void finishRecordingAndApplyOverlapMode();
    void showRecordModePopupMenu();
    void onOpenProject();
    void onSaveAndSync();
    void onSaveProjectAs();
    void onRevertToSaved();
    void onPullTabletMix();
    void onImportMediaFile();
    void onImportLogicProject();
    void onAutoMigrateLogicProject (const juce::File& preselectedLogicx = {}, bool autoStart = false);
    void onBounceMixToWav();
    void onBounceTrackInPlace (te::Clip* singleClip = nullptr);
    void onExportAllStems (bool includeTrackFx);
    void onExportMidiFile (bool onlySelectedTrack);
    void onCollectAllAndSave();
    void checkCrashRecoveryOnLaunch();
    void buildWorkspaceViews();
    void destroyWorkspaceViews();
    void recordRecentSession (const juce::File& packageDir);
    void clearRecentSessions();
    void updateWindowTitle();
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
    std::atomic<float>  liveAudioInputPeak { 0.0f };

    // Flagship Vector Control Bar (Logic Pro segmented trays!)
    StudioIconButton inspToggleBtn  { "Inspector (I)",             StudioIconButton::Icon::Inspector,     TabLogicTheme::kMenuActive };
    StudioIconButton editToggleBtn  { "Editor (E)",                StudioIconButton::Icon::PianoRoll,     TabLogicTheme::kMenuActive };
    StudioIconButton smartToggleBtn { "Smart Controls (B)",        StudioIconButton::Icon::SmartControls, TabLogicTheme::kMenuActive };
    StudioIconButton mixToggleBtn   { "Mixer Console (X)",         StudioIconButton::Icon::Mixer,         TabLogicTheme::kMenuActive };
    StudioIconButton playToggleBtn  { "MIDI Keys, Pedals & Learn", StudioIconButton::Icon::MidiDin,       TabLogicTheme::kPlaySurfaceBdr };
    StudioIconButton aiToggleBtn    { "AI Studio & Ozone 12 Master", StudioIconButton::Icon::AiSparkle,   juce::Colour (0xff275d73) };

    // Center Hardware Transport + 3-Zone Studio LCD (Rew | Play | Rec | Capture MIDI | Cycle | 1234 | Click)
    StudioIconButton rewindBtn      { "Return to Bar 1 (Return)",                      StudioIconButton::Icon::Rewind,      TabLogicTheme::kMenuActive };
    StudioIconButton playBtn        { "Play / Stop (Space)",                           StudioIconButton::Icon::Play,        TabLogicTheme::kPlayBtnTop };
    StudioIconButton recBtn         { "Record (R)",                                    StudioIconButton::Icon::Record,      TabLogicTheme::kRecordRed };
    StudioIconButton captureMidiBtn { "Capture Recent MIDI (Shift+R) - Always Listening!", StudioIconButton::Icon::CaptureMidi, TabLogicTheme::kAmberTape.darker (0.25f) };
    StudioIconButton cycleBtn       { "Cycle / Loop (C)",                              StudioIconButton::Icon::Cycle,       TabLogicTheme::kAmberTape };
    StudioIconButton countInBtn     { "Count-In 1234 (Shift+K, right-click for bars)", StudioIconButton::Icon::CountIn,     TabLogicTheme::kPlaySurfaceBdr };
    StudioIconButton clickBtn       { "Metronome Click (K) - Right-click for Click Settings", StudioIconButton::Icon::Metronome, TabLogicTheme::kForestAccent };
    juce::Rectangle<int> leftTrayBounds, transportTrayBounds, lcdBounds;
    te::Edit::CountIn preferredCountIn = te::Edit::CountIn::oneBar;

    // Right utilities (Workspace Focus Mode: WRITE | MIX | MASTER + Ref A/B + Tuner + Sync)
    juce::TextButton focusWriteBtn  { "Write" };
    juce::TextButton focusMixBtn    { "Mix" };
    juce::TextButton focusMasterBtn { "Master" };
    juce::TextButton lowLatencyBtn  { "LL" };
    juce::TextButton refAbBtn       { "Ref A/B" };
    juce::TextButton samplesBtn     { "Samples" };
    int activeFocusMode = 0; // 0=Write, 1=Mix, 2=Master
    TunerCard tunerCard;
    juce::TextButton saveSyncBtn { "Sync" };

    // Studio One-style Reference Track A/B engine (bypasses Master Ozone chain cleanly!)
    juce::AudioBuffer<float> refAudioBuffer;
    double refSourceSampleRate = 44100.0;
    double refReadPos = 0.0;
    juce::String refTrackName;
    juce::SpinLock refLock;
    std::atomic<bool> refAbActive { false };
    float savedMasterVolBeforeRef = 0.0f;

    // Logic Pro Bottom Dock Tab Strip (Editor | Audio | Smart | Mixer | MIDI | Master | AI Studio)
    juce::Rectangle<int> dockHeaderBounds;
    std::array<juce::Rectangle<int>, 7> dockTabRects;
    juce::Label dockTitleLabel;
    juce::TextButton dockHideBtn { "X" };
    DockSplitter dockSplitter;

    // Status bar
    juce::Label syncStatusLabel;
    juce::TextButton cmdPaletteBtn   { "Cmd+Shift+P  Quick Actions" };
    juce::TextButton quickAiBtn      { "Jarvis  Hold `" };
    juce::TextButton mixWatchdogBtn  { "MIX OK" };
    juce::TextButton jarvisStatusBtn { "Jarvis Ready" };
    ProsodyJarvisOrb jarvisOrb;
    std::unique_ptr<StudioQuickCopilotBar> quickCopilotBar;
    juce::Label shortcutHintLabel;
    juce::Rectangle<int> focusTrayBounds;
    te::LevelMeasurer* boundMasterMeasurer = nullptr;
    te::LevelMeasurer::Client masterMeterClient;
    float masterMeterDbL = -60.0f;
    float masterMeterDbR = -60.0f;
    StudioRemoteServer studioRemoteServer;
    std::map<te::LevelMeasurer*, std::unique_ptr<te::LevelMeasurer::Client>> remoteTrackMeters;
    int remoteSnapTickCounter = 0;
    juce::TooltipWindow tooltipWindow { this, 480 };

    // Workspace panes
    std::unique_ptr<InspectorView>     inspectorView;
    std::unique_ptr<TimelineView>      timelineView;
    std::unique_ptr<PianoRollView>     pianoRollView;
    std::unique_ptr<AudioEditorView>   audioEditorView;
    std::unique_ptr<SmartControlsView> smartControlsView;
    std::unique_ptr<MixerView>          mixerView;
    std::unique_ptr<MidiControllerView> midiControlView;
    std::unique_ptr<PluginHostView>     pluginHostView;
    std::unique_ptr<MasteringSuiteView> masteringSuiteView;
    std::unique_ptr<AiAssistantView>    aiAssistantView;
    std::unique_ptr<SampleBrowserView>  sampleBrowserView;
    bool sampleBrowserVisible = false;
    bool jarvisPushToTalkActive = false;
    std::unique_ptr<StudioWelcomeOverlay> welcomeOverlay;
    std::unique_ptr<juce::FileChooser> activeFileChooser;
    std::vector<juce::File>            cachedRecentSessions;

    // Musical Typing & Always-On Hardware Capture Recording state (Logic Pro Cmd+K & Shift+R)
    struct CapturedMidiNote { int note; int velocity; double timeSec; bool isNoteOn = true; };
    struct HwMixerCcEvent   { int trackIdx = 0; int kind = 0; int value = 0; }; // kind: 0=Vol, 1=Pan, 2=Send1, 3=Send2
    bool musicalTypingEnabled = false;
    int  musicalTypingOctave = 4; // C4 = MIDI 60
    int  musicalTypingVelocity = 104;
    std::set<int> heldTypingNotes;
    std::vector<CapturedMidiNote> recentLiveNotes;
    juce::SpinLock hwCaptureLock;
    std::vector<CapturedMidiNote> hwCapturePending;
    juce::SpinLock hwMixerCcLock;
    std::vector<HwMixerCcEvent> hwMixerCcPending;
    void autoConnectLaunchControlXl();
    void openMidiMapperWindow();
    StudioMidiMapEngine studioMidiMapper;
    std::unique_ptr<juce::DocumentWindow> midiMapperWindow;
    void duplicateSelectedTrack();
    void deleteSelectedTrack();
    void toggleZoomToFit();
    bool zoomToFitActive = false;
    double savedZoomVisibleBars = 12.0;
    double savedZoomScrollSec = 0.0;
    te::MPESourceID typingMidiSourceId = te::createUniqueMPESourceID();
    juce::String selectedMidiInputName = "All MIDI Ins";
    std::unique_ptr<MusicalTypingWindow> musicalTypingWindow;
    std::unique_ptr<juce::DocumentWindow> detachedMixerWindow;

    // Logic Pro LCD drag-tempo / drag-playhead / inline BPM edit state
    enum class LcdDragMode { None, DragBpm, DragPlayhead };
    LcdDragMode lcdDragMode = LcdDragMode::None;
    int lcdDragStartY = 0;
    double lcdDragStartVal = 120.0;
    bool lcdDragMoved = false;
    std::unique_ptr<juce::TextEditor> bpmInlineEditor;
    juce::String currentMusicalKey = "G major";

    void valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& prop) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override;
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override;
    void attachDirtyListener();
    void detachDirtyListener();
    void onOpenLogicPluginMapper();

    int selectedTrackIdx = 0;
    bool showInspector = true;
    bool quitPromptOpen = false;
    bool hasUnsavedChanges = false;
    bool suppressDirtyTracking = false;
    juce::ValueTree observedEditState;
    bool lowLatencyMode = false;
    bool returnToLocateAfterRec = true;
    double lastRecordStartSec = 0.0;
    int autoBackupTickCounter = 0;
    juce::Array<juce::File> cachedBackups;
    std::vector<te::ExternalPlugin::Ptr> llmBypassedPlugins;
    BottomPane activeBottomPane = BottomPane::PianoRoll;
    float bottomDockRatio = 0.46f;
    juce::File syncRootDir;
    juce::String currentSongName = "Untitled";

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
