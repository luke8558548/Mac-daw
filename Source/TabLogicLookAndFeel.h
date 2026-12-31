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
    inline const juce::Colour kWalnutRail      { 0xff6b4f35 }; // Boutique machined walnut-bronze rail
    inline const juce::Colour kWalnutHighlight { 0xff8c6a48 }; // Warm bronze top bevel specular
    inline const juce::Colour kWalnutShadow    { 0xff281c12 }; // Recessed walnut shadow groove
    inline const juce::Colour kLcdText         { 0xfff0c882 }; // Warm vintage amber LCD glow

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
            0xff46b5d8, // Luminous Cyan (Lead / Keys)
            0xffe08b3e, // Warm Analog Amber (Bass / Vocal)
            0xff46c77c, // Botanical Emerald (Drums / Rhythm)
            0xff9b66e0, // Luminous Orchid (Pad / Atmos)
            0xffd96357, // Terracotta Coral (Guitar / Lead)
            0xffcfac77, // Vintage Tape Gold (Rhodes / Brass)
            0xff36c9b8, // Studio Teal (Synth / FX)
            0xffd479a8, // Rose Quartz (Backing Vox)
            0xff6b9ef5, // Cerulean Sky (Strings)
            0xffa6c94f  // Olive Mint (Percussion)
        };
        return juce::Colour (palette[static_cast<size_t> (std::abs (index)) % 10]);
    }

    inline const char* trackPaletteName (int index)
    {
        static const char* kNames[10] = {
            "Luminous Cyan", "Analog Amber", "Botanical Emerald", "Studio Orchid", "Terracotta Coral",
            "Vintage Gold", "Studio Teal", "Rose Quartz", "Cerulean Sky", "Olive Mint"
        };
        return kNames[static_cast<size_t> (std::abs (index)) % 10];
    }

    /** Draws Option 1's boutique Walnut-Bronze floating console card border & top specular bevel. */
    inline void drawConsoleCardFrame (juce::Graphics& g, juce::Rectangle<float> bounds, float radius = 8.0f)
    {
        // Outer recessed walnut shadow + warm walnut-bronze rim
        g.setColour (kWalnutShadow.withAlpha (0.80f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 2.2f);
        g.setColour (kWalnutRail.withAlpha (0.92f));
        g.drawRoundedRectangle (bounds.reduced (1.0f), radius - 0.5f, 1.35f);

        // Crisp 1px warm bronze specular highlight along top edge
        g.setColour (kWalnutHighlight.withAlpha (0.55f));
        g.drawHorizontalLine (static_cast<int> (bounds.getY() + 1.0f),
                              bounds.getX() + radius, bounds.getRight() - radius);
    }

    /** Fills a studio hardware module card with subtle anodized slate depth gradient. */
    inline void fillConsoleCard (juce::Graphics& g, juce::Rectangle<float> bounds, float radius = 8.0f)
    {
        juce::ColourGradient bg (kPanelBg.brighter (0.045f), bounds.getX(), bounds.getY(),
                                 kPanelDark.darker (0.06f), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (bounds, radius);
    }

    /** Resolves a cohesive studio palette index (0..9) from a track's icon key or name, or -1 if generic. */
    inline int autoTrackColourIndex (const juce::String& iconKey, const juce::String& trackName)
    {
        const auto ik = iconKey.toLowerCase();
        if (ik.isNotEmpty() && ik != "auto")
        {
            if (ik == "drums" || ik == "kick" || ik == "snare" || ik == "hihat" || ik == "drummachine") return 1; // Analog Amber
            if (ik == "percussion")                                                                      return 9; // Olive Mint
            if (ik == "bass" || ik == "upright_bass" || ik == "synth_bass")                              return 8; // Cerulean Sky
            if (ik == "acoustic_guitar" || ik == "electric_guitar" || ik == "guitar_amp" || ik == "ukulele") return 4; // Terracotta Coral
            if (ik == "piano" || ik == "electric_piano" || ik == "organ")                                return 5; // Vintage Gold
            if (ik == "synth" || ik == "pad")                                                            return 3; // Studio Orchid
            if (ik == "vocal_mic" || ik == "stage_mic" || ik == "choir" || ik == "podcast")              return 7; // Rose Quartz
            if (ik == "strings" || ik == "cello" || ik == "brass" || ik == "sax" || ik == "woodwind")    return 2; // Botanical Emerald
            if (ik == "fx" || ik == "reverb" || ik == "delay" || ik == "bus" || ik == "stack")           return 6; // Studio Teal
            if (ik == "waveform" || ik == "stereo_wave" || ik == "midi")                                 return 0; // Luminous Cyan
        }

        const auto nm = trackName.toLowerCase();
        if (nm.isNotEmpty())
        {
            if (nm.contains ("perc") || nm.contains ("conga") || nm.contains ("shaker") || nm.contains ("tamb"))
                return 9;
            if (nm.contains ("drum") || nm.contains ("kick") || nm.contains ("snare") || nm.contains ("hihat")
                || nm.contains ("hi-hat") || nm.contains ("cymbal") || nm.contains ("808") || nm.contains ("kit") || nm.contains ("tom"))
                return 1;
            if (nm.contains ("bass") || nm.contains ("sub"))
                return 8;
            if (nm.contains ("guitar") || nm.contains ("gtr") || nm.contains ("acoustic") || nm.contains ("amp")
                || nm.contains ("banjo") || nm.contains ("ukulele"))
                return 4;
            if (nm.contains ("vocal") || nm.contains ("vox") || nm.contains ("choir") || nm.contains ("bgv")
                || nm.contains ("mic") || nm.contains ("speech") || nm.contains ("podcast"))
                return 7;
            if (nm.contains ("pad") || nm.contains ("synth") || nm.contains ("shimmer") || nm.contains ("arp")
                || nm.contains ("serum") || nm.contains ("omnisphere") || nm.contains ("lead"))
                return 3;
            if (nm.contains ("piano") || nm.contains ("grand") || nm.contains ("keyscape") || nm.contains ("rhodes")
                || nm.contains ("wurli") || nm.contains ("organ") || nm.contains ("b3") || nm.contains ("keys"))
                return 5;
            if (nm.contains ("string") || nm.contains ("violin") || nm.contains ("cello") || nm.contains ("brass")
                || nm.contains ("trumpet") || nm.contains ("horn") || nm.contains ("sax") || nm.contains ("flute"))
                return 2;
            if (nm.contains ("reverb") || nm.contains ("verb") || nm.contains ("delay") || nm.contains ("echo")
                || nm.contains ("sfx") || nm.contains ("riser"))
                return 6;
        }
        return -1;
    }

    template <typename TrackType>
    inline juce::Colour colourForTrack (const TrackType& track, int fallbackIndex)
    {
        const int customIdx = static_cast<int> (track.state.getProperty ("tabLogicColour", -1));
        if (customIdx >= 0)
            return trackColour (customIdx);

        const int autoIdx = autoTrackColourIndex (track.state.getProperty ("trackIcon", "").toString(),
                                                  track.getName());
        if (autoIdx >= 0)
            return trackColour (autoIdx);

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
        setColour (juce::ComboBox::backgroundColourId, TabLogicTheme::kPanelDark);
        setColour (juce::ComboBox::textColourId, TabLogicTheme::kCreamText);
        setColour (juce::ComboBox::outlineColourId, TabLogicTheme::kWalnutRail);
        setColour (juce::ComboBox::arrowColourId, TabLogicTheme::kAmberTape);
        setColour (juce::PopupMenu::backgroundColourId, TabLogicTheme::kPanelBg);
        setColour (juce::PopupMenu::textColourId, TabLogicTheme::kCreamText);
        setColour (juce::PopupMenu::headerTextColourId, TabLogicTheme::kAmberTape);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, TabLogicTheme::kMenuActive);
        setColour (juce::PopupMenu::highlightedTextColourId, TabLogicTheme::kLcdText);
        setColour (juce::TooltipWindow::backgroundColourId, TabLogicTheme::kPanelDark);
        setColour (juce::TooltipWindow::textColourId, TabLogicTheme::kCreamText);
        setColour (juce::TooltipWindow::outlineColourId, TabLogicTheme::kWalnutRail);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                       int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                       juce::ComboBox& box) override
    {
        auto b = juce::Rectangle<float> (0.5f, 0.5f, static_cast<float> (width) - 1.0f, static_cast<float> (height) - 1.0f);
        auto base = box.findColour (juce::ComboBox::backgroundColourId);
        if (isButtonDown) base = base.brighter (0.12f);
        else if (box.isMouseOver()) base = base.brighter (0.06f);

        juce::ColourGradient grad (base.brighter (0.07f), b.getX(), b.getY(),
                                   base.darker (0.12f),   b.getX(), b.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (b, 4.5f);

        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine (static_cast<int> (b.getY() + 1.0f), b.getX() + 3.0f, b.getRight() - 3.0f);

        g.setColour (box.isMouseOver() ? TabLogicTheme::kAmberTape.withAlpha (0.78f)
                                       : TabLogicTheme::kWalnutRail.withAlpha (0.85f));
        g.drawRoundedRectangle (b, 4.5f, 0.95f);

        // Crisp vintage amber chevron arrow
        const float ax = static_cast<float> (width) - 12.0f;
        const float ay = static_cast<float> (height) * 0.5f - 1.5f;
        juce::Path chev;
        chev.startNewSubPath (ax - 3.5f, ay);
        chev.lineTo (ax, ay + 3.8f);
        chev.lineTo (ax + 3.5f, ay);
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (box.isEnabled() ? 0.92f : 0.35f));
        g.strokePath (chev, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Font getComboBoxFont (juce::ComboBox& box) override
    {
        return TabLogicTheme::uiFont (juce::jlimit (9.5f, 11.8f, static_cast<float> (box.getHeight()) * 0.46f), true);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        auto b = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height));
        juce::ColourGradient bg (TabLogicTheme::kHeaderBg.brighter (0.04f), 0.0f, 0.0f,
                                 TabLogicTheme::kForestBg.darker (0.05f), 0.0f, b.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (TabLogicTheme::kWalnutRail);
        g.drawRoundedRectangle (b.reduced (0.6f), 6.0f, 1.2f);
        TabLogicTheme::drawTapeThread (g, 4.0f, 1.0f, b.getWidth() - 8.0f);
    }

    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& sectionName) override
    {
        g.setFont (TabLogicTheme::uiFont (9.4f, true));
        g.setColour (TabLogicTheme::kAmberTape);
        g.drawFittedText (sectionName.toUpperCase(), area.reduced (10, 2), juce::Justification::centredLeft, 1);
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.55f));
        g.drawHorizontalLine (area.getBottom() - 1, static_cast<float> (area.getX() + 8), static_cast<float> (area.getRight() - 8));
    }

    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                            const bool isSeparator, const bool isActive, const bool isHighlighted,
                            const bool isTicked, const bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon,
                            const juce::Colour* textColourToUse) override
    {
        if (isSeparator)
        {
            auto r = area.reduced (10, 0).withSizeKeepingCentre (area.getWidth() - 20, 1);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.65f));
            g.fillRect (r);
            return;
        }

        auto r = area.reduced (4, 1);
        if (isHighlighted && isActive)
        {
            g.setColour (TabLogicTheme::kMenuActive.brighter (0.10f));
            g.fillRoundedRectangle (r.toFloat(), 4.5f);
            g.setColour (TabLogicTheme::kAmberTape);
            g.fillRoundedRectangle (static_cast<float> (r.getX() + 1), static_cast<float> (r.getY() + 3),
                                    2.5f, static_cast<float> (r.getHeight() - 6), 1.2f);
        }

        auto content = r.reduced (8, 0);
        if (icon != nullptr)
        {
            icon->drawWithin (g, content.removeFromLeft (18).toFloat().reduced (2.0f), juce::RectanglePlacement::centred, 1.0f);
            content.removeFromLeft (4);
        }
        else if (isTicked)
        {
            auto dotR = content.removeFromLeft (14);
            g.setColour (TabLogicTheme::kAmberTape);
            g.fillEllipse (dotR.toFloat().getCentreX() - 3.2f, dotR.toFloat().getCentreY() - 3.2f, 6.4f, 6.4f);
        }
        else
        {
            content.removeFromLeft (14);
        }

        if (hasSubMenu)
        {
            auto arrowR = content.removeFromRight (14).toFloat();
            juce::Path p;
            p.startNewSubPath (arrowR.getCentreX() - 2.0f, arrowR.getCentreY() - 3.5f);
            p.lineTo (arrowR.getCentreX() + 2.5f, arrowR.getCentreY());
            p.lineTo (arrowR.getCentreX() - 2.0f, arrowR.getCentreY() + 3.5f);
            g.setColour (isHighlighted ? TabLogicTheme::kLcdText : TabLogicTheme::kAmberTape.withAlpha (0.78f));
            g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        if (shortcutKeyText.isNotEmpty())
        {
            g.setFont (TabLogicTheme::lcdFont (9.4f));
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.80f));
            g.drawText (shortcutKeyText, content.removeFromRight (68), juce::Justification::centredRight, true);
        }

        g.setFont (TabLogicTheme::uiFont (11.2f, isTicked || isHighlighted));
        const auto txtCol = textColourToUse != nullptr ? *textColourToUse
                          : (! isActive ? TabLogicTheme::kMutedCream.withAlpha (0.40f)
                          : (isHighlighted ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText));
        g.setColour (txtCol);
        g.drawFittedText (text, content, juce::Justification::centredLeft, 1);
    }

    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
    {
        juce::TextLayout tl;
        juce::AttributedString s;
        s.setJustification (juce::Justification::centredLeft);
        s.append (tipText, TabLogicTheme::uiFont (11.0f, false), TabLogicTheme::kCreamText);
        tl.createLayout (s, 310.0f);
        const int w = static_cast<int> (std::ceil (tl.getWidth())) + 20;
        const int h = static_cast<int> (std::ceil (tl.getHeight())) + 14;
        return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 14,
                                     screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 10) : screenPos.y + 18,
                                     w, h).constrainedWithin (parentArea);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        auto b = juce::Rectangle<float> (0.5f, 0.5f, static_cast<float> (width) - 1.0f, static_cast<float> (height) - 1.0f);
        juce::ColourGradient bg (TabLogicTheme::kHeaderBg.brighter (0.08f), 0.0f, 0.0f,
                                 TabLogicTheme::kForestBg.darker (0.10f), 0.0f, b.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (b, 5.5f);
        g.setColour (TabLogicTheme::kWalnutRail);
        g.drawRoundedRectangle (b, 5.5f, 1.1f);
        TabLogicTheme::drawTapeThread (g, 4.0f, 1.2f, b.getWidth() - 8.0f);

        juce::TextLayout tl;
        juce::AttributedString s;
        s.setJustification (juce::Justification::centredLeft);
        s.append (text, TabLogicTheme::uiFont (11.0f, false), TabLogicTheme::kCreamText);
        tl.createLayout (s, static_cast<float> (width - 18));
        tl.draw (g, juce::Rectangle<float> (9.0f, 6.0f, static_cast<float> (width - 18), static_cast<float> (height - 10)));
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
            const bool isDbFader = (slider.getMinimum() <= -55.0 && slider.getMaximum() >= 5.0);
            const bool showDbNumbers = (isDbFader && width >= 54);
            const float scaleColW = showDbNumbers ? 24.0f : 0.0f;

            const float trackW = 5.0f;
            const float capH = 22.0f;
            const float topY = static_cast<float> (y) + capH * 0.5f;
            const float botY = static_cast<float> (y + height) - capH * 0.5f;
            const float trackH = juce::jmax (10.0f, botY - topY);

            // Recessed dark console fader plate behind scale + track
            juce::Rectangle<float> well (static_cast<float> (x) + 1.5f, topY - 6.0f,
                                         static_cast<float> (width) - 3.0f, trackH + 12.0f);
            g.setColour (TabLogicTheme::kForestBg.darker (0.32f));
            g.fillRoundedRectangle (well, 4.0f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawRoundedRectangle (well, 4.0f, 0.8f);

            // Shift fader slot slightly right when dB scale numbers are shown so the cap never covers them
            const float faderAreaX = static_cast<float> (x) + scaleColW;
            const float faderAreaW = juce::jmax (24.0f, static_cast<float> (width) - scaleColW);
            const float cx = faderAreaX + faderAreaW * 0.5f;

            // Calibrated console dB scale ticks + main dB numbers (highlighted 0dB unity!)
            if (isDbFader)
            {
                struct DbMark { double db; const char* label; bool priority; };
                static constexpr DbMark kDbMarks[] = {
                    {   6.0, "+6",   true  },
                    {   0.0, "0dB",  true  },
                    {  -6.0, "-6",   false },
                    { -12.0, "-12",  true  },
                    { -24.0, "-24",  false },
                    { -36.0, "-36",  false },
                    { -48.0, "-48",  false },
                    { -60.0, "-inf", true  }
                };

                // Draw calibrated horizontal tick lines for every main dB point
                for (const auto& m : kDbMarks)
                {
                    if (m.db < slider.getMinimum() - 0.01 || m.db > slider.getMaximum() + 0.01)
                        continue;
                    const float prop = static_cast<float> (slider.valueToProportionOfLength (m.db));
                    const float ty = botY - prop * trackH;
                    const bool isUnity = (std::abs (m.db) < 0.01);
                    const float tickLen = isUnity ? 9.5f : (m.priority ? 6.5f : 4.5f);
                    g.setColour (isUnity ? TabLogicTheme::kAmberTape.withAlpha (0.92f)
                                         : (m.priority ? TabLogicTheme::kCreamText.withAlpha (0.36f)
                                                       : TabLogicTheme::kCreamText.withAlpha (0.20f)));
                    const float leftTickStart = juce::jmax (faderAreaX + 1.0f, cx - trackW - tickLen);
                    g.drawHorizontalLine (juce::roundToInt (ty), leftTickStart, cx - trackW - 1.5f);
                    const float rightTickEnd = juce::jmin (well.getRight() - 2.0f, cx + trackW + tickLen);
                    g.drawHorizontalLine (juce::roundToInt (ty), cx + trackW + 1.5f, rightTickEnd);
                }

                // Draw crisp calibrated dB numbers in the left console gutter (collision-safe, unity 0dB always prioritized)
                if (showDbNumbers)
                {
                    std::vector<float> drawnYs;
                    drawnYs.reserve (8);
                    const auto drawLabelIfFits = [&] (const DbMark& m)
                    {
                        if (m.db < slider.getMinimum() - 0.01 || m.db > slider.getMaximum() + 0.01)
                            return;
                        const float prop = static_cast<float> (slider.valueToProportionOfLength (m.db));
                        const float ty = botY - prop * trackH;
                        for (float usedY : drawnYs)
                            if (std::abs (ty - usedY) < 10.5f)
                                return;

                        drawnYs.push_back (ty);
                        const bool isUnity = (std::abs (m.db) < 0.01);
                        g.setFont (TabLogicTheme::lcdFont (isUnity ? 7.8f : 7.4f));
                        g.setColour (isUnity ? TabLogicTheme::kAmberTape
                                             : (m.priority ? TabLogicTheme::kCreamText.withAlpha (0.76f)
                                                           : TabLogicTheme::kMutedCream.withAlpha (0.60f)));
                        juce::Rectangle<float> lblRect (static_cast<float> (x) + 2.0f, ty - 5.5f,
                                                        scaleColW - 2.5f, 11.0f);
                        g.drawText (m.label, lblRect.toNearestInt(), juce::Justification::centredRight, false);
                    };

                    // Pass 1: Unity 0dB first, then +6, -12, -inf
                    drawLabelIfFits (kDbMarks[1]);
                    for (const auto& m : kDbMarks)
                        if (m.priority && std::abs (m.db) >= 0.01)
                            drawLabelIfFits (m);
                    // Pass 2: Secondary points (-6, -24, -36, -48) wherever space permits
                    for (const auto& m : kDbMarks)
                        if (! m.priority)
                            drawLabelIfFits (m);
                }
            }

            // Recessed fader slot with subtle machined rim shadow
            g.setColour (juce::Colour (0xff070a08));
            g.fillRoundedRectangle (cx - trackW * 0.5f, topY, trackW, trackH, 2.2f);
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.drawRoundedRectangle (cx - trackW * 0.5f - 0.5f, topY - 0.5f, trackW + 1.0f, trackH + 1.0f, 2.4f, 0.7f);

            // Pixel-exact alignment between fader cap hairline and calibrated dB scale marks
            const float curProp = static_cast<float> (slider.valueToProportionOfLength (slider.getValue()));
            const float clampedPos = juce::jlimit (topY, botY, botY - curProp * trackH);
            juce::ignoreUnused (sliderPos);

            // Active amber/emerald glow below thumb
            juce::ColourGradient fillGrad (TabLogicTheme::kAmberTape.withAlpha (0.88f), cx, clampedPos,
                                           TabLogicTheme::kForestAccent.withAlpha (0.58f), cx, botY, false);
            g.setGradientFill (fillGrad);
            g.fillRoundedRectangle (cx - trackW * 0.5f + 0.8f, clampedPos, trackW - 1.6f, botY - clampedPos, 1.5f);

            // Sculpted 3D Hardware Console Fader Cap (Brushed Aluminum + Concave Finger Scoop + Milled Ridges)
            const float capW = juce::jmin (27.0f, faderAreaW - 5.0f);
            juce::Rectangle<float> cap (cx - capW * 0.5f, clampedPos - capH * 0.5f, capW, capH);

            // Multi-layered soft cast drop shadow on the console plate
            g.setColour (juce::Colours::black.withAlpha (0.52f));
            g.fillRoundedRectangle (cap.translated (0.0f, 3.0f).expanded (0.5f, 0.5f), 4.0f);
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            g.fillRoundedRectangle (cap.translated (0.0f, 1.4f), 3.5f);

            // Brushed metallic-walnut 3D concave scoop gradient (bright top bevel -> deep finger dip -> raised bottom lip)
            juce::ColourGradient capGrad (juce::Colour (0xff4d5552), cap.getX(), cap.getY(),
                                          juce::Colour (0xff191d1b), cap.getX(), cap.getBottom(), false);
            capGrad.addColour (0.14, juce::Colour (0xff3a423e));
            capGrad.addColour (0.42, juce::Colour (0xff202623));
            capGrad.addColour (0.58, juce::Colour (0xff1c211f));
            capGrad.addColour (0.82, juce::Colour (0xff343c39));
            g.setGradientFill (capGrad);
            g.fillRoundedRectangle (cap, 3.2f);

            // Subtle milled horizontal grip grooves above & below center hairline
            g.setColour (juce::Colours::black.withAlpha (0.38f));
            g.drawHorizontalLine (juce::roundToInt (cap.getY() + 4.5f), cap.getX() + 3.0f, cap.getRight() - 3.0f);
            g.drawHorizontalLine (juce::roundToInt (cap.getBottom() - 5.0f), cap.getX() + 3.0f, cap.getRight() - 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.14f));
            g.drawHorizontalLine (juce::roundToInt (cap.getY() + 5.5f), cap.getX() + 3.0f, cap.getRight() - 3.0f);
            g.drawHorizontalLine (juce::roundToInt (cap.getBottom() - 4.0f), cap.getX() + 3.0f, cap.getRight() - 3.0f);

            // Crisp top specular highlight + chamfered metallic border
            g.setColour (juce::Colours::white.withAlpha (0.32f));
            g.drawHorizontalLine (static_cast<int> (cap.getY() + 1.0f), cap.getX() + 2.5f, cap.getRight() - 2.5f);
            g.setColour (TabLogicTheme::kAmberEdge.withAlpha (0.68f));
            g.drawRoundedRectangle (cap, 3.2f, 0.9f);

            // Tactile gold halo flash when a ProsodyVolumeSlider snaps onto 0.0 dB unity detent!
            const float unityPulse = static_cast<float> (slider.getProperties().getWithDefault ("prosodyUnityPulse", 0.0));
            if (unityPulse > 0.01f)
            {
                g.setColour (TabLogicTheme::kLcdText.withAlpha (0.45f * unityPulse));
                g.drawRoundedRectangle (cap.expanded (2.5f + (1.0f - unityPulse) * 4.0f), 4.5f, 1.6f);
            }

            // Crisp glowing center unity hairline (white-amber contrast for instant dB reading)
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillRect (cap.getX() + 2.0f, cap.getCentreY() - 1.4f, cap.getWidth() - 4.0f, 2.8f);
            g.setColour (unityPulse > 0.05f ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
            g.fillRect (cap.getX() + 2.5f, cap.getCentreY() - 0.75f, cap.getWidth() - 5.0f, 1.5f);
            return;
        }

        if (style == juce::Slider::LinearHorizontal)
        {
            const bool isDbSlider = (slider.getMinimum() <= -55.0 && slider.getMaximum() >= 5.0);
            const bool compactPill = (! isDbSlider && height <= 28);

            if (compactPill)
            {
                // Sleek Logic Pro compact horizontal pill slider (Zoom, Quantize Strength/Swing, Velocity, Region Gain)
                const float knobD  = juce::jlimit (10.0f, 13.0f, static_cast<float> (height) - 4.0f);
                const float leftX  = static_cast<float> (x) + knobD * 0.5f + 2.0f;
                const float rightX = static_cast<float> (x + width) - knobD * 0.5f - 2.0f;
                const float trackW = juce::jmax (10.0f, rightX - leftX);
                const float cy     = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
                const float grooveH = 4.0f;

                g.setColour (juce::Colour (0xff0b0f0d));
                g.fillRoundedRectangle (leftX, cy - grooveH * 0.5f, trackW, grooveH, 2.0f);
                g.setColour (juce::Colours::white.withAlpha (0.10f));
                g.drawRoundedRectangle (leftX, cy - grooveH * 0.5f, trackW, grooveH, 2.0f, 0.7f);

                const float prop = static_cast<float> (slider.valueToProportionOfLength (slider.getValue()));
                const float thumbX = leftX + juce::jlimit (0.0f, 1.0f, prop) * trackW;

                if (thumbX > leftX + 1.0f)
                {
                    juce::ColourGradient sGrad (TabLogicTheme::kAmberEdge.withAlpha (0.86f), leftX, cy,
                                                TabLogicTheme::kAmberTape.withAlpha (0.96f), thumbX, cy, false);
                    g.setGradientFill (sGrad);
                    g.fillRoundedRectangle (leftX, cy - grooveH * 0.5f, thumbX - leftX, grooveH, 2.0f);
                }

                juce::Rectangle<float> knob (thumbX - knobD * 0.5f, cy - knobD * 0.5f, knobD, knobD);
                g.setColour (juce::Colours::black.withAlpha (0.48f));
                g.fillEllipse (knob.translated (0.0f, 1.0f));
                juce::ColourGradient kg (TabLogicTheme::kCreamText, knob.getX(), knob.getY(),
                                         TabLogicTheme::kMutedCream.darker (0.18f), knob.getX(), knob.getBottom(), false);
                g.setGradientFill (kg);
                g.fillEllipse (knob);
                g.setColour (slider.isMouseOverOrDragging() ? TabLogicTheme::kLcdText : TabLogicTheme::kAmberEdge.withAlpha (0.72f));
                g.drawEllipse (knob, 0.9f);
                return;
            }

            const float capW = 14.0f;
            const float capH = juce::jlimit (12.0f, 18.0f, static_cast<float> (height) - 3.0f);
            const float leftX  = static_cast<float> (x) + capW * 0.5f + 2.0f;
            const float rightX = static_cast<float> (x + width) - capW * 0.5f - 2.0f;
            const float trackW = juce::jmax (10.0f, rightX - leftX);
            const float cy     = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
            const float grooveH = 5.0f;

            // Recessed charcoal slot track
            g.setColour (juce::Colour (0xff0a0d0b));
            g.fillRoundedRectangle (leftX, cy - grooveH * 0.5f, trackW, grooveH, 2.5f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.55f));
            g.drawRoundedRectangle (leftX, cy - grooveH * 0.5f, trackW, grooveH, 2.5f, 0.75f);

            const float prop = static_cast<float> (slider.valueToProportionOfLength (slider.getValue()));
            const float thumbX = leftX + juce::jlimit (0.0f, 1.0f, prop) * trackW;

            // Warm glowing fill bar from left to thumb
            if (thumbX > leftX + 1.0f)
            {
                juce::ColourGradient fg (TabLogicTheme::kForestAccent.withAlpha (0.75f), leftX, cy,
                                         TabLogicTheme::kAmberTape.withAlpha (0.95f),    thumbX, cy, false);
                g.setGradientFill (fg);
                g.fillRoundedRectangle (leftX + 0.6f, cy - grooveH * 0.5f + 0.7f,
                                        (thumbX - leftX) - 0.6f, grooveH - 1.4f, 1.8f);
            }

            // Crisp 0 dB unity gold tick mark when dB fader
            if (isDbSlider)
            {
                const float uProp = static_cast<float> (slider.valueToProportionOfLength (0.0));
                const float ux = leftX + uProp * trackW;
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
                g.drawVerticalLine (juce::roundToInt (ux), cy - capH * 0.5f, cy + capH * 0.5f);
            }

            // Machined metallic horizontal fader cap
            juce::Rectangle<float> cap (thumbX - capW * 0.5f, cy - capH * 0.5f, capW, capH);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillRoundedRectangle (cap.translated (0.0f, 1.8f), 3.0f);
            juce::ColourGradient cg (TabLogicTheme::kHeaderBg.brighter (0.34f), cap.getX(), cap.getY(),
                                     TabLogicTheme::kPanelDark.darker (0.14f), cap.getX(), cap.getBottom(), false);
            g.setGradientFill (cg);
            g.fillRoundedRectangle (cap, 3.0f);
            // Tactile gold halo flash when a horizontal ProsodyVolumeSlider snaps onto 0.0 dB unity detent!
            const float unityPulse = static_cast<float> (slider.getProperties().getWithDefault ("prosodyUnityPulse", 0.0));
            if (unityPulse > 0.01f)
            {
                g.setColour (TabLogicTheme::kLcdText.withAlpha (0.45f * unityPulse));
                g.drawRoundedRectangle (cap.expanded (2.5f + (1.0f - unityPulse) * 4.0f), 4.5f, 1.5f);
            }
            g.setColour (slider.isMouseOverOrDragging() ? TabLogicTheme::kLcdText : TabLogicTheme::kAmberEdge.withAlpha (0.78f));
            g.drawRoundedRectangle (cap, 3.0f, 0.95f);
            g.setColour (unityPulse > 0.05f ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
            g.fillRect (cap.getCentreX() - 0.8f, cap.getY() + 3.0f, 1.6f, cap.getHeight() - 6.0f);
            return;
        }

        juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0.0f, 0.0f, style, slider);
    }
};

