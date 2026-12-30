#include "PluginHostView.h"
#include "PluginSlotMenu.h"
#include "TrackSends.h"

namespace
{
    const juce::Colour kPanelBg     { 0xff19231e };
    const juce::Colour kPanelBorder { 0xff2d3d35 };
    const juce::Colour kAmber       { 0xffc88a36 };
    const juce::Colour kRecordRed   { 0xffb83c3c };
    const juce::Colour kPurplePlay  { 0xff6e4fa3 };
    const juce::Colour kCream       { 0xfff2ebd9 };
    const juce::Colour kMuted       { 0xff9d9788 };
    const juce::Colour kRowSelected { 0xff2b3e34 };

    juce::String friendlyScanName (const juce::String& formatName, const juce::String& fileOrId)
    {
        if (formatName == "VST3")
        {
            juce::File f (fileOrId);
            auto n = f.getFileNameWithoutExtension();
            return n.isNotEmpty() ? n : fileOrId;
        }
        auto slash = fileOrId.lastIndexOfChar ('/');
        return slash >= 0 ? fileOrId.substring (slash + 1) : fileOrId;
    }

    int timeoutForPlugin (const juce::String& displayName)
    {
        const auto lower = displayName.toLowerCase();
        if (lower.contains ("waveshell") || lower.contains ("uad")
            || lower.contains ("kontakt") || lower.contains ("komplete")
            || lower.contains ("keyscape") || lower.contains ("omnisphere")
            || lower.contains ("analog lab") || lower.contains ("trilian"))
        {
            return 45000; // Shell / large sampler bundles can take longer to enumerate
        }
        return 15000;
    }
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
    scanTempDir       = appDir.getChildFile ("scan_tmp");
    scanTempDir.createDirectory();

    // Clean up any stale in-process dead-man's-pedal file from older builds
    deadMansPedalFile.deleteFile();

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
    styleButton (clearBlacklistButton, kPanelBorder);
    styleButton (filterAllBtn, kAmber.darker (0.25f));
    styleButton (filterInstBtn, kPanelBorder);
    styleButton (filterFxBtn, kPanelBorder);
    styleButton (dedupeBtn, juce::Colour (0xff2e5c44));
    styleButton (audioSetButton, kPanelBorder);
    styleButton (playButton, kPurplePlay);
    styleButton (loadButton, kAmber.darker (0.2f));
    styleButton (guiButton, kPanelBorder.brighter (0.1f));
    styleButton (saveStateButton, kPanelBorder);
    styleButton (loadStateButton, kPanelBorder);

    scanButton.onClick           = [this] { toggleScanPlugins(); };
    clearBlacklistButton.onClick = [this] { clearBlacklist(); };
    filterAllBtn.onClick         = [this] { setCategoryFilter (CategoryFilter::All); };
    filterInstBtn.onClick        = [this] { setCategoryFilter (CategoryFilter::Instruments); };
    filterFxBtn.onClick          = [this] { setCategoryFilter (CategoryFilter::AudioFx); };
    dedupeBtn.onClick            = [this]
    {
        dedupeFormats = ! dedupeFormats;
        dedupeBtn.setButtonText (dedupeFormats ? "Best (No Dupes)" : "All Formats");
        dedupeBtn.setColour (juce::TextButton::buttonColourId, dedupeFormats ? juce::Colour (0xff2e5c44) : kPanelBorder);
        refreshFilteredList();
    };
    audioSetButton.onClick       = [this] { openAudioSettings(); };
    playButton.onClick           = [this] { toggleTransport(); };
    loadButton.onClick           = [this] { loadSelectedPlugin(); };
    guiButton.onClick            = [this] { openActivePluginGUI(); };
    saveStateButton.onClick      = [this] { saveEditState(); };
    loadStateButton.onClick      = [this] { loadEditState(); };

    addAndMakeVisible (scanButton);
    addAndMakeVisible (clearBlacklistButton);
    addAndMakeVisible (filterAllBtn);
    addAndMakeVisible (filterInstBtn);
    addAndMakeVisible (filterFxBtn);
    addAndMakeVisible (dedupeBtn);
    addAndMakeVisible (audioSetButton);
    addAndMakeVisible (playButton);
    addAndMakeVisible (loadButton);
    addAndMakeVisible (guiButton);
    addAndMakeVisible (saveStateButton);
    addAndMakeVisible (loadStateButton);

