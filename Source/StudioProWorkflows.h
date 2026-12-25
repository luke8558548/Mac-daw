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
