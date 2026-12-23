#include "MainComponent.h"
#include "SessionSync.h"
#include "SampleProject.h"
#include "EqWindow.h"

#include <array>
#include <cmath>

namespace
{
    enum MenuCmd
    {
        // File
        kFileNewTrack = 100,
        kFileImportMedia,
        kFileBounceWav,
        kFileSaveSync,
        kFilePullMix,
        kFileRevealSync,
        kFileAudioSettings,
        // Edit
        kEditUndo = 200,
        kEditRedo,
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
        kTrackToggleMute,
        kTrackToggleSolo,
        kTrackLoopClip,
        kTrackDuplicateClip,
        kTrackDeleteClip,
        kTrackOpenEq,
        kTrackOpenPluginGui,
        kTrackClearPlugins,
        // View
        kViewToggleInspector = 400,
        kViewToggleEditor,
        kViewToggleSmartControls,
        kViewToggleMixer,
        kViewTogglePlay,
        kViewTogglePlugins,
        kViewToggleLibrary,
        kViewToggleAutomation,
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
        kTransBpmUp,
        kTransBpmDown,
        // Plugins
        kPlugQuickSearch = 600,
        kPlugBrowse,
        kPlugScan,
        kPlugOpenGui,
        kPlugSaveState,
        kPlugLoadState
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

    engine.getDeviceManager().initialise (2, 2);

    auto editFile = syncRootDir.getChildFile (currentSongName + ".lukedaw")
                        .getChildFile ("mac_project.tracktionedit");
    editFile.getParentDirectory().createDirectory();

    edit = editFile.existsAsFile()
               ? te::loadEditFromFile (engine, editFile)
               : te::createEmptyEdit (engine, editFile);

    if (te::getAudioTracks (*edit).isEmpty())
        SampleProject::populate (*edit);

    // Default 4-bar Cycle loop range ready to toggle with 'C'
    const double initBpm = juce::jmax (20.0, edit->tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
    edit->getTransport().setLoopRange ({ te::TimePosition::fromSeconds (0.0),
                                         te::TimePosition::fromSeconds (16.0 * (60.0 / initBpm)) });
    edit->getTransport().ensureContextAllocated();

    // Tap live audio input into TunerCard (output channels are explicitly zeroed!)
    engine.getDeviceManager().deviceManager.addAudioCallback (this);

    // Build all Logic Pro workspace panes
    inspectorView     = std::make_unique<InspectorView> (*edit);
    timelineView      = std::make_unique<TimelineView> (*edit);
    pianoRollView     = std::make_unique<PianoRollView> (*edit);
    smartControlsView = std::make_unique<SmartControlsView> (*edit);
    mixerView         = std::make_unique<MixerView> (*edit);
    playView          = std::make_unique<PlayView> (*edit);
    pluginHostView    = std::make_unique<PluginHostView> (engine, *edit);
    libraryView       = std::make_unique<LibraryView> (syncRootDir);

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
    inspectorView->onAddTrack          = [this] { addNewTrack(); };
    inspectorView->onMixChanged        = [this] { if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips(); smartControlsView->refreshTargets(); timelineView->repaint(); routeMidiInputsToSelectedTrack(); };

    timelineView->onTrackSelected      = [this] (int idx) { selectTrack (idx); };
    timelineView->onOpenClipInEditor   = [this] (int idx) { selectTrack (idx); setBottomPane (BottomPane::PianoRoll); };
    timelineView->onAddTrack           = [this] { addNewTrack(); };
    timelineView->onMixChanged         = [this] { inspectorView->refreshFromEdit(); if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips(); };

    smartControlsView->onMixChanged    = [this] { inspectorView->refreshFromEdit(); if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips(); timelineView->repaint(); };

    mixerView->onTrackSelected         = [this] (int idx) { selectTrack (idx); };
    mixerView->onOpenEqForTrack        = [this] (int idx) { openEqWindow (idx); };
    mixerView->onOpenPluginBrowser     = openFilteredPlugins;
    mixerView->onMixChanged            = [this] { inspectorView->refreshFromEdit(); smartControlsView->refreshTargets(); timelineView->repaint(); routeMidiInputsToSelectedTrack(); };

    pluginHostView->onPluginChanged    = [this]
    {
        inspectorView->refreshFromEdit();
        smartControlsView->refreshTargets();
        mixerView->rebuildStrips();
        timelineView->repaint();
        routeMidiInputsToSelectedTrack();
    };

    addAndMakeVisible (*inspectorView);
    addAndMakeVisible (*timelineView);
    addChildComponent (*pianoRollView);
    addChildComponent (*smartControlsView);
    addChildComponent (*mixerView);
    addChildComponent (*playView);
    addChildComponent (*pluginHostView);
    addChildComponent (*libraryView);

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

    // Decluttered Top Control Bar pane toggles (Plugins & Library live in Menu Bar + shortcuts!)
    inspToggleBtn.onClick = [this] { toggleInspector(); };
    editToggleBtn.onClick = [this] { toggleBottomPane (BottomPane::PianoRoll); };
    mixToggleBtn.onClick  = [this] { toggleBottomPane (BottomPane::Mixer); };
    playToggleBtn.onClick = [this] { toggleBottomPane (BottomPane::Play); };

    for (auto* b : { &inspToggleBtn, &editToggleBtn, &mixToggleBtn, &playToggleBtn })
        addAndMakeVisible (*b);

    // Clean Center Transport
    rewindBtn.onClick = [this] { onRewindToStart(); };
    addAndMakeVisible (rewindBtn);

    playBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
    playBtn.onClick = [this] { onPlayToggle(); };
    addAndMakeVisible (playBtn);

    recBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.25f));
    recBtn.onClick = [this] { onRecordToggle(); };
    addAndMakeVisible (recBtn);

