#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
 * Cubase 14 / Pro Tools style Track Versions (Playlists):
 *  - Lets you record or audition alternate takes/arrangements (v1, v2, v3...) on the SAME track
 *    without cluttering your arrangement with muted duplicate tracks.
 *  - Snapshots each version's clips as clean ValueTree children inside track.state ("TRACK_VERSIONS")
 *    so all versions persist automatically when saving your session.
 */
namespace TabLogicTrackVersions
{
    inline const juce::Identifier kVersionsNode ("TRACK_VERSIONS");
    inline const juce::Identifier kVersionItem  ("VERSION");
    inline const juce::Identifier kActiveIdx    ("activeVersionIdx");

    inline bool isClipTree (const juce::ValueTree& v)
    {
        return v.hasType (te::IDs::MIDICLIP)
            || v.hasType (te::IDs::AUDIOCLIP)
            || v.hasType (te::IDs::STEPCLIP);
    }

    inline juce::ValueTree ensureVersionsContainer (te::AudioTrack& track)
    {
        auto root = track.state.getChildWithName (kVersionsNode);
        if (! root.isValid())
        {
            root = juce::ValueTree (kVersionsNode);
            root.setProperty (kActiveIdx, 0, nullptr);
            juce::ValueTree v0 (kVersionItem);
            v0.setProperty ("name", "v1", nullptr);
            root.addChild (v0, -1, nullptr);
            track.state.addChild (root, -1, nullptr);
        }
        return root;
    }

    inline int getVersionCount (const te::AudioTrack& track)
    {
        auto root = track.state.getChildWithName (kVersionsNode);
        return root.isValid() ? juce::jmax (1, root.getNumChildren()) : 1;
    }

    inline int getActiveVersionIndex (const te::AudioTrack& track)
    {
        auto root = track.state.getChildWithName (kVersionsNode);
        if (! root.isValid()) return 0;
        return juce::jlimit (0, juce::jmax (0, root.getNumChildren() - 1),
                             static_cast<int> (root.getProperty (kActiveIdx, 0)));
    }

    inline juce::String getVersionName (const te::AudioTrack& track, int idx)
    {
        auto root = track.state.getChildWithName (kVersionsNode);
        if (root.isValid() && idx >= 0 && idx < root.getNumChildren())
        {
            const auto nm = root.getChild (idx).getProperty ("name", "").toString();
            if (nm.isNotEmpty()) return nm;
        }
        return "v" + juce::String (idx + 1);
    }

    inline void snapshotLiveClipsIntoVersion (te::AudioTrack& track, int versionIdx)
    {
        auto root = ensureVersionsContainer (track);
        if (versionIdx < 0 || versionIdx >= root.getNumChildren()) return;
        auto slot = root.getChild (versionIdx);
        slot.removeAllChildren (nullptr);
        for (int i = 0; i < track.state.getNumChildren(); ++i)
        {
            const auto ch = track.state.getChild (i);
            if (isClipTree (ch))
                slot.addChild (ch.createCopy(), -1, nullptr);
        }
    }

    inline void restoreVersionClipsToTrack (te::AudioTrack& track, int versionIdx)
    {
        auto root = ensureVersionsContainer (track);
        if (versionIdx < 0 || versionIdx >= root.getNumChildren()) return;

        // Remove live clips cleanly
        juce::Array<te::Clip*> liveClips;
        for (auto* c : track.getClips())
            liveClips.add (c);
        for (auto* c : liveClips)
            c->removeFromParent();

        // Restore saved clip ValueTrees from the chosen version slot
        auto slot = root.getChild (versionIdx);
        for (int i = 0; i < slot.getNumChildren(); ++i)
            track.state.addChild (slot.getChild (i).createCopy(), -1, nullptr);

        root.setProperty (kActiveIdx, versionIdx, nullptr);
        track.edit.restartPlayback();
    }

    inline int createNewVersion (te::AudioTrack& track, bool duplicateCurrentClips, const juce::String& customName = {})
    {
        auto root = ensureVersionsContainer (track);
        const int curIdx = getActiveVersionIndex (track);
        snapshotLiveClipsIntoVersion (track, curIdx);

        const int newIdx = root.getNumChildren();
        juce::ValueTree newSlot (kVersionItem);
        newSlot.setProperty ("name", customName.isNotEmpty() ? customName : ("v" + juce::String (newIdx + 1)), nullptr);

        if (duplicateCurrentClips)
        {
            auto curSlot = root.getChild (curIdx);
            for (int i = 0; i < curSlot.getNumChildren(); ++i)
                newSlot.addChild (curSlot.getChild (i).createCopy(), -1, nullptr);
        }

        root.addChild (newSlot, -1, nullptr);
        restoreVersionClipsToTrack (track, newIdx);
        return newIdx;
    }

    inline bool switchToVersion (te::AudioTrack& track, int targetIdx)
    {
        auto root = ensureVersionsContainer (track);
        const int count = root.getNumChildren();
        if (targetIdx < 0 || targetIdx >= count) return false;
        const int curIdx = getActiveVersionIndex (track);
        if (targetIdx == curIdx) return true;

        snapshotLiveClipsIntoVersion (track, curIdx);
        restoreVersionClipsToTrack (track, targetIdx);
        return true;
    }

    inline bool deleteActiveVersion (te::AudioTrack& track)
    {
        auto root = ensureVersionsContainer (track);
        if (root.getNumChildren() <= 1) return false;
        const int curIdx = getActiveVersionIndex (track);
        root.removeChild (curIdx, nullptr);
        const int nextIdx = juce::jlimit (0, root.getNumChildren() - 1, curIdx - 1);
        restoreVersionClipsToTrack (track, nextIdx);
        return true;
    }
}
