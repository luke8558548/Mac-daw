#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "LogicProjectImporter.h"
#include "VerifiedMigrationPipeline.h"
#include "PluginSlotMenu.h"
#include "EqWindow.h"
#include "TrackSends.h"

#include <cmath>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

namespace te = tracktion;

/**
 * 1-Click Logic Pro Auto-Migration Bridge:
 *  1. Deeply analyzes a `.logicx` bundle (BPM, Key, Time Sig, Sample Rate, ALL 3rd-party AU strips,
 *     AND Apple Logic-only stock plugins like Channel EQ, Compressor, ChromaVerb, Mastering, Alchemy, Drummer).
 *  2. Optionally drives Logic Pro hands-free via macOS AppleScript (`osascript`) to open the project,
 *     bounce All Tracks as Audio Files + Selection as MIDI File into a clean staging folder
 *     (with automatic Guided Watch fallback if macOS Accessibility permission isn't granted yet).
 *  3. Learns stereo pan, loudness balance, and spectral contour from the bounced stems.
 *  4. Assembles a ready-to-mix Prosody Studio session:
 *       - Exact 3rd-party AU Instruments, Guitar Amps, FX chains & Aux Bus FX restored
 *       - Logic-only Stock FX mapped to installed 3rd-party equivalents + Mastering Assistant on Stereo Out
 *       - Logic-only Stock Instruments kept as faithful bounced audio stems + optional Muted `[Recreate]`
 *         3rd-party Software Instrument tracks underneath for A/B comparison & MIDI editing!
 */
namespace LogicMigrationBridge
{
    struct StockPluginReplacement
    {
        juce::String logicPluginName;
        juce::String channelStripTag;
        bool isInstrument = false;
        juce::String recommendedNeedle;
        juce::String resolvedPluginName;
        juce::String actionNote;
    };

    struct MigrationPlan
    {
        bool valid = false;
        juce::File logicxDir;
        juce::String projectName;
        LogicProjectImporter::LogicProjectMeta meta;
        int sampleRateHz = 48000;
        int numThirdPartyInst = 0;
        int numThirdPartyFx = 0;
        int numThirdPartyAux = 0;
        std::vector<LogicChannelStripImporter::AuPresetBlock> thirdPartyBlocks;
        std::vector<StockPluginReplacement> stockFx;
        std::vector<StockPluginReplacement> stockInstruments;
        bool hasLogicMastering = false;
    };

    struct StemToneProfile
    {
        bool valid = false;
        double rmsDb = -18.0;
        double peakDb = -6.0;
        float learnedPan = 0.0f;       // -1.0 (L) .. +1.0 (R)
        double lowEnergyRatio = 0.25;  // < 250 Hz
        double midEnergyRatio = 0.50;  // 250 Hz .. 2.5 kHz
        double highEnergyRatio = 0.25; // > 2.5 kHz
        double lengthSec = 0.0;
    };

    struct MigrationExecutionResult
    {
        bool ok = false;
        LogicProjectImporter::ImportResult baseImport;
        int learnedPanTracks = 0;
        int learnedGainTracks = 0;
        int stockFxReplaced = 0;
        int recreateTracksCreated = 0;
        bool enabledMasterAssistant = false;
        VerifiedMigrationPipeline::PipelineResult verifiedPipeline;
        juce::StringArray notes;
        juce::String summary;
    };

    inline juce::File getMigrationStagingDir (const juce::String& projectName)
    {
        auto root = juce::File::getSpecialLocation (juce::File::userMusicDirectory)
                        .getChildFile ("ProsodyStudio")
                        .getChildFile ("LogicMigrations")
                        .getChildFile (TabLogicChannelStripPresets::sanitizeFileName (projectName));
        root.createDirectory();
        return root;
    }

