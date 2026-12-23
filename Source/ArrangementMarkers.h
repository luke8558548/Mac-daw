#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include <algorithm>
#include <vector>

namespace te = tracktion;

/**
 * Song arrangement markers (Intro, Verse, Chorus, Bridge, Outro) persisted on
 * te::Edit::state and exported directly into lukedaw/1 project.json & tablet/manifest.json.
 */
struct ArrangementMarkers
{
    struct Marker
    {
        juce::String name;
        int bar = 1; // 1-indexed
        juce::String colourHex = "#4d8966";
    };

    static std::vector<Marker> loadFromEdit (te::Edit& edit)
    {
        std::vector<Marker> out;
        auto tree = edit.state.getChildWithName ("ARRANGEMENT_MARKERS");
        if (tree.isValid())
        {
            for (int i = 0; i < tree.getNumChildren(); ++i)
            {
                auto c = tree.getChild (i);
                Marker m;
                m.name      = c.getProperty ("name", "Section").toString();
                m.bar       = juce::jmax (1, static_cast<int> (c.getProperty ("bar", 1)));
                m.colourHex = c.getProperty ("colour", "#4d8966").toString();
                out.push_back (std::move (m));
            }
        }
        if (out.empty())
            out.push_back ({ "Intro", 1, "#4d8966" });

        std::sort (out.begin(), out.end(), [] (const Marker& a, const Marker& b) { return a.bar < b.bar; });
        return out;
    }

    static void saveToEdit (te::Edit& edit, const std::vector<Marker>& markers)
    {
        auto tree = edit.state.getOrCreateChildWithName ("ARRANGEMENT_MARKERS", nullptr);
        tree.removeAllChildren (nullptr);
        for (const auto& m : markers)
        {
            juce::ValueTree c ("MARKER");
            c.setProperty ("name",   m.name, nullptr);
            c.setProperty ("bar",    m.bar, nullptr);
            c.setProperty ("colour", m.colourHex, nullptr);
            tree.addChild (c, -1, nullptr);
        }
    }

    static Marker addMarkerAtBar (te::Edit& edit, int bar)
    {
        auto list = loadFromEdit (edit);
        static const char* kSections[] = { "Intro", "Verse", "Pre-Chorus", "Chorus", "Verse 2", "Bridge", "Outro" };
        static const char* kColours[]  = { "#4d8966", "#5d8ac9", "#cfac77", "#e0a458", "#7ac74f", "#633b9b", "#b3ad9e" };
        const int idx = static_cast<int> (list.size()) % 7;

        // Avoid duplicate marker on the exact same bar
        for (auto& existing : list)
        {
            if (existing.bar == bar)
            {
                existing.name = kSections[idx];
                existing.colourHex = kColours[idx];
                saveToEdit (edit, list);
                return existing;
            }
        }

        Marker added { kSections[idx], juce::jmax (1, bar), kColours[idx] };
        list.push_back (added);
        std::sort (list.begin(), list.end(), [] (const Marker& a, const Marker& b) { return a.bar < b.bar; });
        saveToEdit (edit, list);
        return added;
    }

    static juce::Array<juce::var> toJsonArray (te::Edit& edit)
    {
        juce::Array<juce::var> arr;
        for (const auto& m : loadFromEdit (edit))
        {
            auto* obj = new juce::DynamicObject();
            obj->setProperty ("name",   m.name);
            obj->setProperty ("bar",    m.bar);
            obj->setProperty ("colour", m.colourHex);
            arr.add (juce::var (obj));
        }
        return arr;
    }
};
