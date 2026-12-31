#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"

#include <algorithm>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace te = tracktion;

/**
 * Prosody Studio — Fast Smart Sample & Loop Browser:
 *  - Auto-indexes ~/Music/Samples (and Luke Drum Samples, Splice, Logic Loops, Dropbox Samples)
 *    on a background thread with zero UI stutter.
 *  - Organizes samples cleanly by:
 *      1. Pack / Subfolder sidebar (with file counts)
 *      2. Type pills: All | ★ Favorites | Loops | One-Shots
 *      3. Smart Category pills: All | Drums | Kick | Snare | Hat | Perc | Bass | Vocal | Pad/Keys | FX
 *      4. Instant Spotlight search + auto-detected BPM / Musical Key badges
 *  - Persistent ★ Favorites saved to ~/Library/TabLogicDAW/sample_favorites.txt
 *  - Instant Click-to-Audition through the active audio interface + Double-Click / "+ Drop" to insert at playhead!
 */
class SampleBrowserView : public juce::Component,
                          private juce::TextEditor::Listener
{
public:
    struct SampleItem
    {
        juce::File file;
        juce::String name;
        juce::String packName;
        juce::String category; // Drums, Kick, Snare, Hat, Perc, Bass, Vocal, Pad/Keys, FX, Other
        bool isLoop = false;
        int bpm = 0;
        juce::String keyTag;
        juce::int64 bytes = 0;
    };

    explicit SampleBrowserView (te::Edit& editToUse)
        : edit (editToUse),
          packModel (*this),
          sampleModel (*this)
    {
        formatManager.registerBasicFormats();
        loadFavorites();

        // Discover user's real sample roots on this Mac!
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        const std::vector<std::pair<juce::String, juce::File>> candidateRoots = {
            { "My Samples",  home.getChildFile ("Music/Samples") },
            { "Luke Drums",  home.getChildFile ("Music/Luke Drum Samples") },
            { "Logic Loops", home.getChildFile ("Music/Audio Music Apps/Loops and One-Shots") },
            { "Splice",      home.getChildFile ("Splice/sounds") },
            { "Dropbox",     home.getChildFile ("Rodgers Dropbox/Luke Rodgers/Samples") }
        };
        for (const auto& kv : candidateRoots)
            if (kv.second.isDirectory())
                sampleRoots.push_back (kv);
        if (sampleRoots.empty())
            sampleRoots.push_back ({ "Music", home.getChildFile ("Music") });

        titleLabel.setText ("SAMPLES & LOOPS", juce::dontSendNotification);
        titleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
        titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        addAndMakeVisible (titleLabel);

        countLabel.setFont (TabLogicTheme::lcdFont (9.2f));
        countLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        countLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (countLabel);

        addFolderBtn.setTooltip ("Add or browse another Samples folder on your Mac");
        addFolderBtn.onClick = [this] { pickCustomFolder(); };
        addAndMakeVisible (addFolderBtn);

        rescanBtn.setTooltip ("Rescan sample libraries");
        rescanBtn.onClick = [this] { startAsyncScan(); };
        addAndMakeVisible (rescanBtn);

        closeBtn.setTooltip ("Hide Samples & Loops Drawer");
        closeBtn.onClick = [this] { if (onRequestClose) onRequestClose(); };
        addAndMakeVisible (closeBtn);

        searchBox.setTextToShowWhenEmpty ("Search samples, loops, packs, BPM, key (e.g. kick, 128, vocal, pad)...",
                                          TabLogicTheme::kMutedCream.withAlpha (0.55f));
        searchBox.setFont (TabLogicTheme::uiFont (11.2f, false));
        searchBox.setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg);
        searchBox.setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
        searchBox.setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kWalnutEdge);
        searchBox.addListener (this);
        addAndMakeVisible (searchBox);

        // Type pills: All | ★ Favs | Loops | One-Shots
        static const char* kTypes[4] = { "All", "Favs", "Loops", "One-Shots" };
        for (int i = 0; i < 4; ++i)
        {
            auto* b = new juce::TextButton (i == 1 ? juce::String::fromUTF8 ("\xe2\x98\x85 Favs") : juce::String (kTypes[i]));
            b->onClick = [this, i] { typeFilter = i; updatePillColours(); applyFilters(); };
            typeButtons.add (b);
            addAndMakeVisible (b);
        }

        // Smart Instrument Category pills
        static const char* kCats[10] = { "All", "Kick", "Snare", "Hat", "Perc", "Drums", "Bass", "Vocal", "Pad/Keys", "FX" };
        for (int i = 0; i < 10; ++i)
        {
            juce::String c (kCats[i]);
            auto* b = new juce::TextButton (c);
            b->onClick = [this, c] { selectedCat = c; updatePillColours(); applyFilters(); };
            catButtons.add (b);
            addAndMakeVisible (b);
        }

        packList.setModel (&packModel);
        packList.setRowHeight (22);
        packList.setColour (juce::ListBox::backgroundColourId, TabLogicTheme::kPanelDark);
        packList.setColour (juce::ListBox::outlineColourId, TabLogicTheme::kWalnutEdge);
        addAndMakeVisible (packList);

        sampleList.setModel (&sampleModel);
        sampleList.setRowHeight (26);
        sampleList.setColour (juce::ListBox::backgroundColourId, TabLogicTheme::kForestBg.darker (0.12f));
        sampleList.setColour (juce::ListBox::outlineColourId, TabLogicTheme::kWalnutEdge);
        addAndMakeVisible (sampleList);

        // Bottom Audition + Live Scrubbable Waveform + Tempo-Sync + Drop-on-Track Bar
        autoPlayBtn.setClickingTogglesState (true);
        autoPlayBtn.setToggleState (true, juce::dontSendNotification);
        autoPlayBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kForestAccent);
        autoPlayBtn.setTooltip ("Auto-Audition sample immediately when clicked");
        addAndMakeVisible (autoPlayBtn);

        syncBpmBtn.setClickingTogglesState (true);
        syncBpmBtn.setToggleState (true, juce::dontSendNotification);
        syncBpmBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff275d73));
        syncBpmBtn.setTooltip ("Tempo-Sync Loop Audition: auto-matches loop BPM to your project tempo while previewing");
        addAndMakeVisible (syncBpmBtn);

        stopAuditionBtn.setTooltip ("Stop sample preview");
        stopAuditionBtn.onClick = [this] { stopAudition(); };
        addAndMakeVisible (stopAuditionBtn);

        insertBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop.darker (0.15f));
        insertBtn.setTooltip ("Drop selected sample onto active track at the Playhead (or Drag any row onto the Grid!)");
        insertBtn.onClick = [this] { insertSelectedSampleAtPlayhead(); };
        addAndMakeVisible (insertBtn);

        miniWave.onScrubNorm = [this] (double norm)
        {
            const double len = transportSource.getLengthInSeconds();
            if (len > 0.05)
                transportSource.setPosition (juce::jlimit (0.0, len - 0.01, norm * len));
        };
        addAndMakeVisible (miniWave);

        auditionLabel.setFont (TabLogicTheme::lcdFont (8.6f));
        auditionLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        auditionLabel.setText ("Click to audition  |  Drag onto Grid or Double-click to drop", juce::dontSendNotification);
        addAndMakeVisible (auditionLabel);

        updatePillColours();
        startAsyncScan();
    }

    ~SampleBrowserView() override
    {
        scanCancelled.store (true);
        stopAudition();
    }

    std::function<void (const juce::File& file)> onInsertSample;
    std::function<void ()> onRequestClose;

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);
        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (8, 8);
        auto top = a.removeFromTop (22);
        closeBtn.setBounds (top.removeFromRight (22));
        top.removeFromRight (4);
        rescanBtn.setBounds (top.removeFromRight (26));
        top.removeFromRight (4);
        addFolderBtn.setBounds (top.removeFromRight (58));
        top.removeFromRight (6);
        titleLabel.setBounds (top.removeFromLeft (114));
        countLabel.setBounds (top);

        a.removeFromTop (5);
        searchBox.setBounds (a.removeFromTop (26));

        a.removeFromTop (5);
        auto typeRow = a.removeFromTop (22);
        const int tw = (typeRow.getWidth() - 9) / 4;
        for (int i = 0; i < typeButtons.size(); ++i)
        {
            typeButtons[i]->setBounds (typeRow.removeFromLeft (tw));
            typeRow.removeFromLeft (3);
        }

        // 2 neat rows of 5 category pills
        a.removeFromTop (4);
        auto catRow1 = a.removeFromTop (20);
        const int cw1 = (catRow1.getWidth() - 12) / 5;
        for (int i = 0; i < 5 && i < catButtons.size(); ++i)
        {
            catButtons[i]->setBounds (catRow1.removeFromLeft (cw1));
            catRow1.removeFromLeft (3);
        }
        a.removeFromTop (3);
        auto catRow2 = a.removeFromTop (20);
        for (int i = 5; i < 10 && i < catButtons.size(); ++i)
        {
            catButtons[i]->setBounds (catRow2.removeFromLeft (cw1));
            catRow2.removeFromLeft (3);
        }

        a.removeFromTop (6);
        auto foot = a.removeFromBottom (76);
        auto footBtns = foot.removeFromBottom (24);
        autoPlayBtn.setBounds (footBtns.removeFromLeft (46));
        footBtns.removeFromLeft (3);
        syncBpmBtn.setBounds (footBtns.removeFromLeft (46));
        footBtns.removeFromLeft (3);
        stopAuditionBtn.setBounds (footBtns.removeFromLeft (42));
        footBtns.removeFromLeft (5);
        insertBtn.setBounds (footBtns);
        foot.removeFromBottom (4);
        miniWave.setBounds (foot.removeFromBottom (28));
        foot.removeFromBottom (2);
        auditionLabel.setBounds (foot);

        a.removeFromBottom (5);
        const int packW = juce::jlimit (96, 132, a.getWidth() * 34 / 100);
        packList.setBounds (a.removeFromLeft (packW));
        a.removeFromLeft (5);
        sampleList.setBounds (a);
    }