    searchBox.setTextToShowWhenEmpty ("Search plugins, roles, guitar amps, or genres (e.g. keys, guitar, worship, morgan)...", kMuted);
    searchBox.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff101613));
    searchBox.setColour (juce::TextEditor::textColourId, kCream);
    searchBox.setColour (juce::TextEditor::outlineColourId, kPanelBorder);
    searchBox.onTextChange = [this] { refreshFilteredList(); };
    addAndMakeVisible (searchBox);

    rebuildRoleAndVibePills();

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
    const int numKnown = engine.getPluginManager().knownPluginList.getNumTypes();
    if (numKnown > 0)
        setStatus ("Loaded " + juce::String (numKnown) + " indexed AU/VST3 plugins. Click 'Scan AU + VST3' to check for new ones.");
    else
        setStatus ("Ready. Click 'Scan AU + VST3' to scan installed plugins in the background (crash/hang protected).");
}

PluginHostView::~PluginHostView()
{
    stopAsyncScan();
}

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

    auto topRow = area.removeFromTop (34);
    scanButton.setBounds (topRow.removeFromLeft (136));
    topRow.removeFromLeft (6);
    clearBlacklistButton.setBounds (topRow.removeFromLeft (106));
    topRow.removeFromLeft (12);
    filterAllBtn.setBounds (topRow.removeFromLeft (52));
    topRow.removeFromLeft (4);
    filterInstBtn.setBounds (topRow.removeFromLeft (92));
    topRow.removeFromLeft (4);
    filterFxBtn.setBounds (topRow.removeFromLeft (80));
    topRow.removeFromLeft (8);
    dedupeBtn.setBounds (topRow.removeFromLeft (112));
    playButton.setBounds (topRow.removeFromRight (96));
    topRow.removeFromRight (6);
    audioSetButton.setBounds (topRow.removeFromRight (118));

    area.removeFromTop (10);
    searchBox.setBounds (area.removeFromTop (30));

    auto layoutRowBtns = [] (juce::Rectangle<int> row, juce::OwnedArray<juce::TextButton>& btns)
    {
        if (btns.isEmpty()) return;
        const int gap = 4;
        const int availW = juce::jmax (1, row.getWidth() - (btns.size() - 1) * gap);
        juce::Array<int> ws;
        int tot = 0;
        for (auto* b : btns) { const int w = juce::jmax (42, b->getButtonText().length() * 7 + 18); ws.add (w); tot += w; }
        int x = 0;
        for (int i = 0; i < btns.size(); ++i)
        {
            const int bw = (i + 1 == btns.size())
                ? juce::jmax (28, row.getWidth() - x)
                : juce::jmax (28, (availW * ws[i]) / juce::jmax (1, tot));
            btns[i]->setBounds (row.getX() + x, row.getY(), bw, row.getHeight());
            x += bw + gap;
        }
    };

    if (! roleFilterBtns.isEmpty())
    {
        area.removeFromTop (6);
        layoutRowBtns (area.removeFromTop (24), roleFilterBtns);
    }
    if (! vibeFilterBtns.isEmpty())
    {
        area.removeFromTop (5);
        layoutRowBtns (area.removeFromTop (22), vibeFilterBtns);
    }

    area.removeFromTop (8);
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

    const auto kind = desc.isInstrument ? TabLogicPluginSlots::SlotKind::Instrument
                                        : TabLogicPluginSlots::SlotKind::AudioFx;
    const auto cat = TabLogicPluginSlots::classifyPluginCategory (desc, kind);
    const auto sub = TabLogicPluginSlots::getPluginSubTag (desc, kind);

    g.setColour (kCream);
    g.setFont (juce::FontOptions (13.0f, juce::Font::plain));
    auto label = desc.name + "  [" + desc.pluginFormatName + "]  -  " + desc.manufacturerName + "  |  " + cat;
    if (sub.isNotEmpty())
        label += " (" + sub + ")";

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

void PluginHostView::toggleScanPlugins()
{
    if (scanState != nullptr && scanState->running.load())
        stopAsyncScan();
    else
        startAsyncScan();
}

void PluginHostView::saveKnownPluginList()
{
    auto& knownList = engine.getPluginManager().knownPluginList;
    if (auto xml = knownList.createXml())
    {
        auto tmp = pluginListFile.getSiblingFile (pluginListFile.getFileName() + ".tmp");
        if (xml->writeTo (tmp))
            tmp.moveFileTo (pluginListFile);
    }
    unsavedScanUpdates = 0;
}

