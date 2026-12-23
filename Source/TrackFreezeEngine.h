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
        auto dir = edit.editFileRetriever().getParentDirectory().getChildFile ("FreezeStems");
        if (! dir.getParentDirectory().exists())
            dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ProsodyStudio_Freeze");
        dir.createDirectory();
        return dir;
    }

    inline bool unfreezeTrack (te::Edit& edit, te::AudioTrack& track, juce::String* outMsg = nullptr)
    {
        if (! isTrackFrozen (track))
            return false;

        edit.getTransport().stop (false, false);

        // 1. Remove locked freeze clip(s)
        juce::Array<te::Clip*> toDelete;
        for (auto* c : track.getClips())
            if (isFreezeClip (*c))
                toDelete.add (c);
        for (auto* c : toDelete)
            c->removeFromParent();

        // 2. Restore original clip mute states
        for (auto* c : track.getClips())
        {
            const bool prevMuted = static_cast<bool> (c->state.getProperty ("preFreezeMuted", false));
            c->setMuted (prevMuted);
            c->state.removeProperty ("preFreezeMuted", nullptr);
        }

        // 3. Re-enable plugins that were active before freeze
        const juce::String savedMask = track.state.getProperty ("freezePluginMask", "").toString();
        int extIdx = 0;
        for (auto* p : track.pluginList)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            {
                const bool wasEnabled = (extIdx < savedMask.length()) ? (savedMask[extIdx] == '1') : true;
                ext->setEnabled (wasEnabled);
                ++extIdx;
            }
        }

        track.state.setProperty ("isFrozen", false, nullptr);
        track.state.removeProperty ("freezePluginMask", nullptr);
        edit.restartPlayback();

        if (outMsg != nullptr)
            *outMsg = "Unfroze '" + track.getName() + "' (all plugins & edits restored)";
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
            minStart = juce::jmin (minStart, c->getPosition().getStart().inSeconds());
            maxEnd   = juce::jmax (maxEnd,   c->getPosition().getEnd().inSeconds());
        }
        if (maxEnd <= minStart)
            return false;

        // Add 3.0 s reverb/delay tail
        const double renderEnd = maxEnd + 3.0;
        auto outFile = getFreezeDir (edit).getChildFile (
            "freeze_" + track.getName().retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")
            + "_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");

        juce::BigInteger trackBits;
        const auto allTracks = te::getAllTracks (edit);
        const int idx = allTracks.indexOf (&track);
        if (idx < 0) return false;
        trackBits.setBit (idx);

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

        const auto rendered = te::Renderer::renderToFile ("Freezing " + track.getName(), params);
        if (! rendered.existsAsFile())
        {
            if (outMsg != nullptr)
                *outMsg = "Freeze render failed for '" + track.getName() + "'";
            return false;
        }

        // Save plugin enabled states and bypass all heavy external plugins to reclaim CPU!
        juce::String mask;
        for (auto* p : track.pluginList)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            {
                mask += ext->isEnabled() ? "1" : "0";
                ext->setEnabled (false);
            }
        }
        track.state.setProperty ("freezePluginMask", mask, nullptr);

        // Mute original clips so only the lightweight freeze stem plays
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
            clip->setColour (juce::Colour (0xff4ea6d8));
        }

        track.state.setProperty ("isFrozen", true, nullptr);
        edit.restartPlayback();

        if (outMsg != nullptr)
            *outMsg = "Froze '" + track.getName() + "' (plugins bypassed to save CPU)";
        return true;
    }
}
