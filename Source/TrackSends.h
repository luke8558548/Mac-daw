#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include <array>

namespace te = tracktion;

/**
 * Per-track auxiliary bus sends (Bus 1 Reverb, Bus 2 Delay), stored directly
 * on te::AudioTrack::state, wired to REAL Tracktion Engine AuxSendPlugin ->
 * AuxReturnPlugin (+ ReverbPlugin / DelayPlugin) return buses, and exported
 * into lukedaw/1 project.json "sends".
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

    static bool isAuxBusTrack (const te::AudioTrack& track)
    {
        return static_cast<bool> (track.state.getProperty ("isAuxBus", false));
    }

    static int getAuxBusIndex (const te::AudioTrack& track)
    {
        return static_cast<int> (track.state.getProperty ("auxBusIndex", -1));
    }

    /** Returns only user musical tracks (excluding Bus 1/2 Aux Return tracks). */
    static juce::Array<te::AudioTrack*> getMusicalTracks (te::Edit& edit)
    {
        juce::Array<te::AudioTrack*> res;
        for (auto* t : te::getAudioTracks (edit))
            if (! isAuxBusTrack (*t))
                res.add (t);
        return res;
    }

    /** Returns Bus 1 / Bus 2 Aux Return tracks created for live console sends. */
    static juce::Array<te::AudioTrack*> getAuxBusTracks (te::Edit& edit)
    {
        juce::Array<te::AudioTrack*> res;
        for (auto* t : te::getAudioTracks (edit))
            if (isAuxBusTrack (*t))
                res.add (t);
        return res;
    }

    /** Ensures Bus 1 (Reverb) or Bus 2 (Delay) Aux Return track exists at end of Edit. */
    static te::AudioTrack* ensureAuxBusTrack (te::Edit& edit, int busIndex)
    {
        for (auto* t : te::getAudioTracks (edit))
            if (isAuxBusTrack (*t) && getAuxBusIndex (*t) == busIndex)
                return t;

        auto allTracks = te::getAudioTracks (edit);
        te::TrackInsertPoint tip (nullptr, allTracks.isEmpty() ? nullptr : allTracks.getLast());
        auto busTrack = edit.insertNewAudioTrack (tip, nullptr);
        if (busTrack == nullptr)
            return nullptr;

        busTrack->state.setProperty ("isAuxBus", true, nullptr);
        busTrack->state.setProperty ("auxBusIndex", busIndex, nullptr);
        busTrack->setName (busIndex == 0 ? "Bus 1 Reverb" : "Bus 2 Delay");

        // Insert AuxReturnPlugin at index 0 -> built-in Reverb/Delay at index 1 -> Volume/Pan
        if (auto ret = edit.getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {}))
        {
            if (auto* auxRet = dynamic_cast<te::AuxReturnPlugin*> (ret.get()))
                auxRet->busNumber = busIndex;
            busTrack->pluginList.insertPlugin (*ret, 0, nullptr);
        }

        if (busIndex == 0)
        {
            if (auto rev = edit.getPluginCache().createNewPlugin (te::ReverbPlugin::xmlTypeName, {}))
            {
                if (auto* rp = dynamic_cast<te::ReverbPlugin*> (rev.get()))
                {
                    rp->setWet (1.0f);
                    rp->setDry (0.0f);
                    rp->setRoomSize (0.72f);
                    rp->setDamp (0.35f);
                    rp->setWidth (0.90f);
                }
                busTrack->pluginList.insertPlugin (*rev, 1, nullptr);
            }
        }
        else
        {
            if (auto del = edit.getPluginCache().createNewPlugin (te::DelayPlugin::xmlTypeName, {}))
            {
                if (auto* dp = dynamic_cast<te::DelayPlugin*> (del.get()))
                {
                    dp->lengthMs = 375;
                    dp->feedbackValue = -8.0f;
                    dp->mixValue = 1.0f;
                }
                busTrack->pluginList.insertPlugin (*del, 1, nullptr);
            }
        }

        if (auto* vp = busTrack->getVolumePlugin())
            vp->setVolumeDb (-6.0f);

        return busTrack.get();
    }

    /** Synchronizes real post-fader te::AuxSendPlugin instances on a track. */
    static void syncTrackAuxSends (te::Edit& edit, te::AudioTrack& track, const TrackSendsState& s)
    {
        if (isAuxBusTrack (track))
            return;

        bool addedNewNode = false;
        for (int busIdx = 0; busIdx < 2; ++busIdx)
        {
            const auto& slot = s.slots[static_cast<size_t> (busIdx)];
            const bool active = slot.enabled && slot.gainDb > -59.5;

            te::AuxSendPlugin* existingSend = nullptr;
            for (auto* p : track.pluginList)
                if (auto* send = dynamic_cast<te::AuxSendPlugin*> (p))
                    if (send->getBusNumber() == busIdx)
                    {
                        existingSend = send;
                        break;
                    }

            if (active)
            {
                ensureAuxBusTrack (edit, busIdx);

                if (existingSend == nullptr)
                {
                    if (auto created = edit.getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {}))
                    {
                        if (auto* send = dynamic_cast<te::AuxSendPlugin*> (created.get()))
                        {
                            send->busNumber = busIdx;
                            const int volIdx = track.pluginList.indexOf (track.getVolumePlugin());
                            const int insertAt = (volIdx >= 0) ? (volIdx + 1) : track.pluginList.size();
                            track.pluginList.insertPlugin (*created, insertAt, nullptr);
                            existingSend = send;
                            addedNewNode = true;
                        }
                    }
                }

                if (existingSend != nullptr)
                {
                    existingSend->setMute (false);
                    existingSend->setGainDb (static_cast<float> (juce::jlimit (-60.0, 6.0, slot.gainDb)));
                }
            }
            else if (existingSend != nullptr)
            {
                existingSend->setMute (true);
                existingSend->setGainDb (-60.0f);
            }
        }

        if (addedNewNode)
            edit.restartPlayback();
    }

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

        syncTrackAuxSends (track.edit, track, s);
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
