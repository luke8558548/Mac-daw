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
        for (int i = 0; i < 4; ++i)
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
        for (auto* l : el->getChildWithTagNameIterator ("Layer"))
        {
            const int i = l->getIntAttribute ("idx", -1);
            if (i < 0 || i >= 4) continue;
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

    inline std::vector<SavedPatchRecord> listPatches (const juce::String& categoryFilter = {},
                                                      const juce::File& dirOverride = {})
    {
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
}
