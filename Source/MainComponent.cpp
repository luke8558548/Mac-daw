#include "MainComponent.h"
#include "SessionSync.h"
#include "SampleProject.h"
#include "EqWindow.h"

#include <array>
#include <cmath>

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
    inspectorView  = std::make_unique<InspectorView> (*edit);
    timelineView   = std::make_unique<TimelineView> (*edit);
    pianoRollView  = std::make_unique<PianoRollView> (*edit);
    mixerView      = std::make_unique<MixerView> (*edit);
    playView       = std::make_unique<PlayView> (*edit);
    pluginHostView = std::make_unique<PluginHostView> (engine, *edit);
    libraryView    = std::make_unique<LibraryView> (syncRootDir);

    // Cross-pane callbacks (selecting a track updates Inspector, Timeline, Mixer, Piano Roll, Play, & Plugin Host!)
    inspectorView->onOpenEqForTrack    = [this] (int idx) { openEqWindow (idx); };
    inspectorView->onOpenPluginBrowser = [this] (int idx) { selectTrack (idx); setBottomPane (BottomPane::Plugins); };
    inspectorView->onAddTrack          = [this] { addNewTrack(); };
    inspectorView->onMixChanged        = [this] { if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips(); timelineView->repaint(); };

    timelineView->onTrackSelected      = [this] (int idx) { selectTrack (idx); };
    timelineView->onOpenClipInEditor   = [this] (int idx) { selectTrack (idx); setBottomPane (BottomPane::PianoRoll); };
    timelineView->onAddTrack           = [this] { addNewTrack(); };
    timelineView->onMixChanged         = [this] { inspectorView->refreshFromEdit(); if (activeBottomPane == BottomPane::Mixer) mixerView->rebuildStrips(); };

    mixerView->onTrackSelected         = [this] (int idx) { selectTrack (idx); };
    mixerView->onOpenEqForTrack        = [this] (int idx) { openEqWindow (idx); };
    mixerView->onMixChanged            = [this] { inspectorView->refreshFromEdit(); timelineView->repaint(); };

    pluginHostView->onPluginChanged    = [this]
    {
        inspectorView->refreshFromEdit();
        mixerView->rebuildStrips();
        timelineView->repaint();
    };

    addAndMakeVisible (*inspectorView);
    addAndMakeVisible (*timelineView);
    addChildComponent (*pianoRollView);
    addChildComponent (*mixerView);
    addChildComponent (*playView);
    addChildComponent (*pluginHostView);
    addChildComponent (*libraryView);

    dockSplitter.onDragDelta = [this] (int dy)
    {
        const float workH = juce::jmax (240.0f, static_cast<float> (getHeight() - 58 - 26));
        bottomDockRatio = juce::jlimit (0.22f, 0.68f, bottomDockRatio - static_cast<float> (dy) / workH);
        resized();
    };
    addAndMakeVisible (dockSplitter);

    dockTitleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
    dockTitleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
    addAndMakeVisible (dockTitleLabel);

    dockHideBtn.onClick = [this] { setBottomPane (BottomPane::None); };
    addAndMakeVisible (dockHideBtn);

    // Top Control Bar pane toggle buttons
    inspToggleBtn.onClick    = [this] { toggleInspector(); };
    editToggleBtn.onClick    = [this] { toggleBottomPane (BottomPane::PianoRoll); };
    mixToggleBtn.onClick     = [this] { toggleBottomPane (BottomPane::Mixer); };
    playToggleBtn.onClick    = [this] { toggleBottomPane (BottomPane::Play); };
    pluginsToggleBtn.onClick = [this] { toggleBottomPane (BottomPane::Plugins); };
    libraryToggleBtn.onClick = [this] { toggleBottomPane (BottomPane::Library); };

    for (auto* b : { &inspToggleBtn, &editToggleBtn, &mixToggleBtn, &playToggleBtn, &pluginsToggleBtn, &libraryToggleBtn })
        addAndMakeVisible (*b);

    // Center Transport buttons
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

    bpmDownBtn.onClick = [this] { adjustBpm (-1.0); };
    bpmUpBtn.onClick   = [this] { adjustBpm (1.0); };
    addAndMakeVisible (bpmDownBtn);
    addAndMakeVisible (bpmUpBtn);

    // Right Control Bar utilities
    addAndMakeVisible (tunerCard);

    eqBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
    eqBtn.onClick = [this] { openEqWindow (selectedTrackIdx); };
    addAndMakeVisible (eqBtn);

    saveSyncBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.22f));
    saveSyncBtn.onClick = [this] { onSaveAndSync(); };
    addAndMakeVisible (saveSyncBtn);

    pullMixBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelBg);
    pullMixBtn.onClick = [this] { onPullTabletMix(); };
    addAndMakeVisible (pullMixBtn);

    audioSetBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelBg);
    audioSetBtn.onClick = [this] { pluginHostView->openAudioSettings(); };
    addAndMakeVisible (audioSetBtn);

    // Bottom status bar
    syncStatusLabel.setText ("iCloud sync: " + syncRootDir.getFullPathName(), juce::dontSendNotification);
    syncStatusLabel.setFont (TabLogicTheme::uiFont (10.5f, false));
    syncStatusLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (syncStatusLabel);

    shortcutHintLabel.setText ("Space: Play | R: Rec | C: Cycle | K: Click | I: Insp | E: Edit | X: Mix | Q: Quantize | Cmd+Arrows: Zoom",
                               juce::dontSendNotification);
    shortcutHintLabel.setFont (TabLogicTheme::uiFont (10.0f, false));
    shortcutHintLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream.withAlpha (0.75f));
    shortcutHintLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (shortcutHintLabel);

    selectTrack (0);
    setBottomPane (BottomPane::PianoRoll);
    updateToolbarStates();
    startTimerHz (20);
    setSize (1440, 880);
}