    cycleBtn.onClick = [this] { toggleCycle(); };
    addAndMakeVisible (cycleBtn);

    clickBtn.onClick = [this] { toggleClick(); };
    addAndMakeVisible (clickBtn);

    // Right Control Bar utilities
    addAndMakeVisible (tunerCard);

    saveSyncBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.22f));
    saveSyncBtn.onClick = [this] { onSaveAndSync(); };
    addAndMakeVisible (saveSyncBtn);

    // Bottom status bar
    syncStatusLabel.setText ("iCloud sync: " + syncRootDir.getFullPathName(), juce::dontSendNotification);
    syncStatusLabel.setFont (TabLogicTheme::uiFont (10.5f, false));
    syncStatusLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (syncStatusLabel);

    shortcutHintLabel.setText ("Space: Play | A: Auto | B: Smart Controls | C: Cycle | I: Insp | E: Edit | X: Mix | L: Loop | Cmd+K: Keys",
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
    startTimerHz (20);
    setSize (1440, 880);
}

MainComponent::~MainComponent()
{
    stopTimer();
    releaseAllMusicalTypingNotes();
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
    engine.getDeviceManager().deviceManager.removeAudioCallback (this);
    setLookAndFeel (nullptr);
    inspectorView.reset();
    timelineView.reset();
    pianoRollView.reset();
    smartControlsView.reset();
    mixerView.reset();
    playView.reset();
    pluginHostView.reset();
    libraryView.reset();
    edit.reset();
}

//==============================================================================
// Native macOS Menu Bar (File | Edit | Track | View | Transport | Plugins)
juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "Track", "View", "Transport", "Plugins" };
}

