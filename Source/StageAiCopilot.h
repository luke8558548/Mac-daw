#pragma once

#include <JuceHeader.h>
#include "TabLogicLookAndFeel.h"
#include "LiveKeysEngine.h"
#include "StageLibraryVault.h"
#include "ProsodyVoiceInput.h"

#include <functional>
#include <memory>
#include <vector>

/**
 * Prosody Stage AI Copilot (Voice + Text) & Reusable Song/Patch Vault UI:
 *  - StageAiEngine: parses natural-language live performance requests (offline instant + optional Gemini 2.5 Flash)
 *    into executable StageAiActions:
 *      * Build Patch from description / song reference ("80s synth strings", "80s funk keys", "Gratitude worship patch", etc.)
 *      * Build full Church or Band Setlist (parses custom song/key/BPM lists or builds curated starter sets)
 *      * Import Keys Patch from any Prosody Studio song (.tracktionedit / .lukedaw)
 *      * Live mix/FX/drone/tempo tweaks ("more reverb", "turn pad up 3 dB", "drone on in E", "tempo 76")
 *      * Save active Patch or Song directly into the permanent Church/Band Vault
 *  - StageAiCopilotPanel: compact collapsible Voice Mic + Text Copilot bar with quick-action chips, live response feed & 1-click Undo!
 *  - StageVaultPanel: clean slide-over Songs & Patches Vault browser (filter by Church / Band / 80s / All) to load into any Setlist!
 */
namespace StageAiEngine
{
    struct SetlistSongSpec
    {
        juce::String title;
        double bpm = 120.0;
        juce::String key { "G major" };
        int droneKey = 7;
        juce::String styleHint;
    };

    struct StageAiAction
    {
        enum class Kind
        {
            None,
            BuildPatch,
            BuildSetlist,
            ImportStudioKeys,
            TweakLiveRig,
            SaveToVault
        };

        Kind kind = Kind::None;
        juce::String summary;
        juce::String replyText;

        // BuildPatch fields
        juce::String patchName;
        LiveSceneSnapshot sceneA;
        LiveSceneSnapshot sceneB;
        int sceneMode = 0; // 0=A, 1=B, 2=Both A+B
        int droneKey = -1; // -1 = keep current
        std::array<juce::String, 4> layerPluginQueries; // optional VST3/AU search hints per layer
        juce::String reverbPluginQuery;
        juce::String delayPluginQuery;

        // BuildSetlist fields
        bool replaceSetlist = false;
        std::vector<SetlistSongSpec> songs;

        // ImportStudioKeys fields
        juce::String studioSongSearch;

        // TweakLiveRig fields
        bool setTempo = false;
        double newBpm = 120.0;
        bool setDroneOn = false;
        bool droneOnVal = false;
        bool setDroneKey = false;
        int newDroneKey = 7;
        bool setSceneMode = false;
        int newSceneMode = 0;
        int tweakLayerIdx = -1; // 0..3
        float tweakLayerDbDelta = 0.0f;
        bool tweakReverbMix = false;
        float reverbMixDelta = 0.0f;
        bool tweakDelayMix = false;
        float delayMixDelta = 0.0f;
        bool tweakBrightness = false;
        float brightnessDelta = 0.0f;

        // SaveToVault fields
        bool saveSongInsteadOfPatch = false;
        juce::String vaultCategory { "Church" };
    };

    inline int parseKeyIndexFromText (const juce::String& text, int fallback = -1)
    {
        static const struct { const char* tok; int idx; } kKeys[] = {
            { "c#", 1 }, { "db", 1 }, { "d#", 3 }, { "eb", 3 },
            { "f#", 6 }, { "gb", 6 }, { "g#", 8 }, { "ab", 8 },
            { "a#", 10 }, { "bb", 10 },
            { "c", 0 }, { "d", 2 }, { "e", 4 }, { "f", 5 },
            { "g", 7 }, { "a", 9 }, { "b", 11 }
        };
        const auto low = text.toLowerCase();
        for (const auto& k : kKeys)
        {
            const juce::String p1 = "in " + juce::String (k.tok) + " ";
            const juce::String p2 = "key of " + juce::String (k.tok);
            const juce::String p3 = "in " + juce::String (k.tok);
            if (low.contains (p1) || low.contains (p2) || low.endsWith (p3))
                return k.idx;
        }
        return fallback;
    }

    inline juce::String keyNameForIndex (int idx)
    {
        static const char* kNames[12] = { "C major", "Db major", "D major", "Eb major", "E major", "F major",
                                          "F# major", "G major", "Ab major", "A major", "Bb major", "B major" };
        return kNames[juce::jlimit (0, 11, idx)];
    }

    inline double extractNumberNear (const juce::String& low, const juce::String& anchor, double fallback)
    {
        const int pos = low.indexOf (anchor);
        if (pos < 0) return fallback;
        juce::String sub = low.substring (juce::jmax (0, pos - 12), juce::jmin (low.length(), pos + 18));
        juce::String num;
        bool seenDigit = false;
        for (auto ch : sub)
        {
            if (juce::CharacterFunctions::isDigit (ch) || ch == '.' || (ch == '-' && ! seenDigit))
            {
                num += ch;
                if (juce::CharacterFunctions::isDigit (ch)) seenDigit = true;
            }
            else if (seenDigit) break;
        }
        return seenDigit ? num.getDoubleValue() : fallback;
    }

