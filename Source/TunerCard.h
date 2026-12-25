#pragma once

#include <JuceHeader.h>
#include "TabLogicLookAndFeel.h"

#include <array>
#include <atomic>
#include <cmath>

/**
 * Compact chromatic tuner card (A4 = 440 Hz) matching tablet DAW styling.
 * Feed mono sample blocks from the audio callback via pushSamples() (lock-free,
 * allocation-free) and the 15 Hz UI timer runs YIN pitch estimation.
 */
class TunerCard : public juce::Component,
                  private juce::Timer
{
public:
    TunerCard()
    {
        ring.fill (0.0f);
        setSize (150, 36);
        startTimerHz (60);
    }

    ~TunerCard() override
    {
        stopTimer();
    }

    /** Real-time audio-thread safe sample ingestion (mono). */
    void pushSamples (const float* samples, int numSamples, double sampleRate) noexcept
    {
        if (samples == nullptr || numSamples <= 0)
            return;

        if (sampleRate > 0.0)
            currentSampleRate.store (sampleRate, std::memory_order_relaxed);

        uint32_t w = writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < numSamples; ++i)
        {
            ring[w & kRingMask] = samples[i];
            ++w;
        }
        writePos.store (w, std::memory_order_release);
    }

    void setFrequencyHz (double hz)
    {
        if (hz < 35.0 || hz > 2000.0)
        {
            noteName = "--";
            cents = 0.0;
            detectedHz = 0.0;
        }
        else
        {
            detectedHz = hz;
            const double midiFloat = 69.0 + 12.0 * std::log2 (hz / 440.0);
            const int midiRound = static_cast<int> (std::llround (midiFloat));
            cents = (midiFloat - midiRound) * 100.0;

            static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const int pc = ((midiRound % 12) + 12) % 12;
            const int oct = (midiRound / 12) - 1;
            noteName = juce::String (names[pc]) + juce::String (oct);
        }
        repaint();
    }

    double getDetectedHz() const noexcept { return detectedHz; }
    double getCents() const noexcept      { return cents; }
    const juce::String& getNoteName() const noexcept { return noteName; }

    /** Deterministic processing step (called by the 15 Hz UI timer or unit tests). */
    void processPendingSamples()
    {
        runPitchUpdate();
        displayCents = cents;
        inTuneGlow = (detectedHz > 0.0 && std::abs (cents) < 6.0) ? 1.0f : 0.0f;
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (b, 5.0f);
        const auto borderCol = TabLogicTheme::kWalnutEdge.interpolatedWith (juce::Colour (0xff46c77c), inTuneGlow * 0.85f);
        g.setColour (borderCol);
        g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.0f + inTuneGlow * 0.6f);

        const int topH = juce::jmax (16, getHeight() - 14);
        g.setColour (TabLogicTheme::kLcdText.interpolatedWith (juce::Colour (0xff66e09a), inTuneGlow * 0.7f));
        g.setFont (TabLogicTheme::lcdFont (13.5f));
        g.drawText (noteName, 7, 2, 44, topH, juce::Justification::centredLeft);

        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::lcdFont (10.0f));
        const auto hzStr = detectedHz > 0.0 ? (juce::String (detectedHz, 1) + " Hz") : "440 Hz";
        g.drawText (hzStr, 50, 2, getWidth() - 56, topH, juce::Justification::centredRight);

        // Cents meter bar with silky 60fps damped needle + in-tune center glow!
        auto meter = b.reduced (6.0f, 4.0f).removeFromBottom (7.0f);
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (meter, 3.0f);

        const float cx = meter.getCentreX();
        g.setColour (TabLogicTheme::kGridBar);
        g.drawVerticalLine (static_cast<int> (cx), meter.getY(), meter.getBottom());

        if (detectedHz > 0.0)
        {
            const float norm = juce::jlimit (-1.0f, 1.0f, static_cast<float> (displayCents / 50.0));
            const float px = cx + norm * (meter.getWidth() * 0.46f);
            const bool inTune = std::abs (displayCents) < 6.0;
            const auto needleCol = inTune ? juce::Colour (0xff46c77c) : TabLogicTheme::kAmberTape;
            if (inTuneGlow > 0.05f)
            {
                g.setColour (needleCol.withAlpha (0.28f * inTuneGlow));
                g.fillRoundedRectangle (px - 7.0f, meter.getY() - 2.0f, 14.0f, meter.getHeight() + 4.0f, 3.5f);
            }
            g.setColour (needleCol);
            g.fillRoundedRectangle (px - 3.0f, meter.getY() - 1.0f, 6.0f, meter.getHeight() + 2.0f, 2.0f);
        }
    }

