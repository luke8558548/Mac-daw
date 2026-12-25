#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "ArrangementMarkers.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <vector>

namespace te = tracktion;

/**
 * Prosody Stage — 8-Band Parametric EQ (Real-Time Biquad DSP + Interactive Curve UI)
 * & Automatic Song Section Recognition for Backing Track Files.
 */
class Stage8BandEqPlugin : public te::Plugin
{
public:
    static constexpr int kNumBands = 8;
    static const char* getPluginName() { return "Prosody Stage 8-Band EQ"; }
    static inline const char* xmlTypeName = "prosodyStage8BandEq";

    enum class BandType { HighPass = 0, LowShelf, Peak, HighShelf, LowPass };

    struct BandParams
    {
        BandType type = BandType::Peak;
        float freqHz  = 1000.0f;
        float gainDb  = 0.0f;
        float q       = 1.2f;
        bool  enabled = true;
    };

    explicit Stage8BandEqPlugin (te::PluginCreationInfo info) : te::Plugin (info)
    {
        resetFlat();
    }

    ~Stage8BandEqPlugin() override { notifyListenersOfDeletion(); }

    juce::String getName() const override               { return getPluginName(); }
    juce::String getPluginType() override               { return xmlTypeName; }
    BusLayout getBusses() const override                { return {}; }
    bool needsConstantBufferSize() override             { return false; }
    bool takesAudioInput() override                     { return true; }
    bool takesMidiInput() override                      { return false; }
    bool isSynth() override                             { return false; }
    bool producesAudioWhenNoAudioInput() override       { return false; }
    double getTailLength() const override               { return 0.0; }
    int  getNumOutputChannelsGivenInputs (int n) override { return juce::jmin (2, n); }
    juce::String getSelectableDescription() override    { return getName(); }
    void restorePluginStateFromValueTree (const juce::ValueTree&) override {}

    void resetFlat()
    {
        static const BandParams kDefaults[kNumBands] = {
            { BandType::HighPass,   42.0f,  0.0f, 0.71f, false }, // 1: HPF
            { BandType::LowShelf,   95.0f,  0.0f, 0.75f, true  }, // 2: Sub / Low Shelf
            { BandType::Peak,      240.0f,  0.0f, 1.30f, true  }, // 3: Low-Mid (Mud)
            { BandType::Peak,      680.0f,  0.0f, 1.20f, true  }, // 4: Body / Mid
            { BandType::Peak,     1800.0f,  0.0f, 1.35f, true  }, // 5: Upper-Mid
            { BandType::Peak,     4200.0f,  0.0f, 1.25f, true  }, // 6: Presence
            { BandType::HighShelf,10000.0f, 0.0f, 0.75f, true  }, // 7: Air Shelf
            { BandType::LowPass,  18500.0f, 0.0f, 0.71f, false }  // 8: LPF
        };
        const juce::SpinLock::ScopedLockType sl (paramLock);
        for (int i = 0; i < kNumBands; ++i)
            bands[static_cast<size_t> (i)] = kDefaults[i];
        recalcAllCoeffsLocked();
    }

    void applyPreset (int presetId)
    {
        resetFlat();
        const juce::SpinLock::ScopedLockType sl (paramLock);
        if (presetId == 1) // Worship Clear Tracks
        {
            bands[0].enabled = true; bands[0].freqHz = 65.0f;
            bands[2].gainDb = -2.2f; bands[2].freqHz = 260.0f; bands[2].q = 1.4f;
            bands[4].gainDb = -1.5f; bands[4].freqHz = 2100.0f;
            bands[6].gainDb =  1.8f; bands[6].freqHz = 10500.0f;
        }
        else if (presetId == 2) // Vocal Pocket
        {
            bands[0].enabled = true; bands[0].freqHz = 55.0f;
            bands[2].gainDb = -1.5f; bands[2].freqHz = 280.0f;
            bands[4].gainDb = -2.8f; bands[4].freqHz = 2300.0f; bands[4].q = 1.5f;
            bands[5].gainDb = -1.5f; bands[5].freqHz = 4200.0f;
        }
        else if (presetId == 3) // Warm Analog
        {
            bands[1].gainDb =  2.0f; bands[1].freqHz = 100.0f;
            bands[5].gainDb = -1.8f; bands[5].freqHz = 4500.0f;
            bands[7].enabled = true; bands[7].freqHz = 14500.0f;
        }
        else if (presetId == 4) // Tight Sub-Cut (Live Room)
        {
            bands[0].enabled = true; bands[0].freqHz = 90.0f;
            bands[2].gainDb = -2.5f; bands[2].freqHz = 210.0f; bands[2].q = 1.6f;
            bands[5].gainDb =  1.2f; bands[5].freqHz = 3800.0f;
        }
        recalcAllCoeffsLocked();
    }