    inline StageAiAction buildPatchRecipe (const juce::String& prompt, const LiveSceneSnapshot& baseA, const LiveSceneSnapshot& baseB)
    {
        StageAiAction act;
        act.kind = StageAiAction::Kind::BuildPatch;
        act.sceneA = baseA;
        act.sceneB = baseB;
        const auto low = prompt.toLowerCase();
        const int parsedKey = parseKeyIndexFromText (prompt, -1);
        act.droneKey = parsedKey;

        // 1. 80s Synth Strings / Analog Strings (Juno-106 / OB-Xa / Prophet vibe)
        if (low.contains ("80s") && (low.contains ("string") || low.contains ("synth") || low.contains ("pad") || low.contains ("africa") || low.contains ("jump")))
        {
            act.patchName = low.contains ("string") ? "80s Analog Synth Strings" : "80s Synth Stack";
            act.sceneA.layers[0] = { false, -8.0f, 21, 108, 0, 0, 1, 127, 0, false, 0 };
            act.sceneA.layers[1] = { true,  -1.0f, 36, 108, 4, 0, 1, 127, 0, true,  2 }; // Warm Analog Strings/Pad
            act.sceneA.layers[2] = { true,  -3.5f, 48, 108, 4, 0, 1, 127, 1, true,  1 }; // High Octave Shimmer String Lead
            act.sceneA.layers[3] = { true,  -4.5f, 21,  55, 0, 4, 1, 127, -1, false, 0 }; // Analog Sub/Brass Bass Split
            act.sceneA.fx.modOn = true;    act.sceneA.fx.modType = 1; // Juno Ensemble Chorus!
            act.sceneA.fx.modRate = 0.34f; act.sceneA.fx.modDepth = 0.76f;
            act.sceneA.fx.driveOn = true;  act.sceneA.fx.driveType = 0; act.sceneA.fx.driveAmt = 0.24f; act.sceneA.fx.toneTilt = 0.56f;
            act.sceneA.fx.eqOn = true;     act.sceneA.fx.eqLow = 0.56f; act.sceneA.fx.eqMid = 0.44f; act.sceneA.fx.eqHigh = 0.68f;
            act.sceneA.fx.delayOn = true;  act.sceneA.fx.delayDiv = 1; act.sceneA.fx.delayFdbk = 0.32f; act.sceneA.fx.delayLoPass = 0.62f; act.sceneA.fx.delayMix = 0.20f;
            act.sceneA.fx.reverbOn = true; act.sceneA.fx.reverbType = 2; act.sceneA.fx.reverbDecay = 0.72f; act.sceneA.fx.reverbHighCut = 0.64f; act.sceneA.fx.reverbMix = 0.42f;
            act.sceneA.fx.compOn = true;   act.sceneA.fx.compAmt = 0.32f;

            // Scene B: Full 80s Stadium Swell (adds bright Brass/Piano layer + deeper reverb!)
            act.sceneB = act.sceneA;
            act.sceneB.layers[0].enabled = true; act.sceneB.layers[0].volumeDb = -4.0f;
            act.sceneB.layers[1].volumeDb = 0.5f;
            act.sceneB.layers[2].volumeDb = -1.0f;
            act.sceneB.fx.reverbDecay = 0.84f; act.sceneB.fx.reverbMix = 0.52f;
            act.sceneMode = 0;
            act.layerPluginQueries = { "Keyscape", "Omnisphere", "Juno", "Omnisphere" };
            act.reverbPluginQuery  = "Valhalla";
            act.delayPluginQuery   = "H-Delay";
            act.summary = "Built '80s Analog Synth Strings' patch (Ensemble Chorus, Warm Hall Reverb, Split Sub Bass + Scene B Swell)";
            act.replyText = "Done! Built '" + act.patchName + "' with lush Juno-style Ensemble Chorus, wide 80s Hall Reverb (Valhalla), octave-stacked Strings/Pad layers, analog bass split on the left hand, and a bigger Chorus swell on Scene B.";
            return act;
        }

        // 2. 80s Funk Keys (EP / Clav / Brass Stabs)
        if (low.contains ("funk") || low.contains ("clav") || low.contains ("rhodes") || low.contains ("electric piano"))
        {
            act.patchName = low.contains ("80s") ? "80s Funk EP + Clav" : "Funky Electric Piano";
            act.sceneA.layers[0] = { true,   0.0f, 21, 108, 0, 0, 1, 127, 0, false, 0 }; // Bright EP / Clav
            act.sceneA.layers[1] = { false, -8.0f, 36, 108, 0, 0, 1, 127, 0, false, 0 };
            act.sceneA.layers[2] = { true,  -4.0f, 60, 108, 2, 0, 75, 127, 0, false, 0 }; // Velocity-triggered Brass/Lead bite!
            act.sceneA.layers[3] = { true,  -3.0f, 21,  55, 0, 2, 1, 127, 0, false, 0 }; // Punchy Synth Bass left hand
            act.sceneA.fx.modOn = true;    act.sceneA.fx.modType = 2; // Funk Phaser / Auto-Chorus
            act.sceneA.fx.modRate = 0.48f; act.sceneA.fx.modDepth = 0.58f;
            act.sceneA.fx.driveOn = true;  act.sceneA.fx.driveType = 1; act.sceneA.fx.driveAmt = 0.34f; act.sceneA.fx.toneTilt = 0.64f;
            act.sceneA.fx.eqOn = true;     act.sceneA.fx.eqLow = 0.42f; act.sceneA.fx.eqMid = 0.56f; act.sceneA.fx.eqHigh = 0.72f;
            act.sceneA.fx.delayOn = true;  act.sceneA.fx.delayDiv = 2; act.sceneA.fx.delayFdbk = 0.16f; act.sceneA.fx.delayLoPass = 0.75f; act.sceneA.fx.delayMix = 0.16f;
            act.sceneA.fx.reverbOn = true; act.sceneA.fx.reverbType = 0; act.sceneA.fx.reverbDecay = 0.32f; act.sceneA.fx.reverbHighCut = 0.76f; act.sceneA.fx.reverbMix = 0.18f;
            act.sceneA.fx.compOn = true;   act.sceneA.fx.compAmt = 0.54f;

            act.sceneB = act.sceneA;
            act.sceneB.layers[1].enabled = true; act.sceneB.layers[1].volumeDb = -4.0f;
            act.sceneB.fx.driveAmt = 0.48f;
            act.sceneMode = 0;
            act.layerPluginQueries = { "Keyscape", "Omnisphere", "Kontakt", "Omnisphere" };
            act.reverbPluginQuery  = "Valhalla";
            act.delayPluginQuery   = "H-Delay";
            act.summary = "Built '" + act.patchName + "' (Phaser, Crisp Tube Bite, Tight Comp, Velocity Brass & Bass Split)";
            act.replyText = "Groovy! Built '" + act.patchName + "' with punchy compression, funky Phaser modulation, bright top-end EQ, short slapback H-Delay, and velocity-triggered high stabs on Layer 3.";
            return act;
        }

        // 3. Worship Anthem / Song Reference (Gratitude, Way Maker, Goodness of God, Elevation / Hillsong style)
        juce::String refTitle = "Worship Anthem Keys";
        if (low.contains ("gratitude"))          { refTitle = "Gratitude - Felt Piano + Swell"; if (act.droneKey < 0) act.droneKey = 11; }
        else if (low.contains ("way maker"))     { refTitle = "Way Maker - Piano + Shimmer";    if (act.droneKey < 0) act.droneKey = 4;  }
        else if (low.contains ("goodness"))      { refTitle = "Goodness of God - Warm Grand";   if (act.droneKey < 0) act.droneKey = 8;  }
        else if (low.contains ("house of"))      { refTitle = "House of the Lord - Bright Keys"; if (act.droneKey < 0) act.droneKey = 10; }
        else if (low.contains ("oceans"))        { refTitle = "Oceans - Ambient Piano + Cloud"; if (act.droneKey < 0) act.droneKey = 2;  }
        else if (low.contains ("ambient") || low.contains ("shimmer") || low.contains ("pad"))
            refTitle = "Lush Shimmer Pad + Piano";
        else if (low.contains ("piano") || low.contains ("felt"))
            refTitle = "Warm Felt Piano + Pad";

        act.patchName = refTitle;
        // Scene A: Intimate Verse (Warm Piano + subtle low-filtered Pad)
        act.sceneA.layers[0] = { true,   0.0f, 21, 108, 0, 0, 1, 127, 0, false, 0 };
        act.sceneA.layers[1] = { true,  -7.5f, 36, 108, 4, 0, 1, 127, 0, true,  1 }; // Mod/Expr swell pad
        act.sceneA.layers[2] = { false, -6.0f, 55, 108, 3, 0, 1, 127, 0, true,  1 };
        act.sceneA.layers[3] = { false, -5.0f, 21,  57, 0, 4, 1, 127, 0, false, 0 };
        act.sceneA.fx.modOn = false;
        act.sceneA.fx.driveOn = true;  act.sceneA.fx.driveType = 0; act.sceneA.fx.driveAmt = 0.14f; act.sceneA.fx.toneTilt = 0.46f;
        act.sceneA.fx.eqOn = true;     act.sceneA.fx.eqLow = 0.54f; act.sceneA.fx.eqMid = 0.47f; act.sceneA.fx.eqHigh = 0.56f;
        act.sceneA.fx.delayOn = true;  act.sceneA.fx.delayDiv = 1; act.sceneA.fx.delayFdbk = 0.28f; act.sceneA.fx.delayLoPass = 0.50f; act.sceneA.fx.delayMix = 0.16f;
        act.sceneA.fx.reverbOn = true; act.sceneA.fx.reverbType = 4; act.sceneA.fx.reverbDecay = 0.68f; act.sceneA.fx.reverbHighCut = 0.56f; act.sceneA.fx.reverbMix = 0.36f;
        act.sceneA.fx.compOn = true;   act.sceneA.fx.compAmt = 0.24f;

        // Scene B: Big Chorus / Bridge Swell (Piano + Full Shimmer Pad + Octave Lead + Warm Sub Bass!)
        act.sceneB = act.sceneA;
        act.sceneB.layers[0].volumeDb = 0.5f;
        act.sceneB.layers[1].enabled = true; act.sceneB.layers[1].volumeDb = -1.5f;
        act.sceneB.layers[2].enabled = true; act.sceneB.layers[2].volumeDb = -3.0f;
        act.sceneB.layers[3].enabled = true; act.sceneB.layers[3].volumeDb = -3.5f;
        act.sceneB.fx.modOn = true; act.sceneB.fx.modType = 0; act.sceneB.fx.modDepth = 0.42f;
        act.sceneB.fx.delayMix = 0.26f;
        act.sceneB.fx.reverbDecay = 0.82f; act.sceneB.fx.reverbMix = 0.48f;

        act.sceneMode = (low.contains ("chorus") || low.contains ("big") || low.contains ("both")) ? 2 : 0;
        act.layerPluginQueries = { "Keyscape", "Omnisphere", "Omnisphere", "Omnisphere" };
        act.reverbPluginQuery  = "Valhalla";
        act.delayPluginQuery   = "H-Delay";
        act.summary = "Built '" + act.patchName + "' (Scene A: Verse Piano+Pad | Scene B: Big Shimmer Chorus Swell + Dotted-8th Delay)";
        act.replyText = "Ready for stage! Built '" + act.patchName + "' — Scene A gives you an intimate Piano + warm Pad, Scene B opens up full Shimmer Pad, Lead, Sub Bass, dotted-8th H-Delay & lush Valhalla reverb. Hit A+B for max anthem energy.";
        return act;
    }

