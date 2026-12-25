#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "PluginSlotMenu.h"
#include "TrackSends.h"

#include <vector>

namespace te = tracktion;

/**
 * Curated 1-Click "My Studio Racks" built specifically around Luke's installed VST3/AU suite:
 *  - Vocals: Melodyne, Auto-Tune Pro, AVOX Choir, FabFilter Pro-Q 4, UADx 1176/LA-2A, SSL Vocalstrip 2, soothe2
 *  - Guitars: Neural DSP Archetype (John Mayer X, Cory Wong X, Mateus Asato, Plini X), Strymon BigSky, UADx Neve 1073
 *  - Keys & Synths: Keyscape, Analog Lab V, Serum 2, ValhallaShimmer, RC-20 Retro Color
 *  - Drums & Bass: SSL Native Drumstrip, UADx API 2500, Pultec EQP-1A, Black Box HG-2MS
 *  - Stereo Out Mastering: SSL Native Bus Compressor 2, UADx API 2500, Black Box HG-2MS, Ozone 12
 */
namespace ProsodyPluginRacks
{
    struct RackDef
    {
        const char* category;
        const char* name;
        const char* subtitle;
        bool        isMaster;
        const char* instrumentQuery; // optional instrument plugin (nullptr for audio/master racks)
        const char* fxQueries[5];    // up to 5 ordered Audio FX plugins
        int         sendBusIdx;      // -1 = no send, 0 = Bus 1 Reverb, 1 = Bus 2 Delay
        const char* sendPresetName;
        const char* sendPluginQuery;
        double      sendDb;
    };

