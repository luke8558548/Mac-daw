#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TrackSends.h"
#include "AudioTakesAndFades.h"
#include "ChannelStripPresets.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace te = tracktion;

/**
 * 1-Click Logic Pro Project (.logicx bundle) & Exported Stems Folder Importer!
 *  - Reads Logic Pro .logicx metadata plists (XML or binary macOS plist via /usr/bin/plutil) to
 *    recover exact Project Tempo (BPM) & project title.
 *  - Discovers all audio stems inside Media/Audio Files/ (or Bounces/, or a flat exported stems folder)
 *    plus any .mid/.midi files.
 *  - Automatically creates cleanly named, auto-coloured tracks (Drums, Bass, Piano/Keys, Guitar, Vocals,
 *    Synth) and aligns Broadcast WAV (bext chunk) timestamps when valid!
 */
namespace LogicProjectImporter
{
    struct ImportResult
    {
        bool ok = false;
        juce::String projectName;
        double detectedBpm = 0.0;
        juce::String detectedKey;
        int sigNum = 4;
        int sigDen = 4;
        int audioTracksCreated = 0;
        int midiTracksCreated = 0;
        int skippedUnusedAudio = 0;
        int packedTakeFolders = 0;
        int extractedAuPresets = 0;
        int autoAttachedInstruments = 0;
        int autoAttachedFx = 0;
        int autoAttachedBusFx = 0;
        juce::String summary;
    };

    struct LogicProjectMeta
    {
        double bpm = 0.0;
        juce::String songKey;
        int sigNum = 4;
        int sigDen = 4;
        juce::StringArray unusedAudioNames;
    };

    inline bool isSupportedAudioFile (const juce::File& f)
    {
        if (! f.existsAsFile() || f.getFileName().startsWithChar ('.'))
            return false;
        const auto ext = f.getFileExtension().toLowerCase();
        return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".caf"
            || ext == ".m4a" || ext == ".mp3" || ext == ".flac" || ext == ".ogg";
    }

    inline bool isSupportedMidiFile (const juce::File& f)
    {
        if (! f.existsAsFile() || f.getFileName().startsWithChar ('.'))
            return false;
        const auto ext = f.getFileExtension().toLowerCase();
        return ext == ".mid" || ext == ".midi";
    }

    inline bool isLogicBundleOrStemsFolder (const juce::File& f)
    {
        if (! f.isDirectory())
            return false;
        if (f.getFileExtension().equalsIgnoreCase (".logicx"))
            return true;
        for (const auto& child : f.findChildFiles (juce::File::findFiles, false))
            if (isSupportedAudioFile (child) || isSupportedMidiFile (child))
                return true;
        return false;
    }

    inline double parseBpmFromPlistXml (const juce::String& xmlText)
    {
        if (xmlText.isEmpty())
            return 0.0;

        auto xml = juce::XmlDocument::parse (xmlText);
        if (xml == nullptr)
            return 0.0;

        double foundBpm = 0.0;
        std::function<void (const juce::XmlElement&)> walk = [&] (const juce::XmlElement& el)
        {
            if (foundBpm > 0.0) return;
            juce::String lastKey;
            for (auto* child = el.getFirstChildElement(); child != nullptr; child = child->getNextElement())
            {
                if (child->hasTagName ("key"))
                {
                    lastKey = child->getAllSubText().trim();
                }
                else if (lastKey.equalsIgnoreCase ("BeatsPerMinute")
                         || lastKey.equalsIgnoreCase ("Tempo")
                         || lastKey.equalsIgnoreCase ("SongTempo"))
                {
                    const double v = child->getAllSubText().trim().getDoubleValue();
                    if (v >= 40.0 && v <= 260.0)
                    {
                        foundBpm = v;
                        return;
                    }
                    lastKey.clear();
                }
                else
                {
                    if (child->getNumChildElements() > 0)
                        walk (*child);
                    lastKey.clear();
                }
            }
        };
        walk (*xml);
        return foundBpm;
    }

    inline LogicProjectMeta parseMetaFromPlistXml (const juce::String& xmlText)
    {
        LogicProjectMeta meta;
        if (xmlText.isEmpty())
            return meta;

        auto xml = juce::XmlDocument::parse (xmlText);
        if (xml == nullptr)
            return meta;

        juce::String keyRoot, keyGender;
        std::function<void (const juce::XmlElement&)> walk = [&] (const juce::XmlElement& el)
        {
            juce::String lastKey;
            for (auto* child = el.getFirstChildElement(); child != nullptr; child = child->getNextElement())
            {
                if (child->hasTagName ("key"))
                {
                    lastKey = child->getAllSubText().trim();
                }
                else
                {
                    if ((lastKey.equalsIgnoreCase ("BeatsPerMinute")
                         || lastKey.equalsIgnoreCase ("Tempo")
                         || lastKey.equalsIgnoreCase ("SongTempo")) && meta.bpm <= 0.0)
                    {
                        const double v = child->getAllSubText().trim().getDoubleValue();
                        if (v >= 40.0 && v <= 260.0) meta.bpm = v;
                    }
                    else if (lastKey.equalsIgnoreCase ("SongKey"))
                    {
                        keyRoot = child->getAllSubText().trim();
                    }
                    else if (lastKey.equalsIgnoreCase ("SongGenderKey"))
                    {
                        keyGender = child->getAllSubText().trim();
                    }
                    else if (lastKey.equalsIgnoreCase ("SongSignatureNumerator"))
                    {
                        const int n = child->getAllSubText().trim().getIntValue();
                        if (n >= 1 && n <= 16) meta.sigNum = n;
                    }
                    else if (lastKey.equalsIgnoreCase ("SongSignatureDenominator"))
                    {
                        const int d = child->getAllSubText().trim().getIntValue();
                        if (d == 2 || d == 4 || d == 8 || d == 16) meta.sigDen = d;
                    }
                    else if (lastKey.equalsIgnoreCase ("UnusedAudioFiles") && child->hasTagName ("array"))
                    {
                        for (auto* item = child->getFirstChildElement(); item != nullptr; item = item->getNextElement())
                        {
                            const auto rawPath = item->getAllSubText().trim();
                            if (rawPath.isNotEmpty())
                                meta.unusedAudioNames.addIfNotAlreadyThere (juce::File (rawPath).getFileName());
                        }
                    }
                    else if (child->getNumChildElements() > 0)
                    {
                        walk (*child);
                    }
                    lastKey.clear();
                }
            }
        };
        walk (*xml);

        if (keyRoot.isNotEmpty())
            meta.songKey = keyRoot + " " + (keyGender.isNotEmpty() ? keyGender : "major");
        return meta;
    }

