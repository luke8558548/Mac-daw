#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TrackSends.h"
#include "AudioTakesAndFades.h"
#include "NewTrackDialog.h"
#include "ArrangementMarkers.h"

#include <algorithm>
#include <vector>

namespace te = tracktion;

/**
 * Prosody Studio Pro Recording & Mixing Workflows:
 *  1. Logic Pro Summing Stacks (Collapsible Track Folders routed to a Master Bus!)
 *  2. 1-Click Hardware Rig Templates (Focusrite Clarett 8PreX Home Studio & Behringer 8-Ch Church Live)
 *  3. Dedicated Audio Input Monitoring ('I' button) independent of Record Arm ('R')
 *  4. Rolling Auto-Save Backups (keeps last 10 timestamped snapshots + Restore Backup...)
 *  5. Click-Free Auto-Crossfade (8 ms smooth micro-fades on split/adjacent audio edits)
 */
namespace ProsodySummingStacks
{
    inline bool isStackBusTrack (const te::AudioTrack& t)
    {
        return static_cast<bool> (t.state.getProperty ("isSummingStack", false));
    }

    inline bool isStackExpanded (const te::AudioTrack& t)
    {
        return static_cast<bool> (t.state.getProperty ("stackExpanded", true));
    }

    inline void setStackExpanded (te::AudioTrack& t, bool expanded)
    {
        t.state.setProperty ("stackExpanded", expanded, nullptr);
    }

    inline int getMemberStackBusIndex (const te::AudioTrack& t)
    {
        return static_cast<int> (t.state.getProperty ("summingStackBus", -1));
    }

    inline te::AudioTrack* findStackBusTrack (te::Edit& edit, int busIdx)
    {
        if (busIdx < 0) return nullptr;
        for (auto* tr : te::getAudioTracks (edit))
            if (tr != nullptr && isStackBusTrack (*tr)
                && TrackSendsState::getAuxBusIndex (*tr) == busIdx)
                return tr;
        return nullptr;
    }

    inline std::vector<te::AudioTrack*> getStackMembers (te::Edit& edit, int busIdx)
    {
        std::vector<te::AudioTrack*> res;
        if (busIdx < 0) return res;
        for (auto* tr : TrackSendsState::getMusicalTracks (edit))
            if (tr != nullptr && getMemberStackBusIndex (*tr) == busIdx)
                res.push_back (tr);
        return res;
    }

    inline bool toggleStackExpanded (te::Edit& edit, int busIdx)
    {
        if (auto* bus = findStackBusTrack (edit, busIdx))
        {
            const bool next = ! isStackExpanded (*bus);
            setStackExpanded (*bus, next);
            return next;
        }
        return true;
    }

    inline bool isTrackHiddenByCollapsedStack (te::Edit& edit, const te::AudioTrack& t)
    {
        const int busIdx = getMemberStackBusIndex (t);
        if (busIdx < 0) return false;
        for (auto* tr : te::getAudioTracks (edit))
            if (tr != nullptr && isStackBusTrack (*tr)
                && TrackSendsState::getAuxBusIndex (*tr) == busIdx)
                return ! isStackExpanded (*tr);
        return false;
    }

    /**
     * Groups `members` into a Logic Pro Summing Stack:
     *  - Allocates a dedicated Aux Bus Submix track, names it `stackName`, and routes every
     *    member track's output straight into that Summing Stack Bus!
     */
    inline te::AudioTrack* createSummingStack (te::Edit& edit,
                                               const std::vector<te::AudioTrack*>& members,
                                               const juce::String& stackName = "Vocal Stack")
    {
        if (members.empty()) return nullptr;

        // Find the next unused Aux Bus index (starting at Bus 4 so Buses 1..4 stay free for Reverb/Delay sends!)
        int busIdx = 4;
        auto hasAuxBus = [&edit] (int bIdx)
        {
            for (auto* tr : TrackSendsState::getAuxBusTracks (edit))
                if (TrackSendsState::getAuxBusIndex (*tr) == bIdx)
                    return true;
            return false;
        };
        while (hasAuxBus (busIdx) && busIdx < TrackSendsState::kNumBuses - 1)
            ++busIdx;

        auto* stackBus = TrackSendsState::ensureAuxBusTrack (edit, busIdx);
        if (stackBus == nullptr) return nullptr;

        stackBus->state.setProperty ("isSummingStack", true, nullptr);
        stackBus->state.setProperty ("stackExpanded", true, nullptr);
        stackBus->setName (stackName);

        for (auto* m : members)
        {
            if (m == nullptr || m == stackBus || TrackSendsState::isAuxBusTrack (*m))
                continue;
            TrackSendsState::setTrackOutputBus (edit, *m, busIdx);
            m->state.setProperty ("summingStackBus", busIdx, nullptr);
            m->state.setProperty ("summingStackName", stackName, nullptr);
        }
        return stackBus;
    }
}

namespace ProsodyRigTemplates
{
    enum class TemplateId
    {
        HomeClarett8PreX = 1,
        ChurchBehringer8Ch = 2
    };

    inline int applyHardwareRigTemplate (te::Edit& edit, TemplateId id)
    {
        // Clear existing musical tracks cleanly before building the rig template
        auto existing = TrackSendsState::getMusicalTracks (edit);
        for (int i = existing.size(); --i >= 0;)
            edit.deleteTrack (existing[i]);

        int created = 0;
        if (id == TemplateId::HomeClarett8PreX)
        {
            struct Spec { const char* name; bool audio; int hwIn; };
            static const Spec kHome[] = {
                { "Lead Vocal (Clarett 1)", true,  0 },
                { "Guitar (Clarett 2)",     true,  1 },
                { "Keys (Software Inst)",   false, -1 },
                { "Bass DI (Clarett 3)",    true,  2 }
            };
            for (const auto& s : kHome)
            {
                NewTrackSpec ns;
                ns.kind = s.audio ? NewTrackSpec::Kind::Audio : NewTrackSpec::Kind::SoftwareInstrument;
                ns.count = 1;
                ns.namePrefix = s.name;
                const int added = TabLogicTrackFactory::createTracks (edit, ns);
                if (added >= 0)
                {
                    if (auto* tr = TrackSendsState::getMusicalTracks (edit).getLast())
                    {
                        tr->setName (s.name);
                        if (s.audio && s.hwIn >= 0)
                        {
                            tr->state.setProperty ("preferredAudioInputIndex", s.hwIn, nullptr);
                            TabLogicAudioRecording::assignAudioInputByIndex (edit, *tr, s.hwIn);
                        }
                        ++created;
                    }
                }
            }
        }
        else if (id == TemplateId::ChurchBehringer8Ch)
        {
            static const char* kChurch[8] = {
                "1. Kick (Ch 1)",
                "2. Snare (Ch 2)",
                "3. Overhead L (Ch 3)",
                "4. Overhead R (Ch 4)",
                "5. Bass (Ch 5)",
                "6. Keys L (Ch 6)",
                "7. Keys R (Ch 7)",
                "8. Lead Vocal (Ch 8)"
            };
            for (int i = 0; i < 8; ++i)
            {
                NewTrackSpec ns;
                ns.kind = NewTrackSpec::Kind::Audio;
                ns.count = 1;
                ns.namePrefix = kChurch[i];
                const int added = TabLogicTrackFactory::createTracks (edit, ns);
                if (added >= 0)
                {
                    if (auto* tr = TrackSendsState::getMusicalTracks (edit).getLast())
                    {
                        tr->setName (kChurch[i]);
                        tr->state.setProperty ("preferredAudioInputIndex", i, nullptr);
                        TabLogicAudioRecording::assignAudioInputByIndex (edit, *tr, i);
                        ++created;
                    }
                }
            }
        }
        return created;
    }
}

namespace ProsodyInputMonitor
{
    inline bool isEnabled (te::Edit& edit, const te::AudioTrack& track)
    {
        if (static_cast<bool> (track.state.getProperty ("inputMonitorOn", false)))
            return true;
        for (auto* inInst : edit.getAllInputDevices())
            if (inInst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice
                && inInst->getTargets().contains (track.itemID)
                && inInst->getInputDevice().getMonitorMode() == te::InputDevice::MonitorMode::on)
                return true;
        return false;
    }

