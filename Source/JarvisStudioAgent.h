#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "FlexPitchEngine.h"
#include "FlexWarpEngine.h"
#include "TrackSends.h"
#include "EqWindow.h"
#include "ChannelStripPresets.h"
#include "PluginSlotMenu.h"
#include "AudioTakesAndFades.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <set>
#include <thread>
#include <vector>

namespace te = tracktion;

/**
 * Jarvis Studio Agent — Intelligent Multi-Step Hands-Free Producer & Audio Engineer:
 *  - Understands compound natural-language requests (offline + optional live Gemini 2.5 Flash planner),
 *    e.g. "tune these lyrics on this vocal line so 90% on key, sort the gain on these 3 tracks"
 *  - Two real execution modes:
 *      1. Background: runs heavy YIN pitch-tuning, RMS/LUFS gain analysis & Flex Warp off the UI thread
 *         so you can keep editing in Piano Roll / Timeline / Mixer uninterrupted while a live progress pill updates.
 *      2. Watch Live: steps visibly through every track in real time — focuses the track, glides faders
 *         smoothly, applies EQ/FX/pitch tuning, and narrates each step in a live checklist with Stop & Undo All.
 *  - Full multi-track Undo Bundle restores every modified track's strip AND original untuned vocal WAVs!
 */
class JarvisStudioAgent : private juce::Timer
{
public:
    enum class ExecutionMode { Background, WatchLive };
    enum class StepStatus    { Pending, Running, Done, Failed, Skipped };

    enum class StepKind
    {
        TuneVocalPitch,
        GainStageTracks,
        AutoMixSession,
        AutoMasterSession,
        MatchTrackTiming,
        AdjustTrackMix,
        ShapeTrackEqAndFx,
        EditTrackAudio,
        OpenMelodyne,
        WriteMidiChords
    };

    struct Step
    {
        StepKind kind = StepKind::AdjustTrackMix;
        StepStatus status = StepStatus::Pending;
        juce::String title;
        juce::String detail;
        juce::String resultNote;

        std::vector<int> targetTrackIndices;
        int refTrackIndex = -1;

        // Vocal pitch tuning (ProsodyFlexPitch)
        float pitchCorrectPct = 85.0f;
        juce::String keyOverride;

        // Gain staging & mix
        double targetRmsDb = -16.0;
        bool setVolDelta = false;
        float volDeltaDb = 0.0f;
        bool setVolExact = false;
        float volExactDb = 0.0f;
        bool setPan = false;
        float pan = 0.0f;
        bool setMute = false;
        bool muteVal = false;
        bool setSolo = false;
        bool soloVal = false;

        // Sends & EQ & Plugins
        bool hasEq = false;
        RevampEqState eqState;
        juce::StringArray pluginQueries;
        bool setBus1 = false;
        double bus1Db = -11.0;
        juce::String bus1Label, bus1Needle;
        bool setBus2 = false;
        double bus2Db = -14.0;
        juce::String bus2Label, bus2Needle;

        // Audio editing
        bool runNormalize = false;
        bool runStripSilence = false;
        bool runReverse = false;
        bool runFadeIn = false;
        bool runFadeOut = false;
        double fadeInBars = 1.0;
        double fadeOutBars = 2.0;

        // Genre / style / chords
        juce::String styleName;
        juce::String chordStyle;
    };

    struct Plan
    {
        juce::String prompt;
        juce::String summary;
        juce::String producerReply;
        bool plannedByCloudAi = false;
        std::vector<Step> steps;
        bool isValid() const noexcept { return ! steps.empty(); }
    };

    struct DiagnosticFinding
    {
        juce::String severity; // "HIGH", "MED", "OK"
        juce::String category; // "Pitch", "Clipping", "Mud / Clash", "Vocal Masking", "Headroom"
        juce::String message;
    };

    struct DiagnosticReport
    {
        std::vector<DiagnosticFinding> findings;
        Plan fixPlan;
        juce::String summaryText;
    };

    struct ReferenceMatchReport
    {
        bool ok = false;
        juce::String refName;
        double refRmsDb = -14.0;
        double mixRmsDb = -18.0;
        double refStereoWidth = 0.35;
        std::array<double, 5> bandDeltaDb { 0.0, 0.0, 0.0, 0.0, 0.0 }; // Sub, LowMid, Mid, Presence, Air
        juce::String summaryText;
        Plan matchPlan;
    };

    struct TrackUndoEntry
    {
        int trackIndex = -1;
        std::unique_ptr<juce::XmlElement> stripXml;
        struct ClipFileBackup { juce::String clipId; juce::File origFile; float origGainDb = 0.0f; bool origRev = false; };
        std::vector<ClipFileBackup> clipBackups;
    };

    explicit JarvisStudioAgent (te::Edit& editToUse)
        : edit (editToUse)
    {
        formatMgr.registerBasicFormats();
    }

    ~JarvisStudioAgent() override
    {
        aliveFlag->store (false);
        cancel();
    }

    void setExecutionMode (ExecutionMode m) noexcept { execMode = m; }
    ExecutionMode getExecutionMode() const noexcept  { return execMode; }
    bool isRunning() const noexcept                  { return running.load(); }
    bool canUndo() const noexcept                    { return ! undoBundle.empty(); }
    const Plan& getActivePlan() const noexcept       { return activePlan; }
    int getCurrentStepIndex() const noexcept         { return currentStepIdx; }

    // Callbacks wired to AiAssistantView & MainComponent
    std::function<void (const Plan&, int activeIdx, bool isRunning, ExecutionMode mode)> onPlanUpdated;
    std::function<void (int trackIdx, const juce::String& hintPane)> onWatchFocusTrack;
    std::function<void ()> onMixChanged;
    std::function<void (const juce::String&)> onStatusMessage;
    std::function<void (const juce::String&)> onFinishedSummary;

    // =========================================================================
    // SMART MULTI-STEP PLANNER (COMPOUND NATURAL LANGUAGE -> REAL DSP STEPS)
    // =========================================================================
    static juce::String inferTrackRole (const te::AudioTrack& t)
    {
        const auto nm = t.getName().toLowerCase();
        if (nm.contains ("vox") || nm.contains ("vocal") || nm.contains ("voice") || nm.contains ("lyric") || nm.contains ("sing")) return "Vocal";
        if (nm.contains ("bass") || nm.contains ("808") || nm.contains ("sub")) return "Bass";
        if (nm.contains ("drum") || nm.contains ("kick") || nm.contains ("snare") || nm.contains ("perc") || nm.contains ("hat")) return "Drums";
        if (nm.contains ("piano") || nm.contains ("key") || nm.contains ("rhodes") || nm.contains ("organ") || nm.contains ("ep")) return "Keys";
        if (nm.contains ("gtr") || nm.contains ("guitar") || nm.contains ("acoustic") || nm.contains ("amp")) return "Guitar";
        if (nm.contains ("pad") || nm.contains ("synth") || nm.contains ("string") || nm.contains ("atmos")) return "Synth";
        return "Track";
    }

    static double extractFirstNumber (const juce::String& text, double fallback)
    {
        juce::String num;
        bool seen = false;
        for (int i = 0; i < text.length(); ++i)
        {
            const auto ch = text[i];
            if (juce::CharacterFunctions::isDigit (ch) || (ch == '.' && seen)
                || (ch == '-' && ! seen && i + 1 < text.length() && juce::CharacterFunctions::isDigit (text[i + 1])))
            {
                num += ch;
                if (juce::CharacterFunctions::isDigit (ch)) seen = true;
            }
            else if (seen) break;
        }
        return seen ? num.getDoubleValue() : fallback;
    }

    static float extractPitchPercent (const juce::String& clause)
    {
        const auto low = clause.toLowerCase();
        const int pctPos = low.indexOfChar ('%');
        if (pctPos > 0)
        {
            int start = pctPos - 1;
            while (start > 0 && (juce::CharacterFunctions::isDigit (low[start - 1]) || low[start - 1] == '.'))
                --start;
            const double v = low.substring (start, pctPos).getDoubleValue();
            if (v > 0.0)
                return static_cast<float> (juce::jlimit (10.0, 100.0, v));
        }
        if (low.contains ("hard") || low.contains ("100") || low.contains ("exact") || low.contains ("locked"))
            return 100.0f;
        if (low.contains ("gentle") || low.contains ("subtle") || low.contains ("natural") || low.contains ("light"))
            return 65.0f;
        return 85.0f;
    }

    static juce::String extractKeyOverride (const juce::String& clause, const juce::String& defaultKey)
    {
        const auto low = clause.toLowerCase();
        static const char* kRoots[] = { "c#", "db", "d#", "eb", "f#", "gb", "g#", "ab", "a#", "bb", "c", "d", "e", "f", "g", "a", "b" };
        static const char* kDisp[]  = { "C#", "Db", "D#", "Eb", "F#", "Gb", "G#", "Ab", "A#", "Bb", "C", "D", "E", "F", "G", "A", "B" };
        for (int i = 0; i < 17; ++i)
        {
            const juce::String r (kRoots[i]);
            if (low.contains ("in " + r + " minor") || low.contains ("key of " + r + " minor") || low.contains ("to " + r + " minor"))
                return juce::String (kDisp[i]) + " minor";
            if (low.contains ("in " + r + " major") || low.contains ("key of " + r + " major") || low.contains ("to " + r + " major"))
                return juce::String (kDisp[i]) + " major";
        }
        return defaultKey.isNotEmpty() ? defaultKey : "G major";
    }