    inline LogicProjectMeta extractLogicMetaFromBundle (const juce::File& logicxDir)
    {
        LogicProjectMeta combined;
        const juce::File candidates[] = {
            logicxDir.getChildFile ("Alternatives/000/MetaData.plist"),
            logicxDir.getChildFile ("Alternatives/000/ProjectInformation.plist"),
            logicxDir.getChildFile ("Resources/ProjectInformation.plist")
        };

        for (const auto& plist : candidates)
        {
            if (! plist.existsAsFile())
                continue;

            juce::String text = plist.loadFileAsString();
            if (! text.contains ("<plist"))
            {
                juce::ChildProcess proc;
                if (proc.start (juce::StringArray { "/usr/bin/plutil", "-convert", "xml1", "-o", "-", plist.getFullPathName() }))
                {
                    text = proc.readAllProcessOutput();
                    proc.waitForProcessToFinish (2500);
                }
            }
            const auto m = parseMetaFromPlistXml (text);
            if (combined.bpm <= 0.0 && m.bpm > 0.0) combined.bpm = m.bpm;
            if (combined.songKey.isEmpty() && m.songKey.isNotEmpty()) combined.songKey = m.songKey;
            if (m.sigNum != 4 || m.sigDen != 4) { combined.sigNum = m.sigNum; combined.sigDen = m.sigDen; }
            for (const auto& u : m.unusedAudioNames)
                combined.unusedAudioNames.addIfNotAlreadyThere (u);
        }
        return combined;
    }

    inline double extractLogicBpmFromBundle (const juce::File& logicxDir)
    {
        return extractLogicMetaFromBundle (logicxDir).bpm;
    }

    inline juce::String cleanLogicTrackName (const juce::String& rawStemName)
    {
        auto s = rawStemName.trim();
        // Strip Logic Pro bounce/recording suffixes like "_bip", "#01", "_1"
        if (s.endsWithIgnoreCase ("_bip"))
            s = s.dropLastCharacters (4);
        const int hashIdx = s.lastIndexOfChar ('#');
        if (hashIdx > 0 && s.substring (hashIdx + 1).containsOnly ("0123456789"))
            s = s.substring (0, hashIdx);
        s = s.replaceCharacters ("_", " ").trim();
        return s.isNotEmpty() ? s : rawStemName;
    }

    inline int guessColourSwatchIndex (const juce::String& name)
    {
        const auto low = name.toLowerCase();
        if (low.contains ("drum") || low.contains ("kick") || low.contains ("snare") || low.contains ("hat") || low.contains ("perc"))
            return 2; // Coral / Warm red-orange
        if (low.contains ("bass") || low.contains ("808") || low.contains ("sub"))
            return 4; // Purple / Orchid
        if (low.contains ("vox") || low.contains ("vocal") || low.contains ("lead") || low.contains ("bgv") || low.contains ("choir"))
            return 1; // Ocean Blue
        if (low.contains ("gtr") || low.contains ("guitar") || low.contains ("acoustic"))
            return 3; // Warm Amber
        if (low.contains ("piano") || low.contains ("keys") || low.contains ("rhodes") || low.contains ("organ") || low.contains ("keyscape"))
            return 0; // Forest Emerald
        if (low.contains ("synth") || low.contains ("pad") || low.contains ("string") || low.contains ("arp"))
            return 5; // Luminous Teal
        return -1;
    }

    /**
     * Ensures an imported audio file is 100% playable by Tracktion Engine's audio thread!
     * Logic Pro frequently stores recordings as .caf (Core Audio Format) or .m4a/compressed AIFF
     * which macOS CoreAudioFormat reads for waveforms, while Tracktion Engine's audio graph may
     * fail to decode natively. When Tracktion cannot open the source directly (or it is .caf/.m4a),
     * this automatically converts it once to a clean 24-bit WAV in a sibling ImportedAudio folder!
     */
    inline juce::File ensureTracktionPlayableFile (te::Edit& edit,
                                                   const juce::File& sourceFile,
                                                   juce::AudioFormatManager& formatMgr,
                                                   bool* wasTranscoded = nullptr)
    {
        if (wasTranscoded != nullptr) *wasTranscoded = false;
        if (! sourceFile.existsAsFile())
            return sourceFile;

        const auto ext = sourceFile.getFileExtension().toLowerCase();
        const bool alwaysTranscode = (ext == ".caf" || ext == ".m4a" || ext == ".aac" || ext == ".alac");

        if (! alwaysTranscode)
        {
            te::AudioFile teFile (edit.engine, sourceFile);
            if (teFile.isValid() && teFile.getLength() > 0.01 && teFile.getSampleRate() > 0.0)
                return sourceFile;
        }

        // Decode with JUCE's CoreAudio-backed formatMgr and write a clean 24-bit PCM WAV for Tracktion!
        std::unique_ptr<juce::AudioFormatReader> reader (formatMgr.createReaderFor (sourceFile));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
            return sourceFile;

        juce::File cacheDir = edit.editFileRetriever().getParentDirectory().getChildFile ("ImportedAudio");
        if (! cacheDir.isDirectory())
            cacheDir.createDirectory();
        if (! cacheDir.isDirectory())
            cacheDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ProsodyImportedAudio");
        cacheDir.createDirectory();

        const auto hash = juce::String::toHexString (sourceFile.getFullPathName().hashCode64());
        auto wavOut = cacheDir.getChildFile (sourceFile.getFileNameWithoutExtension() + "_" + hash.substring (0, 8) + ".wav");

        if (wavOut.existsAsFile() && wavOut.getSize() > 1024)
        {
            te::AudioFile cached (edit.engine, wavOut);
            if (cached.isValid() && cached.getLength() > 0.01)
            {
                if (wasTranscoded != nullptr) *wasTranscoded = true;
                return wavOut;
            }
        }

        juce::WavAudioFormat wavFmt;
        std::unique_ptr<juce::OutputStream> os (wavOut.createOutputStream());
        if (os == nullptr)
            return sourceFile;

        const int numCh = juce::jlimit (1, 2, static_cast<int> (reader->numChannels));
        auto writer = wavFmt.createWriterFor (os, juce::AudioFormatWriterOptions()
                                                    .withSampleRate (reader->sampleRate)
                                                    .withNumChannels (numCh)
                                                    .withBitsPerSample (24));
        if (writer == nullptr)
            return sourceFile;

        if (writer->writeFromAudioReader (*reader, 0, reader->lengthInSamples))
        {
            writer.reset();
            if (wasTranscoded != nullptr) *wasTranscoded = true;
            return wavOut;
        }
        return sourceFile;
    }

