#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "PluginSlotMenu.h"

namespace te = tracktion;

/**
 * Pro Tools–Style Celemony Melodyne ARA2 Integration for Prosody Studio:
 *  - Opens Melodyne in its full-size, crisp, resizable native VST3 window (never cramped in a bottom viewport!)
 *  - Uses real ARA2 (Audio Random Access) on any Audio Clip so audio is analyzed instantaneously
 *    with ZERO real-time Transfer pass, staying 100% synced to playhead, tempo, key & clip selection!
 *  - Provides Pro Tools–style clip operations:
 *      * Edit in Melodyne (ARA)
 *      * Extract MIDI from Melodyne (ARA)
 *      * Commit Melodyne to Audio (Render in Place)
 *      * Remove Melodyne (Restore Untouched Audio)
 *  - Gracefully falls back to standard Slot 1 VST3 Melodyne if ARA2 isn't available.
 */
namespace ProsodyMelodyne
{
    inline juce::File getKnownPluginsFile()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("TabLogicDAW")
                   .getChildFile ("known_plugins.xml");
    }

    /** Finds Melodyne with ARA2 enabled, auto-refreshing just Melodyne.vst3 if cached prior to ARA2 support. */
    inline bool ensureMelodyneAraIndexed (te::Engine& engine, juce::PluginDescription& outDesc)
    {
       #if TRACKTION_ENABLE_ARA
        auto findMelAra = [&] () -> bool
        {
            const auto araList = engine.getPluginManager().getARACompatiblePlugDescriptions();
            // Prefer VST3 Melodyne (most reliable ARA2 transport & resizing on macOS)
            for (const auto& d : araList)
                if (d.name.containsIgnoreCase ("Melodyne") && d.pluginFormatName == "VST3")
                    { outDesc = d; return true; }
            for (const auto& d : araList)
                if (d.name.containsIgnoreCase ("Melodyne"))
                    { outDesc = d; return true; }
            return false;
        };

        if (findMelAra())
            return true;

        // Self-heal: if known_plugins.xml had Melodyne cached before JUCE_PLUGINHOST_ARA=1,
        // quickly re-scan ONLY Melodyne.vst3 (~40 ms) so hasARAExtension updates to true!
        juce::StringArray candidates;
        for (const auto& d : engine.getPluginManager().knownPluginList.getTypes())
            if (d.name.containsIgnoreCase ("Melodyne") && d.pluginFormatName == "VST3" && d.fileOrIdentifier.isNotEmpty())
                candidates.addIfNotAlreadyThere (d.fileOrIdentifier);

        const juce::File defaultVst3 ("/Library/Audio/Plug-Ins/VST3/Melodyne.vst3");
        if (defaultVst3.exists())
            candidates.addIfNotAlreadyThere (defaultVst3.getFullPathName());

        const juce::File userVst3 = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                                        .getChildFile ("Library/Audio/Plug-Ins/VST3/Melodyne.vst3");
        if (userVst3.exists())
            candidates.addIfNotAlreadyThere (userVst3.getFullPathName());

        auto& kpl = engine.getPluginManager().knownPluginList;
        auto& fm  = engine.getPluginManager().pluginFormatManager;

        for (int fi = 0; fi < fm.getNumFormats(); ++fi)
        {
            auto* fmt = fm.getFormat (fi);
            if (fmt == nullptr || fmt->getName() != "VST3")
                continue;

            for (const auto& path : candidates)
            {
                juce::OwnedArray<juce::PluginDescription> found;
                fmt->findAllTypesForFile (found, path);
                for (auto* desc : found)
                {
                    if (desc != nullptr && desc->name.containsIgnoreCase ("Melodyne"))
                    {
                        kpl.addType (*desc);
                        if (desc->hasARAExtension)
                        {
                            outDesc = *desc;
                            if (auto xml = kpl.createXml())
                            {
                                const auto f = getKnownPluginsFile();
                                f.getParentDirectory().createDirectory();
                                xml->writeTo (f);
                            }
                            return true;
                        }
                    }
                }
            }
        }
        return findMelAra();
       #else
        juce::ignoreUnused (engine, outDesc);
        return false;
       #endif
    }

    inline bool isClipUsingMelodyneAra (const te::WaveAudioClip& clip)
    {
       #if TRACKTION_ENABLE_ARA
        return clip.isUsingARA();
       #else
        juce::ignoreUnused (clip);
        return false;
       #endif
    }

    inline void notifyClipSelectionToMelodyne (te::WaveAudioClip* clip)
    {
       #if TRACKTION_ENABLE_ARA
        if (clip != nullptr && clip->isUsingARA())
            if (auto proxy = clip->getARAProxy(); proxy != nullptr && proxy->isValid())
                proxy->notifyViewSelection();
       #else
        juce::ignoreUnused (clip);
       #endif
    }

    /**
     * Pro Tools–style "Edit in Melodyne":
     *  - Attaches real ARA2 to the audio clip & opens Melodyne in its clean, full-size native VST3 window
     *    with audio analyzed immediately & synced to Timeline playhead, tempo & selection!
     *  - Falls back smoothly to Slot 1 VST3 Melodyne if ARA2 isn't available.
     */
    inline bool openMelodyneOnClip (te::Edit& edit,
                                    te::WaveAudioClip& clip,
                                    juce::String* outMsg = nullptr,
                                    bool openWindow = true)
    {
       #if TRACKTION_ENABLE_ARA
        juce::PluginDescription melDesc;
        if (ensureMelodyneAraIndexed (edit.engine, melDesc) && clip.getCurrentSourceFile().existsAsFile())
        {
            if (! clip.isUsingARA())
            {
                clip.araPluginDescription.setValue (melDesc, nullptr);
                clip.setTimeStretchMode (te::TimeStretcher::ara);
            }

            const bool araOk = clip.setupARA (true);
            auto proxy = clip.getARAProxy();
            if (araOk && proxy != nullptr && proxy->isValid())
            {
                edit.getTransport().ensureContextAllocated();
                if (openWindow)
                    te::showARAWindow (clip);

                if (outMsg != nullptr)
                    *outMsg = "Melodyne ARA active on '" + clip.getName() + "' (instant clip sync, no Transfer needed)";
                return true;
            }

            // If ARA failed to bind on this clip, reset mode cleanly before falling back to Slot 1 VST3
            clip.setTimeStretchMode (te::TimeStretcher::disabled);
        }
       #endif

        // Fallback: classic Slot 1 VST3 Melodyne in its normal full-size resizable window
        if (auto* tr = dynamic_cast<te::AudioTrack*> (clip.getTrack()))
        {
            juce::String err;
            if (auto* mel = TabLogicPluginSlots::openOrInsertMelodyne (edit, *tr, openWindow, &err))
            {
                if (outMsg != nullptr)
                    *outMsg = "Opened " + mel->getName() + " (Slot 1 VST3) on " + tr->getName();
                return true;
            }
            if (outMsg != nullptr && err.isNotEmpty())
                *outMsg = err;
        }
        return false;
    }

    /** Extracts MIDI notes directly from Melodyne's ARA pitch analysis onto the track (Pro Tools style!). */
    inline bool extractMidiFromMelodyneClip (te::WaveAudioClip& clip, juce::String* outMsg = nullptr)
    {
       #if TRACKTION_ENABLE_ARA
        if (clip.isUsingARA())
        {
            if (auto proxy = clip.getARAProxy(); proxy != nullptr && proxy->isValid())
            {
                te::araConvertToMIDI (clip);
                if (outMsg != nullptr)
                    *outMsg = "Extracted MIDI notes from Melodyne ARA on '" + clip.getName() + "'";
                return true;
            }
        }
       #endif
        if (outMsg != nullptr)
            *outMsg = "Enable Melodyne ARA on this clip first to extract ARA MIDI.";
        return false;
    }

    /** Pro Tools–style "Melodyne -> Render / Commit": bounces ARA-tuned clip to a clean 24-bit WAV in place! */
    inline bool commitMelodyneClipToAudio (te::Edit& edit, te::WaveAudioClip& clip, juce::String* outMsg = nullptr)
    {
       #if TRACKTION_ENABLE_ARA
        if (! clip.isUsingARA())
        {
            if (outMsg != nullptr) *outMsg = "Melodyne ARA is not active on this clip.";
            return false;
        }
        auto* track = dynamic_cast<te::AudioTrack*> (clip.getTrack());
        if (track == nullptr)
            return false;

        te::hideARAWindow (clip);

        const auto pos = clip.getPosition();
        const auto outDir = edit.getTempDirectory (true);
        outDir.createDirectory();
        const auto safeName = juce::File::createLegalFileName (clip.getName().isNotEmpty() ? clip.getName() : "Clip");
        const auto outWav = outDir.getNonexistentChildFile (safeName + "_MelodyneCommit", ".wav", false);

        juce::BigInteger tracksToRender;
        const auto allTracks = te::getAllTracks (edit);
        const int idx = allTracks.indexOf (track);
        if (idx < 0) return false;
        tracksToRender.setBit (idx);

        const bool rendered = te::Renderer::renderToFile (
            "Committing Melodyne ARA",
            outWav,
            edit,
            { pos.getStart(), pos.getEnd() },
            tracksToRender,
            true,
            false,
            {},
            false);

        if (! rendered || ! outWav.existsAsFile() || outWav.getSize() < 128)
        {
            if (outMsg != nullptr) *outMsg = "Could not commit Melodyne ARA audio.";
            return false;
        }

        clip.setTimeStretchMode (te::TimeStretcher::disabled);
        clip.state.removeProperty (te::IDs::araArchive, nullptr);
        clip.state.removeProperty (te::IDs::araArchiveSourceID, nullptr);
        clip.state.removeProperty (te::IDs::araArchiveModID, nullptr);
        clip.state.removeProperty (te::IDs::araDocumentArchiveID, nullptr);
        clip.getSourceFileReference().setToFile (outWav, te::SourceFileReference::PathStyle::chooseBest, false);
        clip.setOffset (te::TimeDuration::fromSeconds (0.0));
        edit.restartPlayback();

        if (outMsg != nullptr)
            *outMsg = "Committed Melodyne edits to '" + outWav.getFileName() + "' (ARA freed)";
        return true;
       #else
        juce::ignoreUnused (edit, clip);
        if (outMsg != nullptr) *outMsg = "ARA2 is not enabled in this build.";
        return false;
       #endif
    }

    /** Pro Tools–style "Melodyne -> Remove": closes Melodyne & restores untouched original audio! */
    inline bool removeMelodyneFromClip (te::WaveAudioClip& clip, juce::String* outMsg = nullptr)
    {
       #if TRACKTION_ENABLE_ARA
        if (clip.isUsingARA())
        {
            te::hideARAWindow (clip);
            clip.setTimeStretchMode (te::TimeStretcher::disabled);
            clip.state.removeProperty (te::IDs::araArchive, nullptr);
            clip.state.removeProperty (te::IDs::araArchiveSourceID, nullptr);
            clip.state.removeProperty (te::IDs::araArchiveModID, nullptr);
            clip.state.removeProperty (te::IDs::araDocumentArchiveID, nullptr);
            if (outMsg != nullptr)
                *outMsg = "Removed Melodyne ARA from '" + clip.getName() + "' (original audio restored)";
            return true;
        }
       #endif
        if (outMsg != nullptr)
            *outMsg = "Melodyne ARA was not active on this clip.";
        return false;
    }
}
