#include "MainComponent.h"
#include "LogicProjectImporter.h"
#include "LogicPluginMapperDialog.h"
#include "LogicMigrationBridge.h"
#include "ArrangementMarkers.h"
#include "AudioHardwareProfiles.h"
#include "ProsodyPluginRacks.h"
#include "SessionSync.h"
#include "SampleProject.h"
#include "EqWindow.h"
#include "AudioTakesAndFades.h"
#include "TrackFreezeEngine.h"
#include "TrackVersions.h"
#include "ProsodyModulatorPlugin.h"
#include "MelodyneAraIntegration.h"
#include "StudioProWorkflows.h"
#include "TrackIcons.h"
#include "ProStudioDsp.h"
#include "ProLogicBeaters.h"
#include "DrumSequencerView.h"

#include <array>
#include <cmath>

namespace
{
    enum MenuCmd
    {
        // File (Logic Pro exact File menu structure!)
        kFileNewProject = 100,
        kFileWelcomeHub,
        kFileNewTrack,
        kFileOpen,
        kFileCloseProject,
        kFileSaveSync,
        kFileSaveAs,
        kFileCollectAllSave,
        kFileRevertSaved,
        kFileImportMedia,
        kFileImportLogic,
        kFileAutoMigrateLogic,
        kFileMapLogicPlugins,
        kFilePullMix,
        kFileBounceWav,
        kFileExportStemsWet,
        kFileExportStemsDry,
        kFileExportMidiAll,
        kFileExportMidiTrack,
        kFileSendToLive,
        kFileStudioNotes,
        kFileAudioPool,
        kFileSaveTemplate,
        kFileRevealSync,
        kFileAudioSettings,
        kFileRigAuto,
        kFileRigHomeClarett,
        kFileRigChurchBehringer,
        kFileRigBuiltIn,
        kFileInputsMono,
        kFileInputsStereo,
        kFileRemapInputs,
        kFileClearRecent,
        kFileTemplateHomeClarett,
        kFileTemplateChurchBehringer,
        kFileRecentBase = 140,
        kFileBackupBase = 180,
        // Edit
        kEditUndo = 200,
        kEditRedo,
        kEditUndoHistory,
        kEditStripSilence,
        kEditTabTransient,
        kEditNormalizeClip,
        kEditSelectAllNotes,
        kEditSplitAtPlayhead,
        kEditGlueClips,
        kEditTimeQuantize,
        kEditScaleQuantize,
        kEditForceLegato,
        kEditHumanizeVelocity,
        kEditTransposeUp,
        kEditTransposeDown,
        // Track
        kTrackNew = 300,
        kTrackNewAudio,
        kTrackNewSoftwareInst,
        kTrackDuplicate,
        kTrackDelete,
        kNavSetLocators,
        kNavZoomToFit,
        kTrackRename,
        kTrackToggleMute,
        kTrackToggleSolo,
        kTrackLoopClip,
        kTrackDuplicateClip,
        kTrackDeleteClip,
        kTrackPackTakes,
        kTrackFreezeToggle,
        kTrackBounceInPlace,
        kTrackCrossfadeAudio,
        kTrackCreateStack,
        kTrackSetupCueMix,
        kTrackToggleMono,
        kTrackToggleDim,
        kViewToggleSamples,
        kViewSpectralClash,
        kViewDrumSequencer,
        kViewQuickTrackJump,
        kTrackVersionNewEmpty,
        kTrackVersionDuplicate,
        kTrackModDuck,
        kTrackModBreathe,
        kTrackModPulse,
        kTrackModRemove,
        kTrackOpenEq,
        kTrackOpenPluginGui,
        kTrackSavePreset,
        kTrackLoadPreset,
        kTrackImportLogicStrip,
        kTrackClearPlugins,
        kTrackRackBase = 360,
        // View
        kViewToggleInspector = 400,
        kViewToggleEditor,
        kViewToggleSmartControls,
        kViewToggleMixer,
        kViewOpenMixerWindow,
        kViewTogglePlay,
        kViewTogglePlugins,
        kViewToggleAiStudio,
        kViewStudioRemoteInfo,
        kViewCommandPalette,
        kViewShortcuts,
        kViewLoadReferenceTrack,
        kViewToggleReferenceAB,
        kViewToggleAutomation,
        kViewToggleFlex,
        kViewToggleTempoTrack,
        kViewToggleSigTrack,
        kViewAddMarker,
        kViewToggleMusicalTyping,
        kViewToggleCatchPlayhead,
        kViewZoomInH,
        kViewZoomOutH,
        kViewZoomInV,
        kViewZoomOutV,
        // Transport
        kTransPlayStop = 500,
        kTransRecord,
        kTransRewind,
        kTransCycle,
        kTransClick,
        kTransClickSettings,
        kTransCountIn = 560,
        kTransCountInOff,
        kTransCountIn1Beat,
        kTransCountIn2Beats,
        kTransCountIn1Bar,
        kTransCountIn2Bars,
        kTransOverlapTakeFolder,
        kTransOverlapLayerTracks,
        kTransOverlapReplace,
        kTransReturnToLocateAfterRec,
        kTransAutoPunch,
        kTransLowLatency,
        kTransBpmUp,
        kTransBpmDown,
        // Plugins
        kPlugQuickSearch = 600,
        kPlugBrowse,
        kPlugScan,
        kPlugOpenGui,
        kPlugSaveState,
        kPlugLoadState,
        // MIDI (Logic Pro MIDI Options & Transform!)
        kMidiCaptureLast = 700,
        kMidiToggleTyping,
        kMidiPanic,
        kMidiFxArp8,
        kMidiFxArp16,
        kMidiFxChordMaj,
        kMidiFxChordMin,
        kMidiFxTranspUp,
        kMidiFxTranspDown,
        kMidiFxRemove,
        kMidiFixedVel100,
        kMidiHalfSpeed,
        kMidiDoubleSpeed,
        kMidiReverse,
        kMidiInvert,
        kMidiTranspSemiUp,
        kMidiTranspSemiDown,
        kMidiInputBase = 750
    };

    // Logic Pro Musical Typing key map (ASDFGHJK = white keys, WETYU = black keys)
    struct TypingKeyDef { int keyCode; int semitoneOffset; };
    const TypingKeyDef kMusicalTypingMap[] = {
        { 'a', 0  }, { 'w', 1  }, { 's', 2  }, { 'e', 3  },
        { 'd', 4  }, { 'f', 5  }, { 't', 6  }, { 'g', 7  },
        { 'y', 8  }, { 'h', 9  }, { 'u', 10 }, { 'j', 11 },
        { 'k', 12 }, { 'o', 13 }, { 'l', 14 }, { 'p', 15 }
    };
}

MainComponent::MainComponent()
{
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
    setLookAndFeel (&lookAndFeel);
    setWantsKeyboardFocus (true);

    // Confirmed iCloud Drive watched root (fallback to ~/Music/LukeDAW if iCloud Drive unavailable)
    auto icloudRoot = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                          .getChildFile ("Library/Mobile Documents/com~apple~CloudDocs/LukeDAW");
    syncRootDir = icloudRoot.getParentDirectory().exists()
                      ? icloudRoot
                      : juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                            .getChildFile ("Music/LukeDAW");
    syncRootDir.createDirectory();

    ProsodyAudioHardware::initialiseMultiChannelAudio (engine, 18);
    TabLogicMidiFxPlugin::registerWithEngine (engine);
    TabLogicMidiControlPlugin::registerWithEngine (engine);
    engine.getPluginManager().createBuiltInType<TabLogicMetronomePlugin>();
    engine.getPluginManager().createBuiltInType<ProsodyModulatorPlugin>();
    ProsodyProStudio::registerBuiltInPlugins (engine);
    engine.getPluginManager().createBuiltInType<ProsodyMasterAnalyzerPlugin>();

    // Start with a clean, uncluttered project (zero placeholder MIDI clips!)
    // Previous sessions remain 1-click accessible in the Welcome Hub & File -> Open Recent.
    auto editFile = syncRootDir.getChildFile (currentSongName + ".lukedaw")
                        .getChildFile ("mac_project.tracktionedit");
    editFile.getParentDirectory().createDirectory();

    edit = te::createEmptyEdit (engine, editFile);
    edit->tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).setBpm (120.0);
    if (auto mv = edit->getMasterVolumePlugin())
        mv->setVolumeDb (0.0f); // Exact 0.0 dB unity on Stereo Out (matching Logic Pro!)
    {
        NewTrackSpec keysSpec;
        keysSpec.kind = NewTrackSpec::Kind::SoftwareInstrument;
        keysSpec.count = 1;
        keysSpec.namePrefix = "Keys";
        TabLogicTrackFactory::createTracks (*edit, keysSpec);

        NewTrackSpec audSpec;
        audSpec.kind = NewTrackSpec::Kind::Audio;
        audSpec.count = 1;
        audSpec.namePrefix = "Audio";
        TabLogicTrackFactory::createTracks (*edit, audSpec);

        auto trs = TrackSendsState::getMusicalTracks (*edit);
        if (trs.size() >= 1) trs[0]->setName ("Keys");
        if (trs.size() >= 2) trs[1]->setName ("Audio 1");
    }

    // Default 4-bar Cycle loop range ready to toggle with 'C'
    const double initBpm = juce::jmax (20.0, edit->tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
    edit->getTransport().setLoopRange ({ te::TimePosition::fromSeconds (0.0),
                                         te::TimePosition::fromSeconds (16.0 * (60.0 / initBpm)) });
    edit->getTransport().ensureContextAllocated();

    // Tap live audio input into TunerCard (output channels are explicitly zeroed!)
    engine.getDeviceManager().deviceManager.addAudioCallback (this);

    buildWorkspaceViews();

    dockSplitter.onDragDelta = [this] (int dy)
    {
        const float workH = juce::jmax (240.0f, static_cast<float> (getHeight() - 56 - 24));
        bottomDockRatio = juce::jlimit (0.22f, 0.68f, bottomDockRatio - static_cast<float> (dy) / workH);
        resized();
    };
    addAndMakeVisible (dockSplitter);

    dockTitleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
    dockTitleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
    addAndMakeVisible (dockTitleLabel);

    dockHideBtn.onClick = [this] { setBottomPane (BottomPane::None); };
    addAndMakeVisible (dockHideBtn);

    // Flagship Vector Control Bar toggles (segmented Logic Pro tray!)
    inspToggleBtn.onClick  = [this] { toggleInspector(); };
    editToggleBtn.onClick  = [this] { toggleSmartEditor(); };
    smartToggleBtn.onClick = [this] { toggleBottomPane (BottomPane::SmartControls); };
    mixToggleBtn.onClick   = [this] { toggleBottomPane (BottomPane::Mixer); };
    playToggleBtn.onClick  = [this] { toggleBottomPane (BottomPane::Play); };
    aiToggleBtn.onClick    = [this] { toggleBottomPane (BottomPane::AiStudio); };

    for (auto* b : { &inspToggleBtn, &editToggleBtn, &smartToggleBtn, &mixToggleBtn, &playToggleBtn, &aiToggleBtn })
        addAndMakeVisible (*b);

    // Hardware Vector Transport
    rewindBtn.onClick = [this] { onRewindToStart(); };
    addAndMakeVisible (rewindBtn);

    playBtn.onClick = [this] { onPlayToggle(); };
    addAndMakeVisible (playBtn);

    recBtn.onClick = [this] { onRecordToggle(); };
    recBtn.onRightClick = [this] { showRecordModePopupMenu(); };
    recBtn.setTooltip ("Record (R)  |  Right-click for Overlapping Audio Mode (Take Folder / Layer to Tracks / Replace)");
    addAndMakeVisible (recBtn);

    captureMidiBtn.onClick = [this] { captureRecentMidiNotes(); };
    addAndMakeVisible (captureMidiBtn);

    // Always-on background hardware MIDI listener so Capture Recording (Shift+R) & Launch Control XL work immediately!
    engine.getDeviceManager().deviceManager.addMidiInputDeviceCallback ({}, this);
    autoConnectLaunchControlXl();

    cycleBtn.onClick = [this] { toggleCycle(); };
    addAndMakeVisible (cycleBtn);

    countInBtn.onClick = [this] { toggleCountIn(); };
    countInBtn.onRightClick = [this]
    {
        const auto cur = edit->getCountInMode();
        juce::PopupMenu m;
        m.addSectionHeader ("RECORDING COUNT-IN (LOGIC PRO)");
        m.addItem (1, "Off",           true, cur == te::Edit::CountIn::none);
        m.addItem (2, "1 Beat",        true, cur == te::Edit::CountIn::oneBeat);
        m.addItem (3, "2 Beats",       true, cur == te::Edit::CountIn::twoBeat);
        m.addItem (4, "1 Bar",         true, cur == te::Edit::CountIn::oneBar);
        m.addItem (5, "2 Bars",        true, cur == te::Edit::CountIn::twoBar);

        juce::Component::SafePointer<MainComponent> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&countInBtn), [safeThis] (int id)
        {
            if (safeThis == nullptr || id == 0) return;
            switch (id)
            {
                case 1: safeThis->setCountInMode (te::Edit::CountIn::none);    break;
                case 2: safeThis->setCountInMode (te::Edit::CountIn::oneBeat); break;
                case 3: safeThis->setCountInMode (te::Edit::CountIn::twoBeat); break;
                case 4: safeThis->setCountInMode (te::Edit::CountIn::oneBar);  break;
                case 5: safeThis->setCountInMode (te::Edit::CountIn::twoBar);  break;
                default: break;
            }
        });
    };
    addAndMakeVisible (countInBtn);

    clickBtn.onClick = [this] { toggleClick(); };
    clickBtn.onRightClick = [this]
    {
        TabLogicClick::openSettingsDialog (*edit, [this] { menuItemsChanged(); });
    };
    addAndMakeVisible (clickBtn);

    // Right Control Bar utilities: Calm Workspace Focus Mode (Write | Mix | Master) + Ref A/B + Tuner + Sync
    auto styleFocusBtn = [this] (juce::TextButton& b, int modeIdx, const juce::String& tip)
    {
        b.setTooltip (tip);
        b.onClick = [this, modeIdx] { setFocusMode (modeIdx); };
        addAndMakeVisible (b);
    };
    styleFocusBtn (focusWriteBtn,  0, "WRITE Focus: Clean arrangement + Piano Roll editor");
    styleFocusBtn (focusMixBtn,    1, "MIX Focus: Console strips, buses, sends & UAD channel strips");
    styleFocusBtn (focusMasterBtn, 2, "MASTER Focus: Stereo Out LUFS, Ozone 12 & Reference Track A/B");

    lowLatencyBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    lowLatencyBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kMutedCream);
    lowLatencyBtn.setTooltip ("Low-Latency Tracking Mode (bypasses heavy Mastering/FX plugins while recording guitars, vocals & keys)");
    lowLatencyBtn.onClick = [this] { toggleLowLatencyMode(); };
    addAndMakeVisible (lowLatencyBtn);

    refAbBtn.setTooltip ("Studio One Reference A/B: Compare your mix vs a commercial reference (bypasses Master chain)");
    refAbBtn.onClick = [this]
    {
        if (refAudioBuffer.getNumSamples() <= 0)
            loadReferenceTrack();
        else
            toggleReferenceAB();
    };
    addAndMakeVisible (refAbBtn);

    samplesBtn.setClickingTogglesState (true);
    samplesBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    samplesBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kMenuActive);
    samplesBtn.setTooltip ("Show / Hide Samples & Loops Browser (auto-scans ~/Music/Samples, Luke Drums, Splice & Favorites)");
    samplesBtn.onClick = [this]
    {
        sampleBrowserVisible = samplesBtn.getToggleState();
        if (sampleBrowserView) sampleBrowserView->setVisible (sampleBrowserVisible);
        resized();
    };
    addAndMakeVisible (samplesBtn);

    addAndMakeVisible (tunerCard);

    saveSyncBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.22f));
    saveSyncBtn.setTooltip ("Save session & sync stems/MIDI to your Prosody folder (Cmd+S)");
    saveSyncBtn.onClick = [this] { onSaveAndSync(); };
    addAndMakeVisible (saveSyncBtn);

    dockHideBtn.setTooltip ("Close bottom dock pane");

    // Bottom status bar + clickable Quick Command Palette pill
    syncStatusLabel.setText ("Prosody Studio  |  Sync: " + syncRootDir.getFullPathName(), juce::dontSendNotification);
    syncStatusLabel.setFont (TabLogicTheme::uiFont (10.5f, false));
    syncStatusLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (syncStatusLabel);

    cmdPaletteBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    cmdPaletteBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kAmberTape);
    cmdPaletteBtn.setTooltip ("Open Quick Command Palette (Cmd+Shift+P): instant search for Freeze, Focus Modes, Stems, Send to Stage & more");
    cmdPaletteBtn.onClick = [this] { openCommandPalette(); };
    addAndMakeVisible (cmdPaletteBtn);

    quickAiBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1d4659));
    quickAiBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff8ae2ff));
    quickAiBtn.setTooltip ("Open Floating Studio AI Voice & Text Copilot (Cmd+/): mix, edit audio, match timing, 80s FX");
    quickAiBtn.onClick = [this]
    {
        if (quickCopilotBar != nullptr)
        {
            if (quickCopilotBar->isVisible())
            {
                quickCopilotBar->setVisible (false);
                jarvisOrb.setActive (false);
            }
            else
            {
                quickCopilotBar->toFront (true);
                quickCopilotBar->openAndFocus();
                jarvisOrb.setActive (true, "Copilot Ready — speak or type a command");
            }
        }
    };
    addAndMakeVisible (quickAiBtn);

    jarvisOrb.onClick = [this]
    {
        if (jarvisStatusBtn.isVisible())
        {
            setBottomPane (BottomPane::AiStudio);
            if (aiAssistantView) aiAssistantView->setActiveTab (AiAssistantView::AiTab::Jarvis);
        }
        else if (quickCopilotBar != nullptr)
        {
            if (quickCopilotBar->isVisible())
            {
                quickCopilotBar->setVisible (false);
                jarvisOrb.setActive (false);
            }
            else
            {
                quickCopilotBar->toFront (true);
                quickCopilotBar->openAndFocus();
                jarvisOrb.setActive (true, "Copilot Ready — speak or type a command");
            }
        }
    };
    addAndMakeVisible (jarvisOrb);

    mixWatchdogBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    mixWatchdogBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kPlayBtnTop);
    mixWatchdogBtn.setTooltip ("Live Mix Watchdog (Church PA Mono-Safety & Clip Guard): green = clean, amber = phase issue, red = clip. Click to inspect!");
    mixWatchdogBtn.onClick = [this]
    {
        if (mixWatchdogBtn.getButtonText().contains ("OK"))
            setBottomPane (BottomPane::Mastering);
        else
        {
            setBottomPane (BottomPane::AiStudio);
            if (aiAssistantView) aiAssistantView->startMixDiagnosis();
        }
    };
    addAndMakeVisible (mixWatchdogBtn);

    jarvisStatusBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1a3e4d));
    jarvisStatusBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff8ae2ff));
    jarvisStatusBtn.setTooltip ("Jarvis Hands-Free Agent status - click to open Jarvis panel, monitor steps, or Undo");
    jarvisStatusBtn.onClick = [this]
    {
        setBottomPane (BottomPane::AiStudio);
        if (aiAssistantView) aiAssistantView->setActiveTab (AiAssistantView::AiTab::Jarvis);
    };
    addChildComponent (jarvisStatusBtn);

    quickCopilotBar = std::make_unique<StudioQuickCopilotBar>();
    quickCopilotBar->onExecutePrompt = [this] (const juce::String& p) -> juce::String
    {
        const auto low = p.toLowerCase();
        if (low.contains ("logic") && (low.contains ("migrat") || low.contains ("import") || low.contains ("convert") || low.contains ("move") || low.contains ("bounce")))
        {
            juce::String target = p;
            for (const char* w : { "please", "can you", "jarvis", "auto-migrate", "auto migrate", "migrate",
                                   "import", "convert", "move", "bounce", "from logic pro", "from logic",
                                   "logic project", "logic session", "into prosody", "to prosody", "logic" })
            {
                target = target.replace (w, " ", true);
            }
            target = target.trim();
            if (target.isNotEmpty())
            {
                const auto found = LogicMigrationBridge::findLogicProjectByNameOrPath (target);
                if (found.isDirectory())
                {
                    onAutoMigrateLogicProject (found, true);
                    return "Hands-free Logic bot started for '" + found.getFileName() + "' (Audio + MIDI + 3rd-party AU strips)!";
                }
            }
            onAutoMigrateLogicProject ({}, false);
            return "Opened Logic Pro Auto-Migration Bridge — pick your .logicx project to start hands-free migration!";
        }

        if (aiAssistantView != nullptr)
        {
            aiAssistantView->setSelectedTrackIndex (selectedTrackIdx);
            const auto reply = aiAssistantView->executeQuickPrompt (p, true);
            inspectorView->refreshFromEdit();
            if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
            if (audioEditorView) audioEditorView->refreshFromTrack();
            timelineView->repaint();
            return reply;
        }
        return {};
    };
    quickCopilotBar->onUndoRequested = [this]
    {
        if (aiAssistantView != nullptr)
        {
            aiAssistantView->triggerUndoLastAi();
            inspectorView->refreshFromEdit();
            timelineView->repaint();
        }
    };
    sampleBrowserView = std::make_unique<SampleBrowserView> (*edit);
    sampleBrowserView->onRequestClose = [this]
    {
        sampleBrowserVisible = false;
        samplesBtn.setToggleState (false, juce::dontSendNotification);
        if (sampleBrowserView) sampleBrowserView->setVisible (false);
        resized();
    };
    sampleBrowserView->onInsertSample = [this] (const juce::File& file)
    {
        if (edit == nullptr || ! file.existsAsFile()) return;
        auto tracks = TrackSendsState::getMusicalTracks (*edit);
        te::AudioTrack* targetTrack = nullptr;
        if (selectedTrackIdx >= 0 && selectedTrackIdx < tracks.size()
            && TabLogicPluginSlots::isAudioTrack (*tracks[selectedTrackIdx]))
        {
            targetTrack = tracks[selectedTrackIdx];
        }
        else
        {
            NewTrackSpec spec;
            spec.kind = NewTrackSpec::Kind::Audio;
            spec.count = 1;
            spec.namePrefix = file.getFileNameWithoutExtension().substring (0, 18);
            const int newIdx = TabLogicTrackFactory::createTracks (*edit, spec);
            tracks = TrackSendsState::getMusicalTracks (*edit);
            if (newIdx >= 0 && newIdx < tracks.size())
            {
                targetTrack = tracks[newIdx];
                selectTrack (newIdx);
            }
        }
        if (targetTrack == nullptr) return;

        const double playSec = edit->getTransport().getPosition().inSeconds();
        const te::AudioFile af (edit->engine, file);
        const double lenSec = juce::jmax (0.25, af.getLength());
        const te::ClipPosition pos { { te::TimePosition::fromSeconds (playSec), te::TimePosition::fromSeconds (playSec + lenSec) }, {} };
        if (auto clip = targetTrack->insertWaveClip (file.getFileNameWithoutExtension(), file, pos, false))
        {
            timelineView->selectClip (clip.get());
            syncStatusLabel.setText ("Dropped '" + file.getFileName() + "' onto '" + targetTrack->getName() + "' at " + juce::String (playSec, 2) + "s",
                                     juce::dontSendNotification);
            inspectorView->refreshFromEdit();
            if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
            timelineView->repaint();
        }
    };
    addChildComponent (*sampleBrowserView);

    addChildComponent (*quickCopilotBar);

    shortcutHintLabel.setText ("Space: Play | R: Rec | Shift+R: Capture MIDI | Cmd+2: Mixer Win | Cmd+K: Keys",
                               juce::dontSendNotification);
    shortcutHintLabel.setFont (TabLogicTheme::uiFont (10.0f, false));
    shortcutHintLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream.withAlpha (0.75f));
    shortcutHintLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (shortcutHintLabel);

   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (this);
   #endif

    selectTrack (0);
    setBottomPane (BottomPane::PianoRoll);
    updateToolbarStates();

    studioRemoteServer.onCommand = [this] (const StudioRemoteServer::ParsedCommand& pc)
    {
        handleStudioRemoteCommand (pc);
    };
    studioRemoteServer.onTouchMixImport = [this] (const juce::String& body)
    {
        handleTouchLanMixImport (body);
    };
    studioRemoteServer.startServer (8766);
    publishStudioRemoteSnapshot();

    checkCrashRecoveryOnLaunch();

    startTimerHz (20);
    setSize (1440, 880);
}

MainComponent::~MainComponent()
{
    stopTimer();
    const auto cmdLine = juce::JUCEApplicationBase::getCommandLineParameters();
    if (! cmdLine.contains ("--self-test") && ! cmdLine.contains ("--render-audit"))
        ProsodyCrashRecovery::markSessionClean();
    studioRemoteServer.stopServer();
    releaseAllMusicalTypingNotes();
    musicalTypingWindow.reset();
    llmBypassedPlugins.clear();
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
    engine.getDeviceManager().deviceManager.removeMidiInputDeviceCallback ({}, this);
    engine.getDeviceManager().deviceManager.removeAudioCallback (this);
    setLookAndFeel (nullptr);
    destroyWorkspaceViews();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    llmBypassedPlugins.clear();
    lowLatencyMode = false;
    edit.reset();
}

void MainComponent::destroyWorkspaceViews()
{
    detachDirtyListener();
    for (auto& kv : remoteTrackMeters)
        if (kv.first != nullptr && kv.second != nullptr)
            kv.first->removeClient (*kv.second);
    remoteTrackMeters.clear();

    if (boundMasterMeasurer != nullptr)
    {
        boundMasterMeasurer->removeClient (masterMeterClient);
        boundMasterMeasurer = nullptr;
    }
    detachedMixerWindow.reset();
    inspectorView.reset();
    timelineView.reset();
    pianoRollView.reset();
    audioEditorView.reset();
    smartControlsView.reset();
    mixerView.reset();
    midiControlView.reset();
    pluginHostView.reset();
    masteringSuiteView.reset();
    aiAssistantView.reset();
}

void MainComponent::buildWorkspaceViews()
{
    destroyWorkspaceViews();

    // Ensure our sample-accurate Studio Metronome & Master Stereo Level Meter are always installed on Stereo Out!
    edit->clickTrackEnabled = false;
    TabLogicClick::getOrCreateMetronome (*edit);
    if (auto* lm = ProsodyProStudio::ensureMasterLevelMeter (*edit))
    {
        boundMasterMeasurer = &lm->measurer;
        boundMasterMeasurer->addClient (masterMeterClient);
    }
    attachDirtyListener();
    markSessionClean();

    inspectorView      = std::make_unique<InspectorView> (*edit);
    timelineView       = std::make_unique<TimelineView> (*edit);
    pianoRollView      = std::make_unique<PianoRollView> (*edit);
    audioEditorView    = std::make_unique<AudioEditorView> (*edit);
    smartControlsView  = std::make_unique<SmartControlsView> (*edit);
    mixerView          = std::make_unique<MixerView> (*edit);
    midiControlView    = std::make_unique<MidiControllerView> (*edit);
    pluginHostView     = std::make_unique<PluginHostView> (engine, *edit);
    masteringSuiteView = std::make_unique<MasteringSuiteView> (*edit);
    aiAssistantView    = std::make_unique<AiAssistantView> (*edit);
    aiAssistantView->setSongKey (currentMusicalKey);

    auto openFilteredPlugins = [this] (int idx, TabLogicPluginSlots::SlotKind kind)
    {
        selectTrack (idx);
        pluginHostView->setCategoryFilter (kind == TabLogicPluginSlots::SlotKind::Instrument
                                               ? PluginHostView::CategoryFilter::Instruments
                                               : PluginHostView::CategoryFilter::AudioFx);
        setBottomPane (BottomPane::Plugins);
    };

    inspectorView->onOpenEqForTrack    = [this] (int idx) { openEqWindow (idx); };
    inspectorView->onOpenPluginBrowser = openFilteredPlugins;
    inspectorView->onAddTrack          = [this] { showNewTrackDialog(); };
    inspectorView->onReverseClip       = [this] (te::Clip& c) { timelineView->reverseClip (c); inspectorView->refreshFromEdit(); };
    inspectorView->onDeleteClip        = [this] { timelineView->deleteSelectedClip(); };
    inspectorView->onOpenMasteringAssistant = [this] (int actionId) { handleMasteringAssistantAction (actionId); };
    inspectorView->onBounceMix         = [this] { onBounceMixToWav(); };
    inspectorView->onMixChanged        = [this] { if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips(); smartControlsView->refreshTargets(); timelineView->repaint(); routeMidiInputsToSelectedTrack(); syncMusicalTypingWindow(); };
    inspectorView->onStatusMessage     = [this] (const juce::String& msg) { syncStatusLabel.setText (msg, juce::dontSendNotification); };

    timelineView->onTrackSelected      = [this] (int idx) { selectTrack (idx); };
    timelineView->onClipSelected       = [this] (te::Clip* c)
    {
        if (inspectorView) inspectorView->setSelectedClip (c);
        if (audioEditorView)
            audioEditorView->setTargetClip (dynamic_cast<te::WaveAudioClip*> (c));
    };
    timelineView->onOpenClipInEditor   = [this] (int idx)
    {
        selectTrack (idx);
        auto trs = TrackSendsState::getMusicalTracks (*edit);
        const bool isAud = (idx >= 0 && idx < trs.size() && TabLogicPluginSlots::isAudioTrack (*trs[idx]));
        setBottomPane (isAud ? BottomPane::AudioEditor : BottomPane::PianoRoll);
    };
    timelineView->onOpenAudioPitchEditor = [this] (int idx, int audioMode)
    {
        selectTrack (idx);
        if (audioMode == 2)
        {
            if (timelineView != nullptr) timelineView->openMelodyneOnSelectedTrack();
            return;
        }
        setBottomPane (BottomPane::AudioEditor);
        if (audioEditorView != nullptr)
        {
            audioEditorView->setSongKey (currentMusicalKey);
            const auto mode = (audioMode == 0) ? AudioEditorView::EditorMode::FlexTime
                                               : AudioEditorView::EditorMode::FlexPitch;
            audioEditorView->setEditorMode (mode);
        }
    };
    timelineView->onAddTrack           = [this] { showNewTrackDialog(); };
    timelineView->onImportAudioAtPosition = [this] (int ti, double startSec)
    {
        activeFileChooser = std::make_unique<juce::FileChooser> (
            "Import Audio File onto Track",
            juce::File::getSpecialLocation (juce::File::userMusicDirectory),
            "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.m4a");
        juce::Component::SafePointer<MainComponent> safeThis (this);
        activeFileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis, ti, startSec] (const juce::FileChooser& fc)
            {
                if (safeThis == nullptr) return;
                const auto f = fc.getResult();
                if (f.existsAsFile() && safeThis->timelineView != nullptr)
                {
                    safeThis->timelineView->importMediaFile (f, ti, startSec);
                    if (safeThis->inspectorView) safeThis->inspectorView->refreshFromEdit();
                    safeThis->syncStatusLabel.setText ("Imported " + f.getFileName(), juce::dontSendNotification);
                }
            });
    };
    timelineView->onMixChanged         = [this] { inspectorView->refreshFromEdit(); if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips(); syncMusicalTypingWindow(); };
    timelineView->onBounceClipInPlace  = [this] (te::Clip* clip) { onBounceTrackInPlace (clip); };
    timelineView->onStatusMessage      = [this] (const juce::String& msg) { syncStatusLabel.setText (msg, juce::dontSendNotification); };

    smartControlsView->onMixChanged    = [this] { inspectorView->refreshFromEdit(); if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips(); timelineView->repaint(); };

    mixerView->onTrackSelected         = [this] (int idx) { selectTrack (idx); };
    mixerView->onOpenEqForTrack        = [this] (int idx) { openEqWindow (idx); };
    mixerView->onOpenPluginBrowser     = openFilteredPlugins;
    mixerView->onPopOutMixer           = [this] { openDetachedMixerWindow(); };
    mixerView->onOpenMasteringAssistant = [this] (int actionId) { handleMasteringAssistantAction (actionId); };
    mixerView->onMixChanged            = [this] { inspectorView->refreshFromEdit(); smartControlsView->refreshTargets(); timelineView->repaint(); routeMidiInputsToSelectedTrack(); syncMusicalTypingWindow(); };

    pianoRollView->onMixChanged        = [this] { inspectorView->refreshFromEdit(); if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips(); timelineView->repaint(); };
    pianoRollView->onStatusMessage     = [this] (const juce::String& msg) { syncStatusLabel.setText (msg, juce::dontSendNotification); };

    midiControlView->onMidiInputSelected = [this] (const juce::String& name)
    {
        selectedMidiInputName = name;
        routeMidiInputsToSelectedTrack();
        syncStatusLabel.setText ("MIDI Input -> " + selectedMidiInputName, juce::dontSendNotification);
    };
    midiControlView->onMixChanged = [this]
    {
        inspectorView->refreshFromEdit();
        if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
        timelineView->repaint();
    };

    pluginHostView->onPluginChanged    = [this]
    {
        inspectorView->refreshFromEdit();
        smartControlsView->refreshTargets();
        midiControlView->refreshFromTrack();
        if (aiAssistantView) aiAssistantView->refreshState();
        mixerView->rebuildStrips();
        timelineView->repaint();
        routeMidiInputsToSelectedTrack();
    };

    aiAssistantView->onMixChanged = [this]
    {
        inspectorView->refreshFromEdit();
        smartControlsView->refreshTargets();
        if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
        if (activeBottomPane == BottomPane::AudioEditor && audioEditorView) audioEditorView->refreshFromTrack();
        timelineView->repaint();
        pianoRollView->repaint();
    };
    aiAssistantView->onStatusMessage = [this] (const juce::String& msg)
    {
        syncStatusLabel.setText (msg, juce::dontSendNotification);
    };
    aiAssistantView->onJarvisProgress = [this] (const juce::String& label, bool isRunning, bool isBackground)
    {
        jarvisOrb.setActive (isRunning || (quickCopilotBar != nullptr && quickCopilotBar->isVisible()), label);
        if (label.isEmpty())
        {
            jarvisStatusBtn.setVisible (false);
        }
        else
        {
            jarvisStatusBtn.setButtonText (label);
            jarvisStatusBtn.setColour (juce::TextButton::buttonColourId,
                                       isRunning ? (isBackground ? juce::Colour (0xff1f4f63) : TabLogicTheme::kAmberTape.darker (0.28f))
                                                 : TabLogicTheme::kPlayBtnTop.darker (0.26f));
            jarvisStatusBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kCreamText);
            jarvisStatusBtn.setVisible (true);
        }
        resized();
    };
    aiAssistantView->onWatchFocusTrack = [this] (int trackIdx, const juce::String& paneHint)
    {
        selectTrack (trackIdx);
        if (paneHint == "AudioEditor" && activeBottomPane != BottomPane::AiStudio)
            setBottomPane (BottomPane::AudioEditor);
        else if (paneHint == "Mixer" && activeBottomPane != BottomPane::AiStudio)
            setBottomPane (BottomPane::Mixer);
        inspectorView->refreshFromEdit();
        timelineView->repaint();
    };
    aiAssistantView->onOpenMasteringMeters = [this] { setBottomPane (BottomPane::Mastering); };

    audioEditorView->setSongKey (currentMusicalKey);
    audioEditorView->onReverseClip     = [this] (te::Clip& c) { timelineView->reverseClip (c); inspectorView->refreshFromEdit(); };
    audioEditorView->onOpenMelodyne    = [this]
    {
        auto trs = TrackSendsState::getMusicalTracks (*edit);
        if (! trs.isEmpty())
        {
            auto* t = trs[juce::jlimit (0, trs.size() - 1, selectedTrackIdx)];
            juce::String err;
            if (auto* mel = TabLogicPluginSlots::openOrInsertMelodyne (*edit, *t, true, &err))
            {
                inspectorView->refreshFromEdit();
                syncStatusLabel.setText ("Popped out " + mel->getName() + " on " + t->getName(), juce::dontSendNotification);
            }
            else if (err.isNotEmpty())
                syncStatusLabel.setText (err, juce::dontSendNotification);
        }
    };
    audioEditorView->onTimelineChanged = [this] { inspectorView->refreshFromEdit(); if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips(); timelineView->repaint(); };
    audioEditorView->onStatusMessage   = [this] (const juce::String& msg) { syncStatusLabel.setText (msg, juce::dontSendNotification); };

    masteringSuiteView->onOpenOzone     = [this] { handleMasteringAssistantAction (3); };
    masteringSuiteView->onOpenAiMaster  = [this] { handleMasteringAssistantAction (2); };
    masteringSuiteView->onToggleRefAb   = [this] { handleMasteringAssistantAction (6); };
    masteringSuiteView->onStatusMessage = [this] (const juce::String& msg) { syncStatusLabel.setText (msg, juce::dontSendNotification); };

    addAndMakeVisible (*inspectorView);
    addAndMakeVisible (*timelineView);
    addChildComponent (*pianoRollView);
    addChildComponent (*audioEditorView);
    addChildComponent (*smartControlsView);
    addChildComponent (*mixerView);
    addChildComponent (*midiControlView);
    addChildComponent (*pluginHostView);
    addChildComponent (*masteringSuiteView);
    addChildComponent (*aiAssistantView);
    inspectorView->setVisible (showInspector);
    dockSplitter.toFront (false);
    dockTitleLabel.toFront (false);
    dockHideBtn.toFront (false);
    if (welcomeOverlay != nullptr && welcomeOverlay->isVisible())
        welcomeOverlay->toFront (true);
}

