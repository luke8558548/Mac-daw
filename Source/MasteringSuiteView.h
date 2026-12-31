#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>

namespace te = tracktion;

/**
 * Broadcast-Grade Mastering Metering & Analysis Engine (ITU-R BS.1770-4 K-Weighted):
 *  - Momentary LUFS (400 ms), Short-Term LUFS (3.0 s), Integrated LUFS (gated > -70 LUFS)
 *  - True Peak (dBTP) with 4x cubic inter-sample interpolation & peak hold
 *  - 31-Band 1/3-Octave RTA Spectrum Analyzer (2048-point Hann FFT, 25 Hz..20 kHz)
 *  - Stereo Phase Correlation (-1..+1) + Lissajous Vectorscope trail
 */
class ProsodyMasterAnalyzerEngine
{
public:
    static constexpr int kFftOrder = 11; // 2048 samples
    static constexpr int kFftSize  = 1 << kFftOrder;
    static constexpr int kNumBands = 31;

    ProsodyMasterAnalyzerEngine() : fft (kFftOrder)
    {
        resetAll();
        prepare (48000.0);
    }

    void prepare (double newSampleRate)
    {
        sr = newSampleRate > 8000.0 ? newSampleRate : 48000.0;
        computeKWeightCoeffs (sr);
        resetAll();
    }

    void resetAll()
    {
        z1L = z2L = z1R = z2R = 0.0;
        hp1L = hp2L = hp1R = hp2R = 0.0;
        momEnergy = 0.0;
        shortEnergy = 0.0;
        integSum = 0.0;
        integCount = 0;
        truePeakLin.store (0.0f, std::memory_order_relaxed);
        truePeakHoldLin.store (0.0f, std::memory_order_relaxed);
        momentaryLufs.store (-70.0f, std::memory_order_relaxed);
        shortTermLufs.store (-70.0f, std::memory_order_relaxed);
        integratedLufs.store (-70.0f, std::memory_order_relaxed);
        correlation.store (1.0f, std::memory_order_relaxed);
        balance.store (0.0f, std::memory_order_relaxed);
        for (auto& b : bandDb) b.store (-72.0f, std::memory_order_relaxed);
        fftWritePos = 0;
        scopeWritePos = 0;
        corrLL = corrRR = corrLR = 0.0;
        prevL1 = prevL2 = prevL3 = 0.0f;
        prevR1 = prevR2 = prevR3 = 0.0f;
    }

    void processBlock (const float* chL, const float* chR, int numSamples)
    {
        if (chL == nullptr || numSamples <= 0) return;
        if (chR == nullptr) chR = chL;

        const double alphaMom   = 1.0 - std::exp (-1.0 / (0.400 * sr));
        const double alphaShort = 1.0 - std::exp (-1.0 / (3.000 * sr));
        const double alphaCorr  = 1.0 - std::exp (-1.0 / (0.250 * sr));

        float blkTruePeak = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float xL = chL[i];
            const float xR = chR[i];

            // 1. 4x Cubic Catmull-Rom Inter-Sample True Peak Estimator
            auto cubicPeak = [] (float y0, float y1, float y2, float y3) -> float
            {
                float pk = juce::jmax (std::abs (y1), std::abs (y2));
                for (int k = 1; k <= 3; ++k)
                {
                    const float t = static_cast<float> (k) * 0.25f;
                    const float t2 = t * t;
                    const float t3 = t2 * t;
                    const float v = 0.5f * ((2.0f * y1)
                                            + (-y0 + y2) * t
                                            + (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3) * t2
                                            + (-y0 + 3.0f * y1 - 3.0f * y2 + y3) * t3);
                    pk = juce::jmax (pk, std::abs (v));
                }
                return pk;
            };
            blkTruePeak = juce::jmax (blkTruePeak, cubicPeak (prevL3, prevL2, prevL1, xL));
            blkTruePeak = juce::jmax (blkTruePeak, cubicPeak (prevR3, prevR2, prevR1, xR));
            prevL3 = prevL2; prevL2 = prevL1; prevL1 = xL;
            prevR3 = prevR2; prevR2 = prevR1; prevR1 = xR;

            // 2. ITU-R BS.1770 K-Weighting (Stage 1 High Shelf + Stage 2 RLB High-Pass)
            const double s1L = shB0 * xL + z1L;
            z1L = shB1 * xL - shA1 * s1L + z2L;
            z2L = shB2 * xL - shA2 * s1L;
            const double kL = hpB0 * s1L + hp1L;
            hp1L = hpB1 * s1L - hpA1 * kL + hp2L;
            hp2L = hpB2 * s1L - hpA2 * kL;

            const double s1R = shB0 * xR + z1R;
            z1R = shB1 * xR - shA1 * s1R + z2R;
            z2R = shB2 * xR - shA2 * s1R;
            const double kR = hpB0 * s1R + hp1R;
            hp1R = hpB1 * s1R - hpA1 * kR + hp2R;
            hp2R = hpB2 * s1R - hpA2 * kR;

            const double meanSq = kL * kL + kR * kR; // BS.1770 stereo channel sum (G_L = G_R = 1.0)
            momEnergy   += alphaMom   * (meanSq - momEnergy);
            shortEnergy += alphaShort * (meanSq - shortEnergy);

            // 3. Stereo Phase Correlation & Balance
            corrLL += alphaCorr * (static_cast<double> (xL) * xL - corrLL);
            corrRR += alphaCorr * (static_cast<double> (xR) * xR - corrRR);
            corrLR += alphaCorr * (static_cast<double> (xL) * xR - corrLR);

            // 4. Lissajous Scope Ring Buffer (downsampled every 4 samples)
            if ((i & 3) == 0)
            {
                const int sp = scopeWritePos;
                scopeL[static_cast<size_t> (sp)] = xL;
                scopeR[static_cast<size_t> (sp)] = xR;
                scopeWritePos = (sp + 1) % kScopePoints;
            }

            // 5. Feed 2048-point FFT ring
            fftInput[static_cast<size_t> (fftWritePos++)] = 0.5f * (xL + xR);
            if (fftWritePos >= kFftSize)
            {
                computeSpectrumBands();
                fftWritePos = 0;
            }
        }