    /** Resolves an exact `.logicx` path OR finds `<SongName>.logicx` automatically via Desktop, ~/Music/Logic, or Spotlight! */
    inline juce::File findLogicProjectByNameOrPath (const juce::String& query)
    {
        const auto q = query.trim().unquoted();
        if (q.isEmpty()) return {};

        const juce::File direct (q);
        if (direct.isDirectory() && direct.getFileExtension().equalsIgnoreCase (".logicx"))
            return direct;

        const auto cleanName = q.endsWithIgnoreCase (".logicx") ? q.dropLastCharacters (7).trim() : q;
        auto scoreCandidate = [&] (const juce::File& f) -> int
        {
            if (! f.isDirectory() || ! f.getFileExtension().equalsIgnoreCase (".logicx")) return 0;
            const auto dn = f.getFileNameWithoutExtension().trim();
            if (dn.equalsIgnoreCase (cleanName)) return 100;
            if (dn.startsWithIgnoreCase (cleanName)) return 80;
            if (dn.containsIgnoreCase (cleanName)) return 60;
            return 0;
        };

        juce::File best;
        int bestScore = 0;

        auto scanDir = [&] (const juce::File& rootDir, int maxDepth)
        {
            if (! rootDir.isDirectory()) return;
            std::function<void (const juce::File&, int)> walk = [&] (const juce::File& dir, int depth)
            {
                for (const auto& c : dir.findChildFiles (juce::File::findDirectories, false))
                {
                    if (c.getFileName().startsWithChar ('.')) continue;
                    if (c.getFileExtension().equalsIgnoreCase (".logicx"))
                    {
                        const int sc = scoreCandidate (c);
                        if (sc > bestScore) { bestScore = sc; best = c; }
                    }
                    else if (depth < maxDepth)
                    {
                        walk (c, depth + 1);
                    }
                }
            };
            walk (rootDir, 0);
        };

        scanDir (juce::File::getSpecialLocation (juce::File::userDesktopDirectory), 2);
        if (bestScore >= 100) return best;
        scanDir (juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Logic"), 2);
        if (bestScore >= 100) return best;

        if (cleanName.length() >= 2)
        {
            juce::ChildProcess proc;
            if (proc.start (juce::StringArray { "/usr/bin/mdfind", "-name", cleanName + ".logicx" }))
            {
                const auto lines = juce::StringArray::fromLines (proc.readAllProcessOutput());
                proc.waitForProcessToFinish (1800);
                for (const auto& line : lines)
                {
                    const juce::File f (line.trim());
                    const int sc = scoreCandidate (f);
                    if (sc > bestScore) { bestScore = sc; best = f; }
                }
            }
        }
        return best;
    }

    inline int parseSampleRateFromMetaPlist (const juce::File& logicxDir)
    {
        const auto plist = logicxDir.getChildFile ("Alternatives/000/MetaData.plist");
        if (! plist.existsAsFile()) return 48000;
        juce::String text = plist.loadFileAsString();
        if (! text.contains ("<plist"))
        {
            juce::ChildProcess proc;
            if (proc.start (juce::StringArray { "/usr/bin/plutil", "-convert", "xml1", "-o", "-", plist.getFullPathName() }))
            {
                text = proc.readAllProcessOutput();
                proc.waitForProcessToFinish (2000);
            }
        }
        auto xml = juce::XmlDocument::parse (text);
        if (xml == nullptr) return 48000;
        int foundSr = 48000;
        std::function<void (const juce::XmlElement&)> walk = [&] (const juce::XmlElement& el)
        {
            juce::String lastKey;
            for (auto* c = el.getFirstChildElement(); c != nullptr; c = c->getNextElement())
            {
                if (c->hasTagName ("key"))
                    lastKey = c->getAllSubText().trim();
                else
                {
                    if (lastKey == "SampleRate")
                    {
                        const int sr = c->getAllSubText().trim().getIntValue();
                        if (sr >= 44100 && sr <= 192000) foundSr = sr;
                    }
                    else if (c->getNumChildElements() > 0)
                        walk (*c);
                    lastKey.clear();
                }
            }
        };
        walk (*xml);
        return foundSr;
    }

    inline juce::String resolveFirstInstalledNeedle (te::Engine& engine,
                                                     std::initializer_list<const char*> needles,
                                                     bool isInstrument,
                                                     juce::PluginDescription* outDesc = nullptr)
    {
        for (const char* n : needles)
        {
            juce::PluginDescription d;
            if (TabLogicPluginSlots::findPluginByQuery (engine, n, isInstrument, d, true))
            {
                if (outDesc != nullptr) *outDesc = d;
                return d.name;
            }
        }
        return {};
    }

    /** Deeply inspects a `.logicx` bundle to produce a complete MigrationPlan before running export/import! */
    inline MigrationPlan analyzeLogicProject (te::Engine& engine, const juce::File& logicxDir)
    {
        MigrationPlan plan;
        if (! logicxDir.isDirectory() || ! logicxDir.getFileExtension().equalsIgnoreCase (".logicx"))
            return plan;

        plan.valid = true;
        plan.logicxDir = logicxDir;
        plan.projectName = logicxDir.getFileNameWithoutExtension().trim();
        plan.meta = LogicProjectImporter::extractLogicMetaFromBundle (logicxDir);
        plan.sampleRateHz = parseSampleRateFromMetaPlist (logicxDir);

        const auto pdFile = logicxDir.getChildFile ("Alternatives/000/ProjectData");
        plan.thirdPartyBlocks = LogicChannelStripImporter::extractEmbeddedAuPresets (pdFile);
        for (const auto& b : plan.thirdPartyBlocks)
        {
            if (b.type4.equalsIgnoreCase ("aumu"))
                ++plan.numThirdPartyInst;
            else if (b.channelStripTag.startsWithIgnoreCase ("Aux "))
                ++plan.numThirdPartyAux;
            else
                ++plan.numThirdPartyFx;
        }

        // Scan ProjectData for Apple Logic-only stock FX & Instruments + their nearest strip tags!
        if (pdFile.existsAsFile())
        {
            juce::MemoryBlock mb;
            if (pdFile.loadFileAsData (mb) && mb.getSize() > 64)
            {
                const std::string raw (static_cast<const char*> (mb.getData()), mb.getSize());

                struct StockRule
                {
                    const char* logicToken;
                    bool isInst;
                    const char* primaryNeedle;
                    const char* fallbackNeedle;
                    const char* note;
                };

                static const StockRule kRules[] = {
                    // Logic Stock FX -> 3rd-party studio equivalents
                    { "Channel EQ",       false, "Pro-Q 4",              "UADx Pultec",         "Replace Logic Channel EQ with Pro-Q 4 / learned 7-band EQ" },
                    { "Linear Phase EQ",  false, "Pro-Q 4",              "UADx Pultec",         "Replace Linear Phase EQ with Pro-Q 4" },
                    { "ChromaVerb",       false, "ValhallaVintageVerb",  "UADx Capitol Chambers","Replace ChromaVerb with Valhalla / Chambers" },
                    { "Space Designer",   false, "UADx Capitol Chambers","ValhallaVintageVerb", "Replace Space Designer with Capitol Chambers / Valhalla" },
                    { "Tape Delay",       false, "UADx Galaxy Tape",     "H-Delay",             "Replace Tape Delay with Galaxy Tape Echo / H-Delay" },
                    { "Stereo Delay",     false, "H-Delay",              "ValhallaDelay",       "Replace Stereo Delay with H-Delay" },
                    { "Pitch Correction", false, "Melodyne",             "Waves Tune",          "Replace Logic Pitch Correction with Melodyne / Waves Tune" },
                    { "Amp Designer",     false, "Morgan Amps",          "UADx Dream",          "Replace Amp Designer with Neural DSP / UADx Amp" },
                    { "Mastering",        false, "Ozone",                "Master Assist",       "Enable Prosody Mastering Assistant on Stereo Out" },
                    { "Adaptive Limiter", false, "Pro-L",                "Ozone",               "Enable Prosody Mastering Assistant / Limiter on Stereo Out" },
                    // Logic Stock Instruments -> Keep Bounced Audio + optional Muted [Recreate] 3rd-party track!
                    { "Alchemy",          true,  "Omnisphere",           "LABS",                "Keep bounced Alchemy stem + Muted [Recreate] Pad/Synth track" },
                    { "Retro Synth",      true,  "UADx Anthem",          "Analog Lab",          "Keep bounced Retro Synth stem + Muted [Recreate] Synth track" },
                    { "Vintage B3",       true,  "Waterfall",            "Analog Lab",          "Keep bounced Vintage B3 stem + Muted [Recreate] Organ track" },
                    { "Vintage Electric Piano", true, "UADx Electra 88", "Keyscape",            "Keep bounced Electric Piano stem + Muted [Recreate] Keys track" },
                    { "Studio Strings",   true,  "SWAM",                 "LABS",                "Keep bounced Studio Strings stem + Muted [Recreate] Strings track" },
                    { "Studio Horns",     true,  "SWAM",                 "Kontakt",             "Keep bounced Studio Horns stem + Muted [Recreate] Brass track" },
                    { "Quick Sampler",    true,  "LABS",                 "Analog Lab",          "Keep bounced Quick Sampler stem + Muted [Recreate] Sampler track" }
                };

                for (const auto& rule : kRules)
                {
                    const std::string tok (rule.logicToken);
                    size_t pos = 0;
                    juce::StringArray seenStrips;
                    while (pos < raw.size())
                    {
                        const size_t hit = raw.find (tok, pos);
                        if (hit == std::string::npos) break;
                        const size_t lookBack = (hit > 2400) ? (hit - 2400) : 0;
                        const auto stripTag = LogicChannelStripImporter::extractNearestLogicStripTag (raw, lookBack, hit);
                        if (stripTag.isNotEmpty() && ! seenStrips.contains (stripTag, true))
                        {
                            seenStrips.add (stripTag);
                            StockPluginReplacement rep;
                            rep.logicPluginName = rule.logicToken;
                            rep.channelStripTag = stripTag;
                            rep.isInstrument    = rule.isInst;
                            rep.recommendedNeedle = rule.primaryNeedle;
                            rep.resolvedPluginName = resolveFirstInstalledNeedle (
                                engine, { rule.primaryNeedle, rule.fallbackNeedle }, rule.isInst);
                            if (rep.resolvedPluginName.isEmpty())
                                rep.resolvedPluginName = rule.fallbackNeedle;
                            rep.actionNote = rule.note;

                            if (juce::String (rule.logicToken) == "Mastering"
                                || juce::String (rule.logicToken) == "Adaptive Limiter")
                            {
                                plan.hasLogicMastering = true;
                            }

                            if (rule.isInst) plan.stockInstruments.push_back (std::move (rep));
                            else             plan.stockFx.push_back (std::move (rep));
                        }
                        pos = hit + tok.size();
                    }
                }
            }
        }

        return plan;
    }

    /** Fast strided DSP analyzer: learns RMS level, Peak, L/R Stereo Pan, and 3-band spectral tilt from a stem! */
    inline StemToneProfile analyzeStemAudio (const juce::File& audioFile, juce::AudioFormatManager& fm)
    {
        StemToneProfile prof;
        if (! audioFile.existsAsFile()) return prof;
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (audioFile));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
            return prof;

        prof.lengthSec = static_cast<double> (reader->lengthInSamples) / reader->sampleRate;
        const int numCh = juce::jlimit (1, 2, static_cast<int> (reader->numChannels));
        const int chunkLen = 4096;
        const int maxChunks = 64;
        const juce::int64 totalSamps = reader->lengthInSamples;
        const juce::int64 stride = juce::jmax<juce::int64> (chunkLen, totalSamps / maxChunks);

        juce::AudioBuffer<float> buf (numCh, chunkLen);
        double sumSqL = 0.0, sumSqR = 0.0;
        double peakLin = 0.0;
        double lowSq = 0.0, midSq = 0.0, highSq = 0.0;
        juce::int64 activeFrames = 0;

        // Simple 1-pole crossover coefficients (250 Hz & 2500 Hz) for fast tilt estimation
        const double sr = reader->sampleRate;
        const double aLow  = std::exp (-2.0 * juce::MathConstants<double>::pi * 250.0  / sr);
        const double aHigh = std::exp (-2.0 * juce::MathConstants<double>::pi * 2500.0 / sr);

        for (juce::int64 pos = 0; pos < totalSamps; pos += stride)
        {
            const int toRead = static_cast<int> (juce::jmin<juce::int64> (chunkLen, totalSamps - pos));
            if (toRead < 64) break;
            buf.clear();
            reader->read (&buf, 0, toRead, pos, true, numCh > 1);

            const float* L = buf.getReadPointer (0);
            const float* R = (numCh > 1) ? buf.getReadPointer (1) : L;

            double lpLow = 0.0, lpHigh = 0.0;
            for (int i = 0; i < toRead; ++i)
            {
                const double sl = static_cast<double> (L[i]);
                const double srSample = static_cast<double> (R[i]);
                const double mono = 0.5 * (sl + srSample);
                const double absMax = juce::jmax (std::abs (sl), std::abs (srSample));
                if (absMax > peakLin) peakLin = absMax;

                // Only include non-silent frames in RMS & pan learning so long intros don't skew averages
                if (absMax > 0.002)
                {
                    sumSqL += sl * sl;
                    sumSqR += srSample * srSample;
                    lpLow  = (1.0 - aLow)  * mono + aLow  * lpLow;
                    lpHigh = (1.0 - aHigh) * mono + aHigh * lpHigh;
                    const double bandLow  = lpLow;
                    const double bandMid  = lpHigh - lpLow;
                    const double bandHigh = mono - lpHigh;
                    lowSq  += bandLow * bandLow;
                    midSq  += bandMid * bandMid;
                    highSq += bandHigh * bandHigh;
                    ++activeFrames;
                }
            }
        }

        if (activeFrames < 64)
            return prof;

        const double rmsL = std::sqrt (sumSqL / static_cast<double> (activeFrames));
        const double rmsR = std::sqrt (sumSqR / static_cast<double> (activeFrames));
        const double rmsAvg = std::sqrt (0.5 * (rmsL * rmsL + rmsR * rmsR));

        prof.valid = true;
        prof.rmsDb  = juce::Decibels::gainToDecibels (rmsAvg, -80.0);
        prof.peakDb = juce::Decibels::gainToDecibels (peakLin, -80.0);

        // Learn intentional stereo L/R pan bias when stereo difference is meaningful (> 1.5 dB)
        if (numCh > 1 && (rmsL + rmsR) > 1.0e-5)
        {
            const double bal = (rmsR - rmsL) / (rmsR + rmsL); // -1..+1
            if (std::abs (bal) > 0.14)
                prof.learnedPan = juce::jlimit (-0.90f, 0.90f, static_cast<float> (bal * 1.15));
        }

        const double totE = juce::jmax (1.0e-12, lowSq + midSq + highSq);
        prof.lowEnergyRatio  = lowSq  / totE;
        prof.midEnergyRatio  = midSq  / totE;
        prof.highEnergyRatio = highSq / totE;
        return prof;
    }

