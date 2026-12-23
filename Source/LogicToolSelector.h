#pragma once

#include <JuceHeader.h>
#include "TabLogicLookAndFeel.h"

#include <functional>
#include <vector>

/**
 * Authentic Logic Pro Dual-Slot Tool Selector Capsule:
 *  - Compact joined hardware pill (82 x 22 px) split into two icon-only halves:
 *      [ Primary (Left-Click) ▾ | Secondary (Cmd-Click / Right-Click) ▾ ]
 *  - Crisp Retina-rendered vector tool icons in BOTH the capsule AND the PopupMenu!
 *  - Subtle amber glow on the right half when Command is held (just like Logic Pro!)
 *  - Zero noisy "L:" / "R:" text clutter or wide ComboBox dropdowns
 *  - Supports Logic Pro 'T' quick tool menu (double-tap T -> Pointer, or press single key)
 */
namespace TabLogicTools
{
    enum class ToolIcon
    {
        Pointer,
        Pencil,
        Brush,
        Scissors,
        Fade,
        Velocity,
        Eraser,
        Loop,
        ContextMenu
    };

    struct ToolOption
    {
        int id = 1;
        ToolIcon icon = ToolIcon::Pointer;
        juce::String name;
        juce::String shortcutHint; // e.g. "T", "P", "I", "E", "A", "B", "V", "L"
        bool secondaryOnly = false;
    };

