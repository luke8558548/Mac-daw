#pragma once

#include <JuceHeader.h>

/**
 * Exact hex-for-hex palette & typography from tablet DAW
 * (packages/app/studio/src/main.sass & ui/Fonts.ts).
 */
namespace TabLogicTheme
{
    inline const juce::Colour kForestBg        { 0xff151917 }; // hsl(150,10%,9%)
    inline const juce::Colour kPanelBg         { 0xff202724 }; // hsl(150,9%,14%)
    inline const juce::Colour kPanelDark       { 0xff191f1c }; // hsl(150,10%,11%)
    inline const juce::Colour kHeaderBg        { 0xff232a26 }; // hsl(150,9%,15%)
    inline const juce::Colour kForestAccent    { 0xff4d8966 }; // hsl(145,28%,42%)
    inline const juce::Colour kMenuActive      { 0xff396049 }; // hsl(145,26%,30%)
    inline const juce::Colour kCreamText       { 0xffebe5d5 }; // hsl(42,36%,88%)
    inline const juce::Colour kMutedCream      { 0xffb3ad9e };
    inline const juce::Colour kAmberTape       { 0xffcfac77 }; // hsl(36,48%,64%)
    inline const juce::Colour kAmberEdge       { 0xffc79d5e }; // hsl(36,48%,58%)
    inline const juce::Colour kAmberCenter     { 0xffdbcca6 }; // hsl(42,42%,76%)
    inline const juce::Colour kWalnutEdge      { 0xff56412e }; // hsl(28,30%,26%)
    inline const juce::Colour kLcdText         { 0xffe4d6b4 }; // hsl(42,48%,80%)

    // Purple play surfaces
    inline const juce::Colour kPlaySurfaceTop  { 0xff312541 }; // hsl(265,28%,20%)
    inline const juce::Colour kPlaySurfaceBot  { 0xff1d1528 }; // hsl(265,30%,12%)
    inline const juce::Colour kPlaySurfaceBdr  { 0xff633b9b }; // hsl(265,45%,42%)

    // Transport buttons
    inline const juce::Colour kPlayBtnTop      { 0xff60ae29 }; // hsl(95,62%,42%)
    inline const juce::Colour kPlayBtnBot      { 0xff2f7920 }; // hsl(110,58%,30%)
    inline const juce::Colour kRecordRed       { 0xfff04c4c }; // hsl(0,85%,62%)

    // Grid lines (white at exact alphas)
    inline const juce::Colour kGridBar         { 0x8cffffff }; // 55%
    inline const juce::Colour kGridBeat        { 0x4dffffff }; // 30%
    inline const juce::Colour kGridSub         { 0x29ffffff }; // 16%

    // Backwards-compat aliases for existing views
    inline const juce::Colour kPanelElevated   = kHeaderBg;
    inline const juce::Colour kPanelBorder     = kWalnutEdge;
    inline const juce::Colour kPurplePlay      = kPlaySurfaceBdr;
    inline const juce::Colour kWhiteGrid       = kGridBeat;
    inline const juce::Colour kWhiteGridMajor  = kGridBar;

    inline juce::Colour trackColour (int index)
    {
        static const juce::uint32 palette[] = {
            0xff7ac74f, // Piano (from tablet contract)
            0xffe0a458, // Vocal (from tablet contract)
            0xff4d8966, // Forest / Bass
            0xff633b9b, // Pad / Synth
            0xffcfac77, // Drums / Amber
            0xff5d8ac9  // Guitar / FX
        };
        return juce::Colour (palette[static_cast<size_t> (std::abs (index)) % 6]);
    }

    inline void drawTapeThread (juce::Graphics& g, float x, float y, float width)
    {
        juce::ColourGradient grad (juce::Colours::transparentBlack, x, y,
                                   juce::Colours::transparentBlack, x + width, y, false);
        grad.addColour (0.18, kAmberEdge);
        grad.addColour (0.50, kAmberCenter);
        grad.addColour (0.82, kAmberEdge);
        g.setGradientFill (grad);
        g.fillRect (x, y, width, 2.0f);
    }

