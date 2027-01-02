#pragma once

#include <JuceHeader.h>
#include "LiveKeysEngine.h"

#include <array>
#include <memory>
#include <vector>

/**
 * Permanent Reusable Library Vault for Prosody Stage:
 *  - ~/Library/Application Support/Prosody/Library/Patches/ (.prosodypatch)
 *  - ~/Library/Application Support/Prosody/Library/Songs/   (.prosodysong)
 *
 * Lets Luke save individual Patches (with full Scene A/B, 4-Layer splits, FX,
 * Drone key, AND full VST3/AU binary plugin preset XML) and complete reusable
 * Songs (Church songs, Band songs, Covers — with BPM, Key, all Patches, and
 * backing track package links) so they can be mixed & matched into ANY Setlist!
 */
namespace StageLibraryVault
{
    struct SavedPatchRecord
    {
        juce::File file;
        juce::String name;
        juce::String category { "Church" }; // Church | Band | 80s / Funk | Piano + Pads | Leads | Custom
        juce::String notes;
        LiveSceneSnapshot sceneA;
        LiveSceneSnapshot sceneB;
        int sceneMode = 0;
        int droneKey = 7;
        std::shared_ptr<juce::XmlElement> pluginsXml; // optional <StagePlugins> full VST3/AU states
    };

    struct SavedSongRecord
    {
        juce::File file;
        juce::String title;
        juce::String category { "Church" }; // Church | Band | Covers | Custom
        double bpm = 120.0;
        juce::String key { "G major" };
        juce::String mdNotes; // Per-song MD cues / chord reminders ("Intro 4x | Drop to piano on Bridge")
        juce::File packageDir;
        bool isBuiltInDemo = true;
        int activePatchIdx = 0;
        std::vector<SavedPatchRecord> patches;
        std::shared_ptr<juce::XmlElement> pluginsXml;
    };

    inline juce::File getVaultRoot()
    {
        auto root = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                        .getChildFile ("Prosody")
                        .getChildFile ("Library");
        root.createDirectory();
        return root;
    }

    inline juce::File getPatchesDir()
    {
        auto d = getVaultRoot().getChildFile ("Patches");
        d.createDirectory();
        return d;
    }

    inline juce::File getSongsDir()
    {
        auto d = getVaultRoot().getChildFile ("Songs");
        d.createDirectory();
        return d;
    }

    inline juce::String sanitiseStem (const juce::String& raw)
    {
        juce::String out;
        for (auto ch : raw.trim())
        {
            if (juce::CharacterFunctions::isLetterOrDigit (ch) || ch == '-' || ch == '_')
                out += ch;
            else if (ch == ' ')
                out += '_';
        }
        return out.isEmpty() ? "Untitled" : out.substring (0, 64);
    }

    inline std::unique_ptr<juce::XmlElement> serialiseScene (const juce::String& tag, const LiveSceneSnapshot& s)
    {
        auto el = std::make_unique<juce::XmlElement> (tag);
        el->setAttribute ("activeLayers", s.activeLayerCount);
        for (int i = 0; i < kMaxStageKeysLayers; ++i)
        {
            const auto& L = s.layers[static_cast<size_t> (i)];
            auto* l = el->createNewChildElement ("Layer");
            l->setAttribute ("idx", i);
            l->setAttribute ("en", L.enabled);
            l->setAttribute ("vol", static_cast<double> (L.volumeDb));
            l->setAttribute ("lo", L.lowNote);
            l->setAttribute ("hi", L.highNote);
            l->setAttribute ("flo", L.fadeLow);
            l->setAttribute ("fhi", L.fadeHigh);
            l->setAttribute ("minV", L.minVel);
            l->setAttribute ("maxV", L.maxVel);
            l->setAttribute ("oct", L.octaveShift);
            l->setAttribute ("expr", L.exprSwell);
            l->setAttribute ("exprMode", L.exprMode);
            l->setAttribute ("fxBus", L.fxBusOn);
            l->setAttribute ("fxDly", L.fxDelayOn);
            l->setAttribute ("fxRev", L.fxReverbOn);
        }
        auto* fx = el->createNewChildElement ("Fx");
        fx->setAttribute ("modOn", s.fx.modOn);           fx->setAttribute ("modType", s.fx.modType);
        fx->setAttribute ("modRate", s.fx.modRate);       fx->setAttribute ("modDepth", s.fx.modDepth);
        fx->setAttribute ("driveOn", s.fx.driveOn);       fx->setAttribute ("driveType", s.fx.driveType);
        fx->setAttribute ("driveAmt", s.fx.driveAmt);     fx->setAttribute ("toneTilt", s.fx.toneTilt);
        fx->setAttribute ("eqOn", s.fx.eqOn);             fx->setAttribute ("eqLow", s.fx.eqLow);
        fx->setAttribute ("eqMid", s.fx.eqMid);           fx->setAttribute ("eqHigh", s.fx.eqHigh);
        fx->setAttribute ("delayOn", s.fx.delayOn);       fx->setAttribute ("delayDiv", s.fx.delayDiv);
        fx->setAttribute ("delayFdbk", s.fx.delayFdbk);   fx->setAttribute ("delayLoPass", s.fx.delayLoPass);
        fx->setAttribute ("delayMix", s.fx.delayMix);
        fx->setAttribute ("reverbOn", s.fx.reverbOn);     fx->setAttribute ("reverbType", s.fx.reverbType);
        fx->setAttribute ("reverbDecay", s.fx.reverbDecay); fx->setAttribute ("reverbHighCut", s.fx.reverbHighCut);
        fx->setAttribute ("reverbMix", s.fx.reverbMix);
        fx->setAttribute ("compOn", s.fx.compOn);         fx->setAttribute ("compAmt", s.fx.compAmt);

        auto* mc = el->createNewChildElement ("Macros");
        for (int i = 0; i < 8; ++i)
            mc->setAttribute ("m" + juce::String (i), static_cast<double> (s.macros[static_cast<size_t> (i)]));
        return el;
    }

