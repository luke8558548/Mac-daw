#pragma once

#include <JuceHeader.h>
#include "TabLogicLookAndFeel.h"
#include "LiveMidiMapper.h"
#include "LiveKeysEngine.h"

#include <array>
#include <cmath>
#include <functional>

//==============================================================================
/**
 * Nord Stage 4 / Ableton Macro tactile rotary hardware knob with glowing arc,
 * machined metallic cap, top label, and crisp numeric readout.
 */
class NordRotaryKnob : public juce::Component
{
public:
    NordRotaryKnob (const juce::String& labelText = {},
                    juce::Colour accentCol = TabLogicTheme::kAmberTape,
                    float defaultVal01 = 0.5f,
                    bool bipolarCenter = false)
        : label (labelText), accent (accentCol), defaultVal (defaultVal01), value (defaultVal01), bipolar (bipolarCenter)
    {
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    }

    void setValue (float v01, bool notify = false)
    {
        value = juce::jlimit (0.0f, 1.0f, v01);
        repaint();
        if (notify && onValueChanged) onValueChanged (value);
    }
    float getValue() const noexcept { return value; }
    void setActive (bool isOn) { active = isOn; repaint(); }
    void setCompactInline (bool isCompact) { compactInline = isCompact; repaint(); }

    /** Bitwig-style Animated Parameter Ring: pulse a glowing modulation halo when driven by a Macro, MIDI CC, or Pedal! */
    void pulseActivity (juce::Colour ringCol = juce::Colours::transparentBlack)
    {
        modHaloColour = ringCol.isTransparent() ? accent : ringCol;
        lastModMs = juce::Time::getMillisecondCounterHiRes();
        repaint();
    }

    bool isModHaloActive() const noexcept
    {
        return lastModMs > 0.0 && (juce::Time::getMillisecondCounterHiRes() - lastModMs) < 920.0;
    }

    std::function<juce::String (float)> formatValue;
    std::function<void (float)> onValueChanged;

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds();
        juce::Rectangle<int> topR, botR;
        if (compactInline)
        {
            auto rightText = b.withTrimmedLeft (juce::jmin (b.getWidth() - 26, 28));
            topR = rightText.removeFromTop (rightText.getHeight() / 2);
            botR = rightText;
            b = b.withWidth (juce::jmin (b.getWidth(), 28));
        }
        else
        {
            topR = b.removeFromTop (11);
            botR = b.removeFromBottom (11);
        }

        g.setColour (active ? TabLogicTheme::kMutedCream : TabLogicTheme::kMutedCream.withAlpha (0.38f));
        g.setFont (TabLogicTheme::uiFont (compactInline ? 7.6f : 7.8f, true));
        g.drawText (label, topR, compactInline ? juce::Justification::centredLeft : juce::Justification::centred, true);

        const int maxSz = compactInline ? 24 : 38;
        const int sz = juce::jlimit (18, maxSz, juce::jmin (b.getWidth(), b.getHeight()));
        auto kr = b.withSizeKeepingCentre (sz, sz).toFloat().reduced (1.5f);
        const float r = kr.getWidth() * 0.5f;
        const float cx = kr.getCentreX();
        const float cy = kr.getCentreY();

        constexpr float startAng = juce::MathConstants<float>::pi * 1.25f;
        constexpr float endAng   = juce::MathConstants<float>::pi * 2.75f;
        const float curAng = startAng + value * (endAng - startAng);
        const float midAng = 0.5f * (startAng + endAng);

        juce::ColourGradient capGrad (hovered || dragging ? TabLogicTheme::kHeaderBg.brighter (0.28f)
                                                          : TabLogicTheme::kHeaderBg.brighter (0.10f),
                                      cx, cy - r,
                                      TabLogicTheme::kForestBg.darker (0.42f),
                                      cx, cy + r, false);
        g.setGradientFill (capGrad);
        g.fillEllipse (cx - r + 2.0f, cy - r + 2.0f, (r - 2.0f) * 2.0f, (r - 2.0f) * 2.0f);

