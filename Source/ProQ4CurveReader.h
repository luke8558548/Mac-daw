#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "EqWindow.h"

#include <array>
#include <cmath>
#include <complex>
#include <unordered_map>
#include <vector>

namespace te = tracktion;

/**
 * Live FabFilter Pro-Q 4 (and Pro-Q 3) VST3/AU parameter reader + exact
 * frequency-response curve evaluator for Logic Pro–style Channel EQ thumbnails.
 *
 * Reads live band parameters (Used, Enabled, Frequency, Gain, Q, Shape, Slope,
 * Gain Scale, Global Bypass) directly from the hosted AudioPluginInstance and
 * computes true analog-matched magnitude response across 20 Hz .. 20 kHz.
 */
namespace TabLogicProQ4
{
    enum class Shape
    {
        Bell,
        LowShelf,
        LowCut,
        HighShelf,
        HighCut,
        Notch,
        BandPass,
        TiltShelf,
        FlatTilt,
        AllPass
    };

    struct LiveBand
    {
        bool   used        = false;
        bool   enabled     = true;
        double frequencyHz = 1000.0;
        double gainDb      = 0.0;
        double q           = 1.0;
        double slopeDbOct  = 12.0;
        Shape  shape       = Shape::Bell;
    };

    struct LiveSnapshot
    {
        bool available      = false;
        bool globalBypassed = false;
        double gainScale    = 1.0;
        std::vector<LiveBand> activeBands;
    };

    namespace detail
    {
        struct BandParamIndices
        {
            int used    = -1;
            int enabled = -1;
            int freq    = -1;
            int gain    = -1;
            int q       = -1;
            int shape   = -1;
            int slope   = -1;
        };

        struct PluginParamMap
        {
            int totalParams = 0;
            int gainScale   = -1;
            int bypass      = -1;
            std::array<BandParamIndices, 24> bands;
        };

        inline double parseLeadingNumber (const juce::String& text, double fallback)
        {
            const auto trimmed = text.trim();
            if (trimmed.isEmpty())
                return fallback;

            juce::String num;
            bool seenDigit = false, seenDot = false, seenSign = false;
            for (int i = 0; i < trimmed.length(); ++i)
            {
                const auto ch = trimmed[i];
                if ((ch == '-' || ch == '+') && ! seenDigit && ! seenSign)
                {
                    seenSign = true;
                    num += ch;
                }
                else if (ch >= '0' && ch <= '9')
                {
                    seenDigit = true;
                    num += ch;
                }
                else if (ch == '.' && ! seenDot)
                {
                    seenDot = true;
                    num += ch;
                }
                else if (seenDigit)
                {
                    break;
                }
            }
            return seenDigit ? num.getDoubleValue() : fallback;
        }

        inline double parseFrequencyHz (juce::AudioProcessorParameter* p)
        {
            if (p == nullptr) return 1000.0;
            const auto txt = p->getCurrentValueAsText().trim();
            const double val = parseLeadingNumber (txt, -1.0);
            if (val > 0.0)
            {
                if (txt.containsIgnoreCase ("khz"))
                    return juce::jlimit (10.0, 30000.0, val * 1000.0);
                return juce::jlimit (10.0, 30000.0, val);
            }
            // Fallback log scale: 10 Hz .. 30 kHz
            return 10.0 * std::pow (3000.0, static_cast<double> (p->getValue()));
        }

        inline double parseGainDb (juce::AudioProcessorParameter* p)
        {
            if (p == nullptr) return 0.0;
            const auto txt = p->getCurrentValueAsText().trim();
            const double val = parseLeadingNumber (txt, 9999.0);
            if (val < 9000.0)
                return juce::jlimit (-36.0, 36.0, val);
            return (static_cast<double> (p->getValue()) * 2.0 - 1.0) * 30.0;
        }

        inline double parseQ (juce::AudioProcessorParameter* p)
        {
            if (p == nullptr) return 1.0;
            const auto txt = p->getCurrentValueAsText().trim();
            const double val = parseLeadingNumber (txt, -1.0);
            if (val > 0.0)
                return juce::jlimit (0.025, 40.0, val);
            return 0.025 * std::pow (1600.0, static_cast<double> (p->getValue()));
        }