    inline LiveSceneSnapshot deserialiseScene (const juce::XmlElement* el)
    {
        LiveSceneSnapshot s;
        if (el == nullptr) return s;
        s.activeLayerCount = juce::jlimit (4, kMaxStageKeysLayers, el->getIntAttribute ("activeLayers", 4));
        for (auto* l : el->getChildWithTagNameIterator ("Layer"))
        {
            const int i = l->getIntAttribute ("idx", -1);
            if (i < 0 || i >= kMaxStageKeysLayers) continue;
            auto& L = s.layers[static_cast<size_t> (i)];
            L.enabled     = l->getBoolAttribute ("en", L.enabled);
            L.volumeDb    = static_cast<float> (l->getDoubleAttribute ("vol", L.volumeDb));
            L.lowNote     = l->getIntAttribute ("lo", L.lowNote);
            L.highNote    = l->getIntAttribute ("hi", L.highNote);
            L.fadeLow     = l->getIntAttribute ("flo", L.fadeLow);
            L.fadeHigh    = l->getIntAttribute ("fhi", L.fadeHigh);
            L.minVel      = l->getIntAttribute ("minV", L.minVel);
            L.maxVel      = l->getIntAttribute ("maxV", L.maxVel);
            L.octaveShift = l->getIntAttribute ("oct", L.octaveShift);
            L.exprSwell   = l->getBoolAttribute ("expr", L.exprSwell);
            L.exprMode    = l->getIntAttribute ("exprMode", L.exprSwell ? 1 : 0);
            L.fxBusOn     = l->getBoolAttribute ("fxBus", (i != 1 && i != 3));
            L.fxDelayOn   = l->getBoolAttribute ("fxDly", (i == 0 || i == 2 || i == 7));
            L.fxReverbOn  = l->getBoolAttribute ("fxRev", (i != 1 && i != 3));
        }
        if (auto* fx = el->getChildByName ("Fx"))
        {
            s.fx.modOn         = fx->getBoolAttribute ("modOn", s.fx.modOn);
            s.fx.modType       = fx->getIntAttribute ("modType", s.fx.modType);
            s.fx.modRate       = static_cast<float> (fx->getDoubleAttribute ("modRate", s.fx.modRate));
            s.fx.modDepth      = static_cast<float> (fx->getDoubleAttribute ("modDepth", s.fx.modDepth));
            s.fx.driveOn       = fx->getBoolAttribute ("driveOn", s.fx.driveOn);
            s.fx.driveType     = fx->getIntAttribute ("driveType", s.fx.driveType);
            s.fx.driveAmt      = static_cast<float> (fx->getDoubleAttribute ("driveAmt", s.fx.driveAmt));
            s.fx.toneTilt      = static_cast<float> (fx->getDoubleAttribute ("toneTilt", s.fx.toneTilt));
            s.fx.eqOn          = fx->getBoolAttribute ("eqOn", s.fx.eqOn);
            s.fx.eqLow         = static_cast<float> (fx->getDoubleAttribute ("eqLow", s.fx.eqLow));
            s.fx.eqMid         = static_cast<float> (fx->getDoubleAttribute ("eqMid", s.fx.eqMid));
            s.fx.eqHigh        = static_cast<float> (fx->getDoubleAttribute ("eqHigh", s.fx.eqHigh));
            s.fx.delayOn       = fx->getBoolAttribute ("delayOn", s.fx.delayOn);
            s.fx.delayDiv      = fx->getIntAttribute ("delayDiv", s.fx.delayDiv);
            s.fx.delayFdbk     = static_cast<float> (fx->getDoubleAttribute ("delayFdbk", s.fx.delayFdbk));
            s.fx.delayLoPass   = static_cast<float> (fx->getDoubleAttribute ("delayLoPass", s.fx.delayLoPass));
            s.fx.delayMix      = static_cast<float> (fx->getDoubleAttribute ("delayMix", s.fx.delayMix));
            s.fx.reverbOn      = fx->getBoolAttribute ("reverbOn", s.fx.reverbOn);
            s.fx.reverbType    = fx->getIntAttribute ("reverbType", s.fx.reverbType);
            s.fx.reverbDecay   = static_cast<float> (fx->getDoubleAttribute ("reverbDecay", s.fx.reverbDecay));
            s.fx.reverbHighCut = static_cast<float> (fx->getDoubleAttribute ("reverbHighCut", s.fx.reverbHighCut));
            s.fx.reverbMix     = static_cast<float> (fx->getDoubleAttribute ("reverbMix", s.fx.reverbMix));
            s.fx.compOn        = fx->getBoolAttribute ("compOn", s.fx.compOn);
            s.fx.compAmt       = static_cast<float> (fx->getDoubleAttribute ("compAmt", s.fx.compAmt));
        }
        if (auto* mc = el->getChildByName ("Macros"))
            for (int i = 0; i < 8; ++i)
                s.macros[static_cast<size_t> (i)] = static_cast<float> (
                    mc->getDoubleAttribute ("m" + juce::String (i), s.macros[static_cast<size_t> (i)]));
        return s;
    }

