#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "EqWindow.h"
#include "TrackSends.h"
#include "MidiFxPlugin.h"
#include "PluginSlotMenu.h"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace te = tracktion;

/**
 * Logic Pro-style Channel Strip Settings (.tlcst) Save, Load, Browse, Copy/Paste & Delete manager.
 *
 * Captures and restores a complete channel strip losslessly:
 *  - Instrument plugin (VST3 / AU) + full flushed plugin preset state + bypass state
 *  - All Audio FX plugins in exact signal-chain order + full flushed XML states + bypass states
 *  - Track MIDI FX (Arpeggiator / Chord Trigger / Transposer / etc.)
 *  - 7-Band Revamp EQ state
 *  - Bus Sends (Slots 1 & 2, auto-creating Aux Buses if needed) & Output Bus routing
 *  - Track Volume (dB) & Pan
 *
 * Stored as human-readable .tlcst XML files in:
 *   ~/Library/Mobile Documents/com~apple~CloudDocs/LukeDAW/ChannelStripPresets/
 * (falling back to ~/Library/Application Support/TabLogicDAW/ChannelStripPresets/ if iCloud Drive is absent).
 */
namespace TabLogicChannelStripPresets
{
    struct PresetEntry
    {
        juce::File file;
        juce::String name;
        juce::String category;
        int pluginCount = 0;
    };

    inline juce::File getPresetsDirectory()
    {
        auto icloudRoot = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                              .getChildFile ("Library/Mobile Documents/com~apple~CloudDocs/LukeDAW");
        juce::File baseDir = icloudRoot.isDirectory()
                                 ? icloudRoot.getChildFile ("ChannelStripPresets")
                                 : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                       .getChildFile ("TabLogicDAW/ChannelStripPresets");
        baseDir.createDirectory();
        return baseDir;
    }

    inline juce::StringArray getDefaultCategories()
    {
        return { "User", "Keys", "Vocals", "Drums", "Bass", "Guitars", "Synths", "Mix Bus" };
    }

    inline juce::String sanitizeFileName (const juce::String& raw)
    {
        juce::String cleaned = juce::File::createLegalFileName (raw.trim());
        cleaned = cleaned.replaceCharacter ('/', '_').replaceCharacter (':', '_');
        if (cleaned.isEmpty())
            cleaned = "Untitled Preset";
        return cleaned;
    }