    inline void setEnabled (te::Edit& edit, te::AudioTrack& track, bool on)
    {
        track.state.setProperty ("inputMonitorOn", on, nullptr);
        edit.getTransport().ensureContextAllocated();
        if (on && TabLogicAudioRecording::isAudioTrack (track))
            TabLogicAudioRecording::assignAudioInputToTrack (edit, track, track.state.getProperty ("preferredAudioInput", "").toString());

        for (auto* inInst : edit.getAllInputDevices())
        {
            if (inInst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice
                && inInst->getTargets().contains (track.itemID))
            {
                inInst->getInputDevice().setMonitorMode (on ? te::InputDevice::MonitorMode::on
                                                            : te::InputDevice::MonitorMode::automatic);
            }
        }
    }
}

namespace ProsodyAutoBackup
{
    inline juce::File getBackupDirForSong (const juce::String& songName, const juce::File& rootOverride = {})
    {
        auto root = rootOverride.isDirectory()
                        ? rootOverride
                        : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                              .getChildFile ("TabLogicDAW")
                              .getChildFile ("Backups");
        juce::String safe;
        for (auto ch : songName.trim())
            safe += (juce::CharacterFunctions::isLetterOrDigit (ch) || ch == '-' || ch == '_') ? ch : '_';
        if (safe.isEmpty()) safe = "Untitled";
        auto dir = root.getChildFile (safe);
        dir.createDirectory();
        return dir;
    }

    inline juce::File saveRollingBackup (te::Edit& edit,
                                         const juce::String& songName,
                                         int maxKeep = 10,
                                         const juce::File& rootOverride = {})
    {
        auto dir = getBackupDirForSong (songName, rootOverride);
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S");
        auto outFile = dir.getChildFile (stamp + "_" + juce::String (juce::Time::currentTimeMillis() % 1000) + ".tracktionedit");
        te::EditFileOperations (edit).saveAs (outFile);

        // Prune older snapshots beyond maxKeep
        juce::Array<juce::File> files;
        dir.findChildFiles (files, juce::File::findFiles, false, "*.tracktionedit");
        files.sort();
        while (files.size() > juce::jmax (1, maxKeep))
        {
            files.getFirst().deleteFile();
            files.remove (0);
        }
        return outFile;
    }

    inline juce::Array<juce::File> listBackups (const juce::String& songName, const juce::File& rootOverride = {})
    {
        auto dir = getBackupDirForSong (songName, rootOverride);
        juce::Array<juce::File> files;
        dir.findChildFiles (files, juce::File::findFiles, false, "*.tracktionedit");
        files.sort();
        // Reverse so newest is first
        for (int i = 0; i < files.size() / 2; ++i)
            files.swap (i, files.size() - 1 - i);
        return files;
    }
}

namespace ProsodyAutoCrossfade
{
    /**
     * Click-Free Auto-Crossfade on Audio Edits:
     * Ensures adjacent or split WaveAudioClips on `track` have at least `fadeSec` (default 8 ms)
     * smooth fade-in/fade-out at edit boundaries so splits & nudges never pop or click!
     */
    inline int applyMicroFadesOnTrack (te::AudioTrack& track, double fadeSec = 0.008)
    {
        int updated = 0;
        for (auto* c : track.getClips())
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
            {
                const double clipLen = wc->getPosition().getLength().inSeconds();
                const double safeFade = juce::jmin (fadeSec, clipLen * 0.25);
                if (safeFade <= 0.0005) continue;
                bool ch = false;
                if (wc->getFadeIn().inSeconds() < safeFade * 0.9)
                {
                    wc->setFadeIn (te::TimeDuration::fromSeconds (safeFade));
                    ch = true;
                }
                if (wc->getFadeOut().inSeconds() < safeFade * 0.9)
                {
                    wc->setFadeOut (te::TimeDuration::fromSeconds (safeFade));
                    ch = true;
                }
                if (ch) ++updated;
            }
        }
        return updated;
    }
}

/**
 * Logic Pro–Style Multi-Track Groups (Phase-Locked Drum / Stereo Acoustic Editing + Linked Mix!)
 * Groups 1..8 link Volume delta, Mute/Solo, and Phase-Locked Editing (Split, Move, Trim, Delete).
 */
namespace ProsodyTrackGroups
{
    static constexpr int kMaxGroups = 8;

    struct GroupSettings
    {
        bool linkVolume   = true;
        bool linkMuteSolo = true;
        bool linkEditing  = true; // Phase-locked Split / Move / Trim across sibling tracks!
    };

    inline juce::String defaultGroupName (int groupIdx)
    {
        static const char* kNames[kMaxGroups] = {
            "Group 1 (Drums)", "Group 2 (Guitars)", "Group 3 (Vocals)", "Group 4 (Keys)",
            "Group 5 (Bass)",  "Group 6 (Acoustic)", "Group 7 (Strings)", "Group 8 (Custom)"
        };
        if (groupIdx < 1 || groupIdx > kMaxGroups) return "None";
        return kNames[groupIdx - 1];
    }

    inline juce::String shortBadge (int groupIdx)
    {
        return (groupIdx >= 1 && groupIdx <= kMaxGroups) ? ("Grp " + juce::String (groupIdx)) : "Group";
    }

    inline int getTrackGroup (const te::AudioTrack& t)
    {
        return juce::jlimit (0, kMaxGroups, static_cast<int> (t.state.getProperty ("editGroupIdx", 0)));
    }

    inline void setTrackGroup (te::AudioTrack& t, int groupIdx)
    {
        t.state.setProperty ("editGroupIdx", juce::jlimit (0, kMaxGroups, groupIdx), nullptr);
    }

    inline GroupSettings getGroupSettings (te::Edit& edit, int groupIdx)
    {
        GroupSettings gs;
        if (groupIdx < 1 || groupIdx > kMaxGroups) return gs;
        auto root = edit.state.getChildWithName ("PROSODY_GROUPS");
        if (! root.isValid()) return gs;
        auto ch = root.getChildWithProperty ("idx", groupIdx);
        if (! ch.isValid()) return gs;
        gs.linkVolume   = static_cast<bool> (ch.getProperty ("linkVol", true));
        gs.linkMuteSolo = static_cast<bool> (ch.getProperty ("linkMS", true));
        gs.linkEditing  = static_cast<bool> (ch.getProperty ("linkEdit", true));
        return gs;
    }

    inline void setGroupSettings (te::Edit& edit, int groupIdx, const GroupSettings& gs)
    {
        if (groupIdx < 1 || groupIdx > kMaxGroups) return;
        auto root = edit.state.getOrCreateChildWithName ("PROSODY_GROUPS", nullptr);
        auto ch = root.getChildWithProperty ("idx", groupIdx);
        if (! ch.isValid())
        {
            ch = juce::ValueTree ("GROUP");
            ch.setProperty ("idx", groupIdx, nullptr);
            root.appendChild (ch, nullptr);
        }
        ch.setProperty ("linkVol", gs.linkVolume, nullptr);
        ch.setProperty ("linkMS", gs.linkMuteSolo, nullptr);
        ch.setProperty ("linkEdit", gs.linkEditing, nullptr);
    }

    inline std::vector<te::AudioTrack*> getGroupSiblings (te::Edit& edit, const te::AudioTrack& source)
    {
        std::vector<te::AudioTrack*> res;
        const int g = getTrackGroup (source);
        if (g <= 0) return res;
        for (auto* t : TrackSendsState::getMusicalTracks (edit))
            if (t != nullptr && t != &source && getTrackGroup (*t) == g)
                res.push_back (t);
        return res;
    }

    inline void propagateMute (te::Edit& edit, te::AudioTrack& source, bool muted)
    {
        const int g = getTrackGroup (source);
        if (g <= 0 || ! getGroupSettings (edit, g).linkMuteSolo) return;
        for (auto* sib : getGroupSiblings (edit, source))
            sib->setMute (muted);
    }

    inline void propagateSolo (te::Edit& edit, te::AudioTrack& source, bool soloed)
    {
        const int g = getTrackGroup (source);
        if (g <= 0 || ! getGroupSettings (edit, g).linkMuteSolo) return;
        for (auto* sib : getGroupSiblings (edit, source))
            sib->setSolo (soloed);
    }