    inline std::unique_ptr<juce::XmlElement> patchToXml (const SavedPatchRecord& p)
    {
        auto root = std::make_unique<juce::XmlElement> ("ProsodyStagePatch");
        root->setAttribute ("version", 1);
        root->setAttribute ("name", p.name);
        root->setAttribute ("category", p.category.isNotEmpty() ? p.category : "Church");
        root->setAttribute ("notes", p.notes);
        root->setAttribute ("sceneMode", p.sceneMode);
        root->setAttribute ("droneKey", p.droneKey);
        root->addChildElement (serialiseScene ("SceneA", p.sceneA).release());
        root->addChildElement (serialiseScene ("SceneB", p.sceneB).release());
        if (p.pluginsXml != nullptr)
            root->addChildElement (new juce::XmlElement (*p.pluginsXml));
        return root;
    }

    inline bool patchFromXml (const juce::XmlElement& el, SavedPatchRecord& out)
    {
        if (! el.hasTagName ("ProsodyStagePatch") && ! el.hasTagName ("Patch"))
            return false;
        out.name      = el.getStringAttribute ("name", "Untitled Patch");
        out.category  = el.getStringAttribute ("category", "Church");
        out.notes     = el.getStringAttribute ("notes", "");
        out.sceneMode = el.getIntAttribute ("sceneMode", 0);
        out.droneKey  = el.getIntAttribute ("droneKey", 7);
        out.sceneA    = deserialiseScene (el.getChildByName ("SceneA"));
        out.sceneB    = deserialiseScene (el.getChildByName ("SceneB"));
        if (auto* pl = el.getChildByName ("StagePlugins"))
            out.pluginsXml = std::make_shared<juce::XmlElement> (*pl);
        return true;
    }

    inline juce::File savePatchToVault (const SavedPatchRecord& patch, const juce::File& dirOverride = {})
    {
        auto dir = dirOverride.isDirectory() ? dirOverride : getPatchesDir();
        dir.createDirectory();
        auto outFile = dir.getChildFile (sanitiseStem (patch.name) + ".prosodypatch");
        if (auto xml = patchToXml (patch))
            xml->writeTo (outFile);
        return outFile;
    }