        const float momDb = static_cast<float> (-0.691 + 10.0 * std::log10 (juce::jmax (1e-10, momEnergy)));
        const float shDb  = static_cast<float> (-0.691 + 10.0 * std::log10 (juce::jmax (1e-10, shortEnergy)));
        momentaryLufs.store (juce::jlimit (-70.0f, 6.0f, momDb), std::memory_order_relaxed);
        shortTermLufs.store (juce::jlimit (-70.0f, 6.0f, shDb),  std::memory_order_relaxed);

        // Absolute gate (-70 LUFS) for Integrated LUFS
        if (momDb > -70.0f)
        {
            integSum += momEnergy;
            ++integCount;
            const double avgE = integSum / static_cast<double> (integCount);
            const float intDb = static_cast<float> (-0.691 + 10.0 * std::log10 (juce::jmax (1e-10, avgE)));
            integratedLufs.store (juce::jlimit (-70.0f, 6.0f, intDb), std::memory_order_relaxed);
        }

        truePeakLin.store (blkTruePeak, std::memory_order_relaxed);
        const float curHold = truePeakHoldLin.load (std::memory_order_relaxed);
        if (blkTruePeak > curHold)
            truePeakHoldLin.store (blkTruePeak, std::memory_order_relaxed);

        const double denom = std::sqrt (juce::jmax (1e-12, corrLL * corrRR));
        const float corrVal = (corrLL + corrRR > 1e-8) ? static_cast<float> (juce::jlimit (-1.0, 1.0, corrLR / denom)) : 1.0f;
        correlation.store (corrVal, std::memory_order_relaxed);
        const float balVal = (corrLL + corrRR > 1e-8)
            ? static_cast<float> (juce::jlimit (-1.0, 1.0, (corrRR - corrLL) / (corrLL + corrRR))) : 0.0f;
        balance.store (balVal, std::memory_order_relaxed);
    }

    float getMomentaryLufs() const noexcept  { return momentaryLufs.load (std::memory_order_relaxed); }
    float getShortTermLufs() const noexcept  { return shortTermLufs.load (std::memory_order_relaxed); }
    float getIntegratedLufs() const noexcept { return integratedLufs.load (std::memory_order_relaxed); }
    float getTruePeakDb() const noexcept     { return juce::Decibels::gainToDecibels (juce::jmax (1e-5f, truePeakHoldLin.load (std::memory_order_relaxed))); }
    float getCorrelation() const noexcept    { return correlation.load (std::memory_order_relaxed); }
    float getBalance() const noexcept        { return balance.load (std::memory_order_relaxed); }
    float getBandDb (int b) const noexcept   { return (b >= 0 && b < kNumBands) ? bandDb[static_cast<size_t> (b)].load (std::memory_order_relaxed) : -72.0f; }

    static constexpr int kScopePoints = 192;
    std::array<float, kScopePoints> scopeL {}, scopeR {};

    static constexpr float kBandFreqs[kNumBands] = {
        20, 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500,
        630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000
    };