juce::PopupMenu MainComponent::getMenuForIndex (int /*topLevelMenuIndex*/, const juce::String& menuName)
{
    juce::PopupMenu m;
    if (menuName == "File")
    {
        m.addItem (kFileNewTrack,      "New Track   Cmd+N");
        m.addItem (kFileImportMedia,   "Import Audio / MIDI File...");
        m.addSeparator();
        m.addItem (kFileBounceWav,     "Bounce Project Mix to WAV...   Cmd+B");
        m.addItem (kFileSaveSync,      "Save & Sync (.lukedaw)   Cmd+S");
        m.addItem (kFilePullMix,       "Pull Tablet Mix Changes");
        m.addItem (kFileRevealSync,    "Reveal LukeDAW iCloud Folder in Finder");
        m.addSeparator();
        m.addItem (kFileAudioSettings, "Audio / MIDI Settings...");
    }
    else if (menuName == "Edit")
    {
        m.addItem (kEditUndo,            "Undo   Cmd+Z",         edit->getUndoManager().canUndo());
        m.addItem (kEditRedo,            "Redo   Cmd+Shift+Z",   edit->getUndoManager().canRedo());
        m.addSeparator();
        m.addItem (kEditSelectAllNotes,  "Select All Notes in Editor   Cmd+A");
        m.addItem (kEditSplitAtPlayhead, "Split Clip at Playhead   Cmd+T");
        m.addItem (kEditGlueClips,       "Glue Track MIDI Clips   Cmd+J");
        m.addSeparator();
        m.addItem (kEditTimeQuantize,    "Time Quantize Notes   Q");
        m.addItem (kEditScaleQuantize,   "Scale Quantize Notes");
        m.addItem (kEditForceLegato,     "Force Legato (Connect Notes)");
        m.addItem (kEditHumanizeVelocity,"Humanize Note Velocities");
        m.addSeparator();
        m.addItem (kEditTransposeUp,     "Transpose Up +1 Octave (+12)");
        m.addItem (kEditTransposeDown,   "Transpose Down -1 Octave (-12)");
    }
    else if (menuName == "Track")
    {
        m.addItem (kTrackNew,           "New Audio / MIDI Track");
        m.addSeparator();
        m.addItem (kTrackToggleMute,    "Toggle Track Mute");
        m.addItem (kTrackToggleSolo,    "Toggle Track Solo");
        m.addSeparator();
        m.addItem (kTrackLoopClip,      "Loop Selected Region   L");
        m.addItem (kTrackDuplicateClip, "Duplicate Selected Region");
        m.addItem (kTrackDeleteClip,    "Delete Selected Region   Backspace");
        m.addSeparator();
        m.addItem (kTrackOpenEq,        "Open 7-Band Revamp EQ...");
        m.addItem (kTrackOpenPluginGui, "Open Active Plugin GUI");
        m.addItem (kTrackClearPlugins,  "Remove External Plugins on Track");
    }
    else if (menuName == "View")
    {
        m.addItem (kViewToggleInspector,     "Show Inspector   I",        true, showInspector);
        m.addItem (kViewToggleEditor,        "Show Piano Roll   E",       true, activeBottomPane == BottomPane::PianoRoll);
        m.addItem (kViewToggleSmartControls, "Show Smart Controls   B",   true, activeBottomPane == BottomPane::SmartControls);
        m.addItem (kViewToggleMixer,         "Show Mixer Console   X",    true, activeBottomPane == BottomPane::Mixer);
        m.addItem (kViewTogglePlay,          "Show Chord Pads",          true, activeBottomPane == BottomPane::Play);
        m.addItem (kViewTogglePlugins,       "Show Plugin Browser",      true, activeBottomPane == BottomPane::Plugins);
        m.addItem (kViewToggleLibrary,       "Show Library   Y",         true, activeBottomPane == BottomPane::Library);
        m.addSeparator();
        m.addItem (kViewToggleAutomation,    "Show Track Automation   A", true, timelineView->isAutomationVisible());
        m.addItem (kViewAddMarker,           "Add Arrangement Marker at Playhead");
        m.addItem (kViewToggleMusicalTyping, "Musical Typing Keyboard   Cmd+K", true, musicalTypingEnabled);
        m.addItem (kViewToggleCatchPlayhead, "Catch Playhead in Editor", true, pianoRollView->isCatchEnabled());
        m.addSeparator();
        m.addItem (kViewZoomInH,             "Zoom In Horizontally   Cmd+Right");
        m.addItem (kViewZoomOutH,            "Zoom Out Horizontally   Cmd+Left");
        m.addItem (kViewZoomInV,             "Zoom In Vertically   Cmd+Up");
        m.addItem (kViewZoomOutV,            "Zoom Out Vertically   Cmd+Down");
    }
    else if (menuName == "Transport")
    {
        m.addItem (kTransPlayStop, "Play / Stop   Space");
        m.addItem (kTransRecord,   "Record   R");
        m.addItem (kTransRewind,   "Return to Bar 1   Return");
        m.addSeparator();
        m.addItem (kTransCycle,    "Cycle / Loop   C",         true, edit->getTransport().looping.get());
        m.addItem (kTransClick,    "Metronome Click   K",      true, edit->clickTrackEnabled.get());
        m.addSeparator();
        m.addItem (kTransBpmUp,    "Tempo +1 BPM");
        m.addItem (kTransBpmDown,  "Tempo -1 BPM");
    }
    else if (menuName == "Plugins")
    {
        m.addItem (kPlugQuickSearch, "Quick Search Plug-ins...   Ctrl+Cmd+P");
        m.addItem (kPlugBrowse,      "Open AU / VST3 Plugin Browser");
        m.addItem (kPlugScan,        "Scan AU + VST3 Plugins...");
        m.addSeparator();
        m.addItem (kPlugOpenGui,     "Open Track Plugin GUI");
        m.addItem (kPlugSaveState,   "Save Track Plugin State (.xml)");
        m.addItem (kPlugLoadState,   "Load Track Plugin State (.xml)");
    }
    return m;
}

