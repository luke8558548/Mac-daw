#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "PluginSlotMenu.h"

namespace te = tracktion;

/**
 * Logic Pro / Pro Tools style Track Freeze (CPU Saver):
 *  - Renders a heavy instrument/FX track (Keyscape, UADx, Pro-Q 4, Valhalla) to a 32-bit float
 *    WAV freeze stem, bypasses all VST3/AU plugins on that track to free CPU, mutes original clips,
 *    and places a locked ice-blue Freeze region in place.
 *  - Unfreezing deletes the freeze stem, unmutes original clips, and re-enables every plugin cleanly!
 */
namespace TabLogicTrackFreeze
{
    inline bool isTrackFrozen (const te::AudioTrack& track)
    {
        return static_cast<bool> (track.state.getProperty ("isFrozen", false));
    }

    inline bool isFreezeClip (const te::Clip& clip)
    {
        return static_cast<bool> (clip.state.getProperty ("isFreezeClip", false));
    }

    inline juce::File getFreezeDir (te::Edit& edit)
    {
        auto editFile = edit.editFileRetriever();
        juce::File dir;
        if (editFile != juce::File() && editFile.getParentDirectory().isDirectory())
            dir = editFile.getParentDirectory().getChildFile ("FreezeStems");
        else
            dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                      .getChildFile ("TabLogicDAW").getChildFile ("FreezeCache");
        dir.createDirectory();
        return dir;
    }

    inline bool isKeptLiveDuringFreeze (te::Plugin* p)
    {
        return dynamic_cast<te::VolumeAndPanPlugin*> (p) != nullptr
            || dynamic_cast<te::LevelMeterPlugin*> (p)   != nullptr
            || dynamic_cast<te::AuxSendPlugin*> (p)      != nullptr;
    }

    inline bool unfreezeTrack (te::Edit& edit, te::AudioTrack& track, juce::String* outMsg = nullptr)
    {
        if (! isTrackFrozen (track))
            return false;

        edit.getTransport().stop (false, false);

        // 1. Remove locked freeze clip(s) and clean up temp freeze WAV on disk
        juce::Array<te::Clip*> toDelete;
        juce::Array<juce::File> filesToClean;
        for (auto* c : track.getClips())
        {
            if (isFreezeClip (*c))
            {
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    filesToClean.addIfNotAlreadyThere (wc->getCurrentSourceFile());
                toDelete.add (c);
            }
        }
        for (auto* c : toDelete)
            c->removeFromParent();

        // 2. Restore original clip mute states
        for (auto* c : track.getClips())
        {
            const bool prevMuted = static_cast<bool> (c->state.getProperty ("preFreezeMuted", false));
            c->setMuted (prevMuted);
            c->state.removeProperty ("preFreezeMuted", nullptr);
        }

        // 3. Re-enable all processing plugins that were active before freeze
        const juce::String savedMask = track.state.getProperty ("freezePluginMask", "").toString();
        int pIdx = 0;
        for (auto* p : track.pluginList)
        {
            if (p == nullptr || isKeptLiveDuringFreeze (p))
                continue;
            const bool wasEnabled = (pIdx < savedMask.length()) ? (savedMask[pIdx] == '1') : true;
            p->setEnabled (wasEnabled);
            ++pIdx;
        }

        track.state.setProperty ("isFrozen", false, nullptr);
        track.state.removeProperty ("freezePluginMask", nullptr);
        edit.restartPlayback();

        for (const auto& f : filesToClean)
            if (f.existsAsFile() && f.getFileName().startsWith ("freeze_"))
                f.deleteFile();

        if (outMsg != nullptr)
            *outMsg = "Unfroze '" + track.getName() + "' (plugins & clips restored)";
        return true;
    }