    inline void drawToolIcon (juce::Graphics& g, ToolIcon icon, juce::Rectangle<float> area, juce::Colour col)
    {
        const float cx = area.getCentreX();
        const float cy = area.getCentreY();
        g.setColour (col);

        switch (icon)
        {
            case ToolIcon::Pointer:
            {
                juce::Path p;
                p.startNewSubPath (cx - 3.6f, cy - 5.6f);
                p.lineTo (cx - 3.6f, cy + 5.0f);
                p.lineTo (cx - 0.8f, cy + 2.4f);
                p.lineTo (cx + 1.1f, cy + 5.6f);
                p.lineTo (cx + 2.4f, cy + 4.9f);
                p.lineTo (cx + 0.6f, cy + 1.8f);
                p.lineTo (cx + 4.2f, cy + 1.5f);
                p.closeSubPath();
                g.fillPath (p);
                break;
            }
            case ToolIcon::Pencil:
            {
                juce::Path body;
                body.startNewSubPath (cx - 4.8f, cy + 4.8f);
                body.lineTo (cx - 3.6f, cy + 1.6f);
                body.lineTo (cx + 2.2f, cy - 4.2f);
                body.lineTo (cx + 4.4f, cy - 2.0f);
                body.lineTo (cx - 1.4f, cy + 3.8f);
                body.closeSubPath();
                g.strokePath (body, juce::PathStrokeType (1.25f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
                g.drawLine (cx + 1.0f, cy - 3.0f, cx + 3.2f, cy - 0.8f, 1.1f);
                g.fillEllipse (cx - 5.2f, cy + 3.6f, 2.0f, 2.0f);
                break;
            }
            case ToolIcon::Brush:
            {
                // Tapered handle + angled bristle tip
                g.drawLine (cx + 4.2f, cy - 4.5f, cx - 0.6f, cy + 0.3f, 2.1f);
                juce::Path tip;
                tip.startNewSubPath (cx - 0.4f, cy + 0.1f);
                tip.quadraticTo (cx - 3.8f, cy + 0.6f, cx - 4.8f, cy + 4.6f);
                tip.quadraticTo (cx - 0.5f, cy + 4.4f, cx + 0.6f, cy + 1.2f);
                tip.closeSubPath();
                g.fillPath (tip);
                break;
            }
            case ToolIcon::Scissors:
            {
                // Crossed blades + circular finger rings
                g.drawLine (cx - 4.2f, cy - 4.5f, cx + 2.4f, cy + 2.6f, 1.35f);
                g.drawLine (cx + 4.2f, cy - 4.5f, cx - 2.4f, cy + 2.6f, 1.35f);
                g.drawEllipse (cx - 5.2f, cy + 1.8f, 3.6f, 3.6f, 1.15f);
                g.drawEllipse (cx + 1.6f, cy + 1.8f, 3.6f, 3.6f, 1.15f);
                g.fillEllipse (cx - 0.9f, cy - 1.4f, 1.8f, 1.8f);
                break;
            }
            case ToolIcon::Fade:
            {
                // Logic Pro exponential fade curve icon with vertical boundary
                juce::Path curve;
                curve.startNewSubPath (cx - 5.0f, cy + 4.2f);
                curve.quadraticTo (cx - 1.5f, cy - 3.2f, cx + 4.8f, cy - 4.2f);
                g.strokePath (curve, juce::PathStrokeType (1.5f));
                g.drawLine (cx - 5.0f, cy + 4.2f, cx + 4.8f, cy + 4.2f, 1.0f);
                g.drawLine (cx + 4.8f, cy - 4.2f, cx + 4.8f, cy + 4.2f, 1.0f);
                g.fillEllipse (cx - 0.4f, cy - 2.2f, 2.6f, 2.6f);
                break;
            }
            case ToolIcon::Velocity:
            {
                // Crisp Logic Velocity "V" gauge with vertical bar
                juce::Path v;
                v.startNewSubPath (cx - 4.2f, cy - 4.2f);
                v.lineTo (cx - 0.8f, cy + 4.2f);
                v.lineTo (cx + 2.6f, cy - 4.2f);
                g.strokePath (v, juce::PathStrokeType (1.55f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
                g.drawLine (cx + 4.6f, cy - 4.0f, cx + 4.6f, cy + 4.2f, 1.3f);
                g.fillEllipse (cx + 3.4f, cy - 2.0f, 2.4f, 2.4f);
                break;
            }
            case ToolIcon::Eraser:
            {
                // Tilted Logic Pro two-tone eraser block
                juce::Path er;
                er.startNewSubPath (cx - 5.0f, cy + 1.4f);
                er.lineTo (cx + 0.6f, cy - 4.2f);
                er.lineTo (cx + 5.0f, cy + 0.2f);
                er.lineTo (cx - 0.6f, cy + 4.6f);
                er.lineTo (cx - 3.6f, cy + 4.6f);
                er.closeSubPath();
                g.strokePath (er, juce::PathStrokeType (1.25f));
                juce::Path tip;
                tip.startNewSubPath (cx - 5.0f, cy + 1.4f);
                tip.lineTo (cx - 2.2f, cy - 1.4f);
                tip.lineTo (cx + 2.0f, cy + 2.8f);
                tip.lineTo (cx - 0.6f, cy + 4.6f);
                tip.lineTo (cx - 3.6f, cy + 4.6f);
                tip.closeSubPath();
                g.fillPath (tip);
                break;
            }
            case ToolIcon::Loop:
            {
                // Crisp circular repeat loop arrow
                juce::Path arc;
                arc.addCentredArc (cx, cy, 4.2f, 4.2f, 0.0f, 0.55f, 5.45f, true);
                g.strokePath (arc, juce::PathStrokeType (1.45f));
                juce::Path head;
                head.addTriangle (cx + 2.2f, cy - 4.8f, cx + 5.2f, cy - 2.8f, cx + 1.8f, cy - 1.5f);
                g.fillPath (head);
                break;
            }
            case ToolIcon::ContextMenu:
            {
                for (int k = -1; k <= 1; ++k)
                {
                    const float y = cy + static_cast<float> (k) * 3.1f;
                    g.fillRoundedRectangle (cx - 4.4f, y - 0.7f, 8.8f, 1.4f, 0.7f);
                }
                break;
            }
        }
    }

    inline std::unique_ptr<juce::Drawable> makeMenuIconDrawable (ToolIcon icon, juce::Colour col)
    {
        // Render at 2x resolution for Retina sharpness in native JUCE PopupMenus
        juce::Image img (juce::Image::ARGB, 32, 32, true);
        {
            juce::Graphics g (img);
            g.addTransform (juce::AffineTransform::scale (2.0f));
            drawToolIcon (g, icon, juce::Rectangle<float> (0.0f, 0.0f, 16.0f, 16.0f), col);
        }
        auto d = std::make_unique<juce::DrawableImage> (img);
        d->setBoundingBox (juce::Rectangle<float> (0.0f, 0.0f, 16.0f, 16.0f));
        return d;
    }

    inline juce::MouseCursor cursorForTool (ToolIcon icon)
    {
        switch (icon)
        {
            case ToolIcon::Scissors:
            case ToolIcon::Pencil:
            case ToolIcon::Brush:
            case ToolIcon::Fade:
                return juce::MouseCursor::CrosshairCursor;
            case ToolIcon::Eraser:
            case ToolIcon::Loop:
            case ToolIcon::Velocity:
                return juce::MouseCursor::PointingHandCursor;
            case ToolIcon::Pointer:
            case ToolIcon::ContextMenu:
                return juce::MouseCursor::NormalCursor;
        }
        return juce::MouseCursor::NormalCursor;
    }
}

class LogicToolSelector : public juce::Component,
                          public juce::SettableTooltipClient,
                          private juce::Timer
{
public:
    LogicToolSelector()
    {
        setRepaintsOnMouseActivity (true);
        startTimerHz (15); // Detects live Command key hold just like Logic Pro!
    }

    ~LogicToolSelector() override
    {
        stopTimer();
    }

    void setOptions (std::vector<TabLogicTools::ToolOption> opts)
    {
        options = std::move (opts);
        updateTooltip();
        repaint();
    }

    void setTools (int primaryId, int secondaryId)
    {
        leftId = primaryId;
        rightId = secondaryId;
        updateTooltip();
        repaint();
    }

    int getLeftToolId() const noexcept  { return leftId; }
    int getRightToolId() const noexcept { return rightId; }

    TabLogicTools::ToolIcon getIconForId (int id) const
    {
        for (const auto& o : options)
            if (o.id == id)
                return o.icon;
        return TabLogicTools::ToolIcon::Pointer;
    }

    juce::String getNameForId (int id) const
    {
        for (const auto& o : options)
            if (o.id == id)
                return o.name;
        return "Pointer";
    }

    std::function<void (int newToolId)> onLeftToolChanged;
    std::function<void (int newToolId)> onRightToolChanged;

    /** Opens the crisp icon-equipped Logic Pro Tool Picker Menu (for left slot, right slot, or 'T' cursor popup). */
    void showToolMenu (bool forSecondary, bool atMouseCursor = false)
    {
        const int curId = forSecondary ? rightId : leftId;
        juce::PopupMenu m;
        m.addSectionHeader (forSecondary ? "CMD-CLICK / RIGHT-CLICK TOOL" : "LEFT-CLICK TOOL");

        for (const auto& opt : options)
        {
            if (! forSecondary && opt.secondaryOnly)
                continue;

            const bool isTicked = (opt.id == curId);
            juce::PopupMenu::Item item (opt.name);
            item.itemID = opt.id;
            item.isTicked = isTicked;
            if (opt.shortcutHint.isNotEmpty())
                item.shortcutKeyDescription = opt.shortcutHint;
            item.image = TabLogicTools::makeMenuIconDrawable (
                opt.icon, isTicked ? TabLogicTheme::kAmberTape : TabLogicTheme::kCreamText);
            m.addItem (std::move (item));
        }

        juce::PopupMenu::Options popOpts;
        if (atMouseCursor)
        {
            const auto mp = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition().toInt();
            popOpts = juce::PopupMenu::Options().withTargetScreenArea ({ mp.x, mp.y, 1, 1 });
        }
        else
        {
            auto half = getScreenBounds();
            if (forSecondary) half.removeFromLeft (half.getWidth() / 2);
            else              half = half.withWidth (half.getWidth() / 2);
            popOpts = juce::PopupMenu::Options().withTargetScreenArea (half);
        }

        juce::Component::SafePointer<LogicToolSelector> safeThis (this);
        m.showMenuAsync (popOpts, [safeThis, forSecondary] (int chosenId)
        {
            if (safeThis == nullptr || chosenId == 0)
                return;
            if (forSecondary)
            {
                safeThis->rightId = chosenId;
                if (safeThis->onRightToolChanged) safeThis->onRightToolChanged (chosenId);
            }
            else
            {
                safeThis->leftId = chosenId;
                if (safeThis->onLeftToolChanged) safeThis->onLeftToolChanged (chosenId);
            }
            safeThis->updateTooltip();
            safeThis->repaint();
        });
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        const float midX = b.getCentreX();

        // Recessed studio anodized capsule background
        juce::ColourGradient capGrad (TabLogicTheme::kPanelDark.brighter (0.06f), 0.0f, b.getY(),
                                      TabLogicTheme::kForestBg.darker (0.12f), 0.0f, b.getBottom(), false);
        g.setGradientFill (capGrad);
        g.fillRoundedRectangle (b, 5.0f);

        // Left half & Right half rects
        juce::Rectangle<float> leftHalf  (b.getX(), b.getY(), b.getWidth() * 0.5f, b.getHeight());
        juce::Rectangle<float> rightHalf (midX, b.getY(), b.getWidth() * 0.5f, b.getHeight());

        // Highlight active / hovered half (right half glows warm amber while Command is held!)
        if (hoveredHalf == 0)
        {
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRoundedRectangle (leftHalf.reduced (1.0f), 4.0f);
        }
        else if (hoveredHalf == 1 || cmdHeldNow)
        {
            g.setColour (cmdHeldNow ? TabLogicTheme::kAmberTape.withAlpha (0.24f)
                                    : juce::Colours::white.withAlpha (0.08f));
            g.fillRoundedRectangle (rightHalf.reduced (1.0f), 4.0f);
        }

        // Subtle deeper tone on secondary slot so Left vs Cmd-Click is instantly readable
        if (! cmdHeldNow)
        {
            g.setColour (juce::Colours::black.withAlpha (0.14f));
            g.fillRoundedRectangle (rightHalf.reduced (1.0f), 3.5f);
        }

        // Center divider seam
        g.setColour (TabLogicTheme::kWalnutEdge.brighter (0.15f));
        g.drawVerticalLine (static_cast<int> (midX), b.getY() + 3.0f, b.getBottom() - 3.0f);

        // Outer crisp hardware border
        g.setColour (cmdHeldNow ? TabLogicTheme::kAmberTape.withAlpha (0.75f)
                                : TabLogicTheme::kWalnutEdge.brighter (0.22f));
        g.drawRoundedRectangle (b, 5.0f, 1.0f);

        // Draw crisp vector tool icons centered in each compartment
        const auto leftIconArea  = leftHalf.withTrimmedRight (6.0f);
        const auto rightIconArea = rightHalf.withTrimmedRight (6.0f);

        TabLogicTools::drawToolIcon (g, getIconForId (leftId), leftIconArea, TabLogicTheme::kCreamText);
        TabLogicTools::drawToolIcon (g, getIconForId (rightId), rightIconArea,
                                     cmdHeldNow ? TabLogicTheme::kAmberTape.brighter (0.15f)
                                                : TabLogicTheme::kAmberTape.withAlpha (0.90f));

        // Tiny Logic Pro bottom-right disclosure triangles in each compartment
        auto drawTinyCaret = [&g] (juce::Rectangle<float> half, juce::Colour c)
        {
            const float x = half.getRight() - 6.5f;
            const float y = half.getBottom() - 6.0f;
            juce::Path tri;
            tri.addTriangle (x - 2.3f, y - 1.2f, x + 2.3f, y - 1.2f, x, y + 1.8f);
            g.setColour (c);
            g.fillPath (tri);
        };
        drawTinyCaret (leftHalf, TabLogicTheme::kMutedCream.withAlpha (0.55f));
        drawTinyCaret (rightHalf, TabLogicTheme::kAmberTape.withAlpha (0.65f));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = (e.position.x < static_cast<float> (getWidth()) * 0.5f) ? 0 : 1;
        if (h != hoveredHalf)
        {
            hoveredHalf = h;
            updateTooltip();
            repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (hoveredHalf != -1)
        {
            hoveredHalf = -1;
            repaint();
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const bool isSecondary = (e.position.x >= static_cast<float> (getWidth()) * 0.5f);
        showToolMenu (isSecondary, false);
    }

private:
    void timerCallback() override
    {
        const bool now = juce::ModifierKeys::getCurrentModifiersRealtime().isCommandDown();
        if (now != cmdHeldNow)
        {
            cmdHeldNow = now;
            repaint();
        }
    }

    void updateTooltip()
    {
        if (hoveredHalf == 1)
            setTooltip ("Cmd-Click / Right-Click Tool: " + getNameForId (rightId) + " (click to change)");
        else
            setTooltip ("Left-Click Tool: " + getNameForId (leftId) + " (click to change, or press T)");
    }

    std::vector<TabLogicTools::ToolOption> options;
    int leftId = 1;
    int rightId = 7;
    int hoveredHalf = -1;
    bool cmdHeldNow = false;
};
