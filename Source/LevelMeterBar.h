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
            const float gap = 2.0f;
            const float chW = juce::jmax (2.0f, (b.getWidth() - gap - 2.0f) * 0.5f);
            juce::Rectangle<float> leftBar  (b.getX() + 1.0f, b.getY() + 1.0f, chW, b.getHeight() - 2.0f);
            juce::Rectangle<float> rightBar (leftBar.getRight() + gap, b.getY() + 1.0f, chW, b.getHeight() - 2.0f);

            auto drawV = [&g] (juce::Rectangle<float> r, float norm, float peakDb)
            {
                if (norm > 0.01f)
                {
                    const float h = r.getHeight() * norm;
                    auto fill = r.withTop (r.getBottom() - h);
                    juce::ColourGradient grad (TabLogicTheme::kRecordRed, r.getX(), r.getY(),
                                               TabLogicTheme::kForestAccent, r.getX(), r.getBottom(), false);
                    grad.addColour (0.14, TabLogicTheme::kAmberTape);
                    grad.addColour (0.45, juce::Colour (0xff7ac74f));
                    g.setGradientFill (grad);
                    g.fillRect (fill);
                }
                if (peakDb > -58.0f)
                {
                    const float pNorm = juce::jlimit (0.0f, 1.0f, (peakDb + 60.0f) / 66.0f);
                    const float py = r.getBottom() - r.getHeight() * pNorm;
                    g.setColour (peakDb >= -0.5f ? TabLogicTheme::kRecordRed : TabLogicTheme::kCreamText);
                    g.fillRect (r.getX(), py, r.getWidth(), 1.5f);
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

        peakL = juce::jmax (levelL, peakL - 0.55f);
        peakR = juce::jmax (levelR, peakR - 0.55f);

        if (std::abs (levelL - prevL) > 0.25f || std::abs (levelR - prevR) > 0.25f || peakL > -59.5f || peakR > -59.5f)
            repaint();
    }

    te::LevelMeasurer* measurer = nullptr;
    te::LevelMeasurer::Client client;
    bool isVertical = true;
    float levelL = -60.0f;
    float levelR = -60.0f;
    float peakL  = -60.0f;
    float peakR  = -60.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelMeterBar)
};