void PluginHostView::clearBlacklist()
{
    if (scanState != nullptr && scanState->running.load())
    {
        setStatus ("Stop the active scan before clearing skipped plugins.");
        return;
    }

    auto& knownList = engine.getPluginManager().knownPluginList;
    const int count = knownList.getBlacklistedFiles().size();
    knownList.clearBlacklistedFiles();
    saveKnownPluginList();
    setStatus ("Cleared " + juce::String (count) + " skipped/blacklisted plugin(s). Click 'Scan AU + VST3' to retry them.");
}

void PluginHostView::stopAsyncScan()
{
    if (scanState == nullptr)
        return;

    scanState->cancel.store (true);
    if (scanState->coordinatorThread.joinable())
        scanState->coordinatorThread.join();

    scanState.reset();
    saveKnownPluginList();

    scanButton.setButtonText ("Scan AU + VST3");
    scanButton.setColour (juce::TextButton::buttonColourId, kAmber.darker (0.15f));
    refreshFilteredList();
    setStatus ("Scan stopped. " + juce::String (engine.getPluginManager().knownPluginList.getNumTypes())
               + " plugins saved (resume anytime).");
}

void PluginHostView::startAsyncScan()
{
    stopAsyncScan();

    auto& knownList     = engine.getPluginManager().knownPluginList;
    auto& formatManager = engine.getPluginManager().pluginFormatManager;

    std::vector<ScanJob> jobs;
    const auto blacklisted = knownList.getBlacklistedFiles();

    // Enumerate candidates quickly on startup (does not instantiate any plugins)
    for (auto* format : formatManager.getFormats())
    {
        const auto formatName = format->getName();
        if (formatName != "AudioUnit" && formatName != "VST3")
            continue;

        const auto searchPaths = format->getDefaultLocationsToSearch();
        const auto candidates  = format->searchPathsForPlugins (searchPaths, true, false);

        for (const auto& fileOrId : candidates)
        {
            if (blacklisted.contains (fileOrId))
                continue;
            if (knownList.isListingUpToDate (fileOrId, *format))
                continue;

            ScanJob job;
            job.formatName  = formatName;
            job.fileOrId    = fileOrId;
            job.displayName = friendlyScanName (formatName, fileOrId);
            job.timeoutMs   = timeoutForPlugin (job.displayName);
            jobs.push_back (std::move (job));
        }
    }

    if (jobs.empty())
    {
        refreshFilteredList();
        setStatus ("All plugins already up to date (" + juce::String (knownList.getNumTypes())
                   + " indexed, " + juce::String (blacklisted.size()) + " skipped).");
        return;
    }

    scanState = std::make_unique<ScanState>();
    scanState->jobs = std::move (jobs);
    scanState->running.store (true);

    scanButton.setButtonText ("Stop Scan");
    scanButton.setColour (juce::TextButton::buttonColourId, kRecordRed);

    const int totalJobs = static_cast<int> (scanState->jobs.size());
    setStatus ("Scanning 0/" + juce::String (totalJobs) + " plugins out-of-process...");

    auto exePath   = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    auto tempDir   = scanTempDir;
    auto* statePtr = scanState.get();
    juce::Component::SafePointer<PluginHostView> safeThis (this);

    statePtr->coordinatorThread = std::thread ([safeThis, statePtr, exePath, tempDir, totalJobs]
    {
        const int numWorkers = juce::jlimit (1, 4, totalJobs);
        std::vector<std::thread> workers;
        workers.reserve (static_cast<size_t> (numWorkers));

        auto workerFn = [safeThis, statePtr, exePath, tempDir, totalJobs] (int workerIdx)
        {
            while (! statePtr->cancel.load())
            {
                const int idx = statePtr->nextIndex.fetch_add (1);
                if (idx >= totalJobs)
                    break;

                const auto& job = statePtr->jobs[static_cast<size_t> (idx)];
                auto outXmlFile = tempDir.getChildFile ("scan_" + juce::String (workerIdx)
                                                        + "_" + juce::String (idx) + ".xml");
                outXmlFile.deleteFile();

                juce::StringArray args;
                args.add (exePath);
                args.add ("--scan-plugin");
                args.add (job.formatName);
                args.add (juce::Base64::toBase64 (job.fileOrId));
                args.add (outXmlFile.getFullPathName());

                juce::ChildProcess child;
                bool ok = false;
                bool timedOut = false;

                if (child.start (args, 0))
                {
                    const double deadline = juce::Time::getMillisecondCounterHiRes() + static_cast<double> (job.timeoutMs);
                    while (child.isRunning())
                    {
                        if (statePtr->cancel.load())
                        {
                            child.kill();
                            outXmlFile.deleteFile();
                            return;
                        }
                        if (juce::Time::getMillisecondCounterHiRes() > deadline)
                        {
                            timedOut = true;
                            child.kill();
                            break;
                        }
                        juce::Thread::sleep (25);
                    }

                    if (! timedOut && child.getExitCode() == 0 && outXmlFile.existsAsFile())
                        ok = true;
                }

                juce::Array<juce::PluginDescription> discovered;
                if (ok)
                {
                    if (auto xml = juce::XmlDocument::parse (outXmlFile))
                    {
                        for (auto* childEl : xml->getChildIterator())
                        {
                            juce::PluginDescription desc;
                            if (desc.loadFromXml (*childEl))
                                discovered.add (desc);
                        }
                    }
                    else
                    {
                        ok = false;
                    }
                }
                outXmlFile.deleteFile();

                const int done = statePtr->completedCount.fetch_add (1) + 1;
                if (ok)
                    statePtr->foundCount.fetch_add (discovered.size());
                else
                    statePtr->failedCount.fetch_add (1);

                const int failedSoFar = statePtr->failedCount.load();
                const auto fileOrId   = job.fileOrId;
                const auto fmtName    = job.formatName;
                const auto dispName   = job.displayName;

                juce::MessageManager::callAsync ([safeThis, ok, timedOut, discovered, fileOrId,
                                                  fmtName, dispName, done, totalJobs, failedSoFar]
                {
                    if (safeThis == nullptr)
                        return;

                    auto& list = safeThis->engine.getPluginManager().knownPluginList;
                    if (ok)
                    {
                        for (const auto& d : discovered)
                            list.addType (d);
                    }
                    else
                    {
                        list.addToBlacklist (fileOrId);
                    }

                    ++safeThis->unsavedScanUpdates;
                    if (safeThis->unsavedScanUpdates >= 15)
                        safeThis->saveKnownPluginList();

                    if (done % 4 == 0 || done == totalJobs || ! discovered.isEmpty())
                        safeThis->refreshFilteredList();

                    juce::String status = "Scanning [" + juce::String (done) + "/" + juce::String (totalJobs)
                                        + "] " + fmtName + ": " + dispName
                                        + "  (" + juce::String (list.getNumTypes()) + " total";
                    if (failedSoFar > 0)
                        status += ", " + juce::String (failedSoFar) + (timedOut ? " timed out/skipped" : " skipped");
                    status += ")";
                    safeThis->setStatus (status);
                });
            }
        };

        for (int w = 0; w < numWorkers; ++w)
            workers.emplace_back (workerFn, w);

        for (auto& t : workers)
            if (t.joinable())
                t.join();

        const bool wasCancelled = statePtr->cancel.load();
        const int failedTotal   = statePtr->failedCount.load();
        statePtr->running.store (false);

        if (! wasCancelled)
        {
            juce::MessageManager::callAsync ([safeThis, failedTotal]
            {
                if (safeThis == nullptr)
                    return;

                if (safeThis->scanState != nullptr && safeThis->scanState->coordinatorThread.joinable())
                    safeThis->scanState->coordinatorThread.join();
                safeThis->scanState.reset();

                safeThis->saveKnownPluginList();
                safeThis->refreshFilteredList();
                safeThis->scanButton.setButtonText ("Scan AU + VST3");
                safeThis->scanButton.setColour (juce::TextButton::buttonColourId, kAmber.darker (0.15f));

                const int totalIndexed = safeThis->engine.getPluginManager().knownPluginList.getNumTypes();
                juce::String msg = "Scan complete: " + juce::String (totalIndexed) + " AU/VST3 plugins indexed.";
                if (failedTotal > 0)
                    msg += " (" + juce::String (failedTotal) + " crashed/timed out & skipped).";
                safeThis->setStatus (msg);
            });
        }
    });
}

