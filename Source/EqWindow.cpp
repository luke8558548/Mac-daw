#include "EqWindow.h"
#include "TabLogicLookAndFeel.h"

EqPanel::EqPanel()
{
    titleLabel.setText ("EQ  //  7-Band Revamp Curve", juce::dontSendNotification);
    titleLabel.setFont (TabLogicTheme::uiFont (14.0f, true));
    titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
    addAndMakeVisible (titleLabel);

    struct Def { const char* name; bool isFilter; double defFreq; double defGainOrQ; bool on; };
    const Def defs[7] = {
        { "HP",    true,  40.0,    0.707, true  },
        { "Lo Sh", false, 80.0,    1.5,   true  },
        { "Lo Bl", false, 120.0,   0.0,   false },
        { "Mid",   false, 640.0,  -2.0,   true  },
        { "Hi Bl", false, 3600.0,  2.5,   true  },
        { "Hi Sh", false, 10000.0, 3.0,   true  },
        { "LP",    true,  15000.0, 0.707, false }
    };

    for (const auto& d : defs)
    {
        auto* b = new BandControls();
        b->label = d.name;
        b->isFilter = d.isFilter;

        b->enabled.setButtonText (d.name);
        b->enabled.setToggleState (d.on, juce::dontSendNotification);
        b->enabled.onClick = [this] { repaint(); };
        addAndMakeVisible (b->enabled);

        b->freq.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        b->freq.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
        b->freq.setRange (20.0, 20000.0, 1.0);
        b->freq.setSkewFactorFromMidPoint (1000.0);
        b->freq.setTextValueSuffix (" Hz");
        b->freq.setValue (d.defFreq, juce::dontSendNotification);
        b->freq.onValueChange = [this] { repaint(); };
        addAndMakeVisible (b->freq);

        b->gainOrQ.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        b->gainOrQ.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
        if (d.isFilter)
        {
            b->gainOrQ.setRange (0.1, 10.0, 0.01);
            b->gainOrQ.setTextValueSuffix (" Q");
        }
        else
        {
            b->gainOrQ.setRange (-24.0, 24.0, 0.1);
            b->gainOrQ.setTextValueSuffix (" dB");
        }
        b->gainOrQ.setValue (d.defGainOrQ, juce::dontSendNotification);
        b->gainOrQ.onValueChange = [this] { repaint(); };
        addAndMakeVisible (b->gainOrQ);

        bands.add (b);
    }

    setSize (760, 400);
}

void EqPanel::paint (juce::Graphics& g)
{
    g.fillAll (TabLogicTheme::kForestBg);

    auto graphArea = getLocalBounds().reduced (16).withTrimmedTop (32).removeFromTop (155).toFloat();
    g.setColour (TabLogicTheme::kPanelDark);
    g.fillRoundedRectangle (graphArea, 6.0f);

    // Subtle white grid + 0 dB center line
    g.setColour (TabLogicTheme::kGridSub);
    for (int i = 1; i < 6; ++i)
        g.drawVerticalLine (static_cast<int> (graphArea.getX() + graphArea.getWidth() * (i / 6.0f)),
                            graphArea.getY(), graphArea.getBottom());
    g.setColour (TabLogicTheme::kGridBeat);
    g.drawHorizontalLine (static_cast<int> (graphArea.getCentreY()), graphArea.getX(), graphArea.getRight());

    // Approximate visual EQ curve from enabled bands
    juce::Path curve;
    const int steps = 120;
    for (int s = 0; s <= steps; ++s)
    {
        const float norm = s / static_cast<float> (steps);
        const double freq = 20.0 * std::pow (1000.0, norm);
        double db = 0.0;

        for (auto* b : bands)
        {
            if (! b->enabled.getToggleState()) continue;
            const double bf = b->freq.getValue();
            if (b->isFilter)
            {
                if (b->label == "HP" && freq < bf)
                    db -= 18.0 * std::log2 (bf / freq);
                else if (b->label == "LP" && freq > bf)
                    db -= 18.0 * std::log2 (freq / bf);
            }
            else
            {
                const double dist = std::log2 (freq / bf);
                db += b->gainOrQ.getValue() * std::exp (-dist * dist * 1.6);
            }
        }
        db = juce::jlimit (-24.0, 24.0, db);
        const float x = graphArea.getX() + norm * graphArea.getWidth();
        const float y = graphArea.getCentreY() - static_cast<float> (db / 24.0) * (graphArea.getHeight() * 0.45f);
        if (s == 0) curve.startNewSubPath (x, y);
        else        curve.lineTo (x, y);
    }

    g.setColour (TabLogicTheme::kAmberTape);
    g.strokePath (curve, juce::PathStrokeType (2.2f));
    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawRoundedRectangle (graphArea, 6.0f, 1.0f);
}

void EqPanel::resized()
{
    auto a = getLocalBounds().reduced (16);
    titleLabel.setBounds (a.removeFromTop (24));
    a.removeFromTop (168);

    const int colW = a.getWidth() / juce::jmax (1, bands.size());
    for (auto* b : bands)
    {
        auto col = a.removeFromLeft (colW).reduced (4, 0);
        b->enabled.setBounds (col.removeFromTop (24));
        b->freq.setBounds (col.removeFromTop (76));
        b->gainOrQ.setBounds (col.removeFromTop (76));
    }
}
