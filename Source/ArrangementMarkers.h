#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include <algorithm>
#include <vector>

namespace te = tracktion;

/**
 * Song arrangement markers (Intro, Verse, Pre-Chorus, Chorus, Bridge, Outro) persisted on
 * te::Edit::state and exported directly into lukedaw/1 project.json & tablet/manifest.json.
 * Supports full interactive editing: add, rename, move to bar, change colour, loop section, and delete.
 */
struct ArrangementMarkers
{
    struct Marker
    {
        juce::String name;
        int bar = 1; // 1-indexed start bar
        int lengthBars = 4; // explicit section duration in bars (resizable!)
        juce::String colourHex = "#4d8966";
    };

    static constexpr int kNumPaletteColours = 8;

    static const char* paletteHex (int idx) noexcept
    {
        static const char* kHex[kNumPaletteColours] = {
            "#4d8966", "#4e89c9", "#cfac77", "#e07a5f",
            "#9b6ad6", "#36c9b8", "#7ac74f", "#8c9aa8"
        };
        return kHex[juce::jlimit (0, kNumPaletteColours - 1, idx)];
    }

    static const char* paletteName (int idx) noexcept
    {
        static const char* kNames[kNumPaletteColours] = {
            "Forest Emerald", "Ocean Blue", "Warm Amber", "Sunset Coral",
            "Royal Orchid", "Luminous Teal", "Meadow Lime", "Warm Slate"
        };
        return kNames[juce::jlimit (0, kNumPaletteColours - 1, idx)];
    }

    static constexpr int kNumQuickSections = 9;

    static const char* quickSectionName (int idx) noexcept
    {
        static const char* kSections[kNumQuickSections] = {
            "Intro", "Verse", "Pre-Chorus", "Chorus", "Verse 2", "Bridge", "Solo", "Breakdown", "Outro"
        };
        return kSections[juce::jlimit (0, kNumQuickSections - 1, idx)];
    }

    static const char* defaultColourForSection (int idx) noexcept
    {
        return paletteHex (idx % kNumPaletteColours);
    }

    static juce::Colour colourFromHex (const juce::String& hex)
    {
        const auto clean = hex.trimCharactersAtStart ("#");
        if (clean.length() == 6)
            return juce::Colour::fromString ("ff" + clean);
        return juce::Colour (0xff4d8966);
    }

