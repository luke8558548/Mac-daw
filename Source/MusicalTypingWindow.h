#pragma once

#include <JuceHeader.h>
#include "TabLogicLookAndFeel.h"

#include <functional>
#include <set>

/**
 * Logic Pro–style floating Musical Typing Keyboard window (Cmd+K).
 *
 * Features:
 *  - 7-octave clickable mini overview strip (C0..C6) with amber active-range box
 *  - Playable 16-key QWERTY piano (A W S E D F T G Y H U J K O L P) supporting
 *    both live computer-keyboard input AND mouse click / glissando
 *  - Real-time amber highlight for currently held keys (from either window!)
 *  - Bottom Logic Pro hardware controls:
 *      * Octave (Z / X)  C1..C6
 *      * Velocity (C / V) 16..127 with live bar meter
 *      * Sustain (Tab) sending MIDI CC64 (127/0)
 *      * Pitch Bend (1 / 2) & Mod Wheel slider (CC1)
 *  - Forwards transport shortcuts (Space, R, Shift+R, Cmd+K) back to MainComponent
 *    so the floating keyboard never traps playback or recording!
 */
class MusicalTypingContent : public juce::Component
{
public:
    struct KeyDef
    {
        int keyCode;
        const char* label;
        int semitone; // 0..15 from C of active octave
        bool isBlack;
        int whiteIndex; // for white keys: 0..8; for black keys: white key to its left
    };

    static const std::array<KeyDef, 16>& getKeyDefs()
    {
        static const std::array<KeyDef, 16> defs {{
            { 'a', "A", 0,  false, 0 }, // C
            { 'w', "W", 1,  true,  0 }, // C#
            { 's', "S", 2,  false, 1 }, // D
            { 'e', "E", 3,  true,  1 }, // D#
            { 'd', "D", 4,  false, 2 }, // E
            { 'f', "F", 5,  false, 3 }, // F
            { 't', "T", 6,  true,  3 }, // F#
            { 'g', "G", 7,  false, 4 }, // G
            { 'y', "Y", 8,  true,  4 }, // G#
            { 'h', "H", 9,  false, 5 }, // A
            { 'u', "U", 10, true,  5 }, // A#
            { 'j', "J", 11, false, 6 }, // B
            { 'k', "K", 12, false, 7 }, // C+1
            { 'o', "O", 13, true,  7 }, // C#+1
            { 'l', "L", 14, false, 8 }, // D+1
            { 'p', "P", 15, true,  8 }  // D#+1
        }};
        return defs;
    }

    MusicalTypingContent()
    {
        setWantsKeyboardFocus (true);

        modSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        modSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        modSlider.setRange (0.0, 127.0, 1.0);
        modSlider.setValue (0.0, juce::dontSendNotification);
        modSlider.setTooltip ("Modulation Wheel (MIDI CC1)");
        modSlider.onValueChange = [this]
        {
            if (onSendCC)
                onSendCC (1, static_cast<int> (std::round (modSlider.getValue())));
        };
        addAndMakeVisible (modSlider);

        sustainBtn.setClickingTogglesState (true);
        sustainBtn.setTooltip ("Sustain Pedal (CC64) — or hold Tab");
        sustainBtn.onClick = [this]
        {
            sustainHeld = sustainBtn.getToggleState();
            if (onSendCC)
                onSendCC (64, sustainHeld ? 127 : 0);
            repaint();
        };
        addAndMakeVisible (sustainBtn);
    }

    // Callbacks wired to MainComponent
    std::function<void (int midiNote, int velocity)> onNoteOn;
    std::function<void (int midiNote)>               onNoteOff;
    std::function<void (int ccNumber, int value)>    onSendCC;
    std::function<void (int pitchWheelValue)>        onPitchWheel;
    std::function<void (int newOctave)>              onOctaveChanged;
    std::function<void (int newVelocity)>            onVelocityChanged;
    std::function<bool (const juce::KeyPress&)>      onForwardKeyPress;
    std::function<bool (bool)>                       onForwardKeyState;

