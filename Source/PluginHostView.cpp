#include "PluginHostView.h"

namespace
{
    const juce::Colour kPanelBg     { 0xff19231e };
    const juce::Colour kPanelBorder { 0xff2d3d35 };
    const juce::Colour kAmber       { 0xffc88a36 };
    const juce::Colour kPurplePlay  { 0xff6e4fa3 };
    const juce::Colour kCream       { 0xfff2ebd9 };
    const juce::Colour kMuted       { 0xff9d9788 };
    const juce::Colour kRowSelected { 0xff2b3e34 };
}

PluginHostView::PluginHostView (te::Engine& engineToUse, te::Edit& editToUse)
    : engine (engineToUse),
      edit (editToUse)
{
    auto appDir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                      .getChildFile ("TabLogicDAW");
    appDir.createDirectory();

    deadMansPedalFile = appDir.getChildFile ("scan_deadmanspedal.txt");
    pluginListFile    = appDir.getChildFile ("known_plugins.xml");
    stateSnapshotFile = appDir.getChildFile ("track1_state_snapshot.xml");

    // Load previously scanned plugins if present
    if (pluginListFile.existsAsFile())
    {
        if (auto xml = juce::XmlDocument::parse (pluginListFile))
            engine.getPluginManager().knownPluginList.recreateFromXml (*xml);
    }

    auto styleButton = [] (juce::TextButton& b, juce::Colour bg)
    {
        b.setColour (juce::TextButton::buttonColourId, bg);
        b.setColour (juce::TextButton::textColourOffId, kCream);
    };

    styleButton (scanButton, kAmber.darker (0.15f));
    styleButton (audioSetButton, kPanelBorder);
    styleButton (playButton, kPurplePlay);
    styleButton (loadButton, kAmber.darker (0.2f));
    styleButton (guiButton, kPanelBorder.brighter (0.1f));
    styleButton (saveStateButton, kPanelBorder);
    styleButton (loadStateButton, kPanelBorder);

    scanButton.onClick      = [this] { scanPlugins(); };
    audioSetButton.onClick  = [this] { openAudioSettings(); };
    playButton.onClick      = [this] { toggleTransport(); };
    loadButton.onClick      = [this] { loadSelectedPlugin(); };
    guiButton.onClick       = [this] { openActivePluginGUI(); };
    saveStateButton.onClick = [this] { saveEditState(); };
    loadStateButton.onClick = [this] { loadEditState(); };

    addAndMakeVisible (scanButton);
    addAndMakeVisible (audioSetButton);
    addAndMakeVisible (playButton);
    addAndMakeVisible (loadButton);
    addAndMakeVisible (guiButton);
    addAndMakeVisible (saveStateButton);
    addAndMakeVisible (loadStateButton);

    searchBox.setTextToShowWhenEmpty ("Filter plugins (e.g. Waves, UAD, Keyscape)...", kMuted);
    searchBox.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff101613));
    searchBox.setColour (juce::TextEditor::textColourId, kCream);
    searchBox.setColour (juce::TextEditor::outlineColourId, kPanelBorder);
    searchBox.onTextChange = [this] { refreshFilteredList(); };
    addAndMakeVisible (searchBox);

    pluginListBox.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff101613));
    pluginListBox.setColour (juce::ListBox::outlineColourId, kPanelBorder);
    pluginListBox.setRowHeight (30);
    addAndMakeVisible (pluginListBox);

    activePluginLabel.setColour (juce::Label::textColourId, kCream);
    activePluginLabel.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    activePluginLabel.setText ("Track 1 Plugin: (none loaded)", juce::dontSendNotification);
    addAndMakeVisible (activePluginLabel);

    statusLabel.setColour (juce::Label::textColourId, kMuted);
    statusLabel.setFont (juce::FontOptions (13.0f, juce::Font::plain));
    addAndMakeVisible (statusLabel);

    refreshFilteredList();
    setStatus ("Ready. Click 'Scan AU + VST3' to index installed plugins (Waves, UAD, Keyscape, etc.).");
}

PluginHostView::~PluginHostView() = default;

void PluginHostView::paint (juce::Graphics& g)
{
    g.setColour (kPanelBg);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    g.setColour (kPanelBorder);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 8.0f, 1.0f);
}