void MainComponent::updateWindowTitle()
{
    if (auto* top = getTopLevelComponent())
        if (top != this)
            top->setName ("Prosody Studio - " + currentSongName + (hasUnsavedChanges ? " *" : ""));
}

void MainComponent::attachDirtyListener()
{
    detachDirtyListener();
    if (edit != nullptr)
    {
        observedEditState = edit->state;
        observedEditState.addListener (this);
    }
}

void MainComponent::detachDirtyListener()
{
    if (observedEditState.isValid())
    {
        observedEditState.removeListener (this);
        observedEditState = {};
    }
}

void MainComponent::markSessionClean()
{
    hasUnsavedChanges = false;
    updateWindowTitle();
}

void MainComponent::valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& prop)
{
    if (suppressDirtyTracking || hasUnsavedChanges) return;
    const auto nm = prop.toString();
    if (nm == "position" || nm == "loopPoint1" || nm == "loopPoint2" || nm == "scroll"
        || nm == "selection" || nm == "viewLeft" || nm == "viewRight")
        return;
    hasUnsavedChanges = true;
    updateWindowTitle();
}

void MainComponent::valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&)
{
    if (suppressDirtyTracking || hasUnsavedChanges) return;
    hasUnsavedChanges = true;
    updateWindowTitle();
}

void MainComponent::valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int)
{
    if (suppressDirtyTracking || hasUnsavedChanges) return;
    hasUnsavedChanges = true;
    updateWindowTitle();
}

void MainComponent::onOpenLogicPluginMapper()
{
    if (edit == nullptr) return;
    juce::Component::SafePointer<MainComponent> safeThis (this);
    LogicPluginMapperDialog::showMapper (*edit, [safeThis] (const juce::String& msg)
    {
        if (safeThis == nullptr) return;
        safeThis->inspectorView->refreshFromEdit();
        safeThis->smartControlsView->refreshTargets();
        if (safeThis->activeBottomPane == BottomPane::Mixer && safeThis->mixerView != nullptr)
            safeThis->mixerView->rebuildStrips();
        safeThis->timelineView->repaint();
        safeThis->syncStatusLabel.setText (msg, juce::dontSendNotification);
    });
}

std::vector<juce::File> MainComponent::getRecentSessions() const
{
    std::vector<juce::File> result;
    auto addUnique = [&] (const juce::File& dir)
    {
        if (! dir.isDirectory()) return;
        for (const auto& existing : result)
            if (existing == dir) return;
        result.push_back (dir);
    };

    // 1. Persisted MRU list (~/Library/TabLogicDAW/recent_sessions.txt)
    auto recentFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                          .getChildFile ("TabLogicDAW/recent_sessions.txt");
    if (recentFile.existsAsFile())
    {
        juce::StringArray lines;
        lines.addLines (recentFile.loadFileAsString());
        for (const auto& line : lines)
            if (line.trim().isNotEmpty())
                addUnique (juce::File (line.trim()));
    }

    // 2. Discover any *.lukedaw packages in iCloud Drive syncRootDir (sorted newest first!)
    if (syncRootDir.isDirectory())
    {
        auto found = syncRootDir.findChildFiles (juce::File::findDirectories, false, "*.lukedaw");
        std::sort (found.begin(), found.end(), [] (const juce::File& a, const juce::File& b)
        {
            return a.getLastModificationTime() > b.getLastModificationTime();
        });
        for (const auto& d : found)
            addUnique (d);
    }

    if (result.size() > 15)
        result.resize (15);
    return result;
}

void MainComponent::recordRecentSession (const juce::File& packageDir)
{
    if (! packageDir.isDirectory()) return;
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("TabLogicDAW");
    dir.createDirectory();
    auto recentFile = dir.getChildFile ("recent_sessions.txt");

    juce::StringArray lines;
    if (recentFile.existsAsFile())
        lines.addLines (recentFile.loadFileAsString());
    lines.removeEmptyStrings (true);
    lines.removeString (packageDir.getFullPathName());
    lines.insert (0, packageDir.getFullPathName());
    while (lines.size() > 15)
        lines.remove (lines.size() - 1);
    recentFile.replaceWithText (lines.joinIntoString ("\n"));
}

void MainComponent::clearRecentSessions()
{
    auto recentFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                          .getChildFile ("TabLogicDAW/recent_sessions.txt");
    recentFile.deleteFile();
    menuItemsChanged();
}

bool MainComponent::openSessionPackage (const juce::File& packageDir)
{
    if (! packageDir.isDirectory())
        return false;

    releaseAllMusicalTypingNotes();
    if (edit != nullptr)
        edit->getTransport().stop (false, false);

    destroyWorkspaceViews();
    llmBypassedPlugins.clear();
    lowLatencyMode = false;
    edit.reset();

    currentSongName = packageDir.getFileNameWithoutExtension();
    auto editFile = packageDir.getChildFile ("mac_project.tracktionedit");
    const bool hadMacEdit = editFile.existsAsFile();
    edit = hadMacEdit ? te::loadEditFromFile (engine, editFile)
                      : te::createEmptyEdit (engine, editFile);
    if (! hadMacEdit)
        if (auto mv = edit->getMasterVolumePlugin())
            mv->setVolumeDb (0.0f);

    if (te::getAudioTracks (*edit).isEmpty())
    {
        SampleProject::populate (*edit);
        if (! hadMacEdit && packageDir.getChildFile ("project.json").existsAsFile())
        {
            juce::String pullMsg;
            SessionSync::pullTabletMixChanges (*edit, packageDir, pullMsg);
        }
    }

    // Sync key signature metadata if present in project.json
    auto pj = packageDir.getChildFile ("project.json");
    if (pj.existsAsFile())
    {
        const auto parsed = juce::JSON::parse (pj);
        const auto k = parsed.getProperty ("key", "").toString();
        if (k.isNotEmpty()) currentMusicalKey = k;
    }

    const double bpm = juce::jmax (20.0, edit->tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
    if (edit->getTransport().getLoopRange().getLength().inSeconds() < 0.1)
        edit->getTransport().setLoopRange ({ te::TimePosition::fromSeconds (0.0),
                                             te::TimePosition::fromSeconds (16.0 * (60.0 / bpm)) });
    edit->getTransport().ensureContextAllocated();

    buildWorkspaceViews();
    recordRecentSession (packageDir);
    selectTrack (0);
    setBottomPane (activeBottomPane);
    updateWindowTitle();
    menuItemsChanged();
    juce::String rigWarn;
    if (ProsodyAudioHardware::checkRigMismatch (engine, *edit, &rigWarn))
        syncStatusLabel.setText ("Rig Notice: " + rigWarn, juce::dontSendNotification);
    else
        syncStatusLabel.setText ("Opened session: " + currentSongName + "  (" + packageDir.getFullPathName() + ")",
                                 juce::dontSendNotification);
    return true;
}

void MainComponent::newProject (const juce::String& name)
{
    releaseAllMusicalTypingNotes();
    if (edit != nullptr)
        edit->getTransport().stop (false, false);

    juce::String song = name.trim();
    if (song.isEmpty())
    {
        int n = 1;
        while (syncRootDir.getChildFile ("Untitled_" + juce::String (n) + ".lukedaw").exists())
            ++n;
        song = "Untitled_" + juce::String (n);
    }

    auto pkgDir = syncRootDir.getChildFile (SessionSync::sanitiseFileName (song) + ".lukedaw");
    pkgDir.createDirectory();
    auto editFile = pkgDir.getChildFile ("mac_project.tracktionedit");

    destroyWorkspaceViews();
    llmBypassedPlugins.clear();
    lowLatencyMode = false;
    edit.reset();

    currentSongName = song;
    currentMusicalKey = "C major";
    edit = te::createEmptyEdit (engine, editFile);
    edit->tempoSequence.getTempo (0)->setBpm (120.0);
    if (auto mv = edit->getMasterVolumePlugin())
        mv->setVolumeDb (0.0f); // Exact 0.0 dB unity on Stereo Out (matching Logic Pro!)

    NewTrackSpec starter;
    starter.kind = NewTrackSpec::Kind::SoftwareInstrument;
    starter.count = 1;
    starter.namePrefix = "Instrument";
    TabLogicTrackFactory::createTracks (*edit, starter);

    edit->getTransport().setLoopRange ({ te::TimePosition::fromSeconds (0.0),
                                         te::TimePosition::fromSeconds (8.0) });
    edit->getTransport().ensureContextAllocated();

    buildWorkspaceViews();
    recordRecentSession (pkgDir);
    selectTrack (0);
    setBottomPane (activeBottomPane);
    updateWindowTitle();
    menuItemsChanged();
    syncStatusLabel.setText ("Created new project: " + currentSongName, juce::dontSendNotification);
}

void MainComponent::createProjectFromTemplate (StudioWelcomeOverlay::TemplateId tpl)
{
    static const char* kTplPrefixes[6] = { "Empty_Project", "Worship_Keys", "Song_Sketch", "Full_Band", "Master_Session", "Church_8Ch_Live" };
    const int ti = juce::jlimit (0, 5, static_cast<int> (tpl));
    int n = 1;
    juce::String projName;
    do { projName = juce::String (kTplPrefixes[ti]) + "_" + juce::String (n++); }
    while (syncRootDir.getChildFile (projName + ".lukedaw").exists());

    newProject (projName);

    auto addNamedTrack = [this] (const juce::String& name, bool isAudio, int colIdx)
    {
        NewTrackSpec sp;
        sp.kind = isAudio ? NewTrackSpec::Kind::Audio : NewTrackSpec::Kind::SoftwareInstrument;
        sp.count = 1;
        sp.namePrefix = name;
        const int idx = TabLogicTrackFactory::createTracks (*edit, sp);
        auto trs = TrackSendsState::getMusicalTracks (*edit);
        if (idx >= 0 && idx < trs.size())
        {
            trs[idx]->setName (name);
            trs[idx]->state.setProperty ("tabLogicColour", colIdx, nullptr);
        }
    };

    auto trs0 = TrackSendsState::getMusicalTracks (*edit);
    if (tpl == StudioWelcomeOverlay::TemplateId::Empty)
    {
        if (! trs0.isEmpty()) trs0[0]->setName ("Keys / Synth");
        addNamedTrack ("Audio 1", true, 1);
    }
    else if (tpl == StudioWelcomeOverlay::TemplateId::WorshipKeysPads)
    {
        if (! trs0.isEmpty()) { trs0[0]->setName ("Grand Piano"); trs0[0]->state.setProperty ("tabLogicColour", 0, nullptr); }
        addNamedTrack ("Warm Pad",   false, 3);
        addNamedTrack ("Synth Lead", false, 5);
        addNamedTrack ("Lead Vocal", true,  1);
        TrackSendsState::ensureAuxBusTrack (*edit, 0);
        TrackSendsState::ensureAuxBusTrack (*edit, 1);
        setFocusMode (0);
    }
    else if (tpl == StudioWelcomeOverlay::TemplateId::SongwritingSketch)
    {
        if (! trs0.isEmpty()) { trs0[0]->setName ("Piano"); trs0[0]->state.setProperty ("tabLogicColour", 0, nullptr); }
        addNamedTrack ("Vocal Sketch", true,  1);
        addNamedTrack ("Drums",        false, 2);
        addNamedTrack ("Bass",         false, 6);
        std::vector<ArrangementMarkers::Marker> mk = {
            { "Intro",   1,  4, "#46b5d8", 1.0,  4.0 },
            { "Verse 1", 5,  8, "#46c77c", 5.0,  8.0 },
            { "Chorus",  13, 8, "#e08b3e", 13.0, 8.0 },
            { "Bridge",  21, 8, "#9b66e0", 21.0, 8.0 }
        };
        ArrangementMarkers::saveToEdit (*edit, mk);
        setFocusMode (0);
    }
    else if (tpl == StudioWelcomeOverlay::TemplateId::FullBandMultitrack)
    {
        if (! trs0.isEmpty()) { trs0[0]->setName ("Drums"); trs0[0]->state.setProperty ("tabLogicColour", 2, nullptr); }
        addNamedTrack ("Bass",            true,  6);
        addNamedTrack ("Keys",            false, 0);
        addNamedTrack ("Electric Guitar", true,  4);
        addNamedTrack ("Lead Vocal",      true,  1);
        addNamedTrack ("BGV Harmony",     true,  7);
        for (int b = 0; b < 4; ++b) TrackSendsState::ensureAuxBusTrack (*edit, b);
        setFocusMode (1);
    }
    else if (tpl == StudioWelcomeOverlay::TemplateId::ChurchMultitrack8Ch)
    {
        ProsodyAudioHardware::setInputChannelGrouping (engine, true);
        static const char* kChNames[8] = {
            "Ch 1 Drums / Kick", "Ch 2 Bass", "Ch 3 Acoustic Gtr", "Ch 4 Electric Gtr",
            "Ch 5 Keys L", "Ch 6 Keys R", "Ch 7 Lead Vocal", "Ch 8 Room / Ambient"
        };
        static const int kChCols[8] = { 2, 6, 4, 5, 0, 0, 1, 7 };
        if (! trs0.isEmpty())
        {
            trs0[0]->setName (kChNames[0]);
            trs0[0]->state.setProperty ("trackKind", "audio", nullptr);
            trs0[0]->state.setProperty ("tabLogicColour", kChCols[0], nullptr);
            TabLogicAudioRecording::assignAudioInputByIndex (*edit, *trs0[0], 0);
        }
        for (int ch = 1; ch < 8; ++ch)
        {
            addNamedTrack (kChNames[ch], true, kChCols[ch]);
            auto allT = TrackSendsState::getMusicalTracks (*edit);
            if (! allT.isEmpty())
                TabLogicAudioRecording::assignAudioInputByIndex (*edit, *allT.getLast(), ch);
        }
        TrackSendsState::ensureAuxBusTrack (*edit, 0);
        TrackSendsState::ensureAuxBusTrack (*edit, 1);
        setFocusMode (1);
    }
    else if (tpl == StudioWelcomeOverlay::TemplateId::MasteringSuite)
    {
        if (! trs0.isEmpty()) { trs0[0]->setName ("Stereo Mix Stem"); trs0[0]->state.setProperty ("tabLogicColour", 5, nullptr); }
        addNamedTrack ("Vocal Stem", true, 1);
        addNamedTrack ("Music Stem", true, 0);
        setFocusMode (2);
    }

    inspectorView->refreshFromEdit();
    mixerView->rebuildStrips();
    timelineView->repaint();
    syncStatusLabel.setText ("Started template: " + projName.replaceCharacter ('_', ' '), juce::dontSendNotification);
}

void MainComponent::openWelcomeHub()
{
    if (welcomeOverlay == nullptr)
    {
        welcomeOverlay = std::make_unique<StudioWelcomeOverlay>();
        welcomeOverlay->onContinueSession = [this] { welcomeOverlay->setVisible (false); grabKeyboardFocus(); };
        welcomeOverlay->onDismiss         = [this] { welcomeOverlay->setVisible (false); grabKeyboardFocus(); };
        welcomeOverlay->onOpenRecent = [this] (const juce::File& f)
        {
            welcomeOverlay->setVisible (false);
            openSessionPackage (f);
        };
        welcomeOverlay->onOpenProject = [this]
        {
            welcomeOverlay->setVisible (false);
            onOpenProject();
        };
        welcomeOverlay->onImportLogic = [this]
        {
            welcomeOverlay->setVisible (false);
            onImportLogicProject();
        };
        welcomeOverlay->onCreateTemplate = [this] (StudioWelcomeOverlay::TemplateId tpl)
        {
            welcomeOverlay->setVisible (false);
            createProjectFromTemplate (tpl);
        };
        welcomeOverlay->onOpenStageApp = [this]
        {
            welcomeOverlay->setVisible (false);
            menuItemSelected (kFileSendToLive, 0);
        };
        addChildComponent (*welcomeOverlay);
    }
    welcomeOverlay->refreshData (currentSongName, getBpm(), currentMusicalKey, getRecentSessions(),
                                 ProsodyAudioHardware::getActiveInterfaceSummary (engine).toShortBadge());
    welcomeOverlay->setBounds (getLocalBounds());
    welcomeOverlay->setVisible (true);
    welcomeOverlay->toFront (true);
    welcomeOverlay->grabKeyboardFocus();
}

void MainComponent::showWelcomeHubIfEnabled()
{
    if (StudioWelcomeOverlay::shouldShowOnStartup())
        openWelcomeHub();
}

void MainComponent::requestCloseWithSavePrompt (std::function<void()> onConfirmQuit)
{
    const auto cmdLine = juce::JUCEApplicationBase::getCommandLineParameters();
    if (cmdLine.contains ("--self-test") || cmdLine.contains ("--render-audit") || edit == nullptr || ! hasUnsavedChanges)
    {
        if (onConfirmQuit) onConfirmQuit();
        return;
    }
    if (quitPromptOpen)
        return;
    quitPromptOpen = true;

    const juce::String projTitle = currentSongName.isNotEmpty() ? currentSongName : "Untitled Project";
    auto opts = juce::MessageBoxOptions()
                    .withIconType (juce::MessageBoxIconType::QuestionIcon)
                    .withTitle ("Close Prosody Studio?")
                    .withMessage ("Do you want to save changes to \"" + projTitle + "\" before closing?")
                    .withButton ("Save & Close", 1)
                    .withButton ("Don't Save", 2)
                    .withButton ("Cancel", 0)
                    .withAssociatedComponent (this);

    juce::Component::SafePointer<MainComponent> safeThis (this);
    juce::AlertWindow::showAsync (opts, [safeThis, onConfirmQuit] (int res)
    {
        if (safeThis != nullptr)
            safeThis->quitPromptOpen = false;

        if (res == 1) // Save & Close
        {
            if (safeThis != nullptr)
                safeThis->onSaveAndSync();
            if (onConfirmQuit) onConfirmQuit();
        }
        else if (res == 2) // Don't Save
        {
            if (onConfirmQuit) onConfirmQuit();
        }
        // res == 0 -> Cancel (stay open!)
    });
}

void MainComponent::onOpenProject()
{
    activeFileChooser = std::make_unique<juce::FileChooser> (
        "Open Prosody Studio Project (.lukedaw)",
        syncRootDir,
        "*.lukedaw");

    juce::Component::SafePointer<MainComponent> safeThis (this);
    activeFileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safeThis] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr) return;
            const auto chosen = fc.getResult();
            if (chosen.isDirectory())
                safeThis->openSessionPackage (chosen);
        });
}

void MainComponent::onSaveProjectAs()
{
    auto* aw = new juce::AlertWindow ("Save Project As...",
                                      "Enter a name for this .lukedaw project in iCloud Drive:",
                                      juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("name", currentSongName, "Project Name:");
    aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MainComponent> safeThis (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, aw] (int res)
    {
        if (safeThis != nullptr && res == 1)
        {
            const auto nm = aw->getTextEditorContents ("name").trim();
            if (nm.isNotEmpty())
            {
                safeThis->currentSongName = nm;
                safeThis->onSaveAndSync();
                safeThis->updateWindowTitle();
                safeThis->menuItemsChanged();
            }
        }
    }), true);
}

void MainComponent::onRevertToSaved()
{
    auto pkgDir = syncRootDir.getChildFile (SessionSync::sanitiseFileName (currentSongName) + ".lukedaw");
    if (pkgDir.isDirectory())
        openSessionPackage (pkgDir);
}

//==============================================================================
// Native macOS Menu Bar — Deep Exact Logic Pro 11 Order & Submenu Hierarchy:
// File | Edit | Track | Navigate | Record | Mix | View | Window | Help
juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "Track", "Navigate", "Record", "Mix", "View", "Window", "Help" };
}

juce::PopupMenu MainComponent::getMenuForIndex (int /*topLevelMenuIndex*/, const juce::String& menuName)
{
    juce::PopupMenu m;
    if (menuName == "File")
    {
        m.addItem (kFileNewProject,    "New   Shift+Cmd+N");
        m.addItem (kFileWelcomeHub,    "New from Template...");
        {
            juce::PopupMenu rigTplMenu;
            rigTplMenu.addItem (kFileTemplateHomeClarett,     "Home Studio - Focusrite Clarett 8PreX (Vox + Guitar + Keys + Bass)");
            rigTplMenu.addItem (kFileTemplateChurchBehringer, "Church Live - Behringer 8-Ch Multi-Track (Inputs 1-8)");
            m.addSubMenu ("New from Studio Rig Template", rigTplMenu);
        }
        m.addItem (kFileOpen,          "Open...   Cmd+O");

        cachedRecentSessions = getRecentSessions();
        juce::PopupMenu recentMenu;
        if (cachedRecentSessions.empty())
        {
            recentMenu.addItem (9999, "No Recent Projects", false, false);
        }
        else
        {
            for (size_t i = 0; i < cachedRecentSessions.size(); ++i)
            {
                const auto& pkg = cachedRecentSessions[i];
                const auto songNm = pkg.getFileNameWithoutExtension();
                juce::String label = songNm;
                auto pj = pkg.getChildFile ("project.json");
                if (pj.existsAsFile())
                {
                    const auto parsed = juce::JSON::parse (pj);
                    const auto bpm = parsed.getProperty ("tempo", 0.0).toString();
                    const auto key = parsed.getProperty ("key", "").toString();
                    if (bpm.isNotEmpty() && bpm != "0")
                        label += "   (" + bpm + " BPM" + (key.isNotEmpty() ? (" | " + key) : "") + ")";
                }
                const bool isCurrent = (songNm == SessionSync::sanitiseFileName (currentSongName)
                                        || songNm == currentSongName);
                recentMenu.addItem (kFileRecentBase + static_cast<int> (i), label, true, isCurrent);
            }
            recentMenu.addSeparator();
            recentMenu.addItem (kFileClearRecent, "Clear Menu");
        }
        m.addSubMenu ("Open Recent", recentMenu);
        m.addSeparator();

        m.addItem (kFileCloseProject,  "Close Project");
        m.addItem (kFileSaveSync,      "Save   Cmd+S");
        m.addItem (kFileSaveAs,        "Save As...   Shift+Cmd+S");
        m.addItem (kFileSaveTemplate,  "Save as Template...");

        juce::PopupMenu revertMenu;
        revertMenu.addItem (kFileRevertSaved, "Saved Revision (Reload from Disk)");
        revertMenu.addItem (kFilePullMix,     "Pull Prosody Touch Mix (.lukedaw)");
        cachedBackups = ProsodyAutoBackup::listBackups (currentSongName);
        if (! cachedBackups.isEmpty())
        {
            revertMenu.addSeparator();
            revertMenu.addSectionHeader ("AUTO-SAVE BACKUPS (LAST 10)");
            for (int bi = 0; bi < juce::jmin (10, cachedBackups.size()); ++bi)
                revertMenu.addItem (kFileBackupBase + bi, "Backup: " + cachedBackups[bi].getFileNameWithoutExtension());
        }
        m.addSubMenu ("Revert to", revertMenu);

        m.addSeparator();
        {
            juce::PopupMenu projSet;
            projSet.addItem (kFileAudioSettings,  "Audio / MIDI Settings...   Cmd+,");
            projSet.addItem (kFileCollectAllSave, "Consolidate / Collect All & Save...");
            projSet.addItem (kFileAudioPool,      "Clean Up Unused Audio Files...");
            projSet.addItem (kFileStudioNotes,    "Project & Track Notes...");
            m.addSubMenu ("Project Settings", projSet);
        }

        m.addSeparator();
        {
            juce::PopupMenu importMenu;
            importMenu.addItem (kFileAutoMigrateLogic, "1-Click Logic Pro Project Migration (Argus Verified)...");
            importMenu.addItem (kFileImportLogic,      "Logic Pro Project (.logicx / Stems Folder)...");
            importMenu.addItem (kFileMapLogicPlugins,  "Map Extracted Logic Plug-ins to Tracks...",
                                edit != nullptr && ! LogicChannelStripImporter::listExtractedProjectPresets (*edit).empty());
            importMenu.addSeparator();
            importMenu.addItem (kFileImportMedia,      "Audio / MIDI File...");
            importMenu.addItem (kFilePullMix,          "Prosody Touch Mix (.lukedaw)");
            m.addSubMenu ("Import", importMenu);
        }
        {
            juce::PopupMenu exportMenu;
            exportMenu.addItem (kFileExportStemsWet,  "All Tracks as Audio Files (With FX)...");
            exportMenu.addItem (kFileExportStemsDry,  "All Tracks as Audio Files (Dry)...");
            exportMenu.addSeparator();
            exportMenu.addItem (kFileExportMidiAll,   "All MIDI Tracks as MIDI File (.mid)...");
            exportMenu.addItem (kFileExportMidiTrack, "Selection as MIDI File (.mid)...");
            exportMenu.addSeparator();
            exportMenu.addItem (kFileSaveSync,        "Package for Prosody Touch (.lukedaw)");
            exportMenu.addItem (kFileSendToLive,      "Send Song to Prosody Stage (Live App)...");
            m.addSubMenu ("Export", exportMenu);
        }
        {
            juce::PopupMenu bounceMenu;
            bounceMenu.addItem (kFileBounceWav,      "Project or Section...   Cmd+B");
            bounceMenu.addItem (kTrackBounceInPlace, "Track in Place...   Ctrl+B");
            m.addSubMenu ("Bounce", bounceMenu);
        }
        m.addSeparator();
        m.addItem (kFileRevealSync,    "Reveal Project in Finder");
    }
    else if (menuName == "Edit")
    {
        m.addItem (kEditUndo,            "Undo   Cmd+Z",         edit->getUndoManager().canUndo());
        m.addItem (kEditRedo,            "Redo   Cmd+Shift+Z",   edit->getUndoManager().canRedo());
        m.addItem (kEditUndoHistory,     "Undo History...");
        m.addSeparator();
        m.addItem (kTrackDuplicateClip,  "Repeat Regions (Duplicate)");
        m.addItem (kTrackDeleteClip,     "Delete   Backspace");
        m.addItem (kEditSelectAllNotes,  "Select All Notes in Editor   Cmd+A");
        m.addSeparator();
        {
            juce::PopupMenu splitMenu;
            splitMenu.addItem (kEditSplitAtPlayhead, "Regions at Playhead   Cmd+T");
            m.addSubMenu ("Split", splitMenu);
        }
        {
            juce::PopupMenu joinMenu;
            joinMenu.addItem (kEditGlueClips, "Regions (Glue MIDI)   Cmd+J");
            m.addSubMenu ("Join", joinMenu);
        }
        {
            juce::PopupMenu trimMenu;
            trimMenu.addItem (kEditStripSilence, "Remove Silence from Audio Region");
            m.addSubMenu ("Trim", trimMenu);
        }
        m.addItem (kTrackLoopClip,       "Loop Regions   L");
        m.addItem (kEditNormalizeClip,   "Normalize Region Gain (-1.0 dB Peak)");
        m.addItem (kEditTabTransient,    "Move to Next Transient   Tab");
        m.addSeparator();
        {
            juce::PopupMenu xform;
            xform.addItem (kEditTimeQuantize,     "Quantize Timing   Q");
            xform.addItem (kEditScaleQuantize,    "Snap to Scale");
            xform.addItem (kEditForceLegato,      "Force Legato");
            xform.addItem (kEditHumanizeVelocity, "Humanize (Timing + Velocity)");
            xform.addSeparator();
            xform.addItem (kMidiFixedVel100,      "Fixed Velocity (100)");
            xform.addItem (kMidiHalfSpeed,        "Half Speed (0.5x)");
            xform.addItem (kMidiDoubleSpeed,      "Double Speed (2x)");
            xform.addItem (kMidiReverse,          "Reverse Notes");
            xform.addItem (kMidiInvert,           "Invert Pitch");
            xform.addSeparator();
            xform.addItem (kMidiTranspSemiUp,     "Transpose +1 Semitone   Opt+Up");
            xform.addItem (kMidiTranspSemiDown,   "Transpose -1 Semitone   Opt+Down");
            xform.addItem (kEditTransposeUp,      "Transpose +1 Octave   Cmd+Shift+Up");
            xform.addItem (kEditTransposeDown,    "Transpose -1 Octave   Cmd+Shift+Down");
            m.addSubMenu ("MIDI Transform", xform);
        }
    }
    else if (menuName == "Track")
    {
        m.addItem (kTrackNew,             "New Tracks...   Cmd+N");
        m.addItem (kTrackNewAudio,        "New Audio Track   Opt+Cmd+A");
        m.addItem (kTrackNewSoftwareInst, "New Software Instrument Track   Opt+Cmd+S");
        m.addItem (kTrackDuplicate,       "New Track with Duplicate Settings   Cmd+D");
        m.addSeparator();
        m.addItem (kTrackDelete,          "Delete Track   Cmd+Backspace");
        m.addItem (kTrackRename,          "Rename Track...   Shift+Return");
        m.addSeparator();
        m.addItem (kTrackCreateStack,     "Create Track Stack (Summing Bus)");
        m.addItem (kTrackPackTakes,       "Pack Take Folder");
        {
            juce::PopupMenu verSub;
            verSub.addItem (kTrackVersionNewEmpty,  "New");
            verSub.addItem (kTrackVersionDuplicate, "Duplicate");
            m.addSubMenu ("Track Alternatives", verSub);
        }
        m.addSeparator();
        m.addItem (kTrackToggleMute,      "Mute   M");
        m.addItem (kTrackToggleSolo,      "Solo   S");
        m.addItem (kTrackFreezeToggle,    "Freeze / Unfreeze Track");
        m.addItem (kTrackCrossfadeAudio,  "Apply Equal-Power Crossfades");
        m.addSeparator();
        {
            juce::PopupMenu fxMenu;
            fxMenu.addItem (kMidiFxArp8,       "Arpeggiator (1/8 Up)");
            fxMenu.addItem (kMidiFxArp16,      "Arpeggiator (1/16 Up)");
            fxMenu.addItem (kMidiFxChordMaj,   "Chord Trigger (Major Triad)");
            fxMenu.addItem (kMidiFxChordMin,   "Chord Trigger (Minor Triad)");
            fxMenu.addItem (kMidiFxTranspUp,   "Transposer (+1 Octave)");
            fxMenu.addItem (kMidiFxTranspDown, "Transposer (-1 Octave)");
            fxMenu.addSeparator();
            fxMenu.addItem (kMidiFxRemove,     "Remove MIDI FX");
            m.addSubMenu ("MIDI FX", fxMenu);
        }
        {
            juce::PopupMenu modSub;
            modSub.addItem (kTrackModDuck,    "1/4 Sidechain Pump (Ducking)");
            modSub.addItem (kTrackModBreathe, "Slow Breathe LFO (2-Bar Swell)");
            modSub.addItem (kTrackModPulse,   "1/8 Rhythmic Pulse");
            modSub.addSeparator();
            modSub.addItem (kTrackModRemove,  "Remove Modulator");
            m.addSubMenu ("Modulator", modSub);
        }
        ProsodyPluginRacks::addRacksSubMenu (m, kTrackRackBase, true);
        {
            juce::PopupMenu csMenu;
            csMenu.addItem (kTrackSavePreset,       "Save Channel Strip Setting as...");
            csMenu.addItem (kTrackLoadPreset,       "Load Channel Strip Setting...");
            csMenu.addItem (kTrackImportLogicStrip, "Import Logic Channel Strip (.cst / .patch)...");
            csMenu.addSeparator();
            csMenu.addItem (kTrackClearPlugins,     "Reset Channel Strip");
            m.addSubMenu ("Channel Strip Setting", csMenu);
        }
    }
    else if (menuName == "Navigate")
    {
        m.addItem (kTransPlayStop,          "Play or Stop   Space");
        m.addItem (kTransRewind,            "Go to Beginning   Return");
        m.addSeparator();
        m.addItem (kTransCycle,             "Cycle   C", true, edit->getTransport().looping.get());
        m.addItem (kNavSetLocators,         "Set Locators by Regions   Cmd+U");
        m.addSeparator();
        m.addItem (kViewQuickTrackJump,     "Go to Track...   Cmd+J");
        m.addItem (kViewAddMarker,          "Create Marker   M");
        m.addItem (kViewToggleCatchPlayhead,"Auto-Scroll / Catch Playhead", true, pianoRollView->isCatchEnabled());
        m.addSeparator();
        m.addItem (kNavZoomToFit,           "Zoom to Fit Selection or All   Z");
        m.addItem (kTransBpmUp,             "Increase Tempo (+1 BPM)");
        m.addItem (kTransBpmDown,           "Decrease Tempo (-1 BPM)");
    }
    else if (menuName == "Record")
    {
        m.addItem (kTransRecord,     "Record   R");
        m.addItem (kMidiCaptureLast, "Capture Recording   Shift+R");
        m.addSeparator();
        m.addItem (kTransAutoPunch,  "Auto-Punch Mode   Cmd+Opt+P", true, edit->recordingPunchInOut.get());
        {
            const auto ov = TabLogicAudioRecording::getAudioOverlapMode (*edit);
            juce::PopupMenu ovMenu;
            ovMenu.addItem (kTransOverlapTakeFolder,  "Create Take Folder (Quick-Swipe Comp)",
                            true, ov == TabLogicAudioRecording::AudioOverlapMode::CreateTakeFolder);
            ovMenu.addItem (kTransOverlapLayerTracks, "Create Track Alternatives / Layer Tracks",
                            true, ov == TabLogicAudioRecording::AudioOverlapMode::LayerToParallelTracks);
            ovMenu.addItem (kTransOverlapReplace,     "Replace / Punch-In",
                            true, ov == TabLogicAudioRecording::AudioOverlapMode::Replace);
            m.addSubMenu ("Overlapping Audio Recordings", ovMenu);
        }
        m.addItem (kTransReturnToLocateAfterRec, "Return Playhead to Last Locate After Recording", true, returnToLocateAfterRec);
        m.addSeparator();

        const auto curCi = edit->getCountInMode();
        juce::PopupMenu ciMenu;
        ciMenu.addItem (kTransCountIn,       "Count-In   Shift+K", true, curCi != te::Edit::CountIn::none);
        ciMenu.addSeparator();
        ciMenu.addItem (kTransCountInOff,    "None",    true, curCi == te::Edit::CountIn::none);
        ciMenu.addItem (kTransCountIn1Beat,  "1 Beat",  true, curCi == te::Edit::CountIn::oneBeat);
        ciMenu.addItem (kTransCountIn2Beats, "2 Beats", true, curCi == te::Edit::CountIn::twoBeat);
        ciMenu.addItem (kTransCountIn1Bar,   "1 Bar",   true, curCi == te::Edit::CountIn::oneBar);
        ciMenu.addItem (kTransCountIn2Bars,  "2 Bars",  true, curCi == te::Edit::CountIn::twoBar);
        m.addSubMenu ("Count-In", ciMenu);

        auto* metro = TabLogicClick::getOrCreateMetronome (*edit);
        const auto cs = metro != nullptr ? metro->getSettings() : TabLogicClickSettings::load();
        m.addItem (kTransClick,         "Metronome Click   K", true, cs.enabled);
        m.addItem (kTransClickSettings, "Metronome Settings...");
        m.addSeparator();
        m.addItem (kTransLowLatency,    "Low Latency Monitoring Mode", true, lowLatencyMode);
        m.addSeparator();
        juce::PopupMenu inMenu;
        inMenu.addItem (kMidiInputBase, "All MIDI Ins", true, selectedMidiInputName == "All MIDI Ins");
        int devIdx = 1;
        for (auto* inInst : edit->getAllInputDevices())
            if (inInst->getInputDevice().isMidi())
            {
                const auto nm = inInst->getInputDevice().getName();
                if (nm != "All MIDI Ins")
                    inMenu.addItem (kMidiInputBase + devIdx++, nm, true, selectedMidiInputName == nm);
            }
        m.addSubMenu ("MIDI Input Device", inMenu);
        m.addItem (kMidiPanic, "MIDI Panic (All Notes Off)   Cmd+.");
    }
    else if (menuName == "Mix")
    {
        m.addItem (kViewToggleMixer,        "Show Mixer   X", true, activeBottomPane == BottomPane::Mixer);
        m.addItem (kViewOpenMixerWindow,    "Open Mixer Window (Secondary Screen)   Cmd+2");
        m.addItem (kTrackOpenEq,            "Open Channel EQ   Cmd+E");
        m.addItem (kViewToggleAutomation,   "Show Automation   A", true, timelineView->isAutomationVisible());
        m.addSeparator();
        {
            juce::PopupMenu plugMenu;
            plugMenu.addItem (kPlugQuickSearch, "Quick Search Plug-ins...   Ctrl+Cmd+P");
            plugMenu.addItem (kPlugBrowse,      "Plug-in Browser");
            plugMenu.addItem (kPlugScan,        "Scan AU + VST3 Plug-ins...");
            plugMenu.addSeparator();
            plugMenu.addItem (kPlugSaveState,   "Save Track Plug-in State (.xml)");
            plugMenu.addItem (kPlugLoadState,   "Load Track Plug-in State (.xml)");
            m.addSubMenu ("Plug-ins", plugMenu);
        }
        {
            juce::PopupMenu crMenu;
            crMenu.addItem (kTrackToggleMono,        "MONO Check", true, ProsodyProStudio::isMasterMono (*edit));
            crMenu.addItem (kTrackToggleDim,         "DIM (-20 dB)", true, ProsodyProStudio::isMasterDim (*edit));
            crMenu.addSeparator();
            crMenu.addItem (kTrackSetupCueMix,       "Setup Artist Cue / Headphone Mix (Bus 3)");
            crMenu.addItem (kViewLoadReferenceTrack, "Load Reference Track for Master A/B...");
            crMenu.addItem (kViewToggleReferenceAB,  "Toggle Reference Track A/B", refAudioBuffer.getNumSamples() > 0, refAbActive.load());
            crMenu.addItem (kViewSpectralClash,      "Spectral Clash Overlay (Track A vs Track B)...");
            m.addSubMenu ("Control Room", crMenu);
        }
        m.addSeparator();
        {
            const auto hwSum = ProsodyAudioHardware::getActiveInterfaceSummary (engine);
            juce::PopupMenu rigMenu;
            rigMenu.addSectionHeader ("ACTIVE: " + hwSum.toShortBadge());
            rigMenu.addItem (kFileRigAuto,            "Auto-Detect Active Interface");
            rigMenu.addItem (kFileRigHomeClarett,     "Home Studio: Focusrite Clarett 8PreX (48k / 128)",
                             true, hwSum.detectedRig == ProsodyAudioHardware::RigProfile::HomeFocusriteClarett8PreX);
            rigMenu.addItem (kFileRigChurchBehringer, "Church Live/Rec: Behringer 8-Ch (48k / 128)",
                             true, hwSum.detectedRig == ProsodyAudioHardware::RigProfile::ChurchBehringer8Ch);
            rigMenu.addItem (kFileRigBuiltIn,         "MacBook Built-In (Portable)",
                             true, hwSum.detectedRig == ProsodyAudioHardware::RigProfile::PortableBuiltIn);
            rigMenu.addSeparator();
            rigMenu.addItem (kFileInputsMono,         "Inputs: Individual Mono Preamps (Ch 1-8+)");
            rigMenu.addItem (kFileInputsStereo,       "Inputs: Stereo Pairs (1-2, 3-4...)");
            rigMenu.addItem (kFileRemapInputs,        "Auto-Remap Track Inputs (Ch 1-8)");
            m.addSubMenu ("Audio Interface Rig", rigMenu);
        }
        m.addItem (kFileAudioSettings,      "Audio / MIDI Settings...   Cmd+,");
    }
    else if (menuName == "View")
    {
        m.addItem (kViewToggleInspector,     "Show Inspector   I",          true, showInspector);
        m.addItem (kViewToggleSmartControls, "Show Smart Controls   B",     true, activeBottomPane == BottomPane::SmartControls);
        m.addItem (kViewToggleEditor,        "Show Editors   E",            true, activeBottomPane == BottomPane::PianoRoll || activeBottomPane == BottomPane::AudioEditor);
        m.addItem (kViewToggleMixer,         "Show Mixer   X",              true, activeBottomPane == BottomPane::Mixer);
        m.addSeparator();
        m.addItem (kViewToggleSamples,       "Show Samples & Loops Browser",true, sampleBrowserVisible);
        m.addItem (kViewDrumSequencer,       "Show Drum Step Sequencer...");
        m.addItem (kViewToggleAiStudio,      "Show AI Studio & Ozone 12",   true, activeBottomPane == BottomPane::AiStudio);
        m.addItem (kViewTogglePlay,          "Show MIDI Keys & Pedals",     true, activeBottomPane == BottomPane::Play);
        m.addSeparator();
        {
            juce::PopupMenu globMenu;
            globMenu.addItem (kViewToggleTempoTrack, "Show Global Tracks (Markers & Tempo)   G", true, timelineView->isTempoTrackVisible());
            globMenu.addItem (kViewToggleSigTrack,   "Show Time Signature Track",                true, timelineView->isSignatureTrackVisible());
            globMenu.addItem (kViewAddMarker,        "Add Marker at Playhead   M");
            m.addSubMenu ("Global Tracks", globMenu);
        }
        m.addItem (kViewToggleFlex,          "Show Flex   Cmd+F",           true, timelineView->isFlexViewEnabled());
        m.addItem (kViewToggleAutomation,    "Show Automation   A",         true, timelineView->isAutomationVisible());
        m.addSeparator();
        {
            juce::PopupMenu zoomMenu;
            zoomMenu.addItem (kNavZoomToFit, "Zoom to Fit Selection or All   Z");
            zoomMenu.addSeparator();
            zoomMenu.addItem (kViewZoomInH,  "Zoom In Horizontally   Cmd+Right");
            zoomMenu.addItem (kViewZoomOutH, "Zoom Out Horizontally   Cmd+Left");
            zoomMenu.addItem (kViewZoomInV,  "Zoom In Vertically   Cmd+Down");
            zoomMenu.addItem (kViewZoomOutV, "Zoom Out Vertically   Cmd+Up");
            m.addSubMenu ("Zoom", zoomMenu);
        }
    }
    else if (menuName == "Window")
    {
        m.addItem (kViewOpenMixerWindow,     "Open Mixer   Cmd+2");
        m.addItem (kViewToggleMusicalTyping, "Show Musical Typing   Cmd+K", true, musicalTypingEnabled);
        m.addItem (kViewStudioRemoteInfo,    "Prosody Remote (Tablet Mixer)...");
        m.addSeparator();
        m.addItem (kFileAudioPool,           "Audio Pool...");
        m.addItem (kFileStudioNotes,         "Project Notes...");
    }
    else if (menuName == "Help")
    {
        m.addItem (kViewCommandPalette, "Quick Help / Command Palette...   Cmd+Shift+P");
        m.addItem (kViewShortcuts,      "Logic-Style Key Commands...   Cmd+Shift+?");
        m.addSeparator();
        m.addItem (kFileWelcomeHub,     "Welcome Hub & Templates...");
    }
    return m;
}