/**
 * Tactile Console Volume Fader with a Magnetic 0 dB Unity Detent (just like an SSL / Logic / A&H fader notch!):
 *  - Gently snaps ("gets stiffer") within +/-0.75 dB of 0.0 dB so landing cleanly on 0.0 dB is effortless.
 *  - Hold Shift while dragging for smooth detent-free fine 0.1 dB micro-adjustments.
 */
namespace TabLogicFaderDetent
{
    inline double applyUnityDetent (double rawDb, bool fineShiftHeld = false) noexcept
    {
        if (! fineShiftHeld && std::abs (rawDb) <= 0.75)
            return 0.0;
        return rawDb;
    }
}

struct ProsodyVolumeSlider : public juce::Slider,
                             private juce::Timer
{
    ProsodyVolumeSlider()
    {
        configureWeightedFeel();
    }

    explicit ProsodyVolumeSlider (const juce::String& name) : juce::Slider (name)
    {
        configureWeightedFeel();
    }

    ~ProsodyVolumeSlider() override { stopTimer(); }

    void configureWeightedFeel()
    {
        // Slowed, weighted console fader response (no jarring click-jumps; silky precision; Shift for ultra-fine!)
        setSliderSnapsToMousePosition (false);
        setVelocityBasedMode (true);
        setVelocityModeParameters (0.45, 1, 0.08, false);
        setMouseDragSensitivity (320);
    }

    double snapValue (double attemptedValue, DragMode dragMode) override
    {
        if (dragMode != notDragging)
        {
            const double snapped = TabLogicFaderDetent::applyUnityDetent (
                attemptedValue, juce::ModifierKeys::getCurrentModifiers().isShiftDown());
            if (snapped == 0.0 && ! wasAtUnity)
            {
                wasAtUnity = true;
                unityPulseMs = juce::Time::getMillisecondCounterHiRes();
                getProperties().set ("prosodyUnityPulse", 1.0);
                if (! isTimerRunning()) startTimerHz (60);
                repaint();
            }
            else if (snapped != 0.0)
            {
                wasAtUnity = false;
            }
            attemptedValue = snapped;
        }
        return juce::Slider::snapValue (attemptedValue, dragMode);
    }

private:
    void timerCallback() override
    {
        const double elapsed = juce::Time::getMillisecondCounterHiRes() - unityPulseMs;
        if (elapsed >= 240.0)
        {
            getProperties().set ("prosodyUnityPulse", 0.0);
            stopTimer();
        }
        else
        {
            getProperties().set ("prosodyUnityPulse", 1.0 - (elapsed / 240.0));
        }
        repaint();
    }

    bool wasAtUnity = false;
    double unityPulseMs = -1000.0;
};