    /** Applies Tempo Map & Time Signatures from a Logic Pro / Standard MIDI File into Edit::tempoSequence! */
    inline double applyMidiTempoAndSigMap (te::Edit& edit, const juce::MidiFile& mf)
    {
        const double tpq = juce::jmax (1.0, static_cast<double> (mf.getTimeFormat()));
        double initialBpm = 0.0;
        int tempoPoints = 0;

        for (int ti = 0; ti < mf.getNumTracks(); ++ti)
        {
            auto* seq = mf.getTrack (ti);
            if (seq == nullptr) continue;

            for (int i = 0; i < seq->getNumEvents(); ++i)
            {
                const auto& msg = seq->getEventPointer (i)->message;
                const double beatPos = juce::jmax (0.0, msg.getTimeStamp() / tpq);

                if (msg.isTempoMetaEvent())
                {
                    const double spq = msg.getTempoSecondsPerQuarterNote();
                    if (spq > 0.05 && spq < 3.0)
                    {
                        const double bpm = juce::jlimit (40.0, 260.0, 60.0 / spq);
                        if (tempoPoints == 0)
                        {
                            initialBpm = bpm;
                            if (edit.tempoSequence.getNumTempos() > 0)
                                edit.tempoSequence.getTempo (0)->setBpm (bpm);
                        }
                        else if (beatPos > 0.1)
                        {
                            edit.tempoSequence.insertTempo (te::BeatPosition::fromBeats (beatPos), bpm, 0.0f);
                        }
                        ++tempoPoints;
                    }
                }
                else if (msg.isTimeSignatureMetaEvent())
                {
                    int num = 4, den = 4;
                    msg.getTimeSignatureInfo (num, den);
                    if (num >= 1 && num <= 16 && (den == 2 || den == 4 || den == 8 || den == 16))
                    {
                        if (beatPos < 0.05 && edit.tempoSequence.getNumTimeSigs() > 0)
                        {
                            edit.tempoSequence.getTimeSig (0)->numerator = num;
                            edit.tempoSequence.getTimeSig (0)->denominator = den;
                        }
                        else if (beatPos >= 0.05)
                        {
                            if (auto ts = edit.tempoSequence.insertTimeSig (te::BeatPosition::fromBeats (beatPos)))
                            {
                                ts->numerator = num;
                                ts->denominator = den;
                            }
                        }
                    }
                }
            }
        }
        return initialBpm;
    }

    /**
     * Imports a single-track OR multi-track Logic Pro .mid file!
     * - Applies embedded Tempo Map & Time Signatures automatically
     * - If 1 note track & targetTrack != nullptr -> drops onto targetTrack at startSec
     * - If multiple note tracks -> creates one named, auto-coloured Software Instrument track per MIDI track!
     */
    inline int importMidiFileMultiTrack (te::Edit& edit,
                                         const juce::File& midiFile,
                                         te::AudioTrack* targetTrackIfSingle = nullptr,
                                         double startSec = 0.0,
                                         juce::String* outMsg = nullptr)
    {
        juce::FileInputStream fis (midiFile);
        juce::MidiFile mf;
        if (! fis.openedOk() || ! mf.readFrom (fis))
            return 0;

        const double detectedBpm = applyMidiTempoAndSigMap (edit, mf);
        const double tpq = juce::jmax (1.0, static_cast<double> (mf.getTimeFormat()));
        const double bpm = juce::jmax (20.0, edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());

        struct NoteTrackInfo { int idx; juce::String name; double maxBeat; };
        std::vector<NoteTrackInfo> noteTracks;
        for (int ti = 0; ti < mf.getNumTracks(); ++ti)
        {
            auto* seq = mf.getTrack (ti);
            if (seq == nullptr) continue;
            bool hasNotes = false;
            double maxBeat = 4.0;
            juce::String label;
            for (int i = 0; i < seq->getNumEvents(); ++i)
            {
                const auto& m = seq->getEventPointer (i)->message;
                if (m.isTrackNameEvent())
                    label = m.getTextFromTextMetaEvent().trim();
                if (m.isNoteOn())
                {
                    hasNotes = true;
                    maxBeat = juce::jmax (maxBeat, m.getTimeStamp() / tpq + 1.0);
                }
            }
            if (hasNotes)
                noteTracks.push_back ({ ti, label.isNotEmpty() ? cleanLogicTrackName (label) : cleanLogicTrackName (midiFile.getFileNameWithoutExtension()), maxBeat });
        }

        if (noteTracks.empty()) return 0;

        auto musical = TrackSendsState::getMusicalTracks (edit);
        te::AudioTrack* insertAfter = (targetTrackIfSingle != nullptr)
                                          ? targetTrackIfSingle
                                          : (musical.isEmpty() ? nullptr : musical.getLast());

        int created = 0;
        const bool singleIntoTarget = (noteTracks.size() == 1 && targetTrackIfSingle != nullptr);

        for (const auto& nt : noteTracks)
        {
            te::AudioTrack* destTrack = nullptr;
            if (singleIntoTarget)
            {
                destTrack = targetTrackIfSingle;
            }
            else
            {
                te::TrackInsertPoint tip (nullptr, insertAfter);
                auto newTr = edit.insertNewAudioTrack (tip, nullptr);
                if (newTr == nullptr) break;
                insertAfter = newTr.get();
                destTrack = newTr.get();
                destTrack->setName (nt.name);
                destTrack->state.setProperty ("trackKind", "software", nullptr);
                const int colIdx = guessColourSwatchIndex (nt.name);
                if (colIdx >= 0)
                    destTrack->state.setProperty ("tabLogicColour", colIdx, nullptr);
            }

            juce::MidiMessageSequence copy (*mf.getTrack (nt.idx));
            copy.updateMatchedPairs();
            const double lenSec = std::ceil (nt.maxBeat / 4.0) * 4.0 * (60.0 / bpm);
            const double clipStart = singleIntoTarget ? juce::jmax (0.0, startSec) : 0.0;
            te::TimeRange r (te::TimePosition::fromSeconds (clipStart),
                             te::TimePosition::fromSeconds (clipStart + lenSec));
            if (auto mc = destTrack->insertMIDIClip (nt.name, r, nullptr))
            {
                for (int i = 0; i < copy.getNumEvents(); ++i)
                {
                    const auto* ev = copy.getEventPointer (i);
                    if (ev->message.isNoteOn())
                    {
                        const double onB = ev->message.getTimeStamp() / tpq;
                        const double offB = (ev->noteOffObject != nullptr)
                                                ? (ev->noteOffObject->message.getTimeStamp() / tpq)
                                                : (onB + 0.5);
                        mc->getSequence().addNote (ev->message.getNoteNumber(),
                                                   te::BeatPosition::fromBeats (onB),
                                                   te::BeatDuration::fromBeats (juce::jmax (0.125, offB - onB)),
                                                   ev->message.getVelocity(), 0, nullptr);
                    }
                    else if (ev->message.isController())
                    {
                        mc->getSequence().addControllerEvent (
                            te::BeatPosition::fromBeats (ev->message.getTimeStamp() / tpq),
                            ev->message.getControllerNumber(),
                            ev->message.getControllerValue() << 7,
                            nullptr);
                    }
                }
                ++created;
            }
        }

        if (outMsg != nullptr)
        {
            *outMsg = "Imported " + juce::String (created) + " MIDI track(s) from '" + midiFile.getFileName() + "'"
                      + (detectedBpm > 0.0 ? (" (Tempo Map: " + juce::String (detectedBpm, 1) + " BPM)") : "");
        }
        return created;
    }