    inline void propagateVolumeDelta (te::Edit& edit, te::AudioTrack& source, float deltaDb)
    {
        const int g = getTrackGroup (source);
        if (g <= 0 || std::abs (deltaDb) < 0.001f || ! getGroupSettings (edit, g).linkVolume) return;
        for (auto* sib : getGroupSiblings (edit, source))
            if (auto* vp = sib->getVolumePlugin())
                vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, vp->getVolumeDb() + deltaDb));
    }

    inline int propagateSplitAtTime (te::Edit& edit, te::AudioTrack& source, te::TimePosition splitPos)
    {
        const int g = getTrackGroup (source);
        if (g <= 0 || ! getGroupSettings (edit, g).linkEditing) return 0;
        int splits = 0;
        for (auto* sib : getGroupSiblings (edit, source))
        {
            juce::Array<te::Clip*> clipsCopy;
            for (auto* c : sib->getClips()) clipsCopy.add (c);
            for (auto* c : clipsCopy)
            {
                if (c != nullptr && c->getPosition().getStart() < splitPos && c->getPosition().getEnd() > splitPos)
                {
                    sib->splitClip (*c, splitPos);
                    ++splits;
                }
            }
        }
        return splits;
    }

    inline int propagateMoveDelta (te::Edit& edit, te::AudioTrack& source, double origStartSec, double deltaSec)
    {
        const int g = getTrackGroup (source);
        if (g <= 0 || std::abs (deltaSec) < 0.0005 || ! getGroupSettings (edit, g).linkEditing) return 0;
        int moved = 0;
        for (auto* sib : getGroupSiblings (edit, source))
        {
            for (auto* c : sib->getClips())
            {
                if (c == nullptr) continue;
                if (std::abs (c->getPosition().getStart().inSeconds() - origStartSec) <= 0.15)
                {
                    const double nextStart = juce::jmax (0.0, c->getPosition().getStart().inSeconds() + deltaSec);
                    c->setStart (te::TimePosition::fromSeconds (nextStart), false, true);
                    ++moved;
                }
            }
        }
        return moved;
    }

    inline int propagateResizeEnd (te::Edit& edit, te::AudioTrack& source, double origEndSec, double newEndSec)
    {
        const int g = getTrackGroup (source);
        if (g <= 0 || ! getGroupSettings (edit, g).linkEditing) return 0;
        int resized = 0;
        for (auto* sib : getGroupSiblings (edit, source))
        {
            for (auto* c : sib->getClips())
            {
                if (c == nullptr) continue;
                const double s = c->getPosition().getStart().inSeconds();
                const double e = c->getPosition().getEnd().inSeconds();
                if (std::abs (e - origEndSec) <= 0.15 && newEndSec > s + 0.05)
                {
                    c->setLength (te::TimeDuration::fromSeconds (newEndSec - s), true);
                    ++resized;
                }
            }
        }
        return resized;
    }
}

/**
 * Crash-Safe Auto-Save Recovery Marker & Undo History Manager.
 */
namespace ProsodyCrashRecovery
{
    inline juce::File getSentinelFile (const juce::File& rootOverride = {})
    {
        auto root = rootOverride.isDirectory()
                        ? rootOverride
                        : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                              .getChildFile ("TabLogicDAW");
        root.createDirectory();
        return root.getChildFile (".studio_session_active");
    }

    inline void markSessionActive (const juce::String& songName, const juce::File& rootOverride = {})
    {
        auto f = getSentinelFile (rootOverride);
        f.replaceWithText (songName + "\n" + juce::String (juce::Time::currentTimeMillis()));
    }

    inline void markSessionClean (const juce::File& rootOverride = {})
    {
        getSentinelFile (rootOverride).deleteFile();
    }

    inline bool hasUncleanShutdown (juce::String& outSongName, const juce::File& rootOverride = {})
    {
        auto f = getSentinelFile (rootOverride);
        if (! f.existsAsFile()) return false;
        const auto lines = juce::StringArray::fromLines (f.loadFileAsString());
        outSongName = lines.size() > 0 ? lines[0].trim() : "Untitled";
        return outSongName.isNotEmpty();
    }

    inline void showUndoHistoryDialog (te::Edit& edit, std::function<void()> onRefresh)
    {
        auto& um = edit.getUndoManager();
        juce::String msg;
        msg << "Undo History for Current Session\n\n";
        msg << "Next Undo: " << (um.canUndo() ? um.getUndoDescription().trim() : "(Nothing to undo)") << "\n";
        msg << "Next Redo: " << (um.canRedo() ? um.getRedoDescription().trim() : "(Nothing to redo)") << "\n\n";
        msg << "Choose an action below:";

        juce::PopupMenu m;
        m.addSectionHeader ("UNDO / REDO HISTORY");
        m.addItem (1, "Undo: " + (um.canUndo() ? (um.getUndoDescription().isNotEmpty() ? um.getUndoDescription() : "Last Action") : "(None)"), um.canUndo());
        m.addItem (2, "Redo: " + (um.canRedo() ? (um.getRedoDescription().isNotEmpty() ? um.getRedoDescription() : "Last Action") : "(None)"), um.canRedo());
        m.addSeparator();
        m.addItem (3, "Step Back 5 Actions", um.canUndo());
        m.addItem (4, "Clear Undo History", um.canUndo() || um.canRedo());

        m.showMenuAsync (juce::PopupMenu::Options(), [&um, onRefresh] (int id)
        {
            if (id == 1)      um.undo();
            else if (id == 2) um.redo();
            else if (id == 3) { for (int i = 0; i < 5 && um.canUndo(); ++i) um.undo(); }
            else if (id == 4) um.clearUndoHistory();
            if (id > 0 && onRefresh) onRefresh();
        });
    }
}

/**
 * True Multi-Track Stem Exporter ("Export All Tracks as Audio Files..." - Logic Pro / Pro Tools style!).
 * Renders every musical track to its own clean 24-bit / 48 kHz WAV file in `destFolder`.
 */
namespace ProsodyStemExporter
{
    inline juce::String safeStemFileName (int trackIndex, const juce::String& name)
    {
        juce::String clean;
        for (auto ch : name.trim())
        {
            const juce::juce_wchar safeCh = (juce::CharacterFunctions::isLetterOrDigit (ch) || ch == '-' || ch == '_')
                                                ? ch
                                                : static_cast<juce::juce_wchar> ('_');
            clean += juce::String::charToString (safeCh);
        }
        if (clean.isEmpty()) clean = "Track_" + juce::String (trackIndex + 1);
        return juce::String (trackIndex + 1).paddedLeft ('0', 2) + "_" + clean + ".wav";
    }

    inline int exportAllTracksAsWav (te::Edit& edit,
                                     te::Engine& engine,
                                     const juce::File& destFolder,
                                     bool includeTrackFx = true,
                                     bool normalise = false,
                                     juce::String* outSummary = nullptr)
    {
        destFolder.createDirectory();
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty())
        {
            if (outSummary != nullptr) *outSummary = "No tracks to export.";
            return 0;
        }

        const auto baseLen = edit.getLength();
        const double endSec = (baseLen > te::TimeDuration::fromSeconds (0.5) ? baseLen.inSeconds() : 8.0) + 1.5;

        const te::Edit::ScopedRenderStatus srs (edit, true);
        te::TransportControl::stopAllTransports (engine, false, true);

        int exported = 0;
        for (int i = 0; i < tracks.size(); ++i)
        {
            auto* tr = tracks[i];
            if (tr == nullptr || tr->getClips().isEmpty())
                continue;

            auto outFile = destFolder.getChildFile (safeStemFileName (i, tr->getName()));
            outFile.deleteFile();

            const int outBusIdx = static_cast<int> (tr->state.getProperty ("outputBusIndex", -1));
            te::AudioTrack* busTr = nullptr;
            if (outBusIdx >= 0)
            {
                for (auto* at : te::getAudioTracks (edit))
                    if (at != nullptr && TrackSendsState::getAuxBusIndex (*at) == outBusIdx)
                    {
                        busTr = at;
                        break;
                    }
            }
            bool tempReroutedDry = false;
            if (busTr != nullptr && ! includeTrackFx)
            {
                tr->getOutput().setOutputToDefaultDevice (false);
                tempReroutedDry = true;
            }

            te::Renderer::Parameters params (edit);
            params.destFile = outFile;
            params.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
            params.bitDepth = 24;
            params.sampleRateForAudio = 48000.0;
            params.blockSizeForAudio = 512;
            params.time = { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (endSec) };
            params.usePlugins = includeTrackFx;
            params.useMasterPlugins = false;
            params.shouldNormalise = normalise;
            params.checkNodesForAudio = false;
            params.tracksToDo.setBit (tr->getIndexInEditTrackList());
            if (busTr != nullptr && includeTrackFx)
                params.tracksToDo.setBit (busTr->getIndexInEditTrackList());

            te::Renderer::RenderTask task ("Export Stem: " + tr->getName(), params, nullptr, nullptr);
            while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}

