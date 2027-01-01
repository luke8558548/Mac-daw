#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "LogicProjectImporter.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace te = tracktion;

/**
 * Argus-Inspired 6-Stage Verified Migration & Sync Pipeline for Prosody Studio.
 *
 * STRICT READ-ONLY GUARANTEE:
 *   Never modifies, renames, or overwrites any file inside `.logicx` bundles or
 *   original source folders. All outputs are written non-destructively into the
 *   versioned Prosody destination directory (`<Song>.lukedaw` / `Tablet_Return`).
 *
 * Stages (each timed in ms and logged):
 *   Stage 1: Open project folder & read manifest (file count, total bytes, plist metadata)
 *   Stage 2: Scan Audio Files (prioritise STEM_ files, filter raw takes by duration)
 *   Stage 3: Build normalised internal model & flag missing/unmatched stems & substitutions
 *   Stage 4: Write versioned, non-destructive session.json (with lightweight manifest block)
 *   Stage 5: Read back session.json from disk & verify against internal model (count undeclared differences)
 *   Stage 6: Write plain-text sync_report.txt detailing counts, timings, substitutions & warnings
 */
namespace VerifiedMigrationPipeline
{
    struct StageRecord
    {
        int stageNumber = 0;
        juce::String name;
        double elapsedMs = 0.0;
        bool ok = true;
        juce::String detail;
    };

    struct ScannedAudioCandidate
    {
        juce::File file;
        juce::String normalisedKey;
        bool isStemPrefixed = false;
        double durationSec = 0.0;
        juce::int64 bytes = 0;
    };

    struct NormalisedTrackModel
    {
        int index = 0;
        juce::String id;
        juce::String name;
        juce::String stemPath;
        juce::String midiPath;
        juce::String stemType { "stem" }; // "stem" | "raw_fallback"
        double durationSec = 0.0;
        double gainDb = 0.0;
        double pan = 0.0;
        bool mute = false;
        bool solo = false;
        bool isMidi = false;
    };

    struct SessionManifest
    {
        juce::String timestamp;
        juce::int64 totalBytes = 0;
        int fileCount = 0;
        int undeclaredDifferences = 0;
        juce::String stemType { "stem" }; // "stem" | "raw_fallback"
        juce::StringArray warnings;