private:
    void computeKWeightCoeffs (double fs)
    {
        // Stage 1: ITU-R BS.1770 pre-filter high-shelf (+4 dB @ 1681.97 Hz, Q = 0.707175)
        const double db = 3.999843853973347;
        const double f0 = 1681.974450955533;
        const double Q  = 0.7071752369554196;
        const double K  = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        const double Vh = std::pow (10.0, db / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        shB0 = (Vh + Vb * K / Q + K * K) / a0;
        shB1 = 2.0 * (K * K - Vh) / a0;
        shB2 = (Vh - Vb * K / Q + K * K) / a0;
        shA1 = 2.0 * (K * K - 1.0) / a0;
        shA2 = (1.0 - K / Q + K * K) / a0;

        // Stage 2: RLB High-pass (38.135 Hz, Q = 0.500327)
        const double fHp = 38.13547087602444;
        const double qHp = 0.5003270373238773;
        const double kH  = std::tan (juce::MathConstants<double>::pi * fHp / fs);
        const double dH  = 1.0 + kH / qHp + kH * kH;
        hpB0 = 1.0 / dH;
        hpB1 = -2.0 / dH;
        hpB2 = 1.0 / dH;
        hpA1 = 2.0 * (kH * kH - 1.0) / dH;
        hpA2 = (1.0 - kH / qHp + kH * kH) / dH;
    }

    void computeSpectrumBands()
    {
        for (int i = 0; i < kFftSize; ++i)
        {
            const float hann = 0.5f * (1.0f - std::cos (2.0f * juce::MathConstants<float>::pi * static_cast<float> (i) / static_cast<float> (kFftSize - 1)));
            fftWork[static_cast<size_t> (i)] = fftInput[static_cast<size_t> (i)] * hann;
        }
        std::fill (fftWork.begin() + kFftSize, fftWork.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (fftWork.data());

        const double binHz = sr / static_cast<double> (kFftSize);
        for (int b = 0; b < kNumBands; ++b)
        {
            const double fc = kBandFreqs[b];
            const double fLo = fc / 1.12246;
            const double fHi = fc * 1.12246;
            const int i0 = juce::jlimit (1, kFftSize / 2 - 1, static_cast<int> (std::floor (fLo / binHz)));
            const int i1 = juce::jlimit (i0, kFftSize / 2 - 1, static_cast<int> (std::ceil  (fHi / binHz)));
            float peakMag = 0.0f;
            for (int k = i0; k <= i1; ++k)
                peakMag = juce::jmax (peakMag, fftWork[static_cast<size_t> (k)]);
            const float normMag = peakMag / (static_cast<float> (kFftSize) * 0.25f);
            const float db = juce::jlimit (-72.0f, 6.0f, juce::Decibels::gainToDecibels (juce::jmax (1e-5f, normMag)));
            const float prev = bandDb[static_cast<size_t> (b)].load (std::memory_order_relaxed);
            bandDb[static_cast<size_t> (b)].store (db > prev ? db : (prev * 0.78f + db * 0.22f), std::memory_order_relaxed);
        }
    }

    double sr = 48000.0;
    double shB0 = 1, shB1 = 0, shB2 = 0, shA1 = 0, shA2 = 0;
    double hpB0 = 1, hpB1 = 0, hpB2 = 0, hpA1 = 0, hpA2 = 0;
    double z1L = 0, z2L = 0, z1R = 0, z2R = 0;
    double hp1L = 0, hp2L = 0, hp1R = 0, hp2R = 0;
    double momEnergy = 0, shortEnergy = 0, integSum = 0;
    uint64_t integCount = 0;
    double corrLL = 0, corrRR = 0, corrLR = 0;
    float prevL1 = 0, prevL2 = 0, prevL3 = 0, prevR1 = 0, prevR2 = 0, prevR3 = 0;

    std::atomic<float> momentaryLufs { -70.0f }, shortTermLufs { -70.0f }, integratedLufs { -70.0f };
    std::atomic<float> truePeakLin { 0.0f }, truePeakHoldLin { 0.0f };
    std::atomic<float> correlation { 1.0f }, balance { 0.0f };
    std::array<std::atomic<float>, kNumBands> bandDb {};

    juce::dsp::FFT fft;
    std::array<float, kFftSize> fftInput {};
    std::array<float, kFftSize * 2> fftWork {};
    int fftWritePos = 0;
    int scopeWritePos = 0;
};

/**
 * Curated Mastering Assistant Genre Presets (transparent mastering contour + Ozone/Broadcast guidance).
 */
struct MasteringGenrePreset
{
    const char* name;
    const char* shortTag;
    const char* vibeNote;
    float hpfHz;          // Clean sub rumble filter (0 = off)
    float lowShelfDb;     // ~90 Hz
    float midCutDb;       // ~260 Hz mud control
    float presenceDb;     // ~3.0 kHz clarity
    float airShelfDb;     // ~10.5 kHz sheen
    int   defaultDistId;  // Suggested Distribution Target ComboBox ID (1..7)
};

inline const std::array<MasteringGenrePreset, 8>& getMasteringGenrePresets()
{
    static const std::array<MasteringGenrePreset, 8> kPresets {{
        { "Modern Worship / Anthem", "Worship",   "Lush air, controlled sub, big-chorus glue",       28.0f,  0.8f, -1.2f,  0.7f,  1.8f, 4 },
        { "CCM Pop / Radio",         "CCM Pop",   "Forward vocal clarity, tight punchy low-end",     32.0f,  1.1f, -1.3f,  1.4f,  1.5f, 1 },
        { "Acoustic / Folk / Piano", "Acoustic",  "Warm natural wood & dynamics, zero harshness",    24.0f,  0.9f, -0.5f,  0.3f,  0.9f, 6 },
        { "Indie / Alt Rock",        "Indie Rock","Punchy midrange, analog warmth & cohesive edge",  30.0f,  1.0f, -0.6f,  1.2f,  0.8f, 1 },
        { "Pop / Top 40",            "Pop",       "Tight sub weight, glossy vocal air, radio sheen", 30.0f,  1.5f, -1.5f,  1.1f,  2.1f, 1 },
        { "Hip-Hop / R&B",           "Hip-Hop",   "Deep sub foundation, clean mids, silky highs",    24.0f,  2.2f, -1.5f,  0.5f,  1.2f, 5 },
        { "Cinematic / Ambient",     "Ambient",   "Vast depth, untouched dynamics, delicate top",    20.0f,  0.6f, -0.4f,  0.2f,  1.4f, 6 },
        { "Church Live / Broadcast", "Live Stream","Clean room sub-cut, clear vocals, stream-safe",  45.0f,  0.3f, -2.0f,  1.3f,  0.9f, 3 }
    }};
    return kPresets;
}

/** Transparent Master Bus plugin tapping live post-Ozone Stereo Out into ProsodyMasterAnalyzerEngine,
 *  with optional zero-latency Mastering Assistant Tone Contour (enabled only when user clicks Apply Assistant!). */
class ProsodyMasterAnalyzerPlugin : public te::Plugin
{
public:
    static const char* xmlTypeName;

    ProsodyMasterAnalyzerPlugin (te::PluginCreationInfo info) : te::Plugin (info) {}
    static const char* getPluginName()                { return "Prosody Master Analyzer"; }
    juce::String getName() const override             { return getPluginName(); }
    juce::String getPluginType() override             { return xmlTypeName; }
    juce::String getSelectableDescription() override  { return getPluginName(); }
    BusLayout getBusses() const override              { return {}; }
    bool takesMidiInput() override                    { return false; }
    bool takesAudioInput() override                   { return true; }
    bool isSynth() override                           { return false; }
    bool producesAudioWhenNoAudioInput() override     { return false; }
    double getTailLength() const override             { return 0.0; }
    void initialise (const te::PluginInitialisationInfo& info) override
    {
        currentSr = info.sampleRate > 8000.0 ? info.sampleRate : 48000.0;
        analyzer.prepare (currentSr);
        resetFilterStates();
        recalcToneCoeffs();
    }
    void deinitialise() override {}
    void restorePluginStateFromValueTree (const juce::ValueTree&) override {}

    void setAssistantGenreContour (int genreIdx, bool shouldEnable)
    {
        const auto& presets = getMasteringGenrePresets();
        const auto& p = presets[static_cast<size_t> (juce::jlimit (0, static_cast<int> (presets.size()) - 1, genreIdx))];
        {
            const juce::SpinLock::ScopedLockType sl (toneLock);
            toneHpfHz      = p.hpfHz;
            toneLowDb      = p.lowShelfDb;
            toneMidCutDb   = p.midCutDb;
            tonePresenceDb = p.presenceDb;
            toneAirDb      = p.airShelfDb;
            recalcToneCoeffsLocked();
        }
        assistantToneActive.store (shouldEnable, std::memory_order_relaxed);
    }

    void setAssistantToneEnabled (bool shouldEnable) noexcept { assistantToneActive.store (shouldEnable, std::memory_order_relaxed); }
    bool isAssistantToneEnabled() const noexcept         { return assistantToneActive.load (std::memory_order_relaxed); }

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0) return;

        // Optional transparent Mastering Assistant tone contour (zero latency, instant bypass!)
        if (assistantToneActive.load (std::memory_order_relaxed))
        {
            std::array<BiquadC, 5> lc {};
            {
                const juce::SpinLock::ScopedLockType sl (toneLock);
                lc = toneCoeffs;
            }
            const int nCh = juce::jmin (2, fc.destBuffer->getNumChannels());
            const int nS  = fc.bufferNumSamples;
            for (int ch = 0; ch < nCh; ++ch)
            {
                float* dst = fc.destBuffer->getWritePointer (ch, fc.bufferStartSample);
                for (int b = 0; b < 5; ++b)
                {
                    const auto& c = lc[static_cast<size_t> (b)];
                    auto& st = toneStates[static_cast<size_t> (b * 2 + ch)];
                    for (int i = 0; i < nS; ++i)
                    {
                        const double x = static_cast<double> (dst[i]);
                        const double y = c.b0 * x + st.z1;
                        st.z1 = c.b1 * x - c.a1 * y + st.z2;
                        st.z2 = c.b2 * x - c.a2 * y;
                        dst[i] = static_cast<float> (y);
                    }
                }
            }
        }

        const float* L = fc.destBuffer->getReadPointer (0, fc.bufferStartSample);
        const float* R = fc.destBuffer->getNumChannels() > 1
                             ? fc.destBuffer->getReadPointer (1, fc.bufferStartSample) : L;
        analyzer.processBlock (L, R, fc.bufferNumSamples);
    }

    ProsodyMasterAnalyzerEngine analyzer;

