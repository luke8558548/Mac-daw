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
            0xff5d8ac9, // Guitar / Cerulean
            0xffd46158, // Lead / Coral
            0xff43a69b, // Keys / Teal
            0xffc97a9b, // Vox / Rose
            0xff9db54a  // Strings / Olive Gold
        };
        return juce::Colour (palette[static_cast<size_t> (std::abs (index)) % 10]);
    }

    inline const char* trackPaletteName (int index)
    {
        static const char* kNames[10] = {
            "Meadow Green", "Warm Honey", "Forest", "Studio Violet", "Amber",
            "Cerulean", "Coral", "Teal", "Rose", "Olive Gold"
        };
        return kNames[static_cast<size_t> (std::abs (index)) % 10];
    }

    template <typename TrackType>
    inline juce::Colour colourForTrack (const TrackType& track, int fallbackIndex)
    {
        const int customIdx = static_cast<int> (track.state.getProperty ("tabLogicColour", -1));
        if (customIdx >= 0)
            return trackColour (customIdx);
        return trackColour (fallbackIndex);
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

        juce::ColourGradient grad (col.brighter (0.08f), bounds.getX(), bounds.getY(),
                                   col.darker (0.09f),   bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, 5.0f);

        // Subtle studio top bevel highlight
        g.setColour (juce::Colours::white.withAlpha (shouldDrawButtonAsDown ? 0.03f : 0.08f));
        g.drawHorizontalLine (static_cast<int> (bounds.getY() + 1.0f), bounds.getX() + 3.0f, bounds.getRight() - 3.0f);

        g.setColour (button.getToggleState() ? TabLogicTheme::kAmberTape.withAlpha (0.72f)
                                             : TabLogicTheme::kCreamText.withAlpha (0.16f));
        g.drawRoundedRectangle (bounds, 5.0f, 0.9f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float /*minSliderPos*/, float /*maxSliderPos*/,
                           const juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (style == juce::Slider::LinearVertical)
        {
            const float cx = static_cast<float> (x) + static_cast<float> (width) * 0.5f;
            const float trackW = 5.0f;
            const float topY = static_cast<float> (y) + 10.0f;
            const float botY = static_cast<float> (y + height) - 10.0f;
            const float trackH = juce::jmax (10.0f, botY - topY);

            // Recessed dark console fader well behind the track
            juce::Rectangle<float> well (static_cast<float> (x) + 2.0f, topY - 4.0f,
                                         static_cast<float> (width) - 4.0f, trackH + 8.0f);
            g.setColour (TabLogicTheme::kForestBg.darker (0.32f));
            g.fillRoundedRectangle (well, 4.0f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawRoundedRectangle (well, 4.0f, 0.8f);

            // Calibrated console dB scale ticks (highlighted 0 dB unity notch!)
            const double unityProp = slider.valueToProportionOfLength (0.0);
            const float unityY = botY - static_cast<float> (unityProp) * trackH;
            static const double kDbTicks[7] = { 6.0, 0.0, -6.0, -12.0, -24.0, -36.0, -48.0 };
            for (double db : kDbTicks)
            {
                const float prop = static_cast<float> (slider.valueToProportionOfLength (db));
                const float ty = botY - prop * trackH;
                const bool isUnity = (std::abs (db) < 0.01);
                const float tickLen = isUnity ? 9.0f : 5.0f;
                g.setColour (isUnity ? TabLogicTheme::kAmberTape.withAlpha (0.85f)
                                     : TabLogicTheme::kCreamText.withAlpha (0.24f));
                g.drawHorizontalLine (static_cast<int> (ty), cx - trackW - tickLen, cx - trackW - 1.5f);
                g.drawHorizontalLine (static_cast<int> (ty), cx + trackW + 1.5f, cx + trackW + tickLen);
            }
            juce::ignoreUnused (unityY);

            // Recessed fader slot
            g.setColour (juce::Colour (0xff0a0d0b));
            g.fillRoundedRectangle (cx - trackW * 0.5f, topY, trackW, trackH, 2.0f);

            // Active amber/emerald glow below thumb
            const float clampedPos = juce::jlimit (topY, botY, sliderPos);
            juce::ColourGradient fillGrad (TabLogicTheme::kAmberTape.withAlpha (0.85f), cx, clampedPos,
                                           TabLogicTheme::kForestAccent.withAlpha (0.55f), cx, botY, false);
            g.setGradientFill (fillGrad);
            g.fillRoundedRectangle (cx - trackW * 0.5f + 0.8f, clampedPos, trackW - 1.6f, botY - clampedPos, 1.5f);

            // Sculpted 3D Logic Pro machined fader cap with cast shadow & concave center grip
            const float capW = juce::jmin (28.0f, static_cast<float> (width) - 6.0f);
            const float capH = 22.0f;
            juce::Rectangle<float> cap (cx - capW * 0.5f, clampedPos - capH * 0.5f, capW, capH);

            // Cast drop shadow on the well
            g.setColour (juce::Colours::black.withAlpha (0.48f));
            g.fillRoundedRectangle (cap.translated (0.0f, 2.5f), 3.5f);

            // Machined metallic-walnut gradient (top slope -> concave dark middle -> bottom slope)
            juce::ColourGradient capGrad (TabLogicTheme::kHeaderBg.brighter (0.34f), cap.getX(), cap.getY(),
                                          TabLogicTheme::kPanelDark.darker (0.15f), cap.getX(), cap.getBottom(), false);
            capGrad.addColour (0.32, TabLogicTheme::kPanelBg);
            capGrad.addColour (0.50, TabLogicTheme::kForestBg.brighter (0.04f));
            capGrad.addColour (0.68, TabLogicTheme::kHeaderBg.brighter (0.16f));
            g.setGradientFill (capGrad);
            g.fillRoundedRectangle (cap, 3.0f);

            // Top specular highlight + outer edge
            g.setColour (juce::Colours::white.withAlpha (0.20f));
            g.drawHorizontalLine (static_cast<int> (cap.getY() + 1.0f), cap.getX() + 2.0f, cap.getRight() - 2.0f);
            g.setColour (TabLogicTheme::kAmberEdge.withAlpha (0.72f));
            g.drawRoundedRectangle (cap, 3.0f, 0.9f);

            // Crisp glowing amber/cream center hairline
            g.setColour (TabLogicTheme::kCreamText);
            g.fillRect (cap.getX() + 3.0f, cap.getCentreY() - 0.8f, cap.getWidth() - 6.0f, 1.6f);
            return;
        }

        juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0.0f, 0.0f, style, slider);
    }
};