    inline StageAiAction interpretPrompt (const juce::String& prompt,
                                          const LiveSceneSnapshot& curA,
                                          const LiveSceneSnapshot& curB)
    {
        StageAiAction act;
        const auto trimmed = prompt.trim();
        const auto low = trimmed.toLowerCase();
        if (trimmed.isEmpty()) return act;

        // 1. Import Keys Patch from a Prosody Studio Song File
        if ((low.contains ("studio") && (low.contains ("file") || low.contains ("song") || low.contains ("keys") || low.contains ("patch") || low.contains ("import")))
            || low.contains ("from studio"))
        {
            act.kind = StageAiAction::Kind::ImportStudioKeys;
            act.summary = "Import Keys instruments & FX from a Prosody Studio song into a new Stage Patch";
            act.replyText = "Opening your Prosody Studio song picker — I'll pull its Keys/Piano/Synth plugins and saved presets straight into a playable Stage Patch!";
            return act;
        }

        // 2. Save to Reusable Song / Patch Vault
        if (low.contains ("save") && (low.contains ("vault") || low.contains ("library") || low.contains ("store")))
        {
            act.kind = StageAiAction::Kind::SaveToVault;
            act.saveSongInsteadOfPatch = low.contains ("song");
            if (low.contains ("band") || low.contains ("gig"))       act.vaultCategory = "Band";
            else if (low.contains ("80s") || low.contains ("funk"))  act.vaultCategory = "80s / Funk";
            else if (low.contains ("piano") || low.contains ("pad")) act.vaultCategory = "Piano + Pads";
            else                                                     act.vaultCategory = "Church";
            act.summary = juce::String (act.saveSongInsteadOfPatch ? "Saved Song to " : "Saved Patch to ") + act.vaultCategory + " Vault";
            act.replyText = act.summary + " — you can now drop it into any future setlist from the Vault drawer!";
            return act;
        }

        // 3. Build a Full Church / Band Setlist
        if ((low.contains ("build") || low.contains ("create") || low.contains ("make"))
            && (low.contains ("setlist") || low.contains ("set for") || low.contains ("church set") || low.contains ("sunday set") || low.contains ("band set")))
        {
            act.kind = StageAiAction::Kind::BuildSetlist;
            act.replaceSetlist = low.contains ("replace") || low.contains ("new set");

            // Check if user listed custom songs separated by commas or semicolons after ':'
            const int colon = trimmed.indexOfChar (':');
            if (colon >= 0)
            {
                juce::StringArray parts = juce::StringArray::fromTokens (trimmed.substring (colon + 1), ",;\n", "");
                for (auto rawPart : parts)
                {
                    rawPart = rawPart.trim();
                    if (rawPart.length() < 2) continue;
                    SetlistSongSpec sp;
                    sp.bpm = extractNumberNear (rawPart.toLowerCase(), "bpm", 120.0);
                    sp.droneKey = parseKeyIndexFromText ("in " + rawPart, 7);
                    sp.key = keyNameForIndex (sp.droneKey);
                    // Strip trailing BPM / key hints cleanly for song title
                    sp.title = rawPart.upToFirstOccurrenceOf (" bpm", false, true).trim();
                    if (sp.title.isEmpty()) sp.title = rawPart;
                    act.songs.push_back (sp);
                }
            }

            if (act.songs.empty())
            {
                if (low.contains ("band") || low.contains ("funk") || low.contains ("80s") || low.contains ("gig"))
                {
                    act.songs = {
                        { "80s Synth Opener",     118.0, "A major",  9, "80s synth strings" },
                        { "Funk Groove Jam",      106.0, "E major",  4, "80s funk keys"     },
                        { "Ballad Piano Feature",  74.0, "C major",  0, "warm felt piano"   },
                        { "Encore Arena Anthem",  126.0, "G major",  7, "80s synth strings" }
                    };
                }
                else
                {
                    // Curated Sunday Church Worship Set (Opener -> Anthem -> Intimate -> Response)
                    act.songs = {
                        { "House of the Lord",  86.0, "Bb major", 10, "house of the lord" },
                        { "Gratitude",          78.0, "B major",  11, "gratitude"         },
                        { "Goodness of God",    63.0, "Ab major",  8, "goodness of god"   },
                        { "Way Maker",          68.0, "E major",   4, "way maker"         }
                    };
                }
            }

            act.summary = "Built " + juce::String (static_cast<int> (act.songs.size())) + "-song setlist with keys, BPMs & tailored Verse/Chorus/Bridge patches";
            act.replyText = "Setlist ready! Added " + juce::String (static_cast<int> (act.songs.size()))
                          + " songs with tempos, keys, Tonic Drone keys, and Verse/Chorus/Bridge patches. Use Up/Down arrows to step straight through the set!";
            return act;
        }

        // 4. Live Rig Tweaks (volume, reverb, delay, drone, tempo, scenes)
        const bool isTweak = low.contains ("more ") || low.contains ("less ") || low.contains ("turn ")
                          || low.contains ("tempo") || low.contains ("bpm") || low.contains ("drone")
                          || low.contains ("scene ") || low.contains ("brighter") || low.contains ("darker");
        const bool isNewPatch = low.contains ("build") || low.contains ("make") || low.contains ("patch")
                             || low.contains ("80s") || low.contains ("funk") || low.contains ("string")
                             || low.contains ("gratitude") || low.contains ("way maker") || low.contains ("goodness")
                             || low.contains ("reference") || low.contains ("sound");

        if (isTweak && ! isNewPatch)
        {
            act.kind = StageAiAction::Kind::TweakLiveRig;
            juce::StringArray changes;

            if (low.contains ("bpm") || low.contains ("tempo"))
            {
                double b = extractNumberNear (low, "bpm", -1.0);
                if (b < 40.0) b = extractNumberNear (low, "tempo", -1.0);
                if (b >= 40.0 && b <= 240.0) { act.setTempo = true; act.newBpm = b; changes.add ("Tempo -> " + juce::String (b, 0) + " BPM"); }
            }
            if (low.contains ("drone"))
            {
                if (low.contains ("off") || low.contains ("stop"))      { act.setDroneOn = true; act.droneOnVal = false; changes.add ("Drone OFF"); }
                else if (low.contains ("on") || low.contains ("start")) { act.setDroneOn = true; act.droneOnVal = true;  changes.add ("Drone ON");  }
                const int dk = parseKeyIndexFromText (prompt, -1);
                if (dk >= 0) { act.setDroneKey = true; act.newDroneKey = dk; changes.add ("Drone Key -> " + keyNameForIndex (dk)); }
            }
            if (low.contains ("both") || low.contains ("a+b"))       { act.setSceneMode = true; act.newSceneMode = 2; changes.add ("Scene -> BOTH A+B"); }
            else if (low.contains ("scene b"))                        { act.setSceneMode = true; act.newSceneMode = 1; changes.add ("Scene -> B"); }
            else if (low.contains ("scene a"))                        { act.setSceneMode = true; act.newSceneMode = 0; changes.add ("Scene -> A"); }

            if (low.contains ("reverb"))
            {
                act.tweakReverbMix = true;
                act.reverbMixDelta = (low.contains ("less") || low.contains ("down") || low.contains ("lower")) ? -0.14f : 0.14f;
                changes.add (act.reverbMixDelta > 0.0f ? "Reverb Mix +14%" : "Reverb Mix -14%");
            }
            if (low.contains ("delay"))
            {
                act.tweakDelayMix = true;
                act.delayMixDelta = (low.contains ("less") || low.contains ("down") || low.contains ("lower")) ? -0.12f : 0.12f;
                changes.add (act.delayMixDelta > 0.0f ? "Delay Mix +12%" : "Delay Mix -12%");
            }
            if (low.contains ("brighter") || low.contains ("darker"))
            {
                act.tweakBrightness = true;
                act.brightnessDelta = low.contains ("darker") ? -0.16f : 0.16f;
                changes.add (act.brightnessDelta > 0.0f ? "Tone Brighter" : "Tone Warmer/Darker");
            }
            if (low.contains ("piano") || low.contains ("pad") || low.contains ("lead") || low.contains ("bass"))
            {
                act.tweakLayerIdx = low.contains ("piano") ? 0 : (low.contains ("pad") ? 1 : (low.contains ("lead") ? 2 : 3));
                const bool down = low.contains ("down") || low.contains ("less") || low.contains ("lower") || low.contains ("quieter");
                double amt = extractNumberNear (low, "db", 2.5);
                if (amt <= 0.1 || amt > 18.0) amt = 2.5;
                act.tweakLayerDbDelta = static_cast<float> (down ? -std::abs (amt) : std::abs (amt));
                changes.add ("Layer " + juce::String (act.tweakLayerIdx + 1) + " " + (act.tweakLayerDbDelta > 0 ? "+" : "") + juce::String (act.tweakLayerDbDelta, 1) + " dB");
            }

            if (! changes.isEmpty())
            {
                act.summary = changes.joinIntoString (" | ");
                act.replyText = "Adjusted live rig: " + act.summary + ".";
                return act;
            }
        }

        // 5. Default: Build a musical Patch from the user's description / reference!
        return buildPatchRecipe (prompt, curA, curB);
    }

