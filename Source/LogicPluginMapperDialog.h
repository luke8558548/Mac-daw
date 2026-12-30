#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "LogicProjectImporter.h"

#include <array>
#include <functional>
#include <vector>

namespace te = tracktion;

/**
 * Interactive Logic-to-Track Multi-Plugin Mapper Dialog!
 * Lets the producer assign up to 3 extracted 3rd-party Logic AU presets (Instruments & Audio FX,
 * e.g. Pro-Q 4 -> Morgan Amps Suite -> Valhalla) per track in one crisp Botanical Analog table,
 * pre-populated with smart token-based auto-matches!
 */
namespace LogicPluginMapperDialog
{
    inline void showMapper (te::Edit& edit,
                            std::function<void (const juce::String& statusMsg)> onApplied = {})
    {
        const auto presets = LogicChannelStripImporter::listExtractedProjectPresets (edit);
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (presets.empty() || tracks.isEmpty())
        {
            if (onApplied)
                onApplied (presets.empty()
                               ? "No extracted Logic AU presets found for this session (import a .logicx project first)."
                               : "No tracks available to map Logic plugins onto.");
            return;
        }

        struct MapperPanel : public juce::Component
        {
            te::Edit& editRef;
            std::vector<LogicChannelStripImporter::ExtractedLogicPlugin> extracted;
            juce::Array<te::AudioTrack*> trackList;
            std::function<void (const juce::String&)> onDone;

            struct TrackRow
            {
                te::AudioTrack* track = nullptr;
                juce::Label nameLbl;
                std::array<juce::ComboBox, 3> slots;
            };
            juce::Viewport viewport;
            juce::Component rowsContainer;
            juce::OwnedArray<TrackRow> rows;
            juce::TextButton applyBtn  { "Apply Selected Logic Plugins" };
            juce::TextButton clearBtn  { "Clear All Selections" };
            juce::TextButton cancelBtn { "Close" };

            MapperPanel (te::Edit& ed,
                         std::vector<LogicChannelStripImporter::ExtractedLogicPlugin> ex,
                         juce::Array<te::AudioTrack*> trs,
                         std::function<void (const juce::String&)> cb)
                : editRef (ed), extracted (std::move (ex)), trackList (std::move (trs)), onDone (std::move (cb))
            {
                setSize (840, 520);

                std::vector<bool> usedAuto (extracted.size(), false);
                for (int ti = 0; ti < trackList.size(); ++ti)
                {
                    auto* tr = trackList[ti];
                    if (tr == nullptr) continue;
                    auto* row = new TrackRow();
                    row->track = tr;
                    row->nameLbl.setText (juce::String (ti + 1) + ". " + tr->getName(), juce::dontSendNotification);
                    row->nameLbl.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
                    row->nameLbl.setFont (TabLogicTheme::uiFont (12.0f, true));
                    rowsContainer.addAndMakeVisible (row->nameLbl);

                    const bool isMidiTr = (tr->state.getProperty ("trackKind", "").toString() == "software");
                    int preselectedIdx = -1;
                    int bestScore = 0;
                    for (size_t pi = 0; pi < extracted.size(); ++pi)
                    {
                        if (usedAuto[pi]) continue;
                        const int sc = LogicProjectImporter::scoreTrackToExtractedPlugin (tr->getName(), isMidiTr, extracted[pi]);
                        if (sc > bestScore)
                        {
                            bestScore = sc;
                            preselectedIdx = static_cast<int> (pi);
                        }
                    }
                    if (preselectedIdx >= 0)
                        usedAuto[static_cast<size_t> (preselectedIdx)] = true;

                    for (int s = 0; s < 3; ++s)
                    {
                        auto& cbBox = row->slots[static_cast<size_t> (s)];
                        cbBox.addItem ("(None)", 1);
                        for (int pi = 0; pi < static_cast<int> (extracted.size()); ++pi)
                        {
                            const auto& ep = extracted[static_cast<size_t> (pi)];
                            const juce::String tag = ep.channelStripTag.isNotEmpty()
                                                         ? ("[" + ep.channelStripTag + "] ")
                                                         : (ep.isInstrument ? "[INST] " : "[FX] ");
                            const juce::String pfx = (ep.presetName.isNotEmpty() && ! ep.presetName.equalsIgnoreCase ("Untitled"))
                                                         ? (" - " + ep.presetName) : "";
                            cbBox.addItem (juce::String (pi + 1) + ". " + tag + ep.pluginName + pfx, 100 + pi);
                        }
                        cbBox.setSelectedId (s == 0 && preselectedIdx >= 0 ? (100 + preselectedIdx) : 1, juce::dontSendNotification);
                        rowsContainer.addAndMakeVisible (cbBox);
                    }
                    rows.add (row);
                }

                viewport.setViewedComponent (&rowsContainer, false);
                viewport.setScrollBarsShown (true, false);
                addAndMakeVisible (viewport);

                applyBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
                applyBtn.onClick = [this] { applyMappingsAndClose(); };
                addAndMakeVisible (applyBtn);

                clearBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
                clearBtn.onClick = [this]
                {
                    for (auto* row : rows)
                        for (int s = 0; s < 3; ++s)
                            row->slots[static_cast<size_t> (s)].setSelectedId (1, juce::dontSendNotification);
                };
                addAndMakeVisible (clearBtn);

                cancelBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
                cancelBtn.onClick = [this]
                {
                    if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                        dw->exitModalState (0);
                };
                addAndMakeVisible (cancelBtn);
            }

            void applyMappingsAndClose()
            {
                int totalLoaded = 0;
                int tracksTouched = 0;
                for (auto* row : rows)
                {
                    if (row->track == nullptr) continue;
                    int loadedHere = 0;
                    for (int s = 0; s < 3; ++s)
                    {
                        const int selId = row->slots[static_cast<size_t> (s)].getSelectedId();
                        if (selId >= 100 && selId < 100 + static_cast<int> (extracted.size()))
                        {
                            const auto& ep = extracted[static_cast<size_t> (selId - 100)];
                            if (LogicChannelStripImporter::loadSingleAuPresetOntoTrack (editRef, *row->track, ep.presetFile))
                            {
                                ++totalLoaded;
                                ++loadedHere;
                            }
                        }
                    }
                    if (loadedHere > 0) ++tracksTouched;
                }
                if (onDone)
                    onDone ("Mapped " + juce::String (totalLoaded) + " Logic AU plugin preset(s) across "
                            + juce::String (tracksTouched) + " track(s)!");
                if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (1);
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (TabLogicTheme::kForestBg);
                auto r = getLocalBounds().reduced (16, 12);
                const auto proj = editRef.state.getProperty ("logicImportedProjectName", "Logic Project").toString();
                g.setColour (TabLogicTheme::kLcdText);
                g.setFont (TabLogicTheme::uiFont (15.5f, true));
                g.drawText ("LOGIC PRO -> PROSODY STUDIO MULTI-PLUGIN MAPPER  (" + proj + ")",
                            r.removeFromTop (24), juce::Justification::centredLeft, true);
                g.setColour (TabLogicTheme::kMutedCream);
                g.setFont (TabLogicTheme::uiFont (11.0f, false));
                g.drawText ("Assign up to 3 extracted Logic 3rd-party AU presets per track (Slot 1 -> Slot 2 -> Slot 3, exact Logic settings restored).",
                            r.removeFromTop (20), juce::Justification::centredLeft, true);
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.5f));
                g.fillRect (r.removeFromTop (2));
                r.removeFromTop (6);

                auto hdr = r.removeFromTop (18);
                g.setColour (TabLogicTheme::kAmberTape);
                g.setFont (TabLogicTheme::uiFont (10.5f, true));
                g.drawText ("TRACK", hdr.removeFromLeft (200), juce::Justification::centredLeft);
                const int sw = hdr.getWidth() / 3;
                g.drawText ("SLOT 1 (AMP / INST)", hdr.removeFromLeft (sw), juce::Justification::centredLeft);
                g.drawText ("SLOT 2 (EQ / COMP)",  hdr.removeFromLeft (sw), juce::Justification::centredLeft);
                g.drawText ("SLOT 3 (FX / VERB)",  hdr,                     juce::Justification::centredLeft);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (16, 12);
                r.removeFromTop (74);
                auto footer = r.removeFromBottom (36);
                r.removeFromBottom (8);
                viewport.setBounds (r);

                const int rowH = 34;
                const int contentW = juce::jmax (400, r.getWidth() - 16);
                rowsContainer.setSize (contentW, juce::jmax (r.getHeight(), rows.size() * rowH + 8));
                for (int i = 0; i < rows.size(); ++i)
                {
                    auto rr = juce::Rectangle<int> (0, i * rowH + 2, contentW, rowH - 4);
                    rows[i]->nameLbl.setBounds (rr.removeFromLeft (196));
                    const int sw = rr.getWidth() / 3;
                    rows[i]->slots[0].setBounds (rr.removeFromLeft (sw).reduced (3, 1));
                    rows[i]->slots[1].setBounds (rr.removeFromLeft (sw).reduced (3, 1));
                    rows[i]->slots[2].setBounds (rr.reduced (3, 1));
                }

                applyBtn.setBounds  (footer.removeFromRight (220));
                footer.removeFromRight (8);
                cancelBtn.setBounds (footer.removeFromRight (90));
                clearBtn.setBounds  (footer.removeFromLeft (170));
            }
        };

        juce::DialogWindow::LaunchOptions o;
        o.dialogTitle = "Map Extracted Logic Pro Plugins to Tracks";
        o.dialogBackgroundColour = TabLogicTheme::kForestBg;
        o.content.setOwned (new MapperPanel (edit, presets, tracks, std::move (onApplied)));
        o.useNativeTitleBar = true;
        o.resizable = true;
        o.launchAsync();
    }
}