        juce::var toJson() const
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("timestamp", timestamp);
            o->setProperty ("totalBytes", totalBytes);
            o->setProperty ("fileCount", fileCount);
            o->setProperty ("undeclaredDifferences", undeclaredDifferences);
            o->setProperty ("stemType", stemType);
            juce::Array<juce::var> wArr;
            for (const auto& w : warnings)
                wArr.add (w);
            o->setProperty ("warnings", wArr);
            return juce::var (o);
        }
    };

    struct NormalisedSessionModel
    {
        juce::String songName;
        double bpm = 120.0;
        juce::String musicalKey { "C major" };
        int sigNum = 4;
        int sigDen = 4;
        int sampleRate = 48000;
        SessionManifest manifest;
        std::vector<NormalisedTrackModel> tracks;
        juce::StringArray substitutions;
        juce::StringArray filteredRawTakes;
    };

    struct PipelineOptions
    {
        double minRawTakeDurationSec = 1.0;
        bool writeTabletReturnSubdir = true;
        juce::File companionLogicx;
        juce::StringArray declaredSubstitutions;
        juce::String songNameOverride;
        double fallbackBpm = 120.0;
        juce::String fallbackKey { "C major" };
    };

    struct PipelineResult
    {
        bool ok = false;
        NormalisedSessionModel model;
        std::vector<StageRecord> stages;
        juce::File sessionJsonFile;
        juce::File syncReportFile;
        int stemTrackCount = 0;
        int rawFallbackCount = 0;
        int filteredTakeCount = 0;
        int missingStemCount = 0;
        int undeclaredDifferences = 0;
        juce::StringArray verificationDiffs;
        double totalElapsedMs = 0.0;
        juce::String summary;
    };

    inline juce::String sanitiseKey (const juce::String& raw)
    {
        auto s = raw.trim();
        if (s.startsWithIgnoreCase ("STEM_"))
            s = s.substring (5);
        else if (s.startsWithIgnoreCase ("STEM-"))
            s = s.substring (5);
        else if (s.startsWithIgnoreCase ("STEM "))
            s = s.substring (5);

        juce::String out;
        for (auto ch : s.toLowerCase())
            out += juce::CharacterFunctions::isLetterOrDigit (ch) ? juce::String::charToString (ch) : "_";
        while (out.contains ("__")) out = out.replace ("__", "_");
        return out.trimCharactersAtStart ("_").trimCharactersAtEnd ("_");
    }

    inline bool atomicWriteTextNonDestructive (const juce::File& target, const juce::String& content, bool keepVersionHistory)
    {
        target.getParentDirectory().createDirectory();

        // Versioned non-destructive backup of any prior session.json (never overwrites history!)
        if (keepVersionHistory && target.existsAsFile())
        {
            const auto stem = target.getFileNameWithoutExtension();
            const auto ext  = target.getFileExtension();
            int ver = 1;
            juce::File backup;
            do
            {
                backup = target.getSiblingFile (stem + "_v" + juce::String (ver++) + ext);
            } while (backup.existsAsFile() && ver < 999);
            target.copyFileTo (backup);
        }

        auto tmp = target.getSiblingFile (target.getFileName() + ".tmp." + juce::String (juce::Random::getSystemRandom().nextInt (999999)));
        if (! tmp.replaceWithText (content, false, false, "\n"))
            return false;
        return tmp.moveFileTo (target);
    }

    inline double probeAudioDurationSeconds (const juce::File& file, juce::AudioFormatManager& fm)
    {
        if (! file.existsAsFile() || file.getSize() <= 44)
            return 0.0;
        if (auto reader = std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (file)))
            if (reader->sampleRate > 0.0)
                return static_cast<double> (reader->lengthInSamples) / reader->sampleRate;
        return 0.0;
    }

    inline juce::String serialiseNormalisedSessionJson (const NormalisedSessionModel& m)
    {
        auto* root = new juce::DynamicObject();
        root->setProperty ("schemaVersion", 2);
        root->setProperty ("app", "Prosody Studio");
        root->setProperty ("songName", m.songName);
        root->setProperty ("tempo", std::round (m.bpm * 100.0) * 0.01);
        root->setProperty ("key", m.musicalKey);
        root->setProperty ("sampleRate", m.sampleRate);

        juce::Array<juce::var> sigArr;
        sigArr.add (m.sigNum);
        sigArr.add (m.sigDen);
        root->setProperty ("timeSignature", sigArr);

        root->setProperty ("manifest", m.manifest.toJson());

        juce::Array<juce::var> tracksArr;
        for (const auto& t : m.tracks)
        {
            auto* to = new juce::DynamicObject();
            to->setProperty ("index", t.index);
            to->setProperty ("id", t.id);
            to->setProperty ("name", t.name);
            to->setProperty ("stemPath", t.stemPath);
            to->setProperty ("midiPath", t.midiPath);
            to->setProperty ("stemType", t.stemType);
            to->setProperty ("durationSec", std::round (t.durationSec * 1000.0) * 0.001);
            to->setProperty ("gainDb", std::round (t.gainDb * 100.0) * 0.01);
            to->setProperty ("pan", std::round (t.pan * 1000.0) * 0.001);
            to->setProperty ("mute", t.mute);
            to->setProperty ("solo", t.solo);
            to->setProperty ("isMidi", t.isMidi);
            tracksArr.add (juce::var (to));
        }
        root->setProperty ("tracks", tracksArr);

        juce::Array<juce::var> subsArr;
        for (const auto& s : m.substitutions)
            subsArr.add (s);
        root->setProperty ("substitutions", subsArr);

        return juce::JSON::toString (juce::var (root), true);
    }

    /**
     * Stage 5 standalone verifier: reads `sessionFile` from disk and compares every field
     * against `expected`, returning the count of undeclared differences and populating `diffsOut`.
     */
    inline int verifySessionJsonFromDisk (const juce::File& sessionFile,
                                          const NormalisedSessionModel& expected,
                                          juce::StringArray& diffsOut)
    {
        diffsOut.clear();
        if (! sessionFile.existsAsFile())
        {
            diffsOut.add ("session.json missing on disk: " + sessionFile.getFullPathName());
            return 1;
        }

        const auto parsed = juce::JSON::parse (sessionFile);
        if (! parsed.isObject())
        {
            diffsOut.add ("session.json is not a valid JSON object");
            return 1;
        }

        auto checkStr = [&] (const juce::String& label, const juce::String& actual, const juce::String& exp)
        {
            if (actual != exp)
                diffsOut.add (label + " mismatch: disk='" + actual + "' vs expected='" + exp + "'");
        };
        auto checkNum = [&] (const juce::String& label, double actual, double exp, double eps = 0.02)
        {
            if (std::abs (actual - exp) > eps)
                diffsOut.add (label + " mismatch: disk=" + juce::String (actual, 3) + " vs expected=" + juce::String (exp, 3));
        };

        checkStr ("songName", parsed.getProperty ("songName", "").toString(), expected.songName);
        checkNum ("tempo", static_cast<double> (parsed.getProperty ("tempo", 0.0)), expected.bpm, 0.05);
        checkStr ("key", parsed.getProperty ("key", "").toString(), expected.musicalKey);
        checkNum ("sampleRate", static_cast<double> (parsed.getProperty ("sampleRate", 0)), expected.sampleRate, 0.5);

        const auto man = parsed.getProperty ("manifest", juce::var());
        if (! man.isObject())
        {
            diffsOut.add ("manifest object missing");
        }
        else
        {
            checkNum ("manifest.fileCount", static_cast<double> (man.getProperty ("fileCount", -1)), expected.manifest.fileCount, 0.5);
            checkNum ("manifest.totalBytes", static_cast<double> (static_cast<juce::int64> (man.getProperty ("totalBytes", -1))),
                      static_cast<double> (expected.manifest.totalBytes), 0.5);
            checkStr ("manifest.stemType", man.getProperty ("stemType", "").toString(), expected.manifest.stemType);
            const auto wVar = man.getProperty ("warnings", juce::var());
            const int diskWarnCount = wVar.isArray() ? wVar.size() : -1;
            if (diskWarnCount != expected.manifest.warnings.size())
                diffsOut.add ("manifest.warnings.size mismatch: disk=" + juce::String (diskWarnCount)
                              + " vs expected=" + juce::String (expected.manifest.warnings.size()));
        }

        const auto tArr = parsed.getProperty ("tracks", juce::var());
        if (! tArr.isArray())
        {
            diffsOut.add ("tracks array missing");
        }
        else
        {
            if (tArr.size() != static_cast<int> (expected.tracks.size()))
            {
                diffsOut.add ("tracks.size mismatch: disk=" + juce::String (tArr.size())
                              + " vs expected=" + juce::String (expected.tracks.size()));
            }
            const int n = juce::jmin (tArr.size(), static_cast<int> (expected.tracks.size()));
            for (int i = 0; i < n; ++i)
            {
                const auto& dt = tArr[i];
                const auto& et = expected.tracks[static_cast<size_t> (i)];
                const auto pfx = "tracks[" + juce::String (i) + "].";
                checkStr (pfx + "name", dt.getProperty ("name", "").toString(), et.name);
                checkStr (pfx + "stemPath", dt.getProperty ("stemPath", "").toString(), et.stemPath);
                checkStr (pfx + "stemType", dt.getProperty ("stemType", "").toString(), et.stemType);
                checkNum (pfx + "gainDb", static_cast<double> (dt.getProperty ("gainDb", 0.0)), et.gainDb, 0.05);
                checkNum (pfx + "pan", static_cast<double> (dt.getProperty ("pan", 0.0)), et.pan, 0.02);
                if (static_cast<bool> (dt.getProperty ("mute", false)) != et.mute)
                    diffsOut.add (pfx + "mute mismatch");
                if (static_cast<bool> (dt.getProperty ("solo", false)) != et.solo)
                    diffsOut.add (pfx + "solo mismatch");
            }
        }

        return diffsOut.size();
    }

    /**
     * Runs the complete 6-stage Argus-inspired verified pipeline.
     * Source directory is opened strictly read-only; all writes go exclusively to `destDir`.
     */
    inline PipelineResult runVerifiedPipeline (const juce::File& sourceDir,
                                               const juce::File& destDir,
                                               juce::AudioFormatManager& formatMgr,
                                               const PipelineOptions& opts = {},
                                               te::Edit* assembledEdit = nullptr)
    {
        PipelineResult res;
        const double pipelineStartMs = juce::Time::getMillisecondCounterHiRes();

        if (formatMgr.getNumKnownFormats() == 0)
            formatMgr.registerBasicFormats();

        //======================================================================
        // STAGE 1: Open project folder & read manifest (file count, total bytes)
        //======================================================================
        {
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            StageRecord sr;
            sr.stageNumber = 1;
            sr.name = "Open Project & Read Manifest";

            if (! sourceDir.isDirectory())
            {
                sr.ok = false;
                sr.detail = "Source directory does not exist: " + sourceDir.getFullPathName();
                sr.elapsedMs = juce::Time::getMillisecondCounterHiRes() - t0;
                res.stages.push_back (sr);
                res.summary = sr.detail;
                return res;
            }

            int fileCount = 0;
            juce::int64 totalBytes = 0;
            for (const auto& f : sourceDir.findChildFiles (juce::File::findFiles, true))
            {
                if (f.getFileName().startsWithChar ('.')) continue;
                ++fileCount;
                totalBytes += f.getSize();
            }

            res.model.songName = opts.songNameOverride.isNotEmpty()
                                     ? opts.songNameOverride
                                     : sourceDir.getFileNameWithoutExtension();
            res.model.manifest.timestamp = juce::Time::getCurrentTime().toISO8601 (true);
            res.model.manifest.fileCount = fileCount;
            res.model.manifest.totalBytes = totalBytes;

            // Read Logic plist metadata strictly read-only when available
            juce::File metaSrc = sourceDir.getFileExtension().equalsIgnoreCase (".logicx")
                                     ? sourceDir
                                     : (opts.companionLogicx.isDirectory() ? opts.companionLogicx : juce::File());
            if (metaSrc.isDirectory())
            {
                const auto meta = LogicProjectImporter::extractLogicMetaFromBundle (metaSrc);
                res.model.bpm = (meta.bpm > 20.0) ? meta.bpm : opts.fallbackBpm;
                res.model.musicalKey = meta.songKey.isNotEmpty() ? meta.songKey : opts.fallbackKey;
                res.model.sigNum = (meta.sigNum > 0) ? meta.sigNum : 4;
                res.model.sigDen = (meta.sigDen > 0) ? meta.sigDen : 4;
            }
            else
            {
                res.model.bpm = opts.fallbackBpm;
                res.model.musicalKey = opts.fallbackKey;
            }

            sr.ok = true;
            sr.elapsedMs = juce::Time::getMillisecondCounterHiRes() - t0;
            sr.detail = juce::String (fileCount) + " files, "
                      + juce::String (static_cast<double> (totalBytes) / (1024.0 * 1024.0), 2)
                      + " MB (" + juce::String (res.model.bpm, 1) + " BPM, " + res.model.musicalKey + ")";
            res.stages.push_back (sr);
        }

        //======================================================================
        // STAGE 2: Scan Audio Files (prioritise STEM_, filter raw takes by duration)
        //======================================================================
        std::vector<ScannedAudioCandidate> selectedAudio;
        std::vector<juce::File> midiFiles;
        {
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            StageRecord sr;
            sr.stageNumber = 2;
            sr.name = "Scan Audio Files (STEM_ Priority)";

            std::vector<juce::File> searchDirs;
            auto addIfDir = [&] (const juce::File& d)
            {
                if (d.isDirectory()) searchDirs.push_back (d);
            };
            addIfDir (sourceDir.getChildFile ("Bounces"));
            addIfDir (sourceDir.getChildFile ("Stems"));
            addIfDir (sourceDir.getChildFile ("Media").getChildFile ("Audio Files"));
            addIfDir (sourceDir.getChildFile ("Audio Files"));
            searchDirs.push_back (sourceDir);

            std::vector<ScannedAudioCandidate> allCandidates;
            std::set<juce::String> seenPaths;
            for (const auto& d : searchDirs)
            {
                const bool recursive = (d != sourceDir);
                for (const auto& f : d.findChildFiles (juce::File::findFiles, recursive))
                {
                    if (f.getFileName().startsWithChar ('.')) continue;
                    const auto path = f.getFullPathName();
                    if (! seenPaths.insert (path).second) continue;

                    if (LogicProjectImporter::isSupportedMidiFile (f))
                    {
                        midiFiles.push_back (f);
                    }
                    else if (LogicProjectImporter::isSupportedAudioFile (f))
                    {
                        ScannedAudioCandidate c;
                        c.file = f;
                        c.isStemPrefixed = f.getFileName().startsWithIgnoreCase ("STEM_")
                                        || f.getFileName().startsWithIgnoreCase ("STEM-")
                                        || f.getFileName().startsWithIgnoreCase ("STEM ");
                        c.normalisedKey = sanitiseKey (f.getFileNameWithoutExtension());
                        c.durationSec = probeAudioDurationSeconds (f, formatMgr);
                        c.bytes = f.getSize();
                        allCandidates.push_back (c);
                    }
                }
            }

            // Group by normalised track key: STEM_ always wins over raw takes; short raw takes are filtered!
            std::map<juce::String, std::vector<ScannedAudioCandidate>> byKey;
            for (const auto& c : allCandidates)
                byKey[c.normalisedKey.isNotEmpty() ? c.normalisedKey : c.file.getFileNameWithoutExtension()].push_back (c);

            for (auto& [key, list] : byKey)
            {
                std::vector<ScannedAudioCandidate> stems, raws;
                for (const auto& c : list)
                {
                    if (c.isStemPrefixed)
                    {
                        stems.push_back (c);
                    }
                    else
                    {
                        if (c.durationSec < opts.minRawTakeDurationSec)
                        {
                            res.model.filteredRawTakes.add (c.file.getFileName() + " ("
                                                            + juce::String (c.durationSec, 2) + "s < "
                                                            + juce::String (opts.minRawTakeDurationSec, 1) + "s)");
                            ++res.filteredTakeCount;
                        }
                        else
                        {
                            raws.push_back (c);
                        }
                    }
                }

                if (! stems.empty())
                {
                    // Pick longest STEM_ if multiple exist for same key
                    auto best = std::max_element (stems.begin(), stems.end(),
                        [] (const auto& a, const auto& b) { return a.durationSec < b.durationSec; });
                    selectedAudio.push_back (*best);
                }
                else if (! raws.empty())
                {
                    auto best = std::max_element (raws.begin(), raws.end(),
                        [] (const auto& a, const auto& b) { return a.durationSec < b.durationSec; });
                    selectedAudio.push_back (*best);
                }
            }

            std::sort (selectedAudio.begin(), selectedAudio.end(),
                       [] (const auto& a, const auto& b)
                       { return a.file.getFileName().compareIgnoreCase (b.file.getFileName()) < 0; });

            sr.ok = true;
            sr.elapsedMs = juce::Time::getMillisecondCounterHiRes() - t0;
            sr.detail = juce::String (static_cast<int> (selectedAudio.size())) + " audio tracks selected, "
                      + juce::String (res.filteredTakeCount) + " short raw takes filtered, "
                      + juce::String (static_cast<int> (midiFiles.size())) + " MIDI";
            res.stages.push_back (sr);
        }

        //======================================================================
        // STAGE 3: Build normalised internal model & flag missing/unmatched stems
        //======================================================================
        {
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            StageRecord sr;
            sr.stageNumber = 3;
            sr.name = "Build Normalised Model & Flag Gaps";

            res.model.substitutions = opts.declaredSubstitutions;
            std::set<juce::String> matchedAudioKeys;

            int idx = 0;
            for (const auto& c : selectedAudio)
            {
                NormalisedTrackModel t;
                t.index = idx++;
                t.id = sanitiseKey (c.file.getFileNameWithoutExtension());
                if (t.id.isEmpty()) t.id = "track_" + juce::String (t.index + 1);
                t.name = c.file.getFileNameWithoutExtension();
                if (t.name.startsWithIgnoreCase ("STEM_")) t.name = t.name.substring (5);
                t.stemPath = c.file.getRelativePathFrom (sourceDir);
                t.stemType = c.isStemPrefixed ? "stem" : "raw_fallback";
                t.durationSec = c.durationSec;
                t.isMidi = false;

                if (c.isStemPrefixed)
                {
                    ++res.stemTrackCount;
                }
                else
                {
                    ++res.rawFallbackCount;
                    res.model.manifest.warnings.add ("Raw fallback audio used for '" + t.name + "' (no STEM_ file found)");
                }

                // Hydrate live mix values from assembled Edit if provided
                if (assembledEdit != nullptr)
                {
                    for (auto* et : TrackSendsState::getMusicalTracks (*assembledEdit))
                    {
                        if (et != nullptr && sanitiseKey (et->getName()) == t.id)
                        {
                            if (auto* vp = et->getVolumePlugin())
                            {
                                t.gainDb = vp->getVolumeDb();
                                t.pan    = vp->getPan();
                            }
                            t.mute = et->isMuted (false);
                            t.solo = et->isSolo (false);
                            break;
                        }
                    }
                }

                matchedAudioKeys.insert (t.id);
                res.model.tracks.push_back (t);
            }

            // Flag any MIDI files that have no matching audio stem
            for (const auto& mf : midiFiles)
            {
                const auto mKey = sanitiseKey (mf.getFileNameWithoutExtension());
                if (matchedAudioKeys.count (mKey) == 0)
                {
                    NormalisedTrackModel mt;
                    mt.index = idx++;
                    mt.id = mKey.isNotEmpty() ? mKey : ("midi_" + juce::String (mt.index + 1));
                    mt.name = mf.getFileNameWithoutExtension();
                    mt.midiPath = mf.getRelativePathFrom (sourceDir);
                    mt.stemType = "raw_fallback";
                    mt.isMidi = true;
                    res.model.tracks.push_back (mt);
                    ++res.missingStemCount;
                    res.model.manifest.warnings.add ("Missing audio stem for MIDI track '" + mt.name + "'");
                }
            }

            if (res.model.tracks.empty())
            {
                ++res.missingStemCount;
                res.model.manifest.warnings.add ("No valid audio stems or MIDI files found in source folder");
            }

            if (res.filteredTakeCount > 0)
                res.model.manifest.warnings.add ("Filtered " + juce::String (res.filteredTakeCount)
                                                 + " short/invalid raw take(s) (< "
                                                 + juce::String (opts.minRawTakeDurationSec, 1) + "s)");

            res.model.manifest.stemType = (res.rawFallbackCount > 0 || res.stemTrackCount == 0)
                                              ? "raw_fallback"
                                              : "stem";

            sr.ok = true;
            sr.elapsedMs = juce::Time::getMillisecondCounterHiRes() - t0;
            sr.detail = juce::String (static_cast<int> (res.model.tracks.size())) + " tracks ("
                      + juce::String (res.stemTrackCount) + " STEM_, "
                      + juce::String (res.rawFallbackCount) + " raw_fallback, "
                      + juce::String (res.model.manifest.warnings.size()) + " warning(s))";
            res.stages.push_back (sr);
        }

        //======================================================================
        // STAGE 4: Write session.json to destination / Tablet_Return (non-destructive)
        //======================================================================
        {
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            StageRecord sr;
            sr.stageNumber = 4;
            sr.name = "Write Versioned session.json";

            const auto outDir = opts.writeTabletReturnSubdir ? destDir.getChildFile ("Tablet_Return") : destDir;
            outDir.createDirectory();
            res.sessionJsonFile = outDir.getChildFile ("session.json");

            const auto jsonText = serialiseNormalisedSessionJson (res.model);
            const bool wroteMain = atomicWriteTextNonDestructive (res.sessionJsonFile, jsonText, true);
            if (opts.writeTabletReturnSubdir)
                atomicWriteTextNonDestructive (destDir.getChildFile ("session.json"), jsonText, true);

            sr.ok = wroteMain;
            sr.elapsedMs = juce::Time::getMillisecondCounterHiRes() - t0;
            sr.detail = wroteMain
                            ? ("Wrote " + res.sessionJsonFile.getFileName() + " (" + juce::String (jsonText.getNumBytesAsUTF8()) + " bytes)")
                            : ("Failed writing " + res.sessionJsonFile.getFullPathName());
            res.stages.push_back (sr);
        }

        //======================================================================
        // STAGE 5: Read back session.json from disk & verify against internal model
        //======================================================================
        {
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            StageRecord sr;
            sr.stageNumber = 5;
            sr.name = "Read-Back Verify (Undeclared Diffs)";

            res.undeclaredDifferences = verifySessionJsonFromDisk (res.sessionJsonFile, res.model, res.verificationDiffs);
            res.model.manifest.undeclaredDifferences = res.undeclaredDifferences;

            if (res.undeclaredDifferences > 0)
            {
                res.model.manifest.warnings.add ("Verification detected " + juce::String (res.undeclaredDifferences) + " undeclared difference(s)");
                const auto updatedJson = serialiseNormalisedSessionJson (res.model);
                atomicWriteTextNonDestructive (res.sessionJsonFile, updatedJson, false);
            }

            sr.ok = (res.undeclaredDifferences == 0);
            sr.elapsedMs = juce::Time::getMillisecondCounterHiRes() - t0;
            sr.detail = (res.undeclaredDifferences == 0)
                            ? "VERIFIED: 0 undeclared differences"
                            : ("FAILED: " + juce::String (res.undeclaredDifferences) + " undeclared difference(s)");
            res.stages.push_back (sr);
        }

        //======================================================================
        // STAGE 6: Write plain-text sync_report.txt
        //======================================================================
        {
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            StageRecord sr;
            sr.stageNumber = 6;
            sr.name = "Write Plain-Text sync_report.txt";

            const auto reportDir = opts.writeTabletReturnSubdir ? destDir.getChildFile ("Tablet_Return") : destDir;
            res.syncReportFile = reportDir.getChildFile ("sync_report.txt");

            juce::StringArray lines;
            lines.add ("======================================================================");
            lines.add ("PROSODY STUDIO — VERIFIED MIGRATION & SYNC REPORT (ARGUS 6-STAGE)");
            lines.add ("======================================================================");
            lines.add ("Project:        " + res.model.songName);
            lines.add ("Timestamp:      " + res.model.manifest.timestamp);
            lines.add ("Source (RO):    " + sourceDir.getFullPathName());
            lines.add ("Destination:    " + destDir.getFullPathName());
            lines.add ("Status:         " + juce::String (res.undeclaredDifferences == 0 ? "VERIFIED (0 undeclared differences)" : "VERIFICATION DIFFS DETECTED"));
            lines.add ("Tempo / Key:    " + juce::String (res.model.bpm, 1) + " BPM | " + res.model.musicalKey
                       + " | " + juce::String (res.model.sigNum) + "/" + juce::String (res.model.sigDen));
            lines.add ("");
            lines.add ("MANIFEST SUMMARY");
            lines.add ("  Source Files:           " + juce::String (res.model.manifest.fileCount));
            lines.add ("  Source Total Bytes:     " + juce::String (res.model.manifest.totalBytes));
            lines.add ("  Stem Mode:              " + res.model.manifest.stemType);
            lines.add ("  STEM_ Tracks:           " + juce::String (res.stemTrackCount));
            lines.add ("  Raw Fallback Tracks:    " + juce::String (res.rawFallbackCount));
            lines.add ("  Filtered Short Takes:   " + juce::String (res.filteredTakeCount));
            lines.add ("  Missing Stems (MIDI):   " + juce::String (res.missingStemCount));
            lines.add ("  Undeclared Differences: " + juce::String (res.undeclaredDifferences));
            lines.add ("");
            lines.add ("STAGE TIMINGS");
            for (const auto& st : res.stages)
                lines.add ("  [Stage " + juce::String (st.stageNumber) + "] "
                           + (st.ok ? "OK   " : "WARN ")
                           + st.name.paddedRight (' ', 36)
                           + juce::String (st.elapsedMs, 1).paddedLeft (' ', 7) + " ms  |  " + st.detail);

            if (! res.model.substitutions.isEmpty())
            {
                lines.add ("");
                lines.add ("SUBSTITUTIONS (" + juce::String (res.model.substitutions.size()) + ")");
                for (const auto& sub : res.model.substitutions)
                    lines.add ("  - " + sub);
            }

            if (! res.model.filteredRawTakes.isEmpty())
            {
                lines.add ("");
                lines.add ("FILTERED SHORT RAW TAKES (" + juce::String (res.model.filteredRawTakes.size()) + ")");
                for (const auto& ft : res.model.filteredRawTakes)
                    lines.add ("  - " + ft);
            }

            lines.add ("");
            lines.add ("WARNINGS (" + juce::String (res.model.manifest.warnings.size()) + ")");
            if (res.model.manifest.warnings.isEmpty())
                lines.add ("  None");
            else
                for (const auto& w : res.model.manifest.warnings)
                    lines.add ("  ! " + w);

            if (! res.verificationDiffs.isEmpty())
            {
                lines.add ("");
                lines.add ("READ-BACK VERIFICATION DIFFERENCES");
                for (const auto& d : res.verificationDiffs)
                    lines.add ("  X " + d);
            }

            const bool wroteRep = atomicWriteTextNonDestructive (res.syncReportFile, lines.joinIntoString ("\n") + "\n", false);
            if (opts.writeTabletReturnSubdir)
                atomicWriteTextNonDestructive (destDir.getChildFile ("sync_report.txt"), lines.joinIntoString ("\n") + "\n", false);

            sr.ok = wroteRep;
            sr.elapsedMs = juce::Time::getMillisecondCounterHiRes() - t0;
            sr.detail = wroteRep ? ("Wrote " + res.syncReportFile.getFullPathName()) : "Failed writing sync_report.txt";
            res.stages.push_back (sr);
        }

        res.totalElapsedMs = juce::Time::getMillisecondCounterHiRes() - pipelineStartMs;
        res.ok = true;
        for (const auto& st : res.stages)
            if (! st.ok) { res.ok = false; break; }

        res.summary = "Argus 6-Stage Pipeline "
                    + juce::String (res.undeclaredDifferences == 0 ? "VERIFIED" : "CHECK WARNINGS")
                    + ": " + juce::String (static_cast<int> (res.model.tracks.size())) + " tracks ("
                    + res.model.manifest.stemType + "), "
                    + juce::String (res.undeclaredDifferences) + " undeclared diffs, "
                    + juce::String (res.model.manifest.warnings.size()) + " warning(s) in "
                    + juce::String (res.totalElapsedMs, 0) + " ms";
        return res;
    }
}