    /** Shared Gemini API key path (unified with Prosody Studio ai_config.json + GEMINI_API_KEY env var). */
    inline juce::File getSharedGeminiKeyFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("gemini_key.txt");
    }

    inline juce::File getSharedAiConfigFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("ai_config.json");
    }

    inline juce::String loadSharedGeminiApiKey()
    {
        const auto env = juce::SystemStats::getEnvironmentVariable ("GEMINI_API_KEY", "").trim();
        if (env.isNotEmpty()) return env;

        const auto cfg = getSharedAiConfigFile();
        if (cfg.existsAsFile())
            if (auto* obj = juce::JSON::parse (cfg.loadFileAsString()).getDynamicObject())
                if (const auto k = obj->getProperty ("geminiApiKey").toString().trim(); k.isNotEmpty())
                    return k;

        const auto f = getSharedGeminiKeyFile();
        return f.existsAsFile() ? f.loadFileAsString().trim() : juce::String();
    }

    inline void saveSharedGeminiApiKey (const juce::String& key)
    {
        const auto trimmed = key.trim();
        getSharedGeminiKeyFile().replaceWithText (trimmed);
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("geminiApiKey", trimmed);
        getSharedAiConfigFile().replaceWithText (juce::JSON::toString (juce::var (obj), true));
    }

    inline void verifyGeminiKeyAsync (const juce::String& apiKey,
                                      std::function<void (bool ok, juce::String message)> callback)
    {
        const auto key = apiKey.trim();
        if (key.isEmpty())
        {
            if (callback) callback (false, "Cleared Gemini key (Built-in Offline Stage AI active).");
            return;
        }
        std::thread ([key, callback]
        {
            auto* part = new juce::DynamicObject();
            part->setProperty ("text", "Reply with OK");
            juce::Array<juce::var> parts; parts.add (part);
            auto* content = new juce::DynamicObject();
            content->setProperty ("parts", parts);
            juce::Array<juce::var> contents; contents.add (content);
            auto* root = new juce::DynamicObject();
            root->setProperty ("contents", contents);

            const juce::URL url ("https://generativelanguage.googleapis.com/v1beta/models/gemini-3.5-flash-lite:generateContent");
            int statusCode = 0;
            juce::String resp;
            const auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                  .withExtraHeaders ("Content-Type: application/json\r\nx-goog-api-key: " + key + "\r\n")
                                  .withConnectionTimeoutMs (8000)
                                  .withStatusCode (&statusCode);
            if (auto stream = url.withPOSTData (juce::JSON::toString (juce::var (root))).createInputStream (opts))
                resp = stream->readEntireStreamAsString();

            bool ok = (statusCode >= 200 && statusCode < 300 && resp.contains ("candidates"));
            juce::String msg = ok
                ? "Gemini 3.5 Flash-Lite connected & verified! Shared with Prosody Studio."
                : ("Gemini key saved, but test failed (HTTP " + juce::String (statusCode) + "). Check the key in Google AI Studio.");
            juce::MessageManager::callAsync ([callback, ok, msg] { if (callback) callback (ok, msg); });
        }).detach();
    }

    /** Optional live Gemini 3.5 Flash-Lite upgrade for open-ended song references & creative Stage patches! */
    inline void queryGeminiStagePatchAsync (const juce::String& prompt,
                                            const juce::String& installedPluginHint,
                                            const LiveSceneSnapshot& baseA,
                                            const LiveSceneSnapshot& baseB,
                                            std::function<void (bool ok, StageAiAction action)> callback)
    {
        const auto apiKey = loadSharedGeminiApiKey();
        if (apiKey.isEmpty())
        {
            if (callback) callback (false, {});
            return;
        }

        std::thread ([prompt, installedPluginHint, baseA, baseB, apiKey, callback]
        {
            const juce::String sysPrompt =
                "You are Prosody Stage AI, a live worship & band keyboard rig designer (like Apple MainStage + Nord Stage 4). "
                "The user has these installed plugins: " + installedPluginHint + ". "
                "Respond ONLY with a compact JSON object (no markdown) with keys: "
                "{\"patchName\":\"...\",\"reply\":\"1-2 friendly sentences\",\"droneKey\":0..11 or -1,"
                "\"sceneMode\":0|1|2,\"modOn\":bool,\"modType\":0..3,\"driveAmt\":0..1,"
                "\"delayOn\":bool,\"delayMix\":0..0.6,\"delayLoPass\":0.2..1.0,"
                "\"reverbOn\":bool,\"reverbType\":0..4,\"reverbDecay\":0.2..0.95,\"reverbHighCut\":0.2..1.0,\"reverbMix\":0.1..0.7,"
                "\"layer0Plugin\":\"query or empty\",\"layer1Plugin\":\"query or empty\",\"layer2Plugin\":\"query or empty\",\"layer3Plugin\":\"query or empty\"}.";

            auto* part = new juce::DynamicObject();
            part->setProperty ("text", sysPrompt + "\nUser request: " + prompt);
            juce::Array<juce::var> parts; parts.add (part);
            auto* content = new juce::DynamicObject();
            content->setProperty ("parts", parts);
            juce::Array<juce::var> contents; contents.add (content);
            auto* genCfg = new juce::DynamicObject();
            genCfg->setProperty ("responseMimeType", "application/json");
            auto* root = new juce::DynamicObject();
            root->setProperty ("contents", contents);
            root->setProperty ("generationConfig", genCfg);

            const juce::URL url ("https://generativelanguage.googleapis.com/v1beta/models/gemini-3.5-flash-lite:generateContent");
            juce::String resp;
            const auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                  .withExtraHeaders ("Content-Type: application/json\r\nx-goog-api-key: " + apiKey + "\r\n")
                                  .withConnectionTimeoutMs (12000);
            if (auto stream = url.withPOSTData (juce::JSON::toString (juce::var (root))).createInputStream (opts))
                resp = stream->readEntireStreamAsString();

            StageAiAction act = buildPatchRecipe (prompt, baseA, baseB);
            bool ok = false;
            juce::String modelText;
            const auto parsed = juce::JSON::parse (resp);
            if (auto* r = parsed.getDynamicObject())
                if (auto* cands = r->getProperty ("candidates").getArray(); cands && ! cands->isEmpty())
                    if (auto* c0 = cands->getFirst().getDynamicObject())
                        if (auto* ct = c0->getProperty ("content").getDynamicObject())
                            if (auto* ps = ct->getProperty ("parts").getArray(); ps && ! ps->isEmpty())
                                if (auto* p0 = ps->getFirst().getDynamicObject())
                                    modelText = p0->getProperty ("text").toString();

            const int b0 = modelText.indexOfChar ('{');
            const int b1 = modelText.lastIndexOfChar ('}');
            if (b0 >= 0 && b1 > b0)
            {
                const auto jv = juce::JSON::parse (modelText.substring (b0, b1 + 1));
                if (auto* o = jv.getDynamicObject())
                {
                    ok = true;
                    if (o->hasProperty ("patchName") && o->getProperty ("patchName").toString().isNotEmpty())
                        act.patchName = o->getProperty ("patchName").toString();
                    if (o->hasProperty ("reply") && o->getProperty ("reply").toString().isNotEmpty())
                        act.replyText = "[Gemini] " + o->getProperty ("reply").toString();
                    if (o->hasProperty ("droneKey")) act.droneKey = static_cast<int> (o->getProperty ("droneKey"));
                    if (o->hasProperty ("sceneMode")) act.sceneMode = juce::jlimit (0, 2, static_cast<int> (o->getProperty ("sceneMode")));
                    if (o->hasProperty ("modOn")) act.sceneA.fx.modOn = static_cast<bool> (o->getProperty ("modOn"));
                    if (o->hasProperty ("modType")) act.sceneA.fx.modType = juce::jlimit (0, 3, static_cast<int> (o->getProperty ("modType")));
                    if (o->hasProperty ("driveAmt")) { act.sceneA.fx.driveOn = true; act.sceneA.fx.driveAmt = juce::jlimit (0.0f, 1.0f, static_cast<float> (o->getProperty ("driveAmt"))); }
                    if (o->hasProperty ("delayOn")) act.sceneA.fx.delayOn = static_cast<bool> (o->getProperty ("delayOn"));
                    if (o->hasProperty ("delayMix")) act.sceneA.fx.delayMix = juce::jlimit (0.0f, 0.7f, static_cast<float> (o->getProperty ("delayMix")));
                    if (o->hasProperty ("delayLoPass")) act.sceneA.fx.delayLoPass = juce::jlimit (0.1f, 1.0f, static_cast<float> (o->getProperty ("delayLoPass")));
                    if (o->hasProperty ("reverbOn")) act.sceneA.fx.reverbOn = static_cast<bool> (o->getProperty ("reverbOn"));
                    if (o->hasProperty ("reverbType")) act.sceneA.fx.reverbType = juce::jlimit (0, 4, static_cast<int> (o->getProperty ("reverbType")));
                    if (o->hasProperty ("reverbDecay")) act.sceneA.fx.reverbDecay = juce::jlimit (0.1f, 0.96f, static_cast<float> (o->getProperty ("reverbDecay")));
                    if (o->hasProperty ("reverbHighCut")) act.sceneA.fx.reverbHighCut = juce::jlimit (0.1f, 1.0f, static_cast<float> (o->getProperty ("reverbHighCut")));
                    if (o->hasProperty ("reverbMix")) act.sceneA.fx.reverbMix = juce::jlimit (0.05f, 0.8f, static_cast<float> (o->getProperty ("reverbMix")));
                    for (int li = 0; li < 4; ++li)
                    {
                        const auto q = o->getProperty ("layer" + juce::String (li) + "Plugin").toString().trim();
                        if (q.isNotEmpty()) act.layerPluginQueries[static_cast<size_t> (li)] = q;
                    }
                }
            }

            juce::MessageManager::callAsync ([callback, ok, act] () mutable
            {
                if (callback) callback (ok, std::move (act));
            });
        }).detach();
    }
}

