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

/** Transparent Master Bus plugin tapping live post-Ozone Stereo Out into ProsodyMasterAnalyzerEngine! */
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
    void initialise (const te::PluginInitialisationInfo& info) override { analyzer.prepare (info.sampleRate); }
    void deinitialise() override {}
    void restorePluginStateFromValueTree (const juce::ValueTree&) override {}

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0) return;
        const float* L = fc.destBuffer->getReadPointer (0, fc.bufferStartSample);
        const float* R = fc.destBuffer->getNumChannels() > 1
                             ? fc.destBuffer->getReadPointer (1, fc.bufferStartSample) : L;
        analyzer.processBlock (L, R, fc.bufferNumSamples);
    }

    ProsodyMasterAnalyzerEngine analyzer;
};

inline const char* ProsodyMasterAnalyzerPlugin::xmlTypeName = "ProsodyMasterAnalyzer";

/**
 * Broadcast Mastering Suite Dock Panel (auto-opened in MASTER Focus Mode!):
 *  - Loudness Target Selector (Spotify -14 / Apple -16 / Worship-Broadcast -12 / Club -9)
 *  - Integrated / Short-Term / Momentary LUFS + True Peak (dBTP) + Delta to Target
 *  - 31-Band RTA Spectrum Analyzer with peak-hold trace
 *  - Lissajous Stereo Vectorscope + Phase Correlation Meter (-1..+1)
 *  - 1-click Ozone 12 Launch & Reference Track A/B controls!
 */