private:
    struct BiquadC { double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; };
    struct BiquadS { double z1 = 0.0, z2 = 0.0; };

    void resetFilterStates() { for (auto& s : toneStates) s = {}; }

    void recalcToneCoeffs()
    {
        const juce::SpinLock::ScopedLockType sl (toneLock);
        recalcToneCoeffsLocked();
    }

    static BiquadC makeHpf (double sr, double f0)
    {
        if (f0 < 12.0) return {};
        const double w0 = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (15.0, sr * 0.4, f0) / sr;
        const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * 0.7071);
        const double a0 = 1.0 + alpha;
        return { ((1.0 + cw) * 0.5) / a0, (-(1.0 + cw)) / a0, ((1.0 + cw) * 0.5) / a0, (-2.0 * cw) / a0, (1.0 - alpha) / a0 };
    }

    static BiquadC makePeak (double sr, double f0, double db, double q)
    {
        if (std::abs (db) < 0.02) return {};
        const double w0 = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (20.0, sr * 0.45, f0) / sr;
        const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
        const double A  = std::pow (10.0, db / 40.0);
        const double a0 = 1.0 + alpha / A;
        return { (1.0 + alpha * A) / a0, (-2.0 * cw) / a0, (1.0 - alpha * A) / a0, (-2.0 * cw) / a0, (1.0 - alpha / A) / a0 };
    }

    static BiquadC makeShelf (double sr, double f0, double db, bool high)
    {
        if (std::abs (db) < 0.02) return {};
        const double w0 = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (20.0, sr * 0.45, f0) / sr;
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double A  = std::pow (10.0, db / 40.0);
        const double beta = sw * std::sqrt (A);
        if (! high)
        {
            const double a0 = (A + 1.0) + (A - 1.0) * cw + beta;
            return { (A * ((A + 1.0) - (A - 1.0) * cw + beta)) / a0,
                     (2.0 * A * ((A - 1.0) - (A + 1.0) * cw)) / a0,
                     (A * ((A + 1.0) - (A - 1.0) * cw - beta)) / a0,
                     (-2.0 * ((A - 1.0) + (A + 1.0) * cw)) / a0,
                     ((A + 1.0) + (A - 1.0) * cw - beta) / a0 };
        }
        const double a0 = (A + 1.0) - (A - 1.0) * cw + beta;
        return { (A * ((A + 1.0) + (A - 1.0) * cw + beta)) / a0,
                 (-2.0 * A * ((A - 1.0) + (A + 1.0) * cw)) / a0,
                 (A * ((A + 1.0) + (A - 1.0) * cw - beta)) / a0,
                 (2.0 * ((A - 1.0) - (A + 1.0) * cw)) / a0,
                 ((A + 1.0) - (A - 1.0) * cw - beta) / a0 };
    }

    void recalcToneCoeffsLocked()
    {
        toneCoeffs[0] = makeHpf   (currentSr, toneHpfHz);
        toneCoeffs[1] = makeShelf (currentSr, 92.0,    toneLowDb,      false);
        toneCoeffs[2] = makePeak  (currentSr, 260.0,   toneMidCutDb,   1.35);
        toneCoeffs[3] = makePeak  (currentSr, 3000.0,  tonePresenceDb, 1.25);
        toneCoeffs[4] = makeShelf (currentSr, 10500.0, toneAirDb,      true);
    }

    double currentSr = 48000.0;
    float toneHpfHz = 28.0f, toneLowDb = 0.0f, toneMidCutDb = 0.0f, tonePresenceDb = 0.0f, toneAirDb = 0.0f;
    std::atomic<bool> assistantToneActive { false };
    juce::SpinLock toneLock;
    std::array<BiquadC, 5>  toneCoeffs {};
    std::array<BiquadS, 10> toneStates {};
};

inline const char* ProsodyMasterAnalyzerPlugin::xmlTypeName = "ProsodyMasterAnalyzer";

/**
 * Prosody Mastering Assistant Dock Panel (auto-opened in MASTER Focus Mode!):
 *  - Clearly branded as an interactive Mastering Assistant (never a black-box override)
 *  - Distribution Target Selector (Spotify, Apple Music, Worship Stream, Worship Anthem, Club, Acoustic, CD)
 *  - 8 Curated Mastering Assistant Genre Presets (with live target EQ contour overlay on the RTA!)
 *  - 60fps silky animated RTA bars, glowing peak-hold caps, smoothed LUFS/Correlation needles & assistant scan sweep!
 *  - 1-click Apply Assistant, Ozone 12 Launch, AI Chat Assistant & Reference A/B!
 */