private:
    void textEditorTextChanged (juce::TextEditor&) override { applyFilters(); }

    static juce::File getFavoritesFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("sample_favorites.txt");
    }

    void loadFavorites()
    {
        favorites.clear();
        const auto f = getFavoritesFile();
        if (! f.existsAsFile()) return;
        juce::StringArray lines;
        f.readLines (lines);
        for (const auto& l : lines)
            if (l.trim().isNotEmpty())
                favorites.insert (l.trim());
    }

    void saveFavorites() const
    {
        juce::String out;
        for (const auto& p : favorites)
            out << p << "\n";
        getFavoritesFile().replaceWithText (out);
    }

    void toggleFavorite (const juce::String& path)
    {
        if (favorites.count (path) > 0) favorites.erase (path);
        else                            favorites.insert (path);
        saveFavorites();
        if (typeFilter == 1) applyFilters();
        else                 sampleList.repaint();
    }

    static SampleItem classifyFile (const juce::File& f, const juce::String& packName)
    {
        SampleItem item;
        item.file = f;
        item.name = f.getFileNameWithoutExtension();
        item.packName = packName;
        item.bytes = f.getSize();

        const auto hay = (packName + " " + f.getParentDirectory().getFileName() + " " + item.name).toLowerCase();

        // Loop vs One-Shot heuristic (name/folder keywords + file size > 280 KB)
        item.isLoop = hay.contains ("loop") || hay.contains ("bpm") || hay.contains ("groove")
                   || hay.contains ("break") || hay.contains ("phrase") || hay.contains ("progression")
                   || hay.contains ("stem") || item.bytes > 380000;

        // Smart BPM extraction (e.g. "128bpm", "128_bpm", "_95_")
        {
            juce::String digits;
            for (int i = 0; i < hay.length(); ++i)
            {
                const auto ch = hay[i];
                if (juce::CharacterFunctions::isDigit (ch))
                    digits += ch;
                else
                {
                    if (digits.length() >= 2 && digits.length() <= 3)
                    {
                        const int v = digits.getIntValue();
                        if (v >= 60 && v <= 185 && (hay.substring (i, i + 4).contains ("bpm") || item.isLoop))
                        {
                            item.bpm = v;
                            break;
                        }
                    }
                    digits.clear();
                }
            }
        }

        // Smart Category classification
        if (hay.contains ("kick") || hay.contains ("bd_") || hay.contains ("_bd") || hay.contains ("bassdrum"))
            item.category = "Kick";
        else if (hay.contains ("snare") || hay.contains ("clap") || hay.contains ("rim") || hay.contains ("sd_"))
            item.category = "Snare";
        else if (hay.contains ("hat") || hay.contains ("hh_") || hay.contains ("cymbal") || hay.contains ("crash") || hay.contains ("ride"))
            item.category = "Hat";
        else if (hay.contains ("perc") || hay.contains ("shaker") || hay.contains ("tamb") || hay.contains ("conga") || hay.contains ("bongo") || hay.contains ("tom"))
            item.category = "Perc";
        else if (hay.contains ("drum") || hay.contains ("kit") || hay.contains ("fill") || hay.contains ("break") || hay.contains ("808"))
            item.category = "Drums";
        else if (hay.contains ("bass") || hay.contains ("sub"))
            item.category = "Bass";
        else if (hay.contains ("vocal") || hay.contains ("vox") || hay.contains ("choir") || hay.contains ("chant") || hay.contains ("acapella"))
            item.category = "Vocal";
        else if (hay.contains ("pad") || hay.contains ("piano") || hay.contains ("key") || hay.contains ("synth") || hay.contains ("chord") || hay.contains ("rhodes") || hay.contains ("organ") || hay.contains ("string"))
            item.category = "Pad/Keys";
        else if (hay.contains ("fx") || hay.contains ("riser") || hay.contains ("sweep") || hay.contains ("impact") || hay.contains ("whoosh") || hay.contains ("foley") || hay.contains ("noise"))
            item.category = "FX";
        else
            item.category = "Other";

        return item;
    }

    void startAsyncScan()
    {
        if (isScanning.exchange (true)) return;
        countLabel.setText ("Scanning...", juce::dontSendNotification);
        const auto rootsCopy = sampleRoots;
        juce::Component::SafePointer<SampleBrowserView> safeThis (this);

        juce::Thread::launch ([safeThis, rootsCopy]
        {
            std::vector<SampleItem> found;
            found.reserve (4096);
            constexpr int kMaxSamples = 12000;

            for (const auto& kv : rootsCopy)
            {
                if (safeThis == nullptr || safeThis->scanCancelled.load()) return;
                const auto& rootName = kv.first;
                const auto& rootDir  = kv.second;
                if (! rootDir.isDirectory()) continue;

                // Top-level subfolders become Pack names for clean navigation!
                auto subDirs = rootDir.findChildFiles (juce::File::findDirectories, false);
                for (const auto& f : rootDir.findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.m4a;*.caf"))
                {
                    found.push_back (classifyFile (f, rootName));
                    if (static_cast<int> (found.size()) >= kMaxSamples) break;
                }
                for (const auto& sub : subDirs)
                {
                    if (safeThis == nullptr || safeThis->scanCancelled.load() || static_cast<int> (found.size()) >= kMaxSamples)
                        break;
                    const auto packNm = sub.getFileName();
                    for (const auto& f : sub.findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.m4a;*.caf"))
                    {
                        found.push_back (classifyFile (f, packNm));
                        if (static_cast<int> (found.size()) >= kMaxSamples) break;
                    }
                }
            }

            std::sort (found.begin(), found.end(), [] (const SampleItem& a, const SampleItem& b)
            {
                return a.name.compareIgnoreCase (b.name) < 0;
            });

            juce::MessageManager::callAsync ([safeThis, results = std::move (found)] () mutable
            {
                if (safeThis == nullptr) return;
                safeThis->allSamples = std::move (results);
                safeThis->isScanning.store (false);
                safeThis->rebuildPacks();
                safeThis->applyFilters();
            });
        });
    }

    void pickCustomFolder()
    {
        folderChooser = std::make_unique<juce::FileChooser> (
            "Choose a Samples / Loops Folder to Add",
            juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        juce::Component::SafePointer<SampleBrowserView> safeThis (this);
        folderChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                    [safeThis] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr) return;
            const auto dir = fc.getResult();
            if (! dir.isDirectory()) return;
            safeThis->sampleRoots.insert (safeThis->sampleRoots.begin(), { dir.getFileName(), dir });
            safeThis->selectedPack = "All Packs";
            safeThis->startAsyncScan();
        });
    }

    void rebuildPacks()
    {
        std::map<juce::String, int> counts;
        for (const auto& s : allSamples)
            counts[s.packName]++;

        packRows.clear();
        packRows.push_back ({ "All Packs", static_cast<int> (allSamples.size()) });
        for (const auto& kv : counts)
            packRows.push_back ({ kv.first, kv.second });

        packList.updateContent();
        packList.selectRow (0);
    }

    void applyFilters()
    {
        filteredIndices.clear();
        const auto q = searchBox.getText().trim().toLowerCase();

        for (int i = 0; i < static_cast<int> (allSamples.size()); ++i)
        {
            const auto& s = allSamples[static_cast<size_t> (i)];
            if (selectedPack != "All Packs" && s.packName != selectedPack)
                continue;
            if (typeFilter == 1 && favorites.count (s.file.getFullPathName()) == 0)
                continue;
            if (typeFilter == 2 && ! s.isLoop)
                continue;
            if (typeFilter == 3 && s.isLoop)
                continue;
            if (selectedCat != "All" && s.category != selectedCat)
                continue;
            if (q.isNotEmpty())
            {
                const auto hay = (s.name + " " + s.packName + " " + s.category + " " + (s.bpm > 0 ? juce::String (s.bpm) + "bpm" : "")).toLowerCase();
                if (! hay.contains (q))
                    continue;
            }
            filteredIndices.push_back (i);
        }

        countLabel.setText (juce::String (filteredIndices.size()) + " / " + juce::String (allSamples.size()), juce::dontSendNotification);
        sampleList.updateContent();
        sampleList.repaint();
    }

    void updatePillColours()
    {
        for (int i = 0; i < typeButtons.size(); ++i)
        {
            const bool on = (i == typeFilter);
            typeButtons[i]->setColour (juce::TextButton::buttonColourId,
                                       on ? (i == 1 ? TabLogicTheme::kAmberTape.darker (0.28f) : TabLogicTheme::kMenuActive)
                                          : TabLogicTheme::kPanelDark);
            typeButtons[i]->setColour (juce::TextButton::textColourOffId,
                                       on ? TabLogicTheme::kLcdText : TabLogicTheme::kMutedCream);
        }
        for (auto* b : catButtons)
        {
            const bool on = (b->getButtonText() == selectedCat);
            b->setColour (juce::TextButton::buttonColourId, on ? TabLogicTheme::kForestAccent.darker (0.15f) : TabLogicTheme::kPanelDark);
            b->setColour (juce::TextButton::textColourOffId, on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream);
        }
    }

    void auditionFile (const juce::File& f, int detectedBpm = 0)
    {
        stopAudition();
        if (! f.existsAsFile()) return;
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (f));
        if (reader == nullptr) return;

        // Build 64-bin live scrubbable mini waveform preview!
        {
            std::array<float, 64> peaks {};
            const juce::int64 total = reader->lengthInSamples;
            const int chunk = juce::jlimit (64, 4096, static_cast<int> (total / 64));
            juce::AudioBuffer<float> tmp (1, chunk);
            float maxPk = 1.0e-4f;
            for (int b = 0; b < 64; ++b)
            {
                const juce::int64 pos = (total * b) / 64;
                const int n = static_cast<int> (juce::jmin<juce::int64> (chunk, total - pos));
                if (n <= 0) break;
                reader->read (&tmp, 0, n, pos, true, false);
                const float pk = tmp.getMagnitude (0, 0, n);
                peaks[static_cast<size_t> (b)] = pk;
                maxPk = juce::jmax (maxPk, pk);
            }
            for (auto& v : peaks) v = juce::jlimit (0.04f, 1.0f, v / maxPk);
            miniWave.setWaveform (peaks, &transportSource);
        }

        const double sr = reader->sampleRate;
        readerSource = std::make_unique<juce::AudioFormatReaderSource> (reader.release(), true);
        transportSource.setSource (readerSource.get(), 0, nullptr, sr);
        transportSource.setGain (0.85f);

        // Tempo-synced loop audition when Sync BPM is ON and loop has a detected BPM!
        double ratio = 1.0;
        juce::String syncNote;
        if (syncBpmBtn.getToggleState() && detectedBpm > 0)
        {
            const double projBpm = juce::jlimit (40.0, 240.0, edit.tempoSequence.getBpmAt ({}));
            ratio = juce::jlimit (0.5, 2.0, projBpm / static_cast<double> (detectedBpm));
            syncNote = "  [Synced " + juce::String (detectedBpm) + " -> " + juce::String (juce::roundToInt (projBpm)) + " BPM]";
        }
        resampleSource = std::make_unique<juce::ResamplingAudioSource> (&transportSource, false, 2);
        resampleSource->setResamplingRatio (ratio);
        sourcePlayer.setSource (resampleSource.get());
        edit.engine.getDeviceManager().deviceManager.addAudioCallback (&sourcePlayer);
        auditionCallbackActive = true;
        transportSource.start();
        auditionLabel.setText (f.getFileName() + syncNote, juce::dontSendNotification);
    }

    void stopAudition()
    {
        miniWave.clearTransport();
        transportSource.stop();
        transportSource.setSource (nullptr);
        sourcePlayer.setSource (nullptr);
        if (auditionCallbackActive)
        {
            edit.engine.getDeviceManager().deviceManager.removeAudioCallback (&sourcePlayer);
            auditionCallbackActive = false;
        }
        resampleSource.reset();
        readerSource.reset();
    }

    void insertSelectedSampleAtPlayhead()
    {
        const int row = sampleList.getSelectedRow();
        if (row < 0 || row >= static_cast<int> (filteredIndices.size())) return;
        const auto& item = allSamples[static_cast<size_t> (filteredIndices[static_cast<size_t> (row)])];
        if (onInsertSample)
            onInsertSample (item.file);
    }

    struct PackListModel : public juce::ListBoxModel
    {
        SampleBrowserView& owner;
        explicit PackListModel (SampleBrowserView& o) : owner (o) {}
        int getNumRows() override { return static_cast<int> (owner.packRows.size()); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (row < 0 || row >= static_cast<int> (owner.packRows.size())) return;
            const auto& pr = owner.packRows[static_cast<size_t> (row)];
            if (selected)
            {
                g.fillAll (TabLogicTheme::kMenuActive);
                g.setColour (TabLogicTheme::kAmberTape);
                g.fillRect (0, 0, 3, h);
            }
            g.setColour (selected ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::uiFont (9.8f, selected || row == 0));
            g.drawText (pr.first, 7, 0, w - 34, h, juce::Justification::centredLeft, true);
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.60f));
            g.setFont (TabLogicTheme::lcdFont (8.2f));
            g.drawText (juce::String (pr.second), w - 30, 0, 26, h, juce::Justification::centredRight);
        }
        void selectedRowsChanged (int row) override
        {
            if (row >= 0 && row < static_cast<int> (owner.packRows.size()))
            {
                owner.selectedPack = owner.packRows[static_cast<size_t> (row)].first;
                owner.applyFilters();
            }
        }
    };

    struct SampleListModel : public juce::ListBoxModel
    {
        SampleBrowserView& owner;
        explicit SampleListModel (SampleBrowserView& o) : owner (o) {}
        int getNumRows() override { return static_cast<int> (owner.filteredIndices.size()); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (row < 0 || row >= static_cast<int> (owner.filteredIndices.size())) return;
            const auto& s = owner.allSamples[static_cast<size_t> (owner.filteredIndices[static_cast<size_t> (row)])];
            const bool isFav = (owner.favorites.count (s.file.getFullPathName()) > 0);

            g.fillAll (selected ? TabLogicTheme::kHeaderBg.brighter (0.14f)
                                : (row % 2 == 0 ? TabLogicTheme::kForestBg.darker (0.10f) : TabLogicTheme::kPanelDark));

            // Favorite star on left (click first 22px to toggle ★!)
            g.setColour (isFav ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream.withAlpha (0.30f));
            g.setFont (TabLogicTheme::uiFont (11.5f, isFav));
            g.drawText (isFav ? juce::String::fromUTF8 ("\xe2\x98\x85") : juce::String::fromUTF8 ("\xe2\x98\x86"),
                        2, 0, 20, h, juce::Justification::centred);

            // Loop / 1-Shot badge on right
            int rightX = w - 4;
            if (s.bpm > 0)
            {
                juce::Rectangle<int> bpmR (rightX - 36, 5, 36, h - 10);
                g.setColour (juce::Colour (0xff275d73));
                g.fillRoundedRectangle (bpmR.toFloat(), 3.0f);
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::lcdFont (7.8f));
                g.drawText (juce::String (s.bpm), bpmR, juce::Justification::centred);
                rightX -= 40;
            }
            {
                juce::Rectangle<int> tagR (rightX - 36, 5, 36, h - 10);
                g.setColour (s.isLoop ? TabLogicTheme::kMenuActive : TabLogicTheme::kWalnutEdge.withAlpha (0.75f));
                g.fillRoundedRectangle (tagR.toFloat(), 3.0f);
                g.setColour (TabLogicTheme::kCreamText.withAlpha (0.90f));
                g.setFont (TabLogicTheme::lcdFont (7.6f));
                g.drawText (s.isLoop ? "LOOP" : "SHOT", tagR, juce::Justification::centred);
                rightX -= 40;
            }

            g.setColour (selected ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (10.4f, selected));
            g.drawText (s.name, 24, 0, juce::jmax (40, rightX - 24), h, juce::Justification::centredLeft, true);
        }

        void listBoxItemClicked (int row, const juce::MouseEvent& e) override
        {
            if (row < 0 || row >= static_cast<int> (owner.filteredIndices.size())) return;
            const auto& s = owner.allSamples[static_cast<size_t> (owner.filteredIndices[static_cast<size_t> (row)])];
            if (e.x <= 22)
            {
                owner.toggleFavorite (s.file.getFullPathName());
                return;
            }
            if (owner.autoPlayBtn.getToggleState())
                owner.auditionFile (s.file, s.bpm);
        }

        juce::var getDragSourceDescription (const juce::SparseSet<int>& selectedRows) override
        {
            if (selectedRows.isEmpty()) return {};
            const int row = selectedRows[0];
            if (row < 0 || row >= static_cast<int> (owner.filteredIndices.size())) return {};
            const auto& s = owner.allSamples[static_cast<size_t> (owner.filteredIndices[static_cast<size_t> (row)])];
            return "PROSODY_SAMPLE:" + s.file.getFullPathName();
        }

        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
        {
            if (row < 0 || row >= static_cast<int> (owner.filteredIndices.size())) return;
            const auto& s = owner.allSamples[static_cast<size_t> (owner.filteredIndices[static_cast<size_t> (row)])];
            if (owner.onInsertSample)
                owner.onInsertSample (s.file);
        }
    };

    struct MiniWaveformBar : public juce::Component, private juce::Timer
    {
        MiniWaveformBar() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        ~MiniWaveformBar() override { stopTimer(); }

        void setWaveform (const std::array<float, 64>& p, juce::AudioTransportSource* ts)
        {
            peaks = p; hasWave = true; transport = ts;
            startTimerHz (24);
            repaint();
        }
        void clearTransport() { transport = nullptr; stopTimer(); repaint(); }

        std::function<void (double norm)> onScrubNorm;

        void mouseDown (const juce::MouseEvent& e) override { scrubAt (e.x); }
        void mouseDrag (const juce::MouseEvent& e) override { scrubAt (e.x); }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour (TabLogicTheme::kForestBg.darker (0.28f));
            g.fillRoundedRectangle (b, 4.0f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.7f));
            g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 0.8f);
            if (! hasWave) return;

            auto inner = b.reduced (4.0f, 3.0f);
            const float bw = inner.getWidth() / 64.0f;
            float playNorm = -1.0f;
            if (transport != nullptr && transport->getLengthInSeconds() > 0.05)
                playNorm = static_cast<float> (transport->getCurrentPosition() / transport->getLengthInSeconds());

            for (int i = 0; i < 64; ++i)
            {
                const float h = juce::jmax (2.0f, peaks[static_cast<size_t> (i)] * inner.getHeight());
                const float x = inner.getX() + static_cast<float> (i) * bw;
                const bool played = (playNorm >= 0.0f && (static_cast<float> (i) / 64.0f) <= playNorm);
                g.setColour (played ? TabLogicTheme::kAmberTape : juce::Colour (0xff46b5d8).withAlpha (0.78f));
                g.fillRoundedRectangle (x, inner.getCentreY() - h * 0.5f, juce::jmax (1.2f, bw - 0.8f), h, 0.8f);
            }
            if (playNorm >= 0.0f && playNorm <= 1.0f)
            {
                const float px = inner.getX() + playNorm * inner.getWidth();
                g.setColour (juce::Colours::white);
                g.fillRect (px - 0.75f, inner.getY(), 1.5f, inner.getHeight());
            }
        }

    private:
        void scrubAt (int x)
        {
            if (onScrubNorm && getWidth() > 8)
                onScrubNorm (juce::jlimit (0.0, 1.0, static_cast<double> (x - 4) / static_cast<double> (getWidth() - 8)));
        }
        void timerCallback() override
        {
            if (transport == nullptr || ! transport->isPlaying()) { stopTimer(); }
            repaint();
        }
        std::array<float, 64> peaks {};
        bool hasWave = false;
        juce::AudioTransportSource* transport = nullptr;
    };

    te::Edit& edit;
    juce::AudioFormatManager formatManager;
    juce::AudioSourcePlayer sourcePlayer;
    juce::AudioTransportSource transportSource;
    std::unique_ptr<juce::ResamplingAudioSource> resampleSource;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    bool auditionCallbackActive = false;

    std::vector<std::pair<juce::String, juce::File>> sampleRoots;
    std::vector<SampleItem> allSamples;
    std::vector<int> filteredIndices;
    std::vector<std::pair<juce::String, int>> packRows;
    std::set<juce::String> favorites;

    juce::String selectedPack = "All Packs";
    juce::String selectedCat  = "All";
    int typeFilter = 0; // 0=All, 1=Favs, 2=Loops, 3=One-Shots
    std::atomic<bool> isScanning { false };
    std::atomic<bool> scanCancelled { false };

    juce::Label titleLabel, countLabel, auditionLabel;
    juce::TextButton addFolderBtn   { "+ Folder" };
    juce::TextButton rescanBtn      { "R" };
    juce::TextButton closeBtn       { "X" };
    juce::TextEditor searchBox;
    juce::OwnedArray<juce::TextButton> typeButtons;
    juce::OwnedArray<juce::TextButton> catButtons;
    PackListModel packModel;
    SampleListModel sampleModel;
    juce::ListBox packList   { "Packs", nullptr };
    juce::ListBox sampleList { "Samples", nullptr };
    juce::TextButton autoPlayBtn     { "Auto" };
    juce::TextButton syncBpmBtn      { "Sync" };
    juce::TextButton stopAuditionBtn { "Stop" };
    juce::TextButton insertBtn       { "+ Drop at Playhead" };
    MiniWaveformBar  miniWave;
    std::unique_ptr<juce::FileChooser> folderChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleBrowserView)
};