    /**
     * Seeds Luke's flagship go-to Prosody Stage patches on first run (never overwrites user edits):
     *  1. Worship Live Set (Sunday Main)
     *  2. Cinematic String Ensemble
     *  3. You Are Faithful — Wah Clav & Synth (101 BPM, built from Luke's Logic session)
     *  4. Smoke & Mirrors — Signature Wah Clav & Grit
     */
    inline void ensureFactoryGoToPatches (const juce::File& dirOverride = {})
    {
        auto dir = dirOverride.isDirectory() ? dirOverride : getPatchesDir();
        dir.createDirectory();

        auto writeIfMissing = [&] (const SavedPatchRecord& rec)
        {
            auto target = dir.getChildFile (sanitiseStem (rec.name) + ".prosodypatch");
            if (! target.existsAsFile())
                savePatchToVault (rec, dir);
        };

        // 1. Worship Live Set (Sunday Main)
        {
            SavedPatchRecord p;
            p.name = "Worship Live Set (Sunday Main)";
            p.category = "Church";
            p.droneKey = 7; // G
            p.notes = "Go-to Sunday worship patch. Scene A: Warm Grand Piano + Expression-Swelled Pad + Sub. "
                      "Scene B: Big Chorus Wall (Piano + Wide Pad + Shimmer Lead + Sub). "
                      "Recommended plugins: Keyscape LA Custom C7 + Analog Lab V Warm Pad + Valhalla Shimmer.";
            p.sceneA.activeLayerCount = 4;
            p.sceneA.layers[0].enabled = true;  p.sceneA.layers[0].volumeDb =  0.0f; p.sceneA.layers[0].fxReverbOn = true;  p.sceneA.layers[0].fxDelayOn = true;
            p.sceneA.layers[1].enabled = true;  p.sceneA.layers[1].volumeDb = -4.5f; p.sceneA.layers[1].exprSwell = true;   p.sceneA.layers[1].exprMode = 1;
            p.sceneA.layers[2].enabled = false; p.sceneA.layers[2].volumeDb = -5.0f;
            p.sceneA.layers[3].enabled = true;  p.sceneA.layers[3].volumeDb = -5.0f; p.sceneA.layers[3].lowNote = 24; p.sceneA.layers[3].highNote = 47;
            p.sceneA.fx.reverbOn = true; p.sceneA.fx.reverbDecay = 0.72f; p.sceneA.fx.reverbMix = 0.42f;
            p.sceneA.fx.delayOn  = true; p.sceneA.fx.delayDiv = 2; p.sceneA.fx.delayMix = 0.22f; p.sceneA.fx.delayFdbk = 0.34f;
            p.sceneA.fx.compOn   = true; p.sceneA.fx.compAmt = 0.38f;

            p.sceneB = p.sceneA;
            p.sceneB.layers[0].volumeDb =  1.2f;
            p.sceneB.layers[1].volumeDb = -1.5f;
            p.sceneB.layers[2].enabled  = true;  p.sceneB.layers[2].volumeDb = -3.0f; p.sceneB.layers[2].lowNote = 48; p.sceneB.layers[2].highNote = 96;
            p.sceneB.layers[3].volumeDb = -2.0f;
            p.sceneB.fx.modOn = true; p.sceneB.fx.modDepth = 0.35f;
            p.sceneB.fx.reverbMix = 0.54f; p.sceneB.fx.delayMix = 0.28f;
            writeIfMissing (p);
        }

        // 2. Cinematic String Ensemble
        {
            SavedPatchRecord p;
            p.name = "Cinematic String Ensemble";
            p.category = "Piano + Pads";
            p.droneKey = 2; // D
            p.notes = "Lush film-score String Ensemble. Scene A: Legato Chamber Strings + Deep Cello/Bass + Air Violins "
                      "(Expression Pedal sweeps full orchestral dynamics). Scene B: Epic Full Orchestra Swell. "
                      "Recommended plugins: Augmented STRINGS / Pocket Strings + SWAM Cello 3 + SWAM Violin 3 + Valhalla VintageVerb.";
            p.sceneA.activeLayerCount = 4;
            p.sceneA.layers[0].enabled = true;  p.sceneA.layers[0].volumeDb = -1.0f; p.sceneA.layers[0].exprSwell = true; p.sceneA.layers[0].exprMode = 1;
            p.sceneA.layers[1].enabled = true;  p.sceneA.layers[1].volumeDb = -2.5f; p.sceneA.layers[1].lowNote = 24; p.sceneA.layers[1].highNote = 55; p.sceneA.layers[1].exprSwell = true; p.sceneA.layers[1].exprMode = 1;
            p.sceneA.layers[2].enabled = true;  p.sceneA.layers[2].volumeDb = -6.0f; p.sceneA.layers[2].lowNote = 60; p.sceneA.layers[2].highNote = 108; p.sceneA.layers[2].octaveShift = 1; p.sceneA.layers[2].exprSwell = true; p.sceneA.layers[2].exprMode = 1;
            p.sceneA.layers[3].enabled = false; p.sceneA.layers[3].volumeDb = -4.0f;
            p.sceneA.fx.eqOn = true; p.sceneA.fx.eqLow = 2.5f; p.sceneA.fx.eqHigh = 1.8f;
            p.sceneA.fx.reverbOn = true; p.sceneA.fx.reverbType = 1; p.sceneA.fx.reverbDecay = 0.80f; p.sceneA.fx.reverbMix = 0.48f;
            p.sceneA.fx.delayOn = false;

            p.sceneB = p.sceneA;
            p.sceneB.layers[0].volumeDb =  0.5f;
            p.sceneB.layers[1].volumeDb = -0.5f;
            p.sceneB.layers[2].volumeDb = -2.5f;
            p.sceneB.layers[3].enabled  = true; p.sceneB.layers[3].volumeDb = -3.0f;
            p.sceneB.fx.reverbMix = 0.62f; p.sceneB.fx.compOn = true; p.sceneB.fx.compAmt = 0.32f;
            writeIfMissing (p);
        }

        // 3. You Are Faithful — Wah Clav & Synth (101 BPM, from Luke's Logic session)
        {
            SavedPatchRecord p;
            p.name = "You Are Faithful — Wah Clav & Synth";
            p.category = "Band";
            p.droneKey = 0; // C
            p.notes = "Built from Luke's 'You Are Faithful' Logic session (101 BPM). Scene A: Signature crunchy Funk Wah Clav "
                      "+ tight Synth Bass split (C1-B2). Scene B: Adds soaring Synths Lead & Vocoder Pad stack for Chorus! "
                      "Recommended plugins: Arturia Clavinet V + Soundtoys FilterFreak1 (Envelope Wah) + Analog Lab V.";
            p.sceneA.activeLayerCount = 4;
            p.sceneA.layers[0].enabled = true;  p.sceneA.layers[0].volumeDb =  0.5f; p.sceneA.layers[0].fxBusOn = true; p.sceneA.layers[0].fxDelayOn = true; p.sceneA.layers[0].fxReverbOn = true;
            p.sceneA.layers[1].enabled = false; p.sceneA.layers[1].volumeDb = -4.0f;
            p.sceneA.layers[2].enabled = false; p.sceneA.layers[2].volumeDb = -1.0f; p.sceneA.layers[2].lowNote = 48; p.sceneA.layers[2].highNote = 108;
            p.sceneA.layers[3].enabled = true;  p.sceneA.layers[3].volumeDb = -2.0f; p.sceneA.layers[3].lowNote = 24; p.sceneA.layers[3].highNote = 47;
            p.sceneA.fx.modOn = true; p.sceneA.fx.modType = 2; p.sceneA.fx.modRate = 0.52f; p.sceneA.fx.modDepth = 0.72f; // Funky Auto-Wah / Phaser
            p.sceneA.fx.driveOn = true; p.sceneA.fx.driveAmt = 0.46f;
            p.sceneA.fx.eqOn = true; p.sceneA.fx.eqMid = 3.5f; p.sceneA.fx.eqHigh = 2.0f;
            p.sceneA.fx.delayOn = true; p.sceneA.fx.delayDiv = 1; p.sceneA.fx.delayMix = 0.18f; p.sceneA.fx.delayFdbk = 0.24f;
            p.sceneA.fx.reverbOn = true; p.sceneA.fx.reverbDecay = 0.35f; p.sceneA.fx.reverbMix = 0.16f;
            p.sceneA.fx.compOn = true; p.sceneA.fx.compAmt = 0.65f;

            p.sceneB = p.sceneA;
            p.sceneB.layers[0].volumeDb = -1.0f;
            p.sceneB.layers[1].enabled  = true; p.sceneB.layers[1].volumeDb = -4.0f;
            p.sceneB.layers[2].enabled  = true; p.sceneB.layers[2].volumeDb =  0.5f;
            p.sceneB.fx.delayMix = 0.30f; p.sceneB.fx.reverbMix = 0.26f;
            writeIfMissing (p);
        }

        // 4. Smoke & Mirrors — Signature Wah Clav & Grit
        {
            SavedPatchRecord p;
            p.name = "Smoke & Mirrors — Signature Wah Clav";
            p.category = "80s / Funk";
            p.droneKey = 4; // E
            p.notes = "Luke's signature Wah Clav live patch. Scene A: Percussive Envelope-Wah Clavinet layered with warm "
                      "Stage-73 EP body. Scene B: Overdriven Wah Clav Lead + gritty B-3 Organ + Sub punch! "
                      "Recommended plugins: Arturia Clavinet V + FilterFreak1/2 (Auto-Wah) + Stage-73 V2 + B-3 V2.";
            p.sceneA.activeLayerCount = 4;
            p.sceneA.layers[0].enabled = true;  p.sceneA.layers[0].volumeDb =  0.5f; p.sceneA.layers[0].fxBusOn = true;
            p.sceneA.layers[1].enabled = true;  p.sceneA.layers[1].volumeDb = -6.5f;
            p.sceneA.layers[2].enabled = false; p.sceneA.layers[2].volumeDb = -3.0f;
            p.sceneA.layers[3].enabled = false; p.sceneA.layers[3].volumeDb = -3.5f; p.sceneA.layers[3].lowNote = 24; p.sceneA.layers[3].highNote = 47;
            p.sceneA.fx.modOn = true; p.sceneA.fx.modType = 2; p.sceneA.fx.modRate = 0.58f; p.sceneA.fx.modDepth = 0.78f;
            p.sceneA.fx.driveOn = true; p.sceneA.fx.driveAmt = 0.54f;
            p.sceneA.fx.eqOn = true; p.sceneA.fx.eqMid = 4.2f; p.sceneA.fx.eqHigh = 2.4f;
            p.sceneA.fx.reverbOn = true; p.sceneA.fx.reverbDecay = 0.30f; p.sceneA.fx.reverbMix = 0.14f;
            p.sceneA.fx.compOn = true; p.sceneA.fx.compAmt = 0.72f;

            p.sceneB = p.sceneA;
            p.sceneB.layers[2].enabled = true; p.sceneB.layers[2].volumeDb = -2.5f;
            p.sceneB.layers[3].enabled = true; p.sceneB.layers[3].volumeDb = -3.0f;
            p.sceneB.fx.driveAmt = 0.68f; p.sceneB.fx.delayOn = true; p.sceneB.fx.delayMix = 0.22f;
            writeIfMissing (p);
        }
    }