    BandParams getBand (int idx) const
    {
        const juce::SpinLock::ScopedLockType sl (paramLock);
        return bands[static_cast<size_t> (juce::jlimit (0, kNumBands - 1, idx))];
    }

    void setBand (int idx, const BandParams& bp)
    {
        if (idx < 0 || idx >= kNumBands) return;
        const juce::SpinLock::ScopedLockType sl (paramLock);
        auto b = bp;
        b.freqHz = juce::jlimit (20.0f, 20000.0f, b.freqHz);
        b.gainDb = juce::jlimit (-18.0f, 18.0f, b.gainDb);
        b.q      = juce::jlimit (0.35f, 8.0f, b.q);
        bands[static_cast<size_t> (idx)] = b;
        recalcBandLocked (idx);
    }

    void setBypassed (bool bypass) noexcept { bypassed.store (bypass, std::memory_order_relaxed); }
    bool isBypassed() const noexcept        { return bypassed.load (std::memory_order_relaxed); }

    double getMagnitudeDbAt (double freqHz) const
    {
        if (bypassed.load (std::memory_order_relaxed))
            return 0.0;

        const juce::SpinLock::ScopedLockType sl (paramLock);
        const double sr = currentSr > 8000.0 ? currentSr : 48000.0;
        const double w = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (15.0, sr * 0.49, freqHz) / sr;
        const double cw = std::cos (w);
        const double sw = std::sin (w);
        const double c2 = std::cos (2.0 * w);
        const double s2 = std::sin (2.0 * w);

        double totalMagSq = 1.0;
        for (int i = 0; i < kNumBands; ++i)
        {
            const auto& b = bands[static_cast<size_t> (i)];
            if (! b.enabled) continue;
            const auto& c = coeffs[static_cast<size_t> (i)];
            const double numRe = c.b0 + c.b1 * cw + c.b2 * c2;
            const double numIm = -c.b1 * sw - c.b2 * s2;
            const double denRe = 1.0 + c.a1 * cw + c.a2 * c2;
            const double denIm = -c.a1 * sw - c.a2 * s2;
            const double denSq = juce::jmax (1e-12, denRe * denRe + denIm * denIm);
            totalMagSq *= (numRe * numRe + numIm * numIm) / denSq;
        }
        return 10.0 * std::log10 (juce::jmax (1e-6, totalMagSq));
    }

    void initialise (const te::PluginInitialisationInfo& info) override
    {
        const juce::SpinLock::ScopedLockType sl (paramLock);
        currentSr = info.sampleRate > 8000.0 ? info.sampleRate : 48000.0;
        for (auto& st : states) st = {};
        recalcAllCoeffsLocked();
    }

    void deinitialise() override {}

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.destBuffer == nullptr || bypassed.load (std::memory_order_relaxed))
            return;

        const int numCh = juce::jmin (2, fc.destBuffer->getNumChannels());
        const int numS  = fc.bufferNumSamples;
        if (numCh <= 0 || numS <= 0) return;

        std::array<BiquadCoeffs, kNumBands> localC {};
        std::array<bool, kNumBands> localEn {};
        {
            const juce::SpinLock::ScopedLockType sl (paramLock);
            localC = coeffs;
            for (int i = 0; i < kNumBands; ++i)
                localEn[static_cast<size_t> (i)] = bands[static_cast<size_t> (i)].enabled;
        }

        for (int ch = 0; ch < numCh; ++ch)
        {
            float* dst = fc.destBuffer->getWritePointer (ch, fc.bufferStartSample);
            for (int b = 0; b < kNumBands; ++b)
            {
                if (! localEn[static_cast<size_t> (b)]) continue;
                const auto& c = localC[static_cast<size_t> (b)];
                auto& s = states[static_cast<size_t> (b * 2 + ch)];
                for (int i = 0; i < numS; ++i)
                {
                    const double x = static_cast<double> (dst[i]);
                    const double y = c.b0 * x + s.z1;
                    s.z1 = c.b1 * x - c.a1 * y + s.z2;
                    s.z2 = c.b2 * x - c.a2 * y;
                    dst[i] = static_cast<float> (y);
                }
            }
        }
    }

