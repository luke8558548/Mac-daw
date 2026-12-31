#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "PluginSlotMenu.h"
#include "LiveControllerRouter.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

namespace te = tracktion;

/**
 * Stage-grade Dual-Deck Crossfading Ambient Tonic Drone Engine (12 keys C..B):
 *  - Smooth musical Fade-In & Fade-Out (configurable 2s / 3s / 5s / 8s equal-power curve)
 *    when turning Drone ON/OFF, with ZERO clicks or abrupt cuts.
 *  - Seamless Dual-Deck Crossfade when switching Keys (e.g. G -> D) or switching Drone
 *    Packs while playing (old deck fades out while new deck blooms in!).
 *  - Auto-loads Luke's real MultiTracks ~/Music/Samples/PADS-Free-Samples (all Major & Minor
 *    pads, auto-transposed cleanly to all 12 keys with seamless 4-second infinite loop!)
 *    plus WorshipKeys 12-key native sets and 4 built-in studio synth drone textures!
 *  - Passes through a live 2-pole Warmth Low-Pass Filter so Macro / Remote warmth shapes
 *    both sample drones and synth drones in real time.
 */
class LiveAmbientDroneEngine : public juce::AudioIODeviceCallback
{
public:
    struct DroneOption
    {
        juce::String id;
        juce::String displayName;
        bool isSample = false;
        int synthVoiceMode = 0; // 0=Warm Analog, 1=Cathedral Shimmer, 2=Sub Organ, 3=Tape Choir
        juce::File singleFile;
        int singleFileRootPc = 2; // default D = 2 (C=0, C#=1, D=2, ..., B=11)
        std::array<juce::File, 12> perKeyFiles; // for native 12-key packs
    };

    LiveAmbientDroneEngine()
    {
        formatManager.registerBasicFormats();
        scanAvailableDrones();
        // Default to Luke's real MultiTracks PADS_1_Key_of_D if present, else Warm Analog synth
        int defaultIdx = 0;
        for (int i = 0; i < static_cast<int> (options.size()); ++i)
        {
            const auto fn = options[static_cast<size_t> (i)].singleFile.getFileName();
            if (fn.startsWithIgnoreCase ("PADS_1_"))
            {
                defaultIdx = i;
                break;
            }
        }
        selectDroneOption (defaultIdx);
    }

    void scanAvailableDrones (const juce::File& extraFolder = {})
    {
        options.clear();
        auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);

        auto addFolderSamples = [this] (const juce::File& dir, const juce::String& prefix)
        {
            if (! dir.isDirectory()) return;
            juce::Array<juce::File> files;
            dir.findChildFiles (files, juce::File::findFiles, false, "*.wav;*.mp3;*.aif;*.aiff;*.m4a;*.flac");
            files.sort();
            for (const auto& f : files)
            {
                if (f.getFileName().startsWith (".")) continue;
                DroneOption opt;
                opt.isSample = true;
                opt.singleFile = f;
                opt.singleFileRootPc = detectRootKeyFromFilename (f.getFileNameWithoutExtension());
                opt.id = f.getFullPathName();
                opt.displayName = cleanPadDisplayName (prefix, f.getFileNameWithoutExtension());
                options.push_back (std::move (opt));
            }
        };

        // 1. Luke's MultiTracks PADS-Free-Samples pack (highest priority!)
        auto padsFreeDir = home.getChildFile ("Music").getChildFile ("Samples").getChildFile ("PADS-Free-Samples");
        addFolderSamples (padsFreeDir, "MT ");

        // 2. Optional user-browsed custom drone folder
        if (extraFolder.isDirectory() && extraFolder != padsFreeDir)
            addFolderSamples (extraFolder, "Pack: ");

        // 3. Native 12-key WorshipKeys Playback drone sets if present
        auto wkDir = home.getChildFile ("Music").getChildFile ("MainStage")
                         .getChildFile ("WorshipKeys").getChildFile ("WorshipKeys.concert").getChildFile ("Playback");
        if (wkDir.isDirectory())
        {
            addNative12KeyPack (wkDir, "WorshipKeys 12-Key Warm", ".wav", false);
            addNative12KeyPack (wkDir, "WorshipKeys 12-Key Pad",  " Pad.mp3", true);
        }