    /** Captures a full lossless snapshot of an AudioTrack's channel strip into XML. */
    inline std::unique_ptr<juce::XmlElement> captureTrackToXml (te::AudioTrack& track,
                                                                const juce::String& presetName,
                                                                const juce::String& category = "User")
    {
        auto root = std::make_unique<juce::XmlElement> ("ChannelStripPreset");
        root->setAttribute ("version", 1);
        root->setAttribute ("name", presetName.isNotEmpty() ? presetName : track.getName());
        root->setAttribute ("category", category.isNotEmpty() ? category : "User");
        root->setAttribute ("trackKind", track.state.getProperty ("trackKind", "instrument").toString());
        root->setAttribute ("savedAt", juce::Time::getCurrentTime().toISO8601 (true));

        double volDb = 0.0;
        double pan   = 0.0;
        if (auto* vp = track.getVolumePlugin())
        {
            volDb = vp->getVolumeDb();
            pan   = vp->getPan();
        }
        root->setAttribute ("volumeDb", volDb);
        root->setAttribute ("pan", pan);
        root->setAttribute ("outputBusIndex", TrackSendsState::getTrackOutputBusIndex (track));

        // 1. 7-Band Revamp EQ
        auto* eqEl = root->createNewChildElement ("RevampEq");
        const auto eq = RevampEqState::loadFromTrack (track);
        eqEl->setAttribute ("json", juce::JSON::toString (eq.toJson(), true));

        // 2. Bus Sends
        auto* sendsEl = root->createNewChildElement ("Sends");
        const auto sends = TrackSendsState::loadFromTrack (track);
        for (int i = 0; i < 2; ++i)
        {
            const auto& sl = sends.slots[static_cast<size_t> (i)];
            auto* slotEl = sendsEl->createNewChildElement ("Slot");
            slotEl->setAttribute ("index", i);
            slotEl->setAttribute ("busIndex", sl.busIndex);
            slotEl->setAttribute ("busName", sl.busName);
            slotEl->setAttribute ("gainDb", sl.gainDb);
            slotEl->setAttribute ("enabled", sl.enabled);
        }

        // 3. MIDI FX (if present)
        if (auto* mfx = TabLogicMidiFx::getTrackMidiFx (track))
        {
            auto* mfxEl = root->createNewChildElement ("MidiFx");
            mfxEl->setAttribute ("enabled", mfx->isEnabled());
            if (auto stateXml = mfx->state.createXml())
                mfxEl->addChildElement (stateXml.release());
        }

        // 4. All External Plugins (Instrument + Audio FX in exact signal-chain order)
        auto* pluginsEl = root->createNewChildElement ("Plugins");
        int extCount = 0;
        for (auto* p : track.pluginList)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            {
                ext->flushPluginStateToValueTree();
                auto* plugEl = pluginsEl->createNewChildElement ("Plugin");
                plugEl->setAttribute ("name", ext->desc.name);
                plugEl->setAttribute ("format", ext->desc.pluginFormatName);
                plugEl->setAttribute ("manufacturer", ext->desc.manufacturerName);
                plugEl->setAttribute ("fileOrIdentifier", ext->desc.fileOrIdentifier);
                plugEl->setAttribute ("uniqueId", ext->desc.uniqueId);
                plugEl->setAttribute ("isInstrument", ext->desc.isInstrument);
                plugEl->setAttribute ("enabled", ext->isEnabled());

                if (auto stateXml = ext->state.createXml())
                {
                    auto* wrap = plugEl->createNewChildElement ("PluginState");
                    wrap->addChildElement (stateXml.release());
                }
                ++extCount;
            }
        }
        root->setAttribute ("pluginCount", extCount);
        return root;
    }

    inline bool saveTrackPresetToFile (te::AudioTrack& track,
                                       const juce::File& targetFile,
                                       const juce::String& presetName,
                                       const juce::String& category = "User")
    {
        targetFile.getParentDirectory().createDirectory();
        auto xml = captureTrackToXml (track, presetName, category);
        if (xml == nullptr)
            return false;
        return xml->writeTo (targetFile);
    }

    inline bool findMatchingPluginDescription (te::Engine& engine,
                                               const juce::XmlElement& plugEl,
                                               juce::PluginDescription& outDesc)
    {
        const auto name   = plugEl.getStringAttribute ("name");
        const auto fmt    = plugEl.getStringAttribute ("format");
        const auto fileId = plugEl.getStringAttribute ("fileOrIdentifier");
        const bool isInst = plugEl.getBoolAttribute ("isInstrument", false);
        const auto types  = engine.getPluginManager().knownPluginList.getTypes();

        // Pass 1: exact fileOrIdentifier + format match
        if (fileId.isNotEmpty())
        {
            for (const auto& d : types)
                if (d.fileOrIdentifier == fileId && d.pluginFormatName == fmt)
                {
                    outDesc = d;
                    return true;
                }
        }

        // Pass 2: exact name + format + instrument flag
        for (const auto& d : types)
            if (d.name.equalsIgnoreCase (name) && d.pluginFormatName == fmt && d.isInstrument == isInst)
            {
                outDesc = d;
                return true;
            }

        // Pass 3: exact name (prefer VST3)
        bool found = false;
        for (const auto& d : types)
        {
            if (! d.name.equalsIgnoreCase (name))
                continue;
            if (! found || d.pluginFormatName == "VST3")
            {
                outDesc = d;
                found = true;
                if (d.pluginFormatName == "VST3")
                    break;
            }
        }
        return found;
    }

    /** Restores a full Channel Strip Preset XML onto an AudioTrack. */
    inline bool applyXmlToTrack (te::Edit& edit,
                                 te::AudioTrack& track,
                                 const juce::XmlElement& root,
                                 juce::String* outSummary = nullptr)
    {
        if (! root.hasTagName ("ChannelStripPreset"))
        {
            if (outSummary) *outSummary = "Invalid channel strip preset file.";
            return false;
        }

        // 1. Remove existing ExternalPlugins & MIDI FX cleanly (keep Volume, Meter, AuxSend intact)
        for (int i = track.pluginList.size(); --i >= 0;)
        {
            auto* p = track.pluginList[i];
            if (dynamic_cast<te::ExternalPlugin*> (p) != nullptr
                || dynamic_cast<TabLogicMidiFxPlugin*> (p) != nullptr)
            {
                p->deleteFromParent();
            }
        }

        // 2. Restore MIDI FX (if saved)
        if (auto* mfxEl = root.getChildByName ("MidiFx"))
        {
            if (auto* mfx = TabLogicMidiFx::ensureTrackMidiFx (edit, track))
            {
                if (auto* innerXml = mfxEl->getFirstChildElement())
                {
                    auto vt = juce::ValueTree::fromXml (*innerXml);
                    if (vt.isValid())
                        for (int pi = 0; pi < vt.getNumProperties(); ++pi)
                        {
                            const auto propId = vt.getPropertyName (pi);
                            if (propId.toString() != "id")
                                mfx->state.setProperty (propId, vt.getProperty (propId), nullptr);
                        }
                }
                mfx->setEnabled (mfxEl->getBoolAttribute ("enabled", true));
            }
        }

        // 3. Restore Instrument + Audio FX plugins in exact signal-chain order before VolumeAndPanPlugin
        int loadedPlugins = 0;
        juce::StringArray missingPlugins;

        if (auto* pluginsEl = root.getChildByName ("Plugins"))
        {
            for (auto* plugEl : pluginsEl->getChildWithTagNameIterator ("Plugin"))
            {
                juce::PluginDescription match;
                if (! findMatchingPluginDescription (edit.engine, *plugEl, match))
                {
                    missingPlugins.add (plugEl->getStringAttribute ("name"));
                    continue;
                }

                auto created = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, match);
                auto* ext = dynamic_cast<te::ExternalPlugin*> (created.get());
                if (ext == nullptr)
                {
                    missingPlugins.add (match.name);
                    continue;
                }

                int insertAt = track.pluginList.size();
                if (auto* vp = track.getVolumePlugin())
                {
                    const int vIdx = track.pluginList.indexOf (vp);
                    if (vIdx >= 0) insertAt = vIdx;
                }
                edit.getUndoManager().beginNewTransaction ("Load Channel Strip Preset");
                track.pluginList.insertPlugin (*created, insertAt, nullptr);

                if (auto* stateWrap = plugEl->getChildByName ("PluginState"))
                {
                    if (auto* stateXml = stateWrap->getFirstChildElement())
                    {
                        auto vt = juce::ValueTree::fromXml (*stateXml);
                        if (vt.isValid())
                            ext->restorePluginStateFromValueTree (vt);
                    }
                }

                ext->setEnabled (plugEl->getBoolAttribute ("enabled", true));
                ++loadedPlugins;
            }
        }

        // 4. Restore 7-Band Revamp EQ
        if (auto* eqEl = root.getChildByName ("RevampEq"))
        {
            const auto eqJson = juce::JSON::parse (eqEl->getStringAttribute ("json"));
            if (! eqJson.isVoid())
                RevampEqState::saveToTrack (track, RevampEqState::fromJson (eqJson));
        }

        // 5. Restore Bus Sends (Slots 1 & 2)
        if (auto* sendsEl = root.getChildByName ("Sends"))
        {
            TrackSendsState sends;
            for (auto* slotEl : sendsEl->getChildWithTagNameIterator ("Slot"))
            {
                const int idx = slotEl->getIntAttribute ("index", -1);
                if (idx >= 0 && idx < 2)
                {
                    auto& sl = sends.slots[static_cast<size_t> (idx)];
                    sl.busIndex = slotEl->getIntAttribute ("busIndex", -1);
                    sl.busName  = slotEl->getStringAttribute ("busName");
                    sl.gainDb   = slotEl->getDoubleAttribute ("gainDb", -60.0);
                    sl.enabled  = slotEl->getBoolAttribute ("enabled", false);
                }
            }
            TrackSendsState::saveToTrack (track, sends);
        }

        // 6. Restore Output Bus Routing, Volume & Pan
        if (! TrackSendsState::isAuxBusTrack (track))
        {
            const int outBus = root.getIntAttribute ("outputBusIndex", -1);
            TrackSendsState::setTrackOutputBus (edit, track, outBus);
        }

        if (auto* vp = track.getVolumePlugin())
        {
            vp->setVolumeDb (static_cast<float> (juce::jlimit (-60.0, 6.0, root.getDoubleAttribute ("volumeDb", 0.0))));
            vp->setPan (static_cast<float> (juce::jlimit (-1.0, 1.0, root.getDoubleAttribute ("pan", 0.0))));
        }

        edit.getTransport().ensureContextAllocated();
        edit.restartPlayback();

        if (outSummary != nullptr)
        {
            const auto nm = root.getStringAttribute ("name", "Preset");
            juce::String msg = "Loaded preset '" + nm + "' (" + juce::String (loadedPlugins) + " plugin"
                             + (loadedPlugins == 1 ? "" : "s") + ")";
            if (! missingPlugins.isEmpty())
                msg += " - missing: " + missingPlugins.joinIntoString (", ");
            *outSummary = msg;
        }
        return true;
    }

    inline bool loadTrackPresetFromFile (te::Edit& edit,
                                         te::AudioTrack& track,
                                         const juce::File& file,
                                         juce::String* outSummary = nullptr)
    {
        if (! file.existsAsFile())
        {
            if (outSummary) *outSummary = "Preset file not found.";
            return false;
        }
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr)
        {
            if (outSummary) *outSummary = "Could not parse preset XML: " + file.getFileName();
            return false;
        }
        return applyXmlToTrack (edit, track, *xml, outSummary);
    }

    /** Scans the presets directory recursively for all saved .tlcst channel strip presets. */
    inline std::vector<PresetEntry> listSavedPresets()
    {
        std::vector<PresetEntry> entries;
        const auto rootDir = getPresetsDirectory();
        if (! rootDir.isDirectory())
            return entries;

        juce::Array<juce::File> files;
        rootDir.findChildFiles (files, juce::File::findFiles, true, "*.tlcst");

        for (const auto& f : files)
        {
            PresetEntry e;
            e.file = f;
            e.name = f.getFileNameWithoutExtension();
            const auto relParent = f.getParentDirectory().getRelativePathFrom (rootDir);
            e.category = (relParent == "." || relParent.isEmpty()) ? "User" : relParent;

            if (auto xml = juce::XmlDocument::parse (f))
            {
                const auto xmlName = xml->getStringAttribute ("name");
                const auto xmlCat  = xml->getStringAttribute ("category");
                if (xmlName.isNotEmpty()) e.name = xmlName;
                if (xmlCat.isNotEmpty())  e.category = xmlCat;
                e.pluginCount = xml->getIntAttribute ("pluginCount", 0);
            }
            entries.push_back (std::move (e));
        }

        std::sort (entries.begin(), entries.end(), [] (const PresetEntry& a, const PresetEntry& b)
        {
            if (a.category != b.category)
            {
                if (a.category == "User") return true;
                if (b.category == "User") return false;
                return a.category.compareIgnoreCase (b.category) < 0;
            }
            return a.name.compareIgnoreCase (b.name) < 0;
        });

        return entries;
    }

    //==========================================================================
    // Session Clipboard for instant Copy / Paste Channel Strip Setting
    inline std::unique_ptr<juce::XmlElement>& getClipboardStorage()
    {
        static std::unique_ptr<juce::XmlElement> clip;
        return clip;
    }

    inline bool hasClipboard()
    {
        return getClipboardStorage() != nullptr;
    }

    inline void copyTrackToClipboard (te::AudioTrack& track)
    {
        getClipboardStorage() = captureTrackToXml (track, track.getName(), "Clipboard");
    }

    inline bool pasteClipboardToTrack (te::Edit& edit, te::AudioTrack& track, juce::String* outSummary = nullptr)
    {
        auto& clip = getClipboardStorage();
        if (clip == nullptr)
            return false;
        return applyXmlToTrack (edit, track, *clip, outSummary);
    }

    //==========================================================================
    // Interactive Save Dialog + Native FileChooser Load / Export Helpers
    inline void showSavePresetDialog (te::AudioTrack& track,
                                      std::function<void (const juce::String& statusMsg)> onFinished = {})
    {
        auto safeTrack = te::AudioTrack::Ptr (&track);
        auto* aw = new juce::AlertWindow ("Save Channel Strip Preset",
                                          "Saves Instrument, Audio FX chain (with full plugin states), MIDI FX, EQ, Sends, Pan, and Volume.",
                                          juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("presetName", track.getName(), "Preset Name:");
        aw->addComboBox ("category", getDefaultCategories(), "Category:");
        aw->addButton ("Save Preset", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel",      0, juce::KeyPress (juce::KeyPress::escapeKey));

        aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, safeTrack, onFinished] (int res)
        {
            if (res == 1 && safeTrack != nullptr)
            {
                const auto name = aw->getTextEditorContents ("presetName").trim();
                const auto cat  = aw->getComboBoxComponent ("category")->getText().trim();
                const auto safeName = sanitizeFileName (name.isEmpty() ? safeTrack->getName() : name);
                const auto safeCat  = cat.isEmpty() ? "User" : sanitizeFileName (cat);

                juce::File dir = (safeCat == "User")
                                     ? getPresetsDirectory()
                                     : getPresetsDirectory().getChildFile (safeCat);
                dir.createDirectory();
                auto target = dir.getChildFile (safeName + ".tlcst");

                const bool ok = saveTrackPresetToFile (*safeTrack, target,
                                                       name.isEmpty() ? safeTrack->getName() : name,
                                                       cat.isEmpty() ? "User" : cat);
                if (onFinished)
                    onFinished (ok ? ("Saved channel strip preset '" + safeName + "' (" + safeCat + ")")
                                   : "Failed to save channel strip preset.");
            }
            delete aw;
        }), false);
    }

    inline std::shared_ptr<juce::FileChooser>& getActiveChooser()
    {
        static std::shared_ptr<juce::FileChooser> chooser;
        return chooser;
    }

    inline void showLoadPresetFileChooser (te::Edit& edit,
                                           te::AudioTrack& track,
                                           std::function<void (const juce::String& statusMsg)> onFinished = {})
    {
        auto safeTrack = te::AudioTrack::Ptr (&track);
        auto chooser = std::make_shared<juce::FileChooser> (
            "Load Channel Strip Preset (.tlcst)",
            getPresetsDirectory(),
            "*.tlcst");
        getActiveChooser() = chooser;

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [chooser, &edit, safeTrack, onFinished] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file.existsAsFile() && safeTrack != nullptr)
            {
                juce::String summary;
                loadTrackPresetFromFile (edit, *safeTrack, file, &summary);
                if (onFinished) onFinished (summary);
            }
        });
    }

    inline void showExportPresetFileChooser (te::AudioTrack& track,
                                             std::function<void (const juce::String& statusMsg)> onFinished = {})
    {
        auto safeTrack = te::AudioTrack::Ptr (&track);
        const auto defaultFile = getPresetsDirectory().getChildFile (sanitizeFileName (track.getName()) + ".tlcst");
        auto chooser = std::make_shared<juce::FileChooser> (
            "Export Channel Strip Preset (.tlcst)",
            defaultFile,
            "*.tlcst");
        getActiveChooser() = chooser;

        chooser->launchAsync (juce::FileBrowserComponent::saveMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [chooser, safeTrack, onFinished] (const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file != juce::File() && safeTrack != nullptr)
            {
                if (! file.hasFileExtension (".tlcst"))
                    file = file.withFileExtension (".tlcst");
                const bool ok = saveTrackPresetToFile (*safeTrack, file, file.getFileNameWithoutExtension(), "User");
                if (onFinished)
                    onFinished (ok ? ("Exported channel strip preset to " + file.getFileName())
                                   : "Failed to export channel strip preset.");
            }
        });
    }
}