    static std::unique_ptr<juce::Drawable> makeColourSwatchIcon (const juce::String& hex, int sz = 10)
    {
        juce::Image img (juce::Image::ARGB, sz * 2, sz * 2, true);
        juce::Graphics ig (img);
        ig.addTransform (juce::AffineTransform::scale (2.0f));
        ig.setColour (colourFromHex (hex));
        ig.fillRoundedRectangle (1.0f, 1.0f, static_cast<float> (sz) - 2.0f, static_cast<float> (sz) - 2.0f, 2.5f);
        ig.setColour (juce::Colours::white.withAlpha (0.4f));
        ig.drawRoundedRectangle (1.0f, 1.0f, static_cast<float> (sz) - 2.0f, static_cast<float> (sz) - 2.0f, 2.5f, 0.8f);
        auto dr = std::make_unique<juce::DrawableImage> (img);
        dr->setBoundingBox (juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (sz), static_cast<float> (sz)));
        return dr;
    }

    static std::vector<Marker> loadFromEdit (te::Edit& edit)
    {
        std::vector<Marker> out;
        auto tree = edit.state.getChildWithName ("ARRANGEMENT_MARKERS");
        const bool initialized = tree.isValid() && static_cast<bool> (tree.getProperty ("initialized", false));

        if (tree.isValid())
        {
            for (int i = 0; i < tree.getNumChildren(); ++i)
            {
                auto c = tree.getChild (i);
                Marker m;
                m.name       = c.getProperty ("name", "Section").toString();
                m.bar        = juce::jmax (1, static_cast<int> (c.getProperty ("bar", 1)));
                m.lengthBars = juce::jlimit (1, 128, static_cast<int> (c.getProperty ("lengthBars", 4)));
                m.colourHex  = c.getProperty ("colour", "#4d8966").toString();
                out.push_back (std::move (m));
            }
        }
        if (out.empty() && ! initialized)
            out.push_back ({ "Intro", 1, 4, "#4d8966" });

        std::sort (out.begin(), out.end(), [] (const Marker& a, const Marker& b) { return a.bar < b.bar; });
        return out;
    }

    static void saveToEdit (te::Edit& edit, const std::vector<Marker>& markers)
    {
        auto sorted = markers;
        std::sort (sorted.begin(), sorted.end(), [] (const Marker& a, const Marker& b) { return a.bar < b.bar; });

        auto tree = edit.state.getOrCreateChildWithName ("ARRANGEMENT_MARKERS", nullptr);
        tree.setProperty ("initialized", true, nullptr);
        tree.removeAllChildren (nullptr);
        for (const auto& m : sorted)
        {
            juce::ValueTree c ("MARKER");
            c.setProperty ("name",       m.name, nullptr);
            c.setProperty ("bar",        juce::jmax (1, m.bar), nullptr);
            c.setProperty ("lengthBars", juce::jlimit (1, 128, m.lengthBars), nullptr);
            c.setProperty ("colour",     m.colourHex, nullptr);
            tree.addChild (c, -1, nullptr);
        }
    }

    static int getSectionEndBar (const std::vector<Marker>& markers, int markerIdx, int defaultSectionBars = 4)
    {
        if (markerIdx < 0 || markerIdx >= static_cast<int> (markers.size()))
            return 1 + defaultSectionBars;
        const auto& mk = markers[static_cast<size_t> (markerIdx)];
        int endBar = mk.bar + juce::jmax (1, mk.lengthBars);
        if (markerIdx + 1 < static_cast<int> (markers.size()))
            endBar = juce::jmin (endBar, juce::jmax (mk.bar + 1, markers[static_cast<size_t> (markerIdx + 1)].bar));
        return juce::jmax (mk.bar + 1, endBar);
    }

    static Marker addMarkerAtBar (te::Edit& edit,
                                  int bar,
                                  const juce::String& customName = {},
                                  const juce::String& customHex  = {})
    {
        const int targetBar = juce::jmax (1, bar);
        auto list = loadFromEdit (edit);

        // Pick first unused musical section name if customName not supplied
        juce::String chosenName = customName.trim();
        juce::String chosenHex  = customHex.trim();
        if (chosenName.isEmpty())
        {
            int pickIdx = static_cast<int> (list.size()) % kNumQuickSections;
            for (int cand = 0; cand < kNumQuickSections; ++cand)
            {
                bool used = false;
                for (const auto& m : list)
                    if (m.name.equalsIgnoreCase (quickSectionName (cand))) { used = true; break; }
                if (! used) { pickIdx = cand; break; }
            }
            chosenName = quickSectionName (pickIdx);
            if (chosenHex.isEmpty())
                chosenHex = defaultColourForSection (pickIdx);
        }
        else if (chosenHex.isEmpty())
        {
            chosenHex = paletteHex (static_cast<int> (list.size()) % kNumPaletteColours);
        }

        // Update existing marker if one already sits on this exact bar
        for (auto& existing : list)
        {
            if (existing.bar == targetBar)
            {
                existing.name      = chosenName;
                existing.colourHex = chosenHex;
                saveToEdit (edit, list);
                return existing;
            }
        }

        Marker added { chosenName, targetBar, 4, chosenHex };
        list.push_back (added);
        saveToEdit (edit, list);
        return added;
    }

    static bool resizeMarkerLength (te::Edit& edit, int markerIdx, int newLengthBars)
    {
        auto list = loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (list.size()))
            return false;
        int maxLen = 128;
        if (markerIdx + 1 < static_cast<int> (list.size()))
            maxLen = juce::jmax (1, list[static_cast<size_t> (markerIdx + 1)].bar - list[static_cast<size_t> (markerIdx)].bar);
        list[static_cast<size_t> (markerIdx)].lengthBars = juce::jlimit (1, maxLen, newLengthBars);
        saveToEdit (edit, list);
        return true;
    }

    static int trimMarkerStart (te::Edit& edit, int markerIdx, int newStartBar)
    {
        auto list = loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (list.size()))
            return -1;
        auto& mk = list[static_cast<size_t> (markerIdx)];
        const int endBar = getSectionEndBar (list, markerIdx, 4);
        const int minBar = (markerIdx > 0) ? getSectionEndBar (list, markerIdx - 1, 1) : 1;
        const int clampedStart = juce::jlimit (minBar, juce::jmax (minBar, endBar - 1), newStartBar);
        mk.bar = clampedStart;
        mk.lengthBars = juce::jmax (1, endBar - clampedStart);
        saveToEdit (edit, list);
        return markerIdx;
    }

    static bool renameMarker (te::Edit& edit, int markerIdx, const juce::String& newName)
    {
        const auto cleaned = newName.trim();
        if (cleaned.isEmpty())
            return false;
        auto list = loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (list.size()))
            return false;
        list[static_cast<size_t> (markerIdx)].name = cleaned;
        saveToEdit (edit, list);
        return true;
    }

    static int moveMarkerToBar (te::Edit& edit, int markerIdx, int newBar)
    {
        const int clampedBar = juce::jmax (1, newBar);
        auto list = loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (list.size()))
            return -1;

        // Avoid colliding on the exact same bar as another marker
        for (int i = 0; i < static_cast<int> (list.size()); ++i)
            if (i != markerIdx && list[static_cast<size_t> (i)].bar == clampedBar)
                return markerIdx;

        const auto movedName = list[static_cast<size_t> (markerIdx)].name;
        list[static_cast<size_t> (markerIdx)].bar = clampedBar;
        saveToEdit (edit, list);

        auto updated = loadFromEdit (edit);
        for (int i = 0; i < static_cast<int> (updated.size()); ++i)
            if (updated[static_cast<size_t> (i)].bar == clampedBar && updated[static_cast<size_t> (i)].name == movedName)
                return i;
        return markerIdx;
    }

    static bool setMarkerColour (te::Edit& edit, int markerIdx, const juce::String& hex)
    {
        auto list = loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (list.size()))
            return false;
        list[static_cast<size_t> (markerIdx)].colourHex = hex;
        saveToEdit (edit, list);
        return true;
    }

    static bool deleteMarker (te::Edit& edit, int markerIdx)
    {
        auto list = loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (list.size()))
            return false;
        list.erase (list.begin() + markerIdx);
        saveToEdit (edit, list);
        return true;
    }

    static juce::Array<juce::var> toJsonArray (te::Edit& edit)
    {
        juce::Array<juce::var> arr;
        for (const auto& m : loadFromEdit (edit))
        {
            auto* obj = new juce::DynamicObject();
            obj->setProperty ("name",       m.name);
            obj->setProperty ("bar",        m.bar);
            obj->setProperty ("lengthBars", m.lengthBars);
            obj->setProperty ("colour",     m.colourHex);
            arr.add (juce::var (obj));
        }
        return arr;
    }
};