    inline const std::vector<RackDef>& getRacks()
    {
        static const std::vector<RackDef> kRacks = {
            // VOCALS
            { "Vocals", "Lead Vocal - Modern Worship",
              "Melodyne + Pro-Q 4 + UADx 1176 + UADx LA-2A + soothe2 + VintageVerb", false,
              nullptr, { "Melodyne", "Pro-Q 4", "1176", "LA-2A", "soothe2" },
              0, "VintageVerb", "ValhallaVintageVerb", -12.0 },
            { "Vocals", "Lead Vocal - Pop / Auto-Tune Pro",
              "Auto-Tune Pro + SSL Vocalstrip 2 + soothe2 + VintageVerb", false,
              nullptr, { "Auto-Tune Pro", "Vocalstrip 2", "soothe2", nullptr, nullptr },
              0, "VintageVerb", "ValhallaVintageVerb", -13.0 },
            { "Vocals", "BGV / Lush Worship Choir",
              "Pro-Q 4 + AVOX Choir + UADx LA-2A + ValhallaShimmer", false,
              nullptr, { "Pro-Q 4", "AVOX CHOIR", "LA-2A", nullptr, nullptr },
              0, "Shimmer", "ValhallaShimmer", -10.5 },

            // GUITARS (NEURAL DSP + STRYMON)
            { "Guitars", "Worship Ambient Electric (John Mayer X + BigSky)",
              "Archetype John Mayer X + Strymon BigSky + Pro-Q 4", false,
              nullptr, { "Archetype John Mayer", "BigSky", "Pro-Q 4", nullptr, nullptr },
              -1, nullptr, nullptr, -12.0 },
            { "Guitars", "Clean Funk / Rhythm Electric (Cory Wong X)",
              "Archetype Cory Wong X + UADx 1176 + VintageVerb send", false,
              nullptr, { "Archetype Cory Wong", "1176", nullptr, nullptr, nullptr },
              0, "VintageVerb", "ValhallaVintageVerb", -14.0 },
            { "Guitars", "Lead / Solo Electric (Mateus Asato + BigSky)",
              "Archetype Mateus Asato + EchoBoy + Strymon BigSky", false,
              nullptr, { "Archetype Mateus Asato", "EchoBoy", "BigSky", nullptr, nullptr },
              -1, nullptr, nullptr, -12.0 },
            { "Guitars", "Acoustic Guitar - Warm Studio",
              "UADx Neve 1073 + UADx LA-2A + soothe2 + Capitol Chambers", false,
              nullptr, { "Neve 1073", "LA-2A", "soothe2", nullptr, nullptr },
              0, "Chambers", "Capitol Chambers", -13.0 },

            // KEYS & SYNTHS
            { "Keys & Synths", "Keyscape Grand - Studio Ready",
              "Keyscape + Pro-Q 4 + UADx LA-2A + VintageVerb send", false,
              "Keyscape", { "Pro-Q 4", "LA-2A", nullptr, nullptr, nullptr },
              0, "VintageVerb", "ValhallaVintageVerb", -11.5 },
            { "Keys & Synths", "Ambient Worship Pad (Analog Lab + Shimmer + RC-20)",
              "Analog Lab V + ValhallaShimmer + RC-20 Retro Color", false,
              "Analog Lab V", { "ValhallaShimmer", "RC-20", "Pro-Q 4", nullptr, nullptr },
              -1, nullptr, nullptr, -12.0 },
            { "Keys & Synths", "Modern Synth Lead (Serum 2)",
              "Serum 2 + Pro-Q 4 + EchoBoy", false,
              "Serum2", { "Pro-Q 4", "EchoBoy", nullptr, nullptr, nullptr },
              0, "VintageVerb", "ValhallaVintageVerb", -14.0 },

            // DRUMS & BASS
            { "Drums & Bass", "Drum Bus - Punchy SSL & API",
              "SSL Native Drumstrip + UADx API 2500 + Black Box HG-2MS", false,
              nullptr, { "Drumstrip", "API 2500", "HG-2MS", nullptr, nullptr },
              -1, nullptr, nullptr, -12.0 },
            { "Drums & Bass", "Bass - Warm Analog Neve & Pultec",
              "UADx Neve 1073 + UADx 1176 + UADx Pultec EQP-1A", false,
              nullptr, { "Neve 1073", "1176", "Pultec EQP-1A", nullptr, nullptr },
              -1, nullptr, nullptr, -12.0 },

            // MASTERING (STEREO OUT)
            { "Mastering", "Stereo Out - SSL Bus Glue + Ozone 12",
              "SSL Native Bus Compressor 2 + Ozone 12", true,
              nullptr, { "SSL Native Bus Compressor 2", "Ozone 12", nullptr, nullptr, nullptr },
              -1, nullptr, nullptr, -12.0 },
            { "Mastering", "Stereo Out - UAD Analog + Black Box + Ozone 12",
              "UADx API 2500 + UADx Pultec EQP-1A + Black Box HG-2MS + Ozone 12", true,
              nullptr, { "API 2500", "Pultec EQP-1A", "HG-2MS", "Ozone 12", nullptr },
              -1, nullptr, nullptr, -12.0 }
        };
        return kRacks;
    }

    inline void addRacksSubMenu (juce::PopupMenu& parent, int baseId, bool includeMasterRacks = false)
    {
        const auto& racks = getRacks();
        std::vector<juce::String> cats;
        for (const auto& r : racks)
        {
            if (r.isMaster && ! includeMasterRacks) continue;
            if (std::find (cats.begin(), cats.end(), juce::String (r.category)) == cats.end())
                cats.push_back (r.category);
        }

        juce::PopupMenu root;
        root.addSectionHeader ("1-CLICK RACKS  (USING YOUR PLUGINS)");
        for (const auto& cat : cats)
        {
            juce::PopupMenu sub;
            for (int i = 0; i < static_cast<int> (racks.size()); ++i)
            {
                const auto& r = racks[static_cast<size_t> (i)];
                if (r.isMaster && ! includeMasterRacks) continue;
                if (cat == r.category)
                    sub.addItem (baseId + i, juce::String (r.name));
            }
            root.addSubMenu (cat, sub);
        }
        parent.addSubMenu ("My Studio Racks (1-Click)", root);
    }