/**
 * Logic Pro Channel Strip (.cst), Track Patch (.patch) & AudioUnit Preset (.aupreset) Importer!
 * Extracts every embedded standard macOS AudioUnit XML preset block (Waves, UADx, NI/Kontakt,
 * Keyscape, Valhalla, FabFilter, Neural DSP, Ozone, Melodyne, etc.), matches its exact 4-char
 * AudioUnit FourCC (type,subtype,manufacturer) in Prosody Studio's scanned AudioUnits, loads
 * the plugins in signal-chain order (Instrument first, then Audio FX), and restores their exact
 * Logic preset state via AudioPluginInstance::setStateInformation()!
 */
namespace LogicChannelStripImporter
{
    struct AuPresetBlock
    {
        juce::String type4;        // "aumu" (Instrument), "aufx" (Effect), "aumf" (MusicEffect)
        juce::String sub4;         // e.g. "MXVM", "NiO5", "53AU"
        juce::String mfr4;         // e.g. "ksWV", "-NI-", "!UAD"
        juce::String presetName;
        juce::String channelStripTag; // e.g. "Audio 1", "Inst 2", "Aux 1" from Logic ProjectData
        std::string rawXmlUtf8;
    };

    struct LogicStripEntry
    {
        juce::File file;
        juce::String category; // "Track", "Instrument", "Bus", "Output", "Patches"
        juce::String displayName;
    };