struct TabLogicRightClickButton : public juce::TextButton
{
    using juce::TextButton::TextButton;
    std::function<void ()> onRightClick;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onRightClick)
        {
            onRightClick();
            return;
        }
        juce::TextButton::mouseDown (e);
    }
};

/**
 * Clean Logic Pro Local Menu Dropdown Button ("Edit", "Functions", "View") with crisp vector chevron
 * and calm frameless-until-hovered studio appearance (no ugly ASCII "v" characters!).
 */
struct LogicDropdownButton : public juce::Button
{
    explicit LogicDropdownButton (const juce::String& labelText) : juce::Button (labelText) {}

    void paintButton (juce::Graphics& g, bool hl, bool down) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        if (down || hl)
        {
            g.setColour (down ? TabLogicTheme::kHeaderBg.brighter (0.14f)
                              : TabLogicTheme::kHeaderBg.withAlpha (0.85f));
            g.fillRoundedRectangle (b, 4.5f);
            g.setColour (TabLogicTheme::kCreamText.withAlpha (0.16f));
            g.drawRoundedRectangle (b, 4.5f, 0.8f);
        }

        auto textArea = b.withTrimmedLeft (6.0f).withTrimmedRight (14.0f);
        g.setColour (hl || down ? TabLogicTheme::kCreamText : TabLogicTheme::kCreamText.withAlpha (0.84f));
        g.setFont (TabLogicTheme::uiFont (11.0f, false));
        g.drawText (getButtonText(), textArea.toNearestInt(), juce::Justification::centredLeft, false);