private:
    struct BiquadCoeffs { double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; };
    struct BiquadState  { double z1 = 0.0, z2 = 0.0; };

    void recalcAllCoeffsLocked()
    {
        for (int i = 0; i < kNumBands; ++i)
            recalcBandLocked (i);
    }

    void recalcBandLocked (int idx)
    {
        const auto& b = bands[static_cast<size_t> (idx)];
        auto& c = coeffs[static_cast<size_t> (idx)];
        const double sr = currentSr > 8000.0 ? currentSr : 48000.0;
        const double f0 = juce::jlimit (20.0, sr * 0.45, static_cast<double> (b.freqHz));
        const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / sr;
        const double cw = std::cos (w0);
        const double sw = std::sin (w0);
        const double Q  = juce::jlimit (0.35, 8.0, static_cast<double> (b.q));
        const double alpha = sw / (2.0 * Q);
        const double A  = std::pow (10.0, static_cast<double> (b.gainDb) / 40.0);

        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a0 = 1.0, a1 = 0.0, a2 = 0.0;
        if (b.type == BandType::HighPass)
        {
            b0 =  (1.0 + cw) * 0.5;
            b1 = -(1.0 + cw);
            b2 =  (1.0 + cw) * 0.5;
            a0 =   1.0 + alpha;
            a1 =  -2.0 * cw;
            a2 =   1.0 - alpha;
        }
        else if (b.type == BandType::LowPass)
        {
            b0 =  (1.0 - cw) * 0.5;
            b1 =   1.0 - cw;
            b2 =  (1.0 - cw) * 0.5;
            a0 =   1.0 + alpha;
            a1 =  -2.0 * cw;
            a2 =   1.0 - alpha;
        }
        else if (b.type == BandType::LowShelf)
        {
            const double sqA = std::sqrt (A);
            const double twoSqAAlpha = 2.0 * sqA * alpha;
            b0 = A * ((A + 1.0) - (A - 1.0) * cw + twoSqAAlpha);
            b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cw);
            b2 = A * ((A + 1.0) - (A - 1.0) * cw - twoSqAAlpha);
            a0 = (A + 1.0) + (A - 1.0) * cw + twoSqAAlpha;
            a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cw);
            a2 = (A + 1.0) + (A - 1.0) * cw - twoSqAAlpha;
        }
        else if (b.type == BandType::HighShelf)
        {
            const double sqA = std::sqrt (A);
            const double twoSqAAlpha = 2.0 * sqA * alpha;
            b0 = A * ((A + 1.0) + (A - 1.0) * cw + twoSqAAlpha);
            b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cw);
            b2 = A * ((A + 1.0) + (A - 1.0) * cw - twoSqAAlpha);
            a0 = (A + 1.0) - (A - 1.0) * cw + twoSqAAlpha;
            a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cw);
            a2 = (A + 1.0) - (A - 1.0) * cw - twoSqAAlpha;
        }
        else // Peak Bell
        {
            b0 = 1.0 + alpha * A;
            b1 = -2.0 * cw;
            b2 = 1.0 - alpha * A;
            a0 = 1.0 + alpha / A;
            a1 = -2.0 * cw;
            a2 = 1.0 - alpha / A;
        }

        const double invA0 = 1.0 / juce::jmax (1e-9, a0);
        c = { b0 * invA0, b1 * invA0, b2 * invA0, a1 * invA0, a2 * invA0 };
    }

    mutable juce::SpinLock paramLock;
    double currentSr = 48000.0;
    std::atomic<bool> bypassed { false };
    std::array<BandParams,   kNumBands>     bands {};
    std::array<BiquadCoeffs, kNumBands>     coeffs {};
    std::array<BiquadState,  kNumBands * 2> states {};
};

/**
 * Interactive Logic / Pro-Q-Style 8-Band Stage Parametric EQ Graph Component:
 *  - Drag any of the 8 color-coded nodes for Frequency & Gain
 *  - Scroll wheel over a node to adjust Q; Double-click to reset band; Right-click to toggle band!
 */