void MainComponent::menuItemSelected (int id, int /*topLevelMenuIndex*/)
{
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    te::AudioTrack* curTrack = tracks.isEmpty() ? nullptr : tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];

    if (id >= kFileRecentBase && id < kFileRecentBase + 35)
    {
        const size_t idx = static_cast<size_t> (id - kFileRecentBase);
        if (idx < cachedRecentSessions.size())
            openSessionPackage (cachedRecentSessions[idx]);
        return;
    }

    if (id >= kFileBackupBase && id < kFileBackupBase + 16)
    {
        const int idx = id - kFileBackupBase;
        if (idx >= 0 && idx < cachedBackups.size() && cachedBackups[idx].existsAsFile())
        {
            if (auto loaded = te::loadEditFromFile (engine, cachedBackups[idx]))
            {
                releaseAllMusicalTypingNotes();
                if (edit != nullptr) edit->getTransport().stop (false, false);
                destroyWorkspaceViews();
                llmBypassedPlugins.clear();
                edit = std::move (loaded);
                edit->getTransport().ensureContextAllocated();
                buildWorkspaceViews();
                syncStatusLabel.setText ("Restored Auto-Save Backup: " + cachedBackups[idx].getFileName(), juce::dontSendNotification);
            }
        }
        return;
    }

    if (id >= kTrackRackBase && id < kTrackRackBase + 32)
    {
        juce::String msg;
        ProsodyPluginRacks::applyRack (*edit, curTrack, id - kTrackRackBase, &msg);
        if (inspectorView) inspectorView->refreshFromEdit();
        if (activeBottomPane == BottomPane::Mixer && mixerView) mixerView->rebuildStrips();
        if (timelineView) timelineView->repaint();
        if (msg.isNotEmpty()) syncStatusLabel.setText (msg, juce::dontSendNotification);
        return;
    }

    switch (id)
    {
        case kFileWelcomeHub:     openWelcomeHub(); break;
        case kFileNewProject:     newProject(); break;
        case kFileNewTrack:       showNewTrackDialog(); break;
        case kFileOpen:           onOpenProject(); break;
        case kFileCloseProject:   newProject(); break;
        case kFileSaveSync:       onSaveAndSync(); break;
        case kFileSaveAs:         onSaveProjectAs(); break;
        case kFileCollectAllSave: onCollectAllAndSave(); break;
        case kFileRevertSaved:    onRevertToSaved(); break;
        case kFileImportMedia:      onImportMediaFile(); break;
        case kFileImportLogic:      onImportLogicProject(); break;
        case kFileAutoMigrateLogic: onAutoMigrateLogicProject(); break;
        case kFileMapLogicPlugins:  onOpenLogicPluginMapper(); break;
        case kFileBounceWav:       onBounceMixToWav(); break;
        case kFileExportStemsWet:  onExportAllStems (true); break;
        case kFileExportStemsDry:  onExportAllStems (false); break;
        case kFileExportMidiAll:   onExportMidiFile (false); break;
        case kFileExportMidiTrack: onExportMidiFile (true); break;
        case kFileSendToLive:
        {
            onSaveAndSync();
            // Export full Stage Song Package (Tempo, Key, Sections, Global Chord Chart, up to 8 Keys VST3/AU Layers w/ FX/DLY/REV, and Stems!)
            const auto stageRes = StudioToStageExporter::exportEditToStagePackage (*edit, currentSongName, currentMusicalKey);
            const auto pkgDir = syncRootDir.getChildFile (SessionSync::sanitiseFileName (currentSongName) + ".lukedaw");
            pkgDir.createDirectory();
            if (auto stageXml = LiveStageRigSerializer::captureStudioInstrumentsForStage (*edit))
                stageXml->writeTo (pkgDir.getChildFile ("stage_rig_preset.xml"));
            if (stageRes.summary.isNotEmpty())
                syncStatusLabel.setText (stageRes.summary, juce::dontSendNotification);

            auto appBundle = juce::File::getSpecialLocation (juce::File::currentApplicationFile)
                                 .getParentDirectory().getChildFile ("Prosody Stage.app");
            if (! appBundle.exists())
                appBundle = juce::File ("/Applications/Prosody Stage.app");
            if (! appBundle.exists())
                appBundle = juce::File ("/Users/lukerodgers/Code/TabLogicDAW/build/TabLogicLive_artefacts/Release/Prosody Stage.app");
            if (appBundle.exists())
            {
                appBundle.startAsProcess();
                syncStatusLabel.setText ("Exported '" + currentSongName + "' (+ Instrument Presets & Stems) & launched Prosody Stage!", juce::dontSendNotification);
            }
            else
            {
                syncStatusLabel.setText ("Exported '" + currentSongName + "' (+ Stage Preset) to Stage Set folder!", juce::dontSendNotification);
            }
            break;
        }
        case kFilePullMix:        onPullTabletMix(); break;
        case kFileStudioNotes:
        {
            auto trs = TrackSendsState::getMusicalTracks (*edit);
            auto* tr = (selectedTrackIdx >= 0 && selectedTrackIdx < trs.size()) ? trs[selectedTrackIdx] : nullptr;
            ProsodyProStudio::showStudioNotesDialog (this, *edit, tr, [this]
            {
                syncStatusLabel.setText ("Saved Studio Session & Track Notes", juce::dontSendNotification);
            });
            break;
        }
        case kFileAudioPool:
        {
            const auto editFile = edit->editFileRetriever ? edit->editFileRetriever() : juce::File();
            const auto projDir = editFile.existsAsFile()
                                    ? editFile.getParentDirectory()
                                    : syncRootDir;
            ProsodyProStudio::showAudioPoolDialog (this, *edit, projDir, [this] (const juce::String& msg)
            {
                syncStatusLabel.setText (msg, juce::dontSendNotification);
            });
            break;
        }
        case kFileSaveTemplate:   saveAsStudioTemplate(); break;
        case kFileRevealSync:     syncRootDir.revealToUser(); break;
        case kFileAudioSettings:  pluginHostView->openAudioSettings(); break;
        case kFileRigAuto:
        case kFileRigHomeClarett:
        case kFileRigChurchBehringer:
        case kFileRigBuiltIn:
        {
            const auto prof = (id == kFileRigHomeClarett)     ? ProsodyAudioHardware::RigProfile::HomeFocusriteClarett8PreX
                            : (id == kFileRigChurchBehringer) ? ProsodyAudioHardware::RigProfile::ChurchBehringer8Ch
                            : (id == kFileRigBuiltIn)         ? ProsodyAudioHardware::RigProfile::PortableBuiltIn
                                                              : ProsodyAudioHardware::RigProfile::Auto;
            juce::String msg;
            ProsodyAudioHardware::switchToRigProfile (engine, prof, &msg);
            edit->getTransport().ensureContextAllocated();
            if (inspectorView) inspectorView->refreshFromEdit();
            if (mixerView) mixerView->rebuildStrips();
            menuItemsChanged();
            syncStatusLabel.setText (msg, juce::dontSendNotification);
            break;
        }
        case kFileInputsMono:
        case kFileInputsStereo:
        {
            juce::String msg;
            ProsodyAudioHardware::setInputChannelGrouping (engine, id == kFileInputsMono, &msg);
            edit->getTransport().ensureContextAllocated();
            if (inspectorView) inspectorView->refreshFromEdit();
            if (mixerView) mixerView->rebuildStrips();
            syncStatusLabel.setText (msg, juce::dontSendNotification);
            break;
        }
        case kFileRemapInputs:
        {
            juce::String msg;
            ProsodyAudioHardware::remapAudioInputsToActiveRig (engine, *edit, &msg);
            if (inspectorView) inspectorView->refreshFromEdit();
            if (mixerView) mixerView->rebuildStrips();
            syncStatusLabel.setText (msg, juce::dontSendNotification);
            break;
        }
        case kFileTemplateHomeClarett:
        case kFileTemplateChurchBehringer:
        {
            const auto tpl = (id == kFileTemplateHomeClarett)
                                 ? ProsodyRigTemplates::TemplateId::HomeClarett8PreX
                                 : ProsodyRigTemplates::TemplateId::ChurchBehringer8Ch;
            const int n = ProsodyRigTemplates::applyHardwareRigTemplate (*edit, tpl);
            currentSongName = (id == kFileTemplateHomeClarett) ? "Home_Clarett_Session" : "Church_8Ch_Live";
            selectedTrackIdx = 0;
            inspectorView->refreshFromEdit();
            if (mixerView != nullptr) mixerView->rebuildStrips();
            timelineView->repaint();
            syncStatusLabel.setText ("Loaded Rig Template (" + juce::String (n) + " tracks pre-mapped to hardware inputs!)", juce::dontSendNotification);
            break;
        }
        case kFileClearRecent:    clearRecentSessions(); break;

        case kEditUndo:             edit->getUndoManager().undo(); timelineView->repaint(); pianoRollView->repaint(); inspectorView->refreshFromEdit(); break;
        case kEditRedo:             edit->getUndoManager().redo(); timelineView->repaint(); pianoRollView->repaint(); inspectorView->refreshFromEdit(); break;
        case kEditUndoHistory:
            ProsodyCrashRecovery::showUndoHistoryDialog (*edit, [this]
            {
                if (timelineView) timelineView->repaint();
                if (pianoRollView) pianoRollView->repaint();
                if (inspectorView) inspectorView->refreshFromEdit();
                if (mixerView) mixerView->rebuildStrips();
            });
            break;
        case kEditSelectAllNotes:   pianoRollView->selectAllNotes(); break;
        case kEditSplitAtPlayhead:  pianoRollView->splitAtPlayhead(); timelineView->repaint(); break;
        case kEditGlueClips:        pianoRollView->glueTrackClips();  timelineView->repaint(); break;
        case kEditTabTransient:
        {
            auto trs = TrackSendsState::getMusicalTracks (*edit);
            if (selectedTrackIdx >= 0 && selectedTrackIdx < trs.size())
            {
                const double curSec = edit->getTransport().getPosition().inSeconds();
                const double hit = ProsodyProStudio::findNextTransientOnTrack (*trs[selectedTrackIdx], curSec, false);
                if (hit >= 0.0)
                {
                    edit->getTransport().setPosition (te::TimePosition::fromSeconds (hit));
                    timelineView->repaint();
                    syncStatusLabel.setText ("Tab-to-Transient -> " + juce::String (hit, 3) + "s", juce::dontSendNotification);
                }
                else
                    syncStatusLabel.setText ("No further audio transients on '" + trs[selectedTrackIdx]->getName() + "'", juce::dontSendNotification);
            }
            break;
        }
        case kEditNormalizeClip:
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (timelineView->getSelectedClip()))
            {
                juce::String msg;
                if (ProsodyProStudio::normalizeAudioClipPeak (*wc, -1.0f, msg))
                {
                    inspectorView->refreshFromEdit();
                    timelineView->repaint();
                }
                syncStatusLabel.setText (msg, juce::dontSendNotification);
            }
            else
                syncStatusLabel.setText ("Select an audio clip first to normalize.", juce::dontSendNotification);
            break;
        }
        case kEditStripSilence:
            if (curTrack != nullptr)
            {
                for (auto* c : curTrack->getClips())
                {
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    {
                        juce::String msg;
                        ProsodyStripSilence::stripSilenceIntoRegions (*curTrack, *wc, -40.0f, 0.35, 0.04, 0.16, &msg);
                        if (msg.isNotEmpty()) syncStatusLabel.setText (msg, juce::dontSendNotification);
                        timelineView->repaint();
                        if (audioEditorView) audioEditorView->refreshFromTrack();
                        break;
                    }
                }
            }
            break;
        case kEditTimeQuantize:     pianoRollView->applyTimeQuantize(); break;
        case kEditScaleQuantize:    pianoRollView->applyScaleQuantize(); break;
        case kEditForceLegato:      pianoRollView->applyForceLegato(); break;
        case kEditHumanizeVelocity: pianoRollView->applyHumanizeVelocity(); break;
        case kEditTransposeUp:      pianoRollView->transposeSelection (12); break;
        case kEditTransposeDown:    pianoRollView->transposeSelection (-12); break;

        case kTrackNew:           showNewTrackDialog(); break;
        case kTrackNewAudio:
        {
            NewTrackSpec sp;
            sp.kind = NewTrackSpec::Kind::Audio;
            sp.count = 1;
            sp.namePrefix = "Audio";
            TabLogicTrackFactory::createTracks (*edit, sp);
            auto allTrs = TrackSendsState::getMusicalTracks (*edit);
            selectTrack (juce::jmax (0, allTrs.size() - 1));
            if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
            timelineView->repaint();
            syncStatusLabel.setText ("Created New Audio Track (Opt+Cmd+A)", juce::dontSendNotification);
            break;
        }
        case kTrackNewSoftwareInst:
        {
            NewTrackSpec sp;
            sp.kind = NewTrackSpec::Kind::SoftwareInstrument;
            sp.count = 1;
            sp.namePrefix = "Software Inst";
            TabLogicTrackFactory::createTracks (*edit, sp);
            auto allTrs = TrackSendsState::getMusicalTracks (*edit);
            selectTrack (juce::jmax (0, allTrs.size() - 1));
            if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
            timelineView->repaint();
            syncStatusLabel.setText ("Created New Software Instrument Track (Opt+Cmd+S)", juce::dontSendNotification);
            break;
        }
        case kTrackDuplicate:     duplicateSelectedTrack(); break;
        case kTrackDelete:        deleteSelectedTrack(); break;
        case kNavSetLocators:     timelineView->setCycleToSelectedClip(); updateToolbarStates(); break;
        case kNavZoomToFit:       toggleZoomToFit(); break;
        case kTrackRename:        timelineView->beginRenameTrack (selectedTrackIdx); break;
        case kTrackToggleMute:    if (curTrack) { curTrack->setMute (! curTrack->isMuted (false)); inspectorView->refreshFromEdit(); timelineView->repaint(); } break;
        case kTrackToggleSolo:    if (curTrack) { curTrack->setSolo (! curTrack->isSolo (false)); inspectorView->refreshFromEdit(); timelineView->repaint(); } break;
        case kTrackLoopClip:      timelineView->toggleSelectedClipLoop(); break;
        case kTrackDuplicateClip: timelineView->duplicateSelectedClip(); break;
        case kTrackDeleteClip:    timelineView->deleteSelectedClip(); break;
        case kTrackPackTakes:
            if (curTrack != nullptr)
            {
                if (auto* tf = TabLogicAudioRecording::packOverlappingClipsIntoTakes (*curTrack))
                    syncStatusLabel.setText ("Packed overlapping clips on " + curTrack->getName() + " into Take Folder (" + juce::String (tf->getNumTakes (false)) + " takes)", juce::dontSendNotification);
                timelineView->repaint();
            }
            break;
        case kTrackFreezeToggle:
            if (curTrack != nullptr)
            {
                juce::String fmsg;
                TabLogicTrackFreeze::freezeTrack (*edit, *curTrack, &fmsg);
                inspectorView->refreshFromEdit();
                timelineView->repaint();
                if (fmsg.isNotEmpty()) syncStatusLabel.setText (fmsg, juce::dontSendNotification);
            }
            break;
        case kTrackBounceInPlace:
            onBounceTrackInPlace (nullptr);
            break;
        case kTrackCrossfadeAudio:
            if (curTrack != nullptr)
            {
                juce::String msg;
                ProsodyCrossfadeOps::applyEqualPowerCrossfadesOnTrack (*curTrack, 0.035, &msg);
                timelineView->repaint();
                if (msg.isNotEmpty()) syncStatusLabel.setText (msg, juce::dontSendNotification);
            }
            break;
        case kTrackVersionNewEmpty:
        case kTrackVersionDuplicate:
            if (curTrack != nullptr)
            {
                const int ni = TabLogicTrackVersions::createNewVersion (*curTrack, id == kTrackVersionDuplicate);
                timelineView->repaint();
                pianoRollView->repaint();
                syncStatusLabel.setText ("Created Track Version " + TabLogicTrackVersions::getVersionName (*curTrack, ni)
                                         + " on '" + curTrack->getName() + "' (click v pill on track header to switch)",
                                         juce::dontSendNotification);
            }
            break;
        case kTrackModDuck:
        case kTrackModBreathe:
        case kTrackModPulse:
            if (curTrack != nullptr)
            {
                auto* existing = curTrack->pluginList.findFirstPluginOfType<ProsodyModulatorPlugin>();
                const int mIdx = (id == kTrackModBreathe) ? 1 : (id == kTrackModPulse ? 2 : 0);
                if (existing == nullptr)
                {
                    if (auto p = edit->getPluginCache().createNewPlugin (ProsodyModulatorPlugin::xmlTypeName, {}))
                    {
                        const int volIdx = curTrack->pluginList.indexOf (curTrack->getVolumePlugin());
                        curTrack->pluginList.insertPlugin (p, volIdx >= 0 ? volIdx : -1, nullptr);
                        existing = dynamic_cast<ProsodyModulatorPlugin*> (p.get());
                    }
                }
                if (existing != nullptr)
                {
                    existing->mode = mIdx;
                    existing->depth = 0.55f;
                    inspectorView->refreshFromEdit();
                    if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
                    syncStatusLabel.setText ("Added '" + ProsodyModulatorPlugin::getModeDisplayName (mIdx)
                                             + "' to '" + curTrack->getName() + "'!", juce::dontSendNotification);
                }
            }
            break;
        case kTrackModRemove:
            if (curTrack != nullptr)
            {
                if (auto* existing = curTrack->pluginList.findFirstPluginOfType<ProsodyModulatorPlugin>())
                {
                    existing->deleteFromParent();
                    inspectorView->refreshFromEdit();
                    if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
                    syncStatusLabel.setText ("Removed Modulator from '" + curTrack->getName() + "'", juce::dontSendNotification);
                }
            }
            break;
        case kTrackCreateStack:
        {
            auto selTracks = timelineView->getSelectedMusicalTracks();
            if (! selTracks.empty())
            {
                const juce::String stackName = (selTracks.size() > 1)
                    ? (selTracks.front()->getName() + " + " + juce::String (static_cast<int> (selTracks.size()) - 1) + " Stack")
                    : (selTracks.front()->getName() + " Stack");
                if (auto* bus = ProsodySummingStacks::createSummingStack (*edit, selTracks, stackName))
                {
                    inspectorView->refreshFromEdit();
                    if (mixerView != nullptr) mixerView->rebuildStrips();
                    timelineView->repaint();
                    syncStatusLabel.setText ("Created Logic Summing Stack '" + bus->getName()
                                             + "' (" + juce::String (static_cast<int> (selTracks.size())) + " track(s) routed to Bus "
                                             + juce::String (TrackSendsState::getAuxBusIndex (*bus) + 1) + ")",
                                             juce::dontSendNotification);
                }
            }
            break;
        }
        case kTrackOpenEq:        openEqWindow (selectedTrackIdx); break;
        case kTrackOpenPluginGui: pluginHostView->openActivePluginGUI(); break;
        case kTrackSavePreset:    inspectorView->saveCurrentChannelStripPreset(); break;
        case kTrackLoadPreset:    inspectorView->loadChannelStripPresetFromFile(); break;
        case kTrackImportLogicStrip:
            if (curTrack != nullptr)
            {
                LogicChannelStripImporter::showImportLogicStripChooser (*edit, *curTrack, [this] (const juce::String& msg)
                {
                    inspectorView->refreshFromEdit();
                    if (mixerView != nullptr) mixerView->rebuildStrips();
                    syncStatusLabel.setText (msg, juce::dontSendNotification);
                });
            }
            break;
        case kTrackClearPlugins:  pluginHostView->clearTrackExternalPlugins(); break;

        case kViewToggleInspector:     toggleInspector(); break;
        case kViewToggleEditor:        toggleSmartEditor(); break;
        case kViewToggleSmartControls: toggleBottomPane (BottomPane::SmartControls); break;
        case kViewToggleMixer:         toggleBottomPane (BottomPane::Mixer); break;
        case kViewOpenMixerWindow:     openDetachedMixerWindow(); break;
        case kViewTogglePlay:          toggleBottomPane (BottomPane::Play); break;
        case kViewTogglePlugins:       toggleBottomPane (BottomPane::Plugins); break;
        case kViewToggleAiStudio:      toggleBottomPane (BottomPane::AiStudio); break;
        case kViewStudioRemoteInfo:    showStudioRemoteInfoDialog(); break;
        case kViewCommandPalette:      openCommandPalette(); break;
        case kTrackSetupCueMix:
        {
            const auto msg = ProsodyProStudio::setupArtistCueMix (*edit);
            inspectorView->refreshFromEdit();
            if (mixerView) mixerView->rebuildStrips();
            timelineView->repaint();
            syncStatusLabel.setText (msg, juce::dontSendNotification);
            break;
        }
        case kTrackToggleMono:
        {
            const bool next = ! ProsodyProStudio::isMasterMono (*edit);
            ProsodyProStudio::setMasterMono (*edit, next);
            inspectorView->refreshFromEdit();
            if (mixerView) mixerView->rebuildStrips();
            syncStatusLabel.setText (next ? "Control Room: MONO Check ON" : "Control Room: Stereo Output", juce::dontSendNotification);
            break;
        }
        case kTrackToggleDim:
        {
            const bool next = ! ProsodyProStudio::isMasterDim (*edit);
            ProsodyProStudio::setMasterDim (*edit, next);
            inspectorView->refreshFromEdit();
            if (mixerView) mixerView->rebuildStrips();
            syncStatusLabel.setText (next ? "Control Room: DIM ON (-20 dB)" : "Control Room: DIM OFF", juce::dontSendNotification);
            break;
        }
        case kViewToggleSamples:
        {
            sampleBrowserVisible = ! sampleBrowserVisible;
            samplesBtn.setToggleState (sampleBrowserVisible, juce::dontSendNotification);
            if (sampleBrowserView) sampleBrowserView->setVisible (sampleBrowserVisible);
            resized();
            break;
        }
        case kViewSpectralClash:
        {
            const int trackA = selectedTrackIdx;
            const int trackB = (selectedTrackIdx == 0) ? 1 : 0;
            ProsodySpectralClash::showSpectralClashDialog (this, *edit, trackA, trackB, [this]
            {
                inspectorView->refreshFromEdit();
                if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
                timelineView->repaint();
            });
            break;
        }
        case kViewDrumSequencer:
        {
            ProsodyDrumSequencer::showDialog (this, *edit, selectedTrackIdx, [this] (const juce::String& msg)
            {
                syncStatusLabel.setText (msg, juce::dontSendNotification);
                inspectorView->refreshFromEdit();
                if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
                timelineView->repaint();
            });
            break;
        }
        case kViewQuickTrackJump:
            openQuickTrackJump();
            break;
        case kViewShortcuts:           ProsodyShortcutsOverlay::showShortcutsDialog (this); break;
        case kViewLoadReferenceTrack:  loadReferenceTrack(); break;
        case kViewToggleReferenceAB:   toggleReferenceAB(); break;
        case kViewToggleAutomation:    timelineView->toggleAutomation(); break;
        case kViewToggleFlex:          timelineView->toggleFlexView(); break;
        case kViewToggleTempoTrack:    timelineView->toggleTempoTrack(); menuItemsChanged(); break;
        case kViewToggleSigTrack:      timelineView->toggleSignatureTrack(); menuItemsChanged(); break;
        case kViewAddMarker:           timelineView->addMarkerAtPlayhead(); break;
        case kViewToggleMusicalTyping: toggleMusicalTyping(); break;
        case kViewToggleCatchPlayhead: pianoRollView->setCatchEnabled (! pianoRollView->isCatchEnabled()); break;
        case kViewZoomInH:             pianoRollView->setHorizontalZoom (pianoRollView->getPixelsPerBeat() * 1.25); break;
        case kViewZoomOutH:            pianoRollView->setHorizontalZoom (pianoRollView->getPixelsPerBeat() / 1.25); break;
        case kViewZoomInV:             pianoRollView->setVerticalZoom (pianoRollView->getRowHeight() + 2.0f); break;
        case kViewZoomOutV:            pianoRollView->setVerticalZoom (pianoRollView->getRowHeight() - 2.0f); break;

        case kTransPlayStop: onPlayToggle(); break;
        case kTransRecord:   onRecordToggle(); break;
        case kTransRewind:   onRewindToStart(); break;
        case kTransCycle:         toggleCycle(); break;
        case kTransClick:         toggleClick(); break;
        case kTransClickSettings:
            TabLogicClick::openSettingsDialog (*edit, [this] { menuItemsChanged(); });
            break;
        case kTransCountIn:       toggleCountIn(); break;
        case kTransCountInOff:    setCountInMode (te::Edit::CountIn::none);    break;
        case kTransCountIn1Beat:  setCountInMode (te::Edit::CountIn::oneBeat); break;
        case kTransCountIn2Beats: setCountInMode (te::Edit::CountIn::twoBeat); break;
        case kTransCountIn1Bar:   setCountInMode (te::Edit::CountIn::oneBar);  break;
        case kTransCountIn2Bars:  setCountInMode (te::Edit::CountIn::twoBar);  break;
        case kTransOverlapTakeFolder:
            TabLogicAudioRecording::setAudioOverlapMode (*edit, TabLogicAudioRecording::AudioOverlapMode::CreateTakeFolder);
            menuItemsChanged();
            syncStatusLabel.setText ("Audio Recording Mode: Create Logic Take Folder (Quick-Swipe Comping)", juce::dontSendNotification);
            break;
        case kTransOverlapLayerTracks:
            TabLogicAudioRecording::setAudioOverlapMode (*edit, TabLogicAudioRecording::AudioOverlapMode::LayerToParallelTracks);
            menuItemsChanged();
            syncStatusLabel.setText ("Audio Recording Mode: Layer Overlapping Passes to Parallel Tracks (Doubles / Harmonies)", juce::dontSendNotification);
            break;
        case kTransOverlapReplace:
            TabLogicAudioRecording::setAudioOverlapMode (*edit, TabLogicAudioRecording::AudioOverlapMode::Replace);
            menuItemsChanged();
            syncStatusLabel.setText ("Audio Recording Mode: Replace / Punch-In", juce::dontSendNotification);
            break;
        case kTransReturnToLocateAfterRec:
            returnToLocateAfterRec = ! returnToLocateAfterRec;
            if (edit != nullptr)
                edit->state.setProperty ("returnToLocateAfterRec", returnToLocateAfterRec, nullptr);
            menuItemsChanged();
            syncStatusLabel.setText (returnToLocateAfterRec
                                         ? "Record Start: Playhead automatically returns to last start point when stopping a recording"
                                         : "Record Start: Playhead stays where recording stopped",
                                     juce::dontSendNotification);
            break;
        case kTransAutoPunch:
        {
            const bool next = ! edit->recordingPunchInOut.get();
            edit->recordingPunchInOut = next;
            if (next && edit->getTransport().getLoopRange().getLength().inSeconds() < 0.25)
                edit->getTransport().setLoopRange ({ te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (4.0) });
            menuItemsChanged();
            timelineView->repaint();
            syncStatusLabel.setText (next ? "Auto-Punch ON: Recording punches in & out cleanly along the red Punch bar!"
                                          : "Auto-Punch OFF",
                                     juce::dontSendNotification);
            break;
        }
        case kTransLowLatency:    toggleLowLatencyMode(); break;
        case kTransBpmUp:      adjustBpm (1.0); break;
        case kTransBpmDown:  adjustBpm (-1.0); break;

        case kPlugQuickSearch:
            if (curTrack != nullptr)
            {
                TabLogicPluginSlots::showPluginSlotMenu (
                    this, *edit, *curTrack, TabLogicPluginSlots::SlotKind::AudioFx, nullptr,
                    [this] (TabLogicPluginSlots::SlotKind k)
                    {
                        pluginHostView->setCategoryFilter (k == TabLogicPluginSlots::SlotKind::Instrument
                                                               ? PluginHostView::CategoryFilter::Instruments
                                                               : PluginHostView::CategoryFilter::AudioFx);
                        setBottomPane (BottomPane::Plugins);
                    },
                    [this]
                    {
                        inspectorView->refreshFromEdit();
                        if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
                        timelineView->repaint();
                        routeMidiInputsToSelectedTrack();
                    });
            }
            break;
        case kPlugBrowse:    setBottomPane (BottomPane::Plugins); break;
        case kPlugScan:      setBottomPane (BottomPane::Plugins); pluginHostView->triggerScan(); break;
        case kPlugOpenGui:   pluginHostView->openActivePluginGUI(); break;
        case kPlugSaveState: pluginHostView->saveEditState(); break;
        case kPlugLoadState: pluginHostView->loadEditState(); break;

        case kMidiCaptureLast:  captureRecentMidiNotes(); break;
        case kMidiToggleTyping: toggleMusicalTyping(); break;
        case kMidiPanic:        sendMidiPanic(); break;
        case kMidiFixedVel100:  pianoRollView->applyFixedVelocity (100); break;
        case kMidiHalfSpeed:    pianoRollView->applyScaleSpeed (2.0); break;
        case kMidiDoubleSpeed:  pianoRollView->applyScaleSpeed (0.5); break;
        case kMidiReverse:      pianoRollView->applyReverseNotes(); break;
        case kMidiInvert:       pianoRollView->applyInvertPitch(); break;
        case kMidiTranspSemiUp:   pianoRollView->transposeSelection (1); break;
        case kMidiTranspSemiDown: pianoRollView->transposeSelection (-1); break;
        case kMidiFxArp8:
        case kMidiFxArp16:
        case kMidiFxChordMaj:
        case kMidiFxChordMin:
        case kMidiFxTranspUp:
        case kMidiFxTranspDown:
            if (curTrack != nullptr)
            {
                if (auto* fx = TabLogicMidiFx::ensureTrackMidiFx (*edit, *curTrack))
                {
                    fx->setEnabled (true);
                    if (id == kMidiFxArp8)       { fx->modeVal = TabLogicMidiFxPlugin::ModeArp; fx->arpDivVal = 2; fx->arpStyleVal = TabLogicMidiFxPlugin::ArpUp; }
                    else if (id == kMidiFxArp16) { fx->modeVal = TabLogicMidiFxPlugin::ModeArp; fx->arpDivVal = 4; fx->arpStyleVal = TabLogicMidiFxPlugin::ArpUp; }
                    else if (id == kMidiFxChordMaj) { fx->modeVal = TabLogicMidiFxPlugin::ModeChord; fx->chordKindVal = TabLogicMidiFxPlugin::ChordMajor; }
                    else if (id == kMidiFxChordMin) { fx->modeVal = TabLogicMidiFxPlugin::ModeChord; fx->chordKindVal = TabLogicMidiFxPlugin::ChordMinor; }
                    else if (id == kMidiFxTranspUp) { fx->modeVal = TabLogicMidiFxPlugin::ModeTranspose; fx->transposeVal = 12; }
                    else if (id == kMidiFxTranspDown) { fx->modeVal = TabLogicMidiFxPlugin::ModeTranspose; fx->transposeVal = -12; }
                    inspectorView->refreshFromEdit();
                    if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
                    syncStatusLabel.setText ("MIDI FX active on " + curTrack->getName() + ": " + fx->getShortLabel(), juce::dontSendNotification);
                }
            }
            break;
        case kMidiFxRemove:
            if (curTrack != nullptr)
                if (auto* fx = TabLogicMidiFx::getTrackMidiFx (*curTrack))
                {
                    fx->deleteFromParent();
                    edit->restartPlayback();
                    inspectorView->refreshFromEdit();
                    if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
                }
            break;
        default:
            if (id >= kMidiInputBase)
            {
                if (id == kMidiInputBase)
                {
                    selectedMidiInputName = "All MIDI Ins";
                }
                else
                {
                    int devIdx = 1;
                    for (auto* inInst : edit->getAllInputDevices())
                        if (inInst->getInputDevice().isMidi() && inInst->getInputDevice().getName() != "All MIDI Ins")
                            if (kMidiInputBase + devIdx++ == id)
                                selectedMidiInputName = inInst->getInputDevice().getName();
                }
                routeMidiInputsToSelectedTrack();
                syncStatusLabel.setText ("MIDI Input: " + selectedMidiInputName, juce::dontSendNotification);
            }
            break;
    }
    menuItemsChanged();
}