            if (tempReroutedDry && busTr != nullptr)
                tr->getOutput().setOutputToTrack (busTr);

            if (task.errorMessage.isEmpty() && outFile.existsAsFile() && outFile.getSize() > 128)
                ++exported;
        }

        if (outSummary != nullptr)
        {
            *outSummary = exported > 0
                ? ("Exported " + juce::String (exported) + " 24-bit WAV stem(s) ("
                   + juce::String (includeTrackFx ? "Wet w/ FX" : "Dry") + ") -> " + destFolder.getFullPathName())
                : "No tracks with audio/MIDI clips found to export.";
        }
        return exported;
    }
}

/**
 * C1: Collect All & Save (Bulletproof Home Clarett 8PreX <-> Church Behringer 8-Ch Portability)
 * Copies all external audio clip media into `<packageDir>/Audio Files/` and repoints every clip cleanly.
 */
namespace ProsodySessionConsolidator
{
    struct ConsolidateResult
    {
        int copiedFiles = 0;
        int alreadyInside = 0;
        juce::int64 totalBytes = 0;
    };

    inline ConsolidateResult collectAllAudioIntoPackage (te::Edit& edit,
                                                         const juce::File& packageDir,
                                                         juce::String* outSummary = nullptr)
    {
        ConsolidateResult res;
        auto audioDir = packageDir.getChildFile ("Audio Files");
        audioDir.createDirectory();

        auto consolidateFile = [&] (const juce::File& src) -> juce::File
        {
            if (! src.existsAsFile()) return {};
            if (src.isAChildOf (audioDir) || src.isAChildOf (packageDir))
            {
                ++res.alreadyInside;
                return src;
            }
            auto dst = audioDir.getChildFile (src.getFileName());
            if (dst.existsAsFile() && dst.getSize() != src.getSize())
                dst = audioDir.getNonexistentChildFile (src.getFileNameWithoutExtension(), src.getFileExtension(), false);

            if (! dst.existsAsFile())
            {
                if (! src.copyFileTo (dst))
                    return {};
                ++res.copiedFiles;
                res.totalBytes += dst.getSize();
            }
            else
            {
                ++res.alreadyInside;
            }
            return dst;
        };

        for (auto* tr : te::getAudioTracks (edit))
        {
            if (tr == nullptr) continue;
            for (auto* c : tr->getClips())
            {
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    const auto cur = wc->getCurrentSourceFile();
                    const auto dst = consolidateFile (cur);
                    if (dst.existsAsFile() && dst != cur)
                        wc->getSourceFileReference().setToFile (dst, te::SourceFileReference::PathStyle::chooseBest, false);
                }
            }
        }

        if (outSummary != nullptr)
        {
            const double mb = static_cast<double> (res.totalBytes) / (1024.0 * 1024.0);
            *outSummary = "Collect All & Save: copied " + juce::String (res.copiedFiles)
                          + " audio file(s) (" + juce::String (mb, 1) + " MB), "
                          + juce::String (res.alreadyInside) + " already local -> " + audioDir.getFileName();
        }
        return res;
    }
}

/**
 * C2: 1-Click Sidechain Routing Helper (native Tracktion Plugin::setSidechainSourceID!).
 */
namespace ProsodySidechainRouter
{
    inline void setPluginSidechainTrack (te::Plugin& plugin, te::AudioTrack* sourceTrack)
    {
        if (sourceTrack != nullptr)
        {
            plugin.setSidechainSourceID (sourceTrack->itemID);
            plugin.state.setProperty ("prosodySidechainName", sourceTrack->getName(), nullptr);
        }
        else
        {
            plugin.setSidechainSourceID ({});
            plugin.state.removeProperty ("prosodySidechainName", nullptr);
        }
        plugin.edit.restartPlayback();
    }

    inline juce::String getPluginSidechainName (te::Edit& edit, const te::Plugin& plugin)
    {
        const auto id = plugin.getSidechainSourceID();
        if (! id.isValid()) return {};
        if (auto* tr = te::findTrackForID (edit, id))
            return tr->getName();
        return plugin.state.getProperty ("prosodySidechainName", "").toString();
    }
}

/**
 * D2: Smart Strip Silence (Multi-Region Bleed Trimmer for Live Church / Home Studio Multitracks!)
 * Scans audio RMS in 15ms frames, keeps only active phrases above `thresholdDb` with pre/post pad,
 * and applies click-free micro-fades to every resulting region non-destructively.
 */
namespace ProsodyStripSilence
{
    inline int stripSilenceIntoRegions (te::AudioTrack& track,
                                        te::WaveAudioClip& clip,
                                        float thresholdDb = -40.0f,
                                        double minSilenceSec = 0.35,
                                        double prePadSec = 0.04,
                                        double postPadSec = 0.16,
                                        juce::String* outMsg = nullptr)
    {
        const auto srcFile = clip.getCurrentSourceFile();
        if (! srcFile.existsAsFile())
        {
            if (outMsg != nullptr) *outMsg = "Strip Silence: source audio file not found.";
            return 0;
        }

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (srcFile));
        if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
            return 0;

        const double sr = reader->sampleRate;
        const auto pos = clip.getPosition();
        const double clipStartSec = pos.getStart().inSeconds();
        const double clipLenSec   = pos.getLength().inSeconds();
        const double clipOffSec   = pos.getOffset().inSeconds();
        const juce::int64 startSample = juce::jlimit<juce::int64> (0, reader->lengthInSamples, static_cast<juce::int64> (clipOffSec * sr));
        const int numSamples = static_cast<int> (juce::jmin<juce::int64> (reader->lengthInSamples - startSample,
                                                                           static_cast<juce::int64> (clipLenSec * sr)));
        if (numSamples < static_cast<int> (sr * 0.1)) return 0;

        juce::AudioBuffer<float> buf (juce::jmin (2, static_cast<int> (reader->numChannels)), numSamples);
        reader->read (&buf, 0, numSamples, startSample, true, buf.getNumChannels() > 1);

        const int hop = juce::jmax (64, static_cast<int> (sr * 0.015)); // 15 ms RMS window
        const int numFrames = (numSamples + hop - 1) / hop;
        const float threshLin = juce::Decibels::decibelsToGain (thresholdDb);
        std::vector<bool> active (static_cast<size_t> (numFrames), false);

        for (int f = 0; f < numFrames; ++f)
        {
            const int s0 = f * hop;
            const int cnt = juce::jmin (hop, numSamples - s0);
            float peak = 0.0f;
            for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                peak = juce::jmax (peak, buf.getRMSLevel (ch, s0, cnt));
            active[static_cast<size_t> (f)] = (peak >= threshLin);
        }

        // Extract active spans and merge gaps shorter than minSilenceSec
        struct Span { double s; double e; };
        std::vector<Span> spans;
        const double frameSec = static_cast<double> (hop) / sr;
        int f = 0;
        while (f < numFrames)
        {
            if (! active[static_cast<size_t> (f)]) { ++f; continue; }
            const int fStart = f;
            while (f < numFrames && active[static_cast<size_t> (f)]) ++f;
            const double s = juce::jmax (0.0, fStart * frameSec - prePadSec);
            const double e = juce::jmin (clipLenSec, f * frameSec + postPadSec);
            if (! spans.empty() && s - spans.back().e < minSilenceSec)
                spans.back().e = juce::jmax (spans.back().e, e);
            else if (e - s >= 0.06)
                spans.push_back ({ s, e });
        }

        if (spans.empty())
        {
            if (outMsg != nullptr) *outMsg = "Strip Silence: audio stayed below " + juce::String (thresholdDb, 0) + " dB; kept clip intact.";
            return 0;
        }

        const juce::String baseName = clip.getName();
        const float savedGain = clip.getGainDB();
        const bool savedRev   = clip.getIsReversed();
        const auto savedCol   = clip.getColour();