MainComponent::~MainComponent()
{
    stopTimer();
    engine.getDeviceManager().deviceManager.removeAudioCallback (this);
    setLookAndFeel (nullptr);
    inspectorView.reset();
    timelineView.reset();
    pianoRollView.reset();
    mixerView.reset();
    playView.reset();
    pluginHostView.reset();
    libraryView.reset();
    edit.reset();
}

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
    // JUCE AudioDeviceManager passes an un-cleared temp buffer to secondary callbacks
    // and sums it into the master output — always clear outputChannelData first!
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

void MainComponent::selectTrack (int trackIdx)
{
    auto tracks = te::getAudioTracks (*edit);
    if (tracks.isEmpty())
        return;

    selectedTrackIdx = juce::jlimit (0, tracks.size() - 1, trackIdx);
    inspectorView->setSelectedTrackIndex (selectedTrackIdx);
    timelineView->setSelectedTrackIndex (selectedTrackIdx);
    pianoRollView->setTrackIndex (selectedTrackIdx);
    mixerView->setSelectedTrackIndex (selectedTrackIdx);
    playView->setTrackIndex (selectedTrackIdx);
    pluginHostView->setSelectedTrackIndex (selectedTrackIdx);

    if (activeBottomPane != BottomPane::None)
        setBottomPane (activeBottomPane); // refresh dock title with selected track name
}

void MainComponent::addNewTrack()
{
    auto existing = te::getAudioTracks (*edit);
    const int newCount = existing.size() + 1;
    edit->ensureNumberOfAudioTracks (newCount);
    auto updated = te::getAudioTracks (*edit);
    if (updated.size() >= newCount)
        updated[newCount - 1]->setName ("Track " + juce::String (newCount));

    mixerView->rebuildStrips();
    selectTrack (newCount - 1);
    timelineView->repaint();
    syncStatusLabel.setText ("Added Track " + juce::String (newCount) + " (" + juce::String (updated.size()) + " tracks total).",
                             juce::dontSendNotification);
}

void MainComponent::toggleInspector()
{
    showInspector = ! showInspector;
    inspectorView->setVisible (showInspector);
    updateToolbarStates();
    resized();
}