        // Crisp vector downward chevron
        const float cx = b.getRight() - 8.5f;
        const float cy = b.getCentreY() - 1.2f;
        juce::Path chev;
        chev.startNewSubPath (cx - 3.0f, cy);
        chev.lineTo (cx, cy + 3.2f);
        chev.lineTo (cx + 3.0f, cy);
        g.setColour (hl || down ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream.withAlpha (0.72f));
        g.strokePath (chev, juce::PathStrokeType (1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
};

/** Crisp Logic Pro Double-Headed Zoom Axis Icon (Vertical <-> or Horizontal <->) beside compact pill sliders. */
struct LogicZoomIcon : public juce::Component
{
    bool horizontal = true;
    explicit LogicZoomIcon (bool isHorizontal) : horizontal (isHorizontal) { setInterceptsMouseClicks (false, false); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const float cx = b.getCentreX(), cy = b.getCentreY();
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.75f));
        if (horizontal)
        {
            g.drawLine (cx - 5.0f, cy, cx + 5.0f, cy, 1.2f);
            juce::Path l, r;
            l.addTriangle (cx - 6.2f, cy, cx - 3.2f, cy - 2.6f, cx - 3.2f, cy + 2.6f);
            r.addTriangle (cx + 6.2f, cy, cx + 3.2f, cy - 2.6f, cx + 3.2f, cy + 2.6f);
            g.fillPath (l);
            g.fillPath (r);
        }
        else
        {
            g.drawLine (cx, cy - 5.0f, cx, cy + 5.0f, 1.2f);
            juce::Path u, d;
            u.addTriangle (cx, cy - 6.2f, cx - 2.6f, cy - 3.2f, cx + 2.6f, cy - 3.2f);
            d.addTriangle (cx, cy + 6.2f, cx - 2.6f, cy + 3.2f, cx + 2.6f, cy + 3.2f);
            g.fillPath (u);
            g.fillPath (d);
        }
    }
};