    inline bool freezeTrack (te::Edit& edit, te::AudioTrack& track, juce::String* outMsg = nullptr)
    {
        if (isTrackFrozen (track))
            return unfreezeTrack (edit, track, outMsg);

        if (track.getClips().isEmpty())
        {
            if (outMsg != nullptr)
                *outMsg = "Track '" + track.getName() + "' has no clips to freeze.";
            return false;
        }

        edit.getTransport().stop (false, false);

        double minStart = 1.0e9;
        double maxEnd   = 0.0;
        for (auto* c : track.getClips())
        {
            if (c->isMuted()) continue;
            minStart = juce::jmin (minStart, c->getPosition().getStart().inSeconds());
            maxEnd   = juce::jmax (maxEnd,   c->getPosition().getEnd().inSeconds());
        }
        if (maxEnd <= minStart)
        {
            // Fallback if all clips happened to be muted
            for (auto* c : track.getClips())
            {
                minStart = juce::jmin (minStart, c->getPosition().getStart().inSeconds());
                maxEnd   = juce::jmax (maxEnd,   c->getPosition().getEnd().inSeconds());
            }
        }
        if (maxEnd <= minStart)
            return false;

        // Add 3.5 s reverb/delay tail
        const double renderEnd = maxEnd + 3.5;
        auto outFile = getFreezeDir (edit).getChildFile (
            "freeze_" + track.getName().retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")
            + "_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");

        juce::BigInteger trackBits;
        const auto allTracks = te::getAllTracks (edit);
        const int idx = allTracks.indexOf (&track);
        if (idx < 0) return false;
        trackBits.setBit (idx);

        // Save & neutralize Mute/Solo across edit, plus bypass track Volume/Pan & Aux Sends during bounce
        // so the frozen stem is pure PRE-FADER / POST-INSERT (fader, pan & sends stay live while frozen!).
        struct SavedTrackState { te::AudioTrack* tr; bool mute; bool solo; };
        std::vector<SavedTrackState> savedStates;
        for (auto* tr : te::getAudioTracks (edit))
        {
            savedStates.push_back ({ tr, tr->isMuted (false), tr->isSolo (false) });
            tr->setMute (false);
            tr->setSolo (false);
        }

        // Neutralize Volume/Pan to 0 dB / center (keeping plugin ENABLED!) and bypass Aux Sends
        // so the frozen stem is pure PRE-FADER / POST-INSERT (fader, pan & sends stay live while frozen!).
        float savedVolDb = 0.0f, savedPan = 0.0f;
        te::VolumeAndPanPlugin* volPlug = track.getVolumePlugin();
        if (volPlug != nullptr)
        {
            savedVolDb = volPlug->getVolumeDb();
            savedPan   = volPlug->getPan();
            volPlug->setVolumeDb (0.0f);
            volPlug->setPan (0.0f);
        }

        std::vector<std::pair<te::Plugin*, bool>> savedPostPlugins;
        for (auto* p : track.pluginList)
        {
            if (dynamic_cast<te::AuxSendPlugin*> (p) != nullptr)
            {
                savedPostPlugins.push_back ({ p, p->isEnabled() });
                p->setEnabled (false);
            }
        }

        edit.getTransport().ensureContextAllocated();

        te::Renderer::Parameters params (edit);
        params.destFile = outFile;
        params.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
        params.bitDepth = 32;
        params.sampleRateForAudio = 48000.0;
        params.blockSizeForAudio = 512;
        params.time = { te::TimePosition::fromSeconds (minStart), te::TimePosition::fromSeconds (renderEnd) };
        params.tracksToDo = trackBits;
        params.usePlugins = true;
        params.useMasterPlugins = false;
        params.shouldNormalise = false;
        params.checkNodesForAudio = false;

        bool renderOk = false;
        {
            const te::Edit::ScopedRenderStatus srs (edit, true);
            te::TransportControl::stopAllTransports (edit.engine, false, true);
            te::Renderer::RenderTask task ("Freezing " + track.getName(), params, nullptr, nullptr);
            while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain)
            {}
            renderOk = task.errorMessage.isEmpty() && outFile.existsAsFile() && outFile.getSize() >= 128;
        }

        // Always restore Volume/Pan, Aux Sends, and Mute/Solo states immediately after render
        if (volPlug != nullptr)
        {
            volPlug->setVolumeDb (savedVolDb);
            volPlug->setPan (savedPan);
        }
        for (auto& sp : savedPostPlugins)
            if (sp.first != nullptr) sp.first->setEnabled (sp.second);
        for (const auto& st : savedStates)
            if (st.tr != nullptr) { st.tr->setMute (st.mute); st.tr->setSolo (st.solo); }

        if (! renderOk)
        {
            outFile.deleteFile();
            if (outMsg != nullptr)
                *outMsg = "Freeze render failed for '" + track.getName() + "'";
            return false;
        }

        // Save enabled states & bypass ALL instruments + audio FX on the track to free CPU!
        juce::String mask;
        int bypassedCount = 0;
        for (auto* p : track.pluginList)
        {
            if (p == nullptr || isKeptLiveDuringFreeze (p))
                continue;
            const bool wasOn = p->isEnabled();
            mask += wasOn ? "1" : "0";
            if (wasOn)
            {
                p->setEnabled (false);
                ++bypassedCount;
            }
        }
        track.state.setProperty ("freezePluginMask", mask, nullptr);

        // Mute original clips so only the lightweight pre-fader freeze stem plays
        for (auto* c : track.getClips())
        {
            c->state.setProperty ("preFreezeMuted", c->isMuted(), nullptr);
            c->setMuted (true);
        }

        // Insert frozen stem region
        const te::ClipPosition pos {
            { te::TimePosition::fromSeconds (minStart), te::TimePosition::fromSeconds (renderEnd) },
            te::TimeDuration::fromSeconds (0.0)
        };
        if (auto clip = track.insertWaveClip (track.getName() + " [Frozen]", outFile, pos, false))
        {
            clip->state.setProperty ("isFreezeClip", true, nullptr);
            clip->setColour (juce::Colour (0xff4cc4ed));
        }

        track.state.setProperty ("isFrozen", true, nullptr);
        edit.restartPlayback();

        if (outMsg != nullptr)
            *outMsg = "Froze '" + track.getName() + "' (" + juce::String (renderEnd - minStart, 1)
                      + "s pre-fader stem, " + juce::String (bypassedCount) + " plugins bypassed)";
        return true;
    }
}