        int created = 0;
        for (int si = 0; si < static_cast<int> (spans.size()); ++si)
        {
            const auto& sp = spans[static_cast<size_t> (si)];
            te::ClipPosition cp;
            cp.time = { te::TimePosition::fromSeconds (clipStartSec + sp.s),
                        te::TimePosition::fromSeconds (clipStartSec + sp.e) };
            cp.offset = te::TimeDuration::fromSeconds (clipOffSec + sp.s);
            const juce::String segName = spans.size() > 1
                ? (baseName + " #" + juce::String (si + 1))
                : baseName;
            if (auto nc = te::insertWaveClip (track, segName, srcFile, cp, te::DeleteExistingClips::no))
            {
                nc->setGainDB (savedGain);
                nc->setIsReversed (savedRev);
                nc->setColour (savedCol);
                const double len = sp.e - sp.s;
                nc->setFadeIn  (te::TimeDuration::fromSeconds (juce::jmin (0.012, len * 0.2)));
                nc->setFadeOut (te::TimeDuration::fromSeconds (juce::jmin (0.025, len * 0.25)));
                ++created;
            }
        }

        if (created > 0)
            clip.removeFromParent();

        if (outMsg != nullptr)
            *outMsg = "Strip Silence (" + juce::String (thresholdDb, 0) + " dB): kept "
                      + juce::String (created) + " clean region(s) with micro-fades on '" + track.getName() + "'";
        return created;
    }
}

/**
 * D2: 1-Click Audio Timing Align (Phase/Transient Lock to Reference Track!)
 * Computes 1ms RMS-envelope cross-correlation within +/-maxShiftSec and nudges `targetClip` into lock.
 */
namespace ProsodyAudioAlign
{
    inline bool alignClipToReferenceTrack (te::WaveAudioClip& targetClip,
                                           te::AudioTrack& refTrack,
                                           double maxShiftSec = 0.12,
                                           double* outDeltaMs = nullptr,
                                           juce::String* outMsg = nullptr)
    {
        te::WaveAudioClip* refClip = nullptr;
        const auto tRange = targetClip.getPosition().time;
        for (auto* c : refTrack.getClips())
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
            {
                if (wc->getPosition().time.intersects (tRange)) { refClip = wc; break; }
                if (refClip == nullptr) refClip = wc;
            }
        }
        if (refClip == nullptr)
        {
            if (outMsg != nullptr) *outMsg = "No audio clip on reference track '" + refTrack.getName() + "'.";
            return false;
        }

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        auto buildEnv1ms = [&fm] (te::WaveAudioClip& wc, double winStartSec, double winLenSec) -> std::vector<float>
        {
            const int bins = juce::jlimit (64, 15000, static_cast<int> (winLenSec * 1000.0));
            std::vector<float> env (static_cast<size_t> (bins), 0.0f);
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (wc.getCurrentSourceFile()));
            if (r == nullptr || r->sampleRate <= 0.0) return env;

            const double sr = r->sampleRate;
            const double clipStart = wc.getPosition().getStart().inSeconds();
            const double clipOff   = wc.getPosition().getOffset().inSeconds();
            const double localStart = (winStartSec - clipStart) + clipOff;
            const juce::int64 readStart = juce::jlimit<juce::int64> (0, r->lengthInSamples, static_cast<juce::int64> (juce::jmax (0.0, localStart) * sr));
            const int readCount = static_cast<int> (juce::jmin<juce::int64> (r->lengthInSamples - readStart,
                                                                              static_cast<juce::int64> (winLenSec * sr)));
            if (readCount <= 0) return env;

            juce::AudioBuffer<float> tmp (1, readCount);
            r->read (&tmp, 0, readCount, readStart, true, false);
            const float* ptr = tmp.getReadPointer (0);
            const double samplesPerMs = sr * 0.001;
            const int offsetBins = static_cast<int> (juce::jmax (0.0, clipStart - winStartSec) * 1000.0);

            for (int b = 0; b < bins; ++b)
            {
                const int srcBin = b - offsetBins;
                if (srcBin < 0) continue;
                const int s0 = static_cast<int> (srcBin * samplesPerMs);
                const int s1 = juce::jmin (readCount, static_cast<int> ((srcBin + 1) * samplesPerMs));
                if (s0 >= readCount || s1 <= s0) continue;
                float sumSq = 0.0f;
                for (int k = s0; k < s1; ++k) sumSq += ptr[k] * ptr[k];
                env[static_cast<size_t> (b)] = std::sqrt (sumSq / static_cast<float> (s1 - s0));
            }
            return env;
        };

        const double winStart = juce::jmin (tRange.getStart().inSeconds(), refClip->getPosition().getStart().inSeconds());
        const double winLen   = juce::jlimit (0.5, 12.0, juce::jmax (tRange.getLength().inSeconds(), 1.0));
        const auto envT = buildEnv1ms (targetClip, winStart, winLen);
        const auto envR = buildEnv1ms (*refClip,   winStart, winLen);
        const int N = static_cast<int> (juce::jmin (envT.size(), envR.size()));
        const int maxLag = juce::jmin (N / 3, static_cast<int> (maxShiftSec * 1000.0));
        if (maxLag < 2) return false;

        int bestLag = 0;
        double bestScore = -1.0;
        for (int lag = -maxLag; lag <= maxLag; ++lag)
        {
            double dot = 0.0;
            for (int i = maxLag; i < N - maxLag; ++i)
                dot += static_cast<double> (envT[static_cast<size_t> (i)]) * static_cast<double> (envR[static_cast<size_t> (i + lag)]);
            if (dot > bestScore)
            {
                bestScore = dot;
                bestLag = lag;
            }
        }

        const double shiftSec = static_cast<double> (bestLag) * 0.001;
        const double newStart = juce::jmax (0.0, tRange.getStart().inSeconds() + shiftSec);
        targetClip.setStart (te::TimePosition::fromSeconds (newStart), false, true);

        if (outDeltaMs != nullptr) *outDeltaMs = static_cast<double> (bestLag);
        if (outMsg != nullptr)
            *outMsg = "Aligned '" + targetClip.getName() + "' to '" + refTrack.getName() + "' ("
                      + (bestLag >= 0 ? "+" : "") + juce::String (bestLag) + " ms)";
        return true;
    }
}

/**
 * D2: Clean Botanical Analog Keyboard Shortcuts Cheat Sheet Overlay (Cmd+Shift+?)
 */
namespace ProsodyShortcutsOverlay
{
    inline void showShortcutsDialog (juce::Component* /*parent*/)
    {
        struct ShortcutsPanel : public juce::Component
        {
            ShortcutsPanel() { setSize (660, 516); }
            void paint (juce::Graphics& g) override
            {
                g.fillAll (TabLogicTheme::kForestBg);
                auto r = getLocalBounds().reduced (18, 14);
                g.setColour (TabLogicTheme::kLcdText);
                g.setFont (TabLogicTheme::uiFont (16.0f, true));
                g.drawText ("PROSODY STUDIO & STAGE - KEYBOARD SHORTCUTS", r.removeFromTop (28), juce::Justification::centredLeft);
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.5f));
                g.fillRect (r.removeFromTop (2));
                r.removeFromTop (10);

                struct Row { const char* key; const char* desc; };
                static const Row leftCol[] = {
                    { "Space",          "Play / Stop Transport" },
                    { "Return",         "Return Playhead to Bar 1" },
                    { "R",              "Record Enable / Start Recording" },
                    { "Shift + R",      "Capture Recent MIDI (Always Listening)" },
                    { "C",              "Toggle Cycle / Loop Range" },
                    { "K / Shift + K",  "Toggle Click / Toggle Count-In (1234)" },
                    { "I / E / B / X",  "Inspector / Editor / Smart / Mixer" },
                    { "Cmd + 2",        "Open Detached Dual-Screen Mixer Window" },
                    { "A / G / M",      "Automation / Tempo Track / Add Marker" },
                    { "Cmd + F",        "Toggle Flex Rhythm on Audio Tracks" },
                    { "Cmd + Opt + P",  "Toggle Auto-Punch Recording Range" }
                };
                static const Row rightCol[] = {
                    { "Cmd + Shift + P","Open Quick Command Palette" },
                    { "Cmd + /",        "Open AI Studio Voice & Text Copilot" },
                    { "Cmd + T / J",    "Split Clip at Playhead / Glue MIDI Clips" },
                    { "Ctrl + B / X",   "Bounce in Place / Equal-Power Crossfade" },
                    { "Q",              "Quantize Selected MIDI Notes" },
                    { "Cmd + K",        "Musical Typing Keyboard Window" },
                    { "Cmd + S / B",    "Save & Sync (.lukedaw) / Bounce WAV" },
                    { "Cmd + Z / Sh+Z", "Undo / Redo (Edit -> Undo History)" },
                    { "Stage: Up/Down", "Step Through Setlist Songs & Patches" },
                    { "Stage: Cmd + L", "Toggle Live Stage Lock (Safe Mode)" },
                    { "Cmd + .",        "MIDI Panic (All Notes Off)" }
                };

                auto left = r.removeFromLeft (r.getWidth() / 2 - 8);
                r.removeFromLeft (16);
                auto drawCol = [&g] (juce::Rectangle<int> col, const Row* rows, int count)
                {
                    for (int i = 0; i < count; ++i)
                    {
                        auto row = col.removeFromTop (36);
                        g.setColour (TabLogicTheme::kPanelDark);
                        g.fillRoundedRectangle (row.reduced (0, 3).toFloat(), 5.0f);
                        auto badge = row.removeFromLeft (106).reduced (4, 6);
                        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.20f));
                        g.fillRoundedRectangle (badge.toFloat(), 4.0f);
                        g.setColour (TabLogicTheme::kLcdText);
                        g.setFont (TabLogicTheme::lcdFont (9.2f));
                        g.drawText (rows[i].key, badge, juce::Justification::centred, true);
                        g.setColour (TabLogicTheme::kCreamText);
                        g.setFont (TabLogicTheme::uiFont (10.5f, false));
                        g.drawText (rows[i].desc, row.reduced (6, 0), juce::Justification::centredLeft, true);
                    }
                };
                drawCol (left, leftCol, 11);
                drawCol (r, rightCol, 11);
            }
        };

        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Prosody Keyboard Shortcuts";
        opts.dialogBackgroundColour = TabLogicTheme::kForestBg;
        opts.content.setOwned (new ShortcutsPanel());
        opts.useNativeTitleBar = true;
        opts.resizable = false;
        opts.launchAsync();
    }
}