    inline std::vector<SavedPatchRecord> listPatches (const juce::String& categoryFilter = {},
                                                      const juce::File& dirOverride = {})
    {
        if (! dirOverride.isDirectory())
            ensureFactoryGoToPatches();
        std::vector<SavedPatchRecord> res;
        auto dir = dirOverride.isDirectory() ? dirOverride : getPatchesDir();
        if (! dir.isDirectory()) return res;

        juce::Array<juce::File> files;
        dir.findChildFiles (files, juce::File::findFiles, false, "*.prosodypatch");
        files.sort();
        for (const auto& f : files)
        {
            if (auto xml = juce::XmlDocument::parse (f))
            {
                SavedPatchRecord rec;
                rec.file = f;
                if (patchFromXml (*xml, rec))
                {
                    if (categoryFilter.isEmpty() || categoryFilter.equalsIgnoreCase ("All")
                        || rec.category.equalsIgnoreCase (categoryFilter))
                        res.push_back (std::move (rec));
                }
            }
        }
        return res;
    }

    inline juce::File saveSongToVault (const SavedSongRecord& song, const juce::File& dirOverride = {})
    {
        auto dir = dirOverride.isDirectory() ? dirOverride : getSongsDir();
        dir.createDirectory();
        auto outFile = dir.getChildFile (sanitiseStem (song.title) + ".prosodysong");

        auto root = std::make_unique<juce::XmlElement> ("ProsodyStageSong");
        root->setAttribute ("version", 1);
        root->setAttribute ("title", song.title);
        root->setAttribute ("category", song.category.isNotEmpty() ? song.category : "Church");
        root->setAttribute ("bpm", song.bpm);
        root->setAttribute ("key", song.key);
        root->setAttribute ("mdNotes", song.mdNotes);
        root->setAttribute ("pkg", song.packageDir.getFullPathName());
        root->setAttribute ("demo", song.isBuiltInDemo);
        root->setAttribute ("activePatch", song.activePatchIdx);
        for (const auto& p : song.patches)
            if (auto px = patchToXml (p))
                root->addChildElement (px.release());
        if (song.pluginsXml != nullptr)
            root->addChildElement (new juce::XmlElement (*song.pluginsXml));

        root->writeTo (outFile);
        return outFile;
    }

