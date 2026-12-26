#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "LiveControllerRouter.h"
#include "LiveMidiMapper.h"
#include "LiveMidiFeedback.h"
#include "LiveStageRigSerializer.h"
#include "StageLibraryVault.h"
#include "StageAiCopilot.h"
#include "StageWelcomeOverlay.h"
#include "AudioHardwareProfiles.h"
#include "LiveControllerVisualWindow.h"
#include "LiveBluetoothRemote.h"
#include "LiveKeysEngine.h"
#include "StageTracksAndEqEngine.h"
#include "MixerView.h"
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
        zones[0] = { "1. Piano", juce::Colour (0xff46b5d8), true,  21, 108, 0, 0, 1, 127 };
        zones[1] = { "2. Pad",   juce::Colour (0xff9b66e0), false, 36, 108, 4, 0, 1, 127 };
        zones[2] = { "3. Lead",  juce::Colour (0xffe08b3e), false, 55, 108, 3, 0, 1, 127 };
        zones[3] = { "4. Bass",  juce::Colour (0xff46c77c), false, 21, 59,  0, 4, 1, 127 };
    }

    void setMode (Mode m) { mode = m; repaint(); }
    Mode getMode() const noexcept { return mode; }

    std::array<ChainZone, 4> zones;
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
            for (int zi = 0; zi < 4; ++zi)
            {
                const auto& z = zones[static_cast<size_t> (zi)];
                if (! z.enabled) continue;
                const float zx1 = pianoArea.getX() + static_cast<float> (z.lowNote - 21) * noteW;
                const float zx2 = pianoArea.getX() + static_cast<float> (z.highNote - 21 + 1) * noteW;
                const float sy = keyTop + keyH - 3.5f - static_cast<float> (zi) * 3.0f;
                g.setColour (z.colour.withAlpha (0.85f));
                g.fillRect (zx1, sy, juce::jmax (4.0f, zx2 - zx1), 2.3f);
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

        // 4 Spacious Ableton Horizontal Zone Bars directly below the 88-key piano!
        const float rowH = rowsArea.getHeight() / 4.0f;
        const float barX0 = pianoArea.getX();
        const float barW  = pianoArea.getWidth();

        for (int i = 0; i < 4; ++i)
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

        const float rowH = rowsArea.getHeight() / 4.0f;
        const int idx = juce::jlimit (0, 3, static_cast<int> ((e.position.y - rowsArea.getY()) / rowH));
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

        if (dragIdx < 0 || dragIdx > 3) return;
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

//==============================================================================
/**
 * TabLogic Live — Nord Stage 4 (with A / A+B / B Dual Scenes & Real Plugin FX Dropdowns)
 * x MainStage/Sunday Keys Refined 88-Key Editor x Ableton Instrument Stack x Controller Switcher!
 */
class LivePerformanceComponent : public juce::Component,
                                 private juce::MidiInputCallback,
                                 private juce::Timer,
                                 private juce::KeyListener
{
public:
    struct SongPatch
    {
        juce::String name;
        LiveSceneSnapshot sceneA;
        LiveSceneSnapshot sceneB;
        int sceneMode = 0; // 0=A, 1=B, 2=Both A+B
        int droneKey = 7;
    };

    struct SetlistSong
    {
        juce::File packageDir;
        juce::String title;
        double bpm = 120.0;
        juce::String key = "G major";
        int sectionCount = 0;
        bool isBuiltInDemo = false;
        std::vector<SongPatch> patches;
        int activePatchIdx = 0;
        bool patchesExpanded = false;
        juce::String mdNotes; // Per-song MD cues / chord reminders
        int transposeSt = 0;  // Per-song global transpose (-6..+6 semitones, auto-shifts keys + drone!)
    };

    LivePerformanceComponent()
    {
        setLookAndFeel (&lookAndFeel);

        ProsodyAudioHardware::initialiseMultiChannelAudio (engine, 18);
        engine.getPluginManager().createBuiltInType<LiveKeysLayerFilterPlugin>();
        engine.getPluginManager().createBuiltInType<LiveKeysNordFxPlugin>();
        engine.getPluginManager().createBuiltInType<Stage8BandEqPlugin>();
        loadSharedScannedPlugins();
        engine.getDeviceManager().deviceManager.addAudioCallback (&droneEngine);
        engine.getDeviceManager().deviceManager.addMidiInputDeviceCallback ({}, this);

        // =====================================================================
        // TOP STAGE HEADER + CONTROLLER PROFILE SWITCHER
        // =====================================================================
        hubBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        hubBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kAmberTape);
        hubBtn.setTooltip ("Open Prosody Stage Welcome Launcher (Setlist, Starters & Rig Readiness)");
        hubBtn.onClick = [this] { openWelcomeHub(); };
        addAndMakeVisible (hubBtn);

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
        tracksToggleBtn.setToggleState (false, juce::dontSendNotification);
        tracksToggleBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        tracksToggleBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kMenuActive);
        tracksToggleBtn.setTooltip ("Show / Hide Backing Tracks & Section Pads drawer");
        tracksToggleBtn.onClick = [this] { showTracksSection = tracksToggleBtn.getToggleState(); resized(); repaint(); };
        addAndMakeVisible (tracksToggleBtn);

        liveMixerBtn.setButtonText ("Mix & EQ");
        liveMixerBtn.setClickingTogglesState (true);
        liveMixerBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        liveMixerBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.22f));
        liveMixerBtn.setTooltip ("Deep Dive: Full Backing Tracks & Keys Mixer + 8-Band Parametric EQ");
        liveMixerBtn.onClick = [this] { toggleDeepLiveMixer (liveMixerBtn.getToggleState()); };
        addAndMakeVisible (liveMixerBtn);

        performModeBtn.setClickingTogglesState (true);
        performModeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        performModeBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffb83c32));
        performModeBtn.setTooltip ("Switch between BUILD RIG (setup) and PERFORM (6-foot readable live stage desk)");
        performModeBtn.onClick = [this]
        {
            showPerformMode = performModeBtn.getToggleState();
            performModeBtn.setButtonText (showPerformMode ? "BUILD" : "Perform");
            resized();
            repaint();
        };
        addAndMakeVisible (performModeBtn);

        // Secondary header tools live cleanly inside "More v" (kept as hidden state holders for shortcuts & hub)
        controllerBox.addItem ("Ctrl: Nektar Keys",        1);
        controllerBox.addItem ("Ctrl: Launch Control XL 3",2);
        controllerBox.addItem ("Ctrl: Prosody Remote BT",  3);
        controllerBox.addItem ("Ctrl: Roland JUNO-DS88",   4);
        controllerBox.setSelectedId (2, juce::dontSendNotification);
        controllerBox.setTooltip ("Switch hardware / Bluetooth tablet controller profile");
        controllerBox.onChange = [this] { applySelectedControllerProfile (true); };
        addChildComponent (controllerBox);

        hwViewBtn.setClickingTogglesState (true);
        hwViewBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        hwViewBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff275d73));
        hwViewBtn.setTooltip ("Click to open or close Interactive Hardware Controller Replica (XL 3, JUNO-DS88, Nektar, nanoKONTROL2, KeyLab)");
        hwViewBtn.onClick = [this] { openHardwareControllerWindow(); };
        addChildComponent (hwViewBtn);

        ctrlInfoBtn.setButtonText ("MIDI Map");
        ctrlInfoBtn.setClickingTogglesState (true);
        ctrlInfoBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff342a5c));
        ctrlInfoBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff6e48d9));
        ctrlInfoBtn.setTooltip ("Toggle Direct On-Stage Ableton MIDI Map Mode (Cmd+M): click ANY control -> move knob/fader!");
        ctrlInfoBtn.onClick = [this]
        {
            setInlineMidiMapMode (ctrlInfoBtn.getToggleState());
            updateStageMoreButtonState();
        };
        addChildComponent (ctrlInfoBtn);

        // Click ON/OFF + Click Volume live cleanly inside the Tracks drawer (right-click Click for IEM 3-4 router!)
        clickBtn.setClickingTogglesState (true);
        clickBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        clickBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kForestAccent);
        clickBtn.setTooltip ("Toggle Click Track ON/OFF (Right-click for Multi-Output FOH / IEM 3-4 Router)");
        clickBtn.onClick = [this] { if (edit) edit->clickTrackEnabled = clickBtn.getToggleState(); };
        clickBtn.onRightClick = [this] { openMultiOutputRouterMenu(); };
        addChildComponent (clickBtn);

        clickVolSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        clickVolSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        clickVolSlider.setRange (-40.0, 6.0, 0.1);
        clickVolSlider.setSkewFactorFromMidPoint (-10.0);
        clickVolSlider.setSliderSnapsToMousePosition (false);
        clickVolSlider.setVelocityBasedMode (true);
        clickVolSlider.setVelocityModeParameters (0.45, 1, 0.08, false);
        clickVolSlider.setValue (-1.5, juce::dontSendNotification);
        clickVolSlider.setDoubleClickReturnValue (true, 0.0);
        clickVolSlider.setTooltip ("Click Track Volume (snaps magnetically at 0.0 dB; double-click for 0 dB)");
        clickVolSlider.onValueChange = [this]
        {
            const float db = static_cast<float> (clickVolSlider.getValue());
            const float lin = (db <= -39.5f) ? 0.0f : juce::Decibels::decibelsToGain (db);
            if (edit != nullptr)
                edit->clickTrackGain = lin;
            clickVolLabel.setText (db <= -39.5f ? "Off" : (juce::String (db, 1) + "dB"), juce::dontSendNotification);
        };
        addChildComponent (clickVolSlider);

        clickVolLabel.setFont (TabLogicTheme::lcdFont (8.6f));
        clickVolLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        clickVolLabel.setJustificationType (juce::Justification::centredLeft);
        clickVolLabel.setText ("-1.5dB", juce::dontSendNotification);
        addChildComponent (clickVolLabel);

        stageLockBtn.setClickingTogglesState (true);
        stageLockBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        stageLockBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kRecordRed.darker (0.18f));
        stageLockBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kMutedCream);
        stageLockBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        stageLockBtn.setTooltip ("Live Stage Lock (Cmd+L): Blocks accidental song/patch/plugin deletion during service while keeping all performance controls live!");
        stageLockBtn.onClick = [this] { setStageLocked (stageLockBtn.getToggleState()); };
        addAndMakeVisible (stageLockBtn);

        stageMoreBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        stageMoreBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kCreamText);
        stageMoreBtn.setTooltip ("Controllers, Hardware Rig View, MIDI Map (Cmd+M), Click Toggle, Transpose, Output Routing, Audio Setup & MIDI Panic");
        stageMoreBtn.onClick = [this]
        {
            if (StageMidiMapper::instance().isMidiMapMode())
                ctrlInfoBtn.setToggleState (false, juce::sendNotificationSync);
            else
                openStageMoreMenu();
        };
        addAndMakeVisible (stageMoreBtn);

        clickIemBtn.setClickingTogglesState (false);
        clickIemBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        clickIemBtn.setTooltip ("Multi-Output Stage Router: Click/Guide -> IEM 3-4, Backing Stems -> Out 5-6, Keys + Drone -> FOH 1-2");
        clickIemBtn.onClick = [this] { openMultiOutputRouterMenu(); };
        addChildComponent (clickIemBtn);

        // Backing Tracks Drawer Controls (simple on the surface, full load/auto-section/fade/EQ/Click ready!)
        loadTracksBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff23523d));
        loadTracksBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kCreamText);
        loadTracksBtn.setTooltip ("Load multi-track backing files (WAV / AIFF / MP3 / M4A) and auto-detect song sections");
        loadTracksBtn.onClick = [this] { loadBackingTrackFiles(); };
        addChildComponent (loadTracksBtn);

        autoSectionsBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        autoSectionsBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff5cd4f2));
        autoSectionsBtn.setTooltip ("Analyze loaded backing track stems and auto-recognize Intro / Verse / Chorus / Bridge / Outro sections");
        autoSectionsBtn.onClick = [this] { autoDetectBackingSections(); };
        addChildComponent (autoSectionsBtn);

        fadeTracksBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        fadeTracksBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kAmberTape);
        fadeTracksBtn.setTooltip ("Smoothly Fade Out / Fade In all backing tracks without affecting Live Keys or Drone (Right-click to choose fade length)");
        fadeTracksBtn.onClick = [this] { triggerBackingTracksFadeToggle(); };
        fadeTracksBtn.onRightClick = [this] { openTracksFadeOptionsMenu(); };
        addChildComponent (fadeTracksBtn);

        tracksMixEqBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        tracksMixEqBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kCreamText);
        tracksMixEqBtn.setTooltip ("Open Deep-Dive Mixer & 8-Band Parametric EQ for tracks and stage output");
        tracksMixEqBtn.onClick = [this]
        {
            liveMixerBtn.setToggleState (true, juce::sendNotificationSync);
        };
        addChildComponent (tracksMixEqBtn);

        // Loop Section lives inside the collapsible Backing Tracks Drawer
        loopSectionBtn.setClickingTogglesState (true);
        loopSectionBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        loopSectionBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.2f));
        loopSectionBtn.onClick = [this] { toggleActiveSectionLoop(); };
        addChildComponent (loopSectionBtn);

        // Tap Tempo sits prominently right in the clean Stage top bar!
        tapTempoBtn.setButtonText ("TAP");
        tapTempoBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        tapTempoBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kAmberTape);
        tapTempoBtn.setTooltip ("Tap Tempo (T): click repeatedly in time to set live BPM & sync Delays");
        tapTempoBtn.onClick = [this] { handleTapTempo(); };
        addAndMakeVisible (tapTempoBtn);

        stageAiBtn.setClickingTogglesState (true);
        stageAiBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        stageAiBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff275d73));
        stageAiBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff78d4ff));
        stageAiBtn.setTooltip ("Stage AI Copilot (Cmd+/): Voice or text to build patches, sets, Studio keys & FX");
        stageAiBtn.onClick = [this] { toggleStageAiCopilot (stageAiBtn.getToggleState()); };
        addAndMakeVisible (stageAiBtn);

        trDownBtn.onClick = [this] { setGlobalTranspose (globalTransposeSt - 1); };
        trUpBtn.onClick   = [this] { setGlobalTranspose (globalTransposeSt + 1); };
        addChildComponent (trDownBtn);
        addChildComponent (trUpBtn);

        panicBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.35f));
        panicBtn.onClick = [this] { sendAllNotesOff(); };
        addChildComponent (panicBtn);

        audioSetupBtn.onClick = [this] { openAudioMidiSettings(); };
        addChildComponent (audioSetupBtn);

        stageEqView = std::make_unique<Stage8BandEqView>();
        addChildComponent (*stageEqView);

        // MainStage Setlist Songs + Per-Song Patches/Presets
        newSongBtn.onClick        = [this] { createNewBlankSong(); };
        addSongBtn.onClick        = [this] { browseAndAddSong(); };
        refreshSetlistBtn.onClick = [this] { scanSetlistSongs(); };
        addPatchBtn.onClick       = [this] { addPatchToCurrentSong (false); };
        dupPatchBtn.onClick       = [this] { addPatchToCurrentSong (true); };
        saveRigBtn.onClick        = [this] { saveLiveRigPreset(); };
        loadRigBtn.onClick        = [this] { loadLiveRigPreset(); };
        vaultBtn.onClick          = [this] { toggleStageVault(); };
        vaultBtn.setTooltip ("Open Reusable Songs & Patches Vault (Church / Band / 80s Library)");
        for (auto* b : { &newSongBtn, &addSongBtn, &refreshSetlistBtn, &addPatchBtn, &dupPatchBtn, &saveRigBtn, &loadRigBtn, &vaultBtn })
        {
            b->setColour (juce::TextButton::buttonColourId, b == &vaultBtn ? juce::Colour (0xff275d73) : TabLogicTheme::kPanelDark);
            addAndMakeVisible (*b);
        }

        // =====================================================================
        // NORD SCENE SELECTORS: SCENE A | A + B | SCENE B | STORE
        // =====================================================================
        sceneABtn.onClick     = [this] { recallSceneMode (0); };
        sceneBothBtn.onClick  = [this] { recallSceneMode (2); };
        sceneBBtn.onClick     = [this] { recallSceneMode (1); };
        storeSceneBtn.onClick = [this] { storeCurrentScene(); };
        sceneABtn.setTooltip ("Select Scene A only (key A)");
        sceneBothBtn.setTooltip ("Activate BOTH Scene A + Scene B Together! (key D)");
        sceneBBtn.setTooltip ("Select Scene B only (key B)");
        storeSceneBtn.setTooltip ("Store current layers, zones & FX into active Patch / Scene");
        addAndMakeVisible (sceneABtn);
        addAndMakeVisible (sceneBothBtn);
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
            L.lowNote  = z.lowNote;  L.highNote = z.highNote;
            L.fadeLow  = z.fadeLow;  L.fadeHigh = z.fadeHigh;
            L.minVel   = z.minVel;   L.maxVel   = z.maxVel;
            syncKeysLayerToTrack (chainIdx);
        };
        keyZoneMap.onKeyboardPlayNote = [this] (int midiNote, bool isDown)
        {
            injectLiveKeyboardNote (midiNote, isDown);
        };
        keyZoneMap.onRequestLearnSplit = [this] (int idx)
        {
            learnSplitLayerIdx = idx;
            learnSplitStep = 0;
            lastLearnedNoteSerial = LiveMidiActivityTracker::instance().noteSerial.load (std::memory_order_relaxed);
            repaint (stageLcdBounds);
        };
        addAndMakeVisible (keyZoneMap);

        // 8 Ableton Macro Knobs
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

        // 4 Ableton Instrument Stack Chains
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
            L.title = kLayerTitles[i]; L.accent = juce::Colour (kLayerCols[i]);
            L.lowNote = kDefLo[i]; L.highNote = kDefHi[i];
            L.fadeLow = kDefFLo[i]; L.fadeHigh = kDefFHi[i];
            L.exprSwell = kDefExpr[i];

            // M (Mute) / ON button (clear musical Mute language!)
            L.enableBtn.setButtonText (i == 0 ? "ON" : "M");
            L.enableBtn.setClickingTogglesState (true);
            L.enableBtn.setToggleState (i == 0, juce::dontSendNotification);
            L.enableBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.55f));
            L.enableBtn.setColour (juce::TextButton::buttonOnColourId, L.accent.darker (0.24f));
            L.enableBtn.setTooltip ("Toggle Layer ON / Muted (M)");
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
            L.octBtn.onClick = [this, i] { openKeysLayerOctaveMenu (i); };
            addAndMakeVisible (L.octBtn);

            L.exprMode = L.exprSwell ? 1 : 0;
            L.exprBtn.setClickingTogglesState (false);
            L.exprBtn.setTooltip ("Per-Layer Expression Pedal Rule (Click to cycle: OFF -> VOL -> FILT -> P+DRN)");
            L.exprBtn.onClick = [this, i]
            {
                auto& lay = keysLayers[static_cast<size_t> (i)];
                lay.exprMode = (lay.exprMode + 1) % 4;
                lay.exprSwell = (lay.exprMode > 0);
                updateLayerExprButton (i);
                syncKeysLayerToTrack (i);
            };
            addAndMakeVisible (L.exprBtn);
            updateLayerExprButton (i);

            L.volSlider.setSliderStyle (juce::Slider::LinearHorizontal);
            L.volSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            L.volSlider.setRange (-60.0, 6.0, 0.1);
            L.volSlider.setSkewFactorFromMidPoint (-12.0);
            L.volSlider.setSliderSnapsToMousePosition (false);
            L.volSlider.setVelocityBasedMode (true);
            L.volSlider.setVelocityModeParameters (0.45, 1, 0.08, false);
            L.volSlider.setValue (i == 0 ? 0.0 : -4.0, juce::dontSendNotification);
            L.volSlider.setDoubleClickReturnValue (true, 0.0);
            L.volSlider.onValueChange = [this, i] { syncKeysLayerToTrack (i); };
            addAndMakeVisible (L.volSlider);
            addAndMakeVisible (L.meter);
        }

        // =====================================================================
        // NORD STAGE 4 HARDWARE FX RACK WITH REAL DROPDOWNS & YOUR INSTALLED PLUGINS!
        // =====================================================================
        static const juce::uint32 kFxCols[6] = { 0xff46b5d8, 0xffd96357, 0xffcfac77, 0xff46c77c, 0xffb56ef5, 0xffe5c14b };
        const bool initFxOn[6] = { fxParams.modOn, fxParams.driveOn, fxParams.eqOn, fxParams.delayOn, fxParams.reverbOn, fxParams.compOn };

        for (int m = 0; m < 6; ++m)
        {
            auto& onB = fxOnBtns[static_cast<size_t> (m)];
            onB.setButtonText (initFxOn[m] ? "ON" : "OFF");
            onB.setClickingTogglesState (true);
            onB.setToggleState (initFxOn[m], juce::dontSendNotification);
            onB.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            onB.setColour (juce::TextButton::buttonOnColourId, juce::Colour (kFxCols[m]).darker (0.28f));
            onB.onClick = [this, m]
            {
                auto& b = fxOnBtns[static_cast<size_t> (m)];
                b.setButtonText (b.getToggleState() ? "ON" : "OFF");
                syncExternalFxBypass (m, b.getToggleState());
                pushNordFxToBus();
            };
            addAndMakeVisible (onB);

            auto& guiB = fxGuiBtns[static_cast<size_t> (m)];
            guiB.setButtonText ("GUI");
            guiB.setEnabled (false);
            guiB.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            guiB.setTooltip ("Open floating VST3/AU plugin window for this FX module");
            guiB.onClick = [this, m] { openExternalFxGui (m); };
            addAndMakeVisible (guiB);

            auto& prevB = fxPrevBtns[static_cast<size_t> (m)];
            prevB.setButtonText ("<");
            prevB.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            prevB.setTooltip ("Previous effect / plugin preset");
            prevB.onClick = [this, m] { stepFxDropdown (m, -1); };
            addAndMakeVisible (prevB);

            auto& nextB = fxNextBtns[static_cast<size_t> (m)];
            nextB.setButtonText (">");
            nextB.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            nextB.setTooltip ("Next effect / plugin preset");
            nextB.onClick = [this, m] { stepFxDropdown (m, 1); };
            addAndMakeVisible (nextB);

            auto& box = fxSourceBoxes[static_cast<size_t> (m)];
            box.onChange = [this, m] { onFxDropdownChanged (m); };
            addAndMakeVisible (box);
        }

        populateAllFxDropdowns();

        // Nord FX Knobs
        fxModRateK    = std::make_unique<NordRotaryKnob> ("RATE",  juce::Colour (0xff46b5d8), fxParams.modRate);
        fxModDepthK   = std::make_unique<NordRotaryKnob> ("DEPTH", juce::Colour (0xff46b5d8), fxParams.modDepth);
        fxDriveAmtK   = std::make_unique<NordRotaryKnob> ("DRIVE", juce::Colour (0xffd96357), fxParams.driveAmt);
        fxToneTiltK   = std::make_unique<NordRotaryKnob> ("TONE",  juce::Colour (0xffd96357), fxParams.toneTilt);
        fxEqLowK      = std::make_unique<NordRotaryKnob> ("LOW",   TabLogicTheme::kAmberTape, 0.5f, true);
        fxEqMidK      = std::make_unique<NordRotaryKnob> ("MID",   TabLogicTheme::kAmberTape, 0.5f, true);
        fxEqHighK     = std::make_unique<NordRotaryKnob> ("HIGH",  TabLogicTheme::kAmberTape, 0.5f, true);
        fxDelayFdbkK   = std::make_unique<NordRotaryKnob> ("FDBK",    juce::Colour (0xff46c77c), fxParams.delayFdbk / 0.85f);
        fxDelayLoPassK = std::make_unique<NordRotaryKnob> ("LoPass",  juce::Colour (0xff46c77c), fxParams.delayLoPass);
        fxDelayLoPassK->formatValue = [] (float v)
        {
            const float hz = 500.0f * std::pow (18000.0f / 500.0f, v);
            return hz >= 1000.0f ? (juce::String (hz / 1000.0f, 1) + "k") : (juce::String (juce::roundToInt (hz)) + "Hz");
        };
        fxDelayMixK    = std::make_unique<NordRotaryKnob> ("MIX",     juce::Colour (0xff46c77c), fxParams.delayMix);
        fxRevDecayK    = std::make_unique<NordRotaryKnob> ("DECAY",   juce::Colour (0xffb56ef5), fxParams.reverbDecay);
        fxRevHighCutK  = std::make_unique<NordRotaryKnob> ("HighCut", juce::Colour (0xffb56ef5), fxParams.reverbHighCut);
        fxRevHighCutK->formatValue = [] (float v)
        {
            const float hz = 700.0f * std::pow (18000.0f / 700.0f, v);
            return hz >= 1000.0f ? (juce::String (hz / 1000.0f, 1) + "k") : (juce::String (juce::roundToInt (hz)) + "Hz");
        };
        fxRevMixK      = std::make_unique<NordRotaryKnob> ("MIX",     juce::Colour (0xffb56ef5), fxParams.reverbMix);
        fxCompAmtK     = std::make_unique<NordRotaryKnob> ("COMP",    juce::Colour (0xffe5c14b), fxParams.compAmt);

        auto wireFxK = [this] (std::unique_ptr<NordRotaryKnob>& k, std::function<void (float)> fn)
        {
            k->onValueChanged = [this, cb = std::move (fn)] (float v) { cb (v); pushNordFxToBus(); };
            addAndMakeVisible (*k);
        };
        wireFxK (fxModRateK,     [this] (float v) { fxParams.modRate = v; });
        wireFxK (fxModDepthK,    [this] (float v) { fxParams.modDepth = v; });
        wireFxK (fxDriveAmtK,    [this] (float v) { fxParams.driveAmt = v; });
        wireFxK (fxToneTiltK,    [this] (float v) { fxParams.toneTilt = v; });
        wireFxK (fxEqLowK,       [this] (float v) { fxParams.eqLow  = (v - 0.5f) * 24.0f; });
        wireFxK (fxEqMidK,       [this] (float v) { fxParams.eqMid  = (v - 0.5f) * 24.0f; });
        wireFxK (fxEqHighK,      [this] (float v) { fxParams.eqHigh = (v - 0.5f) * 24.0f; });
        wireFxK (fxDelayFdbkK,   [this] (float v) { fxParams.delayFdbk = v * 0.85f; });
        wireFxK (fxDelayLoPassK, [this] (float v) { fxParams.delayLoPass = v; });
        wireFxK (fxDelayMixK,    [this] (float v) { fxParams.delayMix = v; });
        wireFxK (fxRevDecayK,    [this] (float v) { fxParams.reverbDecay = v; });
        wireFxK (fxRevHighCutK,  [this] (float v) { fxParams.reverbHighCut = v; });
        wireFxK (fxRevMixK,      [this] (float v) { fxParams.reverbMix = v; });
        wireFxK (fxCompAmtK,     [this] (float v) { fxParams.compAmt = v; });

        // Stage Tonic Drone Pad: 3 Quick Sounds (Warm / Ambient / Shimmer) + Deeper Dive (...) + Compact Filter & Vol Knobs!
        droneToggleBtn.setClickingTogglesState (true);
        droneToggleBtn.setButtonText ("ON");
        droneToggleBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        droneToggleBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff275d73));
        droneToggleBtn.onClick = [this] { droneEngine.setEnabled (droneToggleBtn.getToggleState()); updateDroneKeyStyles(); };
        addAndMakeVisible (droneToggleBtn);

        droneMoreBtn.setButtonText ("...");
        droneMoreBtn.setTooltip ("Deeper Dive: All PADS-Free-Samples, WorshipKeys 12-Key, Built-In Synths, Fade Time & Custom Folder");
        droneMoreBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        droneMoreBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kAmberTape);
        droneMoreBtn.setTooltip ("Deeper Dive: All 13 PADS-Free-Samples, Fade-In/Out, Fade Curve, Dual-Pad Layer B Blend & Auto-Key");
        droneMoreBtn.onClick = [this] { openDroneDeeperDiveMenu(); };
        addAndMakeVisible (droneMoreBtn);

        droneToggleBtn.setTooltip ("Smoothly fade the Tonic Drone ON or OFF using your configured Fade-In / Fade-Out times");
        hwViewBtn.setTooltip ("Click to open or close Interactive Hardware Controller Replica (XL 3, JUNO-DS88, Nektar, nanoKONTROL2, KeyLab)");
        ctrlInfoBtn.setTooltip ("Ableton-Style MIDI Map Mode (Cmd+M): Click any control on stage then twist a hardware knob/fader to map");
        tapTempoBtn.setTooltip ("Tap Tempo: click repeatedly in time to set song BPM");
        panicBtn.setTooltip ("All Notes Off + Stop Drone immediately");

        resolveThreeQuickDroneSlots();
        static const char* kQuickNames[3] = { "Warm", "Ambient", "Shimmer" };
        static const char* kQuickTips[3]  = {
            "Warm Drone Pad (MT Pads 1 from PADS-Free-Samples)",
            "Ambient Drone Pad (MT Pads 7 Ambient from PADS-Free-Samples)",
            "Shimmer Drone Pad (MT Pads 10 Shimmer from PADS-Free-Samples)"
        };
        for (int qi = 0; qi < 3; ++qi)
        {
            auto& qb = droneQuickBtns[static_cast<size_t> (qi)];
            qb.setButtonText (kQuickNames[qi]);
            qb.setTooltip (kQuickTips[qi]);
            qb.onClick = [this, qi]
            {
                const int optIdx = droneQuickOptionIdx[static_cast<size_t> (qi)];
                if (optIdx >= 0 && optIdx < droneEngine.getNumOptions())
                    droneEngine.selectDroneOption (optIdx);
                updateDroneQuickStyles();
            };
            addAndMakeVisible (qb);
        }
        updateDroneQuickStyles();

        droneFilterKnob = std::make_unique<NordRotaryKnob> ("FILTER", juce::Colour (0xff46b5d8), 0.78f, false);
        droneFilterKnob->setCompactInline (true);
        droneFilterKnob->formatValue = [] (float v)
        {
            const float hz = 220.0f + std::pow (v, 1.85f) * 14500.0f;
            return hz >= 1000.0f ? (juce::String (hz / 1000.0f, 1) + "k") : (juce::String (juce::roundToInt (hz)) + "Hz");
        };
        droneFilterKnob->onValueChanged = [this] (float v) { droneEngine.setWarmth (v); };
        addAndMakeVisible (*droneFilterKnob);

        droneVolKnob = std::make_unique<NordRotaryKnob> ("VOL", juce::Colour (0xff36c9b8), 0.72f, false);
        droneVolKnob->setCompactInline (true);
        droneVolKnob->onValueChanged = [this] (float v) { droneEngine.setLevel (v); };
        addAndMakeVisible (*droneVolKnob);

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

        // Wire BOTH Native Bluetooth (BLE) and HTTP/USB-C Tablet Remote servers!
        auto remoteHandler = [this] (const juce::String& cmd, const juce::String& a1, const juce::String& a2)
        {
            handleTabletRemoteCommand (cmd, a1, a2);
        };
        tabletRemote.onCommand = remoteHandler;
        bleRemote.onCommand    = remoteHandler;
        bleRemote.startAdvertising(); // Always ready for 1-tap Bluetooth connect from Samsung Fold / Tab Ultra!

        initDefaultScenes();
        updateSceneButtonStyles();
        updateDroneKeyStyles();
        LiveHardwareMidiFeedback::instance().refreshDevices();
        applySelectedControllerProfile (false);

        scanSetlistSongs();
        loadAutoRigState();
        if (! setlist.empty())
            loadSongByIndex (juce::jlimit (0, static_cast<int> (setlist.size()) - 1, currentSongIdx >= 0 ? currentSongIdx : 0));
        pushHardwareMidiFeedback();

        // Direct On-Stage Ableton MIDI Map Overlay (mounted on top of stage controls when MIDI Map is ON!)
        midiMapOverlay = std::make_unique<InlineMidiMapOverlay> (*this);
        addChildComponent (*midiMapOverlay);

        // Stage AI Copilot (Voice + Text) & Reusable Songs/Patches Vault Drawers!
        stageAiPanel = std::make_unique<StageAiCopilotPanel>();
        stageAiPanel->onPromptSubmitted = [this] (const juce::String& p) { handleStageAiPrompt (p); };
        stageAiPanel->onUndoRequested   = [this] { undoLastStageAiAction(); };
        stageAiPanel->onCloseRequested  = [this] { toggleStageAiCopilot (false); };
        addChildComponent (*stageAiPanel);

        stageVaultPanel = std::make_unique<StageVaultPanel>();
        stageVaultPanel->onSaveCurrentSong  = [this] (const juce::String& cat) { saveCurrentSongToVault (cat); };
        stageVaultPanel->onSaveCurrentPatch = [this] (const juce::String& cat) { saveCurrentPatchToVault (cat); };
        stageVaultPanel->onLoadSongIntoSet  = [this] (const StageLibraryVault::SavedSongRecord& rec) { addVaultSongToSetlist (rec); };
        stageVaultPanel->onLoadPatch        = [this] (const StageLibraryVault::SavedPatchRecord& rec, bool app) { loadVaultPatchIntoSong (rec, app); };
        stageVaultPanel->onCloseRequested   = [this] { if (stageVaultPanel) stageVaultPanel->setVisible (false); };
        addChildComponent (*stageVaultPanel);

        // Keep arrow keys & transport shortcuts working even after clicking Stage buttons/sliders
        for (int ci = 0; ci < getNumChildComponents(); ++ci)
            if (auto* child = getChildComponent (ci))
                if (child != stageAiPanel.get() && child != stageVaultPanel.get()
                    && dynamic_cast<juce::TextEditor*> (child) == nullptr)
                    child->setWantsKeyboardFocus (false);

        setWantsKeyboardFocus (true);
        setSize (1420, 880);
        startTimerHz (24);
    }

    ~LivePerformanceComponent() override
    {
        if (boundKeyWindow != nullptr)
            boundKeyWindow->removeKeyListener (this);
        stopTimer();
        saveAutoRigState();
        saveRollingBackupOnShutdown();
        StageMidiMapper::instance().setMidiMapMode (false);
        midiMapOverlay.reset();
        midiMapWindow.reset();
        bleRemote.stopAdvertising();
        tabletRemote.stopServer();
        engine.getDeviceManager().deviceManager.removeMidiInputDeviceCallback ({}, this);
        engine.getDeviceManager().deviceManager.removeAudioCallback (&droneEngine);
        for (auto& L : keysLayers) L.meter.setMeasurer (nullptr);
        if (stageEqView != nullptr) stageEqView->setEqPlugin (nullptr);
        stageEqView.reset();
        liveMixerView.reset();
        stemStrips.clear();
        edit.reset();
        setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg.darker (0.16f));

        // Top Stage Header + Walnut-Bronze Rail
        auto hdr = getLocalBounds().removeFromTop (64).toFloat();
        juce::ColourGradient hg (TabLogicTheme::kHeaderBg.brighter (0.05f), 0.0f, 0.0f,
                                 TabLogicTheme::kPanelDark.darker (0.10f), 0.0f, hdr.getBottom(), false);
        g.setGradientFill (hg);
        g.fillRect (hdr);
        g.setColour (TabLogicTheme::kWalnutRail);
        g.fillRect (0.0f, hdr.getBottom() - 3.0f, hdr.getWidth(), 3.0f);
        TabLogicTheme::drawTapeThread (g, 0.0f, hdr.getBottom() - 2.0f, hdr.getWidth());

        // Nord Stage OLED Program Display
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
            auto rightZ = leftZ.removeFromRight (156.0f);

            const juce::String scTag = (activeSceneMode == 2) ? " [A+B] " : (activeSceneMode == 1 ? " [B] " : " [A] ");
            const juce::String pNum = "P" + juce::String (juce::jmax (1, currentSongIdx + 1)).paddedLeft ('0', 2) + scTag;
            const juce::String songTitle = (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
                                               ? setlist[static_cast<size_t> (currentSongIdx)].title
                                               : "Prosody Stage";
            g.setColour (TabLogicTheme::kLcdText);
            g.setFont (TabLogicTheme::uiFont (13.0f, true));
            g.drawText (pNum + songTitle, leftZ.removeFromTop (19.0f).toNearestInt(), juce::Justification::centredLeft, true);

            const auto liveChord = LiveMidiActivityTracker::instance().detectHeldChordName();
            const bool showToast = liveStatusMsg.isNotEmpty() && liveStatusTicks > 0;
            const juce::String secStatus = (learnSplitLayerIdx >= 0)
                                               ? ("SPLIT LEARN (L" + juce::String (learnSplitLayerIdx + 1) + "): PLAY "
                                                  + (learnSplitStep == 0 ? "LOWEST KEY..." : "HIGHEST KEY..."))
                                               : (showToast
                                                      ? liveStatusMsg
                                                      : (liveChord.isNotEmpty()
                                                             ? ("CHORD: " + liveChord)
                                                             : (queuedSectionIdx >= 0 && queuedSectionIdx < static_cast<int> (markers.size())
                                                                    ? ("NEXT -> " + markers[static_cast<size_t> (queuedSectionIdx)].name.toUpperCase())
                                                                    : (activeSectionIdx >= 0 && activeSectionIdx < static_cast<int> (markers.size())
                                                                           ? ("NOW: " + markers[static_cast<size_t> (activeSectionIdx)].name.toUpperCase())
                                                                           : "STAGE READY"))));
            g.setColour (learnSplitLayerIdx >= 0 ? juce::Colour (0xfff04c4c)
                                                 : (showToast ? (stageLocked ? juce::Colour (0xfff06c5c) : juce::Colour (0xff46c77c))
                                                              : (liveChord.isNotEmpty() ? TabLogicTheme::kAmberTape
                                                                                        : (queuedSectionIdx >= 0 ? TabLogicTheme::kAmberTape : juce::Colour (0xff46b5d8)))));
            g.setFont (TabLogicTheme::lcdFont (liveChord.isNotEmpty() && ! showToast ? 12.2f : 10.4f));
            g.drawText (secStatus, leftZ.toNearestInt(), juce::Justification::centredLeft, true);

            g.setColour (TabLogicTheme::kLcdText);
            g.setFont (TabLogicTheme::lcdFont (16.5f));
            g.drawText (juce::String (bar).paddedLeft ('0', 3) + "." + juce::String (beat),
                        rightZ.removeFromTop (22.0f).toNearestInt(), juce::Justification::centredRight);

            const juce::String trStr = (globalTransposeSt == 0) ? ""
                                       : (" (" + juce::String (globalTransposeSt > 0 ? "+" : "") + juce::String (globalTransposeSt) + "st)");
            g.setColour (TabLogicTheme::kAmberCenter);
            g.setFont (TabLogicTheme::lcdFont (9.4f));
            g.drawText (juce::String (bpm, 1) + " BPM | " + currentSongKey + trStr,
                        rightZ.toNearestInt(), juce::Justification::centredRight, true);
        }

        paintSetlistAndDroneSidebar (g);
        if (showPerformMode && ! showDeepMixer)
        {
            paintPerformStageView (g);
            return;
        }
        if (showDeepMixer)
        {
            if (! deepMixerBounds.isEmpty())
            {
                g.setColour (TabLogicTheme::kPanelBg);
                g.fillRoundedRectangle (deepMixerBounds.toFloat(), 8.0f);
                TabLogicTheme::drawConsoleCardFrame (g, deepMixerBounds.toFloat(), 8.0f);
            }
            return;
        }
        if (showTracksSection)
            paintTracksStripPanel (g);
        paintAbletonStackPanel (g);
        paintNordFxRackPanel (g);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        auto hdr = area.removeFromTop (64).reduced (10, 10);

        // Clean, spacious Stage Top Menu Bar: 9 clearly readable controls + wide centered OLED LCD!
        hubBtn.setBounds (hdr.removeFromLeft (48));
        hdr.removeFromLeft (6);
        playBtn.setBounds (hdr.removeFromLeft (62));
        hdr.removeFromLeft (5);
        stopBtn.setBounds (hdr.removeFromLeft (56));
        hdr.removeFromLeft (8);
        prevSongBtn.setBounds (hdr.removeFromLeft (28));
        hdr.removeFromLeft (3);
        nextSongBtn.setBounds (hdr.removeFromLeft (28));
        hdr.removeFromLeft (12);

        stageMoreBtn.setBounds (hdr.removeFromRight (64));
        hdr.removeFromRight (5);
        stageLockBtn.setBounds (hdr.removeFromRight (56));
        hdr.removeFromRight (5);
        performModeBtn.setBounds (hdr.removeFromRight (70));
        hdr.removeFromRight (6);
        stageAiBtn.setBounds (hdr.removeFromRight (46));
        hdr.removeFromRight (6);
        tapTempoBtn.setBounds (hdr.removeFromRight (56));
        hdr.removeFromRight (6);
        liveMixerBtn.setBounds (hdr.removeFromRight (84));
        hdr.removeFromRight (6);
        tracksToggleBtn.setBounds (hdr.removeFromRight (68));
        hdr.removeFromRight (10);

        stageLcdBounds = hdr;

        auto ws = area.reduced (10, 8);

        // Left Sidebar: ONE Unified MainStage Song + Patch Setlist Tree + Compact Drone Pad!
        auto leftSide = ws.removeFromLeft (222);
        ws.removeFromLeft (10);

        droneBounds = leftSide.removeFromBottom (212);
        leftSide.removeFromBottom (8);
        setlistBounds = leftSide;
        patchesBounds = {};

        {
            auto sb = setlistBounds.reduced (8, 7);
            sb.removeFromTop (18);
            const bool showEditBtns = ! showPerformMode;
            newSongBtn.setVisible (showEditBtns);
            addPatchBtn.setVisible (showEditBtns);
            addSongBtn.setVisible (showEditBtns);
            saveRigBtn.setVisible (showEditBtns);
            loadRigBtn.setVisible (showEditBtns);
            vaultBtn.setVisible (showEditBtns);
            if (showEditBtns)
            {
                auto r2 = sb.removeFromBottom (22);
                const int bw2 = (r2.getWidth() - 8) / 3;
                saveRigBtn.setBounds (r2.removeFromLeft (bw2));
                r2.removeFromLeft (4);
                loadRigBtn.setBounds (r2.removeFromLeft (bw2));
                r2.removeFromLeft (4);
                vaultBtn.setBounds (r2);
                sb.removeFromBottom (4);
                auto r1 = sb.removeFromBottom (22);
                const int bw3 = (r1.getWidth() - 8) / 3;
                newSongBtn.setBounds  (r1.removeFromLeft (bw3));
                r1.removeFromLeft (4);
                addPatchBtn.setBounds (r1.removeFromLeft (bw3));
                r1.removeFromLeft (4);
                addSongBtn.setBounds  (r1);
            }
            refreshSetlistBtn.setVisible (false);
            dupPatchBtn.setVisible (false);
        }

        {
            auto dr = droneBounds.reduced (8, 7);
            auto dTop = dr.removeFromTop (20);
            droneToggleBtn.setBounds (dTop.removeFromRight (44));
            dTop.removeFromRight (4);
            droneMoreBtn.setBounds (dTop.removeFromRight (28));
            dr.removeFromTop (15); // clean breathing room for active Pad / Fade-In / Fade-Out subtitle!

            // Clean 3 Quick Drone Options (Warm | Ambient | Shimmer)
            auto quickRow = dr.removeFromTop (21);
            const int qw = (quickRow.getWidth() - 8) / 3;
            for (int qi = 0; qi < 3; ++qi)
            {
                droneQuickBtns[static_cast<size_t> (qi)].setBounds (quickRow.removeFromLeft (qw));
                if (qi < 2) quickRow.removeFromLeft (4);
            }
            dr.removeFromTop (5);

            // Compact inline FILTER & VOL mini rotary knobs (only 30px tall!)
            auto knobRow = dr.removeFromTop (30);
            const int halfW = knobRow.getWidth() / 2;
            if (droneFilterKnob != nullptr) droneFilterKnob->setBounds (knobRow.removeFromLeft (halfW));
            if (droneVolKnob    != nullptr) droneVolKnob->setBounds (knobRow);
            dr.removeFromTop (5);

            // 12-Key Tonic Pad Grid (C..B)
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

        // Dark Venue Perform Mode (giant readable Song/Patch, Scenes A / A+B / B, 4 Layer Meters, 8 Macros!)
        if (showPerformMode && ! showDeepMixer)
        {
            setStageDeckVisible (false);
            if (liveMixerView != nullptr) liveMixerView->setVisible (false);
            if (stageEqView != nullptr)   stageEqView->setVisible (false);
            loadTracksBtn.setVisible (false);
            autoSectionsBtn.setVisible (false);
            fadeTracksBtn.setVisible (false);
            tracksMixEqBtn.setVisible (false);
            loopSectionBtn.setVisible (false);
            clickBtn.setVisible (false);
            clickVolSlider.setVisible (false);
            clickVolLabel.setVisible (false);
            performAreaBounds = ws;
            auto pa = performAreaBounds.reduced (16, 14);
            pa.removeFromTop (108); // Giant OLED banner painted in paintPerformStageView
            pa.removeFromTop (8 + 34 + 10); // Always-visible MD Cues / Chord Reminders strip!

            auto scRow = pa.removeFromTop (56);
            const int scW = (scRow.getWidth() - 16) / 3;
            sceneABtn.setVisible (true); sceneBothBtn.setVisible (true); sceneBBtn.setVisible (true);
            sceneABtn.setBounds    (scRow.removeFromLeft (scW)); scRow.removeFromLeft (8);
            sceneBothBtn.setBounds (scRow.removeFromLeft (scW)); scRow.removeFromLeft (8);
            sceneBBtn.setBounds    (scRow);

            pa.removeFromTop (10);
            auto macRow = pa.removeFromTop (68);
            macroRowBounds = macRow;
            const int mw = macRow.getWidth() / 8;
            for (int i = 0; i < 8; ++i)
            {
                macroKnobs[static_cast<size_t> (i)]->setVisible (true);
                macroKnobs[static_cast<size_t> (i)]->setBounds (macRow.removeFromLeft (mw).reduced (3, 2));
            }

            pa.removeFromTop (10);
            const int lGap = 10;
            const int lw = (pa.getWidth() - 3 * lGap) / 4;
            for (int i = 0; i < 4; ++i)
            {
                auto card = pa.removeFromLeft (lw);
                if (i < 3) pa.removeFromLeft (lGap);
                auto& L = keysLayers[static_cast<size_t> (i)];
                L.rowBounds = card;
                auto inr = card.reduced (10, 10);
                inr.removeFromTop (28); // title
                auto topB = inr.removeFromTop (36);
                L.enableBtn.setVisible (true); L.enableBtn.setBounds (topB.removeFromLeft (64));
                topB.removeFromLeft (6);
                L.soloBtn.setVisible (true);   L.soloBtn.setBounds (topB.removeFromLeft (36));
                inr.removeFromTop (10);
                L.volSlider.setVisible (true); L.volSlider.setBounds (inr.removeFromTop (28));
                inr.removeFromTop (8);
                L.meter.setVisible (true);     L.meter.setBounds (inr.removeFromTop (18));
            }
            if (midiMapOverlay != nullptr)
                midiMapOverlay->setBounds (getLocalBounds().withTrimmedTop (64));
            if (welcomeOverlay != nullptr)
                welcomeOverlay->setBounds (getLocalBounds());
            return;
        }

        // Deep-Dive Mix & 8-Band EQ Drawer Mode (full Backing Stems, Keys Layers, Buses & 8-Band Parametric EQ!)
        setStageDeckVisible (! showDeepMixer);
        if (showDeepMixer)
        {
            deepMixerBounds = ws;
            loadTracksBtn.setVisible (false);
            autoSectionsBtn.setVisible (false);
            fadeTracksBtn.setVisible (false);
            tracksMixEqBtn.setVisible (false);
            loopSectionBtn.setVisible (false);
            clickBtn.setVisible (false);
            clickVolSlider.setVisible (false);
            clickVolLabel.setVisible (false);

            auto dm = deepMixerBounds.reduced (6);
            if (stageEqView != nullptr)
            {
                const int eqH = juce::jlimit (170, 232, dm.getHeight() * 32 / 100);
                stageEqView->setVisible (true);
                stageEqView->setBounds (dm.removeFromTop (eqH));
                dm.removeFromTop (6);
            }
            if (liveMixerView != nullptr)
            {
                liveMixerView->setVisible (true);
                liveMixerView->setBounds (dm);
            }
            return;
        }
        else
        {
            if (liveMixerView != nullptr) liveMixerView->setVisible (false);
            if (stageEqView != nullptr)   stageEqView->setVisible (false);
        }

        // Optional Backing Tracks & Section Pads Drawer (includes Click ON/OFF + Click Volume!)
        const bool showTrackHdr = showTracksSection && ! showDeepMixer;
        loadTracksBtn.setVisible (showTrackHdr);
        autoSectionsBtn.setVisible (showTrackHdr);
        fadeTracksBtn.setVisible (showTrackHdr);
        tracksMixEqBtn.setVisible (showTrackHdr);
        loopSectionBtn.setVisible (showTrackHdr);
        clickBtn.setVisible (showTrackHdr);
        clickVolSlider.setVisible (showTrackHdr);
        clickVolLabel.setVisible (showTrackHdr);
        if (showTracksSection)
        {
            tracksPanelBounds = ws.removeFromTop (148);
            ws.removeFromTop (8);
            auto tp = tracksPanelBounds.reduced (10, 7);
            auto hdrBar = tp.removeFromTop (22);
            tracksMixEqBtn.setBounds  (hdrBar.removeFromRight (68));
            hdrBar.removeFromRight (4);
            loopSectionBtn.setBounds  (hdrBar.removeFromRight (66));
            hdrBar.removeFromRight (4);
            fadeTracksBtn.setBounds   (hdrBar.removeFromRight (96));
            hdrBar.removeFromRight (4);
            autoSectionsBtn.setBounds (hdrBar.removeFromRight (88));
            hdrBar.removeFromRight (4);
            loadTracksBtn.setBounds   (hdrBar.removeFromRight (92));
            hdrBar.removeFromRight (10);

            // Click ON/OFF + Click Volume right inside the Tracks bar!
            clickVolLabel.setBounds  (hdrBar.removeFromRight (38));
            hdrBar.removeFromRight (2);
            clickVolSlider.setBounds (hdrBar.removeFromRight (88));
            hdrBar.removeFromRight (4);
            clickBtn.setBounds       (hdrBar.removeFromRight (52));

            tp.removeFromTop (4);
            sectionPadsBounds = tp.removeFromTop (44);
            tp.removeFromTop (5);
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

        // Main Performance Stage: Left 59% Refined MainStage/Ableton Stack | Right 41% Nord FX Rack!
        const int fxW = juce::jlimit (370, 510, ws.getWidth() * 41 / 100);
        nordFxBounds = ws.removeFromRight (fxW);
        ws.removeFromRight (10);
        abletonStackBounds = ws;

        // Layout Ableton Stack + RESIZABLE MainStage / Sunday Keys 88-Key Editor!
        {
            auto st = abletonStackBounds.reduced (10, 8);
            auto stHdr = st.removeFromTop (24);
            storeSceneBtn.setBounds (stHdr.removeFromRight (48));
            stHdr.removeFromRight (4);
            sceneBBtn.setBounds (stHdr.removeFromRight (60));
            stHdr.removeFromRight (3);
            sceneBothBtn.setBounds (stHdr.removeFromRight (56));
            stHdr.removeFromRight (3);
            sceneABtn.setBounds (stHdr.removeFromRight (60));
            stHdr.removeFromRight (8);
            zoneModeBtn.setBounds (stHdr.removeFromRight (76));

            st.removeFromTop (6);
            const int maxKbH = juce::jmax (130, st.getHeight() - 210);
            const int kbH = juce::jlimit (115, maxKbH, keyboardHeightPx);
            keyZoneMap.setBounds (st.removeFromTop (kbH));
            kbResizeBarBounds = st.removeFromTop (10);

            // 8 Ableton Macro Knobs strip
            auto macRow = st.removeFromTop (56);
            macroRowBounds = macRow;
            const int mw = macRow.getWidth() / 8;
            for (int i = 0; i < 8; ++i)
                macroKnobs[static_cast<size_t> (i)]->setBounds (macRow.removeFromLeft (mw).reduced (2, 1));

            st.removeFromTop (6);

            // 4 Instrument Chain Rows + Instrument Plugin Thumbnail Icon on the right!
            const int chGap = 5;
            const int chH = juce::jmax (32, (st.getHeight() - 3 * chGap) / 4);
            for (int i = 0; i < 4; ++i)
            {
                auto row = st.removeFromTop (chH);
                if (i < 3) st.removeFromTop (chGap);
                auto& L = keysLayers[static_cast<size_t> (i)];
                L.rowBounds = row;

                auto inner = row.reduced (8, 4);
                L.enableBtn.setBounds (inner.removeFromLeft (36));
                inner.removeFromLeft (4);
                L.soloBtn.setBounds (inner.removeFromLeft (24));
                inner.removeFromLeft (6);
                inner.removeFromLeft (86);
                L.pluginBtn.setBounds (inner.removeFromLeft (juce::jlimit (92, 142, inner.getWidth() * 32 / 100)));
                inner.removeFromLeft (4);
                L.octBtn.setBounds (inner.removeFromLeft (44));
                inner.removeFromLeft (4);
                L.exprBtn.setBounds (inner.removeFromLeft (42));
                inner.removeFromLeft (6);

                // Rightmost Instrument Plugin Picture/Icon Thumbnail!
                L.iconBounds = inner.removeFromRight (36);
                inner.removeFromRight (5);
                L.meter.setBounds (inner.removeFromRight (38).reduced (0, 5));
                inner.removeFromRight (5);
                L.volSlider.setBounds (inner);
            }
        }

        // Layout Nord Stage 4 Hardware FX Rack (6 Modules with < Dropdown > + GUI button + Knobs!)
        {
            auto fx = nordFxBounds.reduced (10, 8);
            fx.removeFromTop (24);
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

            auto layoutModHeader = [this] (int idx, juce::Rectangle<int>& a)
            {
                auto top = a.removeFromTop (20);
                fxOnBtns[static_cast<size_t> (idx)].setBounds (top.removeFromRight (34));
                top.removeFromRight (3);
                fxGuiBtns[static_cast<size_t> (idx)].setBounds (top.removeFromRight (30));
                a.removeFromTop (4);
                auto dropRow = a.removeFromTop (21);
                fxPrevBtns[static_cast<size_t> (idx)].setBounds (dropRow.removeFromLeft (19));
                dropRow.removeFromLeft (2);
                fxNextBtns[static_cast<size_t> (idx)].setBounds (dropRow.removeFromRight (19));
                dropRow.removeFromRight (2);
                fxSourceBoxes[static_cast<size_t> (idx)].setBounds (dropRow);
                a.removeFromTop (4);
            };

            auto lay2 = [&] (int idx, NordRotaryKnob& k1, NordRotaryKnob& k2)
            {
                auto a = nordModRects[static_cast<size_t> (idx)].reduced (8, 6);
                layoutModHeader (idx, a);
                const int kw = a.getWidth() / 2;
                k1.setBounds (a.removeFromLeft (kw).reduced (2, 0));
                k2.setBounds (a.reduced (2, 0));
            };

            auto lay3 = [&] (int idx, NordRotaryKnob& k1, NordRotaryKnob& k2, NordRotaryKnob& k3)
            {
                auto a = nordModRects[static_cast<size_t> (idx)].reduced (8, 6);
                layoutModHeader (idx, a);
                const int kw = a.getWidth() / 3;
                k1.setBounds (a.removeFromLeft (kw).reduced (1, 0));
                k2.setBounds (a.removeFromLeft (kw).reduced (1, 0));
                k3.setBounds (a.reduced (1, 0));
            };

            lay2 (0, *fxModRateK,   *fxModDepthK);
            lay2 (1, *fxDriveAmtK,  *fxToneTiltK);
            lay3 (2, *fxEqLowK,     *fxEqMidK,      *fxEqHighK);
            lay3 (3, *fxDelayFdbkK, *fxDelayLoPassK,*fxDelayMixK);
            lay3 (4, *fxRevDecayK,  *fxRevHighCutK, *fxRevMixK);

            {
                auto a = nordModRects[5].reduced (8, 6);
                layoutModHeader (5, a);
                fxCompAmtK->setBounds (a.reduced (16, 0));
            }
        }

        if (midiMapOverlay != nullptr)
            midiMapOverlay->setBounds (getLocalBounds().withTrimmedTop (64));
        if (stageAiPanel != nullptr)
        {
            const int pw = juce::jmin (740, getWidth() - 40);
            stageAiPanel->setBounds ((getWidth() - pw) / 2, 70, pw, 128);
        }
        if (stageVaultPanel != nullptr)
        {
            const int vw = juce::jmin (560, getWidth() - 60);
            const int vh = juce::jmin (500, getHeight() - 120);
            stageVaultPanel->setBounds (238, 76, vw, vh);
        }
        if (welcomeOverlay != nullptr)
            welcomeOverlay->setBounds (getLocalBounds());
    }

    void openWelcomeHub()
    {
        if (welcomeOverlay == nullptr)
        {
            welcomeOverlay = std::make_unique<StageWelcomeOverlay>();
            welcomeOverlay->onResumeBuildMode = [this]
            {
                welcomeOverlay->setVisible (false);
                if (showPerformMode) performModeBtn.triggerClick();
                grabKeyboardFocus();
            };
            welcomeOverlay->onLaunchPerformMode = [this]
            {
                welcomeOverlay->setVisible (false);
                if (! showPerformMode) performModeBtn.triggerClick();
                grabKeyboardFocus();
            };
            welcomeOverlay->onSelectSong = [this] (int idx)
            {
                welcomeOverlay->setVisible (false);
                loadSongByIndex (idx);
                grabKeyboardFocus();
            };
            welcomeOverlay->onLoadRigFile = [this]
            {
                welcomeOverlay->setVisible (false);
                loadLiveRigPreset();
            };
            welcomeOverlay->onAudioMidiSetup = [this]
            {
                welcomeOverlay->setVisible (false);
                openAudioMidiSettings();
            };
            welcomeOverlay->onStarterChosen = [this] (StageWelcomeOverlay::StarterMode mode)
            {
                welcomeOverlay->setVisible (false);
                if (mode == StageWelcomeOverlay::StarterMode::SundayKeys4Layer)
                {
                    if (showPerformMode) performModeBtn.triggerClick();
                    recallSceneMode (0);
                }
                else if (mode == StageWelcomeOverlay::StarterMode::MinimalPianoDrone)
                {
                    if (showPerformMode) performModeBtn.triggerClick();
                    for (int i = 0; i < 4; ++i)
                    {
                        keysLayers[static_cast<size_t> (i)].enableBtn.setToggleState (i == 0, juce::dontSendNotification);
                        syncKeysLayerToTrack (i);
                    }
                    droneEngine.selectDroneOption (droneQuickOptionIdx[0]);
                    updateDroneQuickStyles();
                    droneEngine.setEnabled (true);
                    droneToggleBtn.setToggleState (true, juce::dontSendNotification);
                    updateDroneKeyStyles();
                }
                else if (mode == StageWelcomeOverlay::StarterMode::BackingTracksIem)
                {
                    if (showPerformMode) performModeBtn.triggerClick();
                    if (! showTracksSection) tracksToggleBtn.triggerClick();
                    clickToIem34 = true;
                    updateMultiOutButtonLabel();
                    applyClickOutputRouting();
                }
                else if (mode == StageWelcomeOverlay::StarterMode::HardwareRigView)
                {
                    if (showPerformMode) performModeBtn.triggerClick();
                    if (hwControllerWindow == nullptr || ! hwControllerWindow->isVisible())
                        openHardwareControllerWindow();
                }
                repaint();
            };
            welcomeOverlay->onDismiss = [this] { welcomeOverlay->setVisible (false); grabKeyboardFocus(); };
            addChildComponent (*welcomeOverlay);
        }

        std::vector<StageWelcomeOverlay::SongSummary> sums;
        for (const auto& s : setlist)
            sums.push_back ({ s.title, s.bpm, s.key, static_cast<int> (s.patches.size()) });
        const int midiIns = juce::MidiInput::getAvailableDevices().size();
        const int midiOuts = LiveHardwareMidiFeedback::instance().getConnectedOutputCount();
        welcomeOverlay->refreshRigInfo (sums, currentSongIdx, midiIns, midiOuts, droneEngine.getNumOptions(), true,
                                        ProsodyAudioHardware::getActiveInterfaceSummary (engine).toShortBadge());
        welcomeOverlay->setBounds (getLocalBounds());
        welcomeOverlay->setVisible (true);
        welcomeOverlay->toFront (true);
        welcomeOverlay->grabKeyboardFocus();
    }

    void showWelcomeHubIfEnabled()
    {
        if (StageWelcomeOverlay::shouldShowOnStartup())
            openWelcomeHub();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        if (! showDeepMixer && kbResizeBarBounds.expanded (0, 3).contains (e.getPosition()))
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        else
            setMouseCursor (juce::MouseCursor::NormalCursor);
    }

    void parentHierarchyChanged() override
    {
        auto* top = getTopLevelComponent();
        if (top == this) top = nullptr;
        if (boundKeyWindow != top)
        {
            if (boundKeyWindow != nullptr)
                boundKeyWindow->removeKeyListener (this);
            boundKeyWindow = top;
            if (boundKeyWindow != nullptr)
                boundKeyWindow->addKeyListener (this);
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (setlistBounds.contains (e.getPosition()))
        {
            const int maxScroll = getSetlistScrollMax();
            if (maxScroll > 0)
            {
                const int step = juce::roundToInt (-w.deltaY * 140.0f);
                setlistScrollOffset = juce::jlimit (0, maxScroll, setlistScrollOffset + step);
                repaint (setlistBounds);
            }
            return;
        }
        juce::Component::mouseWheelMove (e, w);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (! showDeepMixer && kbResizeBarBounds.expanded (0, 3).contains (e.getPosition()))
        {
            draggingKbResize = true;
            kbResizeStartY = e.y;
            kbResizeStartH = keyboardHeightPx;
            return;
        }
        if (setlistBounds.contains (e.getPosition()))
        {
            for (const auto& row : setlistTreeRows)
            {
                if (row.bounds.contains (e.getPosition()))
                {
                    if (row.isSongHeader)
                    {
                        if (e.mods.isPopupMenu())
                        {
                            showSongContextMenu (row.songIdx);
                            return;
                        }
                        draggedSetlistIsSong = true;
                        draggedSetlistSongIdx = row.songIdx;
                        draggedSetlistPatchIdx = -1;
                        dragSetlistStartY = e.y;
                        dragSetlistCurY = e.y;
                        dragSetlistActive = false;
                    }
                    else
                    {
                        if (row.songIdx != currentSongIdx)
                            loadSongByIndex (row.songIdx);
                        if (e.mods.isPopupMenu())
                        {
                            showPatchContextMenu (row.patchIdx);
                            return;
                        }
                        draggedSetlistIsSong = false;
                        draggedSetlistSongIdx = row.songIdx;
                        draggedSetlistPatchIdx = row.patchIdx;
                        dragSetlistStartY = e.y;
                        dragSetlistCurY = e.y;
                        dragSetlistActive = false;
                    }
                    return;
                }
            }
            return;
        }
        if (! showDeepMixer)
        {
            for (int i = 0; i < 4; ++i)
            {
                if (keysLayers[static_cast<size_t> (i)].iconBounds.contains (e.getPosition()))
                {
                    openKeysLayerGuiOrMenu (i);
                    return;
                }
            }
            for (int i = 0; i < static_cast<int> (sectionPadRects.size()); ++i)
            {
                if (sectionPadRects[static_cast<size_t> (i)].contains (e.getPosition()))
                {
                    if (e.mods.isPopupMenu()) { activeSectionIdx = i; applySectionLoopRange (i, true); }
                    else                      { triggerSectionPad (i); }
                    return;
                }
            }
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (draggingKbResize)
        {
            keyboardHeightPx = juce::jlimit (115, 360, kbResizeStartH + (e.y - kbResizeStartY));
            resized();
            repaint();
            return;
        }
        if (draggedSetlistSongIdx >= 0)
        {
            dragSetlistCurY = e.y;
            if (std::abs (e.y - dragSetlistStartY) > 6)
                dragSetlistActive = true;
            repaint (setlistBounds);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        draggingKbResize = false;
        if (draggedSetlistSongIdx >= 0)
        {
            const bool wasDrag = dragSetlistActive;
            const bool isSong  = draggedSetlistIsSong;
            const int srcSong  = draggedSetlistSongIdx;
            const int srcPatch = draggedSetlistPatchIdx;
            draggedSetlistSongIdx = -1;
            draggedSetlistPatchIdx = -1;
            dragSetlistActive = false;

            if (wasDrag)
            {
                // Drag-to-Reorder Songs or Patches directly in the Setlist sidebar!
                if (isSong && srcSong >= 0 && srcSong < static_cast<int> (setlist.size()))
                {
                    int destSong = srcSong;
                    for (const auto& row : setlistTreeRows)
                        if (row.isSongHeader && e.y >= row.bounds.getCentreY())
                            destSong = row.songIdx;
                    if (destSong != srcSong && destSong >= 0 && destSong < static_cast<int> (setlist.size()))
                    {
                        auto moved = std::move (setlist[static_cast<size_t> (srcSong)]);
                        setlist.erase (setlist.begin() + srcSong);
                        setlist.insert (setlist.begin() + destSong, std::move (moved));
                        if (currentSongIdx == srcSong) currentSongIdx = destSong;
                        else if (srcSong < currentSongIdx && destSong >= currentSongIdx) --currentSongIdx;
                        else if (srcSong > currentSongIdx && destSong <= currentSongIdx) ++currentSongIdx;
                    }
                }
                else if (! isSong && srcSong == currentSongIdx && currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
                {
                    auto& s = setlist[static_cast<size_t> (currentSongIdx)];
                    int destPatch = srcPatch;
                    for (const auto& row : setlistTreeRows)
                        if (! row.isSongHeader && row.songIdx == currentSongIdx && e.y >= row.bounds.getCentreY())
                            destPatch = row.patchIdx;
                    if (destPatch != srcPatch && srcPatch >= 0 && srcPatch < static_cast<int> (s.patches.size())
                        && destPatch >= 0 && destPatch < static_cast<int> (s.patches.size()))
                    {
                        auto moved = std::move (s.patches[static_cast<size_t> (srcPatch)]);
                        s.patches.erase (s.patches.begin() + srcPatch);
                        s.patches.insert (s.patches.begin() + destPatch, std::move (moved));
                        if (s.activePatchIdx == srcPatch) s.activePatchIdx = destPatch;
                        else if (srcPatch < s.activePatchIdx && destPatch >= s.activePatchIdx) --s.activePatchIdx;
                        else if (srcPatch > s.activePatchIdx && destPatch <= s.activePatchIdx) ++s.activePatchIdx;
                    }
                }
            }
            else
            {
                // Normal single click on Song header or Patch row!
                if (isSong)
                {
                    if (srcSong == currentSongIdx && currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
                    {
                        auto& cur = setlist[static_cast<size_t> (currentSongIdx)];
                        cur.patchesExpanded = ! cur.patchesExpanded;
                        ensureActiveSetlistRowVisible();
                    }
                    else
                    {
                        loadSongByIndex (srcSong, true);
                    }
                }
                else if (srcPatch >= 0)
                {
                    selectSongPatch (srcPatch);
                }
            }
            repaint (setlistBounds);
        }
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        return handleStageKeyPress (key);
    }

    bool keyPressed (const juce::KeyPress& key, juce::Component*) override
    {
        return handleStageKeyPress (key);
    }

    bool handleStageKeyPress (const juce::KeyPress& key)
    {
        // Never hijack keys while typing in a text editor or while the Welcome Hub overlay is open
        if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
            return false;
        if (welcomeOverlay != nullptr && welcomeOverlay->isVisible())
            return false;

        if (key.getModifiers().isCommandDown() && key.getTextCharacter() == '/')
        {
            toggleStageAiCopilot (stageAiPanel == nullptr || ! stageAiPanel->isVisible());
            return true;
        }
        if (key == juce::KeyPress::escapeKey)
        {
            if (stageAiPanel != nullptr && stageAiPanel->isVisible())    { toggleStageAiCopilot (false); return true; }
            if (stageVaultPanel != nullptr && stageVaultPanel->isVisible()) { stageVaultPanel->setVisible (false); return true; }
        }
        if (key.getModifiers().isCommandDown() && (key.getTextCharacter() == 'l' || key.getTextCharacter() == 'L'))
        {
            setStageLocked (! stageLocked);
            return true;
        }
        if (key.getModifiers().isCommandDown() && (key.getTextCharacter() == 'm' || key.getTextCharacter() == 'M'))
        {
            ctrlInfoBtn.setToggleState (! ctrlInfoBtn.getToggleState(), juce::sendNotificationSync);
            return true;
        }
        if (key == juce::KeyPress::escapeKey && StageMidiMapper::instance().isMidiMapMode())
        {
            ctrlInfoBtn.setToggleState (false, juce::sendNotificationSync);
            return true;
        }
        if (key == juce::KeyPress::spaceKey) { togglePlay(); return true; }

        // MainStage-style Up/Down arrowing through Setlist Songs & Patches!
        //   Down / Up        : step through Patches inside current Song, seamlessly advancing into Next/Prev Song
        //   Cmd+Down / Right : jump directly to Next Song
        //   Cmd+Up   / Left  : jump directly to Previous Song
        if (key.getKeyCode() == juce::KeyPress::downKey)
        {
            if (key.getModifiers().isCommandDown()) loadSongByIndex (currentSongIdx + 1);
            else                                    stepSetlistUpDown (+1);
            return true;
        }
        if (key.getKeyCode() == juce::KeyPress::upKey)
        {
            if (key.getModifiers().isCommandDown()) loadSongByIndex (currentSongIdx - 1);
            else                                    stepSetlistUpDown (-1);
            return true;
        }
        if (key.getKeyCode() == juce::KeyPress::rightKey) { loadSongByIndex (currentSongIdx + 1); return true; }
        if (key.getKeyCode() == juce::KeyPress::leftKey)  { loadSongByIndex (currentSongIdx - 1); return true; }
        if (key == juce::KeyPress::returnKey
            && currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
        {
            auto& cur = setlist[static_cast<size_t> (currentSongIdx)];
            cur.patchesExpanded = ! cur.patchesExpanded;
            ensureActiveSetlistRowVisible();
            repaint (setlistBounds);
            return true;
        }

        if (key.getTextCharacter() == 'a' || key.getTextCharacter() == 'A') { recallSceneMode (0); return true; }
        if (key.getTextCharacter() == 'b' || key.getTextCharacter() == 'B') { recallSceneMode (1); return true; }
        if (key.getTextCharacter() == 'd' || key.getTextCharacter() == 'D') { recallSceneMode (2); return true; }
        if (key.getTextCharacter() == 't' || key.getTextCharacter() == 'T') { handleTapTempo(); return true; }
        if (key.getTextCharacter() == 'k' || key.getTextCharacter() == 'K') { clickBtn.triggerClick(); return true; }
        if (key.getTextCharacter() == 'l' || key.getTextCharacter() == 'L') { loopSectionBtn.triggerClick(); return true; }
        return false;
    }

    /** Public helper (also callable from automated self-tests): steps down (+1) or up (-1) across all Setlist Songs & Patches. */
    void stepSetlistUpDown (int delta)
    {
        if (setlist.empty() || delta == 0) return;
        const int numSongs = static_cast<int> (setlist.size());
        if (currentSongIdx < 0 || currentSongIdx >= numSongs)
        {
            loadSongByIndex (0);
            return;
        }

        auto& curSong = setlist[static_cast<size_t> (currentSongIdx)];
        const int numPatches = static_cast<int> (curSong.patches.size());
        const int curPatch = (numPatches > 0) ? juce::jlimit (0, numPatches - 1, curSong.activePatchIdx) : -1;

        // If the active song is currently compressed under its arrow, Up/Down steps cleanly between Songs!
        if (! curSong.patchesExpanded)
        {
            const int targetSong = currentSongIdx + (delta > 0 ? 1 : -1);
            if (targetSong >= 0 && targetSong < numSongs)
                loadSongByIndex (targetSong, false);
            return;
        }

        if (delta > 0)
        {
            if (numPatches > 0 && curPatch + 1 < numPatches)
            {
                selectSongPatch (curPatch + 1);
            }
            else if (currentSongIdx + 1 < numSongs)
            {
                // Persist current patch edits before advancing to the next song's first patch
                if (curPatch >= 0)
                {
                    storeCurrentScene();
                    auto& prev = curSong.patches[static_cast<size_t> (curPatch)];
                    prev.sceneA = scenes[0]; prev.sceneB = scenes[1]; prev.sceneMode = activeSceneMode; prev.droneKey = droneEngine.getKeyIndex();
                }
                setlist[static_cast<size_t> (currentSongIdx + 1)].activePatchIdx = 0;
                loadSongByIndex (currentSongIdx + 1);
            }
        }
        else
        {
            if (numPatches > 0 && curPatch > 0)
            {
                selectSongPatch (curPatch - 1);
            }
            else if (currentSongIdx > 0)
            {
                if (curPatch >= 0)
                {
                    storeCurrentScene();
                    auto& prev = curSong.patches[static_cast<size_t> (curPatch)];
                    prev.sceneA = scenes[0]; prev.sceneB = scenes[1]; prev.sceneMode = activeSceneMode; prev.droneKey = droneEngine.getKeyIndex();
                }
                auto& prevSong = setlist[static_cast<size_t> (currentSongIdx - 1)];
                prevSong.activePatchIdx = juce::jmax (0, static_cast<int> (prevSong.patches.size()) - 1);
                loadSongByIndex (currentSongIdx - 1);
            }
        }
        ensureActiveSetlistRowVisible();
        pushHardwareMidiFeedback();
        repaint();
    }

    int getCurrentSongIndex() const noexcept { return currentSongIdx; }
    int getCurrentPatchIndex() const noexcept
    {
        if (currentSongIdx < 0 || currentSongIdx >= static_cast<int> (setlist.size())) return -1;
        return setlist[static_cast<size_t> (currentSongIdx)].activePatchIdx;
    }

private:
    struct FxDropdownOption
    {
        int itemId = 0;
        bool isExternalPlugin = false;
        int builtInSubMode = 0;
        juce::PluginDescription pluginDesc;
    };

    struct KeysLayerUi
    {
        juce::String title;
        juce::Colour accent;
        juce::Rectangle<int> rowBounds;
        juce::Rectangle<int> iconBounds;
        juce::Image pluginThumb;
        juce::String loadedInstrumentName;
        int lowNote = 21, highNote = 108, fadeLow = 0, fadeHigh = 0;
        int minVel = 1, maxVel = 127, octaveShift = 0;
        bool exprSwell = false;
        int exprMode = 0; // 0=Off, 1=Vol(CC11), 2=Filter(CC74), 3=Layer+Drone
        int exprMinCc = 0, exprMaxCc = 127, exprCurveMode = 0; // 0=Linear, 1=Smooth Swell, 2=Fast Punch
        double lastModMs = 0.0;
        juce::TextButton enableBtn, soloBtn, pluginBtn, octBtn, exprBtn;
        ProsodyVolumeSlider volSlider;
        LevelMeterBar meter { false };
    };

    struct StemStrip : public juce::Component
    {
        te::AudioTrack* track = nullptr;
        juce::String name;
        juce::Colour accent;
        juce::TextButton muteBtn { "M" };
        ProsodyVolumeSlider fader;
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
            fader.setSliderSnapsToMousePosition (false);
            fader.setVelocityBasedMode (true);
            fader.setVelocityModeParameters (0.45, 1, 0.08, false);
            fader.setDoubleClickReturnValue (true, 0.0);
            if (auto* vp = t.getVolumePlugin()) fader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
            fader.onValueChange = [this] { if (track) if (auto* vp = track->getVolumePlugin()) vp->setVolumeDb (static_cast<float> (fader.getValue())); };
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
            g.setFont (TabLogicTheme::uiFont (9.0f, true));
            g.drawText (name, 8, 2, getWidth() - 34, 13, juce::Justification::centredLeft, true);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.7f));
            g.drawRoundedRectangle (b.reduced (0.5f), 4.5f, 0.8f);
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (5, 3);
            auto top = a.removeFromTop (14);
            muteBtn.setBounds (top.removeFromRight (20));
            a.removeFromTop (2);
            meter.setBounds (a.removeFromBottom (8));
            a.removeFromBottom (2);
            fader.setBounds (a);
        }
    };

    // =========================================================================
    // NORD FX DROPDOWNS POPULATED WITH REAL INSTALLED PLUGINS (VALHALLA, H-DELAY, UADx, PRO-Q 4!)
    // =========================================================================
    static bool isHighLatencyMasteringPlugin (const juce::String& name)
    {
        const auto low = name.toLowerCase();
        return low.contains ("ozone") || low.contains ("maximizer") || low.contains ("linear phase")
               || low.contains ("mastering") || low.contains ("multimaximizer") || low.contains ("l2 ")
               || low.contains ("l3 ") || low.contains ("irc");
    }

    void stepFxDropdown (int modIdx, int delta)
    {
        if (modIdx < 0 || modIdx >= 6) return;
        const auto& opts = fxDropdownOptions[static_cast<size_t> (modIdx)];
        if (opts.empty()) return;
        const int curId = fxSourceBoxes[static_cast<size_t> (modIdx)].getSelectedId();
        int idx = 0;
        for (int i = 0; i < static_cast<int> (opts.size()); ++i)
            if (opts[static_cast<size_t> (i)].itemId == curId) { idx = i; break; }
        idx = (idx + delta + static_cast<int> (opts.size())) % static_cast<int> (opts.size());
        fxSourceBoxes[static_cast<size_t> (modIdx)].setSelectedId (opts[static_cast<size_t> (idx)].itemId, juce::sendNotificationSync);
    }

    void populateAllFxDropdowns()
    {
        const auto allPlugins = engine.getPluginManager().knownPluginList.getTypes();

        auto fillModule = [&] (int modIdx,
                               const juce::StringArray& builtInNames,
                               int defaultBuiltInIdx,
                               const juce::StringArray& priorityQueries,
                               const juce::StringArray& categoryKeywords)
        {
            auto& box  = fxSourceBoxes[static_cast<size_t> (modIdx)];
            auto& opts = fxDropdownOptions[static_cast<size_t> (modIdx)];
            box.clear (juce::dontSendNotification);
            opts.clear();

            int nextId = 1;
            box.addSectionHeading ("Nord Built-In DSP (Zero Latency)");
            for (int i = 0; i < builtInNames.size(); ++i)
            {
                box.addItem (builtInNames[i], nextId);
                opts.push_back ({ nextId++, false, i, {} });
            }

            // Collect Luke's low-latency installed stage plugins (excluding high-latency mastering plugins like Ozone!)
            juce::Array<juce::PluginDescription> matched;
            auto alreadyHas = [&matched] (const juce::String& name)
            {
                for (const auto& m : matched)
                    if (m.name.equalsIgnoreCase (name)) return true;
                return false;
            };

            for (const auto& q : priorityQueries)
            {
                if (isHighLatencyMasteringPlugin (q)) continue;
                juce::PluginDescription best;
                if (TabLogicPluginSlots::findPluginByQuery (engine, q, false, best, true)
                    && ! isHighLatencyMasteringPlugin (best.name)
                    && ! alreadyHas (best.name))
                    matched.add (best);
            }
            for (const auto& d : allPlugins)
            {
                if (d.isInstrument || alreadyHas (d.name) || isHighLatencyMasteringPlugin (d.name)) continue;
                const auto low = d.name.toLowerCase();
                bool hit = false;
                for (const auto& kw : categoryKeywords)
                    if (low.contains (kw)) { hit = true; break; }
                if (hit)
                {
                    juce::PluginDescription pref = d;
                    TabLogicPluginSlots::findPluginByQuery (engine, d.name, false, pref, true);
                    if (! isHighLatencyMasteringPlugin (pref.name) && ! alreadyHas (pref.name))
                        matched.add (pref);
                    if (matched.size() >= 18) break;
                }
            }

            if (! matched.isEmpty())
            {
                box.addSeparator();
                box.addSectionHeading ("My Stage Plugins (Low Latency)");
                for (const auto& d : matched)
                {
                    box.addItem (d.name + "  [" + (d.pluginFormatName == "AudioUnit" ? "AU" : "VST3") + "]", nextId);
                    opts.push_back ({ nextId++, true, 0, d });
                }
            }

            box.setSelectedId (defaultBuiltInIdx + 1, juce::dontSendNotification);
        };

        // 0. MODULATION (Chorus, Phaser, Tremolo, Rotary + low-latency plugins)
        fillModule (0, { "Nord: Chorus", "Nord: Phaser", "Nord: Tremolo", "Nord: Rotary" }, fxParams.modType,
                    { "Chorus JUN-6", "Chorus DIMENSION-D", "UADx Brigade Chorus", "UADx Studio D Chorus", "Rotary CLS-222", "Phaser BI-TRON", "TAL-Chorus-LX" },
                    { "chorus", "phaser", "flanger", "rotary", "tremolo" });
        // 1. AMP / DRIVE (zero-latency tube/tape/amp only — NO Ozone!)
        fillModule (1, { "Nord: Warm Tube", "Nord: Tape Sat", "Nord: Twin Amp", "Nord: Sparkle" }, fxParams.driveType,
                    { "UADx Ampex ATR-102", "UADx Oxide Tape", "Tape MELLO-FI", "Decapitator" },
                    { "tape", "amp", "drive", "satur", "tube" });
        // 2. STAGE EQ (zero-latency stage EQ only — NO Ozone!)
        fillModule (2, { "Nord: 3-Band Stage EQ" }, 0,
                    { "FabFilter Pro-Q 4", "Pultec", "SSL Native Channel", "UADx Pultec" },
                    { "pro-q", "eq", "equalizer", "pultec" });
        // 3. TEMPO DELAY
        fillModule (3, { "Nord: 1/4 Delay", "Nord: 1/8D Dotted", "Nord: 1/8 Delay", "Nord: 1/4T Triplet" }, fxParams.delayDiv,
                    { "H-Delay", "EchoBoy Jr", "UADx Galaxy Tape Echo", "Delay TAPE-201", "Delay BRIGADE", "Delay ETERNITY" },
                    { "delay", "echo" });
        // 4. STAGE REVERB
        fillModule (4, { "Nord: Room", "Nord: Stage", "Nord: Hall", "Nord: Cathedral", "Nord: SHIMMER" }, fxParams.reverbType,
                    { "ValhallaVintageVerb", "ValhallaShimmer", "UADx Capitol Chambers", "UADx Pure Plate", "Rev PLATE-140", "Synchron Stage Reverb" },
                    { "valhalla", "reverb", "plate", "chamber", "shimmer", "verb" });
        // 5. STAGE COMP (zero-latency stage compressors only — NO Ozone Maximizer!)
        fillModule (5, { "Nord: Optical Glue Comp" }, 0,
                    { "UADx LA-2A", "UADx API 2500", "UADx SSL G Bus", "SSL Native Bus Compressor", "UADx 1176" },
                    { "comp", "la-2a", "1176", "2500", "bus comp" });
    }

    void onFxDropdownChanged (int modIdx)
    {
        if (modIdx < 0 || modIdx >= 6) return;
        const int selId = fxSourceBoxes[static_cast<size_t> (modIdx)].getSelectedId();
        const FxDropdownOption* chosen = nullptr;
        for (const auto& o : fxDropdownOptions[static_cast<size_t> (modIdx)])
            if (o.itemId == selId) { chosen = &o; break; }
        if (chosen == nullptr) return;

        // Remove any previously hosted external plugin for this module
        if (auto* prev = externalFxPlugins[static_cast<size_t> (modIdx)])
        {
            prev->deleteFromParent();
            externalFxPlugins[static_cast<size_t> (modIdx)] = nullptr;
        }

        auto setExtFlag = [this, modIdx] (bool isExt)
        {
            if (modIdx == 0) fxParams.modExternal    = isExt;
            if (modIdx == 1) fxParams.driveExternal  = isExt;
            if (modIdx == 2) fxParams.eqExternal     = isExt;
            if (modIdx == 3) fxParams.delayExternal  = isExt;
            if (modIdx == 4) fxParams.reverbExternal = isExt;
            if (modIdx == 5) fxParams.compExternal   = isExt;
        };

        if (! chosen->isExternalPlugin)
        {
            setExtFlag (false);
            if (modIdx == 0) fxParams.modType    = chosen->builtInSubMode;
            if (modIdx == 1) fxParams.driveType  = chosen->builtInSubMode;
            if (modIdx == 3) fxParams.delayDiv   = chosen->builtInSubMode;
            if (modIdx == 4) fxParams.reverbType = chosen->builtInSubMode;
            fxGuiBtns[static_cast<size_t> (modIdx)].setEnabled (false);
            fxGuiBtns[static_cast<size_t> (modIdx)].setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        }
        else if (keysBusTrack != nullptr && edit != nullptr)
        {
            // Load the real installed VST3/AU plugin (e.g. ValhallaVintageVerb, H-Delay, Pro-Q 4, LA-2A) onto the Keys FX Bus!
            if (auto* ext = TabLogicPluginSlots::loadPluginIntoSlot (*edit, *keysBusTrack, chosen->pluginDesc,
                                                                      TabLogicPluginSlots::SlotKind::AudioFx, nullptr, true, nullptr))
            {
                externalFxPlugins[static_cast<size_t> (modIdx)] = ext;
                setExtFlag (true);
                // Auto-turn the module ON when user picks a real plugin!
                fxOnBtns[static_cast<size_t> (modIdx)].setToggleState (true, juce::dontSendNotification);
                fxOnBtns[static_cast<size_t> (modIdx)].setButtonText ("ON");
                ext->setEnabled (true);
                fxGuiBtns[static_cast<size_t> (modIdx)].setEnabled (true);
                fxGuiBtns[static_cast<size_t> (modIdx)].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
            }
        }
        pushNordFxToBus();
    }

    void syncExternalFxBypass (int modIdx, bool enabled)
    {
        if (modIdx >= 0 && modIdx < 6)
            if (auto* ext = externalFxPlugins[static_cast<size_t> (modIdx)])
                ext->setEnabled (enabled);
    }

    void openExternalFxGui (int modIdx)
    {
        if (modIdx >= 0 && modIdx < 6)
            if (auto* ext = externalFxPlugins[static_cast<size_t> (modIdx)])
                TabLogicPluginSlots::showPluginGuiWhenReady (te::ExternalPlugin::Ptr (ext));
    }

    // =========================================================================
    // CONTROLLER PROFILE SWITCHER (NEKTAR / NOVATION MK3 / TABLET REMOTE / ROLAND)
    // =========================================================================
    /** Direct On-Stage Ableton MIDI Map Overlay (lights up every knob/fader/button in purple with its CC badge!) */
    struct InlineMidiMapOverlay : public juce::Component
    {
        LivePerformanceComponent& owner;
        juce::TextButton tableBtn { "Mapping Table & Presets..." };
        juce::TextButton doneBtn  { "Exit MIDI Map (Esc)" };

        struct TargetBox { juce::Rectangle<int> bounds; juce::String tid; juce::String lbl; };

        explicit InlineMidiMapOverlay (LivePerformanceComponent& o) : owner (o)
        {
            tableBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
            tableBtn.onClick = [this] { owner.openAbletonMidiMapWindow(); };
            addAndMakeVisible (tableBtn);

            doneBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffb83c32));
            doneBtn.onClick = [this] { owner.ctrlInfoBtn.setToggleState (false, juce::sendNotificationSync); };
            addAndMakeVisible (doneBtn);
        }

        std::vector<TargetBox> collectTargets() const
        {
            std::vector<TargetBox> out;
            auto addComp = [&] (const juce::Component& c, const juce::String& tid, const juce::String& lbl)
            {
                if (! c.isVisible()) return;
                auto r = owner.getLocalArea (&c, c.getLocalBounds()).translated (0, -64);
                if (! r.isEmpty()) out.push_back ({ r, tid, lbl });
            };
            static const char* kMacLbls[8] = { "BRIGHT", "SWELL", "WARMTH", "DRIVE", "MOD", "DELAY", "REVERB", "DRONE" };
            for (int i = 0; i < 8; ++i)
                if (owner.macroKnobs[static_cast<size_t> (i)])
                    addComp (*owner.macroKnobs[static_cast<size_t> (i)], "macro:" + juce::String (i), juce::String ("Macro: ") + kMacLbls[i]);
            for (int i = 0; i < 4; ++i)
            {
                const auto& L = owner.keysLayers[static_cast<size_t> (i)];
                addComp (L.volSlider, "lvol:" + juce::String (i), L.title + " Vol");
                addComp (L.enableBtn, "layer:" + juce::String (i), L.title + " M/ON");
            }
            static const char* kFxLbls[6] = { "Mod FX", "Drive FX", "EQ FX", "Delay FX", "Reverb FX", "Comp FX" };
            for (int m = 0; m < 6; ++m)
                addComp (owner.fxOnBtns[static_cast<size_t> (m)], "fxon:" + juce::String (m), juce::String (kFxLbls[m]) + " ON/OFF");

            // All 14 Nord / External FX Knobs (including H-Delay LoPass & Valhalla HighCut!)
            NordRotaryKnob* fxKnobs[14] = {
                owner.fxModRateK.get(), owner.fxModDepthK.get(),
                owner.fxDriveAmtK.get(), owner.fxToneTiltK.get(),
                owner.fxEqLowK.get(), owner.fxEqMidK.get(), owner.fxEqHighK.get(),
                owner.fxDelayFdbkK.get(), owner.fxDelayMixK.get(),
                owner.fxRevDecayK.get(), owner.fxRevMixK.get(),
                owner.fxCompAmtK.get(),
                owner.fxDelayLoPassK.get(), owner.fxRevHighCutK.get()
            };
            static const char* kFxKnobLbls[14] = {
                "FX: Mod Rate", "FX: Mod Depth",
                "FX: Amp Drive", "FX: Amp Tone",
                "FX: EQ Low", "FX: EQ Mid", "FX: EQ High",
                "FX: Delay Fdbk", "FX: Delay Mix",
                "FX: Reverb Decay", "FX: Reverb Mix",
                "FX: Comp Amount",
                "FX: Delay LoPass", "FX: Reverb HighCut"
            };
            for (int k = 0; k < 14; ++k)
                if (fxKnobs[k] != nullptr)
                    addComp (*fxKnobs[k], "fxval:" + juce::String (k), kFxKnobLbls[k]);

            addComp (owner.sceneABtn, "scene:0", "Scene A");
            addComp (owner.sceneBothBtn, "scene:2", "BOTH A + B");
            addComp (owner.sceneBBtn, "scene:1", "Scene B");
            addComp (owner.droneToggleBtn, "droneToggle", "Drone ON/OFF");
            if (owner.droneFilterKnob != nullptr) addComp (*owner.droneFilterKnob, "droneFilter", "Drone Filter");
            if (owner.droneVolKnob    != nullptr) addComp (*owner.droneVolKnob,    "droneVol",    "Drone Volume");
            return out;
        }

        void resized() override
        {
            auto bar = getLocalBounds().removeFromTop (32).reduced (10, 4);
            doneBtn.setBounds  (bar.removeFromRight (146));
            bar.removeFromRight (8);
            tableBtn.setBounds (bar.removeFromRight (172));
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff140e24).withAlpha (0.42f));

            // Top Ableton MIDI Map Banner
            auto bar = getLocalBounds().removeFromTop (32);
            g.setColour (juce::Colour (0xff2b1d52).withAlpha (0.95f));
            g.fillRect (bar);
            g.setColour (juce::Colour (0xff9b66e0));
            g.drawHorizontalLine (bar.getBottom() - 1, 0.0f, static_cast<float> (getWidth()));

            auto& mm = StageMidiMapper::instance();
            const auto learning = mm.getLearningLabel();
            const juce::String banner = learning.isNotEmpty()
                ? ("MIDI LEARN ACTIVE -> Move any knob or fader on your controller for: " + learning)
                : ("ABLETON MIDI MAP MODE  |  Click any purple control below -> move a knob/fader to bind   (" + mm.getLastMidiActivityText() + ")");
            g.setColour (learning.isNotEmpty() ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (11.2f, true));
            g.drawText (banner, bar.reduced (12, 2).withTrimmedRight (330), juce::Justification::centredLeft, true);

            const auto learnId = mm.getLearningTargetId();
            for (const auto& t : collectTargets())
            {
                const bool isLearn = (t.tid == learnId);
                const auto badge = mm.getCcBadgeForTarget (t.tid);
                const auto fillCol = isLearn ? juce::Colour (0xffe0463c).withAlpha (0.55f)
                                             : (badge.isNotEmpty() ? juce::Colour (0xff6e48d9).withAlpha (0.46f)
                                                                   : juce::Colour (0xff49328a).withAlpha (0.34f));
                g.setColour (fillCol);
                g.fillRoundedRectangle (t.bounds.toFloat(), 5.0f);
                g.setColour (isLearn ? TabLogicTheme::kLcdText : juce::Colour (0xffb58aff));
                g.drawRoundedRectangle (t.bounds.toFloat(), 5.0f, isLearn ? 2.0f : 1.2f);

                const juce::String tag = isLearn ? "MOVE..." : (badge.isNotEmpty() ? badge : "+ MAP");
                g.setColour (juce::Colours::black.withAlpha (0.72f));
                auto pill = t.bounds.withSizeKeepingCentre (juce::jmin (t.bounds.getWidth() - 2, 48), 14);
                g.fillRoundedRectangle (pill.toFloat(), 3.0f);
                g.setColour (isLearn ? TabLogicTheme::kLcdText : (badge.isNotEmpty() ? juce::Colour (0xff5cd4f2) : TabLogicTheme::kCreamText));
                g.setFont (TabLogicTheme::lcdFont (8.4f));
                g.drawText (tag, pill, juce::Justification::centred);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            for (const auto& t : collectTargets())
            {
                if (t.bounds.contains (e.getPosition()))
                {
                    auto& mm = StageMidiMapper::instance();
                    if (mm.getLearningTargetId() == t.tid) mm.cancelLearn();
                    else                                   mm.armLearn (t.tid, t.lbl);
                    repaint();
                    return;
                }
            }
        }
    };

    void setInlineMidiMapMode (bool active)
    {
        StageMidiMapper::instance().setMidiMapMode (active);
        if (midiMapOverlay != nullptr)
        {
            midiMapOverlay->setVisible (active);
            midiMapOverlay->setBounds (getLocalBounds().withTrimmedTop (64));
            if (active) midiMapOverlay->toFront (true);
            midiMapOverlay->repaint();
        }
        repaint();
    }

    void openMultiOutputRouterMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("MULTI-OUTPUT STAGE BUS ROUTER");
        m.addItem (1, "Click & Guide -> Out 1-2 (FOH Stereo)",         true, ! clickToIem34);
        m.addItem (2, "Click & Guide -> Out 3-4 (IEM / Drummer Bus)",   true, clickToIem34);
        m.addSeparator();
        m.addItem (10, "Backing Stems -> Out 1-2 (FOH Stereo)",        true, stemsOutPair == 0);
        m.addItem (11, "Backing Stems -> Out 3-4 (Dedicated Bus A)",   true, stemsOutPair == 1);
        m.addItem (12, "Backing Stems -> Out 5-6 (Dedicated Stems Bus)",true, stemsOutPair == 2);
        m.addSeparator();
        const int fbOuts = LiveHardwareMidiFeedback::instance().getConnectedOutputCount();
        m.addItem (20, "Refresh Hardware MIDI Out Feedback (" + juce::String (fbOuts) + " connected)");

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&clickIemBtn), [this] (int res)
        {
            if (res == 1)      clickToIem34 = false;
            else if (res == 2) clickToIem34 = true;
            else if (res >= 10 && res <= 12) stemsOutPair = res - 10;
            else if (res == 20)
            {
                LiveHardwareMidiFeedback::instance().refreshDevices();
                LiveHardwareMidiFeedback::instance().resetCache();
                pushHardwareMidiFeedback();
                return;
            }
            else return;

            updateMultiOutButtonLabel();
            applyClickOutputRouting();
        });
    }

    void updateMultiOutButtonLabel()
    {
        if (clickToIem34 && stemsOutPair == 2)      clickIemBtn.setButtonText ("MULTI");
        else if (clickToIem34)                      clickIemBtn.setButtonText ("IEM 3-4");
        else if (stemsOutPair == 2)                 clickIemBtn.setButtonText ("STM 5-6");
        else                                        clickIemBtn.setButtonText ("FOH 1-2");
        clickIemBtn.setColour (juce::TextButton::buttonColourId,
                               (clickToIem34 || stemsOutPair > 0) ? juce::Colour (0xff275d73) : TabLogicTheme::kPanelDark);
    }

    void pushHardwareMidiFeedback()
    {
        auto& fb = LiveHardwareMidiFeedback::instance();
        for (int i = 0; i < 4; ++i)
        {
            const auto& L = keysLayers[static_cast<size_t> (i)];
            fb.sendTargetFeedback ("layer:" + juce::String (i), L.enableBtn.getToggleState() ? 1.0f : 0.0f);
            fb.sendTargetFeedback ("lvol:" + juce::String (i), static_cast<float> ((L.volSlider.getValue() + 60.0) / 66.0));
        }
        fb.sendTargetFeedback ("scene:0", activeSceneMode == 0 ? 1.0f : 0.0f);
        fb.sendTargetFeedback ("scene:1", activeSceneMode == 1 ? 1.0f : 0.0f);
        fb.sendTargetFeedback ("scene:2", activeSceneMode == 2 ? 1.0f : 0.0f);
        fb.sendTargetFeedback ("droneToggle", droneEngine.isEnabled() ? 1.0f : 0.0f);
        fb.sendTargetFeedback ("droneFilter", droneEngine.getWarmth());
        fb.sendTargetFeedback ("droneVol", droneEngine.getLevel());
        for (int i = 0; i < 8; ++i)
            if (macroKnobs[static_cast<size_t> (i)] != nullptr)
                fb.sendTargetFeedback ("macro:" + juce::String (i), macroKnobs[static_cast<size_t> (i)]->getValue());
        for (int m = 0; m < 6; ++m)
            fb.sendTargetFeedback ("fxon:" + juce::String (m), fxOnBtns[static_cast<size_t> (m)].getToggleState() ? 1.0f : 0.0f);

        juce::String sTitle = "Prosody Stage";
        juce::String pName  = "Live Patch";
        if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
        {
            const auto& s = setlist[static_cast<size_t> (currentSongIdx)];
            sTitle = s.title;
            if (s.activePatchIdx >= 0 && s.activePatchIdx < static_cast<int> (s.patches.size()))
                pName = s.patches[static_cast<size_t> (s.activePatchIdx)].name;
        }
        fb.sendOledUpdate (sTitle, pName);
    }

    void applyClickOutputRouting()
    {
        if (edit == nullptr) return;
        // Route click to hardware outputs 3-4 when IEM 3-4 is enabled and a 4+ channel interface is connected
        {
            const float cDb = static_cast<float> (clickVolSlider.getValue());
            edit->clickTrackGain = (cDb <= -39.5f) ? 0.0f : juce::Decibels::decibelsToGain (cDb);
        }
        auto& dm = engine.getDeviceManager();

        auto findOutPairName = [&dm] (const juce::StringArray& tokens) -> juce::String
        {
            for (int i = 0; i < dm.getNumWaveOutDevices(); ++i)
                if (auto* dev = dm.getWaveOutDevice (i))
                    for (const auto& tk : tokens)
                        if (dev->getName().containsIgnoreCase (tk))
                            return dev->getName();
            return {};
        };

        if (clickToIem34)
        {
            const auto iemName = findOutPairName ({ "3-4", "Out 3", "Output 3", "3/4", " 3" });
            edit->setClickTrackOutput (iemName);
        }
        else
        {
            edit->setClickTrackOutput ({});
        }

        // Route Backing Stems (all musical tracks that aren't live keys layers/bus) to chosen output bus!
        juce::String stemsDest;
        if (stemsOutPair == 1)      stemsDest = findOutPairName ({ "3-4", "Out 3", "Output 3", "3/4" });
        else if (stemsOutPair == 2) stemsDest = findOutPairName ({ "5-6", "Out 5", "Output 5", "5/6" });

        for (auto* tr : te::getAudioTracks (*edit))
        {
            if (tr == nullptr) continue;
            if (tr->state.getProperty ("isLiveKeysLayer", false) || tr->state.getProperty ("isLiveKeysBus", false))
                continue;
            if (stemsDest.isNotEmpty())
                tr->getOutput().setOutputToDeviceID (stemsDest);
            else
                tr->getOutput().setOutputToDefaultDevice (false);
        }
    }

    static juce::File getAutoSaveRigFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("prosody_stage_autosave.xml");
    }

    void saveAutoRigState()
    {
        if (setlist.empty()) return;
        storeCurrentScene();
        if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
        {
            auto& s = setlist[static_cast<size_t> (currentSongIdx)];
            if (s.activePatchIdx >= 0 && s.activePatchIdx < static_cast<int> (s.patches.size()))
            {
                auto& p = s.patches[static_cast<size_t> (s.activePatchIdx)];
                p.sceneA = scenes[0]; p.sceneB = scenes[1]; p.sceneMode = activeSceneMode; p.droneKey = droneEngine.getKeyIndex();
            }
        }

        auto root = std::make_unique<juce::XmlElement> ("ProsodyStageAutoSave");
        root->setAttribute ("currentSongIdx", currentSongIdx);
        root->setAttribute ("keyboardHeightPx", keyboardHeightPx);
        root->setAttribute ("controllerId", controllerBox.getSelectedId());
        root->setAttribute ("clickToIem34", clickToIem34);
        root->setAttribute ("stemsOutPair", stemsOutPair);
        root->setAttribute ("droneOptionIdx", droneEngine.getSelectedOptionIndex());
        root->setAttribute ("droneLayerBIdx", droneEngine.getLayerBOptionIndex());
        root->setAttribute ("droneLayerBBlend", static_cast<double> (droneEngine.getLayerBBlend()));
        root->setAttribute ("droneFadeInSec",  static_cast<double> (droneEngine.getFadeInSeconds()));
        root->setAttribute ("droneFadeOutSec", static_cast<double> (droneEngine.getFadeOutSeconds()));
        root->setAttribute ("droneXfadeSec",   static_cast<double> (droneEngine.getCrossfadeSeconds()));
        root->setAttribute ("droneFadeCurve",  droneEngine.getFadeCurve());
        root->setAttribute ("droneFilter", static_cast<double> (droneEngine.getWarmth()));
        root->setAttribute ("droneVol", static_cast<double> (droneEngine.getLevel()));
        root->setAttribute ("droneAutoKey", droneAutoFollowKey);
        root->setAttribute ("sustainInverted", sustainPedalInverted);
        root->setAttribute ("footswitchNextCc", footswitchNextCc);
        root->setAttribute ("footswitchPrevCc", footswitchPrevCc);
        for (int li = 0; li < 4; ++li)
        {
            const auto& L = keysLayers[static_cast<size_t> (li)];
            root->setAttribute ("exprMin" + juce::String (li), L.exprMinCc);
            root->setAttribute ("exprMax" + juce::String (li), L.exprMaxCc);
            root->setAttribute ("exprCrv" + juce::String (li), L.exprCurveMode);
        }

        auto writeSceneXml = [] (juce::XmlElement* parent, const char* tag, const LiveSceneSnapshot& sc)
        {
            auto* sEl = parent->createNewChildElement (tag);
            for (int li = 0; li < 4; ++li)
            {
                const auto& l = sc.layers[static_cast<size_t> (li)];
                auto* lEl = sEl->createNewChildElement ("Layer");
                lEl->setAttribute ("index", li); lEl->setAttribute ("enabled", l.enabled);
                lEl->setAttribute ("volumeDb", l.volumeDb); lEl->setAttribute ("lowNote", l.lowNote);
                lEl->setAttribute ("highNote", l.highNote); lEl->setAttribute ("fadeLow", l.fadeLow);
                lEl->setAttribute ("fadeHigh", l.fadeHigh); lEl->setAttribute ("minVel", l.minVel);
                lEl->setAttribute ("maxVel", l.maxVel); lEl->setAttribute ("octave", l.octaveShift);
                lEl->setAttribute ("expr", l.exprSwell);
                lEl->setAttribute ("exprMode", l.exprMode);
            }
            for (int mi = 0; mi < 8; ++mi)
                sEl->setAttribute ("m" + juce::String (mi), sc.macros[static_cast<size_t> (mi)]);
        };

        for (const auto& song : setlist)
        {
            auto* sg = root->createNewChildElement ("Song");
            sg->setAttribute ("title", song.title);
            sg->setAttribute ("bpm", song.bpm);
            sg->setAttribute ("key", song.key);
            sg->setAttribute ("mdNotes", song.mdNotes);
            sg->setAttribute ("transposeSt", song.transposeSt);
            sg->setAttribute ("dir", song.packageDir.getFullPathName());
            sg->setAttribute ("demo", song.isBuiltInDemo);
            sg->setAttribute ("activePatch", song.activePatchIdx);
            for (const auto& p : song.patches)
            {
                auto* pEl = sg->createNewChildElement ("Patch");
                pEl->setAttribute ("name", p.name);
                pEl->setAttribute ("mode", p.sceneMode);
                pEl->setAttribute ("droneKey", p.droneKey);
                writeSceneXml (pEl, "SceneA", p.sceneA);
                writeSceneXml (pEl, "SceneB", p.sceneB);
            }
        }
        // Full VST3/AU Instrument & External FX Plugin State Persistence (Keyscape, Valhalla, H-Delay, etc.!)
        if (auto plugXml = LiveStageRigSerializer::captureStagePluginsXml (keysLayerTracks, externalFxPlugins))
            root->addChildElement (plugXml.release());
        root->writeTo (getAutoSaveRigFile());
    }

    void loadAutoRigState()
    {
        const auto f = getAutoSaveRigFile();
        if (! f.existsAsFile()) return;
        auto xml = juce::XmlDocument::parse (f);
        if (xml == nullptr || ! xml->hasTagName ("ProsodyStageAutoSave")) return;

        keyboardHeightPx = juce::jlimit (115, 340, xml->getIntAttribute ("keyboardHeightPx", 196));
        const int ctrlId = juce::jlimit (1, 4, xml->getIntAttribute ("controllerId", 1));
        controllerBox.setSelectedId (ctrlId, juce::dontSendNotification);
        clickToIem34 = xml->getBoolAttribute ("clickToIem34", false);
        stemsOutPair = juce::jlimit (0, 2, xml->getIntAttribute ("stemsOutPair", 0));
        updateMultiOutButtonLabel();
        if (auto* plugEl = xml->getChildByName ("StagePlugins"))
            pendingRestoredPluginsXml = std::make_unique<juce::XmlElement> (*plugEl);
        {
            const int savedOpt = xml->getIntAttribute ("droneOptionIdx", -1);
            if (savedOpt >= 0 && savedOpt < droneEngine.getNumOptions())
                droneEngine.selectDroneOption (savedOpt);
            droneEngine.setLayerBOptionIndex (xml->getIntAttribute ("droneLayerBIdx", -1));
            droneEngine.setLayerBBlend (static_cast<float> (xml->getDoubleAttribute ("droneLayerBBlend", 0.38)));
            updateDroneQuickStyles();
            droneEngine.setFadeInSeconds   (static_cast<float> (xml->getDoubleAttribute ("droneFadeInSec", 3.0)));
            droneEngine.setFadeOutSeconds  (static_cast<float> (xml->getDoubleAttribute ("droneFadeOutSec", 5.0)));
            droneEngine.setCrossfadeSeconds(static_cast<float> (xml->getDoubleAttribute ("droneXfadeSec", 3.0)));
            droneEngine.setFadeCurve       (xml->getIntAttribute ("droneFadeCurve", 0));
            const float df = static_cast<float> (xml->getDoubleAttribute ("droneFilter", 0.78));
            const float dv = static_cast<float> (xml->getDoubleAttribute ("droneVol", 0.72));
            droneEngine.setWarmth (df);
            droneEngine.setLevel (dv);
            if (droneFilterKnob != nullptr) droneFilterKnob->setValue (df, false);
            if (droneVolKnob    != nullptr) droneVolKnob->setValue (dv, false);
            droneAutoFollowKey = xml->getBoolAttribute ("droneAutoKey", true);
            sustainPedalInverted = xml->getBoolAttribute ("sustainInverted", false);
            footswitchNextCc = juce::jlimit (-1, 127, xml->getIntAttribute ("footswitchNextCc", 67));
            footswitchPrevCc = juce::jlimit (-1, 127, xml->getIntAttribute ("footswitchPrevCc", 66));
            for (int li = 0; li < 4; ++li)
            {
                auto& L = keysLayers[static_cast<size_t> (li)];
                L.exprMinCc     = juce::jlimit (0, 127, xml->getIntAttribute ("exprMin" + juce::String (li), 0));
                L.exprMaxCc     = juce::jlimit (L.exprMinCc, 127, xml->getIntAttribute ("exprMax" + juce::String (li), 127));
                L.exprCurveMode = juce::jlimit (0, 2, xml->getIntAttribute ("exprCrv" + juce::String (li), 0));
            }
        }

        auto readSceneXml = [this] (juce::XmlElement* sEl, LiveSceneSnapshot& sc)
        {
            if (sEl == nullptr) return;
            sc.fx = fxParams;
            for (auto* lEl : sEl->getChildWithTagNameIterator ("Layer"))
            {
                const int li = lEl->getIntAttribute ("index", -1);
                if (li < 0 || li > 3) continue;
                const bool exB = lEl->getBoolAttribute ("expr", false);
                const int exM  = lEl->getIntAttribute ("exprMode", exB ? 1 : 0);
                sc.layers[static_cast<size_t> (li)] = {
                    lEl->getBoolAttribute ("enabled", false),
                    static_cast<float> (lEl->getDoubleAttribute ("volumeDb", 0.0)),
                    lEl->getIntAttribute ("lowNote", 21), lEl->getIntAttribute ("highNote", 108),
                    lEl->getIntAttribute ("fadeLow", 0),  lEl->getIntAttribute ("fadeHigh", 0),
                    lEl->getIntAttribute ("minVel", 1),   lEl->getIntAttribute ("maxVel", 127),
                    lEl->getIntAttribute ("octave", 0),   (exM > 0), exM
                };
            }
            for (int mi = 0; mi < 8; ++mi)
                sc.macros[static_cast<size_t> (mi)] = static_cast<float> (sEl->getDoubleAttribute ("m" + juce::String (mi), 0.5));
        };

        std::vector<SetlistSong> restored;
        for (auto* sg : xml->getChildWithTagNameIterator ("Song"))
        {
            SetlistSong s;
            s.title = sg->getStringAttribute ("title", "Song");
            s.bpm   = sg->getDoubleAttribute ("bpm", 120.0);
            s.key   = sg->getStringAttribute ("key", "G major");
            s.mdNotes = sg->getStringAttribute ("mdNotes", "");
            s.transposeSt = juce::jlimit (-6, 6, sg->getIntAttribute ("transposeSt", 0));
            const auto dp = sg->getStringAttribute ("dir");
            if (dp.isNotEmpty()) s.packageDir = juce::File (dp);
            s.isBuiltInDemo = sg->getBoolAttribute ("demo", ! s.packageDir.isDirectory());
            s.activePatchIdx = sg->getIntAttribute ("activePatch", 0);
            for (auto* pEl : sg->getChildWithTagNameIterator ("Patch"))
            {
                SongPatch p;
                p.name      = pEl->getStringAttribute ("name", "Patch");
                p.sceneMode = pEl->getIntAttribute ("mode", 0);
                p.droneKey  = pEl->getIntAttribute ("droneKey", 7);
                p.sceneA    = scenes[0]; p.sceneB = scenes[1];
                readSceneXml (pEl->getChildByName ("SceneA"), p.sceneA);
                readSceneXml (pEl->getChildByName ("SceneB"), p.sceneB);
                s.patches.push_back (std::move (p));
            }
            ensureSongHasDefaultPatches (s);
            restored.push_back (std::move (s));
        }
        if (! restored.empty())
        {
            setlist = std::move (restored);
            currentSongIdx = juce::jlimit (0, static_cast<int> (setlist.size()) - 1, xml->getIntAttribute ("currentSongIdx", 0));
        }
    }

    void paintPerformStageView (juce::Graphics& g)
    {
        if (performAreaBounds.isEmpty()) return;
        auto b = performAreaBounds.toFloat();
        g.setColour (juce::Colour (0xff0c100e));
        g.fillRoundedRectangle (b, 10.0f);
        TabLogicTheme::drawConsoleCardFrame (g, b, 10.0f);

        auto pa = performAreaBounds.reduced (16, 14);
        auto banner = pa.removeFromTop (108).toFloat();
        juce::ColourGradient bg (juce::Colour (0xff19150f), banner.getX(), banner.getY(),
                                 juce::Colour (0xff111614), banner.getX(), banner.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (banner, 10.0f);
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
        g.drawRoundedRectangle (banner, 10.0f, 1.5f);

        juce::String songTitle = "Prosody Stage";
        juce::String patchName = "Live Patch";
        juce::String nextPatchName;
        juce::String curMdNotes;
        if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
        {
            const auto& s = setlist[static_cast<size_t> (currentSongIdx)];
            songTitle = s.title;
            curMdNotes = s.mdNotes.trim();
            if (s.activePatchIdx >= 0 && s.activePatchIdx < static_cast<int> (s.patches.size()))
            {
                patchName = s.patches[static_cast<size_t> (s.activePatchIdx)].name;
                if (s.activePatchIdx + 1 < static_cast<int> (s.patches.size()))
                    nextPatchName = s.patches[static_cast<size_t> (s.activePatchIdx + 1)].name;
                else if (currentSongIdx + 1 < static_cast<int> (setlist.size()))
                    nextPatchName = "NEXT SONG: " + setlist[static_cast<size_t> (currentSongIdx + 1)].title;
            }
        }

        const auto liveChord = LiveMidiActivityTracker::instance().detectHeldChordName();
        auto left = banner.reduced (18.0f, 10.0f);
        auto right = left.removeFromRight (260.0f);
        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::uiFont (30.0f, true));
        g.drawText (songTitle, left.removeFromTop (40.0f).toNearestInt(), juce::Justification::centredLeft, true);
        g.setColour (juce::Colour (0xff5cd4f2));
        g.setFont (TabLogicTheme::uiFont (18.5f, true));
        g.drawText ("NOW:  " + patchName, left.removeFromTop (24.0f).toNearestInt(), juce::Justification::centredLeft, true);
        if (nextPatchName.isNotEmpty())
        {
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.78f));
            g.setFont (TabLogicTheme::uiFont (13.0f, false));
            g.drawText ("NEXT ->  " + nextPatchName, left.toNearestInt(), juce::Justification::centredLeft, true);
        }

        if (liveChord.isNotEmpty())
        {
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::lcdFont (30.0f));
            g.drawText (liveChord, right.removeFromTop (42.0f).toNearestInt(), juce::Justification::centredRight);
        }
        else
        {
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::lcdFont (28.0f));
            g.drawText (juce::String (getCurrentBpm(), 0) + " BPM", right.removeFromTop (42.0f).toNearestInt(), juce::Justification::centredRight);
        }
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (16.5f, true));
        const juce::String trStr = (globalTransposeSt == 0) ? ""
                                   : ("  [" + juce::String (globalTransposeSt > 0 ? "+" : "") + juce::String (globalTransposeSt) + "st]");
        g.drawText (juce::String (getCurrentBpm(), 0) + " BPM  |  " + currentSongKey + trStr,
                    right.toNearestInt(), juce::Justification::centredRight, true);

        // Per-Song MD Notes / Chord Cue Strip in Perform Mode!
        pa.removeFromTop (8);
        {
            auto noteBar = pa.removeFromTop (34).toFloat();
            g.setColour (juce::Colour (0xff17201c));
            g.fillRoundedRectangle (noteBar, 6.0f);
            g.setColour (curMdNotes.isNotEmpty() ? TabLogicTheme::kAmberTape.withAlpha (0.80f)
                                                 : TabLogicTheme::kWalnutEdge.withAlpha (0.65f));
            g.fillRoundedRectangle (noteBar.withWidth (4.0f), 2.0f);
            g.drawRoundedRectangle (noteBar, 6.0f, 0.9f);
            g.setColour (curMdNotes.isNotEmpty() ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.62f));
            g.setFont (TabLogicTheme::uiFont (curMdNotes.isNotEmpty() ? 13.0f : 11.5f, curMdNotes.isNotEmpty()));
            const juce::String cueLine = curMdNotes.isNotEmpty()
                ? ("MD CUES:  " + curMdNotes)
                : ("MD CUES:  Add live chord / patch reminders via Menu -> Edit Song MD Notes  (synced to Prosody Remote)");
            g.drawText (cueLine, noteBar.reduced (14.0f, 4.0f).toNearestInt(),
                        juce::Justification::centredLeft, true);
        }

        // Paint 4 oversized Layer Cards for Perform Mode (with Bitwig modulation ring highlight!)
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 4; ++i)
        {
            const auto& L = keysLayers[static_cast<size_t> (i)];
            const bool on = L.enableBtn.getToggleState();
            auto rb = L.rowBounds.toFloat();
            g.setColour (on ? TabLogicTheme::kHeaderBg : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (rb, 8.0f);
            g.setColour (on ? L.accent : L.accent.withAlpha (0.28f));
            g.fillRoundedRectangle (rb.withHeight (5.0f), 2.5f);
            g.drawRoundedRectangle (rb.reduced (0.5f), 8.0f, on ? 1.5f : 0.8f);
            if (L.lastModMs > 0.0 && (nowMs - L.lastModMs) < 900.0)
            {
                const float ma = static_cast<float> (1.0 - (nowMs - L.lastModMs) / 900.0);
                g.setColour (L.accent.brighter (0.4f).withAlpha (ma * 0.88f));
                g.drawRoundedRectangle (rb.expanded (1.0f), 9.0f, 2.4f);
            }
            g.setColour (on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.5f));
            g.setFont (TabLogicTheme::uiFont (13.5f, true));
            g.drawText (L.title, L.rowBounds.reduced (10, 8).withHeight (22), juce::Justification::centredLeft, true);

            // 6-Foot Readable Live Stage Card Readout (Big dB, Instrument Name, Key Zone & Octave/Expr)
            auto infoBox = rb.reduced (12.0f, 12.0f).withTrimmedTop (126.0f);
            if (infoBox.getHeight() >= 70.0f)
            {
                const float rawDb = static_cast<float> (L.volSlider.getValue());
                const float db = (std::abs (rawDb) < 0.05f) ? 0.0f : rawDb;
                const juce::String dbTxt = (db <= -59.5f) ? "-inf dB"
                                           : ((db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB");

                auto dbRect = infoBox.removeFromTop (44.0f);
                g.setColour (juce::Colour (0xff101614));
                g.fillRoundedRectangle (dbRect, 6.0f);
                g.setColour (on ? L.accent.withAlpha (0.55f) : TabLogicTheme::kWalnutEdge.withAlpha (0.4f));
                g.drawRoundedRectangle (dbRect, 6.0f, 1.0f);
                g.setColour (on ? (std::abs (db) < 0.1f ? juce::Colour (0xff46c77c) : TabLogicTheme::kLcdText)
                                : TabLogicTheme::kMutedCream.withAlpha (0.45f));
                g.setFont (TabLogicTheme::lcdFont (24.0f));
                g.drawText (dbTxt, dbRect.toNearestInt(), juce::Justification::centred);

                infoBox.removeFromTop (10.0f);
                const juce::String instTxt = L.loadedInstrumentName.isNotEmpty() ? L.loadedInstrumentName : "Ready (Click Build to load plugin)";
                g.setColour (on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.5f));
                g.setFont (TabLogicTheme::uiFont (12.5f, true));
                g.drawText (instTxt, infoBox.removeFromTop (20.0f).toNearestInt(), juce::Justification::centred, true);

                infoBox.removeFromTop (6.0f);
                const juce::String zoneTxt = "ZONE: " + juce::MidiMessage::getMidiNoteName (L.lowNote, true, true, 3)
                                             + " - " + juce::MidiMessage::getMidiNoteName (L.highNote, true, true, 3)
                                             + "   |   " + (L.octaveShift > 0 ? "+" : "") + juce::String (L.octaveShift) + " Oct";
                g.setColour (L.accent.brighter (0.18f).withAlpha (on ? 0.92f : 0.45f));
                g.setFont (TabLogicTheme::lcdFont (10.5f));
                g.drawText (zoneTxt, infoBox.removeFromTop (18.0f).toNearestInt(), juce::Justification::centred, true);

                if (infoBox.getHeight() >= 24.0f)
                {
                    infoBox.removeFromTop (6.0f);
                    const juce::String statusPill = on ? (L.exprMode > 0 ? "ACTIVE  |  EXPR SWELL" : "ACTIVE LAYER") : "MUTED (SPILLOVER READY)";
                    auto pillR = infoBox.removeFromTop (22.0f).reduced (8.0f, 0.0f);
                    g.setColour (on ? L.accent.withAlpha (0.20f) : TabLogicTheme::kPanelDark);
                    g.fillRoundedRectangle (pillR, 5.0f);
                    g.setColour (on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.55f));
                    g.setFont (TabLogicTheme::uiFont (9.8f, true));
                    g.drawText (statusPill, pillR.toNearestInt(), juce::Justification::centred, true);
                }
            }
        }
    }

    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& msg) override
    {
        if (msg.isController())
        {
            const int ccNum = msg.getControllerNumber();
            const int ccVal = msg.getControllerValue();
            StageMidiMapper::instance().pushHardwareCc (msg.getChannel(), ccNum, ccVal);

            // Hands-Free Footswitch Next / Prev Patch (default CC 67 Soft Pedal = Next, CC 66 Sostenuto = Prev!)
            if (learningFootswitchNext && ccVal >= 64)
            {
                learningFootswitchNext = false;
                footswitchNextCc = ccNum;
                juce::Component::SafePointer<LivePerformanceComponent> safe (this);
                juce::MessageManager::callAsync ([safe, ccNum]
                {
                    if (safe)
                    {
                        safe->showLiveStatus ("Footswitch NEXT Patch learned -> CC " + juce::String (ccNum));
                        if (safe->stageAiPanel)
                            safe->stageAiPanel->setReplyText ("Learned Hands-Free Next Patch Footswitch -> CC " + juce::String (ccNum) + "!");
                    }
                });
                return;
            }
            if (learningFootswitchPrev && ccVal >= 64)
            {
                learningFootswitchPrev = false;
                footswitchPrevCc = ccNum;
                juce::Component::SafePointer<LivePerformanceComponent> safe (this);
                juce::MessageManager::callAsync ([safe, ccNum]
                {
                    if (safe)
                    {
                        safe->showLiveStatus ("Footswitch PREV Patch learned -> CC " + juce::String (ccNum));
                        if (safe->stageAiPanel)
                            safe->stageAiPanel->setReplyText ("Learned Hands-Free Prev Patch Footswitch -> CC " + juce::String (ccNum) + "!");
                    }
                });
                return;
            }
            if (footswitchNextCc >= 0 && ccNum == footswitchNextCc && ccVal >= 64)
            {
                const double nowMs = juce::Time::getMillisecondCounterHiRes();
                if (nowMs - lastFootswitchMs > 280.0)
                {
                    lastFootswitchMs = nowMs;
                    juce::Component::SafePointer<LivePerformanceComponent> safe (this);
                    juce::MessageManager::callAsync ([safe] { if (safe) safe->stepSetlistUpDown (+1); });
                }
            }
            else if (footswitchPrevCc >= 0 && ccNum == footswitchPrevCc && ccVal >= 64)
            {
                const double nowMs = juce::Time::getMillisecondCounterHiRes();
                if (nowMs - lastFootswitchMs > 280.0)
                {
                    lastFootswitchMs = nowMs;
                    juce::Component::SafePointer<LivePerformanceComponent> safe (this);
                    juce::MessageManager::callAsync ([safe] { if (safe) safe->stepSetlistUpDown (-1); });
                }
            }
        }
        else if (msg.isProgramChange())
        {
            // Hands-Free MIDI Program Change -> switch directly to Patch N inside current song!
            const int pc = msg.getProgramChangeNumber();
            juce::Component::SafePointer<LivePerformanceComponent> safe (this);
            juce::MessageManager::callAsync ([safe, pc]
            {
                if (safe) safe->selectSongPatch (pc);
            });
        }
    }

    void openAbletonMidiMapWindow()
    {
        if (midiMapWindow != nullptr)
        {
            midiMapWindow->setVisible (true);
            midiMapWindow->toFront (true);
            return;
        }
        struct MidiMapWin : public juce::DocumentWindow
        {
            MidiMapWin() : juce::DocumentWindow ("Prosody Stage - Ableton-Style MIDI Controller Mapping",
                                                 juce::Colour (0xff151c19), juce::DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setResizable (true, true);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        auto* panel = new StageMidiMapPanel ([this] { repaint(); });
        midiMapWindow = std::make_unique<MidiMapWin>();
        midiMapWindow->setContentOwned (panel, true);
        midiMapWindow->centreWithSize (620, 520);
        midiMapWindow->setVisible (true);
    }

    void openHardwareControllerWindow()
    {
        // Clicking Rig View while open cleanly closes/hides it!
        if (hwControllerWindow != nullptr && hwControllerWindow->isVisible())
        {
            hwControllerWindow->setVisible (false);
            hwViewBtn.setToggleState (false, juce::dontSendNotification);
            return;
        }

        const int sel = controllerBox.getSelectedId();
        const auto tab = (sel == 4) ? LiveHardwareControllerMapView::ControllerTab::RolandJunoDS88
                       : (sel == 1) ? LiveHardwareControllerMapView::ControllerTab::NektarKeys
                                    : LiveHardwareControllerMapView::ControllerTab::LaunchControlXL3;

        if (hwControllerWindow != nullptr && hwControllerView != nullptr)
        {
            hwControllerView->setActiveTab (tab);
            hwControllerWindow->setVisible (true);
            hwControllerWindow->toFront (true);
            hwViewBtn.setToggleState (true, juce::dontSendNotification);
            return;
        }

        struct HwMapWin : public juce::DocumentWindow
        {
            std::function<void ()> onClosed;
            HwMapWin() : juce::DocumentWindow ("Prosody Stage - Hardware Controller Visual Map",
                                               TabLogicTheme::kForestBg, juce::DocumentWindow::allButtons)
            {
                setUsingNativeTitleBar (true);
                setResizable (true, true);
            }
            void closeButtonPressed() override
            {
                setVisible (false);
                if (onClosed) onClosed();
            }
        };

        auto* view = new LiveHardwareControllerMapView (tab);
        view->onVirtualControlMoved = [this] (const juce::String& targetId, float norm)
        {
            StageMidiMapping tmp;
            tmp.targetId = targetId;
            applyMappedMidiTarget (tmp, norm);
        };
        view->onMappingsChanged = [this] { repaint(); };
        hwControllerView = view;

        auto win = std::make_unique<HwMapWin>();
        win->onClosed = [this] { hwViewBtn.setToggleState (false, juce::dontSendNotification); };
        hwControllerWindow = std::move (win);
        hwControllerWindow->setContentOwned (view, true);
        hwControllerWindow->centreWithSize (1060, 630);
        hwControllerWindow->setVisible (true);
        hwViewBtn.setToggleState (true, juce::dontSendNotification);
    }

    void applyMappedMidiTarget (const StageMidiMapping& m, float norm)
    {
        auto parts = juce::StringArray::fromTokens (m.targetId, ":", "");
        if (parts.isEmpty()) return;
        const auto cmd = parts[0];
        const int idx = parts.size() > 1 ? parts[1].getIntValue() : 0;

        if (cmd == "macro" && idx >= 0 && idx < 8)
        {
            macroKnobs[static_cast<size_t> (idx)]->setValue (norm, true);
            macroKnobs[static_cast<size_t> (idx)]->pulseActivity();
        }
        else if (cmd == "lvol" && idx >= 0 && idx < 4)
        {
            keysLayers[static_cast<size_t> (idx)].volSlider.setValue (-60.0 + static_cast<double> (norm) * 66.0, juce::sendNotificationSync);
            keysLayers[static_cast<size_t> (idx)].lastModMs = juce::Time::getMillisecondCounterHiRes();
            repaint();
        }
        else if (cmd == "layer" && idx >= 0 && idx < 4 && norm >= 0.5f)
            keysLayers[static_cast<size_t> (idx)].enableBtn.triggerClick();
        else if (cmd == "fxon" && idx >= 0 && idx < 6 && norm >= 0.5f)
            fxOnBtns[static_cast<size_t> (idx)].triggerClick();
        else if (cmd == "fxval" && idx >= 0 && idx < 14)
        {
            NordRotaryKnob* fxKnobs[14] = {
                fxModRateK.get(), fxModDepthK.get(),
                fxDriveAmtK.get(), fxToneTiltK.get(),
                fxEqLowK.get(), fxEqMidK.get(), fxEqHighK.get(),
                fxDelayFdbkK.get(), fxDelayMixK.get(),
                fxRevDecayK.get(), fxRevMixK.get(),
                fxCompAmtK.get(),
                fxDelayLoPassK.get(), fxRevHighCutK.get()
            };
            if (fxKnobs[idx] != nullptr)
            {
                fxKnobs[idx]->setValue (norm, true);
                fxKnobs[idx]->pulseActivity();
            }
        }
        else if (cmd == "scene" && norm >= 0.5f)
            recallSceneMode (idx);
        else if (cmd == "click" && norm >= 0.5f)
            clickBtn.triggerClick();
        else if (cmd == "play" && norm >= 0.5f)
            togglePlay();
        else if (cmd == "droneToggle" && norm >= 0.5f)
            droneToggleBtn.triggerClick();
        else if (cmd == "droneFilter" && droneFilterKnob != nullptr)
        {
            droneFilterKnob->setValue (norm, true);
            droneFilterKnob->pulseActivity();
        }
        else if (cmd == "droneVol" && droneVolKnob != nullptr)
        {
            droneVolKnob->setValue (norm, true);
            droneVolKnob->pulseActivity();
        }
    }

    void resolveThreeQuickDroneSlots()
    {
        const int n = droneEngine.getNumOptions();
        std::array<bool, 64> used {};
        auto findDistinct = [this, n, &used] (const juce::StringArray& exactNames, const juce::StringArray& kws, int fallback) -> int
        {
            for (const auto& ex : exactNames)
                for (int i = 0; i < n; ++i)
                    if (i < 64 && ! used[static_cast<size_t> (i)] && droneEngine.getOptionName (i).equalsIgnoreCase (ex))
                        { used[static_cast<size_t> (i)] = true; return i; }
            for (const auto& kw : kws)
                for (int i = 0; i < n; ++i)
                    if (i < 64 && ! used[static_cast<size_t> (i)] && droneEngine.getOptionName (i).containsIgnoreCase (kw))
                        { used[static_cast<size_t> (i)] = true; return i; }
            for (int i = 0; i < n; ++i)
                if (i < 64 && ! used[static_cast<size_t> (i)])
                    { used[static_cast<size_t> (i)] = true; return i; }
            return juce::jlimit (0, juce::jmax (0, n - 1), fallback);
        };

        // Guaranteed 3 COMPLETELY SEPARATE drone slots: Warm (Pads 1), Ambient (Pads 7), Shimmer (Pads 10)!
        droneQuickOptionIdx[0] = findDistinct ({ "MT Pads 1", "Synth: Warm Analog Pad" }, { "Pads 2", "Warm" }, 0);
        droneQuickOptionIdx[1] = findDistinct ({ "MT Pads 7 (Ambient)", "MT Pads 7" }, { "Ambient", "WorshipKeys" }, juce::jmin (1, n - 1));
        droneQuickOptionIdx[2] = findDistinct ({ "MT Pads 10 (Shimmer)", "MT Pads 10" }, { "Shimmer", "Pads 3", "Cathedral" }, juce::jmin (2, n - 1));
    }

    void updateDroneQuickStyles()
    {
        const int cur = droneEngine.getSelectedOptionIndex();
        bool matchesQuick = false;
        for (int qi = 0; qi < 3; ++qi)
        {
            const bool sel = (! matchesQuick) && (cur == droneQuickOptionIdx[static_cast<size_t> (qi)]);
            if (sel) matchesQuick = true;
            auto& qb = droneQuickBtns[static_cast<size_t> (qi)];
            qb.setColour (juce::TextButton::buttonColourId, sel ? juce::Colour (0xff275d73) : TabLogicTheme::kPanelDark);
            qb.setColour (juce::TextButton::textColourOffId, sel ? TabLogicTheme::kLcdText : TabLogicTheme::kMutedCream);
            qb.repaint();
        }
        droneMoreBtn.setColour (juce::TextButton::buttonColourId,
                                matchesQuick ? TabLogicTheme::kPanelDark : juce::Colour (0xff56412e));
    }

    void openDroneDeeperDiveMenu()
    {
        juce::PopupMenu m;
        const int cur = droneEngine.getSelectedOptionIndex();
        m.addSectionHeader ("All Drone Sounds (PADS-Free-Samples & Synths)");
        for (int i = 0; i < droneEngine.getNumOptions(); ++i)
            m.addItem (i + 1, droneEngine.getOptionName (i), true, i == cur);

        m.addSeparator();
        m.addSectionHeader ("FADE-IN / FADE-OUT & CROSSFADE");

        static constexpr float kFadeInOpts[6]  = { 0.5f, 1.5f, 3.0f, 5.0f, 8.0f, 12.0f };
        static const char*     kFadeInLbls[6]  = { "0.5s  (Instant Soft)", "1.5s  (Quick)", "3.0s  (Smooth)", "5.0s  (Slow Bloom)", "8.0s  (Worship Swell)", "12.0s  (Ultra-Slow)" };
        static constexpr float kFadeOutOpts[7] = { 0.5f, 1.5f, 3.0f, 5.0f, 8.0f, 12.0f, 16.0f };
        static const char*     kFadeOutLbls[7] = { "0.5s  (Quick Stop)", "1.5s  (Short Tail)", "3.0s  (Smooth)", "5.0s  (Long Tail)", "8.0s  (Cathedral Fade)", "12.0s  (Ultra-Slow)", "16.0s  (Infinite Fade)" };
        static constexpr float kXfadeOpts[4]   = { 1.5f, 3.0f, 5.0f, 8.0f };
        static const char*     kXfadeLbls[4]   = { "1.5s  (Quick Switch)", "3.0s  (Smooth Blend)", "5.0s  (Seamless)", "8.0s  (Long Morph)" };
        static const char*     kCurveLbls[3]   = { "Smooth S-Curve (Cosine)", "Linear (Steady Ramp)", "Slow Bloom (Soft Entry/Tail)" };

        juce::PopupMenu inSub, outSub, xfSub, crvSub;
        const float curIn = droneEngine.getFadeInSeconds();
        const float curOut = droneEngine.getFadeOutSeconds();
        const float curXf = droneEngine.getCrossfadeSeconds();
        const int   curCrv = droneEngine.getFadeCurve();

        for (int i = 0; i < 6; ++i)
            inSub.addItem (500 + i, kFadeInLbls[i], true, std::abs (curIn - kFadeInOpts[i]) < 0.15f);
        for (int i = 0; i < 7; ++i)
            outSub.addItem (520 + i, kFadeOutLbls[i], true, std::abs (curOut - kFadeOutOpts[i]) < 0.15f);
        for (int i = 0; i < 4; ++i)
            xfSub.addItem (540 + i, kXfadeLbls[i], true, std::abs (curXf - kXfadeOpts[i]) < 0.15f);
        for (int i = 0; i < 3; ++i)
            crvSub.addItem (560 + i, kCurveLbls[i], true, curCrv == i);

        m.addSubMenu ("Fade-In Time  (" + juce::String (curIn, 1) + "s)", inSub);
        m.addSubMenu ("Fade-Out Time  (" + juce::String (curOut, 1) + "s)", outSub);
        m.addSubMenu ("Key / Pack Crossfade  (" + juce::String (curXf, 1) + "s)", xfSub);
        m.addSubMenu ("Fade Curve  (" + juce::String (curCrv == 0 ? "S-Curve" : (curCrv == 1 ? "Linear" : "Slow Bloom")) + ")", crvSub);

        // Optional Dual-Layer Drone Blender (Layer B + Blend Amount — Warm/Ambient/Shimmer stay separate!)
        m.addSeparator();
        m.addSectionHeader ("DUAL-LAYER DRONE BLENDER (OPTIONAL LAYER B)");
        const int curB = droneEngine.getLayerBOptionIndex();
        const float curBlend = droneEngine.getLayerBBlend();
        juce::PopupMenu layerBSub, blendSub;
        layerBSub.addItem (700, "Off (Single Pad Only)", true, curB < 0);
        layerBSub.addSeparator();
        for (int i = 0; i < droneEngine.getNumOptions(); ++i)
            layerBSub.addItem (701 + i, droneEngine.getOptionName (i), true, i == curB);
        static constexpr float kBlends[5] = { 0.20f, 0.35f, 0.50f, 0.65f, 0.80f };
        for (int bi = 0; bi < 5; ++bi)
            blendSub.addItem (850 + bi, juce::String (juce::roundToInt (kBlends[bi] * 100.0f)) + "% Layer B",
                              true, std::abs (curBlend - kBlends[bi]) < 0.06f);
        const juce::String bLabel = (curB >= 0) ? droneEngine.getOptionName (curB) : "Off";
        m.addSubMenu ("Layer B Pad  (" + bLabel + ")", layerBSub);
        m.addSubMenu ("Layer B Blend  (" + juce::String (juce::roundToInt (curBlend * 100.0f)) + "%)", blendSub);

        m.addSeparator();
        m.addItem (600, "Auto-Follow Song Key on Song Change", true, droneAutoFollowKey);
        m.addItem (9999, "Load Custom Drone Folder...");

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&droneMoreBtn),
                         [this] (int res)
                         {
                             if (res >= 1 && res <= droneEngine.getNumOptions())
                             {
                                 droneEngine.selectDroneOption (res - 1);
                                 updateDroneQuickStyles();
                             }
                             else if (res >= 500 && res < 506)
                             {
                                 static constexpr float kIn[6] = { 0.5f, 1.5f, 3.0f, 5.0f, 8.0f, 12.0f };
                                 droneEngine.setFadeInSeconds (kIn[res - 500]);
                             }
                             else if (res >= 520 && res < 527)
                             {
                                 static constexpr float kOut[7] = { 0.5f, 1.5f, 3.0f, 5.0f, 8.0f, 12.0f, 16.0f };
                                 droneEngine.setFadeOutSeconds (kOut[res - 520]);
                             }
                             else if (res >= 540 && res < 544)
                             {
                                 static constexpr float kXf[4] = { 1.5f, 3.0f, 5.0f, 8.0f };
                                 droneEngine.setCrossfadeSeconds (kXf[res - 540]);
                             }
                             else if (res >= 560 && res < 563)
                             {
                                 droneEngine.setFadeCurve (res - 560);
                             }
                             else if (res == 700)
                             {
                                 droneEngine.setLayerBOptionIndex (-1);
                             }
                             else if (res >= 701 && res < 701 + droneEngine.getNumOptions())
                             {
                                 droneEngine.setLayerBOptionIndex (res - 701);
                             }
                             else if (res >= 850 && res < 855)
                             {
                                 static constexpr float kBl[5] = { 0.20f, 0.35f, 0.50f, 0.65f, 0.80f };
                                 droneEngine.setLayerBBlend (kBl[res - 850]);
                             }
                             else if (res == 600)
                             {
                                 droneAutoFollowKey = ! droneAutoFollowKey;
                             }
                             else if (res == 9999)
                             {
                                 browseDroneFolder();
                             }
                         });
    }

    void browseDroneFolder()
    {
        droneFolderChooser = std::make_unique<juce::FileChooser> (
            "Choose Drone Pads Folder (WAV / MP3 / AIFF)",
            juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Samples"));
        droneFolderChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                         [this] (const juce::FileChooser& fc)
                                         {
                                             auto dir = fc.getResult();
                                             if (dir.isDirectory())
                                             {
                                                 droneEngine.scanAvailableDrones (dir);
                                                 resolveThreeQuickDroneSlots();
                                                 if (droneEngine.getNumOptions() > 0)
                                                     droneEngine.selectDroneOption (0);
                                                 updateDroneQuickStyles();
                                             }
                                         });
    }

    /** Smartly maps Quick Macros & Nord FX knobs to real loaded VST3/AU plugin parameters (Valhalla, H-Delay, JUN-6, LA-2A, Pro-Q)! */
    void smartDriveExternalFxParam (int modIdx, const juce::StringArray& keywords, float norm0to1)
    {
        if (modIdx < 0 || modIdx >= 6) return;
        auto* ext = externalFxPlugins[static_cast<size_t> (modIdx)];
        if (ext == nullptr) return;
        const auto params = ext->getAutomatableParameters();
        for (const auto& kw : keywords)
        {
            for (auto* p : params)
            {
                if (p->getParameterName().toLowerCase().contains (kw))
                {
                    const auto r = p->getValueRange();
                    p->setParameter (r.getStart() + juce::jlimit (0.0f, 1.0f, norm0to1) * r.getLength(), juce::sendNotification);
                    return;
                }
            }
        }
    }

    void applySelectedControllerProfile (bool showPopupIfTablet)
    {
        const int id = controllerBox.getSelectedId();
        const auto prof = static_cast<LiveControllerProfile> (juce::jlimit (0, 3, id - 1));
        LiveHardwareCcBus::instance().setProfile (prof);

        if (prof == LiveControllerProfile::TabletRemote)
        {
            bleRemote.startAdvertising();
            tabletRemote.startServer (8765);
            if (showPopupIfTablet)
                showControllerMappingInfo();
        }
        else if (showPopupIfTablet)
        {
            const int presetIdx = (prof == LiveControllerProfile::NovationMk3) ? 1
                                : (prof == LiveControllerProfile::RolandWeighted ? 2 : 0);
            StageMidiMapper::instance().loadFactoryPreset (presetIdx);
        }
    }

    void showControllerMappingInfo()
    {
        const auto prof = LiveHardwareCcBus::instance().getProfile();
        juce::String title, msg;
        if (prof == LiveControllerProfile::TabletRemote)
        {
            bleRemote.startAdvertising();
            if (! tabletRemote.isRunning()) tabletRemote.startServer (8765);
            const auto url = LiveTabletRemoteServer::getLocalLanUrl (tabletRemote.getPort());
            title = "Prosody Remote (Bluetooth BLE + USB-C / Wi-Fi)";
            msg = "1. BLUETOOTH (NO WI-FI NEEDED - Recommended):\n"
                  "   Status: " + bleRemote.getStatusText() + "\n"
                  "   Open 'Prosody Remote' on your Samsung Fold or Tab Ultra and tap Connect -> 'Prosody Stage'.\n\n"
                  "2. USB-C / WI-FI FALLBACK:\n"
                  "   " + url + "\n\n"
                  "Live Controls Synced Two-Way:\n"
                  "- Effects (All 6 Nord/Plugin FX ON/OFF, Presets, Knobs)\n"
                  "- Volumes (4 Keys Layers + 8 Macros + Drone)\n"
                  "- Scenes (Scene A, BOTH A+B, Scene B), Setlist Songs & Section Pads";
        }
        else if (prof == LiveControllerProfile::NovationMk3)
        {
            title = "Novation Launch Control XL Mk3 / Launchkey Mk3 Mapping";
            msg = "Active Hardware Map (Novation Launch Control XL Mk3 & Launchkey Mk3):\n"
                  "- Encoders Row 1-3 (CC 13-20 / CC 21-28 / CC 29-36) -> 8 Live Macros (BRIGHT..DRONE)\n"
                  "- Faders 1-4 (CC 77-80 or CC 41-44) -> 4 Keys Stack Layer Volumes\n"
                  "- Faders 5-8 (CC 81-84 or CC 45-48) -> Mod / Delay / Reverb / Drone\n"
                  "- Expression / Mod Wheel (CC 11 / CC 1) -> Pad Swell";
        }
        else if (prof == LiveControllerProfile::NektarKeyboard)
        {
            title = "Nektar Keyboard Mapping";
            msg = "Active Hardware Map (Nektar Impact / Panorama):\n"
                  "- Faders (CC 73-76 or CC 12-15) -> 4 Keys Stack Layer Volumes\n"
                  "- Knobs (CC 77-80 or CC 21-28) -> Ableton Macros\n"
                  "- Volume / Expression Pedal (CC 7 / CC 11) -> Pad Swell\n"
                  "- Sustain Pedal (CC 64) -> Seamless Patch Spillover";
        }
        else
        {
            title = "Roland Weighted Keyboard Mapping";
            msg = "Active Hardware Map (Roland Weighted + Sustain):\n"
                  "- Full 88-key dynamic touch + seamless sustain spillover\n"
                  "- Expression / Mod Wheel (CC 11 / CC 1) -> Pad Swell";
        }
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, title, msg);
    }

    void handleTabletRemoteCommand (const juce::String& cmd, const juce::String& a1, const juce::String& a2)
    {
        if (cmd == "play")        togglePlay();
        else if (cmd == "stop")   stopAndRewind();
        else if (cmd == "prev")   loadSongByIndex (currentSongIdx - 1);
        else if (cmd == "next")   loadSongByIndex (currentSongIdx + 1);
        else if (cmd == "song")   loadSongByIndex (a1.getIntValue());
        else if (cmd == "patch")  selectSongPatch (a1.getIntValue());
        else if (cmd == "stepPatch") stepSetlistUpDown (a1.getIntValue() >= 0 ? 1 : -1);
        else if (cmd == "tap")    handleTapTempo();
        else if (cmd == "panic")  sendAllNotesOff();
        else if (cmd == "click")  clickBtn.triggerClick();
        else if (cmd == "loop")   loopSectionBtn.triggerClick();
        else if (cmd == "scene")  recallSceneMode (a1.getIntValue());
        else if (cmd == "sec")    triggerSectionPad (a1.getIntValue());
        else if (cmd == "layer")
        {
            const int li = a1.getIntValue();
            if (li >= 0 && li < 4)
            {
                auto& b = keysLayers[static_cast<size_t> (li)].enableBtn;
                b.setToggleState (! b.getToggleState(), juce::dontSendNotification);
                syncKeysLayerToTrack (li);
            }
        }
        else if (cmd == "lvol")
        {
            const int li = a1.getIntValue();
            const float norm = juce::jlimit (0.0f, 1.0f, a2.getFloatValue() / 100.0f);
            if (li >= 0 && li < 4)
                keysLayers[static_cast<size_t> (li)].volSlider.setValue (-60.0 + norm * 66.0, juce::sendNotificationSync);
        }
        else if (cmd == "mvol")
        {
            const float norm = juce::jlimit (0.0f, 1.0f, a1.getFloatValue() / 100.0f);
            remoteMasterVolDb = -60.0f + norm * 66.0f;
            if (edit != nullptr)
                if (auto mv = edit->getMasterVolumePlugin())
                    mv->setVolumeDb (remoteMasterMuted ? -96.0f : remoteMasterVolDb);
        }
        else if (cmd == "mmute")
        {
            remoteMasterMuted = ! remoteMasterMuted;
            if (edit != nullptr)
                if (auto mv = edit->getMasterVolumePlugin())
                    mv->setVolumeDb (remoteMasterMuted ? -96.0f : remoteMasterVolDb);
        }
        else if (cmd == "fxon")
        {
            const int mi = a1.getIntValue();
            if (mi >= 0 && mi < 6)
                fxOnBtns[static_cast<size_t> (mi)].triggerClick();
        }
        else if (cmd == "fxnext" || cmd == "fxprev")
        {
            const int mi = a1.getIntValue();
            if (mi >= 0 && mi < 6)
            {
                const auto& opts = fxDropdownOptions[static_cast<size_t> (mi)];
                if (! opts.empty())
                {
                    const int curId = fxSourceBoxes[static_cast<size_t> (mi)].getSelectedId();
                    int idx = 0;
                    for (int i = 0; i < static_cast<int> (opts.size()); ++i)
                        if (opts[static_cast<size_t> (i)].itemId == curId) { idx = i; break; }
                    idx = (idx + (cmd == "fxnext" ? 1 : -1) + static_cast<int> (opts.size())) % static_cast<int> (opts.size());
                    fxSourceBoxes[static_cast<size_t> (mi)].setSelectedId (opts[static_cast<size_t> (idx)].itemId, juce::sendNotificationSync);
                }
            }
        }
        else if (cmd == "fxval")
        {
            const int ki = a1.getIntValue();
            const float val = juce::jlimit (0.0f, 1.0f, a2.getFloatValue() / 100.0f);
            NordRotaryKnob* knobs[14] = {
                fxModRateK.get(), fxModDepthK.get(), fxDriveAmtK.get(), fxToneTiltK.get(),
                fxEqLowK.get(), fxEqMidK.get(), fxEqHighK.get(), fxDelayFdbkK.get(),
                fxDelayMixK.get(), fxRevDecayK.get(), fxRevMixK.get(), fxCompAmtK.get(),
                fxDelayLoPassK.get(), fxRevHighCutK.get()
            };
            if (ki >= 0 && ki < 14 && knobs[ki] != nullptr)
                knobs[ki]->setValue (val, true);
        }
        else if (cmd == "macro")
        {
            const int mi = a1.getIntValue();
            const float val = juce::jlimit (0.0f, 1.0f, a2.getFloatValue() / 100.0f);
            if (mi >= 0 && mi < 8)
                macroKnobs[static_cast<size_t> (mi)]->setValue (val, true);
        }
        else if (cmd == "droneToggle")
        {
            const bool next = ! droneEngine.isEnabled();
            droneEngine.setEnabled (next);
            droneToggleBtn.setToggleState (next, juce::dontSendNotification);
            updateDroneKeyStyles();
        }
        else if (cmd == "droneKey")
        {
            droneEngine.setKeyIndex (a1.getIntValue());
            droneEngine.setEnabled (true);
            droneToggleBtn.setToggleState (true, juce::dontSendNotification);
            updateDroneKeyStyles();
        }
        else if (cmd == "droneQuick")
        {
            const int qi = juce::jlimit (0, 2, a1.getIntValue());
            const int optIdx = droneQuickOptionIdx[static_cast<size_t> (qi)];
            if (optIdx >= 0 && optIdx < droneEngine.getNumOptions())
                droneEngine.selectDroneOption (optIdx);
            updateDroneQuickStyles();
        }
        else if (cmd == "droneFilter")
        {
            const float val = juce::jlimit (0.0f, 1.0f, a1.getFloatValue() / 100.0f);
            if (droneFilterKnob != nullptr) { droneFilterKnob->setValue (val, true); droneFilterKnob->pulseActivity(); }
        }
        else if (cmd == "droneVol")
        {
            const float val = juce::jlimit (0.0f, 1.0f, a1.getFloatValue() / 100.0f);
            if (droneVolKnob != nullptr) { droneVolKnob->setValue (val, true); droneVolKnob->pulseActivity(); }
        }
        else if (cmd == "droneFadeIn")
        {
            const float sec = juce::jlimit (0.5f, 16.0f, a1.getFloatValue() / 10.0f);
            droneEngine.setFadeInSeconds (sec);
        }
        else if (cmd == "droneFadeOut")
        {
            const float sec = juce::jlimit (0.5f, 16.0f, a1.getFloatValue() / 10.0f);
            droneEngine.setFadeOutSeconds (sec);
        }
        else if (cmd == "bpm")
        {
            const double newBpm = juce::jlimit (40.0, 220.0, a1.getDoubleValue());
            if (edit != nullptr && edit->tempoSequence.getNumTempos() > 0)
                edit->tempoSequence.getTempo (0)->setBpm (newBpm);
            if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
                setlist[static_cast<size_t> (currentSongIdx)].bpm = newBpm;
            repaint (stageLcdBounds);
        }
        else if (cmd == "transpose")
        {
            if (a1 == "reset" || a1 == "0") setGlobalTranspose (0);
            else if (a1 == "+1" || a1 == "up")   setGlobalTranspose (globalTransposeSt + 1);
            else if (a1 == "-1" || a1 == "down") setGlobalTranspose (globalTransposeSt - 1);
            else setGlobalTranspose (a1.getIntValue());
            updateStageMoreButtonState();
        }

        // Push immediate confirmation snapshot back over Bluetooth!
        pushRemoteStateSnapshot (cmd == "sync");
    }

    void pushRemoteStateSnapshot (bool forceBleNotify = false)
    {
        const bool needBle  = (bleRemote.getConnectedClientCount() > 0);
        const bool needHttp = tabletRemote.isRunning();
        if (! needBle && ! needHttp)
            return;

        LiveTabletRemoteServer::StateSnapshot snap;
        snap.songTitle = (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
                             ? setlist[static_cast<size_t> (currentSongIdx)].title : "Prosody Stage";
        snap.songKey   = currentSongKey;
        snap.bpm       = getCurrentBpm();
        snap.playing   = (edit != nullptr && edit->getTransport().isPlaying());
        snap.clickOn   = clickBtn.getToggleState();
        snap.loopOn    = loopSectionBtn.getToggleState();
        snap.sceneMode = activeSceneMode;
        snap.droneOn     = droneEngine.isEnabled();
        snap.droneKey    = droneEngine.getKeyIndex();
        snap.droneQuick  = 0;
        for (int qi = 0; qi < 3; ++qi)
            if (droneEngine.getSelectedOptionIndex() == droneQuickOptionIdx[static_cast<size_t> (qi)])
                snap.droneQuick = qi;
        snap.droneFilter = juce::roundToInt (droneEngine.getWarmth() * 100.0f);
        snap.droneVol    = juce::roundToInt (droneEngine.getLevel() * 100.0f);
        snap.droneFadeInTenths  = juce::roundToInt (droneEngine.getFadeInSeconds() * 10.0f);
        snap.droneFadeOutTenths = juce::roundToInt (droneEngine.getFadeOutSeconds() * 10.0f);
        snap.liveChord   = LiveMidiActivityTracker::instance().detectHeldChordName();
        snap.songIndex   = juce::jmax (0, currentSongIdx);
        snap.activeSection = activeSectionIdx;
        for (const auto& s : setlist) snap.songTitles.add (s.title);
        if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
        {
            const auto& curS = setlist[static_cast<size_t> (currentSongIdx)];
            snap.patchIndex = juce::jmax (0, curS.activePatchIdx);
            for (const auto& p : curS.patches) snap.patchNames.add (p.name);
        }
        for (const auto& mk : markers) snap.sectionNames.add (mk.name);
        for (int i = 0; i < 4; ++i)
        {
            const auto& L = keysLayers[static_cast<size_t> (i)];
            snap.layerOn[static_cast<size_t> (i)]    = L.enableBtn.getToggleState();
            snap.layerVols[static_cast<size_t> (i)]  = juce::jlimit (0, 100, juce::roundToInt (((L.volSlider.getValue() + 60.0) / 66.0) * 100.0));
            snap.layerNames[static_cast<size_t> (i)] = L.title;
        }
        for (int m = 0; m < 6; ++m)
        {
            snap.fxOn[static_cast<size_t> (m)]          = fxOnBtns[static_cast<size_t> (m)].getToggleState();
            snap.fxActiveNames[static_cast<size_t> (m)] = fxSourceBoxes[static_cast<size_t> (m)].getText().upToFirstOccurrenceOf ("  [", false, false);
        }
        NordRotaryKnob* knobs[14] = {
            fxModRateK.get(), fxModDepthK.get(), fxDriveAmtK.get(), fxToneTiltK.get(),
            fxEqLowK.get(), fxEqMidK.get(), fxEqHighK.get(), fxDelayFdbkK.get(),
            fxDelayMixK.get(), fxRevDecayK.get(), fxRevMixK.get(), fxCompAmtK.get(),
            fxDelayLoPassK.get(), fxRevHighCutK.get()
        };
        for (int k = 0; k < 14; ++k)
            snap.fxVals[static_cast<size_t> (k)] = knobs[k] != nullptr ? juce::roundToInt (knobs[k]->getValue() * 100.0f) : 50;
        for (int i = 0; i < 8; ++i)
            snap.macros[static_cast<size_t> (i)] = juce::roundToInt (macroKnobs[static_cast<size_t> (i)]->getValue() * 100.0f);
        float mDb = remoteMasterVolDb;
        if (edit != nullptr && ! remoteMasterMuted)
            if (auto mv = edit->getMasterVolumePlugin())
                mDb = juce::jlimit (-60.0f, 6.0f, mv->getVolumeDb());
        snap.masterVol  = juce::jlimit (0, 100, juce::roundToInt (((mDb + 60.0f) / 66.0f) * 100.0f));
        snap.masterMute = remoteMasterMuted;
        snap.transposeSt = globalTransposeSt;
        if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
            snap.mdNotes = setlist[static_cast<size_t> (currentSongIdx)].mdNotes;

        if (needHttp)
            tabletRemote.updateSnapshot (snap);
        if (needBle)
            bleRemote.updateStateJson (LiveTabletRemoteServer::toCompactJson (snap), forceBleNotify);
    }

    void injectLiveKeyboardNote (int midiNote, bool isDown)
    {
        if (edit == nullptr) return;
        const auto msg = isDown ? juce::MidiMessage::noteOn (1, midiNote, static_cast<juce::uint8> (102))
                                : juce::MidiMessage::noteOff (1, midiNote);
        for (int i = 0; i < 4; ++i)
            if (auto* tr = keysLayerTracks[static_cast<size_t> (i)])
                tr->injectLiveMidiMessage (msg, te::MPESourceID{});
    }

    // =========================================================================
    // NORD SCENES: SCENE A | BOTH A+B | SCENE B + 8 MACROS
    // =========================================================================
    void initDefaultScenes()
    {
        scenes[0].layers[0] = { true,   0.0f, 21, 108, 0, 0, 1, 127, 0, false };
        scenes[0].layers[1] = { false, -6.0f, 36, 108, 4, 0, 1, 127, 0, true  };
        scenes[0].layers[2] = { false, -5.0f, 55, 108, 3, 0, 1, 127, 0, true  };
        scenes[0].layers[3] = { false, -3.0f, 21,  59, 0, 4, 1, 127, 0, false };
        scenes[0].fx = fxParams;
        scenes[0].macros = { 0.48f, 0.65f, 0.40f, 0.18f, 0.28f, 0.18f, 0.26f, 0.55f };

        scenes[1] = scenes[0];
        scenes[1].layers[0].enabled = false;
        scenes[1].layers[1].enabled = true; scenes[1].layers[1].volumeDb = -2.0f;
        scenes[1].layers[2].enabled = true; scenes[1].layers[2].volumeDb = -4.0f;
        scenes[1].layers[3].enabled = true;
        scenes[1].fx.modOn = true;
        scenes[1].fx.delayOn = true;  scenes[1].fx.delayDiv = 1; scenes[1].fx.delayMix = 0.28f;
        scenes[1].fx.reverbOn = true; scenes[1].fx.reverbType = 4; scenes[1].fx.reverbDecay = 0.78f; scenes[1].fx.reverbMix = 0.44f;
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
                L.lowNote, L.highNote, L.fadeLow, L.fadeHigh, L.minVel, L.maxVel, L.octaveShift,
                (L.exprMode > 0), L.exprMode
            };
        }
        s.fx = fxParams;
        for (int i = 0; i < 8; ++i) s.macros[static_cast<size_t> (i)] = macroKnobs[static_cast<size_t> (i)]->getValue();
        return s;
    }

    void storeCurrentScene()
    {
        const int target = (activeSceneMode == 1) ? 1 : 0;
        scenes[static_cast<size_t> (target)] = captureCurrentScene();
        repaint();
    }

    void toggleScenePanel (int panel)
    {
        // Nord Stage style independent Panel A & Panel B latching!
        // Clicking A when B is ON activates BOTH A + B; clicking B when A is ON activates BOTH A + B!
        if (panel == 0)
        {
            if (sceneAOn && sceneBOn) { sceneAOn = false; }
            else                      { sceneAOn = true; }
        }
        else
        {
            if (sceneAOn && sceneBOn) { sceneBOn = false; }
            else                      { sceneBOn = true; }
        }
        if (! sceneAOn && ! sceneBOn)
            sceneAOn = true;

        const int nextMode = (sceneAOn && sceneBOn) ? 2 : (sceneBOn ? 1 : 0);
        recallSceneMode (nextMode);
    }

    /** mode: 0 = Scene A, 1 = Scene B, 2 = BOTH Scene A + Scene B ON TOGETHER! */
    void recallSceneMode (int mode)
    {
        activeSceneMode = juce::jlimit (0, 2, mode);
        sceneAOn = (activeSceneMode == 0 || activeSceneMode == 2);
        sceneBOn = (activeSceneMode == 1 || activeSceneMode == 2);

        LiveSceneSnapshot eff;
        if (activeSceneMode == 2)
        {
            // Merge BOTH Scene A + Scene B seamlessly!
            const auto& A = scenes[0];
            const auto& B = scenes[1];
            for (int i = 0; i < 4; ++i)
            {
                const auto& la = A.layers[static_cast<size_t> (i)];
                const auto& lb = B.layers[static_cast<size_t> (i)];
                auto& dst = eff.layers[static_cast<size_t> (i)];
                if (la.enabled && lb.enabled)
                {
                    dst = la;
                    dst.volumeDb = juce::jmax (la.volumeDb, lb.volumeDb);
                    dst.lowNote  = juce::jmin (la.lowNote, lb.lowNote);
                    dst.highNote = juce::jmax (la.highNote, lb.highNote);
                }
                else if (lb.enabled) dst = lb;
                else                 dst = la;
            }
            eff.fx = B.fx;
            eff.fx.modOn    = A.fx.modOn    || B.fx.modOn;
            eff.fx.driveOn  = A.fx.driveOn  || B.fx.driveOn;
            eff.fx.eqOn     = A.fx.eqOn     || B.fx.eqOn;
            eff.fx.delayOn  = A.fx.delayOn  || B.fx.delayOn;
            eff.fx.reverbOn = A.fx.reverbOn || B.fx.reverbOn;
            eff.fx.compOn   = A.fx.compOn   || B.fx.compOn;
            for (int i = 0; i < 8; ++i)
                eff.macros[static_cast<size_t> (i)] = juce::jmax (A.macros[static_cast<size_t> (i)], B.macros[static_cast<size_t> (i)]);
        }
        else
        {
            eff = scenes[static_cast<size_t> (activeSceneMode)];
        }

        // Preserve external plugin overrides when switching scenes
        const bool keepExt[6] = { fxParams.modExternal, fxParams.driveExternal, fxParams.eqExternal,
                                  fxParams.delayExternal, fxParams.reverbExternal, fxParams.compExternal };

        for (int i = 0; i < 4; ++i)
        {
            const auto& src = eff.layers[static_cast<size_t> (i)];
            auto& L = keysLayers[static_cast<size_t> (i)];
            const bool wasOn = L.enableBtn.getToggleState();
            const float prevVolDb = static_cast<float> (L.volSlider.getValue());
            L.enableBtn.setToggleState (src.enabled, juce::dontSendNotification);
            L.volSlider.setValue (src.volumeDb, juce::dontSendNotification);
            L.lowNote = src.lowNote; L.highNote = src.highNote;
            L.fadeLow = src.fadeLow; L.fadeHigh = src.fadeHigh;
            L.minVel  = src.minVel;  L.maxVel   = src.maxVel;
            L.octaveShift = src.octaveShift;
            L.octBtn.setButtonText (juce::String (src.octaveShift > 0 ? "+" : "") + juce::String (src.octaveShift) + " Oct");
            L.exprMode = src.exprMode > 0 ? src.exprMode : (src.exprSwell ? 1 : 0);
            L.exprSwell = (L.exprMode > 0);
            updateLayerExprButton (i);

            // Smooth Patch Remain (Spillover): if an active layer turns OFF during a patch change,
            // mute new note-ons immediately while letting held notes & reverb tails fade naturally over 2.5s!
            if (patchRemainEnabled && wasOn && ! src.enabled && prevVolDb > -48.0f)
            {
                patchSpilloverRemainSec[static_cast<size_t> (i)] = 2.5f;
                patchSpilloverStartDb[static_cast<size_t> (i)]   = prevVolDb;
                patchSpilloverTargetDb[static_cast<size_t> (i)]  = src.volumeDb;
                syncKeysLayerToTrack (i);
                if (auto* tr = keysLayerTracks[static_cast<size_t> (i)])
                    if (auto* vp = tr->getVolumePlugin())
                        vp->setVolumeDb (prevVolDb);
            }
            else
            {
                patchSpilloverRemainSec[static_cast<size_t> (i)] = 0.0f;
                syncKeysLayerToTrack (i);
            }
        }

        fxParams = eff.fx;
        fxParams.modExternal = keepExt[0]; fxParams.driveExternal = keepExt[1]; fxParams.eqExternal = keepExt[2];
        fxParams.delayExternal = keepExt[3]; fxParams.reverbExternal = keepExt[4]; fxParams.compExternal = keepExt[5];
        syncNordFxControlsFromParams();
        for (int m = 0; m < 6; ++m)
            syncExternalFxBypass (m, fxOnBtns[static_cast<size_t> (m)].getToggleState());
        pushNordFxToBus();

        for (int i = 0; i < 8; ++i)
            macroKnobs[static_cast<size_t> (i)]->setValue (eff.macros[static_cast<size_t> (i)], false);

        updateSceneButtonStyles();
        pushHardwareMidiFeedback();
        repaint();
    }

    void updateSceneButtonStyles()
    {
        sceneABtn.setColour    (juce::TextButton::buttonColourId, sceneAOn ? juce::Colour (0xff275d73) : TabLogicTheme::kPanelDark);
        sceneBothBtn.setColour (juce::TextButton::buttonColourId, (sceneAOn && sceneBOn) ? TabLogicTheme::kAmberTape.darker (0.18f) : TabLogicTheme::kPanelDark);
        sceneBBtn.setColour    (juce::TextButton::buttonColourId, sceneBOn ? juce::Colour (0xffb83c32) : TabLogicTheme::kPanelDark);
    }

    void applyMacroChange (int idx, float v)
    {
        switch (idx)
        {
            case 0: // BRIGHT -> Tone Tilt + EQ High + Reverb Brightness/HighCut!
                fxParams.toneTilt = v;
                fxToneTiltK->setValue (v, false);
                fxToneTiltK->pulseActivity (juce::Colour (0xffe6c754));
                fxEqHighK->pulseActivity (juce::Colour (0xffe6c754));
                smartDriveExternalFxParam (2, { "high", "treble", "air", "freq", "cutoff" }, v);
                smartDriveExternalFxParam (4, { "high", "damp", "color", "bright" }, v);
                pushNordFxToBus();
                break;
            case 1: // SWELL -> Expression swell on Pad/Lead layers (+ Drone Filter if any layer uses P+DRN!)
            {
                const int cc = juce::jlimit (0, 127, juce::roundToInt (v * 127.0f));
                bool alsoDrone = false;
                for (int i = 0; i < 4; ++i)
                {
                    if (keysLayers[static_cast<size_t> (i)].exprMode > 0)
                        keysLayers[static_cast<size_t> (i)].lastModMs = juce::Time::getMillisecondCounterHiRes();
                    if (keysLayers[static_cast<size_t> (i)].exprMode == 3 && keysLayers[static_cast<size_t> (i)].enableBtn.getToggleState())
                        alsoDrone = true;
                    if (auto* tr = keysLayerTracks[static_cast<size_t> (i)])
                        if (auto* z = tr->pluginList.findFirstPluginOfType<LiveKeysLayerFilterPlugin>())
                            z->macroSwellCc = cc;
                }
                if (alsoDrone && droneFilterKnob != nullptr)
                {
                    droneFilterKnob->setValue (v, true);
                    droneFilterKnob->pulseActivity (juce::Colour (0xff9b66e0));
                }
                break;
            }
            case 2: // WARMTH -> Drone Warmth + Stage EQ Low/Warmth!
                droneEngine.setWarmth (v);
                if (droneFilterKnob != nullptr) { droneFilterKnob->setValue (v, false); droneFilterKnob->pulseActivity (juce::Colour (0xffe08b3e)); }
                fxEqLowK->pulseActivity (juce::Colour (0xffe08b3e));
                smartDriveExternalFxParam (2, { "low", "bass", "warm" }, v);
                break;
            case 3: // DRIVE -> Amp/Tape Drive (Built-in + UADx Ampex/Oxide/Decapitator!)
                fxParams.driveAmt = v;
                fxParams.driveOn = (v > 0.04f);
                fxOnBtns[1].setToggleState (fxParams.driveOn, juce::dontSendNotification);
                fxOnBtns[1].setButtonText (fxParams.driveOn ? "ON" : "OFF");
                fxDriveAmtK->setValue (v, false);
                fxDriveAmtK->pulseActivity (juce::Colour (0xffd96357));
                syncExternalFxBypass (1, fxParams.driveOn);
                smartDriveExternalFxParam (1, { "drive", "input", "satur", "gain", "amount", "mix" }, v);
                pushNordFxToBus();
                break;
            case 4: // MOD -> Chorus/Mod Depth (Built-in + JUN-6 / UADx Brigade / Dimension-D!)
                fxParams.modDepth = v;
                fxParams.modOn = (v > 0.04f);
                fxOnBtns[0].setToggleState (fxParams.modOn, juce::dontSendNotification);
                fxOnBtns[0].setButtonText (fxParams.modOn ? "ON" : "OFF");
                fxModDepthK->setValue (v, false);
                fxModDepthK->pulseActivity (juce::Colour (0xff46b5d8));
                syncExternalFxBypass (0, fxParams.modOn);
                smartDriveExternalFxParam (0, { "mix", "depth", "wet", "amount", "intensity" }, v);
                pushNordFxToBus();
                break;
            case 5: // DELAY -> Delay Mix (Built-in + H-Delay / EchoBoy Jr / Galaxy Tape Echo!)
                fxParams.delayMix = v;
                fxParams.delayOn = (v > 0.03f);
                fxOnBtns[3].setToggleState (fxParams.delayOn, juce::dontSendNotification);
                fxOnBtns[3].setButtonText (fxParams.delayOn ? "ON" : "OFF");
                fxDelayMixK->setValue (v, false);
                fxDelayMixK->pulseActivity (juce::Colour (0xff46c77c));
                syncExternalFxBypass (3, fxParams.delayOn);
                smartDriveExternalFxParam (3, { "dry/wet", "mix", "wet", "echo", "level", "intensity" }, v);
                pushNordFxToBus();
                break;
            case 6: // REVERB -> Reverb Mix (Built-in + ValhallaVintageVerb / Shimmer / UADx Chambers!)
                fxParams.reverbMix = v;
                fxParams.reverbOn = (v > 0.03f);
                fxOnBtns[4].setToggleState (fxParams.reverbOn, juce::dontSendNotification);
                fxOnBtns[4].setButtonText (fxParams.reverbOn ? "ON" : "OFF");
                fxRevMixK->setValue (v, false);
                fxRevMixK->pulseActivity (juce::Colour (0xffb56ef5));
                syncExternalFxBypass (4, fxParams.reverbOn);
                smartDriveExternalFxParam (4, { "mix", "dry/wet", "wet", "reverb", "level" }, v);
                pushNordFxToBus();
                break;
            case 7: // DRONE -> Ambient Tonic Drone Level!
                droneEngine.setLevel (v);
                if (droneVolKnob != nullptr) { droneVolKnob->setValue (v, false); droneVolKnob->pulseActivity (juce::Colour (0xff36c9b8)); }
                break;
            default: break;
        }
    }

    void syncNordFxControlsFromParams()
    {
        const bool ons[6] = { fxParams.modOn, fxParams.driveOn, fxParams.eqOn, fxParams.delayOn, fxParams.reverbOn, fxParams.compOn };
        for (int m = 0; m < 6; ++m)
        {
            fxOnBtns[static_cast<size_t> (m)].setToggleState (ons[m], juce::dontSendNotification);
            fxOnBtns[static_cast<size_t> (m)].setButtonText (ons[m] ? "ON" : "OFF");
        }
        if (! fxParams.modExternal)    fxSourceBoxes[0].setSelectedId (fxParams.modType + 1, juce::dontSendNotification);
        if (! fxParams.driveExternal)  fxSourceBoxes[1].setSelectedId (fxParams.driveType + 1, juce::dontSendNotification);
        if (! fxParams.delayExternal)  fxSourceBoxes[3].setSelectedId (fxParams.delayDiv + 1, juce::dontSendNotification);
        if (! fxParams.reverbExternal) fxSourceBoxes[4].setSelectedId (fxParams.reverbType + 1, juce::dontSendNotification);

        fxModRateK->setValue (fxParams.modRate, false);     fxModDepthK->setValue (fxParams.modDepth, false);
        fxDriveAmtK->setValue (fxParams.driveAmt, false);   fxToneTiltK->setValue (fxParams.toneTilt, false);
        fxEqLowK->setValue (fxParams.eqLow / 24.0f + 0.5f, false);
        fxEqMidK->setValue (fxParams.eqMid / 24.0f + 0.5f, false);
        fxEqHighK->setValue (fxParams.eqHigh / 24.0f + 0.5f, false);
        fxDelayFdbkK->setValue (fxParams.delayFdbk / 0.85f, false);
        fxDelayLoPassK->setValue (fxParams.delayLoPass, false);
        fxDelayMixK->setValue (fxParams.delayMix, false);
        fxRevDecayK->setValue (fxParams.reverbDecay, false);
        fxRevHighCutK->setValue (fxParams.reverbHighCut, false);
        fxRevMixK->setValue (fxParams.reverbMix, false);
        fxCompAmtK->setValue (fxParams.compAmt, false);
    }

    void pushNordFxToBus()
    {
        fxParams.modOn    = fxOnBtns[0].getToggleState();
        fxParams.driveOn  = fxOnBtns[1].getToggleState();
        fxParams.eqOn     = fxOnBtns[2].getToggleState();
        fxParams.delayOn  = fxOnBtns[3].getToggleState();
        fxParams.reverbOn = fxOnBtns[4].getToggleState();
        fxParams.compOn   = fxOnBtns[5].getToggleState();

        // Keep Nord FX knobs active for BOTH Built-In DSP AND Smartly Mapped External Plugins!
        fxModRateK->setActive     (fxParams.modOn);
        fxModDepthK->setActive    (fxParams.modOn);
        fxDriveAmtK->setActive    (fxParams.driveOn);
        fxToneTiltK->setActive    (true);
        fxEqLowK->setActive       (fxParams.eqOn);
        fxEqMidK->setActive       (fxParams.eqOn);
        fxEqHighK->setActive      (fxParams.eqOn);
        fxDelayFdbkK->setActive   (fxParams.delayOn);
        fxDelayLoPassK->setActive (fxParams.delayOn);
        fxDelayMixK->setActive    (fxParams.delayOn);
        fxRevDecayK->setActive    (fxParams.reverbOn);
        fxRevHighCutK->setActive  (fxParams.reverbOn);
        fxRevMixK->setActive      (fxParams.reverbOn);
        fxCompAmtK->setActive     (fxParams.compOn);

        // Smartly mirror Nord FX knobs to any loaded VST3/AU plugin parameters (H-Delay LoPass, Valhalla HighCut!)
        if (fxParams.modExternal)
        {
            smartDriveExternalFxParam (0, { "rate", "speed", "freq" }, fxParams.modRate);
            smartDriveExternalFxParam (0, { "depth", "mix", "wet", "amount" }, fxParams.modDepth);
        }
        if (fxParams.driveExternal)
        {
            smartDriveExternalFxParam (1, { "drive", "input", "satur", "gain" }, fxParams.driveAmt);
            smartDriveExternalFxParam (1, { "tone", "high", "bright" }, fxParams.toneTilt);
        }
        if (fxParams.delayExternal)
        {
            smartDriveExternalFxParam (3, { "feedback", "fdbk", "regen", "repeat" }, fxParams.delayFdbk / 0.85f);
            smartDriveExternalFxParam (3, { "lopass", "lo pass", "low pass", "lpf", "high cut", "tone", "filter" }, fxParams.delayLoPass);
            smartDriveExternalFxParam (3, { "dry/wet", "mix", "wet", "level" }, fxParams.delayMix);
        }
        if (fxParams.reverbExternal)
        {
            smartDriveExternalFxParam (4, { "decay", "time", "size", "length" }, fxParams.reverbDecay);
            smartDriveExternalFxParam (4, { "highcut", "high cut", "hi cut", "hicut", "damp", "low pass", "tone" }, fxParams.reverbHighCut);
            smartDriveExternalFxParam (4, { "mix", "dry/wet", "wet", "level" }, fxParams.reverbMix);
        }
        if (fxParams.compExternal)
        {
            smartDriveExternalFxParam (5, { "peak reduction", "threshold", "comp", "ratio", "gain", "amount" }, fxParams.compAmt);
        }

        if (keysBusTrack != nullptr)
            if (auto* fx = keysBusTrack->pluginList.findFirstPluginOfType<LiveKeysNordFxPlugin>())
                fx->setParams (fxParams);
    }

    // =========================================================================
    // SETLIST, SONG LOADING & KEYS BUS ROUTING
    // =========================================================================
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
            setlist.push_back ({ {}, "Sunday Opener (Live Set)", 120.0, "G major", 4, true, {}, 0, true, "" });
        for (auto& s : setlist)
            ensureSongHasDefaultPatches (s);
        repaint();
    }

    void ensureSongHasDefaultPatches (SetlistSong& song)
    {
        if (! song.patches.empty()) return;
        SongPatch p1; p1.name = "1. Intro / Verse Piano"; p1.sceneA = scenes[0]; p1.sceneB = scenes[1]; p1.sceneMode = 0; p1.droneKey = 7;
        SongPatch p2; p2.name = "2. Chorus Piano + Pad";  p2.sceneA = scenes[0]; p2.sceneB = scenes[1]; p2.sceneMode = 2; p2.droneKey = 7;
        SongPatch p3; p3.name = "3. Big Bridge Swell";    p3.sceneA = scenes[0]; p3.sceneB = scenes[1]; p3.sceneMode = 1; p3.droneKey = 7;
        song.patches.push_back (p1);
        song.patches.push_back (p2);
        song.patches.push_back (p3);
        song.activePatchIdx = 0;
    }

    void createNewBlankSong()
    {
        auto* aw = new juce::AlertWindow ("New Stage Song", "Enter Song Title, BPM, and Key:", juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("title", "New Song " + juce::String (static_cast<int> (setlist.size()) + 1), "Song Title:");
        aw->addTextEditor ("bpm", "120", "Tempo (BPM):");
        aw->addTextEditor ("key", "G major", "Key:");
        aw->addButton ("Create", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, aw] (int res)
        {
            if (res == 1 && safeThis != nullptr)
            {
                SetlistSong s;
                s.title = aw->getTextEditorContents ("title").trim();
                if (s.title.isEmpty()) s.title = "Untitled Song";
                s.bpm = juce::jlimit (40.0, 220.0, aw->getTextEditorContents ("bpm").getDoubleValue());
                if (s.bpm <= 0.0) s.bpm = 120.0;
                s.key = aw->getTextEditorContents ("key").trim();
                if (s.key.isEmpty()) s.key = "G major";
                s.isBuiltInDemo = true;
                safeThis->ensureSongHasDefaultPatches (s);
                safeThis->setlist.push_back (std::move (s));
                safeThis->loadSongByIndex (static_cast<int> (safeThis->setlist.size()) - 1);
            }
            delete aw;
        }), true);
    }

    void addPatchToCurrentSong (bool duplicateCurrent)
    {
        if (currentSongIdx < 0 || currentSongIdx >= static_cast<int> (setlist.size())) return;
        storeCurrentScene();
        auto& song = setlist[static_cast<size_t> (currentSongIdx)];
        SongPatch p;
        const int num = static_cast<int> (song.patches.size()) + 1;
        p.name = juce::String (num) + (duplicateCurrent ? ". Copy Patch" : ". New Patch");
        p.sceneA = scenes[0];
        p.sceneB = scenes[1];
        p.sceneMode = activeSceneMode;
        p.droneKey = droneEngine.getKeyIndex();
        song.patches.push_back (p);
        song.activePatchIdx = static_cast<int> (song.patches.size()) - 1;
        repaint();
    }

    void selectSongPatch (int patchIdx)
    {
        if (currentSongIdx < 0 || currentSongIdx >= static_cast<int> (setlist.size())) return;
        auto& song = setlist[static_cast<size_t> (currentSongIdx)];
        if (patchIdx < 0 || patchIdx >= static_cast<int> (song.patches.size())) return;

        // Save changes to previously active patch before switching!
        if (song.activePatchIdx >= 0 && song.activePatchIdx < static_cast<int> (song.patches.size()))
        {
            storeCurrentScene();
            auto& prev = song.patches[static_cast<size_t> (song.activePatchIdx)];
            prev.sceneA = scenes[0]; prev.sceneB = scenes[1]; prev.sceneMode = activeSceneMode; prev.droneKey = droneEngine.getKeyIndex();
        }

        song.activePatchIdx = patchIdx;
        const auto& next = song.patches[static_cast<size_t> (patchIdx)];
        scenes[0] = next.sceneA;
        scenes[1] = next.sceneB;
        droneEngine.setKeyIndex (next.droneKey);
        updateDroneKeyStyles();
        recallSceneMode (next.sceneMode);
        ensureActiveSetlistRowVisible();
        pushHardwareMidiFeedback();
        repaint();
    }

    void showPatchContextMenu (int patchIdx)
    {
        if (currentSongIdx < 0 || currentSongIdx >= static_cast<int> (setlist.size())) return;
        auto& song = setlist[static_cast<size_t> (currentSongIdx)];
        if (patchIdx < 0 || patchIdx >= static_cast<int> (song.patches.size())) return;

        juce::PopupMenu m;
        m.addItem (1, "Rename Patch...");
        m.addItem (2, "Duplicate Patch");
        m.addItem (3, "Store Current Sound Into This Patch");
        if (song.patches.size() > 1 && ! stageLocked)
        {
            m.addSeparator();
            m.addItem (4, "Delete Patch");
        }
        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, patchIdx] (int r)
        {
            if (safeThis == nullptr || r == 0) return;
            if (safeThis->currentSongIdx < 0 || safeThis->currentSongIdx >= static_cast<int> (safeThis->setlist.size())) return;
            auto& s = safeThis->setlist[static_cast<size_t> (safeThis->currentSongIdx)];
            if (patchIdx < 0 || patchIdx >= static_cast<int> (s.patches.size())) return;

            if (r == 1)
            {
                auto* aw = new juce::AlertWindow ("Rename Patch", "Enter Patch / Scene Name:", juce::MessageBoxIconType::NoIcon);
                aw->addTextEditor ("name", s.patches[static_cast<size_t> (patchIdx)].name, "Name:");
                aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                aw->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, aw, patchIdx] (int ok)
                {
                    if (ok == 1 && safeThis != nullptr)
                    {
                        auto nm = aw->getTextEditorContents ("name").trim();
                        if (nm.isNotEmpty() && safeThis->currentSongIdx >= 0)
                            safeThis->setlist[static_cast<size_t> (safeThis->currentSongIdx)].patches[static_cast<size_t> (patchIdx)].name = nm;
                        safeThis->repaint();
                    }
                    delete aw;
                }), true);
            }
            else if (r == 2) { safeThis->addPatchToCurrentSong (true); }
            else if (r == 3)
            {
                safeThis->storeCurrentScene();
                auto& p = s.patches[static_cast<size_t> (patchIdx)];
                p.sceneA = safeThis->scenes[0]; p.sceneB = safeThis->scenes[1]; p.sceneMode = safeThis->activeSceneMode;
                safeThis->repaint();
            }
            else if (r == 4 && s.patches.size() > 1)
            {
                s.patches.erase (s.patches.begin() + patchIdx);
                s.activePatchIdx = juce::jlimit (0, static_cast<int> (s.patches.size()) - 1, s.activePatchIdx);
                safeThis->selectSongPatch (s.activePatchIdx);
            }
        });
    }

    void toggleDeepLiveMixer (bool show)
    {
        showDeepMixer = show;
        if (showDeepMixer && edit != nullptr)
        {
            if (liveMixerView == nullptr)
            {
                liveMixerView = std::make_unique<MixerView> (*edit);
                addAndMakeVisible (*liveMixerView);
            }
            liveMixerView->rebuildStrips();
        }
        resized();
        repaint();
    }

    void setStageDeckVisible (bool vis)
    {
        for (auto* s : stemStrips) s->setVisible (vis && showTracksSection);
        sceneABtn.setVisible (vis);
        sceneBothBtn.setVisible (vis);
        sceneBBtn.setVisible (vis);
        storeSceneBtn.setVisible (vis);
        zoneModeBtn.setVisible (vis);
        keyZoneMap.setVisible (vis);
        for (auto& k : macroKnobs) if (k) k->setVisible (vis);
        for (auto& L : keysLayers)
        {
            L.enableBtn.setVisible (vis); L.soloBtn.setVisible (vis);
            L.pluginBtn.setVisible (vis); L.octBtn.setVisible (vis);
            L.exprBtn.setVisible (vis);   L.volSlider.setVisible (vis);
            L.meter.setVisible (vis);
        }
        for (int m = 0; m < 6; ++m)
        {
            fxOnBtns[static_cast<size_t> (m)].setVisible (vis);
            fxGuiBtns[static_cast<size_t> (m)].setVisible (vis);
            fxPrevBtns[static_cast<size_t> (m)].setVisible (vis);
            fxNextBtns[static_cast<size_t> (m)].setVisible (vis);
            fxSourceBoxes[static_cast<size_t> (m)].setVisible (vis);
        }
        for (auto* k : { fxModRateK.get(), fxModDepthK.get(), fxDriveAmtK.get(), fxToneTiltK.get(),
                         fxEqLowK.get(), fxEqMidK.get(), fxEqHighK.get(), fxDelayFdbkK.get(),
                         fxDelayLoPassK.get(), fxDelayMixK.get(), fxRevDecayK.get(),
                         fxRevHighCutK.get(), fxRevMixK.get(), fxCompAmtK.get() })
            if (k) k->setVisible (vis);
    }

    void loadSongByIndex (int idx, bool expandPatches = true)
    {
        if (setlist.empty()) return;
        idx = juce::jlimit (0, static_cast<int> (setlist.size()) - 1, idx);
        currentSongIdx = idx;
        for (int si = 0; si < static_cast<int> (setlist.size()); ++si)
            setlist[static_cast<size_t> (si)].patchesExpanded = (si == idx) ? expandPatches : false;
        const auto& song = setlist[static_cast<size_t> (idx)];

        for (auto& L : keysLayers) L.meter.setMeasurer (nullptr);
        stemStrips.clear();
        keysLayerTracks.fill (nullptr);
        externalFxPlugins.fill (nullptr);
        keysBusTrack = nullptr;
        queuedSectionIdx = -1;
        activeSectionIdx = 0;
        trackFadeActive = false;
        tracksFadedOut = false;
        trackFadeSavedDb.clear();
        updateFadeTracksButtonLabel();

        if (stageEqView != nullptr) stageEqView->setEqPlugin (nullptr);
        liveMixerView.reset();
        if (edit != nullptr) edit->getTransport().stop (false, false);
        edit.reset();

        if (! song.isBuiltInDemo && song.packageDir.isDirectory())
        {
            const auto editFile = song.packageDir.getChildFile ("mac_project.tracktionedit");
            if (editFile.existsAsFile()) edit = te::loadEditFromFile (engine, editFile);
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
        globalTransposeSt = juce::jlimit (-6, 6, song.transposeSt);
        if (song.bpm >= 40.0 && song.bpm <= 240.0 && edit->tempoSequence.getNumTempos() > 0)
            edit->tempoSequence.getTempo (0)->setBpm (song.bpm);

        if (droneAutoFollowKey)
        {
            static const char* kKeys[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
            int baseKeyIdx = 7;
            for (int k = 0; k < 12; ++k)
                if (currentSongKey.startsWithIgnoreCase (kKeys[k])) { baseKeyIdx = k; break; }
            droneEngine.setKeyIndex (((baseKeyIdx + globalTransposeSt) % 12 + 12) % 12);
        }
        updateDroneKeyStyles();
        updateStageMoreButtonState();

        markers = ArrangementMarkers::loadFromEdit (*edit);
        if (markers.empty())
        {
            ArrangementMarkers::addMarkerAtBar (*edit, 1,  "Intro",  "#46b5d8");
            ArrangementMarkers::addMarkerAtBar (*edit, 5,  "Verse",  "#46c77c");
            ArrangementMarkers::addMarkerAtBar (*edit, 13, "Chorus", "#e08b3e");
            ArrangementMarkers::addMarkerAtBar (*edit, 21, "Bridge", "#9b66e0");
            markers = ArrangementMarkers::loadFromEdit (*edit);
        }

        auto songTracks = TrackSendsState::getMusicalTracks (*edit);
        for (int i = 0; i < songTracks.size(); ++i)
        {
            auto* strip = new StemStrip (*songTracks[i], i);
            stemStrips.add (strip);
            addAndMakeVisible (strip);
            strip->setVisible (showTracksSection);
        }

        ensureLiveKeysBusAndStack();
        ensureStageMaster8BandEq();
        routeAllMidiToKeysRack();
        if (! song.patches.empty())
        {
            const int pIdx = juce::jlimit (0, static_cast<int> (song.patches.size()) - 1, song.activePatchIdx);
            setlist[static_cast<size_t> (idx)].activePatchIdx = pIdx;
            const auto& activeP = song.patches[static_cast<size_t> (pIdx)];
            scenes[0] = activeP.sceneA;
            scenes[1] = activeP.sceneB;
            recallSceneMode (activeP.sceneMode);
        }
        edit->clickTrackEnabled = clickBtn.getToggleState();
        {
            const float cDb = static_cast<float> (clickVolSlider.getValue());
            edit->clickTrackGain = (cDb <= -39.5f) ? 0.0f : juce::Decibels::decibelsToGain (cDb);
        }
        edit->getTransport().ensureContextAllocated();
        edit->getTransport().setPosition (te::TimePosition::fromSeconds (0.0));
        layoutStemStrips();
        ensureActiveSetlistRowVisible();
        pushHardwareMidiFeedback();
        repaint();
    }

    void ensureStageMaster8BandEq()
    {
        if (edit == nullptr) return;
        auto& masterPlugs = edit->getMasterPluginList();
        auto* eq = masterPlugs.findFirstPluginOfType<Stage8BandEqPlugin>();
        if (eq == nullptr)
        {
            if (auto created = edit->getPluginCache().createNewPlugin (Stage8BandEqPlugin::xmlTypeName, {}))
            {
                masterPlugs.insertPlugin (*created, 0, nullptr);
                eq = dynamic_cast<Stage8BandEqPlugin*> (created.get());
            }
        }
        if (stageEqView != nullptr)
            stageEqView->setEqPlugin (eq);
    }

    void updateStageMoreButtonState()
    {
        const bool mapOn = StageMidiMapper::instance().isMidiMapMode();
        if (mapOn)
        {
            stageMoreBtn.setButtonText ("Exit Map");
            stageMoreBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff6e48d9));
            stageMoreBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        }
        else
        {
            const juce::String trTag = (globalTransposeSt != 0)
                                           ? ("Menu (" + juce::String (globalTransposeSt > 0 ? "+" : "") + juce::String (globalTransposeSt) + ")")
                                           : "Menu";
            stageMoreBtn.setButtonText (trTag);
            stageLockBtn.setClickingTogglesState (true);
        stageLockBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        stageLockBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kRecordRed.darker (0.18f));
        stageLockBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kMutedCream);
        stageLockBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        stageLockBtn.setTooltip ("Live Stage Lock (Cmd+L): Blocks accidental song/patch/plugin deletion during service while keeping all performance controls live!");
        stageLockBtn.onClick = [this] { setStageLocked (stageLockBtn.getToggleState()); };
        addAndMakeVisible (stageLockBtn);

        stageMoreBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            stageMoreBtn.setColour (juce::TextButton::textColourOffId, globalTransposeSt != 0 ? TabLogicTheme::kAmberTape : TabLogicTheme::kCreamText);
        }
    }

    void openStageMoreMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("CONTROLLERS & MIDI");

        juce::PopupMenu ctrlSub;
        const int curCtrl = controllerBox.getSelectedId();
        ctrlSub.addItem (101, "Nektar MIDI Keyboard",    true, curCtrl == 1);
        ctrlSub.addItem (102, "Novation Launch Control XL 3", true, curCtrl == 2);
        ctrlSub.addItem (103, "Prosody Remote (Bluetooth Tablet)", true, curCtrl == 3);
        ctrlSub.addItem (104, "Roland JUNO-DS88",        true, curCtrl == 4);
        m.addSubMenu ("Controller Profile", ctrlSub);

        const bool hwOpen = (hwControllerWindow != nullptr && hwControllerWindow->isVisible());
        m.addItem (201, "Hardware Rig View (Visual Replica)", true, hwOpen);
        m.addItem (202, "Ableton MIDI Map Mode   (Cmd+M)", true, StageMidiMapper::instance().isMidiMapMode());
        m.addItem (204, "Pedals & Footswitch Calibration (Sustain Polarity, Expr Curve)...");
        m.addItem (205, "Invert Sustain Pedal Polarity (Roland / Yamaha Fix)", true, sustainPedalInverted);
        m.addItem (203, learningFootswitchNext ? "Listening for NEXT Patch Footswitch... (Cancel)"
                                               : ("Hands-Free Footswitch -> Next Patch  [CC " + juce::String (footswitchNextCc) + "]"));
        m.addItem (206, learningFootswitchPrev ? "Listening for PREV Patch Footswitch... (Cancel)"
                                               : ("Hands-Free Footswitch -> Prev Patch  [CC " + juce::String (footswitchPrevCc) + "]"));

        m.addSeparator();
        m.addSectionHeader ("SETLIST, MD CUES & EXPORT");
        m.addItem (250, "Edit Song MD Notes / Chord Cues...");
        m.addItem (251, "Export Sunday Setlist Cue Sheet (HTML / Print)...");
        m.addItem (253, "Export Portable Sunday Backup Bundle (Setlist + Cues + MIDI)...");
        m.addItem (252, "Open Reusable Songs & Patches Vault...");

        m.addSeparator();
        m.addSectionHeader ("TEMPO, CLICK, TRANSPOSE & ROUTING");
        m.addItem (300, "Click Track   (K)   [Also inside Tracks Drawer]", true, clickBtn.getToggleState());
        m.addItem (301, "Tap Tempo   (T)");
        m.addItem (302, "Transpose Up  (+1 semitone)   [Now: " + juce::String (globalTransposeSt > 0 ? "+" : "") + juce::String (globalTransposeSt) + " st]");
        m.addItem (303, "Transpose Down  (-1 semitone)");
        if (globalTransposeSt != 0)
            m.addItem (304, "Reset Transpose to 0");
        m.addItem (305, "Multi-Output Stage Router (FOH / IEM 3-4 / Stems 5-6)...");

        m.addSeparator();
        m.addSectionHeader ("AUDIO & LIVE SAFETY");
        m.addItem (401, "Audio / MIDI Hardware Setup...");
        m.addItem (402, "MIDI Panic (All Notes Off + Stop Drone)");

        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&stageMoreBtn), [safeThis] (int r)
        {
            if (safeThis == nullptr || r == 0) return;
            if (r >= 101 && r <= 104)
            {
                safeThis->controllerBox.setSelectedId (r - 100, juce::sendNotificationSync);
            }
            else if (r == 201)
            {
                safeThis->openHardwareControllerWindow();
            }
            else if (r == 202)
            {
                safeThis->ctrlInfoBtn.setToggleState (! safeThis->ctrlInfoBtn.getToggleState(), juce::sendNotificationSync);
            }
            else if (r == 203)
            {
                safeThis->learningFootswitchNext = ! safeThis->learningFootswitchNext;
                safeThis->learningFootswitchPrev = false;
            }
            else if (r == 204)
            {
                safeThis->openPedalCalibrationDialog();
            }
            else if (r == 205)
            {
                safeThis->setSustainPedalInverted (! safeThis->sustainPedalInverted);
            }
            else if (r == 206)
            {
                safeThis->learningFootswitchPrev = ! safeThis->learningFootswitchPrev;
                safeThis->learningFootswitchNext = false;
            }
            else if (r == 250)
            {
                safeThis->editSongMdNotes (safeThis->currentSongIdx);
            }
            else if (r == 251)
            {
                safeThis->exportCurrentSetlistCueSheet();
            }
            else if (r == 253)
            {
                safeThis->exportPortableSundayBundle();
            }
            else if (r == 252)
            {
                safeThis->toggleStageVault();
            }
            else if (r == 300)
            {
                safeThis->clickBtn.setToggleState (! safeThis->clickBtn.getToggleState(), juce::sendNotificationSync);
            }
            else if (r == 301)
            {
                safeThis->handleTapTempo();
            }
            else if (r == 302)
            {
                safeThis->setGlobalTranspose (safeThis->globalTransposeSt + 1);
                safeThis->updateStageMoreButtonState();
            }
            else if (r == 303)
            {
                safeThis->setGlobalTranspose (safeThis->globalTransposeSt - 1);
                safeThis->updateStageMoreButtonState();
            }
            else if (r == 304)
            {
                safeThis->setGlobalTranspose (0);
                safeThis->updateStageMoreButtonState();
            }
            else if (r == 305)
            {
                safeThis->openMultiOutputRouterMenu();
            }
            else if (r == 401)
            {
                safeThis->openAudioMidiSettings();
            }
            else if (r == 402)
            {
                safeThis->sendAllNotesOff();
            }
        });
    }

    void updateFadeTracksButtonLabel()
    {
        const juce::String secStr = juce::String (trackFadeDurationSec, trackFadeDurationSec == std::floor (trackFadeDurationSec) ? 0 : 1) + "s";
        if (trackFadeActive)
        {
            fadeTracksBtn.setButtonText (trackFadeToSilence ? "Fading Out..." : "Fading In...");
            fadeTracksBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.28f));
            fadeTracksBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        }
        else if (tracksFadedOut)
        {
            fadeTracksBtn.setButtonText ("Fade In (" + secStr + ")");
            fadeTracksBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
            fadeTracksBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        }
        else
        {
            fadeTracksBtn.setButtonText ("Fade Out (" + secStr + ")");
            fadeTracksBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            fadeTracksBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kAmberTape);
        }
    }

    void triggerBackingTracksFadeToggle()
    {
        if (stemStrips.isEmpty()) return;
        const bool goOut = ! tracksFadedOut;
        startBackingTracksFade (goOut);
    }

    void startBackingTracksFade (bool fadeOut)
    {
        if (stemStrips.isEmpty()) return;
        if (fadeOut && ! trackFadeActive && ! tracksFadedOut)
        {
            trackFadeSavedDb.clear();
            for (auto* s : stemStrips)
                trackFadeSavedDb.push_back (static_cast<float> (s->fader.getValue()));
        }
        else if (static_cast<int> (trackFadeSavedDb.size()) != stemStrips.size())
        {
            trackFadeSavedDb.assign (static_cast<size_t> (stemStrips.size()), 0.0f);
        }

        trackFadeStartDb.clear();
        for (auto* s : stemStrips)
            trackFadeStartDb.push_back (static_cast<float> (s->fader.getValue()));

        trackFadeToSilence = fadeOut;
        trackFadeActive = true;
        trackFadeStartMs = juce::Time::getMillisecondCounterHiRes();
        updateFadeTracksButtonLabel();
    }

    void openTracksFadeOptionsMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("BACKING TRACK FADE TIME");
        static const double kTimes[5] = { 1.0, 2.0, 3.0, 5.0, 8.0 };
        for (int i = 0; i < 5; ++i)
            m.addItem (10 + i, juce::String (kTimes[i], 0) + " seconds", true, std::abs (trackFadeDurationSec - kTimes[i]) < 0.05);
        m.addSeparator();
        m.addItem (21, "Fade Out Backing Tracks Now");
        m.addItem (22, "Fade In Backing Tracks Now");
        m.addItem (23, "Reset All Backing Stems to 0.0 dB");

        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&fadeTracksBtn), [safeThis] (int r)
        {
            if (safeThis == nullptr || r == 0) return;
            if (r >= 10 && r < 15)
            {
                static const double kT[5] = { 1.0, 2.0, 3.0, 5.0, 8.0 };
                safeThis->trackFadeDurationSec = kT[r - 10];
                safeThis->updateFadeTracksButtonLabel();
            }
            else if (r == 21) safeThis->startBackingTracksFade (true);
            else if (r == 22) safeThis->startBackingTracksFade (false);
            else if (r == 23)
            {
                safeThis->trackFadeActive = false;
                safeThis->tracksFadedOut = false;
                for (auto* s : safeThis->stemStrips)
                    s->fader.setValue (0.0, juce::sendNotificationSync);
                safeThis->updateFadeTracksButtonLabel();
            }
        });
    }

    void rebuildBackingStemStrips()
    {
        if (edit == nullptr) return;
        stemStrips.clear();
        auto songTracks = TrackSendsState::getMusicalTracks (*edit);
        for (int i = 0; i < songTracks.size(); ++i)
        {
            if (songTracks[i]->state.getProperty ("isLiveKeysLayer", false)
                || songTracks[i]->state.getProperty ("isLiveKeysBus", false))
                continue;
            auto* strip = new StemStrip (*songTracks[i], i);
            stemStrips.add (strip);
            addAndMakeVisible (strip);
            strip->setVisible (showTracksSection && ! showDeepMixer && ! showPerformMode);
        }
        if (liveMixerView != nullptr)
            liveMixerView->rebuildStrips();
        layoutStemStrips();
        repaint();
    }

    void loadBackingTrackFiles()
    {
        if (edit == nullptr) return;
        tracksChooser = std::make_unique<juce::FileChooser> (
            "Load Backing Track Files (Select One Stereo Track or Multiple Stems)",
            juce::File::getSpecialLocation (juce::File::userMusicDirectory),
            "*.wav;*.aif;*.aiff;*.mp3;*.m4a;*.flac");

        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        tracksChooser->launchAsync (juce::FileBrowserComponent::openMode
                                        | juce::FileBrowserComponent::canSelectFiles
                                        | juce::FileBrowserComponent::canSelectMultipleItems,
                                    [safeThis] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr || safeThis->edit == nullptr) return;
            const auto files = fc.getResults();
            if (files.isEmpty()) return;

            auto& ed = *safeThis->edit;
            ed.getTransport().stop (false, false);

            // Remove old placeholder/demo musical tracks (keep Live Keys layers & Live Keys FX Bus untouched!)
            std::vector<te::AudioTrack*> toDelete;
            for (auto* tr : TrackSendsState::getMusicalTracks (ed))
            {
                if (! tr->state.getProperty ("isLiveKeysLayer", false)
                    && ! tr->state.getProperty ("isLiveKeysBus", false))
                    toDelete.push_back (tr);
            }
            for (auto* tr : toDelete)
                ed.deleteTrack (tr);

            juce::AudioFormatManager fm;
            fm.registerBasicFormats();

            for (const auto& f : files)
            {
                if (! f.existsAsFile()) continue;
                auto reader = std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (f));
                const double lenSec = (reader != nullptr && reader->sampleRate > 0.0)
                                          ? (static_cast<double> (reader->lengthInSamples) / reader->sampleRate)
                                          : 180.0;

                te::TrackInsertPoint tip (nullptr, nullptr);
                if (auto tr = ed.insertNewAudioTrack (tip, nullptr))
                {
                    tr->setName (f.getFileNameWithoutExtension());
                    te::insertWaveClip (*tr, f.getFileNameWithoutExtension(), f,
                                        { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (lenSec) }, {} },
                                        te::DeleteExistingClips::no);
                }
            }

            // Automatically recognize song sections from the loaded audio files!
            const auto detected = StageSectionDetector::detectSectionsFromFiles (files, safeThis->getCurrentBpm());
            if (! detected.empty())
            {
                ArrangementMarkers::saveToEdit (ed, detected);
                safeThis->markers = detected;
                safeThis->activeSectionIdx = 0;
                safeThis->queuedSectionIdx = -1;
            }

            safeThis->trackFadeActive = false;
            safeThis->tracksFadedOut = false;
            safeThis->trackFadeSavedDb.clear();
            safeThis->updateFadeTracksButtonLabel();

            if (! safeThis->showTracksSection)
                safeThis->tracksToggleBtn.setToggleState (true, juce::sendNotificationSync);

            safeThis->applyClickOutputRouting();
            safeThis->rebuildBackingStemStrips();
            ed.getTransport().setPosition (te::TimePosition::fromSeconds (0.0));
        });
    }

    void autoDetectBackingSections()
    {
        if (edit == nullptr) return;
        juce::Array<juce::File> files;
        for (auto* tr : TrackSendsState::getMusicalTracks (*edit))
        {
            if (tr->state.getProperty ("isLiveKeysLayer", false) || tr->state.getProperty ("isLiveKeysBus", false))
                continue;
            for (auto* c : tr->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    const auto f = wc->getCurrentSourceFile();
                    if (f.existsAsFile()) files.addIfNotAlreadyThere (f);
                }
        }
        if (files.isEmpty()) return;

        const auto detected = StageSectionDetector::detectSectionsFromFiles (files, getCurrentBpm());
        if (! detected.empty())
        {
            ArrangementMarkers::saveToEdit (*edit, detected);
            markers = detected;
            activeSectionIdx = 0;
            queuedSectionIdx = -1;
            repaint();
        }
    }

    void ensureLiveKeysBusAndStack()
    {
        if (edit == nullptr) return;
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

        // Restore full VST3/AU Instruments & External FX plugin states from auto-saved rig or Studio-exported song!
        const juce::XmlElement* plugSource = pendingRestoredPluginsXml.get();
        std::unique_ptr<juce::XmlElement> songPresetXml;
        if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
        {
            const auto presetFile = setlist[static_cast<size_t> (currentSongIdx)].packageDir.getChildFile ("stage_rig_preset.xml");
            if (presetFile.existsAsFile())
                if (auto parsed = juce::XmlDocument::parse (presetFile))
                    if (parsed->hasTagName ("StagePlugins"))
                    {
                        songPresetXml = std::move (parsed);
                        plugSource = songPresetXml.get();
                    }
        }

        if (plugSource != nullptr)
        {
            for (auto* lEl : plugSource->getChildWithTagNameIterator ("LayerInstrument"))
            {
                const int slot = lEl->getIntAttribute ("slot", -1);
                if (slot < 0 || slot >= 4 || keysLayerTracks[static_cast<size_t> (slot)] == nullptr) continue;
                if (auto* loaded = LiveStageRigSerializer::restoreExternalPluginFromXml (
                        *edit, *keysLayerTracks[static_cast<size_t> (slot)], *lEl, TabLogicPluginSlots::SlotKind::Instrument))
                {
                    auto& L = keysLayers[static_cast<size_t> (slot)];
                    L.pluginBtn.setButtonText (loaded->getName());
                    L.loadedInstrumentName = loaded->getName();
                    capturePluginThumbnailDelayed (slot, te::ExternalPlugin::Ptr (loaded));
                }
            }
            for (auto* fEl : plugSource->getChildWithTagNameIterator ("BusFxPlugin"))
            {
                const int m = fEl->getIntAttribute ("slot", -1);
                if (m < 0 || m >= 6 || keysBusTrack == nullptr) continue;
                if (auto* loaded = LiveStageRigSerializer::restoreExternalPluginFromXml (
                        *edit, *keysBusTrack, *fEl, TabLogicPluginSlots::SlotKind::AudioFx))
                {
                    externalFxPlugins[static_cast<size_t> (m)] = loaded;
                    fxGuiBtns[static_cast<size_t> (m)].setEnabled (true);
                    fxGuiBtns[static_cast<size_t> (m)].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
                    if (m == 0) fxParams.modExternal = true;
                    if (m == 1) fxParams.driveExternal = true;
                    if (m == 2) fxParams.eqExternal = true;
                    if (m == 3) fxParams.delayExternal = true;
                    if (m == 4) fxParams.reverbExternal = true;
                    if (m == 5) fxParams.compExternal = true;
                }
            }
            pendingRestoredPluginsXml.reset();
        }
        else
        {
            // Re-apply any external FX plugins chosen in the Nord FX dropdowns!
            for (int m = 0; m < 6; ++m)
            {
                const int selId = fxSourceBoxes[static_cast<size_t> (m)].getSelectedId();
                for (const auto& o : fxDropdownOptions[static_cast<size_t> (m)])
                    if (o.itemId == selId && o.isExternalPlugin)
                    {
                        if (auto* ext = TabLogicPluginSlots::loadPluginIntoSlot (*edit, *keysBusTrack, o.pluginDesc,
                                                                                  TabLogicPluginSlots::SlotKind::AudioFx, nullptr, false, nullptr))
                        {
                            externalFxPlugins[static_cast<size_t> (m)] = ext;
                            ext->setEnabled (fxOnBtns[static_cast<size_t> (m)].getToggleState());
                        }
                        break;
                    }
            }
        }
        applyClickOutputRouting();
        pushHardwareMidiFeedback();
    }

    void routeAllMidiToKeysRack()
    {
        if (edit == nullptr) return;
        edit->getTransport().ensureContextAllocated();
        if (auto* ctx = edit->getCurrentPlaybackContext())
            for (auto* inInst : ctx->getAllInputs())
                if (inInst->getInputDevice().isMidi())
                    for (int i = 0; i < 4; ++i)
                        if (auto* tr = keysLayerTracks[static_cast<size_t> (i)])
                        {
                            (void) inInst->setTarget (tr->itemID, true, &edit->getUndoManager(), 0);
                            inInst->setRecordingEnabled (tr->itemID, false);
                        }
    }

    void updateLayerExprButton (int idx)
    {
        if (idx < 0 || idx >= 4) return;
        auto& L = keysLayers[static_cast<size_t> (idx)];
        static const char* kLbls[4] = { "OFF", "VOL", "FILT", "P+DRN" };
        const int m = juce::jlimit (0, 3, L.exprMode);
        L.exprBtn.setButtonText (kLbls[m]);
        const juce::Colour cols[4] = {
            TabLogicTheme::kPanelDark,
            TabLogicTheme::kAmberTape.darker (0.28f),
            juce::Colour (0xff275d73),
            juce::Colour (0xff674194)
        };
        L.exprBtn.setColour (juce::TextButton::buttonColourId, cols[m]);
        L.exprBtn.setColour (juce::TextButton::textColourOffId, m > 0 ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream);
    }

    void syncKeysLayerToTrack (int idx)
    {
        if (idx < 0 || idx >= 4) return;
        auto& L = keysLayers[static_cast<size_t> (idx)];
        const bool anySolo = keysLayers[0].soloBtn.getToggleState() || keysLayers[1].soloBtn.getToggleState()
                             || keysLayers[2].soloBtn.getToggleState() || keysLayers[3].soloBtn.getToggleState();
        const bool on = L.enableBtn.getToggleState() && (! anySolo || L.soloBtn.getToggleState());
        L.enableBtn.setButtonText (L.enableBtn.getToggleState() ? "ON" : "M");

        auto& mz = keyZoneMap.zones[static_cast<size_t> (idx)];
        mz.enabled  = on;
        mz.lowNote  = L.lowNote;  mz.highNote = L.highNote;
        mz.fadeLow  = L.fadeLow;  mz.fadeHigh = L.fadeHigh;
        mz.minVel   = L.minVel;   mz.maxVel   = L.maxVel;
        keyZoneMap.repaint();

        auto* tr = keysLayerTracks[static_cast<size_t> (idx)];
        if (tr == nullptr) return;
        if (auto* vp = tr->getVolumePlugin()) vp->setVolumeDb (static_cast<float> (L.volSlider.getValue()));
        if (auto* zone = tr->pluginList.findFirstPluginOfType<LiveKeysLayerFilterPlugin>())
        {
            zone->lowNote = L.lowNote; zone->highNote = L.highNote;
            zone->fadeLowNotes = L.fadeLow; zone->fadeHighNotes = L.fadeHigh;
            zone->minVel = L.minVel; zone->maxVel = L.maxVel;
            zone->octaveShift = L.octaveShift; zone->transposeSt = globalTransposeSt;
            zone->respondToExpression = (L.exprMode > 0);
            zone->expressionMode = L.exprMode;
            zone->exprMinCc = L.exprMinCc;
            zone->exprMaxCc = L.exprMaxCc;
            zone->exprCurveMode = L.exprCurveMode;
            zone->sustainInverted = sustainPedalInverted;
            zone->layerMuted = ! on;
        }
    }

    void openKeysLayerPluginMenu (int idx)
    {
        if (stageLocked)
        {
            showLiveStatus ("Stage Locked (Cmd+L to unlock before changing plugins)");
            return;
        }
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
                    {
                        safeThis->keysLayers[static_cast<size_t> (idx)].pluginBtn.setButtonText (inst->getName());
                        safeThis->keysLayers[static_cast<size_t> (idx)].loadedInstrumentName = inst->getName();
                        safeThis->capturePluginThumbnailDelayed (idx, te::ExternalPlugin::Ptr (inst));
                    }
                    else
                    {
                        safeThis->keysLayers[static_cast<size_t> (idx)].pluginBtn.setButtonText ("+ Load VST3 / AU");
                        safeThis->keysLayers[static_cast<size_t> (idx)].loadedInstrumentName.clear();
                        safeThis->keysLayers[static_cast<size_t> (idx)].pluginThumb = {};
                    }
                    safeThis->routeAllMidiToKeysRack();
                    safeThis->repaint();
                }
            });
    }

    void openKeysLayerGuiOrMenu (int idx)
    {
        auto* tr = keysLayerTracks[static_cast<size_t> (idx)];
        if (tr == nullptr) return;
        if (auto* inst = TabLogicPluginSlots::getTrackInstrument (*tr))
        {
            TabLogicPluginSlots::showPluginGuiWhenReady (te::ExternalPlugin::Ptr (inst));
            capturePluginThumbnailDelayed (idx, te::ExternalPlugin::Ptr (inst));
        }
        else
        {
            openKeysLayerPluginMenu (idx);
        }
    }

    void capturePluginThumbnailDelayed (int idx, te::ExternalPlugin::Ptr ext)
    {
        if (ext == nullptr) return;
        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        juce::Timer::callAfterDelay (750, [safeThis, idx, ext]
        {
            if (safeThis == nullptr || ext == nullptr || ext->windowState == nullptr) return;
            if (auto* win = ext->windowState->pluginWindow.get())
            {
                if (win->isShowing() && win->getWidth() > 40 && win->getHeight() > 40)
                {
                    auto snap = win->createComponentSnapshot (win->getLocalBounds());
                    if (snap.isValid())
                    {
                        safeThis->keysLayers[static_cast<size_t> (idx)].pluginThumb = snap.rescaled (72, 56, juce::Graphics::highResamplingQuality);
                        safeThis->repaint();
                    }
                }
            }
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
            root->setAttribute ("version", 2);
            root->setAttribute ("sceneMode", activeSceneMode);
            root->setAttribute ("droneKey", droneEngine.getKeyIndex());
            for (int si = 0; si < 2; ++si)
            {
                auto* sEl = root->createNewChildElement ("Scene");
                sEl->setAttribute ("index", si);
                const auto& sc = scenes[static_cast<size_t> (si)];
                for (int li = 0; li < 4; ++li)
                {
                    const auto& l = sc.layers[static_cast<size_t> (li)];
                    auto* lEl = sEl->createNewChildElement ("Layer");
                    lEl->setAttribute ("index", li); lEl->setAttribute ("enabled", l.enabled);
                    lEl->setAttribute ("volumeDb", l.volumeDb); lEl->setAttribute ("lowNote", l.lowNote);
                    lEl->setAttribute ("highNote", l.highNote); lEl->setAttribute ("fadeLow", l.fadeLow);
                    lEl->setAttribute ("fadeHigh", l.fadeHigh); lEl->setAttribute ("minVel", l.minVel);
                    lEl->setAttribute ("maxVel", l.maxVel); lEl->setAttribute ("octave", l.octaveShift);
                    lEl->setAttribute ("expr", l.exprSwell);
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
            }
            recallSceneMode (xml->getIntAttribute ("sceneMode", 0));
        });
    }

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
        activeSectionIdx = idx; queuedSectionIdx = -1;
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
        hubBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        hubBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kAmberTape);
        hubBtn.setTooltip ("Open Prosody Stage Welcome Launcher (Setlist, Starters & Rig Readiness)");
        hubBtn.onClick = [this] { openWelcomeHub(); };
        addAndMakeVisible (hubBtn);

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
        tapFlashMs = juce::Time::getMillisecondCounterHiRes();
        tapTempoBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.18f));
        tapTempoBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kForestBg);
        repaint();
    }

    void setSustainPedalInverted (bool inv)
    {
        sustainPedalInverted = inv;
        for (int i = 0; i < 4; ++i) syncKeysLayerToTrack (i);
        showLiveStatus (inv ? "Sustain Pedal Polarity: INVERTED (Yamaha / M-Audio)"
                            : "Sustain Pedal Polarity: NORMAL (Roland / Korg)");
        repaint();
    }

    void setLayerExprCalibration (int layerIdx, int minCc, int maxCc, int curveMode)
    {
        if (layerIdx < 0 || layerIdx >= 4) return;
        auto& L = keysLayers[static_cast<size_t> (layerIdx)];
        L.exprMinCc     = juce::jlimit (0, 127, minCc);
        L.exprMaxCc     = juce::jlimit (L.exprMinCc, 127, maxCc);
        L.exprCurveMode = juce::jlimit (0, 2, curveMode);
        syncKeysLayerToTrack (layerIdx);
    }

    void openPedalCalibrationDialog()
    {
        struct PedalCalibPanel : public juce::Component
        {
            LivePerformanceComponent& owner;
            juce::ToggleButton invBtn { "Invert Sustain Pedal Polarity (CC 64 Roland <-> Yamaha fix)" };
            juce::TextButton learnNextBtn, learnPrevBtn;
            std::array<juce::Slider, 4> minSliders, maxSliders;
            std::array<juce::ComboBox, 4> curveBoxes;

            PedalCalibPanel (LivePerformanceComponent& o) : owner (o)
            {
                setSize (580, 360);
                invBtn.setToggleState (owner.sustainPedalInverted, juce::dontSendNotification);
                invBtn.onClick = [this] { owner.setSustainPedalInverted (invBtn.getToggleState()); };
                addAndMakeVisible (invBtn);

                learnNextBtn.setButtonText ("Learn NEXT Patch Footswitch (CC " + juce::String (owner.footswitchNextCc) + ")");
                learnNextBtn.onClick = [this]
                {
                    owner.learningFootswitchNext = true;
                    owner.learningFootswitchPrev = false;
                    learnNextBtn.setButtonText ("Press Hardware Footswitch for NEXT Patch...");
                };
                addAndMakeVisible (learnNextBtn);

                learnPrevBtn.setButtonText ("Learn PREV Patch Footswitch (CC " + juce::String (owner.footswitchPrevCc) + ")");
                learnPrevBtn.onClick = [this]
                {
                    owner.learningFootswitchPrev = true;
                    owner.learningFootswitchNext = false;
                    learnPrevBtn.setButtonText ("Press Hardware Footswitch for PREV Patch...");
                };
                addAndMakeVisible (learnPrevBtn);

                for (int i = 0; i < 4; ++i)
                {
                    const auto& L = owner.keysLayers[static_cast<size_t> (i)];
                    auto& mn = minSliders[static_cast<size_t> (i)];
                    auto& mx = maxSliders[static_cast<size_t> (i)];
                    auto& cb = curveBoxes[static_cast<size_t> (i)];

                    mn.setRange (0.0, 127.0, 1.0);
                    mn.setValue (L.exprMinCc, juce::dontSendNotification);
                    mn.setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, 20);
                    mn.onValueChange = [this, i]
                    {
                        owner.setLayerExprCalibration (i, static_cast<int> (minSliders[static_cast<size_t> (i)].getValue()),
                                                       static_cast<int> (maxSliders[static_cast<size_t> (i)].getValue()),
                                                       curveBoxes[static_cast<size_t> (i)].getSelectedId() - 1);
                    };
                    addAndMakeVisible (mn);

                    mx.setRange (0.0, 127.0, 1.0);
                    mx.setValue (L.exprMaxCc, juce::dontSendNotification);
                    mx.setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, 20);
                    mx.onValueChange = mn.onValueChange;
                    addAndMakeVisible (mx);

                    cb.addItem ("Linear", 1);
                    cb.addItem ("Smooth Swell", 2);
                    cb.addItem ("Fast Punch", 3);
                    cb.setSelectedId (L.exprCurveMode + 1, juce::dontSendNotification);
                    cb.onChange = mn.onValueChange;
                    addAndMakeVisible (cb);
                }
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (TabLogicTheme::kForestBg);
                auto r = getLocalBounds().reduced (16, 12);
                g.setColour (TabLogicTheme::kLcdText);
                g.setFont (TabLogicTheme::uiFont (15.0f, true));
                g.drawText ("PEDALS & FOOTSWITCH CALIBRATION", r.removeFromTop (24), juce::Justification::centredLeft);
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.5f));
                g.fillRect (r.removeFromTop (2));

                g.setColour (TabLogicTheme::kMutedCream);
                g.setFont (TabLogicTheme::uiFont (11.0f, true));
                g.drawText ("PER-LAYER EXPRESSION PEDAL RANGE (CC 11) & CURVE", 16, 124, 540, 18, juce::Justification::centredLeft);
                g.setFont (TabLogicTheme::uiFont (10.5f, false));
                g.drawText ("Layer", 18, 146, 110, 16, juce::Justification::centredLeft);
                g.drawText ("Min CC", 136, 146, 125, 16, juce::Justification::centredLeft);
                g.drawText ("Max CC", 272, 146, 125, 16, juce::Justification::centredLeft);
                g.drawText ("Response Curve", 412, 146, 140, 16, juce::Justification::centredLeft);

                for (int i = 0; i < 4; ++i)
                {
                    const int y = 168 + i * 42;
                    g.setColour (TabLogicTheme::kPanelDark);
                    g.fillRoundedRectangle (16.0f, static_cast<float> (y), 548.0f, 34.0f, 5.0f);
                    g.setColour (owner.keysLayers[static_cast<size_t> (i)].accent);
                    g.fillRoundedRectangle (16.0f, static_cast<float> (y), 4.0f, 34.0f, 2.0f);
                    g.setColour (TabLogicTheme::kCreamText);
                    g.setFont (TabLogicTheme::uiFont (11.5f, true));
                    g.drawText (owner.keysLayers[static_cast<size_t> (i)].title, 26, y, 108, 34, juce::Justification::centredLeft, true);
                }
            }

            void resized() override
            {
                invBtn.setBounds (16, 46, 548, 26);
                learnNextBtn.setBounds (16, 80, 268, 30);
                learnPrevBtn.setBounds (296, 80, 268, 30);
                for (int i = 0; i < 4; ++i)
                {
                    const int y = 172 + i * 42;
                    minSliders[static_cast<size_t> (i)].setBounds (134, y, 130, 26);
                    maxSliders[static_cast<size_t> (i)].setBounds (270, y, 130, 26);
                    curveBoxes[static_cast<size_t> (i)].setBounds (410, y, 146, 26);
                }
            }
        };

        juce::DialogWindow::LaunchOptions o;
        o.dialogTitle = "Prosody Stage - Pedals & Footswitch Calibration";
        o.dialogBackgroundColour = TabLogicTheme::kForestBg;
        o.content.setOwned (new PedalCalibPanel (*this));
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    void setGlobalTranspose (int st)
    {
        globalTransposeSt = juce::jlimit (-6, 6, st);
        if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
            setlist[static_cast<size_t> (currentSongIdx)].transposeSt = globalTransposeSt;

        for (int i = 0; i < 4; ++i) syncKeysLayerToTrack (i);
        if (edit != nullptr)
            for (auto* t : TrackSendsState::getMusicalTracks (*edit))
                for (auto* c : t->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        wc->setPitchChange (static_cast<float> (globalTransposeSt));

        // Auto-shift Tonic Drone key together with Global Song Transpose!
        static const char* kKeys[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        int baseKeyIdx = 7;
        for (int k = 0; k < 12; ++k)
            if (currentSongKey.startsWithIgnoreCase (kKeys[k])) { baseKeyIdx = k; break; }
        const int shiftedKeyIdx = ((baseKeyIdx + globalTransposeSt) % 12 + 12) % 12;
        if (droneAutoFollowKey)
        {
            droneEngine.setKeyIndex (shiftedKeyIdx);
            updateDroneKeyStyles();
        }
        showLiveStatus ("Song Transpose: " + juce::String (globalTransposeSt > 0 ? "+" : "")
                        + juce::String (globalTransposeSt) + " st  (Keys + Drone -> " + kKeys[shiftedKeyIdx] + ")");
        pushRemoteStateSnapshot (true);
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
        hubBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        hubBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kAmberTape);
        hubBtn.setTooltip ("Open Prosody Stage Welcome Launcher (Setlist, Starters & Rig Readiness)");
        hubBtn.onClick = [this] { openWelcomeHub(); };
        addAndMakeVisible (hubBtn);

        playBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
    }

    void openAudioMidiSettings()
    {
        auto* comp = new juce::AudioDeviceSelectorComponent (
            engine.getDeviceManager().deviceManager, 0, 18, 2, 18, true, true, false, false);
        comp->setSize (560, 500);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (comp);
        o.dialogTitle = "Prosody Stage - Audio & MIDI Setup (Clarett 8PreX / Behringer 8-Ch)";
        o.dialogBackgroundColour = TabLogicTheme::kPanelBg;
        o.useNativeTitleBar = true;
        o.resizable = true;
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
                SetlistSong s;
                s.packageDir = dir;
                s.title = dir.getFileNameWithoutExtension().replaceCharacter ('_', ' ');
                ensureSongHasDefaultPatches (s);
                setlist.push_back (std::move (s));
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
        const int sw = juce::jlimit (90, 168, (r.getWidth() - (n - 1) * gap) / juce::jmax (1, n));
        for (int i = 0; i < n; ++i)
        {
            stemStrips[i]->setBounds (r.removeFromLeft (sw));
            r.removeFromLeft (gap);
        }
    }

    int getSetlistTotalContentHeight() const
    {
        int h = 0;
        for (int si = 0; si < static_cast<int> (setlist.size()); ++si)
        {
            h += 31;
            const auto& s = setlist[static_cast<size_t> (si)];
            if (si == currentSongIdx && s.patchesExpanded)
                h += static_cast<int> (s.patches.size()) * 25 + 3;
        }
        return h;
    }

    int getSetlistScrollMax() const
    {
        const int listTop = setlistBounds.getY() + 26;
        const int listBottom = setlistBounds.getBottom() - (showPerformMode ? 12 : 56);
        const int listH = juce::jmax (28, listBottom - listTop);
        return juce::jmax (0, getSetlistTotalContentHeight() - listH);
    }

    void ensureActiveSetlistRowVisible()
    {
        const int listTop = setlistBounds.getY() + 26;
        const int listBottom = setlistBounds.getBottom() - (showPerformMode ? 12 : 56);
        const int listH = juce::jmax (28, listBottom - listTop);
        const int maxScroll = juce::jmax (0, getSetlistTotalContentHeight() - listH);

        int y = 0;
        int activeTop = 0, activeBottom = 28;
        for (int si = 0; si < static_cast<int> (setlist.size()); ++si)
        {
            const int songY = y;
            y += 31;
            if (si == currentSongIdx)
            {
                const auto& s = setlist[static_cast<size_t> (si)];
                activeTop = songY;
                activeBottom = songY + 28;
                if (s.patchesExpanded)
                {
                    for (int pi = 0; pi < static_cast<int> (s.patches.size()); ++pi)
                    {
                        if (pi == s.activePatchIdx)
                        {
                            activeTop = (pi == 0) ? songY : y;
                            activeBottom = y + 22;
                        }
                        y += 25;
                    }
                    y += 3;
                }
            }
        }

        if (activeTop < setlistScrollOffset)
            setlistScrollOffset = activeTop;
        else if (activeBottom > setlistScrollOffset + listH)
            setlistScrollOffset = activeBottom - listH;

        setlistScrollOffset = juce::jlimit (0, maxScroll, setlistScrollOffset);
    }

    // =========================================================================
    // PANEL PAINTING
    // =========================================================================
    void paintSetlistAndDroneSidebar (juce::Graphics& g)
    {
        // ONE Unified MainStage Song + Patch Setlist Tree (scrollable + arrow-key navigable!)
        auto sb = setlistBounds.toFloat();
        TabLogicTheme::fillConsoleCard (g, sb, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (9.8f, true));
        g.drawText ("SETLIST  (SONGS & PATCHES)", setlistBounds.getX() + 10, setlistBounds.getY() + 6, 166, 14, juce::Justification::centredLeft);

        // Subtle Up/Down arrow navigation badge in the top-right of the Setlist header
        auto arrowBadge = juce::Rectangle<float> (static_cast<float> (setlistBounds.getRight() - 40),
                                                  static_cast<float> (setlistBounds.getY() + 6), 31.0f, 14.0f);
        g.setColour (TabLogicTheme::kPanelDark.brighter (0.06f));
        g.fillRoundedRectangle (arrowBadge, 3.5f);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (arrowBadge, 3.5f, 0.7f);
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.85f));
        g.setFont (TabLogicTheme::lcdFont (7.2f));
        g.drawText ("UP/DN", arrowBadge, juce::Justification::centred);

        const int listTop    = setlistBounds.getY() + 26;
        const int listBottom = setlistBounds.getBottom() - (showPerformMode ? 12 : 56);
        const int listH      = juce::jmax (28, listBottom - listTop);
        const int totalH     = getSetlistTotalContentHeight();
        const int maxScroll  = juce::jmax (0, totalH - listH);
        setlistScrollOffset  = juce::jlimit (0, maxScroll, setlistScrollOffset);

        const juce::Rectangle<int> listClip (setlistBounds.getX() + 4, listTop, setlistBounds.getWidth() - 8, listH);
        const int rightPad = (maxScroll > 0) ? 14 : 8;

        setlistTreeRows.clear();
        g.saveState();
        g.reduceClipRegion (listClip);

        int y = listTop - setlistScrollOffset;
        for (int si = 0; si < static_cast<int> (setlist.size()); ++si)
        {
            const auto& s = setlist[static_cast<size_t> (si)];
            const bool isCurSong = (si == currentSongIdx);
            const bool showPatches = (isCurSong && s.patchesExpanded);

            juce::Rectangle<int> songRow (setlistBounds.getX() + 8, y, setlistBounds.getWidth() - (8 + rightPad), 28);
            if (songRow.getBottom() > listTop && songRow.getY() < listBottom)
            {
                setlistTreeRows.push_back ({ true, si, -1, songRow.getIntersection (listClip) });

                g.setColour (isCurSong ? TabLogicTheme::kHeaderBg.brighter (0.14f) : TabLogicTheme::kPanelDark);
                g.fillRoundedRectangle (songRow.toFloat(), 5.0f);
                g.setColour (isCurSong ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge);
                g.drawRoundedRectangle (songRow.toFloat(), 5.0f, isCurSong ? 1.3f : 0.8f);

                // Crisp vector disclosure triangle (replaces literal '>' / 'v')
                g.setColour (isCurSong ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream.withAlpha (0.7f));
                const float triX = static_cast<float> (songRow.getX() + 9);
                const float triY = static_cast<float> (songRow.getY() + 8);
                juce::Path tri;
                if (showPatches)
                    tri.addTriangle (triX - 3.2f, triY - 2.0f, triX + 3.2f, triY - 2.0f, triX, triY + 2.6f);
                else
                    tri.addTriangle (triX - 2.0f, triY - 3.2f, triX + 2.6f, triY, triX - 2.0f, triY + 3.2f);
                g.fillPath (tri);

                g.setColour (isCurSong ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (9.8f, true));
                g.drawText (juce::String (si + 1) + ". " + s.title,
                            songRow.reduced (6, 1).withTrimmedLeft (10).withHeight (14), juce::Justification::centredLeft, true);
                g.setColour (TabLogicTheme::kMutedCream);
                g.setFont (TabLogicTheme::lcdFont (7.8f));
                const juce::String subTxt = juce::String (s.bpm, 0) + " BPM | " + s.key
                                            + ((! showPatches && ! s.patches.empty())
                                                   ? (" | " + juce::String (static_cast<int> (s.patches.size())) + "p")
                                                   : "");
                g.drawText (subTxt,
                            songRow.reduced (14, 1).withTrimmedTop (14), juce::Justification::centredLeft, true);
            }
            y += 31;

            // Show indented Patches/Presets directly underneath the active Song when expanded (click song again to compress!)
            if (showPatches)
            {
                for (int pi = 0; pi < static_cast<int> (s.patches.size()); ++pi)
                {
                    const bool isCurPatch = (pi == s.activePatchIdx);
                    juce::Rectangle<int> patchRow (setlistBounds.getX() + 18, y, setlistBounds.getWidth() - (18 + rightPad), 22);
                    if (patchRow.getBottom() > listTop && patchRow.getY() < listBottom)
                    {
                        setlistTreeRows.push_back ({ false, si, pi, patchRow.getIntersection (listClip) });

                        g.setColour (isCurPatch ? juce::Colour (0xff275d73).darker (0.12f) : TabLogicTheme::kPanelDark.darker (0.10f));
                        g.fillRoundedRectangle (patchRow.toFloat(), 4.0f);
                        if (isCurPatch)
                        {
                            g.setColour (juce::Colour (0xff5cd4f2));
                            g.fillRoundedRectangle (static_cast<float> (patchRow.getX()),
                                                    static_cast<float> (patchRow.getY() + 2), 3.2f,
                                                    static_cast<float> (patchRow.getHeight() - 4), 1.6f);
                        }
                        g.setColour (isCurPatch ? juce::Colour (0xff5cd4f2) : TabLogicTheme::kWalnutEdge.withAlpha (0.65f));
                        g.drawRoundedRectangle (patchRow.toFloat(), 4.0f, isCurPatch ? 1.3f : 0.7f);

                        g.setColour (isCurPatch ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream);
                        g.setFont (TabLogicTheme::uiFont (9.2f, isCurPatch));
                        g.drawText (s.patches[static_cast<size_t> (pi)].name,
                                    patchRow.withTrimmedLeft (8).withTrimmedRight (6), juce::Justification::centredLeft, true);
                    }
                    y += 25;
                }
                y += 3;
            }
        }
        // Drag-to-reorder insertion indicator line inside Setlist sidebar
        if (dragSetlistActive && draggedSetlistSongIdx >= 0)
        {
            g.setColour (TabLogicTheme::kAmberTape);
            g.fillRect (setlistBounds.getX() + 10, juce::jlimit (listTop, listBottom - 2, dragSetlistCurY),
                        setlistBounds.getWidth() - 20, 2);
        }
        g.restoreState();

        // Sleek scrollbar thumb when the Setlist overflows
        if (maxScroll > 0 && totalH > 0)
        {
            const float trackX = static_cast<float> (setlistBounds.getRight() - 9);
            const float thumbH = juce::jmax (18.0f, static_cast<float> (listH) * static_cast<float> (listH) / static_cast<float> (totalH));
            const float thumbY = static_cast<float> (listTop)
                                 + (static_cast<float> (setlistScrollOffset) / static_cast<float> (maxScroll)) * (static_cast<float> (listH) - thumbH);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.45f));
            g.fillRoundedRectangle (trackX, static_cast<float> (listTop), 3.0f, static_cast<float> (listH), 1.5f);
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.78f));
            g.fillRoundedRectangle (trackX, thumbY, 3.0f, thumbH, 1.5f);
        }
        TabLogicTheme::drawConsoleCardFrame (g, sb, 8.0f);

        // Tonic Drone Pad with live Fade-In/Out & Dual-Layer Blend status readout
        auto db = droneBounds.toFloat();
        TabLogicTheme::fillConsoleCard (g, db, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (9.6f, true));
        g.drawText ("TONIC DRONE", droneBounds.getX() + 10, droneBounds.getY() + 9, 108, 14, juce::Justification::centredLeft);

        juce::String dSub = "IN " + juce::String (droneEngine.getFadeInSeconds(), 1)
                          + "s  |  OUT " + juce::String (droneEngine.getFadeOutSeconds(), 1) + "s";
        if (droneEngine.getLayerBOptionIndex() >= 0)
            dSub += "  |  +B " + juce::String (juce::roundToInt (droneEngine.getLayerBBlend() * 100.0f)) + "%";
        g.setColour (droneEngine.isEnabled() ? juce::Colour (0xff5cd4f2) : TabLogicTheme::kMutedCream.withAlpha (0.72f));
        g.setFont (TabLogicTheme::lcdFont (7.6f));
        g.drawText (dSub, droneBounds.getX() + 10, droneBounds.getY() + 27, droneBounds.getWidth() - 20, 12, juce::Justification::centredLeft, true);

        TabLogicTheme::drawConsoleCardFrame (g, db, 8.0f);
    }

    void paintTracksStripPanel (juce::Graphics& g)
    {
        auto b = tracksPanelBounds.toFloat();
        TabLogicTheme::fillConsoleCard (g, b, 8.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (9.4f, true));
        g.drawText ("TRACKS & CLICK",
                    tracksPanelBounds.getX() + 10, tracksPanelBounds.getY() + 9, 130, 16, juce::Justification::centredLeft);

        sectionPadRects.clear();
        if (! markers.empty() && ! sectionPadsBounds.isEmpty())
        {
            auto r = sectionPadsBounds;
            const int n = static_cast<int> (markers.size());
            const int gap = 7;
            const int pw = juce::jmax (70, (r.getWidth() - (n - 1) * gap) / n);
            for (int i = 0; i < n; ++i)
            {
                auto pr = r.removeFromLeft (pw); r.removeFromLeft (gap);
                sectionPadRects.push_back (pr);
                const auto& mk = markers[static_cast<size_t> (i)];
                const auto col = ArrangementMarkers::colourFromHex (mk.colourHex);
                const bool isAct = (i == activeSectionIdx);
                const bool isQ   = (i == queuedSectionIdx);

                juce::ColourGradient pg (col.darker (isAct ? 0.16f : 0.65f), static_cast<float> (pr.getX()), static_cast<float> (pr.getY()),
                                         col.darker (isAct ? 0.45f : 0.82f), static_cast<float> (pr.getX()), static_cast<float> (pr.getBottom()), false);
                g.setGradientFill (pg);
                g.fillRoundedRectangle (pr.toFloat(), 5.0f);
                g.setColour (isQ ? TabLogicTheme::kAmberTape : col);
                g.fillRoundedRectangle (pr.toFloat().withHeight (3.5f), 2.0f);
                g.setColour (isQ ? TabLogicTheme::kAmberTape : (isAct ? TabLogicTheme::kCreamText : col.withAlpha (0.65f)));
                g.drawRoundedRectangle (pr.toFloat().reduced (0.5f), 5.0f, (isAct || isQ) ? 1.8f : 0.9f);

                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (11.2f, true));
                g.drawText (mk.name.toUpperCase(), pr.reduced (4, 4).withHeight (17), juce::Justification::centred, true);
                g.setColour (isQ ? TabLogicTheme::kAmberTape : TabLogicTheme::kCreamText.withAlpha (0.72f));
                g.setFont (TabLogicTheme::lcdFont (8.2f));
                g.drawText (isQ ? "QUEUED BAR 1" : ("Bar " + juce::String (mk.bar)), pr.reduced (4, 2).withTrimmedTop (21), juce::Justification::centred);
            }
        }
        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void paintAbletonStackPanel (juce::Graphics& g)
    {
        auto b = abletonStackBounds.toFloat();
        TabLogicTheme::fillConsoleCard (g, b, 8.0f);

        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (10.2f, true));
        g.drawText ("STAGE KEYS STACK  &  NORD SCENES",
                    abletonStackBounds.getX() + 10, abletonStackBounds.getY() + 10, 240, 18, juce::Justification::centredLeft);

        // Sleek draggable resize grip below the 88-key MainStage keyboard editor!
        if (! kbResizeBarBounds.isEmpty())
        {
            const float cy = kbResizeBarBounds.toFloat().getCentreY();
            const float cx = kbResizeBarBounds.toFloat().getCentreX();
            g.setColour (draggingKbResize ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutRail.brighter (0.15f));
            g.drawHorizontalLine (static_cast<int> (cy), static_cast<float> (kbResizeBarBounds.getX() + 12),
                                  static_cast<float> (kbResizeBarBounds.getRight() - 12));
            g.setColour (draggingKbResize ? TabLogicTheme::kLcdText : TabLogicTheme::kAmberTape.withAlpha (0.75f));
            for (int d = -2; d <= 2; ++d)
                g.fillEllipse (cx + static_cast<float> (d) * 7.0f - 1.4f, cy - 1.4f, 2.8f, 2.8f);
        }

        if (! macroRowBounds.isEmpty())
        {
            g.setColour (juce::Colour (0xff121715));
            g.fillRoundedRectangle (macroRowBounds.toFloat(), 5.5f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.70f));
            g.drawRoundedRectangle (macroRowBounds.toFloat(), 5.5f, 0.9f);
        }

        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 4; ++i)
        {
            const auto& L = keysLayers[static_cast<size_t> (i)];
            auto rb = L.rowBounds.toFloat();
            const bool on = L.enableBtn.getToggleState();

            juce::ColourGradient rowGrad ((on ? TabLogicTheme::kHeaderBg : TabLogicTheme::kPanelDark).brighter (0.04f), rb.getX(), rb.getY(),
                                          (on ? TabLogicTheme::kPanelBg : TabLogicTheme::kForestBg).darker (0.04f),   rb.getX(), rb.getBottom(), false);
            g.setGradientFill (rowGrad);
            g.fillRoundedRectangle (rb, 5.5f);
            g.setColour (on ? L.accent : L.accent.withAlpha (0.30f));
            g.fillRoundedRectangle (rb.withWidth (4.0f), 2.0f);
            g.setColour (on ? L.accent.withAlpha (0.62f) : TabLogicTheme::kWalnutEdge.withAlpha (0.72f));
            g.drawRoundedRectangle (rb.reduced (0.5f), 5.5f, 1.0f);

            // Bitwig-style Animated Modulation Ring glow on Layer Row when driven by MIDI/Pedal!
            if (L.lastModMs > 0.0 && (nowMs - L.lastModMs) < 900.0)
            {
                const float ma = static_cast<float> (1.0 - (nowMs - L.lastModMs) / 900.0);
                g.setColour (L.accent.brighter (0.38f).withAlpha (ma * 0.85f));
                g.drawRoundedRectangle (rb.expanded (0.5f), 6.0f, 2.0f);
            }

            g.setColour (on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.55f));
            g.setFont (TabLogicTheme::uiFont (10.0f, true));
            g.drawText (L.title, L.rowBounds.getX() + 74, L.rowBounds.getY(), 84, L.rowBounds.getHeight(),
                        juce::Justification::centredLeft, true);

            // Live crisp dB badge tucked quietly above-right of the slider thumb when hovered or active
            if (L.volSlider.getWidth() >= 60)
            {
                const double dbVal = L.volSlider.getValue();
                const juce::String dbTxt = (dbVal <= -59.5) ? "-inf"
                                           : ((dbVal > 0.05 ? "+" : "") + juce::String (dbVal, 1) + "dB");
                g.setColour (on ? TabLogicTheme::kAmberCenter.withAlpha (0.78f) : TabLogicTheme::kMutedCream.withAlpha (0.35f));
                g.setFont (TabLogicTheme::lcdFont (7.6f));
                g.drawText (dbTxt, L.volSlider.getX(), L.rowBounds.getY() + 1, L.volSlider.getWidth(), 10,
                            juce::Justification::centredRight, false);
            }

            // Instrument Plugin Thumbnail / Picture Badge on the right of each channel!
            if (! L.iconBounds.isEmpty())
            {
                auto ib = L.iconBounds.toFloat();
                g.setColour (juce::Colour (0xff101513));
                g.fillRoundedRectangle (ib, 4.0f);
                if (L.pluginThumb.isValid())
                {
                    g.drawImageWithin (L.pluginThumb, L.iconBounds.getX() + 1, L.iconBounds.getY() + 1,
                                       L.iconBounds.getWidth() - 2, L.iconBounds.getHeight() - 2,
                                       juce::RectanglePlacement::fillDestination);
                }
                else
                {
                    // Tailored hardware instrument icon (Keys / Pad Wave / Synth Saw / Sub Cone)
                    const auto ic = on ? L.accent : TabLogicTheme::kMutedCream.withAlpha (0.45f);
                    const auto low = L.loadedInstrumentName.toLowerCase();
                    if (i == 0 || low.contains ("piano") || low.contains ("keyscape") || low.contains ("rhodes"))
                    {
                        auto kb = ib.reduced (4.0f, 5.0f);
                        g.setColour (ic.withAlpha (0.90f));
                        g.fillRoundedRectangle (kb, 1.5f);
                        g.setColour (juce::Colour (0xff101513));
                        for (int k = 1; k < 5; ++k)
                            g.drawVerticalLine (static_cast<int> (kb.getX() + kb.getWidth() * static_cast<float> (k) / 5.0f), kb.getY(), kb.getBottom());
                        for (int k : { 0, 1, 3 })
                            g.fillRect (kb.getX() + kb.getWidth() * (static_cast<float> (k) + 0.65f) / 5.0f, kb.getY(), kb.getWidth() * 0.13f, kb.getHeight() * 0.58f);
                    }
                    else if (i == 1 || low.contains ("pad") || low.contains ("string") || low.contains ("omni"))
                    {
                        juce::Path w;
                        w.startNewSubPath (ib.getX() + 4.0f, ib.getCentreY() + 4.0f);
                        w.cubicTo (ib.getX() + 11.0f, ib.getY() + 3.0f, ib.getRight() - 11.0f, ib.getBottom() - 3.0f, ib.getRight() - 4.0f, ib.getCentreY() - 3.0f);
                        g.setColour (ic);
                        g.strokePath (w, juce::PathStrokeType (1.8f));
                    }
                    else if (i == 2 || low.contains ("synth") || low.contains ("lead") || low.contains ("prophet"))
                    {
                        juce::Path s;
                        s.startNewSubPath (ib.getX() + 4.0f, ib.getCentreY() + 4.0f);
                        s.lineTo (ib.getX() + 12.0f, ib.getCentreY() - 5.0f);
                        s.lineTo (ib.getX() + 12.0f, ib.getCentreY() + 4.0f);
                        s.lineTo (ib.getX() + 21.0f, ib.getCentreY() - 5.0f);
                        s.lineTo (ib.getX() + 21.0f, ib.getCentreY() + 4.0f);
                        s.lineTo (ib.getRight() - 4.0f, ib.getCentreY() - 4.0f);
                        g.setColour (ic);
                        g.strokePath (s, juce::PathStrokeType (1.6f));
                    }
                    else
                    {
                        const float r = juce::jmin (ib.getWidth(), ib.getHeight()) * 0.34f;
                        g.setColour (ic);
                        g.drawEllipse (ib.getCentreX() - r, ib.getCentreY() - r, r * 2.0f, r * 2.0f, 1.6f);
                        g.fillEllipse (ib.getCentreX() - r * 0.36f, ib.getCentreY() - r * 0.36f, r * 0.72f, r * 0.72f);
                    }
                }
                g.setColour (L.loadedInstrumentName.isNotEmpty() ? L.accent.withAlpha (0.85f) : TabLogicTheme::kWalnutEdge);
                g.drawRoundedRectangle (ib.reduced (0.5f), 4.0f, 1.0f);
            }
        }
        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void paintNordFxRackPanel (juce::Graphics& g)
    {
        auto b = nordFxBounds.toFloat();
        TabLogicTheme::fillConsoleCard (g, b, 8.0f);
        juce::ColourGradient redTrim (juce::Colour (0xffd64a3e), b.getX(), b.getY(),
                                      juce::Colour (0xff962b22), b.getX(), b.getY() + 5.0f, false);
        g.setGradientFill (redTrim);
        g.fillRoundedRectangle (b.withHeight (5.0f), 2.5f);

        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (10.2f, true));
        g.drawText ("NORD FX RACK  (BUILT-IN + MY PLUGINS)",
                    nordFxBounds.getX() + 12, nordFxBounds.getY() + 10, 310, 18, juce::Justification::centredLeft);

        static const char* kModTitles[6] = { "MODULATION", "AMP / DRIVE", "STAGE EQ", "DELAY", "REVERB", "COMPRESSOR" };
        static const juce::uint32 kModCols[6] = { 0xff46b5d8, 0xffd96357, 0xffcfac77, 0xff46c77c, 0xffb56ef5, 0xffe5c14b };

        for (int i = 0; i < 6; ++i)
        {
            auto mr = nordModRects[static_cast<size_t> (i)].toFloat();
            const bool on = fxOnBtns[static_cast<size_t> (i)].getToggleState();
            const auto ac = juce::Colour (kModCols[i]);
            juce::ColourGradient modGrad ((on ? TabLogicTheme::kHeaderBg : TabLogicTheme::kPanelDark).brighter (0.04f), mr.getX(), mr.getY(),
                                          (on ? TabLogicTheme::kPanelDark : TabLogicTheme::kForestBg).darker (0.06f),  mr.getX(), mr.getBottom(), false);
            g.setGradientFill (modGrad);
            g.fillRoundedRectangle (mr, 6.0f);

            g.setColour (on ? ac : ac.withAlpha (0.25f));
            g.fillRoundedRectangle (mr.withHeight (3.0f), 1.5f);
            g.setColour (on ? ac.withAlpha (0.55f) : TabLogicTheme::kWalnutEdge.withAlpha (0.65f));
            g.drawRoundedRectangle (mr.reduced (0.5f), 6.0f, 1.0f);

            g.setColour (on ? ac : TabLogicTheme::kMutedCream.withAlpha (0.25f));
            g.fillEllipse (mr.getX() + 8.0f, mr.getY() + 11.0f, 6.0f, 6.0f);
            g.setColour (on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.55f));
            g.setFont (TabLogicTheme::uiFont (9.2f, true));
            g.drawText (kModTitles[i], static_cast<int> (mr.getX()) + 18, static_cast<int> (mr.getY()) + 6,
                        static_cast<int> (mr.getWidth()) - 88, 16, juce::Justification::centredLeft, true);
        }
        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void timerCallback() override
    {
        // 0. Smooth Patch Remain (Audio Tail Spillover) smooth 2.5s decay for outgoing layers
        for (int li = 0; li < 4; ++li)
        {
            auto& rem = patchSpilloverRemainSec[static_cast<size_t> (li)];
            if (rem > 0.0f)
            {
                rem = juce::jmax (0.0f, rem - (1.0f / 20.0f));
                if (auto* tr = keysLayerTracks[static_cast<size_t> (li)])
                    if (auto* vp = tr->getVolumePlugin())
                    {
                        // Hold tail at full level for first 0.6s, then smoothly fade over remaining 1.9s
                        const float fadeFrac = (rem >= 1.9f) ? 1.0f : (rem / 1.9f);
                        const float startDb = patchSpilloverStartDb[static_cast<size_t> (li)];
                        const float targetDb = juce::jmin (patchSpilloverTargetDb[static_cast<size_t> (li)], -60.0f);
                        const float curDb = (rem <= 0.001f)
                            ? static_cast<float> (keysLayers[static_cast<size_t> (li)].volSlider.getValue())
                            : (targetDb + (startDb - targetDb) * fadeFrac);
                        vp->setVolumeDb (curDb);
                    }
            }
        }

        // 0b. Auto-fade live OLED toast banner + USB MIDI Auto-Reconnect Watchdog (~every 1.2s)
        if (liveStatusTicks > 0 && --liveStatusTicks == 0)
        {
            liveStatusMsg.clear();
            repaint (stageLcdBounds);
        }
        if (++midiWatchdogTicks >= 24)
        {
            midiWatchdogTicks = 0;
            pollUsbMidiReconnect();
        }

        // 1. Drain Ableton-style StageMidiMapper hardware MIDI Learn & CC mappings!
        StageMidiMapper::instance().drainEvents (
            [this] (const StageMidiMapping& m, float norm)
            {
                applyMappedMidiTarget (m, norm);
                if (hwControllerView != nullptr) hwControllerView->notifyLiveCc (m.ccNumber, norm);
            },
            [this] (const StageMidiMapping& m)
            {
                if (hwControllerView != nullptr) hwControllerView->notifyLiveCc (m.ccNumber, 1.0f);
                if (midiMapOverlay) midiMapOverlay->repaint();
                repaint();
            });
        if (midiMapOverlay != nullptr && midiMapOverlay->isVisible())
            midiMapOverlay->repaint();

        // Also drain legacy LiveHardwareCcBus if any plugin forwarded directly
        auto& ccBus = LiveHardwareCcBus::instance();
        const uint32_t mMask = ccBus.macroDirtyMask.exchange (0, std::memory_order_relaxed);
        for (int i = 0; i < 8; ++i)
            if ((mMask & (1u << i)) != 0)
                macroKnobs[static_cast<size_t> (i)]->setValue (ccBus.macroValues[static_cast<size_t> (i)].load (std::memory_order_relaxed), true);

        const uint32_t lMask = ccBus.layerDirtyMask.exchange (0, std::memory_order_relaxed);
        for (int i = 0; i < 4; ++i)
            if ((lMask & (1u << i)) != 0)
            {
                const float norm = ccBus.layerValues[static_cast<size_t> (i)].load (std::memory_order_relaxed);
                keysLayers[static_cast<size_t> (i)].volSlider.setValue (-60.0 + norm * 66.0, juce::sendNotificationSync);
            }

        // 1.4. Physical Expression Pedal (CC11) -> sweep Drone Filter & pulse Bitwig parameter rings when any enabled layer uses P+DRN!
        {
            auto& trk = LiveMidiActivityTracker::instance();
            const uint32_t eSer = trk.exprSerial.load (std::memory_order_relaxed);
            if (eSer != lastSeenExprSerial)
            {
                lastSeenExprSerial = eSer;
                const int ccVal = trk.lastExpressionCc.load (std::memory_order_relaxed);
                if (ccVal >= 0)
                {
                    const float norm = static_cast<float> (ccVal) / 127.0f;
                    bool driveDrone = false;
                    for (int i = 0; i < 4; ++i)
                    {
                        if (keysLayers[static_cast<size_t> (i)].enableBtn.getToggleState() && keysLayers[static_cast<size_t> (i)].exprMode > 0)
                            keysLayers[static_cast<size_t> (i)].lastModMs = juce::Time::getMillisecondCounterHiRes();
                        if (keysLayers[static_cast<size_t> (i)].enableBtn.getToggleState() && keysLayers[static_cast<size_t> (i)].exprMode == 3)
                            driveDrone = true;
                    }
                    if (driveDrone && droneFilterKnob != nullptr)
                    {
                        droneFilterKnob->setValue (norm, true);
                        droneFilterKnob->pulseActivity (juce::Colour (0xff9b66e0));
                    }
                }
            }
        }

        // Smoothly repaint any active Bitwig modulation halos on knobs + crisp TAP button flash decay
        if (tapFlashMs > 0.0 && (juce::Time::getMillisecondCounterHiRes() - tapFlashMs) >= 160.0)
        {
            tapFlashMs = -1.0;
            tapTempoBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            tapTempoBtn.setColour (juce::TextButton::textColourOffId, TabLogicTheme::kAmberTape);
        }
        auto tickKnob = [] (std::unique_ptr<NordRotaryKnob>& k) { if (k != nullptr && k->isModHaloActive()) k->repaint(); };
        for (auto& mk : macroKnobs) tickKnob (mk);
        tickKnob (droneFilterKnob); tickKnob (droneVolKnob);
        tickKnob (fxModRateK); tickKnob (fxModDepthK); tickKnob (fxDriveAmtK); tickKnob (fxToneTiltK);
        tickKnob (fxEqLowK); tickKnob (fxEqMidK); tickKnob (fxEqHighK);
        tickKnob (fxDelayFdbkK); tickKnob (fxDelayLoPassK); tickKnob (fxDelayMixK);
        tickKnob (fxRevDecayK); tickKnob (fxRevHighCutK); tickKnob (fxRevMixK); tickKnob (fxCompAmtK);

        // 1.5. Nord-Style "Learn Split" listener (right-click a layer row -> play Lowest then Highest key on Roland!)
        if (learnSplitLayerIdx >= 0 && learnSplitLayerIdx < 4)
        {
            auto& trk = LiveMidiActivityTracker::instance();
            const uint32_t ser = trk.noteSerial.load (std::memory_order_relaxed);
            if (ser != lastLearnedNoteSerial)
            {
                lastLearnedNoteSerial = ser;
                const int played = juce::jlimit (21, 108, trk.lastNote.load (std::memory_order_relaxed));
                if (learnSplitStep == 0)
                {
                    learnSplitFirstNote = played;
                    learnSplitStep = 1;
                }
                else
                {
                    const int lo = juce::jmin (learnSplitFirstNote, played);
                    const int hi = juce::jmax (learnSplitFirstNote, played);
                    auto& z = keyZoneMap.zones[static_cast<size_t> (learnSplitLayerIdx)];
                    z.lowNote = lo;
                    z.highNote = hi;
                    auto& L = keysLayers[static_cast<size_t> (learnSplitLayerIdx)];
                    L.lowNote = lo; L.highNote = hi;
                    syncKeysLayerToTrack (learnSplitLayerIdx);
                    learnSplitLayerIdx = -1;
                    learnSplitStep = 0;
                    keyZoneMap.repaint();
                }
                repaint (stageLcdBounds);
            }
        }

        // 1.75. Smooth S-curve Backing Track Fade Out / Fade In (Live Keys & Drone stay untouched!)
        if (trackFadeActive && ! stemStrips.isEmpty())
        {
            const double elapsedSec = (juce::Time::getMillisecondCounterHiRes() - trackFadeStartMs) * 0.001;
            const double dur = juce::jmax (0.15, trackFadeDurationSec);
            const double t = juce::jlimit (0.0, 1.0, elapsedSec / dur);
            // Cosine S-curve for buttery musical fades
            const double ease = 0.5 - 0.5 * std::cos (t * juce::MathConstants<double>::pi);

            for (int i = 0; i < stemStrips.size(); ++i)
            {
                const float fromDb = (i < static_cast<int> (trackFadeStartDb.size())) ? trackFadeStartDb[static_cast<size_t> (i)] : 0.0f;
                const float toDb   = trackFadeToSilence ? -60.0f
                                                        : ((i < static_cast<int> (trackFadeSavedDb.size())) ? trackFadeSavedDb[static_cast<size_t> (i)] : 0.0f);
                const float curDb  = fromDb + static_cast<float> (ease) * (toDb - fromDb);
                stemStrips[i]->fader.setValue (static_cast<double> (curDb), juce::dontSendNotification);
                if (stemStrips[i]->track != nullptr)
                    if (auto* vp = stemStrips[i]->track->getVolumePlugin())
                        vp->setVolumeDb (curDb);
            }

            if (t >= 1.0)
            {
                trackFadeActive = false;
                tracksFadedOut = trackFadeToSilence;
                updateFadeTracksButtonLabel();
            }
        }

        // 2. Quantized Bar-1 Section Jump & Active Section Tracking
        if (edit != nullptr)
        {
            auto& tr = edit->getTransport();
            if (tr.isPlaying())
            {
                const double curBeat = edit->tempoSequence.toBeats (tr.getPosition()).inBeats();
                const int curBar = static_cast<int> (std::floor (curBeat / 4.0)) + 1;
                if (queuedSectionIdx >= 0 && curBar != lastTrackedBar && lastTrackedBar > 0)
                    jumpToSectionNow (queuedSectionIdx);
                else
                    for (int i = static_cast<int> (markers.size()); --i >= 0;)
                        if (curBar >= markers[static_cast<size_t> (i)].bar) { activeSectionIdx = i; break; }
                lastTrackedBar = curBar;
            }
            else lastTrackedBar = -1;
        }

        // 3. Push live snapshot to Bluetooth BLE & Wi-Fi Tablet Remote servers!
        pushRemoteStateSnapshot (false);

        repaint (stageLcdBounds);
        if (showTracksSection) repaint (sectionPadsBounds);
        keyZoneMap.repaint();
    }

    TabLogicLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 480 };
    te::Engine engine { "TabLogicLive", std::make_unique<TabLogicUIBehaviour>(), nullptr };
    std::unique_ptr<te::Edit> edit;
    LiveAmbientDroneEngine droneEngine;
    LiveTabletRemoteServer tabletRemote;
    bool patchRemainEnabled = true;
    std::array<float, 4> patchSpilloverRemainSec { 0.0f, 0.0f, 0.0f, 0.0f };
    std::array<float, 4> patchSpilloverStartDb   { 0.0f, 0.0f, 0.0f, 0.0f };
    std::array<float, 4> patchSpilloverTargetDb  { -60.0f, -60.0f, -60.0f, -60.0f };
    LiveBluetoothRemote    bleRemote;
    float                  remoteMasterVolDb = 0.0f;
    bool                   remoteMasterMuted = false;

    // Header
    juce::TextButton hubBtn          { "Hub" };
    juce::TextButton playBtn         { "PLAY" };
    juce::TextButton stopBtn         { "STOP" };
    juce::TextButton prevSongBtn     { "<" };
    juce::TextButton nextSongBtn     { ">" };
    juce::TextButton tracksToggleBtn { "Tracks" };
    juce::TextButton liveMixerBtn    { "Mixer" };
    juce::TextButton performModeBtn  { "Perform" };
    juce::ComboBox   controllerBox;
    juce::TextButton hwViewBtn       { "Rig View" };
    juce::TextButton ctrlInfoBtn     { "MIDI Map" };
    std::unique_ptr<juce::DocumentWindow> hwControllerWindow;
    juce::Component::SafePointer<LiveHardwareControllerMapView> hwControllerView;
    TabLogicRightClickButton clickBtn { "Click" };
    ProsodyVolumeSlider clickVolSlider;
    juce::Label clickVolLabel;
