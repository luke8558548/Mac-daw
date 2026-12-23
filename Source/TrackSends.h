#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include <array>

namespace te = tracktion;

/**
 * Per-track auxiliary bus sends (Bus 1 Reverb, Bus 2 Delay), stored directly
 * on te::AudioTrack::state and exported into lukedaw/1 project.json "sends".
 */
struct TrackSendsState
{
    struct SendSlot
    {
        juce::String busName;
        double gainDb = -60.0; // -60 dB = off
        bool enabled = false;
    };

    std::array<SendSlot, 2> slots {{
        { "Bus 1 (Reverb)", -60.0, false },
        { "Bus 2 (Delay)",  -60.0, false }
    }};

    static TrackSendsState loadFromTrack (te::AudioTrack& track)
    {
        TrackSendsState s;
        auto tree = track.state.getChildWithName ("TRACK_SENDS");
        if (! tree.isValid())
            return s;

        for (int i = 0; i < 2; ++i)
        {
            auto child = tree.getChildWithProperty ("index", i);
            if (! child.isValid())
                continue;
            auto& slot = s.slots[static_cast<size_t> (i)];
            slot.busName = child.getProperty ("bus", slot.busName).toString();
            slot.gainDb  = static_cast<double> (child.getProperty ("gainDb", slot.gainDb));
            slot.enabled = static_cast<bool> (child.getProperty ("enabled", slot.gainDb > -59.5));
        }
        return s;
    }

    static void saveToTrack (te::AudioTrack& track, const TrackSendsState& s)
    {
        auto tree = track.state.getOrCreateChildWithName ("TRACK_SENDS", nullptr);
        for (int i = 0; i < 2; ++i)
        {
            auto child = tree.getChildWithProperty ("index", i);
            if (! child.isValid())
            {
                child = juce::ValueTree ("SEND");
                child.setProperty ("index", i, nullptr);
                tree.addChild (child, -1, nullptr);
            }
            const auto& slot = s.slots[static_cast<size_t> (i)];
            child.setProperty ("bus",     slot.busName, nullptr);
            child.setProperty ("gainDb",  slot.gainDb, nullptr);
            child.setProperty ("enabled", slot.enabled, nullptr);
        }
    }

    juce::var toJson() const
    {
        juce::Array<juce::var> arr;
        for (const auto& slot : slots)
        {
            auto* obj = new juce::DynamicObject();
            obj->setProperty ("bus", slot.busName);
            obj->setProperty ("gainDb", slot.gainDb);
            obj->setProperty ("enabled", slot.enabled);
            arr.add (juce::var (obj));
        }
        return juce::var (arr);
    }

    static TrackSendsState fromJson (const juce::var& v)
    {
        TrackSendsState s;
        if (! v.isArray())
            return s;
        for (int i = 0; i < 2 && i < v.size(); ++i)
        {
            if (! v[i].isObject()) continue;
            auto& slot = s.slots[static_cast<size_t> (i)];
            slot.busName = v[i].getProperty ("bus", slot.busName).toString();
            slot.gainDb  = static_cast<double> (v[i].getProperty ("gainDb", slot.gainDb));
            slot.enabled = static_cast<bool> (v[i].getProperty ("enabled", slot.gainDb > -59.5));
        }
        return s;
    }
};