    inline bool loadSongFromFile (const juce::File& f, SavedSongRecord& out)
    {
        auto xml = juce::XmlDocument::parse (f);
        if (xml == nullptr || ! xml->hasTagName ("ProsodyStageSong"))
            return false;
        out.file          = f;
        out.title         = xml->getStringAttribute ("title", f.getFileNameWithoutExtension());
        out.category      = xml->getStringAttribute ("category", "Church");
        out.bpm           = xml->getDoubleAttribute ("bpm", 120.0);
        out.key           = xml->getStringAttribute ("key", "G major");
        out.mdNotes       = xml->getStringAttribute ("mdNotes", "");
        out.packageDir    = juce::File (xml->getStringAttribute ("pkg"));
        out.isBuiltInDemo = xml->getBoolAttribute ("demo", ! out.packageDir.isDirectory());
        out.activePatchIdx = xml->getIntAttribute ("activePatch", 0);
        out.patches.clear();
        for (auto* pe : xml->getChildWithTagNameIterator ("ProsodyStagePatch"))
        {
            SavedPatchRecord p;
            if (patchFromXml (*pe, p))
                out.patches.push_back (std::move (p));
        }
        if (auto* pl = xml->getChildByName ("StagePlugins"))
            out.pluginsXml = std::make_shared<juce::XmlElement> (*pl);
        return true;
    }