    void setState (int octave, int velocity, const juce::String& trackName, const std::set<int>& held)
    {
        activeOctave = juce::jlimit (1, 6, octave);
        activeVelocity = juce::jlimit (16, 127, velocity);
        targetTrackName = trackName;
        heldNotes = held;
        repaint();
    }

    void setLastPlayedLabel (const juce::String& text)
    {
        lastNoteText = text;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();

        // Anodized dark studio hardware chassis
        juce::ColourGradient bgGrad (TabLogicTheme::kHeaderBg.brighter (0.05f), 0.0f, 0.0f,
                                     TabLogicTheme::kForestBg.darker (0.15f), 0.0f, bounds.getBottom(), false);
        g.setGradientFill (bgGrad);
        g.fillAll();

        // 1. Top Strip: Mini 7-Octave Overview Keyboard + Track Badge
        const auto topStrip = getOverviewStripRect();
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (topStrip, 5.0f);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (topStrip, 5.0f, 1.0f);

        const auto miniKeys = getMiniKeyboardRect();
        paintMiniOverview (g, miniKeys);

        // Active track & live note readout on right of top strip
        auto infoRect = juce::Rectangle<float> (miniKeys.getRight() + 10.0f, topStrip.getY() + 3.0f,
                                                topStrip.getRight() - miniKeys.getRight() - 16.0f, topStrip.getHeight() - 6.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (10.5f, true));
        g.drawText (targetTrackName.isNotEmpty() ? targetTrackName : "Track 1",
                    infoRect.removeFromTop (14.0f), juce::Justification::centredRight, true);
        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::lcdFont (9.5f));
        g.drawText (lastNoteText.isNotEmpty() ? lastNoteText : ("Oct C" + juce::String (activeOctave) + "  •  Vel " + juce::String (activeVelocity)),
                    infoRect, juce::Justification::centredRight, true);

        // 2. Main Playable Piano Keyboard (9 white keys + 7 black keys)
        const auto kbRect = getMainKeyboardRect();
        g.setColour (juce::Colour (0xff0c100e));
        g.fillRoundedRectangle (kbRect.expanded (2.0f), 6.0f);
        g.setColour (TabLogicTheme::kWalnutEdge.brighter (0.12f));
        g.drawRoundedRectangle (kbRect.expanded (2.0f), 6.0f, 1.0f);