        juce::Path bgArc;
        bgArc.addCentredArc (cx, cy, r - 0.8f, r - 0.8f, 0.0f, startAng, endAng, true);
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.85f));
        g.strokePath (bgArc, juce::PathStrokeType (compactInline ? 2.0f : 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const auto arcCol = active ? accent : TabLogicTheme::kMutedCream.withAlpha (0.28f);
        juce::Path valArc;
        if (bipolar)
            valArc.addCentredArc (cx, cy, r - 0.8f, r - 0.8f, 0.0f, juce::jmin (midAng, curAng), juce::jmax (midAng, curAng), true);
        else if (value > 0.01f)
            valArc.addCentredArc (cx, cy, r - 0.8f, r - 0.8f, 0.0f, startAng, curAng, true);
        if ((hovered || dragging) && active)
        {
            g.setColour (arcCol.withAlpha (dragging ? 0.32f : 0.18f));
            g.strokePath (valArc, juce::PathStrokeType (compactInline ? 4.4f : 5.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (arcCol);
        g.strokePath (valArc, juce::PathStrokeType (compactInline ? 2.2f : 2.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Bitwig-style Animated Parameter Ring Halo when driven by Macro / MIDI CC / Pedal!
        if (lastModMs > 0.0)
        {
            const double age = juce::Time::getMillisecondCounterHiRes() - lastModMs;
            if (age < 920.0)
            {
                const float alpha = static_cast<float> (1.0 - (age / 920.0));
                const float haloR = r + 1.4f + (1.0f - alpha) * 1.8f;
                juce::Path haloArc;
                haloArc.addCentredArc (cx, cy, haloR, haloR, 0.0f, startAng, curAng, true);
                g.setColour (modHaloColour.brighter (0.35f).withAlpha (alpha * 0.85f));
                g.strokePath (haloArc, juce::PathStrokeType (compactInline ? 2.4f : 3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (modHaloColour.withAlpha (alpha * 0.24f));
                g.drawEllipse (cx - haloR, cy - haloR, haloR * 2.0f, haloR * 2.0f, 1.4f);
            }
        }

        const float px = cx + std::sin (curAng) * (r - 3.0f);
        const float py = cy - std::cos (curAng) * (r - 3.0f);
        g.setColour (active ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.42f));
        g.drawLine (cx, cy, px, py, compactInline ? 1.5f : 1.8f);

        juce::String valTxt = formatValue ? formatValue (value)
                                          : (bipolar ? ((value >= 0.5f ? "+" : "") + juce::String (juce::roundToInt ((value - 0.5f) * 24.0f)) + "dB")
                                                     : (juce::String (juce::roundToInt (value * 100.0f)) + "%"));
        g.setColour (dragging ? TabLogicTheme::kLcdText : (active ? arcCol.brighter (0.18f) : TabLogicTheme::kMutedCream.withAlpha (0.35f)));
        g.setFont (TabLogicTheme::lcdFont (compactInline ? 7.8f : 8.0f));
        g.drawText (valTxt, botR, compactInline ? juce::Justification::centredLeft : juce::Justification::centred, true);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hovered = false; repaint(); }
    void mouseDown  (const juce::MouseEvent& e) override { dragging = true; startY = e.y; startVal = value; repaint(); }
    void mouseDrag  (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const float sens = e.mods.isShiftDown() ? 0.0014f : 0.0038f;
        setValue (startVal + static_cast<float> (startY - e.y) * sens, true);
        pulseActivity (accent);
    }
    void mouseUp (const juce::MouseEvent&) override { dragging = false; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { setValue (defaultVal, true); pulseActivity (TabLogicTheme::kLcdText); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float d = (std::abs (w.deltaX) > std::abs (w.deltaY)) ? -w.deltaX : w.deltaY;
        if (std::abs (d) > 0.001f)
        {
            setValue (value + d * (e.mods.isShiftDown() ? 0.025f : 0.08f), true);
            pulseActivity (accent);
        }
    }

private:
    juce::String label;
    juce::Colour accent;
    float defaultVal = 0.5f, value = 0.5f;
    bool bipolar = false, active = true, hovered = false, dragging = false, compactInline = false;
    int startY = 0;
    float startVal = 0.5f;
    double lastModMs = 0.0;
    juce::Colour modHaloColour { TabLogicTheme::kAmberTape };
};

//==============================================================================
/**
 * MainStage / Sunday Keys x Ableton Live Refined 88-Key Stage Keyboard & Zone Editor:
 *  - Large 58px 3D glossy Ivory & Ebony 88-key piano with colour-coded active layer strips
 *    painted directly across the keys (just like MainStage & Sunday Keys!)
 *  - Clickable/playable keys with mouse to audition your stacked plugins & FX live!
 *  - Live incoming MIDI note glow + Last Played Note pill
 *  - Spacious draggable Ableton Key-Zone & Velocity-Zone bars with Option+Drag Crossfade ramps!
 */
class AbletonKeyZoneMap : public juce::Component
{
public:
    enum class Mode { KeyZones, VelZones };

    struct ChainZone
    {
        juce::String name;
        juce::Colour colour;
        bool enabled = true;
        int lowNote = 21, highNote = 108;
        int fadeLow = 0, fadeHigh = 0;
        int minVel = 1, maxVel = 127;
    };

    AbletonKeyZoneMap()
    {
        zones[0] = { "1. Piano",   juce::Colour (0xff46b5d8), true,  21, 108, 0, 0, 1, 127 };
        zones[1] = { "2. Pad",     juce::Colour (0xff9b66e0), false, 36, 108, 4, 0, 1, 127 };
        zones[2] = { "3. Lead",    juce::Colour (0xffe08b3e), false, 55, 108, 3, 0, 1, 127 };
        zones[3] = { "4. Bass",    juce::Colour (0xff46c77c), false, 21, 59,  0, 4, 1, 127 };
        zones[4] = { "5. E-Piano", juce::Colour (0xffe5c14b), false, 21, 108, 0, 0, 1, 127 };
        zones[5] = { "6. Strings", juce::Colour (0xffd96387), false, 36, 108, 4, 0, 1, 127 };
        zones[6] = { "7. Organ",   juce::Colour (0xff5cd4f2), false, 21, 108, 0, 0, 1, 127 };
        zones[7] = { "8. Extra",   juce::Colour (0xffa7d65c), false, 21, 108, 0, 0, 1, 127 };
    }

    void setMode (Mode m) { mode = m; repaint(); }
    Mode getMode() const noexcept { return mode; }
    void setVisibleLayerCount (int count) { visibleLayerCount = juce::jlimit (4, kMaxStageKeysLayers, count); repaint(); }
    int  getVisibleLayerCount() const noexcept { return visibleLayerCount; }

    std::array<ChainZone, kMaxStageKeysLayers> zones;
    int visibleLayerCount = 4;
    std::function<void (int chainIdx)> onZoneChanged;
    std::function<void (int midiNote, bool isDown)> onKeyboardPlayNote;
    std::function<void (int chainIdx)> onRequestLearnSplit;

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0d1210));
        g.fillRoundedRectangle (b, 6.5f);

        const float leftCol = 70.0f;
        const float pianoH  = juce::jlimit (48.0f, 68.0f, b.getHeight() * 0.34f);
        auto pianoArea = b.withTrimmedLeft (leftCol).removeFromTop (pianoH).reduced (2.0f, 3.0f);
        auto rowsArea  = b.withTrimmedTop (pianoH + 2.0f).reduced (2.0f, 3.0f);

        // Left-top badge (KEY ZONES + live last-played note indicator!)
        {
            auto corner = b.withWidth (leftCol).withHeight (pianoH).reduced (4.0f, 4.0f);
            g.setColour (TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (corner, 4.5f);
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (8.2f, true));
            g.drawText (mode == Mode::KeyZones ? "KEY ZONES" : "VEL ZONES",
                        corner.removeFromTop (15.0f).toNearestInt(), juce::Justification::centred);
            const int lastN = LiveMidiActivityTracker::instance().lastNote.load (std::memory_order_relaxed);
            g.setColour (lastN >= 0 ? TabLogicTheme::kLcdText : TabLogicTheme::kMutedCream.withAlpha (0.5f));
            g.setFont (TabLogicTheme::lcdFont (11.5f));
            g.drawText (lastN >= 0 ? noteLabel (lastN) : "88-KEY", corner.toNearestInt(), juce::Justification::centred);
        }

        // Top Stage Piano (MainStage / Sunday Keys glossy 3D 88-key keyboard!) or Velocity Spectrum
        if (mode == Mode::KeyZones)
        {
            // Dark crimson-walnut keybed felt strip above keys (Nord / grand piano touch!)
            g.setColour (juce::Colour (0xff5c1f1b));
            g.fillRect (pianoArea.getX(), pianoArea.getY(), pianoArea.getWidth(), 3.0f);

            const float keyTop = pianoArea.getY() + 3.0f;
            const float keyH   = pianoArea.getHeight() - 3.0f;
            const float noteW  = pianoArea.getWidth() / 88.0f;
            auto& tracker = LiveMidiActivityTracker::instance();

            // 1. Sculpted 3D White Keys
            for (int n = 21; n <= 108; ++n)
            {
                const int pc = n % 12;
                const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
                if (isBlack) continue;
                const float nx = pianoArea.getX() + static_cast<float> (n - 21) * noteW;
                const float kw = juce::jmax (2.0f, noteW * 1.54f);
                const bool held = tracker.isNoteHeld (n) || (mousePlayingNote == n);

                juce::ColourGradient wg (held ? TabLogicTheme::kAmberTape.brighter (0.20f) : juce::Colour (0xfff2ede2),
                                         nx, keyTop,
                                         held ? TabLogicTheme::kAmberEdge : juce::Colour (0xffcdc5b4),
                                         nx, keyTop + keyH, false);
                g.setGradientFill (wg);
                g.fillRoundedRectangle (nx, keyTop, kw, keyH, 1.5f);
                g.setColour (juce::Colours::black.withAlpha (0.30f));
                g.drawVerticalLine (static_cast<int> (nx), keyTop, keyTop + keyH);
            }

            // 2. MainStage / Sunday Keys Colour-Coded Active Layer Strips painted right onto the lower key front!
            for (int zi = 0; zi < visibleLayerCount; ++zi)
            {
                const auto& z = zones[static_cast<size_t> (zi)];
                if (! z.enabled) continue;
                const float zx1 = pianoArea.getX() + static_cast<float> (z.lowNote - 21) * noteW;
                const float zx2 = pianoArea.getX() + static_cast<float> (z.highNote - 21 + 1) * noteW;
                const float sy = keyTop + keyH - 3.5f - static_cast<float> (zi) * (visibleLayerCount > 4 ? 2.1f : 3.0f);
                g.setColour (z.colour.withAlpha (0.85f));
                g.fillRect (zx1, sy, juce::jmax (4.0f, zx2 - zx1), visibleLayerCount > 4 ? 1.8f : 2.3f);
            }

            // 3. Sculpted 3D Ebony Black Keys
            for (int n = 21; n <= 108; ++n)
            {
                const int pc = n % 12;
                const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
                if (! isBlack) continue;
                const float nx = pianoArea.getX() + static_cast<float> (n - 21) * noteW;
                const float kw = juce::jmax (1.8f, noteW * 0.94f);
                const float bh = keyH * 0.62f;
                const bool held = tracker.isNoteHeld (n) || (mousePlayingNote == n);

                juce::ColourGradient bg (held ? juce::Colour (0xff5cd4f2) : juce::Colour (0xff2b302d),
                                         nx, keyTop,
                                         held ? juce::Colour (0xff275d73) : juce::Colour (0xff0c0f0e),
                                         nx, keyTop + bh, false);
                g.setGradientFill (bg);
                g.fillRoundedRectangle (nx, keyTop, kw, bh, 1.5f);
                g.setColour (juce::Colours::white.withAlpha (0.12f));
                g.drawHorizontalLine (static_cast<int> (keyTop + 1.0f), nx + 0.5f, nx + kw - 0.5f);
            }

            // 4. Crisp Octave C1..C7 Labels
            g.setFont (TabLogicTheme::lcdFont (8.0f));
            for (int oct = 1; oct <= 7; ++oct)
            {
                const int cn = (oct + 1) * 12;
                const float cx = pianoArea.getX() + static_cast<float> (cn - 21) * noteW;
                g.setColour (juce::Colours::black.withAlpha (0.72f));
                g.drawText ("C" + juce::String (oct), static_cast<int> (cx) + 1, static_cast<int> (keyTop + keyH - 13.0f),
                            22, 11, juce::Justification::centredLeft);
            }
        }
        else
        {
            juce::ColourGradient vg (juce::Colour (0xff6258cc), pianoArea.getX(), pianoArea.getY(),
                                     juce::Colour (0xffeb403c), pianoArea.getRight(), pianoArea.getY(), false);
            vg.addColour (0.35, juce::Colour (0xff2cc4b8));
            vg.addColour (0.68, juce::Colour (0xff5ec654));
            vg.addColour (0.85, juce::Colour (0xffebb438));
            g.setGradientFill (vg);
            g.fillRoundedRectangle (pianoArea.reduced (2.0f, 12.0f), 5.0f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (9.8f));
            g.drawText ("1 (ppp - Soft)",  pianoArea.toNearestInt().reduced (10, 0), juce::Justification::centredLeft);
            g.drawText ("64 (mf - Medium)", pianoArea.toNearestInt(),                 juce::Justification::centred);
            g.drawText ("127 (fff - Hard)", pianoArea.toNearestInt().reduced (10, 0), juce::Justification::centredRight);
        }

        // Dynamic Ableton Horizontal Zone Bars (4..8 layers!) directly below the 88-key piano!
        const float rowH = rowsArea.getHeight() / static_cast<float> (juce::jmax (1, visibleLayerCount));
        const float barX0 = pianoArea.getX();
        const float barW  = pianoArea.getWidth();

        for (int i = 0; i < visibleLayerCount; ++i)
        {
            const auto& z = zones[static_cast<size_t> (i)];
            const float ry = rowsArea.getY() + static_cast<float> (i) * rowH;

            g.setColour (i % 2 == 0 ? juce::Colours::white.withAlpha (0.025f) : juce::Colours::transparentBlack);
            g.fillRect (b.getX() + 1.0f, ry, b.getWidth() - 2.0f, rowH);

            g.setColour (z.enabled ? z.colour.brighter (0.22f) : TabLogicTheme::kMutedCream.withAlpha (0.40f));
            g.setFont (TabLogicTheme::uiFont (9.4f, true));
            g.drawText (z.name, 7, static_cast<int> (ry), static_cast<int> (leftCol) - 10, static_cast<int> (rowH),
                        juce::Justification::centredLeft, true);

            const float minV  = (mode == Mode::KeyZones) ? 21.0f : 1.0f;
            const float maxV  = (mode == Mode::KeyZones) ? 108.0f : 127.0f;
            const float curLo = static_cast<float> (mode == Mode::KeyZones ? z.lowNote : z.minVel);
            const float curHi = static_cast<float> (mode == Mode::KeyZones ? z.highNote : z.maxVel);

            const float x1 = barX0 + ((curLo - minV) / (maxV - minV)) * barW;
            const float x2 = barX0 + ((curHi - minV) / (maxV - minV)) * barW;
            juce::Rectangle<float> zb (x1, ry + 2.5f, juce::jmax (18.0f, x2 - x1), rowH - 5.0f);

            juce::ColourGradient zg (z.colour.darker (0.18f).withAlpha (z.enabled ? 0.80f : 0.24f), zb.getX(), zb.getY(),
                                     z.colour.darker (0.48f).withAlpha (z.enabled ? 0.85f : 0.26f), zb.getX(), zb.getBottom(), false);
            g.setGradientFill (zg);
            g.fillRoundedRectangle (zb, 4.0f);

            // Ableton Key-Zone Crossfade Ramps
            if (mode == Mode::KeyZones)
            {
                const float pxPerNote = barW / 87.0f;
                if (z.fadeLow > 0)
                {
                    const float fw = juce::jmin (zb.getWidth() * 0.45f, static_cast<float> (z.fadeLow) * pxPerNote);
                    juce::Path fp;
                    fp.addTriangle (zb.getX(), zb.getY(), zb.getX() + fw, zb.getY(), zb.getX(), zb.getBottom());
                    g.setColour (juce::Colours::black.withAlpha (0.45f));
                    g.fillPath (fp);
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (0.72f));
                    g.drawLine (zb.getX(), zb.getBottom(), zb.getX() + fw, zb.getY(), 1.3f);
                }
                if (z.fadeHigh > 0)
                {
                    const float fw = juce::jmin (zb.getWidth() * 0.45f, static_cast<float> (z.fadeHigh) * pxPerNote);
                    juce::Path fp;
                    fp.addTriangle (zb.getRight(), zb.getY(), zb.getRight() - fw, zb.getY(), zb.getRight(), zb.getBottom());
                    g.setColour (juce::Colours::black.withAlpha (0.45f));
                    g.fillPath (fp);
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (0.72f));
                    g.drawLine (zb.getRight(), zb.getBottom(), zb.getRight() - fw, zb.getY(), 1.3f);
                }
            }

            // Crisp glowing split edge grips
            g.setColour (z.enabled ? z.colour.brighter (0.40f) : z.colour.withAlpha (0.38f));
            g.drawRoundedRectangle (zb, 4.0f, 1.2f);
            g.fillRect (zb.getX() + 1.5f, zb.getY() + 3.0f, 3.0f, zb.getHeight() - 6.0f);
            g.fillRect (zb.getRight() - 4.5f, zb.getY() + 3.0f, 3.0f, zb.getHeight() - 6.0f);

            if (zb.getWidth() >= 54.0f)
            {
                const juce::String rTxt = (mode == Mode::KeyZones)
                    ? (noteLabel (z.lowNote) + " - " + noteLabel (z.highNote)
                       + ((z.fadeLow > 0 || z.fadeHigh > 0) ? "  [Crossfade]" : ""))
                    : ("Velocity " + juce::String (z.minVel) + " - " + juce::String (z.maxVel));
                g.setColour (TabLogicTheme::kCreamText.withAlpha (z.enabled ? 0.96f : 0.48f));
                g.setFont (TabLogicTheme::lcdFont (8.6f));
                g.drawText (rTxt, zb.toNearestInt().reduced (8, 0), juce::Justification::centred, true);
            }
        }

        // Live vertical playhead bars down through the zone map for held keys
        if (mode == Mode::KeyZones)
        {
            auto& tracker = LiveMidiActivityTracker::instance();
            const float noteW = barW / 88.0f;
            for (int n = 21; n <= 108; ++n)
            {
                if (tracker.isNoteHeld (n) || mousePlayingNote == n)
                {
                    const float nx = barX0 + (static_cast<float> (n - 21) + 0.5f) * noteW;
                    g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.82f));
                    g.fillRect (nx - 1.0f, rowsArea.getY(), 2.0f, rowsArea.getHeight());
                }
            }
        }

        g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.80f));
        g.drawRoundedRectangle (b.reduced (0.5f), 6.5f, 1.1f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const float leftCol = 70.0f;
        const float pianoH  = juce::jlimit (48.0f, 68.0f, static_cast<float> (getHeight()) * 0.34f);

        // 1. Click on the 88-Key Stage Piano -> play live note through the entire Keys Stack + FX!
        if (mode == Mode::KeyZones && e.position.x >= leftCol && e.position.y < pianoH)
        {
            const float barW = juce::jmax (40.0f, static_cast<float> (getWidth()) - leftCol - 4.0f);
            const int note = juce::jlimit (21, 108, 21 + static_cast<int> (((e.position.x - leftCol - 2.0f) / barW) * 88.0f));
            mousePlayingNote = note;
            if (onKeyboardPlayNote) onKeyboardPlayNote (note, true);
            repaint();
            return;
        }

        auto rowsArea = getLocalBounds().toFloat().withTrimmedTop (pianoH + 2.0f).reduced (2.0f, 3.0f);
        if (e.position.x < leftCol || e.position.y < rowsArea.getY()) return;

        const float rowH = rowsArea.getHeight() / static_cast<float> (juce::jmax (1, visibleLayerCount));
        const int idx = juce::jlimit (0, visibleLayerCount - 1, static_cast<int> ((e.position.y - rowsArea.getY()) / rowH));
        auto& z = zones[static_cast<size_t> (idx)];

        const float barW = juce::jmax (40.0f, static_cast<float> (getWidth()) - leftCol - 4.0f);
        const float minV  = (mode == Mode::KeyZones) ? 21.0f : 1.0f;
        const float maxV  = (mode == Mode::KeyZones) ? 108.0f : 127.0f;
        const float curLo = static_cast<float> (mode == Mode::KeyZones ? z.lowNote : z.minVel);
        const float curHi = static_cast<float> (mode == Mode::KeyZones ? z.highNote : z.maxVel);
        const float x1 = leftCol + 2.0f + ((curLo - minV) / (maxV - minV)) * barW;
        const float x2 = leftCol + 2.0f + ((curHi - minV) / (maxV - minV)) * barW;

        if (e.mods.isPopupMenu() && mode == Mode::KeyZones)
        {
            juce::PopupMenu m;
            m.addSectionHeader (z.name + "  KEY SPLIT & CROSSFADE");
            m.addItem (8, "Learn Split from Keyboard (Play Low -> High)...");
            m.addSeparator();
            m.addItem (1, "No Fade (Hard Split)",         true, z.fadeLow == 0 && z.fadeHigh == 0);
            m.addItem (2, "Fade-In Low Edge (6 notes)",   true, z.fadeLow > 0 && z.fadeHigh == 0);
            m.addItem (3, "Fade-Out High Edge (6 notes)",  true, z.fadeHigh > 0 && z.fadeLow == 0);
            m.addItem (4, "Smooth Both Edges (6 notes)",   true, z.fadeLow > 0 && z.fadeHigh > 0);
            m.addSeparator();
            m.addItem (5, "Full 88-Key Range (A0-C8)");
            m.addItem (6, "Left Hand / Bass (A0-B3)");
            m.addItem (7, "Right Hand / Keys (C3-C8)");
            juce::Component::SafePointer<AbletonKeyZoneMap> safeThis (this);
            m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, idx] (int id)
            {
                if (safeThis == nullptr || id == 0) return;
                if (id == 8)
                {
                    if (safeThis->onRequestLearnSplit) safeThis->onRequestLearnSplit (idx);
                    return;
                }
                auto& zn = safeThis->zones[static_cast<size_t> (idx)];
                if (id == 1)      { zn.fadeLow = 0; zn.fadeHigh = 0; }
                else if (id == 2) { zn.fadeLow = 6; zn.fadeHigh = 0; }
                else if (id == 3) { zn.fadeLow = 0; zn.fadeHigh = 6; }
                else if (id == 4) { zn.fadeLow = 6; zn.fadeHigh = 6; }
                else if (id == 5) { zn.lowNote = 21; zn.highNote = 108; zn.fadeLow = 0; zn.fadeHigh = 0; }
                else if (id == 6) { zn.lowNote = 21; zn.highNote = 59;  zn.fadeLow = 0; zn.fadeHigh = 4; }
                else if (id == 7) { zn.lowNote = 48; zn.highNote = 108; zn.fadeLow = 4; zn.fadeHigh = 0; }
                safeThis->repaint();
                if (safeThis->onZoneChanged) safeThis->onZoneChanged (idx);
            });
            return;
        }

        dragIdx = idx;
        dragStartX = e.position.x;
        origLo = mode == Mode::KeyZones ? z.lowNote : z.minVel;
        origHi = mode == Mode::KeyZones ? z.highNote : z.maxVel;
        origFadeLo = z.fadeLow;
        origFadeHi = z.fadeHigh;

        if (e.mods.isAltDown() && mode == Mode::KeyZones)
            dragEdge = (std::abs (e.position.x - x1) < std::abs (e.position.x - x2)) ? 3 : 4;
        else if (std::abs (e.position.x - x1) <= 12.0f)
            dragEdge = 1;
        else if (std::abs (e.position.x - x2) <= 12.0f)
            dragEdge = 2;
        else
            dragEdge = 0;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (mousePlayingNote >= 0)
        {
            const float leftCol = 70.0f;
            const float barW = juce::jmax (40.0f, static_cast<float> (getWidth()) - leftCol - 4.0f);
            const int note = juce::jlimit (21, 108, 21 + static_cast<int> (((e.position.x - leftCol - 2.0f) / barW) * 88.0f));
            if (note != mousePlayingNote)
            {
                if (onKeyboardPlayNote) onKeyboardPlayNote (mousePlayingNote, false);
                mousePlayingNote = note;
                if (onKeyboardPlayNote) onKeyboardPlayNote (mousePlayingNote, true);
                repaint();
            }
            return;
        }

        if (dragIdx < 0 || dragIdx >= visibleLayerCount) return;
        auto& z = zones[static_cast<size_t> (dragIdx)];
        const float leftCol = 70.0f;
        const float barW = juce::jmax (40.0f, static_cast<float> (getWidth()) - leftCol - 4.0f);
        const float minV = (mode == Mode::KeyZones) ? 21.0f : 1.0f;
        const float maxV = (mode == Mode::KeyZones) ? 108.0f : 127.0f;
        const int delta = juce::roundToInt (((e.position.x - dragStartX) / barW) * (maxV - minV));

        if (mode == Mode::KeyZones)
        {
            if (dragEdge == 1)      z.lowNote  = juce::jlimit (21, z.highNote - 2, origLo + delta);
            else if (dragEdge == 2) z.highNote = juce::jlimit (z.lowNote + 2, 108, origHi + delta);
            else if (dragEdge == 3) z.fadeLow  = juce::jlimit (0, 18, origFadeLo + delta);
            else if (dragEdge == 4) z.fadeHigh = juce::jlimit (0, 18, origFadeHi - delta);
            else
            {
                const int span = origHi - origLo;
                const int nLo = juce::jlimit (21, 108 - span, origLo + delta);
                z.lowNote = nLo; z.highNote = nLo + span;
            }
        }
        else
        {
            if (dragEdge == 1)      z.minVel = juce::jlimit (1, z.maxVel - 4, origLo + delta);
            else if (dragEdge == 2) z.maxVel = juce::jlimit (z.minVel + 4, 127, origHi + delta);
            else
            {
                const int span = origHi - origLo;
                const int nLo = juce::jlimit (1, 127 - span, origLo + delta);
                z.minVel = nLo; z.maxVel = nLo + span;
            }
        }
        repaint();
        if (onZoneChanged) onZoneChanged (dragIdx);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (mousePlayingNote >= 0)
        {
            if (onKeyboardPlayNote) onKeyboardPlayNote (mousePlayingNote, false);
            mousePlayingNote = -1;
            repaint();
        }
        dragIdx = -1;
    }

    static juce::String noteLabel (int midiNote)
    {
        static const char* kN[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        return juce::String (kN[((midiNote % 12) + 12) % 12]) + juce::String ((midiNote / 12) - 1);
    }

private:
    Mode mode = Mode::KeyZones;
    int dragIdx = -1, dragEdge = 0;
    int mousePlayingNote = -1;
    float dragStartX = 0.0f;
    int origLo = 21, origHi = 108, origFadeLo = 0, origFadeHi = 0;
};