void PluginHostView::resized()
{
    auto area = getLocalBounds().reduced (16);

    auto topRow = area.removeFromTop (36);
    scanButton.setBounds (topRow.removeFromLeft (150));
    topRow.removeFromLeft (10);
    audioSetButton.setBounds (topRow.removeFromLeft (130));
    topRow.removeFromLeft (10);
    playButton.setBounds (topRow.removeFromLeft (120));

    area.removeFromTop (12);
    searchBox.setBounds (area.removeFromTop (32));

    area.removeFromTop (10);
    auto bottomStatus = area.removeFromBottom (26);
    statusLabel.setBounds (bottomStatus);

    area.removeFromBottom (8);
    auto actionRow = area.removeFromBottom (38);
    loadButton.setBounds (actionRow.removeFromLeft (160));
    actionRow.removeFromLeft (10);
    guiButton.setBounds (actionRow.removeFromLeft (160));
    actionRow.removeFromLeft (10);
    saveStateButton.setBounds (actionRow.removeFromLeft (160));
    actionRow.removeFromLeft (10);
    loadStateButton.setBounds (actionRow.removeFromLeft (160));

    area.removeFromBottom (10);
    activePluginLabel.setBounds (area.removeFromBottom (28));

    area.removeFromBottom (8);
    pluginListBox.setBounds (area);
}

int PluginHostView::getNumRows()
{
    return filteredPlugins.size();
}

void PluginHostView::paintListBoxItem (int rowNumber, juce::Graphics& g,
                                       int width, int height, bool rowIsSelected)
{
    if (rowNumber < 0 || rowNumber >= filteredPlugins.size())
        return;

    const auto& desc = filteredPlugins.getReference (rowNumber);

    if (rowIsSelected)
    {
        g.fillAll (kRowSelected);
        g.setColour (kAmber);
        g.fillRect (0, 0, 3, height);
    }

    g.setColour (kCream);
    g.setFont (juce::FontOptions (13.5f, juce::Font::plain));
    auto label = desc.name + "  [" + desc.pluginFormatName + "]  -  " + desc.manufacturerName;
    if (desc.isInstrument)
        label += "  (Instrument)";

    g.drawText (label, 12, 0, width - 20, height, juce::Justification::centredLeft, true);
}

void PluginHostView::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (row >= 0 && row < filteredPlugins.size())
    {
        pluginListBox.selectRow (row);
        loadSelectedPlugin();
    }
}

void PluginHostView::scanPlugins()
{
    auto& knownList = engine.getPluginManager().knownPluginList;
    auto& formatManager = engine.getPluginManager().pluginFormatManager;

    int addedCount = 0;
    juce::StringArray failedPlugins;

    for (auto* format : formatManager.getFormats())
    {
        const auto name = format->getName();
        if (name != "AudioUnit" && name != "VST3")
            continue;

        juce::FileSearchPath searchPaths = format->getDefaultLocationsToSearch();
        juce::PluginDirectoryScanner scanner (knownList,
                                              *format,
                                              searchPaths,
                                              true,
                                              deadMansPedalFile,
                                              false);

        juce::String pluginBeingScanned;
        while (scanner.scanNextFile (true, pluginBeingScanned))
        {
            ++addedCount;
        }

        failedPlugins.addArray (scanner.getFailedFiles());
    }

    if (auto xml = knownList.createXml())
        xml->writeTo (pluginListFile);

    refreshFilteredList();

    juce::String msg = "Scan complete: " + juce::String (knownList.getNumTypes()) + " AU/VST3 plugins indexed.";
    if (! failedPlugins.isEmpty())
        msg += " (" + juce::String (failedPlugins.size()) + " skipped/failed).";
    setStatus (msg);
}

void PluginHostView::refreshFilteredList()
{
    filteredPlugins.clear();
    const auto query = searchBox.getText().trim().toLowerCase();

    for (const auto& desc : engine.getPluginManager().knownPluginList.getTypes())
    {
        if (query.isEmpty()
            || desc.name.toLowerCase().contains (query)
            || desc.manufacturerName.toLowerCase().contains (query)
            || desc.pluginFormatName.toLowerCase().contains (query))
        {
            filteredPlugins.add (desc);
        }
    }

    pluginListBox.updateContent();
    pluginListBox.repaint();
}

