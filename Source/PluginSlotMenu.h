#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"

#include <algorithm>
#include <functional>
#include <map>
#include <vector>

namespace te = tracktion;

/**
 * Shared Logic Pro–style Instrument / Audio FX slot button & hierarchical
 * Manufacturer -> Plugin popup menu used by BOTH InspectorView and MixerView strips.
 *
 * Interactions (exact Logic Pro feel):
 *  - Empty slot click             -> hierarchical Instrument or Audio FX picker menu
 *  - Occupied slot left-click     -> opens floating plugin GUI
 *  - Occupied slot Option-click   -> toggles plugin Bypass
 *  - Occupied slot right-click or click on right-hand "v" arrow -> slot menu
 *    (Open GUI, Bypass/Enable, Replace -> Manufacturer submenus, No Plug-in / Remove)
 */
namespace TabLogicPluginSlots
{
    enum class SlotKind { Instrument, AudioFx };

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
                                                    : TabLogicTheme::kPanelDark;
            else if (isBypassed)
                bg = TabLogicTheme::kPanelDark.brighter (0.04f);
            else
                bg = (kind == SlotKind::Instrument) ? TabLogicTheme::kPlaySurfaceBdr.darker (0.18f)
                                                    : TabLogicTheme::kMenuActive;

            if (isHovered)
                bg = bg.brighter (0.10f);

            g.setColour (bg);
            g.fillRoundedRectangle (b, 4.0f);

            // Subtle left power/bypass indicator dot on occupied slots (Logic Pro style)
            auto textArea = getLocalBounds().reduced (5, 0);
            if (hasPlugin)
            {
                g.setColour (isBypassed ? TabLogicTheme::kMutedCream.withAlpha (0.35f)
                                        : TabLogicTheme::kAmberTape);
                g.fillEllipse (b.getX() + 4.5f, b.getCentreY() - 2.5f, 5.0f, 5.0f);
                textArea.removeFromLeft (9);
            }

            // Right-edge dropdown chevron ("v")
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

            // Option-click toggles bypass (Logic Pro shortcut!)
            if (e.mods.isAltDown())
            {
                if (onToggleBypass) onToggleBypass();
                return;
            }

            // Right-click or clicking right-edge chevron opens full slot menu
            if (e.mods.isPopupMenu() || e.x >= getWidth() - 18)
            {
                if (onOpenMenu) onOpenMenu();
                return;
            }