    inline std::vector<SavedSongRecord> listSongs (const juce::String& categoryFilter = {},
                                                   const juce::File& dirOverride = {})
    {
        std::vector<SavedSongRecord> res;
        auto dir = dirOverride.isDirectory() ? dirOverride : getSongsDir();
        if (! dir.isDirectory()) return res;

        juce::Array<juce::File> files;
        dir.findChildFiles (files, juce::File::findFiles, false, "*.prosodysong");
        files.sort();
        for (const auto& f : files)
        {
            SavedSongRecord rec;
            if (loadSongFromFile (f, rec))
            {
                if (categoryFilter.isEmpty() || categoryFilter.equalsIgnoreCase ("All")
                    || rec.category.equalsIgnoreCase (categoryFilter))
                    res.push_back (std::move (rec));
            }
        }
        return res;
    }

    /**
     * 1-Click Sunday Setlist & Patch Cue Sheet Exporter:
     * Generates a crisp, print- & AirDrop-friendly HTML cue sheet showing song order,
     * Keys, BPMs, Patch sequences & per-song MD Chord/Arrangement Notes!
     */
    inline bool exportSundayCueSheetHtml (const std::vector<SavedSongRecord>& setlistSongs,
                                          const juce::File& outFile,
                                          const juce::String& setTitle = "Sunday Live Setlist")
    {
        auto esc = [] (const juce::String& s)
        {
            return s.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;").replace ("\n", "<br>");
        };

        juce::String html;
        html << "<!doctype html><html><head><meta charset='utf-8'><title>" << esc (setTitle) << "</title>"
             << "<style>"
             << "body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;background:#111715;color:#eef2ec;margin:28px auto;max-width:860px;padding:0 18px;}"
             << "h1{color:#e0a44c;margin-bottom:4px;letter-spacing:0.5px;} .sub{color:#9ab0a4;font-size:13px;margin-bottom:22px;}"
             << ".song{background:#18211e;border:1px solid #2e4038;border-radius:10px;padding:14px 18px;margin-bottom:14px;page-break-inside:avoid;}"
             << ".hdr{display:flex;justify-content:space-between;align-items:baseline;border-bottom:1px solid #2a3a33;padding-bottom:6px;margin-bottom:8px;}"
             << ".title{font-size:18px;font-weight:700;color:#fff;} .meta{font-family:monospace;color:#6ad8ff;font-size:13px;}"
             << ".patches{display:flex;flex-wrap:wrap;gap:6px;margin:8px 0;}"
             << ".pill{background:#1e3642;border:1px solid #48a9c8;color:#d6f4ff;border-radius:6px;padding:3px 9px;font-size:12px;}"
             << ".notes{background:#131b18;border-left:3px solid #e0a44c;padding:8px 10px;margin-top:8px;font-size:13px;color:#dfe7de;}"
             << "@media print{body{background:#fff;color:#111;} .song{background:#fff;border-color:#ccc;} .title{color:#000;} .meta{color:#15587a;} .pill{background:#eef7fb;color:#111;border-color:#77b;} .notes{background:#faf8f2;color:#222;}}"
             << "</style></head><body>";

        html << "<h1>" << esc (setTitle) << "</h1>"
             << "<div class='sub'>Generated by Prosody Stage  |  " << juce::Time::getCurrentTime().toString (true, false)
             << "  |  " << juce::String (static_cast<int> (setlistSongs.size())) << " Song(s)</div>";

        for (size_t i = 0; i < setlistSongs.size(); ++i)
        {
            const auto& s = setlistSongs[i];
            html << "<div class='song'><div class='hdr'><div class='title'>"
                 << juce::String (static_cast<int> (i + 1)) << ". " << esc (s.title) << "</div>"
                 << "<div class='meta'>" << juce::String (s.bpm, 0) << " BPM  |  Key of " << esc (s.key) << "</div></div>";
            if (! s.patches.empty())
            {
                html << "<div class='patches'>";
                for (const auto& p : s.patches)
                    html << "<span class='pill'>" << esc (p.name) << "</span>";
                html << "</div>";
            }
            if (s.mdNotes.trim().isNotEmpty())
                html << "<div class='notes'><b>MD / Chord Cues:</b> " << esc (s.mdNotes.trim()) << "</div>";
            html << "</div>";
        }
        html << "</body></html>";
        return outFile.replaceWithText (html);
    }