void MainComponent::menuItemSelected (int id, int /*topLevelMenuIndex*/)
{
    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    te::AudioTrack* curTrack = tracks.isEmpty() ? nullptr : tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];

    switch (id)
    {
        case kFileNewTrack:       addNewTrack(); break;
        case kFileImportMedia:    onImportMediaFile(); break;
        case kFileBounceWav:      onBounceMixToWav(); break;
        case kFileSaveSync:       onSaveAndSync(); break;
        case kFilePullMix:        onPullTabletMix(); break;
        case kFileRevealSync:     syncRootDir.revealToUser(); break;
        case kFileAudioSettings:  pluginHostView->openAudioSettings(); break;

        case kEditUndo:             edit->getUndoManager().undo(); timelineView->repaint(); pianoRollView->repaint(); inspectorView->refreshFromEdit(); break;
        case kEditRedo:             edit->getUndoManager().redo(); timelineView->repaint(); pianoRollView->repaint(); inspectorView->refreshFromEdit(); break;
        case kEditSelectAllNotes:   pianoRollView->selectAllNotes(); break;
        case kEditSplitAtPlayhead:  pianoRollView->splitAtPlayhead(); timelineView->repaint(); break;
        case kEditGlueClips:        pianoRollView->glueTrackClips();  timelineView->repaint(); break;
        case kEditTimeQuantize:     pianoRollView->applyTimeQuantize(); break;
        case kEditScaleQuantize:    pianoRollView->applyScaleQuantize(); break;
        case kEditForceLegato:      pianoRollView->applyForceLegato(); break;
        case kEditHumanizeVelocity: pianoRollView->applyHumanizeVelocity(); break;
        case kEditTransposeUp:      pianoRollView->transposeSelection (12); break;
        case kEditTransposeDown:    pianoRollView->transposeSelection (-12); break;

        case kTrackNew:           addNewTrack(); break;
        case kTrackToggleMute:    if (curTrack) { curTrack->setMute (! curTrack->isMuted (false)); inspectorView->refreshFromEdit(); timelineView->repaint(); } break;
        case kTrackToggleSolo:    if (curTrack) { curTrack->setSolo (! curTrack->isSolo (false)); inspectorView->refreshFromEdit(); timelineView->repaint(); } break;
        case kTrackLoopClip:      timelineView->toggleSelectedClipLoop(); break;
        case kTrackDuplicateClip: timelineView->duplicateSelectedClip(); break;
        case kTrackDeleteClip:    timelineView->deleteSelectedClip(); break;
        case kTrackOpenEq:        openEqWindow (selectedTrackIdx); break;
        case kTrackOpenPluginGui: pluginHostView->openActivePluginGUI(); break;
        case kTrackClearPlugins:  pluginHostView->clearTrackExternalPlugins(); break;

        case kViewToggleInspector:     toggleInspector(); break;
        case kViewToggleEditor:        toggleBottomPane (BottomPane::PianoRoll); break;
        case kViewToggleSmartControls: toggleBottomPane (BottomPane::SmartControls); break;
        case kViewToggleMixer:         toggleBottomPane (BottomPane::Mixer); break;
        case kViewTogglePlay:          toggleBottomPane (BottomPane::Play); break;
        case kViewTogglePlugins:       toggleBottomPane (BottomPane::Plugins); break;
        case kViewToggleLibrary:       toggleBottomPane (BottomPane::Library); break;
        case kViewToggleAutomation:    timelineView->toggleAutomation(); break;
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
        case kTransCycle:    toggleCycle(); break;
        case kTransClick:    toggleClick(); break;
        case kTransBpmUp:    adjustBpm (1.0); break;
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
        default: break;
    }
    menuItemsChanged();
}

//==============================================================================
void MainComponent::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    if (device != nullptr && device->getCurrentSampleRate() > 0.0)
        audioSampleRate.store (device->getCurrentSampleRate(), std::memory_order_relaxed);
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
        }

        offset += n;
    }
}