/**
 * Crisp vector Studio Microphone Icon Button (replaces text "MIC" in Stage AI Copilot).
 */
class ProsodyMicIconButton : public juce::Button
{
public:
    ProsodyMicIconButton() : juce::Button ("VoiceMic") {}

    void setListening (bool shouldListen)
    {
        if (listening != shouldListen)
        {
            listening = shouldListen;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool isOver, bool isDown) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        auto bg = listening ? TabLogicTheme::kRecordRed
                            : (isDown ? TabLogicTheme::kHeaderBg.brighter (0.12f)
                                      : (isOver ? TabLogicTheme::kPanelDark.brighter (0.10f)
                                                : TabLogicTheme::kPanelDark));
        g.setColour (bg);
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (listening ? juce::Colours::white.withAlpha (0.75f)
                               : (isOver ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge));
        g.drawRoundedRectangle (b, 6.0f, 1.2f);

        const float cx = b.getCentreX();
        const float cy = b.getCentreY();
        g.setColour (listening ? juce::Colours::white : TabLogicTheme::kAmberTape);

        if (listening)
        {
            // Active pulsing dot + stop square
            g.fillRoundedRectangle (cx - 4.5f, cy - 4.5f, 9.0f, 9.0f, 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.drawEllipse (cx - 9.0f, cy - 9.0f, 18.0f, 18.0f, 1.3f);
            return;
        }

        // Studio condenser microphone capsule
        g.fillRoundedRectangle (cx - 3.2f, cy - 8.5f, 6.4f, 10.2f, 3.2f);
        // Subtle grille lines across capsule
        g.setColour (bg.withAlpha (0.55f));
        g.drawLine (cx - 2.2f, cy - 5.2f, cx + 2.2f, cy - 5.2f, 0.9f);
        g.drawLine (cx - 2.2f, cy - 2.6f, cx + 2.2f, cy - 2.6f, 0.9f);

        // U-cradle arc around capsule
        g.setColour (TabLogicTheme::kAmberTape);
        juce::Path cradle;
        cradle.addArc (cx - 5.6f, cy - 5.0f, 11.2f, 10.6f,
                       juce::MathConstants<float>::halfPi,
                       juce::MathConstants<float>::pi * 1.5f, true);
        g.strokePath (cradle, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Stem + stand foot
        g.drawLine (cx, cy + 5.6f, cx, cy + 8.6f, 1.5f);
        g.drawLine (cx - 3.8f, cy + 8.6f, cx + 3.8f, cy + 8.6f, 1.5f);
    }

private:
    bool listening = false;
};

/**
 * Compact Voice + Text Copilot Bar for Prosody Stage (toggled via 'AI' button or Cmd+/).
 */
class StageAiCopilotPanel : public juce::Component
{
public:
    StageAiCopilotPanel()
    {
        titleLabel.setText ("PROSODY STAGE AI COPILOT", juce::dontSendNotification);
        titleLabel.setFont (TabLogicTheme::uiFont (10.5f, true));
        titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        addAndMakeVisible (titleLabel);

        statusLabel.setText ("Speak or type any live request - builds patches, sets, Studio keys & FX tweaks (1-click Undo).", juce::dontSendNotification);
        statusLabel.setFont (TabLogicTheme::uiFont (9.8f, false));
        statusLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
        addAndMakeVisible (statusLabel);

        micBtn.setTooltip ("Tap to speak a voice command (macOS Speech Recognition)");
        micBtn.onClick = [this] { toggleVoiceMic(); };
        addAndMakeVisible (micBtn);

        promptEditor.setTextToShowWhenEmpty ("Ask Stage AI: \"Make 80s synth strings\", \"Build church set\", \"Build patch from Studio song\"...",
                                             TabLogicTheme::kMutedCream.withAlpha (0.55f));
        promptEditor.setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg.darker (0.28f));
        promptEditor.setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
        promptEditor.setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kWalnutEdge);
        promptEditor.setColour (juce::TextEditor::focusedOutlineColourId, TabLogicTheme::kAmberTape);
        promptEditor.onReturnKey = [this] { submitCurrentPrompt(); };
        addAndMakeVisible (promptEditor);

        runBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
        runBtn.onClick = [this] { submitCurrentPrompt(); };
        addAndMakeVisible (runBtn);

        undoBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        undoBtn.setTooltip ("Undo the last Stage AI change");
        undoBtn.onClick = [this] { if (onUndoRequested) onUndoRequested(); };
        addAndMakeVisible (undoBtn);

        refreshGeminiButtonStyle();
        geminiKeyBtn.setTooltip ("Configure & test Gemini 3.5 Flash-Lite API key (shared automatically with Prosody Studio)");
        geminiKeyBtn.onClick = [this]
        {
            auto* aw = new juce::AlertWindow ("Gemini 3.5 Flash-Lite API Setup",
                                              "Paste your Google AI Studio Gemini API key below (shared across Prosody Stage & Studio).\n"
                                              "Don't have one yet? Click 'Get Free Key' to create one in 10 seconds.",
                                              juce::MessageBoxIconType::NoIcon);
            aw->addTextEditor ("key", StageAiEngine::loadSharedGeminiApiKey(), "Gemini API Key:");
            aw->addButton ("Save & Test", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Get Free Key...", 2);
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<StageAiCopilotPanel> safe (this);
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw] (int r)
            {
                if (r == 2)
                {
                    juce::URL ("https://aistudio.google.com/apikey").launchInDefaultBrowser();
                }
                else if (r == 1 && safe != nullptr)
                {
                    const auto key = aw->getTextEditorContents ("key").trim();
                    StageAiEngine::saveSharedGeminiApiKey (key);
                    safe->refreshGeminiButtonStyle();
                    if (key.isEmpty())
                    {
                        safe->setReplyText ("Cleared Gemini key (Built-in Offline Stage AI active).");
                    }
                    else
                    {
                        safe->setReplyText ("Testing Gemini 3.5 Flash-Lite connection...");
                        StageAiEngine::verifyGeminiKeyAsync (key, [safe] (bool /*ok*/, juce::String msg)
                        {
                            if (safe != nullptr)
                            {
                                safe->refreshGeminiButtonStyle();
                                safe->setReplyText (msg);
                            }
                        });
                    }
                }
                delete aw;
            }), true);
        };
        addAndMakeVisible (geminiKeyBtn);

        closeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        closeBtn.onClick = [this]
        {
            voiceInput.stopListening();
            if (onCloseRequested) onCloseRequested();
        };
        addAndMakeVisible (closeBtn);

        static const char* kChips[5] = {
            "80s Synth Strings",
            "Worship Piano + Pad",
            "Build Church Set",
            "Keys from Studio File",
            "Save Patch to Vault"
        };
        static const char* kChipPrompts[5] = {
            "Make an 80s synth strings patch",
            "Build a Gratitude worship piano and shimmer pad patch",
            "Build a 4-song church set",
            "Build patch from keys sounds in Studio song file",
            "Save this patch to church vault"
        };
        for (int i = 0; i < 5; ++i)
        {
            chips[static_cast<size_t> (i)].setButtonText (kChips[i]);
            chips[static_cast<size_t> (i)].setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark.brighter (0.05f));
            const juce::String p (kChipPrompts[i]);
            chips[static_cast<size_t> (i)].onClick = [this, p]
            {
                promptEditor.setText (p, false);
                submitCurrentPrompt();
            };
            addAndMakeVisible (chips[static_cast<size_t> (i)]);
        }

        voiceInput.onPartialTranscript = [this] (const juce::String& txt)
        {
            promptEditor.setText (txt, false);
            statusLabel.setText ("Listening: \"" + txt + "\"", juce::dontSendNotification);
        };
        voiceInput.onFinalTranscript = [this] (const juce::String& txt)
        {
            promptEditor.setText (txt, false);
            submitCurrentPrompt();
        };
        voiceInput.onStateChanged = [this] (bool listening, const juce::String& msg)
        {
            micBtn.setListening (listening);
            if (msg.isNotEmpty())
                statusLabel.setText (msg, juce::dontSendNotification);
            repaint();
        };
    }

    ~StageAiCopilotPanel() override { voiceInput.stopListening(); }

    void focusPrompt() { promptEditor.grabKeyboardFocus(); }
    void setReplyText (const juce::String& reply) { statusLabel.setText (reply, juce::dontSendNotification); repaint(); }

    std::function<void (const juce::String&)> onPromptSubmitted;
    std::function<void ()> onUndoRequested;
    std::function<void ()> onCloseRequested;

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (TabLogicTheme::kHeaderBg.darker (0.20f).withAlpha (0.97f));
        g.fillRoundedRectangle (b, 10.0f);
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.82f));
        g.drawRoundedRectangle (b.reduced (0.8f), 10.0f, 1.4f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (12, 8);
        auto top = b.removeFromTop (20);
        closeBtn.setBounds (top.removeFromRight (24));
        top.removeFromRight (6);
        geminiKeyBtn.setBounds (top.removeFromRight (88));
        top.removeFromRight (6);
        undoBtn.setBounds  (top.removeFromRight (66));
        top.removeFromRight (8);
        titleLabel.setBounds (top);

        b.removeFromTop (5);
        auto row = b.removeFromTop (28);
        micBtn.setBounds (row.removeFromLeft (36));
        row.removeFromLeft (6);
        runBtn.setBounds (row.removeFromRight (64));
        row.removeFromRight (6);
        promptEditor.setBounds (row);

        b.removeFromTop (6);
        auto chipRow = b.removeFromTop (22);
        const int cw = (chipRow.getWidth() - 4 * 5) / 5;
        for (int i = 0; i < 5; ++i)
        {
            chips[static_cast<size_t> (i)].setBounds (chipRow.removeFromLeft (cw));
            chipRow.removeFromLeft (5);
        }

        b.removeFromTop (5);
        statusLabel.setBounds (b);
    }