    inline juce::String intToFourCC (juce::int64 v)
    {
        const uint32_t u = static_cast<uint32_t> (v);
        char s[5] = {
            static_cast<char> ((u >> 24) & 0xff),
            static_cast<char> ((u >> 16) & 0xff),
            static_cast<char> ((u >> 8)  & 0xff),
            static_cast<char> ( u        & 0xff),
            0
        };
        return juce::String (s);
    }

    inline bool parseAuPlistXml (const std::string& xmlUtf8, AuPresetBlock& out)
    {
        auto xml = juce::XmlDocument::parse (juce::String::fromUTF8 (xmlUtf8.data(), static_cast<int> (xmlUtf8.size())));
        if (xml == nullptr) return false;
        auto* dict = xml->hasTagName ("dict") ? xml.get() : xml->getChildByName ("dict");
        if (dict == nullptr) return false;

        bool hasType = false, hasSub = false, hasMfr = false;
        juce::String lastKey;
        for (auto* c = dict->getFirstChildElement(); c != nullptr; c = c->getNextElement())
        {
            if (c->hasTagName ("key"))
            {
                lastKey = c->getAllSubText().trim();
            }
            else
            {
                if (lastKey == "type" && c->hasTagName ("integer"))
                {
                    out.type4 = intToFourCC (c->getAllSubText().trim().getLargeIntValue());
                    hasType = true;
                }
                else if (lastKey == "subtype" && c->hasTagName ("integer"))
                {
                    out.sub4 = intToFourCC (c->getAllSubText().trim().getLargeIntValue());
                    hasSub = true;
                }
                else if (lastKey == "manufacturer" && c->hasTagName ("integer"))
                {
                    out.mfr4 = intToFourCC (c->getAllSubText().trim().getLargeIntValue());
                    hasMfr = true;
                }
                else if (lastKey == "name" && c->hasTagName ("string"))
                {
                    out.presetName = c->getAllSubText().trim();
                }
                lastKey.clear();
            }
        }
        if (! (hasType && hasSub && hasMfr))
            return false;
        out.rawXmlUtf8 = xmlUtf8;
        return true;
    }