        // 4. Built-in zero-disk Studio Synth Drone Engines (4 distinct textures)
        const char* synthNames[4] = {
            "Synth: Warm Analog Pad",
            "Synth: Cathedral Shimmer",
            "Synth: Sub Organ Glue",
            "Synth: Tape Choir Bed"
        };
        for (int i = 0; i < 4; ++i)
        {
            DroneOption opt;
            opt.id = "synth:" + juce::String (i);
            opt.displayName = synthNames[i];
            opt.isSample = false;
            opt.synthVoiceMode = i;
            options.push_back (std::move (opt));
        }
    }

    int getNumOptions() const noexcept { return static_cast<int> (options.size()); }
    juce::String getOptionName (int idx) const
    {
        if (idx >= 0 && idx < static_cast<int> (options.size()))
            return options[static_cast<size_t> (idx)].displayName;
        return "Warm Analog";
    }
    int getSelectedOptionIndex() const noexcept { return selectedOptionIdx; }

    void selectDroneOption (int idx)
    {
        if (options.empty()) return;
        idx = juce::jlimit (0, static_cast<int> (options.size()) - 1, idx);
        selectedOptionIdx = idx;
        triggerDeckTransition (targetKey.load (std::memory_order_relaxed), idx);
    }

    /** Optional Dual-Layer Drone Blender (Layer B = -1 means Off / Single Pad; 0..N-1 blends a 2nd pad smoothly!) */
    void setLayerBOptionIndex (int idx)
    {
        const int clamped = (idx < 0 || idx >= static_cast<int> (options.size())) ? -1 : idx;
        layerBOptionIdx = clamped;
        triggerLayerBTransition (targetKey.load (std::memory_order_relaxed), clamped);
    }
    int getLayerBOptionIndex() const noexcept { return layerBOptionIdx; }

    void setLayerBBlend (float blend01)       { layerBBlend.store (juce::jlimit (0.0f, 1.0f, blend01), std::memory_order_relaxed); }
    float getLayerBBlend() const noexcept     { return layerBBlend.load (std::memory_order_relaxed); }

    void setEnabled (bool on)          { enabled.store (on, std::memory_order_relaxed); }
    bool isEnabled() const noexcept    { return enabled.load (std::memory_order_relaxed); }

    void setKeyIndex (int pc0to11)
    {
        const int clamped = juce::jlimit (0, 11, pc0to11);
        const int prev = targetKey.exchange (clamped, std::memory_order_relaxed);
        if (prev != clamped)
        {
            triggerDeckTransition (clamped, selectedOptionIdx);
            if (layerBOptionIdx >= 0)
                triggerLayerBTransition (clamped, layerBOptionIdx);
        }
    }
    int  getKeyIndex() const noexcept  { return targetKey.load (std::memory_order_relaxed); }

    void setLevel (float gain0to1)     { targetLevel.store (juce::jlimit (0.0f, 1.0f, gain0to1), std::memory_order_relaxed); }
    float getLevel() const noexcept    { return targetLevel.load (std::memory_order_relaxed); }

    void setWarmth (float cutoff0to1)  { targetWarmth.store (juce::jlimit (0.0f, 1.0f, cutoff0to1), std::memory_order_relaxed); }
    float getWarmth() const noexcept   { return targetWarmth.load (std::memory_order_relaxed); }

    void setFadeSeconds (float sec)      { setFadeInSeconds (sec); setFadeOutSeconds (sec); }
    float getFadeSeconds() const noexcept { return fadeInSeconds.load (std::memory_order_relaxed); }

    void setFadeInSeconds (float sec)    { fadeInSeconds.store (juce::jlimit (0.2f, 20.0f, sec), std::memory_order_relaxed); }
    float getFadeInSeconds() const noexcept { return fadeInSeconds.load (std::memory_order_relaxed); }

    void setFadeOutSeconds (float sec)   { fadeOutSeconds.store (juce::jlimit (0.2f, 20.0f, sec), std::memory_order_relaxed); }
    float getFadeOutSeconds() const noexcept { return fadeOutSeconds.load (std::memory_order_relaxed); }

    void setCrossfadeSeconds (float sec) { xfadeSeconds.store (juce::jlimit (0.3f, 15.0f, sec), std::memory_order_relaxed); }
    float getCrossfadeSeconds() const noexcept { return xfadeSeconds.load (std::memory_order_relaxed); }

    // 0 = Smooth S-Curve (default), 1 = Linear, 2 = Slow Bloom (Exponential)
    void setFadeCurve (int curveMode)    { fadeCurveMode.store (juce::jlimit (0, 2, curveMode), std::memory_order_relaxed); }
    int  getFadeCurve() const noexcept   { return fadeCurveMode.load (std::memory_order_relaxed); }

    juce::String getDebugInfo() const
    {
        return "opt=" + getOptionName (selectedOptionIdx)
             + " isSamp=" + juce::String (activeDeck.isSample ? 1 : 0)
             + " loopLen=" + juce::String (activeDeck.sampleBuf != nullptr ? activeDeck.sampleBuf->loopLength : 0)
             + " dGain=" + juce::String (activeDeck.gain, 2)
             + " mEnv=" + juce::String (masterEnv, 2)
             + " lp2L=" + juce::String (lp2L, 4);
    }

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        sampleRate = (device != nullptr && device->getCurrentSampleRate() > 8000.0)
                         ? device->getCurrentSampleRate() : 48000.0;
        lpL = lpR = lp2L = lp2R = 0.0;
    }

    void audioDeviceStopped() override {}

    void audioDeviceIOCallbackWithContext (const float* const* /*inputChannelData*/,
                                           int /*numInputChannels*/,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        if (numOutputChannels <= 0 || outputChannelData == nullptr)
            return;

        // Pick up any pending deck transition (lock-free tryEnter so audio thread NEVER blocks!)
        if (deckLock.tryEnter())
        {
            if (hasPendingDeck)
            {
                // Move current active deck into fading-out slot so transitions crossfade seamlessly!
                if (activeDeck.gain > 0.002f && masterEnv > 0.002f)
                {
                    fadingDeck = activeDeck;
                }
                else
                {
                    fadingDeck.clear();
                }

                activeDeck = pendingDeck;
                activeDeck.gain = (fadingDeck.gain > 0.002f) ? 0.0f : 1.0f;
                hasPendingDeck = false;
            }
            if (hasPendingDeckB)
            {
                if (activeDeckB.gain > 0.002f && masterEnv > 0.002f)
                    fadingDeckB = activeDeckB;
                else
                    fadingDeckB.clear();

                activeDeckB = pendingDeckB;
                activeDeckB.gain = (fadingDeckB.gain > 0.002f) ? 0.0f : 1.0f;
                hasPendingDeckB = false;
            }
            deckLock.exit();
        }

        const bool wantOn = enabled.load (std::memory_order_relaxed);
        const float goalMaster = wantOn ? 1.0f : 0.0f;
        if (masterEnv < 1e-5f && goalMaster < 1e-5f)
            return;

        const float lvl = targetLevel.load (std::memory_order_relaxed);
        const float fadeInSec  = juce::jmax (0.2f, fadeInSeconds.load (std::memory_order_relaxed));
        const float fadeOutSec = juce::jmax (0.2f, fadeOutSeconds.load (std::memory_order_relaxed));
        const float xfadeSec   = juce::jmax (0.3f, xfadeSeconds.load (std::memory_order_relaxed));
        const float fadeInStep  = 1.0f / static_cast<float> (sampleRate * fadeInSec);
        const float fadeOutStep = 1.0f / static_cast<float> (sampleRate * fadeOutSec);
        const float xfadeStep   = 1.0f / static_cast<float> (sampleRate * xfadeSec);
        const int   curveMode   = fadeCurveMode.load (std::memory_order_relaxed);

        const float warmth = targetWarmth.load (std::memory_order_relaxed);
        // Sample pads sound best with a slightly wider top end than raw synth saws
        const double maxHz = activeDeck.isSample ? 14500.0 : 3200.0;
        const double cutoffHz = 220.0 + std::pow (static_cast<double> (warmth), 1.85) * maxHz;
        const double alpha = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * cutoffHz / sampleRate);

        float* outL = outputChannelData[0];
        float* outR = (numOutputChannels > 1 && outputChannelData[1] != nullptr) ? outputChannelData[1] : outL;

        for (int s = 0; s < numSamples; ++s)
        {
            // Separate musical Fade-In and Fade-Out ramps with selectable Fade Curve!
            if (masterEnv < goalMaster)      masterEnv = juce::jmin (goalMaster, masterEnv + fadeInStep);
            else if (masterEnv > goalMaster) masterEnv = juce::jmax (goalMaster, masterEnv - fadeOutStep);

            float smoothMaster = masterEnv;
            if (curveMode == 0)      smoothMaster = 0.5f - 0.5f * std::cos (masterEnv * juce::MathConstants<float>::pi); // Smooth S-Curve
            else if (curveMode == 2) smoothMaster = masterEnv * masterEnv * (2.0f - masterEnv); // Slow Bloom / Soft Tail
            else                     smoothMaster = masterEnv; // Linear

            // Crossfade between activeDeck (ramping to 1) and fadingDeck (ramping to 0)
            if (activeDeck.gain < 1.0f)
                activeDeck.gain = juce::jmin (1.0f, activeDeck.gain + xfadeStep);
            if (fadingDeck.gain > 0.0f)
            {
                fadingDeck.gain = juce::jmax (0.0f, fadingDeck.gain - xfadeStep);
                if (fadingDeck.gain <= 0.0001f)
                    fadingDeck.clear();
            }

            double sumL = 0.0, sumR = 0.0;
            renderDeckSample (activeDeck, sumL, sumR);
            if (fadingDeck.gain > 0.0001f)
                renderDeckSample (fadingDeck, sumL, sumR);

            // Optional Dual-Layer Drone Blender (Layer B blended smoothly with equal-power balance!)
            if (activeDeckB.active || fadingDeckB.gain > 0.0001f)
            {
                if (activeDeckB.active && activeDeckB.gain < 1.0f)
                    activeDeckB.gain = juce::jmin (1.0f, activeDeckB.gain + xfadeStep);
                else if (! activeDeckB.active && activeDeckB.gain > 0.0f)
                {
                    activeDeckB.gain = juce::jmax (0.0f, activeDeckB.gain - xfadeStep);
                    if (activeDeckB.gain <= 0.0001f) activeDeckB.clear();
                }
                if (fadingDeckB.gain > 0.0f)
                {
                    fadingDeckB.gain = juce::jmax (0.0f, fadingDeckB.gain - xfadeStep);
                    if (fadingDeckB.gain <= 0.0001f) fadingDeckB.clear();
                }

                double sumBL = 0.0, sumBR = 0.0;
                if (activeDeckB.gain > 0.0001f)
                    renderDeckSample (activeDeckB, sumBL, sumBR);
                if (fadingDeckB.gain > 0.0001f)
                    renderDeckSample (fadingDeckB, sumBL, sumBR);

                const double bMix = static_cast<double> (layerBBlend.load (std::memory_order_relaxed));
                const double wA = std::cos (bMix * juce::MathConstants<double>::halfPi * 0.65);
                const double wB = std::sin (bMix * juce::MathConstants<double>::halfPi);
                sumL = sumL * wA + sumBL * wB;
                sumR = sumR * wA + sumBR * wB;
            }

            // 2-pole gentle warmth low-pass filter
            lpL  += alpha * (sumL - lpL);
            lp2L += alpha * (lpL  - lp2L);
            lpR  += alpha * (sumR - lpR);
            lp2R += alpha * (lpR  - lp2R);

            const float finalGain = smoothMaster * lvl * 0.42f;
            if (outL != nullptr) outL[s] += static_cast<float> (lp2L) * finalGain;
            if (outR != nullptr && outR != outL) outR[s] += static_cast<float> (lp2R) * finalGain;
        }
    }