private:
    void toggleVoiceMic()
    {
        if (voiceInput.isListening()) voiceInput.stopListening();
        else                          voiceInput.startListening();
    }

    void submitCurrentPrompt()
    {
        const auto txt = promptEditor.getText().trim();
        if (txt.isEmpty()) return;
        if (voiceInput.isListening()) voiceInput.stopListening();
        if (onPromptSubmitted) onPromptSubmitted (txt);
    }

    void refreshGeminiButtonStyle()
    {
        const bool hasKey = StageAiEngine::loadSharedGeminiApiKey().isNotEmpty();
        geminiKeyBtn.setButtonText (hasKey ? "Gemini ON" : "Gemini API");
        geminiKeyBtn.setColour (juce::TextButton::buttonColourId,
                                hasKey ? TabLogicTheme::kForestAccent.darker (0.15f) : TabLogicTheme::kPanelDark);
    }

    ProsodyVoiceInput voiceInput;
    juce::Label titleLabel, statusLabel;
    ProsodyMicIconButton micBtn;
    juce::TextButton runBtn { "Run" }, undoBtn { "Undo AI" }, geminiKeyBtn { "Gemini API" }, closeBtn { "X" };
    juce::TextEditor promptEditor;
    std::array<juce::TextButton, 5> chips;
};