class Stage8BandEqView : public juce::Component,
                         private juce::Timer
{
public:
    explicit Stage8BandEqView (Stage8BandEqPlugin* eqPlugin = nullptr) : plugin (eqPlugin)
    {
        bypassBtn.setClickingTogglesState (true);
        bypassBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff276e57));
        bypassBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kPanelDark);
        bypassBtn.onClick = [this]
        {
            if (plugin != nullptr)
                plugin->setBypassed (bypassBtn.getToggleState());
            bypassBtn.setButtonText (bypassBtn.getToggleState() ? "Bypassed" : "EQ Active");
            startAnim();
        };
        addAndMakeVisible (bypassBtn);

        presetBox.addItem ("Preset: Flat",                 10);
        presetBox.addItem ("Preset: Worship Clear Tracks", 1);
        presetBox.addItem ("Preset: Vocal Pocket",         2);
        presetBox.addItem ("Preset: Warm Analog",          3);
        presetBox.addItem ("Preset: Tight Live Sub-Cut",   4);
        presetBox.setSelectedId (10, juce::dontSendNotification);
        presetBox.onChange = [this]
        {
            if (plugin == nullptr) return;
            const int id = presetBox.getSelectedId();
            if (id == 10) plugin->resetFlat();
            else          plugin->applyPreset (id);
            startAnim();
        };
        addAndMakeVisible (presetBox);

        resetBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        resetBtn.onClick = [this]
        {
            if (plugin != nullptr) plugin->resetFlat();
            presetBox.setSelectedId (10, juce::dontSendNotification);
            startAnim();
        };
        addAndMakeVisible (resetBtn);

        infoLabel.setFont (TabLogicTheme::lcdFont (9.8f));
        infoLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        infoLabel.setJustificationType (juce::Justification::centredRight);
        infoLabel.setText ("Drag nodes 1-8 (Freq/Gain)  |  Wheel: Q  |  Dbl-Click: Reset", juce::dontSendNotification);
        addAndMakeVisible (infoLabel);
        snapDisplayToPlugin();
    }

    ~Stage8BandEqView() override { stopTimer(); }

    void setEqPlugin (Stage8BandEqPlugin* p) { setPlugin (p); }
    void setPlugin (Stage8BandEqPlugin* p)
    {
        plugin = p;
        if (plugin != nullptr)
        {
            bypassBtn.setToggleState (plugin->isBypassed(), juce::dontSendNotification);
            bypassBtn.setButtonText (plugin->isBypassed() ? "Bypassed" : "EQ Active");
            snapDisplayToPlugin();
        }
        repaint();
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (8, 6);
        auto top = b.removeFromTop (24);
        top.removeFromLeft (130); // "8-BAND STAGE EQ" title
        bypassBtn.setBounds (top.removeFromLeft (74)); top.removeFromLeft (6);
        presetBox.setBounds (top.removeFromLeft (188)); top.removeFromLeft (6);
        resetBtn.setBounds  (top.removeFromLeft (56)); top.removeFromLeft (8);
        infoLabel.setBounds (top);
        graphBounds = b.withTrimmedTop (6);
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        TabLogicTheme::fillConsoleCard (g, b, 8.0f);

        auto titleR = getLocalBounds().reduced (10, 6).removeFromTop (24).removeFromLeft (128);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (10.5f, true));
        g.drawText ("8-BAND STAGE EQ", titleR, juce::Justification::centredLeft);

        auto gb = graphBounds.toFloat();
        g.setColour (juce::Colour (0xff0c1210));
        g.fillRoundedRectangle (gb, 6.0f);
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.75f));
        g.drawRoundedRectangle (gb, 6.0f, 1.0f);

        // Logarithmic frequency grid (50, 100, 200, 500, 1k, 2k, 5k, 10k)
        static constexpr double kFreqTicks[8] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
        static const char*      kFreqLbls[8]  = { "50", "100", "200", "500", "1k", "2k", "5k", "10k" };
        for (int i = 0; i < 8; ++i)
        {
            const float x = freqToX (kFreqTicks[i], gb);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.28f));
            g.drawVerticalLine (static_cast<int> (x), gb.getY() + 2.0f, gb.getBottom() - 14.0f);
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.55f));
            g.setFont (TabLogicTheme::lcdFont (8.0f));
            g.drawText (kFreqLbls[i], static_cast<int> (x) - 14, static_cast<int> (gb.getBottom()) - 14, 28, 12, juce::Justification::centred);
        }

        // dB horizontal lines (+12, +6, 0, -6, -12)
        for (int db : { 12, 6, 0, -6, -12 })
        {
            const float y = dbToY (static_cast<double> (db), gb);
            g.setColour (db == 0 ? TabLogicTheme::kAmberTape.withAlpha (0.35f) : TabLogicTheme::kWalnutEdge.withAlpha (0.22f));
            g.drawHorizontalLine (static_cast<int> (y), gb.getX() + 4.0f, gb.getRight() - 4.0f);
        }

        if (plugin != nullptr)
        {
            // Smooth 60fps Morphed 8-Band Frequency Response Curve (Pro-Q 4 style!)
            juce::Path curve, fill;
            const float zeroY = dbToY (0.0, gb);
            const int steps = 160;
            const float activeScale = 1.0f - animBypassMix;
            for (int s = 0; s <= steps; ++s)
            {
                const float frac = static_cast<float> (s) / static_cast<float> (steps);
                const float x = gb.getX() + 4.0f + frac * (gb.getWidth() - 8.0f);
                const double fHz = xToFreq (x, gb);
                const double rawMag = juce::jlimit (-18.0, 18.0, plugin->getMagnitudeDbAt (fHz));
                const double mag = rawMag * static_cast<double> (activeScale);
                const float y = dbToY (mag, gb);
                if (s == 0)
                {
                    curve.startNewSubPath (x, y);
                    fill.startNewSubPath (x, zeroY);
                    fill.lineTo (x, y);
                }
                else
                {
                    curve.lineTo (x, y);
                    fill.lineTo (x, y);
                }
            }
            fill.lineTo (gb.getRight() - 4.0f, zeroY);
            fill.closeSubPath();

            const auto fillCol = juce::Colour (0xff36c9b8).interpolatedWith (TabLogicTheme::kMutedCream, animBypassMix);
            const auto lineCol = TabLogicTheme::kAmberTape.interpolatedWith (TabLogicTheme::kMutedCream.withAlpha (0.45f), animBypassMix);
            g.setColour (fillCol.withAlpha (0.18f));
            g.fillPath (fill);
            g.setColour (lineCol);
            g.strokePath (curve, juce::PathStrokeType (2.1f));

            // 8 Smoothly Animated Draggable Band Nodes with Hover/Active Halos & 0 dB Unity Flash!
            static const juce::Colour kBandCols[Stage8BandEqPlugin::kNumBands] = {
                juce::Colour (0xffd96357), juce::Colour (0xffe08b3e), juce::Colour (0xffd8b84b), juce::Colour (0xff46c77c),
                juce::Colour (0xff36c9b8), juce::Colour (0xff46b5d8), juce::Colour (0xff8a7cf2), juce::Colour (0xffc966b8)
            };
            const double nowMs = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < Stage8BandEqPlugin::kNumBands; ++i)
            {
                const auto bp = plugin->getBand (i);
                const float nx = freqToX (dispFreq[static_cast<size_t> (i)], gb);
                const float ny = (bp.type == Stage8BandEqPlugin::BandType::HighPass
                                  || bp.type == Stage8BandEqPlugin::BandType::LowPass)
                                     ? dbToY (0.0, gb)
                                     : dbToY (dispGain[static_cast<size_t> (i)] * activeScale, gb);
                const bool active  = (i == draggedBand);
                const bool hovered = (i == hoveredBand);
                const float haloBoost = active ? 5.5f : (hovered ? 3.5f : 1.8f);
                const float r = active ? 9.5f : (hovered ? 8.5f : 7.5f);
                const auto col = bp.enabled ? kBandCols[i] : TabLogicTheme::kMutedCream.withAlpha (0.35f);

                g.setColour (col.withAlpha (active ? 0.36f : (hovered ? 0.28f : 0.16f)));
                g.fillEllipse (nx - r - haloBoost, ny - r - haloBoost, (r + haloBoost) * 2.0f, (r + haloBoost) * 2.0f);

                // Tactile gold unity detent ring flash when snapping to 0.0 dB!
                if (i == unityFlashBand && (nowMs - unityFlashMs) < 260.0)
                {
                    const float t = static_cast<float> ((nowMs - unityFlashMs) / 260.0);
                    const float rr = r + 3.0f + t * 10.0f;
                    g.setColour (TabLogicTheme::kLcdText.withAlpha ((1.0f - t) * 0.85f));
                    g.drawEllipse (nx - rr, ny - rr, rr * 2.0f, rr * 2.0f, 1.5f);
                }

                g.setColour (col);
                g.fillEllipse (nx - r, ny - r, r * 2.0f, r * 2.0f);
                if (active || hovered)
                {
                    g.setColour (TabLogicTheme::kLcdText.withAlpha (0.85f));
                    g.drawEllipse (nx - r, ny - r, r * 2.0f, r * 2.0f, 1.2f);
                }
                g.setColour (TabLogicTheme::kForestBg.darker (0.4f));
                g.setFont (TabLogicTheme::lcdFont (8.2f));
                g.drawText (juce::String (i + 1), static_cast<int> (nx - r), static_cast<int> (ny - r),
                            static_cast<int> (r * 2.0f), static_cast<int> (r * 2.0f), juce::Justification::centred);
            }
        }
        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = findBandAt (e.position);
        if (h != hoveredBand) { hoveredBand = h; repaint(); }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (hoveredBand != -1) { hoveredBand = -1; repaint(); }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (plugin == nullptr) return;
        draggedBand = findBandAt (e.position);
        if (draggedBand >= 0)
        {
            if (e.mods.isPopupMenu())
            {
                auto bp = plugin->getBand (draggedBand);
                bp.enabled = ! bp.enabled;
                plugin->setBand (draggedBand, bp);
                updateBandReadout (draggedBand);
                draggedBand = -1;
                repaint();
                return;
            }
            auto bp = plugin->getBand (draggedBand);
            if (! bp.enabled) { bp.enabled = true; plugin->setBand (draggedBand, bp); }
            updateBandReadout (draggedBand);
            repaint();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (plugin == nullptr || draggedBand < 0) return;
        auto gb = graphBounds.toFloat();
        auto bp = plugin->getBand (draggedBand);
        const float prevGain = bp.gainDb;
        bp.enabled = true;
        bp.freqHz = static_cast<float> (xToFreq (e.position.x, gb));
        if (bp.type != Stage8BandEqPlugin::BandType::HighPass && bp.type != Stage8BandEqPlugin::BandType::LowPass)
        {
            bp.gainDb = static_cast<float> (TabLogicFaderDetent::applyUnityDetent (yToDb (e.position.y, gb), e.mods.isShiftDown()));
            if (bp.gainDb == 0.0f && std::abs (prevGain) > 0.01f)
            {
                unityFlashBand = draggedBand;
                unityFlashMs = juce::Time::getMillisecondCounterHiRes();
                startAnim();
            }
        }
        plugin->setBand (draggedBand, bp);
        dispFreq[static_cast<size_t> (draggedBand)] = bp.freqHz;
        dispGain[static_cast<size_t> (draggedBand)] = bp.gainDb;
        updateBandReadout (draggedBand);
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { draggedBand = -1; repaint(); }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (plugin == nullptr) return;
        const int idx = findBandAt (e.position);
        if (idx >= 0)
        {
            auto bp = plugin->getBand (idx);
            bp.gainDb = 0.0f;
            if (bp.type == Stage8BandEqPlugin::BandType::HighPass || bp.type == Stage8BandEqPlugin::BandType::LowPass)
                bp.enabled = false;
            plugin->setBand (idx, bp);
            unityFlashBand = idx;
            unityFlashMs = juce::Time::getMillisecondCounterHiRes();
            updateBandReadout (idx);
            startAnim();
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (plugin == nullptr) return;
        const int idx = findBandAt (e.position);
        if (idx >= 0)
        {
            auto bp = plugin->getBand (idx);
            bp.q = juce::jlimit (0.35f, 8.0f, bp.q * (1.0f + wheel.deltaY * 0.6f));
            plugin->setBand (idx, bp);
            updateBandReadout (idx);
            repaint();
        }
    }

private:
    static float freqToX (double freqHz, juce::Rectangle<float> gb)
    {
        const double norm = std::log (juce::jlimit (20.0, 20000.0, freqHz) / 20.0) / std::log (1000.0);
        return gb.getX() + 8.0f + static_cast<float> (norm) * (gb.getWidth() - 16.0f);
    }

    static double xToFreq (float x, juce::Rectangle<float> gb)
    {
        const double norm = juce::jlimit (0.0, 1.0, static_cast<double> (x - (gb.getX() + 8.0f)) / juce::jmax (10.0, static_cast<double> (gb.getWidth() - 16.0f)));
        return 20.0 * std::pow (1000.0, norm);
    }

    static float dbToY (double db, juce::Rectangle<float> gb)
    {
        const double norm = (juce::jlimit (-18.0, 18.0, db) + 18.0) / 36.0;
        return (gb.getBottom() - 18.0f) - static_cast<float> (norm) * (gb.getHeight() - 24.0f);
    }

    static double yToDb (float y, juce::Rectangle<float> gb)
    {
        const double norm = ((gb.getBottom() - 18.0f) - y) / juce::jmax (10.0, static_cast<double> (gb.getHeight() - 24.0f));
        return juce::jlimit (-18.0, 18.0, norm * 36.0 - 18.0);
    }

    int findBandAt (juce::Point<float> p) const
    {
        if (plugin == nullptr) return -1;
        auto gb = graphBounds.toFloat();
        int best = -1;
        float bestD = 18.0f;
        for (int i = 0; i < Stage8BandEqPlugin::kNumBands; ++i)
        {
            const auto bp = plugin->getBand (i);
            const float nx = freqToX (bp.freqHz, gb);
            const float ny = (bp.type == Stage8BandEqPlugin::BandType::HighPass
                              || bp.type == Stage8BandEqPlugin::BandType::LowPass)
                                 ? dbToY (0.0, gb)
                                 : dbToY (bp.gainDb, gb);
            const float d = p.getDistanceFrom ({ nx, ny });
            if (d < bestD) { bestD = d; best = i; }
        }
        return best;
    }

    void updateBandReadout (int idx)
    {
        if (plugin == nullptr || idx < 0) return;
        const auto bp = plugin->getBand (idx);
        const juce::String fTxt = bp.freqHz >= 1000.0f ? (juce::String (bp.freqHz / 1000.0f, 2) + " kHz")
                                                       : (juce::String (juce::roundToInt (bp.freqHz)) + " Hz");
        infoLabel.setText ("Band " + juce::String (idx + 1) + ": " + fTxt
                           + "   " + (bp.gainDb >= 0.05f ? "+" : "") + juce::String (bp.gainDb, 1) + " dB"
                           + "   Q " + juce::String (bp.q, 2) + (bp.enabled ? "" : " (OFF)"),
                           juce::dontSendNotification);
    }

    void startAnim()
    {
        if (! isTimerRunning()) startTimerHz (60);
        repaint();
    }

    void snapDisplayToPlugin()
    {
        if (plugin == nullptr) return;
        for (int i = 0; i < Stage8BandEqPlugin::kNumBands; ++i)
        {
            const auto bp = plugin->getBand (i);
            dispFreq[static_cast<size_t> (i)] = bp.freqHz;
            dispGain[static_cast<size_t> (i)] = bp.gainDb;
        }
        animBypassMix = plugin->isBypassed() ? 1.0f : 0.0f;
    }

    void timerCallback() override
    {
        if (plugin == nullptr) { stopTimer(); return; }
        bool moving = false;
        const float tgtByp = plugin->isBypassed() ? 1.0f : 0.0f;
        if (std::abs (tgtByp - animBypassMix) > 0.005f)
        {
            animBypassMix += (tgtByp - animBypassMix) * 0.28f;
            moving = true;
        }
        else animBypassMix = tgtByp;

        for (int i = 0; i < Stage8BandEqPlugin::kNumBands; ++i)
        {
            const auto bp = plugin->getBand (i);
            auto& df = dispFreq[static_cast<size_t> (i)];
            auto& dg = dispGain[static_cast<size_t> (i)];
            if (std::abs (bp.freqHz - df) > 0.8f) { df += (bp.freqHz - df) * 0.30f; moving = true; } else df = bp.freqHz;
            if (std::abs (bp.gainDb - dg) > 0.02f) { dg += (bp.gainDb - dg) * 0.30f; moving = true; } else dg = bp.gainDb;
        }
        if ((juce::Time::getMillisecondCounterHiRes() - unityFlashMs) < 280.0)
            moving = true;

        repaint();
        if (! moving) stopTimer();
    }

    Stage8BandEqPlugin* plugin = nullptr;
    int draggedBand = -1;
    int hoveredBand = -1;
    int unityFlashBand = -1;
    double unityFlashMs = -1000.0;
    float animBypassMix = 0.0f;
    std::array<float, Stage8BandEqPlugin::kNumBands> dispFreq { 42, 95, 240, 680, 1800, 4200, 10000, 18500 };
    std::array<float, Stage8BandEqPlugin::kNumBands> dispGain { 0, 0, 0, 0, 0, 0, 0, 0 };
    juce::TextButton bypassBtn { "EQ Active" };
    juce::ComboBox   presetBox;
    juce::TextButton resetBtn  { "Reset" };
    juce::Label      infoLabel;
    juce::Rectangle<int> graphBounds;
};