private:
    struct LoadedPadBuffer
    {
        juce::AudioBuffer<float> audio;
        double sourceSampleRate = 44100.0;
        int loopLength = 0; // seamless crossfaded loop length in samples
    };

    struct DeckState
    {
        bool active = false;
        bool isSample = false;
        int keyPc = 7;
        int synthMode = 0;
        float gain = 0.0f;
        std::shared_ptr<LoadedPadBuffer> sampleBuf;
        double readPos = 0.0;
        double readInc = 1.0;
        double lfoPhase = 0.0;
        double phases[6] = { 0.0, 0.17, 0.31, 0.53, 0.71, 0.89 };

        void clear()
        {
            active = false;
            sampleBuf.reset();
            gain = 0.0f;
            readPos = 0.0;
        }
    };

    void renderDeckSample (DeckState& d, double& outL, double& outR)
    {
        // Equal-power crossfade curve for seamless key/pack switching
        const double deckAmp = std::sin (static_cast<double> (d.gain) * juce::MathConstants<double>::halfPi);
        if (deckAmp <= 1e-5) return;

        if (d.isSample && d.sampleBuf != nullptr && d.sampleBuf->loopLength > 8)
        {
            const auto& buf = d.sampleBuf->audio;
            const int len = d.sampleBuf->loopLength;
            const int i0 = static_cast<int> (d.readPos) % len;
            const int i1 = (i0 + 1) % len;
            const double frac = d.readPos - std::floor (d.readPos);

            const float* chL = buf.getReadPointer (0);
            const float* chR = buf.getNumChannels() > 1 ? buf.getReadPointer (1) : chL;

            const double sL = static_cast<double> (chL[i0]) * (1.0 - frac) + static_cast<double> (chL[i1]) * frac;
            const double sR = static_cast<double> (chR[i0]) * (1.0 - frac) + static_cast<double> (chR[i1]) * frac;

            d.readPos += d.readInc;
            while (d.readPos >= static_cast<double> (len))
                d.readPos -= static_cast<double> (len);

            outL += sL * deckAmp * 1.15;
            outR += sR * deckAmp * 1.15;
        }
        else
        {
            // 4 Distinct Built-In Studio Synth Drone Voicings
            const double rootHz = 440.0 * std::pow (2.0, (static_cast<double> (36 + d.keyPc) - 69.0) / 12.0);
            double freqs[6] = {
                rootHz * 1.000, rootHz * 2.000 * 0.997, rootHz * 2.000 * 1.003,
                rootHz * 3.000 * 0.998, rootHz * 3.000 * 1.002, rootHz * 4.000
            };
            double gains[6] = { 0.26, 0.24, 0.24, 0.16, 0.16, 0.10 };
            double sawMix = 0.42;

            if (d.synthMode == 1) // Cathedral Shimmer (ethereal upper 5th + 2-octave shimmer)
            {
                freqs[0] = rootHz * 2.000;
                freqs[3] = rootHz * 3.000 * 0.999;
                freqs[4] = rootHz * 4.000 * 1.002;
                freqs[5] = rootHz * 6.000 * 0.998;
                gains[0] = 0.22; gains[3] = 0.22; gains[4] = 0.20; gains[5] = 0.15;
                sawMix = 0.28;
            }
            else if (d.synthMode == 2) // Sub Organ Glue (deep warm organ foundation)
            {
                freqs[0] = rootHz * 0.500;
                freqs[1] = rootHz * 1.000 * 0.9985;
                freqs[2] = rootHz * 1.000 * 1.0015;
                freqs[3] = rootHz * 1.500;
                freqs[4] = rootHz * 2.000;
                freqs[5] = rootHz * 3.000;
                gains[0] = 0.30; gains[1] = 0.26; gains[2] = 0.26; gains[3] = 0.14; gains[4] = 0.14; gains[5] = 0.08;
                sawMix = 0.14;
            }
            else if (d.synthMode == 3) // Tape Choir Bed (gentle detuned vocal-style cluster)
            {
                freqs[0] = rootHz * 1.000;
                freqs[1] = rootHz * 2.000 * 0.994;
                freqs[2] = rootHz * 2.000 * 1.006;
                freqs[3] = rootHz * 3.000 * 0.995;
                freqs[4] = rootHz * 3.000 * 1.005;
                freqs[5] = rootHz * 4.000 * 0.997;
                gains[0] = 0.20; gains[1] = 0.26; gains[2] = 0.26; gains[3] = 0.18; gains[4] = 0.18; gains[5] = 0.12;
                sawMix = 0.32;
            }

            const double pansL[6] = { 0.70, 0.85, 0.45, 0.80, 0.45, 0.65 };
            const double pansR[6] = { 0.70, 0.45, 0.85, 0.45, 0.80, 0.65 };

            d.lfoPhase += 0.13 / sampleRate;
            if (d.lfoPhase >= 1.0) d.lfoPhase -= 1.0;
            const double breathe = 0.87 + 0.13 * std::sin (d.lfoPhase * juce::MathConstants<double>::twoPi);

            double sL = 0.0, sR = 0.0;
            for (int v = 0; v < 6; ++v)
            {
                d.phases[v] += freqs[v] / sampleRate;
                if (d.phases[v] >= 1.0) d.phases[v] -= 1.0;
                const double ph = d.phases[v];
                const double sig = ((1.0 - sawMix) * std::sin (ph * juce::MathConstants<double>::twoPi) + sawMix * (2.0 * ph - 1.0)) * gains[v];
                sL += sig * pansL[v];
                sR += sig * pansR[v];
            }
            outL += sL * breathe * deckAmp * 0.68;
            outR += sR * breathe * deckAmp * 0.68;
        }
    }

    DeckState buildDeckForOption (int keyPc, int optionIdx)
    {
        DeckState next;
        if (optionIdx < 0 || optionIdx >= static_cast<int> (options.size())) return next;
        const auto& opt = options[static_cast<size_t> (optionIdx)];

        next.active = true;
        next.keyPc = keyPc;
        next.isSample = opt.isSample;
        next.synthMode = opt.synthVoiceMode;

        if (opt.isSample)
        {
            juce::File targetFile;
            int fileRootPc = opt.singleFileRootPc;
            if (opt.perKeyFiles[static_cast<size_t> (keyPc)].existsAsFile())
            {
                targetFile = opt.perKeyFiles[static_cast<size_t> (keyPc)];
                fileRootPc = keyPc; // Native 12-key file -> zero pitch shift!
            }
            else
            {
                targetFile = opt.singleFile;
            }

            if (auto loaded = loadOrGetCachedPad (targetFile))
            {
                next.sampleBuf = loaded;
                int semiDiff = (keyPc - fileRootPc) % 12;
                if (semiDiff > 5)  semiDiff -= 12;
                if (semiDiff < -6) semiDiff += 12;
                const double pitchRatio = std::pow (2.0, static_cast<double> (semiDiff) / 12.0);
                next.readInc = (loaded->sourceSampleRate / juce::jmax (8000.0, sampleRate)) * pitchRatio;
                const int skipSamples = juce::jmin (loaded->loopLength / 4, static_cast<int> (loaded->sourceSampleRate * 1.5));
                next.readPos = static_cast<double> (skipSamples);
            }
            else
            {
                next.isSample = false;
            }
        }
        return next;
    }

    void triggerDeckTransition (int keyPc, int optionIdx)
    {
        if (optionIdx < 0 || optionIdx >= static_cast<int> (options.size())) return;
        auto next = buildDeckForOption (keyPc, optionIdx);
        const juce::SpinLock::ScopedLockType sl (deckLock);
        pendingDeck = std::move (next);
        hasPendingDeck = true;
    }

    void triggerLayerBTransition (int keyPc, int optionIdx)
    {
        DeckState next;
        if (optionIdx >= 0 && optionIdx < static_cast<int> (options.size()))
            next = buildDeckForOption (keyPc, optionIdx);
        const juce::SpinLock::ScopedLockType sl (deckLock);
        pendingDeckB = std::move (next);
        hasPendingDeckB = true;
    }

    std::shared_ptr<LoadedPadBuffer> loadOrGetCachedPad (const juce::File& file)
    {
        if (! file.existsAsFile()) return nullptr;
        const auto key = file.getFullPathName();
        auto it = sampleCache.find (key);
        if (it != sampleCache.end())
            return it->second;

        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples < 4096)
            return nullptr;

        // Decode sequentially from sample 0 (CoreAudio MP3 seek with ID3 tags can drop frames if jumping cold!)
        // Read up to 60s so we easily clear any slow intro fade-in and capture a rich 40s seamless loop!
        const int maxSamples = static_cast<int> (juce::jmin<juce::int64> (reader->lengthInSamples,
                                                                          static_cast<juce::int64> (reader->sampleRate * 60.0)));
        auto pad = std::make_shared<LoadedPadBuffer>();
        pad->sourceSampleRate = reader->sampleRate;
        pad->audio.setSize (juce::jlimit (1, 2, static_cast<int> (reader->numChannels)), maxSamples);
        reader->read (&pad->audio, 0, maxSamples, 0, true, true);

        // If the decoded buffer is completely silent (corrupt or unreadable), fall back cleanly
        if (pad->audio.getMagnitude (0, maxSamples) < 0.0005f)
            return nullptr;

        // Skip any quiet intro fade-in (jump straight into the lush full-bloom heart of the pad!)
        const float fullPeak = pad->audio.getMagnitude (0, maxSamples);
        const float thresh = fullPeak * 0.22f;
        int startIdx = 0;
        const float* r0 = pad->audio.getReadPointer (0);
        const int maxLeadSkip = juce::jmin (maxSamples / 3, static_cast<int> (reader->sampleRate * 16.0));
        while (startIdx < maxLeadSkip && std::abs (r0[startIdx]) < thresh)
            ++startIdx;

        int endIdx = maxSamples - 1;
        const int minEnd = juce::jmin (maxSamples - 1, startIdx + static_cast<int> (reader->sampleRate * 10.0));
        while (endIdx > minEnd && std::abs (r0[endIdx]) < thresh * 0.25f)
            --endIdx;

        const int activeLen = endIdx - startIdx;
        const int xfadeLen  = juce::jmin (activeLen / 4, static_cast<int> (reader->sampleRate * 4.0));
        const int loopLen   = juce::jmax (1024, activeLen - xfadeLen);

        juce::AudioBuffer<float> looped (pad->audio.getNumChannels(), loopLen);
        for (int ch = 0; ch < pad->audio.getNumChannels(); ++ch)
        {
            const float* src = pad->audio.getReadPointer (ch);
            float* dst = looped.getWritePointer (ch);
            // Copy main body
            std::memcpy (dst, src + startIdx, static_cast<size_t> (loopLen) * sizeof (float));
            // Blend tail (src[startIdx + loopLen .. startIdx + loopLen + xfadeLen]) into loop head [0..xfadeLen]
            for (int i = 0; i < xfadeLen; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (xfadeLen);
                const float fadeIn  = std::sin (t * juce::MathConstants<float>::halfPi);
                const float fadeOut = std::cos (t * juce::MathConstants<float>::halfPi);
                dst[i] = dst[i] * fadeIn + src[startIdx + loopLen + i] * fadeOut;
            }
        }

        // Gentle peak normalization to -6 dBFS so all drone packs match level seamlessly!
        float peak = 0.001f;
        for (int ch = 0; ch < looped.getNumChannels(); ++ch)
            peak = juce::jmax (peak, looped.getMagnitude (ch, 0, loopLen));
        const float normGain = juce::jlimit (0.25f, 3.0f, 0.50f / peak);
        looped.applyGain (normGain);

        pad->audio = std::move (looped);
        pad->loopLength = loopLen;

        // Keep cache bounded to 10 loaded pads (~120 MB max)
        if (sampleCache.size() >= 10)
            sampleCache.clear();
        sampleCache[key] = pad;
        return pad;
    }

    void addNative12KeyPack (const juce::File& dir, const juce::String& name, const juce::String& suffix, bool useFlats)
    {
        static const char* kSharps[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };
        static const char* kFlats[12]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        DroneOption opt;
        opt.isSample = true;
        opt.id = "12key:" + name;
        opt.displayName = name;
        int found = 0;
        for (int pc = 0; pc < 12; ++pc)
        {
            auto f1 = dir.getChildFile (juce::String (useFlats ? kFlats[pc] : kSharps[pc]) + suffix);
            auto f2 = dir.getChildFile (juce::String (useFlats ? kSharps[pc] : kFlats[pc]) + suffix);
            if (f1.existsAsFile())      { opt.perKeyFiles[static_cast<size_t> (pc)] = f1; ++found; }
            else if (f2.existsAsFile()) { opt.perKeyFiles[static_cast<size_t> (pc)] = f2; ++found; }
        }
        if (found >= 6)
            options.push_back (std::move (opt));
    }

    static int detectRootKeyFromFilename (const juce::String& name)
    {
        auto lower = name.toLowerCase();
        // Match "key_of_bm", "key_of_d", "key of f#", etc.
        struct KeyMatch { const char* token; int pc; };
        static const KeyMatch kMatches[] = {
            { "key_of_c#", 1 }, { "key_of_db", 1 }, { "key_of_d#", 3 }, { "key_of_eb", 3 },
            { "key_of_f#", 6 }, { "key_of_gb", 6 }, { "key_of_g#", 8 }, { "key_of_ab", 8 },
            { "key_of_a#", 10 }, { "key_of_bb", 10 },
            { "key_of_bm", 11 }, { "key_of_am", 9 }, { "key_of_em", 4 }, { "key_of_gm", 7 }, { "key_of_dm", 2 },
            { "key_of_c", 0 }, { "key_of_d", 2 }, { "key_of_e", 4 }, { "key_of_f", 5 },
            { "key_of_g", 7 }, { "key_of_a", 9 }, { "key_of_b", 11 }
        };
        for (const auto& m : kMatches)
            if (lower.contains (m.token))
                return m.pc;
        return 2; // default D
    }

    static juce::String cleanPadDisplayName (const juce::String& prefix, const juce::String& raw)
    {
        auto s = raw.replace ("PADS_", "Pads ").replace ("PADS-", "Minor ")
                    .replace ("_Key_of_D_AMBIENT", " (Ambient)")
                    .replace ("_Key_of_D_Pads_3", " (Warm Motion)")
                    .replace ("_Key_of_D_Pads", " (Shimmer)")
                    .replace ("_Key_of_D", "")
                    .replace ("_Key_of_Bm_Minor_Pads_3", " 3 (Minor)")
                    .replace ("_Key_of_Bm", " (Minor)")
                    .replace ("_", " ").trim();
        return prefix + s;
    }

    juce::AudioFormatManager formatManager;
    std::vector<DroneOption> options;
    int selectedOptionIdx = 0;
    int layerBOptionIdx = -1; // -1 = Off (Single Pad); 0..N-1 = Dual-Layer Blended Pad B
    std::map<juce::String, std::shared_ptr<LoadedPadBuffer>> sampleCache;

    std::atomic<bool>  enabled      { false };
    std::atomic<int>   targetKey    { 7 };
    std::atomic<float> targetLevel  { 0.72f };
    std::atomic<float> targetWarmth { 0.78f };
    std::atomic<float> fadeInSeconds  { 3.0f };
    std::atomic<float> fadeOutSeconds { 5.0f };
    std::atomic<float> xfadeSeconds   { 3.0f };
    std::atomic<int>   fadeCurveMode  { 0 }; // 0=S-Curve, 1=Linear, 2=Slow Bloom
    std::atomic<float> layerBBlend    { 0.38f };

    juce::SpinLock deckLock;
    DeckState activeDeck;
    DeckState fadingDeck;
    DeckState pendingDeck;
    bool hasPendingDeck = false;

    DeckState activeDeckB;
    DeckState fadingDeckB;
    DeckState pendingDeckB;
    bool hasPendingDeckB = false;

    double sampleRate = 48000.0;
    float masterEnv = 0.0f;
    double lpL = 0.0, lpR = 0.0, lp2L = 0.0, lp2R = 0.0;
};

