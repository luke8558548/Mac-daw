#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TrackSends.h"
#include "AudioTakesAndFades.h"
#include "NewTrackDialog.h"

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
