#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "AudioHardwareProfiles.h"
#include "MidiFxPlugin.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <vector>

namespace te = tracktion;

/**
 * Logic Pro 11–style Instrument / Audio FX slot button & anchored Searchable Plugin Picker Popover
 * shared across BOTH InspectorView and MixerView channel strips.
 *
 * Interactions:
 *  - Empty slot click             -> anchored Logic Pro 11 Search Plug-ins popover (search auto-focused!)
 *  - Occupied slot left-click     -> opens floating plugin GUI
 *  - Occupied slot Option-click   -> toggles plugin Bypass
 *  - Occupied slot right-click or "v" arrow -> popover with Open GUI / Bypass / No Plug-in + instant replace search
 */
namespace TabLogicPluginSlots
{
    enum class SlotKind { MidiFx, Instrument, AudioInput, AudioFx };

    struct SlotButton : public juce::Component,
                        private juce::Timer
    {
        ~SlotButton() override { stopTimer(); }
        SlotKind kind = SlotKind::AudioFx;
        juce::String labelText;
        bool hasPlugin = false;
        bool isBypassed = false;
        bool isHovered = false;
        float hoverGlow = 0.0f;
        float actionPulse = 0.0f;
        int  dragDeltaSteps = 0;
        int  dragStartY = 0;
        int  dragStartX = 0;
        bool didDragReorder = false;
        bool draggingMix = false;
        float mixStartNorm = 1.0f;
        te::AutomatableParameter::Ptr mixParam;

        std::function<void ()> onOpenGui;
        std::function<void ()> onToggleBypass;
        std::function<void ()> onOpenMenu;
        std::function<void (int deltaSteps)> onReorderDelta;

        /** LUNA-style inline Wet/Dry Mix binding: auto-detects the plugin's Mix/Dry-Wet parameter! */
        void bindMixPlugin (te::Plugin* p)
        {
            mixParam = nullptr;
            if (p == nullptr) return;
            const auto params = p->getAutomatableParameters();
            static const char* kMixKeywords[] = { "dry/wet", "dry wet", "wet/dry", "mix", "wet", "blend", "depth", "amount" };
            for (const char* kw : kMixKeywords)
            {
                for (auto* ap : params)
                {
                    if (ap == nullptr) continue;
                    const auto nm = ap->getParameterName().toLowerCase();
                    if (nm.contains (kw) && ! nm.contains ("pre") && ! nm.contains ("side"))
                    {
                        mixParam = ap;
                        return;
                    }
                }
            }
        }

        void setSlotState (const juce::String& text, bool occupied, bool bypassed)
        {
            const bool changed = (labelText != text || hasPlugin != occupied || isBypassed != bypassed);
            labelText = text;
            hasPlugin = occupied;
            isBypassed = bypassed;
            if (! occupied) mixParam = nullptr;
            if (changed && occupied)
            {
                actionPulse = 1.0f;
                if (! isTimerRunning()) startTimerHz (60);
            }
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat().reduced (0.5f);
            const bool isInst = (kind == SlotKind::Instrument);
            const bool isAudIn = (kind == SlotKind::AudioInput);
            const juce::Colour instAccent (0xffb56ef5); // Luminous orchid-violet for flagship Instrument slot!

            if (isAudIn)
            {
                const juce::Colour inAccent (0xff36c9b8);
                juce::Colour topCol = hasPlugin ? juce::Colour (0xff1d5c5c) : juce::Colour (0xff1b3333);
                juce::Colour botCol = hasPlugin ? juce::Colour (0xff133d40) : juce::Colour (0xff142424);
                if (isHovered) { topCol = topCol.brighter (0.14f); botCol = botCol.brighter (0.10f); }
                juce::ColourGradient ig (topCol, b.getX(), b.getY(), botCol, b.getX(), b.getBottom(), false);
                g.setGradientFill (ig);
                g.fillRoundedRectangle (b, 4.5f);
                g.setColour (inAccent);
                g.fillRoundedRectangle (b.getX() + 1.0f, b.getY() + 2.0f, 3.0f, b.getHeight() - 4.0f, 1.5f);

                auto textArea = getLocalBounds().reduced (6, 0);
                textArea.removeFromLeft (4);
                // Crisp audio-input circle/jack glyph
                const float jx = static_cast<float> (textArea.getX()) + 4.0f;
                const float jy = b.getCentreY();
                g.setColour (inAccent.brighter (0.2f));
                g.drawEllipse (jx - 4.0f, jy - 4.0f, 8.0f, 8.0f, 1.4f);
                if (hasPlugin) g.fillEllipse (jx - 1.8f, jy - 1.8f, 3.6f, 3.6f);
                textArea.removeFromLeft (12);

                auto arrowArea = textArea.removeFromRight (14).toFloat();
                {
                    const float ax = arrowArea.getCentreX(), ay = arrowArea.getCentreY() - 1.2f;
                    juce::Path chev;
                    chev.startNewSubPath (ax - 2.8f, ay);
                    chev.lineTo (ax, ay + 3.0f);
                    chev.lineTo (ax + 2.8f, ay);
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (isHovered ? 0.96f : 0.65f));
                    g.strokePath (chev, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }

                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (9.8f, true));
                g.drawText (labelText, textArea, juce::Justification::centredLeft, true);
                g.setColour (inAccent.withAlpha (hasPlugin ? 0.80f : 0.45f));
                g.drawRoundedRectangle (b, 4.5f, 1.0f);
                return;
            }

            if (isInst)
            {
                juce::Colour topCol = isBypassed ? TabLogicTheme::kPanelDark.brighter (0.06f)
                                    : (hasPlugin ? juce::Colour (0xff6b3fa8) : juce::Colour (0xff412a66));
                juce::Colour botCol = isBypassed ? TabLogicTheme::kPanelDark
                                    : (hasPlugin ? juce::Colour (0xff432470) : juce::Colour (0xff2b1c45));
                if (isHovered)
                {
                    topCol = topCol.brighter (0.14f);
                    botCol = botCol.brighter (0.10f);
                }

                juce::ColourGradient ig (topCol, b.getX(), b.getY(), botCol, b.getX(), b.getBottom(), false);
                g.setGradientFill (ig);
                g.fillRoundedRectangle (b, 4.5f);

                // Crisp top specular sheen
                g.setColour (juce::Colours::white.withAlpha (hasPlugin ? 0.22f : 0.12f));
                g.drawHorizontalLine (static_cast<int> (b.getY() + 1.0f), b.getX() + 4.0f, b.getRight() - 4.0f);

                // Vibrant left accent rail
                g.setColour (isBypassed ? TabLogicTheme::kMutedCream.withAlpha (0.35f) : instAccent);
                g.fillRoundedRectangle (b.getX() + 1.0f, b.getY() + 2.0f, 3.0f, b.getHeight() - 4.0f, 1.5f);

                auto textArea = getLocalBounds().reduced (6, 0);
                textArea.removeFromLeft (3);

                if (hasPlugin)
                {
                    // Power LED dot (click to bypass)
                    g.setColour (isBypassed ? TabLogicTheme::kMutedCream.withAlpha (0.30f)
                                            : TabLogicTheme::kAmberTape);
                    g.fillEllipse (b.getX() + 7.5f, b.getCentreY() - 2.75f, 5.5f, 5.5f);
                    textArea.removeFromLeft (9);
                }

                // Crisp mini piano-key glyph so Instrument stands out immediately from Audio FX!
                {
                    const float kx = static_cast<float> (textArea.getX());
                    const float ky = b.getCentreY() - 4.5f;
                    juce::Rectangle<float> kr (kx, ky, 11.0f, 9.0f);
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (isBypassed ? 0.45f : 0.92f));
                    g.fillRoundedRectangle (kr, 1.5f);
                    g.setColour (TabLogicTheme::kForestBg);
                    g.fillRect (kx + 2.6f, ky, 1.8f, 5.2f);
                    g.fillRect (kx + 6.4f, ky, 1.8f, 5.2f);
                    textArea.removeFromLeft (15);
                }

                auto arrowArea = textArea.removeFromRight (14).toFloat();
                {
                    const float ax = arrowArea.getCentreX(), ay = arrowArea.getCentreY();
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (isHovered ? 0.96f : 0.65f));
                    if (isHovered && hasPlugin)
                    {
                        juce::Path upDn;
                        upDn.startNewSubPath (ax - 2.4f, ay - 1.6f); upDn.lineTo (ax, ay - 4.0f); upDn.lineTo (ax + 2.4f, ay - 1.6f);
                        upDn.startNewSubPath (ax - 2.4f, ay + 1.6f); upDn.lineTo (ax, ay + 4.0f); upDn.lineTo (ax + 2.4f, ay + 1.6f);
                        g.strokePath (upDn, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    }
                    else
                    {
                        juce::Path chev;
                        chev.startNewSubPath (ax - 2.8f, ay - 1.2f); chev.lineTo (ax, ay + 1.8f); chev.lineTo (ax + 2.8f, ay - 1.2f);
                        g.strokePath (chev, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    }
                }

                g.setColour (isBypassed ? TabLogicTheme::kMutedCream.withAlpha (0.55f)
                                        : TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (hasPlugin ? 10.2f : 9.4f, true));
                g.drawText (labelText, textArea, juce::Justification::centredLeft, true);

                g.setColour (isBypassed ? TabLogicTheme::kWalnutEdge
                                        : instAccent.withAlpha (hasPlugin ? 0.85f : 0.58f));
                g.drawRoundedRectangle (b, 4.5f, hasPlugin ? 1.25f : 1.0f);
                return;
            }

            juce::Colour bg;
            if (! hasPlugin)
                bg = (kind == SlotKind::MidiFx) ? TabLogicTheme::kForestAccent.withAlpha (0.20f)
                                                : TabLogicTheme::kPanelDark;
            else if (isBypassed)
                bg = TabLogicTheme::kPanelDark.brighter (0.04f);
            else
                bg = (kind == SlotKind::MidiFx) ? TabLogicTheme::kForestAccent.darker (0.14f)
                                                : TabLogicTheme::kHeaderBg.brighter (0.06f);

            if (hoverGlow > 0.01f)
                bg = bg.brighter (0.12f * hoverGlow);

            // Option 1 Botanical Analog hardware module faceplate gradient
            juce::ColourGradient grad (bg.brighter (0.07f), b.getX(), b.getY(),
                                       bg.darker (0.10f),   b.getX(), b.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (b, 4.0f);

            // Subtle 1px top specular highlight on occupied hardware slots
            if (hasPlugin)
            {
                g.setColour (juce::Colours::white.withAlpha (0.09f));
                g.drawHorizontalLine (static_cast<int> (b.getY() + 1.0f), b.getX() + 3.0f, b.getRight() - 3.0f);
            }

            auto textArea = getLocalBounds().reduced (5, 0);
            if (hasPlugin)
            {
                // Glowing phosphor hardware status LED (click left edge to bypass!)
                const juce::Colour ledCol = isBypassed ? TabLogicTheme::kMutedCream.withAlpha (0.28f)
                                                       : (kind == SlotKind::MidiFx ? TabLogicTheme::kAmberTape
                                                                                   : juce::Colour (0xff66d687));
                if (! isBypassed)
                {
                    g.setColour (ledCol.withAlpha (0.28f));
                    g.fillEllipse (b.getX() + 3.0f, b.getCentreY() - 4.25f, 8.5f, 8.5f);
                }
                g.setColour (ledCol);
                g.fillEllipse (b.getX() + 4.5f, b.getCentreY() - 2.75f, 5.5f, 5.5f);
                textArea.removeFromLeft (11);

                // UAD LUNA / Logic Smart Inline Mini Hardware Role Glyph (EQ / Comp / Verb / Delay / Pitch)
                if (kind == SlotKind::AudioFx && ! isBypassed)
                {
                    const auto low = labelText.toLowerCase();
                    const float gx = static_cast<float> (textArea.getX());
                    const float gy = b.getCentreY();
                    bool drewBadge = false;

                    if (low.contains ("eq") || low.contains ("pro-q") || low.contains ("pultec") || low.contains ("1073") || low.contains ("550"))
                    {
                        juce::Path eqp;
                        eqp.startNewSubPath (gx, gy + 2.5f);
                        eqp.cubicTo (gx + 3.0f, gy + 2.5f, gx + 4.0f, gy - 3.5f, gx + 6.5f, gy - 2.5f);
                        eqp.cubicTo (gx + 8.5f, gy - 1.5f, gx + 9.5f, gy + 2.0f, gx + 12.0f, gy + 0.5f);
                        g.setColour (TabLogicTheme::kAmberTape);
                        g.strokePath (eqp, juce::PathStrokeType (1.35f));
                        drewBadge = true;
                    }
                    else if (low.contains ("comp") || low.contains ("la-2a") || low.contains ("la2a") || low.contains ("1176")
                             || low.contains ("ssl") || low.contains ("ozone") || low.contains ("limit") || low.contains ("distress"))
                    {
                        juce::Path vu;
                        vu.addCentredArc (gx + 6.0f, gy + 3.5f, 5.2f, 5.2f, 0.0f, -0.95f, 0.95f, true);
                        g.setColour (juce::Colour (0xffe89c3e));
                        g.strokePath (vu, juce::PathStrokeType (1.25f));
                        g.drawLine (gx + 6.0f, gy + 3.5f, gx + 8.5f, gy - 1.2f, 1.2f);
                        drewBadge = true;
                    }
                    else if (low.contains ("verb") || low.contains ("valhalla") || low.contains ("room")
                             || low.contains ("plate") || low.contains ("hall") || low.contains ("space") || low.contains ("lexicon"))
                    {
                        g.setColour (juce::Colour (0xffb56ef5));
                        for (int k = 0; k < 3; ++k)
                        {
                            const float rArc = 3.0f + static_cast<float> (k) * 2.8f;
                            juce::Path arc;
                            arc.addCentredArc (gx + 2.0f, gy, rArc, rArc, 0.0f, 0.7f, 2.4f, true);
                            g.strokePath (arc, juce::PathStrokeType (1.1f));
                        }
                        drewBadge = true;
                    }
                    else if (low.contains ("delay") || low.contains ("echo") || low.contains ("tape"))
                    {
                        g.setColour (juce::Colour (0xff58c98e));
                        g.fillEllipse (gx + 1.0f, gy - 2.2f, 4.4f, 4.4f);
                        g.setColour (juce::Colour (0xff58c98e).withAlpha (0.65f));
                        g.fillEllipse (gx + 6.0f, gy - 1.7f, 3.4f, 3.4f);
                        g.setColour (juce::Colour (0xff58c98e).withAlpha (0.35f));
                        g.fillEllipse (gx + 10.0f, gy - 1.2f, 2.4f, 2.4f);
                        drewBadge = true;
                    }
                    else if (low.contains ("melodyne") || low.contains ("tune") || low.contains ("pitch"))
                    {
                        g.setColour (juce::Colour (0xff5cd4f2));
                        g.fillRoundedRectangle (gx + 0.5f, gy - 2.5f, 5.0f, 2.4f, 1.0f);
                        g.fillRoundedRectangle (gx + 6.5f, gy + 0.5f, 5.0f, 2.4f, 1.0f);
                        drewBadge = true;
                    }

                    if (drewBadge)
                        textArea.removeFromLeft (15);
                }
            }

            auto arrowArea = textArea.removeFromRight (14).toFloat();
            {
                const float ax = arrowArea.getCentreX(), ay = arrowArea.getCentreY();
                g.setColour (TabLogicTheme::kCreamText.withAlpha (isHovered ? 0.92f : 0.45f));
                if (isHovered && hasPlugin)
                {
                    juce::Path upDn;
                    upDn.startNewSubPath (ax - 2.4f, ay - 1.6f); upDn.lineTo (ax, ay - 4.0f); upDn.lineTo (ax + 2.4f, ay - 1.6f);
                    upDn.startNewSubPath (ax - 2.4f, ay + 1.6f); upDn.lineTo (ax, ay + 4.0f); upDn.lineTo (ax + 2.4f, ay + 1.6f);
                    g.strokePath (upDn, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
                else
                {
                    juce::Path chev;
                    chev.startNewSubPath (ax - 2.6f, ay - 1.2f); chev.lineTo (ax, ay + 1.6f); chev.lineTo (ax + 2.6f, ay - 1.2f);
                    g.strokePath (chev, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
            }

            g.setColour (isBypassed ? TabLogicTheme::kMutedCream.withAlpha (0.55f)
                                    : (hasPlugin ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream));
            g.setFont (TabLogicTheme::uiFont (hasPlugin ? 9.5f : 8.8f, hasPlugin));
            if (draggingMix && mixParam != nullptr)
            {
                const int pct = juce::roundToInt (mixParam->getCurrentNormalisedValue() * 100.0f);
                g.setColour (TabLogicTheme::kLcdText);
                g.drawText ("MIX  " + juce::String (pct) + "%", textArea, juce::Justification::centredLeft, true);
            }
            else
            {
                g.drawText (labelText, textArea, juce::Justification::centredLeft, true);
            }

            // LUNA-style Inline Draggable Wet/Dry Mix Micro-Bar + Glowing Dot along bottom edge!
            if (kind == SlotKind::AudioFx && hasPlugin && ! isBypassed && mixParam != nullptr)
            {
                const float norm = juce::jlimit (0.0f, 1.0f, mixParam->getCurrentNormalisedValue());
                const float barX = b.getX() + 6.0f;
                const float barW = juce::jmax (12.0f, b.getWidth() - 24.0f);
                const float barY = b.getBottom() - 2.6f;
                g.setColour (TabLogicTheme::kForestBg.withAlpha (0.75f));
                g.fillRoundedRectangle (barX, barY, barW, 1.8f, 0.9f);
                g.setColour (draggingMix ? TabLogicTheme::kLcdText : TabLogicTheme::kAmberTape.withAlpha (isHovered ? 0.92f : 0.62f));
                g.fillRoundedRectangle (barX, barY, barW * norm, 1.8f, 0.9f);
                if (isHovered || draggingMix)
                {
                    const float dx = barX + barW * norm;
                    g.setColour (TabLogicTheme::kCreamText);
                    g.fillEllipse (dx - 2.4f, barY - 1.5f, 4.8f, 4.8f);
                }
            }

            g.setColour (hasPlugin ? TabLogicTheme::kWalnutRail.interpolatedWith (TabLogicTheme::kAmberTape, juce::jmax (hoverGlow * 0.55f, actionPulse * 0.85f)).withAlpha (0.85f)
                                   : TabLogicTheme::kWalnutEdge.interpolatedWith (TabLogicTheme::kAmberTape, hoverGlow * 0.45f).withAlpha (0.76f));
            g.drawRoundedRectangle (b, 4.0f, 0.9f + actionPulse * 0.6f);

            if (actionPulse > 0.02f)
            {
                g.setColour (TabLogicTheme::kLcdText.withAlpha (0.20f * actionPulse));
                g.fillRoundedRectangle (b, 4.0f);
            }

            // Drag-to-reorder visual indicator on Audio FX slots!
            if (didDragReorder && dragDeltaSteps != 0)
            {
                g.setColour (TabLogicTheme::kAmberTape);
                const float lineY = (dragDeltaSteps < 0) ? (b.getY() + 1.0f) : (b.getBottom() - 1.0f);
                g.fillRect (b.getX() + 2.0f, lineY - 1.0f, b.getWidth() - 4.0f, 2.5f);
            }
        }

        void mouseEnter (const juce::MouseEvent&) override { isHovered = true;  if (! isTimerRunning()) startTimerHz (60); repaint(); }
        void mouseExit  (const juce::MouseEvent&) override { isHovered = false; if (! isTimerRunning()) startTimerHz (60); repaint(); }

        void timerCallback() override
        {
            bool anim = false;
            const float tgtH = isHovered ? 1.0f : 0.0f;
            if (std::abs (tgtH - hoverGlow) > 0.01f) { hoverGlow += (tgtH - hoverGlow) * 0.30f; anim = true; }
            else hoverGlow = tgtH;

            if (actionPulse > 0.01f) { actionPulse *= 0.84f; anim = true; }
            else actionPulse = 0.0f;

            repaint();
            if (! anim) stopTimer();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragStartY = e.y;
            dragStartX = e.x;
            dragDeltaSteps = 0;
            didDragReorder = false;
            draggingMix = false;
            if (mixParam != nullptr)
                mixStartNorm = mixParam->getCurrentNormalisedValue();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (kind == SlotKind::AudioFx && hasPlugin)
            {
                const int dx = e.x - dragStartX;
                const int dy = e.y - dragStartY;
                if (! didDragReorder && mixParam != nullptr && (draggingMix || (std::abs (dx) >= 7 && std::abs (dx) > std::abs (dy) * 1.4)))
                {
                    draggingMix = true;
                    const float next = juce::jlimit (0.0f, 1.0f, mixStartNorm + static_cast<float> (dx) / 95.0f);
                    mixParam->setNormalisedParameter (next, juce::sendNotificationSync);
                    repaint();
                    return;
                }
                if (! draggingMix && onReorderDelta != nullptr && std::abs (dy) >= 12)
                {
                    didDragReorder = true;
                    dragDeltaSteps = (dy < 0) ? -1 : 1;
                    repaint();
                }
            }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (draggingMix)
            {
                draggingMix = false;
                repaint();
                return;
            }
            if (didDragReorder && dragDeltaSteps != 0 && onReorderDelta != nullptr)
            {
                const int steps = dragDeltaSteps;
                didDragReorder = false;
                dragDeltaSteps = 0;
                repaint();
                onReorderDelta (steps);
                return;
            }
            didDragReorder = false;
            dragDeltaSteps = 0;

            if (! getLocalBounds().contains (e.getPosition()))
                return;

            if (kind == SlotKind::AudioInput)
            {
                if (onOpenMenu) onOpenMenu();
                return;
            }

            if (! hasPlugin)
            {
                if (onOpenMenu) onOpenMenu();
                return;
            }

            // Direct left power-dot click OR Option-click toggles Bypass cleanly like Logic Pro 11!
            if (e.mods.isAltDown() || e.x <= 14)
            {
                if (onToggleBypass) onToggleBypass();
                return;
            }

            if (e.mods.isPopupMenu() || e.x >= getWidth() - 18)
            {
                if (onOpenMenu) onOpenMenu();
                return;
            }

            if (onOpenGui) onOpenGui();
        }
    };

    //==========================================================================
    // Recent Plugins persistence (~/Library/TabLogicDAW/recent_plugins.txt)
    inline juce::File getRecentPluginsFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("recent_plugins.txt");
    }

    inline juce::StringArray loadRecentPluginIds()
    {
        juce::StringArray ids;
        auto f = getRecentPluginsFile();
        if (f.existsAsFile())
        {
            ids.addLines (f.loadFileAsString());
            ids.removeEmptyStrings (true);
        }
        return ids;
    }

    inline void recordRecentPlugin (const juce::PluginDescription& desc)
    {
        const auto id = desc.createIdentifierString();
        auto ids = loadRecentPluginIds();
        ids.removeString (id);
        ids.insert (0, id);
        while (ids.size() > 16)
            ids.remove (ids.size() - 1);
        getRecentPluginsFile().replaceWithText (ids.joinIntoString ("\n"));
    }

    //==========================================================================
    // Smart Logic Pro–style category classifier & multi-word search helper
    inline juce::String classifyPluginCategory (const juce::PluginDescription& d, SlotKind kind)
    {
        const auto hay = (d.name + " " + d.category + " " + d.manufacturerName).toLowerCase();
        if (kind == SlotKind::Instrument)
        {
            if (hay.contains ("drum") || hay.contains ("perc") || hay.contains ("kit") || hay.contains ("beat"))
                return "Drums";
            if (hay.contains ("piano") || hay.contains ("key") || hay.contains ("organ") || hay.contains ("rhodes")
                || hay.contains ("wurli") || hay.contains ("b3") || hay.contains ("clav"))
                return "Keys";
            if (hay.contains ("synth") || hay.contains ("moog") || hay.contains ("arp") || hay.contains ("analog")
                || hay.contains ("juno") || hay.contains ("prophet") || hay.contains ("acid") || hay.contains ("opal")
                || hay.contains ("omnisphere") || hay.contains ("pad"))
                return "Synth";
            return "Other";
        }
        else
        {
            if (hay.contains ("eq") || hay.contains ("filter") || hay.contains ("pultec") || hay.contains ("helios") || hay.contains ("pro-q"))
                return "EQ";
            if (hay.contains ("comp") || hay.contains ("limit") || hay.contains ("1176") || hay.contains ("la-2a")
                || hay.contains ("la-3a") || hay.contains ("2500") || hay.contains ("dbx") || hay.contains ("gate")
                || hay.contains ("dynam") || hay.contains ("maxim") || hay.contains ("175") || hay.contains ("176"))
                return "Dynamics";
            if (hay.contains ("reverb") || hay.contains ("chamber") || hay.contains ("lexicon") || hay.contains ("plate")
                || hay.contains ("hall") || hay.contains ("spring") || hay.contains ("space"))
                return "Reverb";
            if (hay.contains ("delay") || hay.contains ("echo") || hay.contains ("tape"))
                return "Delay";
            if (hay.contains ("tune") || hay.contains ("pitch") || hay.contains ("auto-tune") || hay.contains ("avox")
                || hay.contains ("chorus") || hay.contains ("flang") || hay.contains ("phas") || hay.contains ("tremolo")
                || hay.contains ("amp") || hay.contains ("guitar") || hay.contains ("archetype"))
                return "Pitch/FX";
            return "Other";
        }
    }

    inline bool matchesMultiWordQuery (const juce::PluginDescription& d, const juce::String& query)
    {
        const auto trimmed = query.trim().toLowerCase();
        if (trimmed.isEmpty())
            return true;

        const auto hay = (d.name + " " + d.manufacturerName + " " + d.pluginFormatName + " " + d.category).toLowerCase();
        auto tokens = juce::StringArray::fromTokens (trimmed, " ", "");
        for (const auto& tok : tokens)
            if (tok.isNotEmpty() && ! hay.contains (tok))
                return false;
        return true;
    }

    inline te::ExternalPlugin* getTrackInstrument (te::AudioTrack& track)
    {
        for (auto* p : track.pluginList)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                if (ext->desc.isInstrument)
                    return ext;
        return nullptr;
    }

    inline juce::Array<te::ExternalPlugin*> getTrackAudioFx (te::AudioTrack& track)
    {
        juce::Array<te::ExternalPlugin*> fxs;
        for (auto* p : track.pluginList)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                if (! ext->desc.isInstrument)
                    fxs.add (ext);
        return fxs;
    }

    inline bool isUadPlugin (const juce::PluginDescription& d)
    {
        return d.manufacturerName.containsIgnoreCase ("Universal Audio")
            || d.name.startsWithIgnoreCase ("UADx")
            || d.name.startsWithIgnoreCase ("UAD ");
    }

    inline bool isProQ4Plugin (const te::ExternalPlugin& ext)
    {
        return ext.getName().containsIgnoreCase ("Pro-Q");
    }

    inline te::ExternalPlugin* getTrackProQ4 (te::AudioTrack& track)
    {
        for (auto* p : track.pluginList)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                if (! ext->desc.isInstrument && isProQ4Plugin (*ext))
                    return ext;
        return nullptr;
    }

    inline bool findPluginByQuery (te::Engine& engine,
                                   const juce::String& nameNeedle,
                                   bool isInstrument,
                                   juce::PluginDescription& outDesc,
                                   bool preferVst3 = true)
    {
        bool found = false;
        for (const auto& d : engine.getPluginManager().knownPluginList.getTypes())
        {
            if (d.isInstrument != isInstrument)
                continue;
            if (! d.name.containsIgnoreCase (nameNeedle))
                continue;
            if (! found || (preferVst3 && d.pluginFormatName == "VST3"))
            {
                outDesc = d;
                found = true;
                if (preferVst3 && d.pluginFormatName == "VST3")
                    break;
            }
        }
        return found;
    }

    inline void showPluginGuiWhenReady (te::ExternalPlugin::Ptr safeExt, int attemptsLeft = 20)
    {
        if (safeExt == nullptr)
            return;
        if (safeExt->getAudioPluginInstance() != nullptr)
        {
            safeExt->showWindowExplicitly();
            if (safeExt->windowState != nullptr && safeExt->windowState->pluginWindow != nullptr)
                safeExt->windowState->pluginWindow->toFront (true);
            return;
        }
        if (attemptsLeft > 0)
        {
            juce::Timer::callAfterDelay (120, [safeExt, attemptsLeft]
            {
                showPluginGuiWhenReady (safeExt, attemptsLeft - 1);
            });
        }
    }

    inline juce::Array<te::ExternalPlugin*> getMasterAudioFx (te::Edit& edit)
    {
        juce::Array<te::ExternalPlugin*> res;
        for (auto* p : edit.getMasterPluginList())
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                if (! ext->desc.isInstrument)
                    res.add (ext);
        return res;
    }

    inline bool moveAudioFxSlot (te::PluginList& list, te::ExternalPlugin* plugin, int delta)
    {
        if (plugin == nullptr || delta == 0)
            return false;
        juce::Array<te::ExternalPlugin*> fxs;
        for (auto* p : list)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                if (! ext->desc.isInstrument)
                    fxs.add (ext);

        const int fxPos = fxs.indexOf (plugin);
        const int targetFxPos = fxPos + delta;
        if (fxPos < 0 || targetFxPos < 0 || targetFxPos >= fxs.size())
            return false;

        const int listTargetIdx = list.indexOf (fxs[targetFxPos]);
        if (listTargetIdx < 0)
            return false;

        // Reorder safely in Tracktion ValueTree!
        auto stateTree = plugin->state;
        auto parentTree = stateTree.getParent();
        if (! parentTree.isValid())
            return false;
        const int curTreeIdx = parentTree.indexOf (stateTree);
        const int dstTreeIdx = parentTree.indexOf (fxs[targetFxPos]->state);
        if (curTreeIdx < 0 || dstTreeIdx < 0)
            return false;
        parentTree.moveChild (curTreeIdx, dstTreeIdx, nullptr);
        return true;
    }

    inline te::ExternalPlugin* loadMasterPluginIntoSlot (te::Edit& edit,
                                                         const juce::PluginDescription& desc,
                                                         te::ExternalPlugin* existingInSlot = nullptr,
                                                         bool autoOpenGui = true,
                                                         juce::String* errorOut = nullptr)
    {
        auto& masterList = edit.getMasterPluginList();
        int insertIndex = 0;
        if (existingInSlot != nullptr)
        {
            insertIndex = masterList.indexOf (existingInSlot);
            if (insertIndex < 0) insertIndex = 0;
            existingInSlot->deleteFromParent();
        }
        else
        {
            const int volIdx = masterList.indexOf (edit.getMasterVolumePlugin().get());
            insertIndex = (volIdx >= 0) ? volIdx : masterList.size();
        }

        auto plugin = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());
        if (ext == nullptr)
        {
            if (errorOut != nullptr) *errorOut = "Could not create Master FX plugin for " + desc.name;
            return nullptr;
        }

        const auto loadErr = ext->getLoadError();
        if (ext->getAudioPluginInstance() == nullptr && ! ext->isInitialisingAsync())
        {
            if (errorOut != nullptr)
                *errorOut = "Failed to load " + desc.name + (loadErr.isNotEmpty() ? (": " + loadErr) : "");
            return nullptr;
        }

        masterList.insertPlugin (*plugin, insertIndex, nullptr);
        edit.restartPlayback();
        recordRecentPlugin (desc);

        if (autoOpenGui)
            showPluginGuiWhenReady (te::ExternalPlugin::Ptr (ext));
        return ext;
    }

    inline te::ExternalPlugin* loadPluginIntoSlot (te::Edit& edit,
                                                   te::AudioTrack& track,
                                                   const juce::PluginDescription& desc,
                                                   SlotKind kind,
                                                   te::ExternalPlugin* existingInSlot = nullptr,
                                                   bool autoOpenGui = true,
                                                   juce::String* errorOut = nullptr)
    {
        // Guarantee strict Logic Pro signal flow:
        // [Slot 0: optional MIDI FX] -> [Instrument] -> [Audio FX 1..N] -> [Volume & Pan] -> [Aux Sends] -> [Level Meter]
        const int firstSlotAfterMidiFx = (TabLogicMidiFx::getTrackMidiFx (track) != nullptr) ? 1 : 0;
        int insertIndex = firstSlotAfterMidiFx;
        if (existingInSlot != nullptr)
        {
            insertIndex = track.pluginList.indexOf (existingInSlot);
            if (insertIndex < 0)
                insertIndex = (kind == SlotKind::Instrument) ? firstSlotAfterMidiFx
                                                             : juce::jmax (firstSlotAfterMidiFx, track.pluginList.indexOf (track.getVolumePlugin()));
            existingInSlot->deleteFromParent();
        }
        else if (kind == SlotKind::Instrument || desc.isInstrument)
        {
            for (int i = track.pluginList.size(); --i >= 0;)
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (track.pluginList[i]))
                    if (ext->desc.isInstrument)
                        ext->deleteFromParent();
            insertIndex = (TabLogicMidiFx::getTrackMidiFx (track) != nullptr) ? 1 : 0;
        }
        else
        {
            const int volIdx = track.pluginList.indexOf (track.getVolumePlugin());
            insertIndex = (volIdx >= 0) ? volIdx : track.pluginList.size();
        }

        auto plugin = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());
        if (ext == nullptr)
        {
            if (errorOut != nullptr)
                *errorOut = "Could not create Tracktion ExternalPlugin for " + desc.name;
            return nullptr;
        }

        // Only abort immediately if synchronously failed (async plugins finish instantiating shortly after)
        if (! ext->isInitialisingAsync() && ext->getAudioPluginInstance() == nullptr)
        {
            const auto err = ext->getLoadError();
            if (errorOut != nullptr)
                *errorOut = "Failed to load " + desc.name + " [" + desc.pluginFormatName + "]: "
                          + (err.isNotEmpty() ? err : "plugin returned null instance (check license/iLok or try AU/VST3).");
            return nullptr;
        }

        track.pluginList.insertPlugin (*plugin, insertIndex, nullptr);

        // Rebuild the audio graph so the newly inserted Audio FX / Instrument gets prepareToPlay & processes audio!
        edit.getTransport().ensureContextAllocated();
        edit.restartPlayback();
        recordRecentPlugin (desc);

        if (autoOpenGui)
            showPluginGuiWhenReady (te::ExternalPlugin::Ptr (ext));

        return ext;
    }