class MasteringSuiteView : public juce::Component,
                           private juce::Timer
{
public:
    explicit MasteringSuiteView (te::Edit& editToUse)
        : edit (editToUse)
    {
        // Distribution Platforms (loved by Luke!)
        targetBox.addItem ("Dist: Spotify / YouTube (-14 LUFS)",  1);
        targetBox.addItem ("Dist: Apple Music (-16 LUFS)",        2);
        targetBox.addItem ("Dist: Church Live Stream (-14 LUFS)", 3);
        targetBox.addItem ("Dist: Worship Anthem (-12 LUFS)",     4);
        targetBox.addItem ("Dist: Club / Radio Loud (-9 LUFS)",   5);
        targetBox.addItem ("Dist: Acoustic / Dynamic (-18 LUFS)", 6);
        targetBox.addItem ("Dist: CD / Bandcamp (-10.5 LUFS)",    7);
        targetBox.setSelectedId (1, juce::dontSendNotification);
        targetBox.setTooltip ("Choose your Distribution Target Loudness (LUFS) & True Peak Ceiling");
        targetBox.onChange = [this]
        {
            triggerAssistantPulse (false);
            repaint();
        };
        addAndMakeVisible (targetBox);

        // 8 Curated Mastering Assistant Genre Presets
        const auto& genres = getMasteringGenrePresets();
        for (int i = 0; i < static_cast<int> (genres.size()); ++i)
            genreBox.addItem ("Genre: " + juce::String (genres[static_cast<size_t> (i)].name), i + 1);
        genreBox.setSelectedId (1, juce::dontSendNotification);
        genreBox.setTooltip ("Choose a Mastering Assistant Genre Preset (overlays target EQ curve & sets suggested distribution target)");
        genreBox.onChange = [this]
        {
            const int gIdx = getSelectedGenreIndex();
            const auto& p = getMasteringGenrePresets()[static_cast<size_t> (gIdx)];
            targetBox.setSelectedId (p.defaultDistId, juce::dontSendNotification);
            if (auto* an = getOrCreateAnalyzer(); an != nullptr && an->isAssistantToneEnabled())
                an->setAssistantGenreContour (gIdx, true);
            triggerAssistantPulse (true);
            if (onStatusMessage)
                onStatusMessage ("Mastering Assistant Preset: " + juce::String (p.name) + " (" + p.vibeNote + ")");
            repaint();
        };
        addAndMakeVisible (genreBox);

        applyAssistBtn.setClickingTogglesState (true);
        applyAssistBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff235e4a));
        applyAssistBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2f8a68));
        applyAssistBtn.setTooltip ("Apply or bypass the Mastering Assistant Genre contour cleanly on Stereo Out (transparent, zero-latency)");
        applyAssistBtn.onClick = [this]
        {
            const bool on = applyAssistBtn.getToggleState();
            const int gIdx = getSelectedGenreIndex();
            const auto& p = getMasteringGenrePresets()[static_cast<size_t> (gIdx)];
            if (auto* an = getOrCreateAnalyzer())
                an->setAssistantGenreContour (gIdx, on);
            applyAssistBtn.setButtonText (on ? "Assistant ON" : "Apply Assistant");
            triggerAssistantPulse (true);
            if (onStatusMessage)
                onStatusMessage (on ? ("Mastering Assistant ON: Applied '" + juce::String (p.name) + "' contour (" + p.vibeNote + ")")
                                    : "Mastering Assistant contour bypassed (raw Stereo Out)");
            repaint();
        };
        addAndMakeVisible (applyAssistBtn);

        resetBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        resetBtn.setTooltip ("Reset Integrated LUFS & True Peak Hold");
        resetBtn.onClick = [this]
        {
            if (auto* p = getOrCreateAnalyzer()) p->analyzer.resetAll();
            peakHoldBands.fill (-72.0f);
            smoothedBands.fill (-72.0f);
            repaint();
        };
        addAndMakeVisible (resetBtn);

        ozoneBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kHeaderBg);
        ozoneBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff7fdcf5));
        ozoneBtn.setTooltip ("Open or insert iZotope Ozone 12 on the Stereo Out Master Bus");
        ozoneBtn.onClick = [this] { if (onOpenOzone) onOpenOzone(); };
        addAndMakeVisible (ozoneBtn);

        aiMasterBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kHeaderBg);
        aiMasterBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kCreamText);
        aiMasterBtn.setTooltip ("Open AI Mix & Mastering Assistant Chat (ask for tailored advice, headroom trim & Ozone setup)");
        aiMasterBtn.onClick = [this] { if (onOpenAiMaster) onOpenAiMaster(); };
        addAndMakeVisible (aiMasterBtn);

        refAbBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kHeaderBg);
        refAbBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kAmberTape);
        refAbBtn.setTooltip ("Toggle Reference Track A/B (bypasses Master chain)");
        refAbBtn.onClick = [this] { if (onToggleRefAb) onToggleRefAb(); };
        addAndMakeVisible (refAbBtn);

        peakHoldBands.fill (-72.0f);
        smoothedBands.fill (-72.0f);
        getOrCreateAnalyzer();
        startTimerHz (60);
    }

    ~MasteringSuiteView() override { stopTimer(); }

    ProsodyMasterAnalyzerPlugin* getOrCreateAnalyzer()
    {
        if (auto* p = edit.getMasterPluginList().findFirstPluginOfType<ProsodyMasterAnalyzerPlugin>())
            return p;
        if (auto np = edit.getPluginCache().createNewPlugin (ProsodyMasterAnalyzerPlugin::xmlTypeName, {}))
        {
            edit.getMasterPluginList().insertPlugin (*np, edit.getMasterPluginList().size(), nullptr);
            return dynamic_cast<ProsodyMasterAnalyzerPlugin*> (np.get());
        }
        return nullptr;
    }

    int getSelectedGenreIndex() const noexcept
    {
        return juce::jlimit (0, static_cast<int> (getMasteringGenrePresets().size()) - 1, genreBox.getSelectedId() - 1);
    }

    int getGenrePresetCount() const noexcept
    {
        return static_cast<int> (getMasteringGenrePresets().size());
    }

    void selectGenrePreset (int idx, bool enableContour = true)
    {
        const int clamped = juce::jlimit (0, getGenrePresetCount() - 1, idx);
        genreBox.setSelectedId (clamped + 1, juce::dontSendNotification);
        const auto& p = getMasteringGenrePresets()[static_cast<size_t> (clamped)];
        targetBox.setSelectedId (p.defaultDistId, juce::dontSendNotification);
        applyAssistBtn.setToggleState (enableContour, juce::dontSendNotification);
        applyAssistBtn.setButtonText (enableContour ? "Assistant ON" : "Apply Assistant");
        if (auto* an = getOrCreateAnalyzer())
            an->setAssistantGenreContour (clamped, enableContour);
        triggerAssistantPulse (true);
        repaint();
    }

    float getTargetLufs() const noexcept
    {
        static constexpr float kTgts[7] = { -14.0f, -16.0f, -14.0f, -12.0f, -9.0f, -18.0f, -10.5f };
        return kTgts[juce::jlimit (0, 6, targetBox.getSelectedId() - 1)];
    }

    float getTargetCeilingDb() const noexcept
    {
        static constexpr float kCeil[7] = { -1.0f, -1.0f, -1.0f, -1.0f, -0.3f, -1.5f, -0.5f };
        return kCeil[juce::jlimit (0, 6, targetBox.getSelectedId() - 1)];
    }

    std::function<void ()> onOpenOzone;
    std::function<void ()> onOpenAiMaster;
    std::function<void ()> onToggleRefAb;
    std::function<void (const juce::String&)> onStatusMessage;

    void resized() override
    {
        auto b = getLocalBounds().reduced (10, 8);
        auto top = b.removeFromTop (28);

        assistantBadgeBounds = top.removeFromLeft (158);
        top.removeFromLeft (8);
        genreBox.setBounds       (top.removeFromLeft (214));
        top.removeFromLeft (6);
        targetBox.setBounds      (top.removeFromLeft (218));
        top.removeFromLeft (6);
        applyAssistBtn.setBounds (top.removeFromLeft (106));
        top.removeFromLeft (6);
        ozoneBtn.setBounds       (top.removeFromLeft (104));
        top.removeFromLeft (5);
        aiMasterBtn.setBounds    (top.removeFromLeft (90));
        top.removeFromLeft (5);
        refAbBtn.setBounds       (top.removeFromLeft (68));
        top.removeFromLeft (5);
        resetBtn.setBounds       (top.removeFromLeft (52));

        b.removeFromTop (8);
        lufsBounds  = b.removeFromLeft (258);
        b.removeFromLeft (10);
        scopeBounds = b.removeFromRight (200);
        b.removeFromRight (10);
        rtaBounds   = b;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg);

        auto* an = edit.getMasterPluginList().findFirstPluginOfType<ProsodyMasterAnalyzerPlugin>();
        const bool assistOn = (an != nullptr && an->isAssistantToneEnabled());
        const auto& preset  = getMasteringGenrePresets()[static_cast<size_t> (getSelectedGenreIndex())];

        // Clear MASTERING ASSISTANT Badge in top-left with subtle breathing status LED!
        if (! assistantBadgeBounds.isEmpty())
        {
            auto ab = assistantBadgeBounds.toFloat();
            g.setColour (assistOn ? juce::Colour (0xff193b30) : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (ab, 6.0f);
            g.setColour (assistOn ? juce::Colour (0xff46c77c).withAlpha (0.85f) : TabLogicTheme::kAmberTape.withAlpha (0.65f));
            g.drawRoundedRectangle (ab.reduced (0.5f), 6.0f, 1.0f);

            // Animated breathing indicator LED
            const float pulse = 0.55f + 0.45f * std::sin (animPhaseSec * (assistOn ? 3.8f : 1.6f));
            const auto ledCol = assistOn ? juce::Colour (0xff46c77c) : TabLogicTheme::kAmberTape;
            const float lx = ab.getX() + 11.0f, ly = ab.getCentreY();
            g.setColour (ledCol.withAlpha (0.28f * pulse));
            g.fillEllipse (lx - 6.0f, ly - 6.0f, 12.0f, 12.0f);
            g.setColour (ledCol);
            g.fillEllipse (lx - 3.2f, ly - 3.2f, 6.4f, 6.4f);

            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (9.2f, true));
            g.drawText ("MASTERING ASSISTANT", ab.withTrimmedLeft (20.0f).toNearestInt(), juce::Justification::centredLeft);
        }

        const float intLufs = an ? an->analyzer.getIntegratedLufs() : -70.0f;
        const float shLufs  = an ? an->analyzer.getShortTermLufs()  : -70.0f;
        const float momLufs = an ? an->analyzer.getMomentaryLufs()  : -70.0f;
        const float tpDb    = an ? an->analyzer.getTruePeakDb()     : -60.0f;
        const float corr    = smoothCorr;
        const float target  = getTargetLufs();
        const float ceilDb  = getTargetCeilingDb();

        // 1. LEFT CARD: Broadcast LUFS, True Peak & Live Assistant Coaching Guidance
        {
            auto lb = lufsBounds.toFloat();
            TabLogicTheme::fillConsoleCard (g, lb, 8.0f);
            auto in = lufsBounds.reduced (12, 8);
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (9.5f, true));
            g.drawText ("ASSISTANT METERING  (BS.1770)", in.removeFromTop (15), juce::Justification::centredLeft);

            auto drawMetric = [&g] (juce::Rectangle<int> r, const char* lbl, const juce::String& val, juce::Colour valCol, bool big = false)
            {
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.78f));
                g.setFont (TabLogicTheme::uiFont (8.8f, true));
                g.drawText (lbl, r.removeFromLeft (92), juce::Justification::centredLeft);
                g.setColour (valCol);
                g.setFont (TabLogicTheme::lcdFont (big ? 15.5f : 11.4f));
                g.drawText (val, r, juce::Justification::centredRight);
            };

            auto tipBox = in.removeFromBottom (34);
            in.removeFromBottom (4);
            const int rh = juce::jmax (18, in.getHeight() / 5);
            const auto fmtL = [] (float v) { return v <= -69.5f ? "-inf" : (juce::String (v, 1) + " LUFS"); };
            const bool hotPeak = tpDb > ceilDb;
            drawMetric (in.removeFromTop (rh + 4), "INTEGRATED", fmtL (intLufs), TabLogicTheme::kLcdText, true);
            drawMetric (in.removeFromTop (rh),     "SHORT-TERM", fmtL (shLufs),  juce::Colour (0xff5cd4f2));
            drawMetric (in.removeFromTop (rh),     "MOMENTARY",  fmtL (momLufs), juce::Colour (0xff46c77c));
            drawMetric (in.removeFromTop (rh),     "TRUE PEAK",  tpDb <= -59.0f ? "-inf" : (juce::String (tpDb, 1) + " dBTP"),
                        hotPeak ? TabLogicTheme::kRecordRed : TabLogicTheme::kAmberCenter);

            const float delta = intLufs - target;
            const juce::String deltaTxt = (intLufs <= -69.5f) ? ("TARGET " + juce::String (target, 1) + " LUFS")
                                          : ((delta >= 0.0f ? "+" : "") + juce::String (delta, 1) + " dB vs DIST");
            const juce::Colour dCol = (intLufs <= -69.5f) ? TabLogicTheme::kMutedCream
                                    : (std::abs (delta) <= 1.2f ? juce::Colour (0xff46c77c) : TabLogicTheme::kAmberTape);
            drawMetric (in, "DIST DELTA", deltaTxt, dCol);

            // Live Plain-English Mastering Assistant Tip Pill!
            g.setColour (juce::Colour (0xff0f1714));
            g.fillRoundedRectangle (tipBox.toFloat(), 4.5f);
            g.setColour ((assistOn ? juce::Colour (0xff46c77c) : TabLogicTheme::kAmberTape).withAlpha (0.45f));
            g.drawRoundedRectangle (tipBox.toFloat(), 4.5f, 0.8f);

            juce::String tip;
            if (intLufs <= -69.5f)
                tip = juce::String (preset.shortTag) + ": " + preset.vibeNote;
            else if (hotPeak)
                tip = "Assistant: Peak exceeds " + juce::String (ceilDb, 1) + " dBTP - lower Ozone Ceiling.";
            else if (delta < -1.5f)
                tip = "Assistant: Raise Ozone Maximizer +" + juce::String (-delta, 1) + " dB to hit target.";
            else if (delta > 1.5f)
                tip = "Assistant: Mix is +" + juce::String (delta, 1) + " dB hot - ease limiter back.";
            else
                tip = "Assistant: Spot-on loudness & ceiling for distribution!";

            g.setColour (TabLogicTheme::kCreamText.withAlpha (0.88f));
            g.setFont (TabLogicTheme::uiFont (8.8f, false));
            g.drawFittedText (tip, tipBox.reduced (6, 2), juce::Justification::centredLeft, 2);

            TabLogicTheme::drawConsoleCardFrame (g, lb, 8.0f);
        }

        // 2. CENTER CARD: 60fps Animated 31-Band RTA + Genre Target Contour + Assistant Sweep!
        {
            auto rb = rtaBounds.toFloat();
            TabLogicTheme::fillConsoleCard (g, rb, 8.0f);
            auto in = rb.reduced (10.0f, 8.0f);
            auto hdr = in.removeFromTop (16.0f).toNearestInt();
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (9.5f, true));
            g.drawText ("31-BAND RTA  &  ASSISTANT GENRE CONTOUR", hdr.removeFromLeft (270), juce::Justification::centredLeft);
            g.setColour (assistOn ? juce::Colour (0xff46c77c) : TabLogicTheme::kMutedCream.withAlpha (0.68f));
            g.setFont (TabLogicTheme::lcdFont (8.4f));
            g.drawText (juce::String (preset.name) + (assistOn ? "  [ACTIVE]" : "  [PREVIEW]"),
                        hdr, juce::Justification::centredRight, true);

            auto lblStrip = in.removeFromBottom (14.0f);
            for (int db : { -12, -24, -36, -48, -60 })
            {
                const float norm = (static_cast<float> (db) + 72.0f) / 78.0f;
                const float gy = in.getBottom() - norm * in.getHeight();
                g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.32f));
                g.drawHorizontalLine (static_cast<int> (gy), in.getX(), in.getRight());
            }

            const float bw = in.getWidth() / static_cast<float> (ProsodyMasterAnalyzerEngine::kNumBands);
            juce::Path peakPath;
            for (int b = 0; b < ProsodyMasterAnalyzerEngine::kNumBands; ++b)
            {
                const float db = smoothedBands[static_cast<size_t> (b)];
                const float norm = juce::jlimit (0.0f, 1.0f, (db + 72.0f) / 78.0f);
                const float barH = norm * in.getHeight();
                const float bx = in.getX() + static_cast<float> (b) * bw + 1.5f;
                const float barW = juce::jmax (3.0f, bw - 3.0f);

                if (barH > 1.0f)
                {
                    juce::ColourGradient bg (TabLogicTheme::kAmberTape, bx, in.getY(),
                                             juce::Colour (0xff46c77c), bx, in.getBottom(), false);
                    g.setGradientFill (bg);
                    g.fillRoundedRectangle (bx, in.getBottom() - barH, barW, barH, 1.5f);
                }

                const float pNorm = juce::jlimit (0.0f, 1.0f, (peakHoldBands[static_cast<size_t> (b)] + 72.0f) / 78.0f);
                const float py = in.getBottom() - pNorm * in.getHeight();
                if (b == 0) peakPath.startNewSubPath (bx + barW * 0.5f, py);
                else        peakPath.lineTo (bx + barW * 0.5f, py);
            }
            g.setColour (TabLogicTheme::kLcdText.withAlpha (0.85f));
            g.strokePath (peakPath, juce::PathStrokeType (1.4f));

            // Assistant Genre Preset Target EQ Contour Overlay (smoothly animated!)
            {
                juce::Path contour;
                const float midY = in.getY() + in.getHeight() * 0.42f;
                for (int b = 0; b < ProsodyMasterAnalyzerEngine::kNumBands; ++b)
                {
                    const float f = ProsodyMasterAnalyzerEngine::kBandFreqs[b];
                    float cDb = 0.0f;
                    if (f < preset.hpfHz * 1.15f)
                        cDb -= 4.5f * (1.0f - f / (preset.hpfHz * 1.15f));
                    cDb += preset.lowShelfDb * std::exp (-std::pow (std::log2 (juce::jmax (20.0f, f) / 80.0f) / 1.3f, 2.0f));
                    cDb += preset.midCutDb   * std::exp (-std::pow (std::log2 (f / 260.0f) / 0.85f, 2.0f));
                    cDb += preset.presenceDb * std::exp (-std::pow (std::log2 (f / 3000.0f) / 1.0f, 2.0f));
                    cDb += preset.airShelfDb * (1.0f / (1.0f + std::exp (-2.5f * std::log2 (f / 9000.0f))));
                    const float cx = in.getX() + (static_cast<float> (b) + 0.5f) * bw;
                    const float cy = juce::jlimit (in.getY() + 4.0f, in.getBottom() - 4.0f, midY - cDb * 7.5f);
                    if (b == 0) contour.startNewSubPath (cx, cy);
                    else        contour.lineTo (cx, cy);
                }
                g.setColour ((assistOn ? juce::Colour (0xff5cd4f2) : TabLogicTheme::kAmberTape).withAlpha (assistOn ? 0.88f : 0.45f));
                g.strokePath (contour, juce::PathStrokeType (assistOn ? 1.8f : 1.2f));
            }

            // Crisp 380ms Assistant Scan Sweep Animation when applying/switching preset!
            if (sweepProgress >= 0.0f && sweepProgress < 1.0f)
            {
                const float sx = in.getX() + sweepProgress * in.getWidth();
                const float alpha = std::sin (sweepProgress * juce::MathConstants<float>::pi);
                juce::ColourGradient sg (juce::Colours::transparentBlack, sx - 42.0f, in.getY(),
                                         juce::Colours::transparentBlack, sx + 12.0f, in.getY(), false);
                sg.addColour (0.78, juce::Colour (0xff5cd4f2).withAlpha (0.36f * alpha));
                g.setGradientFill (sg);
                g.fillRect (in.getIntersection ({ sx - 42.0f, in.getY(), 54.0f, in.getHeight() }));
                g.setColour (juce::Colour (0xff5cd4f2).withAlpha (0.75f * alpha));
                g.drawLine (sx, in.getY(), sx, in.getBottom(), 1.6f);
            }

            static const int kLblIdx[7] = { 2, 7, 11, 17, 22, 26, 29 };
            static const char* kLblTxt[7] = { "32", "100", "250", "1k", "3.2k", "8k", "16k" };
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.72f));
            g.setFont (TabLogicTheme::lcdFont (8.0f));
            for (int k = 0; k < 7; ++k)
            {
                const float lx = in.getX() + static_cast<float> (kLblIdx[k]) * bw;
                g.drawText (kLblTxt[k], static_cast<int> (lx - 12), static_cast<int> (lblStrip.getY()), 28, 14, juce::Justification::centred);
            }
            TabLogicTheme::drawConsoleCardFrame (g, rb, 8.0f);
        }

        // 3. RIGHT CARD: Stereo Lissajous Vectorscope + Smoothed Phase Correlation Bar (-1 .. +1)
        {
            auto sb = scopeBounds.toFloat();
            TabLogicTheme::fillConsoleCard (g, sb, 8.0f);
            auto in = sb.reduced (10.0f, 8.0f);
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (9.5f, true));
            g.drawText ("STEREO & PHASE", in.removeFromTop (16.0f).toNearestInt(), juce::Justification::centred);

            auto corrArea = in.removeFromBottom (26.0f);
            const float sz = juce::jmin (in.getWidth(), in.getHeight()) - 4.0f;
            auto sc = in.withSizeKeepingCentre (sz, sz);
            g.setColour (juce::Colour (0xff0c110f));
            g.fillEllipse (sc);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.55f));
            g.drawEllipse (sc, 1.0f);
            g.drawLine (sc.getCentreX(), sc.getY(), sc.getCentreX(), sc.getBottom(), 0.7f);
            g.drawLine (sc.getX(), sc.getCentreY(), sc.getRight(), sc.getCentreY(), 0.7f);

            if (an != nullptr)
            {
                const float rad = sz * 0.45f;
                for (int i = 0; i < ProsodyMasterAnalyzerEngine::kScopePoints; ++i)
                {
                    const float l = an->analyzer.scopeL[static_cast<size_t> (i)];
                    const float r = an->analyzer.scopeR[static_cast<size_t> (i)];
                    const float mid  = juce::jlimit (-1.0f, 1.0f, (l + r) * 0.707f);
                    const float side = juce::jlimit (-1.0f, 1.0f, (l - r) * 0.707f);
                    const float age = static_cast<float> (i) / static_cast<float> (ProsodyMasterAnalyzerEngine::kScopePoints);
                    g.setColour (juce::Colour (0xff5cd4f2).withAlpha (0.22f + 0.65f * age));
                    g.fillEllipse (sc.getCentreX() + side * rad - 1.2f, sc.getCentreY() - mid * rad - 1.2f, 2.4f, 2.4f);
                }
            }

            auto barR = corrArea.removeFromTop (10.0f);
            g.setColour (juce::Colour (0xff0c110f));
            g.fillRoundedRectangle (barR, 3.0f);
            const float cx = barR.getCentreX();
            const float px = cx + juce::jlimit (-1.0f, 1.0f, corr) * (barR.getWidth() * 0.48f);
            g.setColour (corr < 0.0f ? TabLogicTheme::kRecordRed : juce::Colour (0xff46c77c));
            g.fillRoundedRectangle (juce::jmin (cx, px), barR.getY() + 1.0f, std::abs (px - cx), barR.getHeight() - 2.0f, 2.0f);
            g.setColour (TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::lcdFont (8.2f));
            g.drawText ("-1      CORR " + juce::String (corr, 2) + "      +1", corrArea.toNearestInt(), juce::Justification::centred);
            TabLogicTheme::drawConsoleCardFrame (g, sb, 8.0f);
        }
    }

