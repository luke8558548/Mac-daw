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
        int bar = 1; // 1-indexed start bar (legacy integer)
        int lengthBars = 4; // explicit section duration in bars (legacy integer)
        juce::String colourHex = "#4d8966";
        double exactBar = 1.0;       // fractional 1-indexed bar (supports Free snap!)
        double exactLengthBars = 4.0; // fractional bar length (supports Free snap!)

        double getStartBar() const noexcept  { return exactBar >= 1.0 ? exactBar : static_cast<double> (juce::jmax (1, bar)); }
        double getLengthBars() const noexcept { return exactLengthBars >= 0.25 ? exactLengthBars : static_cast<double> (juce::jmax (1, lengthBars)); }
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
                m.name            = c.getProperty ("name", "Section").toString();
                m.bar             = juce::jmax (1, static_cast<int> (c.getProperty ("bar", 1)));
                m.lengthBars      = juce::jlimit (1, 128, static_cast<int> (c.getProperty ("lengthBars", 4)));
                m.colourHex       = c.getProperty ("colour", "#4d8966").toString();
                m.exactBar        = juce::jmax (1.0, static_cast<double> (c.getProperty ("exactBar", static_cast<double> (m.bar))));
                m.exactLengthBars = juce::jlimit (0.25, 128.0, static_cast<double> (c.getProperty ("exactLengthBars", static_cast<double> (m.lengthBars))));
                out.push_back (std::move (m));
            }
        }
        if (out.empty() && ! initialized)
            out.push_back ({ "Intro", 1, 4, "#4d8966", 1.0, 4.0 });

        std::sort (out.begin(), out.end(), [] (const Marker& a, const Marker& b) { return a.getStartBar() < b.getStartBar(); });
        return out;
    }

    static void saveToEdit (te::Edit& edit, const std::vector<Marker>& markers)
    {
        auto sorted = markers;
        std::sort (sorted.begin(), sorted.end(), [] (const Marker& a, const Marker& b) { return a.getStartBar() < b.getStartBar(); });

        auto* um = &edit.getUndoManager();
        um->beginNewTransaction ("Edit Arrangement Markers");

        auto tree = edit.state.getOrCreateChildWithName ("ARRANGEMENT_MARKERS", um);
        tree.setProperty ("initialized", true, um);
        tree.removeAllChildren (um);
        for (const auto& m : sorted)
        {
            juce::ValueTree c ("MARKER");
            c.setProperty ("name",            m.name, nullptr);
            c.setProperty ("bar",             juce::jmax (1, juce::roundToInt (m.getStartBar())), nullptr);
            c.setProperty ("lengthBars",      juce::jlimit (1, 128, juce::roundToInt (m.getLengthBars())), nullptr);
            c.setProperty ("exactBar",        m.getStartBar(), nullptr);
            c.setProperty ("exactLengthBars", m.getLengthBars(), nullptr);
            c.setProperty ("colour",          m.colourHex, nullptr);
            tree.addChild (c, -1, um);
        }
    }

    static double getSectionEndBarExact (const std::vector<Marker>& markers, int markerIdx, double defaultSectionBars = 4.0)
    {
        if (markerIdx < 0 || markerIdx >= static_cast<int> (markers.size()))
            return 1.0 + defaultSectionBars;
        const auto& mk = markers[static_cast<size_t> (markerIdx)];
        double endBar = mk.getStartBar() + juce::jmax (0.25, mk.getLengthBars());
        if (markerIdx + 1 < static_cast<int> (markers.size()))
            endBar = juce::jmin (endBar, juce::jmax (mk.getStartBar() + 0.25, markers[static_cast<size_t> (markerIdx + 1)].getStartBar()));
        return juce::jmax (mk.getStartBar() + 0.25, endBar);
    }

    static int getSectionEndBar (const std::vector<Marker>& markers, int markerIdx, int defaultSectionBars = 4)
    {
        return juce::jmax (2, juce::roundToInt (getSectionEndBarExact (markers, markerIdx, static_cast<double> (defaultSectionBars))));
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

        Marker added { chosenName, targetBar, 4, chosenHex, static_cast<double> (targetBar), 4.0 };
        list.push_back (added);
        saveToEdit (edit, list);
        return added;
    }

    static bool resizeMarkerLengthExact (te::Edit& edit, int markerIdx, double newLengthBars)
    {
        auto list = loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (list.size()))
            return false;
        double maxLen = 128.0;
        if (markerIdx + 1 < static_cast<int> (list.size()))
            maxLen = juce::jmax (0.25, list[static_cast<size_t> (markerIdx + 1)].getStartBar() - list[static_cast<size_t> (markerIdx)].getStartBar());
        const double clamped = juce::jlimit (0.25, maxLen, newLengthBars);
        list[static_cast<size_t> (markerIdx)].exactLengthBars = clamped;
        list[static_cast<size_t> (markerIdx)].lengthBars = juce::jmax (1, juce::roundToInt (clamped));
        saveToEdit (edit, list);
        return true;
    }

    static bool resizeMarkerLength (te::Edit& edit, int markerIdx, int newLengthBars)
    {
        return resizeMarkerLengthExact (edit, markerIdx, static_cast<double> (juce::jmax (1, newLengthBars)));
    }

    static int trimMarkerStartExact (te::Edit& edit, int markerIdx, double newStartBar)
    {
        auto list = loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (list.size()))
            return -1;
        auto& mk = list[static_cast<size_t> (markerIdx)];
        const double endBar = getSectionEndBarExact (list, markerIdx, 4.0);
        const double minBar = (markerIdx > 0) ? getSectionEndBarExact (list, markerIdx - 1, 1.0) : 1.0;
        const double clampedStart = juce::jlimit (minBar, juce::jmax (minBar, endBar - 0.25), newStartBar);
        mk.exactBar = clampedStart;
        mk.bar = juce::jmax (1, juce::roundToInt (clampedStart));
        mk.exactLengthBars = juce::jmax (0.25, endBar - clampedStart);
        mk.lengthBars = juce::jmax (1, juce::roundToInt (mk.exactLengthBars));
        saveToEdit (edit, list);
        return markerIdx;
    }

    static int trimMarkerStart (te::Edit& edit, int markerIdx, int newStartBar)
    {
        return trimMarkerStartExact (edit, markerIdx, static_cast<double> (juce::jmax (1, newStartBar)));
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

    static int moveMarkerExact (te::Edit& edit, int markerIdx, double newStartBar)
    {
        const double clampedBar = juce::jmax (1.0, newStartBar);
        auto list = loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (list.size()))
            return -1;

        for (int i = 0; i < static_cast<int> (list.size()); ++i)
            if (i != markerIdx && std::abs (list[static_cast<size_t> (i)].getStartBar() - clampedBar) < 0.2)
                return markerIdx;

        const auto movedName = list[static_cast<size_t> (markerIdx)].name;
        list[static_cast<size_t> (markerIdx)].exactBar = clampedBar;
        list[static_cast<size_t> (markerIdx)].bar = juce::jmax (1, juce::roundToInt (clampedBar));
        saveToEdit (edit, list);

        auto updated = loadFromEdit (edit);
        for (int i = 0; i < static_cast<int> (updated.size()); ++i)
            if (std::abs (updated[static_cast<size_t> (i)].getStartBar() - clampedBar) < 0.01 && updated[static_cast<size_t> (i)].name == movedName)
                return i;
        return markerIdx;
    }

    static int moveMarkerToBar (te::Edit& edit, int markerIdx, int newBar)
    {
        return moveMarkerExact (edit, markerIdx, static_cast<double> (juce::jmax (1, newBar)));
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