    /**
     * Logic Pro–style 1-Click Channel EQ powered by FabFilter Pro-Q 4:
     *  - If Pro-Q 4 is already on the track -> opens/focuses its floating window immediately.
     *  - If not yet on the track -> inserts Pro-Q 4 [VST3] at the top of Audio FX & opens its GUI!
     */
    inline te::ExternalPlugin* openOrInsertProQ4 (te::Edit& edit,
                                                  te::AudioTrack& track,
                                                  bool autoOpenGui = true,
                                                  juce::String* errorOut = nullptr)
    {
        if (auto* existing = getTrackProQ4 (track))
        {
            if (autoOpenGui)
                showPluginGuiWhenReady (te::ExternalPlugin::Ptr (existing));
            return existing;
        }

        juce::PluginDescription pqDesc;
        if (! findPluginByQuery (edit.engine, "Pro-Q 4", false, pqDesc, true)
            && ! findPluginByQuery (edit.engine, "Pro-Q", false, pqDesc, true))
        {
            if (errorOut != nullptr)
                *errorOut = "FabFilter Pro-Q 4 not found in plugin index (run Plugins -> Scan AU + VST3).";
            return nullptr;
        }

        // Insert right after MIDI FX & Instrument (top of Audio FX chain, just like Logic Channel EQ!)
        int insertAt = 0;
        if (TabLogicMidiFx::getTrackMidiFx (track) != nullptr) ++insertAt;
        if (getTrackInstrument (track) != nullptr) ++insertAt;

        auto plugin = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, pqDesc);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());
        if (ext == nullptr || (! ext->isInitialisingAsync() && ext->getAudioPluginInstance() == nullptr))
        {
            if (errorOut != nullptr)
                *errorOut = "Could not load FabFilter Pro-Q 4.";
            return nullptr;
        }

        track.pluginList.insertPlugin (*plugin, insertAt, nullptr);
        edit.getTransport().ensureContextAllocated();
        edit.restartPlayback();
        recordRecentPlugin (pqDesc);

        if (autoOpenGui)
            showPluginGuiWhenReady (te::ExternalPlugin::Ptr (ext));
        return ext;
    }

    /** Inserts Celemony Melodyne cleanly at Slot 1 (pre-EQ/Comp) or focuses its floating GUI if already loaded! */
    inline te::ExternalPlugin* openOrInsertMelodyne (te::Edit& edit,
                                                     te::AudioTrack& track,
                                                     bool autoOpenGui = true,
                                                     juce::String* errorOut = nullptr)
    {
        for (auto* p : track.pluginList)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                if (ext->getName().containsIgnoreCase ("Melodyne"))
                {
                    if (autoOpenGui)
                        showPluginGuiWhenReady (te::ExternalPlugin::Ptr (ext));
                    return ext;
                }

        juce::PluginDescription melDesc;
        if (! findPluginByQuery (edit.engine, "Melodyne", false, melDesc, true))
        {
            if (errorOut != nullptr)
                *errorOut = "Melodyne not found in scanned plugins yet (run Plugins -> Scan AU + VST3).";
            return nullptr;
        }

        // Studio standard: insert Melodyne FIRST in the Audio FX chain (right before EQ/Comp!)
        int insertAt = 0;
        if (TabLogicMidiFx::getTrackMidiFx (track) != nullptr) ++insertAt;
        if (getTrackInstrument (track) != nullptr) ++insertAt;

        auto plugin = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, melDesc);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());
        if (ext == nullptr || (! ext->isInitialisingAsync() && ext->getAudioPluginInstance() == nullptr))
        {
            if (errorOut != nullptr)
                *errorOut = "Could not load Melodyne.";
            return nullptr;
        }

        track.pluginList.insertPlugin (*plugin, insertAt, nullptr);
        edit.getTransport().ensureContextAllocated();
        edit.restartPlayback();
        recordRecentPlugin (melDesc);

        if (autoOpenGui)
            showPluginGuiWhenReady (te::ExternalPlugin::Ptr (ext));
        return ext;
    }

    //==========================================================================
    /**
     * Sleek Logic Pro 11–style Searchable Plugin Picker Popover:
     *  - Auto-focused Spotlight search box (multi-word matching, Up/Down/Enter/Esc)
     *  - Format filter pills (All | VST3 | AU)
     *  - Smart Category pills (EQ, Dynamics, Reverb, Delay, Pitch/FX or Synth, Keys, Drums)
     *  - Left sidebar: All / Recent / Manufacturers
     *  - Right clean 2-line list with format badges; single-click or Enter loads immediately!
     *  - Occupied slot bar at top: Open GUI | Bypass | No Plug-in
     */
    class PluginPickerPopover : public juce::Component,
                                private juce::TextEditor::Listener
    {
    public:
        PluginPickerPopover (te::Edit& editToUse,
                             te::AudioTrack* trackToUse,
                             SlotKind kindToUse,
                             te::ExternalPlugin* existingToUse,
                             std::function<void (SlotKind)> onBrowseFull,
                             std::function<void ()> onChangedCb)
            : edit (editToUse),
              track (trackToUse),
              isMasterTarget (trackToUse == nullptr),
              kind (kindToUse),
              existing (existingToUse),
              browseFullCb (std::move (onBrowseFull)),
              changedCb (std::move (onChangedCb)),
              vendorModel (*this),
              pluginModel (*this)
        {
            recentIds = loadRecentPluginIds();

            // Collect all plugins matching Instrument vs Audio FX
            for (const auto& d : edit.engine.getPluginManager().knownPluginList.getTypes())
            {
                const bool matchKind = (kind == SlotKind::Instrument) ? d.isInstrument : (! d.isInstrument);
                if (matchKind)
                    allMatching.push_back (d);
            }
            std::sort (allMatching.begin(), allMatching.end(), [] (const auto& a, const auto& b)
            {
                return a.name.compareIgnoreCase (b.name) < 0;
            });

            // Build left sidebar vendor list ("★ UAD Studio", "All", "Recent", then sorted manufacturers)
            vendorRows.add ("UAD Studio");
            vendorRows.add ("All");
            vendorRows.add ("Recent");
            std::set<juce::String> vendorSet;
            for (const auto& d : allMatching)
            {
                const auto v = d.manufacturerName.trim().isNotEmpty() ? d.manufacturerName.trim() : juce::String ("Other");
                vendorSet.insert (v);
            }
            for (const auto& v : vendorSet)
                vendorRows.add (v);

            // Title & count
            titleLabel.setText (kind == SlotKind::Instrument ? "INSTRUMENTS" : "AUDIO FX", juce::dontSendNotification);
            titleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
            titleLabel.setColour (juce::Label::textColourId,
                                  kind == SlotKind::Instrument ? TabLogicTheme::kPlaySurfaceBdr.brighter (0.45f)
                                                               : TabLogicTheme::kAmberTape);
            addAndMakeVisible (titleLabel);

            countLabel.setFont (TabLogicTheme::lcdFont (10.0f));
            countLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
            countLabel.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (countLabel);

            // Format pills (All | VST3 | AU)
            auto setupFmtBtn = [this] (juce::TextButton& b, int mode)
            {
                b.onClick = [this, mode]
                {
                    formatFilter = mode;
                    updateFilterColours();
                    rebuildFilteredList();
                };
                addAndMakeVisible (b);
            };
            setupFmtBtn (fmtAllBtn,  0);
            setupFmtBtn (fmtVst3Btn, 1);
            setupFmtBtn (fmtAuBtn,   2);

            // Occupied-slot quick action bar
            if (existing != nullptr)
            {
                openGuiBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
                openGuiBtn.onClick = [this]
                {
                    if (existing != nullptr)
                    {
                        existing->showWindowExplicitly();
                        if (existing->windowState != nullptr && existing->windowState->pluginWindow != nullptr)
                            existing->windowState->pluginWindow->toFront (true);
                    }
                    dismissPopover();
                };
                addAndMakeVisible (openGuiBtn);

                bypassBtn.setButtonText (existing->isEnabled() ? "Bypass" : "Enable");
                bypassBtn.onClick = [this]
                {
                    if (existing != nullptr)
                    {
                        existing->setEnabled (! existing->isEnabled());
                        if (changedCb) changedCb();
                    }
                    dismissPopover();
                };
                addAndMakeVisible (bypassBtn);

                removeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.3f));
                removeBtn.onClick = [this]
                {
                    if (existing != nullptr)
                    {
                        existing->deleteFromParent();
                        edit.restartPlayback();
                        if (changedCb) changedCb();
                    }
                    dismissPopover();
                };
                addAndMakeVisible (removeBtn);

                if (kind == SlotKind::AudioFx)
                {
                    moveUpBtn.setTooltip ("Move FX Slot Earlier in Chain");
                    moveUpBtn.onClick = [this]
                    {
                        auto& plist = isMasterTarget ? edit.getMasterPluginList() : track->pluginList;
                        if (existing != nullptr && moveAudioFxSlot (plist, existing.get(), -1))
                        {
                            edit.restartPlayback();
                            if (changedCb) changedCb();
                        }
                        dismissPopover();
                    };
                    addAndMakeVisible (moveUpBtn);

                    moveDnBtn.setTooltip ("Move FX Slot Later in Chain");
                    moveDnBtn.onClick = [this]
                    {
                        auto& plist = isMasterTarget ? edit.getMasterPluginList() : track->pluginList;
                        if (existing != nullptr && moveAudioFxSlot (plist, existing.get(), 1))
                        {
                            edit.restartPlayback();
                            if (changedCb) changedCb();
                        }
                        dismissPopover();
                    };
                    addAndMakeVisible (moveDnBtn);

                    if (! isMasterTarget && track != nullptr)
                    {
                        const auto curScId = existing->getSidechainSourceID();
                        juce::String scLbl = "SC: Off";
                        if (curScId.isValid())
                            if (auto* scTr = te::findTrackForID (edit, curScId))
                                scLbl = "SC: " + scTr->getName().substring (0, 8);
                        sidechainBtn.setButtonText (scLbl);
                        sidechainBtn.setColour (juce::TextButton::buttonColourId,
                                                curScId.isValid() ? juce::Colour (0xff275d73) : TabLogicTheme::kPanelDark);
                        sidechainBtn.setTooltip ("1-Click Sidechain Input (e.g. route Kick -> Bass/Pad Compressor)");
                        sidechainBtn.onClick = [this]
                        {
                            if (existing == nullptr) return;
                            juce::PopupMenu scm;
                            scm.addSectionHeader ("SIDECHAIN KEY INPUT");
                            const auto curId = existing->getSidechainSourceID();
                            scm.addItem (1, "None (Internal)", true, ! curId.isValid());
                            scm.addSeparator();
                            int mid = 10;
                            for (auto* src : te::getAudioTracks (edit))
                            {
                                if (src == nullptr || src == track || static_cast<bool> (src->state.getProperty ("isAuxBus", false))) { ++mid; continue; }
                                scm.addItem (mid, src->getName(), true, curId == src->itemID);
                                ++mid;
                            }
                            juce::Component::SafePointer<PluginPickerPopover> safePop (this);
                            scm.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sidechainBtn),
                                               [safePop] (int res)
                            {
                                if (safePop == nullptr || safePop->existing == nullptr || res == 0) return;
                                if (res == 1)
                                {
                                    safePop->existing->setSidechainSourceID ({});
                                    safePop->existing->state.removeProperty ("prosodySidechainName", nullptr);
                                }
                                else if (res >= 10)
                                {
                                    auto allTr = te::getAudioTracks (safePop->edit);
                                    const int idx = res - 10;
                                    if (idx >= 0 && idx < allTr.size() && allTr[idx] != nullptr)
                                    {
                                        safePop->existing->setSidechainSourceID (allTr[idx]->itemID);
                                        safePop->existing->state.setProperty ("prosodySidechainName", allTr[idx]->getName(), nullptr);
                                    }
                                }
                                safePop->edit.restartPlayback();
                                if (safePop->changedCb) safePop->changedCb();
                                safePop->dismissPopover();
                            });
                        };
                        addAndMakeVisible (sidechainBtn);
                    }
                }
            }

            // Auto-focused Spotlight search box
            searchBox.setTextToShowWhenEmpty (kind == SlotKind::Instrument
                                                  ? "Search instruments (Keyscape, Analog Lab, Moog)..."
                                                  : "Search Audio FX (1176, LA-3A, Waves, Lexicon)...",
                                              TabLogicTheme::kMutedCream.withAlpha (0.65f));
            searchBox.setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg);
            searchBox.setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
            searchBox.setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kAmberEdge.withAlpha (0.65f));
            searchBox.setFont (TabLogicTheme::uiFont (12.5f, false));
            searchBox.addListener (this);
            addAndMakeVisible (searchBox);

            // Smart Category pills
            juce::StringArray cats = (kind == SlotKind::Instrument)
                ? juce::StringArray { "All", "Synth", "Keys", "Drums", "Other" }
                : juce::StringArray { "All", "EQ", "Dynamics", "Reverb", "Delay", "Pitch/FX" };

            for (const auto& c : cats)
            {
                auto* b = new juce::TextButton (c);
                b->onClick = [this, c]
                {
                    selectedCategory = c;
                    updateFilterColours();
                    rebuildFilteredList();
                };
                categoryButtons.add (b);
                addAndMakeVisible (b);
            }

            // 1-Click UAD Stock & Pro-Q 4 Quick-Load Strip!
            struct QuickPick { const char* label; const char* needle; };
            const std::vector<QuickPick> quickPicks = (kind == SlotKind::AudioFx)
                ? std::vector<QuickPick> {
                    { "Pro-Q 4",   "Pro-Q 4" },
                    { "1176",      "UADx 1176 FET" },
                    { "LA-2A",     "UADx LA-2A Tube" },
                    { "LA-6176",   "UADx LA-6176" },
                    { "Pultec",    "UADx Pultec" },
                    { "Chambers",  "UADx Capitol Chambers" },
                    { "Galaxy",    "UADx Galaxy Tape" }
                }
                : std::vector<QuickPick> {
                    { "Keyscape",  "Keyscape" },
                    { "Electra 88","UADx Electra 88" },
                    { "Anthem",    "UADx Anthem" },
                    { "Analog Lab","Analog Lab" }
                };

            for (const auto& qp : quickPicks)
            {
                juce::PluginDescription match;
                if (findPluginByQuery (edit.engine, qp.needle, kind == SlotKind::Instrument, match, true))
                {
                    auto* qb = new juce::TextButton (qp.label);
                    const bool isUad = isUadPlugin (match);
                    qb->setColour (juce::TextButton::buttonColourId,
                                   isUad ? TabLogicTheme::kAmberTape.darker (0.48f) : TabLogicTheme::kForestAccent.darker (0.28f));
                    qb->setTooltip ("1-Click Stock Load: " + match.name + " [" + match.pluginFormatName + "]");
                    qb->onClick = [this, match]
                    {
                        if (alreadyActivated || (! isMasterTarget && track == nullptr)) return;
                        alreadyActivated = true;
                        auto cb = changedCb;
                        auto safeTrack = track;
                        const bool master = isMasterTarget;
                        auto safeExisting = existing;
                        auto k = kind;
                        auto& ed = edit;
                        dismissPopover();
                        juce::MessageManager::callAsync ([&ed, safeTrack, master, match, k, safeExisting, cb]
                        {
                            juce::String err;
                            te::ExternalPlugin* loaded = nullptr;
                            if (master)
                                loaded = loadMasterPluginIntoSlot (ed, match, safeExisting.get(), true, &err);
                            else if (safeTrack != nullptr)
                                loaded = loadPluginIntoSlot (ed, *safeTrack, match, k, safeExisting.get(), true, &err);
                            if (loaded == nullptr && err.isNotEmpty())
                                juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon, "Plugin Load Issue", err);
                            if (cb) cb();
                        });
                    };
                    quickStockBtns.add (qb);
                    addAndMakeVisible (qb);
                }
            }

            // Left Vendor ListBox (default to "All" at row 1, with "★ UAD Studio" pinned right at row 0!)
            vendorList.setModel (&vendorModel);
            vendorList.setRowHeight (24);
            vendorList.setColour (juce::ListBox::backgroundColourId, TabLogicTheme::kPanelDark);
            vendorList.setColour (juce::ListBox::outlineColourId, TabLogicTheme::kWalnutEdge);
            vendorList.selectRow (1);
            addAndMakeVisible (vendorList);

            // Right Plugin ListBox
            pluginList.setModel (&pluginModel);
            pluginList.setRowHeight (38);
            pluginList.setColour (juce::ListBox::backgroundColourId, TabLogicTheme::kForestBg);
            pluginList.setColour (juce::ListBox::outlineColourId, TabLogicTheme::kWalnutEdge);
            addAndMakeVisible (pluginList);

            // Bottom subtle footer link to full Plugin Manager / Scanner
            manageBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            manageBtn.onClick = [this]
            {
                auto cb = browseFullCb;
                auto k = kind;
                dismissPopover();
                if (cb) cb (k);
            };
            addAndMakeVisible (manageBtn);

            updateFilterColours();
            rebuildFilteredList();

            const int h = (existing != nullptr) ? 516 : 482;
            setSize (476, h);

            // Auto-focus search field right after CallOutBox shows
            juce::Component::SafePointer<PluginPickerPopover> safeThis (this);
            juce::MessageManager::callAsync ([safeThis]
            {
                if (safeThis != nullptr && safeThis->isShowing())
                    safeThis->searchBox.grabKeyboardFocus();
            });
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (TabLogicTheme::kPanelBg);
            g.setColour (TabLogicTheme::kWalnutEdge);
            g.drawRect (getLocalBounds(), 1);
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (10);

            auto top = a.removeFromTop (24);
            titleLabel.setBounds (top.removeFromLeft (110));
            fmtAuBtn.setBounds   (top.removeFromRight (36));
            top.removeFromRight (3);
            fmtVst3Btn.setBounds (top.removeFromRight (44));
            top.removeFromRight (3);
            fmtAllBtn.setBounds  (top.removeFromRight (34));
            top.removeFromRight (6);
            countLabel.setBounds (top);

            if (existing != nullptr)
            {
                a.removeFromTop (6);
                auto act = a.removeFromTop (26);
                if (kind == SlotKind::AudioFx)
                {
                    moveDnBtn.setBounds (act.removeFromRight (26));
                    act.removeFromRight (3);
                    moveUpBtn.setBounds (act.removeFromRight (26));
                    act.removeFromRight (4);
                    if (! isMasterTarget && track != nullptr)
                    {
                        sidechainBtn.setBounds (act.removeFromRight (76));
                        act.removeFromRight (4);
                    }
                }
                const int bw = (act.getWidth() - 8) / 3;
                openGuiBtn.setBounds (act.removeFromLeft (bw));
                act.removeFromLeft (4);
                bypassBtn.setBounds  (act.removeFromLeft (bw));
                act.removeFromLeft (4);
                removeBtn.setBounds  (act);
            }

            a.removeFromTop (6);
            searchBox.setBounds (a.removeFromTop (30));

            if (! quickStockBtns.isEmpty())
            {
                a.removeFromTop (6);
                auto qBar = a.removeFromTop (22);
                const int nq = quickStockBtns.size();
                const int qw = (qBar.getWidth() - (nq - 1) * 4) / juce::jmax (1, nq);
                for (int i = 0; i < nq; ++i)
                {
                    quickStockBtns[i]->setBounds (qBar.removeFromLeft (qw));
                    if (i + 1 < nq) qBar.removeFromLeft (4);
                }
            }

            a.removeFromTop (6);
            auto catBar = a.removeFromTop (22);
            const int numCats = categoryButtons.size();
            const int cw = (catBar.getWidth() - (numCats - 1) * 4) / juce::jmax (1, numCats);
            for (int i = 0; i < numCats; ++i)
            {
                categoryButtons[i]->setBounds (catBar.removeFromLeft (cw));
                if (i + 1 < numCats) catBar.removeFromLeft (4);
            }

            a.removeFromTop (6);
            auto foot = a.removeFromBottom (24);
            manageBtn.setBounds (foot);
            a.removeFromBottom (6);

            // Split: Left Vendors (130px) | Right Plugin Results
            vendorList.setBounds (a.removeFromLeft (130));
            a.removeFromLeft (6);
            pluginList.setBounds (a);
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::escapeKey)
            {
                dismissPopover();
                return true;
            }
            if (key == juce::KeyPress::downKey)
            {
                moveSelection (1);
                return true;
            }
            if (key == juce::KeyPress::upKey)
            {
                moveSelection (-1);
                return true;
            }
            if (key == juce::KeyPress::returnKey)
            {
                activateRow (pluginList.getSelectedRow());
                return true;
            }
            return false;
        }

    private:
        void textEditorTextChanged (juce::TextEditor&) override
        {
            rebuildFilteredList();
        }

        void textEditorReturnKeyPressed (juce::TextEditor&) override
        {
            activateRow (pluginList.getSelectedRow());
        }

        void textEditorEscapeKeyPressed (juce::TextEditor&) override
        {
            dismissPopover();
        }

        void moveSelection (int delta)
        {
            if (filtered.empty()) return;
            const int cur = pluginList.getSelectedRow();
            const int next = juce::jlimit (0, static_cast<int> (filtered.size()) - 1, (cur < 0 ? 0 : cur) + delta);
            pluginList.selectRow (next);
            pluginList.scrollToEnsureRowIsOnscreen (next);
        }

        void updateFilterColours()
        {
            auto mark = [] (juce::TextButton& b, bool on, juce::Colour onCol)
            {
                b.setColour (juce::TextButton::buttonColourId, on ? onCol : TabLogicTheme::kPanelDark);
            };
            mark (fmtAllBtn,  formatFilter == 0, TabLogicTheme::kMenuActive);
            mark (fmtVst3Btn, formatFilter == 1, TabLogicTheme::kAmberTape.darker (0.25f));
            mark (fmtAuBtn,   formatFilter == 2, TabLogicTheme::kForestAccent);

            for (auto* b : categoryButtons)
                mark (*b, b->getButtonText() == selectedCategory, TabLogicTheme::kMenuActive);
        }

        void rebuildFilteredList()
        {
            filtered.clear();
            const auto query = searchBox.getText().trim();
            const bool searching = query.isNotEmpty();

            const int vRow = vendorList.getSelectedRow();
            const juce::String selectedVendor = (vRow >= 0 && vRow < vendorRows.size()) ? vendorRows[vRow] : "All";

            auto passesCommon = [this, &query] (const juce::PluginDescription& d)
            {
                if (formatFilter == 1 && d.pluginFormatName != "VST3") return false;
                if (formatFilter == 2 && d.pluginFormatName != "AudioUnit") return false;
                if (selectedCategory != "All" && classifyPluginCategory (d, kind) != selectedCategory) return false;
                return matchesMultiWordQuery (d, query);
            };

            if (! searching && selectedVendor == "UAD Studio")
            {
                for (const auto& d : allMatching)
                    if (isUadPlugin (d) && passesCommon (d))
                        filtered.push_back (d);
            }
            else if (! searching && selectedVendor == "Recent")
            {
                for (const auto& recId : recentIds)
                {
                    for (const auto& d : allMatching)
                    {
                        if (d.createIdentifierString() == recId && passesCommon (d))
                        {
                            filtered.push_back (d);
                            break;
                        }
                    }
                }
            }
            else
            {
                // When searching, search across ALL vendors immediately (Spotlight behavior!)
                for (const auto& d : allMatching)
                {
                    if (! passesCommon (d))
                        continue;
                    if (! searching && selectedVendor != "All")
                    {
                        const auto v = d.manufacturerName.trim().isNotEmpty() ? d.manufacturerName.trim() : juce::String ("Other");
                        if (v != selectedVendor)
                            continue;
                    }
                    filtered.push_back (d);
                }

                // Rank exact prefix matches first when typing
                if (searching)
                {
                    const auto qLow = query.toLowerCase();
                    std::stable_sort (filtered.begin(), filtered.end(), [&qLow] (const auto& a, const auto& b)
                    {
                        const bool aPre = a.name.toLowerCase().startsWith (qLow);
                        const bool bPre = b.name.toLowerCase().startsWith (qLow);
                        if (aPre != bPre) return aPre;
                        const bool aSub = a.name.toLowerCase().contains (qLow);
                        const bool bSub = b.name.toLowerCase().contains (qLow);
                        if (aSub != bSub) return aSub;
                        return a.name.compareIgnoreCase (b.name) < 0;
                    });
                }
            }

            countLabel.setText (juce::String (filtered.size()) + " found", juce::dontSendNotification);
            pluginList.updateContent();
            if (! filtered.empty())
                pluginList.selectRow (0);
            pluginList.repaint();
        }

        void activateRow (int row)
        {
            if (alreadyActivated || (! isMasterTarget && track == nullptr)
                || row < 0 || row >= static_cast<int> (filtered.size()))
                return;
            alreadyActivated = true;

            const auto desc = filtered[static_cast<size_t> (row)];
            auto cb = changedCb;
            auto safeTrack = track;
            const bool master = isMasterTarget;
            auto safeExisting = existing;
            auto k = kind;
            auto& ed = edit;

            dismissPopover();

            juce::MessageManager::callAsync ([&ed, safeTrack, master, desc, k, safeExisting, cb]
            {
                juce::String err;
                te::ExternalPlugin* loaded = nullptr;
                if (master)
                    loaded = loadMasterPluginIntoSlot (ed, desc, safeExisting.get(), true, &err);
                else if (safeTrack != nullptr)
                    loaded = loadPluginIntoSlot (ed, *safeTrack, desc, k, safeExisting.get(), true, &err);
                if (loaded == nullptr && err.isNotEmpty())
                    juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon,
                                                            "Plugin Load Issue", err);
                if (cb) cb();
            });
        }

        void dismissPopover()
        {
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
        }

        struct VendorListModel : public juce::ListBoxModel
        {
            PluginPickerPopover& owner;
            explicit VendorListModel (PluginPickerPopover& o) : owner (o) {}

            int getNumRows() override { return owner.vendorRows.size(); }

            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (row < 0 || row >= owner.vendorRows.size()) return;
                if (selected)
                {
                    g.fillAll (TabLogicTheme::kMenuActive);
                    g.setColour (TabLogicTheme::kAmberTape);
                    g.fillRect (0, 0, 3, h);
                }
                const bool isUadRow = (row == 0);
                const bool isSpecial = (row <= 2);
                g.setColour (selected ? TabLogicTheme::kCreamText
                                      : (isUadRow ? TabLogicTheme::kAmberTape
                                                  : (isSpecial ? TabLogicTheme::kAmberCenter : TabLogicTheme::kMutedCream)));
                g.setFont (TabLogicTheme::uiFont (10.5f, selected || isSpecial));
                g.drawText (owner.vendorRows[row], 8, 0, w - 12, h, juce::Justification::centredLeft, true);
            }

            void selectedRowsChanged (int) override
            {
                owner.rebuildFilteredList();
            }
        };

        struct PluginListModel : public juce::ListBoxModel
        {
            PluginPickerPopover& owner;
            explicit PluginListModel (PluginPickerPopover& o) : owner (o) {}

            int getNumRows() override { return static_cast<int> (owner.filtered.size()); }

            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (row < 0 || row >= static_cast<int> (owner.filtered.size())) return;
                const auto& d = owner.filtered[static_cast<size_t> (row)];

                if (selected)
                {
                    g.fillAll (TabLogicTheme::kMenuActive.withAlpha (0.85f));
                    g.setColour (TabLogicTheme::kAmberTape);
                    g.fillRect (0, 0, 3, h);
                }
                else if (row % 2 == 1)
                {
                    g.fillAll (TabLogicTheme::kPanelDark.withAlpha (0.35f));
                }

                // Right-aligned format pill badge (VST3 amber / AU green)
                const bool isVst3 = (d.pluginFormatName == "VST3");
                const juce::String badge = isVst3 ? "VST3" : "AU";
                juce::Rectangle<float> badgeRect (static_cast<float> (w - 42), static_cast<float> (h) * 0.5f - 8.0f, 34.0f, 16.0f);
                g.setColour ((isVst3 ? TabLogicTheme::kAmberTape : TabLogicTheme::kForestAccent).withAlpha (0.25f));
                g.fillRoundedRectangle (badgeRect, 3.0f);
                g.setColour (isVst3 ? TabLogicTheme::kAmberTape : TabLogicTheme::kForestAccent.brighter (0.35f));
                g.setFont (TabLogicTheme::lcdFont (8.5f));
                g.drawText (badge, badgeRect.toNearestInt(), juce::Justification::centred);

                // Line 1: Plugin Name
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (12.0f, true));
                g.drawText (d.name, 10, 3, w - 58, 17, juce::Justification::centredLeft, true);

                // Line 2: Manufacturer + Category
                const auto cat = classifyPluginCategory (d, owner.kind);
                g.setColour (TabLogicTheme::kMutedCream);
                g.setFont (TabLogicTheme::uiFont (9.5f, false));
                g.drawText (d.manufacturerName + "  |  " + cat, 10, 20, w - 58, 14, juce::Justification::centredLeft, true);
            }

            void listBoxItemClicked (int row, const juce::MouseEvent&) override
            {
                owner.activateRow (row);
            }
        };

        bool alreadyActivated = false;

        te::Edit& edit;
        te::AudioTrack::Ptr track;
        bool isMasterTarget = false;
        SlotKind kind;
        te::ExternalPlugin::Ptr existing;
        std::function<void (SlotKind)> browseFullCb;
        std::function<void ()> changedCb;

        std::vector<juce::PluginDescription> allMatching;
        std::vector<juce::PluginDescription> filtered;
        juce::StringArray vendorRows;
        juce::StringArray recentIds;

        int formatFilter = 0; // 0 = All, 1 = VST3, 2 = AU
        juce::String selectedCategory = "All";

        juce::Label titleLabel;
        juce::Label countLabel;
        juce::TextButton fmtAllBtn  { "All" };
        juce::TextButton fmtVst3Btn { "VST3" };
        juce::TextButton fmtAuBtn   { "AU" };

        juce::TextButton openGuiBtn { "Open GUI" };
        juce::TextButton bypassBtn  { "Bypass" };
        juce::TextButton removeBtn  { "No Plug-in" };
        juce::TextButton moveUpBtn  { "Up" };
        juce::TextButton moveDnBtn  { "Dn" };
        juce::TextButton sidechainBtn { "SC: Off" };

        juce::TextEditor searchBox;
        juce::OwnedArray<juce::TextButton> quickStockBtns;
        juce::OwnedArray<juce::TextButton> categoryButtons;

        VendorListModel vendorModel;
        PluginListModel pluginModel;
        juce::ListBox vendorList { "Vendors", nullptr };
        juce::ListBox pluginList { "Plugins", nullptr };
        juce::TextButton manageBtn { "Open Full Plugin Manager / Scanner..." };
    };

    /** Launches the anchored Logic Pro 11–style Search Plug-ins popover cleanly from any track slot! */
    inline void showPluginSlotMenu (juce::Component* targetButton,
                                    te::Edit& edit,
                                    te::AudioTrack& track,
                                    SlotKind kind,
                                    te::ExternalPlugin* existingInSlot,
                                    std::function<void (SlotKind)> onBrowseFullList,
                                    std::function<void ()> onChanged)
    {
        auto content = std::make_unique<PluginPickerPopover> (
            edit, &track, kind, existingInSlot,
            std::move (onBrowseFullList),
            std::move (onChanged));

        auto anchor = targetButton != nullptr ? targetButton->getScreenBounds()
                                              : juce::Rectangle<int> (200, 200, 40, 24);
        juce::CallOutBox::launchAsynchronously (std::move (content), anchor, nullptr);
    }

    /** Returns true when this track is an Audio track (rather than Software Instrument / MIDI). */
    inline bool isAudioTrack (te::AudioTrack& track)
    {
        if (track.state.getProperty ("trackKind").toString().equalsIgnoreCase ("audio"))
            return true;
        if (track.state.getProperty ("trackKind").toString().equalsIgnoreCase ("software")
            || track.state.getProperty ("trackKind").toString().equalsIgnoreCase ("midi"))
            return false;
        if (getTrackInstrument (track) != nullptr)
            return false;
        bool hasWave = false, hasMidi = false;
        for (auto* c : track.getClips())
        {
            if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr) hasWave = true;
            if (dynamic_cast<te::MidiClip*> (c) != nullptr)      hasMidi = true;
        }
        if (hasWave && ! hasMidi) return true;
        const auto nm = track.getName().toLowerCase();
        return nm.contains ("vocal") || nm.contains ("vox") || nm.contains ("guitar")
               || nm.contains ("audio") || nm.contains ("mic");
    }

    /** Returns the active hardware audio input label assigned to this track (e.g. "In 1", "No Input"). */
    inline juce::String getTrackAudioInputLabel (te::Edit& edit, te::AudioTrack& track)
    {
        if (auto* ctx = edit.getCurrentPlaybackContext())
        {
            for (auto* inInst : ctx->getAllInputs())
                if (inInst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice && inInst->getTargets().contains (track.itemID))
                    return "In: " + inInst->getInputDevice().getName();
        }
        const auto saved = track.state.getProperty ("audioInputName").toString();
        return saved.isNotEmpty() ? ("In: " + saved) : "Input: None";
    }

    /** Shows Logic-style hardware Audio Input selector menu on an Audio track's Input slot! */
    inline void showAudioInputMenu (juce::Component* anchor,
                                    te::Edit& edit,
                                    te::AudioTrack& track,
                                    std::function<void ()> onChanged)
    {
        edit.getTransport().ensureContextAllocated();
        juce::PopupMenu m;
        m.addSectionHeader ("AUDIO INPUT SOURCE");

        juce::Array<te::InputDeviceInstance*> waveInputs;
        te::InputDeviceInstance* currentIn = nullptr;
        if (auto* ctx = edit.getCurrentPlaybackContext())
        {
            for (auto* inInst : ctx->getAllInputs())
            {
                if (inInst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
                {
                    waveInputs.add (inInst);
                    if (inInst->getTargets().contains (track.itemID))
                        currentIn = inInst;
                }
            }
        }

        m.addItem (1, "No Input", true, currentIn == nullptr);
        m.addSeparator();
        for (int i = 0; i < waveInputs.size(); ++i)
        {
            auto* inInst = waveInputs[i];
            m.addItem (10 + i, inInst->getInputDevice().getName(), true, inInst == currentIn);
        }
        if (waveInputs.isEmpty())
            m.addItem (999, "No Audio Inputs Enabled (Check Audio Settings)", false);

        m.addSeparator();
        m.addSectionHeader ("8-CH INTERFACE I/O  (CLARETT 8PREX / BEHRINGER)");
        m.addItem (900, "Inputs as Individual Mono Preamps (Ch 1-8+)");
        m.addItem (901, "Inputs as Stereo Pairs (1-2, 3-4, 5-6, 7-8)");
        m.addItem (902, "Switch Rig: Home Focusrite Clarett 8PreX");
        m.addItem (903, "Switch Rig: Church Behringer 8-Ch");

        auto safeTrack = te::AudioTrack::Ptr (&track);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor),
                         [&edit, safeTrack, onChanged] (int id)
        {
            if (safeTrack == nullptr || id <= 0) return;
            if (id == 900 || id == 901)
            {
                ProsodyAudioHardware::setInputChannelGrouping (edit.engine, id == 900);
                edit.getTransport().ensureContextAllocated();
                if (onChanged) onChanged();
                return;
            }
            if (id == 902 || id == 903)
            {
                ProsodyAudioHardware::switchToRigProfile (
                    edit.engine,
                    id == 902 ? ProsodyAudioHardware::RigProfile::HomeFocusriteClarett8PreX
                              : ProsodyAudioHardware::RigProfile::ChurchBehringer8Ch);
                edit.getTransport().ensureContextAllocated();
                if (onChanged) onChanged();
                return;
            }
            if (auto* ctx = edit.getCurrentPlaybackContext())
            {
                // Clear previous wave input targets for this track
                juce::Array<te::InputDeviceInstance*> waveIns;
                for (auto* inInst : ctx->getAllInputs())
                {
                    if (inInst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
                    {
                        waveIns.add (inInst);
                        if (inInst->getTargets().contains (safeTrack->itemID))
                            (void) inInst->removeTarget (safeTrack->itemID, &edit.getUndoManager());
                    }
                }
                if (id == 1)
                {
                    safeTrack->state.removeProperty ("audioInputName", nullptr);
                }
                else if (id >= 10 && (id - 10) < waveIns.size())
                {
                    auto* chosen = waveIns[id - 10];
                    (void) chosen->setTarget (safeTrack->itemID, true, &edit.getUndoManager(), 0);
                    safeTrack->state.setProperty ("audioInputName", chosen->getInputDevice().getName(), nullptr);
                }
            }
            if (onChanged) onChanged();
        });
    }

    /** Reorders an Audio FX plugin up (-1) or down (+1) in the channel strip, never touching the Instrument! */
    inline bool reorderTrackAudioFx (te::Edit& edit, te::AudioTrack& track, int fxSlotIdx, int deltaSteps)
    {
        auto fxs = getTrackAudioFx (track);
        if (fxSlotIdx < 0 || fxSlotIdx >= fxs.size())
            return false;
        const int targetSlot = juce::jlimit (0, fxs.size() - 1, fxSlotIdx + deltaSteps);
        if (targetSlot == fxSlotIdx)
            return false;

        auto* srcPlug = fxs[fxSlotIdx];
        auto* dstPlug = fxs[targetSlot];
        const int srcListIdx = track.pluginList.indexOf (srcPlug);
        const int dstListIdx = track.pluginList.indexOf (dstPlug);
        if (srcListIdx < 0 || dstListIdx < 0)
            return false;

        track.pluginList.state.moveChild (srcListIdx, dstListIdx, &edit.getUndoManager());
        edit.restartPlayback();
        return true;
    }

    /** Launches the Search Plug-ins popover targeting Stereo Out (Master Bus Audio FX)! */
    inline void showMasterPluginSlotMenu (juce::Component* targetButton,
                                          te::Edit& edit,
                                          te::ExternalPlugin* existingInSlot,
                                          std::function<void ()> onChanged)
    {
        auto content = std::make_unique<PluginPickerPopover> (
            edit, nullptr, SlotKind::AudioFx, existingInSlot,
            nullptr,
            std::move (onChanged));

        auto anchor = targetButton != nullptr ? targetButton->getScreenBounds()
                                              : juce::Rectangle<int> (200, 200, 40, 24);
        juce::CallOutBox::launchAsynchronously (std::move (content), anchor, nullptr);
    }
}