private:
    void triggerAssistantPulse (bool fullSweep)
    {
        if (fullSweep) sweepProgress = 0.0f;
    }

    void timerCallback() override
    {
        animPhaseSec += (1.0f / 60.0f);
        if (sweepProgress >= 0.0f && sweepProgress < 1.0f)
        {
            sweepProgress += (1.0f / 22.0f); // crisp ~366ms scan sweep
            if (sweepProgress >= 1.0f) sweepProgress = -1.0f;
        }

        if (auto* an = edit.getMasterPluginList().findFirstPluginOfType<ProsodyMasterAnalyzerPlugin>())
        {
            const float targetCorr = an->analyzer.getCorrelation();
            smoothCorr += (targetCorr - smoothCorr) * 0.22f;

            for (int b = 0; b < ProsodyMasterAnalyzerEngine::kNumBands; ++b)
            {
                const float raw = an->analyzer.getBandDb (b);
                auto& sm = smoothedBands[static_cast<size_t> (b)];
                // Instant attack, silky 60fps release!
                sm = (raw > sm) ? (sm + (raw - sm) * 0.65f) : (sm + (raw - sm) * 0.16f);

                auto& pk = peakHoldBands[static_cast<size_t> (b)];
                if (sm > pk) pk = sm;
                else         pk = juce::jmax (-72.0f, pk - 0.14f);
            }
        }
        if (isVisible())
            repaint();
    }

    te::Edit& edit;
    juce::ComboBox genreBox;
    juce::ComboBox targetBox;
    juce::TextButton applyAssistBtn { "Apply Assistant" };
    juce::TextButton resetBtn { "Reset" };
    juce::TextButton ozoneBtn { "Ozone 12" };
    juce::TextButton aiMasterBtn { "AI Assistant" };
    juce::TextButton refAbBtn { "Ref A/B" };
    juce::Rectangle<int> assistantBadgeBounds, lufsBounds, rtaBounds, scopeBounds;
    std::array<float, ProsodyMasterAnalyzerEngine::kNumBands> smoothedBands {};
    std::array<float, ProsodyMasterAnalyzerEngine::kNumBands> peakHoldBands {};
    float smoothCorr = 1.0f;
    float animPhaseSec = 0.0f;
    float sweepProgress = -1.0f;
};