void MainComponent::timerCallback()
{
    if (! lcdBounds.isEmpty())
        repaint (lcdBounds);
    updateToolbarStates();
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
                dev.setEnabled (true);
                dev.setMonitorMode (te::InputDevice::MonitorMode::on);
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
}

void MainComponent::toggleMusicalTyping()
{
    if (musicalTypingEnabled)
        releaseAllMusicalTypingNotes();
    musicalTypingEnabled = ! musicalTypingEnabled;

    if (musicalTypingEnabled)
    {
        syncStatusLabel.setText ("Musical Typing ON (Octave C" + juce::String (musicalTypingOctave)
                                 + "): A-K plays loaded VST3/AU, Z/X shifts octave, Cmd+K to exit.",
                                 juce::dontSendNotification);
    }
    else
    {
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
    smartControlsView->setTrackIndex (selectedTrackIdx);
    mixerView->setSelectedTrackIndex (selectedTrackIdx);
    playView->setTrackIndex (selectedTrackIdx);
    pluginHostView->setSelectedTrackIndex (selectedTrackIdx);

    routeMidiInputsToSelectedTrack();

    if (activeBottomPane != BottomPane::None)
        setBottomPane (activeBottomPane);
}

void MainComponent::addNewTrack()
{
    auto musical = TrackSendsState::getMusicalTracks (*edit);
    const int newIdx = musical.size();
    te::TrackInsertPoint tip (nullptr, musical.isEmpty() ? nullptr : musical.getLast());
    if (auto created = edit->insertNewAudioTrack (tip, nullptr))
        created->setName ("Track " + juce::String (newIdx + 1));

    mixerView->rebuildStrips();
    selectTrack (newIdx);
    timelineView->repaint();
    syncStatusLabel.setText ("Added Track " + juce::String (newIdx + 1) + " (" + juce::String (newIdx + 1) + " tracks total).",
                             juce::dontSendNotification);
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
    smartControlsView->setVisible (pane == BottomPane::SmartControls);
    mixerView->setVisible (pane == BottomPane::Mixer);
    playView->setVisible (pane == BottomPane::Play);
    pluginHostView->setVisible (pane == BottomPane::Plugins);
    libraryView->setVisible (pane == BottomPane::Library);

    const bool hasDock = (pane != BottomPane::None);
    dockSplitter.setVisible (hasDock);
    dockTitleLabel.setVisible (hasDock);
    dockHideBtn.setVisible (hasDock);

    if (pane == BottomPane::SmartControls) smartControlsView->refreshTargets();
    if (pane == BottomPane::Mixer)         mixerView->rebuildStrips();
    if (pane == BottomPane::Library)       libraryView->refresh();

    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    const juce::String trackName = (selectedTrackIdx >= 0 && selectedTrackIdx < tracks.size())
                                       ? ("T" + juce::String (selectedTrackIdx + 1) + ": " + tracks[selectedTrackIdx]->getName())
                                       : "Track 1";

    switch (pane)
    {
        case BottomPane::PianoRoll:     dockTitleLabel.setText ("PIANO ROLL  //  " + trackName, juce::dontSendNotification); break;
        case BottomPane::SmartControls: dockTitleLabel.setText ("SMART CONTROLS  //  " + trackName + "  (Press B to toggle)", juce::dontSendNotification); break;
        case BottomPane::Mixer:         dockTitleLabel.setText ("MIXER CONSOLE  //  " + juce::String (tracks.size()) + " Channels + Aux + Stereo Out", juce::dontSendNotification); break;
        case BottomPane::Play:          dockTitleLabel.setText ("PLAY  //  Chord Pads -> " + trackName, juce::dontSendNotification); break;
        case BottomPane::Plugins:       dockTitleLabel.setText ("PLUGINS (AU / VST3)  //  Target: " + trackName, juce::dontSendNotification); break;
        case BottomPane::Library:       dockTitleLabel.setText ("LIBRARY  //  iCloud .lukedaw Packages", juce::dontSendNotification); break;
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
    edit->clickTrackEnabled = ! edit->clickTrackEnabled;
    updateToolbarStates();
    menuItemsChanged();
}

void MainComponent::adjustBpm (double delta)
{
    auto& tempo = edit->tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0));
    tempo.setBpm (juce::jlimit (40.0, 240.0, tempo.getBpm() + delta));
    repaint (lcdBounds);
    timelineView->repaint();
}