    inline bool trackMatchesPluginTokens (const juce::String& trackName, const juce::String& pluginName)
    {
        const auto trLow = trackName.toLowerCase();
        const auto plLow = pluginName.toLowerCase();
        if (trLow.contains (plLow) || plLow.contains (trLow))
            return true;

        auto tokenize = [] (const juce::String& s)
        {
            juce::StringArray out;
            juce::String cur;
            for (auto ch : s)
            {
                if (juce::CharacterFunctions::isLetterOrDigit (ch))
                    cur += juce::String::charToString (juce::CharacterFunctions::toLowerCase (ch));
                else if (cur.isNotEmpty())
                {
                    out.add (cur);
                    cur.clear();
                }
            }
            if (cur.isNotEmpty()) out.add (cur);
            return out;
        };

        static const juce::StringArray kStopWords {
            "the", "and", "suite", "archetype", "amps", "amp", "audio", "plugin",
            "guitar", "guitars", "gtr", "track", "lead", "rhythm", "stereo", "mono",
            "mark", "mkii", "uadx", "waves", "studio", "pro", "tube", "digital",
            "vintage", "modern", "clean", "crunch", "heavy", "live", "take", "comp"
        };

        const auto trToks = tokenize (trLow);
        const auto plToks = tokenize (plLow);
        for (const auto& t : trToks)
        {
            if (t.length() < 3 || kStopWords.contains (t)) continue;
            for (const auto& p : plToks)
            {
                if (p.length() < 3 || kStopWords.contains (p)) continue;
                if (t == p || (t.length() >= 4 && p.startsWith (t)) || (p.length() >= 4 && t.startsWith (p)))
                    return true;
            }
        }
        return false;
    }

    inline juce::String cleanExportFolderBaseName (const juce::String& folderName)
    {
        auto s = folderName.trim();
        static const char* kSuffixes[] = {
            " - stems", " - export", " - audio", " - midi", " - mix",
            "_stems", "_export", "_audio", "_midi", "_mix", "_bounces",
            " stems", " export", " audio", " midi", " mix", " bounces", " tracks"
        };
        bool stripped = true;
        while (stripped)
        {
            stripped = false;
            for (const char* suf : kSuffixes)
            {
                const juce::String sf (suf);
                if (s.endsWithIgnoreCase (sf) && s.length() > sf.length() + 1)
                {
                    s = s.dropLastCharacters (sf.length()).trim();
                    stripped = true;
                }
            }
        }
        return s;
    }