    inline int applyRack (te::Edit& edit, te::AudioTrack* track, int rackIdx, juce::String* outMsg = nullptr)
    {
        const auto& racks = getRacks();
        if (rackIdx < 0 || rackIdx >= static_cast<int> (racks.size()))
            return 0;

        const auto& r = racks[static_cast<size_t> (rackIdx)];
        int loaded = 0;

        if (r.isMaster)
        {
            for (const char* q : r.fxQueries)
            {
                if (q == nullptr) continue;
                juce::PluginDescription d;
                if (TabLogicPluginSlots::findPluginByQuery (edit.engine, q, false, d, true))
                {
                    if (TabLogicPluginSlots::loadMasterPluginIntoSlot (edit, d, nullptr, false, nullptr) != nullptr)
                        ++loaded;
                }
            }
            if (outMsg != nullptr)
                *outMsg = "Loaded Master Rack '" + juce::String (r.name) + "' (" + juce::String (loaded) + " plugins on Stereo Out)";
            return loaded;
        }

        if (track == nullptr)
            return 0;

        if (r.instrumentQuery != nullptr)
        {
            juce::PluginDescription idesc;
            if (TabLogicPluginSlots::findPluginByQuery (edit.engine, r.instrumentQuery, true, idesc, true))
            {
                if (TabLogicPluginSlots::loadPluginIntoSlot (edit, *track, idesc, TabLogicPluginSlots::SlotKind::Instrument,
                                                             TabLogicPluginSlots::getTrackInstrument (*track), false, nullptr) != nullptr)
                    ++loaded;
            }
        }

        for (const char* q : r.fxQueries)
        {
            if (q == nullptr) continue;
            if (juce::String (q).equalsIgnoreCase ("Pro-Q 4"))
            {
                if (TabLogicPluginSlots::openOrInsertProQ4 (edit, *track, false, nullptr) != nullptr)
                    ++loaded;
                continue;
            }
            if (juce::String (q).equalsIgnoreCase ("Melodyne"))
            {
                if (TabLogicPluginSlots::openOrInsertMelodyne (edit, *track, false, nullptr) != nullptr)
                    ++loaded;
                continue;
            }
            juce::PluginDescription d;
            if (TabLogicPluginSlots::findPluginByQuery (edit.engine, q, false, d, true))
            {
                if (TabLogicPluginSlots::loadPluginIntoSlot (edit, *track, d, TabLogicPluginSlots::SlotKind::AudioFx,
                                                             nullptr, false, nullptr) != nullptr)
                    ++loaded;
            }
        }

        if (r.sendBusIdx >= 0 && r.sendPresetName != nullptr && r.sendPluginQuery != nullptr)
        {
            TrackSendsState::ensureAuxBusWithPreset (edit, r.sendBusIdx, r.sendPresetName, r.sendPluginQuery);
            auto sends = TrackSendsState::loadFromTrack (*track);
            bool foundSlot = false;
            for (int s = 0; s < TrackSendsState::kMaxSendSlots; ++s)
                if (sends.slots[static_cast<size_t> (s)].busIndex == r.sendBusIdx)
                {
                    sends.slots[static_cast<size_t> (s)].gainDb = r.sendDb;
                    sends.slots[static_cast<size_t> (s)].enabled = true;
                    foundSlot = true;
                    break;
                }
            if (! foundSlot)
            {
                for (int s = 0; s < TrackSendsState::kMaxSendSlots; ++s)
                    if (sends.slots[static_cast<size_t> (s)].busIndex < 0)
                    {
                        sends.slots[static_cast<size_t> (s)] = { r.sendBusIdx, r.sendPresetName, r.sendDb, true };
                        break;
                    }
            }
            TrackSendsState::saveToTrack (*track, sends);
        }

        if (outMsg != nullptr)
            *outMsg = "Loaded Rack '" + juce::String (r.name) + "' (" + juce::String (loaded) + " plugins"
                      + (r.sendBusIdx >= 0 ? " + Bus Send)" : ")");
        return loaded;
    }
}
