#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "MidiFxPlugin.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <vector>

namespace te = tracktion;

/**
 * Logic Pro 11–style Instrument / Audio FX slot button & anchored Searchable Plugin Picker Popover
 * shared across BOTH InspectorView and MixerView channel strips.
 *
 * Interactions:
 *  - Empty slot click             -> anchored Logic Pro 11 Search Plug-ins popover (search auto-focused!)
 *  - Occupied slot left-click     -> opens floating plugin GUI
 *  - Occupied slot Option-click   -> toggles plugin Bypass
 *  - Occupied slot right-click or "v" arrow -> popover with Open GUI / Bypass / No Plug-in + instant replace search
 */
namespace TabLogicPluginSlots
{
    enum class SlotKind { MidiFx, Instrument, AudioFx };

    struct SlotButton : public juce::Component
    {
        SlotKind kind = SlotKind::AudioFx;
        juce::String labelText;
        bool hasPlugin = false;
        bool isBypassed = false;
        bool isHovered = false;

        std::function<void ()> onOpenGui;
        std::function<void ()> onToggleBypass;
        std::function<void ()> onOpenMenu;

        void setSlotState (const juce::String& text, bool occupied, bool bypassed)
        {
            labelText = text;
            hasPlugin = occupied;
            isBypassed = bypassed;
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat().reduced (0.5f);
            juce::Colour bg;
            if (! hasPlugin)
                bg = (kind == SlotKind::Instrument) ? TabLogicTheme::kPlaySurfaceTop.withAlpha (0.75f)
                   : (kind == SlotKind::MidiFx)     ? TabLogicTheme::kForestAccent.withAlpha (0.20f)
                                                    : TabLogicTheme::kPanelDark;
            else if (isBypassed)
                bg = TabLogicTheme::kPanelDark.brighter (0.04f);
            else
                bg = (kind == SlotKind::Instrument) ? TabLogicTheme::kPlaySurfaceBdr.darker (0.18f)
                   : (kind == SlotKind::MidiFx)     ? TabLogicTheme::kForestAccent.darker (0.05f)
                                                    : TabLogicTheme::kMenuActive;

            if (isHovered)
                bg = bg.brighter (0.10f);

            g.setColour (bg);
            g.fillRoundedRectangle (b, 4.0f);

            auto textArea = getLocalBounds().reduced (5, 0);
            if (hasPlugin)
            {
                g.setColour (isBypassed ? TabLogicTheme::kMutedCream.withAlpha (0.35f)
                                        : TabLogicTheme::kAmberTape);
                g.fillEllipse (b.getX() + 4.5f, b.getCentreY() - 2.5f, 5.0f, 5.0f);
                textArea.removeFromLeft (9);
            }

            auto arrowArea = textArea.removeFromRight (14);
            g.setColour (TabLogicTheme::kCreamText.withAlpha (isHovered ? 0.9f : 0.45f));
            g.setFont (TabLogicTheme::uiFont (8.5f, true));
            g.drawText ("v", arrowArea, juce::Justification::centred);

            g.setColour (isBypassed ? TabLogicTheme::kMutedCream.withAlpha (0.6f)
                                    : (hasPlugin ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream));
            g.setFont (TabLogicTheme::uiFont (hasPlugin ? 9.5f : 9.0f, hasPlugin));
            g.drawText (labelText, textArea, juce::Justification::centredLeft, true);

            g.setColour (hasPlugin ? TabLogicTheme::kCreamText.withAlpha (0.22f)
                                   : TabLogicTheme::kWalnutEdge.withAlpha (0.85f));
            g.drawRoundedRectangle (b, 4.0f, 0.9f);
        }

        void mouseEnter (const juce::MouseEvent&) override { isHovered = true; repaint(); }
        void mouseExit  (const juce::MouseEvent&) override { isHovered = false; repaint(); }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! getLocalBounds().contains (e.getPosition()))
                return;

            if (! hasPlugin)
            {
                if (onOpenMenu) onOpenMenu();
                return;
            }

            if (e.mods.isAltDown())
            {
                if (onToggleBypass) onToggleBypass();
                return;
            }