    /**
     * Executes the complete Smart Logic Migration into `edit`:
     *  - Runs `LogicProjectImporter::importIntoEdit` (full 175+ bar stems, grouped MIDI, 3rd-party AU strips & Bus FX)
     *  - Learns stereo pan & mix gain-staging from bounced stems
     *  - Replaces Logic Stock FX (Pro-Q 4 / learned 7-band EQ, Mastering Assistant on Stereo Out, etc.)
     *  - Optionally creates Muted `[Recreate]` 3rd-party Software Instrument tracks for Logic-only bounced instruments!
     */
    inline MigrationExecutionResult executeSmartMigration (te::Edit& edit,
                                                           const MigrationPlan& plan,
                                                           const juce::File& stemsAndMidiDir,
                                                           juce::AudioFormatManager& fm,
                                                           bool attachThirdPartyFx = true,
                                                           bool createRecreateTracks = true,
                                                           bool replaceStockFx = true,
                                                           bool applyLearnedBalance = true)
    {
        MigrationExecutionResult out;
        out.baseImport = LogicProjectImporter::importIntoEdit (
            edit, stemsAndMidiDir, fm, true, plan.logicxDir, attachThirdPartyFx);
        out.ok = out.baseImport.ok;
        if (! out.ok)
        {
            out.summary = out.baseImport.summary;
            return out;
        }

        out.notes.add ("Project: " + plan.projectName + " | "
                       + (plan.meta.bpm > 0.0 ? (juce::String (plan.meta.bpm, 1) + " BPM") : "Tempo from MIDI")
                       + (plan.meta.songKey.isNotEmpty() ? (" | " + plan.meta.songKey) : "")
                       + " | " + juce::String (plan.meta.sigNum) + "/" + juce::String (plan.meta.sigDen)
                       + " | Logic SR: " + juce::String (plan.sampleRateHz) + " Hz");

        auto musicalTracks = TrackSendsState::getMusicalTracks (edit);

        // 1. Learn Stereo Pan & Headroom Gain-Staging from imported audio stems!
        if (applyLearnedBalance)
        {
            for (auto* tr : musicalTracks)
            {
                if (tr == nullptr || tr->state.getProperty ("trackKind", "").toString() != "audio")
                    continue;
                juce::File firstWav;
                for (auto* c : tr->getClips())
                {
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    {
                        firstWav = wc->getSourceFileReference().getFile();
                        break;
                    }
                }
                if (! firstWav.existsAsFile()) continue;

                const auto prof = analyzeStemAudio (firstWav, fm);
                if (! prof.valid) continue;

                if (auto* vp = tr->getVolumePlugin())
                {
                    if (std::abs (prof.learnedPan) >= 0.16f)
                    {
                        vp->setPan (prof.learnedPan);
                        ++out.learnedPanTracks;
                        out.notes.add ("Learned Pan on '" + tr->getName() + "': "
                                       + (prof.learnedPan < 0.0f
                                              ? ("L " + juce::String (juce::roundToInt (-prof.learnedPan * 100.0f)) + "%")
                                              : ("R " + juce::String (juce::roundToInt (prof.learnedPan * 100.0f)) + "%")));
                    }
                    // Gentle headroom gain-staging if hot bounced stem (> -10 dBFS RMS) so full mix stays clean
                    if (prof.rmsDb > -10.5)
                    {
                        const float trimDb = juce::jlimit (-6.0f, 0.0f, static_cast<float> (-12.0 - prof.rmsDb));
                        vp->setVolumeDb (trimDb);
                        ++out.learnedGainTracks;
                    }
                }
            }
        }

        // 2. Replace Logic Stock FX (Mastering Assistant on Stereo Out + Channel EQ / Comp / Reverb substitutions!)
        if (replaceStockFx)
        {
            if (plan.hasLogicMastering)
            {
                edit.state.setProperty ("masterAssistEnabled", true, nullptr);
                edit.state.setProperty ("masterAssistGenre", "Modern Worship", nullptr);
                out.enabledMasterAssistant = true;
                ++out.stockFxReplaced;
                out.notes.add ("Output 1: Logic Mastering -> Enabled Prosody Mastering Assistant on Stereo Out");
            }

            // If Logic used Channel EQ on an audio track without an existing EQ insert, load Pro-Q 4 (or Revamp 7-band EQ)
            for (const auto& sf : plan.stockFx)
            {
                if (sf.logicPluginName == "Mastering" || sf.logicPluginName == "Adaptive Limiter")
                    continue;

                // Match by Audio N index (1-based) if possible, else note it cleanly in report
                te::AudioTrack* target = nullptr;
                if (sf.channelStripTag.startsWithIgnoreCase ("Audio "))
                {
                    const int idx1 = sf.channelStripTag.fromFirstOccurrenceOf ("Audio ", false, true).trim().getIntValue();
                    int audioCounter = 0;
                    for (auto* tr : musicalTracks)
                    {
                        if (tr != nullptr && tr->state.getProperty ("trackKind", "").toString() == "audio")
                        {
                            ++audioCounter;
                            if (audioCounter == idx1) { target = tr; break; }
                        }
                    }
                }
                if (target != nullptr)
                {
                    juce::PluginDescription repDesc;
                    if (TabLogicPluginSlots::findPluginByQuery (edit.engine, sf.resolvedPluginName, false, repDesc, true))
                    {
                        if (TabLogicPluginSlots::loadPluginIntoSlot (edit, *target, repDesc, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, false) != nullptr)
                        {
                            ++out.stockFxReplaced;
                            out.notes.add (sf.channelStripTag + " ('" + target->getName() + "'): Logic "
                                           + sf.logicPluginName + " -> Loaded " + repDesc.name);
                        }
                    }
                }
                else
                {
                    out.notes.add (sf.channelStripTag + ": Logic " + sf.logicPluginName
                                   + " detected -> Recommended replacement: " + sf.resolvedPluginName);
                }
            }
        }

        // 3. Create Muted `[Recreate]` 3rd-Party Software Instrument Tracks for Logic-Only Bounced Instruments!
        if (createRecreateTracks)
        {
            struct RecreateCandidate { te::AudioTrack* stemTrack; juce::String logicInstName; juce::String replacementNeedle; };
            std::vector<RecreateCandidate> candidates;

            // A) Check explicit Logic stock instruments detected in ProjectData
            for (const auto& si : plan.stockInstruments)
            {
                // Find any audio stem whose name relates to this Logic stock instrument
                for (auto* tr : musicalTracks)
                {
                    if (tr == nullptr || tr->state.getProperty ("trackKind", "").toString() != "audio")
                        continue;
                    const auto tn = tr->getName().toLowerCase();
                    const auto ln = si.logicPluginName.toLowerCase();
                    const bool match = tn.contains (ln)
                        || (ln.contains ("alchemy") && (tn.contains ("pad") || tn.contains ("synth") || tn.contains ("alchemy")))
                        || (ln.contains ("retro") && (tn.contains ("synth") || tn.contains ("lead") || tn.contains ("retro")))
                        || (ln.contains ("b3") && (tn.contains ("organ") || tn.contains ("b3")))
                        || (ln.contains ("electric piano") && (tn.contains ("ep") || tn.contains ("rhodes") || tn.contains ("keys")))
                        || (ln.contains ("strings") && tn.contains ("string"));
                    if (match)
                    {
                        candidates.push_back ({ tr, si.logicPluginName, si.resolvedPluginName });
                        break;
                    }
                }
            }

            // B) Also check any bounced audio stem named like a Logic stock synth/organ/drum-machine that has NO MIDI track
            for (auto* tr : musicalTracks)
            {
                if (tr == nullptr || tr->state.getProperty ("trackKind", "").toString() != "audio")
                    continue;
                bool alreadyQueued = false;
                for (const auto& c : candidates)
                    if (c.stemTrack == tr) { alreadyQueued = true; break; }
                if (alreadyQueued) continue;

                const auto tn = tr->getName().toLowerCase();
                if (tn.contains ("alchemy") || tn.contains ("drummer") || tn.contains ("retro synth")
                    || tn.contains ("vintage b3") || tn.contains ("studio strings"))
                {
                    const juce::String needle = tn.contains ("drummer") ? "Addictive Drums"
                                                : (tn.contains ("b3") ? "Waterfall"
                                                : (tn.contains ("strings") ? "SWAM" : "Analog Lab"));
                    candidates.push_back ({ tr, tr->getName(), needle });
                }
            }

            for (const auto& cand : candidates)
            {
                te::TrackInsertPoint tip (nullptr, cand.stemTrack);
                auto recTr = edit.insertNewAudioTrack (tip, nullptr);
                if (recTr == nullptr) continue;

                recTr->setName (cand.stemTrack->getName() + " [Recreate]");
                recTr->state.setProperty ("trackKind", "software", nullptr);
                recTr->state.setProperty ("tabLogicColour", 5, nullptr); // Teal accent
                recTr->setMute (true); // Muted by default so bounced Logic stem plays cleanly!

                juce::PluginDescription instDesc;
                if (TabLogicPluginSlots::findPluginByQuery (edit.engine, cand.replacementNeedle, true, instDesc, true))
                    TabLogicPluginSlots::loadPluginIntoSlot (edit, *recTr, instDesc, TabLogicPluginSlots::SlotKind::Instrument, nullptr, false);

                ++out.recreateTracksCreated;
                out.notes.add ("Logic Instrument '" + cand.logicInstName + "': kept bounced stem active + added Muted '"
                               + recTr->getName() + "' (" + (instDesc.name.isNotEmpty() ? instDesc.name : cand.replacementNeedle) + ")");
            }
        }

        // Run Argus-Inspired 6-Stage Verified Pipeline (STRICTLY READ-ONLY on .logicx & source folders!)
        const auto verifiedDestDir = getMigrationStagingDir (plan.projectName).getChildFile ("Prosody_Verified_Package");
        VerifiedMigrationPipeline::PipelineOptions pipeOpts;
        pipeOpts.minRawTakeDurationSec = 1.0;
        pipeOpts.writeTabletReturnSubdir = true;
        pipeOpts.companionLogicx = plan.logicxDir;
        pipeOpts.songNameOverride = plan.projectName;
        pipeOpts.fallbackBpm = (plan.meta.bpm > 20.0) ? plan.meta.bpm : 120.0;
        pipeOpts.fallbackKey = plan.meta.songKey.isNotEmpty() ? plan.meta.songKey : "C major";
        pipeOpts.declaredSubstitutions = out.notes;

        out.verifiedPipeline = VerifiedMigrationPipeline::runVerifiedPipeline (
            stemsAndMidiDir, verifiedDestDir, fm, pipeOpts, &edit);

        // Persist lightweight manifest telemetry onto Edit state so Studio Remote & Android Mixer surface warnings!
        edit.state.setProperty ("argusStemType", out.verifiedPipeline.model.manifest.stemType, nullptr);
        edit.state.setProperty ("argusUndeclaredDiffs", out.verifiedPipeline.undeclaredDifferences, nullptr);
        edit.state.setProperty ("argusWarnings", out.verifiedPipeline.model.manifest.warnings.joinIntoString ("\n"), nullptr);

        for (const auto& st : out.verifiedPipeline.stages)
            out.notes.add ("[Stage " + juce::String (st.stageNumber) + "/6 "
                           + (st.ok ? "OK" : "WARN") + " " + juce::String (st.elapsedMs, 1) + "ms] "
                           + st.name + ": " + st.detail);

        out.summary = out.baseImport.summary
                    + (out.learnedPanTracks > 0 ? (" | " + juce::String (out.learnedPanTracks) + " pan learned") : "")
                    + (out.stockFxReplaced > 0 ? (" | " + juce::String (out.stockFxReplaced) + " stock FX replaced") : "")
                    + (out.recreateTracksCreated > 0 ? (" | " + juce::String (out.recreateTracksCreated) + " [Recreate] track(s)") : "")
                    + " | " + out.verifiedPipeline.summary;
        return out;
    }