        const auto& defs = getKeyDefs();
        // Draw white keys first
        for (const auto& k : defs)
        {
            if (k.isBlack) continue;
            const int midiNote = juce::jlimit (12, 108, (activeOctave + 1) * 12 + k.semitone);
            const bool isDown = (heldNotes.count (midiNote) > 0 || mouseNote == midiNote);
            auto kr = getKeyRect (k, kbRect);

            if (isDown)
            {
                juce::ColourGradient downGrad (TabLogicTheme::kAmberTape.brighter (0.18f), kr.getX(), kr.getY(),
                                               TabLogicTheme::kAmberTape.darker (0.15f), kr.getX(), kr.getBottom(), false);
                g.setGradientFill (downGrad);
            }
            else
            {
                juce::ColourGradient whiteGrad (juce::Colour (0xfff4efe2), kr.getX(), kr.getY(),
                                                juce::Colour (0xffded7c5), kr.getX(), kr.getBottom(), false);
                g.setGradientFill (whiteGrad);
            }
            g.fillRoundedRectangle (kr.reduced (1.0f, 0.5f), 3.5f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawRoundedRectangle (kr.reduced (1.0f, 0.5f), 3.5f, 1.0f);

            // Keycap badge near bottom of white key
            auto cap = juce::Rectangle<float> (kr.getCentreX() - 12.0f, kr.getBottom() - 36.0f, 24.0f, 20.0f);
            g.setColour (isDown ? juce::Colour (0xff151917).withAlpha (0.85f)
                                : juce::Colour (0xff202724).withAlpha (0.14f));
            g.fillRoundedRectangle (cap, 4.0f);
            g.setColour (isDown ? TabLogicTheme::kAmberTape.brighter (0.2f) : juce::Colour (0xff1b211e));
            g.setFont (TabLogicTheme::uiFont (11.5f, true));
            g.drawText (k.label, cap, juce::Justification::centred);

            // Pitch label (C4 / C5 highlighted in amber-brown)
            const bool isC = (k.semitone == 0 || k.semitone == 12);
            const juce::String noteName = juce::MidiMessage::getMidiNoteName (midiNote, true, isC, 3);
            g.setColour (isDown ? juce::Colour (0xff151917)
                                : (isC ? juce::Colour (0xff7c5620) : juce::Colour (0xff4e5450)));
            g.setFont (TabLogicTheme::lcdFont (isC ? 9.5f : 8.5f));
            g.drawText (noteName, kr.withTop (kr.getBottom() - 15.0f).withHeight (13.0f), juce::Justification::centred);
        }

        // Draw black keys on top
        for (const auto& k : defs)
        {
            if (! k.isBlack) continue;
            const int midiNote = juce::jlimit (12, 108, (activeOctave + 1) * 12 + k.semitone);
            const bool isDown = (heldNotes.count (midiNote) > 0 || mouseNote == midiNote);
            auto kr = getKeyRect (k, kbRect);

            // Drop shadow
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillRoundedRectangle (kr.translated (1.0f, 2.0f), 3.0f);

            if (isDown)
            {
                juce::ColourGradient downGrad (TabLogicTheme::kAmberTape, kr.getX(), kr.getY(),
                                               TabLogicTheme::kAmberTape.darker (0.28f), kr.getX(), kr.getBottom(), false);
                g.setGradientFill (downGrad);
            }
            else
            {
                juce::ColourGradient blkGrad (juce::Colour (0xff2c3330), kr.getX(), kr.getY(),
                                              juce::Colour (0xff121614), kr.getX(), kr.getBottom(), false);
                g.setGradientFill (blkGrad);
            }
            g.fillRoundedRectangle (kr, 3.0f);
            g.setColour (isDown ? TabLogicTheme::kAmberTape.brighter (0.25f) : juce::Colours::white.withAlpha (0.14f));
            g.drawRoundedRectangle (kr.reduced (0.5f), 3.0f, 1.0f);

            g.setColour (isDown ? juce::Colour (0xff151917) : TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (10.5f, true));
            g.drawText (k.label, kr.withTop (kr.getBottom() - 22.0f).withHeight (18.0f), juce::Justification::centred);
        }

        // 3. Bottom Control Strip: Octave (Z/X) | Velocity (C/V) | Pitch Bend (1/2) | Mod | Sustain (Tab)
        paintBottomControls (g);
    }