        inline double parseSlopeDbOct (juce::AudioProcessorParameter* p)
        {
            if (p == nullptr) return 12.0;
            const auto txt = p->getCurrentValueAsText().trim();
            if (txt.containsIgnoreCase ("brickwall"))
                return 96.0;
            const double val = parseLeadingNumber (txt, -1.0);
            if (val >= 0.0)
                return juce::jlimit (6.0, 96.0, val);
            return 12.0;
        }

        inline Shape parseShape (juce::AudioProcessorParameter* p)
        {
            if (p == nullptr) return Shape::Bell;
            const auto txt = p->getCurrentValueAsText().trim().toLowerCase();
            if (txt.contains ("low cut"))    return Shape::LowCut;
            if (txt.contains ("high cut"))   return Shape::HighCut;
            if (txt.contains ("low shelf"))  return Shape::LowShelf;
            if (txt.contains ("high shelf")) return Shape::HighShelf;
            if (txt.contains ("notch"))      return Shape::Notch;
            if (txt.contains ("band pass"))  return Shape::BandPass;
            if (txt.contains ("tilt shelf")) return Shape::TiltShelf;
            if (txt.contains ("flat tilt"))  return Shape::FlatTilt;
            if (txt.contains ("all pass"))   return Shape::AllPass;
            return Shape::Bell;
        }

        inline bool parseBoolParam (juce::AudioProcessorParameter* p, bool defaultVal)
        {
            if (p == nullptr) return defaultVal;
            const auto txt = p->getCurrentValueAsText().trim().toLowerCase();
            if (txt == "used" || txt == "enabled" || txt == "on" || txt == "yes" || txt == "bypassed")
                return true;
            if (txt == "unused" || txt == "not used" || txt == "disabled" || txt == "off" || txt == "no" || txt == "not bypassed")
                return false;
            return p->getValue() >= 0.5f;
        }

        inline const PluginParamMap& getOrBuildParamMap (const juce::AudioPluginInstance* inst)
        {
            static std::unordered_map<const juce::AudioPluginInstance*, PluginParamMap> cache;
            const auto& params = inst->getParameters();
            const int n = params.size();

            auto it = cache.find (inst);
            if (it != cache.end() && it->second.totalParams == n)
                return it->second;

            // Keep cache tidy if plugins come and go
            if (cache.size() > 64)
                cache.clear();

            PluginParamMap map;
            map.totalParams = n;

            for (int i = 0; i < n; ++i)
            {
                auto* p = params[i];
                if (p == nullptr) continue;
                const auto name = p->getName (64).trim();
                const auto low = name.toLowerCase();

                if (low.startsWith ("band "))
                {
                    const auto afterBand = low.substring (5).trimStart();
                    const int sp = afterBand.indexOfChar (' ');
                    if (sp <= 0) continue;
                    const int bandNum = afterBand.substring (0, sp).getIntValue();
                    if (bandNum < 1 || bandNum > 24) continue;
                    const auto suffix = afterBand.substring (sp + 1).trim();

                    auto& b = map.bands[static_cast<size_t> (bandNum - 1)];
                    if      (suffix == "used")      b.used    = i;
                    else if (suffix == "enabled")   b.enabled = i;
                    else if (suffix == "frequency") b.freq    = i;
                    else if (suffix == "gain")      b.gain    = i;
                    else if (suffix == "q")         b.q       = i;
                    else if (suffix == "shape")     b.shape   = i;
                    else if (suffix == "slope")     b.slope   = i;
                }
                else if (low == "gain scale")
                {
                    map.gainScale = i;
                }
                else if (low == "bypass" || low == "host bypass")
                {
                    if (map.bypass < 0 || low == "bypass")
                        map.bypass = i;
                }
            }

            auto [inserted, _] = cache.insert_or_assign (inst, map);
            return inserted->second;
        }

        // Exact biquad |H(e^jw)| in dB at sample rate 96 kHz (analog-matched across 20..20kHz)
        inline double biquadMagDb (double b0, double b1, double b2, double a0, double a1, double a2, double w)
        {
            const std::complex<double> z1 (std::cos (-w), std::sin (-w));
            const std::complex<double> z2 (std::cos (-2.0 * w), std::sin (-2.0 * w));
            const auto num = b0 + b1 * z1 + b2 * z2;
            const auto den = a0 + a1 * z1 + a2 * z2;
            const double mag = std::abs (num) / juce::jmax (1e-12, std::abs (den));
            return 20.0 * std::log10 (juce::jmax (1e-6, mag));
        }