/**
 * F1: Logic Pro Bounce Track / Region in Place (Ctrl+B)
 * Renders a MIDI synth or Audio clip/track (with FX + tail) directly onto a new audio track below
 * and automatically mutes the source track/clip so the original MIDI/raw audio stays safe.
 */
namespace ProsodyBounceInPlace
{
    inline juce::File getBounceDirectory (te::Edit& edit)
    {
        juce::File dir;
        if (edit.editFileRetriever != nullptr)
        {
            const auto editFile = edit.editFileRetriever();
            if (editFile != juce::File())
                dir = editFile.getParentDirectory().getChildFile ("Audio Files");
        }
        if (dir == juce::File())
        {
            dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                      .getChildFile ("ProsodyStudio")
                      .getChildFile ("BouncedInPlace");
        }
        dir.createDirectory();
        return dir;
    }

    inline te::AudioTrack* bounceTrackOrClipInPlace (te::Edit& edit,
                                                     te::Engine& engine,
                                                     te::AudioTrack& srcTrack,
                                                     te::Clip* singleClip = nullptr,
                                                     bool includeTrackFx = true,
                                                     double tailSeconds = 1.5,
                                                     bool muteSource = true,
                                                     juce::String* outMsg = nullptr)
    {
        double startSec = 1e9;
        double endSec   = 0.0;

        if (singleClip != nullptr)
        {
            startSec = juce::jmax (0.0, singleClip->getPosition().getStart().inSeconds());
            endSec   = singleClip->getPosition().getEnd().inSeconds();
        }
        else
        {
            for (auto* c : srcTrack.getClips())
            {
                if (c == nullptr || c->isMuted()) continue;
                startSec = juce::jmin (startSec, juce::jmax (0.0, c->getPosition().getStart().inSeconds()));
                endSec   = juce::jmax (endSec, c->getPosition().getEnd().inSeconds());
            }
        }

        if (endSec <= startSec + 0.02)
        {
            if (outMsg != nullptr) *outMsg = "Bounce in Place: no active clips found on '" + srcTrack.getName() + "'.";
            return nullptr;
        }

        const double renderEndSec = endSec + juce::jlimit (0.0, 6.0, tailSeconds);
        const auto outDir = getBounceDirectory (edit);

        juce::String safeName;
        for (auto ch : srcTrack.getName())
            safeName += juce::String::charToString ((juce::CharacterFunctions::isLetterOrDigit (ch) || ch == '-' || ch == '_') ? ch : '_');
        if (safeName.isEmpty()) safeName = "Track";
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S");
        auto outFile = outDir.getNonexistentChildFile ("BIP_" + safeName + "_" + stamp, ".wav", false);

        // Temporarily mute sibling clips if bouncing a single region
        struct SavedClipMute { te::Clip* clip; bool wasMuted; };
        std::vector<SavedClipMute> savedMutes;
        if (singleClip != nullptr)
        {
            for (auto* c : srcTrack.getClips())
            {
                if (c != nullptr && c != singleClip)
                {
                    savedMutes.push_back ({ c, c->isMuted() });
                    c->setMuted (true);
                }
            }
        }

        const bool srcWasMuted = srcTrack.isMuted (false);
        if (srcWasMuted) srcTrack.setMute (false);

        const int outBusIdx = static_cast<int> (srcTrack.state.getProperty ("outputBusIndex", -1));
        te::AudioTrack* busTr = nullptr;
        if (outBusIdx >= 0)
        {
            for (auto* at : te::getAudioTracks (edit))
                if (at != nullptr && TrackSendsState::getAuxBusIndex (*at) == outBusIdx)
                {
                    busTr = at;
                    break;
                }
        }
        bool tempRerouted = false;
        if (busTr != nullptr && ! includeTrackFx)
        {
            srcTrack.getOutput().setOutputToDefaultDevice (false);
            tempRerouted = true;
        }

        {
            const te::Edit::ScopedRenderStatus srs (edit, true);
            te::TransportControl::stopAllTransports (engine, false, true);

            te::Renderer::Parameters params (edit);
            params.destFile = outFile;
            params.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
            params.bitDepth = 24;
            params.sampleRateForAudio = 48000.0;
            params.blockSizeForAudio = 512;
            params.time = { te::TimePosition::fromSeconds (startSec), te::TimePosition::fromSeconds (renderEndSec) };
            params.usePlugins = includeTrackFx;
            params.useMasterPlugins = false;
            params.shouldNormalise = false;
            params.checkNodesForAudio = false;
            params.tracksToDo.setBit (srcTrack.getIndexInEditTrackList());
            if (busTr != nullptr && includeTrackFx)
                params.tracksToDo.setBit (busTr->getIndexInEditTrackList());

            te::Renderer::RenderTask task ("Bounce in Place: " + srcTrack.getName(), params, nullptr, nullptr);
            while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}

            if (tempRerouted && busTr != nullptr)
                srcTrack.getOutput().setOutputToTrack (busTr);

            for (const auto& sm : savedMutes)
                sm.clip->setMuted (sm.wasMuted);
            if (srcWasMuted) srcTrack.setMute (true);

            if (task.errorMessage.isNotEmpty() || ! outFile.existsAsFile() || outFile.getSize() <= 128)
            {
                if (outMsg != nullptr)
                    *outMsg = "Bounce in Place failed: " + (task.errorMessage.isNotEmpty() ? task.errorMessage : "Empty render");
                return nullptr;
            }
        }

        te::TrackInsertPoint tip (nullptr, &srcTrack);
        auto newTr = edit.insertNewAudioTrack (tip, nullptr);
        if (newTr == nullptr)
        {
            if (outMsg != nullptr) *outMsg = "Bounce in Place: could not insert destination track.";
            return nullptr;
        }

        const juce::String baseLabel = (singleClip != nullptr ? singleClip->getName() : srcTrack.getName()) + " (BIP)";
        newTr->setName (baseLabel);
        newTr->setColour (srcTrack.getColour());
        newTr->state.setProperty ("trackKind", "audio", nullptr);
        newTr->state.setProperty ("bouncedFromTrack", srcTrack.getName(), nullptr);

        te::ClipPosition cp;
        cp.time = { te::TimePosition::fromSeconds (startSec), te::TimePosition::fromSeconds (renderEndSec) };
        cp.offset = te::TimeDuration::fromSeconds (0.0);
        if (auto inserted = te::insertWaveClip (*newTr, baseLabel, outFile, cp, te::DeleteExistingClips::no))
            inserted->setColour (srcTrack.getColour());

        if (muteSource)
        {
            if (singleClip != nullptr) singleClip->setMuted (true);
            else                       srcTrack.setMute (true);
        }