    inline juce::String extractNearestLogicStripTag (const std::string& raw, size_t startIdx, size_t endIdx)
    {
        if (endIdx <= startIdx || endIdx > raw.size()) return {};
        static const char* kPrefixes[4] = { "Audio ", "Inst ", "Aux ", "Output " };
        juce::String best;
        size_t bestPos = 0;
        for (const char* pfx : kPrefixes)
        {
            const size_t plen = std::strlen (pfx);
            size_t p = startIdx;
            while (p + plen < endIdx)
            {
                const size_t hit = raw.find (pfx, p);
                if (hit == std::string::npos || hit >= endIdx) break;
                const bool leftOk = (hit == 0) || ! std::isalnum (static_cast<unsigned char> (raw[hit - 1]));
                size_t d = hit + plen;
                while (d < endIdx && std::isdigit (static_cast<unsigned char> (raw[d]))) ++d;
                const bool rightOk = (d > hit + plen) && (d - (hit + plen) <= 3)
                                     && (d == endIdx || ! std::isalnum (static_cast<unsigned char> (raw[d])));
                if (leftOk && rightOk && hit >= bestPos)
                {
                    bestPos = hit;
                    best = juce::String (raw.substr (hit, d - hit));
                }
                p = hit + 1;
            }
        }
        return best;
    }

    inline void scanFileForAuPresets (const juce::File& f, std::vector<AuPresetBlock>& out)
    {
        if (! f.existsAsFile()) return;
        juce::MemoryBlock mb;
        if (! f.loadFileAsData (mb) || mb.getSize() < 32) return;

        std::string raw (static_cast<const char*> (mb.getData()), mb.getSize());

        // Handle standalone binary plist .aupreset via macOS /usr/bin/plutil
        if (raw.size() >= 8 && raw.compare (0, 8, "bplist00") == 0)
        {
            juce::ChildProcess proc;
            if (proc.start (juce::StringArray { "/usr/bin/plutil", "-convert", "xml1", "-o", "-", f.getFullPathName() }))
            {
                const auto xmlStr = proc.readAllProcessOutput().toStdString();
                proc.waitForProcessToFinish (2500);
                AuPresetBlock blk;
                if (parseAuPlistXml (xmlStr, blk))
                    out.push_back (std::move (blk));
            }
            return;
        }

        size_t pos = 0;
        size_t lastEndIdx = 0;
        juce::String lastFourCcKey;
        juce::String currentStripTag;
        const std::string startTag = "<?xml";
        const std::string endTag   = "</plist>";
        while (pos < raw.size())
        {
            const size_t s = raw.find (startTag, pos);
            if (s == std::string::npos) break;
            const size_t e = raw.find (endTag, s);
            if (e == std::string::npos) break;
            const size_t endIdx = e + endTag.size();
            const std::string chunk = raw.substr (s, endIdx - s);
            AuPresetBlock blk;
            if (parseAuPlistXml (chunk, blk))
            {
                const juce::String key = blk.type4 + "/" + blk.sub4 + "/" + blk.mfr4;

                // Skip Logic Pro's immediate Compare/A-B backup snapshot right after </plist> (no "46ia" AU slot header)
                bool isCompareDuplicate = false;
                if (lastEndIdx > 0 && s >= lastEndIdx && (s - lastEndIdx) < 96 && key == lastFourCcKey)
                {
                    const auto gap = raw.substr (lastEndIdx, s - lastEndIdx);
                    if (gap.find ("46ia") == std::string::npos)
                        isCompareDuplicate = true;
                }

                if (! isCompareDuplicate)
                {
                    const size_t lookBack = (s > 2600) ? (s - 2600) : 0;
                    const size_t scanFrom = juce::jmax (lastEndIdx, lookBack);
                    const auto foundStrip = extractNearestLogicStripTag (raw, scanFrom, s);
                    if (foundStrip.isNotEmpty())
                        currentStripTag = foundStrip;
                    blk.channelStripTag = currentStripTag;
                    out.push_back (std::move (blk));
                }

                lastEndIdx = endIdx;
                lastFourCcKey = key;
            }
            pos = endIdx;
        }
    }