void MainComponent::setBottomPane (BottomPane pane)
{
    activeBottomPane = pane;

    pianoRollView->setVisible (pane == BottomPane::PianoRoll);
    mixerView->setVisible (pane == BottomPane::Mixer);
    playView->setVisible (pane == BottomPane::Play);
    pluginHostView->setVisible (pane == BottomPane::Plugins);
    libraryView->setVisible (pane == BottomPane::Library);

    const bool hasDock = (pane != BottomPane::None);
    dockSplitter.setVisible (hasDock);
    dockTitleLabel.setVisible (hasDock);
    dockHideBtn.setVisible (hasDock);

    if (pane == BottomPane::Mixer)   mixerView->rebuildStrips();
    if (pane == BottomPane::Library) libraryView->refresh();

    auto tracks = te::getAudioTracks (*edit);
    const juce::String trackName = (selectedTrackIdx >= 0 && selectedTrackIdx < tracks.size())
                                       ? ("T" + juce::String (selectedTrackIdx + 1) + ": " + tracks[selectedTrackIdx]->getName())
                                       : "Track 1";

    switch (pane)
    {
        case BottomPane::PianoRoll: dockTitleLabel.setText ("PIANO ROLL  //  " + trackName, juce::dontSendNotification); break;
        case BottomPane::Mixer:     dockTitleLabel.setText ("MIXER CONSOLE  //  " + juce::String (tracks.size()) + " Channels + Stereo Out", juce::dontSendNotification); break;
        case BottomPane::Play:      dockTitleLabel.setText ("PLAY  //  Chord Pads -> " + trackName, juce::dontSendNotification); break;
        case BottomPane::Plugins:   dockTitleLabel.setText ("PLUGINS (AU / VST3)  //  Target: " + trackName, juce::dontSendNotification); break;
        case BottomPane::Library:   dockTitleLabel.setText ("LIBRARY  //  iCloud .lukedaw Packages", juce::dontSendNotification); break;
        case BottomPane::None:      break;
    }

    updateToolbarStates();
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
    timelineView->repaint();
}