//==============================================================================
void MainComponent::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    if (device != nullptr && device->getCurrentSampleRate() > 0.0)
        audioSampleRate.store (device->getCurrentSampleRate(), std::memory_order_relaxed);

    // Ensure multi-channel interfaces (e.g. Focusrite Clarett) always route Stereo Out 1+2 (L+R) instead of mono Left!
    juce::Component::SafePointer<MainComponent> safeThis (this);
    juce::MessageManager::callAsync ([safeThis]
    {
        if (safeThis == nullptr) return;
        ProsodyAudioHardware::ensureStereoOutputActive (safeThis->engine, safeThis->edit.get());
    });
}

void MainComponent::audioDeviceStopped()
{
}

void MainComponent::audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                                      int numInputChannels,
                                                      float* const* outputChannelData,
                                                      int numOutputChannels,
                                                      int numSamples,
                                                      const juce::AudioIODeviceCallbackContext&)
{
    // Always clear JUCE AudioDeviceManager's scratch output buffer first!
    if (outputChannelData != nullptr && numSamples > 0)
    {
        for (int ch = 0; ch < numOutputChannels; ++ch)
            if (float* dst = outputChannelData[ch])
                juce::FloatVectorOperations::clear (dst, numSamples);

        // Stream Studio One-style Reference Track A/B cleanly straight to output (bypasses Master Ozone chain!)
        if (refAbActive.load (std::memory_order_relaxed) && refLock.tryEnter())
        {
            const int len = refAudioBuffer.getNumSamples();
            if (len > 4)
            {
                const double sr = juce::jmax (8000.0, audioSampleRate.load (std::memory_order_relaxed));
                const double inc = refSourceSampleRate / sr;
                const float* srcL = refAudioBuffer.getReadPointer (0);
                const float* srcR = refAudioBuffer.getNumChannels() > 1 ? refAudioBuffer.getReadPointer (1) : srcL;
                float* dstL = outputChannelData[0];
                float* dstR = (numOutputChannels > 1 && outputChannelData[1] != nullptr) ? outputChannelData[1] : dstL;

                for (int s = 0; s < numSamples; ++s)
                {
                    const int i0 = static_cast<int> (refReadPos) % len;
                    const int i1 = (i0 + 1) % len;
                    const float frac = static_cast<float> (refReadPos - std::floor (refReadPos));
                    const float l = (srcL[i0] * (1.0f - frac) + srcL[i1] * frac) * 0.78f;
                    const float r = (srcR[i0] * (1.0f - frac) + srcR[i1] * frac) * 0.78f;
                    if (dstL != nullptr) dstL[s] += l;
                    if (dstR != nullptr && dstR != dstL) dstR[s] += r;
                    refReadPos += inc;
                    while (refReadPos >= static_cast<double> (len)) refReadPos -= static_cast<double> (len);
                }
            }
            refLock.exit();
        }
    }

    if (inputChannelData == nullptr || numInputChannels <= 0 || numSamples <= 0)
        return;

    const double sr = audioSampleRate.load (std::memory_order_relaxed);
    std::array<float, 512> monoChunk {};

    int offset = 0;
    while (offset < numSamples)
    {
        const int n = juce::jmin (numSamples - offset, static_cast<int> (monoChunk.size()));
        int activeCh = 0;
        for (int i = 0; i < n; ++i)
            monoChunk[static_cast<size_t> (i)] = 0.0f;

        for (int ch = 0; ch < numInputChannels; ++ch)
        {
            if (const float* src = inputChannelData[ch])
            {
                ++activeCh;
                for (int i = 0; i < n; ++i)
                    monoChunk[static_cast<size_t> (i)] += src[offset + i];
            }
        }

        if (activeCh > 0)
        {
            if (activeCh > 1)
            {
                const float inv = 1.0f / static_cast<float> (activeCh);
                for (int i = 0; i < n; ++i)
                    monoChunk[static_cast<size_t> (i)] *= inv;
            }
            tunerCard.pushSamples (monoChunk.data(), n, sr);
            float blkPeak = 0.0f;
            for (int i = 0; i < n; ++i)
                blkPeak = juce::jmax (blkPeak, std::abs (monoChunk[static_cast<size_t> (i)]));
            float cur = liveAudioInputPeak.load (std::memory_order_relaxed);
            while (blkPeak > cur && ! liveAudioInputPeak.compare_exchange_weak (cur, blkPeak, std::memory_order_relaxed))
            {}
        }

        offset += n;
    }
}

void MainComponent::duplicateSelectedTrack()
{
    if (edit == nullptr) return;
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (selectedTrackIdx < 0 || selectedTrackIdx >= tracks.size()) return;
    auto* src = tracks[selectedTrackIdx];
    if (src == nullptr) return;

    te::TrackInsertPoint tip (nullptr, src);
    auto newTr = edit->insertNewAudioTrack (tip, nullptr);
    if (newTr == nullptr) return;

    newTr->setName (src->getName() + " Copy");
    for (const auto& prop : { "trackKind", "tabLogicColour", "prosodyIcon" })
        if (src->state.hasProperty (prop))
            newTr->state.setProperty (prop, src->state.getProperty (prop), nullptr);

    if (auto* svp = src->getVolumePlugin())
        if (auto* dvp = newTr->getVolumePlugin())
        {
            dvp->setVolumeDb (svp->getVolumeDb());
            dvp->setPan (svp->getPan());
        }

    // Clone all external plugins (instrument + Audio FX) with exact state!
    int insIdx = 0;
    for (auto* p : src->pluginList)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
        {
            ext->flushPluginStateToValueTree();
            auto copyTree = ext->state.createCopy();
            copyTree.removeProperty (te::IDs::id, nullptr);
            if (auto cloned = edit->getPluginCache().createNewPlugin (copyTree))
                newTr->pluginList.insertPlugin (cloned, insIdx++, nullptr);
        }
    }

    auto updated = TrackSendsState::getMusicalTracks (*edit);
    const int newIdx = updated.indexOf (newTr.get());
    if (newIdx >= 0) selectTrack (newIdx);
    if (activeBottomPane == BottomPane::Mixer && mixerView) mixerView->rebuildStrips();
    if (inspectorView) inspectorView->refreshFromEdit();
    if (timelineView) timelineView->repaint();
    syncStatusLabel.setText ("Duplicated track '" + src->getName() + "' with all plug-in settings (Cmd+D)", juce::dontSendNotification);
}

void MainComponent::deleteSelectedTrack()
{
    if (edit == nullptr) return;
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (tracks.size() <= 1 || selectedTrackIdx < 0 || selectedTrackIdx >= tracks.size())
    {
        syncStatusLabel.setText ("Cannot delete the last remaining track.", juce::dontSendNotification);
        return;
    }
    auto* tr = tracks[selectedTrackIdx];
    const auto nm = tr->getName();
    edit->deleteTrack (tr);
    selectTrack (juce::jlimit (0, tracks.size() - 2, selectedTrackIdx));
    if (activeBottomPane == BottomPane::Mixer && mixerView) mixerView->rebuildStrips();
    if (inspectorView) inspectorView->refreshFromEdit();
    if (timelineView) timelineView->repaint();
    syncStatusLabel.setText ("Deleted track '" + nm + "'", juce::dontSendNotification);
}

void MainComponent::toggleZoomToFit()
{
    if (timelineView == nullptr || edit == nullptr) return;
    if (zoomToFitActive)
    {
        timelineView->setVisibleBars (savedZoomVisibleBars);
        timelineView->setScrollSeconds (savedZoomScrollSec);
        zoomToFitActive = false;
        syncStatusLabel.setText ("Restored previous Arrangement zoom (Z)", juce::dontSendNotification);
        return;
    }

    savedZoomVisibleBars = timelineView->getVisibleBars();
    savedZoomScrollSec   = timelineView->getScrollSeconds();
    const double spb = 4.0 * (60.0 / juce::jmax (20.0, getBpm()));

    if (auto* selClip = timelineView->getSelectedClip())
    {
        const double s = selClip->getPosition().getStart().inSeconds();
        const double lenBars = juce::jlimit (1.0, 64.0, (selClip->getPosition().getLength().inSeconds() / spb) * 1.15);
        timelineView->setVisibleBars (lenBars);
        timelineView->setScrollSeconds (juce::jmax (0.0, s - spb * 0.1));
        syncStatusLabel.setText ("Zoomed to fit selected region '" + selClip->getName() + "' (Z to restore)", juce::dontSendNotification);
    }
    else
    {
        const double songBars = juce::jlimit (4.0, 128.0, timelineView->getSongLengthBars() + 1.0);
        timelineView->setVisibleBars (songBars);
        timelineView->setScrollSeconds (0.0);
        syncStatusLabel.setText ("Zoomed to fit full project (" + juce::String (songBars, 0) + " bars — Z to restore)", juce::dontSendNotification);
    }
    zoomToFitActive = true;
}

void MainComponent::autoConnectLaunchControlXl()
{
    auto& dm = engine.getDeviceManager().deviceManager;
    for (const auto& dev : juce::MidiInput::getAvailableDevices())
    {
        const auto nm = dev.name.toLowerCase();
        if (nm.contains ("launch control") || nm.contains ("lcxl") || nm.contains ("novation"))
        {
            if (! dm.isMidiInputDeviceEnabled (dev.identifier))
                dm.setMidiInputDeviceEnabled (dev.identifier, true);
        }
    }
}

void MainComponent::handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message)
{
    if (message.isController() && source != nullptr)
    {
        const auto srcName = source->getName().toLowerCase();
        if (srcName.contains ("launch control") || srcName.contains ("lcxl") || srcName.contains ("novation"))
        {
            const int cc = message.getControllerNumber();
            const int val = message.getControllerValue();
            int trackIdx = -1;
            int kind = -1;
            if (cc >= 77 && cc <= 84)      { trackIdx = cc - 77; kind = 0; } // Faders 1-8 -> Track 1-8 Volume!
            else if (cc >= 49 && cc <= 56) { trackIdx = cc - 49; kind = 1; } // Bottom Knobs 1-8 -> Track 1-8 Pan!
            else if (cc >= 13 && cc <= 20) { trackIdx = cc - 13; kind = 2; } // Top Knobs 1-8 -> Bus 1 Send!
            else if (cc >= 29 && cc <= 36) { trackIdx = cc - 29; kind = 3; } // Mid Knobs 1-8 -> Bus 2 Send!

            if (trackIdx >= 0 && kind >= 0)
            {
                const juce::SpinLock::ScopedLockType sl (hwMixerCcLock);
                hwMixerCcPending.push_back ({ trackIdx, kind, val });
                if (hwMixerCcPending.size() > 128)
                    hwMixerCcPending.erase (hwMixerCcPending.begin());
                return;
            }
        }
    }

    if (message.isNoteOnOrOff())
    {
        const bool isOn = message.isNoteOn() && message.getVelocity() > 0;
        const juce::SpinLock::ScopedLockType sl (hwCaptureLock);
        hwCapturePending.push_back ({ message.getNoteNumber(),
                                      isOn ? juce::jlimit (1, 127, static_cast<int> (message.getVelocity())) : 0,
                                      juce::Time::getMillisecondCounterHiRes() * 0.001,
                                      isOn });
        if (hwCapturePending.size() > 512)
            hwCapturePending.erase (hwCapturePending.begin());
    }
}

void MainComponent::openDetachedMixerWindow()
{
    if (edit == nullptr) return;

    auto getSecondaryMonitorBounds = [this]() -> juce::Rectangle<int>
    {
        const auto& displays = juce::Desktop::getInstance().getDisplays().displays;
        const auto mainCentre = getTopLevelComponent() != nullptr
                                    ? getTopLevelComponent()->getScreenBounds().getCentre()
                                    : juce::Point<int>();
        for (const auto& d : displays)
            if (! d.logicalBounds.contains (mainCentre.toFloat()) && d.userBounds.getWidth() >= 400.0f && d.userBounds.getHeight() >= 260.0f)
                return d.userBounds.toNearestInt().reduced (6);
        return {};
    };

    if (detachedMixerWindow != nullptr)
    {
        const auto secArea = getSecondaryMonitorBounds();
        if (! secArea.isEmpty() && ! secArea.contains (detachedMixerWindow->getScreenBounds().getCentre()))
            detachedMixerWindow->setBounds (secArea);
        detachedMixerWindow->setVisible (true);
        detachedMixerWindow->toFront (true);
        return;
    }

    struct DetachedMixerWin : public juce::DocumentWindow
    {
        std::function<void ()> onClose;
        DetachedMixerWin (const juce::String& title, std::function<void ()> closeCb)
            : juce::DocumentWindow (title, TabLogicTheme::kForestBg, juce::DocumentWindow::allButtons),
              onClose (std::move (closeCb))
        {
            setUsingNativeTitleBar (true);
            setResizable (true, true);
        }
        ~DetachedMixerWin() override { setLookAndFeel (nullptr); }
        void closeButtonPressed() override
        {
            setVisible (false);
            if (onClose) onClose();
        }
    };

    auto* popMixer = new MixerView (*edit);
    popMixer->setLookAndFeel (&lookAndFeel);
    popMixer->setDetachedMode (true);
    popMixer->setStripWidth (148);
    popMixer->setSelectedTrackIndex (selectedTrackIdx);
    popMixer->onTrackSelected = [this] (int idx) { selectTrack (idx); };
    popMixer->onOpenEqForTrack = [this] (int idx) { openEqWindow (idx); };
    popMixer->onOpenPluginBrowser = [this] (int idx, TabLogicPluginSlots::SlotKind kind)
    {
        selectTrack (idx);
        pluginHostView->setCategoryFilter (kind == TabLogicPluginSlots::SlotKind::Instrument
                                               ? PluginHostView::CategoryFilter::Instruments
                                               : PluginHostView::CategoryFilter::AudioFx);
        setBottomPane (BottomPane::Plugins);
    };
    popMixer->onOpenMasteringAssistant = [this] (int actionId) { handleMasteringAssistantAction (actionId); };
    popMixer->onMixChanged = [this]
    {
        inspectorView->refreshFromEdit();
        if (mixerView != nullptr) mixerView->rebuildStrips();
        timelineView->repaint();
    };

    const auto secArea = getSecondaryMonitorBounds();
    const int initW = secArea.isEmpty() ? 1280 : secArea.getWidth();
    const int initH = secArea.isEmpty() ? 640  : secArea.getHeight();
    popMixer->setSize (initW, initH);

    detachedMixerWindow = std::make_unique<DetachedMixerWin> ("Prosody Studio - Mixer Console", nullptr);
    detachedMixerWindow->setLookAndFeel (&lookAndFeel);
    detachedMixerWindow->setContentOwned (popMixer, true);
    if (! secArea.isEmpty())
        detachedMixerWindow->setBounds (secArea);
    else
        detachedMixerWindow->centreWithSize (initW, initH);
    detachedMixerWindow->setVisible (true);
    detachedMixerWindow->toFront (true);
    syncStatusLabel.setText (secArea.isEmpty()
                                 ? "Opened separate Mixer Window (Cmd+2)"
                                 : "Opened Mixer Console on secondary display (Cmd+2)",
                             juce::dontSendNotification);
}

void MainComponent::handleMasteringAssistantAction (int actionId)
{
    if (edit == nullptr) return;
    if (actionId == 1)
    {
        setFocusMode (2); // Broadcast Mastering Suite + Stereo Out focus!
    }
    else if (actionId == 2)
    {
        setBottomPane (BottomPane::AiStudio);
        syncStatusLabel.setText ("Opened AI Mastering Assistant (Chat, Headroom Trim & Ozone 12)", juce::dontSendNotification);
    }
    else if (actionId == 3)
    {
        for (auto* p : edit->getMasterPluginList())
            if (auto* ep = dynamic_cast<te::ExternalPlugin*> (p))
                if (ep->getName().containsIgnoreCase ("Ozone"))
                {
                    TabLogicPluginSlots::showPluginGuiWhenReady (te::ExternalPlugin::Ptr (ep));
                    syncStatusLabel.setText ("Opened " + ep->getName() + " on Stereo Out", juce::dontSendNotification);
                    return;
                }
        juce::PluginDescription desc;
        if (TabLogicPluginSlots::findPluginByQuery (engine, "Ozone", false, desc, true))
        {
            TabLogicPluginSlots::loadMasterPluginIntoSlot (*edit, desc, nullptr, true, nullptr);
            if (inspectorView) inspectorView->refreshFromEdit();
            if (mixerView) mixerView->rebuildStrips();
            syncStatusLabel.setText ("Loaded " + desc.name + " onto Stereo Out Master Bus!", juce::dontSendNotification);
            return;
        }
        setBottomPane (BottomPane::AiStudio);
        syncStatusLabel.setText ("Ozone not found in scan cache yet - opened AI Mastering Assistant", juce::dontSendNotification);
    }
    else if (actionId == 4)
    {
        int trimmed = 0;
        for (auto* t : TrackSendsState::getMusicalTracks (*edit))
        {
            if (auto* vp = t->getVolumePlugin())
            {
                vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, vp->getVolumeDb() - 3.5f));
                ++trimmed;
            }
        }
        if (inspectorView) inspectorView->refreshFromEdit();
        if (mixerView) mixerView->rebuildStrips();
        if (timelineView) timelineView->repaint();
        syncStatusLabel.setText ("Mastering Assistant: Trimmed " + juce::String (trimmed) + " tracks by -3.5 dB for clean -6 dBFS Ozone headroom", juce::dontSendNotification);
    }
    else if (actionId == 5)
    {
        int loaded = 0;
        for (const char* needle : { "UADx API 2500", "UADx Ampex ATR-102" })
        {
            juce::PluginDescription d;
            if (TabLogicPluginSlots::findPluginByQuery (engine, needle, false, d, true))
            {
                TabLogicPluginSlots::loadMasterPluginIntoSlot (*edit, d, nullptr, false, nullptr);
                ++loaded;
            }
        }
        if (inspectorView) inspectorView->refreshFromEdit();
        if (mixerView) mixerView->rebuildStrips();
        syncStatusLabel.setText (loaded > 0 ? ("Inserted UAD Mastering Glue (" + juce::String (loaded) + " plugin(s)) onto Stereo Out")
                                            : "UAD Mastering Glue plugins not scanned yet - scan VST3/AU in Plugins pane",
                                 juce::dontSendNotification);
    }
    else if (actionId == 6)
    {
        if (refAudioBuffer.getNumSamples() <= 0) loadReferenceTrack();
        else                                     toggleReferenceAB();
    }
}

void MainComponent::setFocusMode (int modeIndex)
{
    activeFocusMode = juce::jlimit (0, 2, modeIndex);
    if (activeFocusMode == 0) // WRITE
    {
        showInspector = true;
        setBottomPane (BottomPane::PianoRoll);
        syncStatusLabel.setText ("WRITE Focus: Clean arrangement + Piano Roll Editor", juce::dontSendNotification);
    }
    else if (activeFocusMode == 1) // MIX
    {
        showInspector = true;
        setBottomPane (BottomPane::Mixer);
        syncStatusLabel.setText ("MIX Focus: Console strips, buses, sends & UAD channel strips", juce::dontSendNotification);
    }
    else // MASTER
    {
        showInspector = true;
        if (inspectorView != nullptr) inspectorView->setFocusedAuxBus (-1);
        setBottomPane (BottomPane::Mastering);
        syncStatusLabel.setText ("MASTER Focus: Broadcast LUFS + True Peak + 31-Band RTA + Stereo Phase + Ref A/B", juce::dontSendNotification);
    }
    updateToolbarStates();
    resized();
}

void MainComponent::loadReferenceTrack()
{
    activeFileChooser = std::make_unique<juce::FileChooser> (
        "Load Reference Track for Master A/B (WAV / MP3 / AIFF)",
        juce::File::getSpecialLocation (juce::File::userMusicDirectory),
        "*.wav;*.mp3;*.aif;*.aiff;*.m4a;*.flac");

    juce::Component::SafePointer<MainComponent> safeThis (this);
    activeFileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr) return;
            const auto file = fc.getResult();
            if (! file.existsAsFile()) return;

            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
            if (reader == nullptr || reader->lengthInSamples < 1024)
            {
                safeThis->syncStatusLabel.setText ("Could not decode reference audio file.", juce::dontSendNotification);
                return;
            }
            const int maxSamples = static_cast<int> (juce::jmin<juce::int64> (reader->lengthInSamples,
                                                                              static_cast<juce::int64> (reader->sampleRate * 360.0)));
            juce::AudioBuffer<float> buf (juce::jlimit (1, 2, static_cast<int> (reader->numChannels)), maxSamples);
            reader->read (&buf, 0, maxSamples, 0, true, true);
            {
                const juce::SpinLock::ScopedLockType sl (safeThis->refLock);
                safeThis->refAudioBuffer = std::move (buf);
                safeThis->refSourceSampleRate = reader->sampleRate;
                safeThis->refReadPos = 0.0;
                safeThis->refTrackName = file.getFileNameWithoutExtension();
            }
            safeThis->syncStatusLabel.setText ("Loaded Reference Track: " + safeThis->refTrackName + " - click 'Ref A/B' to compare!",
                                               juce::dontSendNotification);
            safeThis->updateToolbarStates();
        });
}

void MainComponent::toggleReferenceAB()
{
    if (refAudioBuffer.getNumSamples() <= 0)
    {
        loadReferenceTrack();
        return;
    }

    const bool next = ! refAbActive.load();
    if (auto* mv = edit != nullptr ? edit->getMasterVolumePlugin().get() : nullptr)
    {
        if (next)
        {
            savedMasterVolBeforeRef = mv->getVolumeDb();
            mv->setVolumeDb (-96.0f);
        }
        else
        {
            mv->setVolumeDb (savedMasterVolBeforeRef);
        }
    }
    refAbActive.store (next);
    syncStatusLabel.setText (next ? ("LISTENING TO REFERENCE: " + refTrackName + " (Master Ozone bypassed)")
                                  : ("Back to YOUR MIX (" + currentSongName + ")"),
                             juce::dontSendNotification);
    updateToolbarStates();
}

void MainComponent::openCommandPalette()
{
    struct CmdItem { juce::String name; juce::String group; std::function<void()> run; };
    std::vector<CmdItem> cmds = {
        { "Open Welcome Hub & Project Templates",   "Project",   [this] { openWelcomeHub(); } },
        { "New Audio / Software Track...",          "Track",     [this] { showNewTrackDialog(); } },
        { "Freeze / Unfreeze Selected Track",       "Track",     [this] { menuItemSelected (kTrackFreezeToggle, 2); } },
        { "Create Track Stack (Group Bus)",         "Track",     [this] { menuItemSelected (kTrackCreateStack, 2); } },
        { "Track Version: New Empty Take (v+1)",    "Track",     [this] { menuItemSelected (kTrackVersionNewEmpty, 2); } },
        { "Track Version: Duplicate Current",       "Track",     [this] { menuItemSelected (kTrackVersionDuplicate, 2); } },
        { "Drop-In Modulator: 1/4 Sidechain Pump",  "Modulator", [this] { menuItemSelected (kTrackModDuck, 2); } },
        { "Drop-In Modulator: Slow Breathe LFO",    "Modulator", [this] { menuItemSelected (kTrackModBreathe, 2); } },
        { "Drop-In Modulator: 1/8 Rhythmic Pulse",  "Modulator", [this] { menuItemSelected (kTrackModPulse, 2); } },
        { "Remove Drop-In Modulator",               "Modulator", [this] { menuItemSelected (kTrackModRemove, 2); } },
        { "Open Channel EQ (Pro-Q / Revamp EQ)",    "Mix",       [this] { openEqWindow (selectedTrackIdx); } },
        { "Open Detached Mixer Window (Dual Screen)","View",     [this] { openDetachedMixerWindow(); } },
        { "Prosody Remote (Tablet DAW Mixer & Editor)", "Remote",[this] { showStudioRemoteInfoDialog(); } },
        { "Focus Mode: WRITE (Clean Arrangement)",  "Workspace", [this] { setFocusMode (0); } },
        { "Focus Mode: MIX (Console & Buses)",      "Workspace", [this] { setFocusMode (1); } },
        { "Focus Mode: MASTER (LUFS & Ozone 12)",   "Workspace", [this] { setFocusMode (2); } },
        { "Load Reference Track for Master A/B...", "Master",    [this] { loadReferenceTrack(); } },
        { "Toggle Reference Track A/B",             "Master",    [this] { toggleReferenceAB(); } },
        { "Capture Recent MIDI (Shift+R)",          "MIDI",      [this] { captureRecentMidiNotes(); } },
        { "Toggle Editor Collapse Mode",            "Editor",    [this] { if (pianoRollView) pianoRollView->setScaleFoldEnabled (! pianoRollView->isScaleFoldEnabled()); } },
        { "Apply MIDI Chord Strum",                 "Editor",    [this] { if (pianoRollView) pianoRollView->applyStrumSelection (true, 0.045); } },
        { "Humanize MIDI Velocities",               "Editor",    [this] { if (pianoRollView) pianoRollView->applyHumanizeVelocity(); } },
        { "Toggle Flex Rhythm & Warp View",         "Audio",     [this] { if (timelineView) timelineView->toggleFlexView(); } },
        { "Open Flex Time Editor (Warp & Quantize)","Audio",     [this] { setBottomPane (BottomPane::AudioEditor); if (audioEditorView) audioEditorView->setEditorMode (AudioEditorView::EditorMode::FlexTime); } },
        { "Open Flex Pitch Editor (Blobs & Key Snap)","Pitch",   [this] { setBottomPane (BottomPane::AudioEditor); if (audioEditorView) audioEditorView->setEditorMode (AudioEditorView::EditorMode::FlexPitch); } },
        { "Open Melodyne Pitch Editor (ARA Window)","Pitch",     [this] { if (timelineView) timelineView->openMelodyneOnSelectedTrack(); } },
        { "Rack: Worship Lead Vocal (Melodyne+UAD)", "Rack",     [this] { menuItemSelected (kTrackRackBase + 0, 2); } },
        { "Rack: Worship Electric (John Mayer+BigSky)","Rack",   [this] { menuItemSelected (kTrackRackBase + 3, 2); } },
        { "Rack: Keyscape Grand Studio",            "Rack",      [this] { menuItemSelected (kTrackRackBase + 7, 2); } },
        { "Rack: Mastering SSL Glue + Ozone 12",    "Rack",      [this] { menuItemSelected (kTrackRackBase + 12, 2); } },
        { "Send Song to Prosody Stage (Live App)",  "Stage",     [this] { menuItemSelected (kFileSendToLive, 0); } },
        { "Toggle Global Chord Track",              "View",      [this] { if (timelineView) timelineView->toggleChordTrack(); } },
        { "Auto-Detect Global Chords from MIDI",    "MIDI",      [this] { if (timelineView) timelineView->autoDetectGlobalChords(); } },
        { "Jarvis: Listen & Diagnose My Mix",       "AI",        [this] { setBottomPane (BottomPane::AiStudio); if (aiAssistantView) aiAssistantView->startMixDiagnosis(); } },
        { "Jarvis: Match Reference Track Tone...",  "AI",        [this] { setBottomPane (BottomPane::AiStudio); if (aiAssistantView) aiAssistantView->pickAndMatchReferenceTrack(); } },
        { "Save & Sync (.lukedaw Package)",         "File",      [this] { onSaveAndSync(); } },
        { "Collect All & Save (Consolidate Audio)", "File",      [this] { onCollectAllAndSave(); } },
        { "Auto-Remap Inputs (Ch 1-8) to Active Rig","Hardware", [this] { menuItemSelected (kFileRemapInputs, 0); } },
        { "Toggle Auto-Punch Recording (In/Out)",   "Transport", [this] { if (edit) { edit->recordingPunchInOut = ! edit->recordingPunchInOut.get(); if (timelineView) timelineView->repaint(); } } },
        { "Toggle Low-Latency Tracking Mode (LL)",  "Transport", [this] { toggleLowLatencyMode(); } },
        { "1-Click Auto-Migrate Logic Project (Bridge)", "File", [this] { onAutoMigrateLogicProject(); } },
        { "Bounce Mix (WAV / FLAC / -14 LUFS)...",       "File", [this] { onBounceMixToWav(); } },
        { "Bounce Track in Place (With FX) [Ctrl+B]","Track",    [this] { onBounceTrackInPlace (nullptr); } },
        { "Export Arrangement as MIDI (.mid)...",   "File",      [this] { onExportMidiFile (false); } },
        { "Apply Equal-Power Crossfades on Track",  "Audio",     [this] { menuItemSelected (kTrackCrossfadeAudio, 2); } },
        { "Export All Tracks as Stems (Wet w/ FX)...","File",    [this] { onExportAllStems (true); } },
        { "Export All Tracks as Stems (Dry)... ",   "File",      [this] { onExportAllStems (false); } },
        { "Undo History...",                        "Edit",      [this] { menuItemSelected (kEditUndoHistory, 1); } },
        { "Smart Strip Silence (Auto-Trim Bleed)",  "Audio",     [this] { menuItemSelected (kEditStripSilence, 1); } },
        { "Tab to Next Audio Transient [Tab]",      "Audio",     [this] { menuItemSelected (kEditTabTransient, 1); } },
        { "Normalize Selected Audio Clip (-1 dB)",  "Audio",     [this] { menuItemSelected (kEditNormalizeClip, 1); } },
        { "Control Room: Toggle MONO Check",        "Mix",       [this] { menuItemSelected (kTrackToggleMono, 4); } },
        { "Control Room: Toggle DIM (-20 dB)",      "Mix",       [this] { menuItemSelected (kTrackToggleDim, 4); } },
        { "Setup Artist Cue / Headphone Mix",       "Mix",       [this] { menuItemSelected (kTrackSetupCueMix, 4); } },
        { "Studio Session & Track Notes...",        "File",      [this] { menuItemSelected (kFileStudioNotes, 0); } },
        { "Audio Pool & Unused Media Cleanup...",   "File",      [this] { menuItemSelected (kFileAudioPool, 0); } },
        { "Toggle Samples & Loops Browser",         "Samples",   [this] { menuItemSelected (kViewToggleSamples, 4); } },
        { "Quick Track Jump [Cmd+J]",               "Navigate",  [this] { openQuickTrackJump(); } },
        { "Save Session as Studio Template...",     "Template",  [this] { saveAsStudioTemplate(); } },
        { "Spectral Clash Overlay (Track A vs B)...", "Mix",     [this] { menuItemSelected (kViewSpectralClash, 4); } },
        { "Drum Step Sequencer & Pad Rack...",      "Drums",     [this] { menuItemSelected (kViewDrumSequencer, 4); } },
        { "Mix Snapshot A (Save / Recall)",         "Mix",       [this] { syncStatusLabel.setText (ProsodyMixSnapshots::recallSnapshot (*edit, 0), juce::dontSendNotification); inspectorView->refreshFromEdit(); mixerView->rebuildStrips(); timelineView->repaint(); } },
        { "Mix Snapshot B (Save / Recall)",         "Mix",       [this] { syncStatusLabel.setText (ProsodyMixSnapshots::recallSnapshot (*edit, 1), juce::dontSendNotification); inspectorView->refreshFromEdit(); mixerView->rebuildStrips(); timelineView->repaint(); } },
        { "Mix Snapshot C (Save / Recall)",         "Mix",       [this] { syncStatusLabel.setText (ProsodyMixSnapshots::recallSnapshot (*edit, 2), juce::dontSendNotification); inspectorView->refreshFromEdit(); mixerView->rebuildStrips(); timelineView->repaint(); } },
        { "Keyboard Shortcuts Cheat Sheet...",      "Help",      [this] { ProsodyShortcutsOverlay::showShortcutsDialog (this); } },
        { "Toggle Global Time Signature Track",     "View",      [this] { menuItemSelected (kViewToggleSigTrack, 4); } },
        { "Audio / MIDI Device Settings...",        "Settings",  [this] { if (pluginHostView) pluginHostView->openAudioSettings(); } },
        { "Audio Rig: Home Focusrite Clarett 8PreX","Hardware",  [this] { menuItemSelected (kFileRigHomeClarett, 0); } },
        { "Audio Rig: Church Behringer 8-Ch",       "Hardware",  [this] { menuItemSelected (kFileRigChurchBehringer, 0); } },
        { "Audio Inputs: 8x Mono Preamps (Ch 1-8)", "Hardware",  [this] { menuItemSelected (kFileInputsMono, 0); } },
        { "New Church 8-Ch Live Capture Template",  "Template",  [this] { createProjectFromTemplate (StudioWelcomeOverlay::TemplateId::ChurchMultitrack8Ch); } },
        { "Click / Metronome Settings...",          "Transport", [this] { TabLogicClick::openSettingsDialog (*edit, [this] { menuItemsChanged(); }); } },
        { "MIDI Panic (All Notes Off)",             "MIDI",      [this] { sendMidiPanic(); } },
    };

    class PalettePanel : public juce::Component, private juce::ListBoxModel
    {
    public:
        std::vector<CmdItem> allCmds;
        std::vector<int> filtered;
        juce::TextEditor searchBox;
        juce::ListBox listBox;

        PalettePanel (std::vector<CmdItem> c) : allCmds (std::move (c))
        {
            searchBox.setTextToShowWhenEmpty ("Type a command (e.g. Freeze, Stack, Ozone, Reference, Stage, Mixer)...",
                                              TabLogicTheme::kMutedCream.withAlpha (0.55f));
            searchBox.setFont (TabLogicTheme::uiFont (13.0f, false));
            searchBox.onTextChange = [this] { refilter(); };
            searchBox.onReturnKey  = [this] { runSelected(); };
            searchBox.onEscapeKey  = [this] { closeSelf(); };
            addAndMakeVisible (searchBox);

            listBox.setModel (this);
            listBox.setRowHeight (30);
            listBox.setColour (juce::ListBox::backgroundColourId, TabLogicTheme::kPanelDark);
            addAndMakeVisible (listBox);

            refilter();
            setSize (520, 360);
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<PalettePanel> (this)]
            {
                if (safe != nullptr) safe->searchBox.grabKeyboardFocus();
            });
        }

        void refilter()
        {
            filtered.clear();
            const auto q = searchBox.getText().trim().toLowerCase();
            for (int i = 0; i < static_cast<int> (allCmds.size()); ++i)
                if (q.isEmpty() || allCmds[static_cast<size_t> (i)].name.toLowerCase().contains (q)
                    || allCmds[static_cast<size_t> (i)].group.toLowerCase().contains (q))
                    filtered.push_back (i);
            listBox.updateContent();
            if (! filtered.empty()) listBox.selectRow (0);
        }

        void runSelected()
        {
            const int r = listBox.getSelectedRow();
            if (r >= 0 && r < static_cast<int> (filtered.size()))
            {
                auto fn = allCmds[static_cast<size_t> (filtered[static_cast<size_t> (r)])].run;
                closeSelf();
                if (fn)
                    juce::MessageManager::callAsync (std::move (fn));
            }
        }

        void closeSelf()
        {
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            {
                dw->exitModalState (0);
                dw->setVisible (false);
            }
        }

        int getNumRows() override { return static_cast<int> (filtered.size()); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (row < 0 || row >= static_cast<int> (filtered.size())) return;
            const auto& item = allCmds[static_cast<size_t> (filtered[static_cast<size_t> (row)])];
            g.fillAll (selected ? TabLogicTheme::kHeaderBg.brighter (0.14f) : TabLogicTheme::kPanelDark);
            if (selected)
            {
                g.setColour (TabLogicTheme::kAmberTape);
                g.fillRect (0, 2, 3, h - 4);
            }
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
            g.setFont (TabLogicTheme::lcdFont (9.5f));
            g.drawText (item.group.toUpperCase(), w - 84, 0, 74, h, juce::Justification::centredRight);
            g.setColour (selected ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (12.0f, selected));
            g.drawText (item.name, 12, 0, w - 100, h, juce::Justification::centredLeft, true);
        }
        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            listBox.selectRow (row);
            runSelected();
        }
        void resized() override
        {
            auto b = getLocalBounds().reduced (10);
            searchBox.setBounds (b.removeFromTop (34));
            b.removeFromTop (8);
            listBox.setBounds (b);
        }
    };

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned (new PalettePanel (std::move (cmds)));
    opts.dialogTitle = "Prosody Studio - Quick Command Palette (Cmd+Shift+P)";
    opts.dialogBackgroundColour = TabLogicTheme::kForestBg;
    opts.componentToCentreAround = this;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.launchAsync();
}

