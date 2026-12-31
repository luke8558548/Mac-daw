#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "PluginSlotMenu.h"

#include <array>
#include <memory>

namespace te = tracktion;

/**
 * Full VST3/AU Instrument & External FX Plugin State Persistence for Prosody Stage & Studio:
 *  - Serializes the exact juce::PluginDescription + Base64 binary plugin state chunk
 *    (so Keyscape, Omnisphere, ValhallaVintageVerb, H-Delay, Pro-Q 4, LA-2A reload with
 *    your exact internal presets on Sunday morning!).
 *  - Restores plugins safely onto Stage Keys Layers (0..3) and Keys FX Bus (0..5),
 *    gracefully skipping any plugin not installed on another machine.
 */
namespace LiveStageRigSerializer
{
    inline std::unique_ptr<juce::XmlElement> captureExternalPluginXml (te::ExternalPlugin& ep,
                                                                       const juce::String& tagName,
                                                                       int slotIdx)
    {
        auto el = std::make_unique<juce::XmlElement> (tagName);
        el->setAttribute ("slot", slotIdx);
        el->setAttribute ("name", ep.getName());
        el->setAttribute ("enabled", ep.isEnabled());

        if (auto* inst = ep.getAudioPluginInstance())
        {
            const auto desc = inst->getPluginDescription();
            if (auto dXml = desc.createXml())
                el->addChildElement (dXml.release());

            juce::MemoryBlock stateBlock;
            inst->getStateInformation (stateBlock);
            if (stateBlock.getSize() > 0)
                el->setAttribute ("stateBase64", stateBlock.toBase64Encoding());
        }
        return el;
    }

    inline te::ExternalPlugin* restoreExternalPluginFromXml (te::Edit& edit,
                                                             te::AudioTrack& track,
                                                             const juce::XmlElement& el,
                                                             TabLogicPluginSlots::SlotKind kind)
    {
        auto* descXml = el.getChildByName ("PLUGIN");
        if (descXml == nullptr)
            return nullptr;

        juce::PluginDescription desc;
        if (! desc.loadFromXml (*descXml))
            return nullptr;

        // Verify the plugin exists in known plugins or on disk so we never crash on missing plugins
        auto* loaded = TabLogicPluginSlots::loadPluginIntoSlot (edit, track, desc, kind, nullptr, true, nullptr);
        if (loaded == nullptr)
            return nullptr;

        const auto b64 = el.getStringAttribute ("stateBase64");
        if (b64.isNotEmpty())
        {
            juce::MemoryBlock stateBlock;
            if (stateBlock.fromBase64Encoding (b64) && stateBlock.getSize() > 0)
            {
                if (auto* inst = loaded->getAudioPluginInstance())
                    inst->setStateInformation (stateBlock.getData(), static_cast<int> (stateBlock.getSize()));
            }
        }
        loaded->setEnabled (el.getBoolAttribute ("enabled", true));
        return loaded;
    }

    /** Captures all Keys Layer VST3/AU Instruments (up to 8) + all 6 Keys Bus External FX plugins into an XML element. */
    template <size_t N>
    inline std::unique_ptr<juce::XmlElement> captureStagePluginsXml (
        const std::array<te::AudioTrack*, N>& layerTracks,
        const std::array<te::ExternalPlugin*, 6>& externalFx)
    {
        auto root = std::make_unique<juce::XmlElement> ("StagePlugins");
        for (size_t i = 0; i < N; ++i)
        {
            if (layerTracks[i] != nullptr)
                if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*layerTracks[i]))
                    if (auto x = captureExternalPluginXml (*inst, "LayerInstrument", static_cast<int> (i)))
                        root->addChildElement (x.release());
        }
        for (int m = 0; m < 6; ++m)
        {
            if (auto* fx = externalFx[static_cast<size_t> (m)])
                if (auto x = captureExternalPluginXml (*fx, "BusFxPlugin", m))
                    root->addChildElement (x.release());
        }
        return root;
    }

    /** Captures up to 8 instrument tracks of a Prosody Studio Edit into a StagePlugins XML preset for 1-click Send to Stage! */
    inline std::unique_ptr<juce::XmlElement> captureStudioInstrumentsForStage (te::Edit& studioEdit)
    {
        auto root = std::make_unique<juce::XmlElement> ("StagePlugins");
        int layerSlot = 0;
        for (auto* tr : te::getAudioTracks (studioEdit))
        {
            if (layerSlot >= 8) break;
            if (tr == nullptr || tr->state.getProperty ("isAuxBus", false)) continue;
            if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*tr))
            {
                if (auto x = captureExternalPluginXml (*inst, "LayerInstrument", layerSlot))
                {
                    x->setAttribute ("trackTitle", tr->getName());
                    root->addChildElement (x.release());
                    ++layerSlot;
                }
            }
        }
        return root;
    }
}