    std::vector<int> resolveTargetTracks (const juce::String& clause, int selectedTrackIdx, bool preferVocal = false) const
    {
        const auto low = clause.toLowerCase();
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int n = tracks.size();
        if (n <= 0) return {};

        std::vector<int> result;
        auto addUnique = [&] (int idx)
        {
            if (idx >= 0 && idx < n && std::find (result.begin(), result.end(), idx) == result.end())
                result.push_back (idx);
        };

        // 1. "all tracks" / "whole song" / "every track" / "entire session"
        if (low.contains ("all track") || low.contains ("every track") || low.contains ("whole song") || low.contains ("entire"))
        {
            for (int i = 0; i < n; ++i) addUnique (i);
            return result;
        }

        // 2. "these N tracks" / "first N tracks" / "next N tracks" (e.g. "sort the gain on these 3 tracks")
        for (const char* kw : { "these ", "first ", "next " })
        {
            const int pos = low.indexOf (kw);
            if (pos >= 0 && low.indexOf (pos, "track") >= 0)
            {
                const int cnt = juce::jlimit (1, n, static_cast<int> (extractFirstNumber (low.substring (pos + juce::String (kw).length()), 3.0)));
                int startIdx = (juce::String (kw) == "first ") ? 0 : juce::jlimit (0, n - 1, selectedTrackIdx);
                if (startIdx + cnt > n) startIdx = juce::jmax (0, n - cnt);
                for (int i = 0; i < cnt && (startIdx + i) < n; ++i)
                    addUnique (startIdx + i);
                if (! result.empty()) return result;
            }
        }

        // 3. Explicit track numbers: "tracks 1, 2 and 3", "tracks 2-4", "track 2"
        const int trPos = low.indexOf ("track");
        if (trPos >= 0)
        {
            const auto tail = low.substring (trPos + 5);
            // Range like "2-4" or "2 to 4"
            const int dashPos = tail.indexOfChar ('-');
            if (dashPos > 0 && dashPos < 6)
            {
                const int a = static_cast<int> (extractFirstNumber (tail.substring (0, dashPos), -1));
                const int b = static_cast<int> (extractFirstNumber (tail.substring (dashPos + 1), -1));
                if (a >= 1 && b >= a)
                    for (int k = a; k <= juce::jmin (n, b); ++k) addUnique (k - 1);
            }
            if (result.empty())
            {
                auto toks = juce::StringArray::fromTokens (tail, " ,&+", "");
                for (const auto& tk : toks)
                {
                    if (tk.containsOnly ("0123456789") && tk.isNotEmpty())
                    {
                        const int num = tk.getIntValue();
                        if (num >= 1 && num <= n) addUnique (num - 1);
                    }
                    else if (tk != "s" && tk != "and" && ! result.empty())
                    {
                        break;
                    }
                }
            }
            if (! result.empty()) return result;
        }

        // 4. Match real track names & musical roles by specificity score (so "Backing Vocal" beats "Lead Vocal"!)
        static const std::pair<const char*, const char*> kAliases[] = {
            { "vocal", "vox" }, { "vox", "vocal" }, { "lyric", "vocal" }, { "sing", "vocal" },
            { "guitar", "gtr" }, { "gtr", "guitar" }, { "piano", "key" }, { "keys", "piano" },
            { "drum", "perc" }, { "kick", "drum" }, { "bass", "sub" }, { "pad", "synth" }, { "synth", "pad" }
        };
        std::vector<std::pair<int, int>> scored; // { score, trackIdx }
        for (int i = 0; i < n; ++i)
        {
            const auto tn = tracks[i]->getName().toLowerCase();
            int score = 0;
            if (tn.length() >= 3 && low.contains (tn))
                score += 12;
            auto words = juce::StringArray::fromTokens (tn, " _-/", "");
            for (const auto& w : words)
                if (w.length() >= 3 && low.contains (w))
                    score += 3;
            if (score > 0)
                scored.push_back ({ score, i });
        }
        if (! scored.empty())
        {
            std::stable_sort (scored.begin(), scored.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });
            const int bestScore = scored.front().first;
            // Keep exact/strong matches (if one track matched full name >=12, don't pollute with weak partial word matches!)
            const int cutoff = (bestScore >= 12) ? 12 : bestScore;
            for (const auto& [sc, idx] : scored)
                if (sc >= cutoff)
                    addUnique (idx);
        }
        if (result.empty())
        {
            for (const auto& [k1, k2] : kAliases)
            {
                if (low.contains (k1))
                {
                    for (int i = 0; i < n; ++i)
                    {
                        const auto tn = tracks[i]->getName().toLowerCase();
                        if (tn.contains (k1) || tn.contains (k2))
                            addUnique (i);
                    }
                }
            }
        }
        if (result.empty() && preferVocal)
        {
            for (int i = 0; i < n; ++i)
                if (inferTrackRole (*tracks[i]) == "Vocal")
                    { addUnique (i); break; }
        }
        if (result.empty())
            addUnique (juce::jlimit (0, n - 1, selectedTrackIdx));
        return result;
    }

    static juce::StringArray splitCompoundPrompt (const juce::String& prompt)
    {
        // Split cleanly into individual producer tasks while preserving "tracks 1, 2 and 3"!
        juce::String normalized = prompt.trim();
        normalized = normalized.replace (" and then ", " | ", true);
        normalized = normalized.replace (" then ",     " | ", true);
        normalized = normalized.replace (" also ",     " | ", true);
        normalized = normalized.replace (";",          " | ");

        // Split commas unless followed by a digit ("tracks 1, 2")
        juce::String withSplits;
        for (int i = 0; i < normalized.length(); ++i)
        {
            if (normalized[i] == ',')
            {
                int next = i + 1;
                while (next < normalized.length() && normalized[next] == ' ') ++next;
                if (next < normalized.length() && juce::CharacterFunctions::isDigit (normalized[next]))
                    withSplits += ',';
                else
                    withSplits += " | ";
            }
            else
            {
                withSplits += normalized[i];
            }
        }

        // Also split " and " when the right side starts with a clear action verb!
        static const char* kActionVerbs[] = {
            "tune ", "pitch ", "sort ", "gain", "level ", "balance ", "mix ", "master ",
            "align ", "match ", "cut ", "boost ", "add ", "turn ", "set ", "pan ",
            "mute ", "unmute ", "solo ", "normalize ", "normalise ", "strip ", "reverse ",
            "fade ", "make ", "polish ", "open ", "write "
        };
        for (const char* v : kActionVerbs)
            withSplits = withSplits.replace (juce::String (" and ") + v, juce::String (" | ") + v, true);

        juce::StringArray raw = juce::StringArray::fromTokens (withSplits, "|", "");
        juce::StringArray clauses;
        for (auto& r : raw)
        {
            auto c = r.trim();
            if (c.length() >= 3) clauses.add (c);
        }
        if (clauses.isEmpty() && prompt.trim().isNotEmpty())
            clauses.add (prompt.trim());
        return clauses;
    }

    Plan buildPlanFromPrompt (const juce::String& prompt, int selectedTrackIdx,
                              const juce::String& songKey, const juce::String& styleName) const
    {
        Plan plan;
        plan.prompt = prompt.trim();
        if (plan.prompt.isEmpty()) return plan;

        auto tracks = TrackSendsState::getMusicalTracks (edit);
        auto trackListStr = [&] (const std::vector<int>& idxs) -> juce::String
        {
            juce::StringArray names;
            for (int idx : idxs)
                if (idx >= 0 && idx < tracks.size())
                    names.add (tracks[idx]->getName());
            if (names.isEmpty()) return "Selected Track";
            if (names.size() <= 3) return names.joinIntoString (", ");
            return juce::String (names.size()) + " tracks";
        };

        const auto clauses = splitCompoundPrompt (plan.prompt);
        for (const auto& clause : clauses)
        {
            const auto p = clause.toLowerCase();

            // 1. Vocal / Melody Pitch Tuning ("tune these lyrics on this vocal line so 90% on key")
            if ((p.contains ("tune") || p.contains ("pitch") || p.contains ("on key") || p.contains ("in key") || p.contains ("autotune"))
                && ! p.contains ("melodyne"))
            {
                Step s;
                s.kind = StepKind::TuneVocalPitch;
                s.targetTrackIndices = resolveTargetTracks (clause, selectedTrackIdx, true);
                s.pitchCorrectPct = extractPitchPercent (clause);
                s.keyOverride = extractKeyOverride (clause, songKey);
                s.title = "Tune " + trackListStr (s.targetTrackIndices) + " (" + juce::String (juce::roundToInt (s.pitchCorrectPct)) + "% " + s.keyOverride + ")";
                s.detail = "YIN pitch detection + key-aware scale snapping (" + s.keyOverride + ") + overlap-add resynthesis";
                plan.steps.push_back (std::move (s));
                continue;
            }
            if (p.contains ("melodyne"))
            {
                Step s;
                s.kind = StepKind::OpenMelodyne;
                s.targetTrackIndices = resolveTargetTracks (clause, selectedTrackIdx, true);
                s.title = "Open Melodyne on " + trackListStr (s.targetTrackIndices);
                s.detail = "Insert Melodyne at Slot 1 before EQ & compression";
                plan.steps.push_back (std::move (s));
                continue;
            }

            // 2. Multi-Track Gain Staging ("sort the gain on these 3 tracks", "gain stage tracks 1, 2, 3")
            if ((p.contains ("gain") || p.contains ("level") || p.contains ("headroom"))
                && (p.contains ("sort") || p.contains ("stage") || p.contains ("fix") || p.contains ("balance")
                    || p.contains ("clean") || p.contains ("set") || p.contains ("these ") || p.contains ("tracks")))
            {
                Step s;
                s.kind = StepKind::GainStageTracks;
                s.targetTrackIndices = resolveTargetTracks (clause, selectedTrackIdx, false);
                if (s.targetTrackIndices.size() == 1 && (p.contains ("sort") || p.contains ("balance") || p.contains ("all")))
                {
                    s.targetTrackIndices.clear();
                    for (int i = 0; i < tracks.size(); ++i) s.targetTrackIndices.push_back (i);
                }
                s.targetRmsDb = -16.0;
                s.title = "Gain-Stage " + trackListStr (s.targetTrackIndices);
                s.detail = "Measure real audio RMS/Peak & balance faders cleanly with -6 dBFS master headroom";
                plan.steps.push_back (std::move (s));
                continue;
            }

            // 3. Track Timing Match (Signalsmith Flex Time)
            if ((p.contains ("timing") || p.contains ("align") || p.contains ("sync"))
                && (p.contains ("match") || p.contains ("align") || p.contains ("tighten") || p.contains ("to ")))
            {
                Step s;
                s.kind = StepKind::MatchTrackTiming;
                int tgtI = selectedTrackIdx;
                int refI = -1;
                const int toPos = p.lastIndexOf (" to ");
                if (toPos > 0)
                {
                    auto tv = resolveTargetTracks (clause.substring (0, toPos), selectedTrackIdx);
                    auto rv = resolveTargetTracks (clause.substring (toPos + 4), 0);
                    if (! tv.empty()) tgtI = tv.front();
                    if (! rv.empty()) refI = rv.front();
                }
                if (refI < 0 || refI == tgtI)
                    refI = (tgtI == 0 && tracks.size() > 1) ? 1 : 0;
                s.targetTrackIndices = { tgtI };
                s.refTrackIndex = refI;
                const juce::String refName = (refI >= 0 && refI < tracks.size()) ? tracks[refI]->getName() : "Track 1";
                s.title = "Match Timing: " + trackListStr (s.targetTrackIndices) + " -> " + refName;
                s.detail = "Detect transients & groove-lock via Signalsmith Flex Time";
                plan.steps.push_back (std::move (s));
                continue;
            }

            // 4. Auto Master (Ozone 12 + Headroom)
            if (p.contains ("master") || p.contains ("ozone") || p.contains ("lufs"))
            {
                Step s;
                s.kind = StepKind::AutoMasterSession;
                s.styleName = styleName;
                s.title = "Auto-Master (" + styleName + " + Ozone 12)";
                s.detail = "Measure LUFS/Peak, prep -6 dBFS headroom, load & open Ozone 12";
                plan.steps.push_back (std::move (s));
                continue;
            }

            // 5. Auto Mix Whole Session
            if ((p.contains ("auto mix") || p.contains ("automix") || p.contains ("mix my") || p.contains ("mix the")
                 || p.contains ("whole song") || p.contains ("balance the mix"))
                && ! p.contains ("reverb") && ! p.contains ("delay"))
            {
                Step s;
                s.kind = StepKind::AutoMixSession;
                s.styleName = styleName;
                for (int i = 0; i < tracks.size(); ++i) s.targetTrackIndices.push_back (i);
                s.title = "Auto-Mix Session (" + styleName + ")";
                s.detail = "Gain-stage roles, carve 280 Hz masking mud, add vocal clarity & stereo spread";
                plan.steps.push_back (std::move (s));
                continue;
            }

            // 6. Audio Edits (Strip Silence / Normalize / Reverse / Fade)
            if (p.contains ("strip silence") || p.contains ("trim silence") || p.contains ("remove silence")
                || p.contains ("reverse") || p.contains ("normalize") || p.contains ("normalise")
                || p.contains ("fade out") || p.contains ("fade in"))
            {
                Step s;
                s.kind = StepKind::EditTrackAudio;
                s.targetTrackIndices = resolveTargetTracks (clause, selectedTrackIdx);
                juce::StringArray ops;
                if (p.contains ("strip silence") || p.contains ("trim silence") || p.contains ("remove silence"))
                    { s.runStripSilence = true; ops.add ("Strip Silence"); }
                if (p.contains ("reverse"))
                    { s.runReverse = true; ops.add ("Reverse"); }
                if (p.contains ("normalize") || p.contains ("normalise"))
                    { s.runNormalize = true; ops.add ("Normalize -1 dBFS"); }
                if (p.contains ("fade in"))
                    { s.runFadeIn = true; s.fadeInBars = juce::jlimit (0.25, 8.0, extractFirstNumber (p, 1.0)); ops.add ("Fade In"); }
                if (p.contains ("fade out"))
                    { s.runFadeOut = true; s.fadeOutBars = juce::jlimit (0.25, 8.0, extractFirstNumber (p, 2.0)); ops.add ("Fade Out"); }
                s.title = ops.joinIntoString (" + ") + " on " + trackListStr (s.targetTrackIndices);
                s.detail = "Apply clean non-destructive audio clip edit";
                plan.steps.push_back (std::move (s));
                continue;
            }

            // 7. 80s Funk Guitar / Creative Tone / EQ / Plugin Chains
            if ((p.contains ("80s") && (p.contains ("funk") || p.contains ("guitar") || p.contains ("gtr")))
                || p.contains ("mud") || p.contains ("brighter") || p.contains ("warmer") || p.contains ("warmth")
                || p.contains ("high pass") || p.contains ("highpass") || p.contains ("polish")
                || p.contains ("punch") || p.contains ("chain") || p.contains ("eq"))
            {
                Step s;
                s.kind = StepKind::ShapeTrackEqAndFx;
                s.targetTrackIndices = resolveTargetTracks (clause, selectedTrackIdx);
                s.eqState = RevampEqState::makeDefault();
                s.eqState.enabled = true;
                s.hasEq = true;

                if (p.contains ("80s") && (p.contains ("funk") || p.contains ("guitar") || p.contains ("gtr")))
                {
                    s.eqState.bands[0].enabled = true; s.eqState.bands[0].frequencyHz = 115.0;
                    s.eqState.bands[2].enabled = true; s.eqState.bands[2].frequencyHz = 380.0;  s.eqState.bands[2].gainDb = -2.6;
                    s.eqState.bands[4].enabled = true; s.eqState.bands[4].frequencyHz = 4200.0; s.eqState.bands[4].gainDb = 4.0;
                    s.eqState.bands[5].enabled = true; s.eqState.bands[5].frequencyHz = 8500.0; s.eqState.bands[5].gainDb = 2.6;
                    s.pluginQueries = { "UADx 1176 FET", "FabFilter Pro-Q 4", "Chorus" };
                    s.setBus1 = true; s.bus1Db = -13.0; s.bus1Label = "80s Plate"; s.bus1Needle = "ValhallaVintageVerb";
                    s.setBus2 = true; s.bus2Db = -11.5; s.bus2Label = "Slap Delay"; s.bus2Needle = "H-Delay";
                    s.title = "80s Funk Guitar Chain on " + trackListStr (s.targetTrackIndices);
                    s.detail = "115 Hz HPF, +4 dB 4.2 kHz sparkle, 1176 + Chorus + H-Delay slap";
                }
                else if (p.contains ("mud") || p.contains ("clean up") || p.contains ("high pass") || p.contains ("highpass"))
                {
                    s.eqState.bands[0].enabled = true; s.eqState.bands[0].frequencyHz = 100.0;
                    s.eqState.bands[2].enabled = true; s.eqState.bands[2].frequencyHz = 290.0; s.eqState.bands[2].gainDb = -3.0;
                    s.title = "Clean Low-Mid Mud on " + trackListStr (s.targetTrackIndices);
                    s.detail = "100 Hz HPF + -3.0 dB surgical carve at 290 Hz";
                }
                else if (p.contains ("brighter") || p.contains ("air") || p.contains ("presence"))
                {
                    s.eqState.bands[4].enabled = true; s.eqState.bands[4].frequencyHz = 3600.0; s.eqState.bands[4].gainDb = 2.4;
                    s.eqState.bands[5].enabled = true; s.eqState.bands[5].frequencyHz = 10000.0; s.eqState.bands[5].gainDb = 2.8;
                    s.title = "Add Air & Presence on " + trackListStr (s.targetTrackIndices);
                    s.detail = "+2.4 dB presence (3.6 kHz) & +2.8 dB silk air shelf (10 kHz)";
                }
                else
                {
                    const auto role = (! s.targetTrackIndices.empty() && s.targetTrackIndices.front() < tracks.size())
                                          ? inferTrackRole (*tracks[s.targetTrackIndices.front()]) : "Track";
                    if (role == "Vocal")
                    {
                        s.pluginQueries = { "FabFilter Pro-Q 4", "UADx 1176 FET", "UADx LA-2A Tube" };
                        s.eqState.bands[0].enabled = true; s.eqState.bands[0].frequencyHz = 95.0;
                        s.eqState.bands[2].enabled = true; s.eqState.bands[2].frequencyHz = 280.0; s.eqState.bands[2].gainDb = -2.2;
                        s.eqState.bands[4].enabled = true; s.eqState.bands[4].frequencyHz = 3400.0; s.eqState.bands[4].gainDb = 2.6;
                        s.setBus1 = true; s.bus1Db = -10.5; s.bus1Label = "VintageVerb"; s.bus1Needle = "ValhallaVintageVerb";
                    }
                    else if (role == "Drums")
                    {
                        s.pluginQueries = { "FabFilter Pro-Q 4", "UADx API 2500", "Ozone 12 Impact" };
                        s.eqState.bands[0].enabled = true; s.eqState.bands[0].frequencyHz = 36.0;
                        s.eqState.bands[2].enabled = true; s.eqState.bands[2].frequencyHz = 300.0; s.eqState.bands[2].gainDb = -2.4;
                    }
                    else
                    {
                        s.pluginQueries = { "FabFilter Pro-Q 4", "Ozone 12 Vintage Tape" };
                        s.eqState.bands[0].enabled = true; s.eqState.bands[0].frequencyHz = 75.0;
                        s.eqState.bands[1].enabled = true; s.eqState.bands[1].gainDb = 1.6;
                        s.setBus1 = true; s.bus1Db = -11.0; s.bus1Label = "VintageVerb"; s.bus1Needle = "ValhallaVintageVerb";
                    }
                    s.title = styleName + " Polish on " + trackListStr (s.targetTrackIndices);
                    s.detail = "Musical EQ shaping + installed UADx / FabFilter / Ozone plugins";
                }
                plan.steps.push_back (std::move (s));
                continue;
            }

            // 8. Chords / MIDI Writer
            if (p.contains ("chord") || p.contains ("progression") || p.contains ("write"))
            {
                Step s;
                s.kind = StepKind::WriteMidiChords;
                s.targetTrackIndices = resolveTargetTracks (clause, selectedTrackIdx);
                s.keyOverride = extractKeyOverride (clause, songKey);
                s.chordStyle = (p.contains ("neo") || p.contains ("soul") || p.contains ("lofi")) ? "neosoul" : "worship";
                s.title = "Write 8-Bar " + s.chordStyle + " Chords (" + s.keyOverride + ")";
                s.detail = "Voice-led humanised chord progression on " + trackListStr (s.targetTrackIndices);
                plan.steps.push_back (std::move (s));
                continue;
            }

            // 9. Direct Mix Adjustments (Volume / Pan / Mute / Solo / Reverb / Delay Sends)
            {
                Step s;
                s.kind = StepKind::AdjustTrackMix;
                s.targetTrackIndices = resolveTargetTracks (clause, selectedTrackIdx);
                juce::StringArray acts;

                const bool isVol = p.contains ("volume") || p.contains ("louder") || p.contains ("quieter")
                                || (p.contains ("turn ") && (p.contains ("up") || p.contains ("down")))
                                || p.contains ("db");
                if (isVol)
                {
                    const bool down = p.contains ("down") || p.contains ("quieter") || p.contains ("lower") || p.contains ("reduce");
                    const double val = extractFirstNumber (p, 2.5);
                    if (p.contains ("set ") && p.contains (" to "))
                    {
                        s.setVolExact = true;
                        s.volExactDb = static_cast<float> (juce::jlimit (-60.0, 6.0, val));
                        acts.add ("Vol " + juce::String (s.volExactDb, 1) + " dB");
                    }
                    else
                    {
                        s.setVolDelta = true;
                        const double mag = (std::abs (val) > 0.05 && std::abs (val) <= 24.0) ? std::abs (val) : 2.5;
                        s.volDeltaDb = static_cast<float> (down ? -mag : mag);
                        acts.add ("Vol " + juce::String (s.volDeltaDb > 0 ? "+" : "") + juce::String (s.volDeltaDb, 1) + " dB");
                    }
                }
                if (p.contains ("pan ") || p.contains (" left") || p.contains (" right") || p.contains ("center"))
                {
                    s.setPan = true;
                    double pct = extractFirstNumber (p, 40.0);
                    if (pct > 1.0) pct = juce::jlimit (0.0, 100.0, pct) / 100.0;
                    if (p.contains ("center") || p.contains ("centre")) s.pan = 0.0f;
                    else if (p.contains ("left"))  s.pan = -static_cast<float> (juce::jlimit (0.1, 1.0, pct));
                    else if (p.contains ("right")) s.pan =  static_cast<float> (juce::jlimit (0.1, 1.0, pct));
                    acts.add ("Pan " + (std::abs (s.pan) < 0.02f ? juce::String ("C")
                                                                 : ((s.pan < 0 ? "L" : "R") + juce::String (juce::roundToInt (std::abs (s.pan) * 100.0f)))));
                }
                if (p.contains ("unmute"))    { s.setMute = true; s.muteVal = false; acts.add ("Unmute"); }
                else if (p.contains ("mute")) { s.setMute = true; s.muteVal = true;  acts.add ("Mute"); }
                if (p.contains ("unsolo"))    { s.setSolo = true; s.soloVal = false; acts.add ("Unsolo"); }
                else if (p.contains ("solo")) { s.setSolo = true; s.soloVal = true;  acts.add ("Solo"); }
                if (p.contains ("reverb") || p.contains ("verb"))
                {
                    s.setBus1 = true; s.bus1Db = p.contains ("subtle") ? -14.0 : -10.5;
                    s.bus1Label = "Valhalla"; s.bus1Needle = "ValhallaVintageVerb";
                    acts.add ("+ Valhalla Reverb");
                }
                if (p.contains ("delay") || p.contains ("echo"))
                {
                    s.setBus2 = true; s.bus2Db = p.contains ("subtle") ? -16.0 : -12.5;
                    s.bus2Label = "H-Delay"; s.bus2Needle = "H-Delay";
                    acts.add ("+ H-Delay");
                }

                if (! acts.isEmpty())
                {
                    s.title = trackListStr (s.targetTrackIndices) + ": " + acts.joinIntoString (", ");
                    s.detail = "Direct track mix adjustment";
                    plan.steps.push_back (std::move (s));
                }
            }
        }

        // If nothing matched a specific verb, default to musical polish on the selected track
        if (plan.steps.empty())
        {
            Step s;
            s.kind = StepKind::ShapeTrackEqAndFx;
            s.targetTrackIndices = resolveTargetTracks (plan.prompt, selectedTrackIdx);
            s.eqState = RevampEqState::makeDefault();
            s.eqState.enabled = true;
            s.eqState.bands[0].enabled = true; s.eqState.bands[0].frequencyHz = 80.0;
            s.eqState.bands[1].enabled = true; s.eqState.bands[1].gainDb = 1.5;
            s.hasEq = true;
            s.pluginQueries = { "FabFilter Pro-Q 4" };
            s.setBus1 = true; s.bus1Db = -11.5; s.bus1Label = "VintageVerb"; s.bus1Needle = "ValhallaVintageVerb";
            s.title = styleName + " Polish on " + trackListStr (s.targetTrackIndices);
            s.detail = "Warm EQ curve + Pro-Q 4 + Valhalla reverb send";
            plan.steps.push_back (std::move (s));
        }

        plan.summary = juce::String (static_cast<int> (plan.steps.size()))
                     + (plan.steps.size() == 1 ? " step: " : " steps: ")
                     + plan.steps.front().title
                     + (plan.steps.size() > 1 ? (" + " + juce::String (static_cast<int> (plan.steps.size()) - 1) + " more") : "");
        return plan;
    }

    // =========================================================================
    // LIVE GEMINI 3.8 FLASH STRUCTURED MULTI-STEP PLANNER
    // =========================================================================
    Plan parseGeminiPlanJson (const juce::String& jsonText, const juce::String& origPrompt,
                              int selectedTrackIdx, const juce::String& songKey, const juce::String& styleName) const
    {
        Plan plan;
        plan.prompt = origPrompt;
        const int b0 = jsonText.indexOfChar ('{');
        const int b1 = jsonText.lastIndexOfChar ('}');
        if (b0 < 0 || b1 <= b0) return plan;

        const auto parsed = juce::JSON::parse (jsonText.substring (b0, b1 + 1));
        auto* root = parsed.getDynamicObject();
        if (root == nullptr) return plan;

        plan.producerReply = root->getProperty ("reply").toString().trim();
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int numTr = tracks.size();

        auto* arr = root->getProperty ("steps").getArray();
        if (arr == nullptr || arr->isEmpty()) return plan;

        for (const auto& item : *arr)
        {
            auto* o = item.getDynamicObject();
            if (o == nullptr) continue;
            const auto k = o->getProperty ("kind").toString().trim().toLowerCase();

            Step s;
            s.styleName = styleName;
            s.keyOverride = o->getProperty ("key").toString().trim();
            if (s.keyOverride.isEmpty()) s.keyOverride = songKey.isNotEmpty() ? songKey : "G major";

            if (auto* tArr = o->getProperty ("tracks").getArray())
            {
                for (const auto& tv : *tArr)
                {
                    const int ti = static_cast<int> (tv);
                    if (ti >= 0 && ti < numTr)
                        s.targetTrackIndices.push_back (ti);
                }
            }
            if (s.targetTrackIndices.empty() && numTr > 0)
                s.targetTrackIndices.push_back (juce::jlimit (0, numTr - 1, selectedTrackIdx));

            if      (k == "tune_vocal")    s.kind = StepKind::TuneVocalPitch;
            else if (k == "gain_stage")    s.kind = StepKind::GainStageTracks;
            else if (k == "auto_mix")      s.kind = StepKind::AutoMixSession;
            else if (k == "auto_master")   s.kind = StepKind::AutoMasterSession;
            else if (k == "match_timing")  s.kind = StepKind::MatchTrackTiming;
            else if (k == "shape_eq_fx")   s.kind = StepKind::ShapeTrackEqAndFx;
            else if (k == "edit_audio")    s.kind = StepKind::EditTrackAudio;
            else if (k == "open_melodyne") s.kind = StepKind::OpenMelodyne;
            else if (k == "write_chords")  s.kind = StepKind::WriteMidiChords;
            else                           s.kind = StepKind::AdjustTrackMix;

            if (o->hasProperty ("pitchPct") && ! o->getProperty ("pitchPct").isVoid())
                s.pitchCorrectPct = static_cast<float> (juce::jlimit (10.0, 100.0, static_cast<double> (o->getProperty ("pitchPct"))));
            if (o->hasProperty ("refTrack") && ! o->getProperty ("refTrack").isVoid())
                s.refTrackIndex = juce::jlimit (0, juce::jmax (0, numTr - 1), static_cast<int> (o->getProperty ("refTrack")));

            if (o->hasProperty ("volDeltaDb") && ! o->getProperty ("volDeltaDb").isVoid())
            {
                s.setVolDelta = true;
                s.volDeltaDb = static_cast<float> (juce::jlimit (-24.0, 12.0, static_cast<double> (o->getProperty ("volDeltaDb"))));
            }
            if (o->hasProperty ("volExactDb") && ! o->getProperty ("volExactDb").isVoid())
            {
                s.setVolExact = true;
                s.volExactDb = static_cast<float> (juce::jlimit (-60.0, 6.0, static_cast<double> (o->getProperty ("volExactDb"))));
            }
            if (o->hasProperty ("pan") && ! o->getProperty ("pan").isVoid())
            {
                s.setPan = true;
                s.pan = static_cast<float> (juce::jlimit (-1.0, 1.0, static_cast<double> (o->getProperty ("pan"))));
            }
            if (o->hasProperty ("mute") && o->getProperty ("mute").isBool())
                { s.setMute = true; s.muteVal = static_cast<bool> (o->getProperty ("mute")); }
            if (o->hasProperty ("solo") && o->getProperty ("solo").isBool())
                { s.setSolo = true; s.soloVal = static_cast<bool> (o->getProperty ("solo")); }

            // EQ shaping parameters
            const bool anyEq = o->hasProperty ("hpfHz") || o->hasProperty ("mudCutDb") || o->hasProperty ("presenceDb") || o->hasProperty ("airDb");
            if (anyEq)
            {
                s.eqState = RevampEqState::makeDefault();
                s.eqState.enabled = true;
                s.hasEq = true;
                if (o->hasProperty ("hpfHz") && static_cast<double> (o->getProperty ("hpfHz")) >= 20.0)
                {
                    s.eqState.bands[0].enabled = true;
                    s.eqState.bands[0].frequencyHz = juce::jlimit (20.0, 400.0, static_cast<double> (o->getProperty ("hpfHz")));
                }
                if (o->hasProperty ("mudCutDb") && std::abs (static_cast<double> (o->getProperty ("mudCutDb"))) > 0.1)
                {
                    s.eqState.bands[2].enabled = true;
                    s.eqState.bands[2].frequencyHz = o->hasProperty ("mudCutHz")
                        ? juce::jlimit (120.0, 800.0, static_cast<double> (o->getProperty ("mudCutHz"))) : 280.0;
                    s.eqState.bands[2].gainDb = juce::jlimit (-12.0, 6.0, static_cast<double> (o->getProperty ("mudCutDb")));
                }
                if (o->hasProperty ("presenceDb") && std::abs (static_cast<double> (o->getProperty ("presenceDb"))) > 0.1)
                {
                    s.eqState.bands[4].enabled = true;
                    s.eqState.bands[4].frequencyHz = o->hasProperty ("presenceHz")
                        ? juce::jlimit (1200.0, 7000.0, static_cast<double> (o->getProperty ("presenceHz"))) : 3200.0;
                    s.eqState.bands[4].gainDb = juce::jlimit (-10.0, 10.0, static_cast<double> (o->getProperty ("presenceDb")));
                }
                if (o->hasProperty ("airDb") && std::abs (static_cast<double> (o->getProperty ("airDb"))) > 0.1)
                {
                    s.eqState.bands[5].enabled = true;
                    s.eqState.bands[5].frequencyHz = 9500.0;
                    s.eqState.bands[5].gainDb = juce::jlimit (-10.0, 10.0, static_cast<double> (o->getProperty ("airDb")));
                }
            }

            if (auto* pArr = o->getProperty ("plugins").getArray())
                for (const auto& pv : *pArr)
                    if (pv.toString().trim().isNotEmpty())
                        s.pluginQueries.add (pv.toString().trim());

            if (o->hasProperty ("reverbDb") && static_cast<double> (o->getProperty ("reverbDb")) > -48.0)
            {
                s.setBus1 = true;
                s.bus1Db = juce::jlimit (-40.0, 0.0, static_cast<double> (o->getProperty ("reverbDb")));
                s.bus1Label = "Valhalla"; s.bus1Needle = "ValhallaVintageVerb";
            }
            if (o->hasProperty ("delayDb") && static_cast<double> (o->getProperty ("delayDb")) > -48.0)
            {
                s.setBus2 = true;
                s.bus2Db = juce::jlimit (-40.0, 0.0, static_cast<double> (o->getProperty ("delayDb")));
                s.bus2Label = "H-Delay"; s.bus2Needle = "H-Delay";
            }

            s.runNormalize    = static_cast<bool> (o->getProperty ("normalize"));
            s.runStripSilence = static_cast<bool> (o->getProperty ("stripSilence"));
            s.runReverse      = static_cast<bool> (o->getProperty ("reverse"));
            if (o->hasProperty ("fadeInBars") && static_cast<double> (o->getProperty ("fadeInBars")) > 0.05)
                { s.runFadeIn = true; s.fadeInBars = juce::jlimit (0.25, 8.0, static_cast<double> (o->getProperty ("fadeInBars"))); }
            if (o->hasProperty ("fadeOutBars") && static_cast<double> (o->getProperty ("fadeOutBars")) > 0.05)
                { s.runFadeOut = true; s.fadeOutBars = juce::jlimit (0.25, 8.0, static_cast<double> (o->getProperty ("fadeOutBars"))); }

            s.chordStyle = o->getProperty ("chordStyle").toString().trim();
            if (s.chordStyle.isEmpty()) s.chordStyle = "worship";

            s.title = o->getProperty ("title").toString().trim();
            if (s.title.isEmpty()) s.title = "Jarvis Step (" + k + ")";
            s.detail = "Planned by Gemini 3.8 Flash";
            plan.steps.push_back (std::move (s));
        }

        if (! plan.steps.empty())
        {
            plan.plannedByCloudAi = true;
            plan.summary = juce::String (static_cast<int> (plan.steps.size()))
                         + (plan.steps.size() == 1 ? " step: " : " steps: ")
                         + plan.steps.front().title
                         + (plan.steps.size() > 1 ? (" + " + juce::String (static_cast<int> (plan.steps.size()) - 1) + " more") : "");
        }
        return plan;
    }

    void planWithGeminiAsync (const juce::String& prompt, int selectedTrackIdx,
                              const juce::String& songKey, const juce::String& styleName,
                              const juce::String& apiKey,
                              std::function<void (Plan)> callback)
    {
        auto offlinePlan = buildPlanFromPrompt (prompt, selectedTrackIdx, songKey, styleName);
        if (apiKey.trim().isEmpty())
        {
            if (callback) callback (std::move (offlinePlan));
            return;
        }

        // Snapshot session track context safely on the message thread!
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        juce::String trackCtx;
        for (int i = 0; i < tracks.size(); ++i)
        {
            auto* tr = tracks[i];
            const float db = tr->getVolumePlugin() != nullptr ? tr->getVolumePlugin()->getVolumeDb() : 0.0f;
            const float pan = tr->getVolumePlugin() != nullptr ? tr->getVolumePlugin()->getPan() : 0.0f;
            bool hasAud = false, hasMid = false;
            for (auto* c : tr->getClips())
            {
                if (dynamic_cast<te::WaveAudioClip*> (c)) hasAud = true;
                if (dynamic_cast<te::MidiClip*> (c))      hasMid = true;
            }
            trackCtx += "[" + juce::String (i) + "] \"" + tr->getName() + "\" (" + inferTrackRole (*tr)
                      + ", vol=" + juce::String (db, 1) + "dB, pan=" + juce::String (pan, 2)
                      + (hasAud ? ", audio" : "") + (hasMid ? ", midi" : "") + "); ";
        }
        const double bpm = juce::jmax (20.0, edit.tempoSequence.getBpmAt ({}));

        const juce::String sysPrompt =
            "You are Jarvis, an expert mixing & mastering engineer inside Prosody Studio DAW (macOS). "
            "Genre: " + styleName + ". Song Key: " + songKey + ". BPM: " + juce::String (bpm, 1)
            + ". Selected track index: " + juce::String (selectedTrackIdx)
            + ". Tracks: " + trackCtx
            + "Installed plugins: FabFilter Pro-Q 4, Ozone 12, UADx 1176 FET, UADx LA-2A Tube, UADx API 2500, ValhallaVintageVerb, H-Delay, EchoBoy Jr, Melodyne.\n"
            "Turn the user's request into a concrete executable JSON plan. Respond ONLY with JSON:\n"
            "{\"reply\":\"concise 1-2 sentence producer explanation\",\"steps\":[{\"kind\":\"tune_vocal|gain_stage|auto_mix|auto_master|match_timing|adjust_mix|shape_eq_fx|edit_audio|open_melodyne|write_chords\","
            "\"title\":\"short label\",\"tracks\":[0],\"refTrack\":0,\"pitchPct\":90,\"key\":\"" + songKey + "\","
            "\"volDeltaDb\":null,\"volExactDb\":null,\"pan\":null,\"hpfHz\":null,\"mudCutHz\":280,\"mudCutDb\":null,"
            "\"presenceHz\":3200,\"presenceDb\":null,\"airDb\":null,\"plugins\":[],\"reverbDb\":-60,\"delayDb\":-60,"
            "\"normalize\":false,\"stripSilence\":false,\"fadeInBars\":0,\"fadeOutBars\":0,\"reverse\":false,\"chordStyle\":\"worship\"}]}\n"
            "User request: \"" + prompt + "\"";

        auto alive = aliveFlag;
        std::thread ([this, alive, apiKey, sysPrompt, prompt, selectedTrackIdx, songKey, styleName, fallbackPlan = std::move (offlinePlan), callback] () mutable
        {
            auto* part = new juce::DynamicObject(); part->setProperty ("text", sysPrompt);
            juce::Array<juce::var> parts; parts.add (part);
            auto* content = new juce::DynamicObject(); content->setProperty ("parts", parts);
            juce::Array<juce::var> contents; contents.add (content);
            auto* genCfg = new juce::DynamicObject(); genCfg->setProperty ("responseMimeType", "application/json");
            auto* root = new juce::DynamicObject();
            root->setProperty ("contents", contents);
            root->setProperty ("generationConfig", genCfg);

            const juce::URL url ("https://generativelanguage.googleapis.com/v1beta/models/gemini-3.8-flash:generateContent");
            const auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                  .withExtraHeaders ("Content-Type: application/json\r\nx-goog-api-key: " + apiKey + "\r\n")
                                  .withConnectionTimeoutMs (12000);
            juce::String resp;
            if (auto stream = url.withPOSTData (juce::JSON::toString (juce::var (root))).createInputStream (opts))
                resp = stream->readEntireStreamAsString();

            juce::String modelText;
            const auto parsed = juce::JSON::parse (resp);
            if (auto* r = parsed.getDynamicObject())
                if (auto* cands = r->getProperty ("candidates").getArray(); cands && ! cands->isEmpty())
                    if (auto* c0 = cands->getFirst().getDynamicObject())
                        if (auto* ct = c0->getProperty ("content").getDynamicObject())
                            if (auto* ps = ct->getProperty ("parts").getArray(); ps && ! ps->isEmpty())
                                if (auto* p0 = ps->getFirst().getDynamicObject())
                                    modelText = p0->getProperty ("text").toString();

            juce::MessageManager::callAsync ([this, alive, modelText, prompt, selectedTrackIdx, songKey, styleName, fallback = std::move (fallbackPlan), callback] () mutable
            {
                if (! alive->load()) return;
                if (modelText.isNotEmpty())
                {
                    auto cloudPlan = parseGeminiPlanJson (modelText, prompt, selectedTrackIdx, songKey, styleName);
                    if (cloudPlan.isValid())
                    {
                        if (callback) callback (std::move (cloudPlan));
                        return;
                    }
                }
                if (callback) callback (std::move (fallback));
            });
        }).detach();
    }

    // =========================================================================
    // LISTEN & DIAGNOSE MY MIX (SPECTRAL CLASHES, CLIPPING, VOCAL PITCH DRIFT!)
    // =========================================================================
    struct TrackDiagInput
    {
        int trackIndex = 0;
        juce::String name;
        juce::String role;
        float faderDb = 0.0f;
        juce::File audioFile;
    };

    static DiagnosticReport analyzeTrackInputsForDiagnosis (const std::vector<TrackDiagInput>& inputs,
                                                            const juce::String& songKey,
                                                            const juce::String& styleName)
    {
        DiagnosticReport rep;
        rep.fixPlan.prompt = "Jarvis Mix Diagnosis Fix";
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        struct TrackSpec
        {
            int idx = 0;
            juce::String name, role;
            bool hasAudio = false;
            double rmsDb = -60.0, peakDb = -60.0;
            double lowRatio = 0.0, mudRatio = 0.0, presRatio = 0.0; // fraction of spectral power
            double vocalAvgCentErr = 0.0;
            int vocalBlobs = 0;
        };

        std::vector<TrackSpec> specs;
        std::vector<int> hotTracks, muddyInstTracks, vocalMaskingTracks, outOfTuneVocals;
        double sumPeakLin = 0.0;
        bool hasVocal = false;

        const uint16_t keyMask = ProsodyFlexPitch::scaleMaskFromKeyString (songKey);

        for (const auto& in : inputs)
        {
            TrackSpec ts;
            ts.idx = in.trackIndex;
            ts.name = in.name;
            ts.role = in.role;
            if (in.role == "Vocal") hasVocal = true;

            if (in.audioFile.existsAsFile())
            {
                if (auto r = std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (in.audioFile)))
                {
                    const double sr = r->sampleRate > 8000.0 ? r->sampleRate : 44100.0;
                    const int maxS = static_cast<int> (juce::jmin<int64_t> (r->lengthInSamples, static_cast<int64_t> (sr * 18.0)));
                    if (maxS > 512)
                    {
                        juce::AudioBuffer<float> buf (juce::jmin (2, static_cast<int> (r->numChannels)), maxS);
                        r->read (&buf, 0, maxS, 0, true, buf.getNumChannels() > 1);
                        const float faderGain = juce::Decibels::decibelsToGain (in.faderDb);

                        // Measure RMS, Peak & 3 simple 1-pole crossover spectral bands (Low <150Hz, Mud 150..420Hz, Presence 1.8..4.8kHz)
                        const float a150  = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 150.0f  / static_cast<float> (sr));
                        const float a420  = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 420.0f  / static_cast<float> (sr));
                        const float a1800 = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 1800.0f / static_cast<float> (sr));
                        const float a4800 = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 4800.0f / static_cast<float> (sr));
                        float lp150 = 0.0f, lp420 = 0.0f, lp1800 = 0.0f, lp4800 = 0.0f;
                        double sumSq = 0.0, pk = 0.0, eLow = 0.0, eMud = 0.0, ePres = 0.0;

                        const float* ch0 = buf.getReadPointer (0);
                        for (int s = 0; s < maxS; ++s)
                        {
                            const float x = ch0[s] * faderGain;
                            sumSq += static_cast<double> (x) * x;
                            pk = juce::jmax (pk, static_cast<double> (std::abs (x)));
                            lp150  += a150  * (x - lp150);
                            lp420  += a420  * (x - lp420);
                            lp1800 += a1800 * (x - lp1800);
                            lp4800 += a4800 * (x - lp4800);
                            const float mud  = lp420 - lp150;
                            const float pres = lp4800 - lp1800;
                            eLow  += static_cast<double> (lp150) * lp150;
                            eMud  += static_cast<double> (mud) * mud;
                            ePres += static_cast<double> (pres) * pres;
                        }
                        ts.hasAudio = true;
                        ts.rmsDb  = juce::Decibels::gainToDecibels (std::sqrt (juce::jmax (1e-12, sumSq / static_cast<double> (maxS))), -60.0);
                        ts.peakDb = juce::Decibels::gainToDecibels (juce::jmax (1e-12, pk), -60.0);
                        const double totE = juce::jmax (1e-9, sumSq);
                        ts.lowRatio  = eLow  / totE;
                        ts.mudRatio  = eMud  / totE;
                        ts.presRatio = ePres / totE;
                        sumPeakLin += pk * 0.65;

                        if (ts.peakDb > -2.5)
                            hotTracks.push_back (ts.idx);

                        if ((ts.role == "Guitar" || ts.role == "Keys" || ts.role == "Synth") && ts.mudRatio > 0.34 && ts.rmsDb > -40.0)
                            muddyInstTracks.push_back (ts.idx);

                        if ((ts.role == "Guitar" || ts.role == "Keys") && ts.presRatio > 0.36 && ts.rmsDb > -38.0)
                            vocalMaskingTracks.push_back (ts.idx);

                        // Vocal pitch-drift check via YIN!
                        if (ts.role == "Vocal")
                        {
                            auto blobs = ProsodyFlexPitch::analyzeBuffer (buf, sr);
                            if (! blobs.empty())
                            {
                                double errSum = 0.0;
                                for (const auto& bl : blobs)
                                {
                                    const int snap = ProsodyFlexPitch::snapMidiToScaleMask (bl.detectedMidi, keyMask);
                                    errSum += std::abs (static_cast<double> (bl.detectedMidi) - static_cast<double> (snap)) * 100.0;
                                }
                                ts.vocalBlobs = static_cast<int> (blobs.size());
                                ts.vocalAvgCentErr = errSum / static_cast<double> (blobs.size());
                                if (ts.vocalAvgCentErr > 16.0)
                                    outOfTuneVocals.push_back (ts.idx);
                            }
                        }
                    }
                }
            }
            specs.push_back (std::move (ts));
        }

        auto namesFor = [&] (const std::vector<int>& idxs) -> juce::String
        {
            juce::StringArray arr;
            for (int ti : idxs)
                for (const auto& sp : specs)
                    if (sp.idx == ti) { arr.add (sp.name); break; }
            return arr.joinIntoString (", ");
        };

        // 1. Out-of-Tune Vocals
        if (! outOfTuneVocals.empty())
        {
            double maxErr = 0.0;
            for (const auto& sp : specs)
                if (std::find (outOfTuneVocals.begin(), outOfTuneVocals.end(), sp.idx) != outOfTuneVocals.end())
                    maxErr = juce::jmax (maxErr, sp.vocalAvgCentErr);

            rep.findings.push_back ({ "HIGH", "Pitch",
                namesFor (outOfTuneVocals) + " drifts ~" + juce::String (juce::roundToInt (maxErr)) + " cents off " + songKey });
            Step s;
            s.kind = StepKind::TuneVocalPitch;
            s.targetTrackIndices = outOfTuneVocals;
            s.pitchCorrectPct = 90.0f;
            s.keyOverride = songKey;
            s.title = "Tune " + namesFor (outOfTuneVocals) + " (90% " + songKey + ")";
            s.detail = "Fix detected pitch drift cleanly to " + songKey;
            rep.fixPlan.steps.push_back (std::move (s));
        }

        // 2. Clipping / Hot Tracks
        if (! hotTracks.empty())
        {
            rep.findings.push_back ({ "HIGH", "Clipping",
                namesFor (hotTracks) + " peaking above -2.5 dBFS (risking clipping)" });
            Step s;
            s.kind = StepKind::GainStageTracks;
            s.targetTrackIndices = hotTracks;
            s.title = "Gain-Stage Hot Tracks (" + namesFor (hotTracks) + ")";
            s.detail = "Pull peaks down cleanly below -6 dBFS";
            rep.fixPlan.steps.push_back (std::move (s));
        }

        // 3. Low-Mid Mud / Clash (220-360 Hz)
        if (! muddyInstTracks.empty())
        {
            rep.findings.push_back ({ "MED", "Mud / Clash",
                namesFor (muddyInstTracks) + " heavy in 200-400 Hz low-mids (crowding mix warmth)" });
            Step s;
            s.kind = StepKind::ShapeTrackEqAndFx;
            s.targetTrackIndices = muddyInstTracks;
            s.eqState = RevampEqState::makeDefault();
            s.eqState.enabled = true;
            s.eqState.bands[0].enabled = true; s.eqState.bands[0].frequencyHz = 100.0;
            s.eqState.bands[2].enabled = true; s.eqState.bands[2].frequencyHz = 280.0; s.eqState.bands[2].gainDb = -2.8;
            s.hasEq = true;
            s.title = "Carve 280 Hz Mud on " + namesFor (muddyInstTracks);
            s.detail = "100 Hz HPF + -2.8 dB low-mid cleanup";
            rep.fixPlan.steps.push_back (std::move (s));
        }

        // 4. Vocal Presence Masking (2-4 kHz)
        if (hasVocal && ! vocalMaskingTracks.empty())
        {
            rep.findings.push_back ({ "MED", "Vocal Masking",
                namesFor (vocalMaskingTracks) + " competing with Lead Vocal around 2.8 kHz" });
            Step s;
            s.kind = StepKind::ShapeTrackEqAndFx;
            s.targetTrackIndices = vocalMaskingTracks;
            s.eqState = RevampEqState::makeDefault();
            s.eqState.enabled = true;
            s.eqState.bands[4].enabled = true; s.eqState.bands[4].frequencyHz = 2800.0; s.eqState.bands[4].gainDb = -2.2;
            s.hasEq = true;
            s.title = "Pocket 2.8 kHz on " + namesFor (vocalMaskingTracks) + " for Vocal";
            s.detail = "Make room for Lead Vocal presence";
            rep.fixPlan.steps.push_back (std::move (s));
        }

        // 5. Master Headroom Check
        const double masterEstPk = juce::Decibels::gainToDecibels (juce::jmax (1e-9, sumPeakLin), -60.0);
        if (masterEstPk > -5.0 && hotTracks.empty() && ! inputs.empty())
        {
            rep.findings.push_back ({ "MED", "Headroom",
                "Summed mix peaking around " + juce::String (masterEstPk, 1) + " dBFS (aim for -6 dBFS before Ozone 12)" });
            Step s;
            s.kind = StepKind::GainStageTracks;
            for (const auto& in : inputs) s.targetTrackIndices.push_back (in.trackIndex);
            s.title = "Prep -6 dBFS Master Headroom";
            s.detail = "Clean gain staging across active tracks";
            rep.fixPlan.steps.push_back (std::move (s));
        }

        if (rep.findings.empty())
        {
            rep.findings.push_back ({ "OK", "Healthy Mix",
                "No clipping, mud clashes, or pitch drift detected! Your mix is clean and ready for " + styleName + " mastering." });
            rep.summaryText = "Mix Health Check: Looking super clean! No clipping, low-mid mud, or vocal pitch drift detected.";
        }
        else
        {
            juce::StringArray lines;
            lines.add ("Mix Diagnosis (" + juce::String (static_cast<int> (rep.findings.size())) + " issue(s) found):");
            for (const auto& f : rep.findings)
                lines.add ("[" + f.severity + "] " + f.category + ": " + f.message);
            lines.add ("Ready to fix all " + juce::String (static_cast<int> (rep.fixPlan.steps.size())) + " item(s) — click 'Run Plan' (or Undo anytime).");
            rep.summaryText = lines.joinIntoString ("\n");
            rep.fixPlan.summary = "Fix " + juce::String (static_cast<int> (rep.fixPlan.steps.size())) + " diagnosed mix issue(s)";
        }
        return rep;
    }

    DiagnosticReport diagnoseSessionSync (const juce::String& songKey, const juce::String& styleName) const
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        std::vector<TrackDiagInput> inputs;
        for (int i = 0; i < tracks.size(); ++i)
        {
            if (tracks[i]->isMuted (false)) continue;
            TrackDiagInput in;
            in.trackIndex = i;
            in.name = tracks[i]->getName();
            in.role = inferTrackRole (*tracks[i]);
            in.faderDb = tracks[i]->getVolumePlugin() != nullptr ? tracks[i]->getVolumePlugin()->getVolumeDb() : 0.0f;
            for (auto* c : tracks[i]->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    { in.audioFile = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile(); break; }
            inputs.push_back (std::move (in));
        }
        return analyzeTrackInputsForDiagnosis (inputs, songKey, styleName);
    }

    void diagnoseSessionAsync (const juce::String& songKey, const juce::String& styleName,
                               std::function<void (DiagnosticReport)> callback)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        std::vector<TrackDiagInput> inputs;
        for (int i = 0; i < tracks.size(); ++i)
        {
            if (tracks[i]->isMuted (false)) continue;
            TrackDiagInput in;
            in.trackIndex = i;
            in.name = tracks[i]->getName();
            in.role = inferTrackRole (*tracks[i]);
            in.faderDb = tracks[i]->getVolumePlugin() != nullptr ? tracks[i]->getVolumePlugin()->getVolumeDb() : 0.0f;
            for (auto* c : tracks[i]->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    { in.audioFile = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile(); break; }
            inputs.push_back (std::move (in));
        }

        auto alive = aliveFlag;
        std::thread ([alive, diagInputs = std::move (inputs), songKey, styleName, callback] ()
        {
            auto report = analyzeTrackInputsForDiagnosis (diagInputs, songKey, styleName);
            juce::MessageManager::callAsync ([alive, diagRep = std::move (report), callback] () mutable
            {
                if (! alive->load()) return;
                if (callback) callback (std::move (diagRep));
            });
        }).detach();
    }

    // =========================================================================
    // JARVIS REFERENCE TRACK TONE MATCH (5-BAND SPECTRAL + WIDTH + LOUDNESS!)
    // =========================================================================
    struct FiveBandProfile
    {
        bool valid = false;
        double rmsDb = -60.0;
        double stereoWidth = 0.0;
        std::array<double, 5> bandShareDb { 0.0, 0.0, 0.0, 0.0, 0.0 };
    };

    static FiveBandProfile measureFiveBandAudio (const juce::File& file, juce::AudioFormatManager& fm, float gainLin = 1.0f)
    {
        FiveBandProfile out;
        if (! file.existsAsFile()) return out;
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
        if (r == nullptr || r->lengthInSamples < 512) return out;

        const double sr = r->sampleRate > 8000.0 ? r->sampleRate : 44100.0;
        const int maxS = static_cast<int> (juce::jmin<int64_t> (r->lengthInSamples, static_cast<int64_t> (sr * 25.0)));
        const int nCh = juce::jmin (2, static_cast<int> (r->numChannels));
        juce::AudioBuffer<float> buf (nCh, maxS);
        r->read (&buf, 0, maxS, 0, true, nCh > 1);

        auto coeff = [sr] (float hz) { return 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * hz / static_cast<float> (sr)); };
        const float a110 = coeff (110.0f), a400 = coeff (400.0f), a1800 = coeff (1800.0f), a5500 = coeff (5500.0f);
        float l110 = 0.0f, l400 = 0.0f, l1800 = 0.0f, l5500 = 0.0f;
        std::array<double, 5> e { 1e-12, 1e-12, 1e-12, 1e-12, 1e-12 };
        double sumSq = 0.0, midSq = 1e-12, sideSq = 0.0;

        const float* pL = buf.getReadPointer (0);
        const float* pR = (nCh > 1) ? buf.getReadPointer (1) : pL;
        for (int i = 0; i < maxS; ++i)
        {
            const float xl = pL[i] * gainLin;
            const float xr = pR[i] * gainLin;
            const float m  = 0.5f * (xl + xr);
            const float s  = 0.5f * (xl - xr);
            sumSq  += static_cast<double> (m) * m;
            midSq  += static_cast<double> (m) * m;
            sideSq += static_cast<double> (s) * s;

            l110  += a110  * (m - l110);
            l400  += a400  * (m - l400);
            l1800 += a1800 * (m - l1800);
            l5500 += a5500 * (m - l5500);
            const float b0 = l110;
            const float b1 = l400  - l110;
            const float b2 = l1800 - l400;
            const float b3 = l5500 - l1800;
            const float b4 = m     - l5500;
            e[0] += static_cast<double> (b0) * b0;
            e[1] += static_cast<double> (b1) * b1;
            e[2] += static_cast<double> (b2) * b2;
            e[3] += static_cast<double> (b3) * b3;
            e[4] += static_cast<double> (b4) * b4;
        }
        out.valid = true;
        out.rmsDb = juce::Decibels::gainToDecibels (std::sqrt (juce::jmax (1e-12, sumSq / static_cast<double> (maxS))), -60.0);
        out.stereoWidth = juce::jlimit (0.0, 1.0, std::sqrt (sideSq / midSq));
        const double tot = juce::jmax (1e-12, e[0] + e[1] + e[2] + e[3] + e[4]);
        for (int b = 0; b < 5; ++b)
            out.bandShareDb[static_cast<size_t> (b)] = 10.0 * std::log10 (juce::jmax (1e-9, e[static_cast<size_t> (b)] / tot));
        return out;
    }

    static ReferenceMatchReport computeReferenceMatch (const juce::File& refFile,
                                                       const std::vector<TrackDiagInput>& sessionInputs,
                                                       const juce::String& styleName)
    {
        ReferenceMatchReport rep;
        rep.refName = refFile.getFileNameWithoutExtension();
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        const auto refProf = measureFiveBandAudio (refFile, fm, 1.0f);
        if (! refProf.valid)
        {
            rep.summaryText = "Could not read reference audio file '" + refFile.getFileName() + "'.";
            return rep;
        }

        // Compute average 5-band profile across session audio stems
        std::array<double, 5> mixBands { 0.0, 0.0, 0.0, 0.0, 0.0 };
        double mixLinPow = 0.0;
        int audioCnt = 0;
        std::vector<int> allTrackIdxs;
        for (const auto& in : sessionInputs)
        {
            allTrackIdxs.push_back (in.trackIndex);
            if (! in.audioFile.existsAsFile()) continue;
            const auto sp = measureFiveBandAudio (in.audioFile, fm, juce::Decibels::decibelsToGain (in.faderDb));
            if (sp.valid)
            {
                for (int b = 0; b < 5; ++b) mixBands[static_cast<size_t> (b)] += sp.bandShareDb[static_cast<size_t> (b)];
                const double g = juce::Decibels::decibelsToGain (sp.rmsDb);
                mixLinPow += g * g;
                ++audioCnt;
            }
        }
        if (audioCnt > 0)
        {
            for (int b = 0; b < 5; ++b) mixBands[static_cast<size_t> (b)] /= static_cast<double> (audioCnt);
            rep.mixRmsDb = juce::Decibels::gainToDecibels (std::sqrt (juce::jmax (1e-12, mixLinPow)), -60.0);
        }
        else
        {
            mixBands = { -8.0, -7.0, -6.5, -10.0, -14.0 };
            rep.mixRmsDb = -18.0;
        }

        rep.refRmsDb = refProf.rmsDb;
        rep.refStereoWidth = refProf.stereoWidth;
        for (int b = 0; b < 5; ++b)
            rep.bandDeltaDb[static_cast<size_t> (b)] = juce::jlimit (-4.5, 4.5, (refProf.bandShareDb[static_cast<size_t> (b)] - mixBands[static_cast<size_t> (b)]) * 0.45);

        // Build executable Reference Tone Match plan!
        rep.matchPlan.prompt = "Match Reference: " + rep.refName;
        Step eqStep;
        eqStep.kind = StepKind::ShapeTrackEqAndFx;
        eqStep.targetTrackIndices = allTrackIdxs;
        eqStep.eqState = RevampEqState::makeDefault();
        eqStep.eqState.enabled = true;
        eqStep.eqState.bands[1].enabled = true; eqStep.eqState.bands[1].frequencyHz = 95.0;   eqStep.eqState.bands[1].gainDb = rep.bandDeltaDb[0];
        eqStep.eqState.bands[2].enabled = true; eqStep.eqState.bands[2].frequencyHz = 260.0;  eqStep.eqState.bands[2].gainDb = rep.bandDeltaDb[1];
        eqStep.eqState.bands[3].enabled = true; eqStep.eqState.bands[3].frequencyHz = 1100.0; eqStep.eqState.bands[3].gainDb = rep.bandDeltaDb[2];
        eqStep.eqState.bands[4].enabled = true; eqStep.eqState.bands[4].frequencyHz = 3400.0; eqStep.eqState.bands[4].gainDb = rep.bandDeltaDb[3];
        eqStep.eqState.bands[5].enabled = true; eqStep.eqState.bands[5].frequencyHz = 10000.0; eqStep.eqState.bands[5].gainDb = rep.bandDeltaDb[4];
        eqStep.hasEq = true;
        eqStep.title = "Apply Reference Tone Curve (" + rep.refName + ")";
        eqStep.detail = "5-band spectral match (clamped safely within +/-4.5 dB)";
        rep.matchPlan.steps.push_back (std::move (eqStep));

        Step mastStep;
        mastStep.kind = StepKind::AutoMasterSession;
        mastStep.styleName = styleName;
        mastStep.title = "Prep Master Headroom & Ozone 12 (" + juce::String (rep.refRmsDb, 1) + " dB Ref Target)";
        mastStep.detail = "Match loudness envelope cleanly with Ozone 12";
        rep.matchPlan.steps.push_back (std::move (mastStep));
        rep.matchPlan.summary = "Reference Tone Match: " + rep.refName + " (5-Band EQ + Master Prep)";

        static const char* kBN[5] = { "Sub", "Low-Mid", "Mid", "Presence", "Air" };
        juce::StringArray deltas;
        for (int b = 0; b < 5; ++b)
            deltas.add (juce::String (kBN[b]) + " " + (rep.bandDeltaDb[static_cast<size_t> (b)] >= 0 ? "+" : "")
                        + juce::String (rep.bandDeltaDb[static_cast<size_t> (b)], 1) + "dB");

        rep.ok = true;
        rep.summaryText = "Reference Match ('" + rep.refName + "'): Ref RMS " + juce::String (rep.refRmsDb, 1)
                        + " dB (Width " + juce::String (juce::roundToInt (rep.refStereoWidth * 100.0)) + "%) vs Your Mix "
                        + juce::String (rep.mixRmsDb, 1) + " dB.\nTone Match Curve: " + deltas.joinIntoString (" | ")
                        + "\nClick 'Run Plan' to apply (1-click Undo ready!).";
        return rep;
    }

    ReferenceMatchReport analyzeReferenceTrackSync (const juce::File& refFile, const juce::String& styleName) const
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        std::vector<TrackDiagInput> inputs;
        for (int i = 0; i < tracks.size(); ++i)
        {
            if (tracks[i]->isMuted (false)) continue;
            TrackDiagInput in;
            in.trackIndex = i; in.name = tracks[i]->getName(); in.role = inferTrackRole (*tracks[i]);
            in.faderDb = tracks[i]->getVolumePlugin() != nullptr ? tracks[i]->getVolumePlugin()->getVolumeDb() : 0.0f;
            for (auto* c : tracks[i]->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    { in.audioFile = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile(); break; }
            inputs.push_back (std::move (in));
        }
        return computeReferenceMatch (refFile, inputs, styleName);
    }

    void analyzeReferenceTrackAsync (const juce::File& refFile, const juce::String& styleName,
                                     std::function<void (ReferenceMatchReport)> callback)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        std::vector<TrackDiagInput> inputs;
        for (int i = 0; i < tracks.size(); ++i)
        {
            if (tracks[i]->isMuted (false)) continue;
            TrackDiagInput in;
            in.trackIndex = i; in.name = tracks[i]->getName(); in.role = inferTrackRole (*tracks[i]);
            in.faderDb = tracks[i]->getVolumePlugin() != nullptr ? tracks[i]->getVolumePlugin()->getVolumeDb() : 0.0f;
            for (auto* c : tracks[i]->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    { in.audioFile = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile(); break; }
            inputs.push_back (std::move (in));
        }
        auto alive = aliveFlag;
        std::thread ([alive, refFile, refInputs = std::move (inputs), styleName, callback] ()
        {
            auto rep = computeReferenceMatch (refFile, refInputs, styleName);
            juce::MessageManager::callAsync ([alive, matchRep = std::move (rep), callback] () mutable
            {
                if (! alive->load()) return;
                if (callback) callback (std::move (matchRep));
            });
        }).detach();
    }

    // =========================================================================
    // EXECUTION ENGINE: BACKGROUND WORKER vs WATCH-LIVE CHOREOGRAPHY
    // =========================================================================
    void runPlan (Plan plan, ExecutionMode mode, bool runSyncForTests = false)
    {
        cancel();
        if (! plan.isValid()) return;

        execMode = mode;
        activePlan = std::move (plan);
        currentStepIdx = 0;
        captureUndoBundleForPlan (activePlan);
        running.store (true);
        cancelRequested.store (false);

        if (runSyncForTests)
        {
            for (int i = 0; i < static_cast<int> (activePlan.steps.size()); ++i)
            {
                currentStepIdx = i;
                activePlan.steps[static_cast<size_t> (i)].status = StepStatus::Running;
                executeStepOnMessageThread (activePlan.steps[static_cast<size_t> (i)], false);
            }
            running.store (false);
            if (onPlanUpdated) onPlanUpdated (activePlan, currentStepIdx, false, execMode);
            if (onMixChanged) onMixChanged();
            return;
        }

        if (onPlanUpdated) onPlanUpdated (activePlan, 0, true, execMode);

        if (mode == ExecutionMode::Background)
        {
            startNextBackgroundStep (0);
        }
        else
        {
            // Watch Live: smooth step-by-step choreography right on screen!
            watchStepPhase = 0;
            watchTickCounter = 0;
            startTimerHz (20);
        }
    }

    void cancel()
    {
        cancelRequested.store (true);
        stopTimer();
        running.store (false);
        if (workerThread != nullptr && workerThread->joinable())
            workerThread->join();
        workerThread.reset();
    }

    bool undoLastJob (juce::String* outMsg = nullptr)
    {
        if (undoBundle.empty()) return false;
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        int restored = 0;
        for (const auto& entry : undoBundle)
        {
            if (entry.trackIndex < 0 || entry.trackIndex >= tracks.size()) continue;
            auto* tr = tracks[entry.trackIndex];
            if (entry.stripXml != nullptr)
                TabLogicChannelStripPresets::applyXmlToTrack (edit, *tr, *entry.stripXml, nullptr);

            // Restore any pitch-tuned / edited audio clip WAVs back to their original untouched source!
            for (const auto& cb : entry.clipBackups)
            {
                for (auto* c : tr->getClips())
                {
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    {
                        if (wc->itemID.toString() == cb.clipId)
                        {
                            if (cb.origFile.existsAsFile() && wc->getCurrentSourceFile() != cb.origFile)
                                wc->getSourceFileReference().setToFile (cb.origFile, te::SourceFileReference::PathStyle::chooseBest, false);
                            wc->setGainDB (cb.origGainDb);
                            wc->setIsReversed (cb.origRev);
                        }
                    }
                }
            }
            ++restored;
        }
        undoBundle.clear();
        if (onMixChanged) onMixChanged();
        const juce::String msg = "Undid Jarvis job across " + juce::String (restored) + " track(s).";
        if (outMsg != nullptr) *outMsg = msg;
        if (onStatusMessage) onStatusMessage (msg);
        return true;
    }