/**
 * Automatic Song Section Recognition for Backing Track Stems:
 *  Analyzes combined bar-by-bar RMS energy dynamics across loaded WAV/MP3/AIFF stems
 *  (ignoring Click/Guide stems) and generates musical ArrangementMarkers
 *  (Intro, Verse 1, Chorus 1, Verse 2, Chorus 2, Bridge, Chorus 3, Outro) on bar boundaries!
 */
namespace StageSectionDetector
{
    inline std::vector<ArrangementMarkers::Marker> detectSectionsFromFiles (
        const juce::Array<juce::File>& files,
        double bpm)
    {
        std::vector<ArrangementMarkers::Marker> out;
        if (files.isEmpty()) return out;

        const double safeBpm = juce::jlimit (40.0, 220.0, bpm);
        const double secPerBar = 4.0 * (60.0 / safeBpm);

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        // Pick musical stems first (skip click/guide/cue tracks when measuring musical energy!)
        juce::Array<juce::File> musical;
        for (const auto& f : files)
        {
            const auto lo = f.getFileNameWithoutExtension().toLowerCase();
            if (! lo.contains ("click") && ! lo.contains ("guide") && ! lo.contains ("cue") && ! lo.contains ("metro"))
                musical.add (f);
        }
        if (musical.isEmpty())
            musical = files;

        // Compute combined bar-by-bar RMS energy across up to 4 stems (fast & accurate!)
        std::vector<float> barRms;
        const int stemsToScan = juce::jmin (4, musical.size());
        for (int s = 0; s < stemsToScan; ++s)
        {
            auto reader = std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (musical[s]));
            if (reader == nullptr || reader->sampleRate < 8000.0 || reader->lengthInSamples <= 0)
                continue;

            const double sr = reader->sampleRate;
            const int sampsPerBar = juce::jmax (256, static_cast<int> (std::round (secPerBar * sr)));
            const int totalBars = juce::jlimit (1, 256, static_cast<int> (std::ceil (static_cast<double> (reader->lengthInSamples) / static_cast<double> (sampsPerBar))));
            if (static_cast<int> (barRms.size()) < totalBars)
                barRms.resize (static_cast<size_t> (totalBars), 0.0f);

            juce::AudioBuffer<float> tmp (juce::jmin (2, static_cast<int> (reader->numChannels)), sampsPerBar);
            for (int b = 0; b < totalBars; ++b)
            {
                const int64_t pos = static_cast<int64_t> (b) * sampsPerBar;
                const int n = static_cast<int> (juce::jmin<int64_t> (sampsPerBar, reader->lengthInSamples - pos));
                if (n <= 0) break;
                reader->read (&tmp, 0, n, pos, true, tmp.getNumChannels() > 1);
                float rms = 0.0f;
                for (int ch = 0; ch < tmp.getNumChannels(); ++ch)
                    rms += tmp.getRMSLevel (ch, 0, n);
                barRms[static_cast<size_t> (b)] += rms / static_cast<float> (tmp.getNumChannels());
            }
        }

