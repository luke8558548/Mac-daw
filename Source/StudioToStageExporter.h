#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "ArrangementMarkers.h"
#include "GlobalChordTrack.h"
#include "LiveStageRigSerializer.h"
#include "TrackSends.h"
#include "TrackIcons.h"

#include <vector>

namespace te = tracktion;

/**
 * 1-Click "Send Song to Prosody Stage" Bridge:
 *  - Packages the current Prosody Studio session into a ready-to-play Prosody Stage Song folder:
 *      - Tempo, Musical Key, Arrangement Markers (Intro / Verse / Chorus / Bridge)
 *      - Global Chord Track formatted straight into Stage's MD Notes banner!
 *      - Up to 8 Keys/Synth Software Instrument tracks with full VST3/AU plugin state
 *        + smart per-layer FX/DLY/REV routing (Piano & E-Piano REV ON, Pads & Bass REV OFF!)
 *      - Copies backing audio stems cleanly into Stems/ for Stage's live backing-track mixer
 */
namespace StudioToStageExporter
{
    struct ExportResult
    {
        bool ok = false;
        juce::File stageSongDir;
        int keysLayerCount = 0;
        int stemCount = 0;
        int markerCount = 0;
        juce::String summary;
    };

    inline juce::File getDefaultStageSetsRoot()
    {
        auto icloud = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                          .getChildFile ("Library/Mobile Documents/com~apple~CloudDocs/LukeDAW/StageSets");
        if (icloud.getParentDirectory().exists())
        {
            icloud.createDirectory();
            return icloud;
        }
        auto local = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                         .getChildFile ("ProsodyStage/StageSets");
        local.createDirectory();
        return local;
    }

    inline ExportResult exportEditToStagePackage (te::Edit& edit,
                                                  const juce::String& songTitle,
                                                  const juce::String& songKey,
                                                  const juce::File& targetRootOverride = {})
    {
        ExportResult res;
        const juce::String cleanTitle = juce::File::createLegalFileName (songTitle.trim().isNotEmpty() ? songTitle.trim() : "Studio Song");
        const juce::File root = targetRootOverride != juce::File() ? targetRootOverride : getDefaultStageSetsRoot();
        root.createDirectory();

        res.stageSongDir = root.getChildFile (cleanTitle);
        res.stageSongDir.createDirectory();
        auto stemsDir = res.stageSongDir.getChildFile ("Stems");
        stemsDir.createDirectory();

        const double bpm = juce::jmax (20.0, edit.tempoSequence.getBpmAt ({}));
        const auto markers = ArrangementMarkers::loadFromEdit (edit);
        res.markerCount = static_cast<int> (markers.size());

        auto xml = std::make_unique<juce::XmlElement> ("ProsodyStageSong");
        xml->setAttribute ("version", 2);
        xml->setAttribute ("title", songTitle.trim().isNotEmpty() ? songTitle.trim() : cleanTitle);
        xml->setAttribute ("bpm", bpm);
        xml->setAttribute ("key", songKey.isNotEmpty() ? songKey : "G major");
        xml->setAttribute ("mdNotes", GlobalChordTrack::formatChordChartForStage (edit));

        // 1. Export Arrangement Sections
        auto* mkRoot = xml->createNewChildElement ("Sections");
        for (const auto& m : markers)
        {
            auto* me = mkRoot->createNewChildElement ("Section");
            me->setAttribute ("bar", m.bar);
            me->setAttribute ("name", m.name);
            me->setAttribute ("colour", m.colourHex);
        }

        // 2. Capture up to 8 Software Instrument Tracks -> Stage Keys Layers (with smart per-layer FX/DLY/REV!)
        if (auto stagePlugs = LiveStageRigSerializer::captureStudioInstrumentsForStage (edit))
        {
            res.keysLayerCount = stagePlugs->getNumChildElements();
            xml->addChildElement (stagePlugs.release());
        }

        auto* layersEl = xml->createNewChildElement ("StageLayers");
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        int layerSlot = 0;
        for (auto* tr : tracks)
        {
            bool isInst = false;
            for (auto* p : tr->pluginList)
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p); ext != nullptr && ext->desc.isInstrument)
                    { isInst = true; break; }
            if (isInst && layerSlot < 8)
            {
                const auto low = tr->getName().toLowerCase();
                const bool isPadOrBass = low.contains ("pad") || low.contains ("bass") || low.contains ("sub") || low.contains ("808");
                auto* le = layersEl->createNewChildElement ("Layer");
                le->setAttribute ("index", layerSlot);
                le->setAttribute ("name", tr->getName());
                le->setAttribute ("icon", ProsodyTrackIcons::infoFor (ProsodyTrackIcons::resolveIconForTrack (*tr)).key);
                le->setAttribute ("volumeDb", tr->getVolumePlugin() != nullptr ? tr->getVolumePlugin()->getVolumeDb() : 0.0f);
                le->setAttribute ("fxBus", ! isPadOrBass);
                le->setAttribute ("fxDly", ! isPadOrBass && ! low.contains ("ep") && ! low.contains ("rhodes"));
                le->setAttribute ("fxRev", ! isPadOrBass);
                ++layerSlot;
                continue;
            }

            // 3. Copy Audio Stem Clips into Stems/ for Stage backing tracks!
            for (auto* c : tr->getClips())
            {
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    const auto src = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile();
                    if (src.existsAsFile())
                    {
                        const juce::String stemName = juce::File::createLegalFileName (tr->getName())
                                                    + "_" + juce::String (res.stemCount + 1)
                                                    + src.getFileExtension();
                        auto dst = stemsDir.getChildFile (stemName);
                        if (src.copyFileTo (dst))
                            ++res.stemCount;
                        break;
                    }
                }
            }
        }
        layersEl->setAttribute ("activeLayers", juce::jlimit (4, 8, juce::jmax (4, layerSlot)));

        const auto songXmlFile = res.stageSongDir.getChildFile ("stage_song.xml");
        res.ok = xml->writeTo (songXmlFile);
        res.summary = res.ok
            ? ("Sent '" + cleanTitle + "' to Prosody Stage (" + juce::String (res.keysLayerCount) + " Keys layers, "
               + juce::String (res.stemCount) + " audio stems, " + juce::String (res.markerCount) + " sections)!")
            : "Could not write stage_song.xml to StageSets folder.";
        return res;
    }
}