void MainComponent::openQuickTrackJump()
{
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (tracks.isEmpty()) return;

    juce::PopupMenu m;
    m.addSectionHeader ("QUICK TRACK JUMP  (Cmd+J)");
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* tr = tracks[i];
        const juce::String tags = (tr->isMuted (false) ? " [M]" : "") + juce::String (tr->isSolo (false) ? " [S]" : "");
        m.addItem (i + 1, juce::String (i + 1) + "  " + tr->getName() + tags, true, i == selectedTrackIdx);
    }
    juce::Component::SafePointer<MainComponent> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safeThis] (int id)
    {
        if (safeThis == nullptr || id <= 0) return;
        safeThis->selectTrack (id - 1);
        if (safeThis->timelineView) safeThis->timelineView->repaint();
    });
}

void MainComponent::saveAsStudioTemplate()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/TabLogicDAW/Templates");
    dir.createDirectory();
    auto* aw = new juce::AlertWindow ("Save as Studio Template",
                                      "Name your reusable Prosody Studio Template (saved to ~/Library/TabLogicDAW/Templates):",
                                      juce::MessageBoxIconType::QuestionIcon);
    aw->addTextEditor ("name", currentSongName.isNotEmpty() ? currentSongName : "My Studio Template", "Template Name:");
    aw->addButton ("Save Template", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safeThis (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, aw, dir] (int res)
    {
        if (safeThis == nullptr || res != 1 || safeThis->edit == nullptr) return;
        const auto nm = juce::File::createLegalFileName (aw->getTextEditorContents ("name").trim());
        if (nm.isEmpty()) return;
        const auto outFile = dir.getChildFile (nm + ".tracktionedit");
        if (auto xml = safeThis->edit->state.createXml())
        {
            if (xml->writeTo (outFile))
                safeThis->syncStatusLabel.setText ("Saved Studio Template: " + outFile.getFileName(), juce::dontSendNotification);
        }
    }), true);
}

void MainComponent::timerCallback()
{
    // Rolling 3-minute silent Auto-Save Backup (only when idle so playback/recording stays 100% glitch-free!)
    if (edit != nullptr && ! edit->getTransport().isPlaying() && ! edit->getTransport().isRecording())
    {
        if (++autoBackupTickCounter >= 3600)
        {
            autoBackupTickCounter = 0;
            ProsodyAutoBackup::saveRollingBackup (*edit, currentSongName, 10);
        }
    }

    // Drain Novation Launch Control XL hardware fader/knob CC events straight onto Track 1-8 faders, pan & sends!
    {
        std::vector<HwMixerCcEvent> ccBatch;
        {
            const juce::SpinLock::ScopedLockType sl (hwMixerCcLock);
            if (! hwMixerCcPending.empty())
                ccBatch.swap (hwMixerCcPending);
        }
        if (! ccBatch.empty() && edit != nullptr)
        {
            auto tracks = TrackSendsState::getMusicalTracks (*edit);
            bool touchedMix = false;
            for (const auto& ev : ccBatch)
            {
                if (ev.trackIdx < 0 || ev.trackIdx >= tracks.size()) continue;
                auto* tr = tracks[ev.trackIdx];
                if (tr == nullptr) continue;

                if (ev.kind == 0) // Volume Fader (0 = -60dB, ~100 = 0.0 dB unity detent, 127 = +6 dB)
                {
                    float db = -60.0f;
                    if (ev.value <= 0) db = -60.0f;
                    else if (ev.value >= 99 && ev.value <= 101) db = 0.0f;
                    else if (ev.value < 100)
                        db = -60.0f * (1.0f - std::pow (static_cast<float> (ev.value) / 100.0f, 0.58f));
                    else
                        db = 6.0f * (static_cast<float> (ev.value - 100) / 27.0f);

                    if (auto* vp = tr->getVolumePlugin())
                    {
                        vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, db));
                        touchedMix = true;
                    }
                }
                else if (ev.kind == 1) // Pan Knob (-1..+1, center snap at 62..65)
                {
                    const float pan = (ev.value >= 62 && ev.value <= 65)
                                          ? 0.0f
                                          : juce::jlimit (-1.0f, 1.0f, (static_cast<float> (ev.value) / 127.0f) * 2.0f - 1.0f);
                    if (auto* vp = tr->getVolumePlugin())
                    {
                        vp->setPan (pan);
                        touchedMix = true;
                    }
                }
                else if (ev.kind == 2 || ev.kind == 3) // Bus 1 / Bus 2 Send
                {
                    const int busSlot = (ev.kind == 2) ? 0 : 1;
                    const double sDb = (ev.value <= 1) ? -60.0 : (-48.0 + (static_cast<double> (ev.value) / 127.0) * 48.0);
                    auto st = TrackSendsState::loadFromTrack (*tr);
                    st.slots[static_cast<size_t> (busSlot)].busIndex = busSlot;
                    st.slots[static_cast<size_t> (busSlot)].enabled  = (ev.value > 1);
                    st.slots[static_cast<size_t> (busSlot)].gainDb   = sDb;
                    TrackSendsState::saveToTrack (*tr, st);
                    touchedMix = true;
                }
            }
            if (touchedMix)
            {
                if (inspectorView) inspectorView->refreshFromEdit();
                if (timelineView) timelineView->repaint();
                if (mixerView && activeBottomPane == BottomPane::Mixer) mixerView->repaint();
            }
        }
    }

    // Drain always-on background hardware MIDI notes into recentLiveNotes & live MIDI recording preview!
    {
        const juce::SpinLock::ScopedLockType sl (hwCaptureLock);
        if (! hwCapturePending.empty())
        {
            for (const auto& n : hwCapturePending)
            {
                if (n.isNoteOn)
                    recentLiveNotes.push_back (n);
                if (timelineView != nullptr)
                    timelineView->pushLiveMidiEvent (n.note, n.isNoteOn, n.velocity);
            }
            hwCapturePending.clear();
            while (recentLiveNotes.size() > 256)
                recentLiveNotes.erase (recentLiveNotes.begin());
        }
    }
    const double nowSec = juce::Time::getMillisecondCounterHiRes() * 0.001;
    while (! recentLiveNotes.empty() && (nowSec - recentLiveNotes.front().timeSec) > 60.0)
        recentLiveNotes.erase (recentLiveNotes.begin());

    if (timelineView != nullptr)
        timelineView->pushLiveRecordPeak (liveAudioInputPeak.exchange (0.0f, std::memory_order_relaxed));

    if (boundMasterMeasurer != nullptr)
    {
        const float rawL = masterMeterClient.getAndClearAudioLevel (0).dB;
        const float rawR = masterMeterClient.getAndClearAudioLevel (1).dB;
        masterMeterDbL = juce::jlimit (-60.0f, 6.0f, juce::jmax (rawL, masterMeterDbL - 2.6f));
        masterMeterDbR = juce::jlimit (-60.0f, 6.0f, juce::jmax (rawR, masterMeterDbR - 2.6f));
    }

    // Live Mix Watchdog (Church PA Mono-Safety & True-Peak Clip Guardrail)
    if (masteringSuiteView != nullptr)
    {
        if (auto* an = masteringSuiteView->getOrCreateAnalyzer())
        {
            const float tpDb = an->analyzer.getTruePeakDb();
            const float corr = an->analyzer.getCorrelation();
            const float curPk = juce::jmax (masterMeterDbL, masterMeterDbR);
            if (tpDb > -0.3f)
            {
                mixWatchdogBtn.setButtonText ("CLIP " + juce::String (tpDb, 1) + "dB");
                mixWatchdogBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.15f));
                mixWatchdogBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
            }
            else if (curPk > -38.0f && corr < 0.0f)
            {
                mixWatchdogBtn.setButtonText ("MONO PHASE!");
                mixWatchdogBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.28f));
                mixWatchdogBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
            }
            else
            {
                mixWatchdogBtn.setButtonText ("MIX OK");
                mixWatchdogBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
                mixWatchdogBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kPlayBtnTop);
            }
        }
    }

    if (! lcdBounds.isEmpty())
        repaint (lcdBounds.withRight (juce::jmin (getWidth(), lcdBounds.getRight() + 80)));
    updateToolbarStates();

    const int snapStride = studioRemoteServer.hasRecentClient() ? 3 : 20;
    if (++remoteSnapTickCounter >= snapStride)
    {
        remoteSnapTickCounter = 0;
        if (! studioRemoteServer.isRunning())
            studioRemoteServer.startServer (8766);
        publishStudioRemoteSnapshot();
    }
}

void MainComponent::routeMidiInputsToSelectedTrack()
{
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (tracks.isEmpty())
        return;

    auto* targetTrack = tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
    edit->getTransport().ensureContextAllocated();

    if (auto* ctx = edit->getCurrentPlaybackContext())
    {
        for (auto* inInst : ctx->getAllInputs())
        {
            auto& dev = inInst->getInputDevice();
            if (dev.isMidi())
            {
                const bool useThis = (selectedMidiInputName == "All MIDI Ins" || dev.getName() == selectedMidiInputName);
                dev.setEnabled (useThis);
                dev.setMonitorMode (useThis ? te::InputDevice::MonitorMode::on : te::InputDevice::MonitorMode::off);
                if (useThis)
                    (void) inInst->setTarget (targetTrack->itemID, true, nullptr);
            }
        }
    }
}

void MainComponent::releaseAllMusicalTypingNotes()
{
    if (heldTypingNotes.empty())
        return;

    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (! tracks.isEmpty())
    {
        auto* track = tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
        for (int note : heldTypingNotes)
            track->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, note), typingMidiSourceId);
    }
    heldTypingNotes.clear();
    syncMusicalTypingWindow();
}

void MainComponent::syncMusicalTypingWindow()
{
    if (musicalTypingWindow == nullptr)
        return;

    juce::String trackName = "Track 1";
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (! tracks.isEmpty())
        trackName = tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)]->getName();

    musicalTypingWindow->getTypingContent().setState (musicalTypingOctave, musicalTypingVelocity,
                                                      trackName, heldTypingNotes);
}

void MainComponent::toggleMusicalTyping()
{
    if (musicalTypingEnabled)
        releaseAllMusicalTypingNotes();
    musicalTypingEnabled = ! musicalTypingEnabled;

    if (musicalTypingEnabled)
    {
        if (musicalTypingWindow == nullptr)
        {
            musicalTypingWindow = std::make_unique<MusicalTypingWindow> (
                lookAndFeel,
                [this]
                {
                    if (musicalTypingEnabled)
                        toggleMusicalTyping();
                });

            auto& tc = musicalTypingWindow->getTypingContent();
            tc.onNoteOn = [this] (int midiNote, int velocity)
            {
                auto tracks = TrackSendsState::getMusicalTracks (*edit);
                if (! tracks.isEmpty())
                {
                    tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)]
                        ->injectLiveMidiMessage (juce::MidiMessage::noteOn (1, midiNote, static_cast<juce::uint8> (velocity)),
                                                 typingMidiSourceId);
                    recentLiveNotes.push_back ({ midiNote, velocity, juce::Time::getMillisecondCounterHiRes() * 0.001, true });
                    if (recentLiveNotes.size() > 256)
                        recentLiveNotes.erase (recentLiveNotes.begin());
                    if (timelineView != nullptr)
                        timelineView->pushLiveMidiEvent (midiNote, true, velocity);
                }
            };
            tc.onNoteOff = [this] (int midiNote)
            {
                auto tracks = TrackSendsState::getMusicalTracks (*edit);
                if (! tracks.isEmpty())
                    tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)]
                        ->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, midiNote), typingMidiSourceId);
                if (timelineView != nullptr)
                    timelineView->pushLiveMidiEvent (midiNote, false, 0);
            };
            tc.onSendCC = [this] (int ccNumber, int value)
            {
                auto tracks = TrackSendsState::getMusicalTracks (*edit);
                if (! tracks.isEmpty())
                    tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)]
                        ->injectLiveMidiMessage (juce::MidiMessage::controllerEvent (1, ccNumber, juce::jlimit (0, 127, value)),
                                                 typingMidiSourceId);
            };
            tc.onPitchWheel = [this] (int wheelVal)
            {
                auto tracks = TrackSendsState::getMusicalTracks (*edit);
                if (! tracks.isEmpty())
                    tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)]
                        ->injectLiveMidiMessage (juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, wheelVal)),
                                                 typingMidiSourceId);
            };
            tc.onOctaveChanged = [this] (int newOct)
            {
                releaseAllMusicalTypingNotes();
                musicalTypingOctave = juce::jlimit (1, 6, newOct);
                syncStatusLabel.setText ("Musical Typing ON (Octave C" + juce::String (musicalTypingOctave)
                                         + ", Vel " + juce::String (musicalTypingVelocity) + ")", juce::dontSendNotification);
                syncMusicalTypingWindow();
                repaint (lcdBounds);
            };
            tc.onVelocityChanged = [this] (int newVel)
            {
                musicalTypingVelocity = juce::jlimit (16, 127, newVel);
                syncStatusLabel.setText ("Musical Typing ON (Octave C" + juce::String (musicalTypingOctave)
                                         + ", Vel " + juce::String (musicalTypingVelocity) + ")", juce::dontSendNotification);
                syncMusicalTypingWindow();
            };
            tc.onForwardKeyPress = [this] (const juce::KeyPress& k) { return keyPressed (k); };
            tc.onForwardKeyState = [this] (bool down)               { return keyStateChanged (down); };
        }

        // Position near bottom-center of main window so it floats cleanly like Logic Pro's Cmd+K window
        if (isShowing())
        {
            const auto mainScreen = getScreenBounds();
            const int wx = mainScreen.getCentreX() - musicalTypingWindow->getWidth() / 2;
            const int wy = juce::jmax (mainScreen.getY() + 80, mainScreen.getBottom() - musicalTypingWindow->getHeight() - 48);
            musicalTypingWindow->setTopLeftPosition (wx, wy);
        }

        syncMusicalTypingWindow();
        musicalTypingWindow->setVisible (true);
        if (isShowing())
        {
            musicalTypingWindow->toFront (true);
            musicalTypingWindow->getTypingContent().grabKeyboardFocus();
        }

        syncStatusLabel.setText ("Musical Typing ON (Octave C" + juce::String (musicalTypingOctave)
                                 + ", Vel " + juce::String (musicalTypingVelocity)
                                 + "): A-P plays loaded VST3/AU, Z/X octave, C/V velocity, Tab sustain, Cmd+K to close.",
                                 juce::dontSendNotification);
    }
    else
    {
        if (musicalTypingWindow != nullptr)
            musicalTypingWindow->setVisible (false);
        syncStatusLabel.setText ("Musical Typing OFF  |  iCloud sync: " + syncRootDir.getFullPathName(),
                                 juce::dontSendNotification);
    }
    menuItemsChanged();
    repaint();
}

void MainComponent::selectTrack (int trackIdx)
{
    releaseAllMusicalTypingNotes();
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (tracks.isEmpty())
        return;

    selectedTrackIdx = juce::jlimit (0, tracks.size() - 1, trackIdx);
    inspectorView->setSelectedTrackIndex (selectedTrackIdx);
    timelineView->setSelectedTrackIndex (selectedTrackIdx);
    pianoRollView->setTrackIndex (selectedTrackIdx);
    if (audioEditorView) audioEditorView->setTrackIndex (selectedTrackIdx);
    smartControlsView->setTrackIndex (selectedTrackIdx);
    mixerView->setSelectedTrackIndex (selectedTrackIdx);
    midiControlView->setTrackIndex (selectedTrackIdx);
    if (aiAssistantView) aiAssistantView->setSelectedTrackIndex (selectedTrackIdx);
    pluginHostView->setSelectedTrackIndex (selectedTrackIdx);

    routeMidiInputsToSelectedTrack();
    syncMusicalTypingWindow();

    if (activeBottomPane == BottomPane::PianoRoll || activeBottomPane == BottomPane::AudioEditor)
    {
        const bool isAud = TabLogicPluginSlots::isAudioTrack (*tracks[selectedTrackIdx]);
        setBottomPane (isAud ? BottomPane::AudioEditor : BottomPane::PianoRoll);
    }
    else if (activeBottomPane != BottomPane::None)
        setBottomPane (activeBottomPane);
}

void MainComponent::addNewTrack()
{
    NewTrackSpec spec;
    spec.kind = NewTrackSpec::Kind::SoftwareInstrument;
    spec.count = 1;
    const int firstNew = TabLogicTrackFactory::createTracks (*edit, spec);
    mixerView->rebuildStrips();
    selectTrack (firstNew);
    timelineView->repaint();
    syncStatusLabel.setText ("Added Track " + juce::String (firstNew + 1) + ".", juce::dontSendNotification);
}

void MainComponent::showNewTrackDialog()
{
    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto* sheet = new NewTrackSheet (*edit, [safeThis] (const NewTrackSpec& spec)
    {
        if (safeThis == nullptr) return;
        const int firstNew = TabLogicTrackFactory::createTracks (*safeThis->edit, spec);
        safeThis->mixerView->rebuildStrips();
        safeThis->selectTrack (firstNew);
        safeThis->timelineView->repaint();
        safeThis->inspectorView->refreshFromEdit();
        const juce::String kindTxt = (spec.kind == NewTrackSpec::Kind::SoftwareInstrument) ? "Software Instrument" : "Audio";
        safeThis->syncStatusLabel.setText ("Created " + juce::String (spec.count) + " " + kindTxt
                                           + (spec.count == 1 ? " track" : " tracks")
                                           + (spec.autoLoadProQ4 ? " (with Pro-Q 4)." : "."),
                                           juce::dontSendNotification);
    });

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned (sheet);
    opts.dialogTitle = "New Tracks - Prosody Studio";
    opts.dialogBackgroundColour = TabLogicTheme::kPanelBg;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.launchAsync();
}

void MainComponent::toggleInspector()
{
    showInspector = ! showInspector;
    inspectorView->setVisible (showInspector);
    updateToolbarStates();
    menuItemsChanged();
    resized();
}

void MainComponent::setBottomPane (BottomPane pane)
{
    activeBottomPane = pane;

    pianoRollView->setVisible (pane == BottomPane::PianoRoll);
    if (audioEditorView) audioEditorView->setVisible (pane == BottomPane::AudioEditor);
    smartControlsView->setVisible (pane == BottomPane::SmartControls);
    mixerView->setVisible (pane == BottomPane::Mixer);
    midiControlView->setVisible (pane == BottomPane::Play);
    pluginHostView->setVisible (pane == BottomPane::Plugins);
    if (masteringSuiteView) masteringSuiteView->setVisible (pane == BottomPane::Mastering);
    if (aiAssistantView) aiAssistantView->setVisible (pane == BottomPane::AiStudio);

    const bool hasDock = (pane != BottomPane::None);
    dockSplitter.setVisible (hasDock);
    dockTitleLabel.setVisible (hasDock);
    dockHideBtn.setVisible (hasDock);

    if (pane == BottomPane::AudioEditor && audioEditorView) audioEditorView->refreshFromTrack();
    if (pane == BottomPane::SmartControls) smartControlsView->refreshTargets();
    if (pane == BottomPane::Mixer)         mixerView->rebuildStrips();
    if (pane == BottomPane::Play)          midiControlView->refreshFromTrack();
    if (pane == BottomPane::AiStudio && aiAssistantView) aiAssistantView->refreshState();

    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    const juce::String trackName = (selectedTrackIdx >= 0 && selectedTrackIdx < tracks.size())
                                       ? ("T" + juce::String (selectedTrackIdx + 1) + ": " + tracks[selectedTrackIdx]->getName())
                                       : "Track 1";

    switch (pane)
    {
        case BottomPane::PianoRoll:     dockTitleLabel.setText ("MIDI EDITOR  //  " + trackName, juce::dontSendNotification); break;
        case BottomPane::AudioEditor:   dockTitleLabel.setText ("AUDIO TRACK EDITOR (AUDIO / FLEX TIME / FLEX PITCH / MELODYNE)  //  " + trackName, juce::dontSendNotification); break;
        case BottomPane::SmartControls: dockTitleLabel.setText ("SMART CONTROLS  //  " + trackName + "  (Press B to toggle)", juce::dontSendNotification); break;
        case BottomPane::Mixer:         dockTitleLabel.setText ("MIXER CONSOLE  //  " + juce::String (tracks.size()) + " Channels + Aux + Stereo Out", juce::dontSendNotification); break;
        case BottomPane::Play:          dockTitleLabel.setText ("MIDI CONTROLLER, PEDALS & VST LEARN  //  " + trackName, juce::dontSendNotification); break;
        case BottomPane::Plugins:       dockTitleLabel.setText ("PLUGINS (AU / VST3)  //  Target: " + trackName, juce::dontSendNotification); break;
        case BottomPane::Mastering:     dockTitleLabel.setText ("MASTERING ASSISTANT  //  Genre Presets + Distribution Targets + LUFS + 31-Band RTA", juce::dontSendNotification); break;
        case BottomPane::AiStudio:      dockTitleLabel.setText ("AI STUDIO  //  Auto Mix  |  Auto Master  |  Jarvis Hands-Free Agent", juce::dontSendNotification); break;
        case BottomPane::None:          break;
    }

    updateToolbarStates();
    menuItemsChanged();
    resized();
    repaint();
}

void MainComponent::toggleBottomPane (BottomPane pane)
{
    setBottomPane (activeBottomPane == pane ? BottomPane::None : pane);
}

void MainComponent::toggleSmartEditor()
{
    if (activeBottomPane == BottomPane::PianoRoll || activeBottomPane == BottomPane::AudioEditor)
    {
        setBottomPane (BottomPane::None);
        return;
    }
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    const bool isAud = (selectedTrackIdx >= 0 && selectedTrackIdx < tracks.size()
                        && TabLogicPluginSlots::isAudioTrack (*tracks[selectedTrackIdx]));
    setBottomPane (isAud ? BottomPane::AudioEditor : BottomPane::PianoRoll);
}

void MainComponent::toggleCycle()
{
    auto& t = edit->getTransport();
    t.looping = ! t.looping;
    updateToolbarStates();
    menuItemsChanged();
    timelineView->repaint();
}

void MainComponent::toggleClick()
{
    edit->clickTrackEnabled = false;
    if (auto* metro = TabLogicClick::getOrCreateMetronome (*edit))
    {
        const bool nextOn = ! metro->isClickEnabled();
        metro->setClickEnabled (nextOn);
        const auto s = metro->getSettings();
        syncStatusLabel.setText (nextOn
            ? ("Click ON (" + juce::String (TabLogicClickSettings::rateName (s.rate)) + " | " + TabLogicClickSettings::toneName (s.tone) + ")")
            : "Click OFF", juce::dontSendNotification);
    }
    updateToolbarStates();
    menuItemsChanged();
}

bool MainComponent::isCountInEnabled() const
{
    return edit != nullptr && edit->getCountInMode() != te::Edit::CountIn::none;
}

void MainComponent::setCountInMode (te::Edit::CountIn mode)
{
    edit->setCountInMode (mode);
    if (mode != te::Edit::CountIn::none)
        preferredCountIn = mode;

    juce::String label = "OFF";
    if (mode == te::Edit::CountIn::oneBeat) label = "1 Beat ON";
    else if (mode == te::Edit::CountIn::twoBeat) label = "2 Beats ON";
    else if (mode == te::Edit::CountIn::oneBar)  label = "1 Bar ON";
    else if (mode == te::Edit::CountIn::twoBar)  label = "2 Bars ON";

    syncStatusLabel.setText ("Recording Count-In: " + label, juce::dontSendNotification);
    updateToolbarStates();
    menuItemsChanged();
}

void MainComponent::toggleCountIn()
{
    if (isCountInEnabled())
        setCountInMode (te::Edit::CountIn::none);
    else
        setCountInMode (preferredCountIn != te::Edit::CountIn::none ? preferredCountIn : te::Edit::CountIn::oneBar);
}

void MainComponent::toggleLowLatencyMode()
{
    lowLatencyMode = ! lowLatencyMode;
    if (lowLatencyMode)
    {
        llmBypassedPlugins.clear();
        auto checkList = [this] (te::PluginList& list)
        {
            for (auto* p : list)
            {
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                {
                    if (ext->isEnabled() && ext->getLatencySeconds() > 0.015)
                    {
                        ext->setEnabled (false);
                        llmBypassedPlugins.push_back (ext);
                    }
                }
            }
        };
        for (auto* t : te::getAudioTracks (*edit))
            checkList (t->pluginList);
        checkList (edit->getMasterPluginList());

        syncStatusLabel.setText ("Low-Latency Monitoring ON (bypassed "
                                 + juce::String (static_cast<int> (llmBypassedPlugins.size()))
                                 + " high-latency plugin(s) >15ms)", juce::dontSendNotification);
    }
    else
    {
        for (auto& ext : llmBypassedPlugins)
            if (ext != nullptr)
                ext->setEnabled (true);
        llmBypassedPlugins.clear();
        syncStatusLabel.setText ("Low-Latency Monitoring OFF (all plugins restored)",
                                 juce::dontSendNotification);
    }
    inspectorView->refreshFromEdit();
    if (activeBottomPane == BottomPane::Mixer)
        mixerView->rebuildStrips();
    menuItemsChanged();
}

double MainComponent::getBpm() const
{
    const auto pos = edit->getTransport().getPosition();
    return juce::jmax (20.0, edit->tempoSequence.getBpmAt (pos));
}

void MainComponent::setBpm (double newBpm)
{
    const auto pos = edit->getTransport().getPosition();
    auto& tempo = edit->tempoSequence.getTempoAt (pos);
    tempo.setBpm (juce::jlimit (40.0, 240.0, newBpm));
    repaint (lcdBounds);
    timelineView->repaint();
    pianoRollView->repaint();
}

void MainComponent::adjustBpm (double delta)
{
    setBpm (getBpm() + delta);
}

void MainComponent::sendMidiPanic()
{
    releaseAllMusicalTypingNotes();
    for (auto* t : te::getAudioTracks (*edit))
    {
        t->injectLiveMidiMessage (juce::MidiMessage::allNotesOff (1), typingMidiSourceId);
        t->injectLiveMidiMessage (juce::MidiMessage::allSoundOff (1), typingMidiSourceId);
        for (auto* p : t->pluginList)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                ext->midiPanic();
    }
    syncStatusLabel.setText ("MIDI Panic: All Notes Off sent to all tracks & plugins.", juce::dontSendNotification);
}

bool MainComponent::captureRecentMidiNotes()
{
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (tracks.isEmpty() || recentLiveNotes.empty())
    {
        syncStatusLabel.setText ("Capture Recording: play some notes first (Cmd+K Musical Typing), then press Shift+R.", juce::dontSendNotification);
        return false;
    }

    auto* track = tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
    const double bpm = getBpm();
    const double baseTime = recentLiveNotes.front().timeSec;
    const double startSec = edit->getTransport().getPosition().inSeconds();
    double maxRelSec = 1.0;
    for (const auto& n : recentLiveNotes)
        maxRelSec = juce::jmax (maxRelSec, (n.timeSec - baseTime) + 0.5);

    const double lenBars = std::ceil ((maxRelSec * (bpm / 60.0)) / 4.0);
    te::TimeRange r (te::TimePosition::fromSeconds (startSec),
                     te::TimePosition::fromSeconds (startSec + juce::jmax (1.0, lenBars) * 4.0 * (60.0 / bpm)));
    auto mc = track->insertMIDIClip ("Captured MIDI", r, nullptr);
    if (mc == nullptr) return false;

    for (const auto& n : recentLiveNotes)
    {
        const double beat = juce::jmax (0.0, (n.timeSec - baseTime) * (bpm / 60.0));
        mc->getSequence().addNote (n.note, te::BeatPosition::fromBeats (beat),
                                   te::BeatDuration::fromBeats (0.5), n.velocity, 0, nullptr);
    }

    const int count = static_cast<int> (recentLiveNotes.size());
    recentLiveNotes.clear();
    timelineView->repaint();
    pianoRollView->repaint();
    syncStatusLabel.setText ("Captured " + juce::String (count) + " live MIDI notes onto " + track->getName() + "!",
                             juce::dontSendNotification);
    return true;
}

void MainComponent::updateToolbarStates()
{
    inspToggleBtn.setToggleState  (showInspector, juce::dontSendNotification);
    editToggleBtn.setToggleState  (activeBottomPane == BottomPane::PianoRoll || activeBottomPane == BottomPane::AudioEditor, juce::dontSendNotification);
    smartToggleBtn.setToggleState (activeBottomPane == BottomPane::SmartControls, juce::dontSendNotification);
    mixToggleBtn.setToggleState   (activeBottomPane == BottomPane::Mixer, juce::dontSendNotification);
    playToggleBtn.setToggleState  (activeBottomPane == BottomPane::Play, juce::dontSendNotification);
    aiToggleBtn.setToggleState    (activeBottomPane == BottomPane::AiStudio, juce::dontSendNotification);

    auto& transport = edit->getTransport();
    playBtn.isPlayingState = transport.isPlaying();
    playBtn.setToggleState  (transport.isPlaying(), juce::dontSendNotification);
    playBtn.repaint();
    recBtn.setToggleState         (transport.isRecording(), juce::dontSendNotification);
    captureMidiBtn.setToggleState (! recentLiveNotes.empty(), juce::dontSendNotification);
    cycleBtn.setToggleState       (transport.looping.get(), juce::dontSendNotification);
    countInBtn.setToggleState (isCountInEnabled(), juce::dontSendNotification);
    auto* metro = edit != nullptr ? edit->getMasterPluginList().findFirstPluginOfType<TabLogicMetronomePlugin>() : nullptr;
    clickBtn.setToggleState   (metro != nullptr && metro->isClickEnabled(), juce::dontSendNotification);
    lowLatencyBtn.setColour (juce::TextButton::buttonColourId,
                             lowLatencyMode ? juce::Colour (0xffc96d28) : TabLogicTheme::kPanelDark);
    lowLatencyBtn.setColour (juce::TextButton::textColourOffId,
                             lowLatencyMode ? juce::Colours::white : TabLogicTheme::kMutedCream);

    auto styleMode = [] (juce::TextButton& b, bool active)
    {
        b.setColour (juce::TextButton::buttonColourId, active ? TabLogicTheme::kAmberTape.darker (0.28f) : TabLogicTheme::kPanelDark);
        b.setColour (juce::TextButton::textColourOffId, active ? TabLogicTheme::kLcdText : TabLogicTheme::kMutedCream);
    };
    styleMode (focusWriteBtn,  activeFocusMode == 0);
    styleMode (focusMixBtn,    activeFocusMode == 1);
    styleMode (focusMasterBtn, activeFocusMode == 2);

    const bool refOn = refAbActive.load();
    refAbBtn.setButtonText (refOn ? "REF ON" : "Ref A/B");
    refAbBtn.setColour (juce::TextButton::buttonColourId,
                        refOn ? juce::Colour (0xff275d73)
                              : (refAudioBuffer.getNumSamples() > 0 ? TabLogicTheme::kForestAccent.darker (0.25f) : TabLogicTheme::kPanelDark));
    refAbBtn.setColour (juce::TextButton::textColourOffId, refOn ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
}

void MainComponent::onRewindToStart()
{
    edit->getTransport().setPosition (te::TimePosition::fromSeconds (0.0));
    repaint (lcdBounds);
    timelineView->repaint();
}

void MainComponent::onPlayToggle()
{
    auto& transport = edit->getTransport();
    const bool wasRec = transport.isRecording();
    if (transport.isPlaying() || wasRec)
    {
        transport.stop (false, false);
        if (wasRec)
        {
            if (returnToLocateAfterRec)
                transport.setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, lastRecordStartSec)));
            finishRecordingAndApplyOverlapMode();
        }
    }
    else
    {
        const double startSec = transport.getPosition().inSeconds();
        transport.play (false);
        ProsodyProStudio::chaseMidiNotesAtPosition (*edit, startSec);
    }
    updateToolbarStates();
}