    inline std::vector<AuPresetBlock> extractEmbeddedAuPresets (const juce::File& fileOrPatchDir)
    {
        std::vector<AuPresetBlock> out;
        if (fileOrPatchDir.isDirectory())
        {
            auto csts = fileOrPatchDir.findChildFiles (juce::File::findFiles, true, "*.cst");
            csts.sort();
            for (const auto& c : csts)
                scanFileForAuPresets (c, out);
            if (out.empty())
            {
                auto aup = fileOrPatchDir.findChildFiles (juce::File::findFiles, true, "*.aupreset");
                aup.sort();
                for (const auto& a : aup)
                    scanFileForAuPresets (a, out);
            }
        }
        else
        {
            scanFileForAuPresets (fileOrPatchDir, out);
        }
        return out;
    }

    inline bool findAudioUnitByFourCC (te::Engine& engine,
                                       const juce::String& type4,
                                       const juce::String& sub4,
                                       const juce::String& mfr4,
                                       juce::PluginDescription& outDesc)
    {
        const juce::String needle = type4 + "," + sub4 + "," + mfr4;
        const auto types = engine.getPluginManager().knownPluginList.getTypes();
        for (const auto& d : types)
        {
            if (d.pluginFormatName.equalsIgnoreCase ("AudioUnit")
                && d.fileOrIdentifier.endsWith (needle))
            {
                outDesc = d;
                return true;
            }
        }
        for (const auto& d : types)
        {
            if (d.pluginFormatName.equalsIgnoreCase ("AudioUnit")
                && d.fileOrIdentifier.endsWithIgnoreCase (needle))
            {
                outDesc = d;
                return true;
            }
        }
        return false;
    }

    inline int importLogicChannelStripToTrack (te::Edit& edit,
                                               te::AudioTrack& track,
                                               const juce::File& fileOrPatch,
                                               juce::String* outSummary = nullptr)
    {
        auto blocks = extractEmbeddedAuPresets (fileOrPatch);
        if (blocks.empty())
        {
            if (outSummary != nullptr)
                *outSummary = "No 3rd-party AU plugins found in '" + fileOrPatch.getFileName()
                              + "' (Apple Logic-only stock plugins like Alchemy/Channel EQ cannot load outside Logic).";
            return 0;
        }

        // Order instruments (aumu) first, then Audio FX (aufx/aumf) in exact Logic signal-chain order
        std::stable_sort (blocks.begin(), blocks.end(), [] (const AuPresetBlock& a, const AuPresetBlock& b)
        {
            const bool aInst = a.type4.equalsIgnoreCase ("aumu");
            const bool bInst = b.type4.equalsIgnoreCase ("aumu");
            return aInst && ! bInst;
        });

        // Clear existing external plugins on track (keep Volume/Pan & LevelMeter intact)
        juce::Array<te::Plugin*> toRemove;
        for (auto* p : track.pluginList)
            if (dynamic_cast<te::ExternalPlugin*> (p) != nullptr)
                toRemove.add (p);
        for (auto* p : toRemove)
            p->deleteFromParent();

        int loaded = 0;
        int skipped = 0;
        juce::StringArray loadedNames;

        for (const auto& blk : blocks)
        {
            juce::PluginDescription desc;
            if (! findAudioUnitByFourCC (edit.engine, blk.type4, blk.sub4, blk.mfr4, desc))
            {
                ++skipped;
                continue;
            }

            auto created = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
            auto* ext = dynamic_cast<te::ExternalPlugin*> (created.get());
            if (ext == nullptr)
            {
                ++skipped;
                continue;
            }

            int insertAt = track.pluginList.size();
            if (auto* vp = track.getVolumePlugin())
            {
                const int vIdx = track.pluginList.indexOf (vp);
                if (vIdx >= 0) insertAt = vIdx;
            }
            edit.getUndoManager().beginNewTransaction ("Import Logic Channel Strip");
            track.pluginList.insertPlugin (*created, insertAt, nullptr);

            if (auto* inst = ext->getAudioPluginInstance())
            {
                inst->setStateInformation (blk.rawXmlUtf8.data(), static_cast<int> (blk.rawXmlUtf8.size()));
                ext->flushPluginStateToValueTree();
            }

            if (blk.type4.equalsIgnoreCase ("aumu"))
                track.state.setProperty ("trackKind", "software", &edit.getUndoManager());

            loadedNames.add (desc.name);
            ++loaded;
        }

        edit.getTransport().ensureContextAllocated();
        edit.restartPlayback();

        if (outSummary != nullptr)
        {
            if (loaded > 0)
            {
                *outSummary = "Imported " + juce::String (loaded) + " Logic AU plugin(s) from '"
                              + fileOrPatch.getFileNameWithoutExtension() + "': " + loadedNames.joinIntoString (" -> ")
                              + (skipped > 0 ? (" (" + juce::String (skipped) + " Logic-only/uninstalled skipped)") : "");
            }
            else
            {
                *outSummary = "Found " + juce::String (static_cast<int> (blocks.size()))
                              + " AU preset(s) in '" + fileOrPatch.getFileName()
                              + "', but none matched scanned AudioUnits (run Plugin Scan if newly installed).";
            }
        }
        return loaded;
    }

