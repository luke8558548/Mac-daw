#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "PluginSlotMenu.h"
#include "LiveControllerRouter.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace te = tracktion;

/**
 * Real-time built-in Warm Ambient Tonic Drone Pad synthesizer (12 keys C..B).
 * 6 detuned warm voices (sub, root L/R, 5th L/R, octave shimmer) through a 2-pole
 * warmth low-pass filter with smooth 450 ms stage crossfading.
 */
class LiveAmbientDroneEngine : public juce::AudioIODeviceCallback
{
public:
    void setEnabled (bool on)          { enabled.store (on, std::memory_order_relaxed); }
    bool isEnabled() const noexcept    { return enabled.load (std::memory_order_relaxed); }
    void setKeyIndex (int pc0to11)     { targetKey.store (juce::jlimit (0, 11, pc0to11), std::memory_order_relaxed); }
    int  getKeyIndex() const noexcept  { return targetKey.load (std::memory_order_relaxed); }
    void setLevel (float gain0to1)     { targetLevel.store (juce::jlimit (0.0f, 1.0f, gain0to1), std::memory_order_relaxed); }
    float getLevel() const noexcept    { return targetLevel.load (std::memory_order_relaxed); }
    void setWarmth (float cutoff0to1)  { targetWarmth.store (juce::jlimit (0.0f, 1.0f, cutoff0to1), std::memory_order_relaxed); }
    float getWarmth() const noexcept   { return targetWarmth.load (std::memory_order_relaxed); }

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

        const bool wantOn = enabled.load (std::memory_order_relaxed);
        const float goalAmp = wantOn ? (targetLevel.load (std::memory_order_relaxed) * 0.22f) : 0.0f;
        if (currentAmp < 1e-5f && goalAmp < 1e-5f)
            return;

        const int pc = targetKey.load (std::memory_order_relaxed);
        const double rootHz = 440.0 * std::pow (2.0, (static_cast<double> (36 + pc) - 69.0) / 12.0);
        const double freqs[6] = {
            rootHz * 1.000,
            rootHz * 2.000 * 0.997,
            rootHz * 2.000 * 1.003,
            rootHz * 3.000 * 0.998,
            rootHz * 3.000 * 1.002,
            rootHz * 4.000
        };
        const double pansL[6] = { 0.70, 0.85, 0.45, 0.80, 0.45, 0.65 };
        const double pansR[6] = { 0.70, 0.45, 0.85, 0.45, 0.80, 0.65 };
        const double gains[6] = { 0.26, 0.24, 0.24, 0.16, 0.16, 0.10 };

        const float warmth = targetWarmth.load (std::memory_order_relaxed);
        const double cutoffHz = 180.0 + std::pow (static_cast<double> (warmth), 2.0) * 2600.0;
        const double alpha = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * cutoffHz / sampleRate);
        const double ampStep = 1.0 / (sampleRate * 0.45);

        float* outL = outputChannelData[0];
        float* outR = (numOutputChannels > 1 && outputChannelData[1] != nullptr) ? outputChannelData[1] : outL;

        for (int s = 0; s < numSamples; ++s)
        {
            if (currentAmp < goalAmp) currentAmp = juce::jmin (goalAmp, currentAmp + static_cast<float> (ampStep));
            else if (currentAmp > goalAmp) currentAmp = juce::jmax (goalAmp, currentAmp - static_cast<float> (ampStep));

            lfoPhase += 0.14 / sampleRate;
            if (lfoPhase >= 1.0) lfoPhase -= 1.0;
            const double breathe = 0.86 + 0.14 * std::sin (lfoPhase * juce::MathConstants<double>::twoPi);

            double sumL = 0.0, sumR = 0.0;
            for (int v = 0; v < 6; ++v)
            {
                phases[v] += freqs[v] / sampleRate;
                if (phases[v] >= 1.0) phases[v] -= 1.0;
                const double ph = phases[v];
                const double sig = (0.55 * std::sin (ph * juce::MathConstants<double>::twoPi) + 0.45 * (2.0 * ph - 1.0)) * gains[v];
                sumL += sig * pansL[v];
                sumR += sig * pansR[v];
            }

            lpL  += alpha * (sumL - lpL);
            lp2L += alpha * (lpL  - lp2L);
            lpR  += alpha * (sumR - lpR);
            lp2R += alpha * (lpR  - lp2R);

            const float env = currentAmp * static_cast<float> (breathe);
            if (outL != nullptr) outL[s] += static_cast<float> (lp2L) * env;
            if (outR != nullptr && outR != outL) outR[s] += static_cast<float> (lp2R) * env;
        }
    }