/**
 * Shared atomic live MIDI activity tracker so the 88-key Ableton Key Zone visualizer
 * lights up every note played on your Roland / Nektar keyboard in real time!
 */
struct LiveMidiActivityTracker
{
    static LiveMidiActivityTracker& instance()
    {
        static LiveMidiActivityTracker inst;
        return inst;
    }

    void noteOn (int noteNum) noexcept
    {
        if (noteNum < 0 || noteNum > 127) return;
        if (noteNum < 64) heldLow.fetch_or (1ULL << noteNum, std::memory_order_relaxed);
        else              heldHigh.fetch_or (1ULL << (noteNum - 64), std::memory_order_relaxed);
        lastNote.store (noteNum, std::memory_order_relaxed);
        noteSerial.fetch_add (1, std::memory_order_relaxed);
    }

    void noteOff (int noteNum) noexcept
    {
        if (noteNum < 0 || noteNum > 127) return;
        if (noteNum < 64) heldLow.fetch_and (~(1ULL << noteNum), std::memory_order_relaxed);
        else              heldHigh.fetch_and (~(1ULL << (noteNum - 64)), std::memory_order_relaxed);
    }

    void clearAll() noexcept
    {
        heldLow.store (0, std::memory_order_relaxed);
        heldHigh.store (0, std::memory_order_relaxed);
    }

    bool isNoteHeld (int noteNum) const noexcept
    {
        if (noteNum < 0 || noteNum > 127) return false;
        if (noteNum < 64) return (heldLow.load (std::memory_order_relaxed) & (1ULL << noteNum)) != 0;
        return (heldHigh.load (std::memory_order_relaxed) & (1ULL << (noteNum - 64))) != 0;
    }

    /** Real-time live chord analyzer (Major, Minor, sus2/4, add9, maj7, m7, 7, dim, aug, slash inversions!) */
    juce::String detectHeldChordName() const
    {
        static const char* kNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        const uint64_t lo = heldLow.load (std::memory_order_relaxed);
        const uint64_t hi = heldHigh.load (std::memory_order_relaxed);
        if (lo == 0 && hi == 0) return {};

        int lowestNote = -1;
        uint16_t pcMask = 0;
        int pcCount = 0;
        for (int n = 0; n < 128; ++n)
        {
            const bool held = (n < 64) ? ((lo & (1ULL << n)) != 0) : ((hi & (1ULL << (n - 64))) != 0);
            if (! held) continue;
            if (lowestNote < 0) lowestNote = n;
            const uint16_t bit = static_cast<uint16_t> (1u << (n % 12));
            if ((pcMask & bit) == 0) { pcMask |= bit; ++pcCount; }
        }
        if (lowestNote < 0) return {};
        const int bassPc = lowestNote % 12;
        if (pcCount == 1) return kNames[bassPc];
        if (pcCount == 2)
        {
            const uint32_t m32 = static_cast<uint32_t> (pcMask);
            const uint16_t rel = static_cast<uint16_t> (((m32 >> static_cast<uint32_t> (bassPc))
                                                        | (m32 << static_cast<uint32_t> (12 - bassPc))) & 0x0FFFu);
            if (rel == ((1u << 0) | (1u << 7))) return juce::String (kNames[bassPc]) + "5";
            return {};
        }

        struct ChordPattern { uint16_t mask; const char* suffix; int priority; };
        static const ChordPattern kPats[] = {
            { (1u<<0)|(1u<<4)|(1u<<7),             "",      10 }, // Major
            { (1u<<0)|(1u<<3)|(1u<<7),             "m",     10 }, // Minor
            { (1u<<0)|(1u<<2)|(1u<<4)|(1u<<7),     "add9",  12 }, // add9
            { (1u<<0)|(1u<<2)|(1u<<3)|(1u<<7),     "m(add9)",12 },
            { (1u<<0)|(1u<<5)|(1u<<7),             "sus4",   9 },
            { (1u<<0)|(1u<<2)|(1u<<7),             "sus2",   9 },
            { (1u<<0)|(1u<<4)|(1u<<7)|(1u<<11),    "maj7",  13 },
            { (1u<<0)|(1u<<3)|(1u<<7)|(1u<<10),    "m7",    13 },
            { (1u<<0)|(1u<<4)|(1u<<7)|(1u<<10),    "7",     12 },
            { (1u<<0)|(1u<<2)|(1u<<4)|(1u<<7)|(1u<<11), "maj9", 14 },
            { (1u<<0)|(1u<<2)|(1u<<3)|(1u<<7)|(1u<<10), "m9",   14 },
            { (1u<<0)|(1u<<3)|(1u<<6),             "dim",    8 },
            { (1u<<0)|(1u<<4)|(1u<<8),             "aug",    8 },
            { (1u<<0)|(1u<<4)|(1u<<7)|(1u<<9),     "6",      9 },
            { (1u<<0)|(1u<<3)|(1u<<7)|(1u<<9),     "m6",     9 }
        };

        int bestScore = -1;
        juce::String bestName;
        for (int root = 0; root < 12; ++root)
        {
            if ((pcMask & (1u << root)) == 0) continue;
            const uint32_t m32 = static_cast<uint32_t> (pcMask);
            const uint16_t rel = static_cast<uint16_t> (((m32 >> static_cast<uint32_t> (root))
                                                        | (m32 << static_cast<uint32_t> (12 - root))) & 0x0FFFu);
            for (const auto& p : kPats)
            {
                if (rel == p.mask)
                {
                    const int score = p.priority + (root == bassPc ? 6 : 0);
                    if (score > bestScore)
                    {
                        bestScore = score;
                        bestName = juce::String (kNames[root]) + p.suffix;
                        if (root != bassPc)
                            bestName += "/" + juce::String (kNames[bassPc]);
                    }
                }
            }
        }
        return bestName;
    }

    std::atomic<uint64_t> heldLow { 0 };
    std::atomic<uint64_t> heldHigh { 0 };
    std::atomic<int>      lastNote { -1 };
    std::atomic<uint32_t> noteSerial { 0 };
    std::atomic<int> lastExpressionCc { -1 };
    std::atomic<uint32_t> exprSerial { 0 };