            // Left-click body opens plugin GUI
            if (onOpenGui) onOpenGui();
        }
    };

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

    /** Inserts/replaces a plugin cleanly into the requested slot and opens its floating GUI. */
    inline te::ExternalPlugin* loadPluginIntoSlot (te::Edit& edit,
                                                   te::AudioTrack& track,
                                                   const juce::PluginDescription& desc,
                                                   SlotKind kind,
                                                   te::ExternalPlugin* existingInSlot = nullptr)
    {
        int insertIndex = 0;
        if (existingInSlot != nullptr)
        {
            insertIndex = track.pluginList.getPlugins().indexOf (existingInSlot);
            if (insertIndex < 0) insertIndex = (kind == SlotKind::Instrument) ? 0 : 1;
            existingInSlot->deleteFromParent();
        }
        else if (kind == SlotKind::Instrument || desc.isInstrument)
        {
            for (int i = track.pluginList.size(); --i >= 0;)
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (track.pluginList[i]))
                    if (ext->desc.isInstrument)
                        ext->deleteFromParent();
            insertIndex = 0;
        }
        else
        {
            for (int i = 0; i < track.pluginList.size(); ++i)
                if (dynamic_cast<te::ExternalPlugin*> (track.pluginList[i]) != nullptr)
                    insertIndex = i + 1;
        }

        auto plugin = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());
        if (ext == nullptr || ext->getAudioPluginInstance() == nullptr)
            return nullptr;

        track.pluginList.insertPlugin (*plugin, insertIndex, nullptr);
        edit.getTransport().ensureContextAllocated();

        ext->showWindowExplicitly();
        if (ext->windowState != nullptr && ext->windowState->pluginWindow != nullptr)
            ext->windowState->pluginWindow->toFront (true);

        return ext;
    }

    /** Shows Logic Pro's hierarchical Instrument or Audio FX popup menu right on a channel strip. */
    inline void showPluginSlotMenu (juce::Component* targetButton,
                                    te::Edit& edit,
                                    te::AudioTrack& track,
                                    SlotKind kind,
                                    te::ExternalPlugin* existingInSlot,
                                    std::function<void (SlotKind)> onBrowseFullList,
                                    std::function<void ()> onChanged)
    {
        juce::PopupMenu menu;

        constexpr int kIdOpenGui = 1;
        constexpr int kIdBypass  = 2;
        constexpr int kIdRemove  = 3;
        constexpr int kIdBrowse  = 4;
        constexpr int kIdPlugBase = 100;

        if (existingInSlot != nullptr)
        {
            menu.addItem (kIdOpenGui, "Open Plugin GUI (" + existingInSlot->getName() + ")");
            menu.addItem (kIdBypass,  existingInSlot->isEnabled() ? "Bypass Plug-in (Opt+Click)" : "Enable Plug-in");
            menu.addItem (kIdRemove,  "No Plug-in (Remove)");
            menu.addSeparator();
        }

        menu.addItem (kIdBrowse, kind == SlotKind::Instrument ? "Browse & Search All Instruments..."
                                                              : "Browse & Search All Audio FX...");
        menu.addSeparator();

        // Build manufacturer-grouped submenus from cached knownPluginList
        const auto allTypes = edit.engine.getPluginManager().knownPluginList.getTypes();
        std::vector<juce::PluginDescription> matching;
        std::map<juce::String, std::vector<int>> byVendor;

        for (const auto& d : allTypes)
        {
            const bool matchesKind = (kind == SlotKind::Instrument) ? d.isInstrument : (! d.isInstrument);
            if (! matchesKind)
                continue;
            const int idx = static_cast<int> (matching.size());
            matching.push_back (d);
            const auto vendor = d.manufacturerName.trim().isNotEmpty() ? d.manufacturerName.trim() : juce::String ("Other");
            byVendor[vendor].push_back (idx);
        }

        if (matching.empty())
        {
            menu.addItem (-1, "(No plugins indexed yet — open Plugin Browser & Scan)", false);
        }
        else
        {
            for (auto& [vendor, indices] : byVendor)
            {
                std::sort (indices.begin(), indices.end(), [&matching] (int a, int b)
                {
                    return matching[static_cast<size_t> (a)].name.compareIgnoreCase (matching[static_cast<size_t> (b)].name) < 0;
                });

                juce::PopupMenu sub;
                for (int idx : indices)
                {
                    const auto& d = matching[static_cast<size_t> (idx)];
                    sub.addItem (kIdPlugBase + idx, d.name + "  [" + d.pluginFormatName + "]");
                }
                menu.addSubMenu (vendor, sub);
            }
        }

        te::AudioTrack::Ptr safeTrack (&track);
        te::ExternalPlugin::Ptr safeExisting (existingInSlot);
        auto opts = targetButton != nullptr ? juce::PopupMenu::Options().withTargetComponent (targetButton)
                                            : juce::PopupMenu::Options();

        menu.showMenuAsync (opts, [&edit, safeTrack, kind, safeExisting,
                                   matchedList = std::move (matching),
                                   browseCb = std::move (onBrowseFullList),
                                   changedCb = std::move (onChanged)] (int choice)
        {
            if (safeTrack == nullptr || choice <= 0)
                return;

            if (choice == kIdOpenGui && safeExisting != nullptr)
            {
                safeExisting->showWindowExplicitly();
                if (safeExisting->windowState != nullptr && safeExisting->windowState->pluginWindow != nullptr)
                    safeExisting->windowState->pluginWindow->toFront (true);
            }
            else if (choice == kIdBypass && safeExisting != nullptr)
            {
                safeExisting->setEnabled (! safeExisting->isEnabled());
                if (changedCb) changedCb();
            }
            else if (choice == kIdRemove && safeExisting != nullptr)
            {
                safeExisting->deleteFromParent();
                if (changedCb) changedCb();
            }
            else if (choice == kIdBrowse)
            {
                if (browseCb) browseCb (kind);
            }
            else if (choice >= kIdPlugBase)
            {
                const int idx = choice - kIdPlugBase;
                if (idx >= 0 && idx < static_cast<int> (matchedList.size()))
                {
                    loadPluginIntoSlot (edit, *safeTrack, matchedList[static_cast<size_t> (idx)], kind, safeExisting.get());
                    if (changedCb) changedCb();
                }
            }
        });
    }
}