        if (outMsg != nullptr)
            *outMsg = "Bounced '" + (singleClip != nullptr ? singleClip->getName() : srcTrack.getName())
                      + "' in place -> '" + baseLabel + "' (24-bit WAV, "
                      + juce::String (renderEndSec - startSec, 1) + "s)";
        return newTr.get();
    }
}

/**
 * F2: Logic Pro Arrangement Section Operations (Duplicate Section / Delete & Ripple-Close Gap)
 * Moves and duplicates all MIDI & Audio clips across all musical tracks together with section markers!
 */
namespace ProsodyArrangementOps
{
    inline double barToSeconds (te::Edit& edit, double bar1Indexed)
    {
        const double zeroBasedBar = juce::jmax (0.0, bar1Indexed - 1.0);
        const int wholeBars = static_cast<int> (std::floor (zeroBasedBar));
        const double fracBar = zeroBasedBar - static_cast<double> (wholeBars);

        auto& ts = edit.tempoSequence;
        auto curBeat = te::BeatPosition::fromBeats (0.0);
        for (int b = 0; b < wholeBars; ++b)
        {
            const auto& sig = ts.getTimeSigAt (ts.toTime (curBeat));
            const double beatsPerBar = static_cast<double> (sig.numerator.get()) * (4.0 / static_cast<double> (sig.denominator.get()));
            curBeat = curBeat + te::BeatDuration::fromBeats (beatsPerBar);
        }
        if (fracBar > 1e-6)
        {
            const auto& sig = ts.getTimeSigAt (ts.toTime (curBeat));
            const double beatsPerBar = static_cast<double> (sig.numerator.get()) * (4.0 / static_cast<double> (sig.denominator.get()));
            curBeat = curBeat + te::BeatDuration::fromBeats (fracBar * beatsPerBar);
        }
        return ts.toTime (curBeat).inSeconds();
    }

    inline bool duplicateSection (te::Edit& edit, int markerIdx, juce::String* outMsg = nullptr)
    {
        auto markers = ArrangementMarkers::loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (markers.size()))
            return false;

        const auto mk = markers[static_cast<size_t> (markerIdx)];
        const double startBar = mk.getStartBar();
        const double endBar   = ArrangementMarkers::getSectionEndBarExact (markers, markerIdx, 4.0);
        const double lenBars  = juce::jmax (0.25, endBar - startBar);

        const double secStart = barToSeconds (edit, startBar);
        const double secEnd   = barToSeconds (edit, endBar);
        const double secLen   = juce::jmax (0.1, secEnd - secStart);

        int clonedCount = 0;
        for (auto* tr : TrackSendsState::getMusicalTracks (edit))
        {
            if (tr == nullptr) continue;

            // Snapshot clips before modifying to avoid iterator invalidation
            std::vector<te::Clip*> toShift;
            std::vector<te::Clip*> toClone;
            for (auto* c : tr->getClips())
            {
                if (c == nullptr) continue;
                const double cs = c->getPosition().getStart().inSeconds();
                const double ce = c->getPosition().getEnd().inSeconds();
                if (cs >= secEnd - 0.01)
                    toShift.push_back (c);
                else if (cs >= secStart - 0.01 && cs < secEnd - 0.01 && ce > secStart + 0.01)
                    toClone.push_back (c);
            }

            // Shift downstream clips right-to-left
            std::sort (toShift.begin(), toShift.end(), [] (te::Clip* a, te::Clip* b)
            {
                return a->getPosition().getStart() > b->getPosition().getStart();
            });
            for (auto* c : toShift)
                c->setStart (te::TimePosition::fromSeconds (c->getPosition().getStart().inSeconds() + secLen), false, true);

            // Clone section clips right after the section
            for (auto* c : toClone)
            {
                const double cs = c->getPosition().getStart().inSeconds();
                const double ce = juce::jmin (secEnd, c->getPosition().getEnd().inSeconds());
                const double clen = juce::jmax (0.05, ce - cs);
                const double newStart = cs + secLen;

                if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                {
                    const te::TimeRange nr (te::TimePosition::fromSeconds (newStart),
                                            te::TimePosition::fromSeconds (newStart + clen));
                    if (auto dup = tr->insertMIDIClip (mc->getName(), nr, nullptr))
                    {
                        dup->setColour (mc->getColour());
                        for (auto* n : mc->getSequence().getNotes())
                            dup->getSequence().addNote (n->getNoteNumber(), n->getStartBeat(), n->getLengthBeats(),
                                                        n->getVelocity(), n->getColour(), nullptr);
                        for (auto* ev : mc->getSequence().getControllerEvents())
                            dup->getSequence().addControllerEvent (ev->getBeatPosition(), ev->getType(),
                                                                   ev->getControllerValue(), nullptr);
                        ++clonedCount;
                    }
                }
                else if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    te::ClipPosition cp;
                    cp.time = { te::TimePosition::fromSeconds (newStart),
                                te::TimePosition::fromSeconds (newStart + clen) };
                    cp.offset = wc->getPosition().getOffset();
                    if (auto dup = te::insertWaveClip (*tr, wc->getName(), wc->getCurrentSourceFile(), cp, te::DeleteExistingClips::no))
                    {
                        dup->setGainDB (wc->getGainDB());
                        dup->setFadeIn (wc->getFadeIn());
                        dup->setFadeOut (wc->getFadeOut());
                        dup->setIsReversed (wc->getIsReversed());
                        dup->setColour (wc->getColour());
                        ++clonedCount;
                    }
                }
            }
        }

        // Shift downstream markers forward and insert duplicated marker
        for (size_t i = static_cast<size_t> (markerIdx + 1); i < markers.size(); ++i)
        {
            markers[i].exactBar = markers[i].getStartBar() + lenBars;
            markers[i].bar      = juce::jmax (1, juce::roundToInt (markers[i].exactBar));
        }
        ArrangementMarkers::Marker copyMk = mk;
        copyMk.name            = mk.name + " (2)";
        copyMk.exactBar        = endBar;
        copyMk.bar             = juce::jmax (1, juce::roundToInt (endBar));
        copyMk.exactLengthBars = lenBars;
        copyMk.lengthBars      = juce::jmax (1, juce::roundToInt (lenBars));
        markers.insert (markers.begin() + markerIdx + 1, copyMk);
        ArrangementMarkers::saveToEdit (edit, markers);

        if (outMsg != nullptr)
            *outMsg = "Duplicated section '" + mk.name + "' (" + juce::String (lenBars, 0)
                      + " bars, " + juce::String (clonedCount) + " clip(s) cloned across all tracks)";
        return true;
    }

    inline bool deleteSectionAndRipple (te::Edit& edit, int markerIdx, juce::String* outMsg = nullptr)
    {
        auto markers = ArrangementMarkers::loadFromEdit (edit);
        if (markerIdx < 0 || markerIdx >= static_cast<int> (markers.size()))
            return false;

        const auto mk = markers[static_cast<size_t> (markerIdx)];
        const double startBar = mk.getStartBar();
        const double endBar   = ArrangementMarkers::getSectionEndBarExact (markers, markerIdx, 4.0);
        const double lenBars  = juce::jmax (0.25, endBar - startBar);

        const double secStart = barToSeconds (edit, startBar);
        const double secEnd   = barToSeconds (edit, endBar);
        const double secLen   = juce::jmax (0.1, secEnd - secStart);

        int removedCount = 0;
        for (auto* tr : TrackSendsState::getMusicalTracks (edit))
        {
            if (tr == nullptr) continue;
            std::vector<te::Clip*> toDelete;
            std::vector<te::Clip*> toShift;
            for (auto* c : tr->getClips())
            {
                if (c == nullptr) continue;
                const double cs = c->getPosition().getStart().inSeconds();
                const double ce = c->getPosition().getEnd().inSeconds();
                if (cs >= secStart - 0.01 && ce <= secEnd + 0.01)
                    toDelete.push_back (c);
                else if (cs >= secEnd - 0.01)
                    toShift.push_back (c);
            }
            for (auto* c : toDelete)
            {
                c->removeFromParent();
                ++removedCount;
            }
            std::sort (toShift.begin(), toShift.end(), [] (te::Clip* a, te::Clip* b)
            {
                return a->getPosition().getStart() < b->getPosition().getStart();
            });
            for (auto* c : toShift)
            {
                const double ns = juce::jmax (0.0, c->getPosition().getStart().inSeconds() - secLen);
                c->setStart (te::TimePosition::fromSeconds (ns), false, true);
            }
        }

        markers.erase (markers.begin() + markerIdx);
        for (size_t i = static_cast<size_t> (markerIdx); i < markers.size(); ++i)
        {
            markers[i].exactBar = juce::jmax (1.0, markers[i].getStartBar() - lenBars);
            markers[i].bar      = juce::jmax (1, juce::roundToInt (markers[i].exactBar));
        }
        ArrangementMarkers::saveToEdit (edit, markers);

        if (outMsg != nullptr)
            *outMsg = "Deleted section '" + mk.name + "' & rippled timeline -" + juce::String (lenBars, 0)
                      + " bars (" + juce::String (removedCount) + " clip(s) removed)";
        return true;
    }
}