private:
    struct FaderGlide
    {
        te::AudioTrack* track = nullptr;
        float startDb = 0.0f;
        float targetDb = 0.0f;
        float startPan = 0.0f;
        float targetPan = 0.0f;
        bool glidePan = false;
    };

    void captureUndoBundleForPlan (const Plan& plan)
    {
        undoBundle.clear();
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        std::set<int> touched;
        for (const auto& s : plan.steps)
        {
            if (s.kind == StepKind::AutoMixSession || s.kind == StepKind::AutoMasterSession)
                for (int i = 0; i < tracks.size(); ++i) touched.insert (i);
            for (int idx : s.targetTrackIndices)
                if (idx >= 0 && idx < tracks.size()) touched.insert (idx);
        }
        for (int idx : touched)
        {
            auto* tr = tracks[idx];
            TrackUndoEntry entry;
            entry.trackIndex = idx;
            entry.stripXml = TabLogicChannelStripPresets::captureTrackToXml (*tr, tr->getName(), "JarvisUndo");
            for (auto* c : tr->getClips())
            {
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    const auto src = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile();
                    entry.clipBackups.push_back ({ wc->itemID.toString(), src, wc->getGainDB(), wc->getIsReversed() });
                }
            }
            undoBundle.push_back (std::move (entry));
        }
    }

    // Real audio RMS/Peak reader (safe to run on a background thread!)
    struct AudioMeasure { bool hasAudio = false; double rmsDb = -18.0; double peakDb = -6.0; };

    static AudioMeasure measureAudioFile (const juce::File& f, juce::AudioFormatManager& fm)
    {
        AudioMeasure m;
        if (! f.existsAsFile()) return m;
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples <= 0) return m;
        const int64_t maxR = juce::jmin<int64_t> (r->lengthInSamples, static_cast<int64_t> (juce::jmax (8000.0, r->sampleRate) * 20.0));
        juce::AudioBuffer<float> buf (juce::jmin (2, static_cast<int> (r->numChannels)), 4096);
        double sumSq = 0.0, peak = 0.0;
        int64_t cnt = 0;
        for (int64_t pos = 0; pos < maxR; pos += 4096)
        {
            const int n = static_cast<int> (juce::jmin<int64_t> (4096, maxR - pos));
            r->read (&buf, 0, n, pos, true, buf.getNumChannels() > 1);
            const float* ch0 = buf.getReadPointer (0);
            for (int i = 0; i < n; ++i)
            {
                const double v = static_cast<double> (ch0[i]);
                sumSq += v * v;
                peak = juce::jmax (peak, std::abs (v));
            }
            cnt += n;
        }
        if (cnt > 64)
        {
            m.hasAudio = true;
            m.rmsDb  = juce::Decibels::gainToDecibels (std::sqrt (juce::jmax (1e-12, sumSq / static_cast<double> (cnt))), -60.0);
            m.peakDb = juce::Decibels::gainToDecibels (juce::jmax (1e-12, peak), -60.0);
        }
        return m;
    }

    static float computeTargetGainDbForTrack (const te::AudioTrack& tr, const AudioMeasure& meas)
    {
        const auto role = inferTrackRole (tr);
        const double targetRms = (role == "Vocal")  ? -15.5
                               : (role == "Drums")  ? -16.0
                               : (role == "Bass")   ? -16.5
                               : (role == "Keys")   ? -18.5
                               : (role == "Guitar") ? -18.0
                                                    : -19.5;
        if (meas.hasAudio && meas.rmsDb > -52.0)
        {
            double db = targetRms - meas.rmsDb;
            // Respect peak ceiling so we never clip above -6 dBFS per track!
            if (meas.peakDb + db > -6.0)
                db = -6.0 - meas.peakDb;
            return static_cast<float> (juce::jlimit (-24.0, 6.0, db));
        }
        return (role == "Vocal")  ? -3.0f
             : (role == "Drums")  ? -4.0f
             : (role == "Bass")   ? -5.0f
             : (role == "Keys")   ? -7.0f
             : (role == "Guitar") ? -6.5f
                                  : -8.0f;
    }

    // Background execution: offloads heavy YIN pitch detection + RMS scanning to workerThread,
    // then commits cleanly on the MessageManager and steps to the next task!
    void startNextBackgroundStep (int idx)
    {
        if (cancelRequested.load() || idx >= static_cast<int> (activePlan.steps.size()))
        {
            finishRun();
            return;
        }
        currentStepIdx = idx;
        auto& step = activePlan.steps[static_cast<size_t> (idx)];
        step.status = StepStatus::Running;
        if (onPlanUpdated) onPlanUpdated (activePlan, idx, true, execMode);
        if (onStatusMessage) onStatusMessage ("Jarvis [BG] " + juce::String (idx + 1) + "/" + juce::String (static_cast<int> (activePlan.steps.size())) + ": " + step.title + "...");

        // Snapshot file paths on message thread for heavy worker DSP
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        struct BgWorkInput
        {
            StepKind kind;
            std::vector<std::pair<int, juce::File>> trackFiles;
            float pitchPct = 85.0f;
            juce::String keyStr;
        } input;
        input.kind = step.kind;
        input.pitchPct = step.pitchCorrectPct;
        input.keyStr = step.keyOverride;
        for (int ti : step.targetTrackIndices)
        {
            if (ti < 0 || ti >= tracks.size()) continue;
            juce::File audioFile;
            for (auto* c : tracks[ti]->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    { audioFile = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile(); break; }
            input.trackFiles.push_back ({ ti, audioFile });
        }

        if (workerThread != nullptr && workerThread->joinable())
            workerThread->join();

        auto alive = aliveFlag;
        workerThread = std::make_unique<std::thread> ([this, alive, idx, input] ()
        {
            juce::AudioFormatManager bgFm;
            bgFm.registerBasicFormats();

            std::vector<std::pair<int, AudioMeasure>> bgMeasures;
            std::vector<std::pair<int, std::vector<ProsodyFlexPitch::PitchBlob>>> bgPitchBlobs;

            if (input.kind == StepKind::GainStageTracks || input.kind == StepKind::AutoMixSession)
            {
                for (const auto& [ti, f] : input.trackFiles)
                {
                    if (cancelRequested.load()) return;
                    bgMeasures.push_back ({ ti, measureAudioFile (f, bgFm) });
                }
            }
            else if (input.kind == StepKind::TuneVocalPitch)
            {
                for (const auto& [ti, f] : input.trackFiles)
                {
                    if (cancelRequested.load()) return;
                    if (f.existsAsFile())
                    {
                        if (auto r = std::unique_ptr<juce::AudioFormatReader> (bgFm.createReaderFor (f)))
                        {
                            const int nSamps = static_cast<int> (juce::jmin<juce::int64> (r->lengthInSamples, static_cast<int64_t> (r->sampleRate * 45.0)));
                            if (nSamps > 1024)
                            {
                                juce::AudioBuffer<float> buf (juce::jmin (2, static_cast<int> (r->numChannels)), nSamps);
                                r->read (&buf, 0, nSamps, 0, true, buf.getNumChannels() > 1);
                                auto blobs = ProsodyFlexPitch::analyzeBuffer (buf, r->sampleRate);
                                ProsodyFlexPitch::snapBlobsToKey (blobs, input.keyStr, true);
                                bgPitchBlobs.push_back ({ ti, std::move (blobs) });
                            }
                        }
                    }
                }
            }

            // Brief yield so UI editing stays silky-smooth
            juce::Thread::sleep (60);

            juce::MessageManager::callAsync ([this, alive, idx, measuresOut = std::move (bgMeasures), pitchBlobsOut = std::move (bgPitchBlobs)] ()
            {
                if (! alive->load() || cancelRequested.load()) return;
                if (idx >= static_cast<int> (activePlan.steps.size())) { finishRun(); return; }
                auto& st = activePlan.steps[static_cast<size_t> (idx)];
                executeStepOnMessageThread (st, false, &measuresOut, &pitchBlobsOut);
                if (onMixChanged) onMixChanged();
                if (onPlanUpdated) onPlanUpdated (activePlan, idx, true, execMode);
                startNextBackgroundStep (idx + 1);
            });
        });
    }

    // Watch Live timer: choreographs each step visibly with focus highlights & smooth animated fader glides!
    void timerCallback() override
    {
        if (cancelRequested.load() || currentStepIdx >= static_cast<int> (activePlan.steps.size()))
        {
            stopTimer();
            finishRun();
            return;
        }

        auto& st = activePlan.steps[static_cast<size_t> (currentStepIdx)];

        if (watchStepPhase == 0)
        {
            // Phase 0: Highlight step, focus target track & pane so Luke watches Jarvis navigate!
            st.status = StepStatus::Running;
            if (onPlanUpdated) onPlanUpdated (activePlan, currentStepIdx, true, execMode);
            if (onStatusMessage) onStatusMessage ("Jarvis [LIVE] " + juce::String (currentStepIdx + 1) + "/" + juce::String (static_cast<int> (activePlan.steps.size())) + ": " + st.title);
            if (! st.targetTrackIndices.empty() && onWatchFocusTrack)
            {
                const juce::String paneHint = (st.kind == StepKind::TuneVocalPitch || st.kind == StepKind::MatchTrackTiming) ? "AudioEditor"
                                            : (st.kind == StepKind::AutoMasterSession) ? "Mastering"
                                            : (st.kind == StepKind::WriteMidiChords) ? "PianoRoll"
                                                                                     : "Mixer";
                onWatchFocusTrack (st.targetTrackIndices.front(), paneHint);
            }
            watchStepPhase = 1;
            watchTickCounter = 0;
            return;
        }

        if (watchStepPhase == 1)
        {
            // Pause briefly (~250ms) so eye tracks the highlight, then kick off smooth fader glide / DSP!
            if (++watchTickCounter < 5) return;
            activeGlides.clear();
            executeStepOnMessageThread (st, true);
            watchStepPhase = activeGlides.empty() ? 3 : 2;
            watchTickCounter = 0;
            if (onMixChanged) onMixChanged();
            return;
        }

        if (watchStepPhase == 2)
        {
            // Animate faders & pans smoothly over 10 ticks (~500ms) so Luke literally watches the console move!
            ++watchTickCounter;
            const float t = juce::jlimit (0.0f, 1.0f, static_cast<float> (watchTickCounter) / 10.0f);
            const float eased = 1.0f - (1.0f - t) * (1.0f - t);
            for (const auto& g : activeGlides)
            {
                if (g.track != nullptr)
                {
                    if (auto* vp = g.track->getVolumePlugin())
                    {
                        vp->setVolumeDb (g.startDb + (g.targetDb - g.startDb) * eased);
                        if (g.glidePan) vp->setPan (g.startPan + (g.targetPan - g.startPan) * eased);
                    }
                }
            }
            if (onMixChanged) onMixChanged();
            if (watchTickCounter >= 10)
            {
                activeGlides.clear();
                watchStepPhase = 3;
                watchTickCounter = 0;
            }
            return;
        }

        if (watchStepPhase == 3)
        {
            // Hold done checkmark briefly (~200ms) then advance to next step!
            if (++watchTickCounter < 4) return;
            if (onPlanUpdated) onPlanUpdated (activePlan, currentStepIdx, true, execMode);
            ++currentStepIdx;
            watchStepPhase = 0;
            watchTickCounter = 0;
            if (currentStepIdx >= static_cast<int> (activePlan.steps.size()))
            {
                stopTimer();
                finishRun();
            }
        }
    }

    void finishRun()
    {
        running.store (false);
        int doneCnt = 0;
        juce::StringArray notes;
        for (const auto& s : activePlan.steps)
        {
            if (s.status == StepStatus::Done) ++doneCnt;
            if (s.resultNote.isNotEmpty()) notes.add ("- " + s.resultNote);
        }
        if (onMixChanged) onMixChanged();
        if (onPlanUpdated) onPlanUpdated (activePlan, currentStepIdx, false, execMode);
        const juce::String summary = "Jarvis finished " + juce::String (doneCnt) + "/" + juce::String (static_cast<int> (activePlan.steps.size()))
                                   + " step(s):\n" + notes.joinIntoString ("\n");
        if (onStatusMessage) onStatusMessage ("Jarvis Done (" + juce::String (doneCnt) + " steps) - Click Undo anytime");
        if (onFinishedSummary) onFinishedSummary (summary);
    }

    void executeStepOnMessageThread (
        Step& s,
        bool animateFaders,
        const std::vector<std::pair<int, AudioMeasure>>* preMeasures = nullptr,
        const std::vector<std::pair<int, std::vector<ProsodyFlexPitch::PitchBlob>>>* prePitchBlobs = nullptr)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        auto setFader = [&] (te::AudioTrack* tr, float targetDb, bool withPan = false, float targetPan = 0.0f)
        {
            if (tr == nullptr) return;
            auto* vp = tr->getVolumePlugin();
            if (vp == nullptr) return;
            targetDb = juce::jlimit (-60.0f, 6.0f, targetDb);
            targetPan = juce::jlimit (-1.0f, 1.0f, targetPan);
            if (animateFaders)
                activeGlides.push_back ({ tr, vp->getVolumeDb(), targetDb, vp->getPan(), targetPan, withPan });
            else
            {
                vp->setVolumeDb (targetDb);
                if (withPan) vp->setPan (targetPan);
            }
        };

        auto findMeasure = [&] (int ti) -> AudioMeasure
        {
            if (preMeasures != nullptr)
                for (const auto& [k, m] : *preMeasures) if (k == ti) return m;
            if (ti >= 0 && ti < tracks.size())
                for (auto* c : tracks[ti]->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        return measureAudioFile (wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile(), formatMgr);
            return {};
        };

        switch (s.kind)
        {
            case StepKind::TuneVocalPitch:
            {
                int tunedClips = 0;
                int totalBlobs = 0;
                for (int ti : s.targetTrackIndices)
                {
                    if (ti < 0 || ti >= tracks.size()) continue;
                    auto* tr = tracks[ti];
                    for (auto* c : tr->getClips())
                    {
                        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        {
                            std::vector<ProsodyFlexPitch::PitchBlob> blobs;
                            if (prePitchBlobs != nullptr)
                                for (const auto& [k, b] : *prePitchBlobs)
                                    if (k == ti) { blobs = b; break; }

                            if (blobs.empty())
                            {
                                const auto f = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile();
                                if (auto r = std::unique_ptr<juce::AudioFormatReader> (formatMgr.createReaderFor (f)))
                                {
                                    const int nSamps = static_cast<int> (juce::jmin<juce::int64> (r->lengthInSamples, static_cast<int64_t> (r->sampleRate * 45.0)));
                                    if (nSamps > 1024)
                                    {
                                        juce::AudioBuffer<float> buf (juce::jmin (2, static_cast<int> (r->numChannels)), nSamps);
                                        r->read (&buf, 0, nSamps, 0, true, buf.getNumChannels() > 1);
                                        blobs = ProsodyFlexPitch::analyzeBuffer (buf, r->sampleRate);
                                        ProsodyFlexPitch::snapBlobsToKey (blobs, s.keyOverride, true);
                                    }
                                }
                            }

                            if (! blobs.empty())
                            {
                                juce::String pMsg;
                                if (ProsodyFlexPitch::applyPitchCorrectionToClip (*wc, blobs, s.pitchCorrectPct, &pMsg))
                                {
                                    ++tunedClips;
                                    totalBlobs += static_cast<int> (blobs.size());
                                }
                            }
                        }
                    }
                }
                s.status = StepStatus::Done;
                s.resultNote = (tunedClips > 0)
                    ? ("Tuned " + juce::String (totalBlobs) + " vocal notes (" + juce::String (juce::roundToInt (s.pitchCorrectPct)) + "% to " + s.keyOverride + ")")
                    : ("No pitched vocal WAV found on target track - record or select a vocal audio track to tune");
                break;
            }

            case StepKind::GainStageTracks:
            {
                juce::StringArray applied;
                for (int ti : s.targetTrackIndices)
                {
                    if (ti < 0 || ti >= tracks.size()) continue;
                    auto* tr = tracks[ti];
                    const auto meas = findMeasure (ti);
                    const float db = computeTargetGainDbForTrack (*tr, meas);
                    setFader (tr, db);
                    applied.add (tr->getName() + " -> " + juce::String (db, 1) + " dB");
                }
                s.status = StepStatus::Done;
                s.resultNote = "Gain-staged " + juce::String (applied.size()) + " track(s): " + applied.joinIntoString (", ");
                break;
            }

            case StepKind::AutoMixSession:
            {
                int si = 0;
                static const float kPans[6] = { -0.28f, 0.28f, -0.46f, 0.46f, -0.20f, 0.20f };
                for (int ti = 0; ti < tracks.size(); ++ti)
                {
                    auto* tr = tracks[ti];
                    const auto role = inferTrackRole (*tr);
                    const auto meas = findMeasure (ti);
                    const float db = computeTargetGainDbForTrack (*tr, meas);
                    const float pan = (role == "Vocal" || role == "Bass" || role == "Drums") ? 0.0f : kPans[si++ % 6];
                    setFader (tr, db, true, pan);

                    auto eq = RevampEqState::loadFromTrack (*tr);
                    eq.enabled = true;
                    if (role == "Vocal")      { eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 90.0;  eq.bands[4].enabled = true; eq.bands[4].gainDb = 2.5; }
                    else if (role == "Bass")  { eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 32.0;  eq.bands[2].enabled = true; eq.bands[2].gainDb = -2.0; }
                    else                      { eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 100.0; eq.bands[2].enabled = true; eq.bands[2].gainDb = -2.4; }
                    RevampEqState::saveToTrack (*tr, eq);
                }
                s.status = StepStatus::Done;
                s.resultNote = "Auto-mixed " + juce::String (tracks.size()) + " tracks (" + s.styleName + " balance, masking EQ & stereo spread)";
                break;
            }

            case StepKind::AutoMasterSession:
            {
                // Trim tracks slightly for clean -6 dBFS master headroom, then load/open Ozone 12!
                double maxPk = -60.0;
                for (int ti = 0; ti < tracks.size(); ++ti)
                    maxPk = juce::jmax (maxPk, findMeasure (ti).peakDb);
                if (maxPk > -6.0)
                {
                    const float trim = static_cast<float> (juce::jlimit (-10.0, -1.5, -6.0 - maxPk));
                    for (auto* tr : tracks)
                        if (auto* vp = tr->getVolumePlugin())
                            setFader (tr, vp->getVolumeDb() + trim);
                }
                juce::PluginDescription ozDesc;
                if (TabLogicPluginSlots::findPluginByQuery (edit.engine, "Ozone", false, ozDesc, true))
                {
                    te::ExternalPlugin* existing = nullptr;
                    for (auto* ext : TabLogicPluginSlots::getMasterAudioFx (edit))
                        if (ext->getName().containsIgnoreCase ("Ozone")) { existing = ext; break; }
                    if (existing != nullptr)
                        TabLogicPluginSlots::showPluginGuiWhenReady (te::ExternalPlugin::Ptr (existing));
                    else
                        TabLogicPluginSlots::loadMasterPluginIntoSlot (edit, ozDesc, nullptr, true, nullptr);
                    s.resultNote = "Prepped -6 dBFS headroom & launched " + ozDesc.name + " on Stereo Out";
                }
                else
                {
                    s.resultNote = "Prepped -6 dBFS headroom on Stereo Out (scan plugins for Ozone 12)";
                }
                s.status = StepStatus::Done;
                break;
            }

            case StepKind::MatchTrackTiming:
            {
                if (! s.targetTrackIndices.empty() && s.refTrackIndex >= 0 && s.refTrackIndex < tracks.size())
                {
                    auto* tgtTr = tracks[s.targetTrackIndices.front()];
                    auto* refTr = tracks[s.refTrackIndex];
                    te::WaveAudioClip* refWc = nullptr;
                    te::WaveAudioClip* tgtWc = nullptr;
                    for (auto* c : refTr->getClips()) if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) { refWc = w; break; }
                    for (auto* c : tgtTr->getClips()) if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) { tgtWc = w; break; }
                    if (refWc != nullptr && tgtWc != nullptr)
                    {
                        juce::String alignMsg;
                        TabLogicFlexWarp::alignClipTimingToReference (*tgtWc, *refWc, formatMgr, 0.90, 0.140, &alignMsg);
                        s.resultNote = alignMsg.isNotEmpty() ? alignMsg : ("Matched timing of " + tgtTr->getName() + " to " + refTr->getName());
                    }
                    else
                    {
                        s.resultNote = "Timing match ready (add audio clips to target & reference tracks)";
                    }
                }
                s.status = StepStatus::Done;
                break;
            }

            case StepKind::AdjustTrackMix:
            {
                for (int ti : s.targetTrackIndices)
                {
                    if (ti < 0 || ti >= tracks.size()) continue;
                    auto* tr = tracks[ti];
                    if (auto* vp = tr->getVolumePlugin())
                    {
                        float nextDb = vp->getVolumeDb();
                        if (s.setVolExact)      nextDb = s.volExactDb;
                        else if (s.setVolDelta) nextDb = vp->getVolumeDb() + s.volDeltaDb;
                        if (s.setVolExact || s.setVolDelta || s.setPan)
                            setFader (tr, nextDb, s.setPan, s.pan);
                    }
                    if (s.setMute) tr->setMute (s.muteVal);
                    if (s.setSolo) tr->setSolo (s.soloVal);
                    if (s.setBus1 || s.setBus2)
                    {
                        auto sends = TrackSendsState::loadFromTrack (*tr);
                        if (s.setBus1)
                        {
                            if (s.bus1Needle.isNotEmpty()) TrackSendsState::ensureAuxBusWithPreset (edit, 0, s.bus1Label, s.bus1Needle);
                            sends.slots[0] = { 0, s.bus1Label, s.bus1Db, true };
                        }
                        if (s.setBus2)
                        {
                            if (s.bus2Needle.isNotEmpty()) TrackSendsState::ensureAuxBusWithPreset (edit, 1, s.bus2Label, s.bus2Needle);
                            sends.slots[1] = { 1, s.bus2Label, s.bus2Db, true };
                        }
                        TrackSendsState::saveToTrack (*tr, sends);
                    }
                }
                s.status = StepStatus::Done;
                s.resultNote = s.title;
                break;
            }

            case StepKind::ShapeTrackEqAndFx:
            {
                for (int ti : s.targetTrackIndices)
                {
                    if (ti < 0 || ti >= tracks.size()) continue;
                    auto* tr = tracks[ti];
                    for (const auto& q : s.pluginQueries)
                    {
                        juce::PluginDescription d;
                        if (TabLogicPluginSlots::findPluginByQuery (edit.engine, q, false, d, true))
                            TabLogicPluginSlots::loadPluginIntoSlot (edit, *tr, d, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, false, nullptr);
                    }
                    if (s.hasEq)
                        RevampEqState::saveToTrack (*tr, s.eqState);
                    if (s.setBus1 || s.setBus2)
                    {
                        auto sends = TrackSendsState::loadFromTrack (*tr);
                        if (s.setBus1)
                        {
                            if (s.bus1Needle.isNotEmpty()) TrackSendsState::ensureAuxBusWithPreset (edit, 0, s.bus1Label, s.bus1Needle);
                            sends.slots[0] = { 0, s.bus1Label, s.bus1Db, true };
                        }
                        if (s.setBus2)
                        {
                            if (s.bus2Needle.isNotEmpty()) TrackSendsState::ensureAuxBusWithPreset (edit, 1, s.bus2Label, s.bus2Needle);
                            sends.slots[1] = { 1, s.bus2Label, s.bus2Db, true };
                        }
                        TrackSendsState::saveToTrack (*tr, sends);
                    }
                }
                s.status = StepStatus::Done;
                s.resultNote = s.title;
                break;
            }

            case StepKind::EditTrackAudio:
            {
                const double secPerBar = 4.0 * (60.0 / juce::jmax (20.0, edit.tempoSequence.getBpmAt ({})));
                for (int ti : s.targetTrackIndices)
                {
                    if (ti < 0 || ti >= tracks.size()) continue;
                    for (auto* c : tracks[ti]->getClips())
                    {
                        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        {
                            if (s.runReverse) wc->setIsReversed (! wc->getIsReversed());
                            if (s.runNormalize)
                            {
                                const auto m = findMeasure (ti);
                                if (m.hasAudio && m.peakDb > -55.0)
                                    wc->setGainDB (juce::jlimit (-24.0f, 18.0f, static_cast<float> (-1.0 - m.peakDb)));
                            }
                            const double maxF = wc->getPosition().getLength().inSeconds() * 0.48;
                            if (s.runFadeIn)  wc->setFadeIn  (te::TimeDuration::fromSeconds (juce::jmin (maxF, s.fadeInBars * secPerBar)));
                            if (s.runFadeOut) wc->setFadeOut (te::TimeDuration::fromSeconds (juce::jmin (maxF, s.fadeOutBars * secPerBar)));
                        }
                    }
                }
                s.status = StepStatus::Done;
                s.resultNote = s.title;
                break;
            }

            case StepKind::OpenMelodyne:
            {
                if (! s.targetTrackIndices.empty() && s.targetTrackIndices.front() < tracks.size())
                {
                    juce::String err;
                    TabLogicPluginSlots::openOrInsertMelodyne (edit, *tracks[s.targetTrackIndices.front()], true, &err);
                }
                s.status = StepStatus::Done;
                s.resultNote = s.title;
                break;
            }

            case StepKind::WriteMidiChords:
            {
                if (! s.targetTrackIndices.empty() && s.targetTrackIndices.front() < tracks.size())
                {
                    auto* tr = tracks[s.targetTrackIndices.front()];
                    static const char* kN[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
                    int rootPc = 7;
                    for (int i = 0; i < 12; ++i)
                        if (s.keyOverride.startsWithIgnoreCase (kN[i])) rootPc = i;
                    const bool isMin = s.keyOverride.containsIgnoreCase ("minor");
                    const int baseRoot = 48 + rootPc;
                    const double startSec = juce::jmax (0.0, edit.getTransport().getPosition().inSeconds());
                    const double bpm = juce::jmax (20.0, edit.tempoSequence.getBpmAt (te::TimePosition::fromSeconds (startSec)));
                    if (auto clip = tr->insertMIDIClip ("Jarvis " + s.chordStyle + " (" + s.keyOverride + ")",
                        te::TimeRange (te::TimePosition::fromSeconds (startSec), te::TimePosition::fromSeconds (startSec + 32.0 * (60.0 / bpm))), nullptr))
                    {
                        auto& seq = clip->getSequence();
                        const std::array<std::vector<int>, 4> prog = isMin
                            ? std::array<std::vector<int>, 4> {{ { 0,7,12,15,19,22 }, { -4,3,8,12,15 }, { -2,5,10,14,17 }, { -5,2,7,10,14 } }}
                            : std::array<std::vector<int>, 4> {{ { 0,7,12,14,16 },   { 7,11,14,19 },   { 9,12,16,19 },   { 5,12,14,17,21 } }};
                        for (int bar = 0; bar < 8; ++bar)
                        {
                            const auto& v = prog[static_cast<size_t> (bar % 4)];
                            for (size_t ni = 0; ni < v.size(); ++ni)
                            {
                                const int pitch = juce::jlimit (36, 84, baseRoot + v[ni]);
                                const double strum = static_cast<double> (ni) * 0.035;
                                seq.addNote (pitch, te::BeatPosition::fromBeats (static_cast<double> (bar) * 4.0 + strum),
                                             te::BeatDuration::fromBeats (3.85 - strum), 88, 0, nullptr);
                            }
                        }
                    }
                }
                s.status = StepStatus::Done;
                s.resultNote = s.title;
                break;
            }
        }
    }

    te::Edit& edit;
    juce::AudioFormatManager formatMgr;
    ExecutionMode execMode = ExecutionMode::Background;
    Plan activePlan;
    int currentStepIdx = 0;
    int watchStepPhase = 0;
    int watchTickCounter = 0;
    std::vector<FaderGlide> activeGlides;
    std::vector<TrackUndoEntry> undoBundle;

    std::atomic<bool> running { false };
    std::atomic<bool> cancelRequested { false };
    std::shared_ptr<std::atomic<bool>> aliveFlag = std::make_shared<std::atomic<bool>> (true);
    std::unique_ptr<std::thread> workerThread;
};