public:
    void showLiveStatus (const juce::String& msg, int holdTicks = 120)
    {
        liveStatusMsg = msg;
        liveStatusTicks = holdTicks;
        repaint();
    }

    void setPerformModeForAudit (bool on)
    {
        performModeBtn.setToggleState (on, juce::sendNotificationSync);
    }

    void setMixEqDrawerForAudit (bool on)
    {
        liveMixerBtn.setToggleState (on, juce::sendNotificationSync);
    }

    void requestCloseWithSavePrompt (std::function<void()> onConfirmQuit)
    {
        const auto cmdLine = juce::JUCEApplicationBase::getCommandLineParameters();
        if (cmdLine.contains ("--self-test") || cmdLine.contains ("--render-audit"))
        {
            if (onConfirmQuit) onConfirmQuit();
            return;
        }
        if (stageQuitPromptOpen)
            return;
        stageQuitPromptOpen = true;

        auto opts = juce::MessageBoxOptions()
                        .withIconType (juce::MessageBoxIconType::QuestionIcon)
                        .withTitle ("Close Prosody Stage?")
                        .withMessage ("Do you want to save your Stage Setlist, Patches & Rig settings before closing?")
                        .withButton ("Save & Close", 1)
                        .withButton ("Don't Save", 2)
                        .withButton ("Cancel", 0)
                        .withAssociatedComponent (this);

        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        juce::AlertWindow::showAsync (opts, [safeThis, onConfirmQuit] (int res)
        {
            if (safeThis != nullptr)
                safeThis->stageQuitPromptOpen = false;

            if (res == 1)
            {
                if (safeThis != nullptr)
                    safeThis->saveAutoRigState();
                if (onConfirmQuit) onConfirmQuit();
            }
            else if (res == 2)
            {
                if (onConfirmQuit) onConfirmQuit();
            }
        });
    }

    void setStageLocked (bool locked)
    {
        stageLocked = locked;
        stageLockBtn.setToggleState (locked, juce::dontSendNotification);
        stageLockBtn.setButtonText (locked ? "LOCKED" : "Lock");
        showLiveStatus (locked ? "LIVE STAGE LOCK ON (destructive edits blocked; Cmd+L to unlock)"
                               : "Stage unlocked for editing", locked ? 160 : 90);
    }

    bool isStageLocked() const noexcept { return stageLocked; }

