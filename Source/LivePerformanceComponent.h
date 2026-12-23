#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "LiveKeysEngine.h"
#include "ArrangementMarkers.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"
#include "LevelMeterBar.h"
#include "SessionSync.h"
#include "SampleProject.h"
#include "TabLogicUIBehaviour.h"

#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

namespace te = tracktion;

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
    void setAccent (juce::Colour c) { accent = c; repaint(); }
    void setLabel (const juce::String& s) { label = s; repaint(); }
    void setActive (bool isOn) { active = isOn; repaint(); }

    std::function<juce::String (float)> formatValue;
    std::function<void (float)> onValueChanged;

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds();
        auto topR = b.removeFromTop (11);
        auto botR = b.removeFromBottom (11);

        g.setColour (active ? TabLogicTheme::kMutedCream : TabLogicTheme::kMutedCream.withAlpha (0.40f));
        g.setFont (TabLogicTheme::uiFont (7.8f, true));
        g.drawText (label, topR, juce::Justification::centred, true);

        const int sz = juce::jlimit (20, 38, juce::jmin (b.getWidth(), b.getHeight()));
        auto kr = b.withSizeKeepingCentre (sz, sz).toFloat().reduced (1.5f);
        const float r = kr.getWidth() * 0.5f;
        const float cx = kr.getCentreX();
        const float cy = kr.getCentreY();

        constexpr float startAng = juce::MathConstants<float>::pi * 1.25f;
        constexpr float endAng   = juce::MathConstants<float>::pi * 2.75f;
        const float curAng = startAng + value * (endAng - startAng);
        const float midAng = 0.5f * (startAng + endAng);

        // Recessed machined metallic cap
        juce::ColourGradient capGrad (hovered || dragging ? TabLogicTheme::kHeaderBg.brighter (0.28f)
                                                          : TabLogicTheme::kHeaderBg.brighter (0.10f),
                                      cx, cy - r,
                                      TabLogicTheme::kForestBg.darker (0.42f),
                                      cx, cy + r, false);
        g.setGradientFill (capGrad);
        g.fillEllipse (cx - r + 2.0f, cy - r + 2.0f, (r - 2.0f) * 2.0f, (r - 2.0f) * 2.0f);

        // Background track arc
        juce::Path bgArc;
        bgArc.addCentredArc (cx, cy, r - 0.8f, r - 0.8f, 0.0f, startAng, endAng, true);
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.85f));
        g.strokePath (bgArc, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Glowing value arc
        const auto arcCol = active ? accent : TabLogicTheme::kMutedCream.withAlpha (0.30f);
        juce::Path valArc;
        if (bipolar)
            valArc.addCentredArc (cx, cy, r - 0.8f, r - 0.8f, 0.0f, juce::jmin (midAng, curAng), juce::jmax (midAng, curAng), true);
        else if (value > 0.01f)
            valArc.addCentredArc (cx, cy, r - 0.8f, r - 0.8f, 0.0f, startAng, curAng, true);
        g.setColour (arcCol);
        g.strokePath (valArc, juce::PathStrokeType (2.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Crisp pointer line
        const float px = cx + std::sin (curAng) * (r - 3.0f);
        const float py = cy - std::cos (curAng) * (r - 3.0f);
        g.setColour (active ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.45f));
        g.drawLine (cx, cy, px, py, 1.8f);

        // Bottom value readout
        juce::String valTxt = formatValue ? formatValue (value)
                                          : (bipolar ? ((value >= 0.5f ? "+" : "") + juce::String (juce::roundToInt ((value - 0.5f) * 24.0f)) + "dB")
                                                     : (juce::String (juce::roundToInt (value * 100.0f)) + "%"));
        g.setColour (dragging ? TabLogicTheme::kLcdText : (active ? arcCol.brighter (0.18f) : TabLogicTheme::kMutedCream.withAlpha (0.38f)));
        g.setFont (TabLogicTheme::lcdFont (8.0f));
        g.drawText (valTxt, botR, juce::Justification::centred, true);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hovered = false; repaint(); }
    void mouseDown  (const juce::MouseEvent& e) override { dragging = true; startY = e.y; startVal = value; repaint(); }
    void mouseDrag  (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const float sens = e.mods.isShiftDown() ? 0.0025f : 0.0075f;
        setValue (startVal + static_cast<float> (startY - e.y) * sens, true);
    }
    void mouseUp (const juce::MouseEvent&) override { dragging = false; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { setValue (defaultVal, true); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float d = (std::abs (w.deltaX) > std::abs (w.deltaY)) ? -w.deltaX : w.deltaY;
        if (std::abs (d) > 0.001f)
            setValue (value + d * (e.mods.isShiftDown() ? 0.04f : 0.16f), true);
    }

private:
    juce::String label;
    juce::Colour accent;
    float defaultVal = 0.5f;
    float value = 0.5f;
    bool bipolar = false;
    bool active = true;
    bool hovered = false;
    bool dragging = false;
    int startY = 0;
    float startVal = 0.5f;
};

//==============================================================================
/**
 * Ableton Live Instrument Rack Visual Key-Zone & Velocity-Zone Editor:
 *  - Live 88-key Piano Strip (A0..C8) lighting up incoming MIDI notes in real time!
 *  - 4 interactive colour-coded horizontal Zone Bars (drag left/right edge for splits,
 *    drag body to shift range, Option+drag edge for smooth Ableton Crossfade Ramps!)
 *  - Toggle between KEY ZONES (21..108) and VEL ZONES (1..127)!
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
        zones[0] = { "1. Piano",  juce::Colour (0xff46b5d8), true,  21, 108, 0, 0, 1, 127 };
        zones[1] = { "2. Pad",    juce::Colour (0xff9b66e0), false, 36, 108, 4, 0, 1, 127 };
        zones[2] = { "3. Lead",   juce::Colour (0xffe08b3e), false, 55, 108, 3, 0, 1, 127 };
        zones[3] = { "4. Bass",   juce::Colour (0xff46c77c), false, 21, 59,  0, 4, 1, 127 };
    }

    void setMode (Mode m) { mode = m; repaint(); }
    Mode getMode() const noexcept { return mode; }

    std::array<ChainZone, 4> zones;
    std::function<void (int chainIdx)> onZoneChanged;

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0e1311));
        g.fillRoundedRectangle (b, 5.5f);

        const float leftCol = 62.0f;
        auto rulerArea = b.withTrimmedLeft (leftCol).removeFromTop (24.0f);
        auto rowsArea  = b.withTrimmedTop (26.0f).reduced (2.0f, 2.0f);

        // Top Strip: Live 88-Key Piano Visualizer (KEY mode) or 1..127 Velocity Scale (VEL mode)
        if (mode == Mode::KeyZones)
        {
            const float noteW = rulerArea.getWidth() / 88.0f;
            auto& tracker = LiveMidiActivityTracker::instance();

            // Draw white keys first, then black keys cleanly on top
            for (int n = 21; n <= 108; ++n)
            {
                const int pc = n % 12;
                const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
                if (isBlack) continue;
                const float nx = rulerArea.getX() + static_cast<float> (n - 21) * noteW;
                const bool held = tracker.isNoteHeld (n);
                g.setColour (held ? TabLogicTheme::kAmberTape : juce::Colour (0xffdfd9cb));
                g.fillRect (nx, rulerArea.getY() + 1.0f, juce::jmax (1.5f, noteW * 1.48f), rulerArea.getHeight() - 2.0f);
                g.setColour (juce::Colours::black.withAlpha (0.28f));
                g.drawVerticalLine (static_cast<int> (nx), rulerArea.getY() + 1.0f, rulerArea.getBottom() - 1.0f);
            }
            for (int n = 21; n <= 108; ++n)
            {
                const int pc = n % 12;
                const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
                if (! isBlack) continue;
                const float nx = rulerArea.getX() + static_cast<float> (n - 21) * noteW;
                const bool held = tracker.isNoteHeld (n);
                g.setColour (held ? juce::Colour (0xff46b5d8) : juce::Colour (0xff151a18));
                g.fillRect (nx, rulerArea.getY() + 1.0f, juce::jmax (1.4f, noteW * 0.92f), rulerArea.getHeight() * 0.62f);
            }
            // Subtle octave C markers (C1..C7)
            g.setFont (TabLogicTheme::lcdFont (7.0f));
            for (int oct = 1; oct <= 7; ++oct)
            {
                const int cn = (oct + 1) * 12;
                const float cx = rulerArea.getX() + static_cast<float> (cn - 21) * noteW;
                g.setColour (juce::Colours::black.withAlpha (0.65f));
                g.drawText ("C" + juce::String (oct), static_cast<int> (cx) + 1, static_cast<int> (rulerArea.getBottom()) - 9, 18, 9, juce::Justification::centredLeft);
            }
        }
        else
        {
            juce::ColourGradient vg (juce::Colour (0xff6258cc), rulerArea.getX(), rulerArea.getY(),
                                     juce::Colour (0xffeb403c), rulerArea.getRight(), rulerArea.getY(), false);
            vg.addColour (0.35, juce::Colour (0xff2cc4b8));
            vg.addColour (0.68, juce::Colour (0xff5ec654));
            vg.addColour (0.85, juce::Colour (0xffebb438));
            g.setGradientFill (vg);
            g.fillRoundedRectangle (rulerArea.reduced (2.0f, 5.0f), 3.0f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (8.2f));
            g.drawText ("1 (ppp)", rulerArea.toNearestInt().reduced (6, 0), juce::Justification::centredLeft);
            g.drawText ("64 (mf)", rulerArea.toNearestInt(), juce::Justification::centred);
            g.drawText ("127 (fff)", rulerArea.toNearestInt().reduced (6, 0), juce::Justification::centredRight);
        }

        // Left header corner label
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (8.2f, true));
        g.drawText (mode == Mode::KeyZones ? "KEY ZONES" : "VEL ZONES",
                    4, 4, static_cast<int> (leftCol) - 6, 18, juce::Justification::centredLeft);

        // 4 Horizontal Draggable Ableton Zone Bars!
        const float rowH = rowsArea.getHeight() / 4.0f;
        const float barX0 = b.getX() + leftCol;
        const float barW  = rulerArea.getWidth();

        for (int i = 0; i < 4; ++i)
        {
            const auto& z = zones[static_cast<size_t> (i)];
            const float ry = rowsArea.getY() + static_cast<float> (i) * rowH;

            g.setColour (i % 2 == 0 ? juce::Colours::white.withAlpha (0.02f) : juce::Colours::transparentBlack);
            g.fillRect (b.getX() + 1.0f, ry, b.getWidth() - 2.0f, rowH);

            g.setColour (z.enabled ? z.colour.brighter (0.25f) : TabLogicTheme::kMutedCream.withAlpha (0.40f));
            g.setFont (TabLogicTheme::uiFont (8.8f, true));
            g.drawText (z.name, 6, static_cast<int> (ry), static_cast<int> (leftCol) - 8, static_cast<int> (rowH),
                        juce::Justification::centredLeft, true);

            const float minV = (mode == Mode::KeyZones) ? 21.0f : 1.0f;
            const float maxV = (mode == Mode::KeyZones) ? 108.0f : 127.0f;
            const float curLo = static_cast<float> (mode == Mode::KeyZones ? z.lowNote : z.minVel);
            const float curHi = static_cast<float> (mode == Mode::KeyZones ? z.highNote : z.maxVel);

            const float x1 = barX0 + ((curLo - minV) / (maxV - minV)) * barW;
            const float x2 = barX0 + ((curHi - minV) / (maxV - minV)) * barW;
            juce::Rectangle<float> zb (x1, ry + 2.0f, juce::jmax (14.0f, x2 - x1), rowH - 4.0f);

            const float alpha = z.enabled ? 0.72f : 0.24f;
            g.setColour (z.colour.darker (0.25f).withAlpha (alpha));
            g.fillRoundedRectangle (zb, 3.0f);

            // Ableton-style Key Crossfade fade-in / fade-out ramps!
            if (mode == Mode::KeyZones)
            {
                const float pxPerNote = barW / 87.0f;
                if (z.fadeLow > 0)
                {
                    const float fw = juce::jmin (zb.getWidth() * 0.45f, static_cast<float> (z.fadeLow) * pxPerNote);
                    juce::Path fp;
                    fp.addTriangle (zb.getX(), zb.getY(), zb.getX() + fw, zb.getY(), zb.getX(), zb.getBottom());
                    g.setColour (juce::Colours::black.withAlpha (0.42f));
                    g.fillPath (fp);
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (0.65f));
                    g.drawLine (zb.getX(), zb.getBottom(), zb.getX() + fw, zb.getY(), 1.2f);
                }
                if (z.fadeHigh > 0)
                {
                    const float fw = juce::jmin (zb.getWidth() * 0.45f, static_cast<float> (z.fadeHigh) * pxPerNote);
                    juce::Path fp;
                    fp.addTriangle (zb.getRight(), zb.getY(), zb.getRight() - fw, zb.getY(), zb.getRight(), zb.getBottom());
                    g.setColour (juce::Colours::black.withAlpha (0.42f));
                    g.fillPath (fp);
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (0.65f));
                    g.drawLine (zb.getRight(), zb.getBottom(), zb.getRight() - fw, zb.getY(), 1.2f);
                }
            }

            // Crisp left & right drag edge handles
            g.setColour (z.enabled ? z.colour.brighter (0.35f) : z.colour.withAlpha (0.40f));
            g.drawRoundedRectangle (zb, 3.0f, 1.1f);
            g.fillRect (zb.getX() + 1.0f, zb.getY() + 2.0f, 2.5f, zb.getHeight() - 4.0f);
            g.fillRect (zb.getRight() - 3.5f, zb.getY() + 2.0f, 2.5f, zb.getHeight() - 4.0f);

            // Live range label inside bar
            if (zb.getWidth() >= 48.0f)
            {
                const juce::String rTxt = (mode == Mode::KeyZones)
                    ? (noteLabel (z.lowNote) + " - " + noteLabel (z.highNote)
                       + ((z.fadeLow > 0 || z.fadeHigh > 0) ? " [Fade]" : ""))
                    : ("Vel " + juce::String (z.minVel) + " - " + juce::String (z.maxVel));
                g.setColour (TabLogicTheme::kCreamText.withAlpha (z.enabled ? 0.95f : 0.48f));
                g.setFont (TabLogicTheme::lcdFont (7.8f));
                g.drawText (rTxt, zb.toNearestInt().reduced (6, 0), juce::Justification::centred, true);
            }
        }

        // Live vertical play markers down through the zone grid for currently held notes!
        if (mode == Mode::KeyZones)
        {
            auto& tracker = LiveMidiActivityTracker::instance();
            const float noteW = barW / 88.0f;
            for (int n = 21; n <= 108; ++n)
            {
                if (tracker.isNoteHeld (n))
                {
                    const float nx = barX0 + (static_cast<float> (n - 21) + 0.5f) * noteW;
                    g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.75f));
                    g.drawVerticalLine (static_cast<int> (nx), rowsArea.getY(), rowsArea.getBottom());
                }
            }
        }

        g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.75f));
        g.drawRoundedRectangle (b.reduced (0.5f), 5.5f, 1.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const float leftCol = 62.0f;
        auto rowsArea = getLocalBounds().toFloat().withTrimmedTop (26.0f).reduced (2.0f, 2.0f);
        if (e.position.x < leftCol || e.position.y < rowsArea.getY()) return;

        const float rowH = rowsArea.getHeight() / 4.0f;
        const int idx = juce::jlimit (0, 3, static_cast<int> ((e.position.y - rowsArea.getY()) / rowH));
        auto& z = zones[static_cast<size_t> (idx)];

        const float barW = static_cast<float> (getWidth()) - leftCol;
        const float minV = (mode == Mode::KeyZones) ? 21.0f : 1.0f;
        const float maxV = (mode == Mode::KeyZones) ? 108.0f : 127.0f;
        const float curLo = static_cast<float> (mode == Mode::KeyZones ? z.lowNote : z.minVel);
        const float curHi = static_cast<float> (mode == Mode::KeyZones ? z.highNote : z.maxVel);
        const float x1 = leftCol + ((curLo - minV) / (maxV - minV)) * barW;
        const float x2 = leftCol + ((curHi - minV) / (maxV - minV)) * barW;

        if (e.mods.isPopupMenu() && mode == Mode::KeyZones)
        {
            juce::PopupMenu m;
            m.addSectionHeader (z.name + "  KEY CROSSFADE");
            m.addItem (1, "No Fade (Hard Split)",         true, z.fadeLow == 0 && z.fadeHigh == 0);
            m.addItem (2, "Fade-In Low Edge (5 notes)",   true, z.fadeLow == 5 && z.fadeHigh == 0);
            m.addItem (3, "Fade-Out High Edge (5 notes)",  true, z.fadeHigh == 5 && z.fadeLow == 0);
            m.addItem (4, "Smooth Both Edges (5 notes)",   true, z.fadeLow == 5 && z.fadeHigh == 5);
            m.addSeparator();
            m.addItem (5, "Reset to Full Range (A0-C8)");
            juce::Component::SafePointer<AbletonKeyZoneMap> safeThis (this);
            m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, idx] (int id)
            {
                if (safeThis == nullptr || id == 0) return;
                auto& zn = safeThis->zones[static_cast<size_t> (idx)];
                if (id == 1)      { zn.fadeLow = 0; zn.fadeHigh = 0; }
                else if (id == 2) { zn.fadeLow = 5; zn.fadeHigh = 0; }
                else if (id == 3) { zn.fadeLow = 0; zn.fadeHigh = 5; }
                else if (id == 4) { zn.fadeLow = 5; zn.fadeHigh = 5; }
                else if (id == 5) { zn.lowNote = 21; zn.highNote = 108; zn.fadeLow = 0; zn.fadeHigh = 0; }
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
            dragEdge = (std::abs (e.position.x - x1) < std::abs (e.position.x - x2)) ? 3 : 4; // Fade drag!
        else if (std::abs (e.position.x - x1) <= 10.0f)
            dragEdge = 1; // Left edge
        else if (std::abs (e.position.x - x2) <= 10.0f)
            dragEdge = 2; // Right edge
        else
            dragEdge = 0; // Move body
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragIdx < 0 || dragIdx > 3) return;
        auto& z = zones[static_cast<size_t> (dragIdx)];
        const float leftCol = 62.0f;
        const float barW = juce::jmax (40.0f, static_cast<float> (getWidth()) - leftCol);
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
                z.lowNote = nLo;
                z.highNote = nLo + span;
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
                z.minVel = nLo;
                z.maxVel = nLo + span;
            }
        }
        repaint();
        if (onZoneChanged) onZoneChanged (dragIdx);
    }

    void mouseUp (const juce::MouseEvent&) override { dragIdx = -1; }

    static juce::String noteLabel (int midiNote)
    {
        static const char* kN[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        return juce::String (kN[((midiNote % 12) + 12) % 12]) + juce::String ((midiNote / 12) - 1);
    }

private:
    Mode mode = Mode::KeyZones;
    int dragIdx = -1;
    int dragEdge = 0; // 0=body, 1=left, 2=right, 3=fadeLo, 4=fadeHi
    float dragStartX = 0.0f;
    int origLo = 21, origHi = 108, origFadeLo = 0, origFadeHi = 0;
};

//==============================================================================
/**
 * TabLogic Live — Next-Level Nord Stage 4 x Ableton Instrument Stack x Live Tracks App!
 */
class LivePerformanceComponent : public juce::Component,
                                 private juce::Timer
{
public:
    struct SetlistSong
    {
        juce::File packageDir;
        juce::String title;
        double bpm = 120.0;
        juce::String key = "G major";
        int sectionCount = 0;
        bool isBuiltInDemo = false;
    };

    LivePerformanceComponent()
    {
        setLookAndFeel (&lookAndFeel);

        // Register real-time Live Keys Zone + Nord Stage 4 FX Rack plugins!
        engine.getPluginManager().createBuiltInType<LiveKeysLayerFilterPlugin>();
        engine.getPluginManager().createBuiltInType<LiveKeysNordFxPlugin>();
        loadSharedScannedPlugins();

        engine.getDeviceManager().deviceManager.addAudioCallback (&droneEngine);

        // =====================================================================
        // TOP STAGE HEADER CONTROLS
        // =====================================================================
        playBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
        playBtn.onClick = [this] { togglePlay(); };
        addAndMakeVisible (playBtn);

        stopBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        stopBtn.onClick = [this] { stopAndRewind(); };
        addAndMakeVisible (stopBtn);

        prevSongBtn.onClick = [this] { loadSongByIndex (currentSongIdx - 1); };
        nextSongBtn.onClick = [this] { loadSongByIndex (currentSongIdx + 1); };
        addAndMakeVisible (prevSongBtn);
        addAndMakeVisible (nextSongBtn);

        tracksToggleBtn.setClickingTogglesState (true);
        tracksToggleBtn.setToggleState (true, juce::dontSendNotification);
        tracksToggleBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        tracksToggleBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kMenuActive);
        tracksToggleBtn.setTooltip ("Show / Hide Backing Tracks & Section Pads (full-screen Keys mode when off)");
        tracksToggleBtn.onClick = [this] { showTracksSection = tracksToggleBtn.getToggleState(); resized(); repaint(); };
        addAndMakeVisible (tracksToggleBtn);

        clickBtn.setClickingTogglesState (true);
        clickBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        clickBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kForestAccent);
        clickBtn.onClick = [this] { if (edit) edit->clickTrackEnabled = clickBtn.getToggleState(); };
        addAndMakeVisible (clickBtn);

        loopSectionBtn.setClickingTogglesState (true);
        loopSectionBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        loopSectionBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.2f));
        loopSectionBtn.onClick = [this] { toggleActiveSectionLoop(); };
        addAndMakeVisible (loopSectionBtn);

        tapTempoBtn.onClick = [this] { handleTapTempo(); };
        addAndMakeVisible (tapTempoBtn);

        trDownBtn.onClick = [this] { setGlobalTranspose (globalTransposeSt - 1); };
        trUpBtn.onClick   = [this] { setGlobalTranspose (globalTransposeSt + 1); };
        addAndMakeVisible (trDownBtn);
        addAndMakeVisible (trUpBtn);

        panicBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.35f));
        panicBtn.onClick = [this] { sendAllNotesOff(); };
        addAndMakeVisible (panicBtn);

        audioSetupBtn.onClick = [this] { openAudioMidiSettings(); };
        addAndMakeVisible (audioSetupBtn);

        // Setlist & Rig Save/Load
        addSongBtn.onClick        = [this] { browseAndAddSong(); };
        refreshSetlistBtn.onClick = [this] { scanSetlistSongs(); };
        saveRigBtn.onClick        = [this] { saveLiveRigPreset(); };
        loadRigBtn.onClick        = [this] { loadLiveRigPreset(); };
        for (auto* b : { &addSongBtn, &refreshSetlistBtn, &saveRigBtn, &loadRigBtn })
        {
            b->setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            addAndMakeVisible (*b);
        }

        // =====================================================================
        // NORD LAYER SCENE A / SCENE B + ABLETON KEY/VEL ZONE MAP + 8 MACROS
        // =====================================================================
        sceneABtn.onClick     = [this] { recallScene (0); };
        sceneBBtn.onClick     = [this] { recallScene (1); };
        storeSceneBtn.onClick = [this] { storeCurrentScene(); };
        sceneABtn.setTooltip ("Nord Layer Scene A (e.g. Verse: intimate piano + soft pad)");
        sceneBBtn.setTooltip ("Nord Layer Scene B (e.g. Chorus: huge layered stack + shimmer!)");
        storeSceneBtn.setTooltip ("Store current layers, zones, macros & Nord FX into active Scene A/B");
        addAndMakeVisible (sceneABtn);
        addAndMakeVisible (sceneBBtn);
        addAndMakeVisible (storeSceneBtn);

        zoneModeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        zoneModeBtn.onClick = [this]
        {
            const bool toVel = (keyZoneMap.getMode() == AbletonKeyZoneMap::Mode::KeyZones);
            keyZoneMap.setMode (toVel ? AbletonKeyZoneMap::Mode::VelZones : AbletonKeyZoneMap::Mode::KeyZones);
            zoneModeBtn.setButtonText (toVel ? "VEL ZONES" : "KEY ZONES");
        };
        addAndMakeVisible (zoneModeBtn);

        keyZoneMap.onZoneChanged = [this] (int chainIdx)
        {
            const auto& z = keyZoneMap.zones[static_cast<size_t> (chainIdx)];
            auto& L = keysLayers[static_cast<size_t> (chainIdx)];
            L.lowNote  = z.lowNote;
            L.highNote = z.highNote;
            L.fadeLow  = z.fadeLow;
            L.fadeHigh = z.fadeHigh;
            L.minVel   = z.minVel;
            L.maxVel   = z.maxVel;
            syncKeysLayerToTrack (chainIdx);
        };
        addAndMakeVisible (keyZoneMap);

        // 8 Ableton Macro Knobs (mapped live to Tone, Pad Swell, Warmth, Drive, Mod, Delay, Reverb, Drone!)
        static const char* kMacroNames[8] = { "BRIGHT", "SWELL", "WARMTH", "DRIVE", "MOD", "DELAY", "REVERB", "DRONE" };
        static const juce::uint32 kMacroCols[8] = {
            0xffe6c754, 0xff9b66e0, 0xffe08b3e, 0xffd96357,
            0xff46b5d8, 0xff46c77c, 0xffb56ef5, 0xff36c9b8
        };
        static const float kMacroDefs[8] = { 0.55f, 0.85f, 0.45f, 0.25f, 0.40f, 0.24f, 0.30f, 0.65f };

        for (int i = 0; i < 8; ++i)
        {
            auto k = std::make_unique<NordRotaryKnob> (kMacroNames[i], juce::Colour (kMacroCols[i]), kMacroDefs[i], false);
            k->onValueChanged = [this, i] (float v) { applyMacroChange (i, v); };
            addAndMakeVisible (*k);
            macroKnobs[static_cast<size_t> (i)] = std::move (k);
        }

        // =====================================================================
        // 4 ABLETON INSTRUMENT STACK CHAINS
        // =====================================================================
        static const char* kLayerTitles[4] = { "1. MAIN PIANO", "2. WARM PAD", "3. SYNTH LEAD", "4. SUB / BASS" };
        static const juce::uint32 kLayerCols[4] = { 0xff46b5d8, 0xff9b66e0, 0xffe08b3e, 0xff46c77c };
        static const int kDefLo[4]   = { 21, 36, 55, 21 };
        static const int kDefHi[4]   = { 108, 108, 108, 59 };
        static const int kDefFLo[4]  = { 0, 4, 3, 0 };
        static const int kDefFHi[4]  = { 0, 0, 0, 4 };
        static const bool kDefExpr[4]= { false, true, true, false };

        for (int i = 0; i < 4; ++i)
        {
            auto& L = keysLayers[static_cast<size_t> (i)];
            L.title     = kLayerTitles[i];
            L.accent    = juce::Colour (kLayerCols[i]);
            L.lowNote   = kDefLo[i];
            L.highNote  = kDefHi[i];
            L.fadeLow   = kDefFLo[i];
            L.fadeHigh  = kDefFHi[i];
            L.exprSwell = kDefExpr[i];

            L.enableBtn.setButtonText (i == 0 ? "ON" : "OFF");
            L.enableBtn.setClickingTogglesState (true);
            L.enableBtn.setToggleState (i == 0, juce::dontSendNotification);
            L.enableBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            L.enableBtn.setColour (juce::TextButton::buttonOnColourId, L.accent.darker (0.28f));
            L.enableBtn.onClick = [this, i] { syncKeysLayerToTrack (i); };
            addAndMakeVisible (L.enableBtn);

            L.soloBtn.setButtonText ("S");
            L.soloBtn.setClickingTogglesState (true);
            L.soloBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            L.soloBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.2f));
            L.soloBtn.onClick = [this] { for (int k = 0; k < 4; ++k) syncKeysLayerToTrack (k); };
            addAndMakeVisible (L.soloBtn);

            L.pluginBtn.setButtonText ("+ Load VST3 / AU");
            L.pluginBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            L.pluginBtn.onClick = [this, i] { openKeysLayerPluginMenu (i); };
            addAndMakeVisible (L.pluginBtn);

            L.octBtn.setButtonText ("0 Oct");
            L.octBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            L.octBtn.setTooltip ("Layer Octave Shift (-2 to +2)");
            L.octBtn.onClick = [this, i] { openKeysLayerOctaveMenu (i); };
            addAndMakeVisible (L.octBtn);

            L.exprBtn.setButtonText ("Expr");
            L.exprBtn.setClickingTogglesState (true);
            L.exprBtn.setToggleState (L.exprSwell, juce::dontSendNotification);
            L.exprBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            L.exprBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.25f));
            L.exprBtn.onClick = [this, i] { syncKeysLayerToTrack (i); };
            addAndMakeVisible (L.exprBtn);

            L.volSlider.setSliderStyle (juce::Slider::LinearHorizontal);
            L.volSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            L.volSlider.setRange (-60.0, 6.0, 0.1);
            L.volSlider.setSkewFactorFromMidPoint (-12.0);
            L.volSlider.setValue (i == 0 ? 0.0 : -4.0, juce::dontSendNotification);
            L.volSlider.setDoubleClickReturnValue (true, 0.0);
            L.volSlider.onValueChange = [this, i] { syncKeysLayerToTrack (i); };
            addAndMakeVisible (L.volSlider);
            addAndMakeVisible (L.meter);
        }

        // =====================================================================
        // NORD STAGE 4 HARDWARE FX RACK (6 Tactile Modules!)
        // =====================================================================
        auto setupFxToggle = [this] (juce::TextButton& b, bool initOn, juce::Colour onCol)
        {
            b.setButtonText (initOn ? "ON" : "OFF");
            b.setClickingTogglesState (true);
            b.setToggleState (initOn, juce::dontSendNotification);
            b.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            b.setColour (juce::TextButton::buttonOnColourId, onCol.darker (0.25f));
            b.onClick = [this, &b] { b.setButtonText (b.getToggleState() ? "ON" : "OFF"); pushNordFxToBus(); };
            addAndMakeVisible (b);
        };

        setupFxToggle (fxModOnBtn,    fxParams.modOn,    juce::Colour (0xff46b5d8));
        setupFxToggle (fxDriveOnBtn,  fxParams.driveOn,  juce::Colour (0xffd96357));
        setupFxToggle (fxEqOnBtn,     fxParams.eqOn,     TabLogicTheme::kAmberTape);
        setupFxToggle (fxDelayOnBtn,  fxParams.delayOn,  juce::Colour (0xff46c77c));
        setupFxToggle (fxReverbOnBtn, fxParams.reverbOn, juce::Colour (0xffb56ef5));
        setupFxToggle (fxCompOnBtn,   fxParams.compOn,   juce::Colour (0xffe5c14b));

        fxModTypeBtn.onClick = [this]
        {
            fxParams.modType = (fxParams.modType + 1) % 4;
            static const char* kT[4] = { "Chorus", "Phaser", "Tremolo", "Rotary" };
            fxModTypeBtn.setButtonText (kT[fxParams.modType]);
            pushNordFxToBus();
        };
        fxDriveTypeBtn.onClick = [this]
        {
            fxParams.driveType = (fxParams.driveType + 1) % 4;
            static const char* kT[4] = { "Warm Tube", "Tape Sat", "Twin Amp", "Sparkle" };
            fxDriveTypeBtn.setButtonText (kT[fxParams.driveType]);
            pushNordFxToBus();
        };
        fxDelayDivBtn.onClick = [this]
        {
            fxParams.delayDiv = (fxParams.delayDiv + 1) % 4;
            static const char* kT[4] = { "1/4", "1/8D", "1/8", "1/4T" };
            fxDelayDivBtn.setButtonText (kT[fxParams.delayDiv]);
            pushNordFxToBus();
        };
        fxReverbTypeBtn.onClick = [this]
        {
            fxParams.reverbType = (fxParams.reverbType + 1) % 5;
            static const char* kT[5] = { "Room", "Stage", "Hall", "Cathedral", "SHIMMER" };
            fxReverbTypeBtn.setButtonText (kT[fxParams.reverbType]);
            pushNordFxToBus();
        };
        for (auto* tb : { &fxModTypeBtn, &fxDriveTypeBtn, &fxDelayDivBtn, &fxReverbTypeBtn })
        {
            tb->setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            addAndMakeVisible (*tb);
        }

        // Nord FX Knobs
        fxModRateK    = std::make_unique<NordRotaryKnob> ("RATE",  juce::Colour (0xff46b5d8), fxParams.modRate);
        fxModDepthK   = std::make_unique<NordRotaryKnob> ("DEPTH", juce::Colour (0xff46b5d8), fxParams.modDepth);
        fxDriveAmtK   = std::make_unique<NordRotaryKnob> ("DRIVE", juce::Colour (0xffd96357), fxParams.driveAmt);
        fxToneTiltK   = std::make_unique<NordRotaryKnob> ("TONE",  juce::Colour (0xffd96357), fxParams.toneTilt);
        fxEqLowK      = std::make_unique<NordRotaryKnob> ("LOW",   TabLogicTheme::kAmberTape, 0.5f, true);
        fxEqMidK      = std::make_unique<NordRotaryKnob> ("MID",   TabLogicTheme::kAmberTape, 0.5f, true);
        fxEqHighK     = std::make_unique<NordRotaryKnob> ("HIGH",  TabLogicTheme::kAmberTape, 0.5f, true);
        fxDelayFdbkK  = std::make_unique<NordRotaryKnob> ("FDBK",  juce::Colour (0xff46c77c), fxParams.delayFdbk);
        fxDelayMixK   = std::make_unique<NordRotaryKnob> ("MIX",   juce::Colour (0xff46c77c), fxParams.delayMix);
        fxRevDecayK   = std::make_unique<NordRotaryKnob> ("DECAY", juce::Colour (0xffb56ef5), fxParams.reverbDecay);
        fxRevMixK     = std::make_unique<NordRotaryKnob> ("MIX",   juce::Colour (0xffb56ef5), fxParams.reverbMix);
        fxCompAmtK    = std::make_unique<NordRotaryKnob> ("COMP",  juce::Colour (0xffe5c14b), fxParams.compAmt);

        auto wireFxK = [this] (std::unique_ptr<NordRotaryKnob>& k, std::function<void (float)> fn)
        {
            k->onValueChanged = [this, cb = std::move (fn)] (float v) { cb (v); pushNordFxToBus(); };
            addAndMakeVisible (*k);
        };
        wireFxK (fxModRateK,   [this] (float v) { fxParams.modRate = v; });
        wireFxK (fxModDepthK,  [this] (float v) { fxParams.modDepth = v; });
        wireFxK (fxDriveAmtK,  [this] (float v) { fxParams.driveAmt = v; });
        wireFxK (fxToneTiltK,  [this] (float v) { fxParams.toneTilt = v; });
        wireFxK (fxEqLowK,     [this] (float v) { fxParams.eqLow  = (v - 0.5f) * 24.0f; });
        wireFxK (fxEqMidK,     [this] (float v) { fxParams.eqMid  = (v - 0.5f) * 24.0f; });
        wireFxK (fxEqHighK,    [this] (float v) { fxParams.eqHigh = (v - 0.5f) * 24.0f; });
        wireFxK (fxDelayFdbkK, [this] (float v) { fxParams.delayFdbk = v * 0.85f; });
        wireFxK (fxDelayMixK,  [this] (float v) { fxParams.delayMix = v; });
        wireFxK (fxRevDecayK,  [this] (float v) { fxParams.reverbDecay = v; });
        wireFxK (fxRevMixK,    [this] (float v) { fxParams.reverbMix = v; });
        wireFxK (fxCompAmtK,   [this] (float v) { fxParams.compAmt = v; });

        fxBusVstBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        fxBusVstBtn.setTooltip ("Insert any installed VST3/AU FX (e.g. ValhallaVintageVerb / UADx) on the Live Keys Bus");
        fxBusVstBtn.onClick = [this] { openKeysBusVstMenu(); };
        addAndMakeVisible (fxBusVstBtn);

        // =====================================================================
        // COMPACT 12-KEY AMBIENT DRONE PAD (Bottom of Left Sidebar)
        // =====================================================================
        droneToggleBtn.setClickingTogglesState (true);
        droneToggleBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        droneToggleBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff275d73));
        droneToggleBtn.onClick = [this] { droneEngine.setEnabled (droneToggleBtn.getToggleState()); updateDroneKeyStyles(); };
        addAndMakeVisible (droneToggleBtn);

        static const char* kKeys[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        for (int i = 0; i < 12; ++i)
        {
            auto& kb = droneKeyBtns[static_cast<size_t> (i)];
            kb.setButtonText (kKeys[i]);
            kb.onClick = [this, i]
            {
                droneEngine.setKeyIndex (i);
                if (! droneEngine.isEnabled())
                {
                    droneEngine.setEnabled (true);
                    droneToggleBtn.setToggleState (true, juce::dontSendNotification);
                }
                updateDroneKeyStyles();
            };
            addAndMakeVisible (kb);
        }

        // Seed Scene A (Intimate Verse) and Scene B (Big Shimmer Chorus!)
        initDefaultScenes();
        updateSceneButtonStyles();
        updateDroneKeyStyles();

        scanSetlistSongs();
        if (! setlist.empty())
            loadSongByIndex (0);

        setWantsKeyboardFocus (true);
        setSize (1380, 860);
        startTimerHz (24);
    }

    ~LivePerformanceComponent() override
    {
        stopTimer();
        engine.getDeviceManager().deviceManager.removeAudioCallback (&droneEngine);
        for (auto& L : keysLayers) L.meter.setMeasurer (nullptr);
        stemStrips.clear();
        edit.reset();
        setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg.darker (0.16f));

        // Top Stage Header + Boutique Walnut-Bronze Rail
        auto hdr = getLocalBounds().removeFromTop (64).toFloat();
        juce::ColourGradient hg (TabLogicTheme::kHeaderBg.brighter (0.05f), 0.0f, 0.0f,
                                 TabLogicTheme::kPanelDark.darker (0.10f), 0.0f, hdr.getBottom(), false);
        g.setGradientFill (hg);
        g.fillRect (hdr);
        g.setColour (TabLogicTheme::kWalnutRail);
        g.fillRect (0.0f, hdr.getBottom() - 3.0f, hdr.getWidth(), 3.0f);
        TabLogicTheme::drawTapeThread (g, 0.0f, hdr.getBottom() - 2.0f, hdr.getWidth());

        // Nord-Inspired High-Contrast Stage OLED Program Display
        if (! stageLcdBounds.isEmpty())
        {
            auto lb = stageLcdBounds.toFloat();
            juce::ColourGradient lg (juce::Colour (0xff15120d), lb.getX(), lb.getY(),
                                     juce::Colour (0xff201a11), lb.getX(), lb.getBottom(), false);
            g.setGradientFill (lg);
            g.fillRoundedRectangle (lb, 6.5f);
            g.setColour (TabLogicTheme::kWalnutRail.brighter (0.16f));
            g.drawRoundedRectangle (lb.reduced (0.5f), 6.5f, 1.2f);

            const double bpm = getCurrentBpm();
            const double posSec = (edit != nullptr) ? juce::jmax (0.0, edit->getTransport().getPosition().inSeconds()) : 0.0;
            const double beats = posSec * (bpm / 60.0);
            const int bar  = static_cast<int> (std::floor (beats / 4.0)) + 1;
            const int beat = (static_cast<int> (std::floor (beats)) % 4) + 1;

            auto leftZ  = lb.reduced (10.0f, 4.0f);
            auto rightZ = leftZ.removeFromRight (168.0f);

            const juce::String pNum = "P" + juce::String (juce::jmax (1, currentSongIdx + 1)).paddedLeft ('0', 2)
                                    + (activeSceneIdx == 0 ? " [A] " : " [B] ");
            const juce::String songTitle = (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
                                               ? setlist[static_cast<size_t> (currentSongIdx)].title
                                               : "TabLogic Live";
            g.setColour (TabLogicTheme::kLcdText);
            g.setFont (TabLogicTheme::uiFont (13.5f, true));
            g.drawText (pNum + songTitle, leftZ.removeFromTop (19.0f).toNearestInt(), juce::Justification::centredLeft, true);

            const juce::String secStatus = queuedSectionIdx >= 0 && queuedSectionIdx < static_cast<int> (markers.size())
                                               ? ("NEXT -> " + markers[static_cast<size_t> (queuedSectionIdx)].name.toUpperCase())
                                               : (activeSectionIdx >= 0 && activeSectionIdx < static_cast<int> (markers.size())
                                                      ? ("NOW: " + markers[static_cast<size_t> (activeSectionIdx)].name.toUpperCase())
                                                      : "STAGE READY");
            g.setColour (queuedSectionIdx >= 0 ? TabLogicTheme::kAmberTape : juce::Colour (0xff46b5d8));
            g.setFont (TabLogicTheme::lcdFont (10.8f));
            g.drawText (secStatus, leftZ.toNearestInt(), juce::Justification::centredLeft, true);

            g.setColour (TabLogicTheme::kLcdText);
            g.setFont (TabLogicTheme::lcdFont (17.0f));
            g.drawText (juce::String (bar).paddedLeft ('0', 3) + "." + juce::String (beat),
                        rightZ.removeFromTop (22.0f).toNearestInt(), juce::Justification::centredRight);

            const juce::String trStr = (globalTransposeSt == 0) ? ""
                                       : (" (" + juce::String (globalTransposeSt > 0 ? "+" : "") + juce::String (globalTransposeSt) + "st)");
            g.setColour (TabLogicTheme::kAmberCenter);
            g.setFont (TabLogicTheme::lcdFont (9.8f));
            g.drawText (juce::String (bpm, 1) + " BPM | " + currentSongKey + trStr,
                        rightZ.toNearestInt(), juce::Justification::centredRight, true);
        }

        paintSetlistAndDroneSidebar (g);
        if (showTracksSection)
            paintTracksStripPanel (g);
        paintAbletonStackPanel (g);
        paintNordFxRackPanel (g);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        auto hdr = area.removeFromTop (64).reduced (10, 10);

        playBtn.setBounds (hdr.removeFromLeft (72));
        hdr.removeFromLeft (5);
        stopBtn.setBounds (hdr.removeFromLeft (52));
        hdr.removeFromLeft (6);
        prevSongBtn.setBounds (hdr.removeFromLeft (32));
        hdr.removeFromLeft (3);
        nextSongBtn.setBounds (hdr.removeFromLeft (32));
        hdr.removeFromLeft (8);
        tracksToggleBtn.setBounds (hdr.removeFromLeft (60));
        hdr.removeFromLeft (8);

        audioSetupBtn.setBounds (hdr.removeFromRight (80));
        hdr.removeFromRight (5);
        panicBtn.setBounds (hdr.removeFromRight (56));
        hdr.removeFromRight (6);
        trUpBtn.setBounds (hdr.removeFromRight (28));
        hdr.removeFromRight (2);
        trDownBtn.setBounds (hdr.removeFromRight (28));
        hdr.removeFromRight (6);
        tapTempoBtn.setBounds (hdr.removeFromRight (46));
        hdr.removeFromRight (5);
        loopSectionBtn.setBounds (hdr.removeFromRight (54));
        hdr.removeFromRight (5);
        clickBtn.setBounds (hdr.removeFromRight (52));
        hdr.removeFromRight (8);

        stageLcdBounds = hdr;

        auto ws = area.reduced (10, 8);

        // Left Sidebar: Setlist (top) + Ambient Drone Pad (bottom)
        auto leftSide = ws.removeFromLeft (218);
        ws.removeFromLeft (10);

        droneBounds = leftSide.removeFromBottom (164);
        leftSide.removeFromBottom (8);
        setlistBounds = leftSide;

        {
            auto sb = setlistBounds.reduced (8, 8);
            sb.removeFromTop (20);
            auto r2 = sb.removeFromBottom (22);
            const int bw = (r2.getWidth() - 5) / 2;
            saveRigBtn.setBounds (r2.removeFromLeft (bw));
            r2.removeFromLeft (5);
            loadRigBtn.setBounds (r2);
            sb.removeFromBottom (4);
            auto r1 = sb.removeFromBottom (22);
            addSongBtn.setBounds (r1.removeFromLeft (bw));
            r1.removeFromLeft (5);
            refreshSetlistBtn.setBounds (r1);
        }

        // Layout 12-key Compact Drone Pad
        {
            auto dr = droneBounds.reduced (8, 8);
            auto dTop = dr.removeFromTop (22);
            droneToggleBtn.setBounds (dTop.removeFromRight (78));
            dr.removeFromTop (6);
            const int kw = (dr.getWidth() - 12) / 4;
            const int kh = (dr.getHeight() - 8) / 3;
            for (int r = 0; r < 3; ++r)
            {
                auto row = dr.removeFromTop (kh);
                if (r < 2) dr.removeFromTop (4);
                for (int c = 0; c < 4; ++c)
                {
                    droneKeyBtns[static_cast<size_t> (r * 4 + c)].setBounds (row.removeFromLeft (kw));
                    if (c < 3) row.removeFromLeft (4);
                }
            }
        }

        // Optional Top Backing Tracks & Section Pads strip
        if (showTracksSection)
        {
            tracksPanelBounds = ws.removeFromTop (158);
            ws.removeFromTop (8);
            auto tp = tracksPanelBounds.reduced (10, 8);
            tp.removeFromTop (16);
            sectionPadsBounds = tp.removeFromTop (52);
            tp.removeFromTop (6);
            stemsBounds = tp;
            for (auto* s : stemStrips) s->setVisible (true);
            layoutStemStrips();
        }
        else
        {
            tracksPanelBounds = {};
            sectionPadsBounds = {};
            stemsBounds = {};
            for (auto* s : stemStrips) s->setVisible (false);
        }

        // Main Performance Stage: Left 58% Ableton Instrument Stack | Right 42% Nord Stage 4 FX Rack!
        const int fxW = juce::jlimit (350, 480, ws.getWidth() * 42 / 100);
        nordFxBounds = ws.removeFromRight (fxW);
        ws.removeFromRight (10);
        abletonStackBounds = ws;

        // Layout Ableton Instrument Stack (Header+Scene A/B -> KeyZoneMap -> 8 Macros -> 4 Instrument Chains)
        {
            auto st = abletonStackBounds.reduced (10, 8);
            auto stHdr = st.removeFromTop (24);
            storeSceneBtn.setBounds (stHdr.removeFromRight (52));
            stHdr.removeFromRight (4);
            sceneBBtn.setBounds (stHdr.removeFromRight (66));
            stHdr.removeFromRight (4);
            sceneABtn.setBounds (stHdr.removeFromRight (66));
            stHdr.removeFromRight (8);
            zoneModeBtn.setBounds (stHdr.removeFromRight (78));

            st.removeFromTop (6);
            keyZoneMap.setBounds (st.removeFromTop (108));
            st.removeFromTop (6);

            // 8 Ableton Macro Knobs strip
            auto macRow = st.removeFromTop (60);
            macroRowBounds = macRow;
            const int mw = macRow.getWidth() / 8;
            for (int i = 0; i < 8; ++i)
                macroKnobs[static_cast<size_t> (i)]->setBounds (macRow.removeFromLeft (mw).reduced (2, 1));

            st.removeFromTop (6);

            // 4 Horizontal Ableton Chain Strips (sleek & readable!)
            const int chGap = 5;
            const int chH = juce::jmax (34, (st.getHeight() - 3 * chGap) / 4);
            for (int i = 0; i < 4; ++i)
            {
                auto row = st.removeFromTop (chH);
                if (i < 3) st.removeFromTop (chGap);
                auto& L = keysLayers[static_cast<size_t> (i)];
                L.rowBounds = row;

                auto inner = row.reduced (8, 5);
                L.enableBtn.setBounds (inner.removeFromLeft (38));
                inner.removeFromLeft (4);
                L.soloBtn.setBounds (inner.removeFromLeft (24));
                inner.removeFromLeft (6);
                inner.removeFromLeft (92); // chain title space painted cleanly!
                L.pluginBtn.setBounds (inner.removeFromLeft (juce::jlimit (100, 150, inner.getWidth() * 34 / 100)));
                inner.removeFromLeft (5);
                L.octBtn.setBounds (inner.removeFromLeft (46));
                inner.removeFromLeft (4);
                L.exprBtn.setBounds (inner.removeFromLeft (40));
                inner.removeFromLeft (6);
                L.meter.setBounds (inner.removeFromRight (44).reduced (0, 5));
                inner.removeFromRight (5);
                L.volSlider.setBounds (inner);
            }
        }

        // Layout Nord Stage 4 Hardware FX Rack (2 Columns x 3 Rows of Dedicated Hardware Modules!)
        {
            auto fx = nordFxBounds.reduced (10, 8);
            fx.removeFromTop (24); // Rack header
            const int gap = 8;
            const int colW = (fx.getWidth() - gap) / 2;
            const int rowH = (fx.getHeight() - 2 * gap) / 3;

            for (int r = 0; r < 3; ++r)
            {
                auto row = fx.removeFromTop (rowH);
                if (r < 2) fx.removeFromTop (gap);
                nordModRects[static_cast<size_t> (r * 2)]     = row.removeFromLeft (colW);
                row.removeFromLeft (gap);
                nordModRects[static_cast<size_t> (r * 2 + 1)] = row;
            }

            auto layout2KnobMod = [] (juce::Rectangle<int> mr, juce::TextButton& onB, juce::TextButton& typeB,
                                      NordRotaryKnob& k1, NordRotaryKnob& k2)
            {
                auto a = mr.reduced (8, 6);
                auto top = a.removeFromTop (20);
                onB.setBounds (top.removeFromRight (36));
                a.removeFromTop (3);
                typeB.setBounds (a.removeFromTop (19));
                a.removeFromTop (4);
                const int kw = a.getWidth() / 2;
                k1.setBounds (a.removeFromLeft (kw).reduced (2, 0));
                k2.setBounds (a.reduced (2, 0));
            };

            layout2KnobMod (nordModRects[0], fxModOnBtn,    fxModTypeBtn,    *fxModRateK,   *fxModDepthK);
            layout2KnobMod (nordModRects[1], fxDriveOnBtn,  fxDriveTypeBtn,  *fxDriveAmtK,  *fxToneTiltK);

            // Module 2: 3-Band Stage EQ
            {
                auto a = nordModRects[2].reduced (8, 6);
                auto top = a.removeFromTop (20);
                fxEqOnBtn.setBounds (top.removeFromRight (36));
                a.removeFromTop (8);
                const int kw = a.getWidth() / 3;
                fxEqLowK->setBounds  (a.removeFromLeft (kw).reduced (1, 0));
                fxEqMidK->setBounds  (a.removeFromLeft (kw).reduced (1, 0));
                fxEqHighK->setBounds (a.reduced (1, 0));
            }

            layout2KnobMod (nordModRects[3], fxDelayOnBtn,  fxDelayDivBtn,   *fxDelayFdbkK, *fxDelayMixK);
            layout2KnobMod (nordModRects[4], fxReverbOnBtn, fxReverbTypeBtn, *fxRevDecayK,  *fxRevMixK);

            // Module 5: Stage Bus Comp + Optional VST3/AU Master FX Slot
            {
                auto a = nordModRects[5].reduced (8, 6);
                auto top = a.removeFromTop (20);
                fxCompOnBtn.setBounds (top.removeFromRight (36));
                a.removeFromTop (4);
                fxBusVstBtn.setBounds (a.removeFromBottom (22));
                a.removeFromBottom (4);
                fxCompAmtK->setBounds (a.reduced (14, 0));
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (setlistBounds.contains (e.getPosition()))
        {
            const int startY = setlistBounds.getY() + 30;
            const int idx = (e.y - startY) / 40;
            if (idx >= 0 && idx < static_cast<int> (setlist.size()))
                loadSongByIndex (idx);
            return;
        }

        for (int i = 0; i < static_cast<int> (sectionPadRects.size()); ++i)
        {
            if (sectionPadRects[static_cast<size_t> (i)].contains (e.getPosition()))
            {
                if (e.mods.isPopupMenu())
                {
                    activeSectionIdx = i;
                    applySectionLoopRange (i, true);
                }
                else
                {
                    triggerSectionPad (i);
                }
                return;
            }
        }
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::spaceKey) { togglePlay(); return true; }
        if (key == juce::KeyPress::rightKey) { loadSongByIndex (currentSongIdx + 1); return true; }
        if (key == juce::KeyPress::leftKey)  { loadSongByIndex (currentSongIdx - 1); return true; }
        if (key.getTextCharacter() == 'a' || key.getTextCharacter() == 'A') { recallScene (0); return true; }
        if (key.getTextCharacter() == 'b' || key.getTextCharacter() == 'B') { recallScene (1); return true; }
        if (key.getTextCharacter() == 't' || key.getTextCharacter() == 'T') { handleTapTempo(); return true; }
        if (key.getTextCharacter() == 'k' || key.getTextCharacter() == 'K') { clickBtn.triggerClick(); return true; }
        if (key.getTextCharacter() == 'l' || key.getTextCharacter() == 'L') { loopSectionBtn.triggerClick(); return true; }
        return false;
    }

private:
    struct KeysLayerUi
    {
        juce::String title;
        juce::Colour accent;
        juce::Rectangle<int> rowBounds;
        int lowNote = 21, highNote = 108, fadeLow = 0, fadeHigh = 0;
        int minVel = 1, maxVel = 127, octaveShift = 0;
        bool exprSwell = false;
        juce::TextButton enableBtn, soloBtn, pluginBtn, octBtn, exprBtn;
        juce::Slider volSlider;
        LevelMeterBar meter { false }; // compact horizontal live LED meter!
    };

    struct StemStrip : public juce::Component
    {
        te::AudioTrack* track = nullptr;
        juce::String name;
        juce::Colour accent;
        juce::TextButton muteBtn { "M" };
        juce::Slider fader;
        LevelMeterBar meter { false };

        StemStrip (te::AudioTrack& t, int idx)
            : track (&t), name (t.getName()), accent (TabLogicTheme::colourForTrack (t, idx))
        {
            muteBtn.setClickingTogglesState (true);
            muteBtn.setToggleState (t.isMuted (false), juce::dontSendNotification);
            muteBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            muteBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.2f));
            muteBtn.onClick = [this] { if (track) track->setMute (muteBtn.getToggleState()); };
            addAndMakeVisible (muteBtn);

            fader.setSliderStyle (juce::Slider::LinearHorizontal);
            fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            fader.setRange (-60.0, 6.0, 0.1);
            fader.setSkewFactorFromMidPoint (-12.0);
            fader.setDoubleClickReturnValue (true, 0.0);
            if (auto* vp = t.getVolumePlugin())
                fader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
            fader.onValueChange = [this]
            {
                if (track) if (auto* vp = track->getVolumePlugin()) vp->setVolumeDb (static_cast<float> (fader.getValue()));
            };
            addAndMakeVisible (fader);
            if (auto* lm = t.getLevelMeterPlugin()) meter.setMeasurer (&lm->measurer);
            addAndMakeVisible (meter);
        }
        ~StemStrip() override { meter.setMeasurer (nullptr); }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour (TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (b, 4.5f);
            g.setColour (accent);
            g.fillRoundedRectangle (b.withWidth (3.5f), 2.0f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (9.4f, true));
            g.drawText (name, 8, 3, getWidth() - 36, 13, juce::Justification::centredLeft, true);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.7f));
            g.drawRoundedRectangle (b.reduced (0.5f), 4.5f, 0.8f);
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (6, 4);
            auto top = a.removeFromTop (15);
            muteBtn.setBounds (top.removeFromRight (22));
            a.removeFromTop (3);
            meter.setBounds (a.removeFromBottom (10));
            a.removeFromBottom (2);
            fader.setBounds (a);
        }
    };

    static juce::File getLukeDawSyncRoot()
    {
        auto icloud = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                          .getChildFile ("Library/Mobile Documents/com~apple~CloudDocs/LukeDAW");
        if (icloud.isDirectory()) return icloud;
        auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("LukeDAW");
        music.createDirectory();
        return music;
    }

    void loadSharedScannedPlugins()
    {
        auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                     .getChildFile ("TabLogicDAW/known_plugins.xml");
        if (f.existsAsFile())
            if (auto xml = juce::XmlDocument::parse (f))
                engine.getPluginManager().knownPluginList.recreateFromXml (*xml);
    }

    // =========================================================================
    // NORD SCENE A / SCENE B + 8 ABLETON MACROS
    // =========================================================================
    void initDefaultScenes()
    {
        // Scene A: Intimate Verse (Piano + subtle Hall Reverb)
        scenes[0].layers[0] = { true,   0.0f, 21, 108, 0, 0, 1, 127, 0, false };
        scenes[0].layers[1] = { false, -6.0f, 36, 108, 4, 0, 1, 127, 0, true  };
        scenes[0].layers[2] = { false, -5.0f, 55, 108, 3, 0, 1, 127, 0, true  };
        scenes[0].layers[3] = { false, -3.0f, 21,  59, 0, 4, 1, 127, 0, false };
        scenes[0].fx = fxParams;
        scenes[0].macros = { 0.48f, 0.65f, 0.40f, 0.18f, 0.28f, 0.18f, 0.26f, 0.55f };

        // Scene B: Huge Worship Chorus (Piano + Warm Pad + Shimmer Reverb + Dotted-8th Delay!)
        scenes[1] = scenes[0];
        scenes[1].layers[1].enabled = true;
        scenes[1].layers[1].volumeDb = -2.5f;
        scenes[1].layers[3].enabled = true;
        scenes[1].fx.modOn = true;
        scenes[1].fx.delayOn = true;
        scenes[1].fx.delayDiv = 1; // 1/8D Dotted 8th!
        scenes[1].fx.delayMix = 0.28f;
        scenes[1].fx.reverbOn = true;
        scenes[1].fx.reverbType = 4; // SHIMMER!
        scenes[1].fx.reverbDecay = 0.78f;
        scenes[1].fx.reverbMix = 0.44f;
        scenes[1].macros = { 0.72f, 0.92f, 0.62f, 0.35f, 0.52f, 0.28f, 0.44f, 0.72f };
    }

    LiveSceneSnapshot captureCurrentScene() const
    {
        LiveSceneSnapshot s;
        for (int i = 0; i < 4; ++i)
        {
            const auto& L = keysLayers[static_cast<size_t> (i)];
            s.layers[static_cast<size_t> (i)] = {
                L.enableBtn.getToggleState(), static_cast<float> (L.volSlider.getValue()),
                L.lowNote, L.highNote, L.fadeLow, L.fadeHigh, L.minVel, L.maxVel, L.octaveShift, L.exprBtn.getToggleState()
            };
        }
        s.fx = fxParams;
        for (int i = 0; i < 8; ++i)
            s.macros[static_cast<size_t> (i)] = macroKnobs[static_cast<size_t> (i)]->getValue();
        return s;
    }

    void storeCurrentScene()
    {
        scenes[static_cast<size_t> (activeSceneIdx)] = captureCurrentScene();
        repaint();
    }

    void recallScene (int idx)
    {
        activeSceneIdx = juce::jlimit (0, 1, idx);
        const auto& s = scenes[static_cast<size_t> (activeSceneIdx)];

        for (int i = 0; i < 4; ++i)
        {
            const auto& src = s.layers[static_cast<size_t> (i)];
            auto& L = keysLayers[static_cast<size_t> (i)];
            L.enableBtn.setToggleState (src.enabled, juce::dontSendNotification);
            L.volSlider.setValue (src.volumeDb, juce::dontSendNotification);
            L.lowNote = src.lowNote; L.highNote = src.highNote;
            L.fadeLow = src.fadeLow; L.fadeHigh = src.fadeHigh;
            L.minVel  = src.minVel;  L.maxVel   = src.maxVel;
            L.octaveShift = src.octaveShift;
            L.octBtn.setButtonText (juce::String (src.octaveShift > 0 ? "+" : "") + juce::String (src.octaveShift) + " Oct");
            L.exprBtn.setToggleState (src.exprSwell, juce::dontSendNotification);
            syncKeysLayerToTrack (i);
        }

        fxParams = s.fx;
        syncNordFxControlsFromParams();
        pushNordFxToBus();

        for (int i = 0; i < 8; ++i)
            macroKnobs[static_cast<size_t> (i)]->setValue (s.macros[static_cast<size_t> (i)], false);

        updateSceneButtonStyles();
        repaint();
    }

    void updateSceneButtonStyles()
    {
        sceneABtn.setColour (juce::TextButton::buttonColourId, activeSceneIdx == 0 ? juce::Colour (0xff275d73) : TabLogicTheme::kPanelDark);
        sceneBBtn.setColour (juce::TextButton::buttonColourId, activeSceneIdx == 1 ? juce::Colour (0xffb84339) : TabLogicTheme::kPanelDark);
    }

    void applyMacroChange (int idx, float v)
    {
        switch (idx)
        {
            case 0: // BRIGHTNESS -> Nord Tone Tilt + EQ High
                fxParams.toneTilt = v;
                fxToneTiltK->setValue (v, false);
                pushNordFxToBus();
                break;
            case 1: // PAD SWELL -> Macro CC11 Swell on all Expression-enabled layers!
            {
                const int cc = juce::jlimit (0, 127, juce::roundToInt (v * 127.0f));
                for (int i = 0; i < 4; ++i)
                    if (auto* tr = keysLayerTracks[static_cast<size_t> (i)])
                        if (auto* z = tr->pluginList.findFirstPluginOfType<LiveKeysLayerFilterPlugin>())
                            z->macroSwellCc = cc;
                break;
            }
            case 2: // WARMTH -> Drone Warmth Filter + EQ Low warmth
                droneEngine.setWarmth (v);
                break;
            case 3: // DRIVE -> Nord Amp/Drive Amount (auto-enables Drive when turned up!)
                fxParams.driveAmt = v;
                fxParams.driveOn  = (v > 0.04f);
                fxDriveOnBtn.setToggleState (fxParams.driveOn, juce::dontSendNotification);
                fxDriveOnBtn.setButtonText (fxParams.driveOn ? "ON" : "OFF");
                fxDriveAmtK->setValue (v, false);
                pushNordFxToBus();
                break;
            case 4: // MOD -> Nord Mod Depth
                fxParams.modDepth = v;
                fxParams.modOn    = (v > 0.04f);
                fxModOnBtn.setToggleState (fxParams.modOn, juce::dontSendNotification);
                fxModOnBtn.setButtonText (fxParams.modOn ? "ON" : "OFF");
                fxModDepthK->setValue (v, false);
                pushNordFxToBus();
                break;
            case 5: // DELAY -> Nord Tempo Delay Mix
                fxParams.delayMix = v;
                fxParams.delayOn  = (v > 0.03f);
                fxDelayOnBtn.setToggleState (fxParams.delayOn, juce::dontSendNotification);
                fxDelayOnBtn.setButtonText (fxParams.delayOn ? "ON" : "OFF");
                fxDelayMixK->setValue (v, false);
                pushNordFxToBus();
                break;
            case 6: // REVERB -> Nord Stage Reverb Mix
                fxParams.reverbMix = v;
                fxParams.reverbOn  = (v > 0.03f);
                fxReverbOnBtn.setToggleState (fxParams.reverbOn, juce::dontSendNotification);
                fxReverbOnBtn.setButtonText (fxParams.reverbOn ? "ON" : "OFF");
                fxRevMixK->setValue (v, false);
                pushNordFxToBus();
                break;
            case 7: // DRONE -> Ambient Drone Level
                droneEngine.setLevel (v);
                break;
            default: break;
        }
    }

    void syncNordFxControlsFromParams()
    {
        static const char* kModT[4]   = { "Chorus", "Phaser", "Tremolo", "Rotary" };
        static const char* kDrvT[4]   = { "Warm Tube", "Tape Sat", "Twin Amp", "Sparkle" };
        static const char* kDelT[4]   = { "1/4", "1/8D", "1/8", "1/4T" };
        static const char* kRevT[5]   = { "Room", "Stage", "Hall", "Cathedral", "SHIMMER" };

        fxModOnBtn.setToggleState    (fxParams.modOn,    juce::dontSendNotification); fxModOnBtn.setButtonText    (fxParams.modOn    ? "ON" : "OFF");
        fxDriveOnBtn.setToggleState  (fxParams.driveOn,  juce::dontSendNotification); fxDriveOnBtn.setButtonText  (fxParams.driveOn  ? "ON" : "OFF");
        fxEqOnBtn.setToggleState     (fxParams.eqOn,     juce::dontSendNotification); fxEqOnBtn.setButtonText     (fxParams.eqOn     ? "ON" : "OFF");
        fxDelayOnBtn.setToggleState  (fxParams.delayOn,  juce::dontSendNotification); fxDelayOnBtn.setButtonText  (fxParams.delayOn  ? "ON" : "OFF");
        fxReverbOnBtn.setToggleState (fxParams.reverbOn, juce::dontSendNotification); fxReverbOnBtn.setButtonText (fxParams.reverbOn ? "ON" : "OFF");
        fxCompOnBtn.setToggleState   (fxParams.compOn,   juce::dontSendNotification); fxCompOnBtn.setButtonText   (fxParams.compOn   ? "ON" : "OFF");

        fxModTypeBtn.setButtonText    (kModT[juce::jlimit (0, 3, fxParams.modType)]);
        fxDriveTypeBtn.setButtonText  (kDrvT[juce::jlimit (0, 3, fxParams.driveType)]);
        fxDelayDivBtn.setButtonText   (kDelT[juce::jlimit (0, 3, fxParams.delayDiv)]);
        fxReverbTypeBtn.setButtonText (kRevT[juce::jlimit (0, 4, fxParams.reverbType)]);

        fxModRateK->setValue   (fxParams.modRate, false);
        fxModDepthK->setValue  (fxParams.modDepth, false);
        fxDriveAmtK->setValue  (fxParams.driveAmt, false);
        fxToneTiltK->setValue  (fxParams.toneTilt, false);
        fxEqLowK->setValue     (fxParams.eqLow  / 24.0f + 0.5f, false);
        fxEqMidK->setValue     (fxParams.eqMid  / 24.0f + 0.5f, false);
        fxEqHighK->setValue    (fxParams.eqHigh / 24.0f + 0.5f, false);
        fxDelayFdbkK->setValue (fxParams.delayFdbk / 0.85f, false);
        fxDelayMixK->setValue  (fxParams.delayMix, false);
        fxRevDecayK->setValue  (fxParams.reverbDecay, false);
        fxRevMixK->setValue    (fxParams.reverbMix, false);
        fxCompAmtK->setValue   (fxParams.compAmt, false);
    }

    void pushNordFxToBus()
    {
        fxParams.modOn    = fxModOnBtn.getToggleState();
        fxParams.driveOn  = fxDriveOnBtn.getToggleState();
        fxParams.eqOn     = fxEqOnBtn.getToggleState();
        fxParams.delayOn  = fxDelayOnBtn.getToggleState();
        fxParams.reverbOn = fxReverbOnBtn.getToggleState();
        fxParams.compOn   = fxCompOnBtn.getToggleState();

        fxModRateK->setActive (fxParams.modOn);     fxModDepthK->setActive (fxParams.modOn);
        fxDriveAmtK->setActive (fxParams.driveOn);  fxToneTiltK->setActive (true);
        fxEqLowK->setActive (fxParams.eqOn);        fxEqMidK->setActive (fxParams.eqOn); fxEqHighK->setActive (fxParams.eqOn);
        fxDelayFdbkK->setActive (fxParams.delayOn); fxDelayMixK->setActive (fxParams.delayOn);
        fxRevDecayK->setActive (fxParams.reverbOn); fxRevMixK->setActive (fxParams.reverbOn);
        fxCompAmtK->setActive (fxParams.compOn);

        if (keysBusTrack != nullptr)
            if (auto* fx = keysBusTrack->pluginList.findFirstPluginOfType<LiveKeysNordFxPlugin>())
                fx->setParams (fxParams);
    }

    // =========================================================================
    // SETLIST, SONG LOADING & KEYS BUS ROUTING
    // =========================================================================
    void scanSetlistSongs()
    {
        setlist.clear();
        const auto syncDir = getLukeDawSyncRoot();
        if (syncDir.isDirectory())
        {
            juce::Array<juce::File> pkgs;
            syncDir.findChildFiles (pkgs, juce::File::findDirectories, false, "*.lukedaw");
            for (const auto& pkg : pkgs)
            {
                SetlistSong s;
                s.packageDir = pkg;
                s.title = pkg.getFileNameWithoutExtension().replaceCharacter ('_', ' ');
                const auto projFile = pkg.getChildFile ("project.json");
                if (projFile.existsAsFile())
                {
                    const auto v = juce::JSON::parse (projFile.loadFileAsString());
                    if (auto* obj = v.getDynamicObject())
                    {
                        if (obj->hasProperty ("title")) s.title = obj->getProperty ("title").toString();
                        if (obj->hasProperty ("tempo")) s.bpm   = static_cast<double> (obj->getProperty ("tempo"));
                        if (obj->hasProperty ("key"))   s.key   = obj->getProperty ("key").toString();
                    }
                }
                setlist.push_back (std::move (s));
            }
        }

        if (setlist.empty())
            setlist.push_back ({ {}, "Sunday Opener (Demo Live Set)", 120.0, "G major", 4, true });
        repaint();
    }

    void loadSongByIndex (int idx)
    {
        if (setlist.empty()) return;
        idx = juce::jlimit (0, static_cast<int> (setlist.size()) - 1, idx);
        currentSongIdx = idx;
        const auto& song = setlist[static_cast<size_t> (idx)];

        for (auto& L : keysLayers) L.meter.setMeasurer (nullptr);
        stemStrips.clear();
        keysLayerTracks.fill (nullptr);
        keysBusTrack = nullptr;
        queuedSectionIdx = -1;
        activeSectionIdx = 0;

        if (edit != nullptr) edit->getTransport().stop (false, false);
        edit.reset();

        if (! song.isBuiltInDemo && song.packageDir.isDirectory())
        {
            const auto editFile = song.packageDir.getChildFile ("mac_project.tracktionedit");
            if (editFile.existsAsFile())
                edit = te::loadEditFromFile (engine, editFile);
        }

        if (edit == nullptr)
        {
            auto tempFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("TabLogicLive_Active.tracktionedit");
            edit = te::createEmptyEdit (engine, tempFile);
            SampleProject::populate (*edit);
            ArrangementMarkers::addMarkerAtBar (*edit, 1,  "Intro",  "#46b5d8");
            ArrangementMarkers::addMarkerAtBar (*edit, 5,  "Verse",  "#46c77c");
            ArrangementMarkers::addMarkerAtBar (*edit, 13, "Chorus", "#e08b3e");
            ArrangementMarkers::addMarkerAtBar (*edit, 21, "Bridge", "#9b66e0");
        }

        currentSongKey = song.key.isNotEmpty() ? song.key : "G major";
        if (song.bpm >= 40.0 && song.bpm <= 240.0 && edit->tempoSequence.getNumTempos() > 0)
            edit->tempoSequence.getTempo (0)->setBpm (song.bpm);

        static const char* kKeys[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        for (int k = 0; k < 12; ++k)
            if (currentSongKey.startsWithIgnoreCase (kKeys[k]))
                droneEngine.setKeyIndex (k);
        updateDroneKeyStyles();

        markers = ArrangementMarkers::loadFromEdit (*edit);
        if (markers.empty())
        {
            ArrangementMarkers::addMarkerAtBar (*edit, 1,  "Intro",  "#46b5d8");
            ArrangementMarkers::addMarkerAtBar (*edit, 5,  "Verse",  "#46c77c");
            ArrangementMarkers::addMarkerAtBar (*edit, 13, "Chorus", "#e08b3e");
            ArrangementMarkers::addMarkerAtBar (*edit, 21, "Bridge", "#9b66e0");
            markers = ArrangementMarkers::loadFromEdit (*edit);
        }

        // Backing track stems
        auto songTracks = TrackSendsState::getMusicalTracks (*edit);
        for (int i = 0; i < songTracks.size(); ++i)
        {
            auto* strip = new StemStrip (*songTracks[i], i);
            stemStrips.add (strip);
            addAndMakeVisible (strip);
            strip->setVisible (showTracksSection);
        }

        ensureLiveKeysBusAndStack();
        routeAllMidiToKeysRack();

        edit->clickTrackEnabled = clickBtn.getToggleState();
        edit->getTransport().ensureContextAllocated();
        edit->getTransport().setPosition (te::TimePosition::fromSeconds (0.0));

        layoutStemStrips();
        repaint();
    }

    void ensureLiveKeysBusAndStack()
    {
        if (edit == nullptr) return;

        // 1. Dedicated Live Keys Master Submix Bus hosting our real-time Nord Stage 4 FX Rack!
        auto all = te::getAudioTracks (*edit);
        te::TrackInsertPoint busTip (nullptr, all.isEmpty() ? nullptr : all.getLast());
        if (auto bus = edit->insertNewAudioTrack (busTip, nullptr))
        {
            bus->state.setProperty ("isLiveKeysBus", true, nullptr);
            bus->setName ("Live Keys FX Bus");
            if (auto fx = edit->getPluginCache().createNewPlugin (LiveKeysNordFxPlugin::xmlTypeName, {}))
                bus->pluginList.insertPlugin (*fx, 0, nullptr);
            keysBusTrack = bus.get();
            pushNordFxToBus();
        }

        // 2. 4 Ableton Instrument Stack Layers -> all routed cleanly into keysBusTrack!
        for (int i = 0; i < 4; ++i)
        {
            auto curAll = te::getAudioTracks (*edit);
            te::TrackInsertPoint tip (nullptr, curAll.isEmpty() ? nullptr : curAll.getLast());
            auto tr = edit->insertNewAudioTrack (tip, nullptr);
            if (tr == nullptr) continue;

            tr->state.setProperty ("isLiveKeysLayer", true, nullptr);
            tr->setName (keysLayers[static_cast<size_t> (i)].title);
            if (auto z = edit->getPluginCache().createNewPlugin (LiveKeysLayerFilterPlugin::xmlTypeName, {}))
                tr->pluginList.insertPlugin (*z, 0, nullptr);

            if (keysBusTrack != nullptr)
                tr->getOutput().setOutputToTrack (keysBusTrack);

            keysLayerTracks[static_cast<size_t> (i)] = tr.get();
            if (auto* lm = tr->getLevelMeterPlugin())
                keysLayers[static_cast<size_t> (i)].meter.setMeasurer (&lm->measurer);

            syncKeysLayerToTrack (i);
        }
    }

    void routeAllMidiToKeysRack()
    {
        if (edit == nullptr) return;
        edit->getTransport().ensureContextAllocated();
        if (auto* ctx = edit->getCurrentPlaybackContext())
        {
            for (auto* inInst : ctx->getAllInputs())
            {
                if (! inInst->getInputDevice().isMidi()) continue;
                for (int i = 0; i < 4; ++i)
                {
                    if (auto* tr = keysLayerTracks[static_cast<size_t> (i)])
                    {
                        (void) inInst->setTarget (tr->itemID, true, &edit->getUndoManager(), 0);
                        inInst->setRecordingEnabled (tr->itemID, false);
                    }
                }
            }
        }
    }

    void syncKeysLayerToTrack (int idx)
    {
        if (idx < 0 || idx >= 4) return;
        auto& L = keysLayers[static_cast<size_t> (idx)];
        const bool anySolo = keysLayers[0].soloBtn.getToggleState() || keysLayers[1].soloBtn.getToggleState()
                             || keysLayers[2].soloBtn.getToggleState() || keysLayers[3].soloBtn.getToggleState();
        const bool on = L.enableBtn.getToggleState() && (! anySolo || L.soloBtn.getToggleState());
        L.enableBtn.setButtonText (L.enableBtn.getToggleState() ? "ON" : "OFF");

        // Sync visual Ableton KeyZoneMap bar!
        auto& mz = keyZoneMap.zones[static_cast<size_t> (idx)];
        mz.enabled  = on;
        mz.lowNote  = L.lowNote;  mz.highNote = L.highNote;
        mz.fadeLow  = L.fadeLow;  mz.fadeHigh = L.fadeHigh;
        mz.minVel   = L.minVel;   mz.maxVel   = L.maxVel;
        keyZoneMap.repaint();

        auto* tr = keysLayerTracks[static_cast<size_t> (idx)];
        if (tr == nullptr) return;

        if (auto* vp = tr->getVolumePlugin())
            vp->setVolumeDb (static_cast<float> (L.volSlider.getValue()));

        if (auto* zone = tr->pluginList.findFirstPluginOfType<LiveKeysLayerFilterPlugin>())
        {
            zone->lowNote = L.lowNote;
            zone->highNote = L.highNote;
            zone->fadeLowNotes = L.fadeLow;
            zone->fadeHighNotes = L.fadeHigh;
            zone->minVel = L.minVel;
            zone->maxVel = L.maxVel;
            zone->octaveShift = L.octaveShift;
            zone->transposeSt = globalTransposeSt;
            zone->respondToExpression = L.exprBtn.getToggleState();
            zone->layerMuted = ! on;
        }
    }

    void openKeysLayerPluginMenu (int idx)
    {
        auto* tr = keysLayerTracks[static_cast<size_t> (idx)];
        if (tr == nullptr || edit == nullptr) return;
        auto* existing = TabLogicPluginSlots::getTrackInstrument (*tr);
        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        TabLogicPluginSlots::showPluginSlotMenu (
            &keysLayers[static_cast<size_t> (idx)].pluginBtn, *edit, *tr,
            TabLogicPluginSlots::SlotKind::Instrument, existing, nullptr,
            [safeThis, idx]
            {
                if (safeThis == nullptr) return;
                if (auto* t = safeThis->keysLayerTracks[static_cast<size_t> (idx)])
                {
                    if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*t))
                        safeThis->keysLayers[static_cast<size_t> (idx)].pluginBtn.setButtonText (inst->getName());
                    else
                        safeThis->keysLayers[static_cast<size_t> (idx)].pluginBtn.setButtonText ("+ Load VST3 / AU");
                    safeThis->routeAllMidiToKeysRack();
                }
            });
    }

    void openKeysBusVstMenu()
    {
        if (keysBusTrack == nullptr || edit == nullptr) return;
        auto fxs = TabLogicPluginSlots::getTrackAudioFx (*keysBusTrack);
        auto* existing = fxs.isEmpty() ? nullptr : fxs.getFirst();
        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        TabLogicPluginSlots::showPluginSlotMenu (
            &fxBusVstBtn, *edit, *keysBusTrack,
            TabLogicPluginSlots::SlotKind::AudioFx, existing, nullptr,
            [safeThis]
            {
                if (safeThis == nullptr || safeThis->keysBusTrack == nullptr) return;
                auto list = TabLogicPluginSlots::getTrackAudioFx (*safeThis->keysBusTrack);
                safeThis->fxBusVstBtn.setButtonText (list.isEmpty() ? "+ Bus VST3 FX" : list.getFirst()->getName());
            });
    }

    void openKeysLayerOctaveMenu (int idx)
    {
        juce::PopupMenu m;
        for (int o = -2; o <= 2; ++o)
            m.addItem (o + 10, (o > 0 ? "+" : "") + juce::String (o) + " Octave", true, keysLayers[static_cast<size_t> (idx)].octaveShift == o);

        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&keysLayers[static_cast<size_t> (idx)].octBtn),
                         [safeThis, idx] (int id)
        {
            if (safeThis == nullptr || id == 0) return;
            const int oct = id - 10;
            safeThis->keysLayers[static_cast<size_t> (idx)].octaveShift = oct;
            safeThis->keysLayers[static_cast<size_t> (idx)].octBtn.setButtonText ((oct > 0 ? "+" : "") + juce::String (oct) + " Oct");
            safeThis->syncKeysLayerToTrack (idx);
        });
    }

    // =========================================================================
    // SAVE / LOAD LIVE KEYS RIG PRESET (.tllive)
    // =========================================================================
    void saveLiveRigPreset()
    {
        storeCurrentScene();
        auto dir = getLukeDawSyncRoot().getChildFile ("LiveRigs");
        dir.createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Save Live Keys Rig (.tllive)", dir.getChildFile ("Sunday_Keys_Rig.tllive"), "*.tllive");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (! f.hasFileExtension (".tllive")) f = f.withFileExtension (".tllive");

            auto root = std::make_unique<juce::XmlElement> ("TabLogicLiveRig");
            root->setAttribute ("version", 1);
            root->setAttribute ("droneKey", droneEngine.getKeyIndex());
            root->setAttribute ("droneLevel", droneEngine.getLevel());
            root->setAttribute ("droneWarmth", droneEngine.getWarmth());

            for (int si = 0; si < 2; ++si)
            {
                auto* sEl = root->createNewChildElement ("Scene");
                sEl->setAttribute ("index", si);
                const auto& sc = scenes[static_cast<size_t> (si)];
                for (int li = 0; li < 4; ++li)
                {
                    const auto& l = sc.layers[static_cast<size_t> (li)];
                    auto* lEl = sEl->createNewChildElement ("Layer");
                    lEl->setAttribute ("index", li);
                    lEl->setAttribute ("enabled", l.enabled);
                    lEl->setAttribute ("volumeDb", l.volumeDb);
                    lEl->setAttribute ("lowNote", l.lowNote);
                    lEl->setAttribute ("highNote", l.highNote);
                    lEl->setAttribute ("fadeLow", l.fadeLow);
                    lEl->setAttribute ("fadeHigh", l.fadeHigh);
                    lEl->setAttribute ("minVel", l.minVel);
                    lEl->setAttribute ("maxVel", l.maxVel);
                    lEl->setAttribute ("octave", l.octaveShift);
                    lEl->setAttribute ("expr", l.exprSwell);
                }
                auto* fxEl = sEl->createNewChildElement ("NordFx");
                fxEl->setAttribute ("modOn", sc.fx.modOn);       fxEl->setAttribute ("modType", sc.fx.modType);
                fxEl->setAttribute ("modRate", sc.fx.modRate);   fxEl->setAttribute ("modDepth", sc.fx.modDepth);
                fxEl->setAttribute ("driveOn", sc.fx.driveOn);   fxEl->setAttribute ("driveType", sc.fx.driveType);
                fxEl->setAttribute ("driveAmt", sc.fx.driveAmt); fxEl->setAttribute ("toneTilt", sc.fx.toneTilt);
                fxEl->setAttribute ("eqOn", sc.fx.eqOn);         fxEl->setAttribute ("eqLow", sc.fx.eqLow);
                fxEl->setAttribute ("eqMid", sc.fx.eqMid);       fxEl->setAttribute ("eqHigh", sc.fx.eqHigh);
                fxEl->setAttribute ("delayOn", sc.fx.delayOn);   fxEl->setAttribute ("delayDiv", sc.fx.delayDiv);
                fxEl->setAttribute ("delayFdbk", sc.fx.delayFdbk); fxEl->setAttribute ("delayMix", sc.fx.delayMix);
                fxEl->setAttribute ("reverbOn", sc.fx.reverbOn); fxEl->setAttribute ("reverbType", sc.fx.reverbType);
                fxEl->setAttribute ("reverbDecay", sc.fx.reverbDecay); fxEl->setAttribute ("reverbMix", sc.fx.reverbMix);
                fxEl->setAttribute ("compOn", sc.fx.compOn);     fxEl->setAttribute ("compAmt", sc.fx.compAmt);
            }

            // Save loaded VST3/AU instrument states for all 4 layers!
            auto* instsEl = root->createNewChildElement ("Instruments");
            for (int li = 0; li < 4; ++li)
            {
                if (auto* tr = keysLayerTracks[static_cast<size_t> (li)])
                {
                    if (auto* ext = TabLogicPluginSlots::getTrackInstrument (*tr))
                    {
                        ext->flushPluginStateToValueTree();
                        auto* pEl = instsEl->createNewChildElement ("LayerPlugin");
                        pEl->setAttribute ("index", li);
                        pEl->setAttribute ("name", ext->desc.name);
                        pEl->setAttribute ("format", ext->desc.pluginFormatName);
                        if (auto sx = ext->state.createXml()) pEl->addChildElement (sx.release());
                    }
                }
            }
            root->writeTo (f);
        });
    }

    void loadLiveRigPreset()
    {
        auto dir = getLukeDawSyncRoot().getChildFile ("LiveRigs");
        dir.createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Load Live Keys Rig (.tllive)", dir, "*.tllive");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            auto xml = juce::XmlDocument::parse (f);
            if (xml == nullptr || ! xml->hasTagName ("TabLogicLiveRig")) return;

            droneEngine.setKeyIndex (xml->getIntAttribute ("droneKey", 7));
            droneEngine.setLevel (static_cast<float> (xml->getDoubleAttribute ("droneLevel", 0.65)));
            droneEngine.setWarmth (static_cast<float> (xml->getDoubleAttribute ("droneWarmth", 0.42)));
            updateDroneKeyStyles();

            for (auto* sEl : xml->getChildWithTagNameIterator ("Scene"))
            {
                const int si = sEl->getIntAttribute ("index", -1);
                if (si < 0 || si > 1) continue;
                auto& sc = scenes[static_cast<size_t> (si)];
                for (auto* lEl : sEl->getChildWithTagNameIterator ("Layer"))
                {
                    const int li = lEl->getIntAttribute ("index", -1);
                    if (li < 0 || li > 3) continue;
                    sc.layers[static_cast<size_t> (li)] = {
                        lEl->getBoolAttribute ("enabled", false),
                        static_cast<float> (lEl->getDoubleAttribute ("volumeDb", 0.0)),
                        lEl->getIntAttribute ("lowNote", 21), lEl->getIntAttribute ("highNote", 108),
                        lEl->getIntAttribute ("fadeLow", 0),  lEl->getIntAttribute ("fadeHigh", 0),
                        lEl->getIntAttribute ("minVel", 1),   lEl->getIntAttribute ("maxVel", 127),
                        lEl->getIntAttribute ("octave", 0),   lEl->getBoolAttribute ("expr", false)
                    };
                }
                if (auto* fxEl = sEl->getChildByName ("NordFx"))
                {
                    sc.fx.modOn    = fxEl->getBoolAttribute ("modOn");    sc.fx.modType  = fxEl->getIntAttribute ("modType");
                    sc.fx.modRate  = static_cast<float> (fxEl->getDoubleAttribute ("modRate", 0.35));
                    sc.fx.modDepth = static_cast<float> (fxEl->getDoubleAttribute ("modDepth", 0.45));
                    sc.fx.driveOn  = fxEl->getBoolAttribute ("driveOn");  sc.fx.driveType = fxEl->getIntAttribute ("driveType");
                    sc.fx.driveAmt = static_cast<float> (fxEl->getDoubleAttribute ("driveAmt", 0.28));
                    sc.fx.toneTilt = static_cast<float> (fxEl->getDoubleAttribute ("toneTilt", 0.5));
                    sc.fx.eqOn     = fxEl->getBoolAttribute ("eqOn", true);
                    sc.fx.eqLow    = static_cast<float> (fxEl->getDoubleAttribute ("eqLow", 0.0));
                    sc.fx.eqMid    = static_cast<float> (fxEl->getDoubleAttribute ("eqMid", 0.0));
                    sc.fx.eqHigh   = static_cast<float> (fxEl->getDoubleAttribute ("eqHigh", 0.0));
                    sc.fx.delayOn  = fxEl->getBoolAttribute ("delayOn");  sc.fx.delayDiv = fxEl->getIntAttribute ("delayDiv", 1);
                    sc.fx.delayFdbk = static_cast<float> (fxEl->getDoubleAttribute ("delayFdbk", 0.38));
                    sc.fx.delayMix = static_cast<float> (fxEl->getDoubleAttribute ("delayMix", 0.24));
                    sc.fx.reverbOn = fxEl->getBoolAttribute ("reverbOn", true); sc.fx.reverbType = fxEl->getIntAttribute ("reverbType", 2);
                    sc.fx.reverbDecay = static_cast<float> (fxEl->getDoubleAttribute ("reverbDecay", 0.62));
                    sc.fx.reverbMix = static_cast<float> (fxEl->getDoubleAttribute ("reverbMix", 0.28));
                    sc.fx.compOn   = fxEl->getBoolAttribute ("compOn", true);
                    sc.fx.compAmt  = static_cast<float> (fxEl->getDoubleAttribute ("compAmt", 0.30));
                }
            }

            if (auto* instsEl = xml->getChildByName ("Instruments"))
            {
                for (auto* pEl : instsEl->getChildWithTagNameIterator ("LayerPlugin"))
                {
                    const int li = pEl->getIntAttribute ("index", -1);
                    if (li < 0 || li > 3 || keysLayerTracks[static_cast<size_t> (li)] == nullptr || edit == nullptr) continue;
                    juce::PluginDescription d;
                    if (TabLogicPluginSlots::findPluginByQuery (engine, pEl->getStringAttribute ("name"), true, d, true))
                    {
                        if (auto* ext = TabLogicPluginSlots::loadPluginIntoSlot (*edit, *keysLayerTracks[static_cast<size_t> (li)],
                                                                                  d, TabLogicPluginSlots::SlotKind::Instrument,
                                                                                  TabLogicPluginSlots::getTrackInstrument (*keysLayerTracks[static_cast<size_t> (li)]),
                                                                                  false, nullptr))
                        {
                            if (auto* sx = pEl->getFirstChildElement())
                            {
                                auto vt = juce::ValueTree::fromXml (*sx);
                                if (vt.isValid()) ext->restorePluginStateFromValueTree (vt);
                            }
                            keysLayers[static_cast<size_t> (li)].pluginBtn.setButtonText (ext->getName());
                        }
                    }
                }
            }

            routeAllMidiToKeysRack();
            recallScene (0);
        });
    }

    // =========================================================================
    // TRANSPORT, SECTIONS, TRANSPOSE & HELPERS
    // =========================================================================
    void triggerSectionPad (int idx)
    {
        if (edit == nullptr || idx < 0 || idx >= static_cast<int> (markers.size())) return;
        if (! edit->getTransport().isPlaying()) jumpToSectionNow (idx);
        else { queuedSectionIdx = idx; repaint(); }
    }

    void jumpToSectionNow (int idx)
    {
        if (edit == nullptr || idx < 0 || idx >= static_cast<int> (markers.size())) return;
        const double beat = static_cast<double> (markers[static_cast<size_t> (idx)].bar - 1) * 4.0;
        edit->getTransport().setPosition (edit->tempoSequence.toTime (te::BeatPosition::fromBeats (beat)));
        activeSectionIdx = idx;
        queuedSectionIdx = -1;
        if (loopSectionBtn.getToggleState()) applySectionLoopRange (idx, true);
        repaint();
    }

    void applySectionLoopRange (int idx, bool enableLoop)
    {
        if (edit == nullptr || idx < 0 || idx >= static_cast<int> (markers.size())) return;
        const int startBar = markers[static_cast<size_t> (idx)].bar;
        const int endBar = ArrangementMarkers::getSectionEndBar (markers, idx, 4);
        const auto t1 = edit->tempoSequence.toTime (te::BeatPosition::fromBeats (static_cast<double> (startBar - 1) * 4.0));
        const auto t2 = edit->tempoSequence.toTime (te::BeatPosition::fromBeats (static_cast<double> (endBar - 1) * 4.0));
        edit->getTransport().setLoopRange ({ t1, t2 });
        edit->getTransport().looping = enableLoop;
        loopSectionBtn.setToggleState (enableLoop, juce::dontSendNotification);
        repaint();
    }

    void toggleActiveSectionLoop()
    {
        if (edit == nullptr) return;
        if (loopSectionBtn.getToggleState() && activeSectionIdx >= 0 && activeSectionIdx < static_cast<int> (markers.size()))
            applySectionLoopRange (activeSectionIdx, true);
        else
            edit->getTransport().looping = false;
    }

    void togglePlay()
    {
        if (edit == nullptr) return;
        auto& tr = edit->getTransport();
        if (tr.isPlaying()) tr.stop (false, false); else tr.play (false);
        playBtn.setButtonText (tr.isPlaying() ? "STOP" : "PLAY");
        playBtn.setColour (juce::TextButton::buttonColourId, tr.isPlaying() ? TabLogicTheme::kAmberTape.darker (0.2f) : TabLogicTheme::kPlayBtnTop);
    }

    void stopAndRewind()
    {
        if (edit == nullptr) return;
        edit->getTransport().stop (false, false);
        edit->getTransport().setPosition (te::TimePosition::fromSeconds (0.0));
        queuedSectionIdx = -1;
        playBtn.setButtonText ("PLAY");
        playBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
        repaint();
    }

    void handleTapTempo()
    {
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (lastTapSec > 0.0 && (now - lastTapSec) < 2.2 && (now - lastTapSec) > 0.22)
        {
            const double bpm = juce::jlimit (40.0, 220.0, 60.0 / (now - lastTapSec));
            if (edit != nullptr && edit->tempoSequence.getNumTempos() > 0)
                edit->tempoSequence.getTempo (0)->setBpm (std::round (bpm * 2.0) * 0.5);
        }
        lastTapSec = now;
        repaint();
    }

    void setGlobalTranspose (int st)
    {
        globalTransposeSt = juce::jlimit (-12, 12, st);
        for (int i = 0; i < 4; ++i) syncKeysLayerToTrack (i);
        if (edit != nullptr)
            for (auto* t : TrackSendsState::getMusicalTracks (*edit))
                for (auto* c : t->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        wc->setPitchChange (static_cast<float> (globalTransposeSt));
        repaint();
    }

    void sendAllNotesOff()
    {
        LiveMidiActivityTracker::instance().clearAll();
        droneEngine.setEnabled (false);
        droneToggleBtn.setToggleState (false, juce::dontSendNotification);
        if (edit != nullptr)
        {
            edit->getTransport().stop (false, false);
            for (auto* t : te::getAudioTracks (*edit))
                for (int ch = 1; ch <= 16; ++ch)
                    t->injectLiveMidiMessage (juce::MidiMessage::allNotesOff (ch), te::MPESourceID{});
        }
        playBtn.setButtonText ("PLAY");
        playBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
    }

    void openAudioMidiSettings()
    {
        auto* comp = new juce::AudioDeviceSelectorComponent (
            engine.getDeviceManager().deviceManager, 0, 2, 2, 8, true, false, true, false);
        comp->setSize (520, 420);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (comp);
        o.dialogTitle = "TabLogic Live - Audio & MIDI Setup";
        o.dialogBackgroundColour = TabLogicTheme::kPanelBg;
        o.useNativeTitleBar = true;
        o.launchAsync();
    }

    void browseAndAddSong()
    {
        chooser = std::make_unique<juce::FileChooser> ("Add .lukedaw Song to Setlist", getLukeDawSyncRoot(), "*.lukedaw");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
        {
            auto dir = fc.getResult();
            if (dir.isDirectory())
            {
                setlist.push_back ({ dir, dir.getFileNameWithoutExtension().replaceCharacter ('_', ' '), 120.0, "G major", 4, false });
                loadSongByIndex (static_cast<int> (setlist.size()) - 1);
            }
        });
    }

    double getCurrentBpm() const
    {
        return edit != nullptr ? edit->tempoSequence.getBpmAt (edit->getTransport().getPosition()) : 120.0;
    }

    void updateDroneKeyStyles()
    {
        const int curK = droneEngine.getKeyIndex();
        const bool on = droneEngine.isEnabled();
        for (int i = 0; i < 12; ++i)
            droneKeyBtns[static_cast<size_t> (i)].setColour (
                juce::TextButton::buttonColourId,
                (i == curK) ? (on ? juce::Colour (0xff2c7c96) : TabLogicTheme::kMenuActive) : TabLogicTheme::kPanelDark);
    }

    void layoutStemStrips()
    {
        if (stemsBounds.isEmpty() || stemStrips.isEmpty()) return;
        auto r = stemsBounds;
        const int n = stemStrips.size();
        const int gap = 6;
        const int sw = juce::jlimit (96, 172, (r.getWidth() - (n - 1) * gap) / juce::jmax (1, n));
        for (int i = 0; i < n; ++i)
        {
            stemStrips[i]->setBounds (r.removeFromLeft (sw));
            r.removeFromLeft (gap);
        }
    }

    // =========================================================================
    // PANEL PAINTING
    // =========================================================================
    void paintSetlistAndDroneSidebar (juce::Graphics& g)
    {
        // Setlist card
        auto sb = setlistBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (sb, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (10.0f, true));
        g.drawText ("STAGE SETLIST", setlistBounds.getX() + 10, setlistBounds.getY() + 7, 150, 14, juce::Justification::centredLeft);

        int y = setlistBounds.getY() + 30;
        for (int i = 0; i < static_cast<int> (setlist.size()); ++i)
        {
            if (y + 36 > setlistBounds.getBottom() - 58) break;
            const auto& s = setlist[static_cast<size_t> (i)];
            const bool sel = (i == currentSongIdx);
            juce::Rectangle<float> row (static_cast<float> (setlistBounds.getX() + 8), static_cast<float> (y),
                                        static_cast<float> (setlistBounds.getWidth() - 16), 35.0f);
            g.setColour (sel ? TabLogicTheme::kHeaderBg.brighter (0.14f) : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (row, 5.0f);
            g.setColour (sel ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (row, 5.0f, sel ? 1.4f : 0.8f);
            g.setColour (sel ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (10.5f, true));
            g.drawText (juce::String (i + 1) + ". " + s.title, row.toNearestInt().reduced (7, 2).withHeight (16), juce::Justification::centredLeft, true);
            g.setColour (TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::lcdFont (8.4f));
            g.drawText (juce::String (s.bpm, 0) + " BPM | " + s.key, row.toNearestInt().reduced (7, 2).withTrimmedTop (17), juce::Justification::centredLeft, true);
            y += 40;
        }
        TabLogicTheme::drawConsoleCardFrame (g, sb, 8.0f);

        // Drone Pad card
        auto db = droneBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (db, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (9.8f, true));
        g.drawText ("TONIC DRONE", droneBounds.getX() + 10, droneBounds.getY() + 9, 110, 14, juce::Justification::centredLeft);
        TabLogicTheme::drawConsoleCardFrame (g, db, 8.0f);
    }

    void paintTracksStripPanel (juce::Graphics& g)
    {
        auto b = tracksPanelBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (9.6f, true));
        g.drawText ("LIVE SECTION PADS & BACKING TRACK STEMS  (Click = Quantized Bar-1 Jump | Right-Click = Loop)",
                    tracksPanelBounds.getX() + 10, tracksPanelBounds.getY() + 6,
                    tracksPanelBounds.getWidth() - 20, 14, juce::Justification::centredLeft);

        sectionPadRects.clear();
        if (! markers.empty() && ! sectionPadsBounds.isEmpty())
        {
            auto r = sectionPadsBounds;
            const int n = static_cast<int> (markers.size());
            const int gap = 7;
            const int pw = juce::jmax (70, (r.getWidth() - (n - 1) * gap) / n);
            for (int i = 0; i < n; ++i)
            {
                auto pr = r.removeFromLeft (pw);
                r.removeFromLeft (gap);
                sectionPadRects.push_back (pr);

                const auto& mk = markers[static_cast<size_t> (i)];
                const auto col = ArrangementMarkers::colourFromHex (mk.colourHex);
                const bool isAct = (i == activeSectionIdx);
                const bool isQ   = (i == queuedSectionIdx);

                juce::ColourGradient pg (col.darker (isAct ? 0.16f : 0.65f), static_cast<float> (pr.getX()), static_cast<float> (pr.getY()),
                                         col.darker (isAct ? 0.45f : 0.82f), static_cast<float> (pr.getX()), static_cast<float> (pr.getBottom()), false);
                g.setGradientFill (pg);
                g.fillRoundedRectangle (pr.toFloat(), 5.5f);
                g.setColour (isQ ? TabLogicTheme::kAmberTape : col);
                g.fillRoundedRectangle (pr.toFloat().withHeight (4.0f), 2.0f);
                g.setColour (isQ ? TabLogicTheme::kAmberTape : (isAct ? TabLogicTheme::kCreamText : col.withAlpha (0.65f)));
                g.drawRoundedRectangle (pr.toFloat().reduced (0.5f), 5.5f, (isAct || isQ) ? 1.8f : 0.9f);

                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (11.8f, true));
                g.drawText (mk.name.toUpperCase(), pr.reduced (4, 5).withHeight (18), juce::Justification::centred, true);
                g.setColour (isQ ? TabLogicTheme::kAmberTape : TabLogicTheme::kCreamText.withAlpha (0.72f));
                g.setFont (TabLogicTheme::lcdFont (8.6f));
                g.drawText (isQ ? "QUEUED BAR 1" : ("Bar " + juce::String (mk.bar)),
                            pr.reduced (4, 3).withTrimmedTop (22), juce::Justification::centred);
            }
        }
        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void paintAbletonStackPanel (juce::Graphics& g)
    {
        auto b = abletonStackBounds.toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);

        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (10.5f, true));
        g.drawText ("ABLETON INSTRUMENT STACK  +  NORD SCENES",
                    abletonStackBounds.getX() + 10, abletonStackBounds.getY() + 10, 290, 18, juce::Justification::centredLeft);

        // Recessed macro strip tray
        if (! macroRowBounds.isEmpty())
        {
            g.setColour (juce::Colour (0xff121715));
            g.fillRoundedRectangle (macroRowBounds.toFloat(), 5.5f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.70f));
            g.drawRoundedRectangle (macroRowBounds.toFloat(), 5.5f, 0.9f);
        }

        // 4 Instrument Chain cards
        for (int i = 0; i < 4; ++i)
        {
            const auto& L = keysLayers[static_cast<size_t> (i)];
            auto rb = L.rowBounds.toFloat();
            const bool on = L.enableBtn.getToggleState();

            g.setColour (on ? TabLogicTheme::kHeaderBg : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (rb, 5.5f);
            g.setColour (on ? L.accent : L.accent.withAlpha (0.30f));
            g.fillRoundedRectangle (rb.withWidth (4.0f), 2.0f);
            g.setColour (on ? L.accent.withAlpha (0.62f) : TabLogicTheme::kWalnutEdge.withAlpha (0.72f));
            g.drawRoundedRectangle (rb.reduced (0.5f), 5.5f, 1.0f);

            g.setColour (on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.55f));
            g.setFont (TabLogicTheme::uiFont (10.2f, true));
            g.drawText (L.title, L.rowBounds.getX() + 78, L.rowBounds.getY(), 90, L.rowBounds.getHeight(),
                        juce::Justification::centredLeft, true);
        }

        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void paintNordFxRackPanel (juce::Graphics& g)
    {
        auto b = nordFxBounds.toFloat();
        // Signature subtle crimson-walnut Nord Stage hardware inspiration blended into Botanical Analog!
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);

        // Nord Stage signature warm crimson accent rail along top edge of FX panel!
        g.setColour (juce::Colour (0xffb83c32).withAlpha (0.90f));
        g.fillRoundedRectangle (b.withHeight (4.5f), 2.5f);

        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (10.5f, true));
        g.drawText ("NORD STAGE FX RACK  (LIVE KEYS BUS)",
                    nordFxBounds.getX() + 12, nordFxBounds.getY() + 10, 280, 18, juce::Justification::centredLeft);

        static const char* kModTitles[6] = {
            "MODULATION", "AMP / DRIVE", "3-BAND STAGE EQ", "TEMPO DELAY", "STAGE REVERB", "COMP & VST FX"
        };
        static const juce::uint32 kModCols[6] = {
            0xff46b5d8, 0xffd96357, 0xffcfac77, 0xff46c77c, 0xffb56ef5, 0xffe5c14b
        };
        const bool isOn[6] = { fxParams.modOn, fxParams.driveOn, fxParams.eqOn, fxParams.delayOn, fxParams.reverbOn, fxParams.compOn };

        for (int i = 0; i < 6; ++i)
        {
            auto mr = nordModRects[static_cast<size_t> (i)].toFloat();
            const auto ac = juce::Colour (kModCols[i]);
            g.setColour (isOn[i] ? TabLogicTheme::kHeaderBg.darker (0.06f) : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (mr, 6.0f);

            // Top glowing module LED rail
            g.setColour (isOn[i] ? ac : ac.withAlpha (0.25f));
            g.fillRoundedRectangle (mr.withHeight (3.0f), 1.5f);
            g.setColour (isOn[i] ? ac.withAlpha (0.55f) : TabLogicTheme::kWalnutEdge.withAlpha (0.65f));
            g.drawRoundedRectangle (mr.reduced (0.5f), 6.0f, 1.0f);

            // Glowing status LED dot beside module name
            g.setColour (isOn[i] ? ac : TabLogicTheme::kMutedCream.withAlpha (0.25f));
            g.fillEllipse (mr.getX() + 8.0f, mr.getY() + 11.0f, 6.0f, 6.0f);
            g.setColour (isOn[i] ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.55f));
            g.setFont (TabLogicTheme::uiFont (9.4f, true));
            g.drawText (kModTitles[i], static_cast<int> (mr.getX()) + 18, static_cast<int> (mr.getY()) + 6,
                        static_cast<int> (mr.getWidth()) - 60, 16, juce::Justification::centredLeft, true);
        }

        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void timerCallback() override
    {
        if (edit != nullptr)
        {
            auto& tr = edit->getTransport();
            if (tr.isPlaying())
            {
                const double curBeat = edit->tempoSequence.toBeats (tr.getPosition()).inBeats();
                const int curBar = static_cast<int> (std::floor (curBeat / 4.0)) + 1;
                if (queuedSectionIdx >= 0 && curBar != lastTrackedBar && lastTrackedBar > 0)
                {
                    jumpToSectionNow (queuedSectionIdx);
                }
                else
                {
                    for (int i = static_cast<int> (markers.size()); --i >= 0;)
                        if (curBar >= markers[static_cast<size_t> (i)].bar) { activeSectionIdx = i; break; }
                }
                lastTrackedBar = curBar;
            }
            else
            {
                lastTrackedBar = -1;
            }
        }
        repaint (stageLcdBounds);
        if (showTracksSection) repaint (sectionPadsBounds);
        keyZoneMap.repaint(); // live 88-key MIDI feedback!
    }

    TabLogicLookAndFeel lookAndFeel;
    te::Engine engine { "TabLogicLive", std::make_unique<TabLogicUIBehaviour>(), nullptr };
    std::unique_ptr<te::Edit> edit;
    LiveAmbientDroneEngine droneEngine;

    // Header
    juce::TextButton playBtn         { "PLAY" };
    juce::TextButton stopBtn         { "STOP" };
    juce::TextButton prevSongBtn     { "<" };
    juce::TextButton nextSongBtn     { ">" };
    juce::TextButton tracksToggleBtn { "Tracks" };
    juce::TextButton clickBtn        { "CLICK" };
    juce::TextButton loopSectionBtn  { "LOOP" };
    juce::TextButton tapTempoBtn     { "TAP" };
    juce::TextButton trDownBtn       { "-st" };
    juce::TextButton trUpBtn         { "+st" };
    juce::TextButton panicBtn        { "PANIC" };
    juce::TextButton audioSetupBtn   { "Audio/MIDI" };
    juce::Rectangle<int> stageLcdBounds;
    bool showTracksSection = true;

    // Setlist + Drone sidebar
    std::vector<SetlistSong> setlist;
    int currentSongIdx = -1;
    juce::String currentSongKey = "G major";
    juce::TextButton addSongBtn { "+ Song" }, refreshSetlistBtn { "Refresh" };
    juce::TextButton saveRigBtn { "Save Rig" }, loadRigBtn { "Load Rig" };
    juce::TextButton droneToggleBtn { "DRONE ON" };
    std::array<juce::TextButton, 12> droneKeyBtns;
    juce::Rectangle<int> setlistBounds, droneBounds;

    // Tracks & Sections
    std::vector<ArrangementMarkers::Marker> markers;
    std::vector<juce::Rectangle<int>> sectionPadRects;
    int activeSectionIdx = 0, queuedSectionIdx = -1, lastTrackedBar = -1;
    juce::Rectangle<int> tracksPanelBounds, sectionPadsBounds, stemsBounds;
    juce::OwnedArray<StemStrip> stemStrips;

    // Ableton Instrument Stack + Nord Scenes
    juce::TextButton sceneABtn     { "SCENE A" };
    juce::TextButton sceneBBtn     { "SCENE B" };
    juce::TextButton storeSceneBtn { "Store" };
    juce::TextButton zoneModeBtn   { "KEY ZONES" };
    AbletonKeyZoneMap keyZoneMap;
    std::array<std::unique_ptr<NordRotaryKnob>, 8> macroKnobs;
    std::array<KeysLayerUi, 4> keysLayers;
    std::array<te::AudioTrack*, 4> keysLayerTracks { nullptr, nullptr, nullptr, nullptr };
    te::AudioTrack* keysBusTrack = nullptr;
    std::array<LiveSceneSnapshot, 2> scenes;
    int activeSceneIdx = 0;
    juce::Rectangle<int> abletonStackBounds, macroRowBounds;

    // Nord Stage 4 FX Rack
    NordFxParams fxParams;
    juce::Rectangle<int> nordFxBounds;
    std::array<juce::Rectangle<int>, 6> nordModRects;
    juce::TextButton fxModOnBtn, fxDriveOnBtn, fxEqOnBtn, fxDelayOnBtn, fxReverbOnBtn, fxCompOnBtn;
    juce::TextButton fxModTypeBtn    { "Chorus" };
    juce::TextButton fxDriveTypeBtn  { "Warm Tube" };
    juce::TextButton fxDelayDivBtn   { "1/8D" };
    juce::TextButton fxReverbTypeBtn { "Hall" };
    juce::TextButton fxBusVstBtn     { "+ Bus VST3 FX" };
    std::unique_ptr<NordRotaryKnob> fxModRateK, fxModDepthK, fxDriveAmtK, fxToneTiltK;
    std::unique_ptr<NordRotaryKnob> fxEqLowK, fxEqMidK, fxEqHighK;
    std::unique_ptr<NordRotaryKnob> fxDelayFdbkK, fxDelayMixK, fxRevDecayK, fxRevMixK, fxCompAmtK;

    int globalTransposeSt = 0;
    double lastTapSec = 0.0;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LivePerformanceComponent)
};