    void pushExpressionCc (int ccVal) noexcept
    {
        lastExpressionCc.store (juce::jlimit (0, 127, ccVal), std::memory_order_relaxed);
        exprSerial.fetch_add (1, std::memory_order_relaxed);
    }
};

/**
 * Ableton Instrument Stack per-chain MIDI zone filter plugin:
 *  - Key Zone (lowNote..highNote) + smooth Key Crossfade Fade-In / Fade-Out velocity ramps!
 *  - Velocity Zone (minVel..maxVel) for velocity-switched layers!
 *  - Octave Shift (-2..+2) + Global Transpose (-12..+12)
 *  - Seamless Patch Spillover (when muted or switching Scene A/B, Note-Offs & Sustain still pass through!)
 *  - Expression Pedal Swell (CC11 / CC7) + Macro Pad Swell scaling!
 */
class LiveKeysLayerFilterPlugin : public te::Plugin
{
public:
    static const char* xmlTypeName;

    LiveKeysLayerFilterPlugin (te::PluginCreationInfo info) : te::Plugin (info)
    {
        lowNote.referTo (state, "lowNote", nullptr, 21);
        highNote.referTo (state, "highNote", nullptr, 108);
        fadeLowNotes.referTo (state, "fadeLowNotes", nullptr, 0);
        fadeHighNotes.referTo (state, "fadeHighNotes", nullptr, 0);
        minVel.referTo (state, "minVel", nullptr, 1);
        maxVel.referTo (state, "maxVel", nullptr, 127);
        octaveShift.referTo (state, "octaveShift", nullptr, 0);
        transposeSt.referTo (state, "transposeSt", nullptr, 0);
        respondToExpression.referTo (state, "respondToExpression", nullptr, false);
        expressionMode.referTo (state, "expressionMode", nullptr, 0); // 0=Off, 1=Vol(CC11), 2=Filter(CC74), 3=Layer+Drone
        layerMuted.referTo (state, "layerMuted", nullptr, false);
        macroSwellCc.referTo (state, "macroSwellCc", nullptr, 127);
        sustainInverted.referTo (state, "sustainInverted", nullptr, false);
        exprMinCc.referTo (state, "exprMinCc", nullptr, 0);
        exprMaxCc.referTo (state, "exprMaxCc", nullptr, 127);
        exprCurveMode.referTo (state, "exprCurveMode", nullptr, 0); // 0=Linear, 1=Smooth Swell (x^2), 2=Fast Punch (sqrt)
    }

    int remapExprValue (int rawCc) const noexcept
    {
        const float t = juce::jlimit (0.0f, 1.0f, static_cast<float> (rawCc) / 127.0f);
        const int mode = exprCurveMode.get();
        const float curved = (mode == 1) ? (t * t)
                           : (mode == 2) ? std::sqrt (t)
                                         : t;
        const int lo = juce::jlimit (0, 127, exprMinCc.get());
        const int hi = juce::jlimit (lo, 127, exprMaxCc.get());
        return juce::jlimit (0, 127, juce::roundToInt (static_cast<float> (lo) + curved * static_cast<float> (hi - lo)));
    }

    static const char* getPluginName()                { return "Live Keys Stack Zone"; }
    juce::String getName() const override             { return getPluginName(); }
    juce::String getPluginType() override             { return xmlTypeName; }
    juce::String getSelectableDescription() override  { return getPluginName(); }
    BusLayout getBusses() const override              { return {}; }
    bool takesMidiInput() override                    { return true; }
    bool takesAudioInput() override                   { return true; }
    bool isSynth() override                           { return false; }
    bool producesAudioWhenNoAudioInput() override     { return false; }
    double getTailLength() const override             { return 0.0; }
    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override                      {}
    void restorePluginStateFromValueTree (const juce::ValueTree&) override {}

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.bufferForMidiMessages == nullptr)
            return;

        const int lo    = juce::jlimit (0, 127, lowNote.get());
        const int hi    = juce::jlimit (lo, 127, highNote.get());
        const int fLo   = juce::jlimit (0, 24, fadeLowNotes.get());
        const int fHi   = juce::jlimit (0, 24, fadeHighNotes.get());
        const int vLo   = juce::jlimit (1, 127, minVel.get());
        const int vHi   = juce::jlimit (vLo, 127, maxVel.get());
        const int shift = juce::jlimit (-24, 24, octaveShift.get() * 12) + juce::jlimit (-12, 12, transposeSt.get());
        const bool muted  = layerMuted.get();
        const int  eMode  = expressionMode.get() > 0 ? expressionMode.get() : (respondToExpression.get() ? 1 : 0);
        const bool exprOn = (eMode > 0);

        te::MidiMessageArray out;

        // Inject smooth Macro Pad Swell CC11 (or CC74 for Filter rule) when changed on expression-enabled layers
        const int swellVal = remapExprValue (juce::jlimit (0, 127, macroSwellCc.get()));
        if (exprOn && swellVal != lastSentSwellCc)
        {
            lastSentSwellCc = swellVal;
            const int destCc = (eMode == 2) ? 74 : 11;
            out.addMidiMessage (juce::MidiMessage::controllerEvent (1, destCc, swellVal), 0.0, {});
        }

        for (const auto& m : *fc.bufferForMidiMessages)
        {
            if (m.isNoteOn())
            {
                const int rawNote = m.getNoteNumber();
                LiveMidiActivityTracker::instance().noteOn (rawNote);

                if (muted) continue;
                if (rawNote < lo || rawNote > hi) continue;

                const int rawVel = static_cast<int> (m.getVelocity());
                if (rawVel < vLo || rawVel > vHi) continue;

                // Ableton Key-Zone Crossfade velocity ramp at split boundaries!
                float scale = 1.0f;
                if (fLo > 0 && rawNote < lo + fLo)
                    scale *= juce::jlimit (0.12f, 1.0f, static_cast<float> (rawNote - lo + 1) / static_cast<float> (fLo + 1));
                if (fHi > 0 && rawNote > hi - fHi)
                    scale *= juce::jlimit (0.12f, 1.0f, static_cast<float> (hi - rawNote + 1) / static_cast<float> (fHi + 1));

                const int shifted = juce::jlimit (0, 127, rawNote + shift);
                const auto finalVel = static_cast<juce::uint8> (juce::jlimit (1, 127, juce::roundToInt (static_cast<float> (rawVel) * scale)));
                activeNoteShifts[static_cast<size_t> (rawNote)] = shifted;

                auto nm = juce::MidiMessage::noteOn (m.getChannel(), shifted, finalVel);
                nm.setTimeStamp (m.getTimeStamp());
                out.addMidiMessage (nm, m.getTimeStamp(), m.mpeSourceID);
            }
            else if (m.isNoteOff())
            {
                const int rawNote = m.getNoteNumber();
                LiveMidiActivityTracker::instance().noteOff (rawNote);

                // Always release the exact shifted pitch that was triggered (seamless spillover!)
                const int prev = activeNoteShifts[static_cast<size_t> (rawNote)];
                const int relPitch = (prev >= 0) ? prev : juce::jlimit (0, 127, rawNote + shift);
                activeNoteShifts[static_cast<size_t> (rawNote)] = -1;

                auto nm = juce::MidiMessage::noteOff (m.getChannel(), relPitch, m.getVelocity());
                nm.setTimeStamp (m.getTimeStamp());
                out.addMidiMessage (nm, m.getTimeStamp(), m.mpeSourceID);
            }
            else if (m.isController())
            {
                const int ccNum = m.getControllerNumber();
                const int ccVal = m.getControllerValue();
                LiveHardwareCcBus::instance().pushIncomingCc (ccNum, ccVal);

                if (ccNum == 64)
                {
                    // Seamless Sustain Pedal Patch Hold + Polarity Invert (Roland vs Yamaha pedals!):
                    // When muted, block NEW sustain-down presses, but ALWAYS pass sustain-up (effVal < 64)
                    // so sustained notes from the previous patch decay naturally with zero stuck notes!
                    const bool inv = sustainInverted.get();
                    const int effVal = inv ? (127 - ccVal) : ccVal;
                    juce::MidiMessage sustMsg = inv ? juce::MidiMessage::controllerEvent (m.getChannel(), 64, effVal)
                                                    : static_cast<const juce::MidiMessage&> (m);
                    sustMsg.setTimeStamp (m.getTimeStamp());

                    if (effVal >= 64)
                    {
                        if (! muted)
                        {
                            sustainDown = true;
                            out.addMidiMessage (sustMsg, m.getTimeStamp(), m.mpeSourceID);
                        }
                    }
                    else
                    {
                        if (sustainDown || ! muted)
                        {
                            sustainDown = false;
                            out.addMidiMessage (sustMsg, m.getTimeStamp(), m.mpeSourceID);
                        }
                    }
                }
                else if (ccNum == 11 || ccNum == 7)
                {
                    const int mappedVal = remapExprValue (ccVal);
                    if (ccNum == 11)
                        LiveMidiActivityTracker::instance().pushExpressionCc (ccVal);
                    if (eMode == 2)
                    {
                        // Filter Cutoff expression rule -> remap pedal to CC74 (Brightness/Filter Cutoff)!
                        auto fm = juce::MidiMessage::controllerEvent (m.getChannel(), 74, mappedVal);
                        fm.setTimeStamp (m.getTimeStamp());
                        out.addMidiMessage (fm, m.getTimeStamp(), m.mpeSourceID);
                    }
                    else if (exprOn)
                    {
                        auto em = juce::MidiMessage::controllerEvent (m.getChannel(), ccNum, mappedVal);
                        em.setTimeStamp (m.getTimeStamp());
                        out.addMidiMessage (em, m.getTimeStamp(), m.mpeSourceID);
                    }
                }
                else
                {
                    out.addMidiMessage (m, m.getTimeStamp(), m.mpeSourceID);
                }
            }
            else
            {
                out.addMidiMessage (m, m.getTimeStamp(), m.mpeSourceID);
            }
        }
        fc.bufferForMidiMessages->swapWith (out);
    }

    juce::CachedValue<int>  lowNote, highNote, fadeLowNotes, fadeHighNotes;
    juce::CachedValue<int>  minVel, maxVel, octaveShift, transposeSt, macroSwellCc, expressionMode;
    juce::CachedValue<int>  exprMinCc, exprMaxCc, exprCurveMode;
    juce::CachedValue<bool> respondToExpression, layerMuted, sustainInverted;