void MainComponent::finishRecordingAndApplyOverlapMode()
{
    if (edit == nullptr) return;
    auto applyNow = [safeThis = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safeThis == nullptr || safeThis->edit == nullptr) return;
        const auto mode = TabLogicAudioRecording::getAudioOverlapMode (*safeThis->edit);
        int packedFolders = 0, layeredTracks = 0;

        for (auto* tr : TrackSendsState::getMusicalTracks (*safeThis->edit))
        {
            if (! TabLogicAudioRecording::isAudioTrack (*tr))
                continue;
            if (mode == TabLogicAudioRecording::AudioOverlapMode::CreateTakeFolder)
            {
                // Pack overlapping passes into a Take Folder (and auto-expand Cycle Take Folders!)
                if (TabLogicAudioRecording::packOverlappingClipsIntoTakes (*tr) != nullptr)
                    ++packedFolders;
                for (auto* c : tr->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        if (wc->hasAnyTakes() && wc->getNumTakes (false) > 1)
                            TabLogicAudioRecording::setTakeFolderExpanded (*wc, true);
            }
            else if (mode == TabLogicAudioRecording::AudioOverlapMode::LayerToParallelTracks)
            {
                layeredTracks += TabLogicAudioRecording::layerOverlappingClipsToNewTracks (*safeThis->edit, *tr);
            }
        }

        if (safeThis->inspectorView) safeThis->inspectorView->refreshFromEdit();
        if (safeThis->activeBottomPane == BottomPane::Mixer && safeThis->mixerView)
            safeThis->mixerView->rebuildStrips();
        if (safeThis->timelineView) safeThis->timelineView->repaint();

        if (packedFolders > 0)
            safeThis->syncStatusLabel.setText ("Stacked takes into Logic Take Folder - click to select or drag across lanes to Quick-Swipe Comp!", juce::dontSendNotification);
        else if (layeredTracks > 0)
            safeThis->syncStatusLabel.setText ("Layered " + juce::String (layeredTracks) + " new parallel audio track(s) (playing simultaneously)!", juce::dontSendNotification);
    };

    applyNow();
    // Run a brief post-flush pass once Tracktion finalizes newly recorded WAV clips on disk
    juce::Timer::callAfterDelay (110, applyNow);
}

void MainComponent::showRecordModePopupMenu()
{
    const auto ov = TabLogicAudioRecording::getAudioOverlapMode (*edit);
    juce::PopupMenu m;
    m.addSectionHeader ("OVERLAPPING AUDIO RECORDING (LOGIC PRO)");
    m.addItem (1, "Create Take Folder (Quick-Swipe Comp)  [Default]",
               true, ov == TabLogicAudioRecording::AudioOverlapMode::CreateTakeFolder);
    m.addItem (2, "Layer to Parallel Tracks (Doubles / Harmonies)",
               true, ov == TabLogicAudioRecording::AudioOverlapMode::LayerToParallelTracks);
    m.addItem (3, "Replace / Punch-In",
               true, ov == TabLogicAudioRecording::AudioOverlapMode::Replace);
    m.addSeparator();
    m.addSectionHeader ("RECORD PLAYHEAD START");
    m.addItem (4, "Return Playhead to Last Start on Stop  (Record from Same Spot)",
               true, returnToLocateAfterRec);

    juce::Component::SafePointer<MainComponent> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&recBtn), [safeThis] (int id)
    {
        if (safeThis == nullptr || id <= 0) return;
        if (id == 1)      safeThis->menuItemSelected (kTransOverlapTakeFolder, 4);
        else if (id == 2) safeThis->menuItemSelected (kTransOverlapLayerTracks, 4);
        else if (id == 3) safeThis->menuItemSelected (kTransOverlapReplace, 4);
        else if (id == 4) safeThis->menuItemSelected (kTransReturnToLocateAfterRec, 4);
    });
}

void MainComponent::onRecordToggle()
{
    auto& transport = edit->getTransport();
    if (transport.isRecording())
    {
        transport.stop (false, false);
        if (returnToLocateAfterRec)
            transport.setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, lastRecordStartSec)));
        finishRecordingAndApplyOverlapMode();
    }
    else
    {
        // Remember exactly where the playhead was located before recording so Stop returns here cleanly!
        lastRecordStartSec = juce::jmax (0.0, transport.getPosition().inSeconds());
        // Logic Pro–style smart auto-arm: if no track is armed yet, arm the currently selected track!
        auto tracks = TrackSendsState::getMusicalTracks (*edit);
        bool anyArmed = false;
        for (auto* tr : tracks)
            if (TabLogicAudioRecording::isTrackArmed (*edit, *tr)) { anyArmed = true; break; }

        if (! anyArmed && ! tracks.isEmpty())
        {
            auto* sel = tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
            TabLogicAudioRecording::setTrackArmed (*edit, *sel, true);
            inspectorView->refreshFromEdit();
            if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
            timelineView->repaint();
        }
        TabLogicAudioRecording::applyOverlapMergeModeToDevices (*edit, TabLogicAudioRecording::getAudioOverlapMode (*edit));
        transport.record (false);
    }
    updateToolbarStates();
}

void MainComponent::openEqWindow (int trackIdx)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned (new EqPanel (*edit, trackIdx));
    opts.dialogTitle = "Revamp EQ (7-Band)  -  Track " + juce::String (trackIdx + 1);
    opts.dialogBackgroundColour = TabLogicTheme::kForestBg;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.launchAsync();
}

void MainComponent::onSaveAndSync()
{
    ProsodyAudioHardware::recordSessionRigProfile (engine, *edit);
    auto res = SessionSync::saveAndAutoBounce (engine, *edit, syncRootDir, currentSongName, currentMusicalKey, 48000.0);
    if (res.ok && res.packageDir.isDirectory())
    {
        suppressDirtyTracking = true;
        te::EditFileOperations (*edit).saveAs (res.packageDir.getChildFile ("mac_project.tracktionedit"));
        ProsodyAutoBackup::saveRollingBackup (*edit, currentSongName, 10);
        recordRecentSession (res.packageDir);
        suppressDirtyTracking = false;
        markSessionClean();
        menuItemsChanged();
    }
    syncStatusLabel.setText (res.message + "  ->  " + res.packageDir.getFullPathName(),
                             juce::dontSendNotification);
}

void MainComponent::onPullTabletMix()
{
    auto pkgDir = syncRootDir.getChildFile (SessionSync::sanitiseFileName (currentSongName) + ".lukedaw");
    juce::String msg;
    SessionSync::pullTabletMixChanges (*edit, pkgDir, msg);
    syncStatusLabel.setText (msg, juce::dontSendNotification);
    inspectorView->refreshFromEdit();
    smartControlsView->refreshTargets();
    if (activeBottomPane == BottomPane::Mixer)
        mixerView->rebuildStrips();
    timelineView->repaint();
}

void MainComponent::onImportMediaFile()
{
    activeFileChooser = std::make_unique<juce::FileChooser> (
        "Import Audio or MIDI File",
        juce::File::getSpecialLocation (juce::File::userMusicDirectory),
        "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.m4a;*.mid;*.midi");

    juce::Component::SafePointer<MainComponent> safeThis (this);
    activeFileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr) return;
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            const double posSec = safeThis->edit->getTransport().getPosition().inSeconds();
            if (safeThis->timelineView->importMediaFile (f, safeThis->selectedTrackIdx, posSec))
                safeThis->syncStatusLabel.setText ("Imported " + f.getFileName() + " onto Track " + juce::String (safeThis->selectedTrackIdx + 1),
                                                   juce::dontSendNotification);
            else
                safeThis->syncStatusLabel.setText ("Could not import " + f.getFileName(), juce::dontSendNotification);
        });
}

void MainComponent::onImportLogicProject()
{
    auto defaultDir = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Logic");
    if (! defaultDir.isDirectory())
        defaultDir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    activeFileChooser = std::make_unique<juce::FileChooser> (
        "Import Logic Pro Project (.logicx) or Exported Stems Folder",
        defaultDir,
        "*.logicx");

    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto runImportNow = [safeThis] (const juce::File& targetDir, const juce::File& companionLogicx, bool autoAttachFx)
    {
        if (safeThis == nullptr) return;
        juce::String summary;
        if (safeThis->timelineView->importLogicProjectOrFolder (targetDir, &summary, companionLogicx, autoAttachFx))
        {
            if (safeThis->edit != nullptr)
            {
                const auto impName = safeThis->edit->state.getProperty ("logicImportedProjectName", "").toString();
                if (impName.isNotEmpty())
                    safeThis->currentSongName = impName;
                const auto impKey = safeThis->edit->state.getProperty ("logicImportedKey", "").toString();
                if (impKey.isNotEmpty())
                {
                    safeThis->currentMusicalKey = impKey;
                    if (safeThis->audioEditorView != nullptr)
                        safeThis->audioEditorView->setSongKey (impKey);
                }
                safeThis->updateWindowTitle();
            }
            safeThis->inspectorView->refreshFromEdit();
            safeThis->smartControlsView->refreshTargets();
            if (safeThis->pianoRollView != nullptr)
                safeThis->pianoRollView->repaint();
            if (safeThis->audioEditorView != nullptr)
                safeThis->audioEditorView->repaint();
            if (safeThis->activeBottomPane == BottomPane::Mixer)
                safeThis->mixerView->rebuildStrips();
            safeThis->repaint (safeThis->lcdBounds);
            if (safeThis->edit != nullptr
                && ! LogicChannelStripImporter::listExtractedProjectPresets (*safeThis->edit).empty())
            {
                safeThis->onOpenLogicPluginMapper();
            }
        }
        safeThis->syncStatusLabel.setText (summary, juce::dontSendNotification);
    };

    activeFileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories
                                    | juce::FileBrowserComponent::canSelectFiles,
        [safeThis, runImportNow] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr) return;
            const auto dir = fc.getResult();
            if (! dir.exists()) return;

            // If user picked a raw .logicx bundle, show the clear Logic Import Assistant first!
            if (dir.isDirectory() && dir.getFileExtension().equalsIgnoreCase (".logicx"))
            {
                const auto meta = LogicProjectImporter::extractLogicMetaFromBundle (dir);
                const auto blocks = LogicChannelStripImporter::extractEmbeddedAuPresets (dir.getChildFile ("Alternatives/000/ProjectData"));
                juce::StringArray foundPlugNames;
                for (const auto& b : blocks)
                {
                    juce::PluginDescription d;
                    if (LogicChannelStripImporter::findAudioUnitByFourCC (safeThis->engine, b.type4, b.sub4, b.mfr4, d))
                        foundPlugNames.addIfNotAlreadyThere (d.name);
                }

                juce::String body;
                body << "Found in '" << dir.getFileNameWithoutExtension() << "':  "
                     << (meta.bpm > 0.0 ? (juce::String (meta.bpm, 1) + " BPM") : "Tempo")
                     << (meta.songKey.isNotEmpty() ? (" | " + meta.songKey) : "")
                     << " | " << meta.sigNum << "/" << meta.sigDen << "\n";
                if (! foundPlugNames.isEmpty())
                    body << "3rd-Party AU Plugins ready to extract: " << foundPlugNames.joinIntoString (", ") << "\n\n";
                else
                    body << "\n";
                body << "IMPORTANT ABOUT LOGIC .logicx FILES:\n"
                     << "Apple locks MIDI regions, Quick-Swipe Take Comps, and .aif bar positions inside proprietary binary ProjectData.\n\n"
                     << "For 100% exact bar timing, your chosen Take Comps & MIDI:\n"
                     << "  1. In Logic: File -> Export -> All Tracks as Audio Files... (into a folder)\n"
                     << "  2. In Logic: Select MIDI -> File -> Export -> Selection as MIDI File... (same folder)\n"
                     << "  3. Click 'Pick Exported Folder' below (Prosody STILL pulls your 3rd-party AU amp/instrument presets from this .logicx!)";

                auto opts = juce::MessageBoxOptions()
                                .withIconType (juce::MessageBoxIconType::InfoIcon)
                                .withTitle ("Logic Pro Import Assistant")
                                .withMessage (body)
                                .withButton ("1-Click Auto-Migrate Bridge (Open Logic, Learn Tone & Bounce)", 3)
                                .withButton ("Pick Exported Stems + MIDI Folder", 1)
                                .withButton ("Import Raw .logicx (Pack Takes + Auto-Load Amps)", 2)
                                .withAssociatedComponent (safeThis);

                juce::AlertWindow::showAsync (opts, [safeThis, dir, runImportNow] (int choice)
                {
                    if (safeThis == nullptr || choice == 0) return;
                    if (choice == 3)
                    {
                        safeThis->onAutoMigrateLogicProject (dir);
                        return;
                    }
                    if (choice == 2)
                    {
                        runImportNow (dir, dir, true);
                    }
                    else if (choice == 1)
                    {
                        safeThis->activeFileChooser = std::make_unique<juce::FileChooser> (
                            "Choose Exported Logic Stems + MIDI Folder (for " + dir.getFileNameWithoutExtension() + ")",
                            dir.getParentDirectory());
                        safeThis->activeFileChooser->launchAsync (
                            juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                            [safeThis, dir, runImportNow] (const juce::FileChooser& fc2)
                            {
                                if (safeThis == nullptr) return;
                                const auto stemDir = fc2.getResult();
                                if (! stemDir.isDirectory()) return;

                                auto ampOpts = juce::MessageBoxOptions()
                                                   .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                                   .withTitle ("Did You Export Dry or Wet Stems from Logic?")
                                                   .withMessage ("If you exported DRY stems (Bypass Effect Plug-ins = ON), Prosody can auto-load your matching Neural DSP / UADx / Keyscape presets from "
                                                                 + dir.getFileName() + " onto each track.\n\nIf your stems already have amps/FX baked in (WET), choose 'Keep Stems Wet'.")
                                                   .withButton ("Dry Stems -> Auto-Load Logic Amps/FX", 1)
                                                   .withButton ("Wet Stems (Keep Baked Tone Only)", 2)
                                                   .withButton ("Cancel", 0)
                                                   .withAssociatedComponent (safeThis);
                                juce::AlertWindow::showAsync (ampOpts, [stemDir, dir, runImportNow] (int ampChoice)
                                {
                                    if (ampChoice == 1) runImportNow (stemDir, dir, true);
                                    else if (ampChoice == 2) runImportNow (stemDir, dir, false);
                                });
                            });
                    }
                });
                return;
            }

            // Direct stems + MIDI folder import: auto-discover matching .logicx (or let user link one!)
            // so BPM, Key, Time Sig, Software Instruments & Channel Strip FX all come across automatically!
            const auto autoLogicx = LogicProjectImporter::findCompanionLogicxForFolder (dir);
            if (autoLogicx.isDirectory())
            {
                const auto meta = LogicProjectImporter::extractLogicMetaFromBundle (autoLogicx);
                const auto blocks = LogicChannelStripImporter::extractEmbeddedAuPresets (autoLogicx.getChildFile ("Alternatives/000/ProjectData"));
                int instCnt = 0, fxCnt = 0;
                for (const auto& b : blocks)
                {
                    if (b.type4.equalsIgnoreCase ("aumu")) ++instCnt;
                    else ++fxCnt;
                }

                juce::String msg;
                msg << "Auto-linked Logic project: '" << autoLogicx.getFileName() << "'\n"
                    << "Location: " << autoLogicx.getParentDirectory().getFullPathName() << "\n\n"
                    << "Session Info: " << (meta.bpm > 0.0 ? (juce::String (meta.bpm, 1) + " BPM") : "Tempo")
                    << (meta.songKey.isNotEmpty() ? (" | " + meta.songKey) : "")
                    << " | " << meta.sigNum << "/" << meta.sigDen << "\n"
                    << "Logic Plugins Found: " << instCnt << " Instrument(s) + " << fxCnt << " Amp / Audio FX preset(s)\n\n"
                    << "Choose how to load your audio stems (MIDI Instruments & Tempo ALWAYS load!):";

                auto opts = juce::MessageBoxOptions()
                                .withIconType (juce::MessageBoxIconType::InfoIcon)
                                .withTitle ("Logic Pro Session Linked!")
                                .withMessage (msg)
                                .withButton ("Load Instruments + Audio Amps/Channel Strips (Dry Stems)", 1)
                                .withButton ("Load Instruments Only (Keep Audio Stems Wet)", 2)
                                .withButton ("Pick Different .logicx File...", 3)
                                .withAssociatedComponent (safeThis);

                juce::AlertWindow::showAsync (opts, [safeThis, dir, autoLogicx, runImportNow] (int choice)
                {
                    if (safeThis == nullptr || choice == 0) return;
                    if (choice == 1)      runImportNow (dir, autoLogicx, true);
                    else if (choice == 2) runImportNow (dir, autoLogicx, false);
                    else if (choice == 3)
                    {
                        safeThis->activeFileChooser = std::make_unique<juce::FileChooser> (
                            "Select Matching .logicx Project (for Instruments, Channel Strips & Tempo)",
                            autoLogicx.getParentDirectory(), "*.logicx");
                        safeThis->activeFileChooser->launchAsync (
                            juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectFiles,
                            [dir, runImportNow] (const juce::FileChooser& fc2)
                            {
                                runImportNow (dir, fc2.getResult(), true);
                            });
                    }
                });
                return;
            }

            // No companion .logicx auto-detected: offer 1-click link before importing raw stems!
            auto linkOpts = juce::MessageBoxOptions()
                                .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                .withTitle ("Link Original .logicx Project?")
                                .withMessage ("Prosody didn't find a matching .logicx file next to '" + dir.getFileName() + "'.\n\n"
                                              "Link the original .logicx file now to pull Tempo, Key, Time Signature, Software Instruments, and Channel Strip Amps/FX automatically.")
                                .withButton ("Link .logicx Project (Recommended)", 1)
                                .withButton ("Import Audio / MIDI Folder Only", 2)
                                .withButton ("Cancel", 0)
                                .withAssociatedComponent (safeThis);
            juce::AlertWindow::showAsync (linkOpts, [safeThis, dir, runImportNow] (int choice)
            {
                if (safeThis == nullptr || choice == 0) return;
                if (choice == 2)
                {
                    runImportNow (dir, {}, true);
                    return;
                }
                safeThis->activeFileChooser = std::make_unique<juce::FileChooser> (
                    "Select Original Logic Pro Project (.logicx)",
                    dir.getParentDirectory(), "*.logicx");
                safeThis->activeFileChooser->launchAsync (
                    juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectFiles,
                    [dir, runImportNow] (const juce::FileChooser& fc2)
                    {
                        const auto chosen = fc2.getResult();
                        runImportNow (dir, chosen.isDirectory() ? chosen : juce::File(), true);
                    });
            });
        });
}

void MainComponent::triggerJarvisLogicMigration (const juce::String& songNameOrPath, bool autoStart)
{
    const auto found = LogicMigrationBridge::findLogicProjectByNameOrPath (songNameOrPath);
    if (found.isDirectory())
    {
        syncStatusLabel.setText ("Jarvis / Automation: starting hands-free Logic migration for '" + found.getFileName() + "'...",
                                 juce::dontSendNotification);
        onAutoMigrateLogicProject (found, autoStart);
    }
    else
    {
        syncStatusLabel.setText ("Could not auto-find Logic project '" + songNameOrPath + "' — select .logicx manually.",
                                 juce::dontSendNotification);
        onAutoMigrateLogicProject ({}, false);
    }
}

void MainComponent::onAutoMigrateLogicProject (const juce::File& preselectedLogicx, bool autoStart)
{
    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto openBridge = [safeThis, autoStart] (const juce::File& logicxDir)
    {
        if (safeThis == nullptr || safeThis->edit == nullptr || ! logicxDir.isDirectory()) return;
        static juce::AudioFormatManager sharedBridgeFm;
        if (sharedBridgeFm.getNumKnownFormats() == 0)
            sharedBridgeFm.registerBasicFormats();

        LogicMigrationBridge::showMigrationWizard (
            *safeThis->edit, logicxDir, sharedBridgeFm,
            [safeThis] (const LogicMigrationBridge::MigrationExecutionResult& res)
            {
                if (safeThis == nullptr) return;
                if (res.ok)
                {
                    if (res.baseImport.projectName.isNotEmpty())
                        safeThis->currentSongName = res.baseImport.projectName;
                    if (res.baseImport.detectedKey.isNotEmpty())
                    {
                        safeThis->currentMusicalKey = res.baseImport.detectedKey;
                        if (safeThis->audioEditorView != nullptr)
                            safeThis->audioEditorView->setSongKey (res.baseImport.detectedKey);
                    }
                    safeThis->updateWindowTitle();
                    if (safeThis->timelineView != nullptr)
                    {
                        const double bars = safeThis->timelineView->getSongLengthBars();
                        safeThis->timelineView->setVisibleBars (juce::jlimit (16.0, 48.0, bars * 0.25));
                        safeThis->timelineView->setScrollSeconds (0.0);
                    }
                    if (safeThis->inspectorView != nullptr)     safeThis->inspectorView->refreshFromEdit();
                    if (safeThis->smartControlsView != nullptr) safeThis->smartControlsView->refreshTargets();
                    if (safeThis->pianoRollView != nullptr)     safeThis->pianoRollView->repaint();
                    if (safeThis->audioEditorView != nullptr)   safeThis->audioEditorView->repaint();
                    if (safeThis->activeBottomPane == BottomPane::Mixer && safeThis->mixerView != nullptr)
                        safeThis->mixerView->rebuildStrips();
                    safeThis->repaint (safeThis->lcdBounds);
                    // Auto-save migrated project cleanly as a ready-to-produce .lukedaw Prosody session!
                    safeThis->onSaveAndSync();
                    if (! LogicChannelStripImporter::listExtractedProjectPresets (*safeThis->edit).empty())
                        safeThis->onOpenLogicPluginMapper();
                }
                safeThis->syncStatusLabel.setText (res.summary, juce::dontSendNotification);
            },
            autoStart);
    };

    if (preselectedLogicx.isDirectory() && preselectedLogicx.getFileExtension().equalsIgnoreCase (".logicx"))
    {
        openBridge (preselectedLogicx);
        return;
    }

    auto defaultDir = juce::File::getSpecialLocation (juce::File::userDesktopDirectory);
    if (! defaultDir.isDirectory())
        defaultDir = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Logic");

    activeFileChooser = std::make_unique<juce::FileChooser> (
        "Select Logic Pro Project (.logicx) to Auto-Migrate",
        defaultDir,
        "*.logicx");

    activeFileChooser->launchAsync (juce::FileBrowserComponent::openMode
                                    | juce::FileBrowserComponent::canSelectDirectories
                                    | juce::FileBrowserComponent::canSelectFiles,
        [openBridge] (const juce::FileChooser& fc)
        {
            const auto chosen = fc.getResult();
            if (chosen.isDirectory() && chosen.getFileExtension().equalsIgnoreCase (".logicx"))
                openBridge (chosen);
        });
}

void MainComponent::onBounceMixToWav()
{
    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto fmtOpts = juce::MessageBoxOptions()
                       .withIconType (juce::MessageBoxIconType::NoIcon)
                       .withTitle ("Bounce Stereo Mix")
                       .withMessage ("Choose export format for '" + currentSongName + "':")
                       .withButton ("24-bit WAV (Studio Master)", 1)
                       .withButton ("24-bit WAV (-14 LUFS Streaming)", 2)
                       .withButton ("24-bit FLAC (Lossless)", 3)
                       .withAssociatedComponent (this);

    juce::AlertWindow::showAsync (fmtOpts, [safeThis] (int fmtChoice)
    {
        if (safeThis == nullptr || fmtChoice <= 0) return;
        const bool isFlac      = (fmtChoice == 3);
        const bool normalize14 = (fmtChoice == 2);
        const juce::String ext = isFlac ? ".flac" : ".wav";
        const juce::String suf = normalize14 ? "_Stream_14LUFS" : "_Mix";

        auto defaultOut = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                              .getChildFile (SessionSync::sanitiseFileName (safeThis->currentSongName) + suf + ext);
        safeThis->activeFileChooser = std::make_unique<juce::FileChooser> (
            isFlac ? "Bounce Stereo Mix to 24-bit FLAC" : "Bounce Stereo Mix to 24-bit WAV",
            defaultOut, "*" + ext);

        safeThis->activeFileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis, isFlac, normalize14, ext] (const juce::FileChooser& fc)
            {
                if (safeThis == nullptr) return;
                auto dest = fc.getResult();
                if (dest == juce::File()) return;
                if (! dest.hasFileExtension (ext))
                    dest = dest.withFileExtension (ext);

                const auto baseLen = safeThis->edit->getLength();
                const double endSec = (baseLen > te::TimeDuration::fromSeconds (1.0) ? baseLen.inSeconds() : 8.0) + 2.0;

                te::Renderer::Parameters params (*safeThis->edit);
                params.destFile = dest;
                params.audioFormat = isFlac
                    ? static_cast<juce::AudioFormat*> (safeThis->engine.getAudioFileFormatManager().getFlacFormat())
                    : static_cast<juce::AudioFormat*> (safeThis->engine.getAudioFileFormatManager().getWavFormat());
                if (params.audioFormat == nullptr)
                    params.audioFormat = safeThis->engine.getAudioFileFormatManager().getWavFormat();
                params.bitDepth = 24;
                params.sampleRateForAudio = 48000.0;
                params.blockSizeForAudio = 512;
                params.time = { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (endSec) };
                params.usePlugins = true;
                params.useMasterPlugins = true;
                params.shouldNormalise = false;
                params.checkNodesForAudio = false;
                for (auto* tr : te::getAudioTracks (*safeThis->edit))
                    params.tracksToDo.setBit (tr->getIndexInEditTrackList());

                const te::Edit::ScopedRenderStatus srs (*safeThis->edit, true);
                te::TransportControl::stopAllTransports (safeThis->engine, false, true);
                te::Renderer::RenderTask task ("Bounce Stereo Mix", params, nullptr, nullptr);
                while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}

                if (task.errorMessage.isEmpty() && dest.existsAsFile())
                {
                    juce::String normNote;
                    if (normalize14 && ! isFlac)
                    {
                        // Fast integrated RMS/LUFS approximation & -1.0 dBTP safe loudness scaling to -14 LUFS!
                        juce::AudioFormatManager fm;
                        fm.registerBasicFormats();
                        if (auto reader = std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (dest)))
                        {
                            const int nCh = juce::jlimit (1, 2, static_cast<int> (reader->numChannels));
                            const int nSamps = static_cast<int> (juce::jmin<juce::int64> (reader->lengthInSamples, 48000 * 600));
                            juce::AudioBuffer<float> buf (nCh, nSamps);
                            reader->read (&buf, 0, nSamps, 0, true, nCh > 1);
                            double sumSq = 0.0;
                            float peak = 0.0f;
                            for (int ch = 0; ch < nCh; ++ch)
                            {
                                const float* p = buf.getReadPointer (ch);
                                for (int i = 0; i < nSamps; ++i)
                                {
                                    sumSq += static_cast<double> (p[i]) * static_cast<double> (p[i]);
                                    peak = juce::jmax (peak, std::abs (p[i]));
                                }
                            }
                            const double rmsDb = juce::Decibels::gainToDecibels (std::sqrt (sumSq / juce::jmax (1, nCh * nSamps)), -80.0);
                            const double peakDb = juce::Decibels::gainToDecibels (static_cast<double> (peak), -80.0);
                            const double desiredGainDb = juce::jmin (-14.0 - rmsDb, -1.0 - peakDb);
                            if (std::abs (desiredGainDb) > 0.15 && rmsDb > -60.0)
                            {
                                buf.applyGain (juce::Decibels::decibelsToGain (static_cast<float> (desiredGainDb)));
                                auto tmpOut = dest.getSiblingFile (dest.getFileName() + ".norm.tmp");
                                juce::WavAudioFormat wf;
                                std::unique_ptr<juce::OutputStream> os (tmpOut.createOutputStream());
                                if (auto w = wf.createWriterFor (os, juce::AudioFormatWriterOptions()
                                                                        .withSampleRate (reader->sampleRate)
                                                                        .withNumChannels (nCh)
                                                                        .withBitsPerSample (24)))
                                {
                                    w->writeFromAudioSampleBuffer (buf, 0, nSamps);
                                    w.reset();
                                    tmpOut.moveFileTo (dest);
                                    normNote = " (Normalized " + juce::String (desiredGainDb > 0 ? "+" : "")
                                               + juce::String (desiredGainDb, 1) + " dB to -14 LUFS / -1 dBTP)";
                                }
                            }
                        }
                    }
                    safeThis->syncStatusLabel.setText ("Bounced " + juce::String (isFlac ? "24-bit FLAC" : "24-bit WAV")
                                                       + " mix" + normNote + " -> " + dest.getFullPathName(),
                                                       juce::dontSendNotification);
                }
                else
                {
                    safeThis->syncStatusLabel.setText ("Bounce failed: " + task.errorMessage, juce::dontSendNotification);
                }
            });
    });
}

void MainComponent::onExportAllStems (bool includeTrackFx)
{
    auto defaultDir = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                          .getChildFile (SessionSync::sanitiseFileName (currentSongName)
                                         + (includeTrackFx ? "_Stems_Wet" : "_Stems_Dry"));
    activeFileChooser = std::make_unique<juce::FileChooser> (
        includeTrackFx ? "Export All Tracks as 24-bit WAV Stems (With FX) - Choose Folder"
                       : "Export All Tracks as 24-bit WAV Stems (Dry) - Choose Folder",
        defaultDir);

    juce::Component::SafePointer<MainComponent> safeThis (this);
    activeFileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safeThis, includeTrackFx] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr || safeThis->edit == nullptr) return;
            auto destDir = fc.getResult();
            if (destDir == juce::File()) return;

            juce::String summary;
            const int n = ProsodyStemExporter::exportAllTracksAsWav (*safeThis->edit, safeThis->engine, destDir,
                                                                     includeTrackFx, false, &summary);
            safeThis->syncStatusLabel.setText (summary, juce::dontSendNotification);
            if (n > 0) destDir.revealToUser();
        });
}

void MainComponent::onBounceTrackInPlace (te::Clip* singleClip)
{
    if (edit == nullptr) return;
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    te::AudioTrack* srcTrack = nullptr;
    if (singleClip != nullptr)
        srcTrack = dynamic_cast<te::AudioTrack*> (singleClip->getTrack());
    if (srcTrack == nullptr && selectedTrackIdx >= 0 && selectedTrackIdx < tracks.size())
        srcTrack = tracks[selectedTrackIdx];
    if (srcTrack == nullptr) return;

    juce::String msg;
    if (auto* bounced = ProsodyBounceInPlace::bounceTrackOrClipInPlace (*edit, engine, *srcTrack, singleClip, true, 1.5, true, &msg))
    {
        auto updated = TrackSendsState::getMusicalTracks (*edit);
        const int newIdx = updated.indexOf (bounced);
        if (newIdx >= 0) selectTrack (newIdx);
        inspectorView->refreshFromEdit();
        if (mixerView != nullptr) mixerView->rebuildStrips();
        timelineView->repaint();
    }
    if (msg.isNotEmpty())
        syncStatusLabel.setText (msg, juce::dontSendNotification);
}

void MainComponent::onExportMidiFile (bool onlySelectedTrack)
{
    if (edit == nullptr) return;
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    te::AudioTrack* onlyTr = (onlySelectedTrack && selectedTrackIdx >= 0 && selectedTrackIdx < tracks.size())
                                 ? tracks[selectedTrackIdx] : nullptr;
    const juce::String baseName = SessionSync::sanitiseFileName (
        onlyTr != nullptr ? (currentSongName + "_" + onlyTr->getName()) : currentSongName);
    auto defaultOut = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                          .getChildFile (baseName + ".mid");
    activeFileChooser = std::make_unique<juce::FileChooser> (
        onlyTr != nullptr ? ("Export MIDI Track: " + onlyTr->getName()) : "Export Full Arrangement as Standard MIDI (.mid)",
        defaultOut, "*.mid");

    juce::Component::SafePointer<MainComponent> safeThis (this);
    activeFileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis, onlyTr] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr || safeThis->edit == nullptr) return;
            auto dest = fc.getResult();
            if (dest == juce::File()) return;
            if (! dest.hasFileExtension (".mid"))
                dest = dest.withFileExtension (".mid");
            juce::String msg;
            const int notes = ProsodyMidiExporter::exportEditToMidiFile (*safeThis->edit, dest, onlyTr, &msg);
            safeThis->syncStatusLabel.setText (msg, juce::dontSendNotification);
            if (notes > 0) dest.revealToUser();
        });
}

void MainComponent::onCollectAllAndSave()
{
    if (edit == nullptr) return;
    auto pkgDir = syncRootDir.getChildFile (SessionSync::sanitiseFileName (currentSongName) + ".lukedaw");
    pkgDir.createDirectory();
    juce::String summary;
    ProsodySessionConsolidator::collectAllAudioIntoPackage (*edit, pkgDir, &summary);
    ProsodyAudioHardware::recordSessionRigProfile (engine, *edit);
    onSaveAndSync();
    syncStatusLabel.setText (summary, juce::dontSendNotification);
}

void MainComponent::checkCrashRecoveryOnLaunch()
{
    const auto cmdLine = juce::JUCEApplicationBase::getCommandLineParameters();
    if (cmdLine.contains ("--self-test") || cmdLine.contains ("--render-audit"))
        return;

    juce::String prevSong;
    if (ProsodyCrashRecovery::hasUncleanShutdown (prevSong))
    {
        const auto bks = ProsodyAutoBackup::listBackups (prevSong);
        if (! bks.isEmpty() && bks[0].existsAsFile())
        {
            const auto latestBackup = bks[0];
            juce::Component::SafePointer<MainComponent> safeThis (this);
            juce::MessageManager::callAsync ([safeThis, prevSong, latestBackup]
            {
                if (safeThis == nullptr) return;
                auto opts = juce::MessageBoxOptions()
                                .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                .withTitle ("Prosody Studio - Crash Recovery")
                                .withMessage ("The previous session ('" + prevSong + "') closed unexpectedly.\n\n"
                                              "Restore the latest Auto-Save backup?\n" + latestBackup.getFileName())
                                .withButton ("Restore Backup", 1)
                                .withButton ("Start Fresh", 0)
                                .withAssociatedComponent (safeThis.getComponent());
                juce::AlertWindow::showAsync (opts, [safeThis, latestBackup] (int res)
                {
                    if (res == 1 && safeThis != nullptr && latestBackup.existsAsFile())
                    {
                        if (auto loaded = te::loadEditFromFile (safeThis->engine, latestBackup))
                        {
                            safeThis->releaseAllMusicalTypingNotes();
                            if (safeThis->edit != nullptr) safeThis->edit->getTransport().stop (false, false);
                            safeThis->destroyWorkspaceViews();
                            safeThis->llmBypassedPlugins.clear();
                            safeThis->edit = std::move (loaded);
                            safeThis->edit->getTransport().ensureContextAllocated();
                            safeThis->buildWorkspaceViews();
                            safeThis->syncStatusLabel.setText ("Recovered Auto-Save backup: " + latestBackup.getFileName(),
                                                               juce::dontSendNotification);
                        }
                    }
                });
            });
        }
    }
    ProsodyCrashRecovery::markSessionActive (currentSongName);
}

juce::Rectangle<int> MainComponent::getLcdPosBounds() const
{
    auto inner = lcdBounds.reduced (6, 2);
    return inner.withWidth (static_cast<int> (static_cast<float> (inner.getWidth()) * 0.40f));
}

juce::Rectangle<int> MainComponent::getLcdBpmBounds() const
{
    auto inner = lcdBounds.reduced (6, 2);
    const int leftW = static_cast<int> (static_cast<float> (inner.getWidth()) * 0.40f);
    const int midW  = static_cast<int> (static_cast<float> (inner.getWidth()) * 0.30f);
    return { inner.getX() + leftW, inner.getY(), midW, inner.getHeight() };
}

juce::Rectangle<int> MainComponent::getLcdKeyBounds() const
{
    auto inner = lcdBounds.reduced (6, 2);
    const int leftMid = static_cast<int> (static_cast<float> (inner.getWidth()) * 0.70f);
    return { inner.getX() + leftMid, inner.getY(), inner.getWidth() - leftMid, inner.getHeight() };
}

void MainComponent::showInlineBpmEditor()
{
    if (lcdBounds.isEmpty()) return;
    bpmInlineEditor = std::make_unique<juce::TextEditor>();
    bpmInlineEditor->setFont (TabLogicTheme::lcdFont (13.0f));
    bpmInlineEditor->setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg);
    bpmInlineEditor->setColour (juce::TextEditor::textColourId, TabLogicTheme::kAmberTape);
    bpmInlineEditor->setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kAmberTape);
    bpmInlineEditor->setInputRestrictions (6, "0123456789.");
    bpmInlineEditor->setText (juce::String (getBpm(), 1), false);
    bpmInlineEditor->selectAll();
    bpmInlineEditor->setBounds (getLcdBpmBounds().expanded (2, 1));

    auto commit = [this]
    {
        if (bpmInlineEditor != nullptr)
        {
            const double val = bpmInlineEditor->getText().getDoubleValue();
            if (val >= 40.0 && val <= 240.0)
                setBpm (val);
            bpmInlineEditor.reset();
            grabKeyboardFocus();
        }
    };
    bpmInlineEditor->onReturnKey = commit;
    bpmInlineEditor->onFocusLost = commit;
    bpmInlineEditor->onEscapeKey = [this] { bpmInlineEditor.reset(); grabKeyboardFocus(); };

    addAndMakeVisible (*bpmInlineEditor);
    bpmInlineEditor->grabKeyboardFocus();
}