    void resized() override
    {
        auto bottom = getBottomStripRect().toNearestInt();
        // Sustain button on far right
        sustainBtn.setBounds (bottom.removeFromRight (92).reduced (2, 3));
        bottom.removeFromRight (8);
        // Mod slider next to Sustain
        auto modArea = bottom.removeFromRight (118);
        modArea.removeFromLeft (30); // "MOD" label space
        modSlider.setBounds (modArea.reduced (0, 6));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        const auto pos = e.position;

        // 1. Mini Overview Strip -> jump octave!
        const auto miniRect = getMiniKeyboardRect();
        if (miniRect.contains (pos))
        {
            const float norm = juce::jlimit (0.0f, 0.999f, (pos.x - miniRect.getX()) / miniRect.getWidth());
            const int oct = juce::jlimit (1, 6, 1 + static_cast<int> (norm * 6.0f));
            if (oct != activeOctave && onOctaveChanged)
                onOctaveChanged (oct);
            return;
        }

        // 2. Bottom control pills (Octave -/+, Velocity -/+, Pitch -/+)
        if (octDownRect.contains (pos) && onOctaveChanged)  { onOctaveChanged (juce::jlimit (1, 6, activeOctave - 1)); return; }
        if (octUpRect.contains (pos) && onOctaveChanged)    { onOctaveChanged (juce::jlimit (1, 6, activeOctave + 1)); return; }
        if (velDownRect.contains (pos) && onVelocityChanged){ onVelocityChanged (juce::jlimit (16, 127, activeVelocity - 16)); return; }
        if (velUpRect.contains (pos) && onVelocityChanged)  { onVelocityChanged (juce::jlimit (16, 127, activeVelocity + 16)); return; }
        if (pitchDownRect.contains (pos)) { pitchBendState = -1; if (onPitchWheel) onPitchWheel (0);     repaint(); return; }
        if (pitchUpRect.contains (pos))   { pitchBendState =  1; if (onPitchWheel) onPitchWheel (16383); repaint(); return; }

        // 3. Playable Piano Keys
        const int hitNote = hitTestMainKey (pos);
        if (hitNote >= 0)
        {
            triggerMouseNote (hitNote);
            return;
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto miniRect = getMiniKeyboardRect();
        if (miniRect.contains (e.position))
        {
            const float norm = juce::jlimit (0.0f, 0.999f, (e.position.x - miniRect.getX()) / miniRect.getWidth());
            const int oct = juce::jlimit (1, 6, 1 + static_cast<int> (norm * 6.0f));
            if (oct != activeOctave && onOctaveChanged)
                onOctaveChanged (oct);
            return;
        }

        const int hitNote = hitTestMainKey (e.position);
        if (hitNote != mouseNote)
            triggerMouseNote (hitNote);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (mouseNote >= 0)
        {
            if (onNoteOff) onNoteOff (mouseNote);
            mouseNote = -1;
            repaint();
        }
        if (pitchBendState != 0)
        {
            pitchBendState = 0;
            if (onPitchWheel) onPitchWheel (8192);
            repaint();
        }
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());

        // Logic Pro Velocity (C / V), Sustain (Tab), Pitch Bend (1 / 2)
        if (! key.getModifiers().isCommandDown())
        {
            if (c == 'c' && onVelocityChanged) { onVelocityChanged (juce::jlimit (16, 127, activeVelocity - 16)); return true; }
            if (c == 'v' && onVelocityChanged) { onVelocityChanged (juce::jlimit (16, 127, activeVelocity + 16)); return true; }
            if (key == juce::KeyPress::tabKey)
            {
                if (! tabSustainActive)
                {
                    tabSustainActive = true;
                    sustainBtn.setToggleState (true, juce::dontSendNotification);
                    sustainHeld = true;
                    if (onSendCC) onSendCC (64, 127);
                    repaint();
                }
                return true;
            }
            if (c == '1') { pitchBendState = -1; if (onPitchWheel) onPitchWheel (0);     repaint(); return true; }
            if (c == '2') { pitchBendState =  1; if (onPitchWheel) onPitchWheel (16383); repaint(); return true; }
        }

        if (onForwardKeyPress)
            return onForwardKeyPress (key);
        return false;
    }

    bool keyStateChanged (bool isKeyDown) override
    {
        if (tabSustainActive && ! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::tabKey))
        {
            tabSustainActive = false;
            sustainHeld = false;
            sustainBtn.setToggleState (false, juce::dontSendNotification);
            if (onSendCC) onSendCC (64, 0);
            repaint();
        }
        if (pitchBendState == -1 && ! juce::KeyPress::isKeyCurrentlyDown ('1'))
        {
            pitchBendState = 0;
            if (onPitchWheel) onPitchWheel (8192);
            repaint();
        }
        if (pitchBendState == 1 && ! juce::KeyPress::isKeyCurrentlyDown ('2'))
        {
            pitchBendState = 0;
            if (onPitchWheel) onPitchWheel (8192);
            repaint();
        }
        if (onForwardKeyState)
            return onForwardKeyState (isKeyDown);
        return false;
    }