void MainComponent::toggleClick()
{
    edit->clickTrackEnabled = ! edit->clickTrackEnabled;
    updateToolbarStates();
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

    mark (inspToggleBtn,    showInspector);
    mark (editToggleBtn,    activeBottomPane == BottomPane::PianoRoll);
    mark (mixToggleBtn,     activeBottomPane == BottomPane::Mixer);
    mark (playToggleBtn,    activeBottomPane == BottomPane::Play, TabLogicTheme::kPlaySurfaceBdr);
    mark (pluginsToggleBtn, activeBottomPane == BottomPane::Plugins);
    mark (libraryToggleBtn, activeBottomPane == BottomPane::Library);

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
    if (activeBottomPane == BottomPane::Mixer)
        mixerView->rebuildStrips();
    timelineView->repaint();
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
        return false;

    if (key.getModifiers().isCommandDown())
    {
        if (activeBottomPane == BottomPane::PianoRoll)
            return pianoRollView->keyPressed (key);
        if (key == juce::KeyPress::rightKey) { timelineView->setVisibleBars (8.0);  return true; }
        if (key == juce::KeyPress::leftKey)  { timelineView->setVisibleBars (16.0); return true; }
    }

    const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
    if (key == juce::KeyPress::spaceKey)  { onPlayToggle(); return true; }
    if (key == juce::KeyPress::returnKey) { onRewindToStart(); return true; }
    if (c == 'r') { onRecordToggle(); return true; }
    if (c == 'c') { toggleCycle(); return true; }
    if (c == 'k') { toggleClick(); return true; }
    if (c == 'i') { toggleInspector(); return true; }
    if (c == 'e' || c == 'p') { toggleBottomPane (BottomPane::PianoRoll); return true; }
    if (c == 'x') { toggleBottomPane (BottomPane::Mixer); return true; }
    if (c == 'y') { toggleBottomPane (BottomPane::Library); return true; }
    if (c == 'q' && activeBottomPane == BottomPane::PianoRoll) { pianoRollView->applyTimeQuantize(); return true; }
    return false;
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (TabLogicTheme::kForestBg);

    // Top Logic Pro Control Bar
    auto header = getLocalBounds().removeFromTop (58);
    g.setColour (TabLogicTheme::kHeaderBg);
    g.fillRect (header);
    TabLogicTheme::drawTapeThread (g, 0.0f, static_cast<float> (header.getBottom() - 2), static_cast<float> (header.getWidth()));

    // Recessed Logic Pro Central LCD Display
    if (! lcdBounds.isEmpty())
    {
        auto lb = lcdBounds.toFloat();
        g.setColour (TabLogicTheme::kForestBg.darker (0.28f));
        g.fillRoundedRectangle (lb, 6.0f);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (lb.reduced (0.5f), 6.0f, 1.0f);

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

        auto leftHalf = lcdBounds.reduced (8, 3);
        auto rightHalf = leftHalf.removeFromRight (leftHalf.getWidth() / 2);

        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::lcdFont (14.5f));
        g.drawText (barStr, leftHalf.removeFromTop (18), juce::Justification::centredLeft);
        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::lcdFont (10.0f));
        g.drawText (timeStr, leftHalf, juce::Justification::centredLeft);

        g.setColour (TabLogicTheme::kAmberCenter);
        g.setFont (TabLogicTheme::lcdFont (13.0f));
        g.drawText (juce::String (bpm, 1) + " BPM", rightHalf.removeFromTop (18), juce::Justification::centredRight);
        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::lcdFont (10.0f));
        g.drawText ("4/4  |  G maj", rightHalf, juce::Justification::centredRight);
    }

    // Bottom Dock header strip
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
    auto header = area.removeFromTop (58).reduced (10, 10);
    const bool compact = getWidth() < 1260;

    // 1. Left pane toggle cluster (Logic Pro style)
    const int pW = compact ? 44 : 52;
    for (auto* b : { &inspToggleBtn, &editToggleBtn, &mixToggleBtn, &playToggleBtn, &pluginsToggleBtn, &libraryToggleBtn })
    {
        b->setBounds (header.removeFromLeft (b == &pluginsToggleBtn ? pW + 8 : pW));
        header.removeFromLeft (3);
    }

    // 2. Right utilities cluster
    audioSetBtn.setBounds (header.removeFromRight (compact ? 46 : 52));
    header.removeFromRight (4);
    saveSyncBtn.setBounds (header.removeFromRight (compact ? 78 : 88));
    header.removeFromRight (4);
    pullMixBtn.setBounds (header.removeFromRight (compact ? 62 : 70));
    header.removeFromRight (4);
    eqBtn.setBounds (header.removeFromRight (36));
    header.removeFromRight (6);
    tunerCard.setBounds (header.removeFromRight (compact ? 116 : 140).withHeight (36));
    header.removeFromRight (8);

    // 3. Center Transport + recessed Logic Pro LCD
    header.removeFromLeft (6);
    rewindBtn.setBounds (header.removeFromLeft (30));
    header.removeFromLeft (3);
    playBtn.setBounds (header.removeFromLeft (compact ? 46 : 52));
    header.removeFromLeft (3);
    recBtn.setBounds (header.removeFromLeft (compact ? 44 : 52));
    header.removeFromLeft (3);
    cycleBtn.setBounds (header.removeFromLeft (compact ? 46 : 50));
    header.removeFromLeft (3);
    clickBtn.setBounds (header.removeFromLeft (compact ? 44 : 48));
    header.removeFromLeft (8);

    bpmUpBtn.setBounds (header.removeFromRight (22));
    header.removeFromRight (2);
    bpmDownBtn.setBounds (header.removeFromRight (22));
    header.removeFromRight (4);
    lcdBounds = header.withSizeKeepingCentre (juce::jlimit (150, 260, header.getWidth()), 38);

    // 4. Bottom status bar
    auto footer = area.removeFromBottom (24).reduced (12, 2);
    shortcutHintLabel.setBounds (footer.removeFromRight (juce::jmin (520, footer.getWidth() / 2)));
    syncStatusLabel.setBounds (footer);

    // 5. Main Split Workspace: Left Inspector + Right (Tracks / Splitter / Bottom Dock)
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
        mixerView->setBounds (dockArea);
        playView->setBounds (dockArea);
        pluginHostView->setBounds (dockArea);
        libraryView->setBounds (dockArea);
    }
}
