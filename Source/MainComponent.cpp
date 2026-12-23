#include "MainComponent.h"
#include "SessionSync.h"
#include "SampleProject.h"
#include "EqWindow.h"

MainComponent::MainComponent()
{
    setLookAndFeel (&lookAndFeel);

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

    edit->getTransport().ensureContextAllocated();

    // All 6 screens
    timelineView   = std::make_unique<TimelineView> (*edit);
    playView       = std::make_unique<PlayView> (*edit);
    pianoRollView  = std::make_unique<PianoRollView> (*edit);
    mixerView      = std::make_unique<MixerView> (*edit);
    pluginHostView = std::make_unique<PluginHostView> (engine, *edit);
    libraryView    = std::make_unique<LibraryView> (syncRootDir);

    addChildComponent (*timelineView);
    addChildComponent (*playView);
    addChildComponent (*pianoRollView);
    addChildComponent (*mixerView);
    addChildComponent (*pluginHostView);
    addChildComponent (*libraryView);

    auto setupTab = [this] (juce::TextButton& b, Screen s)
    {
        b.onClick = [this, s] { showScreen (s); };
        addAndMakeVisible (b);
    };
    setupTab (tabTracks,  Screen::Tracks);
    setupTab (tabPlay,    Screen::Play);
    setupTab (tabEdit,    Screen::Edit);
    setupTab (tabMix,     Screen::Mix);
    setupTab (tabSound,   Screen::Sound);
    setupTab (tabLibrary, Screen::Library);

    playBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
    playBtn.onClick = [this] { onPlayToggle(); };
    addAndMakeVisible (playBtn);

    recBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.25f));
    recBtn.onClick = [this] { onRecordToggle(); };
    addAndMakeVisible (recBtn);

    eqBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
    eqBtn.onClick = [this] { openEqWindow(); };
    addAndMakeVisible (eqBtn);

    saveSyncBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.22f));
    saveSyncBtn.onClick = [this] { onSaveAndSync(); };
    addAndMakeVisible (saveSyncBtn);

    pullMixBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelBg);
    pullMixBtn.onClick = [this] { onPullTabletMix(); };
    addAndMakeVisible (pullMixBtn);

    const double bpm = edit->tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm();
    tempoLabel.setText (juce::String (bpm, 0) + " BPM | G maj", juce::dontSendNotification);
    tempoLabel.setFont (TabLogicTheme::lcdFont (12.0f));
    tempoLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
    addAndMakeVisible (tempoLabel);

    tunerLabel.setText ("TUNER: 440 Hz", juce::dontSendNotification);
    tunerLabel.setFont (TabLogicTheme::lcdFont (11.5f));
    tunerLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
    tunerLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (tunerLabel);

    syncStatusLabel.setText ("iCloud sync: " + syncRootDir.getFullPathName(), juce::dontSendNotification);
    syncStatusLabel.setFont (TabLogicTheme::uiFont (11.0f, false));
    syncStatusLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (syncStatusLabel);

    showScreen (Screen::Tracks);
    setSize (1280, 820);
}

MainComponent::~MainComponent()
{
    setLookAndFeel (nullptr);
    timelineView.reset();
    playView.reset();
    pianoRollView.reset();
    mixerView.reset();
    pluginHostView.reset();
    libraryView.reset();
    edit.reset();
}

void MainComponent::showScreen (Screen s)
{
    currentScreen = s;

    timelineView->setVisible (s == Screen::Tracks);
    playView->setVisible (s == Screen::Play);
    pianoRollView->setVisible (s == Screen::Edit);
    mixerView->setVisible (s == Screen::Mix);
    pluginHostView->setVisible (s == Screen::Sound);
    libraryView->setVisible (s == Screen::Library);

    if (s == Screen::Mix)     mixerView->rebuildStrips();
    if (s == Screen::Library) libraryView->refresh();

    auto mark = [this] (juce::TextButton& b, Screen target)
    {
        b.setColour (juce::TextButton::buttonColourId,
                     currentScreen == target ? TabLogicTheme::kMenuActive
                                             : TabLogicTheme::kPanelBg);
    };
    mark (tabTracks,  Screen::Tracks);
    mark (tabPlay,    Screen::Play);
    mark (tabEdit,    Screen::Edit);
    mark (tabMix,     Screen::Mix);
    mark (tabSound,   Screen::Sound);
    mark (tabLibrary, Screen::Library);

    repaint();
}

void MainComponent::onPlayToggle()
{
    auto& transport = edit->getTransport();
    if (transport.isPlaying())
    {
        transport.stop (false, false);
        playBtn.setButtonText ("Play");
    }
    else
    {
        transport.play (false);
        playBtn.setButtonText ("Stop");
    }
}

void MainComponent::onRecordToggle()
{
    auto& transport = edit->getTransport();
    if (transport.isRecording())
    {
        transport.stop (false, false);
        recBtn.setButtonText ("Rec");
    }
    else
    {
        transport.record (false);
        recBtn.setButtonText ("Stop Rec");
    }
}

void MainComponent::openEqWindow()
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned (new EqPanel());
    opts.dialogTitle = "Revamp EQ (7-Band)";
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
}

void MainComponent::onPullTabletMix()
{
    auto pkgDir = syncRootDir.getChildFile (SessionSync::sanitiseFileName (currentSongName) + ".lukedaw");
    juce::String msg;
    SessionSync::pullTabletMixChanges (*edit, pkgDir, msg);
    syncStatusLabel.setText (msg, juce::dontSendNotification);
    if (currentScreen == Screen::Mix)
        mixerView->rebuildStrips();
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (TabLogicTheme::kForestBg);

    auto header = getLocalBounds().removeFromTop (56);
    g.setColour (TabLogicTheme::kHeaderBg);
    g.fillRect (header);
    TabLogicTheme::drawTapeThread (g, 0.0f, static_cast<float> (header.getBottom() - 2), static_cast<float> (header.getWidth()));

    g.setColour (TabLogicTheme::kCreamText);
    g.setFont (TabLogicTheme::uiFont (18.5f, true));
    g.drawText ("TabLogicDAW", 18, 0, 150, header.getHeight(), juce::Justification::centredLeft);
}

void MainComponent::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (56).reduced (14, 11);
    header.removeFromLeft (146);

    for (auto* tab : { &tabTracks, &tabPlay, &tabEdit, &tabMix, &tabSound, &tabLibrary })
    {
        tab->setBounds (header.removeFromLeft (68));
        header.removeFromLeft (4);
    }

    header.removeFromLeft (14);
    playBtn.setBounds (header.removeFromLeft (62));
    header.removeFromLeft (5);
    recBtn.setBounds (header.removeFromLeft (64));
    header.removeFromLeft (5);
    eqBtn.setBounds (header.removeFromLeft (46));
    header.removeFromLeft (10);
    tempoLabel.setBounds (header.removeFromLeft (118));

    saveSyncBtn.setBounds (header.removeFromRight (98));
    header.removeFromRight (5);
    pullMixBtn.setBounds (header.removeFromRight (112));
    header.removeFromRight (8);
    tunerLabel.setBounds (header.removeFromRight (100));

    auto footer = area.removeFromBottom (26).reduced (16, 2);
    syncStatusLabel.setBounds (footer);

    auto content = area.reduced (16);
    timelineView->setBounds (content);
    playView->setBounds (content);
    pianoRollView->setBounds (content);
    mixerView->setBounds (content);
    pluginHostView->setBounds (content);
    libraryView->setBounds (content);
}