private:
    static constexpr uint32_t kRingSize   = 4096;
    static constexpr uint32_t kRingMask   = kRingSize - 1;
    static constexpr int      kWindowSize = 2048;

    void timerCallback() override
    {
        // Smooth 60fps needle & in-tune lock glow physics!
        const double tgtCents = (detectedHz > 0.0) ? cents : 0.0;
        const float  tgtGlow  = (detectedHz > 0.0 && std::abs (cents) < 6.0) ? 1.0f : 0.0f;
        const bool animDirty  = (std::abs (tgtCents - displayCents) > 0.15 || std::abs (tgtGlow - inTuneGlow) > 0.01f);
        displayCents += (tgtCents - displayCents) * 0.28;
        inTuneGlow   += (tgtGlow  - inTuneGlow)   * 0.22f;
        if (animDirty && isVisible())
            repaint();

        // Run YIN DSP analysis at ~15 Hz (every 4th frame) so CPU stays whisper-light
        if ((++yinDivider & 3) != 0)
            return;
        runPitchUpdate();
    }

    void runPitchUpdate()
    {
        const double sr = currentSampleRate.load (std::memory_order_relaxed);
        if (sr <= 0.0)
            return;

        const uint32_t w = writePos.load (std::memory_order_acquire);
        if (w == lastProcessedWritePos)
        {
            // No new audio frames arrived; gently decay display after ~0.4s
            if (++staleTicks > 6 && detectedHz > 0.0)
                setFrequencyHz (0.0);
            return;
        }
        lastProcessedWritePos = w;
        staleTicks = 0;

        // Copy latest kWindowSize samples out of the ring buffer
        double energy = 0.0;
        const uint32_t start = w - static_cast<uint32_t> (kWindowSize);
        for (int i = 0; i < kWindowSize; ++i)
        {
            const float s = ring[(start + static_cast<uint32_t> (i)) & kRingMask];
            analysisBuf[static_cast<size_t> (i)] = s;
            energy += static_cast<double> (s) * static_cast<double> (s);
        }

        const double rms = std::sqrt (energy / static_cast<double> (kWindowSize));
        if (rms < 0.004) // ~ -48 dBFS noise gate
        {
            if (detectedHz > 0.0)
                setFrequencyHz (0.0);
            return;
        }

        const double hz = estimatePitchYin (sr);
        if (hz > 0.0)
        {
            // Light exponential smoothing when tracking the same pitch
            if (detectedHz > 0.0 && std::abs (hz - detectedHz) / detectedHz < 0.06)
                setFrequencyHz (detectedHz * 0.65 + hz * 0.35);
            else
                setFrequencyHz (hz);
        }
        else if (detectedHz > 0.0)
        {
            setFrequencyHz (0.0);
        }
    }

    double estimatePitchYin (double sampleRate) const
    {
        constexpr int halfN = kWindowSize / 2;
        const int minTau = juce::jmax (16, static_cast<int> (sampleRate / 1500.0));
        const int maxTau = juce::jmin (halfN - 2, static_cast<int> (sampleRate / 40.0));
        if (maxTau <= minTau)
            return 0.0;

        std::array<float, halfN> cmnd {};
        cmnd[0] = 1.0f;
        float runningSum = 0.0f;

        for (int tau = 1; tau <= maxTau; ++tau)
        {
            float diff = 0.0f;
            for (int j = 0; j < halfN; ++j)
            {
                const float d = analysisBuf[static_cast<size_t> (j)] - analysisBuf[static_cast<size_t> (j + tau)];
                diff += d * d;
            }
            runningSum += diff;
            cmnd[static_cast<size_t> (tau)] = (runningSum > 1e-9f) ? (diff * static_cast<float> (tau) / runningSum) : 1.0f;
        }

        // First local minimum below YIN threshold (0.15)
        constexpr float kThreshold = 0.15f;
        int bestTau = -1;
        for (int tau = minTau; tau < maxTau; ++tau)
        {
            if (cmnd[static_cast<size_t> (tau)] < kThreshold)
            {
                while (tau + 1 < maxTau && cmnd[static_cast<size_t> (tau + 1)] < cmnd[static_cast<size_t> (tau)])
                    ++tau;
                bestTau = tau;
                break;
            }
        }

        if (bestTau <= minTau || bestTau >= maxTau - 1)
            return 0.0;

        // Parabolic interpolation around bestTau for sub-cent precision
        const double y0 = cmnd[static_cast<size_t> (bestTau - 1)];
        const double y1 = cmnd[static_cast<size_t> (bestTau)];
        const double y2 = cmnd[static_cast<size_t> (bestTau + 1)];
        const double denom = 2.0 * (y0 - 2.0 * y1 + y2);
        const double delta = (std::abs (denom) > 1e-9) ? juce::jlimit (-0.5, 0.5, (y0 - y2) / denom) : 0.0;
        const double refinedTau = static_cast<double> (bestTau) + delta;

        return refinedTau > 0.0 ? (sampleRate / refinedTau) : 0.0;
    }

    std::array<float, kRingSize> ring {};
    std::array<float, kWindowSize> analysisBuf {};
    std::atomic<uint32_t> writePos { 0 };
    std::atomic<double> currentSampleRate { 48000.0 };
    uint32_t lastProcessedWritePos = 0;
    int staleTicks = 0;

    juce::String noteName = "--";
    double detectedHz = 0.0;
    double cents = 0.0;
    double displayCents = 0.0;
    float  inTuneGlow = 0.0f;
    int    yinDivider = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunerCard)
};