void PluginHostView::setCategoryFilter (CategoryFilter filter)
{
    categoryFilter = filter;
    selectedRoleFilter = "All";
    selectedVibeFilter = "All";
    filterAllBtn.setColour  (juce::TextButton::buttonColourId, filter == CategoryFilter::All         ? kAmber.darker (0.25f) : kPanelBorder);
    filterInstBtn.setColour (juce::TextButton::buttonColourId, filter == CategoryFilter::Instruments ? kPurplePlay           : kPanelBorder);
    filterFxBtn.setColour   (juce::TextButton::buttonColourId, filter == CategoryFilter::AudioFx     ? juce::Colour (0xff396049) : kPanelBorder);
    rebuildRoleAndVibePills();
    resized();
    refreshFilteredList();
}

void PluginHostView::rebuildRoleAndVibePills()
{
    roleFilterBtns.clear();
    vibeFilterBtns.clear();

    if (categoryFilter == CategoryFilter::All)
        return;

    const auto kind = (categoryFilter == CategoryFilter::Instruments)
        ? TabLogicPluginSlots::SlotKind::Instrument
        : TabLogicPluginSlots::SlotKind::AudioFx;

    for (const auto& c : TabLogicPluginSlots::getCategoriesForKind (kind))
    {
        auto* b = new juce::TextButton (c);
        const bool on = (c == selectedRoleFilter);
        const bool isGtr = (kind == TabLogicPluginSlots::SlotKind::AudioFx && c == "Guitar");
        b->setColour (juce::TextButton::buttonColourId, on ? (isGtr ? juce::Colour (0xff8c5124) : kRowSelected) : kPanelBorder);
        b->setColour (juce::TextButton::textColourOffId, on ? kCream : kMuted);
        b->onClick = [this, c]
        {
            selectedRoleFilter = c;
            selectedVibeFilter = "All";
            rebuildRoleAndVibePills();
            resized();
            refreshFilteredList();
        };
        roleFilterBtns.add (b);
        addAndMakeVisible (b);
    }

    for (const auto& v : TabLogicPluginSlots::getVibesForSelection (kind, selectedRoleFilter))
    {
        auto* b = new juce::TextButton (v);
        const bool on = (v == selectedVibeFilter);
        b->setColour (juce::TextButton::buttonColourId, on ? kAmber.darker (0.35f) : kPanelBorder.darker (0.15f));
        b->setColour (juce::TextButton::textColourOffId, on ? kCream : kMuted);
        b->onClick = [this, v]
        {
            selectedVibeFilter = v;
            rebuildRoleAndVibePills();
            resized();
            refreshFilteredList();
        };
        vibeFilterBtns.add (b);
        addAndMakeVisible (b);
    }
}