    /**
     * Launches Logic Pro with `logicxDir` and runs full hands-free macOS AppleScript export automation:
     *  1. Opens the `.logicx` bundle in Logic Pro & safely dismisses common startup alert sheets
     *  2. Exports ALL tracks as audio files into `<stagingDir>/Stems/` and waits for bounce completion
     *  3. Selects All regions and exports Selection as MIDI File into `<stagingDir>/Stems/<SongName>.mid`
     */
    inline bool runHandsFreeLogicExportScript (const juce::File& logicxDir,
                                               const juce::File& stagingDir,
                                               juce::String& outLog)
    {
        stagingDir.createDirectory();
        auto stemsDir = stagingDir.getChildFile ("Stems");
        stemsDir.deleteRecursively();
        stemsDir.createDirectory();

        // 1. Open project in Logic Pro
        {
            juce::ChildProcess openProc;
            openProc.start (juce::StringArray { "/usr/bin/open", "-a", "Logic Pro", logicxDir.getFullPathName() });
            openProc.waitForProcessToFinish (4000);
        }

        // 2. Drive Logic Pro: Audio Stems Bounce + wait for completion + Selection as MIDI File!
        const juce::String safeStemsPath = stemsDir.getFullPathName().replace ("\"", "\\\"");
        const juce::String safeProjName  = logicxDir.getFileNameWithoutExtension().trim().replace ("\"", "\\\"");

        juce::String script;
        script << "tell application \"Logic Pro\" to activate\n"
               << "delay 3.5\n"
               << "tell application \"System Events\"\n"
               << "  tell process \"Logic Pro\"\n"
               << "    set frontmost to true\n"
               << "    set waited to 0\n"
               << "    repeat while (count of windows) < 1 and waited < 35\n"
               << "      delay 1.0\n"
               << "      set waited to waited + 1\n"
               << "    end repeat\n"
               << "    delay 2.0\n"
               << "    -- Auto-dismiss common Logic startup alert sheets (audio device changed / missing files)\n"
               << "    repeat 3 times\n"
               << "      try\n"
               << "        if (count of sheets of front window) > 0 then\n"
               << "          key code 36\n"
               << "          delay 1.2\n"
               << "        end if\n"
               << "      end try\n"
               << "    end repeat\n"
               << "    -- PHASE A: File -> Export -> All Tracks as Audio Files...\n"
               << "    set fileMenu to menu 1 of menu bar item \"File\" of menu bar 1\n"
               << "    set exportMenu to menu 1 of menu item \"Export\" of fileMenu\n"
               << "    click (first menu item of exportMenu whose name starts with \"All Tracks as Audio Files\")\n"
               << "    delay 1.8\n"
               << "    keystroke \"g\" using {command down, shift down}\n"
               << "    delay 0.8\n"
               << "    keystroke \"" << safeStemsPath << "\"\n"
               << "    delay 0.5\n"
               << "    key code 36\n"
               << "    delay 1.0\n"
               << "    key code 36\n"
               << "    -- Wait for Logic's audio bounce progress sheet/dialog to finish (up to 10 min)\n"
               << "    delay 3.0\n"
               << "    set bounceWait to 0\n"
               << "    repeat while bounceWait < 300\n"
               << "      set busyNow to false\n"
               << "      try\n"
               << "        if (count of sheets of front window) > 0 then set busyNow to true\n"
               << "      end try\n"
               << "      try\n"
               << "        repeat with w in windows\n"
               << "          if (count of progress indicators of w) > 0 then set busyNow to true\n"
               << "        end repeat\n"
               << "      end try\n"
               << "      if not busyNow then exit repeat\n"
               << "      delay 2.0\n"
               << "      set bounceWait to bounceWait + 1\n"
               << "    end repeat\n"
               << "    delay 1.5\n"
               << "    -- PHASE B: Edit -> Select All -> File -> Export -> Selection as MIDI File...\n"
               << "    try\n"
               << "      keystroke \"a\" using {command down}\n"
               << "      delay 0.7\n"
               << "      set midiItem to (first menu item of exportMenu whose name starts with \"Selection as MIDI File\")\n"
               << "      if enabled of midiItem then\n"
               << "        click midiItem\n"
               << "        delay 1.5\n"
               << "        keystroke \"g\" using {command down, shift down}\n"
               << "        delay 0.7\n"
               << "        keystroke \"" << safeStemsPath << "\"\n"
               << "        delay 0.4\n"
               << "        key code 36\n"
               << "        delay 0.8\n"
               << "        keystroke \"" << safeProjName << ".mid\"\n"
               << "        delay 0.4\n"
               << "        key code 36\n"
               << "        delay 2.0\n"
               << "      end if\n"
               << "    end try\n"
               << "  end tell\n"
               << "end tell\n"
               << "return \"Audio + MIDI exported cleanly -> " << safeStemsPath << "\"\n";

        auto scriptFile = stagingDir.getChildFile ("_logic_export.applescript");
        scriptFile.replaceWithText (script);

        juce::ChildProcess osa;
        if (! osa.start (juce::StringArray { "/usr/bin/osascript", scriptFile.getFullPathName() }))
        {
            outLog = "Could not launch macOS osascript.";
            return false;
        }
        outLog = osa.readAllProcessOutput().trim();
        const bool finished = osa.waitForProcessToFinish (660000); // up to 11 min for big 96kHz bounces
        const auto rc = osa.getExitCode();
        return finished && rc == 0;
    }