private:
    std::array<int, 128> activeNoteShifts = [] { std::array<int, 128> a; a.fill (-1); return a; }();
    int lastSentSwellCc = 127;
    bool sustainDown = false;
};

inline const char* LiveKeysLayerFilterPlugin::xmlTypeName = "TabLogicLiveKeysLayer";

//==============================================================================
/**
 * Nord Stage 4-Inspired Real-Time Hardware Stereo FX Rack Plugin!
 * Lives on the dedicated Live Keys Submix Bus so all 4 Instrument Stack layers
 * run through tactile stage effects with zero latency & zero audio-thread allocations:
 *   1. MODULATION  (Chorus / Phaser / Tremolo / Rotary Leslie)
 *   2. AMP / DRIVE (Warm Tube / Tape Sat / Twin Amp / Sparkle + Tone Filter)
 *   3. 3-BAND EQ   (Low Shelf 120 Hz, Mid Bell 1.2 kHz, High Shelf 6 kHz)
 *   4. TEMPO DELAY (1/4, 1/8D Dotted-8th, 1/8, 1/4T stereo ping-pong)
 *   5. REVERB      (Room / Stage / Hall / Cathedral / Shimmer!)
 *   6. STAGE COMP  (Smooth optical glue compressor)
 */
struct NordFxParams
{
    // 1. Modulation
    bool  modOn    = false;
    int   modType  = 0;     // 0=Chorus, 1=Phaser, 2=Tremolo, 3=Rotary
    float modRate  = 0.35f; // 0..1
    float modDepth = 0.45f; // 0..1

    // 2. Amp / Drive + Tone
    bool  driveOn   = false;
    int   driveType = 0;     // 0=Warm Tube, 1=Tape Sat, 2=Twin Amp, 3=Sparkle
    float driveAmt  = 0.28f; // 0..1
    float toneTilt  = 0.50f; // 0=Dark Warm, 0.5=Neutral, 1=Bright

    // 3. 3-Band Stage EQ
    bool  eqOn   = true;
    float eqLow  = 0.0f; // -12..+12 dB
    float eqMid  = 0.0f; // -12..+12 dB
    float eqHigh = 0.0f; // -12..+12 dB

    // 4. Tempo-Synced Ping-Pong Delay (with H-Delay style LoPass filter!)
    bool  delayOn     = false;
    int   delayDiv    = 1;     // 0=1/4, 1=1/8D, 2=1/8, 3=1/4T
    float delayFdbk   = 0.38f; // 0..0.85
    float delayLoPass = 0.68f; // 0..1 -> 500 Hz .. 18 kHz (Waves H-Delay LoPass)
    float delayMix    = 0.24f; // 0..1

    // 5. Stage Reverb (Room / Stage / Hall / Cathedral / Shimmer + Valhalla HighCut!)
    bool  reverbOn      = true;
    int   reverbType    = 2;     // 0=Room, 1=Stage, 2=Hall, 3=Cathedral, 4=Shimmer
    float reverbDecay   = 0.62f; // 0..1
    float reverbHighCut = 0.65f; // 0..1 -> 700 Hz .. 18 kHz (Valhalla HighCut)
    float reverbMix     = 0.28f; // 0..1

    // 6. Stage Bus Compressor
    bool  compOn  = true;
    float compAmt = 0.30f; // 0..1

    // Optional external VST3/AU plugin override per module (when true, built-in DSP for that slot yields to the real plugin!)
    bool modExternal    = false;
    bool driveExternal  = false;
    bool eqExternal     = false;
    bool delayExternal  = false;
    bool reverbExternal = false;
    bool compExternal   = false;
    bool wetOnlySend    = false; // true on dedicated Stage Delay / Reverb Aux Return buses!
};

class LiveKeysNordFxPlugin : public te::Plugin
{
public:
    static const char* xmlTypeName;

    LiveKeysNordFxPlugin (te::PluginCreationInfo info) : te::Plugin (info) {}

    static const char* getPluginName()                { return "Nord Stage FX Rack"; }
    juce::String getName() const override             { return getPluginName(); }
    juce::String getPluginType() override             { return xmlTypeName; }
    juce::String getSelectableDescription() override  { return getPluginName(); }
    BusLayout getBusses() const override              { return {}; }
    bool takesMidiInput() override                    { return false; }
    bool takesAudioInput() override                   { return true; }
    bool isSynth() override                           { return false; }
    bool producesAudioWhenNoAudioInput() override     { return true; }
    double getTailLength() const override             { return 4.0; }
    void restorePluginStateFromValueTree (const juce::ValueTree&) override {}

    void setParams (const NordFxParams& p)
    {
        const juce::SpinLock::ScopedLockType sl (paramLock);
        params = p;
        eqDirty = true;
    }

    NordFxParams getParams() const
    {
        const juce::SpinLock::ScopedLockType sl (paramLock);
        return params;
    }

    void initialise (const te::PluginInitialisationInfo& info) override
    {
        sr = info.sampleRate > 8000.0 ? info.sampleRate : 48000.0;

        // Allocate stereo chorus & ping-pong delay buffers cleanly once on prepare
        const int maxChorus = static_cast<int> (sr * 0.06) + 16;
        chorusBufL.assign (static_cast<size_t> (maxChorus), 0.0f);
        chorusBufR.assign (static_cast<size_t> (maxChorus), 0.0f);
        chorusWrite = 0;

        const int maxDelay = static_cast<int> (sr * 2.2) + 16;
        delayBufL.assign (static_cast<size_t> (maxDelay), 0.0f);
        delayBufR.assign (static_cast<size_t> (maxDelay), 0.0f);
        delayWrite = 0;

        // Reverb comb & allpass lines scaled to sample rate
        const double scale = sr / 44100.0;
        static constexpr int kCombLens[4] = { 1557, 1617, 1491, 1422 };
        static constexpr int kApLens[2]   = { 556, 441 };
        for (int i = 0; i < 4; ++i)
        {
            const int lenL = juce::jmax (32, static_cast<int> (kCombLens[i] * scale));
            const int lenR = lenL + 23;
            combL[static_cast<size_t> (i)].assign (static_cast<size_t> (lenL), 0.0f);
            combR[static_cast<size_t> (i)].assign (static_cast<size_t> (lenR), 0.0f);
            combIdxL[static_cast<size_t> (i)] = 0;
            combIdxR[static_cast<size_t> (i)] = 0;
            combLpL[static_cast<size_t> (i)] = 0.0f;
            combLpR[static_cast<size_t> (i)] = 0.0f;
        }
        for (int i = 0; i < 2; ++i)
        {
            const int lenL = juce::jmax (16, static_cast<int> (kApLens[i] * scale));
            const int lenR = lenL + 17;
            apL[static_cast<size_t> (i)].assign (static_cast<size_t> (lenL), 0.0f);
            apR[static_cast<size_t> (i)].assign (static_cast<size_t> (lenR), 0.0f);
            apIdxL[static_cast<size_t> (i)] = 0;
            apIdxR[static_cast<size_t> (i)] = 0;
        }
        shimmerBuf.assign (static_cast<size_t> (juce::jmax (512, static_cast<int> (sr * 0.09))), 0.0f);
        shimmerWrite = 0;
        shimmerRead = 0.0;

        eqLowL.reset(); eqLowR.reset();
        eqMidL.reset(); eqMidR.reset();
        eqHighL.reset(); eqHighR.reset();
        eqDirty = true;
        compEnv = 0.0f;
    }

    void deinitialise() override {}

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
            return;

        NordFxParams p;
        bool updateEq = false;
        {
            const juce::SpinLock::ScopedTryLockType sl (paramLock);
            if (! sl.isLocked()) return;
            p = params;
            updateEq = eqDirty;
            eqDirty = false;
        }

        if (updateEq)
        {
            const auto cLow  = juce::IIRCoefficients::makeLowShelf  (sr, 120.0,  0.707, juce::Decibels::decibelsToGain (p.eqLow));
            const auto cMid  = juce::IIRCoefficients::makePeakFilter (sr, 1200.0, 0.90,  juce::Decibels::decibelsToGain (p.eqMid));
            const auto cHigh = juce::IIRCoefficients::makeHighShelf (sr, 6000.0, 0.707, juce::Decibels::decibelsToGain (p.eqHigh));
            eqLowL.setCoefficients (cLow);   eqLowR.setCoefficients (cLow);
            eqMidL.setCoefficients (cMid);   eqMidR.setCoefficients (cMid);
            eqHighL.setCoefficients (cHigh); eqHighR.setCoefficients (cHigh);
        }

        const int numSamps = fc.bufferNumSamples;
        const int startOff = fc.bufferStartSample;
        const int numCh    = fc.destBuffer->getNumChannels();
        if (numCh <= 0) return;