        const int totalBars = static_cast<int> (barRms.size());
        if (totalBars < 4)
        {
            out.push_back ({ "Intro", 1, juce::jmax (4, totalBars), "#46b5d8", 1.0, static_cast<double> (juce::jmax (4, totalBars)) });
            return out;
        }

        // Normalize energy & measure 4-bar phrase blocks to find structural transitions
        float maxE = 1e-5f;
        for (float v : barRms) maxE = juce::jmax (maxE, v);
        for (float& v : barRms) v /= maxE;

        const int blockBars = (totalBars >= 32) ? 8 : 4;
        std::vector<int> cuts = { 0 };
        float prevBlockE = 0.0f;
        auto blockEnergy = [&] (int startBar, int len)
        {
            float sum = 0.0f; int cnt = 0;
            for (int i = startBar; i < juce::jmin (totalBars, startBar + len); ++i) { sum += barRms[static_cast<size_t> (i)]; ++cnt; }
            return cnt > 0 ? (sum / static_cast<float> (cnt)) : 0.0f;
        };

        prevBlockE = blockEnergy (0, 4);
        for (int b = 4; b < totalBars - 3; b += 4)
        {
            const float curE = blockEnergy (b, 4);
            const int sinceLast = b - cuts.back();
            const bool energyJump = std::abs (curE - prevBlockE) > 0.16f;
            if ((energyJump && sinceLast >= 4) || sinceLast >= blockBars * 2)
            {
                cuts.push_back (b);
                prevBlockE = curE;
            }
            else
            {
                prevBlockE = prevBlockE * 0.65f + curE * 0.35f;
            }
            if (cuts.size() >= 8) break;
        }

