#pragma once

#include <JuceHeader.h>
#include "TabLogicLookAndFeel.h"
#include <cmath>

/**
 * Compact chromatic tuner card (A4 = 440 Hz) matching tablet DAW styling.
 * Feed mono sample blocks via pushSamples() from an audio callback or input meter.
 */
class TunerCard : public juce::Component
{
public:
    TunerCard()
    {
        setSize (180, 56);
    }

    void setFrequencyHz (double hz)
    {
        if (hz < 30.0 || hz > 4000.0)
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

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (b, 5.0f);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.0f);

        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::lcdFont (16.0f));
        g.drawText (noteName, 8, 4, 48, 22, juce::Justification::centredLeft);

        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::lcdFont (10.5f));
        const auto hzStr = detectedHz > 0.0 ? (juce::String (detectedHz, 1) + " Hz") : "440 Hz";
        g.drawText (hzStr, 58, 6, getWidth() - 64, 18, juce::Justification::centredRight);

        // Cents meter bar
        auto meter = b.reduced (8.0f).removeFromBottom (10.0f);
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (meter, 3.0f);

        const float cx = meter.getCentreX();
        g.setColour (TabLogicTheme::kGridBar);
        g.drawVerticalLine (static_cast<int> (cx), meter.getY(), meter.getBottom());

        if (detectedHz > 0.0)
        {
            const float norm = juce::jlimit (-1.0f, 1.0f, static_cast<float> (cents / 50.0));
            const float px = cx + norm * (meter.getWidth() * 0.48f);
            const bool inTune = std::abs (cents) < 6.0;
            g.setColour (inTune ? TabLogicTheme::kForestAccent : TabLogicTheme::kAmberTape);
            g.fillRoundedRectangle (px - 3.0f, meter.getY() - 1.0f, 6.0f, meter.getHeight() + 2.0f, 2.0f);
        }
    }

private:
    juce::String noteName = "--";
    double detectedHz = 0.0;
    double cents = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunerCard)
};