        float* chL = fc.destBuffer->getWritePointer (0, startOff);
        float* chR = (numCh > 1) ? fc.destBuffer->getWritePointer (1, startOff) : chL;

        // Tempo-synced delay time
        const double bpm = juce::jlimit (40.0, 240.0, edit.tempoSequence.getBpmAt (edit.getTransport().getPosition()));
        const double beatSec = 60.0 / bpm;
        const double divMul = (p.delayDiv == 0) ? 1.0 : (p.delayDiv == 1 ? 0.75 : (p.delayDiv == 2 ? 0.5 : 0.6667));
        const int delaySampsL = juce::jlimit (64, static_cast<int> (delayBufL.size()) - 4,
                                              static_cast<int> (beatSec * divMul * sr));
        const int delaySampsR = juce::jlimit (64, static_cast<int> (delayBufR.size()) - 4,
                                              static_cast<int> (beatSec * divMul * 0.75 * sr));

        const double modHz = 0.25 + p.modRate * (p.modType == 3 ? 6.5 : 4.5);
        const double modInc = modHz / sr;

        // Reverb feedback scaling per Nord reverb type + Valhalla-style HighCut filter
        const float revBase = (p.reverbType == 0) ? 0.62f : (p.reverbType == 1 ? 0.74f : (p.reverbType == 2 ? 0.82f : 0.89f));
        const float revFb   = juce::jlimit (0.35f, 0.94f, revBase + (p.reverbDecay - 0.5f) * 0.22f);
        const float revCutNorm = juce::jlimit (0.0f, 1.0f, p.reverbHighCut);
        const float revDamp = juce::jlimit (0.08f, 0.72f, (1.0f - revCutNorm) * 0.58f + ((p.reverbType == 4) ? 0.08f : 0.16f));
        const double revCutHz = 700.0 * std::pow (18000.0 / 700.0, static_cast<double> (revCutNorm));
        const float revCutAlpha = static_cast<float> (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * revCutHz / sr));

        // Waves H-Delay style LoPass filter alpha (500 Hz .. 18 kHz)
        const double dlyLpHz = 500.0 * std::pow (18000.0 / 500.0, static_cast<double> (juce::jlimit (0.0f, 1.0f, p.delayLoPass)));
        const float dlyLpAlpha = static_cast<float> (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * dlyLpHz / sr));

        // Tone filter alpha (dark warmth -> bright air)
        const double toneCut = 1200.0 + std::pow (static_cast<double> (juce::jlimit (0.05f, 1.0f, p.toneTilt)), 2.2) * 16500.0;
        const float toneAlpha = static_cast<float> (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * toneCut / sr));

        // Seamless Patch Spillover smoothers (zero clicks, reverb & delay tails ring out cleanly across patch switches!)
        const float smoothAlpha = static_cast<float> (1.0 - std::exp (-1.0 / (0.025 * sr)));
        const float targetDlySend = (p.delayOn && ! p.delayExternal) ? 1.0f : 0.0f;
        const float targetDlyWet  = (p.delayOn && ! p.delayExternal) ? p.delayMix : lastActiveDlyMix;
        const float targetRevSend = (p.reverbOn && ! p.reverbExternal) ? 1.0f : 0.0f;
        const float targetRevWet  = (p.reverbOn && ! p.reverbExternal) ? p.reverbMix : lastActiveRevMix;
        if (p.delayOn && ! p.delayExternal)   lastActiveDlyMix = juce::jmax (0.05f, p.delayMix);
        if (p.reverbOn && ! p.reverbExternal) lastActiveRevMix = juce::jmax (0.05f, p.reverbMix);

        for (int i = 0; i < numSamps; ++i)
        {
            smDlySend += smoothAlpha * (targetDlySend - smDlySend);
            smDlyMix  += smoothAlpha * (targetDlyWet  - smDlyMix);
            smRevSend += smoothAlpha * (targetRevSend - smRevSend);
            smRevMix  += smoothAlpha * (targetRevWet  - smRevMix);
            float l = chL[i];
            float r = (chR != chL) ? chR[i] : l;

            // 1. AMP / DRIVE + TONE
            if (p.driveOn && ! p.driveExternal)
            {
                const float g = 1.0f + p.driveAmt * (p.driveType == 2 ? 7.0f : 4.2f);
                if (p.driveType == 0) // Warm Tube
                {
                    l = std::tanh (l * g) / std::tanh (juce::jmax (1.0f, g * 0.65f));
                    r = std::tanh (r * g) / std::tanh (juce::jmax (1.0f, g * 0.65f));
                }
                else if (p.driveType == 1) // Tape Saturation
                {
                    l = std::tanh ((l + 0.08f * l * l) * g) * 0.85f;
                    r = std::tanh ((r + 0.08f * r * r) * g) * 0.85f;
                }
                else if (p.driveType == 2) // Twin Amp
                {
                    l = std::tanh (l * g * 1.15f) * 0.75f;
                    r = std::tanh (r * g * 1.15f) * 0.75f;
                }
                else // Harmonic Sparkle
                {
                    l += 0.22f * p.driveAmt * std::tanh (l * 3.5f);
                    r += 0.22f * p.driveAmt * std::tanh (r * 3.5f);
                }
            }
            if (p.toneTilt < 0.96f)
            {
                toneLpL += toneAlpha * (l - toneLpL);
                toneLpR += toneAlpha * (r - toneLpR);
                const float blend = (p.toneTilt < 0.5f) ? (1.0f - p.toneTilt * 2.0f) * 0.85f : 0.0f;
                const float airBoost = (p.toneTilt > 0.5f) ? (p.toneTilt - 0.5f) * 0.70f : 0.0f;
                l = l * (1.0f - blend) + toneLpL * blend + (l - toneLpL) * airBoost;
                r = r * (1.0f - blend) + toneLpR * blend + (r - toneLpR) * airBoost;
            }

            // 2. 3-BAND STAGE EQ
            if (p.eqOn && ! p.eqExternal)
            {
                l = eqHighL.processSingleSampleRaw (eqMidL.processSingleSampleRaw (eqLowL.processSingleSampleRaw (l)));
                r = eqHighR.processSingleSampleRaw (eqMidR.processSingleSampleRaw (eqLowR.processSingleSampleRaw (r)));
            }

            // 3. MODULATION (Chorus / Phaser / Tremolo / Rotary)
            modPhase += modInc;
            if (modPhase >= 1.0) modPhase -= 1.0;
            const float lfoL = std::sin (static_cast<float> (modPhase * juce::MathConstants<double>::twoPi));
            const float lfoR = std::cos (static_cast<float> (modPhase * juce::MathConstants<double>::twoPi));

            if (! chorusBufL.empty())
            {
                chorusBufL[static_cast<size_t> (chorusWrite)] = l;
                chorusBufR[static_cast<size_t> (chorusWrite)] = r;
                if (p.modOn && ! p.modExternal)
                {
                    if (p.modType == 2) // Stereo Tremolo
                    {
                        const float gL = 1.0f - p.modDepth * 0.55f * (0.5f + 0.5f * lfoL);
                        const float gR = 1.0f - p.modDepth * 0.55f * (0.5f + 0.5f * lfoR);
                        l *= gL;
                        r *= gR;
                    }
                    else // Chorus / Phaser / Rotary modulated stereo delay
                    {
                        const float baseMs = (p.modType == 1) ? 4.0f : (p.modType == 3 ? 7.5f : 11.0f);
                        const float depthMs = (p.modType == 1) ? 3.2f : 6.5f;
                        const float dL = (baseMs + depthMs * p.modDepth * lfoL) * 0.001f * static_cast<float> (sr);
                        const float dR = (baseMs + depthMs * p.modDepth * lfoR) * 0.001f * static_cast<float> (sr);
                        const auto readFrac = [this] (const std::vector<float>& b, float delayS) -> float
                        {
                            const int sz = static_cast<int> (b.size());
                            float rp = static_cast<float> (chorusWrite) - juce::jlimit (1.0f, static_cast<float> (sz - 3), delayS);
                            while (rp < 0.0f) rp += static_cast<float> (sz);
                            const int i0 = static_cast<int> (rp) % sz;
                            const int i1 = (i0 + 1) % sz;
                            const float f = rp - std::floor (rp);
                            return b[static_cast<size_t> (i0)] * (1.0f - f) + b[static_cast<size_t> (i1)] * f;
                        };
                        const float wetL = readFrac (chorusBufL, dL);
                        const float wetR = readFrac (chorusBufR, dR);
                        const float wetMix = 0.45f * p.modDepth;
                        if (p.modType == 3) // Rotary amplitude + stereo Doppler
                        {
                            l = (l * (1.0f - wetMix) + wetL * wetMix) * (0.82f + 0.18f * p.modDepth * lfoL);
                            r = (r * (1.0f - wetMix) + wetR * wetMix) * (0.82f + 0.18f * p.modDepth * lfoR);
                        }
                        else
                        {
                            l = l * (1.0f - wetMix * 0.5f) + wetL * wetMix;
                            r = r * (1.0f - wetMix * 0.5f) + wetR * wetMix;
                        }
                    }
                }
                chorusWrite = (chorusWrite + 1) % static_cast<int> (chorusBufL.size());
            }

            // 4. TEMPO-SYNCED PING-PONG DELAY WITH SEAMLESS PATCH SPILLOVER TAILS!
            if (! delayBufL.empty())
            {
                const int sz = static_cast<int> (delayBufL.size());
                const int rIdxL = (delayWrite - delaySampsL + sz) % sz;
                const int rIdxR = (delayWrite - delaySampsR + sz) % sz;
                const float dl = delayBufL[static_cast<size_t> (rIdxL)];
                const float dr = delayBufR[static_cast<size_t> (rIdxR)];
                // Keep feedback alive during spillover so existing echoes decay naturally instead of chopping off!
                const float fb = (! p.delayExternal) ? juce::jlimit (0.0f, 0.84f, p.delayFdbk) : 0.0f;

                delayLpL += dlyLpAlpha * (dl - delayLpL);
                delayLpR += dlyLpAlpha * (dr - delayLpR);
                delayBufL[static_cast<size_t> (delayWrite)] = (l * smDlySend) + delayLpR * fb;
                delayBufR[static_cast<size_t> (delayWrite)] = (r * smDlySend) + delayLpL * fb;
                delayWrite = (delayWrite + 1) % sz;

                if (! p.delayExternal && (smDlySend > 0.001f || std::abs (delayLpL) + std::abs (delayLpR) > 1.0e-5f))
                {
                    if (p.wetOnlySend)
                    {
                        l = delayLpL * smDlyMix * 1.35f;
                        r = delayLpR * smDlyMix * 1.35f;
                    }
                    else
                    {
                        l += delayLpL * smDlyMix;
                        r += delayLpR * smDlyMix;
                    }
                }
                else if (p.wetOnlySend && ! p.reverbOn)
                {
                    l = 0.0f;
                    r = 0.0f;
                }
            }

            // 5. NORD STAGE REVERB WITH SEAMLESS PATCH SPILLOVER TAILS!
            if (! p.reverbExternal && ! combL[0].empty()
                && (smRevSend > 0.001f || std::abs (lastRevL) + std::abs (lastRevR) > 1.0e-5f))
            {
                float inMono = (l + r) * 0.35f * smRevSend;

                // Shimmer octave-up pitch-doubler fed gently into reverb tail!
                if (p.reverbType == 4 && ! shimmerBuf.empty())
                {
                    const int ssz = static_cast<int> (shimmerBuf.size());
                    shimmerBuf[static_cast<size_t> (shimmerWrite)] = (lastRevL + lastRevR) * 0.45f;
                    shimmerWrite = (shimmerWrite + 1) % ssz;
                    shimmerRead += 2.0; // octave up!
                    if (shimmerRead >= static_cast<double> (ssz)) shimmerRead -= static_cast<double> (ssz);
                    const int si0 = static_cast<int> (shimmerRead) % ssz;
                    const int si1 = (si0 + 1) % ssz;
                    const float sf = static_cast<float> (shimmerRead - std::floor (shimmerRead));
                    const float shimSample = shimmerBuf[static_cast<size_t> (si0)] * (1.0f - sf)
                                           + shimmerBuf[static_cast<size_t> (si1)] * sf;
                    inMono += shimSample * (0.28f + 0.22f * p.reverbDecay);
                }

                float outL = 0.0f, outR = 0.0f;
                for (int c = 0; c < 4; ++c)
                {
                    auto& bL = combL[static_cast<size_t> (c)];
                    auto& bR = combR[static_cast<size_t> (c)];
                    int& iL  = combIdxL[static_cast<size_t> (c)];
                    int& iR  = combIdxR[static_cast<size_t> (c)];

                    const float yL = bL[static_cast<size_t> (iL)];
                    const float yR = bR[static_cast<size_t> (iR)];
                    combLpL[static_cast<size_t> (c)] = yL * (1.0f - revDamp) + combLpL[static_cast<size_t> (c)] * revDamp;
                    combLpR[static_cast<size_t> (c)] = yR * (1.0f - revDamp) + combLpR[static_cast<size_t> (c)] * revDamp;
                    bL[static_cast<size_t> (iL)] = inMono + combLpL[static_cast<size_t> (c)] * revFb;
                    bR[static_cast<size_t> (iR)] = inMono + combLpR[static_cast<size_t> (c)] * revFb;
                    iL = (iL + 1) % static_cast<int> (bL.size());
                    iR = (iR + 1) % static_cast<int> (bR.size());
                    outL += yL;
                    outR += yR;
                }
                for (int a = 0; a < 2; ++a)
                {
                    auto& bL = apL[static_cast<size_t> (a)];
                    auto& bR = apR[static_cast<size_t> (a)];
                    int& iL  = apIdxL[static_cast<size_t> (a)];
                    int& iR  = apIdxR[static_cast<size_t> (a)];

                    const float bufL = bL[static_cast<size_t> (iL)];
                    const float bufR = bR[static_cast<size_t> (iR)];
                    bL[static_cast<size_t> (iL)] = outL + bufL * 0.5f;
                    bR[static_cast<size_t> (iR)] = outR + bufR * 0.5f;
                    outL = bufL - outL * 0.5f;
                    outR = bufR - outR * 0.5f;
                    iL = (iL + 1) % static_cast<int> (bL.size());
                    iR = (iR + 1) % static_cast<int> (bR.size());
                }

                revCutLpL += revCutAlpha * (outL * 0.30f - revCutLpL);
                revCutLpR += revCutAlpha * (outR * 0.30f - revCutLpR);
                lastRevL = revCutLpL;
                lastRevR = revCutLpR;
                if (p.wetOnlySend)
                {
                    l = lastRevL * smRevMix * 1.45f;
                    r = lastRevR * smRevMix * 1.45f;
                }
                else
                {
                    const float dryAtt = 1.0f - (smRevSend * smRevMix * 0.35f);
                    l = l * dryAtt + lastRevL * smRevMix * 1.15f;
                    r = r * dryAtt + lastRevR * smRevMix * 1.15f;
                }
            }
            else if (p.wetOnlySend && ! p.delayOn)
            {
                l = 0.0f;
                r = 0.0f;
            }

            // 6. STAGE BUS COMPRESSOR (smooth optical glue + auto-makeup)
            if (p.compOn && ! p.compExternal && p.compAmt > 0.01f)
            {
                const float peak = juce::jmax (std::abs (l), std::abs (r));
                const float coef = (peak > compEnv) ? 0.012f : 0.0005f;
                compEnv += coef * (peak - compEnv);
                const float thresh = 0.55f - p.compAmt * 0.42f;
                float gr = 1.0f;
                if (compEnv > thresh && compEnv > 1e-5f)
                {
                    const float over = compEnv / juce::jmax (0.05f, thresh);
                    const float ratio = 1.0f + p.compAmt * 3.5f;
                    gr = std::pow (over, (1.0f / ratio) - 1.0f);
                }
                const float makeup = 1.0f + p.compAmt * 0.38f;
                l *= gr * makeup;
                r *= gr * makeup;
            }

            // Soft safety ceiling so stage stack never clips harshly
            chL[i] = std::tanh (l * 0.96f) * 1.02f;
            if (chR != chL)
                chR[i] = std::tanh (r * 0.96f) * 1.02f;
        }
    }