private:
    std::atomic<bool>  enabled { false };
    std::atomic<int>   targetKey { 7 };
    std::atomic<float> targetLevel { 0.65f };
    std::atomic<float> targetWarmth { 0.42f };

    double sampleRate = 48000.0;
    float currentAmp = 0.0f;
    double lfoPhase = 0.0;
    double phases[6] = { 0.0, 0.17, 0.31, 0.53, 0.71, 0.89 };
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

    std::atomic<uint64_t> heldLow { 0 };
    std::atomic<uint64_t> heldHigh { 0 };
    std::atomic<int>      lastNote { -1 };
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
        layerMuted.referTo (state, "layerMuted", nullptr, false);
        macroSwellCc.referTo (state, "macroSwellCc", nullptr, 127);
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
        const bool exprOn = respondToExpression.get();

        te::MidiMessageArray out;

        // Inject smooth Macro Pad Swell CC11 when changed on expression-enabled layers
        const int swellVal = juce::jlimit (0, 127, macroSwellCc.get());
        if (exprOn && swellVal != lastSentSwellCc)
        {
            lastSentSwellCc = swellVal;
            out.addMidiMessage (juce::MidiMessage::controllerEvent (1, 11, swellVal), 0.0, {});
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
                LiveHardwareCcBus::instance().pushIncomingCc (m.getControllerNumber(), m.getControllerValue());
                if (m.getControllerNumber() == 11 || m.getControllerNumber() == 7)
                {
                    if (exprOn)
                        out.addMidiMessage (m, m.getTimeStamp(), m.mpeSourceID);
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
    juce::CachedValue<int>  minVel, maxVel, octaveShift, transposeSt, macroSwellCc;
    juce::CachedValue<bool> respondToExpression, layerMuted;

private:
    std::array<int, 128> activeNoteShifts = [] { std::array<int, 128> a; a.fill (-1); return a; }();
    int lastSentSwellCc = 127;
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

    // 4. Tempo-Synced Ping-Pong Delay
    bool  delayOn   = false;
    int   delayDiv  = 1;     // 0=1/4, 1=1/8D, 2=1/8, 3=1/4T
    float delayFdbk = 0.38f; // 0..0.85
    float delayMix  = 0.24f; // 0..1

    // 5. Stage Reverb (Room / Stage / Hall / Cathedral / Shimmer)
    bool  reverbOn    = true;
    int   reverbType  = 2;     // 0=Room, 1=Stage, 2=Hall, 3=Cathedral, 4=Shimmer
    float reverbDecay = 0.62f; // 0..1
    float reverbMix   = 0.28f; // 0..1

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

        // Reverb feedback scaling per Nord reverb type
        const float revBase = (p.reverbType == 0) ? 0.62f : (p.reverbType == 1 ? 0.74f : (p.reverbType == 2 ? 0.82f : 0.89f));
        const float revFb   = juce::jlimit (0.35f, 0.94f, revBase + (p.reverbDecay - 0.5f) * 0.22f);
        const float revDamp = (p.reverbType == 0) ? 0.35f : (p.reverbType == 4 ? 0.14f : 0.26f);

        // Tone filter alpha (dark warmth -> bright air)
        const double toneCut = 1200.0 + std::pow (static_cast<double> (juce::jlimit (0.05f, 1.0f, p.toneTilt)), 2.2) * 16500.0;
        const float toneAlpha = static_cast<float> (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * toneCut / sr));

        for (int i = 0; i < numSamps; ++i)
        {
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

            // 4. TEMPO-SYNCED PING-PONG DELAY
            if (! delayBufL.empty())
            {
                const int sz = static_cast<int> (delayBufL.size());
                const int rIdxL = (delayWrite - delaySampsL + sz) % sz;
                const int rIdxR = (delayWrite - delaySampsR + sz) % sz;
                const float dl = delayBufL[static_cast<size_t> (rIdxL)];
                const float dr = delayBufR[static_cast<size_t> (rIdxR)];
                const float fb = (p.delayOn && ! p.delayExternal) ? juce::jlimit (0.0f, 0.84f, p.delayFdbk) : 0.0f;

                delayLpL += 0.28f * (dl - delayLpL);
                delayLpR += 0.28f * (dr - delayLpR);
                delayBufL[static_cast<size_t> (delayWrite)] = ((p.delayOn && ! p.delayExternal) ? l : 0.0f) + delayLpR * fb;
                delayBufR[static_cast<size_t> (delayWrite)] = ((p.delayOn && ! p.delayExternal) ? r : 0.0f) + delayLpL * fb;
                delayWrite = (delayWrite + 1) % sz;

                if (p.delayOn && ! p.delayExternal && p.delayMix > 0.005f)
                {
                    l += dl * p.delayMix;
                    r += dr * p.delayMix;
                }
            }

            // 5. NORD STAGE REVERB (Room / Stage / Hall / Cathedral / SHIMMER!)
            if (p.reverbOn && ! p.reverbExternal && p.reverbMix > 0.005f && ! combL[0].empty())
            {
                float inMono = (l + r) * 0.35f;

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

                lastRevL = outL * 0.30f;
                lastRevR = outR * 0.30f;
                l = l * (1.0f - p.reverbMix * 0.35f) + lastRevL * p.reverbMix * 1.15f;
                r = r * (1.0f - p.reverbMix * 0.35f) + lastRevR * p.reverbMix * 1.15f;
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
    float compEnv = 0.0f;
};

inline const char* LiveKeysNordFxPlugin::xmlTypeName = "TabLogicLiveNordFx";

//==============================================================================
/**
 * Nord Stage Layer Scene A / Scene B snapshot + 8 Ableton Macros state!
 */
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
};

struct LiveSceneSnapshot
{
    std::array<LiveLayerSceneState, 4> layers;
    NordFxParams fx;
    std::array<float, 8> macros { 0.55f, 0.78f, 0.45f, 0.25f, 0.40f, 0.24f, 0.30f, 0.65f };
};