    inline std::vector<LogicStripEntry> listUserLogicChannelStrips (int maxPerCategory = 28)
    {
        std::vector<LogicStripEntry> out;
        const auto base = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                              .getChildFile ("Music/Audio Music Apps/Channel Strip Settings");
        const char* cats[4] = { "Track", "Instrument", "Bus", "Output" };
        for (const char* cat : cats)
        {
            const auto dir = base.getChildFile (cat);
            if (! dir.isDirectory()) continue;
            auto files = dir.findChildFiles (juce::File::findFiles, true, "*.cst");
            files.sort();
            int added = 0;
            for (const auto& f : files)
            {
                if (f.getFileName().startsWithChar ('.')) continue;
                out.push_back ({ f, cat, f.getFileNameWithoutExtension() });
                if (++added >= maxPerCategory) break;
            }
        }
        return out;
    }

    inline void showImportLogicStripChooser (te::Edit& edit,
                                             te::AudioTrack& track,
                                             std::function<void (const juce::String& statusMsg)> onFinished = {})
    {
        auto safeTrack = te::AudioTrack::Ptr (&track);
        auto defDir = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                          .getChildFile ("Music/Audio Music Apps/Channel Strip Settings");
        if (! defDir.isDirectory())
            defDir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);

        auto chooser = std::make_shared<juce::FileChooser> (
            "Import Logic Pro Channel Strip (.cst / .patch / .aupreset)",
            defDir,
            "*.cst;*.patch;*.aupreset");
        TabLogicChannelStripPresets::getActiveChooser() = chooser;