    inline juce::File findCompanionLogicxForFolder (const juce::File& folder)
    {
        if (! folder.isDirectory()) return {};
        if (folder.getFileExtension().equalsIgnoreCase (".logicx")) return folder;

        // 1. Inside folder itself
        for (const auto& d : folder.findChildFiles (juce::File::findDirectories, false))
            if (d.getFileExtension().equalsIgnoreCase (".logicx")) return d;

        const auto rawName   = folder.getFileName().trim();
        const auto cleanBase = cleanExportFolderBaseName (rawName);

        auto nameMatches = [&] (const juce::File& logicBundle) -> int
        {
            const auto dn = logicBundle.getFileNameWithoutExtension().trim();
            if (dn.equalsIgnoreCase (cleanBase) || dn.equalsIgnoreCase (rawName))
                return 100;
            if (cleanBase.length() >= 4 && (dn.startsWithIgnoreCase (cleanBase) || cleanBase.startsWithIgnoreCase (dn)))
                return 75;
            if (dn.length() >= 4 && rawName.startsWithIgnoreCase (dn))
                return 60;
            return 0;
        };

        juce::File bestMatch;
        int bestScore = 0;

        auto scanDirectoryUpToDepth = [&] (const juce::File& rootDir, int maxDepth)
        {
            if (! rootDir.isDirectory()) return;
            std::function<void (const juce::File&, int)> walk = [&] (const juce::File& dir, int depth)
            {
                for (const auto& child : dir.findChildFiles (juce::File::findDirectories, false))
                {
                    if (child.getFileName().startsWithChar ('.')) continue;
                    if (child.getFileExtension().equalsIgnoreCase (".logicx"))
                    {
                        const int sc = nameMatches (child);
                        if (sc > bestScore)
                        {
                            bestScore = sc;
                            bestMatch = child;
                        }
                    }
                    else if (depth < maxDepth)
                    {
                        walk (child, depth + 1);
                    }
                }
            };
            walk (rootDir, 0);
        };

        // 2. Same parent folder AND 1 level inside sibling folders (e.g. Desktop/Retreat - idea 1/Idea 3.logicx!)
        scanDirectoryUpToDepth (folder.getParentDirectory(), 1);
        if (bestScore >= 100) return bestMatch;

        // 3. ~/Music/Logic (depth 1) & ~/Desktop (depth 1)
        scanDirectoryUpToDepth (juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Logic"), 1);
        if (bestScore >= 100) return bestMatch;

        scanDirectoryUpToDepth (juce::File::getSpecialLocation (juce::File::userDesktopDirectory), 1);
        if (bestScore >= 100) return bestMatch;

        // 4. Instant macOS Spotlight lookup for "<cleanBase>.logicx" anywhere on the user's drive/Dropbox!
        if (cleanBase.length() >= 3)
        {
            juce::ChildProcess proc;
            if (proc.start (juce::StringArray { "/usr/bin/mdfind", "-name", cleanBase + ".logicx" }))
            {
                const auto lines = juce::StringArray::fromLines (proc.readAllProcessOutput());
                proc.waitForProcessToFinish (1800);
                for (const auto& line : lines)
                {
                    const juce::File f (line.trim());
                    if (f.isDirectory() && f.getFileExtension().equalsIgnoreCase (".logicx"))
                    {
                        const int sc = nameMatches (f);
                        if (sc > bestScore)
                        {
                            bestScore = sc;
                            bestMatch = f;
                        }
                    }
                }
            }
        }

        return bestMatch;
    }

    inline int scoreTrackToExtractedPlugin (const juce::String& trackName,
                                            bool isSoftwareTrack,
                                            const LogicChannelStripImporter::ExtractedLogicPlugin& ep)
    {
        if (isSoftwareTrack != ep.isInstrument)
            return 0;

        const auto trLow = trackName.toLowerCase();
        const auto plLow = ep.pluginName.toLowerCase();

        // Protect acoustic guitar stems from electric amp sims
        if (! isSoftwareTrack && trLow.contains ("acoustic") && ! plLow.contains ("acoustic"))
            return 0;

        // 1. Direct token / name match (e.g. "Moog"->"UADx Moog Minimoog", "Keyscape"->"Keyscape",
        //    "BA-1"->"BA-1", "Labs - Pads"->"LABS", "Cello"->"SWAM Cello", "Guitar - Morgan"->"Morgan Amps Suite")
        if (trackMatchesPluginTokens (trackName, ep.pluginName))
            return 100;

        // 2. Smart musical role matching via TabLogicPluginSlots::classifyPluginCategory!
        juce::PluginDescription dummy;
        dummy.name = ep.pluginName;
        dummy.manufacturerName = ep.manufacturer;
        dummy.isInstrument = ep.isInstrument;
        const auto kind = ep.isInstrument ? TabLogicPluginSlots::SlotKind::Instrument
                                          : TabLogicPluginSlots::SlotKind::AudioFx;
        const auto cat = TabLogicPluginSlots::classifyPluginCategory (dummy, kind);

        if (isSoftwareTrack)
        {
            if ((trLow.contains ("drum") || trLow.contains ("kit") || trLow.contains ("perc")) && cat == "Drums")
                return 85;
            if ((trLow.contains ("cello") || trLow.contains ("violin") || trLow.contains ("string") || trLow.contains ("orch")) && cat == "Strings")
                return 85;
            if ((trLow.contains ("piano") || trLow.contains ("keys") || trLow.contains ("rhodes") || trLow.contains ("organ")) && cat == "Keys")
                return 80;
            if ((trLow.contains ("pad") || trLow.contains ("atmos") || trLow.contains ("ambient")) && cat == "Pads")
                return 80;
            if ((trLow.contains ("bass") || trLow.contains ("sub")) && cat == "Bass")
                return 80;
            if ((trLow.contains ("synth") || trLow.contains ("lead") || trLow.contains ("arp")) && cat == "Synths")
                return 75;
            if (trLow.contains ("guitar") && cat == "Guitar")
                return 80;
        }
        else
        {
            if ((trLow.contains ("bass") || trLow.contains ("sub")) && cat == "Bass")
                return 85;
            if ((trLow.contains ("vox") || trLow.contains ("vocal") || trLow.contains ("lead vox")) && cat == "Vocals")
                return 80;
            if ((trLow.contains ("guitar") || trLow.contains ("gtr")) && cat == "Guitar")
                return 65;
        }
        return 0;
    }

    inline ImportResult importIntoEdit (te::Edit& edit,
                                        const juce::File& sourceDir,
                                        juce::AudioFormatManager& formatMgr,
                                        bool alignBroadcastWav = true,
                                        const juce::File& companionLogicx = {},
                                        bool autoAttachFxPlugins = true)
    {
        ImportResult res;
        if (! sourceDir.isDirectory())
        {
            res.summary = "Selected item is not a Logic Pro (.logicx) bundle or stems folder.";
            return res;
        }

        res.projectName = sourceDir.getFileNameWithoutExtension();
        const bool isLogicx = sourceDir.getFileExtension().equalsIgnoreCase (".logicx");
        const juce::File logicBundleForMeta = isLogicx
                                                  ? sourceDir
                                                  : (companionLogicx.isDirectory() ? companionLogicx : findCompanionLogicxForFolder (sourceDir));

        // 1. Extract BPM, Song Key, Time Signature & UnusedAudioFiles from .logicx MetaData.plist
        LogicProjectMeta logicMeta;
        std::vector<LogicChannelStripImporter::ExtractedLogicPlugin> extractedPlugins;
        if (logicBundleForMeta.isDirectory())
        {
            logicMeta = extractLogicMetaFromBundle (logicBundleForMeta);
            res.detectedBpm = logicMeta.bpm;
            res.detectedKey = logicMeta.songKey;
            res.sigNum      = logicMeta.sigNum;
            res.sigDen      = logicMeta.sigDen;

            if (res.detectedBpm >= 40.0 && res.detectedBpm <= 260.0)
                edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).setBpm (res.detectedBpm);
            if (edit.tempoSequence.getNumTimeSigs() > 0)
            {
                edit.tempoSequence.getTimeSig (0)->numerator   = res.sigNum;
                edit.tempoSequence.getTimeSig (0)->denominator = res.sigDen;
            }

            // Automatically extract ALL 3rd-party AudioUnit presets from ProjectData!
            juce::File presetsDir;
            const auto projLabel = logicBundleForMeta.getFileNameWithoutExtension();
            extractedPlugins = LogicChannelStripImporter::extractProjectDataAuPresets (edit.engine, logicBundleForMeta, projLabel, &presetsDir);
            res.extractedAuPresets = static_cast<int> (extractedPlugins.size());
            edit.state.setProperty ("logicImportedProjectName", res.projectName, nullptr);
            if (res.detectedKey.isNotEmpty())
                edit.state.setProperty ("logicImportedKey", res.detectedKey, nullptr);
            if (presetsDir.isDirectory() && ! extractedPlugins.empty())
                edit.state.setProperty ("logicExtractedPresetsDir", presetsDir.getFullPathName(), nullptr);
        }

        // 2. Collect audio & MIDI files (filtering out Logic's UnusedAudioFiles automatically!)
        juce::Array<juce::File> audioFiles;
        juce::Array<juce::File> midiFiles;

        auto collectDir = [&] (const juce::File& d)
        {
            if (! d.isDirectory()) return;
            for (const auto& f : d.findChildFiles (juce::File::findFiles, false))
            {
                if (isSupportedAudioFile (f))
                {
                    if (logicMeta.unusedAudioNames.contains (f.getFileName(), true))
                    {
                        ++res.skippedUnusedAudio;
                        continue;
                    }
                    audioFiles.add (f);
                }
                else if (isSupportedMidiFile (f))
                {
                    midiFiles.add (f);
                }
            }
        };

        if (isLogicx)
        {
            collectDir (sourceDir.getChildFile ("Media/Audio Files"));
            if (audioFiles.isEmpty())
                collectDir (sourceDir.getChildFile ("Audio Files"));
            if (audioFiles.isEmpty())
                collectDir (sourceDir.getChildFile ("Bounces"));
            collectDir (sourceDir); // catch any exported .mid files dropped in bundle

            // Also auto-discover a companion `<ProjectName>.mid` right beside `<ProjectName>.logicx`!
            const auto parentDir = sourceDir.getParentDirectory();
            if (parentDir.isDirectory())
            {
                for (const auto& sibling : parentDir.findChildFiles (juce::File::findFiles, false))
                {
                    if (isSupportedMidiFile (sibling)
                        && sibling.getFileNameWithoutExtension().startsWithIgnoreCase (res.projectName.trim()))
                        midiFiles.addIfNotAlreadyThere (sibling);
                }
            }
        }
        else
        {
            collectDir (sourceDir);
            if (audioFiles.isEmpty())
                collectDir (sourceDir.getChildFile ("Audio Files"));
        }

        std::sort (audioFiles.begin(), audioFiles.end(), [] (const juce::File& a, const juce::File& b)
        {
            return a.getFileName().compareNatural (b.getFileName()) < 0;
        });
        std::sort (midiFiles.begin(), midiFiles.end(), [] (const juce::File& a, const juce::File& b)
        {
            return a.getFileName().compareNatural (b.getFileName()) < 0;
        });

        if (audioFiles.isEmpty() && midiFiles.isEmpty() && extractedPlugins.empty())
        {
            res.summary = isLogicx
                ? "No audio files found inside " + sourceDir.getFileName() + " (in Logic Pro, use File -> Export -> All Tracks as Audio Files or consolidate Media)."
                : "No supported audio (.wav/.aif/.caf/.m4a/.mp3/.flac) or MIDI (.mid) files found in " + sourceDir.getFileName() + ".";
            return res;
        }

        auto musical = TrackSendsState::getMusicalTracks (edit);
        te::AudioTrack* insertAfter = musical.isEmpty() ? nullptr : musical.getLast();

        // 3. Group duplicate take files (e.g. Guitar - Morgan#01/#02/#03) onto ONE track & pack into a Take Folder!
        struct AudioGroup { juce::String cleanName; std::vector<juce::File> files; };
        std::vector<AudioGroup> audioGroups;
        for (const auto& af : audioFiles)
        {
            const auto cn = cleanLogicTrackName (af.getFileNameWithoutExtension());
            bool found = false;
            if (isLogicx)
            {
                for (auto& g : audioGroups)
                {
                    if (g.cleanName.equalsIgnoreCase (cn))
                    {
                        g.files.push_back (af);
                        found = true;
                        break;
                    }
                }
            }
            if (! found)
                audioGroups.push_back ({ cn, { af } });
        }

        std::vector<te::WaveAudioClip::Ptr> importedClips;
        std::vector<te::AudioTrack*> importedAudioTracks;
        int transcodedCount = 0;

        for (const auto& grp : audioGroups)
        {
            te::TrackInsertPoint tip (nullptr, insertAfter);
            auto track = edit.insertNewAudioTrack (tip, nullptr);
            if (track == nullptr) break;
            insertAfter = track.get();

            track->setName (grp.cleanName);
            track->state.setProperty ("trackKind", "audio", nullptr);
            track->setMute (false);
            track->setSolo (false);
            track->getOutput().setOutputToDefaultDevice (false);
            if (auto* vp = track->getVolumePlugin())
                vp->setVolumeDb (0.0f);

            const int colIdx = guessColourSwatchIndex (grp.cleanName);
            if (colIdx >= 0)
                track->state.setProperty ("tabLogicColour", colIdx, nullptr);

            int clipsOnTrack = 0;
            for (const auto& af : grp.files)
            {
                bool didTranscode = false;
                const auto playableFile = ensureTracktionPlayableFile (edit, af, formatMgr, &didTranscode);
                if (didTranscode) ++transcodedCount;

                double lenSec = 4.0;
                if (auto reader = std::unique_ptr<juce::AudioFormatReader> (formatMgr.createReaderFor (playableFile)))
                    if (reader->sampleRate > 0.0 && reader->lengthInSamples > 0)
                        lenSec = static_cast<double> (reader->lengthInSamples) / reader->sampleRate;

                te::ClipPosition pos {
                    te::TimeRange (te::TimePosition::fromSeconds (0.0),
                                   te::TimePosition::fromSeconds (juce::jmax (0.25, lenSec))),
                    {}
                };
                const auto clipLbl = grp.files.size() > 1 ? af.getFileNameWithoutExtension() : grp.cleanName;
                if (auto clip = te::insertWaveClip (*track, clipLbl, playableFile, pos, te::DeleteExistingClips::no))
                {
                    clip->setMuted (false);
                    clip->setGainDB (0.0f);

                    if (alignBroadcastWav && ! didTranscode && clip->canSnapToOriginalBWavTime())
                    {
                        const auto prevPos = clip->getPosition();
                        clip->snapToOriginalBWavTime();
                        const double snappedStart = clip->getPosition().getStart().inSeconds();
                        if (snappedStart < 0.0 || snappedStart > 14400.0)
                            clip->setPosition (prevPos);
                    }
                    importedClips.push_back (clip);
                    ++clipsOnTrack;
                }
            }

            if (clipsOnTrack > 1)
            {
                if (auto* tf = TabLogicAudioRecording::packOverlappingClipsIntoTakes (*track))
                {
                    // Activate the latest take (typically the keeper take in Logic!)
                    tf->setCurrentTake (juce::jmax (0, tf->getNumTakes (false) - 1));
                    ++res.packedTakeFolders;
                }
            }
            if (clipsOnTrack > 0)
            {
                importedAudioTracks.push_back (track.get());
                ++res.audioTracksCreated;
            }
        }

        // Normalize shared Logic Pro Broadcast WAV offset (e.g. 01:00:00:00 = 3600s or Bar 57 = 96s)
        // so all stems stay 100% locked in relative sync AND start cleanly at Bar 1 for immediate playback!
        if (! importedClips.empty())
        {
            double minStart = importedClips.front()->getPosition().getStart().inSeconds();
            for (const auto& c : importedClips)
                minStart = juce::jmin (minStart, c->getPosition().getStart().inSeconds());

            if (minStart > 4.0)
            {
                for (const auto& c : importedClips)
                {
                    const auto p = c->getPosition();
                    const double newStart = juce::jmax (0.0, p.getStart().inSeconds() - minStart);
                    const double len = p.getLength().inSeconds();
                    c->setPosition ({ te::TimeRange (te::TimePosition::fromSeconds (newStart),
                                                     te::TimePosition::fromSeconds (newStart + len)),
                                      p.getOffset() });
                }
            }
        }

        // 4. Import any accompanying MIDI tracks (grouped by track name so Logic's split MIDI regions
        //    land cleanly on ONE Software Instrument track at their exact bar start/end positions!)
        std::vector<te::AudioTrack*> importedMidiTracks;
        for (const auto& mfFile : midiFiles)
        {
            juce::FileInputStream fis (mfFile);
            juce::MidiFile mf;
            if (! fis.openedOk() || ! mf.readFrom (fis))
                continue;

            // Always apply MIDI Tempo Map & Time Signature changes (if .logicx didn't supply BPM, record it too!)
            const double midBpm = applyMidiTempoAndSigMap (edit, mf);
            if (res.detectedBpm <= 0.0 && midBpm >= 40.0 && midBpm <= 260.0)
                res.detectedBpm = midBpm;

            const double tpq = juce::jmax (1.0, static_cast<double> (mf.getTimeFormat()));
            const double beatsPerBar = static_cast<double> (juce::jlimit (1, 16, res.sigNum)) * (4.0 / static_cast<double> (juce::jmax (2, res.sigDen)));

            struct MidiRegionChunk
            {
                juce::MidiMessageSequence seq;
                double minBeat = 0.0;
                double maxBeat = 4.0;
            };
            struct GroupedMidiTrack
            {
                juce::String cleanName;
                std::vector<MidiRegionChunk> chunks;
            };
            std::vector<GroupedMidiTrack> groupedMidi;

            for (int ti = 0; ti < mf.getNumTracks(); ++ti)
            {
                auto* seq = mf.getTrack (ti);
                if (seq == nullptr) continue;

                juce::MidiMessageSequence copy (*seq);
                copy.updateMatchedPairs();
                bool hasNotes = false;
                double minBeat = 1.0e9;
                double maxBeat = 0.0;
                juce::String trackLabel;
                for (int i = 0; i < copy.getNumEvents(); ++i)
                {
                    const auto* ev = copy.getEventPointer (i);
                    const auto& msg = ev->message;
                    if (msg.isTrackNameEvent())
                        trackLabel = msg.getTextFromTextMetaEvent().trim();
                    if (msg.isNoteOn())
                    {
                        hasNotes = true;
                        const double onB  = juce::jmax (0.0, msg.getTimeStamp() / tpq);
                        const double offB = (ev->noteOffObject != nullptr)
                                                ? juce::jmax (onB + 0.125, ev->noteOffObject->message.getTimeStamp() / tpq)
                                                : (onB + 0.5);
                        minBeat = juce::jmin (minBeat, onB);
                        maxBeat = juce::jmax (maxBeat, offB);
                    }
                }
                if (! hasNotes) continue;

                const auto cleanName = trackLabel.isNotEmpty()
                                           ? cleanLogicTrackName (trackLabel)
                                           : cleanLogicTrackName (mfFile.getFileNameWithoutExtension());
                int groupIdx = -1;
                for (int gi = 0; gi < static_cast<int> (groupedMidi.size()); ++gi)
                {
                    if (groupedMidi[static_cast<size_t> (gi)].cleanName.equalsIgnoreCase (cleanName))
                    {
                        groupIdx = gi;
                        break;
                    }
                }
                if (groupIdx < 0)
                {
                    groupIdx = static_cast<int> (groupedMidi.size());
                    groupedMidi.push_back ({ cleanName, {} });
                }
                groupedMidi[static_cast<size_t> (groupIdx)].chunks.push_back ({ std::move (copy), minBeat, maxBeat });
            }

            for (auto& grp : groupedMidi)
            {
                te::TrackInsertPoint tip (nullptr, insertAfter);
                auto track = edit.insertNewAudioTrack (tip, nullptr);
                if (track == nullptr) break;
                insertAfter = track.get();

                track->setName (grp.cleanName);
                track->state.setProperty ("trackKind", "software", nullptr);
                const int colIdx = guessColourSwatchIndex (grp.cleanName);
                if (colIdx >= 0)
                    track->state.setProperty ("tabLogicColour", colIdx, nullptr);

                // Sort regions chronologically so separate Logic regions stay clean & non-overlapping on 1 track!
                std::sort (grp.chunks.begin(), grp.chunks.end(), [] (const MidiRegionChunk& a, const MidiRegionChunk& b)
                {
                    return a.minBeat < b.minBeat;
                });

                te::MidiClip::Ptr activeClip;
                double activeClipStartBeat = 0.0;
                double activeClipEndBeat   = 0.0;

                for (const auto& ch : grp.chunks)
                {
                    const double regStartBeat = juce::jmax (0.0, std::floor (ch.minBeat / beatsPerBar) * beatsPerBar);
                    const double regEndBeat   = juce::jmax (regStartBeat + beatsPerBar,
                                                            std::ceil (ch.maxBeat / beatsPerBar) * beatsPerBar);

                    if (activeClip != nullptr && regStartBeat < activeClipEndBeat - 0.01)
                    {
                        // Merge overlapping region cleanly into active clip and extend end if needed
                        if (regEndBeat > activeClipEndBeat)
                        {
                            activeClipEndBeat = regEndBeat;
                            const auto newEndSec = edit.tempoSequence.toTime (te::BeatPosition::fromBeats (activeClipEndBeat));
                            activeClip->setEnd (newEndSec, true);
                        }
                    }
                    else
                    {
                        const auto startTime = edit.tempoSequence.toTime (te::BeatPosition::fromBeats (regStartBeat));
                        const auto endTime   = edit.tempoSequence.toTime (te::BeatPosition::fromBeats (regEndBeat));
                        activeClip = track->insertMIDIClip (grp.cleanName, te::TimeRange (startTime, endTime), nullptr);
                        activeClipStartBeat = regStartBeat;
                        activeClipEndBeat   = regEndBeat;
                    }

                    if (activeClip == nullptr) continue;
                    for (int i = 0; i < ch.seq.getNumEvents(); ++i)
                    {
                        const auto* ev = ch.seq.getEventPointer (i);
                        if (ev->message.isNoteOn())
                        {
                            const double onB  = juce::jmax (0.0, ev->message.getTimeStamp() / tpq - activeClipStartBeat);
                            const double offB = (ev->noteOffObject != nullptr)
                                                    ? juce::jmax (onB + 0.125, ev->noteOffObject->message.getTimeStamp() / tpq - activeClipStartBeat)
                                                    : (onB + 0.5);
                            activeClip->getSequence().addNote (ev->message.getNoteNumber(),
                                                               te::BeatPosition::fromBeats (onB),
                                                               te::BeatDuration::fromBeats (juce::jmax (0.125, offB - onB)),
                                                               ev->message.getVelocity(), 0, nullptr);
                        }
                        else if (ev->message.isController())
                        {
                            const double ccB = juce::jmax (0.0, ev->message.getTimeStamp() / tpq - activeClipStartBeat);
                            activeClip->getSequence().addControllerEvent (
                                te::BeatPosition::fromBeats (ccB),
                                ev->message.getControllerNumber(),
                                ev->message.getControllerValue() << 7,
                                nullptr);
                        }
                    }
                }
                importedMidiTracks.push_back (track.get());
                ++res.midiTracksCreated;
            }
        }

        res.ok = (res.audioTracksCreated > 0 || res.midiTracksCreated > 0 || res.extractedAuPresets > 0);
        if (res.ok)
        {
            // Group extracted Logic AU presets into real Channel Strips (preserving multi-plugin chains!)
            struct LogicChannelStripGroup
            {
                juce::String stripTag;
                bool hasInstrument = false;
                bool isAux = false;
                int auxNumber = 0;
                std::vector<LogicChannelStripImporter::ExtractedLogicPlugin> plugins;
            };
            std::vector<LogicChannelStripGroup> stripGroups;
            for (const auto& ep : extractedPlugins)
            {
                const juce::String tag = ep.channelStripTag.trim();
                int idx = -1;
                if (tag.isNotEmpty())
                {
                    for (int si = 0; si < static_cast<int> (stripGroups.size()); ++si)
                    {
                        if (stripGroups[static_cast<size_t> (si)].stripTag.equalsIgnoreCase (tag))
                        {
                            idx = si;
                            break;
                        }
                    }
                }
                if (idx < 0)
                {
                    idx = static_cast<int> (stripGroups.size());
                    LogicChannelStripGroup g;
                    g.stripTag = tag.isNotEmpty() ? tag : ("Strip_" + juce::String (idx + 1));
                    if (g.stripTag.startsWithIgnoreCase ("Aux "))
                    {
                        g.isAux = true;
                        g.auxNumber = g.stripTag.fromFirstOccurrenceOf ("Aux ", false, true).trim().getIntValue();
                    }
                    stripGroups.push_back (std::move (g));
                }
                auto& grp = stripGroups[static_cast<size_t> (idx)];
                if (ep.isInstrument) grp.hasInstrument = true;
                grp.plugins.push_back (ep);
            }

            std::vector<bool> usedStrip (stripGroups.size(), false);

            // 5A. Auto-load FULL Logic Instrument Channel Strips (Instrument + any Audio FX on that Inst strip!)
            if (! importedMidiTracks.empty() && ! stripGroups.empty())
            {
                for (auto* tr : importedMidiTracks)
                {
                    if (tr == nullptr || TabLogicPluginSlots::getTrackInstrument (*tr) != nullptr)
                        continue;

                    int bestIdx = -1;
                    int bestScore = 0;
                    for (size_t si = 0; si < stripGroups.size(); ++si)
                    {
                        if (usedStrip[si] || ! stripGroups[si].hasInstrument) continue;
                        for (const auto& ep : stripGroups[si].plugins)
                        {
                            if (! ep.isInstrument) continue;
                            const int sc = scoreTrackToExtractedPlugin (tr->getName(), true, ep);
                            if (sc > bestScore)
                            {
                                bestScore = sc;
                                bestIdx = static_cast<int> (si);
                            }
                        }
                    }
                    // Allow reusing an already-matched instrument strip if track explicitly names it (e.g. 2nd Keyscape/LABS)
                    if (bestIdx < 0)
                    {
                        for (size_t si = 0; si < stripGroups.size(); ++si)
                        {
                            if (! stripGroups[si].hasInstrument) continue;
                            for (const auto& ep : stripGroups[si].plugins)
                            {
                                if (! ep.isInstrument) continue;
                                const int sc = scoreTrackToExtractedPlugin (tr->getName(), true, ep);
                                if (sc >= 100 && sc > bestScore)
                                {
                                    bestScore = sc;
                                    bestIdx = static_cast<int> (si);
                                }
                            }
                        }
                    }
                    if (bestIdx >= 0)
                    {
                        usedStrip[static_cast<size_t> (bestIdx)] = true;
                        for (const auto& ep : stripGroups[static_cast<size_t> (bestIdx)].plugins)
                        {
                            if (LogicChannelStripImporter::loadSingleAuPresetOntoTrack (edit, *tr, ep.presetFile))
                            {
                                if (ep.isInstrument) ++res.autoAttachedInstruments;
                                else                 ++res.autoAttachedFx;
                            }
                        }
                    }
                }
            }

            // 5B. Auto-load FULL Logic Audio Channel Strips (Amps, Bass Rigs, Vocal Suites, EQ/Comp chains!)
            if (autoAttachFxPlugins && ! importedAudioTracks.empty() && ! stripGroups.empty())
            {
                for (auto* tr : importedAudioTracks)
                {
                    if (tr == nullptr) continue;

                    int bestIdx = -1;
                    int bestScore = 0;
                    for (size_t si = 0; si < stripGroups.size(); ++si)
                    {
                        if (usedStrip[si] || stripGroups[si].hasInstrument || stripGroups[si].isAux) continue;
                        for (const auto& ep : stripGroups[si].plugins)
                        {
                            const int sc = scoreTrackToExtractedPlugin (tr->getName(), false, ep);
                            if (sc > bestScore)
                            {
                                bestScore = sc;
                                bestIdx = static_cast<int> (si);
                            }
                        }
                    }
                    if (bestIdx < 0)
                    {
                        for (size_t si = 0; si < stripGroups.size(); ++si)
                        {
                            if (stripGroups[si].hasInstrument || stripGroups[si].isAux) continue;
                            for (const auto& ep : stripGroups[si].plugins)
                            {
                                const int sc = scoreTrackToExtractedPlugin (tr->getName(), false, ep);
                                if (sc >= 100 && sc > bestScore)
                                {
                                    bestScore = sc;
                                    bestIdx = static_cast<int> (si);
                                }
                            }
                        }
                    }
                    if (bestIdx >= 0)
                    {
                        usedStrip[static_cast<size_t> (bestIdx)] = true;
                        for (const auto& ep : stripGroups[static_cast<size_t> (bestIdx)].plugins)
                        {
                            if (! ep.isInstrument
                                && LogicChannelStripImporter::loadSingleAuPresetOntoTrack (edit, *tr, ep.presetFile))
                            {
                                ++res.autoAttachedFx;
                            }
                        }
                    }
                }
            }

            // 5C. Auto-load Logic Aux Bus FX (e.g. Aux 1 -> Bus 1 Reverb, Aux 2 -> Bus 2 Comp!)
            if (autoAttachFxPlugins && ! stripGroups.empty())
            {
                for (const auto& grp : stripGroups)
                {
                    if (! grp.isAux || grp.auxNumber < 1 || grp.auxNumber > 16) continue;
                    if (auto* busTr = TrackSendsState::ensureAuxBusTrack (edit, grp.auxNumber - 1))
                    {
                        for (const auto& ep : grp.plugins)
                        {
                            if (! ep.isInstrument
                                && LogicChannelStripImporter::loadSingleAuPresetOntoTrack (edit, *busTr, ep.presetFile))
                            {
                                ++res.autoAttachedBusFx;
                            }
                        }
                    }
                }
            }

            // Force Tracktion Engine to rebuild the audio playback graph for the newly imported tracks!
            edit.getTransport().ensureContextAllocated();
            edit.restartPlayback();
        }
        const int totalAuto = res.autoAttachedInstruments + res.autoAttachedFx + res.autoAttachedBusFx;
        res.summary = "Imported '" + res.projectName + "': "
                    + juce::String (res.audioTracksCreated) + " audio"
                    + (res.packedTakeFolders > 0 ? (" (" + juce::String (res.packedTakeFolders) + " take folder(s) packed)") : "")
                    + ", " + juce::String (res.midiTracksCreated) + " MIDI"
                    + (res.extractedAuPresets > 0 ? (", " + juce::String (res.extractedAuPresets) + " Logic AU preset(s)") : "")
                    + (totalAuto > 0 ? (" [loaded " + juce::String (res.autoAttachedInstruments) + " inst, "
                                        + juce::String (res.autoAttachedFx) + " FX"
                                        + (res.autoAttachedBusFx > 0 ? (", " + juce::String (res.autoAttachedBusFx) + " bus FX") : "") + "]") : "")
                    + (res.skippedUnusedAudio > 0 ? (", skipped " + juce::String (res.skippedUnusedAudio) + " unused") : "")
                    + (transcodedCount > 0 ? (" (" + juce::String (transcodedCount) + " CAF/M4A -> 24-bit WAV)") : "")
                    + (res.detectedBpm > 0.0 ? (" @ " + juce::String (res.detectedBpm, 1) + " BPM") : "")
                    + (res.detectedKey.isNotEmpty() ? (" | " + res.detectedKey) : "");
        return res;
    }
}