private:
    double sr = 48000.0;
    mutable juce::SpinLock paramLock;
    NordFxParams params;
    bool eqDirty = true;

    juce::IIRFilter eqLowL, eqLowR, eqMidL, eqMidR, eqHighL, eqHighR;
    float toneLpL = 0.0f, toneLpR = 0.0f;
    double modPhase = 0.0;

    std::vector<float> chorusBufL, chorusBufR;
    int chorusWrite = 0;

    std::vector<float> delayBufL, delayBufR;
    int delayWrite = 0;
    float delayLpL = 0.0f, delayLpR = 0.0f;

    std::array<std::vector<float>, 4> combL, combR;
    std::array<int, 4> combIdxL {}, combIdxR {};
    std::array<float, 4> combLpL {}, combLpR {};
    std::array<std::vector<float>, 2> apL, apR;
    std::array<int, 2> apIdxL {}, apIdxR {};
    std::vector<float> shimmerBuf;
    int shimmerWrite = 0;
    double shimmerRead = 0.0;
    float lastRevL = 0.0f, lastRevR = 0.0f;
    float revCutLpL = 0.0f, revCutLpR = 0.0f;
    float smDlySend = 0.0f, smDlyMix = 0.0f, lastActiveDlyMix = 0.20f;
    float smRevSend = 0.0f, smRevMix = 0.0f, lastActiveRevMix = 0.30f;
    float compEnv = 0.0f;
};

inline const char* LiveKeysNordFxPlugin::xmlTypeName = "TabLogicLiveNordFx";

//==============================================================================
/**
 * Nord Stage Layer Scene A / Scene B snapshot + 8 Ableton Macros state!
 */
inline constexpr int kMaxStageKeysLayers = 8;

struct LiveLayerSceneState
{
    bool  enabled = false;
    float volumeDb = 0.0f;
    int   lowNote = 21;
    int   highNote = 108;
    int   fadeLow = 0;
    int   fadeHigh = 0;
    int   minVel = 1;
    int   maxVel = 127;
    int   octaveShift = 0;
    bool  exprSwell = false;
    int   exprMode = 0; // 0=Off, 1=Vol, 2=Filter(CC74), 3=Layer+Drone
    bool  fxBusOn = true;     // Route through Stage Tone/Mod/Drive/EQ/Comp bus (vs Dry)
    bool  fxDelayOn = true;   // Send layer to Stage Delay Bus (Nord Delay / H-Delay)
    bool  fxReverbOn = true;  // Send layer to Stage Reverb Bus (Nord Reverb / Valhalla)
};

struct LiveSceneSnapshot
{
    int activeLayerCount = 4;
    std::array<LiveLayerSceneState, kMaxStageKeysLayers> layers;
    NordFxParams fx;
    std::array<float, 8> macros { 0.55f, 0.78f, 0.45f, 0.25f, 0.40f, 0.24f, 0.30f, 0.65f };
};