void PluginHostView::refreshFilteredList()
{
    filteredPlugins.clear();
    const auto query = searchBox.getText().trim();

    std::vector<juce::PluginDescription> pool;
    for (const auto& desc : engine.getPluginManager().knownPluginList.getTypes())
    {
        if (categoryFilter == CategoryFilter::Instruments && ! desc.isInstrument)
            continue;
        if (categoryFilter == CategoryFilter::AudioFx && desc.isInstrument)
            continue;

        const auto kind = desc.isInstrument ? TabLogicPluginSlots::SlotKind::Instrument
                                            : TabLogicPluginSlots::SlotKind::AudioFx;
        if (categoryFilter != CategoryFilter::All)
        {
            if (! TabLogicPluginSlots::pluginMatchesCategory (desc, kind, selectedRoleFilter))
                continue;
            if (! TabLogicPluginSlots::pluginMatchesVibe (desc, kind, selectedRoleFilter, selectedVibeFilter))
                continue;
        }
        if (! TabLogicPluginSlots::matchesMultiWordQuery (desc, query))
            continue;

        pool.push_back (desc);
    }

    std::sort (pool.begin(), pool.end(), [] (const auto& a, const auto& b)
    {
        return a.name.compareIgnoreCase (b.name) < 0;
    });

    if (dedupeFormats)
        pool = TabLogicPluginSlots::dedupeBestPlugins (pool);

    for (const auto& d : pool)
        filteredPlugins.add (d);

    pluginListBox.updateContent();
    pluginListBox.repaint();
}

void PluginHostView::triggerScan()
{
    toggleScanPlugins();
}