/**
 * F3: Standard Multi-Track MIDI File (.mid) Exporter (Format 1 with Tempo & Time-Signature Map!)
 */
namespace ProsodyMidiExporter
{
    inline int exportEditToMidiFile (te::Edit& edit,
                                     const juce::File& destFile,
                                     te::AudioTrack* onlyTrack = nullptr,
                                     juce::String* outMsg = nullptr)
    {
        constexpr int kTpqn = 480;
        juce::MidiFile midiFile;
        midiFile.setTicksPerQuarterNote (kTpqn);

        // Track 0: Conductor track (Tempo + Time Signatures)
        juce::MidiMessageSequence conductor;
        auto& ts = edit.tempoSequence;
        for (int i = 0; i < ts.getNumTempos(); ++i)
        {
            if (auto* t = ts.getTempo (i))
            {
                const double tick = juce::jmax (0.0, t->getStartBeat().inBeats() * static_cast<double> (kTpqn));
                const int microPerQuarter = juce::jlimit (100000, 2000000, static_cast<int> (std::round (60000000.0 / juce::jmax (20.0, t->getBpm()))));
                conductor.addEvent (juce::MidiMessage::tempoMetaEvent (microPerQuarter), tick);
            }
        }
        for (int i = 0; i < ts.getNumTimeSigs(); ++i)
        {
            if (auto* sig = ts.getTimeSig (i))
            {
                const double tick = juce::jmax (0.0, sig->getStartBeat().inBeats() * static_cast<double> (kTpqn));
                conductor.addEvent (juce::MidiMessage::timeSignatureMetaEvent (sig->numerator.get(), sig->denominator.get()), tick);
            }
        }
        conductor.sort();
        midiFile.addTrack (conductor);

        int totalNotes = 0;
        int tracksWritten = 0;
        int channelCursor = 1;

        auto tracks = TrackSendsState::getMusicalTracks (edit);
        for (auto* tr : tracks)
        {
            if (tr == nullptr) continue;
            if (onlyTrack != nullptr && tr != onlyTrack) continue;

            juce::MidiMessageSequence seq;
            seq.addEvent (juce::MidiMessage::textMetaEvent (3, tr->getName()), 0.0);
            int trackNotes = 0;
            const int ch = juce::jlimit (1, 16, channelCursor);

            for (auto* c : tr->getClips())
            {
                auto* mc = dynamic_cast<te::MidiClip*> (c);
                if (mc == nullptr || mc->isMuted()) continue;

                const double clipStartBeat = ts.toBeats (mc->getPosition().getStart()).inBeats();
                const double clipEndBeat   = ts.toBeats (mc->getPosition().getEnd()).inBeats();
                const double clipOffsetBeats = mc->getStartBeat().inBeats() - clipStartBeat;
                juce::ignoreUnused (clipOffsetBeats);

                for (auto* n : mc->getSequence().getNotes())
                {
                    const double absStartBeat = clipStartBeat + n->getStartBeat().inBeats();
                    const double absEndBeat   = juce::jmin (clipEndBeat + 4.0, absStartBeat + juce::jmax (0.02, n->getLengthBeats().inBeats()));
                    if (absStartBeat < -1e-4) continue;
                    const double onTick  = juce::jmax (0.0, absStartBeat * static_cast<double> (kTpqn));
                    const double offTick = juce::jmax (onTick + 10.0, absEndBeat * static_cast<double> (kTpqn));
                    const auto vel = static_cast<juce::uint8> (juce::jlimit (1, 127, n->getVelocity()));
                    seq.addEvent (juce::MidiMessage::noteOn  (ch, n->getNoteNumber(), vel), onTick);
                    seq.addEvent (juce::MidiMessage::noteOff (ch, n->getNoteNumber()), offTick);
                    ++trackNotes;
                    ++totalNotes;
                }

                for (auto* ev : mc->getSequence().getControllerEvents())
                {
                    const double absBeat = clipStartBeat + ev->getBeatPosition().inBeats();
                    if (absBeat < 0.0) continue;
                    const double tick = absBeat * static_cast<double> (kTpqn);
                    const int ccType = ev->getType();
                    if (ccType >= 0 && ccType <= 127)
                        seq.addEvent (juce::MidiMessage::controllerEvent (ch, ccType, juce::jlimit (0, 127, ev->getControllerValue())), tick);
                }
            }

            if (trackNotes > 0)
            {
                seq.sort();
                seq.updateMatchedPairs();
                midiFile.addTrack (seq);
                ++tracksWritten;
                channelCursor = (channelCursor % 15) + 1;
                if (channelCursor == 10) ++channelCursor; // avoid GM percussion ch 10 unless drums
            }
        }

        if (totalNotes == 0)
        {
            if (outMsg != nullptr) *outMsg = "Export MIDI: no MIDI notes found to export.";
            return 0;
        }

        destFile.getParentDirectory().createDirectory();
        destFile.deleteFile();
        juce::FileOutputStream fos (destFile);
        if (! fos.openedOk() || ! midiFile.writeTo (fos, 1))
        {
            if (outMsg != nullptr) *outMsg = "Export MIDI failed: could not write " + destFile.getFileName();
            return 0;
        }

        if (outMsg != nullptr)
            *outMsg = "Exported " + juce::String (totalNotes) + " MIDI note(s) across "
                      + juce::String (tracksWritten) + " track(s) -> " + destFile.getFileName();
        return totalNotes;
    }
}

/**
 * F3: 1-Click Equal-Power Crossfade (X) for Adjacent / Overlapping Audio Regions
 */
namespace ProsodyCrossfadeOps
{
    inline int applyEqualPowerCrossfadesOnTrack (te::AudioTrack& track,
                                                 double defaultFadeSec = 0.035,
                                                 juce::String* outMsg = nullptr)
    {
        std::vector<te::WaveAudioClip*> waves;
        for (auto* c : track.getClips())
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                waves.push_back (wc);

        if (waves.size() < 2)
        {
            if (outMsg != nullptr) *outMsg = "Crossfade: need at least 2 audio clips on '" + track.getName() + "'.";
            return 0;
        }

        std::sort (waves.begin(), waves.end(), [] (te::WaveAudioClip* a, te::WaveAudioClip* b)
        {
            return a->getPosition().getStart() < b->getPosition().getStart();
        });

        int applied = 0;
        for (size_t i = 0; i + 1 < waves.size(); ++i)
        {
            auto* a = waves[i];
            auto* b = waves[i + 1];
            const double aEnd   = a->getPosition().getEnd().inSeconds();
            const double bStart = b->getPosition().getStart().inSeconds();
            const double overlap = aEnd - bStart;

            if (overlap >= -0.025 && overlap <= 2.0)
            {
                const double fadeDur = (overlap > 0.008)
                                           ? juce::jlimit (0.008, 1.0, overlap)
                                           : juce::jlimit (0.008, 0.25, defaultFadeSec);
                a->setAutoCrossfade (true);
                b->setAutoCrossfade (true);
                a->setFadeOutType (te::AudioFadeCurve::convex);
                b->setFadeInType  (te::AudioFadeCurve::convex);
                a->setFadeOut (te::TimeDuration::fromSeconds (fadeDur));
                b->setFadeIn  (te::TimeDuration::fromSeconds (fadeDur));
                ++applied;
            }
        }

        if (outMsg != nullptr)
            *outMsg = applied > 0
                ? ("Applied Equal-Power Crossfade to " + juce::String (applied) + " edit boundary(s) on '" + track.getName() + "'")
                : ("No adjacent or overlapping audio clips found on '" + track.getName() + "'.");
        return applied;
    }
}