private:
    juce::Rectangle<float> getOverviewStripRect() const
    {
        return juce::Rectangle<float> (10.0f, 8.0f, static_cast<float> (getWidth()) - 20.0f, 34.0f);
    }

    juce::Rectangle<float> getMiniKeyboardRect() const
    {
        auto top = getOverviewStripRect();
        return juce::Rectangle<float> (top.getX() + 6.0f, top.getY() + 5.0f, 392.0f, top.getHeight() - 10.0f);
    }

    juce::Rectangle<float> getMainKeyboardRect() const
    {
        return juce::Rectangle<float> (12.0f, 50.0f, static_cast<float> (getWidth()) - 24.0f,
                                       static_cast<float> (getHeight()) - 98.0f);
    }

    juce::Rectangle<float> getBottomStripRect() const
    {
        return juce::Rectangle<float> (10.0f, static_cast<float> (getHeight()) - 40.0f,
                                       static_cast<float> (getWidth()) - 20.0f, 32.0f);
    }

    juce::Rectangle<float> getKeyRect (const KeyDef& k, juce::Rectangle<float> kbRect) const
    {
        const float whiteW = kbRect.getWidth() / 9.0f;
        if (! k.isBlack)
            return juce::Rectangle<float> (kbRect.getX() + static_cast<float> (k.whiteIndex) * whiteW,
                                           kbRect.getY(), whiteW, kbRect.getHeight());

        const float blackW = whiteW * 0.60f;
        const float blackH = kbRect.getHeight() * 0.60f;
        const float cx = kbRect.getX() + static_cast<float> (k.whiteIndex + 1) * whiteW;
        return juce::Rectangle<float> (cx - blackW * 0.5f, kbRect.getY(), blackW, blackH);
    }

    int hitTestMainKey (juce::Point<float> pos) const
    {
        const auto kbRect = getMainKeyboardRect();
        if (! kbRect.contains (pos))
            return -1;
        const auto& defs = getKeyDefs();
        // Check black keys first since they overlap white keys
        for (const auto& k : defs)
            if (k.isBlack && getKeyRect (k, kbRect).contains (pos))
                return juce::jlimit (12, 108, (activeOctave + 1) * 12 + k.semitone);
        for (const auto& k : defs)
            if (! k.isBlack && getKeyRect (k, kbRect).contains (pos))
                return juce::jlimit (12, 108, (activeOctave + 1) * 12 + k.semitone);
        return -1;
    }

    void triggerMouseNote (int newNote)
    {
        if (mouseNote >= 0 && onNoteOff)
            onNoteOff (mouseNote);
        mouseNote = newNote;
        if (mouseNote >= 0 && onNoteOn)
        {
            onNoteOn (mouseNote, activeVelocity);
            lastNoteText = juce::MidiMessage::getMidiNoteName (mouseNote, true, true, 3)
                           + "  •  vel " + juce::String (activeVelocity);
        }
        repaint();
    }

    void paintMiniOverview (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        // 7 octaves (C0..C6) = 49 white keys
        constexpr int totalWhite = 49;
        const float ww = r.getWidth() / static_cast<float> (totalWhite);

        g.setColour (juce::Colour (0xffcfc8b8));
        g.fillRoundedRectangle (r, 3.0f);

        // White key separators & mini black keys
        static constexpr bool hasSharpAfter[7] = { true, true, false, true, true, true, false };
        for (int i = 0; i < totalWhite; ++i)
        {
            const float x = r.getX() + static_cast<float> (i) * ww;
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            g.drawVerticalLine (static_cast<int> (x), r.getY(), r.getBottom());

            if (hasSharpAfter[i % 7] && i < totalWhite - 1)
            {
                g.setColour (juce::Colour (0xff1a1f1c));
                g.fillRect (x + ww * 0.65f, r.getY(), ww * 0.70f, r.getHeight() * 0.56f);
            }
        }

        // Amber highlight box covering the active playable 9 white keys starting at activeOctave
        const float startWhite = static_cast<float> (activeOctave * 7);
        auto activeBox = juce::Rectangle<float> (r.getX() + startWhite * ww, r.getY() - 1.0f,
                                                 9.0f * ww, r.getHeight() + 2.0f).getIntersection (r.expanded (1.0f));
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.32f));
        g.fillRoundedRectangle (activeBox, 2.5f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.drawRoundedRectangle (activeBox, 2.5f, 1.8f);
    }

    void paintBottomControls (juce::Graphics& g)
    {
        auto strip = getBottomStripRect();
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (strip, 5.0f);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (strip, 5.0f, 1.0f);

        float x = strip.getX() + 8.0f;
        const float cy = strip.getCentreY();
        const float pillH = 22.0f;

        auto drawStepper = [&] (const juce::String& title, const juce::String& val,
                                juce::Rectangle<float>& minusR, juce::Rectangle<float>& plusR,
                                float valW, bool highlightMinus = false, bool highlightPlus = false)
        {
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.75f));
            g.setFont (TabLogicTheme::uiFont (8.8f, true));
            g.drawText (title, juce::Rectangle<float> (x, cy - 9.0f, 44.0f, 18.0f), juce::Justification::centredLeft);
            x += 45.0f;

            minusR = juce::Rectangle<float> (x, cy - pillH * 0.5f, 22.0f, pillH);
            g.setColour (highlightMinus ? TabLogicTheme::kAmberTape : TabLogicTheme::kPanelBg);
            g.fillRoundedRectangle (minusR, 4.0f);
            g.setColour (TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (minusR, 4.0f, 1.0f);
            g.setColour (highlightMinus ? juce::Colour (0xff151917) : TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (11.0f, true));
            g.drawText ("-", minusR, juce::Justification::centred);
            x += 24.0f;

            auto valR = juce::Rectangle<float> (x, cy - pillH * 0.5f, valW, pillH);
            g.setColour (TabLogicTheme::kForestBg.darker (0.25f));
            g.fillRoundedRectangle (valR, 3.5f);
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::lcdFont (10.5f));
            g.drawText (val, valR, juce::Justification::centred);
            x += valW + 2.0f;

            plusR = juce::Rectangle<float> (x, cy - pillH * 0.5f, 22.0f, pillH);
            g.setColour (highlightPlus ? TabLogicTheme::kAmberTape : TabLogicTheme::kPanelBg);
            g.fillRoundedRectangle (plusR, 4.0f);
            g.setColour (TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (plusR, 4.0f, 1.0f);
            g.setColour (highlightPlus ? juce::Colour (0xff151917) : TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (11.0f, true));
            g.drawText ("+", plusR, juce::Justification::centred);
            x += 32.0f;
        };

        drawStepper ("OCT Z/X", "C" + juce::String (activeOctave), octDownRect, octUpRect, 34.0f);
        drawStepper ("VEL C/V", juce::String (activeVelocity), velDownRect, velUpRect, 34.0f);
        drawStepper ("BEND 1/2", pitchBendState == 0 ? "0" : (pitchBendState > 0 ? "+2" : "-2"),
                     pitchDownRect, pitchUpRect, 28.0f, pitchBendState < 0, pitchBendState > 0);

        // "MOD" label left of modSlider
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.75f));
        g.setFont (TabLogicTheme::uiFont (8.8f, true));
        g.drawText ("MOD", juce::Rectangle<float> (static_cast<float> (modSlider.getX()) - 32.0f, cy - 9.0f, 30.0f, 18.0f),
                    juce::Justification::centredRight);
    }

    int activeOctave = 4;
    int activeVelocity = 104;
    int mouseNote = -1;
    int pitchBendState = 0; // -1, 0, +1
    bool sustainHeld = false;
    bool tabSustainActive = false;
    juce::String targetTrackName;
    juce::String lastNoteText;
    std::set<int> heldNotes;

    juce::Rectangle<float> octDownRect, octUpRect, velDownRect, velUpRect, pitchDownRect, pitchUpRect;
    juce::Slider modSlider;
    juce::TextButton sustainBtn { "Sustain [Tab]" };
};

class MusicalTypingWindow : public juce::DocumentWindow
{
public:
    MusicalTypingWindow (juce::LookAndFeel& lf, std::function<void()> onCloseCallback)
        : juce::DocumentWindow ("Musical Typing  (Cmd+K)", TabLogicTheme::kHeaderBg,
                                juce::DocumentWindow::closeButton),
          onClose (std::move (onCloseCallback))
    {
        setLookAndFeel (&lf);
        setUsingNativeTitleBar (true);
        setResizable (false, false);
        setAlwaysOnTop (true);

        content = new MusicalTypingContent();
        setContentOwned (content, true);
        centreWithSize (640, 224);
    }

    ~MusicalTypingWindow() override
    {
        setLookAndFeel (nullptr);
    }

    MusicalTypingContent& getTypingContent() noexcept { return *content; }

    void closeButtonPressed() override
    {
        if (onClose)
            onClose();
    }

private:
    MusicalTypingContent* content = nullptr; // owned by DocumentWindow
    std::function<void()> onClose;
};