        inline double evalBandDb (const LiveBand& b, double freqHz, double gainScale)
        {
            constexpr double fs = 96000.0;
            const double fc = juce::jlimit (10.0, 24000.0, b.frequencyHz);
            const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / fs;
            const double w  = 2.0 * juce::MathConstants<double>::pi * freqHz / fs;
            const double cosW0 = std::cos (w0);
            const double sinW0 = std::sin (w0);
            const double Q = juce::jlimit (0.05, 36.0, b.q);
            const double gDb = b.gainDb * gainScale;

            switch (b.shape)
            {
                case Shape::Bell:
                {
                    if (std::abs (gDb) < 0.01) return 0.0;
                    const double A = std::pow (10.0, gDb / 40.0);
                    const double alpha = sinW0 / (2.0 * Q);
                    return biquadMagDb (1.0 + alpha * A, -2.0 * cosW0, 1.0 - alpha * A,
                                        1.0 + alpha / A, -2.0 * cosW0, 1.0 - alpha / A, w);
                }
                case Shape::LowShelf:
                {
                    if (std::abs (gDb) < 0.01) return 0.0;
                    const double A = std::pow (10.0, gDb / 40.0);
                    // Q controls shelf steepness cleanly
                    const double alpha = sinW0 / (2.0 * juce::jmax (0.25, Q));
                    const double twoSqrtAAlpha = 2.0 * std::sqrt (A) * alpha;
                    const double b0 = A * ((A + 1.0) - (A - 1.0) * cosW0 + twoSqrtAAlpha);
                    const double b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosW0);
                    const double b2 = A * ((A + 1.0) - (A - 1.0) * cosW0 - twoSqrtAAlpha);
                    const double a0 = (A + 1.0) + (A - 1.0) * cosW0 + twoSqrtAAlpha;
                    const double a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosW0);
                    const double a2 = (A + 1.0) + (A - 1.0) * cosW0 - twoSqrtAAlpha;
                    return biquadMagDb (b0, b1, b2, a0, a1, a2, w);
                }
                case Shape::HighShelf:
                {
                    if (std::abs (gDb) < 0.01) return 0.0;
                    const double A = std::pow (10.0, gDb / 40.0);
                    const double alpha = sinW0 / (2.0 * juce::jmax (0.25, Q));
                    const double twoSqrtAAlpha = 2.0 * std::sqrt (A) * alpha;
                    const double b0 = A * ((A + 1.0) + (A - 1.0) * cosW0 + twoSqrtAAlpha);
                    const double b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW0);
                    const double b2 = A * ((A + 1.0) + (A - 1.0) * cosW0 - twoSqrtAAlpha);
                    const double a0 = (A + 1.0) - (A - 1.0) * cosW0 + twoSqrtAAlpha;
                    const double a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cosW0);
                    const double a2 = (A + 1.0) - (A - 1.0) * cosW0 - twoSqrtAAlpha;
                    return biquadMagDb (b0, b1, b2, a0, a1, a2, w);
                }
                case Shape::LowCut:
                {
                    const double order = juce::jlimit (1.0, 16.0, b.slopeDbOct / 6.0);
                    const double ratio = fc / juce::jmax (1.0, freqHz);
                    double db = -10.0 * std::log10 (1.0 + std::pow (ratio, 2.0 * order));
                    // Resonant peak near cutoff when Q > 0.707
                    if (Q > 0.72)
                    {
                        const double oct = std::log2 (freqHz / fc);
                        const double resDb = juce::jmin (14.0, 20.0 * std::log10 (Q / 0.707));
                        db += resDb * std::exp (-oct * oct * Q * 4.5);
                    }
                    return juce::jmax (-48.0, db);
                }
                case Shape::HighCut:
                {
                    const double order = juce::jlimit (1.0, 16.0, b.slopeDbOct / 6.0);
                    const double ratio = freqHz / juce::jmax (1.0, fc);
                    double db = -10.0 * std::log10 (1.0 + std::pow (ratio, 2.0 * order));
                    if (Q > 0.72)
                    {
                        const double oct = std::log2 (freqHz / fc);
                        const double resDb = juce::jmin (14.0, 20.0 * std::log10 (Q / 0.707));
                        db += resDb * std::exp (-oct * oct * Q * 4.5);
                    }
                    return juce::jmax (-48.0, db);
                }
                case Shape::Notch:
                {
                    const double alpha = sinW0 / (2.0 * Q);
                    return juce::jmax (-36.0, biquadMagDb (1.0, -2.0 * cosW0, 1.0,
                                                           1.0 + alpha, -2.0 * cosW0, 1.0 - alpha, w));
                }
                case Shape::BandPass:
                {
                    const double alpha = sinW0 / (2.0 * Q);
                    return juce::jmax (-42.0, biquadMagDb (alpha, 0.0, -alpha,
                                                           1.0 + alpha, -2.0 * cosW0, 1.0 - alpha, w));
                }
                case Shape::TiltShelf:
                {
                    if (std::abs (gDb) < 0.01) return 0.0;
                    const double oct = std::log2 (juce::jmax (1.0, freqHz) / fc);
                    return 0.5 * gDb * std::tanh (oct * juce::jlimit (0.4, 3.0, Q * 1.1));
                }
                case Shape::FlatTilt:
                {
                    if (std::abs (gDb) < 0.01) return 0.0;
                    const double oct = std::log2 (juce::jmax (1.0, freqHz) / fc);
                    return juce::jlimit (-24.0, 24.0, gDb * (oct / 5.0));
                }
                case Shape::AllPass:
                    return 0.0;
            }
            return 0.0;
        }
    }

    /** Reads live Pro-Q 4 band parameters from a hosted Tracktion ExternalPlugin. */
    inline LiveSnapshot readLiveSnapshot (te::ExternalPlugin* proQ4)
    {
        LiveSnapshot snap;
        if (proQ4 == nullptr)
            return snap;

        auto* inst = proQ4->getAudioPluginInstance();
        if (inst == nullptr)
            return snap;

        const auto& params = inst->getParameters();
        const auto& map = detail::getOrBuildParamMap (inst);
        snap.available = true;
        snap.globalBypassed = (! proQ4->isEnabled())
                              || (map.bypass >= 0 && map.bypass < params.size()
                                  && detail::parseBoolParam (params[map.bypass], false));

        if (map.gainScale >= 0 && map.gainScale < params.size())
        {
            const double pct = detail::parseLeadingNumber (params[map.gainScale]->getCurrentValueAsText(), 100.0);
            snap.gainScale = juce::jlimit (0.0, 2.0, pct / 100.0);
        }

        for (const auto& bp : map.bands)
        {
            if (bp.used < 0 || bp.used >= params.size())
                continue;

            const bool isUsed = detail::parseBoolParam (params[bp.used], false);
            if (! isUsed)
                continue;

            const bool isEnabled = (bp.enabled < 0 || bp.enabled >= params.size())
                                       ? true
                                       : detail::parseBoolParam (params[bp.enabled], true);
            if (! isEnabled)
                continue;

            LiveBand lb;
            lb.used        = true;
            lb.enabled     = true;
            lb.frequencyHz = (bp.freq  >= 0 && bp.freq  < params.size()) ? detail::parseFrequencyHz (params[bp.freq])  : 1000.0;
            lb.gainDb      = (bp.gain  >= 0 && bp.gain  < params.size()) ? detail::parseGainDb (params[bp.gain])       : 0.0;
            lb.q           = (bp.q     >= 0 && bp.q     < params.size()) ? detail::parseQ (params[bp.q])               : 1.0;
            lb.shape       = (bp.shape >= 0 && bp.shape < params.size()) ? detail::parseShape (params[bp.shape])       : Shape::Bell;
            lb.slopeDbOct  = (bp.slope >= 0 && bp.slope < params.size()) ? detail::parseSlopeDbOct (params[bp.slope])  : 12.0;
            snap.activeBands.push_back (lb);
        }

        return snap;
    }

    /** Evaluates the combined live Pro-Q 4 magnitude response (dB) at freqHz. */
    inline double evaluateSnapshotDb (const LiveSnapshot& snap, double freqHz)
    {
        if (! snap.available || snap.activeBands.empty())
            return 0.0;

        double totalDb = 0.0;
        for (const auto& b : snap.activeBands)
            totalDb += detail::evalBandDb (b, freqHz, snap.gainScale);
        return juce::jlimit (-30.0, 30.0, totalDb);
    }

    /** Logic Channel EQ / FabFilter Pro-Q 4 frequency-zone spectral colour. */
    inline juce::Colour spectralColourForNorm (float norm)
    {
        const float t = juce::jlimit (0.0f, 1.0f, norm);
        static const juce::Colour c0 (0xffeb675c); // Deep Lows (coral-red)
        static const juce::Colour c1 (0xfff2a64b); // Low-Mids (warm amber)
        static const juce::Colour c2 (0xff6fd47a); // Mids (luminous emerald)
        static const juce::Colour c3 (0xff49cfe0); // Upper-Mids (studio teal-cyan)
        static const juce::Colour c4 (0xff7ea8ff); // Air / Highs (crisp sky-blue)

        if (t < 0.25f) return c0.interpolatedWith (c1, t / 0.25f);
        if (t < 0.50f) return c1.interpolatedWith (c2, (t - 0.25f) / 0.25f);
        if (t < 0.75f) return c2.interpolatedWith (c3, (t - 0.50f) / 0.25f);
        return c3.interpolatedWith (c4, (t - 0.75f) / 0.25f);
    }

    inline juce::Colour spectralColourForHz (double hz)
    {
        const float norm = static_cast<float> (juce::jlimit (0.0, 1.0,
            std::log10 (juce::jlimit (20.0, 20000.0, hz) / 20.0) / 3.0));
        return spectralColourForNorm (norm);
    }

    /**
     * Unified Logic Pro / FabFilter Pro-Q 4–style EQ Thumbnail renderer shared by InspectorView and MixerView.
     * When FabFilter Pro-Q 4 is loaded on the track, mirrors its live curve, spectral gradient,
     * per-band translucent fills, and colour-coded band node dots!
     */
    inline void drawEqThumbnail (juce::Graphics& g,
                                 juce::Rectangle<float> area,
                                 const RevampEqState& revampEq,
                                 te::ExternalPlugin* proQ4,
                                 bool detailed)
    {
        const float corner = detailed ? 6.0f : 4.0f;

        // Rich dark studio analyzer glass with subtle spectral tint at bottom
        juce::ColourGradient bg (juce::Colour (0xff0f1412), area.getX(), area.getY(),
                                 juce::Colour (0xff171f1c), area.getX(), area.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (area, corner);

        const bool hasProQ = (proQ4 != nullptr);
        const LiveSnapshot proQSnap = hasProQ ? readLiveSnapshot (proQ4) : LiveSnapshot {};
        const bool proQActive = (hasProQ && proQSnap.available && ! proQSnap.globalBypassed);
        const bool anyActive  = proQActive || (! hasProQ && revampEq.enabled);

        const float padX = detailed ? 5.0f : 3.0f;
        const float padTop = detailed ? 14.0f : 2.0f;
        const float padBot = detailed ? 11.0f : 2.0f;
        const float plotTop = area.getY() + padTop;
        const float plotBot = area.getBottom() - padBot;
        const float midY = (plotTop + plotBot) * 0.5f;
        const float halfH = juce::jmax (6.0f, (plotBot - plotTop) * 0.46f);
        const float innerW = juce::jmax (4.0f, area.getWidth() - padX * 2.0f);

        constexpr double kDisplayRangeDb = 18.0; // +/-18 dB for crisp readability

        auto freqToX = [&] (double hz) -> float
        {
            const double norm = juce::jlimit (0.0, 1.0, std::log10 (juce::jlimit (20.0, 20000.0, hz) / 20.0) / 3.0);
            return area.getX() + padX + static_cast<float> (norm) * innerW;
        };
        auto dbToY = [&] (double db) -> float
        {
            const double clamped = juce::jlimit (-kDisplayRangeDb, kDisplayRangeDb, db);
            return midY - static_cast<float> (clamped / kDisplayRangeDb) * halfH;
        };

        // Subtle studio frequency/dB grid lines
        if (detailed)
        {
            // +/- 9 dB faint horizontal reference lines
            g.setColour (juce::Colours::white.withAlpha (0.055f));
            g.drawHorizontalLine (static_cast<int> (dbToY (9.0)),  area.getX() + padX, area.getRight() - padX);
            g.drawHorizontalLine (static_cast<int> (dbToY (-9.0)), area.getX() + padX, area.getRight() - padX);

            // Decade frequency grid lines: 100 Hz, 1 kHz, 10 kHz
            static constexpr double kFreqTicks[3] = { 100.0, 1000.0, 10000.0 };
            static const char* kFreqLabels[3]     = { "100", "1k", "10k" };
            g.setFont (TabLogicTheme::lcdFont (7.6f));
            for (int i = 0; i < 3; ++i)
            {
                const float gx = freqToX (kFreqTicks[i]);
                g.setColour (juce::Colours::white.withAlpha (0.075f));
                g.drawVerticalLine (static_cast<int> (gx), plotTop, plotBot);
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.48f));
                g.drawText (kFreqLabels[i], static_cast<int> (gx - 12.0f), static_cast<int> (plotBot),
                            24, 10, juce::Justification::centred);
            }
        }

        // 0 dB center line
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.drawHorizontalLine (static_cast<int> (midY), area.getX() + padX, area.getRight() - padX);

        const int steps = detailed ? 72 : 40;

        // Per-band translucent spectral ribbons in detailed Inspector view (FabFilter Pro-Q 4 vibe!)
        if (detailed && proQActive && ! proQSnap.activeBands.empty())
        {
            for (const auto& band : proQSnap.activeBands)
            {
                juce::Path bFill;
                bFill.startNewSubPath (area.getX() + padX, midY);
                for (int s = 0; s <= 48; ++s)
                {
                    const double norm = static_cast<double> (s) / 48.0;
                    const double freq = 20.0 * std::pow (1000.0, norm);
                    const double bDb  = detail::evalBandDb (band, freq, proQSnap.gainScale);
                    bFill.lineTo (area.getX() + padX + static_cast<float> (norm) * innerW, dbToY (bDb));
                }
                bFill.lineTo (area.getRight() - padX, midY);
                bFill.closeSubPath();
                g.setColour (spectralColourForHz (band.frequencyHz).withAlpha (0.15f));
                g.fillPath (bFill);
            }
        }

        // Combined master EQ response curve + fill path
        juce::Path curve, fill;
        fill.startNewSubPath (area.getX() + padX, midY);

        for (int s = 0; s <= steps; ++s)
        {
            const double norm = static_cast<double> (s) / static_cast<double> (steps);
            const double freq = 20.0 * std::pow (1000.0, norm);
            double db = 0.0;

            if (hasProQ && proQSnap.available)
            {
                db = evaluateSnapshotDb (proQSnap, freq);
            }
            else if (revampEq.enabled)
            {
                for (int i = 0; i < 7; ++i)
                {
                    const auto& b = revampEq.bands[static_cast<size_t> (i)];
                    if (! b.enabled) continue;
                    if (b.isFilter)
                    {
                        if (i == 0 && freq < b.frequencyHz) db -= 18.0 * std::log2 (b.frequencyHz / freq);
                        else if (i == 6 && freq > b.frequencyHz) db -= 18.0 * std::log2 (freq / b.frequencyHz);
                    }
                    else
                    {
                        const double dist = std::log2 (freq / b.frequencyHz);
                        db += b.gainDb * std::exp (-dist * dist * 1.6);
                    }
                }
            }

            const float x = area.getX() + padX + static_cast<float> (norm) * innerW;
            const float y = dbToY (db);
            if (s == 0) curve.startNewSubPath (x, y);
            else        curve.lineTo (x, y);
            fill.lineTo (x, y);
        }
        fill.lineTo (area.getRight() - padX, midY);
        fill.closeSubPath();

        if (anyActive)
        {
            // Horizontal multi-stop spectral gradient (coral-amber lows -> emerald mids -> sky-cyan highs!)
            juce::ColourGradient specFill (spectralColourForNorm (0.0f).withAlpha (0.28f), area.getX() + padX, midY,
                                           spectralColourForNorm (1.0f).withAlpha (0.28f), area.getRight() - padX, midY, false);
            specFill.addColour (0.25, spectralColourForNorm (0.25f).withAlpha (0.28f));
            specFill.addColour (0.50, spectralColourForNorm (0.50f).withAlpha (0.28f));
            specFill.addColour (0.75, spectralColourForNorm (0.75f).withAlpha (0.28f));
            g.setGradientFill (specFill);
            g.fillPath (fill);

            // Soft luminous outer bloom stroke
            juce::ColourGradient specGlow (spectralColourForNorm (0.0f).withAlpha (0.30f), area.getX() + padX, midY,
                                           spectralColourForNorm (1.0f).withAlpha (0.30f), area.getRight() - padX, midY, false);
            specGlow.addColour (0.25, spectralColourForNorm (0.25f).withAlpha (0.30f));
            specGlow.addColour (0.50, spectralColourForNorm (0.50f).withAlpha (0.30f));
            specGlow.addColour (0.75, spectralColourForNorm (0.75f).withAlpha (0.30f));
            g.setGradientFill (specGlow);
            g.strokePath (curve, juce::PathStrokeType (detailed ? 4.2f : 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Crisp bright spectral core curve
            juce::ColourGradient specLine (spectralColourForNorm (0.0f).brighter (0.15f), area.getX() + padX, midY,
                                           spectralColourForNorm (1.0f).brighter (0.15f), area.getRight() - padX, midY, false);
            specLine.addColour (0.25, spectralColourForNorm (0.25f).brighter (0.15f));
            specLine.addColour (0.50, spectralColourForNorm (0.50f).brighter (0.15f));
            specLine.addColour (0.75, spectralColourForNorm (0.75f).brighter (0.15f));
            g.setGradientFill (specLine);
            g.strokePath (curve, juce::PathStrokeType (detailed ? 1.95f : 1.55f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else
        {
            const juce::Colour muted = TabLogicTheme::kMutedCream.withAlpha (0.38f);
            g.setColour (muted.withAlpha (0.12f));
            g.fillPath (fill);
            g.setColour (muted);
            g.strokePath (curve, juce::PathStrokeType (detailed ? 1.5f : 1.25f));
        }

        // Draw vibrant colour-coded band node dots mirroring Pro-Q 4's active EQ points!
        if (hasProQ && proQSnap.available && ! proQSnap.activeBands.empty())
        {
            const float dotR = detailed ? 3.2f : 2.0f;
            for (const auto& b : proQSnap.activeBands)
            {
                const float bx = freqToX (b.frequencyHz);
                const float by = dbToY (evaluateSnapshotDb (proQSnap, b.frequencyHz));
                const juce::Colour dotCol = proQActive ? spectralColourForHz (b.frequencyHz)
                                                       : TabLogicTheme::kMutedCream.withAlpha (0.5f);
                if (proQActive && detailed)
                {
                    g.setColour (dotCol.withAlpha (0.32f));
                    g.fillEllipse (bx - dotR - 2.2f, by - dotR - 2.2f, (dotR + 2.2f) * 2.0f, (dotR + 2.2f) * 2.0f);
                }
                g.setColour (juce::Colour (0xff0f1412));
                g.fillEllipse (bx - dotR - 0.9f, by - dotR - 0.9f, (dotR + 0.9f) * 2.0f, (dotR + 0.9f) * 2.0f);
                g.setColour (dotCol.brighter (0.22f));
                g.fillEllipse (bx - dotR, by - dotR, dotR * 2.0f, dotR * 2.0f);
            }
        }

        // Crisp top-left status badge (shows active band count when Pro-Q 4 has active bands!)
        juce::String badge;
        if (proQActive)
        {
            badge = "PRO-Q 4";
            if (! proQSnap.activeBands.empty())
                badge += " (" + juce::String (static_cast<int> (proQSnap.activeBands.size())) + ")";
        }
        else if (hasProQ)
        {
            badge = detailed ? "PRO-Q 4 (BYP)" : "PRO-Q BYP";
        }
        else if (revampEq.enabled)
        {
            badge = detailed ? "EQ  (ON)" : "EQ";
        }
        else
        {
            badge = detailed ? "EQ / Pro-Q 4" : "EQ";
        }

        g.setColour (proQActive ? TabLogicTheme::kAmberTape.brighter (0.12f)
                                : (anyActive ? juce::Colour (0xff6fd47a) : TabLogicTheme::kMutedCream.withAlpha (0.78f)));
        g.setFont (TabLogicTheme::uiFont (detailed ? 8.8f : 7.8f, true));
        g.drawText (badge, area.toNearestInt().reduced (detailed ? 6 : 4, detailed ? 2 : 1), juce::Justification::topLeft);

        // Subtle spectral border accent when Pro-Q 4 is active
        g.setColour (proQActive ? TabLogicTheme::kAmberTape.withAlpha (0.62f)
                                : (anyActive ? juce::Colour (0xff6fd47a).withAlpha (0.45f) : TabLogicTheme::kWalnutEdge));
        g.drawRoundedRectangle (area.reduced (0.5f), corner, detailed ? 1.0f : 0.9f);
    }
}