void MainComponent::showKeySignatureMenu()
{
    static const char* kKeys[] = {
        "C major", "G major", "D major", "A major", "E major", "F major", "Bb major",
        "A minor", "E minor", "D minor", "B minor", "F# minor"
    };
    juce::PopupMenu m;
    m.addSectionHeader ("PROJECT KEY SIGNATURE");
    int idx = 1;
    for (const char* k : kKeys)
        m.addItem (idx++, k, true, currentMusicalKey == k);

    juce::Component::SafePointer<MainComponent> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (getLcdKeyBounds())),
        [safeThis] (int id)
        {
            if (safeThis == nullptr || id < 1 || id > 12) return;
            safeThis->currentMusicalKey = kKeys[id - 1];
            if (safeThis->audioEditorView != nullptr)
                safeThis->audioEditorView->setSongKey (safeThis->currentMusicalKey);
            if (safeThis->aiAssistantView != nullptr)
                safeThis->aiAssistantView->setSongKey (safeThis->currentMusicalKey);
            if (safeThis->timelineView != nullptr)
                safeThis->timelineView->setSongKeyForChords (safeThis->currentMusicalKey);
            safeThis->repaint (safeThis->lcdBounds);
        });
}

void MainComponent::mouseMove (const juce::MouseEvent& e)
{
    if (getLcdBpmBounds().contains (e.getPosition()) || getLcdPosBounds().contains (e.getPosition()))
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    else if (getLcdKeyBounds().contains (e.getPosition()))
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
}

void MainComponent::mouseDown (const juce::MouseEvent& e)
{
    lcdDragMode = LcdDragMode::None;
    lcdDragMoved = false;

    // Logic Pro Bottom Dock Tab Strip clicks!
    if (activeBottomPane != BottomPane::None && dockHeaderBounds.contains (e.getPosition()))
    {
        static const BottomPane kTabPanes[7] = {
            BottomPane::PianoRoll, BottomPane::AudioEditor, BottomPane::SmartControls,
            BottomPane::Mixer, BottomPane::Play, BottomPane::Mastering, BottomPane::AiStudio
        };
        for (int i = 0; i < 7; ++i)
        {
            if (dockTabRects[static_cast<size_t> (i)].contains (e.getPosition()))
            {
                setBottomPane (kTabPanes[i]);
                return;
            }
        }
    }

    if (getLcdBpmBounds().contains (e.getPosition()))
    {
        lcdDragMode = LcdDragMode::DragBpm;
        lcdDragStartY = e.y;
        lcdDragStartVal = getBpm();
        return;
    }

    if (getLcdKeyBounds().contains (e.getPosition()))
    {
        if (musicalTypingEnabled && musicalTypingWindow != nullptr && ! e.mods.isRightButtonDown())
        {
            musicalTypingWindow->setVisible (true);
            musicalTypingWindow->toFront (true);
            musicalTypingWindow->getTypingContent().grabKeyboardFocus();
        }
        else
        {
            showKeySignatureMenu();
        }
        return;
    }

    if (getLcdPosBounds().contains (e.getPosition()))
    {
        lcdDragMode = LcdDragMode::DragPlayhead;
        lcdDragStartY = e.y;
        lcdDragStartVal = edit->getTransport().getPosition().inSeconds();
        return;
    }
}

void MainComponent::mouseDrag (const juce::MouseEvent& e)
{
    const int dy = lcdDragStartY - e.y; // drag UP = increase (just like Logic Pro LCD!)
    if (std::abs (dy) > 2)
        lcdDragMoved = true;

    if (lcdDragMode == LcdDragMode::DragBpm)
    {
        const double step = e.mods.isShiftDown() ? 0.1 : 0.5;
        setBpm (lcdDragStartVal + std::round (static_cast<double> (dy) * 0.5) * step);
    }
    else if (lcdDragMode == LcdDragMode::DragPlayhead)
    {
        const double secPerBeat = 60.0 / getBpm();
        const double newSec = juce::jmax (0.0, lcdDragStartVal + static_cast<double> (dy) * 0.12 * secPerBeat);
        edit->getTransport().setPosition (te::TimePosition::fromSeconds (newSec));
        repaint (lcdBounds);
        timelineView->repaint();
    }
}

void MainComponent::mouseUp (const juce::MouseEvent& e)
{
    if (lcdDragMode == LcdDragMode::DragBpm && ! lcdDragMoved)
        adjustBpm (e.mods.isRightButtonDown() ? -1.0 : 1.0);
    lcdDragMode = LcdDragMode::None;
}

void MainComponent::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (getLcdBpmBounds().contains (e.getPosition()))
        showInlineBpmEditor();
}

void MainComponent::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // Two-finger trackpad scroll right over Logic Pro LCD BPM smoothly dials tempo up/down!
    if (getLcdBpmBounds().contains (e.getPosition()) && std::abs (wheel.deltaY) > 0.001f)
    {
        const double delta = (wheel.deltaY > 0.0f ? 1.0 : -1.0) * (e.mods.isShiftDown() ? 0.2 : 1.0);
        adjustBpm (delta);
        return;
    }
    if (getLcdPosBounds().contains (e.getPosition()) && std::abs (wheel.deltaY) > 0.001f)
    {
        const double secPerBeat = 60.0 / getBpm();
        const double cur = edit->getTransport().getPosition().inSeconds();
        edit->getTransport().setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, cur + (wheel.deltaY > 0 ? secPerBeat : -secPerBeat))));
        repaint (lcdBounds);
        timelineView->repaint();
    }
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
        return false;

    const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());

    if (key.getModifiers().isCtrlDown() && ! key.getModifiers().isCommandDown())
    {
        if (c == 'b')
        {
            onBounceTrackInPlace (nullptr);
            return true;
        }
    }

    if (key.getModifiers().isCommandDown())
    {
        if (c == 'z')
        {
            if (key.getModifiers().isShiftDown()) edit->getUndoManager().redo();
            else                                  edit->getUndoManager().undo();
            timelineView->repaint();
            pianoRollView->repaint();
            inspectorView->refreshFromEdit();
            return true;
        }
        if (c == 'p' && key.getModifiers().isAltDown())
        {
            if (edit != nullptr)
            {
                edit->recordingPunchInOut = ! edit->recordingPunchInOut.get();
                if (timelineView != nullptr) timelineView->repaint();
                syncStatusLabel.setText (edit->recordingPunchInOut.get()
                                             ? "Auto-Punch Recording: ON (Cmd+Opt+P)"
                                             : "Auto-Punch Recording: OFF",
                                         juce::dontSendNotification);
            }
            return true;
        }
        if (c == 'p' && key.getModifiers().isShiftDown())
        {
            openCommandPalette();
            return true;
        }
        if (c == 'p' && key.getModifiers().isCtrlDown())
        {
            menuItemSelected (kPlugQuickSearch, 5);
            return true;
        }
        if (c == '2') { openDetachedMixerWindow(); return true; }
        if (c == 'k') { toggleMusicalTyping(); return true; }
        if (c == 'o') { onOpenProject(); return true; }
        if (c == 's')
        {
            if (key.getModifiers().isShiftDown()) onSaveProjectAs();
            else                                  onSaveAndSync();
            return true;
        }
        if (c == 'b')
        {
            if (key.getModifiers().isShiftDown()) onBounceTrackInPlace (nullptr);
            else                                  onBounceMixToWav();
            return true;
        }
        if (c == 'n')
        {
            if (key.getModifiers().isShiftDown()) newProject();
            else                                  showNewTrackDialog();
            return true;
        }
        if (c == '?' || (c == '/' && key.getModifiers().isShiftDown()))
        {
            ProsodyShortcutsOverlay::showShortcutsDialog (this);
            return true;
        }
        if (c == '/')
        {
            if (quickCopilotBar != nullptr)
            {
                if (quickCopilotBar->isVisible())
                {
                    quickCopilotBar->setVisible (false);
                    jarvisOrb.setActive (false);
                }
                else
                {
                    quickCopilotBar->toFront (true);
                    quickCopilotBar->openAndFocus();
                    jarvisOrb.setActive (true, "Copilot Ready — speak or type a command");
                }
            }
            return true;
        }
        if (c == 'd' && ! key.getModifiers().isShiftDown() && ! key.getModifiers().isAltDown())
        {
            duplicateSelectedTrack();
            return true;
        }
        if (c == 'a' && key.getModifiers().isAltDown())
        {
            menuItemSelected (kTrackNewAudio, 2);
            return true;
        }
        if (c == 's' && key.getModifiers().isAltDown())
        {
            menuItemSelected (kTrackNewSoftwareInst, 2);
            return true;
        }
        if (key.getKeyCode() == juce::KeyPress::backspaceKey)
        {
            deleteSelectedTrack();
            return true;
        }
        if (c == 'u') { timelineView->setCycleToSelectedClip(); updateToolbarStates(); return true; }
        if (c == 'f') { timelineView->toggleFlexView(); menuItemsChanged(); return true; }
        if (c == 'e') { openEqWindow (selectedTrackIdx); return true; }
        if (c == 'g')
        {
            if (key.getModifiers().isShiftDown())
            {
                const bool nextSnap = ! timelineView->isSnapToGridEnabled();
                timelineView->setSnapToGrid (nextSnap);
                if (pianoRollView) pianoRollView->setSnapToGrid (nextSnap);
                if (audioEditorView) audioEditorView->setSnapToGrid (nextSnap);
                syncStatusLabel.setText (nextSnap ? "Grid Snap: ON across Timeline & Editors (Cmd+Shift+G)"
                                                  : "Grid Snap: OFF across Timeline & Editors (Free Edit)",
                                         juce::dontSendNotification);
                return true;
            }
            pluginHostView->openActivePluginGUI();
            return true;
        }
        if (c == 't') { pianoRollView->splitAtPlayhead(); timelineView->repaint(); return true; }
        if (c == 'j') { pianoRollView->glueTrackClips();  timelineView->repaint(); return true; }
        if (c == '.') { sendMidiPanic(); return true; }
        if (c == ',') { pluginHostView->openAudioSettings(); return true; }

        if (activeBottomPane == BottomPane::PianoRoll)
            return pianoRollView->keyPressed (key);
        // Logic Pro 11 Smooth Keyboard Zoom: Cmd+Left/Right (Horizontal) & Cmd+Up/Down (Vertical Track Height)
        if (key.getKeyCode() == juce::KeyPress::rightKey)
        {
            timelineView->setVisibleBars (juce::jlimit (1.0, 128.0, timelineView->getVisibleBars() * 0.78));
            return true;
        }
        if (key.getKeyCode() == juce::KeyPress::leftKey)
        {
            timelineView->setVisibleBars (juce::jlimit (1.0, 128.0, timelineView->getVisibleBars() * 1.28));
            return true;
        }
        if (key.getKeyCode() == juce::KeyPress::downKey)
        {
            timelineView->setTrackHeight (timelineView->getTrackHeight() + 12.0f);
            return true;
        }
        if (key.getKeyCode() == juce::KeyPress::upKey)
        {
            timelineView->setTrackHeight (timelineView->getTrackHeight() - 12.0f);
            return true;
        }
    }

    // Forward Option+Up/Down (semitone/octave transpose) directly to Piano Roll!
    if (key.getModifiers().isAltDown() && activeBottomPane == BottomPane::PianoRoll
        && (key.getKeyCode() == juce::KeyPress::upKey || key.getKeyCode() == juce::KeyPress::downKey))
    {
        return pianoRollView->keyPressed (key);
    }

    // Logic Pro Musical Typing mode (A-P plays loaded VST3/AU live, Z/X shifts octave, C/V velocity!)
    if (musicalTypingEnabled)
    {
        if (c == 'z')
        {
            releaseAllMusicalTypingNotes();
            musicalTypingOctave = juce::jlimit (1, 6, musicalTypingOctave - 1);
            syncStatusLabel.setText ("Musical Typing ON (Octave C" + juce::String (musicalTypingOctave)
                                     + ", Vel " + juce::String (musicalTypingVelocity) + ")", juce::dontSendNotification);
            syncMusicalTypingWindow();
            repaint (lcdBounds);
            return true;
        }
        if (c == 'x')
        {
            releaseAllMusicalTypingNotes();
            musicalTypingOctave = juce::jlimit (1, 6, musicalTypingOctave + 1);
            syncStatusLabel.setText ("Musical Typing ON (Octave C" + juce::String (musicalTypingOctave)
                                     + ", Vel " + juce::String (musicalTypingVelocity) + ")", juce::dontSendNotification);
            syncMusicalTypingWindow();
            repaint (lcdBounds);
            return true;
        }
        if (c == 'c')
        {
            musicalTypingVelocity = juce::jlimit (16, 127, musicalTypingVelocity - 16);
            syncMusicalTypingWindow();
            return true;
        }
        if (c == 'v')
        {
            musicalTypingVelocity = juce::jlimit (16, 127, musicalTypingVelocity + 16);
            syncMusicalTypingWindow();
            return true;
        }
        for (const auto& def : kMusicalTypingMap)
        {
            if (c == def.keyCode)
            {
                const int midiNote = juce::jlimit (12, 108, (musicalTypingOctave + 1) * 12 + def.semitoneOffset);
                if (heldTypingNotes.insert (midiNote).second)
                {
                    auto tracks = TrackSendsState::getMusicalTracks (*edit);
                    if (! tracks.isEmpty())
                    {
                        tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)]
                            ->injectLiveMidiMessage (juce::MidiMessage::noteOn (1, midiNote, static_cast<juce::uint8> (musicalTypingVelocity)),
                                                     typingMidiSourceId);
                        recentLiveNotes.push_back ({ midiNote, musicalTypingVelocity, juce::Time::getMillisecondCounterHiRes() * 0.001 });
                        if (recentLiveNotes.size() > 256)
                            recentLiveNotes.erase (recentLiveNotes.begin());
                    }
                    if (musicalTypingWindow != nullptr)
                        musicalTypingWindow->getTypingContent().setLastPlayedLabel (
                            juce::MidiMessage::getMidiNoteName (midiNote, true, true, 3)
                            + "  |  vel " + juce::String (musicalTypingVelocity));
                    syncMusicalTypingWindow();
                }
                return true;
            }
        }
    }

    // Push-to-Talk J.A.R.V.I.S. Voice Copilot: HOLD Backtick (`) to speak, release to execute!
    if ((key.getTextCharacter() == '`' || key.getTextCharacter() == '~')
        && ! key.getModifiers().isCommandDown() && ! key.getModifiers().isCtrlDown())
    {
        if (! jarvisPushToTalkActive && quickCopilotBar != nullptr)
        {
            jarvisPushToTalkActive = true;
            quickCopilotBar->startPushToTalk();
            jarvisOrb.setActive (true, "Listening (Hold `)... speak your command!");
        }
        return true;
    }

    // Cmd+Shift+J -> Toggle Floating J.A.R.V.I.S. Copilot Bar cleanly (replaces Cmd+/)
    if (key == juce::KeyPress ('j', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0))
    {
        if (quickCopilotBar != nullptr)
        {
            if (quickCopilotBar->isVisible())
            {
                quickCopilotBar->setVisible (false);
                jarvisOrb.setActive (false);
            }
            else
            {
                quickCopilotBar->toFront (true);
                quickCopilotBar->openAndFocus();
                jarvisOrb.setActive (true, "Copilot Ready — speak or type a command");
            }
        }
        return true;
    }

    if (key == juce::KeyPress ('j', juce::ModifierKeys::commandModifier, 0))
    {
        openQuickTrackJump();
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::upKey && ! key.getModifiers().isAnyModifierKeyDown())
    {
        auto trs = TrackSendsState::getMusicalTracks (*edit);
        if (! trs.isEmpty()) { selectTrack (juce::jmax (0, selectedTrackIdx - 1)); return true; }
    }
    if (key.getKeyCode() == juce::KeyPress::downKey && ! key.getModifiers().isAnyModifierKeyDown())
    {
        auto trs = TrackSendsState::getMusicalTracks (*edit);
        if (! trs.isEmpty()) { selectTrack (juce::jmin (trs.size() - 1, selectedTrackIdx + 1)); return true; }
    }
    if (c == 'z' && ! key.getModifiers().isAnyModifierKeyDown())
    {
        toggleZoomToFit();
        return true;
    }
    if (c == 'm' && ! key.getModifiers().isAnyModifierKeyDown())
    {
        auto trs = TrackSendsState::getMusicalTracks (*edit);
        if (selectedTrackIdx >= 0 && selectedTrackIdx < trs.size())
        {
            const bool next = ! trs[selectedTrackIdx]->isMuted (false);
            trs[selectedTrackIdx]->setMute (next);
            ProsodyTrackGroups::propagateMute (*edit, *trs[selectedTrackIdx], next);
            inspectorView->refreshFromEdit();
            if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
            timelineView->repaint();
            return true;
        }
    }
    if (c == 's' && ! key.getModifiers().isAnyModifierKeyDown())
    {
        auto trs = TrackSendsState::getMusicalTracks (*edit);
        if (selectedTrackIdx >= 0 && selectedTrackIdx < trs.size())
        {
            const bool next = ! trs[selectedTrackIdx]->isSolo (false);
            trs[selectedTrackIdx]->setSolo (next);
            ProsodyTrackGroups::propagateSolo (*edit, *trs[selectedTrackIdx], next);
            inspectorView->refreshFromEdit();
            if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
            timelineView->repaint();
            return true;
        }
    }

    if (key == juce::KeyPress::spaceKey)  { onPlayToggle(); return true; }
    if (key.getKeyCode() == juce::KeyPress::tabKey)
    {
        auto trs = TrackSendsState::getMusicalTracks (*edit);
        if (selectedTrackIdx >= 0 && selectedTrackIdx < trs.size())
        {
            const bool backwards = key.getModifiers().isShiftDown();
            const double curSec = edit->getTransport().getPosition().inSeconds();
            const double hit = ProsodyProStudio::findNextTransientOnTrack (*trs[selectedTrackIdx], curSec, backwards);
            if (hit >= 0.0)
            {
                edit->getTransport().setPosition (te::TimePosition::fromSeconds (hit));
                timelineView->repaint();
                syncStatusLabel.setText ((backwards ? "Prev Transient -> " : "Tab-to-Transient -> ") + juce::String (hit, 3) + "s",
                                         juce::dontSendNotification);
                return true;
            }
        }
    }
    if (key.getKeyCode() == juce::KeyPress::returnKey && key.getModifiers().isShiftDown()) { timelineView->beginRenameTrack (selectedTrackIdx); return true; }
    if (key == juce::KeyPress::returnKey) { onRewindToStart(); return true; }
    if (c == 'r' && key.getModifiers().isShiftDown()) { captureRecentMidiNotes(); return true; }
    if (c == 'r') { onRecordToggle(); return true; }
    if (c == 'a') { timelineView->toggleAutomation(); menuItemsChanged(); return true; }
    if (c == 'g') { timelineView->toggleTempoTrack(); menuItemsChanged(); return true; }
    if (c == 'b') { toggleBottomPane (BottomPane::SmartControls); return true; }
    if (c == 'c') { toggleCycle(); return true; }
    if (c == 'k' && key.getModifiers().isShiftDown()) { toggleCountIn(); return true; }
    if (c == 'k') { toggleClick(); return true; }
    if (c == 'i') { toggleInspector(); return true; }
    if (c == 'e') { toggleSmartEditor(); return true; }
    if (c == 'p') { toggleBottomPane (BottomPane::PianoRoll); return true; }
    if (c == 'x') { toggleBottomPane (BottomPane::Mixer); return true; }
    if (c == 'l') { return timelineView->toggleSelectedClipLoop(); }
    if (c == 't')
    {
        if (activeBottomPane == BottomPane::PianoRoll
            && pianoRollView->getScreenBounds().contains (juce::Desktop::getInstance().getMainMouseSource().getScreenPosition().toInt()))
            return pianoRollView->keyPressed (key);
        return timelineView->keyPressed (key);
    }
    if (key.getKeyCode() == juce::KeyPress::deleteKey || key.getKeyCode() == juce::KeyPress::backspaceKey)
    {
        if (activeBottomPane == BottomPane::PianoRoll && pianoRollView != nullptr && pianoRollView->hasSelectedNotes())
            if (pianoRollView->keyPressed (key))
                return true;
        if (timelineView != nullptr && timelineView->keyPressed (key))
            return true;
    }

    if (c == 'q' && activeBottomPane == BottomPane::PianoRoll) { pianoRollView->applyTimeQuantize(); return true; }
    return false;
}

bool MainComponent::keyStateChanged (bool /*isKeyDown*/)
{
    if (jarvisPushToTalkActive && ! juce::KeyPress::isKeyCurrentlyDown ('`') && ! juce::KeyPress::isKeyCurrentlyDown ('~'))
    {
        jarvisPushToTalkActive = false;
        if (quickCopilotBar != nullptr)
            quickCopilotBar->stopPushToTalk();
        jarvisOrb.setActive (jarvisStatusBtn.isVisible(), "Processing spoken command...");
        return true;
    }

    if (! musicalTypingEnabled || heldTypingNotes.empty())
        return false;

    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (tracks.isEmpty())
        return false;
    auto* track = tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];

    bool releasedAny = false;
    for (const auto& def : kMusicalTypingMap)
    {
        const int midiNote = juce::jlimit (12, 108, (musicalTypingOctave + 1) * 12 + def.semitoneOffset);
        if (heldTypingNotes.count (midiNote) > 0 && ! juce::KeyPress::isKeyCurrentlyDown (def.keyCode)
            && ! juce::KeyPress::isKeyCurrentlyDown (juce::CharacterFunctions::toUpperCase (def.keyCode)))
        {
            heldTypingNotes.erase (midiNote);
            track->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, midiNote), typingMidiSourceId);
            releasedAny = true;
        }
    }
    if (releasedAny)
        syncMusicalTypingWindow();
    return false;
}

void MainComponent::paint (juce::Graphics& g)
{
    // Option 1 Botanical Analog deep forest desk bed with subtle walnut-bronze perimeter rail
    g.fillAll (TabLogicTheme::kForestBg.darker (0.14f));

    // Anodized Botanical Studio Control Bar + Walnut-Bronze Structural Rail
    auto header = getLocalBounds().removeFromTop (56);
    {
        juce::ColourGradient hdrGrad (TabLogicTheme::kHeaderBg.brighter (0.05f), 0.0f, 0.0f,
                                      TabLogicTheme::kPanelDark.darker (0.08f), 0.0f, static_cast<float> (header.getBottom()), false);
        g.setGradientFill (hdrGrad);
        g.fillRect (header);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawHorizontalLine (0, 0.0f, static_cast<float> (header.getWidth()));

        // Signature Option 1 machined Walnut-Bronze console rail under the transport bar
        g.setColour (TabLogicTheme::kWalnutRail);
        g.fillRect (0.0f, static_cast<float> (header.getBottom() - 3), static_cast<float> (header.getWidth()), 3.0f);
        g.setColour (TabLogicTheme::kWalnutHighlight.withAlpha (0.65f));
        g.drawHorizontalLine (header.getBottom() - 3, 0.0f, static_cast<float> (header.getWidth()));
        TabLogicTheme::drawTapeThread (g, 0.0f, static_cast<float> (header.getBottom() - 2), static_cast<float> (header.getWidth()));

        // Soft cast shadow below Control Bar
        juce::ColourGradient sh (juce::Colours::black.withAlpha (0.34f), 0.0f, static_cast<float> (header.getBottom()),
                                 juce::Colours::transparentBlack, 0.0f, static_cast<float> (header.getBottom() + 7), false);
        g.setGradientFill (sh);
        g.fillRect (0, header.getBottom(), header.getWidth(), 7);
    }

    // Recessed Segmented Trays behind Left View & Center Transport clusters
    auto drawTray = [&g] (juce::Rectangle<int> tray)
    {
        if (tray.isEmpty()) return;
        g.setColour (TabLogicTheme::kForestBg.darker (0.28f));
        g.fillRoundedRectangle (tray.toFloat(), 6.5f);
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.55f));
        g.drawRoundedRectangle (tray.toFloat().reduced (0.5f), 6.5f, 0.9f);
    };
    drawTray (leftTrayBounds);
    drawTray (transportTrayBounds);
    drawTray (focusTrayBounds);

    // Flagship Logic 11 Smoked-Glass 3-Zone Studio Hardware LCD Module
    if (! lcdBounds.isEmpty())
    {
        auto lb = lcdBounds.toFloat();
        // Outer recessed well shadow
        g.setColour (juce::Colours::black.withAlpha (0.42f));
        g.fillRoundedRectangle (lb.expanded (1.0f, 1.0f), 7.5f);

        juce::ColourGradient lcdGrad (juce::Colour (0xff100e0b), lb.getX(), lb.getY(),
                                      juce::Colour (0xff1c1711), lb.getX(), lb.getBottom(), false);
        lcdGrad.addColour (0.48, juce::Colour (0xff15120d));
        g.setGradientFill (lcdGrad);
        g.fillRoundedRectangle (lb, 6.5f);

        // Subtle smoked-glass top half reflection sheen
        juce::ColourGradient glassSheen (juce::Colours::white.withAlpha (0.065f), lb.getX(), lb.getY(),
                                         juce::Colours::transparentWhite, lb.getX(), lb.getCentreY(), false);
        g.setGradientFill (glassSheen);
        g.fillRoundedRectangle (lb.withHeight (lb.getHeight() * 0.50f), 6.5f);

        // Recessed walnut-bronze bezel + crisp inner top rim
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.16f));
        g.drawHorizontalLine (static_cast<int> (lb.getY() + 1.5f), lb.getX() + 6.0f, lb.getRight() - 6.0f);
        g.setColour (musicalTypingEnabled ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutRail.brighter (0.18f));
        g.drawRoundedRectangle (lb.reduced (0.5f), 6.5f, musicalTypingEnabled ? 1.6f : 1.15f);

        const double bpm = getBpm();
        const double posSec = juce::jmax (0.0, edit->getTransport().getPosition().inSeconds());
        const double totalBeats = posSec * (bpm / 60.0);
        const int bar  = static_cast<int> (std::floor (totalBeats / 4.0)) + 1;
        const int beat = (static_cast<int> (std::floor (totalBeats)) % 4) + 1;
        const int sub  = (static_cast<int> (std::floor (totalBeats * 4.0)) % 4) + 1;

        const juce::String barStr = juce::String (bar).paddedLeft ('0', 3)
                                  + "." + juce::String (beat)
                                  + "." + juce::String (sub);

        const int mins = static_cast<int> (posSec) / 60;
        const double secs = posSec - mins * 60.0;
        const juce::String timeStr = juce::String (mins).paddedLeft ('0', 2) + ":"
                                   + juce::String (secs, 1).paddedLeft ('0', 4);

        auto posZone = getLcdPosBounds();
        auto bpmZone = getLcdBpmBounds();
        auto keyZone = getLcdKeyBounds();

        // Crisp hairline dividers between the 3 LCD compartments
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.18f));
        g.drawVerticalLine (bpmZone.getX(), lb.getY() + 5.0f, lb.getBottom() - 5.0f);
        g.drawVerticalLine (keyZone.getX(), lb.getY() + 5.0f, lb.getBottom() - 5.0f);

        // Zone 1: BAR • BEAT + Time (Logic Pro 11 bold flagship LCD numerals!)
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.65f));
        g.setFont (TabLogicTheme::uiFont (7.0f, true));
        g.drawText ("BAR / BEAT", posZone.withHeight (10).reduced (4, 0), juce::Justification::centredLeft);
        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::lcdFont (16.5f));
        g.drawText (barStr, posZone.withTrimmedTop (7).withHeight (19).reduced (4, 0), juce::Justification::centredLeft);

        juce::String loopBadge;
        if (edit != nullptr && edit->getTransport().looping.get())
        {
            const auto lr = edit->getTransport().getLoopRange();
            if (lr.getLength().inSeconds() > 0.05)
            {
                const double spb = 4.0 * (60.0 / juce::jmax (20.0, bpm));
                const int lb1 = static_cast<int> (std::round (lr.getStart().inSeconds() / spb)) + 1;
                const int lb2 = static_cast<int> (std::round (lr.getEnd().inSeconds() / spb)) + 1;
                loopBadge = "[" + juce::String (lb1) + "-" + juce::String (lb2) + "]";
            }
        }
        g.setColour (loopBadge.isNotEmpty() ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream.withAlpha (0.85f));
        g.setFont (TabLogicTheme::lcdFont (8.6f));
        g.drawText (loopBadge.isNotEmpty() ? (timeStr + "  " + loopBadge) : timeStr,
                    posZone.withTrimmedTop (24).reduced (4, 0), juce::Justification::centredLeft, true);

        // Zone 2: TEMPO (drag / scroll / double-click!)
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.65f));
        g.setFont (TabLogicTheme::uiFont (7.0f, true));
        g.drawText ("TEMPO", bpmZone.withHeight (10), juce::Justification::centred);
        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::lcdFont (17.0f));
        g.drawText (juce::String (bpm, 1), bpmZone.withTrimmedTop (7).withHeight (19), juce::Justification::centred);
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.80f));
        g.setFont (TabLogicTheme::uiFont (7.8f, true));
        g.drawText ("BPM", bpmZone.withTrimmedTop (25), juce::Justification::centred);

        // Zone 3: KEY / LIVE TIME SIG + Live Hardware Sample Rate (48k / 96k)
        juce::String liveSigStr = "4/4";
        if (edit != nullptr)
        {
            const auto& sigRef = edit->tempoSequence.getTimeSigAt (edit->getTransport().getPosition());
            liveSigStr = juce::String (sigRef.numerator.get()) + "/" + juce::String (sigRef.denominator.get());
        }
        double activeSr = 48000.0;
        if (auto* dev = engine.getDeviceManager().deviceManager.getCurrentAudioDevice())
            if (dev->getCurrentSampleRate() > 8000.0) activeSr = dev->getCurrentSampleRate();
        const juce::String srTag = juce::String (activeSr / 1000.0, activeSr == 44100.0 ? 1 : 0) + "k";

        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.65f));
        g.setFont (TabLogicTheme::uiFont (7.2f, true));
        g.drawText (musicalTypingEnabled ? "TYPING" : ("KEY / " + srTag), keyZone.withHeight (10), juce::Justification::centred);
        g.setColour (musicalTypingEnabled ? TabLogicTheme::kAmberTape : TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::lcdFont (11.5f));
        g.drawText (musicalTypingEnabled ? ("C" + juce::String (musicalTypingOctave)) : liveSigStr,
                    keyZone.withTrimmedTop (9).withHeight (15), juce::Justification::centred);
        g.setColour (TabLogicTheme::kAmberCenter.withAlpha (0.92f));
        g.setFont (TabLogicTheme::uiFont (8.8f, true));
        g.drawText (musicalTypingEnabled ? "Cmd+K" : currentMusicalKey,
                    keyZone.withTrimmedTop (23), juce::Justification::centred, true);

        // Live Segmented Phosphor CPU Load Meter + Percentage tucked cleanly beside the LCD
        const int cpuX = lcdBounds.getRight() + 10;
        const int cpuLimit = tunerCard.getX() - 8;
        if (cpuLimit - cpuX >= 32)
        {
            const float cpuFrac = juce::jlimit (0.0f, 1.0f,
                static_cast<float> (engine.getDeviceManager().deviceManager.getCpuUsage()));
            const int cpuPct = juce::jlimit (0, 99, juce::roundToInt (cpuFrac * 100.0f));
            juce::Rectangle<float> cpuBox (static_cast<float> (cpuX), static_cast<float> (lcdBounds.getY() + 2),
                                           30.0f, static_cast<float> (lcdBounds.getHeight() - 4));
            g.setColour (juce::Colour (0xff110f0c));
            g.fillRoundedRectangle (cpuBox, 4.5f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.72f));
            g.drawRoundedRectangle (cpuBox, 4.5f, 0.85f);

            const int segs = 5;
            const int lit = juce::jmax (1, juce::roundToInt (cpuFrac * static_cast<float> (segs)));
            const float segW = cpuBox.getWidth() - 8.0f;
            for (int s = 0; s < segs; ++s)
            {
                const float sy = cpuBox.getY() + 3.0f + static_cast<float> (segs - 1 - s) * 3.8f;
                const juce::Colour sc = (s == 4) ? TabLogicTheme::kRecordRed
                                      : (s == 3) ? TabLogicTheme::kAmberTape
                                                 : juce::Colour (0xff66d687);
                g.setColour (s < lit ? sc : sc.withAlpha (0.14f));
                g.fillRoundedRectangle (cpuBox.getX() + 4.0f, sy, segW, 2.4f, 0.8f);
            }
            g.setColour (cpuPct >= 75 ? TabLogicTheme::kRecordRed : TabLogicTheme::kMutedCream.withAlpha (0.82f));
            g.setFont (TabLogicTheme::lcdFont (7.0f));
            g.drawText (juce::String (cpuPct) + "%", cpuBox.withTrimmedTop (22.0f).toNearestInt(), juce::Justification::centred);

            // Live Stereo Master Output Mini-Meter (L / R) right next to CPU when width permits!
            const int outX = cpuX + 34;
            if (cpuLimit - outX >= 28)
            {
                const float normL = juce::jlimit (0.0f, 1.0f, (masterMeterDbL + 48.0f) / 51.0f);
                const float normR = juce::jlimit (0.0f, 1.0f, (masterMeterDbR + 48.0f) / 51.0f);
                juce::Rectangle<float> outBox (static_cast<float> (outX), static_cast<float> (lcdBounds.getY() + 3),
                                               24.0f, static_cast<float> (lcdBounds.getHeight() - 6));
                g.setColour (TabLogicTheme::kForestBg.darker (0.28f));
                g.fillRoundedRectangle (outBox, 4.0f);
                g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.65f));
                g.drawRoundedRectangle (outBox, 4.0f, 0.8f);

                auto drawBar = [&] (float bx, float norm)
                {
                    const float barH = 19.0f;
                    const float barY = outBox.getY() + 3.0f;
                    g.setColour (juce::Colour (0xff0a0e0c));
                    g.fillRoundedRectangle (bx, barY, 5.5f, barH, 1.2f);
                    const float fillH = barH * norm;
                    if (fillH > 1.0f)
                    {
                        const juce::Colour mc = (norm > 0.92f) ? TabLogicTheme::kRecordRed
                                              : (norm > 0.75f) ? TabLogicTheme::kAmberTape
                                                               : juce::Colour (0xff5cd68d);
                        g.setColour (mc);
                        g.fillRoundedRectangle (bx, barY + barH - fillH, 5.5f, fillH, 1.2f);
                    }
                };
                drawBar (outBox.getX() + 5.0f,  normL);
                drawBar (outBox.getX() + 13.5f, normR);

                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.72f));
                g.setFont (TabLogicTheme::lcdFont (7.0f));
                g.drawText ("OUT", outBox.withTrimmedTop (22.0f).toNearestInt(), juce::Justification::centred);
            }
        }
    }

    // Subtle Option 1 Walnut-Bronze outer console rim around the main workspace
    {
        auto wsRim = getLocalBounds().withTrimmedTop (57).withTrimmedBottom (24).toFloat().reduced (3.0f);
        g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.45f));
        g.drawRoundedRectangle (wsRim, 10.0f, 1.2f);
    }

    // Logic Pro Bottom Dock Tab Strip (Piano Roll | Smart Controls | Mixer | MIDI | Plugins)
    if (activeBottomPane != BottomPane::None && ! dockHeaderBounds.isEmpty())
    {
        auto db = dockHeaderBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (db, 5.0f);
        g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.85f));
        g.drawRoundedRectangle (db.reduced (0.5f), 5.0f, 1.0f);

        static const char* kTabLabels[7] = { "MIDI", "Audio", "Smart", "Mixer", "Keys", "Master", "AI Studio" };
        static const BottomPane kTabPanes[7] = {
            BottomPane::PianoRoll, BottomPane::AudioEditor, BottomPane::SmartControls,
            BottomPane::Mixer, BottomPane::Play, BottomPane::Mastering, BottomPane::AiStudio
        };

        for (int i = 0; i < 7; ++i)
        {
            const auto& r = dockTabRects[static_cast<size_t> (i)];
            const bool isAct = (activeBottomPane == kTabPanes[i]);
            if (isAct)
            {
                g.setColour (TabLogicTheme::kHeaderBg);
                g.fillRoundedRectangle (r.toFloat().reduced (1.0f, 2.0f), 4.0f);
                g.setColour (TabLogicTheme::kAmberTape);
                g.fillRect (static_cast<float> (r.getX() + 6), static_cast<float> (r.getBottom() - 2),
                            static_cast<float> (r.getWidth() - 12), 2.0f);
            }
            g.setColour (isAct ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.78f));
            g.setFont (TabLogicTheme::uiFont (10.5f, isAct));
            g.drawText (kTabLabels[i], r, juce::Justification::centred);
        }
    }
}