void MainComponent::updateToolbarStates()
{
    auto mark = [] (juce::TextButton& b, bool active, juce::Colour onCol = TabLogicTheme::kMenuActive)
    {
        b.setColour (juce::TextButton::buttonColourId, active ? onCol : TabLogicTheme::kPanelBg);
    };

    mark (inspToggleBtn, showInspector);
    mark (editToggleBtn, activeBottomPane == BottomPane::PianoRoll);
    mark (mixToggleBtn,  activeBottomPane == BottomPane::Mixer);
    mark (playToggleBtn, activeBottomPane == BottomPane::Play, TabLogicTheme::kPlaySurfaceBdr);

    auto& transport = edit->getTransport();
    playBtn.setButtonText (transport.isPlaying() ? "Stop" : "Play");
    recBtn.setButtonText (transport.isRecording() ? "Stop Rec" : "Rec");
    mark (cycleBtn, transport.looping.get(), TabLogicTheme::kAmberTape.darker (0.22f));
    mark (clickBtn, edit->clickTrackEnabled.get(), TabLogicTheme::kForestAccent);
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
    if (transport.isPlaying())
        transport.stop (false, false);
    else
        transport.play (false);
    updateToolbarStates();
}

void MainComponent::onRecordToggle()
{
    auto& transport = edit->getTransport();
    if (transport.isRecording())
        transport.stop (false, false);
    else
        transport.record (false);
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
    auto res = SessionSync::saveAndAutoBounce (engine, *edit, syncRootDir, currentSongName, "G major", 48000.0);
    syncStatusLabel.setText (res.message + "  ->  " + res.packageDir.getFullPathName(),
                             juce::dontSendNotification);
    if (activeBottomPane == BottomPane::Library)
        libraryView->refresh();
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

void MainComponent::onBounceMixToWav()
{
    auto defaultOut = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                          .getChildFile (SessionSync::sanitiseFileName (currentSongName) + "_Mix.wav");
    activeFileChooser = std::make_unique<juce::FileChooser> ("Bounce Stereo Mix to WAV", defaultOut, "*.wav");

    juce::Component::SafePointer<MainComponent> safeThis (this);
    activeFileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr) return;
            auto dest = fc.getResult();
            if (dest == juce::File()) return;
            if (! dest.hasFileExtension (".wav"))
                dest = dest.withFileExtension (".wav");

            const auto baseLen = safeThis->edit->getLength();
            const double endSec = (baseLen > te::TimeDuration::fromSeconds (1.0) ? baseLen.inSeconds() : 8.0) + 2.0;

            te::Renderer::Parameters params (*safeThis->edit);
            params.destFile = dest;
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
                safeThis->syncStatusLabel.setText ("Bounced 24-bit WAV mix -> " + dest.getFullPathName(), juce::dontSendNotification);
            else
                safeThis->syncStatusLabel.setText ("Bounce failed: " + task.errorMessage, juce::dontSendNotification);
        });
}