/**
 * Reusable Songs & Patches Library Vault Drawer for Prosody Stage:
 *  - Browse, filter (All / Church / Band / 80s), save, delete & load permanent
 *    .prosodysong and .prosodypatch files into ANY Setlist!
 */
class StageVaultPanel : public juce::Component
{
public:
    StageVaultPanel()
    {
        songsTabBtn.onClick   = [this] { showSongsTab = true;  refreshList(); };
        patchesTabBtn.onClick = [this] { showSongsTab = false; refreshList(); };
        addAndMakeVisible (songsTabBtn);
        addAndMakeVisible (patchesTabBtn);

        catBox.addItem ("All Categories", 1);
        catBox.addItem ("Church",         2);
        catBox.addItem ("Band",           3);
        catBox.addItem ("80s / Funk",     4);
        catBox.addItem ("Piano + Pads",   5);
        catBox.addItem ("Custom",         6);
        catBox.setSelectedId (1, juce::dontSendNotification);
        catBox.onChange = [this] { refreshList(); };
        addAndMakeVisible (catBox);

        saveSongBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
        saveSongBtn.onClick = [this] { if (onSaveCurrentSong) onSaveCurrentSong (getActiveSaveCategory()); };
        addAndMakeVisible (saveSongBtn);

        savePatchBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        savePatchBtn.onClick = [this] { if (onSaveCurrentPatch) onSaveCurrentPatch (getActiveSaveCategory()); };
        addAndMakeVisible (savePatchBtn);

        closeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        closeBtn.onClick = [this] { if (onCloseRequested) onCloseRequested(); };
        addAndMakeVisible (closeBtn);

        refreshList();
    }

    void refreshList()
    {
        songsTabBtn.setColour (juce::TextButton::buttonColourId, showSongsTab ? TabLogicTheme::kAmberTape.darker (0.20f) : TabLogicTheme::kPanelDark);
        patchesTabBtn.setColour (juce::TextButton::buttonColourId, ! showSongsTab ? juce::Colour (0xff275d73) : TabLogicTheme::kPanelDark);

        const juce::String cat = (catBox.getSelectedId() <= 1) ? "" : catBox.getText();
        savedSongs   = StageLibraryVault::listSongs (cat);
        savedPatches = StageLibraryVault::listPatches (cat);
        repaint();
    }