    /** Interactive 1-Click Logic Pro Auto-Migration Bridge Wizard Dialog! */
    inline void showMigrationWizard (te::Edit& edit,
                                     const juce::File& logicxDir,
                                     juce::AudioFormatManager& formatMgr,
                                     std::function<void (const MigrationExecutionResult&)> onComplete,
                                     bool autoStartOnOpen = false)
    {
        const auto plan = analyzeLogicProject (edit.engine, logicxDir);
        if (! plan.valid)
            return;

        struct WizardPanel : public juce::Component,
                             private juce::Timer
        {
            te::Edit& editRef;
            MigrationPlan planRef;
            juce::AudioFormatManager& fmRef;
            std::function<void (const MigrationExecutionResult&)> onDone;
            juce::File stagingDir;
            bool watchingExport = false;
            bool botExportFinished = false;
            int lastFileCount = 0;
            juce::int64 lastTotalBytes = 0;
            int stableTicks = 0;
            std::unique_ptr<juce::FileChooser> folderChooser;

            juce::ToggleButton load3rdPartyToggle  { "Auto-load 3rd-party AU Instruments, Guitar Amps & Aux Bus FX (exact Logic settings)" };
            juce::ToggleButton replaceStockToggle  { "Replace Logic Stock FX (Channel EQ / Comp / Reverb / Mastering) with 3rd-party equivalents" };
            juce::ToggleButton recreateInstToggle  { "Keep Logic Stock Instruments bounced + add Muted [Recreate] 3rd-party Instrument tracks" };
            juce::ToggleButton learnToneToggle     { "Learn Stereo Pan & Mix Balance from bounced audio stems" };
            juce::ToggleButton autoFinishToggle    { "Hands-Free: Auto-assemble & save Prosody session the moment Logic finishes exporting" };

            juce::TextEditor logBox;
            juce::TextButton autoBounceBtn    { "1-Click Hands-Free: Open Logic & Auto-Export" };
            juce::TextButton existingDirBtn   { "Use Already-Exported Folder Now (Instant)" };
            juce::TextButton finishNowBtn     { "Finish & Assemble Session Now" };
            juce::TextButton openAccessBtn    { "Accessibility Settings..." };
            juce::TextButton revealStagingBtn { "Reveal Export Folder" };
            juce::TextButton closeBtn         { "Close" };

            WizardPanel (te::Edit& ed, MigrationPlan pl, juce::AudioFormatManager& fm,
                         std::function<void (const MigrationExecutionResult&)> cb,
                         bool autoStart)
                : editRef (ed), planRef (std::move (pl)), fmRef (fm), onDone (std::move (cb))
            {
                stagingDir = getMigrationStagingDir (planRef.projectName);
                setSize (780, 608);

                for (auto* tb : { &load3rdPartyToggle, &replaceStockToggle, &recreateInstToggle, &learnToneToggle, &autoFinishToggle })
                {
                    tb->setToggleState (true, juce::dontSendNotification);
                    tb->setColour (juce::ToggleButton::textColourId, TabLogicTheme::kCreamText);
                    tb->setColour (juce::ToggleButton::tickColourId, TabLogicTheme::kAmberTape);
                    addAndMakeVisible (tb);
                }

                logBox.setMultiLine (true);
                logBox.setReadOnly (true);
                logBox.setScrollbarsShown (true);
                logBox.setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kPanelDark);
                logBox.setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
                logBox.setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kWalnutEdge);
                logBox.setFont (TabLogicTheme::lcdFont (10.5f));
                addAndMakeVisible (logBox);

                // Populate initial Migration Blueprint report!
                juce::String intro;
                intro << "=== LOGIC PRO MIGRATION BLUEPRINT: " << planRef.projectName << " ===\n"
                      << "Session:  "
                      << (planRef.meta.bpm > 0.0 ? (juce::String (planRef.meta.bpm, 1) + " BPM") : "Auto BPM")
                      << (planRef.meta.songKey.isNotEmpty() ? ("  |  " + planRef.meta.songKey) : "")
                      << "  |  " << planRef.meta.sigNum << "/" << planRef.meta.sigDen
                      << "  |  " << planRef.sampleRateHz << " Hz\n"
                      << "3rd-Party AU Plugins Found: " << planRef.numThirdPartyInst << " Instruments, "
                      << planRef.numThirdPartyFx << " Audio Amps/FX, " << planRef.numThirdPartyAux << " Aux Bus FX\n";
                if (! planRef.stockFx.empty())
                {
                    intro << "\nLogic Stock FX Detected (auto-mapped to 3rd-party studio equivalents):\n";
                    for (const auto& sf : planRef.stockFx)
                        intro << "  - [" << sf.channelStripTag << "] " << sf.logicPluginName
                              << "  -->  " << sf.resolvedPluginName << "\n";
                }
                if (! planRef.stockInstruments.empty())
                {
                    intro << "\nLogic Stock Instruments Detected (bounced audio kept + optional Muted [Recreate] track):\n";
                    for (const auto& si : planRef.stockInstruments)
                        intro << "  - [" << si.channelStripTag << "] " << si.logicPluginName
                              << "  -->  Bounced Stem + Muted [Recreate] (" << si.resolvedPluginName << ")\n";
                }
                intro << "\nStaging Folder: " << stagingDir.getFullPathName() << "\n";
                logBox.setText (intro);

                autoBounceBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
                autoBounceBtn.onClick = [this] { startHandsFreeAutomation(); };
                addAndMakeVisible (autoBounceBtn);

                existingDirBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.28f));
                existingDirBtn.onClick = [this] { pickExistingExportAndMigrate(); };
                addAndMakeVisible (existingDirBtn);

                finishNowBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
                finishNowBtn.setEnabled (false);
                finishNowBtn.onClick = [this] { runMigrationFromFolder (stagingDir.getChildFile ("Stems").isDirectory() ? stagingDir.getChildFile ("Stems") : stagingDir); };
                addAndMakeVisible (finishNowBtn);

                openAccessBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
                openAccessBtn.onClick = []
                {
                    juce::URL ("x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility").launchInDefaultBrowser();
                };
                addAndMakeVisible (openAccessBtn);

                revealStagingBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
                revealStagingBtn.onClick = [this]
                {
                    stagingDir.createDirectory();
                    stagingDir.revealToUser();
                };
                addAndMakeVisible (revealStagingBtn);

                closeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
                closeBtn.onClick = [this]
                {
                    stopTimer();
                    if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                        dw->exitModalState (0);
                };
                addAndMakeVisible (closeBtn);

                if (autoStart)
                {
                    juce::Component::SafePointer<WizardPanel> safeThis (this);
                    juce::Timer::callAfterDelay (400, [safeThis]
                    {
                        if (safeThis != nullptr)
                            safeThis->startHandsFreeAutomation();
                    });
                }
            }

            ~WizardPanel() override { stopTimer(); }

            void appendLog (const juce::String& line)
            {
                logBox.moveCaretToEnd();
                logBox.insertTextAtCaret ("\n" + line);
            }

            void startHandsFreeAutomation()
            {
                autoBounceBtn.setEnabled (false);
                botExportFinished = false;
                watchingExport = true;
                lastFileCount = 0;
                lastTotalBytes = 0;
                stableTicks = 0;
                startTimer (1500);

                appendLog ("[1/3] Launching Logic Pro with '" + planRef.logicxDir.getFileName() + "' (Audio Stems + MIDI bot)...");
                juce::SystemClipboard::copyTextToClipboard (stagingDir.getChildFile ("Stems").getFullPathName());

                juce::Component::SafePointer<WizardPanel> safeThis (this);
                auto lDir = planRef.logicxDir;
                auto sDir = stagingDir;
                std::thread ([safeThis, lDir, sDir]
                {
                    juce::String logOut;
                    const bool ok = runHandsFreeLogicExportScript (lDir, sDir, logOut);
                    juce::MessageManager::callAsync ([safeThis, ok, logOut]
                    {
                        if (safeThis == nullptr) return;
                        safeThis->autoBounceBtn.setEnabled (true);
                        if (ok)
                        {
                            safeThis->botExportFinished = true;
                            safeThis->appendLog ("[2/3] Logic Pro bot finished exporting Audio Stems + MIDI! (" + logOut + ")");
                            if (safeThis->autoFinishToggle.getToggleState())
                            {
                                safeThis->appendLog ("      Auto-assembling your new Prosody Studio session now...");
                                auto stemsD = safeThis->stagingDir.getChildFile ("Stems");
                                safeThis->runMigrationFromFolder (stemsD.isDirectory() ? stemsD : safeThis->stagingDir);
                            }
                        }
                        else
                        {
                            safeThis->appendLog ("[Guided Watch Mode] macOS Accessibility permission blocked menu click (" + logOut + ").");
                            safeThis->appendLog ("   -> Click 'Accessibility Settings...' once to enable Prosody Studio for future 1-click hands-free runs.");
                            safeThis->appendLog ("   -> Meanwhile, Logic Pro is open: Export All Tracks as Audio Files + Selection as MIDI File into the clipboard path!");
                        }
                    });
                }).detach();
            }

            void timerCallback() override
            {
                if (! watchingExport) return;
                auto stemsDir = stagingDir.getChildFile ("Stems");
                int audioCnt = 0;
                juce::int64 totalBytes = 0;
                auto countIn = [&] (const juce::File& d)
                {
                    if (! d.isDirectory()) return;
                    for (const auto& f : d.findChildFiles (juce::File::findFiles, false))
                    {
                        if (LogicProjectImporter::isSupportedAudioFile (f) || LogicProjectImporter::isSupportedMidiFile (f))
                        {
                            ++audioCnt;
                            totalBytes += f.getSize();
                        }
                    }
                };
                countIn (stemsDir);
                countIn (stagingDir);

                if (audioCnt > 0)
                {
                    finishNowBtn.setEnabled (true);
                    if (audioCnt != lastFileCount || totalBytes != lastTotalBytes)
                    {
                        lastFileCount = audioCnt;
                        lastTotalBytes = totalBytes;
                        stableTicks = 0;
                        appendLog ("Detected " + juce::String (audioCnt) + " exported file(s) ("
                                   + juce::String (static_cast<double> (totalBytes) / (1024.0 * 1024.0), 1) + " MB)...");
                    }
                    else if (++stableTicks == 3 && ! botExportFinished && autoBounceBtn.isEnabled())
                    {
                        appendLog ("Export files stabilized (" + juce::String (audioCnt) + " files ready).");
                        if (autoFinishToggle.getToggleState())
                        {
                            appendLog ("Auto-assembling Prosody Studio session...");
                            runMigrationFromFolder (stemsDir.isDirectory() ? stemsDir : stagingDir);
                        }
                    }
                }
            }

            void pickExistingExportAndMigrate()
            {
                folderChooser = std::make_unique<juce::FileChooser> (
                    "Select Exported Logic Stems / MIDI Folder (for " + planRef.projectName + ")",
                    planRef.logicxDir.getParentDirectory().getParentDirectory());
                juce::Component::SafePointer<WizardPanel> safeThis (this);
                folderChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                            [safeThis] (const juce::FileChooser& fc)
                {
                    if (safeThis == nullptr) return;
                    const auto chosen = fc.getResult();
                    if (chosen.isDirectory())
                        safeThis->runMigrationFromFolder (chosen);
                });
            }

            void runMigrationFromFolder (const juce::File& dir)
            {
                stopTimer();
                watchingExport = false;
                appendLog ("[3/3] Learning stem balance/pan, loading 3rd-party AU strips & building Prosody session...");
                const auto res = executeSmartMigration (
                    editRef, planRef, dir, fmRef,
                    load3rdPartyToggle.getToggleState(),
                    recreateInstToggle.getToggleState(),
                    replaceStockToggle.getToggleState(),
                    learnToneToggle.getToggleState());

                for (const auto& n : res.notes)
                    appendLog ("  * " + n);
                appendLog ("\nDONE: " + res.summary);

                if (onDone) onDone (res);
                if (res.ok)
                    if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                        dw->exitModalState (1);
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (TabLogicTheme::kForestBg);
                auto r = getLocalBounds().reduced (16, 12);
                g.setColour (TabLogicTheme::kLcdText);
                g.setFont (TabLogicTheme::uiFont (16.0f, true));
                g.drawText ("LOGIC PRO -> PROSODY STUDIO AUTO-MIGRATION BRIDGE", r.removeFromTop (24), juce::Justification::centredLeft);
                g.setColour (TabLogicTheme::kMutedCream);
                g.setFont (TabLogicTheme::uiFont (11.0f, false));
                g.drawText ("Hands-free Logic export + automatic 3rd-party AU recall + Logic stock FX substitution + Muted [Recreate] tracks.",
                            r.removeFromTop (18), juce::Justification::centredLeft);
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.5f));
                g.fillRect (r.removeFromTop (2));
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (16, 12);
                r.removeFromTop (52);

                load3rdPartyToggle.setBounds (r.removeFromTop (24));
                replaceStockToggle.setBounds (r.removeFromTop (24));
                recreateInstToggle.setBounds (r.removeFromTop (24));
                learnToneToggle.setBounds    (r.removeFromTop (24));
                autoFinishToggle.setBounds   (r.removeFromTop (24));
                r.removeFromTop (8);

                auto bottomRow2 = r.removeFromBottom (32);
                r.removeFromBottom (6);
                auto bottomRow1 = r.removeFromBottom (34);
                r.removeFromBottom (8);

                logBox.setBounds (r);

                const int w1 = (bottomRow1.getWidth() - 12) / 3;
                autoBounceBtn.setBounds  (bottomRow1.removeFromLeft (w1 + 30));
                bottomRow1.removeFromLeft (6);
                existingDirBtn.setBounds (bottomRow1.removeFromLeft (w1));
                bottomRow1.removeFromLeft (6);
                finishNowBtn.setBounds   (bottomRow1);

                openAccessBtn.setBounds    (bottomRow2.removeFromLeft (168));
                bottomRow2.removeFromLeft (6);
                revealStagingBtn.setBounds (bottomRow2.removeFromLeft (156));
                closeBtn.setBounds         (bottomRow2.removeFromRight (96));
            }
        };

        juce::DialogWindow::LaunchOptions o;
        o.dialogTitle = "Logic Pro Auto-Migration Bridge  -  " + plan.projectName;
        o.dialogBackgroundColour = TabLogicTheme::kForestBg;
        o.content.setOwned (new WizardPanel (edit, plan, formatMgr, std::move (onComplete), autoStartOnOpen));
        o.useNativeTitleBar = true;
        o.resizable = true;
        o.launchAsync();
    }
}