void MainComponent::mouseDown (const juce::MouseEvent& e)
{
    // Click right half of LCD to step BPM (+1 left-click, -1 right-click)
    if (lcdBounds.contains (e.getPosition()))
    {
        if (e.x > lcdBounds.getCentreX())
            adjustBpm (e.mods.isRightButtonDown() ? -1.0 : 1.0);
    }
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
        return false;

    const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());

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
        if (c == 'p' && key.getModifiers().isCtrlDown())
        {
            menuItemSelected (kPlugQuickSearch, 5);
            return true;
        }
        if (c == 'k') { toggleMusicalTyping(); return true; }
        if (c == 's') { onSaveAndSync(); return true; }
        if (c == 'b') { onBounceMixToWav(); return true; }
        if (c == 'n') { addNewTrack(); return true; }
        if (c == 'e') { openEqWindow (selectedTrackIdx); return true; }
        if (c == 'g') { pluginHostView->openActivePluginGUI(); return true; }
        if (c == 't') { pianoRollView->splitAtPlayhead(); timelineView->repaint(); return true; }
        if (c == 'j') { pianoRollView->glueTrackClips();  timelineView->repaint(); return true; }
        if (c == ',') { pluginHostView->openAudioSettings(); return true; }

        if (activeBottomPane == BottomPane::PianoRoll)
            return pianoRollView->keyPressed (key);
        if (key == juce::KeyPress::rightKey) { timelineView->setVisibleBars (8.0);  return true; }
        if (key == juce::KeyPress::leftKey)  { timelineView->setVisibleBars (16.0); return true; }
    }

    // Logic Pro Musical Typing mode (A-K plays loaded VST3/AU live, Z/X shifts octave!)
    if (musicalTypingEnabled)
    {
        if (c == 'z')
        {
            releaseAllMusicalTypingNotes();
            musicalTypingOctave = juce::jlimit (1, 6, musicalTypingOctave - 1);
            syncStatusLabel.setText ("Musical Typing ON (Octave C" + juce::String (musicalTypingOctave) + ")", juce::dontSendNotification);
            return true;
        }
        if (c == 'x')
        {
            releaseAllMusicalTypingNotes();
            musicalTypingOctave = juce::jlimit (1, 6, musicalTypingOctave + 1);
            syncStatusLabel.setText ("Musical Typing ON (Octave C" + juce::String (musicalTypingOctave) + ")", juce::dontSendNotification);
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
                        tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)]
                            ->injectLiveMidiMessage (juce::MidiMessage::noteOn (1, midiNote, static_cast<juce::uint8> (104)), typingMidiSourceId);
                }
                return true;
            }
        }
    }

    if (key == juce::KeyPress::spaceKey)  { onPlayToggle(); return true; }
    if (key == juce::KeyPress::returnKey) { onRewindToStart(); return true; }
    if (c == 'r') { onRecordToggle(); return true; }
    if (c == 'a') { timelineView->toggleAutomation(); menuItemsChanged(); return true; }
    if (c == 'b') { toggleBottomPane (BottomPane::SmartControls); return true; }
    if (c == 'c') { toggleCycle(); return true; }
    if (c == 'k') { toggleClick(); return true; }
    if (c == 'i') { toggleInspector(); return true; }
    if (c == 'e' || c == 'p') { toggleBottomPane (BottomPane::PianoRoll); return true; }
    if (c == 'x') { toggleBottomPane (BottomPane::Mixer); return true; }
    if (c == 'y') { toggleBottomPane (BottomPane::Library); return true; }
    if (c == 'l') { return timelineView->toggleSelectedClipLoop(); }
    if (c == 'q' && activeBottomPane == BottomPane::PianoRoll) { pianoRollView->applyTimeQuantize(); return true; }
    return false;
}

bool MainComponent::keyStateChanged (bool /*isKeyDown*/)
{
    if (! musicalTypingEnabled || heldTypingNotes.empty())
        return false;

    auto tracks = TrackSendsState::getMusicalTracks (*edit);
    if (tracks.isEmpty())
        return false;
    auto* track = tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];

    for (const auto& def : kMusicalTypingMap)
    {
        const int midiNote = juce::jlimit (12, 108, (musicalTypingOctave + 1) * 12 + def.semitoneOffset);
        if (heldTypingNotes.count (midiNote) > 0 && ! juce::KeyPress::isKeyCurrentlyDown (def.keyCode)
            && ! juce::KeyPress::isKeyCurrentlyDown (juce::CharacterFunctions::toUpperCase (def.keyCode)))
        {
            heldTypingNotes.erase (midiNote);
            track->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, midiNote), typingMidiSourceId);
        }
    }
    return false;
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (TabLogicTheme::kForestBg);

    // Sleek, uncluttered Logic Pro Control Bar
    auto header = getLocalBounds().removeFromTop (56);
    g.setColour (TabLogicTheme::kHeaderBg);
    g.fillRect (header);
    TabLogicTheme::drawTapeThread (g, 0.0f, static_cast<float> (header.getBottom() - 2), static_cast<float> (header.getWidth()));

    // Recessed Logic Pro Central LCD Display
    if (! lcdBounds.isEmpty())
    {
        auto lb = lcdBounds.toFloat();
        g.setColour (TabLogicTheme::kForestBg.darker (0.28f));
        g.fillRoundedRectangle (lb, 6.0f);
        g.setColour (musicalTypingEnabled ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (lb.reduced (0.5f), 6.0f, musicalTypingEnabled ? 1.4f : 1.0f);

        const double bpm = juce::jmax (20.0, edit->tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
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

        auto leftHalf = lcdBounds.reduced (10, 3);
        auto rightHalf = leftHalf.removeFromRight (leftHalf.getWidth() / 2);

        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::lcdFont (15.0f));
        g.drawText (barStr, leftHalf.removeFromTop (18), juce::Justification::centredLeft);
        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::lcdFont (10.0f));
        g.drawText (timeStr, leftHalf, juce::Justification::centredLeft);

        g.setColour (TabLogicTheme::kAmberCenter);
        g.setFont (TabLogicTheme::lcdFont (13.5f));
        g.drawText (juce::String (bpm, 1) + " BPM", rightHalf.removeFromTop (18), juce::Justification::centredRight);
        g.setColour (musicalTypingEnabled ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::lcdFont (10.0f));
        g.drawText (musicalTypingEnabled ? ("KEYS C" + juce::String (musicalTypingOctave)) : "4/4  |  G maj",
                    rightHalf, juce::Justification::centredRight);
    }

    if (activeBottomPane != BottomPane::None && ! dockHeaderBounds.isEmpty())
    {
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (dockHeaderBounds.toFloat(), 5.0f);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (dockHeaderBounds.toFloat().reduced (0.5f), 5.0f, 1.0f);
    }
}