            if (e.mods.isPopupMenu() || e.x >= getWidth() - 18)
            {
                if (onOpenMenu) onOpenMenu();
                return;
            }

            if (onOpenGui) onOpenGui();
        }
    };

    //==========================================================================
    // Recent Plugins persistence (~/Library/TabLogicDAW/recent_plugins.txt)
    inline juce::File getRecentPluginsFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("recent_plugins.txt");
    }

    inline juce::StringArray loadRecentPluginIds()
    {
        juce::StringArray ids;
        auto f = getRecentPluginsFile();
        if (f.existsAsFile())
        {
            ids.addLines (f.loadFileAsString());
            ids.removeEmptyStrings (true);
        }
        return ids;
    }

    inline void recordRecentPlugin (const juce::PluginDescription& desc)
    {
        const auto id = desc.createIdentifierString();
        auto ids = loadRecentPluginIds();
        ids.removeString (id);
        ids.insert (0, id);
        while (ids.size() > 16)
            ids.remove (ids.size() - 1);
        getRecentPluginsFile().replaceWithText (ids.joinIntoString ("\n"));
    }

    //==========================================================================
    // Smart Logic Pro–style category classifier & multi-word search helper
    inline juce::String classifyPluginCategory (const juce::PluginDescription& d, SlotKind kind)
    {
        const auto hay = (d.name + " " + d.category + " " + d.manufacturerName).toLowerCase();
        if (kind == SlotKind::Instrument)
        {
            if (hay.contains ("drum") || hay.contains ("perc") || hay.contains ("kit") || hay.contains ("beat"))
                return "Drums";
            if (hay.contains ("piano") || hay.contains ("key") || hay.contains ("organ") || hay.contains ("rhodes")
                || hay.contains ("wurli") || hay.contains ("b3") || hay.contains ("clav"))
                return "Keys";
            if (hay.contains ("synth") || hay.contains ("moog") || hay.contains ("arp") || hay.contains ("analog")
                || hay.contains ("juno") || hay.contains ("prophet") || hay.contains ("acid") || hay.contains ("opal")
                || hay.contains ("omnisphere") || hay.contains ("pad"))
                return "Synth";
            return "Other";
        }
        else
        {
            if (hay.contains ("eq") || hay.contains ("filter") || hay.contains ("pultec") || hay.contains ("helios") || hay.contains ("pro-q"))
                return "EQ";
            if (hay.contains ("comp") || hay.contains ("limit") || hay.contains ("1176") || hay.contains ("la-2a")
                || hay.contains ("la-3a") || hay.contains ("2500") || hay.contains ("dbx") || hay.contains ("gate")
                || hay.contains ("dynam") || hay.contains ("maxim") || hay.contains ("175") || hay.contains ("176"))
                return "Dynamics";
            if (hay.contains ("reverb") || hay.contains ("chamber") || hay.contains ("lexicon") || hay.contains ("plate")
                || hay.contains ("hall") || hay.contains ("spring") || hay.contains ("space"))
                return "Reverb";
            if (hay.contains ("delay") || hay.contains ("echo") || hay.contains ("tape"))
                return "Delay";
            if (hay.contains ("tune") || hay.contains ("pitch") || hay.contains ("auto-tune") || hay.contains ("avox")
                || hay.contains ("chorus") || hay.contains ("flang") || hay.contains ("phas") || hay.contains ("tremolo")
                || hay.contains ("amp") || hay.contains ("guitar") || hay.contains ("archetype"))
                return "Pitch/FX";
            return "Other";
        }
    }

    inline bool matchesMultiWordQuery (const juce::PluginDescription& d, const juce::String& query)
    {
        const auto trimmed = query.trim().toLowerCase();
        if (trimmed.isEmpty())
            return true;

        const auto hay = (d.name + " " + d.manufacturerName + " " + d.pluginFormatName + " " + d.category).toLowerCase();
        auto tokens = juce::StringArray::fromTokens (trimmed, " ", "");
        for (const auto& tok : tokens)
            if (tok.isNotEmpty() && ! hay.contains (tok))
                return false;
        return true;
    }

    inline te::ExternalPlugin* getTrackInstrument (te::AudioTrack& track)
    {
        for (auto* p : track.pluginList)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                if (ext->desc.isInstrument)
                    return ext;
        return nullptr;
    }

    inline juce::Array<te::ExternalPlugin*> getTrackAudioFx (te::AudioTrack& track)
    {
        juce::Array<te::ExternalPlugin*> fxs;
        for (auto* p : track.pluginList)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                if (! ext->desc.isInstrument)
                    fxs.add (ext);
        return fxs;
    }

    inline void showPluginGuiWhenReady (te::ExternalPlugin::Ptr safeExt, int attemptsLeft = 20)
    {
        if (safeExt == nullptr)
            return;
        if (safeExt->getAudioPluginInstance() != nullptr)
        {
            safeExt->showWindowExplicitly();
            if (safeExt->windowState != nullptr && safeExt->windowState->pluginWindow != nullptr)
                safeExt->windowState->pluginWindow->toFront (true);
            return;
        }
        if (attemptsLeft > 0)
        {
            juce::Timer::callAfterDelay (120, [safeExt, attemptsLeft]
            {
                showPluginGuiWhenReady (safeExt, attemptsLeft - 1);
            });
        }
    }

    inline te::ExternalPlugin* loadPluginIntoSlot (te::Edit& edit,
                                                   te::AudioTrack& track,
                                                   const juce::PluginDescription& desc,
                                                   SlotKind kind,
                                                   te::ExternalPlugin* existingInSlot = nullptr,
                                                   bool autoOpenGui = true,
                                                   juce::String* errorOut = nullptr)
    {
        // Guarantee strict Logic Pro signal flow:
        // [Slot 0: optional MIDI FX] -> [Instrument] -> [Audio FX 1..N] -> [Volume & Pan] -> [Aux Sends] -> [Level Meter]
        const int firstSlotAfterMidiFx = (TabLogicMidiFx::getTrackMidiFx (track) != nullptr) ? 1 : 0;
        int insertIndex = firstSlotAfterMidiFx;
        if (existingInSlot != nullptr)
        {
            insertIndex = track.pluginList.indexOf (existingInSlot);
            if (insertIndex < 0)
                insertIndex = (kind == SlotKind::Instrument) ? firstSlotAfterMidiFx
                                                             : juce::jmax (firstSlotAfterMidiFx, track.pluginList.indexOf (track.getVolumePlugin()));
            existingInSlot->deleteFromParent();
        }
        else if (kind == SlotKind::Instrument || desc.isInstrument)
        {
            for (int i = track.pluginList.size(); --i >= 0;)
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (track.pluginList[i]))
                    if (ext->desc.isInstrument)
                        ext->deleteFromParent();
            insertIndex = (TabLogicMidiFx::getTrackMidiFx (track) != nullptr) ? 1 : 0;
        }
        else
        {
            const int volIdx = track.pluginList.indexOf (track.getVolumePlugin());
            insertIndex = (volIdx >= 0) ? volIdx : track.pluginList.size();
        }

        auto plugin = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());
        if (ext == nullptr)
        {
            if (errorOut != nullptr)
                *errorOut = "Could not create Tracktion ExternalPlugin for " + desc.name;
            return nullptr;
        }

        // Only abort immediately if synchronously failed (async plugins finish instantiating shortly after)
        if (! ext->isInitialisingAsync() && ext->getAudioPluginInstance() == nullptr)
        {
            const auto err = ext->getLoadError();
            if (errorOut != nullptr)
                *errorOut = "Failed to load " + desc.name + " [" + desc.pluginFormatName + "]: "
                          + (err.isNotEmpty() ? err : "plugin returned null instance (check license/iLok or try AU/VST3).");
            return nullptr;
        }

        track.pluginList.insertPlugin (*plugin, insertIndex, nullptr);

        // Rebuild the audio graph so the newly inserted Audio FX / Instrument gets prepareToPlay & processes audio!
        edit.getTransport().ensureContextAllocated();
        edit.restartPlayback();
        recordRecentPlugin (desc);

        if (autoOpenGui)
            showPluginGuiWhenReady (te::ExternalPlugin::Ptr (ext));

        return ext;
    }

    //==========================================================================
    /**
     * Sleek Logic Pro 11–style Searchable Plugin Picker Popover:
     *  - Auto-focused Spotlight search box (multi-word matching, Up/Down/Enter/Esc)
     *  - Format filter pills (All | VST3 | AU)
     *  - Smart Category pills (EQ, Dynamics, Reverb, Delay, Pitch/FX or Synth, Keys, Drums)
     *  - Left sidebar: All / Recent / Manufacturers
     *  - Right clean 2-line list with format badges; single-click or Enter loads immediately!
     *  - Occupied slot bar at top: Open GUI | Bypass | No Plug-in
     */
    class PluginPickerPopover : public juce::Component,
                                private juce::TextEditor::Listener
    {
    public:
        PluginPickerPopover (te::Edit& editToUse,
                             te::AudioTrack& trackToUse,
                             SlotKind kindToUse,
                             te::ExternalPlugin* existingToUse,
                             std::function<void (SlotKind)> onBrowseFull,
                             std::function<void ()> onChangedCb)
            : edit (editToUse),
              track (&trackToUse),
              kind (kindToUse),
              existing (existingToUse),
              browseFullCb (std::move (onBrowseFull)),
              changedCb (std::move (onChangedCb)),
              vendorModel (*this),
              pluginModel (*this)
        {
            recentIds = loadRecentPluginIds();

            // Collect all plugins matching Instrument vs Audio FX
            for (const auto& d : edit.engine.getPluginManager().knownPluginList.getTypes())
            {
                const bool matchKind = (kind == SlotKind::Instrument) ? d.isInstrument : (! d.isInstrument);
                if (matchKind)
                    allMatching.push_back (d);
            }
            std::sort (allMatching.begin(), allMatching.end(), [] (const auto& a, const auto& b)
            {
                return a.name.compareIgnoreCase (b.name) < 0;
            });

            // Build left sidebar vendor list ("All", "Recent", then sorted manufacturers)
            vendorRows.add ("All");
            vendorRows.add ("Recent");
            std::set<juce::String> vendorSet;
            for (const auto& d : allMatching)
            {
                const auto v = d.manufacturerName.trim().isNotEmpty() ? d.manufacturerName.trim() : juce::String ("Other");
                vendorSet.insert (v);
            }
            for (const auto& v : vendorSet)
                vendorRows.add (v);

            // Title & count
            titleLabel.setText (kind == SlotKind::Instrument ? "INSTRUMENTS" : "AUDIO FX", juce::dontSendNotification);
            titleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
            titleLabel.setColour (juce::Label::textColourId,
                                  kind == SlotKind::Instrument ? TabLogicTheme::kPlaySurfaceBdr.brighter (0.45f)
                                                               : TabLogicTheme::kAmberTape);
            addAndMakeVisible (titleLabel);

            countLabel.setFont (TabLogicTheme::lcdFont (10.0f));
            countLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
            countLabel.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (countLabel);

            // Format pills (All | VST3 | AU)
            auto setupFmtBtn = [this] (juce::TextButton& b, int mode)
            {
                b.onClick = [this, mode]
                {
                    formatFilter = mode;
                    updateFilterColours();
                    rebuildFilteredList();
                };
                addAndMakeVisible (b);
            };
            setupFmtBtn (fmtAllBtn,  0);
            setupFmtBtn (fmtVst3Btn, 1);
            setupFmtBtn (fmtAuBtn,   2);

            // Occupied-slot quick action bar
            if (existing != nullptr)
            {
                openGuiBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
                openGuiBtn.onClick = [this]
                {
                    if (existing != nullptr)
                    {
                        existing->showWindowExplicitly();
                        if (existing->windowState != nullptr && existing->windowState->pluginWindow != nullptr)
                            existing->windowState->pluginWindow->toFront (true);
                    }
                    dismissPopover();
                };
                addAndMakeVisible (openGuiBtn);

                bypassBtn.setButtonText (existing->isEnabled() ? "Bypass" : "Enable");
                bypassBtn.onClick = [this]
                {
                    if (existing != nullptr)
                    {
                        existing->setEnabled (! existing->isEnabled());
                        if (changedCb) changedCb();
                    }
                    dismissPopover();
                };
                addAndMakeVisible (bypassBtn);

                removeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.3f));
                removeBtn.onClick = [this]
                {
                    if (existing != nullptr)
                    {
                        existing->deleteFromParent();
                        if (changedCb) changedCb();
                    }
                    dismissPopover();
                };
                addAndMakeVisible (removeBtn);
            }

            // Auto-focused Spotlight search box
            searchBox.setTextToShowWhenEmpty (kind == SlotKind::Instrument
                                                  ? "Search instruments (Keyscape, Analog Lab, Moog)..."
                                                  : "Search Audio FX (1176, LA-3A, Waves, Lexicon)...",
                                              TabLogicTheme::kMutedCream.withAlpha (0.65f));
            searchBox.setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg);
            searchBox.setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
            searchBox.setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kAmberEdge.withAlpha (0.65f));
            searchBox.setFont (TabLogicTheme::uiFont (12.5f, false));
            searchBox.addListener (this);
            addAndMakeVisible (searchBox);

            // Smart Category pills
            juce::StringArray cats = (kind == SlotKind::Instrument)
                ? juce::StringArray { "All", "Synth", "Keys", "Drums", "Other" }
                : juce::StringArray { "All", "EQ", "Dynamics", "Reverb", "Delay", "Pitch/FX" };

            for (const auto& c : cats)
            {
                auto* b = new juce::TextButton (c);
                b->onClick = [this, c]
                {
                    selectedCategory = c;
                    updateFilterColours();
                    rebuildFilteredList();
                };
                categoryButtons.add (b);
                addAndMakeVisible (b);
            }

            // Left Vendor ListBox
            vendorList.setModel (&vendorModel);
            vendorList.setRowHeight (24);
            vendorList.setColour (juce::ListBox::backgroundColourId, TabLogicTheme::kPanelDark);
            vendorList.setColour (juce::ListBox::outlineColourId, TabLogicTheme::kWalnutEdge);
            vendorList.selectRow (0);
            addAndMakeVisible (vendorList);

            // Right Plugin ListBox
            pluginList.setModel (&pluginModel);
            pluginList.setRowHeight (38);
            pluginList.setColour (juce::ListBox::backgroundColourId, TabLogicTheme::kForestBg);
            pluginList.setColour (juce::ListBox::outlineColourId, TabLogicTheme::kWalnutEdge);
            addAndMakeVisible (pluginList);

            // Bottom subtle footer link to full Plugin Manager / Scanner
            manageBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            manageBtn.onClick = [this]
            {
                auto cb = browseFullCb;
                auto k = kind;
                dismissPopover();
                if (cb) cb (k);
            };
            addAndMakeVisible (manageBtn);

            updateFilterColours();
            rebuildFilteredList();

            const int h = (existing != nullptr) ? 488 : 454;
            setSize (448, h);

            // Auto-focus search field right after CallOutBox shows
            juce::Component::SafePointer<PluginPickerPopover> safeThis (this);
            juce::MessageManager::callAsync ([safeThis]
            {
                if (safeThis != nullptr && safeThis->isShowing())
                    safeThis->searchBox.grabKeyboardFocus();
            });
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (TabLogicTheme::kPanelBg);
            g.setColour (TabLogicTheme::kWalnutEdge);
            g.drawRect (getLocalBounds(), 1);
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (10);

            auto top = a.removeFromTop (24);
            titleLabel.setBounds (top.removeFromLeft (110));
            fmtAuBtn.setBounds   (top.removeFromRight (36));
            top.removeFromRight (3);
            fmtVst3Btn.setBounds (top.removeFromRight (44));
            top.removeFromRight (3);
            fmtAllBtn.setBounds  (top.removeFromRight (34));
            top.removeFromRight (6);
            countLabel.setBounds (top);

            if (existing != nullptr)
            {
                a.removeFromTop (6);
                auto act = a.removeFromTop (26);
                const int bw = (act.getWidth() - 10) / 3;
                openGuiBtn.setBounds (act.removeFromLeft (bw));
                act.removeFromLeft (5);
                bypassBtn.setBounds  (act.removeFromLeft (bw));
                act.removeFromLeft (5);
                removeBtn.setBounds  (act);
            }

            a.removeFromTop (6);
            searchBox.setBounds (a.removeFromTop (30));

            a.removeFromTop (6);
            auto catBar = a.removeFromTop (22);
            const int numCats = categoryButtons.size();
            const int cw = (catBar.getWidth() - (numCats - 1) * 4) / juce::jmax (1, numCats);
            for (int i = 0; i < numCats; ++i)
            {
                categoryButtons[i]->setBounds (catBar.removeFromLeft (cw));
                if (i + 1 < numCats) catBar.removeFromLeft (4);
            }

            a.removeFromTop (6);
            auto foot = a.removeFromBottom (24);
            manageBtn.setBounds (foot);
            a.removeFromBottom (6);

            // Split: Left Vendors (130px) | Right Plugin Results
            vendorList.setBounds (a.removeFromLeft (130));
            a.removeFromLeft (6);
            pluginList.setBounds (a);
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::escapeKey)
            {
                dismissPopover();
                return true;
            }
            if (key == juce::KeyPress::downKey)
            {
                moveSelection (1);
                return true;
            }
            if (key == juce::KeyPress::upKey)
            {
                moveSelection (-1);
                return true;
            }
            if (key == juce::KeyPress::returnKey)
            {
                activateRow (pluginList.getSelectedRow());
                return true;
            }
            return false;
        }

    private:
        void textEditorTextChanged (juce::TextEditor&) override
        {
            rebuildFilteredList();
        }

        void textEditorReturnKeyPressed (juce::TextEditor&) override
        {
            activateRow (pluginList.getSelectedRow());
        }

        void textEditorEscapeKeyPressed (juce::TextEditor&) override
        {
            dismissPopover();
        }

        void moveSelection (int delta)
        {
            if (filtered.empty()) return;
            const int cur = pluginList.getSelectedRow();
            const int next = juce::jlimit (0, static_cast<int> (filtered.size()) - 1, (cur < 0 ? 0 : cur) + delta);
            pluginList.selectRow (next);
            pluginList.scrollToEnsureRowIsOnscreen (next);
        }

        void updateFilterColours()
        {
            auto mark = [] (juce::TextButton& b, bool on, juce::Colour onCol)
            {
                b.setColour (juce::TextButton::buttonColourId, on ? onCol : TabLogicTheme::kPanelDark);
            };
            mark (fmtAllBtn,  formatFilter == 0, TabLogicTheme::kMenuActive);
            mark (fmtVst3Btn, formatFilter == 1, TabLogicTheme::kAmberTape.darker (0.25f));
            mark (fmtAuBtn,   formatFilter == 2, TabLogicTheme::kForestAccent);

            for (auto* b : categoryButtons)
                mark (*b, b->getButtonText() == selectedCategory, TabLogicTheme::kMenuActive);
        }

        void rebuildFilteredList()
        {
            filtered.clear();
            const auto query = searchBox.getText().trim();
            const bool searching = query.isNotEmpty();

            const int vRow = vendorList.getSelectedRow();
            const juce::String selectedVendor = (vRow >= 0 && vRow < vendorRows.size()) ? vendorRows[vRow] : "All";

            auto passesCommon = [this, &query] (const juce::PluginDescription& d)
            {
                if (formatFilter == 1 && d.pluginFormatName != "VST3") return false;
                if (formatFilter == 2 && d.pluginFormatName != "AudioUnit") return false;
                if (selectedCategory != "All" && classifyPluginCategory (d, kind) != selectedCategory) return false;
                return matchesMultiWordQuery (d, query);
            };

            if (! searching && selectedVendor == "Recent")
            {
                for (const auto& recId : recentIds)
                {
                    for (const auto& d : allMatching)
                    {
                        if (d.createIdentifierString() == recId && passesCommon (d))
                        {
                            filtered.push_back (d);
                            break;
                        }
                    }
                }
            }
            else
            {
                // When searching, search across ALL vendors immediately (Spotlight behavior!)
                for (const auto& d : allMatching)
                {
                    if (! passesCommon (d))
                        continue;
                    if (! searching && selectedVendor != "All")
                    {
                        const auto v = d.manufacturerName.trim().isNotEmpty() ? d.manufacturerName.trim() : juce::String ("Other");
                        if (v != selectedVendor)
                            continue;
                    }
                    filtered.push_back (d);
                }

                // Rank exact prefix matches first when typing
                if (searching)
                {
                    const auto qLow = query.toLowerCase();
                    std::stable_sort (filtered.begin(), filtered.end(), [&qLow] (const auto& a, const auto& b)
                    {
                        const bool aPre = a.name.toLowerCase().startsWith (qLow);
                        const bool bPre = b.name.toLowerCase().startsWith (qLow);
                        if (aPre != bPre) return aPre;
                        const bool aSub = a.name.toLowerCase().contains (qLow);
                        const bool bSub = b.name.toLowerCase().contains (qLow);
                        if (aSub != bSub) return aSub;
                        return a.name.compareIgnoreCase (b.name) < 0;
                    });
                }
            }

            countLabel.setText (juce::String (filtered.size()) + " found", juce::dontSendNotification);
            pluginList.updateContent();
            if (! filtered.empty())
                pluginList.selectRow (0);
            pluginList.repaint();
        }

        void activateRow (int row)
        {
            if (alreadyActivated || track == nullptr || row < 0 || row >= static_cast<int> (filtered.size()))
                return;
            alreadyActivated = true;

            const auto desc = filtered[static_cast<size_t> (row)];
            auto cb = changedCb;
            auto safeTrack = track;
            auto safeExisting = existing;
            auto k = kind;
            auto& ed = edit;

            dismissPopover();

            juce::MessageManager::callAsync ([&ed, safeTrack, desc, k, safeExisting, cb]
            {
                if (safeTrack != nullptr)
                {
                    juce::String err;
                    auto* loaded = loadPluginIntoSlot (ed, *safeTrack, desc, k, safeExisting.get(), true, &err);
                    if (loaded == nullptr && err.isNotEmpty())
                        juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon,
                                                                "Plugin Load Issue", err);
                    if (cb) cb();
                }
            });
        }

        void dismissPopover()
        {
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
        }

        struct VendorListModel : public juce::ListBoxModel
        {
            PluginPickerPopover& owner;
            explicit VendorListModel (PluginPickerPopover& o) : owner (o) {}

            int getNumRows() override { return owner.vendorRows.size(); }

            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (row < 0 || row >= owner.vendorRows.size()) return;
                if (selected)
                {
                    g.fillAll (TabLogicTheme::kMenuActive);
                    g.setColour (TabLogicTheme::kAmberTape);
                    g.fillRect (0, 0, 3, h);
                }
                const bool isSpecial = (row <= 1);
                g.setColour (selected ? TabLogicTheme::kCreamText
                                      : (isSpecial ? TabLogicTheme::kAmberCenter : TabLogicTheme::kMutedCream));
                g.setFont (TabLogicTheme::uiFont (10.5f, selected || isSpecial));
                g.drawText (owner.vendorRows[row], 8, 0, w - 12, h, juce::Justification::centredLeft, true);
            }

            void selectedRowsChanged (int) override
            {
                owner.rebuildFilteredList();
            }
        };

        struct PluginListModel : public juce::ListBoxModel
        {
            PluginPickerPopover& owner;
            explicit PluginListModel (PluginPickerPopover& o) : owner (o) {}

            int getNumRows() override { return static_cast<int> (owner.filtered.size()); }

            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (row < 0 || row >= static_cast<int> (owner.filtered.size())) return;
                const auto& d = owner.filtered[static_cast<size_t> (row)];

                if (selected)
                {
                    g.fillAll (TabLogicTheme::kMenuActive.withAlpha (0.85f));
                    g.setColour (TabLogicTheme::kAmberTape);
                    g.fillRect (0, 0, 3, h);
                }
                else if (row % 2 == 1)
                {
                    g.fillAll (TabLogicTheme::kPanelDark.withAlpha (0.35f));
                }

                // Right-aligned format pill badge (VST3 amber / AU green)
                const bool isVst3 = (d.pluginFormatName == "VST3");
                const juce::String badge = isVst3 ? "VST3" : "AU";
                juce::Rectangle<float> badgeRect (static_cast<float> (w - 42), static_cast<float> (h) * 0.5f - 8.0f, 34.0f, 16.0f);
                g.setColour ((isVst3 ? TabLogicTheme::kAmberTape : TabLogicTheme::kForestAccent).withAlpha (0.25f));
                g.fillRoundedRectangle (badgeRect, 3.0f);
                g.setColour (isVst3 ? TabLogicTheme::kAmberTape : TabLogicTheme::kForestAccent.brighter (0.35f));
                g.setFont (TabLogicTheme::lcdFont (8.5f));
                g.drawText (badge, badgeRect.toNearestInt(), juce::Justification::centred);

                // Line 1: Plugin Name
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (12.0f, true));
                g.drawText (d.name, 10, 3, w - 58, 17, juce::Justification::centredLeft, true);

                // Line 2: Manufacturer + Category
                const auto cat = classifyPluginCategory (d, owner.kind);
                g.setColour (TabLogicTheme::kMutedCream);
                g.setFont (TabLogicTheme::uiFont (9.5f, false));
                g.drawText (d.manufacturerName + "  •  " + cat, 10, 20, w - 58, 14, juce::Justification::centredLeft, true);
            }

            void listBoxItemClicked (int row, const juce::MouseEvent&) override
            {
                owner.activateRow (row);
            }
        };

        bool alreadyActivated = false;

        te::Edit& edit;
        te::AudioTrack::Ptr track;
        SlotKind kind;
        te::ExternalPlugin::Ptr existing;
        std::function<void (SlotKind)> browseFullCb;
        std::function<void ()> changedCb;

        std::vector<juce::PluginDescription> allMatching;
        std::vector<juce::PluginDescription> filtered;
        juce::StringArray vendorRows;
        juce::StringArray recentIds;

        int formatFilter = 0; // 0 = All, 1 = VST3, 2 = AU
        juce::String selectedCategory = "All";

        juce::Label titleLabel;
        juce::Label countLabel;
        juce::TextButton fmtAllBtn  { "All" };
        juce::TextButton fmtVst3Btn { "VST3" };
        juce::TextButton fmtAuBtn   { "AU" };

        juce::TextButton openGuiBtn { "Open GUI" };
        juce::TextButton bypassBtn  { "Bypass" };
        juce::TextButton removeBtn  { "No Plug-in" };

        juce::TextEditor searchBox;
        juce::OwnedArray<juce::TextButton> categoryButtons;

        VendorListModel vendorModel;
        PluginListModel pluginModel;
        juce::ListBox vendorList { "Vendors", nullptr };
        juce::ListBox pluginList { "Plugins", nullptr };
        juce::TextButton manageBtn { "Open Full Plugin Manager / Scanner..." };
    };

    /** Launches the anchored Logic Pro 11–style Search Plug-ins popover cleanly from any slot! */
    inline void showPluginSlotMenu (juce::Component* targetButton,
                                    te::Edit& edit,
                                    te::AudioTrack& track,
                                    SlotKind kind,
                                    te::ExternalPlugin* existingInSlot,
                                    std::function<void (SlotKind)> onBrowseFullList,
                                    std::function<void ()> onChanged)
    {
        auto content = std::make_unique<PluginPickerPopover> (
            edit, track, kind, existingInSlot,
            std::move (onBrowseFullList),
            std::move (onChanged));

        auto anchor = targetButton != nullptr ? targetButton->getScreenBounds()
                                              : juce::Rectangle<int> (200, 200, 40, 24);
        juce::CallOutBox::launchAsynchronously (std::move (content), anchor, nullptr);
    }
}