    /** D3: Rolling Crash-Safe Setlist Backup Directory (keeps last 10 timestamped snapshots). */
    inline juce::File getStageBackupsDir (const juce::File& rootOverride = {})
    {
        auto d = rootOverride.isDirectory()
                     ? rootOverride.getChildFile ("StageBackups")
                     : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                           .getChildFile ("TabLogicDAW").getChildFile ("StageBackups");
        d.createDirectory();
        return d;
    }

    inline juce::File saveRollingSetlistBackup (const juce::XmlElement& setlistXml,
                                                const juce::String& setTitle = "SundaySetlist",
                                                int maxKeep = 10,
                                                const juce::File& rootOverride = {})
    {
        auto dir = getStageBackupsDir (rootOverride);
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S");
        auto out = dir.getChildFile (sanitiseStem (setTitle) + "_" + stamp + ".prosodystage");
        setlistXml.writeTo (out);

        juce::Array<juce::File> all;
        dir.findChildFiles (all, juce::File::findFiles, false, "*.prosodystage");
        all.sort();
        while (all.size() > maxKeep)
        {
            all[0].deleteFile();
            all.remove (0);
        }
        return out;
    }

    inline juce::Array<juce::File> listSetlistBackups (const juce::File& rootOverride = {})
    {
        auto dir = getStageBackupsDir (rootOverride);
        juce::Array<juce::File> files;
        dir.findChildFiles (files, juce::File::findFiles, false, "*.prosodystage");
        files.sort();
        for (int i = 0; i < files.size() / 2; ++i)
            files.swap (i, files.size() - 1 - i);
        return files;
    }

    /**
     * D3: Portable Sunday Setlist Backup Bundle Exporter:
     * Writes setlist XML + printable HTML MD Cue Sheet + MIDI controller maps + manifest.json into `destDir`.
     */
    inline bool exportSundaySetlistBundle (const juce::XmlElement& setlistXml,
                                           const std::vector<SavedSongRecord>& songs,
                                           const juce::File& destDir,
                                           const juce::String& setTitle = "Sunday Live Setlist",
                                           juce::String* outSummary = nullptr)
    {
        destDir.createDirectory();
        auto xmlFile = destDir.getChildFile (sanitiseStem (setTitle) + ".prosodystage");
        const bool xmlOk = setlistXml.writeTo (xmlFile);

        auto cueFile = destDir.getChildFile (sanitiseStem (setTitle) + "_Cue_Sheet.html");
        const bool cueOk = exportSundayCueSheetHtml (songs, cueFile, setTitle);

        // Copy live MIDI controller mappings if present
        auto midiSrc = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                           .getChildFile ("TabLogicDAW").getChildFile ("stage_midi_mappings.xml");
        if (midiSrc.existsAsFile())
            midiSrc.copyFileTo (destDir.getChildFile ("stage_midi_mappings.xml"));

        auto* manifest = new juce::DynamicObject();
        manifest->setProperty ("app", "Prosody Stage");
        manifest->setProperty ("bundleVersion", 1);
        manifest->setProperty ("setTitle", setTitle);
        manifest->setProperty ("exportedAt", juce::Time::getCurrentTime().toISO8601 (true));
        manifest->setProperty ("songCount", static_cast<int> (songs.size()));
        destDir.getChildFile ("manifest.json").replaceWithText (juce::JSON::toString (juce::var (manifest), true));

        if (outSummary != nullptr)
            *outSummary = "Exported Sunday Bundle (" + juce::String (static_cast<int> (songs.size()))
                          + " songs + Cue Sheet + MIDI Maps) -> " + destDir.getFileName();
        return xmlOk && cueOk;
    }
}