void MainComponent::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (56).reduced (12, 9);
    const bool compact = getWidth() < 1180;

    // 1. Minimal left pane toggles (Plugins via channel strips/Ctrl+Cmd+P, Library via Y/View menu)
    const int pW = compact ? 46 : 54;
    for (auto* b : { &inspToggleBtn, &editToggleBtn, &mixToggleBtn, &playToggleBtn })
    {
        b->setBounds (header.removeFromLeft (pW));
        header.removeFromLeft (4);
    }

    // 2. Right clean utilities (Tuner + compact Sync)
    saveSyncBtn.setBounds (header.removeFromRight (compact ? 64 : 74));
    header.removeFromRight (8);
    tunerCard.setBounds (header.removeFromRight (compact ? 126 : 152).withHeight (36));
    header.removeFromRight (12);

    // 3. Center Transport + wide recessed Logic Pro LCD
    header.removeFromLeft (10);
    rewindBtn.setBounds (header.removeFromLeft (32));
    header.removeFromLeft (4);
    playBtn.setBounds (header.removeFromLeft (compact ? 48 : 56));
    header.removeFromLeft (4);
    recBtn.setBounds (header.removeFromLeft (compact ? 48 : 56));
    header.removeFromLeft (4);
    cycleBtn.setBounds (header.removeFromLeft (compact ? 48 : 54));
    header.removeFromLeft (4);
    clickBtn.setBounds (header.removeFromLeft (compact ? 46 : 52));
    header.removeFromLeft (12);

    lcdBounds = header.withSizeKeepingCentre (juce::jlimit (170, 300, header.getWidth()), 38);

    // 4. Bottom status bar
    auto footer = area.removeFromBottom (24).reduced (12, 2);
    shortcutHintLabel.setBounds (footer.removeFromRight (juce::jmin (560, footer.getWidth() / 2)));
    syncStatusLabel.setBounds (footer);

    // 5. Main Split Workspace
    auto workspace = area.reduced (10, 8);
    if (showInspector)
    {
        const int inspW = compact ? 220 : 244;
        inspectorView->setBounds (workspace.removeFromLeft (inspW));
        workspace.removeFromLeft (8);
    }

    if (activeBottomPane == BottomPane::None)
    {
        timelineView->setBounds (workspace);
        dockHeaderBounds = {};
    }
    else
    {
        const int totalH = workspace.getHeight();
        const int dockH  = juce::jlimit (190, juce::jmax (200, totalH - 170),
                                         static_cast<int> (static_cast<float> (totalH) * bottomDockRatio));
        auto dockArea = workspace.removeFromBottom (dockH);
        dockSplitter.setBounds (workspace.removeFromBottom (8));
        timelineView->setBounds (workspace);

        dockHeaderBounds = dockArea.removeFromTop (24);
        auto dh = dockHeaderBounds.reduced (8, 2);
        dockHideBtn.setBounds (dh.removeFromRight (48));
        dockTitleLabel.setBounds (dh);

        dockArea.removeFromTop (4);
        pianoRollView->setBounds (dockArea);
        smartControlsView->setBounds (dockArea);
        mixerView->setBounds (dockArea);
        playView->setBounds (dockArea);
        pluginHostView->setBounds (dockArea);
        libraryView->setBounds (dockArea);
    }
}
