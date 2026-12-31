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
                        public juce::SettableTooltipClient,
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
        bool didCrossTrackDrag = false;
        bool dragCopyMode = false;
        bool draggingMix = false;
        float mixStartNorm = 1.0f;
        te::AutomatableParameter::Ptr mixParam;

        std::function<void ()> onOpenGui;
        std::function<void ()> onToggleBypass;
        std::function<void ()> onOpenMenu;
        std::function<void ()> onRightClickMenu;
        std::function<void (int deltaSteps)> onReorderDelta;
        std::function<void (int deltaSteps)> onOptionCopyDelta;
        std::function<void (juce::Point<int> screenPos, bool copyMode)> onExternalDrop;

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

            // 500-Series Hardware Rack Module faceplate gradient + recessed rack mounting ears!
            if (kind == SlotKind::AudioFx)
            {
                // Dark recessed rack rails on left & right edges
                g.setColour (TabLogicTheme::kForestBg.darker (0.45f));
                g.fillRoundedRectangle (b, 3.5f);

                // Inner raised rack module faceplate (slightly inset horizontally for authentic rack-stack silhouette)
                auto face = b.reduced (hasPlugin ? 3.5f : 2.5f, 0.5f);
                juce::ColourGradient grad (bg.brighter (hasPlugin ? 0.11f : 0.04f), face.getX(), face.getY(),
                                           bg.darker   (hasPlugin ? 0.12f : 0.08f), face.getX(), face.getBottom(), false);
                g.setGradientFill (grad);
                g.fillRoundedRectangle (face, 3.0f);

                // Tiny brushed-metal rack mount screws on left/right ears for occupied FX modules!
                if (hasPlugin)
                {
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (0.28f));
                    g.fillEllipse (b.getX() + 1.0f, b.getCentreY() - 1.0f, 2.0f, 2.0f);
                    g.fillEllipse (b.getRight() - 3.0f, b.getCentreY() - 1.0f, 2.0f, 2.0f);

                    // Category-coded hardware module accent bar on left edge of faceplate
                    const auto low = labelText.toLowerCase();
                    juce::Colour catAccent (0xff66d687);
                    if (low.contains ("eq") || low.contains ("pro-q") || low.contains ("pultec") || low.contains ("1073"))
                        catAccent = juce::Colour (0xff46b5d8);
                    else if (low.contains ("verb") || low.contains ("valhalla") || low.contains ("room") || low.contains ("plate") || low.contains ("hall"))
                        catAccent = juce::Colour (0xffb56ef5);
                    else if (low.contains ("delay") || low.contains ("echo"))
                        catAccent = juce::Colour (0xff4dd0e1);
                    else if (low.contains ("sat") || low.contains ("tape") || low.contains ("tube") || low.contains ("drive") || low.contains ("dist") || low.contains ("chorus") || low.contains ("flang"))
                        catAccent = TabLogicTheme::kAmberTape;
                    else if (low.contains ("comp") || low.contains ("1176") || low.contains ("la-2a") || low.contains ("ssl") || low.contains ("limit"))
                        catAccent = juce::Colour (0xffe89c3e);

                    g.setColour (isBypassed ? TabLogicTheme::kMutedCream.withAlpha (0.25f) : catAccent.withAlpha (0.90f));
                    g.fillRoundedRectangle (face.getX() + 0.5f, face.getY() + 2.0f, 2.5f, face.getHeight() - 4.0f, 1.0f);

                    // Crisp 1px top brushed metallic highlight
                    g.setColour (juce::Colours::white.withAlpha (0.12f));
                    g.drawHorizontalLine (static_cast<int> (face.getY() + 1.0f), face.getX() + 3.0f, face.getRight() - 3.0f);
                }
            }
            else
            {
                juce::ColourGradient grad (bg.brighter (0.07f), b.getX(), b.getY(),
                                           bg.darker (0.10f),   b.getX(), b.getBottom(), false);
                g.setGradientFill (grad);
                g.fillRoundedRectangle (b, 4.0f);

                if (hasPlugin)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.09f));
                    g.drawHorizontalLine (static_cast<int> (b.getY() + 1.0f), b.getX() + 3.0f, b.getRight() - 3.0f);
                }
            }

            auto textArea = getLocalBounds().reduced (kind == SlotKind::AudioFx ? 8 : 5, 0);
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

            if (didCrossTrackDrag)
            {
                const juce::Colour col = dragCopyMode ? juce::Colour (0xff4ef5a8) : juce::Colour (0xff5cd4f2);
                g.setColour (col.withAlpha (0.22f));
                g.fillRoundedRectangle (b, 4.0f);
                g.setColour (col);
                g.drawRoundedRectangle (b, 4.0f, 1.5f);
                g.setFont (TabLogicTheme::lcdFont (7.8f));
                g.drawText (dragCopyMode ? "COPY -> TRACK" : "MOVE -> TRACK", b.toNearestInt(), juce::Justification::centred);
            }
            // Drag-to-reorder / Option+Drag-to-copy visual indicator on Audio FX slots!
            else if (didDragReorder && dragDeltaSteps != 0)
            {
                const juce::Colour col = dragCopyMode ? juce::Colour (0xff4ef5a8) : TabLogicTheme::kAmberTape;
                g.setColour (col.withAlpha (0.20f));
                g.fillRoundedRectangle (b, 4.0f);
                g.setColour (col);
                g.drawRoundedRectangle (b, 4.0f, 1.4f);
                const float lineY = (dragDeltaSteps < 0) ? (b.getY() + 1.0f) : (b.getBottom() - 1.0f);
                g.fillRect (b.getX() + 2.0f, lineY - 1.2f, b.getWidth() - 4.0f, 2.6f);

                const juce::String badge = juce::String (dragCopyMode ? "COPY " : "MOVE ")
                                         + (dragDeltaSteps < 0 ? "^" : "v")
                                         + juce::String (std::abs (dragDeltaSteps));
                g.setColour (TabLogicTheme::kForestBg.withAlpha (0.90f));
                auto br = juce::Rectangle<float> (b.getRight() - 48.0f, b.getCentreY() - 6.5f, 44.0f, 13.0f);
                g.fillRoundedRectangle (br, 3.0f);
                g.setColour (col);
                g.setFont (TabLogicTheme::lcdFont (8.0f));
                g.drawText (badge, br.toNearestInt(), juce::Justification::centred);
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
            didCrossTrackDrag = false;
            dragCopyMode = e.mods.isAltDown();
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
                if (onExternalDrop != nullptr && ! draggingMix
                    && (e.x < -12 || e.x > getWidth() + 12))
                {
                    didCrossTrackDrag = true;
                    didDragReorder = false;
                    dragCopyMode = e.mods.isAltDown();
                    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
                    repaint();
                    return;
                }
                if (didCrossTrackDrag)
                {
                    didCrossTrackDrag = false;
                    repaint();
                }
                if (! draggingMix && (onReorderDelta != nullptr || onOptionCopyDelta != nullptr) && std::abs (dy) >= 6)
                {
                    didDragReorder = true;
                    dragCopyMode = e.mods.isAltDown();
                    const int pitch = juce::jmax (18, getHeight() + 3);
                    int steps = static_cast<int> (std::round (static_cast<float> (dy) / static_cast<float> (pitch)));
                    if (steps == 0)
                        steps = (dy < 0) ? -1 : 1;
                    dragDeltaSteps = juce::jlimit (-4, 4, steps);
                    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
                    repaint();
                }
            }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            setMouseCursor (juce::MouseCursor::NormalCursor);
            if (draggingMix)
            {
                draggingMix = false;
                repaint();
                return;
            }
            if (didCrossTrackDrag && onExternalDrop != nullptr)
            {
                const bool copy = dragCopyMode;
                didCrossTrackDrag = false;
                didDragReorder = false;
                dragCopyMode = false;
                dragDeltaSteps = 0;
                repaint();
                onExternalDrop (localPointToGlobal (e.getPosition()), copy);
                return;
            }
            if (didDragReorder && dragDeltaSteps != 0)
            {
                const int steps = dragDeltaSteps;
                const bool copy = dragCopyMode;
                didDragReorder = false;
                dragCopyMode = false;
                dragDeltaSteps = 0;
                repaint();
                if (copy && onOptionCopyDelta != nullptr)
                    onOptionCopyDelta (steps);
                else if (onReorderDelta != nullptr)
                    onReorderDelta (steps);
                return;
            }
            didDragReorder = false;
            dragCopyMode = false;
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

            // Right-click occupied slot -> instant Logic Pro Context Menu (Delete / Bypass / Copy / Paste / Duplicate / Replace!)
            if (e.mods.isPopupMenu())
            {
                if (onRightClickMenu) onRightClickMenu();
                else if (onOpenMenu)  onOpenMenu();
                return;
            }

            // Direct left power-dot click OR Option-click toggles Bypass cleanly like Logic Pro 11!
            if (e.mods.isAltDown() || e.x <= 14)
            {
                if (onToggleBypass) onToggleBypass();
                return;
            }

            if (e.x >= getWidth() - 18)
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
    // Smart Musical Role, Guitar/Amp, Genre/Vibe Classifier & Multi-Word Search
    inline bool hayContainsAny (const juce::String& hay, std::initializer_list<const char*> needles)
    {
        for (const char* n : needles)
            if (hay.contains (n))
                return true;
        return false;
    }

    inline bool isGuitarAmpOrRigPlugin (const juce::String& hay)
    {
        // Exclude bass-dedicated Neural DSP / Ampeg suites and Ampex tape machines
        if (hayContainsAny (hay, { "darkglass", "parallax", "ampeg", "svt", "b-15", "bass amp", "ampex", "mantra" }))
            return false;

        if (hayContainsAny (hay, {
                "neural dsp", "archetype", "morgan amp", "morgan", "tone king",
                "mesa boogie", "mesa ", "mark iic", "fortin", "soldano", "slo-100",
                "petrucci", "plini", "cory wong", "john mayer", "mateus asato",
                "tim henson", "gojira", "nolly", "rabea", "abasi", "omega ampworks",
                "paradise guitar", "dream '65", "dream 65", "ruby '63", "ruby 63",
                "lion '68", "lion 68", "woodrow '55", "woodrow 55", "showtime '64", "showtime 64",
                "guitar rig", "amplitube", "helix", "bias fx", "bias amp", "th-u",
                "s-gear", "tonex", "neural amp", "mercuriall", "bogren", "kuassa",
                "nembrini", "scuffham", "two notes", "wall of sound", "genome",
                "waves gtr", "gtr3", "guitar", "amp room", "softube amp", "cabinet",
                "cabsim", "ir loader", "overdrive", "distortion", "fuzz",
                "tube screamer", "klon", "stomp", "wah", "pedal", "marshall",
                "fender", "matchless", "friedman", "diezel", "bogner", "crunch" }))
            return true;

        // Match standalone "amp" / "amps" without matching sample/clamp/stamp/damp/ampex
        if ((hay.contains (" amp") || hay.startsWith ("amp ") || hay.contains ("amps"))
            && ! hayContainsAny (hay, { "preamp", "sample", "clamp", "stamp", "damp", "ampex", "ramp" }))
            return true;

        return false;
    }

    inline juce::String classifyPluginCategory (const juce::PluginDescription& d, SlotKind kind)
    {
        const auto hay = (d.name + " " + d.category + " " + d.manufacturerName).toLowerCase();
        if (kind == SlotKind::Instrument)
        {
            if (hayContainsAny (hay, {
                    "drum", "perc", "kit", "beat", "groove", "superior", "ezdrummer",
                    "bfd", "battery", "ssd", "slate drum", "triaz", "spark", "808",
                    "909", "rhythm", "maschine", "modus", "xo ", "atlas" }))
                return "Drums";

            if (hayContainsAny (hay, {
                    "guitar", "ample guitar", "strum", "nylon", "banjo", "mandolin",
                    "ukulele", "picked", "telecaster", "stratocaster", "les paul" }))
                return "Guitar";

            if (hayContainsAny (hay, {
                    "bass", "trilian", "ample bass", "modo bass", "scarbee",
                    "minitaur", "sub 37", "sub phatty", "acid v", "acid ", "303",
                    "sublab", "subboom" }))
                return "Bass";

            if (hayContainsAny (hay, {
                    "piano", "keyscape", "addictive keys", "electra 88", "electra",
                    "rhodes", "wurli", "clav", "organ", "b3", "waterfall", "upright",
                    "grand", "stage-73", "mellotron", "cp-70", "lounge lizard",
                    "pianoteq", "noir", "una corda", "alicia", "ravenscroft",
                    "harpsichord", "celesta", "vibraphone", "marimba", "mallet",
                    "hammond", "farfisa", "vox continental", "solina", "key" }))
                return "Keys";

            if (hayContainsAny (hay, {
                    "string", "orch", "violin", "cello", "viola", "brass", "horn",
                    "trumpet", "trombone", "sax", "flute", "clarinet", "oboe",
                    "woodwind", "swam", "audio modeling", "choir", "vocal",
                    "ensemble", "symphony", "chamber", "harp", "cinestrings",
                    "bbc ", "crow hill" }))
                return "Strings";

            if (hayContainsAny (hay, {
                    "pad", "omnisphere", "ambient", "atmosphere", "shimmer", "drone",
                    "texture", "cloud", "ether", "labs", "spitfire", "aether",
                    "swell", "atmos", "nebula", "horizon", "lush" }))
                return "Pads";

            if (hayContainsAny (hay, {
                    "synth", "analog lab", "anthem", "polymax", "opal", "moog",
                    "minimoog", "prophet", "juno", "jun-6", "jupiter", "jup-8",
                    "ob-x", "ob-e", "arp", "oberheim", "serum", "diva", "pigments",
                    "vital", "massive", "absynth", "cherry audio", "buchla", "cs-80",
                    "dx7", "matrix", "mini v", "cz ", "sq80", "emulator", "synclavier",
                    "ba-1", "atoms", "wavetable", "modular", "eurorack", "zenology",
                    "nexus", "sylenth", "spire", "dune", "zebra", "hive", "repro",
                    "phase plant", "falcon", "surge", "dexed", "tal-u-no", "u-he",
                    "arturia", "analog" }))
                return "Synths";

            return "Other";
        }
        else
        {
            if (hayContainsAny (hay, {
                    "melodyne", "waves tune", "auto-tune", "autotune", "avox",
                    "topline vocal", "mantra", "nectar", "vocal", "vox", "deesser",
                    "de-esser", "sibilance", "doubler", "harmony", "harmonizer",
                    "pitch", "formant", "alterboy", "silk vocal", "fresh air",
                    "breath", "rvox", "voice", "antares", "celemony", "metatune",
                    "ovox" }))
                return "Vocal";

            if (hayContainsAny (hay, {
                    "ozone", "pro-l", "l1 ", "l2 ", "l3", "tg mastering", "mastering",
                    "masterdesk", "loudness", "insight", "tonal balance", "true peak",
                    "standardclip", "kclip", "inflator", "god particle", "youlean",
                    "stealth limiter", "elevate" }))
                return "Master";

            if (hayContainsAny (hay, {
                    "pro-q", "eq", "pultec", "helios", "1073", "1084", "api 550",
                    "api 560", "hitsville eq", "filter", "soothe", "gullfoss",
                    "tdr nova", "kirchhoff", "f6", "q10", "bax", "massive passive",
                    "tilt", "scheps" }))
                return "EQ";

            if (hayContainsAny (hay, {
                    "comp", "limit", "1176", "la-2a", "la-3a", "la-6176", "2500",
                    "dbx", "gate", "dynam", "maxim", "175", "176", "distressor",
                    "fairchild", "670", "cla-2a", "cla-76", "cla-3a", "pro-c",
                    "pro-mb", "pro-g", "c4", "c6", "shadow hills", "varimu",
                    "tube-tech", "cl 1b", "transient", "smack", "expander",
                    "bus comp", "ssl g", "vca", "fet", "opto" }))
                return "Compressor";

            if (hayContainsAny (hay, {
                    "delay", "h-delay", "echo", "galaxy tape", "re-201", "echoboy",
                    "timeless", "repeater", "ep-34", "bbd", "slap", "chrono",
                    "crystallizer", "replika", "comeback kid", "outer space" }))
                return "Delay";

            if (hayContainsAny (hay, {
                    "valhalla", "reverb", "chamber", "lexicon", "224", "480",
                    "plate", "emt", "140", "250", "hall", "spring", "room",
                    "space", "shimmer", "supermassive", "blackhole", "altiverb",
                    "seventh heaven", "liquidsonics", "pro-r", "raum", "neoverb",
                    "crystalline", "sound city", "hitsville reverb", "rverb",
                    "h-reverb", "verberate" }))
                return "Reverb";

            if (hayContainsAny (hay, {
                    "chorus", "flang", "phas", "tremolo", "vibrato", "rotary",
                    "leslie", "brigade", "studio d", "dimension", "panman",
                    "autopan", "microshift", "widener", "s1 ", "imager",
                    "stereo", "uni-vibe", "ring mod" }))
                return "Modulation";

            if (hayContainsAny (hay, {
                    "tape", "studer", "ampex", "oxide", "verve analog", "rc-20",
                    "saturn", "decapitator", "saturat", "warmth", "lo-fi", "lofi",
                    "vinyl", "cassette", "kramer", "j37", "bitcrush", "console",
                    "channel strip", "preamp", "tube", "exciter", "overdrive", "distort" }))
                return "Saturation";

            return "Other";
        }
    }

    inline juce::StringArray getCategoriesForKind (SlotKind kind, bool isAuxBus = false)
    {
        if (kind == SlotKind::Instrument)
            return { "All", "Keys", "Guitar", "Bass", "Synths", "Pads", "Drums", "Strings", "Other" };
        if (isAuxBus)
            return { "All", "Reverb", "Delay", "Modulation", "Saturation", "EQ", "Compressor", "Master" };
        return { "All", "EQ", "Compressor", "Reverb", "Delay", "Modulation", "Saturation", "Vocal", "Master" };
    }

    inline bool pluginMatchesCategory (const juce::PluginDescription& d, SlotKind kind, const juce::String& category)
    {
        if (category == "All" || category.isEmpty())
            return true;

        const auto primary = classifyPluginCategory (d, kind);
        if (primary == category)
            return true;

        const auto hay = (d.name + " " + d.category + " " + d.manufacturerName).toLowerCase();
        if (kind == SlotKind::Instrument)
        {
            if (category == "Keys" && hayContainsAny (hay, { "analog lab", "omnisphere", "labs", "spitfire", "crow hill", "kontakt" }))
                return true;
            if (category == "Pads" && hayContainsAny (hay, { "analog lab", "polymax", "anthem", "prophet", "juno", "diva", "pigments", "crow hill", "kontakt" }))
                return true;
            if (category == "Synths" && hayContainsAny (hay, { "omnisphere", "acid v", "aether" }))
                return true;
            if (category == "Bass" && hayContainsAny (hay, { "moog", "minimoog", "analog lab", "omnisphere", "kontakt" }))
                return true;
            if (category == "Strings" && hayContainsAny (hay, { "labs", "spitfire", "omnisphere", "kontakt" }))
                return true;
            if (category == "Guitar" && hayContainsAny (hay, { "ample sound", "kontakt", "omnisphere" }) && ! hay.contains ("bass"))
                return true;
        }
        else
        {
            if (category == "Master" && hayContainsAny (hay, { "shadow hills", "massive passive", "api 2500", "fairchild", "ampex", "studer", "pro-q", "pro-mb" }))
                return true;
            if (category == "Mod/Tape" && hayContainsAny (hay, { "galaxy tape", "supermassive", "juno" }))
                return true;
        }
        return false;
    }

    inline juce::StringArray getVibesForSelection (SlotKind kind, const juce::String& activeCategory)
    {
        if (kind == SlotKind::Instrument)
            return { "All", "Worship", "Pop / 80s", "Rock / Indie", "Cinematic", "Vintage", "Acoustic" };

        if (activeCategory == "Guitar")
            return { "All", "Amps", "Clean / Worship", "Crunch / Rock", "High Gain", "Pedals / Cab" };

        return { "All", "Worship", "Rock / Indie", "Pop / Modern", "Vintage", "Acoustic" };
    }

    inline bool pluginMatchesVibe (const juce::PluginDescription& d,
                                   SlotKind kind,
                                   const juce::String& activeCategory,
                                   const juce::String& vibe)
    {
        if (vibe == "All" || vibe.isEmpty())
            return true;

        const auto hay = (d.name + " " + d.category + " " + d.manufacturerName).toLowerCase();
        const auto primary = classifyPluginCategory (d, kind);

        if (kind == SlotKind::Instrument)
        {
            if (vibe == "Worship")
                return primary == "Keys" || primary == "Pads" || primary == "Strings"
                    || hayContainsAny (hay, { "keyscape", "omnisphere", "labs", "spitfire", "crow hill",
                                              "electra", "anthem", "polymax", "analog lab", "prophet",
                                              "juno", "waterfall", "b3", "organ", "aether", "diva", "pigments", "kontakt" });
            if (vibe == "Pop / 80s")
                return primary == "Synths" || primary == "Bass" || primary == "Drums"
                    || hayContainsAny (hay, { "juno", "jun-6", "jupiter", "jup-8", "dx7", "prophet",
                                              "polymax", "anthem", "opal", "analog lab", "acid", "serum",
                                              "pigments", "electra", "clav", "808", "909", "cherry audio", "ba-1" });
            if (vibe == "Rock / Indie")
                return primary == "Guitar" || primary == "Bass" || primary == "Drums"
                    || hayContainsAny (hay, { "waterfall", "b3", "organ", "rhodes", "wurli", "electra",
                                              "keyscape", "piano", "mellotron", "addictive", "upright" });
            if (vibe == "Cinematic")
                return primary == "Strings" || primary == "Pads"
                    || hayContainsAny (hay, { "omnisphere", "spitfire", "labs", "crow hill", "swam",
                                              "audio modeling", "kontakt", "absynth", "aether", "pigments", "piano" });
            if (vibe == "Vintage")
                return hayContainsAny (hay, { "electra", "waterfall", "b3", "organ", "moog", "minimoog",
                                              "rhodes", "wurli", "clav", "mellotron", "analog", "prophet",
                                              "juno", "jupiter", "arp", "oberheim", "cs-80", "cherry audio",
                                              "arturia", "keyscape", "addictive keys", "acid", "upright" });
            if (vibe == "Acoustic")
                return primary == "Strings" || primary == "Guitar"
                    || hayContainsAny (hay, { "keyscape", "addictive keys", "piano", "grand", "upright",
                                              "addictive drums", "acoustic", "nylon", "swam", "audio modeling",
                                              "spitfire", "labs", "crow hill", "ample" });
            return true;
        }

        // Audio FX Guitar sub-styles
        if (activeCategory == "Guitar")
        {
            if (vibe == "Amps")
                return hayContainsAny (hay, {
                    "neural dsp", "archetype", "morgan", "tone king", "mesa", "mark iic",
                    "fortin", "soldano", "slo-100", "petrucci", "plini", "cory wong",
                    "john mayer", "mateus asato", "tim henson", "gojira", "nolly", "rabea",
                    "abasi", "dream '65", "dream 65", "ruby '63", "ruby 63", "lion '68", "lion 68",
                    "woodrow", "showtime", "paradise guitar", "guitar rig", "amplitube",
                    "helix", "tonex", "s-gear", "th-u", "bias", "amp" });
            if (vibe == "Clean / Worship")
                return hayContainsAny (hay, {
                    "morgan", "tone king", "dream '65", "dream 65", "ruby '63", "ruby 63",
                    "showtime", "woodrow", "cory wong", "john mayer", "mateus asato",
                    "plini", "paradise guitar", "matchless", "fender", "vox", "ac30",
                    "deluxe", "twin", "clean", "s-gear", "guitar rig", "amplitube", "helix" });
            if (vibe == "Crunch / Rock")
                return hayContainsAny (hay, {
                    "lion '68", "lion 68", "marshall", "plexi", "morgan", "woodrow",
                    "plini", "asato", "tim henson", "soldano", "paradise guitar", "mesa",
                    "friedman", "guitar rig", "amplitube", "helix", "crunch" });
            if (vibe == "High Gain")
                return hayContainsAny (hay, {
                    "mesa", "mark iic", "fortin", "nameless", "soldano", "slo-100",
                    "petrucci", "gojira", "nolly", "rabea", "abasi", "plini",
                    "diezel", "bogren", "stl ", "metal", "high gain", "lead" });
            if (vibe == "Pedals / Cab")
                return hayContainsAny (hay, {
                    "cab", "cabinet", "ir ", "two notes", "wall of sound", "overdrive",
                    "distortion", "fuzz", "screamer", "klon", "pedal", "stomp", "wah",
                    "paradise guitar", "guitar rig", "amplitube", "helix" });
            return true;
        }

        // General Audio FX Vibes
        if (vibe == "Worship")
            return primary == "Reverb" || primary == "Delay" || primary == "EQ"
                || hayContainsAny (hay, { "valhalla", "lexicon", "capitol", "h-delay", "galaxy",
                                          "morgan", "tone king", "dream", "ruby", "pro-q", "la-2a",
                                          "1176", "pultec", "melodyne", "topline", "shimmer", "supermassive" });
        if (vibe == "Rock / Indie")
            return primary == "Guitar" || primary == "Bass" || primary == "Dynamics"
                || hayContainsAny (hay, { "1176", "distressor", "api", "ssl", "neve", "1073", "helios",
                                          "studer", "oxide", "decapitator", "saturn", "cla-", "pultec" });
        if (vibe == "Pop / Modern")
            return primary == "Vocals" || primary == "Master" || primary == "EQ"
                || hayContainsAny (hay, { "pro-q", "pro-c", "pro-l", "pro-mb", "ozone", "melodyne",
                                          "waves tune", "topline", "mantra", "fresh air", "soothe",
                                          "valhalla", "h-delay", "la-2a", "1176", "rvox" });
        if (vibe == "Vintage")
            return primary == "Mod/Tape"
                || hayContainsAny (hay, { "pultec", "helios", "1073", "la-2a", "la-3a", "1176", "la-6176",
                                          "fairchild", "670", "studer", "ampex", "oxide", "verve", "galaxy",
                                          "capitol", "lexicon", "pure plate", "hitsville", "sound city",
                                          "brigade", "waterfall", "dream", "ruby", "woodrow", "lion", "tone king" });
        if (vibe == "Acoustic")
            return primary == "EQ" || primary == "Reverb" || primary == "Vocals"
                || hayContainsAny (hay, { "la-2a", "pultec", "pro-q", "capitol", "pure plate",
                                          "lexicon", "valhalla", "sound city", "melodyne", "soothe" });
        return true;
    }

    inline juce::String getPluginSubTag (const juce::PluginDescription& d, SlotKind kind)
    {
        const auto hay = (d.name + " " + d.category + " " + d.manufacturerName).toLowerCase();
        if (kind == SlotKind::AudioFx && classifyPluginCategory (d, kind) == "Guitar")
        {
            if (hayContainsAny (hay, { "mesa", "mark iic", "fortin", "nameless", "soldano", "slo-100",
                                       "petrucci", "gojira", "nolly", "rabea", "abasi", "diezel", "bogren", "metal" }))
                return "High Gain Amp";
            if (hayContainsAny (hay, { "plini", "tim henson", "lion '68", "lion 68", "marshall", "plexi", "friedman", "crunch" }))
                return "Crunch / Rock Amp";
            if (pluginMatchesVibe (d, kind, "Guitar", "Clean / Worship")) return "Clean / Worship Amp";
            if (pluginMatchesVibe (d, kind, "Guitar", "Pedals / Cab"))    return "Pedal / Cab";
            return "Guitar Amp";
        }
        if (kind == SlotKind::Instrument)
        {
            if (pluginMatchesVibe (d, kind, "All", "Worship"))      return "Worship";
            if (pluginMatchesVibe (d, kind, "All", "Pop / 80s"))    return "Pop / 80s";
            if (pluginMatchesVibe (d, kind, "All", "Acoustic"))     return "Acoustic";
            if (pluginMatchesVibe (d, kind, "All", "Rock / Indie")) return "Rock / Indie";
            if (pluginMatchesVibe (d, kind, "All", "Vintage"))      return "Vintage";
            if (pluginMatchesVibe (d, kind, "All", "Cinematic"))    return "Cinematic";
        }
        return {};
    }

    inline std::vector<juce::PluginDescription> dedupeBestPlugins (const std::vector<juce::PluginDescription>& input)
    {
        std::vector<juce::PluginDescription> result;
        std::map<juce::String, size_t> indexByKey;
        for (const auto& d : input)
        {
            const auto key = d.name.trim().toLowerCase() + "|" + d.manufacturerName.trim().toLowerCase();
            auto it = indexByKey.find (key);
            if (it == indexByKey.end())
            {
                indexByKey[key] = result.size();
                result.push_back (d);
            }
            else if (d.pluginFormatName == "VST3" && result[it->second].pluginFormatName != "VST3")
            {
                result[it->second] = d; // Prefer VST3 when both AU and VST3 exist
            }
        }
        return result;
    }

    inline bool matchesMultiWordQuery (const juce::PluginDescription& d, const juce::String& query)
    {
        const auto trimmed = query.trim().toLowerCase();
        if (trimmed.isEmpty())
            return true;

        const auto kind = d.isInstrument ? SlotKind::Instrument : SlotKind::AudioFx;
        const auto cat  = classifyPluginCategory (d, kind);
        const auto sub  = getPluginSubTag (d, kind);
        juce::String vibeHints;
        for (const auto& v : getVibesForSelection (kind, cat))
            if (v != "All" && pluginMatchesVibe (d, kind, cat, v))
                vibeHints << " " << v;

        const auto hay = (d.name + " " + d.manufacturerName + " " + d.pluginFormatName
                          + " " + d.category + " " + cat + " " + sub + " " + vibeHints).toLowerCase();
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

    inline double getPluginLatencyMs (te::ExternalPlugin* ext)
    {
        if (ext == nullptr || ! ext->isEnabled())
            return 0.0;
        if (auto* inst = ext->getAudioPluginInstance())
        {
            const double sr = juce::jmax (44100.0, inst->getSampleRate());
            const int samps = inst->getLatencySamples();
            if (samps > 0)
                return (static_cast<double> (samps) / sr) * 1000.0;
        }
        return 0.0;
    }

    inline double getTrackLatencyMs (te::AudioTrack& track)
    {
        double total = 0.0;
        for (auto* p : track.pluginList)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                total += getPluginLatencyMs (ext);
        return total;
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
     * Musical & Genre-Aware Plugin Picker Popover (Studio Inspector, Mixer & Stage):
     *  - Auto-focused Spotlight search box (matches names, makers, roles, amps & genres!)
     *  - Smart Format pills: Best (deduped VST3/AU) | VST3 | AU | All
     *  - Instrument Roles: All | Keys | Guitar | Bass | Synths | Pads | Drums | Strings | Other
     *  - Audio FX Roles:   All | Guitar | Bass | Vocals | EQ | Dynamics | Reverb | Delay | Mod/Tape | Master
     *  - Dynamic Vibe / Genre / Guitar-Amp Style bar right below categories
     *  - Context-aware 1-click Favorites strip (switches to Guitar Amps when Guitar FX is selected!)
     *  - Dynamic Brand sidebar showing only matching makers + live counts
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

            isAuxBusTarget = (track != nullptr && static_cast<int> (track->state.getProperty ("auxBusIndex", -1)) >= 0);

            // Title & count
            titleLabel.setText (kind == SlotKind::Instrument ? "INSTRUMENTS"
                                : (isAuxBusTarget ? "BUS FX" : "AUDIO FX"),
                                juce::dontSendNotification);
            titleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
            titleLabel.setColour (juce::Label::textColourId,
                                  kind == SlotKind::Instrument ? TabLogicTheme::kPlaySurfaceBdr.brighter (0.45f)
                                                               : TabLogicTheme::kAmberTape);
            addAndMakeVisible (titleLabel);

            countLabel.setFont (TabLogicTheme::lcdFont (10.0f));
            countLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
            countLabel.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (countLabel);

            // Format pills (Best | VST3 | AU | All) - defaults to Best (deduped) so plugins never show twice!
            auto setupFmtBtn = [this] (juce::TextButton& b, int mode, const juce::String& tip)
            {
                b.setTooltip (tip);
                b.onClick = [this, mode]
                {
                    formatFilter = mode;
                    updateFilterColours();
                    rebuildVendorsAndList();
                };
                addAndMakeVisible (b);
            };
            setupFmtBtn (fmtBestBtn, 0, "Deduplicated list (1 entry per plugin, preferring VST3)");
            setupFmtBtn (fmtVst3Btn, 1, "Show VST3 plugins only");
            setupFmtBtn (fmtAuBtn,   2, "Show AudioUnit (AU) plugins only");
            setupFmtBtn (fmtAllBtn,  3, "Show both VST3 and AU duplicates");

            // Occupied-slot quick action bar
            if (existing != nullptr)
            {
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
            searchBox.setTextToShowWhenEmpty (
                kind == SlotKind::Instrument
                    ? "Search instruments, roles, or genres (e.g. keys, guitar, bass, worship, 80s)..."
                    : (isAuxBusTarget
                        ? "Search Bus FX (e.g. reverb, valhalla, delay, echo, chorus, saturation, tape, comp)..."
                        : "Search Audio FX (e.g. pro-q, 1176, reverb, delay, chorus, saturation, vocal)..."),
                TabLogicTheme::kMutedCream.withAlpha (0.65f));
            searchBox.setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg);
            searchBox.setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
            searchBox.setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kAmberEdge.withAlpha (0.65f));
            searchBox.setFont (TabLogicTheme::uiFont (12.0f, false));
            searchBox.addListener (this);
            addAndMakeVisible (searchBox);

            // Row prefix labels
            auto styleRowTag = [this] (juce::Label& lbl, const juce::String& txt)
            {
                lbl.setText (txt, juce::dontSendNotification);
                lbl.setFont (TabLogicTheme::lcdFont (8.5f));
                lbl.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream.withAlpha (0.78f));
                lbl.setJustificationType (juce::Justification::centredLeft);
                addAndMakeVisible (lbl);
            };
            styleRowTag (catRowLabel,  kind == SlotKind::Instrument ? "TYPE" : "ROLE");
            styleRowTag (vibeRowLabel, "VIBE");
            styleRowTag (favRowLabel,  "FAVS");

            // Musical Role / Category pills (Aux Bus strips omit Guitar/Bass/Vocals!)
            for (const auto& c : getCategoriesForKind (kind, isAuxBusTarget))
            {
                auto* b = new juce::TextButton (c);
                b->onClick = [this, c]
                {
                    selectedCategory = c;
                    selectedVibe = "All";
                    rebuildVibeButtons();
                    rebuildQuickPickButtons();
                    updateFilterColours();
                    rebuildVendorsAndList();
                    resized();
                };
                categoryButtons.add (b);
                addAndMakeVisible (b);
            }

            rebuildVibeButtons();
            rebuildQuickPickButtons();

            // Left Dynamic Brand ListBox
            vendorList.setModel (&vendorModel);
            vendorList.setRowHeight (24);
            vendorList.setColour (juce::ListBox::backgroundColourId, TabLogicTheme::kPanelDark);
            vendorList.setColour (juce::ListBox::outlineColourId, TabLogicTheme::kWalnutEdge);
            addAndMakeVisible (vendorList);

            // Right Plugin ListBox
            pluginList.setModel (&pluginModel);
            pluginList.setRowHeight (40);
            pluginList.setColour (juce::ListBox::backgroundColourId, TabLogicTheme::kForestBg);
            pluginList.setColour (juce::ListBox::outlineColourId, TabLogicTheme::kWalnutEdge);
            addAndMakeVisible (pluginList);

            // Footer: Reset Filters + Full Plugin Manager
            resetFiltersBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            resetFiltersBtn.onClick = [this]
            {
                selectedCategory = "All";
                selectedVibe = "All";
                selectedVendorKey = "All";
                searchBox.setText ({}, juce::dontSendNotification);
                rebuildVibeButtons();
                rebuildQuickPickButtons();
                updateFilterColours();
                rebuildVendorsAndList();
                resized();
            };
            addAndMakeVisible (resetFiltersBtn);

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
            rebuildVendorsAndList();

            const int h = (existing != nullptr) ? 566 : 532;
            setSize (648, h);

            juce::Component::SafePointer<PluginPickerPopover> safeThis (this);
            juce::MessageManager::callAsync ([safeThis]
            {
                if (safeThis != nullptr && safeThis->isShowing())
                    safeThis->searchBox.grabKeyboardFocus();
            });
        }

        void selectCategoryForTest (const juce::String& cat)
        {
            selectedCategory = cat;
            selectedVibe = "All";
            selectedVendorKey = "All";
            rebuildVibeButtons();
            rebuildQuickPickButtons();
            updateFilterColours();
            rebuildVendorsAndList();
            resized();
        }

        void selectVibeForTest (const juce::String& vibe)
        {
            selectedVibe = vibe;
            updateFilterColours();
            rebuildVendorsAndList();
            resized();
        }

        int getFilteredCount() const noexcept { return static_cast<int> (filtered.size()); }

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
            titleLabel.setBounds (top.removeFromLeft (140));
            fmtAllBtn.setBounds  (top.removeFromRight (32));
            top.removeFromRight (3);
            fmtAuBtn.setBounds   (top.removeFromRight (32));
            top.removeFromRight (3);
            fmtVst3Btn.setBounds (top.removeFromRight (42));
            top.removeFromRight (3);
            fmtBestBtn.setBounds (top.removeFromRight (42));
            top.removeFromRight (8);
            countLabel.setBounds (top);

            if (existing != nullptr)
            {
                a.removeFromTop (6);
                auto act = a.removeFromTop (26);
                if (kind == SlotKind::AudioFx)
                {
                    moveDnBtn.setBounds (act.removeFromRight (28));
                    act.removeFromRight (3);
                    moveUpBtn.setBounds (act.removeFromRight (28));
                    act.removeFromRight (4);
                    if (! isMasterTarget && track != nullptr)
                    {
                        sidechainBtn.setBounds (act.removeFromRight (84));
                        act.removeFromRight (4);
                    }
                }
                const int bw = (act.getWidth() - 4) / 2;
                bypassBtn.setBounds  (act.removeFromLeft (bw));
                act.removeFromLeft (4);
                removeBtn.setBounds  (act);
            }

            a.removeFromTop (6);
            searchBox.setBounds (a.removeFromTop (30));

            auto layoutProportionalPills = [] (juce::Rectangle<int> row,
                                               juce::OwnedArray<juce::TextButton>& btns,
                                               int gap)
            {
                if (btns.isEmpty()) return;
                const int n = btns.size();
                const int availW = juce::jmax (1, row.getWidth() - (n - 1) * gap);
                juce::Array<int> weights;
                int totalWeight = 0;
                for (auto* b : btns)
                {
                    const int w = juce::jmax (34, b->getButtonText().length() * 7 + 16);
                    weights.add (w);
                    totalWeight += w;
                }
                int usedX = 0;
                for (int i = 0; i < n; ++i)
                {
                    const int bw = (i + 1 == n)
                        ? juce::jmax (24, row.getWidth() - usedX)
                        : juce::jmax (24, (availW * weights[i]) / juce::jmax (1, totalWeight));
                    btns[i]->setBounds (row.getX() + usedX, row.getY(), bw, row.getHeight());
                    usedX += bw + gap;
                }
            };

            // Musical Role / Category row
            a.removeFromTop (6);
            auto catRow = a.removeFromTop (24);
            catRowLabel.setBounds (catRow.removeFromLeft (38));
            layoutProportionalPills (catRow, categoryButtons, 3);

            // Genre / Vibe row (Instruments only — removed for Audio FX so the rack picker stays clean!)
            if (kind == SlotKind::Instrument && ! vibeButtons.isEmpty())
            {
                vibeRowLabel.setVisible (true);
                a.removeFromTop (5);
                auto vibeRow = a.removeFromTop (22);
                vibeRowLabel.setBounds (vibeRow.removeFromLeft (38));
                layoutProportionalPills (vibeRow, vibeButtons, 3);
            }
            else
            {
                vibeRowLabel.setVisible (false);
            }

            // 1-Click Favorites row (context-aware!)
            if (! quickStockBtns.isEmpty())
            {
                favRowLabel.setVisible (true);
                a.removeFromTop (5);
                auto qBar = a.removeFromTop (22);
                favRowLabel.setBounds (qBar.removeFromLeft (38));
                layoutProportionalPills (qBar, quickStockBtns, 4);
            }
            else
            {
                favRowLabel.setVisible (false);
            }

            a.removeFromTop (7);
            auto foot = a.removeFromBottom (24);
            resetFiltersBtn.setBounds (foot.removeFromLeft (106));
            foot.removeFromLeft (6);
            manageBtn.setBounds (foot);
            a.removeFromBottom (6);

            // Split: Left Dynamic Brands (172px) | Right Plugin Results
            vendorList.setBounds (a.removeFromLeft (172));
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
        struct VendorRow
        {
            juce::String key;
            juce::String displayLabel;
            int count = 0;
            bool isSpecial = false;
            bool isUad = false;
        };

        void textEditorTextChanged (juce::TextEditor&) override
        {
            rebuildFilteredListOnly();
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

        void rebuildVibeButtons()
        {
            vibeButtons.clear();
            if (kind == SlotKind::AudioFx)
            {
                selectedVibe = "All";
                vibeRowLabel.setVisible (false);
                return;
            }
            vibeRowLabel.setVisible (true);
            vibeRowLabel.setText ("VIBE", juce::dontSendNotification);
            for (const auto& v : getVibesForSelection (kind, selectedCategory))
            {
                auto* b = new juce::TextButton (v);
                b->onClick = [this, v]
                {
                    selectedVibe = v;
                    updateFilterColours();
                    rebuildVendorsAndList();
                };
                vibeButtons.add (b);
                addAndMakeVisible (b);
            }
        }

        void rebuildQuickPickButtons()
        {
            quickStockBtns.clear();
            struct QuickPick { const char* label; const char* needle; };
            std::vector<QuickPick> picks;
            if (kind == SlotKind::AudioFx)
            {
                if (selectedCategory == "Guitar")
                {
                    picks = {
                        { "Morgan",    "Morgan" },
                        { "Tone King", "Tone King" },
                        { "Plini",     "Plini" },
                        { "Mesa IIC+", "Mesa" },
                        { "Dream 65",  "Dream" },
                        { "Ruby 63",   "Ruby" },
                        { "Paradise",  "Paradise Guitar" },
                        { "Cory Wong", "Cory Wong" },
                        { "John Mayer","John Mayer" }
                    };
                }
                else if (selectedCategory == "Bass")
                {
                    picks = {
                        { "Darkglass", "Darkglass" },
                        { "Parallax",  "Parallax" },
                        { "Ampeg",     "Ampeg" },
                        { "RBass",     "RBass" },
                        { "LA-2A",     "UADx LA-2A" }
                    };
                }
                else if (selectedCategory == "Vocals")
                {
                    picks = {
                        { "Melodyne",  "Melodyne" },
                        { "Topline",   "Topline Vocal" },
                        { "Mantra",    "Mantra" },
                        { "Waves Tune","Waves Tune" },
                        { "LA-2A",     "UADx LA-2A" },
                        { "1176",      "UADx 1176" }
                    };
                }
                else
                {
                    picks = {
                        { "Pro-Q 4",   "Pro-Q 4" },
                        { "Morgan",    "Morgan" },
                        { "1176",      "UADx 1176 FET" },
                        { "LA-2A",     "UADx LA-2A Tube" },
                        { "Valhalla",  "Valhalla" },
                        { "H-Delay",   "H-Delay" },
                        { "Chambers",  "UADx Capitol Chambers" },
                        { "Melodyne",  "Melodyne" }
                    };
                }
            }
            else
            {
                picks = {
                    { "Keyscape",  "Keyscape" },
                    { "Electra 88","UADx Electra 88" },
                    { "Analog Lab","Analog Lab" },
                    { "Add. Drums","Addictive Drums" },
                    { "Anthem",    "UADx Anthem" },
                    { "Waterfall", "Waterfall" },
                    { "LABS",      "LABS" }
                };
            }

            for (const auto& qp : picks)
            {
                if (quickStockBtns.size() >= 6)
                    break;
                juce::PluginDescription match;
                if (findPluginByQuery (edit.engine, qp.needle, kind == SlotKind::Instrument, match, true))
                {
                    auto* qb = new juce::TextButton (qp.label);
                    const bool isUad = isUadPlugin (match);
                    const bool isGuitarAmp = (kind == SlotKind::AudioFx && classifyPluginCategory (match, kind) == "Guitar");
                    qb->setColour (juce::TextButton::buttonColourId,
                                   isGuitarAmp ? juce::Colour (0xff6b3e1f)
                                               : (isUad ? TabLogicTheme::kAmberTape.darker (0.48f)
                                                        : TabLogicTheme::kForestAccent.darker (0.28f)));
                    qb->setTooltip ("1-Click Load: " + match.name + " [" + match.pluginFormatName + "]");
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
        }

        void updateFilterColours()
        {
            auto mark = [] (juce::TextButton& b, bool on, juce::Colour onCol)
            {
                b.setColour (juce::TextButton::buttonColourId, on ? onCol : TabLogicTheme::kPanelDark);
                b.setColour (juce::TextButton::textColourOffId, on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream);
            };
            mark (fmtBestBtn, formatFilter == 0, TabLogicTheme::kForestAccent);
            mark (fmtVst3Btn, formatFilter == 1, TabLogicTheme::kAmberTape.darker (0.25f));
            mark (fmtAuBtn,   formatFilter == 2, TabLogicTheme::kForestAccent.darker (0.12f));
            mark (fmtAllBtn,  formatFilter == 3, TabLogicTheme::kMenuActive);

            for (auto* b : categoryButtons)
            {
                const bool on = (b->getButtonText() == selectedCategory);
                const bool isGuitarHighlight = (kind == SlotKind::AudioFx && b->getButtonText() == "Guitar");
                mark (*b, on, isGuitarHighlight ? juce::Colour (0xff8c5124) : TabLogicTheme::kMenuActive);
            }

            for (auto* b : vibeButtons)
            {
                const bool on = (b->getButtonText() == selectedVibe);
                mark (*b, on, TabLogicTheme::kAmberTape.darker (0.38f));
            }
        }

        std::vector<juce::PluginDescription> getFormatAndRoleFilteredPool() const
        {
            std::vector<juce::PluginDescription> pool;
            pool.reserve (allMatching.size());
            for (const auto& d : allMatching)
            {
                if (formatFilter == 1 && d.pluginFormatName != "VST3") continue;
                if (formatFilter == 2 && d.pluginFormatName != "AudioUnit") continue;
                if (! pluginMatchesCategory (d, kind, selectedCategory)) continue;
                if (! pluginMatchesVibe (d, kind, selectedCategory, selectedVibe)) continue;
                pool.push_back (d);
            }
            if (formatFilter == 0)
                pool = dedupeBestPlugins (pool);
            return pool;
        }

        void rebuildVendorsAndList()
        {
            const auto pool = getFormatAndRoleFilteredPool();

            // Count per manufacturer in current Category + Vibe pool
            int uadCount = 0;
            int recentCount = 0;
            std::map<juce::String, int> makerCounts;
            for (const auto& d : pool)
            {
                if (isUadPlugin (d)) ++uadCount;
                const auto v = d.manufacturerName.trim().isNotEmpty() ? d.manufacturerName.trim() : juce::String ("Other");
                makerCounts[v]++;
            }
            for (const auto& recId : recentIds)
            {
                for (const auto& d : pool)
                {
                    if (d.createIdentifierString() == recId)
                    {
                        ++recentCount;
                        break;
                    }
                }
            }

            vendorRows.clear();
            vendorRows.push_back ({ "All", "All Brands", static_cast<int> (pool.size()), true, false });
            if (recentCount > 0)
                vendorRows.push_back ({ "Recent", "Recent", recentCount, true, false });
            if (uadCount > 0)
                vendorRows.push_back ({ "UAD Studio", "UAD Studio", uadCount, true, true });

            for (const auto& kv : makerCounts)
                vendorRows.push_back ({ kv.first, kv.first, kv.second, false, false });

            int rowToSelect = 0;
            for (int i = 0; i < static_cast<int> (vendorRows.size()); ++i)
            {
                if (vendorRows[static_cast<size_t> (i)].key == selectedVendorKey)
                {
                    rowToSelect = i;
                    break;
                }
            }
            selectedVendorKey = vendorRows[static_cast<size_t> (rowToSelect)].key;

            suppressVendorSelectionCallback = true;
            vendorList.updateContent();
            vendorList.selectRow (rowToSelect);
            vendorList.repaint();
            suppressVendorSelectionCallback = false;

            rebuildFilteredListOnly();
        }

        void rebuildFilteredListOnly()
        {
            filtered.clear();
            const auto query = searchBox.getText().trim();
            const bool searching = query.isNotEmpty();

            const auto pool = getFormatAndRoleFilteredPool();

            if (! searching && selectedVendorKey == "UAD Studio")
            {
                for (const auto& d : pool)
                    if (isUadPlugin (d))
                        filtered.push_back (d);
            }
            else if (! searching && selectedVendorKey == "Recent")
            {
                for (const auto& recId : recentIds)
                {
                    for (const auto& d : pool)
                    {
                        if (d.createIdentifierString() == recId)
                        {
                            filtered.push_back (d);
                            break;
                        }
                    }
                }
            }
            else
            {
                for (const auto& d : pool)
                {
                    if (! matchesMultiWordQuery (d, query))
                        continue;
                    if (! searching && selectedVendorKey != "All")
                    {
                        const auto v = d.manufacturerName.trim().isNotEmpty() ? d.manufacturerName.trim() : juce::String ("Other");
                        if (v != selectedVendorKey)
                            continue;
                    }
                    filtered.push_back (d);
                }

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

            const bool anyFilter = (selectedCategory != "All" || selectedVibe != "All"
                                    || selectedVendorKey != "All" || searching);
            resetFiltersBtn.setEnabled (anyFilter);
            resetFiltersBtn.setAlpha (anyFilter ? 1.0f : 0.45f);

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

            int getNumRows() override { return static_cast<int> (owner.vendorRows.size()); }

            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (row < 0 || row >= static_cast<int> (owner.vendorRows.size())) return;
                const auto& vr = owner.vendorRows[static_cast<size_t> (row)];

                if (selected)
                {
                    g.fillAll (TabLogicTheme::kMenuActive);
                    g.setColour (TabLogicTheme::kAmberTape);
                    g.fillRect (0, 0, 3, h);
                }

                // Right-aligned live count badge
                const juce::String cntStr (vr.count);
                g.setColour (selected ? TabLogicTheme::kCreamText.withAlpha (0.85f)
                                      : TabLogicTheme::kMutedCream.withAlpha (0.60f));
                g.setFont (TabLogicTheme::lcdFont (8.5f));
                g.drawText (cntStr, w - 34, 0, 28, h, juce::Justification::centredRight, false);

                g.setColour (selected ? TabLogicTheme::kCreamText
                                      : (vr.isUad ? TabLogicTheme::kAmberTape
                                                  : (vr.isSpecial ? TabLogicTheme::kAmberCenter : TabLogicTheme::kMutedCream)));
                g.setFont (TabLogicTheme::uiFont (10.5f, selected || vr.isSpecial));
                g.drawText (vr.displayLabel, 8, 0, w - 42, h, juce::Justification::centredLeft, true);
            }

            void selectedRowsChanged (int lastRowSelected) override
            {
                if (owner.suppressVendorSelectionCallback) return;
                if (lastRowSelected >= 0 && lastRowSelected < static_cast<int> (owner.vendorRows.size()))
                {
                    owner.selectedVendorKey = owner.vendorRows[static_cast<size_t> (lastRowSelected)].key;
                    owner.rebuildFilteredListOnly();
                }
            }
        };

        struct PluginListModel : public juce::ListBoxModel
        {
            PluginPickerPopover& owner;
            explicit PluginListModel (PluginPickerPopover& o) : owner (o) {}

            int getNumRows() override { return static_cast<int> (owner.filtered.size()); }

            static juce::Colour accentForCategory (const juce::String& cat)
            {
                if (cat == "Guitar")   return juce::Colour (0xffd4823a);
                if (cat == "Bass")     return juce::Colour (0xff3a9e8f);
                if (cat == "Vocals")   return juce::Colour (0xffc96b84);
                if (cat == "Keys")     return TabLogicTheme::kForestAccent.brighter (0.25f);
                if (cat == "Synths")   return TabLogicTheme::kPlaySurfaceBdr.brighter (0.35f);
                if (cat == "Pads")     return juce::Colour (0xff5f8fd4);
                if (cat == "Drums")    return juce::Colour (0xffcf5a4a);
                if (cat == "Strings")  return juce::Colour (0xffb89b5e);
                if (cat == "Reverb" || cat == "Delay") return juce::Colour (0xff579bb8);
                return TabLogicTheme::kAmberTape;
            }

            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (row < 0 || row >= static_cast<int> (owner.filtered.size())) return;
                const auto& d = owner.filtered[static_cast<size_t> (row)];
                const auto cat = classifyPluginCategory (d, owner.kind);
                const auto catCol = accentForCategory (cat);

                if (selected)
                {
                    g.fillAll (TabLogicTheme::kMenuActive.withAlpha (0.88f));
                    g.setColour (catCol);
                    g.fillRect (0, 0, 3, h);
                }
                else
                {
                    if (row % 2 == 1)
                        g.fillAll (TabLogicTheme::kPanelDark.withAlpha (0.35f));
                    g.setColour (catCol.withAlpha (0.45f));
                    g.fillRect (0, 6, 2, h - 12);
                }

                // Right-aligned format pill badge (VST3 amber / AU green)
                const bool isVst3 = (d.pluginFormatName == "VST3");
                const juce::String badge = isVst3 ? "VST3" : "AU";
                juce::Rectangle<float> badgeRect (static_cast<float> (w - 44), static_cast<float> (h) * 0.5f - 8.0f, 34.0f, 16.0f);
                g.setColour ((isVst3 ? TabLogicTheme::kAmberTape : TabLogicTheme::kForestAccent).withAlpha (0.25f));
                g.fillRoundedRectangle (badgeRect, 3.0f);
                g.setColour (isVst3 ? TabLogicTheme::kAmberTape : TabLogicTheme::kForestAccent.brighter (0.35f));
                g.setFont (TabLogicTheme::lcdFont (8.5f));
                g.drawText (badge, badgeRect.toNearestInt(), juce::Justification::centred);

                // Line 1: Plugin Name
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (12.0f, true));
                g.drawText (d.name, 10, 4, w - 62, 17, juce::Justification::centredLeft, true);

                // Line 2: Manufacturer | Category | Optional Vibe/Amp sub-tag
                const auto subTag = getPluginSubTag (d, owner.kind);
                juce::String meta = d.manufacturerName + "  |  " + cat;
                if (subTag.isNotEmpty())
                    meta += "  |  " + subTag;
                g.setColour (TabLogicTheme::kMutedCream);
                g.setFont (TabLogicTheme::uiFont (9.5f, false));
                g.drawText (meta, 10, 21, w - 62, 14, juce::Justification::centredLeft, true);
            }

            void listBoxItemClicked (int row, const juce::MouseEvent&) override
            {
                owner.activateRow (row);
            }
        };

        bool alreadyActivated = false;
        bool suppressVendorSelectionCallback = false;

        te::Edit& edit;
        te::AudioTrack::Ptr track;
        bool isMasterTarget = false;
        SlotKind kind;
        te::ExternalPlugin::Ptr existing;
        std::function<void (SlotKind)> browseFullCb;
        std::function<void ()> changedCb;

        std::vector<juce::PluginDescription> allMatching;
        std::vector<juce::PluginDescription> filtered;
        std::vector<VendorRow> vendorRows;
        juce::StringArray recentIds;

        int formatFilter = 0; // 0 = Best (deduped), 1 = VST3, 2 = AU, 3 = All
        juce::String selectedCategory = "All";
        juce::String selectedVibe = "All";
        juce::String selectedVendorKey = "All";

        juce::Label titleLabel;
        juce::Label countLabel;
        juce::TextButton fmtBestBtn { "Best" };
        juce::TextButton fmtVst3Btn { "VST3" };
    public:
        ~PluginPickerPopover() override
        {
            if (anchorButtonRef != nullptr)
            {
                lastClosedAnchor() = anchorButtonRef;
                lastClosedTimeMs() = juce::Time::getMillisecondCounterHiRes();
            }
        }

        static juce::Component*& lastClosedAnchor()
        {
            static juce::Component* p = nullptr;
            return p;
        }
        static double& lastClosedTimeMs()
        {
            static double t = 0.0;
            return t;
        }
        static bool shouldToggleCloseFor (juce::Component* targetButton)
        {
            if (targetButton == nullptr) return false;
            const double elapsed = juce::Time::getMillisecondCounterHiRes() - lastClosedTimeMs();
            if (lastClosedAnchor() == targetButton && elapsed >= 0.0 && elapsed < 320.0)
            {
                lastClosedAnchor() = nullptr;
                return true;
            }
            return false;
        }

        juce::Component* anchorButtonRef = nullptr;

    private:
        bool isAuxBusTarget = false;
        juce::TextButton fmtAuBtn   { "AU" };
        juce::TextButton fmtAllBtn  { "All" };

        juce::TextButton bypassBtn    { "Bypass" };
        juce::TextButton removeBtn    { "No Plug-in" };
        juce::TextButton moveUpBtn    { "Up" };
        juce::TextButton moveDnBtn    { "Dn" };
        juce::TextButton sidechainBtn { "SC: Off" };

        juce::TextEditor searchBox;
        juce::Label catRowLabel;
        juce::Label vibeRowLabel;
        juce::Label favRowLabel;
        juce::OwnedArray<juce::TextButton> categoryButtons;
        juce::OwnedArray<juce::TextButton> vibeButtons;
        juce::OwnedArray<juce::TextButton> quickStockBtns;

        VendorListModel vendorModel;
        PluginListModel pluginModel;
        juce::ListBox vendorList { "Vendors", nullptr };
        juce::ListBox pluginList { "Plugins", nullptr };
        juce::TextButton resetFiltersBtn { "Reset Filters" };
        juce::TextButton manageBtn       { "Open Full Plugin Manager / Scanner..." };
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
        if (PluginPickerPopover::shouldToggleCloseFor (targetButton))
            return;

        auto content = std::make_unique<PluginPickerPopover> (
            edit, &track, kind, existingInSlot,
            std::move (onBrowseFullList),
            std::move (onChanged));
        content->anchorButtonRef = targetButton;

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

    /** Static clipboard for Logic-style Copy / Paste Plug-in Setting across any slot or track! */
    inline juce::ValueTree& copiedPluginState()
    {
        static juce::ValueTree clip;
        return clip;
    }

    /** Clones an Audio FX plugin (with exact settings) and inserts it at fxSlotIdx + deltaSteps (Logic Option+Drag!). */
    inline bool duplicateTrackAudioFx (te::Edit& edit, te::AudioTrack& track, int fxSlotIdx, int deltaSteps = 1)
    {
        auto fxs = getTrackAudioFx (track);
        if (fxSlotIdx < 0 || fxSlotIdx >= fxs.size())
            return false;

        auto* srcPlug = fxs[fxSlotIdx];
        if (srcPlug == nullptr) return false;
        srcPlug->flushPluginStateToValueTree();
        auto copyTree = srcPlug->state.createCopy();
        copyTree.removeProperty (te::IDs::id, nullptr);

        const int targetSlot = juce::jlimit (0, fxs.size(), fxSlotIdx + (deltaSteps >= 0 ? deltaSteps : (deltaSteps + 1)));
        int insertListIdx = track.pluginList.indexOf (srcPlug) + 1;
        if (targetSlot < fxs.size())
            insertListIdx = track.pluginList.indexOf (fxs[targetSlot]);
        else if (! fxs.isEmpty())
            insertListIdx = track.pluginList.indexOf (fxs.getLast()) + 1;

        if (auto newPlug = edit.getPluginCache().createNewPlugin (copyTree))
        {
            track.pluginList.insertPlugin (newPlug, insertListIdx, nullptr);
            edit.restartPlayback();
            return true;
        }
        return false;
    }

    /** 1-click Bypass / Enable all Audio FX plugins on a track (classic Logic/Pro Tools Mix A/B!). */
    inline bool toggleBypassAllAudioFx (te::AudioTrack& track)
    {
        auto fxs = getTrackAudioFx (track);
        if (fxs.isEmpty()) return false;
        bool anyEnabled = false;
        for (auto* p : fxs)
            if (p != nullptr && p->isEnabled()) { anyEnabled = true; break; }
        for (auto* p : fxs)
            if (p != nullptr) p->setEnabled (! anyEnabled);
        return ! anyEnabled;
    }

    /** Instant Logic Pro–style Right-Click Context Menu on any occupied Plugin Slot (Delete, Bypass, Copy/Paste, Duplicate, Move, Replace!). */
    inline void showOccupiedSlotContextMenu (juce::Component* targetButton,
                                             te::Edit& edit,
                                             te::AudioTrack* track,
                                             SlotKind kind,
                                             int fxSlotIdx,
                                             te::ExternalPlugin* existing,
                                             std::function<void ()> onReplacePicker,
                                             std::function<void ()> onChanged)
    {
        if (existing == nullptr) return;
        const bool isFx = (kind == SlotKind::AudioFx && track != nullptr && fxSlotIdx >= 0);
        const int numFx = isFx ? getTrackAudioFx (*track).size() : 0;

        juce::PopupMenu m;
        m.addSectionHeader (existing->getName());
        m.addItem (2, existing->isEnabled() ? "Bypass Plug-in   (Opt+Click)" : "Enable Plug-in   (Opt+Click)");
        m.addSeparator();
        m.addItem (3, "Copy Plug-in Setting");
        m.addItem (4, "Paste Plug-in Setting", copiedPluginState().isValid());
        if (isFx)
        {
            m.addItem (5, "Duplicate Plug-in   (Opt+Drag)");
            m.addSeparator();
            m.addItem (6, "Move Up in Chain",   fxSlotIdx > 0);
            m.addItem (7, "Move Down in Chain", fxSlotIdx + 1 < numFx);
        }
        m.addSeparator();
        m.addItem (8, "Replace Plug-in...");
        m.addItem (9, "Delete / Remove Plug-in");

        auto safePlug  = te::ExternalPlugin::Ptr (existing);
        auto safeTrack = te::AudioTrack::Ptr (track);
        auto anchor = targetButton != nullptr ? targetButton->getScreenBounds() : juce::Rectangle<int>();
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (anchor),
                         [&edit, safePlug, safeTrack, fxSlotIdx, onReplacePicker, onChanged] (int id)
        {
            if (id == 0 || safePlug == nullptr) return;
            if (id == 2)
            {
                safePlug->setEnabled (! safePlug->isEnabled());
                if (onChanged) onChanged();
            }
            else if (id == 3)
            {
                safePlug->flushPluginStateToValueTree();
                copiedPluginState() = safePlug->state.createCopy();
                copiedPluginState().removeProperty (te::IDs::id, nullptr);
            }
            else if (id == 4 && copiedPluginState().isValid() && safeTrack != nullptr)
            {
                const int idx = safeTrack->pluginList.indexOf (safePlug.get());
                auto pasteTree = copiedPluginState().createCopy();
                pasteTree.removeProperty (te::IDs::id, nullptr);
                if (auto pasted = edit.getPluginCache().createNewPlugin (pasteTree))
                {
                    safePlug->deleteFromParent();
                    safeTrack->pluginList.insertPlugin (pasted, juce::jmax (0, idx), nullptr);
                    edit.restartPlayback();
                    if (onChanged) onChanged();
                }
            }
            else if (id == 5 && safeTrack != nullptr)
            {
                if (duplicateTrackAudioFx (edit, *safeTrack, fxSlotIdx, 1))
                    if (onChanged) onChanged();
            }
            else if (id == 6 && safeTrack != nullptr)
            {
                if (reorderTrackAudioFx (edit, *safeTrack, fxSlotIdx, -1))
                    if (onChanged) onChanged();
            }
            else if (id == 7 && safeTrack != nullptr)
            {
                if (reorderTrackAudioFx (edit, *safeTrack, fxSlotIdx, 1))
                    if (onChanged) onChanged();
            }
            else if (id == 8)
            {
                if (onReplacePicker) onReplacePicker();
            }
            else if (id == 9)
            {
                safePlug->deleteFromParent();
                edit.restartPlayback();
                if (onChanged) onChanged();
            }
        });
    }

    /** Launches the Search Plug-ins popover targeting Stereo Out (Master Bus Audio FX)! */
    inline void showMasterPluginSlotMenu (juce::Component* targetButton,
                                          te::Edit& edit,
                                          te::ExternalPlugin* existingInSlot,
                                          std::function<void ()> onChanged)
    {
        if (PluginPickerPopover::shouldToggleCloseFor (targetButton))
            return;

        auto content = std::make_unique<PluginPickerPopover> (
            edit, nullptr, SlotKind::AudioFx, existingInSlot,
            nullptr,
            std::move (onChanged));
        content->anchorButtonRef = targetButton;

        auto anchor = targetButton != nullptr ? targetButton->getScreenBounds()
                                              : juce::Rectangle<int> (200, 200, 40, 24);
        juce::CallOutBox::launchAsynchronously (std::move (content), anchor, nullptr);
    }
}