void PluginHostView::loadSelectedPlugin()
{
    const auto row = pluginListBox.getSelectedRow();
    if (row < 0 || row >= filteredPlugins.size())
    {
        setStatus ("Select a plugin from the list first.");
        return;
    }

    auto* track = getTestTrack();
    if (track == nullptr)
    {
        setStatus ("Could not find Track 1.");
        return;
    }

    const auto& desc = filteredPlugins.getReference (row);

    // Replace any previous external test plugin on Track 1
    for (int i = track->pluginList.size(); --i >= 0;)
    {
        if (dynamic_cast<te::ExternalPlugin*> (track->pluginList[i]) != nullptr)
            track->pluginList[i]->deleteFromParent();
    }

    auto plugin = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
    if (plugin == nullptr)
    {
        setStatus ("Failed to instantiate: " + desc.name);
        return;
    }

    track->pluginList.insertPlugin (*plugin, 0, nullptr);
    activePluginLabel.setText ("Track 1 Plugin: " + desc.name + " [" + desc.pluginFormatName + "]",
                               juce::dontSendNotification);
    setStatus ("Loaded " + desc.name + ". Click 'Open Plugin GUI' to verify editor rendering.");
}

void PluginHostView::openActivePluginGUI()
{
    auto ext = getActiveExternalPlugin();
    if (ext == nullptr)
    {
        setStatus ("No external plugin loaded on Track 1 yet.");
        return;
    }

    ext->showWindowExplicitly();
    setStatus ("Opened GUI for " + ext->getName());
}

void PluginHostView::saveEditState()
{
    // Flush external plugin chunk state into Edit ValueTree before serializing
    if (auto ext = getActiveExternalPlugin())
        ext->flushPluginStateToValueTree();

    if (auto xml = edit.state.createXml())
    {
        if (xml->writeTo (stateSnapshotFile))
        {
            setStatus ("Saved Edit + plugin state to: " + stateSnapshotFile.getFullPathName());
            return;
        }
    }

    setStatus ("Failed to save state snapshot.");
}

void PluginHostView::loadEditState()
{
    if (! stateSnapshotFile.existsAsFile())
    {
        setStatus ("No saved snapshot found yet. Click 'Save State (.xml)' first.");
        return;
    }

    auto xml = juce::XmlDocument::parse (stateSnapshotFile);
    if (xml == nullptr)
    {
        setStatus ("Could not parse saved state XML.");
        return;
    }

    auto restoredTree = juce::ValueTree::fromXml (*xml);
    if (! restoredTree.isValid())
    {
        setStatus ("Restored ValueTree is invalid.");
        return;
    }

    edit.state.copyPropertiesAndChildrenFrom (restoredTree, nullptr);

    if (auto ext = getActiveExternalPlugin())
    {
        activePluginLabel.setText ("Track 1 Plugin: " + ext->getName() + " (restored)",
                                   juce::dontSendNotification);
        setStatus ("Restored Edit + plugin state for " + ext->getName() + ". Open GUI to verify preset recall.");
    }
    else
    {
        activePluginLabel.setText ("Track 1 Plugin: (none in snapshot)", juce::dontSendNotification);
        setStatus ("Restored snapshot, but no external plugin was found on Track 1.");
    }
}

void PluginHostView::openAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (
        engine.getDeviceManager().deviceManager,
        0, 2,   // min/max inputs
        0, 2,   // min/max outputs
        true,   // show MIDI inputs
        true,   // show MIDI outputs
        true,   // stereo pairs
        false);
    selector->setSize (520, 440);

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned (selector);
    opts.dialogTitle = "Audio / MIDI Device Settings";
    opts.dialogBackgroundColour = kPanelBg;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.launchAsync();
}

void PluginHostView::toggleTransport()
{
    auto& transport = edit.getTransport();
    if (transport.isPlaying())
    {
        transport.stop (false, false);
        setStatus ("Transport stopped.");
    }
    else
    {
        transport.play (false);
        setStatus ("Transport playing.");
    }
}

void PluginHostView::setStatus (const juce::String& text)
{
    statusLabel.setText (text, juce::dontSendNotification);
}

te::AudioTrack* PluginHostView::getTestTrack()
{
    auto tracks = te::getAudioTracks (edit);
    return tracks.isEmpty() ? nullptr : tracks.getFirst();
}

te::ExternalPlugin::Ptr PluginHostView::getActiveExternalPlugin()
{
    if (auto* track = getTestTrack())
    {
        for (auto* p : track->pluginList)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                return te::ExternalPlugin::Ptr (ext);
        }
    }
    return nullptr;
}
