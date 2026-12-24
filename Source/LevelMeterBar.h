#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"

namespace te = tracktion;

/**
 * Live stereo peak level meter driven by Tracktion's LevelMeasurer::Client.
 * Supports vertical (Inspector / Mixer strips) and horizontal (Track Headers) modes.
 */
class LevelMeterBar : public juce::Component,
                      private juce::Timer
{
public:
    explicit LevelMeterBar (bool vertical = true)
        : isVertical (vertical)
    {
        startTimerHz (24);
    }

    ~LevelMeterBar() override
    {
        stopTimer();
        setMeasurer (nullptr);
    }

    void setMeasurer (te::LevelMeasurer* newMeasurer)
    {
        if (measurer == newMeasurer)
            return;
        if (measurer != nullptr)
            measurer->removeClient (client);
        measurer = newMeasurer;
        if (measurer != nullptr)
            measurer->addClient (client);
        levelL = levelR = -60.0f;
        peakL = peakR = -60.0f;
    }

    float getCurrentPeakDb() const noexcept { return juce::jmax (levelL, levelR); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (TabLogicTheme::kForestBg.darker (0.25f));
        g.fillRoundedRectangle (b, 2.0f);

        auto normDb = [] (float db) -> float
        {
            return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
        };

        const float nL = normDb (levelL);
        const float nR = normDb (levelR);

        if (isVertical)
        {
            // Top 4px Logic Pro red CLIP latch indicator (click meter to reset!)
            auto clipBox = b.removeFromTop (5.0f).reduced (1.0f, 1.0f);
            g.setColour (hasClipped ? TabLogicTheme::kRecordRed : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (clipBox, 1.0f);

            const float gap = 2.0f;
            const float chW = juce::jmax (2.0f, (b.getWidth() - gap - 2.0f) * 0.5f);
            juce::Rectangle<float> leftBar  (b.getX() + 1.0f, b.getY() + 1.0f, chW, b.getHeight() - 2.0f);
            juce::Rectangle<float> rightBar (leftBar.getRight() + gap, b.getY() + 1.0f, chW, b.getHeight() - 2.0f);

            // Subtle 0 dB unity hairline across meter
            const float zeroY = leftBar.getBottom() - leftBar.getHeight() * normDb (0.0f);
            g.setColour (TabLogicTheme::kCreamText.withAlpha (0.28f));
            g.drawHorizontalLine (static_cast<int> (zeroY), b.getX(), b.getRight());

            auto drawV = [&g] (juce::Rectangle<float> r, float norm, float peakDb)
            {
                // Option 1 Botanical Analog Segmented Phosphor LED Meter (crisp 2.2px LED bars + 1.1px dark groove)
                constexpr float segPitch = 3.3f;
                constexpr float segH = 2.2f;
                const int totalSegs = juce::jmax (1, static_cast<int> (r.getHeight() / segPitch));
                const int litSegs = juce::roundToInt (norm * static_cast<float> (totalSegs));

                for (int s = 0; s < totalSegs; ++s)
                {
                    const float frac = static_cast<float> (s) / static_cast<float> (totalSegs);
                    const float sy = r.getBottom() - static_cast<float> (s + 1) * segPitch;
                    if (sy < r.getY()) break;

                    juce::Colour ledCol = (frac > 0.90f) ? TabLogicTheme::kRecordRed
                                        : (frac > 0.78f) ? juce::Colour (0xffe89c3e)
                                        : (frac > 0.64f) ? juce::Colour (0xffe6c754)
                                        : (frac > 0.36f) ? juce::Colour (0xff78d45a)
                                                         : juce::Colour (0xff46b872);

                    if (s < litSegs)
                    {
                        g.setColour (ledCol);
                        g.fillRoundedRectangle (r.getX(), sy, r.getWidth(), segH, 0.7f);
                        g.setColour (juce::Colours::white.withAlpha (0.20f));
                        g.fillRect (r.getX() + 0.5f, sy, r.getWidth() - 1.0f, 0.7f);
                    }
                    else
                    {
                        g.setColour (ledCol.withAlpha (0.12f));
                        g.fillRect (r.getX(), sy, r.getWidth(), segH);
                    }
                }

                if (peakDb > -58.0f)
                {
                    const float pNorm = juce::jlimit (0.0f, 1.0f, (peakDb + 60.0f) / 66.0f);
                    const float py = r.getBottom() - r.getHeight() * pNorm;
                    g.setColour (peakDb >= -0.3f ? TabLogicTheme::kRecordRed : TabLogicTheme::kLcdText);
                    g.fillRect (r.getX(), py, r.getWidth(), 1.8f);
                }
            };

            drawV (leftBar, nL, peakL);
            drawV (rightBar, nR, peakR);
        }
        else
        {
            const float gap = 1.5f;
            const float chH = juce::jmax (2.0f, (b.getHeight() - gap - 2.0f) * 0.5f);
            juce::Rectangle<float> topBar (b.getX() + 1.0f, b.getY() + 1.0f, b.getWidth() - 2.0f, chH);
            juce::Rectangle<float> botBar (b.getX() + 1.0f, topBar.getBottom() + gap, b.getWidth() - 2.0f, chH);

            auto drawH = [&g] (juce::Rectangle<float> r, float norm)
            {
                if (norm > 0.01f)
                {
                    auto fill = r.withWidth (r.getWidth() * norm);
                    juce::ColourGradient grad (TabLogicTheme::kForestAccent, r.getX(), r.getY(),
                                               TabLogicTheme::kRecordRed, r.getRight(), r.getY(), false);
                    grad.addColour (0.55, juce::Colour (0xff7ac74f));
                    grad.addColour (0.86, TabLogicTheme::kAmberTape);
                    g.setGradientFill (grad);
                    g.fillRect (fill);
                }
            };

            drawH (topBar, nL);
            drawH (botBar, nR);
        }
    }

private:
    void timerCallback() override
    {
        float rawL = -60.0f;
        float rawR = -60.0f;
        if (measurer != nullptr)
        {
            rawL = client.getAndClearAudioLevel (0).dB;
            rawR = client.getAndClearAudioLevel (1).dB;
        }

        const float prevL = levelL;
        const float prevR = levelR;

        // Smooth decay ballistics (~2.5 dB per frame)
        levelL = juce::jmax (rawL, levelL - 2.5f);
        levelR = juce::jmax (rawR, levelR - 2.5f);
        levelL = juce::jlimit (-60.0f, 6.0f, levelL);
        levelR = juce::jlimit (-60.0f, 6.0f, levelR);

        peakL = juce::jmax (levelL, peakL - 0.35f);
        peakR = juce::jmax (levelR, peakR - 0.35f);
        if (rawL >= -0.1f || rawR >= -0.1f)
            hasClipped = true;

        if (std::abs (levelL - prevL) > 0.25f || std::abs (levelR - prevR) > 0.25f || peakL > -59.5f || peakR > -59.5f)
            repaint();
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        hasClipped = false;
        peakL = peakR = -60.0f;
        repaint();
    }

    te::LevelMeasurer* measurer = nullptr;
    te::LevelMeasurer::Client client;
    bool isVertical = true;
    bool hasClipped = false;
    float levelL = -60.0f;
    float levelR = -60.0f;
    float peakL  = -60.0f;
    float peakR  = -60.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelMeterBar)
};