        // Label sections musically based on relative position & energy tier!
        static const char* kColIntro  = "#46b5d8";
        static const char* kColVerse  = "#46c77c";
        static const char* kColChorus = "#e08b3e";
        static const char* kColBridge = "#9b66e0";
        static const char* kColOutro  = "#5c7a8a";

        int verseNum = 0, chorusNum = 0;
        for (size_t i = 0; i < cuts.size(); ++i)
        {
            const int sBar = cuts[i];
            const int eBar = (i + 1 < cuts.size()) ? cuts[i + 1] : totalBars;
            const int len  = juce::jmax (4, eBar - sBar);
            const float e  = blockEnergy (sBar, len);

            juce::String name;
            juce::String col;
            if (i == 0 && e < 0.58f)
            {
                name = "Intro"; col = kColIntro;
            }
            else if (i + 1 == cuts.size() && cuts.size() >= 3 && e < 0.55f)
            {
                name = "Outro"; col = kColOutro;
            }
            else if (e >= 0.64f)
            {
                ++chorusNum;
                name = "Chorus " + juce::String (chorusNum);
                col = kColChorus;
            }
            else if (chorusNum >= 2 && i + 2 >= cuts.size())
            {
                name = "Bridge"; col = kColBridge;
            }
            else
            {
                ++verseNum;
                name = "Verse " + juce::String (verseNum);
                col = kColVerse;
            }
            out.push_back ({ name, sBar + 1, len, col, static_cast<double> (sBar + 1), static_cast<double> (len) });
        }
        return out;
    }
}