        chooser->launchAsync (juce::FileBrowserComponent::openMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectDirectories,
                              [chooser, &edit, safeTrack, onFinished] (const juce::FileChooser& fc)
        {
            const auto res = fc.getResult();
            if (res.exists() && safeTrack != nullptr)
            {
                juce::String msg;
                importLogicChannelStripToTrack (edit, *safeTrack, res, &msg);
                if (onFinished) onFinished (msg);
            }
        });
    }

    struct ExtractedLogicPlugin
    {
        juce::File presetFile;
        juce::String pluginName;
        juce::String manufacturer;
        juce::String type4;
        bool isInstrument = false;
        juce::String presetName;
        juce::String channelStripTag;
    };

    inline juce::File getExtractedPresetsRootDir()
    {
        auto root = TabLogicChannelStripPresets::getPresetsDirectory().getParentDirectory()
                        .getChildFile ("LogicExtractedPresets");
        root.createDirectory();
        return root;
    }

    /**
     * Automatically extracts EVERY embedded 3rd-party AudioUnit XML preset from a Logic Pro
     * `.logicx/Alternatives/000/ProjectData` file, resolves each plugin name against Prosody's
     * scanned AudioUnits, and saves ready-to-load `.aupreset` files for instant 1-click recall!
     */
    inline std::vector<ExtractedLogicPlugin> extractProjectDataAuPresets (te::Engine& engine,
                                                                          const juce::File& logicxDir,
                                                                          const juce::String& projectName,
                                                                          juce::File* outDirUsed = nullptr)
    {
        std::vector<ExtractedLogicPlugin> out;
        const auto pd = logicxDir.getChildFile ("Alternatives/000/ProjectData");
        if (! pd.existsAsFile()) return out;

        const auto blocks = extractEmbeddedAuPresets (pd);
        if (blocks.empty()) return out;

        const auto safeProj = TabLogicChannelStripPresets::sanitizeFileName (projectName);
        auto destDir = getExtractedPresetsRootDir().getChildFile (safeProj);
        destDir.deleteRecursively();
        destDir.createDirectory();
        if (outDirUsed != nullptr) *outDirUsed = destDir;

        int seq = 0;
        for (const auto& blk : blocks)
        {
            juce::PluginDescription desc;
            const bool matched = findAudioUnitByFourCC (engine, blk.type4, blk.sub4, blk.mfr4, desc);
            const bool isInst  = blk.type4.equalsIgnoreCase ("aumu");
            const juce::String pName = matched ? desc.name : (blk.mfr4 + " " + blk.sub4);
            const juce::String mfr   = matched ? desc.manufacturerName : blk.mfr4;
            ++seq;

            const juce::String prefix = isInst ? "INST_" : "FX_";
            const juce::String fn = juce::String (seq).paddedLeft ('0', 2) + "_" + prefix
                                    + TabLogicChannelStripPresets::sanitizeFileName (pName) + ".aupreset";
            auto outFile = destDir.getChildFile (fn);
            outFile.replaceWithData (blk.rawXmlUtf8.data(), blk.rawXmlUtf8.size());

            if (matched)
                out.push_back ({ outFile, pName, mfr, blk.type4, isInst, blk.presetName, blk.channelStripTag });
        }

        // Write a tiny manifest JSON so Inspector menu & Mapper display exact human-readable names & strips!
        juce::Array<juce::var> arr;
        for (const auto& e : out)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("file", e.presetFile.getFileName());
            o->setProperty ("pluginName", e.pluginName);
            o->setProperty ("manufacturer", e.manufacturer);
            o->setProperty ("type4", e.type4);
            o->setProperty ("isInstrument", e.isInstrument);
            o->setProperty ("presetName", e.presetName);
            o->setProperty ("channelStripTag", e.channelStripTag);
            arr.add (juce::var (o));
        }
        destDir.getChildFile ("manifest.json").replaceWithText (juce::JSON::toString (juce::var (arr), true));
        return out;
    }

    inline std::vector<ExtractedLogicPlugin> listExtractedProjectPresets (te::Edit& edit)
    {
        std::vector<ExtractedLogicPlugin> out;
        const auto dirPath = edit.state.getProperty ("logicExtractedPresetsDir", "").toString();
        if (dirPath.isEmpty()) return out;
        const juce::File dir (dirPath);
        const auto manFile = dir.getChildFile ("manifest.json");
        if (! manFile.existsAsFile()) return out;

        const auto parsed = juce::JSON::parse (manFile.loadFileAsString());
        if (auto* arr = parsed.getArray())
        {
            for (const auto& v : *arr)
            {
                if (auto* o = v.getDynamicObject())
                {
                    const auto pf = dir.getChildFile (o->getProperty ("file").toString());
                    if (! pf.existsAsFile()) continue;
                    out.push_back ({
                        pf,
                        o->getProperty ("pluginName").toString(),
                        o->getProperty ("manufacturer").toString(),
                        o->getProperty ("type4").toString(),
                        static_cast<bool> (o->getProperty ("isInstrument")),
                        o->getProperty ("presetName").toString(),
                        o->getProperty ("channelStripTag").toString()
                    });
                }
            }
        }
        return out;
    }

    /**
     * Loads a single extracted Logic `.aupreset` onto a track with its EXACT saved Logic state:
     *  - If Instrument (`aumu`): replaces slot 0 instrument (keeping all Audio FX!)
     *  - If Audio FX (`aufx`/`aumf`): APPENDS before Volume/Pan (keeping existing chain!)
     */
    inline bool loadSingleAuPresetOntoTrack (te::Edit& edit,
                                             te::AudioTrack& track,
                                             const juce::File& aupresetFile,
                                             juce::String* outMsg = nullptr)
    {
        const auto blocks = extractEmbeddedAuPresets (aupresetFile);
        if (blocks.empty())
        {
            if (outMsg != nullptr) *outMsg = "Could not parse AU preset: " + aupresetFile.getFileName();
            return false;
        }
        const auto& blk = blocks.front();
        juce::PluginDescription desc;
        if (! findAudioUnitByFourCC (edit.engine, blk.type4, blk.sub4, blk.mfr4, desc))
        {
            if (outMsg != nullptr) *outMsg = "AudioUnit not found in scanned plugins: " + blk.mfr4 + "/" + blk.sub4;
            return false;
        }

        const bool isInst = blk.type4.equalsIgnoreCase ("aumu");
        if (isInst)
        {
            // Replace existing instrument only, preserving Audio FX inserts!
            if (auto* existingInst = TabLogicPluginSlots::getTrackInstrument (track))
                existingInst->deleteFromParent();
        }

        auto created = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (created.get());
        if (ext == nullptr)
        {
            if (outMsg != nullptr) *outMsg = "Could not instantiate AudioUnit: " + desc.name;
            return false;
        }

        int insertAt = 0;
        if (! isInst)
        {
            insertAt = track.pluginList.size();
            if (auto* vp = track.getVolumePlugin())
            {
                const int vIdx = track.pluginList.indexOf (vp);
                if (vIdx >= 0) insertAt = vIdx;
            }
        }
        edit.getUndoManager().beginNewTransaction ("Load Logic AU Preset");
        track.pluginList.insertPlugin (*created, insertAt, nullptr);

        if (auto* inst = ext->getAudioPluginInstance())
        {
            inst->setStateInformation (blk.rawXmlUtf8.data(), static_cast<int> (blk.rawXmlUtf8.size()));
            ext->flushPluginStateToValueTree();
        }

        if (isInst)
            track.state.setProperty ("trackKind", "software", &edit.getUndoManager());

        edit.getTransport().ensureContextAllocated();
        edit.restartPlayback();

        if (outMsg != nullptr)
            *outMsg = (isInst ? "Loaded Logic Instrument '" : "Added Logic FX '") + desc.name
                      + "' (exact Logic preset restored) onto '" + track.getName() + "'";
        return true;
    }
}