private:
    void saveRollingBackupOnShutdown()
    {
        const auto cmdLine = juce::JUCEApplicationBase::getCommandLineParameters();
        if (cmdLine.contains ("--render-audit") || cmdLine.contains ("--self-test") || setlist.empty())
            return;
        auto xml = std::make_unique<juce::XmlElement> ("ProsodyStageSetlist");
        for (const auto& s : setlist)
        {
            auto* sg = xml->createNewChildElement ("Song");
            sg->setAttribute ("title", s.title);
            sg->setAttribute ("bpm", s.bpm);
            sg->setAttribute ("key", s.key);
            sg->setAttribute ("activePatch", s.activePatchIdx);
            sg->setAttribute ("mdNotes", s.mdNotes);
        }
        StageLibraryVault::saveRollingSetlistBackup (*xml, "AutoSaveSetlist", 10);
    }

    void pollUsbMidiReconnect()
    {
        auto& dm = engine.getDeviceManager().deviceManager;
        const auto avail = juce::MidiInput::getAvailableDevices();
        juce::StringArray curIds;
        for (const auto& d : avail)
        {
            curIds.add (d.identifier);
            if (! knownMidiInputIds.isEmpty() && ! knownMidiInputIds.contains (d.identifier))
            {
                dm.setMidiInputDeviceEnabled (d.identifier, true);
                showLiveStatus ("Auto-Reconnected MIDI: " + d.name, 140);
                pushHardwareMidiFeedback();
            }
            else if (! dm.isMidiInputDeviceEnabled (d.identifier))
            {
                dm.setMidiInputDeviceEnabled (d.identifier, true);
            }
        }
        knownMidiInputIds = curIds;
    }

    void exportPortableSundayBundle()
    {
        auto defaultDir = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                              .getChildFile ("Sunday_Stage_Bundle_" + juce::Time::getCurrentTime().formatted ("%Y%m%d"));
        bundleFileChooser = std::make_unique<juce::FileChooser> ("Export Portable Sunday Stage Bundle", defaultDir);
        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        bundleFileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectDirectories,
            [safeThis] (const juce::FileChooser& fc)
            {
                if (safeThis == nullptr) return;
                auto dest = fc.getResult();
                if (dest == juce::File()) return;
                storeCurrentSceneIfValid (safeThis);
                auto xml = std::make_unique<juce::XmlElement> ("ProsodyStageSetlist");
                std::vector<StageLibraryVault::SavedSongRecord> recs;
                for (const auto& s : safeThis->setlist)
                {
                    auto* sg = xml->createNewChildElement ("Song");
                    sg->setAttribute ("title", s.title);
                    sg->setAttribute ("bpm", s.bpm);
                    sg->setAttribute ("key", s.key);
                    sg->setAttribute ("activePatch", s.activePatchIdx);
                    sg->setAttribute ("mdNotes", s.mdNotes);
                    StageLibraryVault::SavedSongRecord r;
                    r.title = s.title; r.bpm = s.bpm; r.key = s.key; r.mdNotes = s.mdNotes;
                    for (const auto& p : s.patches)
                    {
                        StageLibraryVault::SavedPatchRecord pr;
                        pr.name = p.name; pr.sceneA = p.sceneA; pr.sceneB = p.sceneB;
                        pr.sceneMode = p.sceneMode; pr.droneKey = p.droneKey;
                        r.patches.push_back (pr);
                    }
                    recs.push_back (std::move (r));
                }
                StageLibraryVault::saveRollingSetlistBackup (*xml, "SundaySetlist");
                juce::String sum;
                StageLibraryVault::exportSundaySetlistBundle (*xml, recs, dest, "Sunday Live Setlist", &sum);
                safeThis->liveStatusMsg = sum;
                safeThis->repaint();
                dest.revealToUser();
            });
    }

    static void storeCurrentSceneIfValid (juce::Component::SafePointer<LivePerformanceComponent> safe)
    {
        if (safe != nullptr) safe->storeCurrentScene();
    }

    juce::TextButton stageLockBtn    { "Lock" };
    juce::TextButton stageMoreBtn    { "Menu" };
    bool stageLocked = false;
    int midiWatchdogTicks = 0;
    juce::StringArray knownMidiInputIds;
    juce::String liveStatusMsg;
    int liveStatusTicks = 0;
    std::unique_ptr<juce::FileChooser> bundleFileChooser;
    juce::TextButton clickIemBtn     { "FOH 1-2" };
    juce::TextButton loadTracksBtn   { "+ Load Tracks" };
    juce::TextButton autoSectionsBtn { "Auto-Sections" };
    TabLogicRightClickButton fadeTracksBtn { "Fade Out (3s)" };
    juce::TextButton tracksMixEqBtn  { "Mix & EQ" };
    juce::TextButton loopSectionBtn  { "Loop Sec" };
    juce::TextButton tapTempoBtn     { "TAP" };
    juce::TextButton trDownBtn       { "-st" };
    juce::TextButton trUpBtn         { "+st" };
    juce::TextButton panicBtn        { "PANIC" };
    juce::TextButton audioSetupBtn   { "Audio" };
    juce::Rectangle<int> stageLcdBounds;
    bool showTracksSection = false; // Collapsed by default for a clean, spacious Keys + FX Stage console!
    bool showDeepMixer = false;
    bool showPerformMode = false;
    bool clickToIem34 = false;
    int  stemsOutPair = 0; // 0=FOH 1-2, 1=Out 3-4, 2=Out 5-6
    bool trackFadeActive = false;
    bool trackFadeToSilence = true;
    bool tracksFadedOut = false;
    double trackFadeDurationSec = 3.0;
    double trackFadeStartMs = 0.0;
    std::vector<float> trackFadeSavedDb;
    std::vector<float> trackFadeStartDb;
    std::unique_ptr<juce::FileChooser> tracksChooser;
    std::unique_ptr<juce::XmlElement> pendingRestoredPluginsXml;
    juce::Rectangle<int> deepMixerBounds, performAreaBounds;
    std::unique_ptr<Stage8BandEqView> stageEqView;
    std::unique_ptr<MixerView> liveMixerView;
    std::unique_ptr<juce::DocumentWindow> midiMapWindow;
    std::unique_ptr<InlineMidiMapOverlay> midiMapOverlay;
    std::unique_ptr<StageWelcomeOverlay> welcomeOverlay;
    std::unique_ptr<StageAiCopilotPanel> stageAiPanel;
    std::unique_ptr<StageVaultPanel>     stageVaultPanel;
    std::unique_ptr<juce::FileChooser>   studioImportChooser;
    juce::TextButton stageAiBtn { "AI" };
    juce::TextButton vaultBtn   { "Vault" };
    bool undoHasSnapshot = false;
    std::vector<SetlistSong> undoSetlist;
    int undoSongIdx = 0, undoSceneMode = 0, undoDroneKey = 7;
    bool undoDroneOn = false;
    LiveSceneSnapshot undoSceneA, undoSceneB;

    struct SetlistTreeRow { bool isSongHeader = false; int songIdx = 0; int patchIdx = -1; juce::Rectangle<int> bounds; };
    std::vector<SetlistTreeRow> setlistTreeRows;
    int setlistScrollOffset = 0;
    bool draggedSetlistIsSong = false;
    int draggedSetlistSongIdx = -1;
    int draggedSetlistPatchIdx = -1;
    int dragSetlistStartY = 0, dragSetlistCurY = 0;
    bool dragSetlistActive = false;
    bool learningFootswitchNext = false;
    bool learningFootswitchPrev = false;
    int footswitchNextCc = 67; // Default Soft Pedal / Footswitch CC 67 -> Hands-Free Next Patch!
    int footswitchPrevCc = 66; // Default Sostenuto Pedal / Footswitch CC 66 -> Hands-Free Prev Patch!
    bool sustainPedalInverted = false;
    double lastFootswitchMs = 0.0;
    juce::Component::SafePointer<juce::Component> boundKeyWindow;

    // Unified MainStage Setlist (Songs & Patches) + Drone sidebar
    std::vector<SetlistSong> setlist;
    int currentSongIdx = -1;
    juce::String currentSongKey = "G major";
    juce::TextButton newSongBtn  { "+ Song" }, addSongBtn { "Import" }, refreshSetlistBtn { "Refr" };
    juce::TextButton addPatchBtn { "+ Patch" }, dupPatchBtn { "Dup" };
    juce::TextButton saveRigBtn  { "Save" }, loadRigBtn { "Load" };
    juce::TextButton droneToggleBtn { "ON" };
    juce::TextButton droneMoreBtn   { "..." };
    std::array<juce::TextButton, 3> droneQuickBtns;
    std::array<int, 3> droneQuickOptionIdx { 0, 1, 2 };
    std::unique_ptr<NordRotaryKnob> droneFilterKnob;
    std::unique_ptr<NordRotaryKnob> droneVolKnob;
    std::unique_ptr<juce::FileChooser> droneFolderChooser;
    bool droneAutoFollowKey = true;
    int learnSplitLayerIdx = -1;
    int learnSplitStep = 0;
    int learnSplitFirstNote = 21;
    uint32_t lastLearnedNoteSerial = 0;
    uint32_t lastSeenExprSerial = 0;
    std::array<juce::TextButton, 12> droneKeyBtns;
    juce::Rectangle<int> setlistBounds, patchesBounds, droneBounds;

    // Tracks & Sections
    std::vector<ArrangementMarkers::Marker> markers;
    std::vector<juce::Rectangle<int>> sectionPadRects;
    int activeSectionIdx = 0, queuedSectionIdx = -1, lastTrackedBar = -1;
    juce::Rectangle<int> tracksPanelBounds, sectionPadsBounds, stemsBounds;
    juce::OwnedArray<StemStrip> stemStrips;

    // Ableton Stack + Nord Scenes (Independent A / B / A+B Latches) + Resizable 88-Key Editor
    juce::TextButton sceneABtn     { "SCENE A" };
    juce::TextButton sceneBothBtn  { "A + B" };
    juce::TextButton sceneBBtn     { "SCENE B" };
    juce::TextButton storeSceneBtn { "Store" };
    juce::TextButton zoneModeBtn   { "KEY ZONES" };
    AbletonKeyZoneMap keyZoneMap;
    int keyboardHeightPx = 196;
    juce::Rectangle<int> kbResizeBarBounds;
    bool draggingKbResize = false;
    int kbResizeStartY = 0, kbResizeStartH = 196;
    std::array<std::unique_ptr<NordRotaryKnob>, 8> macroKnobs;
    std::array<KeysLayerUi, 4> keysLayers;
    std::array<te::AudioTrack*, 4> keysLayerTracks { nullptr, nullptr, nullptr, nullptr };
    te::AudioTrack* keysBusTrack = nullptr;
    std::array<LiveSceneSnapshot, 2> scenes;
    bool sceneAOn = true, sceneBOn = false;
    int activeSceneMode = 0; // 0=Scene A, 1=Scene B, 2=BOTH A+B!
    juce::Rectangle<int> abletonStackBounds, macroRowBounds;

    // Nord Stage 4 FX Rack with < Dropdown > + External Low-Latency Plugin Slots
    NordFxParams fxParams;
    juce::Rectangle<int> nordFxBounds;
    std::array<juce::Rectangle<int>, 6> nordModRects;
    std::array<juce::TextButton, 6> fxOnBtns;
    std::array<juce::TextButton, 6> fxGuiBtns;
    std::array<juce::TextButton, 6> fxPrevBtns;
    std::array<juce::TextButton, 6> fxNextBtns;
    std::array<juce::ComboBox, 6>   fxSourceBoxes;
    std::array<std::vector<FxDropdownOption>, 6> fxDropdownOptions;
    std::array<te::ExternalPlugin*, 6> externalFxPlugins { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
    std::unique_ptr<NordRotaryKnob> fxModRateK, fxModDepthK, fxDriveAmtK, fxToneTiltK;
    std::unique_ptr<NordRotaryKnob> fxEqLowK, fxEqMidK, fxEqHighK;
    std::unique_ptr<NordRotaryKnob> fxDelayFdbkK, fxDelayLoPassK, fxDelayMixK, fxRevDecayK, fxRevHighCutK, fxRevMixK, fxCompAmtK;

    // =========================================================================
    // STAGE AI COPILOT (VOICE + TEXT) & REUSABLE SONGS / PATCHES VAULT
    // =========================================================================
    void toggleStageAiCopilot (bool show)
    {
        if (stageAiPanel == nullptr) return;
        stageAiBtn.setToggleState (show, juce::dontSendNotification);
        stageAiPanel->setVisible (show);
        if (show)
        {
            stageAiPanel->toFront (true);
            stageAiPanel->focusPrompt();
        }
    }

    void toggleStageVault()
    {
        if (stageVaultPanel == nullptr) return;
        const bool next = ! stageVaultPanel->isVisible();
        if (next) stageVaultPanel->refreshList();
        stageVaultPanel->setVisible (next);
        if (next) stageVaultPanel->toFront (true);
    }

    void captureUndoStageAiSnapshot()
    {
        undoHasSnapshot = true;
        undoSetlist = setlist;
        undoSongIdx = currentSongIdx;
        undoSceneA  = scenes[0];
        undoSceneB  = scenes[1];
        undoSceneMode = activeSceneMode;
        undoDroneKey  = droneEngine.getKeyIndex();
        undoDroneOn   = droneEngine.isEnabled();
    }

    void undoLastStageAiAction()
    {
        if (! undoHasSnapshot)
        {
            if (stageAiPanel) stageAiPanel->setReplyText ("Nothing to undo yet.");
            return;
        }
        setlist = undoSetlist;
        currentSongIdx = juce::jlimit (0, juce::jmax (0, static_cast<int> (setlist.size()) - 1), undoSongIdx);
        scenes[0] = undoSceneA;
        scenes[1] = undoSceneB;
        droneEngine.setKeyIndex (undoDroneKey);
        droneEngine.setEnabled (undoDroneOn);
        droneToggleBtn.setToggleState (undoDroneOn, juce::dontSendNotification);
        updateDroneKeyStyles();
        if (! setlist.empty()) loadSongByIndex (currentSongIdx);
        recallSceneMode (undoSceneMode);
        undoHasSnapshot = false;
        if (stageAiPanel) stageAiPanel->setReplyText ("Undid last Stage AI action and restored your previous patches & setlist.");
    }

    void saveCurrentPatchToVault (const juce::String& category)
    {
        storeCurrentScene();
        StageLibraryVault::SavedPatchRecord rec;
        rec.category = category.isNotEmpty() ? category : "Church";
        rec.sceneA = scenes[0];
        rec.sceneB = scenes[1];
        rec.sceneMode = activeSceneMode;
        rec.droneKey = droneEngine.getKeyIndex();
        rec.name = "Stage Patch";
        if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
        {
            const auto& s = setlist[static_cast<size_t> (currentSongIdx)];
            if (s.activePatchIdx >= 0 && s.activePatchIdx < static_cast<int> (s.patches.size()))
                rec.name = s.title + " - " + s.patches[static_cast<size_t> (s.activePatchIdx)].name;
        }
        if (auto pXml = LiveStageRigSerializer::captureStagePluginsXml (keysLayerTracks, externalFxPlugins))
            rec.pluginsXml = std::shared_ptr<juce::XmlElement> (pXml.release());

        const auto savedFile = StageLibraryVault::savePatchToVault (rec);
        if (stageVaultPanel) stageVaultPanel->refreshList();
        if (stageAiPanel) stageAiPanel->setReplyText ("Saved patch to " + rec.category + " Vault: " + savedFile.getFileName());
    }

    void saveCurrentSongToVault (const juce::String& category)
    {
        if (currentSongIdx < 0 || currentSongIdx >= static_cast<int> (setlist.size())) return;
        storeCurrentScene();
        const auto& s = setlist[static_cast<size_t> (currentSongIdx)];

        StageLibraryVault::SavedSongRecord rec;
        rec.title = s.title;
        rec.category = category.isNotEmpty() ? category : "Church";
        rec.bpm = s.bpm;
        rec.key = s.key;
        rec.mdNotes = s.mdNotes;
        rec.packageDir = s.packageDir;
        rec.isBuiltInDemo = s.isBuiltInDemo;
        rec.activePatchIdx = s.activePatchIdx;
        for (const auto& p : s.patches)
        {
            StageLibraryVault::SavedPatchRecord pr;
            pr.name = p.name; pr.category = rec.category;
            pr.sceneA = p.sceneA; pr.sceneB = p.sceneB;
            pr.sceneMode = p.sceneMode; pr.droneKey = p.droneKey;
            rec.patches.push_back (std::move (pr));
        }
        if (auto pXml = LiveStageRigSerializer::captureStagePluginsXml (keysLayerTracks, externalFxPlugins))
            rec.pluginsXml = std::shared_ptr<juce::XmlElement> (pXml.release());

        const auto savedFile = StageLibraryVault::saveSongToVault (rec);
        if (stageVaultPanel) stageVaultPanel->refreshList();
        if (stageAiPanel) stageAiPanel->setReplyText ("Saved song '" + rec.title + "' (" + rec.category + ") to Vault: " + savedFile.getFileName());
    }

    void addVaultSongToSetlist (const StageLibraryVault::SavedSongRecord& rec)
    {
        SetlistSong s;
        s.packageDir = rec.packageDir;
        s.title = rec.title;
        s.bpm = rec.bpm;
        s.key = rec.key;
        s.mdNotes = rec.mdNotes;
        s.isBuiltInDemo = rec.isBuiltInDemo;
        s.activePatchIdx = rec.activePatchIdx;
        for (const auto& p : rec.patches)
            s.patches.push_back ({ p.name, p.sceneA, p.sceneB, p.sceneMode, p.droneKey });
        ensureSongHasDefaultPatches (s);
        setlist.push_back (std::move (s));
        loadSongByIndex (static_cast<int> (setlist.size()) - 1, true);
        if (rec.pluginsXml != nullptr)
            restoreSavedStagePlugins (*rec.pluginsXml);
        if (stageVaultPanel) stageVaultPanel->setVisible (false);
        repaint();
    }

    void loadVaultPatchIntoSong (const StageLibraryVault::SavedPatchRecord& rec, bool appendNew)
    {
        if (currentSongIdx < 0 || currentSongIdx >= static_cast<int> (setlist.size())) return;
        auto& song = setlist[static_cast<size_t> (currentSongIdx)];
        SongPatch np { rec.name, rec.sceneA, rec.sceneB, rec.sceneMode, rec.droneKey };
        if (appendNew || song.patches.empty())
        {
            song.patches.push_back (np);
            song.activePatchIdx = static_cast<int> (song.patches.size()) - 1;
        }
        else
        {
            const int idx = juce::jlimit (0, static_cast<int> (song.patches.size()) - 1, song.activePatchIdx);
            song.patches[static_cast<size_t> (idx)] = np;
        }
        selectSongPatch (song.activePatchIdx);
        if (rec.pluginsXml != nullptr)
            restoreSavedStagePlugins (*rec.pluginsXml);
        if (stageVaultPanel) stageVaultPanel->setVisible (false);
        repaint();
    }

    void restoreSavedStagePlugins (const juce::XmlElement& plugXml)
    {
        if (edit == nullptr) return;
        for (auto* lEl : plugXml.getChildWithTagNameIterator ("LayerInstrument"))
        {
            const int slot = lEl->getIntAttribute ("slot", -1);
            if (slot < 0 || slot >= 4 || keysLayerTracks[static_cast<size_t> (slot)] == nullptr) continue;
            if (auto* loaded = LiveStageRigSerializer::restoreExternalPluginFromXml (
                    *edit, *keysLayerTracks[static_cast<size_t> (slot)], *lEl, TabLogicPluginSlots::SlotKind::Instrument))
            {
                auto& L = keysLayers[static_cast<size_t> (slot)];
                L.pluginBtn.setButtonText (loaded->getName());
                L.loadedInstrumentName = loaded->getName();
                L.enableBtn.setToggleState (true, juce::dontSendNotification);
                syncKeysLayerToTrack (slot);
                capturePluginThumbnailDelayed (slot, te::ExternalPlugin::Ptr (loaded));
            }
        }
        for (auto* fEl : plugXml.getChildWithTagNameIterator ("BusFxPlugin"))
        {
            const int m = fEl->getIntAttribute ("slot", -1);
            if (m < 0 || m >= 6 || keysBusTrack == nullptr) continue;
            if (auto* loaded = LiveStageRigSerializer::restoreExternalPluginFromXml (
                    *edit, *keysBusTrack, *fEl, TabLogicPluginSlots::SlotKind::AudioFx))
            {
                externalFxPlugins[static_cast<size_t> (m)] = loaded;
                fxGuiBtns[static_cast<size_t> (m)].setEnabled (true);
                fxGuiBtns[static_cast<size_t> (m)].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
                if (m == 0) fxParams.modExternal = true;
                if (m == 1) fxParams.driveExternal = true;
                if (m == 2) fxParams.eqExternal = true;
                if (m == 3) fxParams.delayExternal = true;
                if (m == 4) fxParams.reverbExternal = true;
                if (m == 5) fxParams.compExternal = true;
            }
        }
        pushNordFxToBus();
        repaint();
    }

    void importKeysPatchFromStudioFile (const juce::File& fileOrPkg)
    {
        juce::File editFile = fileOrPkg;
        if (fileOrPkg.isDirectory())
            editFile = fileOrPkg.getChildFile ("mac_project.tracktionedit");
        if (! editFile.existsAsFile())
        {
            if (stageAiPanel) stageAiPanel->setReplyText ("Could not find a .tracktionedit project inside that selection.");
            return;
        }

        auto tmpEdit = te::loadEditFromFile (engine, editFile);
        if (tmpEdit == nullptr)
        {
            if (stageAiPanel) stageAiPanel->setReplyText ("Could not load Studio song: " + editFile.getFileName());
            return;
        }

        auto pluginsXml = LiveStageRigSerializer::captureStudioInstrumentsForStage (*tmpEdit);
        const juce::String studioName = fileOrPkg.getFileNameWithoutExtension().replaceCharacter ('_', ' ');
        tmpEdit.reset();

        if (pluginsXml == nullptr || pluginsXml->getNumChildElements() == 0)
        {
            if (stageAiPanel) stageAiPanel->setReplyText ("No VST3/AU instrument plugins were found on tracks in '" + studioName + "'.");
            return;
        }

        captureUndoStageAiSnapshot();
        restoreSavedStagePlugins (*pluginsXml);

        // Build a ready-to-play Stage Patch from the imported Studio keys stack!
        if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
        {
            auto& song = setlist[static_cast<size_t> (currentSongIdx)];
            storeCurrentScene();
            SongPatch sp;
            sp.name = studioName + " (Studio Keys)";
            sp.sceneA = scenes[0];
            sp.sceneB = scenes[1];
            sp.sceneMode = activeSceneMode;
            sp.droneKey = droneEngine.getKeyIndex();
            song.patches.push_back (sp);
            song.activePatchIdx = static_cast<int> (song.patches.size()) - 1;
            selectSongPatch (song.activePatchIdx);
        }
        if (stageAiPanel)
            stageAiPanel->setReplyText ("Imported " + juce::String (pluginsXml->getNumChildElements())
                                        + " instrument layer(s) with exact plugin presets from '" + studioName + "' into a new Stage Patch!");
        repaint();
    }

    void handleStageAiPrompt (const juce::String& prompt)
    {
        const auto act = StageAiEngine::interpretPrompt (prompt, scenes[0], scenes[1]);
        if (act.kind == StageAiEngine::StageAiAction::Kind::None)
            return;

        if (act.kind == StageAiEngine::StageAiAction::Kind::ImportStudioKeys)
        {
            if (stageAiPanel) stageAiPanel->setReplyText (act.replyText);
            studioImportChooser = std::make_unique<juce::FileChooser> (
                "Select a Prosody Studio Song (.tracktionedit or .lukedaw folder)",
                getLukeDawSyncRoot(), "*.tracktionedit;*.lukedaw");
            studioImportChooser->launchAsync (
                juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectDirectories,
                [this] (const juce::FileChooser& fc)
                {
                    auto chosen = fc.getResult();
                    if (chosen.exists())
                        importKeysPatchFromStudioFile (chosen);
                });
            return;
        }

        if (act.kind == StageAiEngine::StageAiAction::Kind::SaveToVault)
        {
            if (act.saveSongInsteadOfPatch) saveCurrentSongToVault (act.vaultCategory);
            else                            saveCurrentPatchToVault (act.vaultCategory);
            return;
        }

        captureUndoStageAiSnapshot();

        if (act.kind == StageAiEngine::StageAiAction::Kind::BuildPatch)
        {
            if (currentSongIdx < 0 || currentSongIdx >= static_cast<int> (setlist.size()))
                return;
            auto applyPatchAction = [this] (const StageAiEngine::StageAiAction& a, bool replaceLast)
            {
                if (currentSongIdx < 0 || currentSongIdx >= static_cast<int> (setlist.size())) return;
                auto& song = setlist[static_cast<size_t> (currentSongIdx)];
                SongPatch p;
                p.name      = a.patchName.isNotEmpty() ? a.patchName : "AI Stage Patch";
                p.sceneA    = a.sceneA;
                p.sceneB    = a.sceneB;
                p.sceneMode = a.sceneMode;
                p.droneKey  = (a.droneKey >= 0) ? a.droneKey : droneEngine.getKeyIndex();
                if (replaceLast && ! song.patches.empty())
                    song.patches.back() = p;
                else
                    song.patches.push_back (p);
                song.activePatchIdx = static_cast<int> (song.patches.size()) - 1;
                selectSongPatch (song.activePatchIdx);
                autoLoadRealPluginsForStageAi (a);
                if (stageAiPanel) stageAiPanel->setReplyText (a.replyText);
                repaint();
            };

            applyPatchAction (act, false);

            // If a shared Gemini API key is configured, also refine open-ended requests live via Gemini 2.5 Flash!
            if (StageAiEngine::loadSharedGeminiApiKey().isNotEmpty())
            {
                juce::StringArray plugHints;
                for (const auto& d : engine.getPluginManager().knownPluginList.getTypes())
                    if (plugHints.size() < 28 && (d.isInstrument || d.name.containsIgnoreCase ("Valhalla") || d.name.containsIgnoreCase ("Delay") || d.name.containsIgnoreCase ("Chorus")))
                        plugHints.addIfNotAlreadyThere (d.name);

                juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
                StageAiEngine::queryGeminiStagePatchAsync (
                    prompt, plugHints.joinIntoString (", "), scenes[0], scenes[1],
                    [safeThis] (bool ok, StageAiEngine::StageAiAction gemAct)
                    {
                        if (! ok || safeThis == nullptr) return;
                        if (safeThis->currentSongIdx < 0 || safeThis->currentSongIdx >= static_cast<int> (safeThis->setlist.size())) return;
                        auto& song = safeThis->setlist[static_cast<size_t> (safeThis->currentSongIdx)];
                        if (! song.patches.empty())
                        {
                            auto& p = song.patches.back();
                            p.name = gemAct.patchName;
                            p.sceneA = gemAct.sceneA;
                            p.sceneB = gemAct.sceneB;
                            p.sceneMode = gemAct.sceneMode;
                            if (gemAct.droneKey >= 0) p.droneKey = gemAct.droneKey;
                            safeThis->selectSongPatch (static_cast<int> (song.patches.size()) - 1);
                            safeThis->autoLoadRealPluginsForStageAi (gemAct);
                            if (safeThis->stageAiPanel) safeThis->stageAiPanel->setReplyText (gemAct.replyText);
                        }
                    });
            }
            return;
        }

        if (act.kind == StageAiEngine::StageAiAction::Kind::BuildSetlist)
        {
            if (act.replaceSetlist) setlist.clear();
            const int firstNewIdx = static_cast<int> (setlist.size());
            for (const auto& sp : act.songs)
            {
                SetlistSong s;
                s.title = sp.title;
                s.bpm = sp.bpm;
                s.key = sp.key;
                s.isBuiltInDemo = true;
                const auto basePatch = StageAiEngine::buildPatchRecipe (sp.styleHint.isNotEmpty() ? sp.styleHint : sp.title, scenes[0], scenes[1]);
                SongPatch p1 { "1. Intro / Verse",  basePatch.sceneA, basePatch.sceneB, 0, sp.droneKey };
                SongPatch p2 { "2. Chorus Stack",   basePatch.sceneA, basePatch.sceneB, 2, sp.droneKey };
                SongPatch p3 { "3. Bridge Swell",   basePatch.sceneA, basePatch.sceneB, 1, sp.droneKey };
                s.patches = { p1, p2, p3 };
                s.activePatchIdx = 0;
                setlist.push_back (std::move (s));
            }
            if (! setlist.empty())
                loadSongByIndex (juce::jlimit (0, static_cast<int> (setlist.size()) - 1, firstNewIdx), true);
            if (stageAiPanel) stageAiPanel->setReplyText (act.replyText);
            repaint();
            return;
        }

        if (act.kind == StageAiEngine::StageAiAction::Kind::TweakLiveRig)
        {
            if (act.setTempo && edit != nullptr && edit->tempoSequence.getNumTempos() > 0)
            {
                edit->tempoSequence.getTempo (0)->setBpm (act.newBpm);
                if (currentSongIdx >= 0 && currentSongIdx < static_cast<int> (setlist.size()))
                    setlist[static_cast<size_t> (currentSongIdx)].bpm = act.newBpm;
            }
            if (act.setDroneKey) { droneEngine.setKeyIndex (act.newDroneKey); updateDroneKeyStyles(); }
            if (act.setDroneOn)  { droneEngine.setEnabled (act.droneOnVal); droneToggleBtn.setToggleState (act.droneOnVal, juce::dontSendNotification); updateDroneKeyStyles(); }
            if (act.setSceneMode) recallSceneMode (act.newSceneMode);
            if (act.tweakLayerIdx >= 0 && act.tweakLayerIdx < 4)
            {
                auto& sl = keysLayers[static_cast<size_t> (act.tweakLayerIdx)].volSlider;
                sl.setValue (juce::jlimit (-60.0, 6.0, sl.getValue() + act.tweakLayerDbDelta), juce::sendNotificationSync);
            }
            if (act.tweakReverbMix && fxRevMixK != nullptr)
                fxRevMixK->setValue (juce::jlimit (0.0f, 1.0f, fxRevMixK->getValue() + act.reverbMixDelta), true);
            if (act.tweakDelayMix && fxDelayMixK != nullptr)
                fxDelayMixK->setValue (juce::jlimit (0.0f, 1.0f, fxDelayMixK->getValue() + act.delayMixDelta), true);
            if (act.tweakBrightness && fxToneTiltK != nullptr)
                fxToneTiltK->setValue (juce::jlimit (0.0f, 1.0f, fxToneTiltK->getValue() + act.brightnessDelta), true);

            if (stageAiPanel) stageAiPanel->setReplyText (act.replyText);
            pushHardwareMidiFeedback();
            repaint();
        }
    }

    void autoLoadRealPluginsForStageAi (const StageAiEngine::StageAiAction& act)
    {
        if (edit == nullptr) return;
        for (int i = 0; i < 4; ++i)
        {
            const auto& q = act.layerPluginQueries[static_cast<size_t> (i)];
            auto* tr = keysLayerTracks[static_cast<size_t> (i)];
            if (q.isEmpty() || tr == nullptr || ! act.sceneA.layers[static_cast<size_t> (i)].enabled)
                continue;
            // Only auto-insert if this layer doesn't already have an instrument plugin loaded!
            if (TabLogicPluginSlots::getTrackInstrument (*tr) != nullptr)
                continue;
            juce::PluginDescription desc;
            if (TabLogicPluginSlots::findPluginByQuery (engine, q, true, desc, true))
            {
                if (auto* loaded = TabLogicPluginSlots::loadPluginIntoSlot (*edit, *tr, desc, TabLogicPluginSlots::SlotKind::Instrument, nullptr, false, nullptr))
                {
                    auto& L = keysLayers[static_cast<size_t> (i)];
                    L.pluginBtn.setButtonText (loaded->getName());
                    L.loadedInstrumentName = loaded->getName();
                    capturePluginThumbnailDelayed (i, te::ExternalPlugin::Ptr (loaded));
                }
            }
        }
        if (keysBusTrack != nullptr && act.reverbPluginQuery.isNotEmpty() && externalFxPlugins[4] == nullptr)
        {
            juce::PluginDescription desc;
            if (TabLogicPluginSlots::findPluginByQuery (engine, act.reverbPluginQuery, false, desc, true))
                if (auto* loaded = TabLogicPluginSlots::loadPluginIntoSlot (*edit, *keysBusTrack, desc, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, false, nullptr))
                {
                    externalFxPlugins[4] = loaded;
                    fxParams.reverbExternal = true;
                    fxGuiBtns[4].setEnabled (true);
                    fxGuiBtns[4].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
                }
        }
        if (keysBusTrack != nullptr && act.delayPluginQuery.isNotEmpty() && externalFxPlugins[3] == nullptr)
        {
            juce::PluginDescription desc;
            if (TabLogicPluginSlots::findPluginByQuery (engine, act.delayPluginQuery, false, desc, true))
                if (auto* loaded = TabLogicPluginSlots::loadPluginIntoSlot (*edit, *keysBusTrack, desc, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, false, nullptr))
                {
                    externalFxPlugins[3] = loaded;
                    fxParams.delayExternal = true;
                    fxGuiBtns[3].setEnabled (true);
                    fxGuiBtns[3].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
                }
        }
        pushNordFxToBus();
    }

    void showSongContextMenu (int songIdx)
    {
        if (songIdx < 0 || songIdx >= static_cast<int> (setlist.size())) return;
        juce::PopupMenu m;
        m.addSectionHeader (setlist[static_cast<size_t> (songIdx)].title.toUpperCase());
        m.addItem (1, "Edit Song MD Notes / Chord Cues...");
        m.addItem (2, "Save Song to Church Vault");
        m.addItem (3, "Save Song to Band Vault");
        m.addSeparator();
        m.addItem (4, "Export Sunday Setlist Cue Sheet (HTML)...");
        if (setlist.size() > 1)
        {
            m.addSeparator();
            m.addItem (5, "Remove Song from Setlist");
        }
        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, songIdx] (int r)
        {
            if (safeThis == nullptr || r == 0) return;
            if (r == 1) safeThis->editSongMdNotes (songIdx);
            else if (r == 2) { safeThis->loadSongByIndex (songIdx); safeThis->saveCurrentSongToVault ("Church"); }
            else if (r == 3) { safeThis->loadSongByIndex (songIdx); safeThis->saveCurrentSongToVault ("Band"); }
            else if (r == 4) safeThis->exportCurrentSetlistCueSheet();
            else if (r == 5 && safeThis->setlist.size() > 1 && songIdx < static_cast<int> (safeThis->setlist.size()))
            {
                safeThis->setlist.erase (safeThis->setlist.begin() + songIdx);
                safeThis->loadSongByIndex (juce::jlimit (0, static_cast<int> (safeThis->setlist.size()) - 1, safeThis->currentSongIdx));
            }
        });
    }

    void editSongMdNotes (int songIdx)
    {
        if (songIdx < 0 || songIdx >= static_cast<int> (setlist.size())) return;
        auto* aw = new juce::AlertWindow ("Song MD Notes & Chord Cues",
                                          "Enter arrangement/chord cues for '" + setlist[static_cast<size_t> (songIdx)].title + "':",
                                          juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("notes", setlist[static_cast<size_t> (songIdx)].mdNotes, "Cues:");
        aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<LivePerformanceComponent> safeThis (this);
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, aw, songIdx] (int ok)
        {
            if (ok == 1 && safeThis != nullptr && songIdx >= 0 && songIdx < static_cast<int> (safeThis->setlist.size()))
            {
                safeThis->setlist[static_cast<size_t> (songIdx)].mdNotes = aw->getTextEditorContents ("notes").trim();
                safeThis->saveAutoRigState();
                safeThis->showLiveStatus ("Saved MD Cues & synced to Prosody Remote");
                safeThis->pushRemoteStateSnapshot (true);
                safeThis->repaint();
            }
            delete aw;
        }), true);
    }

    void exportCurrentSetlistCueSheet()
    {
        std::vector<StageLibraryVault::SavedSongRecord> recs;
        for (const auto& s : setlist)
        {
            StageLibraryVault::SavedSongRecord r;
            r.title = s.title; r.bpm = s.bpm; r.key = s.key; r.mdNotes = s.mdNotes;
            for (const auto& p : s.patches)
            {
                StageLibraryVault::SavedPatchRecord pr;
                pr.name = p.name;
                r.patches.push_back (pr);
            }
            recs.push_back (std::move (r));
        }
        auto outDir = juce::File::getSpecialLocation (juce::File::userDesktopDirectory);
        auto outFile = outDir.getChildFile ("Prosody_Sunday_Cue_Sheet.html");
        if (StageLibraryVault::exportSundayCueSheetHtml (recs, outFile, "Prosody Stage - Sunday Live Setlist"))
            outFile.startAsProcess();
    }

    int globalTransposeSt = 0;
    bool stageQuitPromptOpen = false;
    double lastTapSec = 0.0;
    double tapFlashMs = -1.0;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LivePerformanceComponent)
};