void PluginHostView::clearTrackExternalPlugins()
{
    auto* track = getTestTrack();
    if (track == nullptr) return;
    for (int i = track->pluginList.size(); --i >= 0;)
        if (dynamic_cast<te::ExternalPlugin*> (track->pluginList[i]) != nullptr)
            track->pluginList[i]->deleteFromParent();
    setSelectedTrackIndex (selectedTrackIdx);
    setStatus ("Cleared external plugins on " + track->getName() + ".");
    if (onPluginChanged)
        onPluginChanged();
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
        setStatus ("Could not find selected track.");
        return;
    }

    const auto& desc = filteredPlugins.getReference (row);
    const auto kind = desc.isInstrument ? TabLogicPluginSlots::SlotKind::Instrument
                                        : TabLogicPluginSlots::SlotKind::AudioFx;
    juce::String err;
    auto* ext = TabLogicPluginSlots::loadPluginIntoSlot (edit, *track, desc, kind, nullptr, true, &err);
    if (ext == nullptr)
    {
        setStatus (err.isNotEmpty() ? err : ("Failed to load " + desc.name));
        return;
    }

    setSelectedTrackIndex (selectedTrackIdx);
    setStatus ("Loaded " + desc.name + " [" + desc.pluginFormatName + "] on " + track->getName()
               + " (floating GUI opened - press Cmd+K for Musical Typing or click Piano Roll keys to play).");
    if (onPluginChanged)
        onPluginChanged();
}

void PluginHostView::openActivePluginGUI()
{
    auto ext = getActiveExternalPlugin();
    if (ext == nullptr)
    {
        setStatus ("No external plugin loaded on this track yet.");
        return;
    }

    ext->showWindowExplicitly();
    if (ext->windowState != nullptr && ext->windowState->pluginWindow != nullptr)
        ext->windowState->pluginWindow->toFront (true);
    setStatus ("Opened floating GUI for " + ext->getName());
}

void PluginHostView::saveEditState()
{
    auto ext = getActiveExternalPlugin();
    if (ext == nullptr)
    {
        setStatus ("Load an AU or VST3 plugin on Track 1 first.");
        return;
    }

    // Flush external plugin chunk state into its Tracktion ValueTree before serializing
    ext->flushPluginStateToValueTree();

    if (auto xml = ext->state.createXml())
    {
        if (xml->writeTo (stateSnapshotFile))
        {
            setStatus ("Saved " + ext->getName() + " plugin state to: " + stateSnapshotFile.getFullPathName());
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

    if (auto ext = getActiveExternalPlugin())
    {
        ext->restorePluginStateFromValueTree (restoredTree);
        activePluginLabel.setText ("Track 1 Plugin: " + ext->getName() + " (restored)",
                                   juce::dontSendNotification);
        setStatus ("Restored XML state for " + ext->getName() + ". Open GUI to verify preset recall.");
    }
    else
    {
        setStatus ("Load the target plugin on Track 1 first, then click 'Load State (.xml)'.");
    }
}

void PluginHostView::openAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (
        engine.getDeviceManager().deviceManager,
        0, 18,  // min/max inputs (supports 8-ch Behringer & 18-ch Focusrite Clarett 8PreX + ADAT!)
        0, 18,  // min/max outputs (supports FOH 1-2, IEM 3-4, Stems 5-6, Aux 7-8+)
        true,   // show MIDI inputs
        true,   // show MIDI outputs
        false,  // show individual mono preamp channels 1..8+ as well as pairs
        false);
    selector->setSize (560, 520);

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned (selector);
    opts.dialogTitle = "Audio / MIDI Device Settings (Focusrite Clarett 8PreX / Behringer 8-Ch)";
    opts.dialogBackgroundColour = kPanelBg;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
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

void PluginHostView::setSelectedTrackIndex (int idx)
{
    selectedTrackIdx = juce::jmax (0, idx);
    auto* t = getTestTrack();
    loadButton.setButtonText (t != nullptr ? ("Load on T" + juce::String (selectedTrackIdx + 1)) : "Load on Track");
    if (auto ext = getActiveExternalPlugin())
        activePluginLabel.setText ("Track " + juce::String (selectedTrackIdx + 1) + " (" + t->getName() + "): "
                                   + ext->getName() + " [" + ext->desc.pluginFormatName + "]",
                                   juce::dontSendNotification);
    else if (t != nullptr)
        activePluginLabel.setText ("Track " + juce::String (selectedTrackIdx + 1) + " (" + t->getName() + "): (no plugin loaded)",
                                   juce::dontSendNotification);
}

te::AudioTrack* PluginHostView::getTestTrack()
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (tracks.isEmpty()) return nullptr;
    return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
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
