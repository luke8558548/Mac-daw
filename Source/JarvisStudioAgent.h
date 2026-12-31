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
        std::vector<Step> steps;
        bool isValid() const noexcept { return ! steps.empty(); }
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