    inline juce::Font uiFont (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions ("Rubik", size, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline juce::Font lcdFont (float size)
    {
        return juce::Font (juce::FontOptions ("SF Mono", size, juce::Font::plain));
    }
}

class TabLogicLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TabLogicLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, TabLogicTheme::kForestBg);
        setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
        setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelBg);
        setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kMenuActive);
        setColour (juce::TextButton::textColourOffId, TabLogicTheme::kCreamText);
        setColour (juce::TextButton::textColourOnId, TabLogicTheme::kCreamText);
        setColour (juce::Slider::thumbColourId, TabLogicTheme::kAmberTape);
        setColour (juce::Slider::trackColourId, TabLogicTheme::kWalnutEdge);
        setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kPanelDark);
        setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
        setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kWalnutEdge);
        setColour (juce::ListBox::backgroundColourId, TabLogicTheme::kPanelDark);
        setColour (juce::ListBox::outlineColourId, TabLogicTheme::kWalnutEdge);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider& slider) override
    {
        auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
        auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        auto cx = bounds.getCentreX();
        auto cy = bounds.getCentreY();
        auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        juce::Path bgArc;
        bgArc.addCentredArc (cx, cy, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.strokePath (bgArc, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path valArc;
        valArc.addCentredArc (cx, cy, radius, radius, 0.0f, rotaryStartAngle, angle, true);
        g.setColour (slider.isEnabled() ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream);
        g.strokePath (valArc, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        auto knobR = radius * 0.72f;
        g.setColour (TabLogicTheme::kHeaderBg);
        g.fillEllipse (cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);
        g.setColour (TabLogicTheme::kCreamText.withAlpha (0.28f));
        g.drawEllipse (cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f, 1.0f);

        juce::Path pointer;
        pointer.addRoundedRectangle (-1.5f, -knobR + 2.0f, 3.0f, knobR * 0.65f, 1.2f);
        pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
        g.setColour (TabLogicTheme::kCreamText);
        g.fillPath (pointer);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        auto col = backgroundColour;
        if (shouldDrawButtonAsDown) col = col.brighter (0.14f);
        else if (shouldDrawButtonAsHighlighted) col = col.brighter (0.07f);

        g.setColour (col);
        g.fillRoundedRectangle (bounds, 5.0f);
        g.setColour (button.getToggleState() ? TabLogicTheme::kAmberTape.withAlpha (0.65f)
                                             : TabLogicTheme::kCreamText.withAlpha (0.14f));
        g.drawRoundedRectangle (bounds, 5.0f, 1.0f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float /*minSliderPos*/, float /*maxSliderPos*/,
                           const juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (style == juce::Slider::LinearVertical)
        {
            const float cx = static_cast<float> (x) + static_cast<float> (width) * 0.5f;
            const float trackW = 4.0f;
            const float topY = static_cast<float> (y) + 8.0f;
            const float botY = static_cast<float> (y + height) - 8.0f;
            const float trackH = juce::jmax (8.0f, botY - topY);

            // Subtle console scale ticks on both sides
            g.setColour (TabLogicTheme::kCreamText.withAlpha (0.20f));
            for (int t = 0; t <= 6; ++t)
            {
                const float ty = topY + (static_cast<float> (t) / 6.0f) * trackH;
                const float len = (t == 1) ? 7.0f : 4.0f; // highlight ~0 dB area
                g.drawHorizontalLine (static_cast<int> (ty), cx - trackW - len, cx - trackW - 1.0f);
                g.drawHorizontalLine (static_cast<int> (ty), cx + trackW + 1.0f, cx + trackW + len);
            }

            // Recessed fader slot
            g.setColour (TabLogicTheme::kForestBg.darker (0.35f));
            g.fillRoundedRectangle (cx - trackW * 0.5f, topY, trackW, trackH, 2.0f);

            // Active amber fill below thumb
            const float clampedPos = juce::jlimit (topY, botY, sliderPos);
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.68f));
            g.fillRoundedRectangle (cx - trackW * 0.5f, clampedPos, trackW, botY - clampedPos, 2.0f);

            // Logic-style machined fader cap
            const float capW = juce::jmin (26.0f, static_cast<float> (width) - 4.0f);
            const float capH = 18.0f;
            juce::Rectangle<float> cap (cx - capW * 0.5f, clampedPos - capH * 0.5f, capW, capH);

            juce::ColourGradient capGrad (TabLogicTheme::kHeaderBg.brighter (0.22f), cap.getX(), cap.getY(),
                                          TabLogicTheme::kPanelDark, cap.getX(), cap.getBottom(), false);
            g.setGradientFill (capGrad);
            g.fillRoundedRectangle (cap, 3.0f);
            g.setColour (TabLogicTheme::kAmberEdge.withAlpha (0.75f));
            g.drawRoundedRectangle (cap, 3.0f, 1.0f);

            // Crisp cream center grip line
            g.setColour (TabLogicTheme::kCreamText);
            g.fillRect (cap.getX() + 3.0f, cap.getCentreY() - 0.75f, cap.getWidth() - 6.0f, 1.5f);
            return;
        }

        juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0.0f, 0.0f, style, slider);
    }
};