class MasteringSuiteView : public juce::Component,
                           private juce::Timer
{
public:
    explicit MasteringSuiteView (te::Edit& editToUse)
        : edit (editToUse)
    {
        targetBox.addItem ("Spotify / YouTube  (-14.0 LUFS)",  1);
        targetBox.addItem ("Apple Music        (-16.0 LUFS)",  2);
        targetBox.addItem ("Worship / Live     (-12.0 LUFS)",  3);
        targetBox.addItem ("Club / Loud Master (-9.0 LUFS)",   4);
        targetBox.setSelectedId (1, juce::dontSendNotification);
        targetBox.onChange = [this] { repaint(); };
        addAndMakeVisible (targetBox);

        resetBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        resetBtn.setTooltip ("Reset Integrated LUFS & True Peak Hold");
        resetBtn.onClick = [this]
        {
            if (auto* p = getOrCreateAnalyzer()) p->analyzer.resetAll();
            peakHoldBands.fill (-72.0f);
            repaint();
        };
        addAndMakeVisible (resetBtn);

        ozoneBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        ozoneBtn.setTooltip ("Open or insert iZotope Ozone 12 on the Stereo Out Master Bus");
        ozoneBtn.onClick = [this] { if (onOpenOzone) onOpenOzone(); };
        addAndMakeVisible (ozoneBtn);

        aiMasterBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2c6a50));
        aiMasterBtn.setTooltip ("Open AI Mastering Assistant (Chat, Headroom Trim & Auto-Master)");
        aiMasterBtn.onClick = [this] { if (onOpenAiMaster) onOpenAiMaster(); };
        addAndMakeVisible (aiMasterBtn);

        refAbBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.25f));
        refAbBtn.setTooltip ("Toggle Reference Track A/B (bypasses Master chain)");
        refAbBtn.onClick = [this] { if (onToggleRefAb) onToggleRefAb(); };
        addAndMakeVisible (refAbBtn);

        peakHoldBands.fill (-72.0f);
        getOrCreateAnalyzer();
        startTimerHz (24);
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

    float getTargetLufs() const noexcept
    {
        static constexpr float kTgts[4] = { -14.0f, -16.0f, -12.0f, -9.0f };
        return kTgts[juce::jlimit (0, 3, targetBox.getSelectedId() - 1)];
    }

    std::function<void ()> onOpenOzone;
    std::function<void ()> onOpenAiMaster;
    std::function<void ()> onToggleRefAb;

    void resized() override
    {
        auto b = getLocalBounds().reduced (10, 8);
        auto top = b.removeFromTop (28);
        targetBox.setBounds   (top.removeFromLeft (230));
        top.removeFromLeft (8);
        resetBtn.setBounds    (top.removeFromLeft (68));
        top.removeFromLeft (8);
        ozoneBtn.setBounds    (top.removeFromLeft (118));
        top.removeFromLeft (6);
        aiMasterBtn.setBounds (top.removeFromLeft (102));
        top.removeFromLeft (6);
        refAbBtn.setBounds    (top.removeFromLeft (92));

        b.removeFromTop (8);
        lufsBounds  = b.removeFromLeft (240);
        b.removeFromLeft (10);
        scopeBounds = b.removeFromRight (200);
        b.removeFromRight (10);
        rtaBounds   = b;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg);

        auto* an = edit.getMasterPluginList().findFirstPluginOfType<ProsodyMasterAnalyzerPlugin>();
        const float intLufs = an ? an->analyzer.getIntegratedLufs() : -70.0f;
        const float shLufs  = an ? an->analyzer.getShortTermLufs()  : -70.0f;
        const float momLufs = an ? an->analyzer.getMomentaryLufs()  : -70.0f;
        const float tpDb    = an ? an->analyzer.getTruePeakDb()     : -60.0f;
        const float corr    = an ? an->analyzer.getCorrelation()    : 1.0f;
        const float target  = getTargetLufs();

        // 1. LEFT CARD: Broadcast LUFS & True Peak LCD Readouts
        {
            auto lb = lufsBounds.toFloat();
            TabLogicTheme::fillConsoleCard (g, lb, 8.0f);
            auto in = lufsBounds.reduced (12, 8);
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (9.8f, true));
            g.drawText ("LOUDNESS  (ITU-R BS.1770)", in.removeFromTop (16), juce::Justification::centredLeft);

            auto drawMetric = [&g] (juce::Rectangle<int> r, const char* lbl, const juce::String& val, juce::Colour valCol, bool big = false)
            {
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.78f));
                g.setFont (TabLogicTheme::uiFont (9.0f, true));
                g.drawText (lbl, r.removeFromLeft (96), juce::Justification::centredLeft);
                g.setColour (valCol);
                g.setFont (TabLogicTheme::lcdFont (big ? 16.5f : 12.0f));
                g.drawText (val, r, juce::Justification::centredRight);
            };

            const int rh = juce::jmax (20, in.getHeight() / 5);
            const auto fmtL = [] (float v) { return v <= -69.5f ? "-inf" : (juce::String (v, 1) + " LUFS"); };
            const bool hotPeak = tpDb > -1.0f;
            drawMetric (in.removeFromTop (rh + 6), "INTEGRATED", fmtL (intLufs), TabLogicTheme::kLcdText, true);
            drawMetric (in.removeFromTop (rh),     "SHORT-TERM", fmtL (shLufs),  juce::Colour (0xff5cd4f2));
            drawMetric (in.removeFromTop (rh),     "MOMENTARY",  fmtL (momLufs), juce::Colour (0xff46c77c));
            drawMetric (in.removeFromTop (rh),     "TRUE PEAK",  tpDb <= -59.0f ? "-inf" : (juce::String (tpDb, 1) + " dBTP"),
                        hotPeak ? TabLogicTheme::kRecordRed : TabLogicTheme::kAmberCenter);

            const float delta = intLufs - target;
            const juce::String deltaTxt = (intLufs <= -69.5f) ? "PLAY TO MEASURE"
                                          : ((delta >= 0.0f ? "+" : "") + juce::String (delta, 1) + " dB vs TARGET");
            const juce::Colour dCol = (intLufs <= -69.5f) ? TabLogicTheme::kMutedCream
                                    : (std::abs (delta) <= 1.2f ? juce::Colour (0xff46c77c) : TabLogicTheme::kAmberTape);
            drawMetric (in, "TARGET DELTA", deltaTxt, dCol);
            TabLogicTheme::drawConsoleCardFrame (g, lb, 8.0f);
        }

        // 2. CENTER CARD: 31-Band RTA Spectrum Analyzer with Peak-Hold Trace
        {
            auto rb = rtaBounds.toFloat();
            TabLogicTheme::fillConsoleCard (g, rb, 8.0f);
            auto in = rb.reduced (10.0f, 8.0f);
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (9.8f, true));
            g.drawText ("31-BAND RTA SPECTRUM ANALYZER  (25 Hz - 20 kHz)", in.removeFromTop (16.0f).toNearestInt(), juce::Justification::centredLeft);

            auto lblStrip = in.removeFromBottom (14.0f);
            // Horizontal dB grid lines
            for (int db : { -12, -24, -36, -48, -60 })
            {
                const float norm = (static_cast<float> (db) + 72.0f) / 78.0f;
                const float gy = in.getBottom() - norm * in.getHeight();
                g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.35f));
                g.drawHorizontalLine (static_cast<int> (gy), in.getX(), in.getRight());
            }

            const float bw = in.getWidth() / static_cast<float> (ProsodyMasterAnalyzerEngine::kNumBands);
            juce::Path peakPath;
            for (int b = 0; b < ProsodyMasterAnalyzerEngine::kNumBands; ++b)
            {
                const float db = an ? an->analyzer.getBandDb (b) : -72.0f;
                if (db > peakHoldBands[static_cast<size_t> (b)])
                    peakHoldBands[static_cast<size_t> (b)] = db;
                else
                    peakHoldBands[static_cast<size_t> (b)] = juce::jmax (-72.0f, peakHoldBands[static_cast<size_t> (b)] - 0.35f);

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

            // Key frequency labels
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

        // 3. RIGHT CARD: Stereo Lissajous Vectorscope + Phase Correlation Bar (-1 .. +1)
        {
            auto sb = scopeBounds.toFloat();
            TabLogicTheme::fillConsoleCard (g, sb, 8.0f);
            auto in = sb.reduced (10.0f, 8.0f);
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (9.8f, true));
            g.drawText ("STEREO & PHASE", in.removeFromTop (16.0f).toNearestInt(), juce::Justification::centred);

            auto corrArea = in.removeFromBottom (26.0f);
            // Draw Lissajous Vectorscope inside remaining square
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
                g.setColour (juce::Colour (0xff5cd4f2).withAlpha (0.78f));
                const float rad = sz * 0.45f;
                for (int i = 0; i < ProsodyMasterAnalyzerEngine::kScopePoints; ++i)
                {
                    const float l = an->analyzer.scopeL[static_cast<size_t> (i)];
                    const float r = an->analyzer.scopeR[static_cast<size_t> (i)];
                    // Mid (vertical) & Side (horizontal) 45-degree rotation
                    const float mid  = juce::jlimit (-1.0f, 1.0f, (l + r) * 0.707f);
                    const float side = juce::jlimit (-1.0f, 1.0f, (l - r) * 0.707f);
                    g.fillRect (sc.getCentreX() + side * rad, sc.getCentreY() - mid * rad, 2.0f, 2.0f);
                }
            }

            // Phase Correlation Bar (-1 red .. 0 amber .. +1 emerald)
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
    void timerCallback() override { repaint(); }

    te::Edit& edit;
    juce::ComboBox targetBox;
    juce::TextButton resetBtn { "Reset" };
    juce::TextButton ozoneBtn { "Open Ozone 12" };
    juce::TextButton aiMasterBtn { "AI Master" };
    juce::TextButton refAbBtn { "Ref A/B" };
    juce::Rectangle<int> lufsBounds, rtaBounds, scopeBounds;
    std::array<float, ProsodyMasterAnalyzerEngine::kNumBands> peakHoldBands {};
};