    std::function<void (const StageLibraryVault::SavedSongRecord&)> onLoadSongIntoSet;
    std::function<void (const StageLibraryVault::SavedPatchRecord&, bool appendNew)> onLoadPatch;
    std::function<void (const juce::String& category)> onSaveCurrentSong;
    std::function<void (const juce::String& category)> onSaveCurrentPatch;
    std::function<void ()> onCloseRequested;

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (TabLogicTheme::kPanelBg.darker (0.14f).withAlpha (0.98f));
        g.fillRoundedRectangle (b, 10.0f);
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
        g.drawRoundedRectangle (b.reduced (0.8f), 10.0f, 1.4f);

        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (11.2f, true));
        g.drawText ("STAGE VAULT  -  REUSABLE SONGS & PATCHES", 14, 10, getWidth() - 60, 20, juce::Justification::centredLeft);

        hitRows.clear();
        auto listArea = getLocalBounds().reduced (14, 12).withTrimmedTop (90);
        int y = listArea.getY();

        if (showSongsTab)
        {
            if (savedSongs.empty())
            {
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.75f));
                g.setFont (TabLogicTheme::uiFont (10.5f, false));
                g.drawFittedText ("No saved songs in this category yet.\nClick '+ Save Current Song' above to store any Church or Band song so you can drop it into future setlists!",
                                  listArea.reduced (12), juce::Justification::centred, 3);
                return;
            }
            for (int i = 0; i < static_cast<int> (savedSongs.size()); ++i)
            {
                if (y + 42 > listArea.getBottom()) break;
                const auto& s = savedSongs[static_cast<size_t> (i)];
                juce::Rectangle<int> row (listArea.getX(), y, listArea.getWidth(), 38);
                g.setColour (TabLogicTheme::kPanelDark);
                g.fillRoundedRectangle (row.toFloat(), 5.0f);
                g.setColour (TabLogicTheme::kWalnutEdge);
                g.drawRoundedRectangle (row.toFloat(), 5.0f, 0.9f);

                auto delR = row.removeFromRight (32).reduced (4, 7);
                auto addR = row.removeFromRight (94).reduced (4, 6);

                g.setColour (TabLogicTheme::kForestAccent);
                g.fillRoundedRectangle (addR.toFloat(), 4.0f);
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (9.2f, true));
                g.drawText ("+ Add to Set", addR, juce::Justification::centred);

                g.setColour (TabLogicTheme::kRecordRed.darker (0.35f));
                g.fillRoundedRectangle (delR.toFloat(), 4.0f);
                g.setColour (TabLogicTheme::kCreamText);
                g.drawText ("X", delR, juce::Justification::centred);

                g.setColour (TabLogicTheme::kLcdText);
                g.setFont (TabLogicTheme::uiFont (10.4f, true));
                g.drawText (s.title, row.reduced (8, 2).withHeight (17), juce::Justification::centredLeft, true);
                g.setColour (TabLogicTheme::kMutedCream);
                g.setFont (TabLogicTheme::lcdFont (8.2f));
                g.drawText (s.category + "  |  " + juce::String (s.bpm, 0) + " BPM  |  " + s.key
                            + "  |  " + juce::String (static_cast<int> (s.patches.size())) + " patch(es)",
                            row.reduced (8, 2).withTrimmedTop (18), juce::Justification::centredLeft, true);

                hitRows.push_back ({ i, addR, {}, delR });
                y += 44;
            }
        }
        else
        {
            if (savedPatches.empty())
            {
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.75f));
                g.setFont (TabLogicTheme::uiFont (10.5f, false));
                g.drawFittedText ("No saved patches in this category yet.\nClick '+ Save Current Patch' above to save your 4-layer sounds, VST presets & FX for any song!",
                                  listArea.reduced (12), juce::Justification::centred, 3);
                return;
            }
            for (int i = 0; i < static_cast<int> (savedPatches.size()); ++i)
            {
                if (y + 42 > listArea.getBottom()) break;
                const auto& p = savedPatches[static_cast<size_t> (i)];
                juce::Rectangle<int> row (listArea.getX(), y, listArea.getWidth(), 38);
                g.setColour (TabLogicTheme::kPanelDark);
                g.fillRoundedRectangle (row.toFloat(), 5.0f);
                g.setColour (TabLogicTheme::kWalnutEdge);
                g.drawRoundedRectangle (row.toFloat(), 5.0f, 0.9f);

                auto delR = row.removeFromRight (32).reduced (4, 7);
                auto appR = row.removeFromRight (74).reduced (3, 6);
                auto lodR = row.removeFromRight (64).reduced (3, 6);

                g.setColour (juce::Colour (0xff275d73));
                g.fillRoundedRectangle (lodR.toFloat(), 4.0f);
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (9.0f, true));
                g.drawText ("Load", lodR, juce::Justification::centred);

                g.setColour (TabLogicTheme::kForestAccent);
                g.fillRoundedRectangle (appR.toFloat(), 4.0f);
                g.setColour (TabLogicTheme::kCreamText);
                g.drawText ("+ Append", appR, juce::Justification::centred);

                g.setColour (TabLogicTheme::kRecordRed.darker (0.35f));
                g.fillRoundedRectangle (delR.toFloat(), 4.0f);
                g.setColour (TabLogicTheme::kCreamText);
                g.drawText ("X", delR, juce::Justification::centred);

                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (10.4f, true));
                g.drawText (p.name, row.reduced (8, 2).withHeight (17), juce::Justification::centredLeft, true);
                g.setColour (TabLogicTheme::kMutedCream);
                g.setFont (TabLogicTheme::lcdFont (8.2f));
                g.drawText (p.category + (p.pluginsXml != nullptr ? "  |  Includes VST3/AU Presets" : ""),
                            row.reduced (8, 2).withTrimmedTop (18), juce::Justification::centredLeft, true);

                hitRows.push_back ({ i, lodR, appR, delR });
                y += 44;
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (const auto& hr : hitRows)
        {
            if (hr.primaryBtn.contains (e.getPosition()))
            {
                if (showSongsTab && hr.idx < static_cast<int> (savedSongs.size()))
                {
                    if (onLoadSongIntoSet) onLoadSongIntoSet (savedSongs[static_cast<size_t> (hr.idx)]);
                }
                else if (! showSongsTab && hr.idx < static_cast<int> (savedPatches.size()))
                {
                    if (onLoadPatch) onLoadPatch (savedPatches[static_cast<size_t> (hr.idx)], false);
                }
                return;
            }
            if (! showSongsTab && hr.secondaryBtn.contains (e.getPosition()) && hr.idx < static_cast<int> (savedPatches.size()))
            {
                if (onLoadPatch) onLoadPatch (savedPatches[static_cast<size_t> (hr.idx)], true);
                return;
            }
            if (hr.deleteBtn.contains (e.getPosition()))
            {
                if (showSongsTab && hr.idx < static_cast<int> (savedSongs.size()))
                    savedSongs[static_cast<size_t> (hr.idx)].file.deleteFile();
                else if (! showSongsTab && hr.idx < static_cast<int> (savedPatches.size()))
                    savedPatches[static_cast<size_t> (hr.idx)].file.deleteFile();
                refreshList();
                return;
            }
        }
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (14, 10);
        auto top = b.removeFromTop (24);
        closeBtn.setBounds (top.removeFromRight (26));

        b.removeFromTop (8);
        auto tabs = b.removeFromTop (24);
        songsTabBtn.setBounds   (tabs.removeFromLeft (118));
        tabs.removeFromLeft (6);
        patchesTabBtn.setBounds (tabs.removeFromLeft (118));
        tabs.removeFromLeft (10);
        catBox.setBounds (tabs);

        b.removeFromTop (8);
        auto actRow = b.removeFromTop (24);
        const int half = (actRow.getWidth() - 8) / 2;
        saveSongBtn.setBounds  (actRow.removeFromLeft (half));
        actRow.removeFromLeft (8);
        savePatchBtn.setBounds (actRow);
    }

private:
    juce::String getActiveSaveCategory() const
    {
        return (catBox.getSelectedId() <= 1) ? "Church" : catBox.getText();
    }

    struct HitRow { int idx = 0; juce::Rectangle<int> primaryBtn, secondaryBtn, deleteBtn; };
    std::vector<HitRow> hitRows;
    std::vector<StageLibraryVault::SavedSongRecord> savedSongs;
    std::vector<StageLibraryVault::SavedPatchRecord> savedPatches;
    bool showSongsTab = true;

    juce::TextButton songsTabBtn   { "SONGS VAULT" };
    juce::TextButton patchesTabBtn { "PATCHES VAULT" };
    juce::ComboBox   catBox;
    juce::TextButton saveSongBtn   { "+ Save Current Song" };
    juce::TextButton savePatchBtn  { "+ Save Current Patch" };
    juce::TextButton closeBtn      { "X" };
};