void MainComponent::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (56).reduced (12, 8);
    const bool compact = getWidth() < 1180;

    // 1. Left Segmented Vector View Tray
    const int iconW = compact ? 30 : 34;
    const int leftTrayW = 6 * iconW + 5 * 3 + 8;
    leftTrayBounds = header.removeFromLeft (leftTrayW);
    auto lt = leftTrayBounds.reduced (4, 3);
    for (auto* b : { &inspToggleBtn, &editToggleBtn, &smartToggleBtn, &mixToggleBtn, &playToggleBtn, &aiToggleBtn })
    {
        b->setBounds (lt.removeFromLeft (iconW));
        lt.removeFromLeft (3);
    }

    // 2. Right clean utilities (Focus Modes: Write | Mix | Master + LL + Ref A/B + Tuner + Sync)
    saveSyncBtn.setBounds (header.removeFromRight (compact ? 50 : 58).reduced (0, 4));
    header.removeFromRight (5);
    samplesBtn.setBounds (header.removeFromRight (compact ? 56 : 64).reduced (0, 4));
    header.removeFromRight (5);
    refAbBtn.setBounds (header.removeFromRight (compact ? 50 : 56).reduced (0, 4));
    header.removeFromRight (5);
    lowLatencyBtn.setBounds (header.removeFromRight (compact ? 26 : 30).reduced (0, 4));
    header.removeFromRight (5);
    const int wWrite = compact ? 44 : 50;
    const int wMix   = compact ? 36 : 42;
    const int wMast  = compact ? 52 : 58;
    const int fmTotalW = wWrite + wMix + wMast + 6;
    focusTrayBounds = header.removeFromRight (fmTotalW).reduced (0, 2);
    auto ft = focusTrayBounds.reduced (3, 2);
    focusMasterBtn.setBounds (ft.removeFromRight (wMast));
    focusMixBtn.setBounds    (ft.removeFromRight (wMix));
    focusWriteBtn.setBounds  (ft);
    header.removeFromRight (8);
    tunerCard.setBounds (header.removeFromRight (compact ? 112 : 136).withHeight (38));
    header.removeFromRight (10);

    // 3. Center Hardware Transport Tray + 3-Zone Studio LCD (7 buttons: Rew | Play | Rec | Capture | Cycle | 1234 | Click)
    header.removeFromLeft (8);
    const int trW = compact ? 30 : 34;
    const int transTrayW = 7 * trW + 6 * 3 + 8;
    transportTrayBounds = header.removeFromLeft (transTrayW);
    auto tt = transportTrayBounds.reduced (4, 3);
    for (auto* b : { &rewindBtn, &playBtn, &recBtn, &captureMidiBtn, &cycleBtn, &countInBtn, &clickBtn })
    {
        b->setBounds (tt.removeFromLeft (trW));
        tt.removeFromLeft (3);
    }
    header.removeFromLeft (10);

    lcdBounds = header.withSizeKeepingCentre (juce::jlimit (220, 340, header.getWidth()), 40);

    // 4. Bottom status bar with clickable Quick Command Palette, AI Voice Copilot & Live Blue J.A.R.V.I.S. Orb
    auto footer = area.removeFromBottom (26).reduced (12, 2);
    shortcutHintLabel.setBounds (footer.removeFromRight (juce::jmin (380, footer.getWidth() * 34 / 100)));
    footer.removeFromRight (6);
    cmdPaletteBtn.setBounds (footer.removeFromRight (156).reduced (0, 1));
    footer.removeFromRight (6);
    quickAiBtn.setBounds (footer.removeFromRight (114).reduced (0, 1));
    footer.removeFromRight (5);
    jarvisOrb.setBounds (footer.removeFromRight (24).withSizeKeepingCentre (24, 24));
    footer.removeFromRight (6);
    mixWatchdogBtn.setBounds (footer.removeFromRight (88).reduced (0, 1));
    footer.removeFromRight (6);
    if (jarvisStatusBtn.isVisible())
    {
        jarvisStatusBtn.setBounds (footer.removeFromRight (juce::jmin (260, footer.getWidth() / 2)).reduced (0, 1));
        footer.removeFromRight (6);
    }
    syncStatusLabel.setBounds (footer);

    // 5. Main Split Workspace
    auto workspace = area.reduced (10, 8);
    if (showInspector)
    {
        const int inspW = compact ? 224 : 248;
        inspectorView->setBounds (workspace.removeFromLeft (inspW));
        workspace.removeFromLeft (8);
    }
    if (sampleBrowserVisible && sampleBrowserView != nullptr)
    {
        const int sbW = compact ? 290 : 340;
        sampleBrowserView->setBounds (workspace.removeFromRight (sbW));
        workspace.removeFromRight (8);
    }

    if (activeBottomPane == BottomPane::None)
    {
        timelineView->setBounds (workspace);
        dockHeaderBounds = {};
    }
    else
    {
        const int totalH = workspace.getHeight();
        const int dockH  = juce::jlimit (200, juce::jmax (210, totalH - 170),
                                         static_cast<int> (static_cast<float> (totalH) * bottomDockRatio));
        auto dockArea = workspace.removeFromBottom (dockH);
        dockSplitter.setBounds (workspace.removeFromBottom (8));
        timelineView->setBounds (workspace);

        dockHeaderBounds = dockArea.removeFromTop (26);
        auto dh = dockHeaderBounds.reduced (6, 2);
        dockHideBtn.setBounds (dh.removeFromRight (26));
        dh.removeFromRight (6);

        // Compute 7 sleek clickable tab bounds on left of dock header
        static const int kTabWidths[7] = { 50, 54, 54, 54, 48, 60, 74 };
        for (int i = 0; i < 7; ++i)
        {
            dockTabRects[static_cast<size_t> (i)] = dh.removeFromLeft (kTabWidths[i]);
            dh.removeFromLeft (3);
        }
        dockTitleLabel.setJustificationType (juce::Justification::centredRight);
        dockTitleLabel.setBounds (dh);

        dockArea.removeFromTop (4);
        pianoRollView->setBounds (dockArea);
        if (audioEditorView) audioEditorView->setBounds (dockArea);
        smartControlsView->setBounds (dockArea);
        mixerView->setBounds (dockArea);
        midiControlView->setBounds (dockArea);
        pluginHostView->setBounds (dockArea);
        if (masteringSuiteView) masteringSuiteView->setBounds (dockArea);
        if (aiAssistantView) aiAssistantView->setBounds (dockArea);
    }

    if (quickCopilotBar != nullptr)
    {
        const int cw = juce::jmin (680, getWidth() - 40);
        quickCopilotBar->setBounds ((getWidth() - cw) / 2, getHeight() - 134, cw, 100);
        if (quickCopilotBar->isVisible())
            quickCopilotBar->toFront (false);
    }
    if (welcomeOverlay != nullptr)
        welcomeOverlay->setBounds (getLocalBounds());
}

void MainComponent::loadVisualAuditSession()
{
    if (edit == nullptr) return;
    if (welcomeOverlay != nullptr) welcomeOverlay->setVisible (false);

    // Create realistic multi-track Logic-style project (Guitar Lead, Guitar Rhythm, Acoustic, Keys, Pads) with real audio WAVs + MIDI!
    auto tmpDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("prosody_visual_audit");
    tmpDir.createDirectory();
    auto writeRichAudio = [&] (const juce::String& fn, double baseFreq, float modRate) -> juce::File
    {
        auto f = tmpDir.getChildFile (fn);
        const double sr = 44100.0;
        const int n = static_cast<int> (sr * 8.0);
        juce::AudioBuffer<float> buf (2, n);
        for (int i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const double beatPos = std::fmod (t * 2.0, 1.0);
            const float strumEnv = static_cast<float> (std::exp (-beatPos * 4.5));
            const float swell = 0.35f + 0.65f * static_cast<float> (0.5 + 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * modRate * t));
            const float sig = strumEnv * swell * 0.78f * static_cast<float> (
                0.6 * std::sin (2.0 * juce::MathConstants<double>::pi * baseFreq * t)
                + 0.3 * std::sin (2.0 * juce::MathConstants<double>::pi * baseFreq * 1.5 * t)
                + 0.18 * std::sin (2.0 * juce::MathConstants<double>::pi * baseFreq * 2.01 * t));
            buf.setSample (0, i, sig);
            buf.setSample (1, i, sig * 0.92f);
        }
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
        if (os != nullptr)
            if (auto w = fmt.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (16)))
                w->writeFromAudioSampleBuffer (buf, 0, n);
        return f;
    };

    const auto wav1 = writeRichAudio ("Guitar_Mesa_Lead.wav",   196.0, 0.35f);
    const auto wav2 = writeRichAudio ("Guitar_Morgan.wav",      246.9, 0.52f);
    const auto wav3 = writeRichAudio ("Acoustic_Strum.wav",     329.6, 0.75f);

    NewTrackSpec audSpec;
    audSpec.kind = NewTrackSpec::Kind::Audio;
    audSpec.count = 3;
    audSpec.namePrefix = "Guitar";
    TabLogicTrackFactory::createTracks (*edit, audSpec);

    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (tracks.size() >= 5)
    {
        tracks[0]->setName ("Labs - Pads");
        tracks[1]->setName ("Guitar - Mesa - Lead");
        tracks[2]->setName ("Guitar - Morgan");
        tracks[3]->setName ("Guitar - Tone King");
        tracks[4]->setName ("Acoustic");

        tracks[0]->state.setProperty ("tabLogicColour", 0, nullptr);
        tracks[1]->state.setProperty ("tabLogicColour", 8, nullptr);
        tracks[2]->state.setProperty ("tabLogicColour", 8, nullptr);
        tracks[3]->state.setProperty ("tabLogicColour", 8, nullptr);
        tracks[4]->state.setProperty ("tabLogicColour", 3, nullptr);

        if (auto mc = tracks[0]->insertMIDIClip ("Labs - Pads Region",
            { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (8.0) }, nullptr))
        {
            const int notes[6] = { 55, 59, 62, 67, 64, 60 };
            for (int k = 0; k < 6; ++k)
                mc->getSequence().addNote (notes[k], te::BeatPosition::fromBeats (k * 1.5),
                                           te::BeatDuration::fromBeats (1.25), 72 + k * 9, 0, nullptr);
        }
        te::insertWaveClip (*tracks[1], "Guitar - Mesa#01", wav1,
            { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (8.0) }, {} }, te::DeleteExistingClips::no);
        te::insertWaveClip (*tracks[2], "Guitar - Morgan: Comp A", wav2,
            { { te::TimePosition::fromSeconds (0.5), te::TimePosition::fromSeconds (8.5) }, {} }, te::DeleteExistingClips::no);
        te::insertWaveClip (*tracks[3], "Guitar - Tone King: Comp A", wav2,
            { { te::TimePosition::fromSeconds (0.5), te::TimePosition::fromSeconds (8.2) }, {} }, te::DeleteExistingClips::no);
        te::insertWaveClip (*tracks[4], "Acoustic: Take 2", wav3,
            { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (8.0) }, {} }, te::DeleteExistingClips::no);
    }

    selectTrack (0);
    setBottomPane (BottomPane::PianoRoll);
    inspectorView->refreshFromEdit();
    timelineView->repaint();
    pianoRollView->repaint();
}

//==============================================================================
void MainComponent::showStudioRemoteInfoDialog()
{
    const auto url = StudioRemoteServer::getLocalLanUrl (studioRemoteServer.getPort());
    const juce::String status = studioRemoteServer.isRunning()
        ? ("Prosody Studio Remote Server is LIVE on:\n\n" + url
           + "\n\nOpen the Prosody Remote app on your Samsung Galaxy Tab or Fold, "
           + "tap the 'STUDIO DAW' tab at the top, and connect to this address "
           + "(or USB: http://127.0.0.1:8766).\n\n"
           + "Controls:\n"
           + "- Full Touch Mixer (Magnetic 0 dB Faders, M/S/R/I, Pan, Bus 1-2 Sends, Master, Live Meters)\n"
           + "- Logic-Style Touch MIDI Editor (Draw/Move/Resize/Erase, Velocity Lane, Quantize, Piano Preview)\n"
           + "- Transport, Capture MIDI & Undo/Redo")
        : "Studio Remote Server could not bind port 8766 (another instance may already be running).";

    juce::SystemClipboard::copyTextToClipboard (url);
    syncStatusLabel.setText ("Studio Remote URL copied: " + url, juce::dontSendNotification);
    juce::AlertWindow::showMessageBoxAsync (
        juce::MessageBoxIconType::InfoIcon,
        "Prosody Studio Remote (Tablet DAW Control)",
        status + "\n\n(Address copied to clipboard)");
}

void MainComponent::publishStudioRemoteSnapshot()
{
    if (edit == nullptr) return;

    StudioRemoteServer::StateSnapshot snap;
    snap.songTitle = currentSongName;
    snap.songKey = currentMusicalKey;
    snap.bpm = getBpm();
    snap.manifestStemType = edit->state.getProperty ("argusStemType", "stem").toString();
    snap.undeclaredDifferences = static_cast<int> (edit->state.getProperty ("argusUndeclaredDiffs", 0));
    const auto argusWarnStr = edit->state.getProperty ("argusWarnings", "").toString();
    if (argusWarnStr.isNotEmpty())
        for (const auto& wl : juce::StringArray::fromLines (argusWarnStr))
            if (wl.trim().isNotEmpty())
                snap.manifestWarnings.add (wl.trim());

    auto& transport = edit->getTransport();
    snap.playing = transport.isPlaying();
    snap.recording = transport.isRecording();
    snap.looping = transport.looping.get();
    if (auto* metro = TabLogicClick::getOrCreateMetronome (*edit))
        snap.clickOn = metro->isClickEnabled();
    snap.countInOn = isCountInEnabled();

    const auto pos = transport.getPosition();
    const auto& ts = edit->tempoSequence;
    const double posBeats = ts.toBeats (pos).inBeats();
    snap.playheadBeat = juce::jmax (0.0, posBeats);
    const int totalBeatsInt = static_cast<int> (std::floor (snap.playheadBeat));
    snap.bar = (totalBeatsInt / 4) + 1;
    snap.beat = (totalBeatsInt % 4) + 1;

    auto normPeak = [] (float db) -> float
    {
        return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
    };

    if (auto mv = edit->getMasterVolumePlugin())
    {
        snap.masterVolDb = mv->getVolumeDb();
        snap.masterMute = (mv->getVolumeDb() <= -59.5f);
    }
    snap.masterPeakL = normPeak (masterMeterDbL);
    snap.masterPeakR = normPeak (masterMeterDbR);
    snap.masterMono    = ProsodyProStudio::isMasterMono (*edit);
    snap.masterDim     = ProsodyProStudio::isMasterDim (*edit);
    snap.activeMixSnap = ProsodyMixSnapshots::getActiveSlot (*edit);
    snap.jarvisActive  = jarvisOrb.isActive();

    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    snap.selectedTrackIdx = juce::jlimit (0, juce::jmax (0, tracks.size() - 1), selectedTrackIdx);

    snap.tracks.reserve (static_cast<size_t> (tracks.size()));
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* t = tracks[i];
        if (t == nullptr) continue;
        StudioRemoteServer::TrackSnap tsSnap;
        tsSnap.index = i;
        tsSnap.name = t->getName().isNotEmpty() ? t->getName() : ("Track " + juce::String (i + 1));
        const auto col = TabLogicTheme::colourForTrack (*t, i);
        tsSnap.colourHex = "#" + col.toDisplayString (false);
        tsSnap.iconKey = ProsodyTrackIcons::infoFor (ProsodyTrackIcons::resolveIconForTrack (*t)).key;
        tsSnap.isMidi = ! TabLogicPluginSlots::isAudioTrack (*t);
        if (auto* vp = t->getVolumePlugin())
        {
            tsSnap.volDb = vp->getVolumeDb();
            tsSnap.pan = vp->getPan();
        }
        tsSnap.mute = t->isMuted (false);
        tsSnap.solo = t->isSolo (false);
        tsSnap.recArm = TabLogicAudioRecording::isTrackArmed (*edit, *t);
        tsSnap.inputMon = static_cast<bool> (t->state.getProperty ("inputMonitoring", false));

        const auto sends = TrackSendsState::loadFromTrack (*t);
        if (sends.slots[0].enabled) tsSnap.send1Db = static_cast<float> (sends.slots[0].gainDb);
        if (sends.slots[1].enabled) tsSnap.send2Db = static_cast<float> (sends.slots[1].gainDb);

        auto* pq = TabLogicPluginSlots::getTrackProQ4 (*t);
        const auto revEq = RevampEqState::loadFromTrack (*t);
        tsSnap.eqOn = (pq != nullptr ? pq->isEnabled() : revEq.enabled);
        auto fxs = TabLogicPluginSlots::getTrackAudioFx (*t);
        tsSnap.fxCount = fxs.size();
        bool anyFxOn = false;
        for (auto* fx : fxs)
            if (fx != nullptr && fx->isEnabled()) { anyFxOn = true; break; }
        tsSnap.fxOn = anyFxOn;
        tsSnap.stackName = t->state.getProperty ("summingStackName", "").toString();
        tsSnap.groupIdx  = ProsodyTrackGroups::getTrackGroup (*t);
        tsSnap.eqJson    = revEq.toJson();

        if (auto* lm = t->getLevelMeterPlugin())
        {
            auto& clientPtr = remoteTrackMeters[&lm->measurer];
            if (clientPtr == nullptr)
            {
                clientPtr = std::make_unique<te::LevelMeasurer::Client>();
                lm->measurer.addClient (*clientPtr);
            }
            const float dbL = clientPtr->getAndClearAudioLevel (0).dB;
            const float dbR = clientPtr->getAndClearAudioLevel (1).dB;
            tsSnap.peak = normPeak (juce::jmax (dbL, dbR));
        }

        snap.tracks.push_back (std::move (tsSnap));
    }

    // Selected track MIDI Piano Roll clip snapshot
    if (snap.selectedTrackIdx >= 0 && snap.selectedTrackIdx < tracks.size())
    {
        auto* selTrack = tracks[snap.selectedTrackIdx];
        te::MidiClip* activeClip = nullptr;
        if (pianoRollView != nullptr)
            activeClip = pianoRollView->getExistingMidiClip();
        if (activeClip == nullptr && selTrack != nullptr)
        {
            for (auto* c : selTrack->getClips())
                if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                {
                    activeClip = mc;
                    break;
                }
        }
        if (activeClip != nullptr)
        {
            snap.clipName = activeClip->getName();
            snap.clipStartBeat = activeClip->getStartBeat().inBeats();
            snap.clipLenBeats = juce::jmax (4.0, activeClip->getLengthInBeats().inBeats());
            const auto& notes = activeClip->getSequence().getNotes();
            const int maxSend = juce::jmin (notes.size(), 256);
            snap.notes.reserve (static_cast<size_t> (maxSend));
            for (int ni = 0; ni < maxSend; ++ni)
            {
                if (auto* n = notes[ni])
                {
                    StudioRemoteServer::NoteSnap ns;
                    ns.index = ni;
                    ns.pitch = n->getNoteNumber();
                    ns.start = n->getStartBeat().inBeats();
                    ns.len = n->getLengthBeats().inBeats();
                    ns.vel = n->getVelocity();
                    snap.notes.push_back (ns);
                }
            }
        }
    }

    studioRemoteServer.updateSnapshot (snap);
}

void MainComponent::handleStudioRemoteCommand (const StudioRemoteServer::ParsedCommand& pc)
{
    if (edit == nullptr) return;
    const auto& cmd = pc.cmd;
    auto tracks = TrackSendsState::getMusicalTracks (*edit);

    auto getTrack = [&] (int idx) -> te::AudioTrack*
    {
        if (idx >= 0 && idx < tracks.size()) return tracks[idx];
        return nullptr;
    };

    auto getOrCreateSelectedMidiClip = [&] () -> te::MidiClip*
    {
        if (selectedTrackIdx < 0 || selectedTrackIdx >= tracks.size()) return nullptr;
        auto* t = tracks[selectedTrackIdx];
        if (t == nullptr) return nullptr;
        if (pianoRollView != nullptr)
            if (auto* mc = pianoRollView->getExistingMidiClip())
                return mc;
        for (auto* c : t->getClips())
            if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                return mc;
        const double beatSec = 60.0 / juce::jmax (20.0, getBpm());
        auto created = t->insertMIDIClip (t->getName() + " Region",
            { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (beatSec * 16.0) }, nullptr);
        return created.get();
    };

    bool mixDirty = false;
    bool editorDirty = false;

    if (cmd == "play")        { onPlayToggle(); }
    else if (cmd == "stop")   { edit->getTransport().stop (false, false); updateToolbarStates(); }
    else if (cmd == "rec")    { onRecordToggle(); }
    else if (cmd == "rewind") { onRewindToStart(); }
    else if (cmd == "loop")   { toggleCycle(); }
    else if (cmd == "click")  { toggleClick(); }
    else if (cmd == "countin"){ toggleCountIn(); }
    else if (cmd == "bpm")    { setBpm (juce::jlimit (30.0, 280.0, pc.a.getDoubleValue())); }
    else if (cmd == "seek")
    {
        const double b = juce::jmax (0.0, pc.a.getDoubleValue());
        edit->getTransport().setPosition (edit->tempoSequence.toTime (te::BeatPosition::fromBeats (b)));
    }
    else if (cmd == "undo")        { edit->getUndoManager().undo(); mixDirty = true; editorDirty = true; }
    else if (cmd == "redo")        { edit->getUndoManager().redo(); mixDirty = true; editorDirty = true; }
    else if (cmd == "captureMidi") { captureRecentMidiNotes(); editorDirty = true; }
    else if (cmd == "mono")
    {
        ProsodyProStudio::setMasterMono (*edit, ! ProsodyProStudio::isMasterMono (*edit));
        mixDirty = true;
    }
    else if (cmd == "dim")
    {
        ProsodyProStudio::setMasterDim (*edit, ! ProsodyProStudio::isMasterDim (*edit));
        mixDirty = true;
    }
    else if (cmd == "mixSnap")
    {
        const int sl = juce::jlimit (0, 2, pc.a.getIntValue());
        syncStatusLabel.setText (ProsodyMixSnapshots::recallSnapshot (*edit, sl), juce::dontSendNotification);
        mixDirty = true;
    }
    else if (cmd == "migrate_logic")
    {
        const bool autoGo = ! pc.b.equalsIgnoreCase ("manual");
        triggerJarvisLogicMigration (pc.a, autoGo);
        return;
    }
    else if (cmd == "sel")
    {
        const int idx = pc.a.getIntValue();
        if (idx >= 0 && idx < tracks.size())
            selectTrack (idx);
    }
    else if (cmd == "tvol")
    {
        if (auto* t = getTrack (pc.a.getIntValue()))
            if (auto* vp = t->getVolumePlugin())
            {
                vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, pc.b.getFloatValue()));
                mixDirty = true;
            }
    }
    else if (cmd == "tpan")
    {
        if (auto* t = getTrack (pc.a.getIntValue()))
            if (auto* vp = t->getVolumePlugin())
            {
                vp->setPan (juce::jlimit (-1.0f, 1.0f, pc.b.getFloatValue()));
                mixDirty = true;
            }
    }
    else if (cmd == "tmute")
    {
        if (auto* t = getTrack (pc.a.getIntValue()))
        {
            t->setMute (! t->isMuted (false));
            mixDirty = true;
        }
    }
    else if (cmd == "tsolo")
    {
        if (auto* t = getTrack (pc.a.getIntValue()))
        {
            t->setSolo (! t->isSolo (false));
            mixDirty = true;
        }
    }
    else if (cmd == "tarm")
    {
        if (auto* t = getTrack (pc.a.getIntValue()))
        {
            const bool next = ! TabLogicAudioRecording::isTrackArmed (*edit, *t);
            TabLogicAudioRecording::setTrackArmed (*edit, *t, next);
            mixDirty = true;
        }
    }
    else if (cmd == "tmon")
    {
        if (auto* t = getTrack (pc.a.getIntValue()))
        {
            const bool next = ! static_cast<bool> (t->state.getProperty ("inputMonitoring", false));
            t->state.setProperty ("inputMonitoring", next, nullptr);
            if (auto* ctx = edit->getCurrentPlaybackContext())
                for (auto* inInst : ctx->getAllInputs())
                    if (inInst->getTargets().contains (t->itemID))
                        inInst->getInputDevice().setMonitorMode (next ? te::InputDevice::MonitorMode::on
                                                                      : te::InputDevice::MonitorMode::automatic);
            mixDirty = true;
        }
    }
    else if (cmd == "tsend")
    {
        if (auto* t = getTrack (pc.a.getIntValue()))
        {
            const int slot = juce::jlimit (0, 1, pc.b.getIntValue());
            const double db = juce::jlimit (-60.0, 6.0, pc.d.getDoubleValue());
            auto s = TrackSendsState::loadFromTrack (*t);
            s.slots[static_cast<size_t> (slot)].busIndex = slot;
            s.slots[static_cast<size_t> (slot)].busName = TrackSendsState::defaultBusName (slot);
            s.slots[static_cast<size_t> (slot)].gainDb = db;
            s.slots[static_cast<size_t> (slot)].enabled = (db > -59.5);
            TrackSendsState::saveToTrack (*t, s);
            TrackSendsState::syncTrackAuxSends (*edit, *t, s);
            mixDirty = true;
        }
    }
    else if (cmd == "teq")
    {
        if (auto* t = getTrack (pc.a.getIntValue()))
        {
            if (auto* pq = TabLogicPluginSlots::getTrackProQ4 (*t))
            {
                pq->setEnabled (! pq->isEnabled());
            }
            else
            {
                auto revEq = RevampEqState::loadFromTrack (*t);
                revEq.enabled = ! revEq.enabled;
                RevampEqState::saveToTrack (*t, revEq);
            }
            mixDirty = true;
        }
    }
    else if (cmd == "tfx")
    {
        if (auto* t = getTrack (pc.a.getIntValue()))
        {
            auto fxs = TabLogicPluginSlots::getTrackAudioFx (*t);
            if (! fxs.isEmpty())
            {
                bool anyEnabled = false;
                for (auto* fx : fxs)
                    if (fx != nullptr && fx->isEnabled()) { anyEnabled = true; break; }
                const bool targetState = ! anyEnabled;
                for (auto* fx : fxs)
                    if (fx != nullptr) fx->setEnabled (targetState);
                mixDirty = true;
            }
        }
    }
    else if (cmd == "mvol")
    {
        if (auto mv = edit->getMasterVolumePlugin())
        {
            mv->setVolumeDb (juce::jlimit (-60.0f, 6.0f, pc.a.getFloatValue()));
            mixDirty = true;
        }
    }
    else if (cmd == "mmute")
    {
        if (auto mv = edit->getMasterVolumePlugin())
        {
            const bool currentlyMuted = (mv->getVolumeDb() <= -59.5f);
            mv->setVolumeDb (currentlyMuted ? 0.0f : -60.0f);
            mixDirty = true;
        }
    }
    else if (cmd == "noteAdd")
    {
        if (auto* mc = getOrCreateSelectedMidiClip())
        {
            const int pitch = juce::jlimit (24, 108, pc.a.getIntValue());
            const double start = juce::jmax (0.0, pc.b.getDoubleValue());
            const double len = juce::jlimit (0.125, 16.0, pc.d.getDoubleValue() > 0.0 ? pc.d.getDoubleValue() : 0.5);
            const int vel = juce::jlimit (1, 127, pc.e.getIntValue() > 0 ? pc.e.getIntValue() : 100);
            mc->getSequence().addNote (pitch, te::BeatPosition::fromBeats (start),
                                       te::BeatDuration::fromBeats (len), vel, 0, &edit->getUndoManager());
            if (pianoRollView != nullptr)
            {
                pianoRollView->auditionNoteOn (pitch, vel);
                juce::Component::SafePointer<PianoRollView> safePr (pianoRollView.get());
                juce::Timer::callAfterDelay (200, [safePr, pitch] { if (safePr != nullptr) safePr->auditionNoteOff (pitch); });
            }
            editorDirty = true;
        }
    }
    else if (cmd == "noteMove")
    {
        if (auto* mc = getOrCreateSelectedMidiClip())
        {
            const int ni = pc.a.getIntValue();
            auto& notes = mc->getSequence().getNotes();
            if (ni >= 0 && ni < notes.size())
            {
                auto* n = notes[ni];
                const int pitch = juce::jlimit (24, 108, pc.b.getIntValue());
                const double start = juce::jmax (0.0, pc.d.getDoubleValue());
                n->setNoteNumber (pitch, &edit->getUndoManager());
                n->setStartAndLength (te::BeatPosition::fromBeats (start), n->getLengthBeats(), &edit->getUndoManager());
                editorDirty = true;
            }
        }
    }
    else if (cmd == "noteResize")
    {
        if (auto* mc = getOrCreateSelectedMidiClip())
        {
            const int ni = pc.a.getIntValue();
            auto& notes = mc->getSequence().getNotes();
            if (ni >= 0 && ni < notes.size())
            {
                auto* n = notes[ni];
                const double len = juce::jlimit (0.125, 16.0, pc.b.getDoubleValue());
                n->setStartAndLength (n->getStartBeat(), te::BeatDuration::fromBeats (len), &edit->getUndoManager());
                editorDirty = true;
            }
        }
    }
    else if (cmd == "noteVel")
    {
        if (auto* mc = getOrCreateSelectedMidiClip())
        {
            const int ni = pc.a.getIntValue();
            auto& notes = mc->getSequence().getNotes();
            if (ni >= 0 && ni < notes.size())
            {
                notes[ni]->setVelocity (juce::jlimit (1, 127, pc.b.getIntValue()), &edit->getUndoManager());
                editorDirty = true;
            }
        }
    }
    else if (cmd == "noteDel")
    {
        if (auto* mc = getOrCreateSelectedMidiClip())
        {
            const int ni = pc.a.getIntValue();
            auto& notes = mc->getSequence().getNotes();
            if (ni >= 0 && ni < notes.size())
            {
                mc->getSequence().removeNote (*notes[ni], &edit->getUndoManager());
                editorDirty = true;
            }
        }
    }
    else if (cmd == "quantize")
    {
        if (auto* mc = getOrCreateSelectedMidiClip())
        {
            const double grid = juce::jlimit (0.125, 2.0, pc.a.getDoubleValue() > 0.0 ? pc.a.getDoubleValue() : 0.25);
            for (auto* n : mc->getSequence().getNotes())
            {
                const double snapped = std::round (n->getStartBeat().inBeats() / grid) * grid;
                n->setStartAndLength (te::BeatPosition::fromBeats (juce::jmax (0.0, snapped)),
                                      n->getLengthBeats(), &edit->getUndoManager());
            }
            editorDirty = true;
        }
    }
    else if (cmd == "transpose")
    {
        if (pianoRollView != nullptr)
        {
            pianoRollView->transposeSelection (pc.a.getIntValue());
            editorDirty = true;
        }
    }
    else if (cmd == "legato")
    {
        if (pianoRollView != nullptr)
        {
            pianoRollView->applyForceLegato();
            editorDirty = true;
        }
    }
    else if (cmd == "humanize")
    {
        if (pianoRollView != nullptr)
        {
            pianoRollView->applyHumanizeVelocity();
            editorDirty = true;
        }
    }
    else if (cmd == "previewNote")
    {
        if (pianoRollView != nullptr)
        {
            const int pitch = juce::jlimit (24, 108, pc.a.getIntValue());
            const int vel = juce::jlimit (1, 127, pc.b.getIntValue() > 0 ? pc.b.getIntValue() : 104);
            pianoRollView->auditionNoteOn (pitch, vel);
            juce::Component::SafePointer<PianoRollView> safePr (pianoRollView.get());
            juce::Timer::callAfterDelay (240, [safePr, pitch] { if (safePr != nullptr) safePr->auditionNoteOff (pitch); });
        }
    }

    if (mixDirty)
    {
        if (inspectorView != nullptr) inspectorView->refreshFromEdit();
        if (mixerView != nullptr && activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
        if (timelineView != nullptr) timelineView->repaint();
    }
    if (editorDirty)
    {
        if (pianoRollView != nullptr) pianoRollView->repaint();
        if (timelineView != nullptr) timelineView->repaint();
    }
    publishStudioRemoteSnapshot();
}

void MainComponent::handleTouchLanMixImport (const juce::String& jsonBody)
{
    if (edit == nullptr) return;
    const auto parsed = juce::JSON::parse (jsonBody);
    if (! parsed.isObject()) return;

    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    int updated = 0;
    if (auto* arr = parsed.getProperty ("tracks", {}).getArray())
    {
        for (int i = 0; i < arr->size(); ++i)
        {
            const auto& item = (*arr)[i];
            const int idx = static_cast<int> (item.getProperty ("index", i));
            te::AudioTrack* tr = (idx >= 0 && idx < tracks.size()) ? tracks[idx] : nullptr;
            if (tr == nullptr)
            {
                const auto nm = item.getProperty ("name", "").toString();
                for (auto* cand : tracks)
                    if (cand != nullptr && cand->getName().equalsIgnoreCase (nm)) { tr = cand; break; }
            }
            if (tr == nullptr) continue;

            if (auto* vp = tr->getVolumePlugin())
            {
                if (item.hasProperty ("volDb")) vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, static_cast<float> (item.getProperty ("volDb", 0.0))));
                if (item.hasProperty ("pan"))   vp->setPan (juce::jlimit (-1.0f, 1.0f, static_cast<float> (item.getProperty ("pan", 0.0))));
            }
            if (item.hasProperty ("mute")) tr->setMute (static_cast<bool> (item.getProperty ("mute", false)));
            if (item.hasProperty ("solo")) tr->setSolo (static_cast<bool> (item.getProperty ("solo", false)));
            if (item.hasProperty ("send1Db") || item.hasProperty ("send2Db"))
            {
                auto s = TrackSendsState::loadFromTrack (*tr);
                if (item.hasProperty ("send1Db"))
                {
                    const double db = juce::jlimit (-60.0, 6.0, static_cast<double> (item.getProperty ("send1Db", -60.0)));
                    s.slots[0].busIndex = 0; s.slots[0].busName = TrackSendsState::defaultBusName (0);
                    s.slots[0].gainDb = db;  s.slots[0].enabled = (db > -59.5);
                }
                if (item.hasProperty ("send2Db"))
                {
                    const double db = juce::jlimit (-60.0, 6.0, static_cast<double> (item.getProperty ("send2Db", -60.0)));
                    s.slots[1].busIndex = 1; s.slots[1].busName = TrackSendsState::defaultBusName (1);
                    s.slots[1].gainDb = db;  s.slots[1].enabled = (db > -59.5);
                }
                TrackSendsState::saveToTrack (*tr, s);
                TrackSendsState::syncTrackAuxSends (*edit, *tr, s);
            }
            if (item.hasProperty ("eq") && item.getProperty ("eq", {}).isObject())
                RevampEqState::saveToTrack (*tr, RevampEqState::fromJson (item.getProperty ("eq", {})));
            ++updated;
        }
    }

    if (parsed.hasProperty ("masterVolDb"))
        if (auto mv = edit->getMasterVolumePlugin())
            mv->setVolumeDb (juce::jlimit (-60.0f, 6.0f, static_cast<float> (parsed.getProperty ("masterVolDb", 0.0))));

    if (inspectorView != nullptr) inspectorView->refreshFromEdit();
    if (mixerView != nullptr && activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips();
    if (timelineView != nullptr) timelineView->repaint();
    publishStudioRemoteSnapshot();
    syncStatusLabel.setText ("Prosody Touch Wi-Fi Sync: applied mix & 7-band EQ to " + juce::String (updated) + " track(s)!",
                             juce::dontSendNotification);
}
