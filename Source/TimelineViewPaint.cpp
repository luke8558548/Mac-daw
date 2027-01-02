#include "TimelineView.h"
#include "GlobalChordTrack.h"
#include "TabLogicLookAndFeel.h"
#include "ArrangementMarkers.h"
#include "TrackSends.h"
#include "AudioTakesAndFades.h"
#include "FlexWarpEngine.h"
#include "TrackFreezeEngine.h"
#include "TrackVersions.h"
#include "MelodyneAraIntegration.h"
#include "StudioProWorkflows.h"
#include "PluginSlotMenu.h"
#include "TrackIcons.h"

#include <cmath>

void TimelineView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    // Calmer deep studio forest-charcoal grid so coloured regions & luminous waveforms pop cleanly!
    g.setColour (TabLogicTheme::kForestBg.darker (0.16f));
    g.fillRoundedRectangle (bounds, 8.0f);

    // Sub-toolbar background
    g.setColour (TabLogicTheme::kHeaderBg);
    g.fillRect (0.0f, 0.0f, bounds.getWidth(), kToolBarH);
    g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.85f));
    g.drawHorizontalLine (static_cast<int> (kToolBarH - 1.0f), 0.0f, bounds.getWidth());

    const float cycleY  = kToolBarH;
    const float rulerY  = kToolBarH + kCycleH;
    const float markerY = getMarkerLaneY();
    const float tracksY = getTracksY();
    const float gridX = getEffectiveHeaderW();
    const float gridW = juce::jmax (10.0f, bounds.getWidth() - gridX - 4.0f);

    // Option 3 Luminous Studio deep slate-forest grid canvas so glowing waveforms pop!
    g.setColour (juce::Colour (0xff0f1412));
    g.fillRect (gridX, tracksY, bounds.getWidth() - gridX, bounds.getHeight() - tracksY);

    auto tracks = TrackSendsState::getMusicalTracks (edit);
    const double bpm = getBpm();
    const double secPerBeat = 60.0 / bpm;

    // Cycle bar + Bar Ruler + Dedicated Arrangement Markers Lane backgrounds
    g.setColour (TabLogicTheme::kPanelDark);
    g.fillRect (0.0f, cycleY, bounds.getWidth(), kCycleH);
    g.setColour (TabLogicTheme::kPanelBg);
    g.fillRect (0.0f, rulerY, bounds.getWidth(), kRulerH);
    g.setColour (TabLogicTheme::kForestBg.darker (0.18f));
    g.fillRect (0.0f, markerY, bounds.getWidth(), kMarkerH);
    g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.75f));
    g.drawHorizontalLine (static_cast<int> (markerY), 0.0f, bounds.getWidth());
    g.drawHorizontalLine (static_cast<int> (tracksY - 1.0f), 0.0f, bounds.getWidth());

    // Header corner labels (Tracks + Arrangement Markers header with '+' add button)
    g.setColour (TabLogicTheme::kMutedCream);
    g.setFont (TabLogicTheme::uiFont (10.2f, true));
    g.drawText ("TRACKS (" + juce::String (tracks.size()) + ")", 10, static_cast<int> (rulerY),
                static_cast<int> (kHeaderW) - 16, static_cast<int> (kRulerH), juce::Justification::centredLeft);

    // Optional DarkStudio-style Inline Column Headers (INSERTS | SENDS | I/O) when 'I/O' is toggled ON!
    if (showInlineIoColumns)
    {
        const float colY = cycleY;
        const float colH = kCycleH + kRulerH + kMarkerH;
        g.setColour (TabLogicTheme::kPanelDark.brighter (0.03f));
        g.fillRect (kHeaderW, colY, kInlineIoW - 1.0f, colH);
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.55f));
        g.drawVerticalLine (static_cast<int> (kHeaderW), colY, bounds.getHeight());
        g.drawVerticalLine (static_cast<int> (kHeaderW + 88.0f), colY, bounds.getHeight());
        g.drawVerticalLine (static_cast<int> (kHeaderW + 160.0f), colY, bounds.getHeight());

        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
        g.setFont (TabLogicTheme::uiFont (8.4f, true));
        g.drawText ("INSERTS", static_cast<int> (kHeaderW + 4.0f),   static_cast<int> (rulerY), 80, static_cast<int> (kRulerH), juce::Justification::centred);
        g.drawText ("SENDS",   static_cast<int> (kHeaderW + 92.0f),  static_cast<int> (rulerY), 64, static_cast<int> (kRulerH), juce::Justification::centred);
        g.drawText ("I / O",   static_cast<int> (kHeaderW + 162.0f), static_cast<int> (rulerY), 50, static_cast<int> (kRulerH), juce::Justification::centred);
    }

    // Logic Pro–style Arrangement Markers Strip: ALWAYS visible on Grid; '+' & 'Bar/Free' edit controls drop down with Global Tracks!
    {
        g.setColour (TabLogicTheme::kPanelDark.brighter (0.04f));
        g.fillRect (0.0f, markerY + 1.0f, kHeaderW - 1.0f, kMarkerH - 2.0f);
        g.setColour (markerEditUnlocked ? TabLogicTheme::kAmberTape : TabLogicTheme::kAmberTape.withAlpha (0.82f));
        g.setFont (TabLogicTheme::uiFont (9.2f, true));
        g.drawText (markerEditUnlocked ? "MARKERS" : "MARKERS  v", 10, static_cast<int> (markerY),
                    static_cast<int> (kHeaderW) - (markerEditUnlocked ? 74 : 18),
                    static_cast<int> (kMarkerH), juce::Justification::centredLeft);

        if (markerEditUnlocked)
        {
            const auto snapR = getMarkerSnapBtnBounds();
            g.setColour (markerSnapToBar ? TabLogicTheme::kMenuActive : juce::Colour (0xff275d73));
            g.fillRoundedRectangle (snapR, 3.5f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (8.2f));
            g.drawText (markerSnapToBar ? "Bar" : "Free", snapR.toNearestInt(), juce::Justification::centred);

            const auto plusR = getAddMarkerBtnBounds();
            g.setColour (addMarkerBtnHovered ? TabLogicTheme::kForestAccent.brighter (0.15f)
                                             : TabLogicTheme::kForestAccent.darker (0.15f));
            g.fillRoundedRectangle (plusR, 3.5f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (11.5f, true));
            g.drawText ("+", plusR.toNearestInt(), juce::Justification::centred);
        }
    }

    // Logic Pro Cycle / Loop Bar (18px tall, left/right trim caps + bar-range label!)
    auto& transport = edit.getTransport();
    const auto loopRange = transport.getLoopRange();
    if (loopRange.getLength().inSeconds() > 0.05)
    {
        const float lx1 = timeToX (loopRange.getStart().inSeconds(), gridX, gridW);
        const float lx2 = timeToX (loopRange.getEnd().inSeconds(), gridX, gridW);
        juce::Rectangle<float> loopRect (lx1, cycleY + 2.0f, juce::jmax (14.0f, lx2 - lx1), kCycleH - 4.0f);
        const double secPerBar = 4.0 * secPerBeat;
        const int b1 = static_cast<int> (std::round (loopRange.getStart().inSeconds() / secPerBar)) + 1;
        const int b2 = static_cast<int> (std::round (loopRange.getEnd().inSeconds() / secPerBar)) + 1;
        const int barsLen = juce::jmax (1, b2 - b1);

        if (transport.looping)
        {
            juce::ColourGradient cg (TabLogicTheme::kAmberTape.brighter (0.14f), loopRect.getX(), loopRect.getY(),
                                     TabLogicTheme::kAmberEdge.darker (0.08f),   loopRect.getX(), loopRect.getBottom(), false);
            g.setGradientFill (cg);
            g.fillRoundedRectangle (loopRect, 3.5f);

            // Crisp DarkStudio-style In/Out corner flag triangles + trim grabbers
            juce::Path flagL, flagR;
            flagL.addTriangle (loopRect.getX(), loopRect.getBottom() - 1.0f,
                               loopRect.getX() + 7.0f, loopRect.getBottom() - 1.0f,
                               loopRect.getX(), loopRect.getBottom() + 5.5f);
            flagR.addTriangle (loopRect.getRight(), loopRect.getBottom() - 1.0f,
                               loopRect.getRight() - 7.0f, loopRect.getBottom() - 1.0f,
                               loopRect.getRight(), loopRect.getBottom() + 5.5f);
            g.setColour (TabLogicTheme::kAmberTape.brighter (0.22f));
            g.fillPath (flagL);
            g.fillPath (flagR);

            g.setColour (TabLogicTheme::kForestBg.withAlpha (0.45f));
            g.fillRect (loopRect.getX() + 3.0f, loopRect.getY() + 3.0f, 1.5f, loopRect.getHeight() - 6.0f);
            g.fillRect (loopRect.getRight() - 4.5f, loopRect.getY() + 3.0f, 1.5f, loopRect.getHeight() - 6.0f);

            if (loopRect.getWidth() >= 54.0f)
            {
                g.setColour (TabLogicTheme::kForestBg.darker (0.3f));
                g.setFont (TabLogicTheme::lcdFont (9.0f));
                g.drawText ("Bars " + juce::String (b1) + "-" + juce::String (b2) + " (" + juce::String (barsLen) + "b)",
                            loopRect.toNearestInt().reduced (8, 0), juce::Justification::centred, true);
            }
        }
        else
        {
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.16f));
            g.fillRoundedRectangle (loopRect, 3.5f);
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.45f));
            g.drawRoundedRectangle (loopRect, 3.5f, 1.0f);
        }

        // Auto-Punch In/Out crimson indicator bar + vertical punch lines when Auto-Punch is active!
        if (edit.recordingPunchInOut.get())
        {
            const float ph = transport.looping.get() ? 5.5f : loopRect.getHeight();
            const float py = transport.looping.get() ? (loopRect.getBottom() - ph) : loopRect.getY();
            g.setColour (TabLogicTheme::kRecordRed.withAlpha (0.92f));
            g.fillRoundedRectangle (loopRect.getX(), py, loopRect.getWidth(), ph, 2.5f);
            g.setColour (TabLogicTheme::kRecordRed.withAlpha (0.48f));
            g.drawVerticalLine (static_cast<int> (loopRect.getX()), rulerY, bounds.getHeight());
            g.drawVerticalLine (static_cast<int> (loopRect.getRight()), rulerY, bounds.getHeight());
            if (loopRect.getWidth() >= 76.0f)
            {
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::lcdFont (8.2f));
                g.drawText ("AUTO-PUNCH", loopRect.toNearestInt().reduced (6, 0),
                            transport.looping.get() ? juce::Justification::centredRight : juce::Justification::centred);
            }
        }
    }

    // Crisp architectural grid lines + alternating bar shading + bar numbers (follows real TempoSequence!)
    const int firstBeat = juce::jmax (0, static_cast<int> (std::floor (edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (scrollSec)).inBeats())));
    const int lastBeat  = static_cast<int> (std::ceil (edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (scrollSec + getViewLengthSec())).inBeats())) + 4;
    for (int b = firstBeat; b <= lastBeat; ++b)
    {
        const double sec = edit.tempoSequence.toTime (te::BeatPosition::fromBeats (static_cast<double> (b))).inSeconds();
        const float x = timeToX (sec, gridX, gridW);
        if (x < gridX - 2.0f || x > bounds.getWidth() + 2.0f) continue;
        const bool isBar = (b % 4 == 0);

        if (isBar && ((b / 4) % 2 == 1))
        {
            const double nextBarSec = edit.tempoSequence.toTime (te::BeatPosition::fromBeats (static_cast<double> (b + 4))).inSeconds();
            const float x2 = juce::jmin (bounds.getWidth(), timeToX (nextBarSec, gridX, gridW));
            const float bx1 = juce::jmax (gridX, x);
            if (x2 > bx1)
            {
                g.setColour (juce::Colours::white.withAlpha (0.024f));
                g.fillRect (bx1, tracksY, x2 - bx1, bounds.getHeight() - tracksY);
            }
        }

        g.setColour (isBar ? juce::Colours::white.withAlpha (0.24f) : juce::Colours::white.withAlpha (0.09f));
        if (isBar)
            g.fillRect (x, rulerY, 1.0f, bounds.getHeight() - rulerY);
        else
            g.drawVerticalLine (static_cast<int> (x), tracksY, bounds.getHeight());

        if (isBar)
        {
            g.setColour (TabLogicTheme::kCreamText.withAlpha (0.88f));
            g.setFont (TabLogicTheme::lcdFont (10.5f));
            g.drawText (juce::String (b / 4 + 1), static_cast<int> (x) + 4, static_cast<int> (rulerY) + 2,
                        32, static_cast<int> (kRulerH) - 4, juce::Justification::centredLeft);
        }
    }

    // Dedicated Logic Pro Arrangement Markers Lane (toggled from Global Tracks dropdown alongside Tempo!)
    if (showMarkerTrack)
    {
        const double secPerBar = 4.0 * secPerBeat;
        const auto markers = ArrangementMarkers::loadFromEdit (edit);

        juce::Graphics::ScopedSaveState mkSs (g);
        g.reduceClipRegion (static_cast<int> (gridX), static_cast<int> (markerY),
                            static_cast<int> (gridW + 4.0f), static_cast<int> (bounds.getHeight() - markerY));

        if (markers.empty())
        {
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.45f));
            g.setFont (TabLogicTheme::uiFont (9.5f, false));
            g.drawText ("Double-click or press + to add an Arrangement Marker...",
                        static_cast<int> (gridX) + 10, static_cast<int> (markerY),
                        340, static_cast<int> (kMarkerH), juce::Justification::centredLeft);
        }

        for (int mi = 0; mi < static_cast<int> (markers.size()); ++mi)
        {
            const auto& mk = markers[static_cast<size_t> (mi)];
            const bool isActiveDrag = ((dragMode == DragMode::MoveMarker
                                        || dragMode == DragMode::ResizeMarkerLeft
                                        || dragMode == DragMode::ResizeMarkerRight)
                                       && draggedMarkerIdx == mi);
            const double displayBar = (isActiveDrag && draggedMarkerPreviewBar >= 1.0) ? draggedMarkerPreviewBar : mk.getStartBar();
            const double naturalEnd = ArrangementMarkers::getSectionEndBarExact (markers, mi, 4.0);
            const double displayLen = (isActiveDrag && draggedMarkerPreviewLen >= 0.25)
                                          ? draggedMarkerPreviewLen
                                          : juce::jmax (0.25, naturalEnd - mk.getStartBar());
            const double displayEnd = displayBar + displayLen;

            const float mx1 = timeToX ((displayBar - 1.0) * secPerBar, gridX, gridW);
            const float mx2 = timeToX ((displayEnd - 1.0) * secPerBar, gridX, gridW);
            const float blockW = juce::jmax (36.0f, mx2 - mx1);
            if (mx1 + blockW < gridX || mx1 > bounds.getWidth())
                continue;

            const auto col = ArrangementMarkers::colourFromHex (mk.colourHex);
            const bool isSel = (mi == selectedMarkerIdx);
            const bool isHov = (mi == hoveredMarkerIdx);

            // Subtle vertical section guide line down through the Arrangement grid
            g.setColour (col.withAlpha (isActiveDrag ? 0.85f : 0.24f));
            g.drawVerticalLine (static_cast<int> (mx1), tracksY, bounds.getHeight());
            if (isActiveDrag && (dragMode == DragMode::ResizeMarkerRight || dragMode == DragMode::ResizeMarkerLeft))
            {
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
                g.drawVerticalLine (static_cast<int> (dragMode == DragMode::ResizeMarkerRight ? mx2 : mx1),
                                    tracksY, bounds.getHeight());
            }

            juce::Rectangle<float> block (mx1 + 1.0f, markerY + 2.0f, blockW - 2.0f, kMarkerH - 4.0f);
            juce::ColourGradient mkGrad (col.brighter (0.10f).withAlpha (isActiveDrag ? 0.92f : (isSel ? 0.84f : 0.72f)),
                                         block.getX(), block.getY(),
                                         col.darker (0.28f).withAlpha (isActiveDrag ? 0.92f : (isSel ? 0.84f : 0.72f)),
                                         block.getX(), block.getBottom(), false);
            g.setGradientFill (mkGrad);
            g.fillRoundedRectangle (block, 5.0f);

            // Dedicated always-visible Left & Right Resize Handle Zones (easy to spot & grab!)
            const float gripCapW = juce::jlimit (9.0f, 13.0f, block.getWidth() * 0.24f);
            const bool hovL = (isHov && hoveredMarkerZone == MarkerHitZone::LeftEdge)  || (isActiveDrag && dragMode == DragMode::ResizeMarkerLeft);
            const bool hovR = (isHov && hoveredMarkerZone == MarkerHitZone::RightEdge) || (isActiveDrag && dragMode == DragMode::ResizeMarkerRight);

            juce::Rectangle<float> leftGrip  (block.getX(), block.getY(), gripCapW, block.getHeight());
            juce::Rectangle<float> rightGrip (block.getRight() - gripCapW, block.getY(), gripCapW, block.getHeight());

            g.setColour (hovL ? TabLogicTheme::kAmberTape.withAlpha (0.92f) : juce::Colours::black.withAlpha (0.22f));
            g.fillRoundedRectangle (leftGrip, 4.5f);
            g.setColour (hovR ? TabLogicTheme::kAmberTape.withAlpha (0.92f) : juce::Colours::black.withAlpha (0.22f));
            g.fillRoundedRectangle (rightGrip, 4.5f);

            // Crisp tactile double-tick grip bars ("||") on both ends
            auto drawGripTicks = [&g] (juce::Rectangle<float> gr, bool lit)
            {
                g.setColour (lit ? TabLogicTheme::kForestBg.darker (0.25f) : TabLogicTheme::kCreamText.withAlpha (0.85f));
                const float cx = gr.getCentreX();
                g.fillRect (cx - 1.8f, gr.getY() + 4.0f, 1.2f, gr.getHeight() - 8.0f);
                g.fillRect (cx + 0.8f, gr.getY() + 4.0f, 1.2f, gr.getHeight() - 8.0f);
            };
            drawGripTicks (leftGrip,  hovL);
            drawGripTicks (rightGrip, hovR);

            // Option 3 crisp specular top edge gloss on capsule markers
            g.setColour (juce::Colours::white.withAlpha (0.26f));
            g.drawHorizontalLine (static_cast<int> (block.getY() + 1.0f), block.getX() + 4.0f, block.getRight() - 4.0f);

            g.setColour (isSel || isActiveDrag ? TabLogicTheme::kAmberTape : col.brighter (0.25f).withAlpha (0.80f));
            g.drawRoundedRectangle (block, 5.0f, (isSel || isActiveDrag) ? 1.3f : 0.85f);

            // Marker title + live bar/length badge cleanly centered between left & right resize grips
            auto txtArea = block.toNearestInt().withTrimmedLeft (static_cast<int> (gripCapW) + 4)
                                               .withTrimmedRight (static_cast<int> (gripCapW) + 4);
            if (txtArea.getWidth() >= 64)
            {
                auto barBadge = txtArea.removeFromRight (34);
                g.setColour (isActiveDrag ? TabLogicTheme::kAmberTape : TabLogicTheme::kCreamText.withAlpha (0.68f));
                g.setFont (TabLogicTheme::lcdFont (8.2f));
                const juce::String badgeTxt = isActiveDrag
                                                  ? (juce::String (displayLen) + "b")
                                                  : ("B" + juce::String (displayBar) + " " + juce::String (displayLen) + "b");
                g.drawText (badgeTxt, barBadge, juce::Justification::centredRight);
            }
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (9.8f, true));
            g.drawText (mk.name, txtArea, juce::Justification::centredLeft, true);
        }
    }

    // Collapsible Logic Pro Global Tempo Track Lane (step changes + smooth ramps!)
    if (showTempoTrack)
    {
        const float ty = getTempoLaneY();
        const juce::Colour tempoBlue (0xff4e89c9);
        const juce::Colour tempoCyan (0xff7ac4ff);

        // Left Tempo Header
        g.setColour (TabLogicTheme::kPanelDark.brighter (0.03f));
        g.fillRect (0.0f, ty, kHeaderW - 1.0f, kTempoLaneH);
        g.setColour (tempoBlue);
        g.fillRect (0.0f, ty, 4.0f, kTempoLaneH);

        g.setColour (tempoCyan);
        g.setFont (TabLogicTheme::uiFont (9.5f, true));
        g.drawText ("TEMPO TRACK", 10, static_cast<int> (ty) + 4, 108, 16, juce::Justification::centredLeft);

        const double livePlayBpm = edit.tempoSequence.getBpmAt (transport.getPosition());
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::lcdFont (11.5f));
        g.drawText (juce::String (livePlayBpm, 1) + " BPM", 10, static_cast<int> (ty) + 22, 110, 18, juce::Justification::centredLeft);

        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.6f));
        g.setFont (TabLogicTheme::uiFont (8.2f, false));
        g.drawText ("Click lane to add | Right-click ramp", 10, static_cast<int> (ty) + 39, 175, 12, juce::Justification::centredLeft);

        // '+' Add Tempo Point button
        {
            const auto addR = getAddTempoBtnBounds();
            g.setColour (addTempoBtnHovered ? tempoBlue.brighter (0.18f) : tempoBlue.darker (0.15f));
            g.fillRoundedRectangle (addR, 3.5f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (11.0f, true));
            g.drawText ("+", addR.toNearestInt(), juce::Justification::centred);
        }

        // Right-aligned BPM scale ticks (180 / 120 / 60)
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.55f));
        g.setFont (TabLogicTheme::lcdFont (7.8f));
        for (int refBpm : { 180, 120, 60 })
        {
            const float ry = bpmToTempoLaneY (static_cast<double> (refBpm));
            g.drawText (juce::String (refBpm), static_cast<int> (kHeaderW) - 34, static_cast<int> (ry) - 5, 28, 10, juce::Justification::centredRight);
        }

        // Right Tempo Automation Lane Background & Reference Guides
        g.setColour (juce::Colour (0xff121922));
        g.fillRect (gridX, ty, gridW, kTempoLaneH);

        for (int refBpm : { 180, 120, 60 })
        {
            const float ry = bpmToTempoLaneY (static_cast<double> (refBpm));
            g.setColour (tempoBlue.withAlpha (refBpm == 120 ? 0.24f : 0.12f));
            g.drawHorizontalLine (static_cast<int> (ry), gridX, gridX + gridW);
        }

        // Draw real TempoSequence curve (steps AND smooth ramps!) + draggable nodes
        {
            juce::Graphics::ScopedSaveState tpSs (g);
            g.reduceClipRegion (static_cast<int> (gridX), static_cast<int> (ty),
                                static_cast<int> (gridW + 2.0f), static_cast<int> (kTempoLaneH));

            const auto& tempos = edit.tempoSequence.getTempos();
            if (! tempos.isEmpty())
            {
                juce::Path lineP, fillP;
                const float laneBot = ty + kTempoLaneH;
                const float firstX = timeToX (tempos[0]->getStartTime().inSeconds(), gridX, gridW);
                const float firstY = bpmToTempoLaneY (tempos[0]->getBpm());

                lineP.startNewSubPath (juce::jmin (gridX, firstX), firstY);
                fillP.startNewSubPath (juce::jmin (gridX, firstX), laneBot);
                fillP.lineTo (juce::jmin (gridX, firstX), firstY);

                for (int ti = 0; ti < tempos.size(); ++ti)
                {
                    const float nx = timeToX (tempos[ti]->getStartTime().inSeconds(), gridX, gridW);
                    const float ny = bpmToTempoLaneY (tempos[ti]->getBpm());

                    if (ti > 0)
                    {
                        const bool prevStep = (tempos[ti - 1]->getCurve() >= 0.5f);
                        const float prevY = bpmToTempoLaneY (tempos[ti - 1]->getBpm());
                        if (prevStep)
                        {
                            lineP.lineTo (nx, prevY);
                            fillP.lineTo (nx, prevY);
                        }
                        lineP.lineTo (nx, ny);
                        fillP.lineTo (nx, ny);
                    }
                    else
                    {
                        lineP.lineTo (nx, ny);
                        fillP.lineTo (nx, ny);
                    }
                }

                const float lastY = bpmToTempoLaneY (tempos.getLast()->getBpm());
                lineP.lineTo (gridX + gridW + 2.0f, lastY);
                fillP.lineTo (gridX + gridW + 2.0f, lastY);
                fillP.lineTo (gridX + gridW + 2.0f, laneBot);
                fillP.closeSubPath();

                juce::ColourGradient fillGrad (tempoBlue.withAlpha (0.34f), gridX, ty,
                                               tempoBlue.withAlpha (0.04f), gridX, laneBot, false);
                g.setGradientFill (fillGrad);
                g.fillPath (fillP);

                g.setColour (tempoCyan);
                g.strokePath (lineP, juce::PathStrokeType (2.0f));

                // Draw Tempo Nodes + crisp BPM readout pills
                for (int ti = 0; ti < tempos.size(); ++ti)
                {
                    const float nx = timeToX (tempos[ti]->getStartTime().inSeconds(), gridX, gridW);
                    const float ny = bpmToTempoLaneY (tempos[ti]->getBpm());
                    if (nx < gridX - 30.0f || nx > gridX + gridW + 30.0f) continue;

                    const bool isSel = (ti == selectedTempoIdx || ti == draggedTempoIdx);
                    const bool isHov = (ti == hoveredTempoIdx);
                    const bool isRamp = (tempos[ti]->getCurve() < 0.5f);

                    g.setColour (isSel ? TabLogicTheme::kAmberTape : (isHov ? TabLogicTheme::kCreamText : tempoCyan));
                    g.fillEllipse (nx - 4.5f, ny - 4.5f, 9.0f, 9.0f);
                    g.setColour (TabLogicTheme::kForestBg);
                    g.drawEllipse (nx - 4.5f, ny - 4.5f, 9.0f, 9.0f, 1.3f);

                    // BPM badge beside node
                    const juce::String bTxt = juce::String (tempos[ti]->getBpm(), 1) + (isRamp ? " /" : "");
                    const float lblX = juce::jlimit (gridX + 4.0f, gridX + gridW - 44.0f, nx + 7.0f);
                    const float lblY = juce::jlimit (ty + 2.0f, ty + kTempoLaneH - 15.0f, ny - 13.0f);
                    juce::Rectangle<float> pill (lblX, lblY, 40.0f, 13.0f);
                    g.setColour (TabLogicTheme::kForestBg.withAlpha (0.82f));
                    g.fillRoundedRectangle (pill, 3.0f);
                    g.setColour (isSel ? TabLogicTheme::kAmberTape : tempoCyan);
                    g.setFont (TabLogicTheme::lcdFont (8.2f));
                    g.drawText (bTxt, pill.toNearestInt(), juce::Justification::centred);
                }
            }
        }

        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawHorizontalLine (static_cast<int> (ty + kTempoLaneH - 1.0f), 0.0f, bounds.getWidth());
    }

    // Collapsible Logic Pro Global Time Signature Track (4/4 -> 6/8 -> 2/4 mid-song meter changes!)
    if (showSigTrack)
    {
        const float sy = getSigLaneY();
        const juce::Colour sigViolet (0xff8a6be8);

        g.setColour (TabLogicTheme::kPanelDark.brighter (0.02f));
        g.fillRect (0.0f, sy, kHeaderW - 1.0f, kSigLaneH);
        g.setColour (sigViolet);
        g.fillRect (0.0f, sy, 4.0f, kSigLaneH);
        g.setColour (sigViolet.brighter (0.30f));
        g.setFont (TabLogicTheme::uiFont (9.2f, true));
        g.drawText ("SIGNATURE", 10, static_cast<int> (sy), 120, static_cast<int> (kSigLaneH), juce::Justification::centredLeft);

        const auto addSigR = getAddSigBtnBounds();
        g.setColour (sigViolet.darker (0.22f));
        g.fillRoundedRectangle (addSigR, 3.5f);
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (11.0f, true));
        g.drawText ("+", addSigR.toNearestInt(), juce::Justification::centred);

        g.setColour (juce::Colour (0xff161420));
        g.fillRect (gridX, sy, gridW, kSigLaneH);

        const auto& sigs = edit.tempoSequence.getTimeSigs();
        for (int si = 0; si < sigs.size(); ++si)
        {
            auto* ts = sigs[si];
            if (ts == nullptr) continue;
            const float sx = timeToX (edit.tempoSequence.toTime (ts->getStartBeat()).inSeconds(), gridX, gridW);
            if (sx < gridX - 30.0f || sx > gridX + gridW + 10.0f) continue;

            juce::Rectangle<float> pill (juce::jmax (gridX + 2.0f, sx), sy + 2.5f, 34.0f, kSigLaneH - 5.0f);
            g.setColour (sigViolet.darker (0.35f).withAlpha (0.92f));
            g.fillRoundedRectangle (pill, 3.5f);
            g.setColour (sigViolet.brighter (0.25f));
            g.drawRoundedRectangle (pill, 3.5f, 0.9f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (9.2f));
            g.drawText (juce::String (ts->numerator.get()) + "/" + juce::String (ts->denominator.get()),
                        pill.toNearestInt(), juce::Justification::centred);
        }

        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawHorizontalLine (static_cast<int> (sy + kSigLaneH - 1.0f), 0.0f, bounds.getWidth());
    }

    // Collapsible Logic Pro 11 Global Chord Track (Auto-Detect MIDI chords + bar-aligned amber pills!)
    if (showChordTrack)
    {
        const float cy = getChordLaneY();
        const juce::Colour chAmber = TabLogicTheme::kAmberTape;

        g.setColour (TabLogicTheme::kPanelDark.brighter (0.02f));
        g.fillRect (0.0f, cy, kHeaderW - 1.0f, kChordLaneH);
        g.setColour (chAmber);
        g.fillRect (0.0f, cy, 4.0f, kChordLaneH);
        g.setColour (chAmber.brighter (0.18f));
        g.setFont (TabLogicTheme::uiFont (9.2f, true));
        g.drawText ("CHORDS", 10, static_cast<int> (cy), 100, static_cast<int> (kChordLaneH), juce::Justification::centredLeft);

        const auto autoR = getAutoChordBtnBounds();
        g.setColour (TabLogicTheme::kForestAccent.darker (0.18f));
        g.fillRoundedRectangle (autoR, 3.5f);
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (8.2f, true));
        g.drawText ("Auto", autoR.toNearestInt(), juce::Justification::centred);

        const auto addChR = getAddChordBtnBounds();
        g.setColour (chAmber.darker (0.28f));
        g.fillRoundedRectangle (addChR, 3.5f);
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (11.0f, true));
        g.drawText ("+", addChR.toNearestInt(), juce::Justification::centred);

        g.setColour (juce::Colour (0xff171510));
        g.fillRect (gridX, cy, gridW, kChordLaneH);

        const auto chords = GlobalChordTrack::loadFromEdit (edit);
        for (size_t ci = 0; ci < chords.size(); ++ci)
        {
            const auto& ev = chords[ci];
            const double startBeat = static_cast<double> (ev.bar - 1) * 4.0 + ev.beatOffset;
            const double nextBeat  = (ci + 1 < chords.size())
                ? (static_cast<double> (chords[ci + 1].bar - 1) * 4.0 + chords[ci + 1].beatOffset)
                : (startBeat + 4.0);
            const float x1 = timeToX (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (startBeat)).inSeconds(), gridX, gridW);
            const float x2 = timeToX (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (nextBeat)).inSeconds(), gridX, gridW);
            if (x2 < gridX || x1 > gridX + gridW) continue;

            const float px = juce::jmax (gridX + 1.0f, x1);
            const float pw = juce::jmax (28.0f, juce::jmin (gridX + gridW - px - 1.0f, x2 - px - 2.0f));
            juce::Rectangle<float> pill (px, cy + 2.5f, pw, kChordLaneH - 5.0f);
            g.setColour (chAmber.darker (0.58f).withAlpha (0.94f));
            g.fillRoundedRectangle (pill, 3.5f);
            g.setColour (chAmber.withAlpha (0.85f));
            g.drawRoundedRectangle (pill, 3.5f, 0.9f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (9.6f, true));
            g.drawText (ev.symbol, pill.reduced (4.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);
        }

        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawHorizontalLine (static_cast<int> (cy + kChordLaneH - 1.0f), 0.0f, bounds.getWidth());
    }

    // Track rows & Logic Pro headers + MIDI/Audio Regions + Expandable Take Folder Lanes (vertically scrollable!)
    {
    juce::Graphics::ScopedSaveState tracksScrollSs (g);
    g.reduceClipRegion (0, static_cast<int> (tracksY), getWidth(), juce::jmax (1, getHeight() - static_cast<int> (tracksY)));

    // Logic Pro 11 subtle alternating 1-bar vertical canvas shading for rich musical spatial depth
    {
        const double spBar = juce::jmax (0.25, getSecPerBar());
        const int firstBar = juce::jmax (0, static_cast<int> (std::floor (scrollSec / spBar)));
        const int lastBar  = firstBar + static_cast<int> (std::ceil (visibleBars)) + 2;
        for (int b = firstBar; b <= lastBar; ++b)
        {
            if ((b % 2) != 0) continue;
            const float bx1 = juce::jmax (gridX, timeToX (static_cast<double> (b) * spBar, gridX, gridW));
            const float bx2 = juce::jmin (gridX + gridW, timeToX (static_cast<double> (b + 1) * spBar, gridX, gridW));
            if (bx2 > bx1)
            {
                g.setColour (juce::Colours::white.withAlpha (0.018f));
                g.fillRect (bx1, tracksY, bx2 - bx1, bounds.getBottom() - tracksY);
            }
        }
    }
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* track = tracks[i];
        const float totalRowH = getTrackRowHeight (*track);
        if (totalRowH <= 0.5f)
            continue;
        float y = getTrackRowY (i, tracks);
        if (y + totalRowH < tracksY || y > bounds.getBottom())
            continue;

        // Logic Pro Collapsible Summing Stack Folder Row (drawn above the first member of each Stack!)
        const int stackBusIdx = ProsodySummingStacks::getMemberStackBusIndex (*track);
        const float stackHdrH = getTrackStackHeaderH (*track);
        if (stackHdrH > 0.5f && stackBusIdx >= 0)
        {
            auto* busTr = ProsodySummingStacks::findStackBusTrack (edit, stackBusIdx);
            const bool expanded = (busTr == nullptr) || ProsodySummingStacks::isStackExpanded (*busTr);
            const auto stCol = TrackSendsState::busColour (stackBusIdx);
            const auto members = ProsodySummingStacks::getStackMembers (edit, stackBusIdx);
            const juce::String stackTitle = (busTr != nullptr && busTr->getName().isNotEmpty())
                                                ? busTr->getName()
                                                : ("Stack " + juce::String (stackBusIdx + 1));

            g.setColour (stCol.darker (0.72f));
            g.fillRect (0.0f, y, kHeaderW - 1.0f, stackHdrH - 1.0f);
            g.setColour (stCol);
            g.fillRect (0.0f, y, 5.0f, stackHdrH - 1.0f);

            juce::Path tri;
            const float tx = 16.0f, tyC = y + stackHdrH * 0.5f;
            if (expanded)
                tri.addTriangle (tx - 4.5f, tyC - 2.5f, tx + 4.5f, tyC - 2.5f, tx, tyC + 3.8f);
            else
                tri.addTriangle (tx - 2.5f, tyC - 4.5f, tx - 2.5f, tyC + 4.5f, tx + 3.8f, tyC);
            g.setColour (TabLogicTheme::kCreamText);
            g.fillPath (tri);

            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (11.0f, true));
            g.drawText (stackTitle, 26, static_cast<int> (y), 130, static_cast<int> (stackHdrH), juce::Justification::centredLeft, true);

            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.80f));
            g.setFont (TabLogicTheme::lcdFont (8.2f));
            g.drawText (juce::String (static_cast<int> (members.size())) + " trks", 158, static_cast<int> (y), 46, static_cast<int> (stackHdrH), juce::Justification::centredRight);

            const bool busMuted = (busTr != nullptr && busTr->isMuted (false));
            const bool busSolo  = (busTr != nullptr && busTr->isSolo (false));
            auto drawStackBtn = [&g] (float bx, float by, const char* lbl, bool on, juce::Colour c)
            {
                juce::Rectangle<float> r (bx, by, 18.0f, 16.0f);
                g.setColour (on ? c : TabLogicTheme::kPanelDark);
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (TabLogicTheme::kCreamText.withAlpha (on ? 0.95f : 0.45f));
                g.drawRoundedRectangle (r, 3.0f, 0.8f);
                g.setFont (TabLogicTheme::uiFont (8.6f, true));
                g.drawText (lbl, r.toNearestInt(), juce::Justification::centred);
            };
            drawStackBtn (kHeaderW - 44.0f, y + 4.5f, "M", busMuted, TabLogicTheme::kAmberTape.darker (0.2f));
            drawStackBtn (kHeaderW - 23.0f, y + 4.5f, "S", busSolo,  TabLogicTheme::kPurplePlay);

            g.setColour (stCol.darker (0.82f).withAlpha (0.75f));
            g.fillRect (gridX, y, gridW, stackHdrH - 1.0f);
            double minS = 1e9, maxE = -1.0;
            for (auto* m : members)
                for (auto* c : m->getClips())
                {
                    minS = juce::jmin (minS, c->getPosition().getStart().inSeconds());
                    maxE = juce::jmax (maxE, c->getPosition().getEnd().inSeconds());
                }
            if (maxE > minS)
            {
                const float sx1 = juce::jmax (gridX, timeToX (minS, gridX, gridW));
                const float sx2 = juce::jmin (gridX + gridW, timeToX (maxE, gridX, gridW));
                if (sx2 > sx1 + 4.0f)
                {
                    juce::Rectangle<float> ov (sx1, y + 3.0f, sx2 - sx1, stackHdrH - 7.0f);
                    g.setColour (stCol.withAlpha (0.48f));
                    g.fillRoundedRectangle (ov, 4.0f);
                    g.setColour (stCol.brighter (0.25f).withAlpha (0.82f));
                    g.drawRoundedRectangle (ov, 4.0f, 0.9f);
                    g.setColour (TabLogicTheme::kCreamText);
                    g.setFont (TabLogicTheme::uiFont (9.2f, true));
                    g.drawText (stackTitle, ov.reduced (6.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);
                }
            }
            g.setColour (TabLogicTheme::kGridSub);
            g.drawHorizontalLine (static_cast<int> (y + stackHdrH - 1.0f), 0.0f, bounds.getWidth());

            if (! expanded)
                continue;
            y += stackHdrH;
        }

        const auto tCol = TabLogicTheme::colourForTrack (*track, i);
        const bool isSel = (i == selectedTrackIdx || selectedTrackIndices.count (i) > 0);

        if (isSel)
        {
            g.setColour (TabLogicTheme::kMenuActive.withAlpha (0.16f));
            g.fillRect (gridX, y, gridW, trackHeight - 1.0f);
        }
        else if (i % 2 == 1)
        {
            g.setColour (TabLogicTheme::kPanelDark.withAlpha (0.26f));
            g.fillRect (gridX, y, gridW, trackHeight - 1.0f);
        }

        // File drag-drop lane highlight
        if (isFileDragActive && i == fileDragTrackIdx)
        {
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.18f));
            g.fillRect (gridX, y, gridW, trackHeight - 1.0f);
            const float dx = timeToX (fileDragSec, gridX, gridW);
            g.setColour (TabLogicTheme::kAmberTape);
            g.fillRect (dx - 1.0f, y + 2.0f, 2.5f, trackHeight - 4.0f);
        }

        // Glowing amber insertion bar when dragging a Track Header up/down to reorder tracks!
        if (dragMode == DragMode::ReorderTrack && reorderTrackDstIdx == i && reorderTrackSrcIdx != i)
        {
            const float insY = (reorderTrackDstIdx < reorderTrackSrcIdx) ? (y + 1.0f) : (y + trackHeight - 2.0f);
            g.setColour (TabLogicTheme::kAmberTape);
            g.fillRect (0.0f, insY - 1.5f, bounds.getWidth(), 3.0f);
        }

        // Track header background (Logic 11 calm hierarchy: subtle hover tint + soft track-colour ambient wash)
        const bool isHov = (i == hoveredTrackIdx);
        g.setColour (isSel ? TabLogicTheme::kHeaderBg.brighter (0.09f)
                           : (isHov ? TabLogicTheme::kPanelBg.brighter (0.045f) : TabLogicTheme::kPanelBg));
        g.fillRect (0.0f, y, kHeaderW - 1.0f, trackHeight - 1.0f);

        juce::ColourGradient hdrWash (tCol.withAlpha (isSel ? 0.14f : (isHov ? 0.10f : 0.06f)), 4.0f, y,
                                      tCol.withAlpha (0.0f), 54.0f, y, false);
        g.setGradientFill (hdrWash);
        g.fillRect (4.0f, y, 50.0f, trackHeight - 1.0f);

        g.setColour (isSel ? TabLogicTheme::kAmberTape : tCol);
        g.fillRect (0.0f, y, isSel ? 5.0f : 4.0f, trackHeight - 1.0f);

        // Logic Pro Summing Stack Nested Indicator Rail & Badge + Multi-Track Group Badge (G1..G8)!
        const int stackBus = ProsodySummingStacks::getMemberStackBusIndex (*track);
        const int editGrp  = ProsodyTrackGroups::getTrackGroup (*track);
        if (stackBus >= 0)
        {
            const auto stCol = TrackSendsState::busColour (stackBus);
            g.setColour (stCol.withAlpha (0.85f));
            g.fillRect (5.0f, y, 2.5f, trackHeight - 1.0f);
            juce::Rectangle<float> sbR (128.0f, y + 23.0f, 34.0f, 13.0f);
            g.setColour (stCol.darker (0.55f).withAlpha (0.88f));
            g.fillRoundedRectangle (sbR, 3.0f);
            g.setColour (stCol.withAlpha (0.82f));
            g.drawRoundedRectangle (sbR, 3.0f, 0.75f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (7.4f));
            g.drawText ("STK " + juce::String (stackBus + 1), sbR.toNearestInt(), juce::Justification::centred);
        }
        else if (editGrp > 0)
        {
            const auto gCol = TrackSendsState::busColour (editGrp - 1);
            juce::Rectangle<float> gbR (128.0f, y + 23.0f, 34.0f, 13.0f);
            g.setColour (gCol.darker (0.55f).withAlpha (0.88f));
            g.fillRoundedRectangle (gbR, 3.0f);
            g.setColour (gCol.withAlpha (0.85f));
            g.drawRoundedRectangle (gbR, 3.0f, 0.75f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (7.6f));
            g.drawText ("GRP " + juce::String (editGrp), gbR.toNearestInt(), juce::Justification::centred);
        }

        // Logic Pro–style Auto / Custom Track Icon Badge (Right-click icon to pick from 37 icons!)
        const bool isAudioTrack = (track->state.getProperty ("trackKind", "").toString() == "audio");
        {
            juce::Rectangle<float> iconR (9.0f, y + 5.5f, 20.0f, 20.0f);
            const auto iconId = ProsodyTrackIcons::resolveIconForTrack (*track);
            ProsodyTrackIcons::drawTrackIconBadge (g, iconId, iconR, tCol, false);
        }

        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (12.0f, true));
        g.drawText (juce::String (i + 1) + "  " + track->getName(), 33, static_cast<int> (y) + 5,
                    93, 18, juce::Justification::centredLeft, true);

        // Cubase 14 / Pro Tools Track Versions pill (v1, v2...) right beside the Track Name!
        {
            const int vCount = TabLogicTrackVersions::getVersionCount (*track);
            const int vIdx   = TabLogicTrackVersions::getActiveVersionIndex (*track);
            const auto vName = TabLogicTrackVersions::getVersionName (*track, vIdx);
            juce::Rectangle<float> vr (128.0f, y + 6.0f, 30.0f, 15.0f);
            g.setColour (vCount > 1 ? TabLogicTheme::kAmberTape.darker (0.38f) : TabLogicTheme::kPanelDark.withAlpha (0.80f));
            g.fillRoundedRectangle (vr, 3.5f);
            g.setColour (vCount > 1 ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge.withAlpha (0.85f));
            g.drawRoundedRectangle (vr, 3.5f, 0.8f);
            g.setColour (vCount > 1 ? TabLogicTheme::kLcdText : TabLogicTheme::kMutedCream.withAlpha (0.78f));
            g.setFont (TabLogicTheme::lcdFont (8.2f));
            g.drawText (vName, vr.toNearestInt(), juce::Justification::centred);
        }

        juce::String instLabel = isAudioTrack ? "Audio Track" : "Software Inst";
        for (auto* p : track->pluginList)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            {
                instLabel = ext->getName();
                break;
            }
        }
        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::uiFont (9.8f, false));
        auto* tfOnTrack = isAudioTrack ? findTakeFolderClipOnTrack (*track) : nullptr;
        g.drawText (instLabel, 30, static_cast<int> (y) + 23,
                    tfOnTrack != nullptr ? 64 : 132, 14, juce::Justification::centredLeft, true);

        // 1-Click Track-Header Take Folder Expand/Collapse pill (always accessible even when zoomed out!)
        if (tfOnTrack != nullptr)
        {
            const bool tfExp = TabLogicAudioRecording::isTakeFolderExpanded (*tfOnTrack);
            const int tfCnt  = tfOnTrack->getNumTakes (false);
            juce::Rectangle<float> tfBtn (96.0f, y + 22.0f, 64.0f, 16.0f);
            g.setColour (tfExp ? TabLogicTheme::kAmberTape.darker (0.22f) : juce::Colour (0xff1f5c82));
            g.fillRoundedRectangle (tfBtn, 4.0f);
            g.setColour (tfExp ? TabLogicTheme::kLcdText : juce::Colour (0xff78d4ff).withAlpha (0.85f));
            g.drawRoundedRectangle (tfBtn, 4.0f, 0.9f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (8.8f, true));
            g.drawText ((tfExp ? "v " : "> ") + juce::String (tfCnt) + " Takes",
                        tfBtn.toNearestInt(), juce::Justification::centred);
        }

        // Larger 28x28 Studio Pan Knob + Stacked Readout right ABOVE the Volume Slider on the Grid Track Header!
        {
            float panVal = 0.0f;
            if (auto* vp = track->getVolumePlugin())
                panVal = vp->getPan();

            auto pb = getHeaderPanKnobBounds (y).reduced (0.8f);
            const float pr = juce::jmin (pb.getWidth(), pb.getHeight()) * 0.5f;
            const float pcx = pb.getCentreX();
            const float pcy = pb.getCentreY();
            constexpr float centerAng = juce::MathConstants<float>::twoPi;
            constexpr float maxSweep  = juce::MathConstants<float>::pi * 0.72f;
            const float curAng = centerAng + panVal * maxSweep;
            const bool panActive = (dragMode == DragMode::HeaderPan && draggedTrackIdx == i);

            // Recessed 3D machined cap gradient
            juce::ColourGradient capGrad (panActive ? TabLogicTheme::kHeaderBg.brighter (0.28f)
                                                    : TabLogicTheme::kHeaderBg.brighter (0.10f),
                                          pcx, pcy - pr,
                                          TabLogicTheme::kForestBg.darker (0.38f),
                                          pcx, pcy + pr, false);
            g.setGradientFill (capGrad);
            g.fillEllipse (pcx - pr, pcy - pr, pr * 2.0f, pr * 2.0f);

            // 12 o'clock center detent pip
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.72f));
            g.fillEllipse (pcx - 1.1f, pcy - pr - 0.8f, 2.2f, 2.2f);

            juce::Path bgArc;
            bgArc.addCentredArc (pcx, pcy, pr - 1.5f, pr - 1.5f, 0.0f, centerAng - maxSweep, centerAng + maxSweep, true);
            g.setColour (TabLogicTheme::kWalnutEdge);
            g.strokePath (bgArc, juce::PathStrokeType (2.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            if (std::abs (panVal) >= 0.02f)
            {
                juce::Path valArc;
                valArc.addCentredArc (pcx, pcy, pr - 1.5f, pr - 1.5f, 0.0f,
                                      juce::jmin (centerAng, curAng), juce::jmax (centerAng, curAng), true);
                g.setColour (TabLogicTheme::kForestAccent.brighter (0.28f));
                g.strokePath (valArc, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            const float npx = pcx + std::sin (curAng) * (pr - 2.8f);
            const float npy = pcy - std::cos (curAng) * (pr - 2.8f);
            g.setColour (TabLogicTheme::kCreamText);
            g.drawLine (pcx, pcy, npx, npy, 1.8f);

            // Stacked PAN label + crisp C / L42 / R35 LCD readout beside the knob
            juce::String panValTxt = "C";
            if (std::abs (panVal) >= 0.03f)
            {
                const int pct = juce::jlimit (1, 100, juce::roundToInt (std::abs (panVal) * 100.0f));
                panValTxt = panVal < 0.0f ? ("L" + juce::String (pct)) : ("R" + juce::String (pct));
            }
            const int txtX = static_cast<int> (pb.getRight()) + 4;
            const int txtW = juce::jmax (24, static_cast<int> (kHeaderW - pb.getRight()) - 10);
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.62f));
            g.setFont (TabLogicTheme::lcdFont (7.6f));
            g.drawText ("PAN", txtX, static_cast<int> (pb.getY()) + 1, txtW, 11, juce::Justification::centredRight);
            g.setColour (panActive ? TabLogicTheme::kAmberTape : TabLogicTheme::kAmberCenter);
            g.setFont (TabLogicTheme::lcdFont (9.4f));
            g.drawText (panValTxt, txtX, static_cast<int> (pb.getY()) + 12, txtW, 14, juce::Justification::centredRight);
        }

        // Optional DarkStudio-style Inline Track Columns: INSERTS | SENDS | I/O
        if (showInlineIoColumns)
        {
            g.setColour (isSel ? TabLogicTheme::kHeaderBg.darker (0.12f) : TabLogicTheme::kPanelDark.darker (0.04f));
            g.fillRect (kHeaderW, y, kInlineIoW - 1.0f, trackHeight - 1.0f);

            // 1. INSERTS column (up to 3 compact active plugin pills!)
            const float insX = kHeaderW + 4.0f;
            const float insW = 80.0f;
            int pillIdx = 0;
            for (auto* p : track->pluginList)
            {
                if (pillIdx >= 3) break;
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                {
                    if (ext->desc.isInstrument) continue;
                    const float py = y + 5.0f + static_cast<float> (pillIdx) * 19.0f;
                    if (py + 16.0f > y + trackHeight - 2.0f) break;
                    juce::Rectangle<float> pr (insX, py, insW, 16.0f);
                    const bool enabled = ext->isEnabled();
                    g.setColour (enabled ? juce::Colour (0xff235870) : TabLogicTheme::kPanelBg);
                    g.fillRoundedRectangle (pr, 3.0f);
                    g.setColour (enabled ? juce::Colour (0xff5cd4f2).withAlpha (0.75f) : TabLogicTheme::kWalnutEdge.withAlpha (0.5f));
                    g.drawRoundedRectangle (pr, 3.0f, 0.7f);
                    g.setColour (enabled ? juce::Colour (0xff78e8ff) : TabLogicTheme::kMutedCream.withAlpha (0.4f));
                    g.fillEllipse (pr.getX() + 4.0f, pr.getCentreY() - 2.0f, 4.0f, 4.0f);
                    g.setColour (enabled ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.5f));
                    g.setFont (TabLogicTheme::uiFont (8.2f, true));
                    g.drawText (ext->getName(), pr.withTrimmedLeft (10.0f).reduced (2.0f, 0.0f).toNearestInt(),
                                juce::Justification::centredLeft, true);
                    ++pillIdx;
                }
            }

            // 2. SENDS column (up to 2 active bus send pills!)
            const float sndX = kHeaderW + 92.0f;
            const float sndW = 64.0f;
            const auto sends = TrackSendsState::loadFromTrack (*track);
            int sIdx = 0;
            for (const auto& sl : sends.slots)
            {
                if (sIdx >= 2) break;
                if (! sl.enabled || sl.busIndex < 0 || sl.gainDb <= -58.0) continue;
                const float py = y + 5.0f + static_cast<float> (sIdx) * 19.0f;
                if (py + 16.0f > y + trackHeight - 2.0f) break;
                juce::Rectangle<float> sr (sndX, py, sndW, 16.0f);
                const auto bc = TrackSendsState::busColour (sl.busIndex);
                g.setColour (bc.darker (0.62f));
                g.fillRoundedRectangle (sr, 3.0f);
                g.setColour (bc.withAlpha (0.72f));
                g.drawRoundedRectangle (sr, 3.0f, 0.7f);
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::lcdFont (7.6f));
                const juce::String sLbl = (sl.busName.isNotEmpty() ? sl.busName.substring (0, 4) : ("B" + juce::String (sl.busIndex + 1)))
                                        + " " + juce::String (juce::roundToInt (sl.gainDb));
                g.drawText (sLbl, sr.reduced (3.0f, 0.0f).toNearestInt(), juce::Justification::centred, true);
                ++sIdx;
            }

            // 3. I/O column (2-line Input / Output readout)
            const float ioX = kHeaderW + 162.0f;
            const float ioW = 50.0f;
            juce::String inLbl = isAudioTrack ? "In 1" : "MIDI";
            for (auto* p : track->pluginList)
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p); ext != nullptr && ext->desc.isInstrument)
                    { inLbl = ext->getName().substring (0, 8); break; }
            const int outBus = TrackSendsState::getTrackOutputBusIndex (*track);
            const juce::String outLbl = (outBus >= 0) ? ("Bus " + juce::String (outBus + 1)) : "St Out";
            g.setColour (TabLogicTheme::kCreamText.withAlpha (0.82f));
            g.setFont (TabLogicTheme::uiFont (8.0f, true));
            g.drawText (inLbl, static_cast<int> (ioX), static_cast<int> (y + 8.0f), static_cast<int> (ioW), 14, juce::Justification::centred, true);
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.65f));
            g.setFont (TabLogicTheme::uiFont (7.8f, false));
            g.drawText (outLbl, static_cast<int> (ioX), static_cast<int> (y + 24.0f), static_cast<int> (ioW), 14, juce::Justification::centred, true);

            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.45f));
            g.drawVerticalLine (static_cast<int> (kHeaderW), y, y + trackHeight);
            g.drawVerticalLine (static_cast<int> (kHeaderW + 88.0f), y, y + trackHeight);
            g.drawVerticalLine (static_cast<int> (kHeaderW + 160.0f), y, y + trackHeight);
            g.drawHorizontalLine (static_cast<int> (y + trackHeight - 1.0f), kHeaderW, gridX);
        }

        // Per-Track Flex Rhythm pill directly on Audio Track headers when Flex mode is enabled!
        const bool isAudTr = TabLogicPluginSlots::isAudioTrack (*track);
        if (showFlexView && isAudTr)
        {
            bool anyFlexOn = false;
            for (auto* c : track->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    if (TabLogicFlexWarp::isFlexEnabled (*wc)) { anyFlexOn = true; break; }
            juce::Rectangle<float> flxR (114.0f, y + 22.0f, 44.0f, 15.0f);
            g.setColour (anyFlexOn ? juce::Colour (0xff36c9b8).darker (0.35f) : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (flxR, 3.0f);
            g.setColour (anyFlexOn ? juce::Colour (0xff36c9b8) : TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (flxR, 3.0f, 0.9f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (8.0f));
            g.drawText (anyFlexOn ? "FLEX ON" : "FLEX", flxR.toNearestInt(), juce::Justification::centred);
        }

        // Compact M / S / R / I (Input Monitor) / * (Freeze CPU Saver) — calm Logic hierarchy (inactive pills dim until hovered/selected!)
        const float btnY = y + 41.0f;
        const float btnH = 19.0f;
        const float btnW = 18.0f;
        const bool revealInactive = (isSel || isHov);

        auto drawMiniBtn = [&g, revealInactive] (float bx, float by, float bw, float bh, const char* txt, bool active, juce::Colour onCol)
        {
            juce::Rectangle<float> r (bx, by, bw, bh);
            g.setColour (active ? onCol : TabLogicTheme::kPanelDark.withAlpha (revealInactive ? 0.92f : 0.56f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (active ? TabLogicTheme::kCreamText.withAlpha (0.96f)
                                : TabLogicTheme::kCreamText.withAlpha (revealInactive ? 0.44f : 0.24f));
            g.drawRoundedRectangle (r, 3.0f, 0.8f);
            g.setFont (TabLogicTheme::uiFont (9.0f, true));
            g.setColour (active ? TabLogicTheme::kCreamText
                                : TabLogicTheme::kCreamText.withAlpha (revealInactive ? 0.68f : 0.36f));
            g.drawText (txt, r.toNearestInt(), juce::Justification::centred);
        };

        bool isArmed = false;
        for (auto* inDev : edit.getAllInputDevices())
            if (inDev->isRecordingEnabled (track->itemID)) { isArmed = true; break; }
        const bool isMonOn = ProsodyInputMonitor::isEnabled (edit, *track);
        const bool isFrozen = TabLogicTrackFreeze::isTrackFrozen (*track);

        const bool isAudTrack = TabLogicPluginSlots::isAudioTrack (*track);
        drawMiniBtn (10.0f, btnY, btnW, btnH, "M", track->isMuted (false), TabLogicTheme::kAmberTape.darker (0.2f));
        drawMiniBtn (30.0f, btnY, btnW, btnH, "S", track->isSolo (false),  TabLogicTheme::kPurplePlay);
        drawMiniBtn (50.0f, btnY, btnW, btnH, "R", isArmed,                isAudTrack ? TabLogicTheme::kRecordRed : juce::Colour (0xff279c70));
        drawMiniBtn (70.0f, btnY, btnW, btnH, "I", isMonOn,                juce::Colour (0xffd97b29));

        // Crisp 6-Branch Crystalline Frost / Snowflake Freeze Button (Logic Pro style!)
        {
            juce::Rectangle<float> fr (90.0f, btnY, btnW, btnH);
            if (isFrozen)
            {
                juce::ColourGradient fg (juce::Colour (0xff5cd8ff), fr.getX(), fr.getY(),
                                         juce::Colour (0xff2684b8), fr.getX(), fr.getBottom(), false);
                g.setGradientFill (fg);
            }
            else
            {
                g.setColour (TabLogicTheme::kPanelDark);
            }
            g.fillRoundedRectangle (fr, 3.0f);
            g.setColour (isFrozen ? juce::Colour (0xffbdf0ff) : TabLogicTheme::kCreamText.withAlpha (0.45f));
            g.drawRoundedRectangle (fr, 3.0f, isFrozen ? 1.1f : 0.8f);

            const float cx = fr.getCentreX();
            const float cy = fr.getCentreY();
            const float rad = 5.4f;
            const auto iceCol = isFrozen ? juce::Colours::white : juce::Colour (0xff8fd4ee).withAlpha (0.72f);
            g.setColour (iceCol);
            for (int arm = 0; arm < 6; ++arm)
            {
                const float ang = static_cast<float> (arm) * (juce::MathConstants<float>::pi / 3.0f);
                const float dx = std::cos (ang);
                const float dy = std::sin (ang);
                g.drawLine (cx, cy, cx + dx * rad, cy + dy * rad, isFrozen ? 1.25f : 1.05f);
                // Delicate crystal chevron barbs at 65% along each snowflake branch
                const float bx = cx + dx * (rad * 0.62f);
                const float by = cy + dy * (rad * 0.62f);
                const float bLen = 2.1f;
                g.drawLine (bx, by, bx + std::cos (ang + 0.78f) * bLen, by + std::sin (ang + 0.78f) * bLen, 0.9f);
                g.drawLine (bx, by, bx + std::cos (ang - 0.78f) * bLen, by + std::sin (ang - 0.78f) * bLen, 0.9f);
            }
            g.fillEllipse (cx - 1.3f, cy - 1.3f, 2.6f, 2.6f);
        }

        // Upgraded Studio Console Horizontal Volume Fader + Logarithmic Taper + Stereo Peak-Hold Meter + MIDI Activity LED!
        const float volX = 111.0f;
        const float dbW  = 38.0f;
        const float volW = juce::jmax (38.0f, kHeaderW - volX - dbW - 7.0f);
        juce::Rectangle<float> volTrack (volX, btnY + 2.5f, volW, 14.0f);
        const bool volActive = (dragMode == DragMode::HeaderVolume && draggedTrackIdx == i);

        // Recessed studio fader well
        juce::ColourGradient wellGrad (TabLogicTheme::kForestBg.darker (0.55f), volTrack.getX(), volTrack.getY(),
                                       TabLogicTheme::kForestBg.darker (0.28f), volTrack.getX(), volTrack.getBottom(), false);
        g.setGradientFill (wellGrad);
        g.fillRoundedRectangle (volTrack, 4.5f);

        double db = 0.0;
        if (auto* vp = track->getVolumePlugin())
            db = vp->getVolumeDb();
        const float volNorm = headerVolDbToNorm (db);
        const float unityNorm = headerVolDbToNorm (0.0);
        const float thumbX = volTrack.getX() + 4.0f + volNorm * (volTrack.getWidth() - 8.0f);
        const float unityX = volTrack.getX() + 4.0f + unityNorm * (volTrack.getWidth() - 8.0f);

        // Subtle console gain fill (warm amber accent when dragging, track colour otherwise)
        if (volNorm > 0.01f)
        {
            const juce::Colour fillRight = volActive ? TabLogicTheme::kAmberTape.withAlpha (0.48f)
                                                     : (isAudioTrack ? tCol.withAlpha (0.34f)
                                                                     : juce::Colour (0xff58d4a4).withAlpha (0.34f));
            juce::ColourGradient vg (tCol.withAlpha (0.16f), volTrack.getX(), volTrack.getY(),
                                     fillRight, thumbX, volTrack.getY(), false);
            g.setGradientFill (vg);
            g.fillRoundedRectangle (volTrack.withWidth (juce::jmax (5.0f, thumbX - volTrack.getX())), 4.5f);
        }

        // Subtle console scale ticks (-24, -12, -6 dB) + bright 0.0 dB unity tick
        g.setColour (TabLogicTheme::kCreamText.withAlpha (0.14f));
        for (double markDb : { -24.0, -12.0, -6.0 })
        {
            const float mx = volTrack.getX() + 4.0f + headerVolDbToNorm (markDb) * (volTrack.getWidth() - 8.0f);
            g.drawVerticalLine (static_cast<int> (mx), volTrack.getY() + 2.0f, volTrack.getBottom() - 2.0f);
        }

        // Live Stereo Peak Meter + Peak-Hold Tick + Clip LED + Software Instrument MIDI Activity LED!
        bool isClipped = false;
        float midiPulse = 0.0f;
        if (auto* lm = track->getLevelMeterPlugin())
        {
            auto itM = headerMeters.find (&lm->measurer);
            if (itM != headerMeters.end())
            {
                const float nL = itM->second.normL;
                const float nR = itM->second.normR;
                const float pkH = itM->second.peakHold;
                isClipped = itM->second.clipped;
                midiPulse = itM->second.midiActivity;

                auto inner = volTrack.reduced (2.5f, 3.0f);
                const float chH = (inner.getHeight() - 1.2f) * 0.5f;
                auto drawMeterBar = [&g] (juce::Rectangle<float> bar, float norm)
                {
                    if (norm <= 0.015f) return;
                    const float w = bar.getWidth() * juce::jlimit (0.0f, 1.0f, norm);
                    juce::ColourGradient mg (juce::Colour (0xff39d96b), bar.getX(), bar.getY(),
                                             norm > 0.88f ? TabLogicTheme::kRecordRed
                                                          : (norm > 0.72f ? juce::Colour (0xffe8b43e)
                                                                          : juce::Colour (0xff5ef078)),
                                             bar.getX() + w, bar.getY(), false);
                    g.setGradientFill (mg);
                    g.fillRoundedRectangle (bar.withWidth (juce::jmax (2.0f, w)), 1.2f);
                };
                drawMeterBar (inner.withHeight (chH), nL);
                drawMeterBar (inner.withTrimmedTop (chH + 1.2f), nR);

                // Crisp Peak-Hold tick
                if (pkH > 0.04f)
                {
                    const float pkX = inner.getX() + inner.getWidth() * juce::jlimit (0.0f, 1.0f, pkH);
                    g.setColour (pkH > 0.88f ? TabLogicTheme::kRecordRed : TabLogicTheme::kCreamText.withAlpha (0.80f));
                    g.fillRect (pkX - 0.75f, inner.getY(), 1.5f, inner.getHeight());
                }
            }
        }

        // 0.0 dB Unity hairline tick + crisp glass rim
        const bool atUnity = (std::abs (db) < 0.15);
        g.setColour (atUnity ? TabLogicTheme::kAmberTape.withAlpha (0.88f) : TabLogicTheme::kCreamText.withAlpha (0.38f));
        g.drawVerticalLine (static_cast<int> (unityX), volTrack.getY() + 1.0f, volTrack.getBottom() - 1.0f);
        g.setColour (volActive ? TabLogicTheme::kAmberTape.withAlpha (0.72f)
                               : (isClipped ? TabLogicTheme::kRecordRed.withAlpha (0.78f)
                                            : TabLogicTheme::kCreamText.withAlpha (0.20f)));
        g.drawRoundedRectangle (volTrack, 4.5f, volActive ? 1.1f : 0.85f);

        // Red Clip LED at right edge of capsule when peaking > 0 dB
        if (isClipped)
        {
            g.setColour (TabLogicTheme::kRecordRed);
            g.fillEllipse (volTrack.getRight() - 5.0f, volTrack.getCentreY() - 2.2f, 4.4f, 4.4f);
        }

        // Software Instrument MIDI Activity LED (glows emerald-cyan when MIDI notes trigger the instrument!)
        if (! isAudioTrack)
        {
            const juce::Rectangle<float> led (volTrack.getX() + 2.5f, volTrack.getY() - 4.5f, 4.5f, 3.2f);
            g.setColour (midiPulse > 0.05f
                ? juce::Colour (0xff4ef5a8).withAlpha (0.35f + 0.65f * midiPulse)
                : TabLogicTheme::kCreamText.withAlpha (0.14f));
            g.fillRoundedRectangle (led, 1.4f);
        }

        // Logic Pro–style Translucent Frosted Glass Console Fader Cap (live stereo meter shines right through!)
        const float capW = 10.0f;
        const float capH = 16.0f;
        juce::Rectangle<float> cap (thumbX - capW * 0.5f, volTrack.getCentreY() - capH * 0.5f, capW, capH);
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        g.fillRoundedRectangle (cap.translated (0.0f, 1.0f), 3.0f);
        juce::ColourGradient capGrad (volActive ? TabLogicTheme::kCreamText.withAlpha (0.64f)
                                                : juce::Colours::white.withAlpha (0.44f),
                                      cap.getX(), cap.getY(),
                                      volActive ? TabLogicTheme::kAmberTape.withAlpha (0.46f)
                                                : TabLogicTheme::kHeaderBg.brighter (0.28f).withAlpha (0.28f),
                                      cap.getX(), cap.getBottom(), false);
        g.setGradientFill (capGrad);
        g.fillRoundedRectangle (cap, 3.0f);
        g.setColour (volActive ? TabLogicTheme::kAmberTape.withAlpha (0.95f)
                               : TabLogicTheme::kCreamText.withAlpha (0.78f));
        g.drawRoundedRectangle (cap, 3.0f, 0.95f);
        // Center unity notch (glows amber when at 0.0 dB unity or actively dragging)
        g.setColour ((atUnity || volActive) ? TabLogicTheme::kAmberTape.withAlpha (0.95f)
                                            : juce::Colours::white.withAlpha (0.72f));
        g.fillRect (cap.getCentreX() - 0.7f, cap.getY() + 2.8f, 1.4f, cap.getHeight() - 5.6f);

        // Crisp live dB count right beside slider (prevent ugly "-0.0dB"!)
        if (std::abs (db) < 0.05) db = 0.0;
        const juce::String dbTxt = (db <= -59.5) ? "-inf"
                                                 : ((db > 0.05 ? "+" : "") + juce::String (db, 1));
        g.setColour (volActive ? TabLogicTheme::kCreamText
                               : (db > 0.05 ? TabLogicTheme::kAmberTape : TabLogicTheme::kLcdText));
        g.setFont (TabLogicTheme::lcdFont (9.0f));
        g.drawText (dbTxt + "dB", static_cast<int> (volTrack.getRight()) + 3, static_cast<int> (btnY),
                    static_cast<int> (dbW), static_cast<int> (btnH), juce::Justification::centredRight);

        g.setColour (TabLogicTheme::kGridSub);
        g.drawHorizontalLine (static_cast<int> (y + trackHeight - 1.0f), 0.0f, bounds.getWidth());

        // Regions (clips) clipped cleanly to grid area
        juce::Graphics::ScopedSaveState clipSs (g);
        g.reduceClipRegion (static_cast<int> (gridX), static_cast<int> (y),
                            static_cast<int> (gridW + 4.0f), static_cast<int> (trackHeight));

        const bool trackIsFrozen = TabLogicTrackFreeze::isTrackFrozen (*track);
        for (auto* clip : track->getClips())
        {
            const bool isFrozenStem = TabLogicTrackFreeze::isFreezeClip (*clip);
            // When a track is frozen, hide its muted original clips cleanly so ONLY the frosted ice stem is shown!
            if (trackIsFrozen && ! isFrozenStem)
                continue;

            const auto clipCol = isFrozenStem ? juce::Colour (0xff46bce6) : tCol;
            const double startS = clip->getPosition().getStart().inSeconds();
            const double endS   = clip->getPosition().getEnd().inSeconds();
            const float rx  = timeToX (startS, gridX, gridW);
            const float rx2 = timeToX (endS, gridX, gridW);
            const float rw  = juce::jmax (14.0f, rx2 - rx);
            juce::Rectangle<float> r (rx, y + 5.0f, rw, trackHeight - 10.0f);
            const bool isClipSel = (clip == draggedClip || clip == selectedClip || selectedClips.count (clip) > 0);

            // Flagship Logic 11 Satin Region Card: soft elevation shadow + satin body + crisp top specular rim
            g.setColour (juce::Colours::black.withAlpha (clip == draggedClip ? 0.48f : (isClipSel ? 0.34f : 0.24f)));
            g.fillRoundedRectangle (r.translated (0.0f, clip == draggedClip ? 3.2f : 1.5f), 5.5f);

            juce::ColourGradient bodyGrad (clipCol.darker (isFrozenStem ? 0.24f : 0.38f).withAlpha (isClipSel ? 0.97f : 0.91f), r.getX(), r.getY() + 14.0f,
                                           clipCol.darker (isFrozenStem ? 0.40f : 0.56f).withAlpha (isClipSel ? 0.99f : 0.94f), r.getX(), r.getBottom(), false);
            g.setGradientFill (bodyGrad);
            g.fillRoundedRectangle (r, 5.5f);

            const bool hasTakeDisc = (dynamic_cast<te::WaveAudioClip*> (clip) != nullptr
                                      && dynamic_cast<te::WaveAudioClip*> (clip)->hasAnyTakes()
                                      && dynamic_cast<te::WaveAudioClip*> (clip)->getNumTakes (false) > 1);
            const float hdrH = hasTakeDisc ? 26.0f : 16.0f;

            // Vibrant satin top header bar (spacious 26px on Take Folders so Disclosure & Take Dropdown are unmistakable!)
            auto titleStrip = r.withHeight (hdrH);
            {
                juce::Graphics::ScopedSaveState hdrSs (g);
                g.reduceClipRegion (titleStrip.toNearestInt());
                juce::ColourGradient hdrGrad (clipCol.brighter (0.18f), r.getX(), r.getY(),
                                              clipCol.darker (0.06f),   r.getX(), r.getY() + hdrH, false);
                g.setGradientFill (hdrGrad);
                g.fillRoundedRectangle (r, 5.5f);
            }
            // Crisp 1px top specular highlight + hairline under header + clean card border
            g.setColour (juce::Colours::white.withAlpha (isFrozenStem ? 0.46f : (isClipSel ? 0.38f : 0.26f)));
            g.drawHorizontalLine (static_cast<int> (r.getY() + 1.0f), r.getX() + 4.0f, r.getRight() - 4.0f);
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            g.drawHorizontalLine (static_cast<int> (r.getY() + hdrH), r.getX() + 1.0f, r.getRight() - 1.0f);
            g.setColour (isClipSel ? TabLogicTheme::kCreamText.withAlpha (0.82f)
                                   : clipCol.brighter (0.16f).withAlpha (0.42f));
            g.drawRoundedRectangle (r.reduced (0.4f), 5.5f, isClipSel ? 1.35f : 0.85f);

            const bool brightHdr = (clipCol.getPerceivedBrightness() > 0.54f);
            g.setColour (brightHdr ? TabLogicTheme::kForestBg.darker (0.60f) : TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (hasTakeDisc ? 10.6f : 10.2f, true));
            const juce::String clipTitle = clip->getName() + (clip->isLooping() ? " [Loop]" : "");
            if (! hasTakeDisc || r.getWidth() >= 280.0f)
            {
                auto titleTextR = titleStrip.toNearestInt()
                                      .withTrimmedLeft (hasTakeDisc ? 146 : 6)
                                      .withTrimmedRight (hasTakeDisc ? 76 : 6);
                g.drawText (clipTitle, titleTextR, juce::Justification::centredLeft, true);
            }

            // Frosted Ice Crystal Badge on Frozen Stem Regions
            if (isFrozenStem && r.getWidth() >= 48.0f)
            {
                const float fcx = r.getRight() - 10.0f;
                const float fcy = r.getY() + 8.0f;
                g.setColour (juce::Colours::white.withAlpha (0.95f));
                for (int arm = 0; arm < 6; ++arm)
                {
                    const float ang = static_cast<float> (arm) * (juce::MathConstants<float>::pi / 3.0f);
                    g.drawLine (fcx, fcy, fcx + std::cos (ang) * 4.2f, fcy + std::sin (ang) * 4.2f, 1.0f);
                }
                g.setColour (juce::Colour (0xff8ce8ff).withAlpha (0.55f));
                g.drawRoundedRectangle (r.reduced (0.5f), 5.5f, 1.2f);
            }

            // Logic Pro Take Folder Header: Big Top-Left Disclosure Button + Take Dropdown Pill + 1-Click Bounce Pill!
            bool isTakeFolderClip = false;
            if (auto* wcTk = dynamic_cast<te::WaveAudioClip*> (clip))
            {
                if (wcTk->hasAnyTakes() && wcTk->getNumTakes (false) > 1)
                {
                    isTakeFolderClip = true;
                    const int nTakes = wcTk->getNumTakes (false);
                    const int curT = wcTk->getCurrentTake();
                    const bool exp = TabLogicAudioRecording::isTakeFolderExpanded (*wcTk);
                    auto& cmTop = wcTk->getCompManager();
                    const bool isCompTop = cmTop.isCurrentTakeComp();

                    // Big Top-Left Logic Pro Disclosure Arrow Button (28x22 — click to unfold/fold ALL Take Lanes!)
                    juce::Rectangle<float> discBtnR (r.getX() + 3.0f, r.getY() + 2.0f, 26.0f, 22.0f);
                    g.setColour (exp ? TabLogicTheme::kAmberTape.withAlpha (0.94f) : TabLogicTheme::kForestBg.withAlpha (0.72f));
                    g.fillRoundedRectangle (discBtnR, 4.5f);
                    g.setColour (exp ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText.withAlpha (0.78f));
                    g.drawRoundedRectangle (discBtnR, 4.5f, 1.0f);

                    juce::Path discTri;
                    const float dcx = discBtnR.getCentreX();
                    const float dcy = discBtnR.getCentreY();
                    if (exp)
                        discTri.addTriangle (dcx - 5.8f, dcy - 3.2f, dcx + 5.8f, dcy - 3.2f, dcx, dcy + 4.8f);
                    else
                        discTri.addTriangle (dcx - 3.4f, dcy - 5.5f, dcx - 3.4f, dcy + 5.5f, dcx + 5.2f, dcy);
                    g.setColour (exp ? TabLogicTheme::kForestBg : TabLogicTheme::kLcdText);
                    g.fillPath (discTri);

                    const juce::String compLetter = juce::String::charToString (
                        static_cast<juce::juce_wchar> ('A' + juce::jmax (0, curT - nTakes) % 26));
                    const juce::String tkLbl = isCompTop
                        ? ("Comp " + compLetter)
                        : ("Take " + juce::String (curT + 1) + "/" + juce::String (nTakes));

                    // Big Take Folder Dropdown Menu Pill placed RIGHT BESIDE the Disclosure Arrow (clean vector chevron!)
                    const float pillW = juce::jmin (104.0f, juce::jmax (44.0f, r.getWidth() - 36.0f));
                    juce::Rectangle<float> tkR (r.getX() + 33.0f, r.getY() + 2.0f, pillW, 22.0f);
                    g.setColour (isCompTop ? juce::Colour (0xff1f6899) : TabLogicTheme::kAmberTape.darker (0.26f));
                    g.fillRoundedRectangle (tkR, 4.5f);
                    g.setColour (isCompTop ? juce::Colour (0xff78d4ff).withAlpha (0.90f) : TabLogicTheme::kLcdText.withAlpha (0.82f));
                    g.drawRoundedRectangle (tkR, 4.5f, 1.0f);
                    g.setColour (TabLogicTheme::kCreamText);
                    g.setFont (TabLogicTheme::uiFont (10.2f, true));
                    g.drawText (tkLbl, tkR.withTrimmedRight (14.0f).withTrimmedLeft (5.0f).toNearestInt(), juce::Justification::centredLeft, true);
                    {
                        const float chX = tkR.getRight() - 8.5f;
                        const float chY = tkR.getCentreY() - 1.2f;
                        juce::Path ch;
                        ch.startNewSubPath (chX - 2.8f, chY);
                        ch.lineTo (chX, chY + 3.0f);
                        ch.lineTo (chX + 2.8f, chY);
                        g.setColour (TabLogicTheme::kCreamText.withAlpha (0.88f));
                        g.strokePath (ch, juce::PathStrokeType (1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    }

                    if (r.getWidth() >= 216.0f)
                    {
                        // Big 1-Click "Bounce" (Flatten & Merge Comp/Take down to single WAV!)
                        juce::Rectangle<float> bR (r.getRight() - 70.0f, r.getY() + 2.0f, 67.0f, 22.0f);
                        g.setColour (juce::Colour (0xff247558));
                        g.fillRoundedRectangle (bR, 4.5f);
                        g.setColour (juce::Colour (0xff66e0a8).withAlpha (0.85f));
                        g.drawRoundedRectangle (bR, 4.5f, 1.0f);
                        g.setColour (TabLogicTheme::kCreamText);
                        g.setFont (TabLogicTheme::uiFont (10.0f, true));
                        g.drawText ("Bounce", bR.toNearestInt(), juce::Justification::centred);
                    }

                    // Master Comp Lane: draw vertical Logic Pro splice lines & T1/T2/T3 badges across the top clip body!
                    if (isCompTop)
                    {
                        const auto compTree = cmTop.getActiveTakeTree();
                        auto compBody = r.withTrimmedTop (hdrH);
                        for (int si = 0; si < compTree.getNumChildren(); ++si)
                        {
                            const auto sec = compTree.getChild (si);
                            const int secTk = static_cast<int> (sec.getProperty (te::IDs::takeIndex, 0));
                            const auto srng = cmTop.getSectionTimes (sec);
                            const float sx1 = juce::jmax (compBody.getX(), timeToX (startS + srng.getStart(), gridX, gridW));
                            const float sx2 = juce::jmin (compBody.getRight(), timeToX (startS + srng.getEnd(), gridX, gridW));
                            if (sx2 > sx1 + 18.0f)
                            {
                                g.setColour (juce::Colour (0xff6ad8ff).withAlpha (0.85f));
                                g.setFont (TabLogicTheme::lcdFont (8.2f));
                                g.drawText ("T" + juce::String (secTk + 1), static_cast<int> (sx1 + 4),
                                            static_cast<int> (compBody.getY() + 1), 22, 12, juce::Justification::centredLeft);
                            }
                            if (si > 0 && sx1 > compBody.getX() + 2.0f && sx1 < compBody.getRight() - 2.0f)
                            {
                                g.setColour (TabLogicTheme::kLcdText.withAlpha (0.85f));
                                g.drawLine (sx1, compBody.getY(), sx1, compBody.getBottom(), 1.3f);
                            }
                        }
                    }
                }
            }
            if (isTakeFolderClip)
            {
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.88f));
                g.drawRoundedRectangle (r, 5.5f, 1.4f);
            }

            auto body = r.withTrimmedTop (hdrH + 1.0f).reduced (2.0f, 1.0f);

            if (auto* mc = dynamic_cast<te::MidiClip*> (clip))
            {
                const auto& notes = mc->getSequence().getNotes();
                if (! notes.isEmpty())
                {
                    int minNote = 127, maxNote = 0;
                    for (auto* n : notes)
                    {
                        minNote = juce::jmin (minNote, n->getNoteNumber());
                        maxNote = juce::jmax (maxNote, n->getNoteNumber());
                    }
                    const int span = juce::jmax (12, maxNote - minNote + 2);
                    const double clipLenBeats = juce::jmax (0.25, clip->getPosition().getLength().inSeconds() * (bpm / 60.0));

                    // Option 3 luminous MIDI note silhouettes floating in smoked-glass region
                    const auto noteGlow = tCol.brighter (0.44f);
                    for (auto* n : notes)
                    {
                        const float nx = body.getX() + static_cast<float> (n->getStartBeat().inBeats() / clipLenBeats) * body.getWidth();
                        const float nw = juce::jmax (3.0f, static_cast<float> (n->getLengthBeats().inBeats() / clipLenBeats) * body.getWidth());
                        const float normPitch = static_cast<float> (n->getNoteNumber() - minNote) / static_cast<float> (span);
                        const float ny = body.getBottom() - normPitch * (body.getHeight() - 4.0f) - 3.5f;
                        if (nx >= body.getX() && nx < body.getRight())
                        {
                            const float drawW = juce::jmin (nw, body.getRight() - nx);
                            g.setColour (noteGlow.withAlpha (0.92f));
                            g.fillRoundedRectangle (nx, ny, drawW, 3.0f, 1.2f);
                            g.setColour (juce::Colours::white.withAlpha (0.30f));
                            g.fillRect (nx + 0.5f, ny, juce::jmax (1.0f, drawW - 1.0f), 0.9f);
                        }
                    }
                }

                // Non-Destructive MIDI Region Fade In / Fade Out curves + corner handles (beats Logic Pro!)
                const double fiSec = TabLogicMidiFades::getFadeInSec (*mc);
                const double foSec = TabLogicMidiFades::getFadeOutSec (*mc);
                const auto mCurve  = TabLogicMidiFades::getCurveType (*mc);
                const float fiX = juce::jlimit (r.getX(), r.getCentreX(), timeToX (startS + fiSec, gridX, gridW));
                const float foX = juce::jlimit (r.getCentreX(), r.getRight(), timeToX (endS - foSec, gridX, gridW));

                if (fiSec > 0.01 && fiX > r.getX() + 1.0f)
                {
                    juce::Path fillP, strokeP;
                    fillP.startNewSubPath (r.getX(), body.getY());
                    fillP.lineTo (fiX, body.getY());
                    for (int s = 12; s >= 0; --s)
                    {
                        const double t = static_cast<double> (s) / 12.0;
                        const float px = r.getX() + static_cast<float> (t) * (fiX - r.getX());
                        const float py = body.getBottom() - static_cast<float> (TabLogicMidiFades::evaluateCurve (t, mCurve)) * body.getHeight();
                        fillP.lineTo (px, py);
                        if (s == 12) strokeP.startNewSubPath (px, py);
                        else strokeP.lineTo (px, py);
                    }
                    fillP.closeSubPath();
                    g.setColour (TabLogicTheme::kForestBg.withAlpha (0.42f));
                    g.fillPath (fillP);
                    g.setColour (TabLogicTheme::kAmberTape);
                    g.strokePath (strokeP, juce::PathStrokeType (1.6f));
                }

                if (foSec > 0.01 && foX < r.getRight() - 1.0f)
                {
                    juce::Path fillP, strokeP;
                    fillP.startNewSubPath (r.getRight(), body.getY());
                    fillP.lineTo (foX, body.getY());
                    for (int s = 0; s <= 12; ++s)
                    {
                        const double t = static_cast<double> (s) / 12.0;
                        const float px = foX + static_cast<float> (t) * (r.getRight() - foX);
                        const float py = body.getBottom() - static_cast<float> (TabLogicMidiFades::evaluateCurve (1.0 - t, mCurve)) * body.getHeight();
                        fillP.lineTo (px, py);
                        if (s == 0) strokeP.startNewSubPath (px, py);
                        else strokeP.lineTo (px, py);
                    }
                    fillP.closeSubPath();
                    g.setColour (TabLogicTheme::kForestBg.withAlpha (0.42f));
                    g.fillPath (fillP);
                    g.setColour (TabLogicTheme::kAmberTape);
                    g.strokePath (strokeP, juce::PathStrokeType (1.6f));
                }

                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
                juce::Path triL, triR;
                triL.addTriangle (fiX, body.getY(), fiX + 6.5f, body.getY(), fiX, body.getY() + 6.5f);
                triR.addTriangle (foX, body.getY(), foX - 6.5f, body.getY(), foX, body.getY() + 6.5f);
                g.fillPath (triL);
                g.fillPath (triR);
            }
            else if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
            {
                // Draw Flex Stretch Segment Tints (green = slowed, coral = sped up) when Flex View is ON!
                if (showFlexView && wc->getWarpTime())
                {
                    const auto& wms = wc->getWarpTimeManager().getMarkers();
                    for (int wi = 0; wi + 1 < wms.size(); ++wi)
                    {
                        const double srcSpan  = wms[wi + 1]->sourceTime.inSeconds() - wms[wi]->sourceTime.inSeconds();
                        const double warpSpan = wms[wi + 1]->warpTime.inSeconds()   - wms[wi]->warpTime.inSeconds();
                        if (srcSpan <= 0.005 || warpSpan <= 0.005) continue;
                        const double ratio = warpSpan / srcSpan;
                        if (std::abs (ratio - 1.0) > 0.025)
                        {
                            const float sx1 = juce::jmax (body.getX(), timeToX (startS + wms[wi]->warpTime.inSeconds(), gridX, gridW));
                            const float sx2 = juce::jmin (body.getRight(), timeToX (startS + wms[wi + 1]->warpTime.inSeconds(), gridX, gridW));
                            if (sx2 > sx1)
                            {
                                g.setColour ((ratio > 1.0 ? juce::Colour (0xff48c98a) : juce::Colour (0xfff27b52)).withAlpha (0.28f));
                                g.fillRect (sx1, body.getY(), sx2 - sx1, body.getHeight());
                            }
                        }
                    }
                }

                // Crisp Logic Pro HD Anti-Aliased Vector Audio Waveforms (2048-bin Peak + RMS Core + Exact Trim & Fades!)
                const float midY = body.getCentreY();
                const float halfH = body.getHeight() * 0.45f;
                const float gainLin = juce::Decibels::decibelsToGain (wc->getGainDB());
                const double clipDur = juce::jmax (0.05, endS - startS);
                const double clipOff = juce::jmax (0.0, wc->getPosition().getOffset().inSeconds());
                const double waveFiSec = wc->getFadeIn().inSeconds();
                const double waveFoSec = wc->getFadeOut().inSeconds();

                // Razor-thin Logic 0 dB center axis hairline (silence stays razor clean, zero fake blocks!)
                g.setColour (juce::Colours::white.withAlpha (0.28f));
                g.drawLine (body.getX(), midY, body.getRight(), midY, 0.75f);

                auto drawHdWaveSlice = [&] (const WaveformCacheEntry& wd, float x0, float x1,
                                            double sliceOffsetSec, double sliceDurSec,
                                            juce::Colour outerCol, juce::Colour innerCol)
                {
                    if (wd.peak.empty() || x1 <= x0 + 1.0f) return;
                    const int nBins = static_cast<int> (wd.peak.size());
                    const double fileLen = (wd.lengthSec > 0.05) ? wd.lengthSec : sliceDurSec;
                    const float visX0 = juce::jmax (x0, gridX);
                    const float visX1 = juce::jmin (x1, gridX + gridW);
                    if (visX1 <= visX0 + 1.0f) return;

                    const int numPts = juce::jlimit (2, 1600, static_cast<int> (std::ceil (visX1 - visX0)));
                    const float stepX = (visX1 - visX0) / static_cast<float> (juce::jmax (1, numPts - 1));
                    std::vector<float> topPk (static_cast<size_t> (numPts), 0.0f);
                    std::vector<float> topRms (static_cast<size_t> (numPts), 0.0f);

                    for (int p = 0; p < numPts; ++p)
                    {
                        const float px = visX0 + static_cast<float> (p) * stepX;
                        const double f0 = juce::jlimit (0.0, 1.0, static_cast<double> ((px - x0) / juce::jmax (1.0f, x1 - x0)));
                        const double f1 = juce::jlimit (0.0, 1.0, static_cast<double> ((px + stepX - x0) / juce::jmax (1.0f, x1 - x0)));
                        const double t0 = sliceOffsetSec + f0 * sliceDurSec;
                        const double t1 = sliceOffsetSec + f1 * sliceDurSec;

                        const double binF0 = (t0 / fileLen) * static_cast<double> (nBins - 1);
                        const double binF1 = (t1 / fileLen) * static_cast<double> (nBins - 1);
                        const int b0 = juce::jlimit (0, nBins - 1, static_cast<int> (std::floor (binF0)));
                        const int b1 = juce::jlimit (b0, nBins - 1, static_cast<int> (std::ceil (binF1)));

                        float pk = 0.0f, rm = 0.0f;
                        if (b0 == b1)
                        {
                            const int bNext = juce::jmin (nBins - 1, b0 + 1);
                            const float frac = static_cast<float> (juce::jlimit (0.0, 1.0, binF0 - std::floor (binF0)));
                            pk = wd.peak[static_cast<size_t> (b0)] * (1.0f - frac) + wd.peak[static_cast<size_t> (bNext)] * frac;
                            rm = wd.rms [static_cast<size_t> (b0)] * (1.0f - frac) + wd.rms [static_cast<size_t> (bNext)] * frac;
                        }
                        else
                        {
                            for (int b = b0; b <= b1; ++b)
                            {
                                pk = juce::jmax (pk, wd.peak[static_cast<size_t> (b)]);
                                rm = juce::jmax (rm, wd.rms [static_cast<size_t> (b)]);
                            }
                        }

                        // Apply non-destructive fade envelope cleanly to waveform silhouette
                        const double relClipT = f0 * sliceDurSec;
                        float fEnv = 1.0f;
                        if (waveFiSec > 0.002 && relClipT < waveFiSec) fEnv *= static_cast<float> (relClipT / waveFiSec);
                        if (waveFoSec > 0.002 && (sliceDurSec - relClipT) < waveFoSec) fEnv *= static_cast<float> ((sliceDurSec - relClipT) / waveFoSec);

                        topPk[static_cast<size_t> (p)]  = juce::jlimit (0.0f, 1.0f, pk * gainLin * fEnv) * halfH;
                        topRms[static_cast<size_t> (p)] = juce::jlimit (0.0f, 1.0f, rm * gainLin * fEnv) * halfH;
                    }

                    juce::Path pkPath, rmsPath;
                    pkPath.startNewSubPath (visX0, midY);
                    rmsPath.startNewSubPath (visX0, midY);
                    for (int p = 0; p < numPts; ++p)
                    {
                        const float px = visX0 + static_cast<float> (p) * stepX;
                        pkPath.lineTo (px, midY - topPk[static_cast<size_t> (p)]);
                        rmsPath.lineTo (px, midY - topRms[static_cast<size_t> (p)]);
                    }
                    for (int p = numPts - 1; p >= 0; --p)
                    {
                        const float px = visX0 + static_cast<float> (p) * stepX;
                        pkPath.lineTo (px, midY + topPk[static_cast<size_t> (p)]);
                        rmsPath.lineTo (px, midY + topRms[static_cast<size_t> (p)]);
                    }
                    pkPath.closeSubPath();
                    rmsPath.closeSubPath();

                    g.setColour (outerCol);
                    g.fillPath (pkPath);
                    g.setColour (innerCol);
                    g.fillPath (rmsPath);
                    g.setColour (outerCol.brighter (0.18f).withAlpha (0.55f));
                    g.strokePath (pkPath, juce::PathStrokeType (0.65f));
                };

                const bool drawCompositeCompWave = (isTakeFolderClip && wc->getCompManager().isCurrentTakeComp());
                if (drawCompositeCompWave)
                {
                    auto& cmWave = wc->getCompManager();
                    const auto compTree = cmWave.getActiveTakeTree();
                    const auto takesTree = cmWave.getTakesTree();
                    const int nBaseT = wc->getNumTakes (false);
                    for (int si = 0; si < compTree.getNumChildren(); ++si)
                    {
                        const auto sec = compTree.getChild (si);
                        const int secTk = juce::jlimit (0, juce::jmax (0, nBaseT - 1),
                                                        static_cast<int> (sec.getProperty (te::IDs::takeIndex, 0)));
                        const auto srng = cmWave.getSectionTimes (sec);
                        const float sx1 = juce::jmax (body.getX(), timeToX (startS + srng.getStart(), gridX, gridW));
                        const float sx2 = juce::jmin (body.getRight(), timeToX (startS + srng.getEnd(), gridX, gridW));
                        if (sx2 <= sx1 || secTk >= takesTree.getNumChildren()) continue;

                        const auto srcStr = takesTree.getChild (secTk).getProperty (te::IDs::source).toString();
                        juce::File tf = juce::File::isAbsolutePath (srcStr)
                                            ? juce::File (srcStr)
                                            : te::SourceFileReference::findFileFromString (edit, srcStr);
                        if (! tf.existsAsFile()) continue;
                        const juce::Colour sliceCol = (secTk % 2 == 0)
                            ? juce::Colour (0xffe8f4ff).withAlpha (0.86f)
                            : juce::Colour (0xffd8ffee).withAlpha (0.86f);
                        drawHdWaveSlice (getWaveformData (tf), sx1, sx2, srng.getStart(), srng.getLength(),
                                         sliceCol, juce::Colours::white.withAlpha (0.30f));
                    }
                }
                else
                {
                    // Authentic Logic Pro luminous silver-white waveform on rich colored region!
                    const auto waveOuter = juce::Colour (0xfff2f6f8).withAlpha (0.84f);
                    const auto waveInner = juce::Colours::white.withAlpha (0.30f);
                    drawHdWaveSlice (getWaveformData (wc->getCurrentSourceFile()),
                                     body.getX(), body.getRight(), clipOff, clipDur,
                                     waveOuter, waveInner);
                }

                // Draw Flex Transient Ticks & Option 3 Glowing Dual-Diamond Warp Marker Pins when Flex View is ON!
                if (showFlexView)
                {
                    const auto& transients = getTransientsForFile (wc->getCurrentSourceFile());
                    g.setColour (juce::Colour (0xff5ce6ff).withAlpha (0.35f));
                    for (double trSec : transients)
                    {
                        double drawSec = trSec;
                        if (wc->getWarpTime())
                            drawSec = wc->getWarpTimeManager().sourceTimeToWarpTime (te::TimePosition::fromSeconds (trSec)).inSeconds();
                        const float tx = timeToX (startS + drawSec, gridX, gridW);
                        if (tx > body.getX() + 2.0f && tx < body.getRight() - 2.0f)
                            g.drawVerticalLine (static_cast<int> (tx), body.getY() + 2.0f, body.getBottom() - 2.0f);
                    }

                    if (wc->getWarpTime())
                    {
                        const auto& wms = wc->getWarpTimeManager().getMarkers();
                        for (int wi = 1; wi < wms.size() - 1; ++wi)
                        {
                            const float wx = timeToX (startS + wms[wi]->warpTime.inSeconds(), gridX, gridW);
                            if (wx < body.getX() || wx > body.getRight()) continue;
                            const bool activePin = (dragMode == DragMode::MoveWarpMarker && draggedWarpClip == wc && draggedWarpMarkerIdx == wi);
                            const auto pinCol = activePin ? TabLogicTheme::kAmberTape : juce::Colour (0xff6be8ff);
                            g.setColour (pinCol.withAlpha (0.35f));
                            g.fillRect (wx - 2.2f, body.getY(), 4.4f, body.getHeight());
                            g.setColour (pinCol);
                            g.fillRect (wx - 0.8f, body.getY(), 1.6f, body.getHeight());

                            juce::Path topPin, botPin;
                            topPin.addTriangle (wx - 4.5f, body.getY(), wx + 4.5f, body.getY(), wx, body.getY() + 7.0f);
                            botPin.addTriangle (wx - 4.5f, body.getBottom(), wx + 4.5f, body.getBottom(), wx, body.getBottom() - 7.0f);
                            g.fillPath (topPin);
                            g.fillPath (botPin);
                            g.setColour (TabLogicTheme::kForestBg);
                            g.strokePath (topPin, juce::PathStrokeType (0.8f));
                            g.strokePath (botPin, juce::PathStrokeType (0.8f));
                        }
                    }

                    // Compact "FLEX" badge in bottom-right of Flex-enabled audio clip
                    if (body.getWidth() > 54.0f)
                    {
                        juce::String fTxt = "FLEX";
                        if (std::abs (wc->getSpeedRatio() - 1.0) > 0.02)
                            fTxt += " " + juce::String (wc->getSpeedRatio(), 2) + "x";
                        else if (std::abs (wc->getPitchChange()) > 0.1f)
                            fTxt += " " + juce::String (wc->getPitchChange() > 0 ? "+" : "") + juce::String (juce::roundToInt (wc->getPitchChange())) + "st";
                        juce::Rectangle<float> fb (r.getRight() - 56.0f, r.getBottom() - 15.0f, 52.0f, 13.0f);
                        g.setColour (juce::Colour (0xff36c9b8).darker (0.55f).withAlpha (0.9f));
                        g.fillRoundedRectangle (fb, 3.0f);
                        g.setColour (TabLogicTheme::kCreamText);
                        g.setFont (TabLogicTheme::lcdFont (7.8f));
                        g.drawText (fTxt, fb.toNearestInt(), juce::Justification::centred);
                    }
                }

                // Pro Tools–style "ARA" badge on Melodyne-enabled audio clips!
                if (ProsodyMelodyne::isClipUsingMelodyneAra (*wc) && body.getWidth() > 48.0f)
                {
                    const float araX = TabLogicFlexWarp::isFlexEnabled (*wc) ? (r.getRight() - 102.0f) : (r.getRight() - 44.0f);
                    juce::Rectangle<float> ab (araX, r.getBottom() - 15.0f, 40.0f, 13.0f);
                    g.setColour (juce::Colour (0xffb86228).withAlpha (0.92f));
                    g.fillRoundedRectangle (ab, 3.0f);
                    g.setColour (TabLogicTheme::kCreamText);
                    g.setFont (TabLogicTheme::lcdFont (7.8f));
                    g.drawText ("ARA", ab.toNearestInt(), juce::Justification::centred);
                }

                // Pro Tools / Studio One–style Interactive Inline Clip Gain Line (drag vertically to scale waveform live!)
                if (! showAutomation && ! showFlexView && body.getWidth() > 36.0f && body.getHeight() > 22.0f)
                {
                    const float gDb = juce::jlimit (-24.0f, 12.0f, wc->getGainDB());
                    const float gNorm = (gDb + 24.0f) / 36.0f; // 0 = -24dB (bottom), 0.667 = 0dB, 1 = +12dB (top)
                    const float gainY = body.getBottom() - 4.0f - gNorm * (body.getHeight() - 8.0f);
                    const bool isGainDrag = (dragMode == DragMode::ClipGainLine && draggedClip == clip);
                    const bool nonZeroGain = (std::abs (gDb) > 0.05f);

                    g.setColour (isGainDrag ? TabLogicTheme::kLcdText
                                            : (nonZeroGain ? TabLogicTheme::kAmberTape.withAlpha (0.78f)
                                                           : TabLogicTheme::kCreamText.withAlpha (isClipSel ? 0.42f : 0.18f)));
                    g.drawHorizontalLine (static_cast<int> (gainY), body.getX() + 3.0f, body.getRight() - 3.0f);

                    // Crisp center grab handle pill on the inline clip gain line
                    if (isClipSel || nonZeroGain || isGainDrag)
                    {
                        const float hx = body.getCentreX();
                        juce::Rectangle<float> handle (hx - 9.0f, gainY - 2.5f, 18.0f, 5.0f);
                        g.setColour (isGainDrag ? TabLogicTheme::kAmberTape : TabLogicTheme::kForestBg.withAlpha (0.85f));
                        g.fillRoundedRectangle (handle, 2.5f);
                        g.setColour (isGainDrag ? TabLogicTheme::kCreamText : TabLogicTheme::kAmberTape.withAlpha (0.85f));
                        g.drawRoundedRectangle (handle, 2.5f, 0.9f);
                    }
                }

                // Pro Tools–style Clip Gain badge when non-zero!
                if (std::abs (wc->getGainDB()) > 0.05f && body.getWidth() > 46.0f)
                {
                    const juce::String gTxt = (wc->getGainDB() > 0.0f ? "+" : "") + juce::String (wc->getGainDB(), 1) + " dB";
                    juce::Rectangle<float> cgR (r.getX() + 4.0f, r.getBottom() - 15.0f, 44.0f, 13.0f);
                    g.setColour (TabLogicTheme::kForestBg.withAlpha (0.82f));
                    g.fillRoundedRectangle (cgR, 3.0f);
                    g.setColour (TabLogicTheme::kAmberTape);
                    g.setFont (TabLogicTheme::lcdFont (8.2f));
                    g.drawText (gTxt, cgR.toNearestInt(), juce::Justification::centred);
                }

                // Interactive Logic Pro Fade In / Fade Out curves (gain OR Tape Start/Stop speed ramp!) + corner handles
                const double fiSec = wc->getFadeIn().inSeconds();
                const double foSec = wc->getFadeOut().inSeconds();
                const float fiX = juce::jlimit (r.getX(), r.getCentreX(), timeToX (startS + fiSec, gridX, gridW));
                const float foX = juce::jlimit (r.getCentreX(), r.getRight(), timeToX (endS - foSec, gridX, gridW));

                const auto evalWaveCurve = [] (double t, te::AudioFadeCurve::Type ct) -> double
                {
                    const double x = juce::jlimit (0.0, 1.0, t);
                    if (ct == te::AudioFadeCurve::sCurve)  return x * x * (3.0 - 2.0 * x);
                    if (ct == te::AudioFadeCurve::convex)  return std::sqrt (x);
                    if (ct == te::AudioFadeCurve::concave) return x * x;
                    return x;
                };

                if (fiSec > 0.01 && fiX > r.getX() + 1.0f)
                {
                    const bool isTape = (wc->getFadeInBehaviour() == te::AudioClipBase::speedRamp);
                    juce::Path fillP, strokeP;
                    fillP.startNewSubPath (r.getX(), body.getY());
                    fillP.lineTo (fiX, body.getY());
                    for (int s = 12; s >= 0; --s)
                    {
                        const double t = static_cast<double> (s) / 12.0;
                        const float px = r.getX() + static_cast<float> (t) * (fiX - r.getX());
                        const float py = body.getBottom() - static_cast<float> (evalWaveCurve (t, wc->getFadeInType())) * body.getHeight();
                        fillP.lineTo (px, py);
                        if (s == 12) strokeP.startNewSubPath (px, py);
                        else strokeP.lineTo (px, py);
                    }
                    fillP.closeSubPath();
                    g.setColour ((isTape ? juce::Colour (0xfff27b52) : TabLogicTheme::kForestBg).withAlpha (0.45f));
                    g.fillPath (fillP);
                    g.setColour (isTape ? juce::Colour (0xfff27b52) : TabLogicTheme::kAmberTape);
                    g.strokePath (strokeP, juce::PathStrokeType (1.6f));
                }

                if (foSec > 0.01 && foX < r.getRight() - 1.0f)
                {
                    const bool isTape = (wc->getFadeOutBehaviour() == te::AudioClipBase::speedRamp);
                    juce::Path fillP, strokeP;
                    fillP.startNewSubPath (r.getRight(), body.getY());
                    fillP.lineTo (foX, body.getY());
                    for (int s = 0; s <= 12; ++s)
                    {
                        const double t = static_cast<double> (s) / 12.0;
                        const float px = foX + static_cast<float> (t) * (r.getRight() - foX);
                        const float py = body.getBottom() - static_cast<float> (evalWaveCurve (1.0 - t, wc->getFadeOutType())) * body.getHeight();
                        fillP.lineTo (px, py);
                        if (s == 0) strokeP.startNewSubPath (px, py);
                        else strokeP.lineTo (px, py);
                    }
                    fillP.closeSubPath();
                    g.setColour ((isTape ? juce::Colour (0xfff27b52) : TabLogicTheme::kForestBg).withAlpha (0.45f));
                    g.fillPath (fillP);
                    g.setColour (isTape ? juce::Colour (0xfff27b52) : TabLogicTheme::kAmberTape);
                    g.strokePath (strokeP, juce::PathStrokeType (1.6f));
                }

                // Subtle amber Fade In / Out grab triangles
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.9f));
                juce::Path triL, triR;
                triL.addTriangle (fiX, body.getY(), fiX + 7.0f, body.getY(), fiX, body.getY() + 7.0f);
                triR.addTriangle (foX, body.getY(), foX - 7.0f, body.getY(), foX, body.getY() + 7.0f);
                g.fillPath (triL);
                g.fillPath (triR);
            }

            // Loop repeat seam notches + crisp top repeat triangles (DarkStudio / Logic Pro style!)
            if (clip->isLooping())
            {
                const double loopLen = clip->getLoopLength().inSeconds();
                if (loopLen > 0.1)
                {
                    for (double t = startS + loopLen; t < endS - 0.05; t += loopLen)
                    {
                        const float lx = timeToX (t, gridX, gridW);
                        g.setColour (TabLogicTheme::kCreamText.withAlpha (0.45f));
                        g.drawDashedLine ({ lx, r.getY() + 16.0f, lx, r.getBottom() },
                                          std::array<float, 2> { 3.0f, 3.0f }.data(), 2, 1.0f);
                        juce::Path notch;
                        notch.addTriangle (lx - 3.5f, r.getY(), lx + 3.5f, r.getY(), lx, r.getY() + 5.0f);
                        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.88f));
                        g.fillPath (notch);
                    }
                }
            }

            g.setColour (isClipSel ? TabLogicTheme::kAmberTape : tCol.brighter (0.16f).withAlpha (0.72f));
            g.drawRoundedRectangle (r, 5.5f, isClipSel ? 1.8f : 1.0f);
        }

        // Distinct Live Recording Regions:
        //  - Audio Tracks: Crimson Red with real-time scrolling audio waveform
        //  - Software Instrument (MIDI) Tracks: Luminous Emerald-Teal with live piano-roll MIDI note bars (never an audio waveform!)
        if (transport.isRecording() && isArmed)
        {
            const double curSec = transport.getPosition().inSeconds();
            if (curSec > recordStartSec)
            {
                const float rx1 = timeToX (recordStartSec, gridX, gridW);
                const float rx2 = timeToX (curSec, gridX, gridW);
                juce::Rectangle<float> recRect (rx1, y + 5.0f, juce::jmax (10.0f, rx2 - rx1), trackHeight - 10.0f);
                const float pulse = 0.65f + 0.35f * static_cast<float> (std::sin (juce::Time::getMillisecondCounterHiRes() * 0.008));

                if (isAudTrack)
                {
                    // LIVE AUDIO RECORDING — Crimson Red + Real-Time Scrolling Audio Waveform!
                    g.setColour (TabLogicTheme::kRecordRed.darker (0.22f).withAlpha (0.80f));
                    g.fillRoundedRectangle (recRect, 5.0f);
                    g.setColour (TabLogicTheme::kRecordRed.withAlpha (0.88f));
                    g.fillRoundedRectangle (recRect.withHeight (15.0f), 4.5f);

                    auto wb = recRect.withTrimmedTop (16.0f).reduced (2.0f, 2.0f);
                    const float midY = wb.getCentreY();
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (0.18f));
                    g.drawHorizontalLine (static_cast<int> (midY), wb.getX(), wb.getRight());

                    if (! liveRecordPeaks.empty() && recRect.getWidth() > 14.0f)
                    {
                        const float maxH = wb.getHeight() * 0.46f;
                        const int nPk = static_cast<int> (liveRecordPeaks.size());
                        const float stepX = wb.getWidth() / static_cast<float> (juce::jmax (1, nPk));
                        g.setColour (TabLogicTheme::kCreamText.withAlpha (0.88f));
                        for (int k = 0; k < nPk; ++k)
                        {
                            const float amp = juce::jlimit (0.04f, 1.0f, std::sqrt (liveRecordPeaks[static_cast<size_t> (k)]));
                            const float barH = amp * maxH;
                            g.fillRect (wb.getX() + static_cast<float> (k) * stepX, midY - barH,
                                        juce::jmax (1.2f, stepX * 0.8f), juce::jmax (1.5f, barH * 2.0f));
                        }
                    }

                    g.setColour (TabLogicTheme::kCreamText.withAlpha (0.75f + 0.25f * pulse));
                    g.drawRoundedRectangle (recRect, 5.0f, 1.5f);

                    // Pulsing red record LED dot + clear AUDIO label
                    g.setColour (juce::Colours::white.withAlpha (pulse));
                    g.fillEllipse (recRect.getX() + 6.0f, recRect.getY() + 4.5f, 6.0f, 6.0f);
                    g.setColour (TabLogicTheme::kCreamText);
                    g.setFont (TabLogicTheme::uiFont (9.4f, true));
                    const juce::String recLbl = (transport.looping.get() || liveRecordPass > 1)
                        ? ("REC AUDIO  -  Take " + juce::String (liveRecordPass))
                        : "REC AUDIO";
                    g.drawText (recLbl, recRect.withTrimmedLeft (15.0f).withHeight (15.0f).toNearestInt(), juce::Justification::centredLeft, true);
                }
                else
                {
                    // LIVE SOFTWARE INSTRUMENT (MIDI) RECORDING — Luminous Emerald-Teal + Live Piano-Roll Note Bars!
                    const juce::Colour midiBody (0xff155441);
                    const juce::Colour midiHdr  (0xff208062);
                    const juce::Colour midiEdge (0xff52e0a8);

                    g.setColour (midiBody.withAlpha (0.84f));
                    g.fillRoundedRectangle (recRect, 5.0f);
                    g.setColour (midiHdr.withAlpha (0.94f));
                    g.fillRoundedRectangle (recRect.withHeight (15.0f), 4.5f);

                    // Subtle horizontal piano-roll staff guides (NO audio waveform!)
                    auto mb = recRect.withTrimmedTop (16.0f).reduced (2.0f, 2.0f);
                    g.setColour (midiEdge.withAlpha (0.12f));
                    for (int row = 1; row <= 4; ++row)
                    {
                        const float gy = mb.getY() + mb.getHeight() * (static_cast<float> (row) / 5.0f);
                        g.drawHorizontalLine (static_cast<int> (gy), mb.getX(), mb.getRight());
                    }

                    // Draw real-time played MIDI note bars stretching live up to the playhead!
                    if (! liveRecordMidiNotes.empty() && mb.getWidth() > 4.0f)
                    {
                        int minN = 48, maxN = 84;
                        for (const auto& n : liveRecordMidiNotes)
                        {
                            minN = juce::jmin (minN, n.note - 2);
                            maxN = juce::jmax (maxN, n.note + 2);
                        }
                        const float span = static_cast<float> (juce::jmax (12, maxN - minN));
                        const float noteH = juce::jlimit (2.4f, 6.0f, mb.getHeight() / juce::jmax (8.0f, span * 0.45f));

                        for (const auto& n : liveRecordMidiNotes)
                        {
                            const double nStart = juce::jmax (recordStartSec, n.startSec);
                            const double nEnd   = (n.endSec < 0.0) ? curSec : juce::jmin (curSec, n.endSec);
                            if (nEnd < recordStartSec) continue;

                            const float nx1 = juce::jlimit (mb.getX(), mb.getRight(), timeToX (nStart, gridX, gridW));
                            const float nx2 = juce::jlimit (nx1 + 3.0f, mb.getRight(), timeToX (nEnd, gridX, gridW));
                            const float normPitch = static_cast<float> (n.note - minN) / span;
                            const float ny = mb.getBottom() - noteH - normPitch * juce::jmax (1.0f, mb.getHeight() - noteH);

                            const float vel01 = static_cast<float> (n.velocity) / 127.0f;
                            const auto barCol = (n.endSec < 0.0)
                                ? TabLogicTheme::kLcdText
                                : midiEdge.interpolatedWith (TabLogicTheme::kAmberTape, vel01 * 0.65f);
                            g.setColour (barCol.withAlpha (0.92f));
                            g.fillRoundedRectangle (nx1, ny, juce::jmax (3.0f, nx2 - nx1), noteH, 1.5f);
                        }
                    }

                    g.setColour (midiEdge.withAlpha (0.72f + 0.28f * pulse));
                    g.drawRoundedRectangle (recRect, 5.0f, 1.5f);

                    // Pulsing mint MIDI indicator dot + clear MIDI label
                    g.setColour (TabLogicTheme::kLcdText.withAlpha (pulse));
                    g.fillEllipse (recRect.getX() + 6.0f, recRect.getY() + 4.5f, 6.0f, 6.0f);
                    g.setColour (TabLogicTheme::kCreamText);
                    g.setFont (TabLogicTheme::uiFont (9.4f, true));
                    const juce::String recLbl = (transport.looping.get() || liveRecordPass > 1)
                        ? ("REC MIDI  -  Pass " + juce::String (liveRecordPass))
                        : "REC MIDI";
                    g.drawText (recLbl, recRect.withTrimmedLeft (15.0f).withHeight (15.0f).toNearestInt(), juce::Justification::centredLeft, true);
                }
            }
        }

        // Logic Pro Track Automation Header Row (Parameter Picker + Read/Touch/Latch Mode Pill) when 'A' is ON!
        if (showAutomation)
        {
            const float autoRowY = y + trackHeight + 1.0f;
            juce::Rectangle<float> modeR (10.0f, autoRowY, 48.0f, 18.0f);
            const int wMode = getAutoWriteModeForTrack (*track);
            static const char* kModeTxt[3] = { "READ", "TOUCH", "LATCH" };
            const juce::Colour modeCol = (wMode == 2) ? TabLogicTheme::kRecordRed
                                       : (wMode == 1) ? TabLogicTheme::kAmberTape
                                                      : juce::Colour (0xff46c77c);
            g.setColour (modeCol.darker (0.45f));
            g.fillRoundedRectangle (modeR, 3.5f);
            g.setColour (modeCol);
            g.drawRoundedRectangle (modeR, 3.5f, 1.0f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (8.2f));
            g.drawText (kModeTxt[wMode], modeR.toNearestInt(), juce::Justification::centred);

            juce::Rectangle<float> paramR (62.0f, autoRowY, kHeaderW - 72.0f, 18.0f);
            g.setColour (TabLogicTheme::kPanelDark.darker (0.12f));
            g.fillRoundedRectangle (paramR, 3.5f);
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.65f));
            g.drawRoundedRectangle (paramR, 3.5f, 0.9f);
            g.setColour (TabLogicTheme::kLcdText);
            g.setFont (TabLogicTheme::uiFont (9.2f, true));
            g.drawText (getAutoTargetLabelForTrack (*track) + "  v", paramR.reduced (6.0f, 0.0f).toNearestInt(),
                        juce::Justification::centredLeft, true);
        }

        // Logic Pro Track Automation Overlay ('A' shortcut — curved ramps + floating value HUD!)
        if (showAutomation)
        {
            const float laneTotalH = trackHeight + 21.0f;
            g.setColour (TabLogicTheme::kForestBg.withAlpha (0.42f));
            g.fillRect (gridX, y, gridW, laneTotalH);

            if (auto* param = getAutoParamForTrack (*track))
            {
                const auto& curve = param->getCurve();
                const auto range = param->getValueRange();
                const float laneTop = y + 7.0f;
                const float laneH   = juce::jmax (16.0f, laneTotalH - 14.0f);

                auto valToY = [laneTop, laneH, range] (float v)
                {
                    const float norm = juce::jlimit (0.0f, 1.0f, (v - range.getStart()) / juce::jmax (0.0001f, range.getLength()));
                    return laneTop + (1.0f - norm) * laneH;
                };

                const auto tKey = track->state.getProperty ("autoTargetKey").toString();
                const juce::Colour autoCol = (tKey == "pan" || (tKey.isEmpty() && autoParam == AutomationParam::Pan))
                                                 ? juce::Colour (0xff6fd4b5)
                                             : tKey.startsWith ("send:")
                                                 ? juce::Colour (0xff5cd4f2)
                                             : tKey.startsWith ("plugin:")
                                                 ? juce::Colour (0xffb56ef5)
                                                 : TabLogicTheme::kAmberTape;

                const int numPts = curve.getNumPoints();
                if (numPts == 0)
                {
                    const float flatY = valToY (param->getCurrentValue());
                    g.setColour (autoCol.withAlpha (0.70f));
                    g.drawHorizontalLine (static_cast<int> (flatY), gridX, gridX + gridW);
                }
                else
                {
                    juce::Path p, fill;
                    const float firstY = valToY (curve.getPointValue (0));
                    p.startNewSubPath (gridX, firstY);
                    fill.startNewSubPath (gridX, laneTop + laneH);
                    fill.lineTo (gridX, firstY);

                    for (int pi = 0; pi < numPts; ++pi)
                    {
                        const double t0 = curve.getPointTime (pi).inSeconds();
                        const float v0  = curve.getPointValue (pi);
                        const float px  = timeToX (t0, gridX, gridW);
                        const float py  = valToY (v0);
                        p.lineTo (px, py);
                        fill.lineTo (px, py);

                        // Sample Tracktion's curved segment smoothly when curve tension != 0!
                        if (pi + 1 < numPts && std::abs (curve.getPointCurve (pi)) > 0.01f)
                        {
                            const double t1 = curve.getPointTime (pi + 1).inSeconds();
                            for (int st = 1; st < 12; ++st)
                            {
                                const double frac = static_cast<double> (st) / 12.0;
                                const double ts = t0 + (t1 - t0) * frac;
                                const float vs = curve.getValueAt (te::TimePosition::fromSeconds (ts), param->getCurrentValue());
                                const float sx = timeToX (ts, gridX, gridW);
                                const float sy = valToY (vs);
                                p.lineTo (sx, sy);
                                fill.lineTo (sx, sy);
                            }
                        }
                    }

                    const float lastY = valToY (curve.getPointValue (numPts - 1));
                    p.lineTo (gridX + gridW, lastY);
                    fill.lineTo (gridX + gridW, lastY);
                    fill.lineTo (gridX + gridW, laneTop + laneH);
                    fill.closeSubPath();

                    g.setColour (autoCol.withAlpha (0.20f));
                    g.fillPath (fill);
                    g.setColour (autoCol);
                    g.strokePath (p, juce::PathStrokeType (2.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

                    for (int pi = 0; pi < numPts; ++pi)
                    {
                        const float px = timeToX (curve.getPointTime (pi).inSeconds(), gridX, gridW);
                        const float py = valToY (curve.getPointValue (pi));
                        const bool isDrag = (dragMode == DragMode::EditAutomation && draggedTrackIdx == i && draggedAutoPointIdx == pi);
                        const float nr = isDrag ? 5.2f : 4.0f;
                        g.setColour (isDrag ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
                        g.fillEllipse (px - nr, py - nr, nr * 2.0f, nr * 2.0f);
                        g.setColour (autoCol);
                        g.drawEllipse (px - nr, py - nr, nr * 2.0f, nr * 2.0f, 1.6f);

                        // Crisp live floating Value HUD Pill while dragging a node!
                        if (isDrag)
                        {
                            const auto valStr = param->valueToString (curve.getPointValue (pi));
                            juce::Rectangle<float> hud (juce::jlimit (gridX + 4.0f, gridX + gridW - 68.0f, px - 30.0f),
                                                        juce::jmax (y + 2.0f, py - 24.0f), 64.0f, 16.0f);
                            g.setColour (TabLogicTheme::kForestBg.withAlpha (0.94f));
                            g.fillRoundedRectangle (hud, 4.0f);
                            g.setColour (autoCol);
                            g.drawRoundedRectangle (hud, 4.0f, 1.0f);
                            g.setColour (TabLogicTheme::kLcdText);
                            g.setFont (TabLogicTheme::lcdFont (8.6f));
                            g.drawText (valStr, hud.toNearestInt(), juce::Justification::centred, true);
                        }
                    }
                }
            }
        }

        // Expanded Logic Pro Take Folder Lanes (click lane to switch take, drag across phrase to Quick-Swipe Comp!)
        if (auto* expClip = getExpandedTakeClip (*track))
        {
            juce::ignoreUnused (totalRowH);
            const int nTakes = expClip->getNumTakes (false);
            const int curTake = expClip->getCurrentTake();
            const double cStart = expClip->getPosition().getStart().inSeconds();
            const double cEnd   = expClip->getPosition().getEnd().inSeconds();
            const float cx1 = timeToX (cStart, gridX, gridW);
            const float cx2 = timeToX (cEnd, gridX, gridW);
            const float cw  = juce::jmax (24.0f, cx2 - cx1);

            auto& compMgr = expClip->getCompManager();
            const bool isComp = compMgr.isCurrentTakeComp();
            const auto activeCompTree = isComp ? compMgr.getActiveTakeTree() : juce::ValueTree{};
            const auto takesTree = compMgr.getTakesTree();

            for (int tk = 0; tk < nTakes; ++tk)
            {
                const float laneY = y + trackHeight + static_cast<float> (tk) * kTakeLaneH;
                const bool activeWholeTk = (! isComp && curTake == tk);

                // Count if this take contributes any slice to the active Logic Quick-Swipe Comp!
                bool usedInComp = false;
                if (isComp && activeCompTree.isValid())
                    for (int si = 0; si < activeCompTree.getNumChildren(); ++si)
                        if (static_cast<int> (activeCompTree.getChild (si).getProperty (te::IDs::takeIndex, -1)) == tk)
                            { usedInComp = true; break; }

                const bool anyActive = (activeWholeTk || usedInComp);
                const juce::Colour logicBlue (0xff2b7eb8);
                const juce::Colour logicGlow (0xff6ad8ff);

                // Left take lane header (spacious 52px Logic Pro take row!)
                g.setColour (anyActive ? TabLogicTheme::kHeaderBg.brighter (0.08f) : TabLogicTheme::kPanelDark.darker (0.10f));
                g.fillRect (0.0f, laneY, kHeaderW - 1.0f, kTakeLaneH - 1.0f);
                g.setColour (activeWholeTk ? TabLogicTheme::kAmberTape : (usedInComp ? logicGlow : TabLogicTheme::kWalnutEdge.withAlpha (0.45f)));
                g.fillRect (14.0f, laneY + 6.0f, 3.5f, kTakeLaneH - 12.0f);

                g.setColour (anyActive ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.65f));
                g.setFont (TabLogicTheme::uiFont (10.8f, anyActive));
                g.drawText ("Take " + juce::String (tk + 1),
                            26, static_cast<int> (laneY + 7), 110, 18, juce::Justification::centredLeft);

                // Crisp Logic status badge in take lane header
                const juce::String statusTxt = activeWholeTk ? "ACTIVE TAKE" : (usedInComp ? "IN COMP" : "INACTIVE");
                g.setColour (activeWholeTk ? TabLogicTheme::kAmberTape : (usedInComp ? logicGlow : TabLogicTheme::kMutedCream.withAlpha (0.42f)));
                g.setFont (TabLogicTheme::lcdFont (8.2f));
                g.drawText (statusTxt, 26, static_cast<int> (laneY + 27), 110, 14, juce::Justification::centredLeft);

                // Right take lane canvas (dark Logic Pro dimmed base!)
                g.setColour (TabLogicTheme::kForestBg.darker (0.28f));
                g.fillRect (gridX, laneY, gridW, kTakeLaneH - 1.0f);

                juce::Rectangle<float> tr (cx1, laneY + 3.0f, cw, kTakeLaneH - 6.0f);
                // Dimmed inactive base (high contrast against bright selected Comp phrases!)
                g.setColour (activeWholeTk ? logicBlue.withAlpha (0.65f) : juce::Colour (0xff1a2224).withAlpha (0.85f));
                g.fillRoundedRectangle (tr, 4.5f);

                // Highlight exact Logic Pro Quick-Swipe Comp sections contributed by this take!
                std::vector<std::pair<float, float>> activeSpans;
                if (activeWholeTk)
                {
                    activeSpans.push_back ({ tr.getX(), tr.getRight() });
                    g.setColour (logicGlow);
                    g.fillRect (tr.getX() + 1.0f, tr.getY(), tr.getWidth() - 2.0f, 2.8f);
                }
                else if (isComp && activeCompTree.isValid())
                {
                    for (int si = 0; si < activeCompTree.getNumChildren(); ++si)
                    {
                        auto sec = activeCompTree.getChild (si);
                        if (static_cast<int> (sec.getProperty (te::IDs::takeIndex, -1)) == tk)
                        {
                            const auto srng = compMgr.getSectionTimes (sec);
                            const float sx1 = juce::jmax (tr.getX(), timeToX (cStart + srng.getStart(), gridX, gridW));
                            const float sx2 = juce::jmin (tr.getRight(), timeToX (cStart + srng.getEnd(), gridX, gridW));
                            if (sx2 > sx1 + 1.0f)
                            {
                                activeSpans.push_back ({ sx1, sx2 });
                                juce::ColourGradient sg (logicBlue.brighter (0.12f).withAlpha (0.82f), sx1, tr.getY(),
                                                         logicBlue.darker (0.18f).withAlpha (0.78f),  sx1, tr.getBottom(), false);
                                g.setGradientFill (sg);
                                g.fillRoundedRectangle (sx1, tr.getY(), sx2 - sx1, tr.getHeight(), 3.0f);
                                // Signature Logic Pro bright top highlight bar on active Comp phrases!
                                g.setColour (logicGlow);
                                g.fillRect (sx1, tr.getY(), sx2 - sx1, 3.0f);
                            }
                        }
                    }
                }

                // Draw real cached audio waveform inside each take lane (bright inside active phrases, dimmed outside!)
                if (tk < takesTree.getNumChildren())
                {
                    const auto srcStr = takesTree.getChild (tk).getProperty (te::IDs::source).toString();
                    juce::File takeFile = juce::File::isAbsolutePath (srcStr)
                                              ? juce::File (srcStr)
                                              : te::SourceFileReference::findFileFromString (edit, srcStr);
                    if (takeFile.existsAsFile())
                    {
                        const auto& peaks = getWaveformPeaks (takeFile);
                        if (! peaks.empty())
                        {
                            const float midY = tr.getCentreY() + 2.0f;
                            const float maxH = (tr.getHeight() - 12.0f) * 0.45f;
                            const int nBins = static_cast<int> (peaks.size());
                            const int numPts = juce::jlimit (2, 1200, static_cast<int> (std::ceil (tr.getWidth())));
                            const float stepX = tr.getWidth() / static_cast<float> (juce::jmax (1, numPts - 1));

                            g.setColour (juce::Colours::white.withAlpha (0.20f));
                            g.drawLine (tr.getX(), midY, tr.getRight(), midY, 0.7f);

                            juce::Path fullWave;
                            fullWave.startNewSubPath (tr.getX(), midY);
                            for (int p = 0; p < numPts; ++p)
                            {
                                const int b0 = juce::jlimit (0, nBins - 1, static_cast<int> (static_cast<int64_t> (p) * nBins / numPts));
                                const int b1 = juce::jlimit (b0 + 1, nBins, static_cast<int> (static_cast<int64_t> (p + 1) * nBins / numPts));
                                float mx = 0.0f;
                                for (int b = b0; b < b1; ++b) mx = juce::jmax (mx, peaks[static_cast<size_t> (b)]);
                                fullWave.lineTo (tr.getX() + static_cast<float> (p) * stepX, midY - mx * maxH);
                            }
                            for (int p = numPts - 1; p >= 0; --p)
                            {
                                const int b0 = juce::jlimit (0, nBins - 1, static_cast<int> (static_cast<int64_t> (p) * nBins / numPts));
                                const int b1 = juce::jlimit (b0 + 1, nBins, static_cast<int> (static_cast<int64_t> (p + 1) * nBins / numPts));
                                float mx = 0.0f;
                                for (int b = b0; b < b1; ++b) mx = juce::jmax (mx, peaks[static_cast<size_t> (b)]);
                                fullWave.lineTo (tr.getX() + static_cast<float> (p) * stepX, midY + mx * maxH);
                            }
                            fullWave.closeSubPath();

                            // Dimmed inactive waveform underneath
                            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.28f));
                            g.fillPath (fullWave);

                            // Crisp bright silver-white waveform clipped cleanly to active Quick-Swipe spans!
                            for (const auto& sp : activeSpans)
                            {
                                juce::Graphics::ScopedSaveState spanSs (g);
                                g.reduceClipRegion (static_cast<int> (sp.first), static_cast<int> (tr.getY()),
                                                    juce::jmax (1, static_cast<int> (std::ceil (sp.second - sp.first))),
                                                    static_cast<int> (tr.getHeight()));
                                g.setColour (juce::Colour (0xfff2f6f8).withAlpha (0.90f));
                                g.fillPath (fullWave);
                            }
                        }
                    }
                }

                // Draw draggable vertical Logic Pro Comp Splice Boundaries across ALL takes!
                if (isComp && activeCompTree.isValid())
                {
                    for (int si = 0; si + 1 < activeCompTree.getNumChildren(); ++si)
                    {
                        const auto srng = compMgr.getSectionTimes (activeCompTree.getChild (si));
                        const float bx = timeToX (cStart + srng.getEnd(), gridX, gridW);
                        if (bx > tr.getX() + 2.0f && bx < tr.getRight() - 2.0f)
                        {
                            const bool isDraggedEdge = (dragMode == DragMode::SlideCompBoundary && swipedTakeClip == expClip && draggedCompSectionIdx == si);
                            g.setColour (isDraggedEdge ? TabLogicTheme::kAmberTape : TabLogicTheme::kLcdText.withAlpha (0.72f));
                            g.drawLine (bx, tr.getY(), bx, tr.getBottom(), isDraggedEdge ? 2.2f : 1.2f);
                            // Crisp top edit-handle pip
                            g.fillRect (bx - 2.5f, tr.getY(), 5.0f, 5.0f);
                        }
                    }
                }

                g.setColour (anyActive ? logicGlow.withAlpha (0.60f) : TabLogicTheme::kWalnutEdge.withAlpha (0.40f));
                g.drawRoundedRectangle (tr, 4.5f, anyActive ? 1.1f : 0.8f);

                // Live Quick-Swipe Comp drag highlight
                if (dragMode == DragMode::QuickSwipeTake && swipedTakeClip == expClip && swipedTakeIdx == tk)
                {
                    const double s1 = juce::jmin (swipeStartRelSec, swipeCurRelSec);
                    const double s2 = juce::jmax (swipeStartRelSec, swipeCurRelSec);
                    const float sx1 = timeToX (cStart + s1, gridX, gridW);
                    const float sx2 = timeToX (cStart + s2, gridX, gridW);
                    g.setColour (logicGlow.withAlpha (0.36f));
                    g.fillRoundedRectangle (sx1, tr.getY(), juce::jmax (4.0f, sx2 - sx1), tr.getHeight(), 3.0f);
                    g.setColour (TabLogicTheme::kLcdText);
                    g.drawRoundedRectangle (sx1, tr.getY(), juce::jmax (4.0f, sx2 - sx1), tr.getHeight(), 3.0f, 1.5f);
                }

                g.setColour (anyActive ? TabLogicTheme::kCreamText.withAlpha (0.92f) : TabLogicTheme::kMutedCream.withAlpha (0.58f));
                g.setFont (TabLogicTheme::uiFont (9.2f, anyActive));
                g.drawText ("Take " + juce::String (tk + 1) + "   (Drag to Quick-Swipe  |  Drag edit line to slide  |  Click to select)",
                            tr.toNearestInt().reduced (7, 3), juce::Justification::topLeft, true);

                g.setColour (TabLogicTheme::kGridSub);
                g.drawHorizontalLine (static_cast<int> (laneY + kTakeLaneH - 1.0f), 0.0f, bounds.getWidth());
            }
        }
    }
    } // end tracksScrollSs vertical clip

    // Sleek vertical track scrollbar thumb when tracks or expanded Take Folders overflow vertically!
    {
        const float maxSY = getMaxScrollY();
        if (maxSY > 1.0f)
        {
            const float viewH = juce::jmax (40.0f, bounds.getHeight() - tracksY);
            const float totalH = viewH + maxSY;
            const float thumbH = juce::jmax (26.0f, viewH * (viewH / totalH));
            const float thumbY = tracksY + (scrollY / maxSY) * (viewH - thumbH);
            const float sbX = bounds.getRight() - 6.0f;
            g.setColour (TabLogicTheme::kPanelDark.withAlpha (0.60f));
            g.fillRoundedRectangle (sbX, tracksY + 2.0f, 4.0f, viewH - 4.0f, 2.0f);
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.78f));
            g.fillRoundedRectangle (sbX, thumbY, 4.0f, thumbH, 2.0f);
        }
    }

    // Click-and-Drag Multi-Track / Multi-Region Marquee Selection Box!
    if (dragMode == DragMode::MarqueeSelect && ! marqueeRect.isEmpty())
    {
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.16f));
        g.fillRoundedRectangle (marqueeRect, 3.0f);
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.92f));
        g.drawRoundedRectangle (marqueeRect, 3.0f, 1.35f);
    }

    // Compact Multi-Selection HUD pill in top-right of grid when >1 regions are selected!
    if (selectedClips.size() > 1)
    {
        juce::Rectangle<float> hud (bounds.getWidth() - 292.0f, getTracksY() + 6.0f, 282.0f, 22.0f);
        g.setColour (TabLogicTheme::kForestBg.darker (0.30f).withAlpha (0.92f));
        g.fillRoundedRectangle (hud, 5.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.drawRoundedRectangle (hud, 5.0f, 1.1f);
        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::lcdFont (9.2f));
        g.drawText (juce::String (static_cast<int> (selectedClips.size())) + " REGIONS SELECTED  |  Drag: Move  |  Del: Delete",
                    hud.toNearestInt(), juce::Justification::centred);
    }

    // Full-Height Glowing Loop Curtain Highlight across the ENTIRE Timeline Grid (DarkStudio II style!)
    if (transport.looping && loopRange.getLength().inSeconds() > 0.05)
    {
        const float lx1 = juce::jlimit (gridX, bounds.getRight(), timeToX (loopRange.getStart().inSeconds(), gridX, gridW));
        const float lx2 = juce::jlimit (gridX, bounds.getRight(), timeToX (loopRange.getEnd().inSeconds(),   gridX, gridW));
        const float curTop = tracksY;
        const float curH   = juce::jmax (1.0f, bounds.getBottom() - curTop);

        // Subtle dim outside the active loop range so the looped 4/8 bars POP immediately!
        if (lx1 > gridX + 1.0f)
        {
            g.setColour (juce::Colours::black.withAlpha (0.20f));
            g.fillRect (gridX, curTop, lx1 - gridX, curH);
        }
        if (lx2 < bounds.getRight() - 1.0f)
        {
            g.setColour (juce::Colours::black.withAlpha (0.20f));
            g.fillRect (lx2, curTop, bounds.getRight() - lx2, curH);
        }

        if (lx2 > lx1 + 1.0f)
        {
            juce::ColourGradient lWash (TabLogicTheme::kAmberTape.withAlpha (0.11f), lx1, curTop,
                                        TabLogicTheme::kAmberTape.withAlpha (0.03f), lx1, bounds.getBottom(), false);
            g.setGradientFill (lWash);
            g.fillRect (lx1, curTop, lx2 - lx1, curH);

            // Crisp glowing vertical In/Out boundary rails extending cleanly down from the Cycle bar!
            g.setColour (TabLogicTheme::kAmberTape.brighter (0.18f).withAlpha (0.78f));
            g.fillRect (lx1 - 0.75f, rulerY, 1.5f, bounds.getBottom() - rulerY);
            g.fillRect (lx2 - 0.75f, rulerY, 1.5f, bounds.getBottom() - rulerY);
        }
    }

    // Header / grid vertical divider + soft pro studio drop shadow onto Arrangement grid
    {
        juce::ColourGradient shadow (juce::Colours::black.withAlpha (0.32f), gridX, 0.0f,
                                     juce::Colours::transparentBlack, gridX + 8.0f, 0.0f, false);
        g.setGradientFill (shadow);
        g.fillRect (gridX, kToolBarH, 8.0f, bounds.getHeight() - kToolBarH);
    }
    g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.88f));
    g.drawVerticalLine (static_cast<int> (gridX - 1.0f), kToolBarH, bounds.getHeight());

    // Flagship Logic 11 Razor-Sharp Playhead Needle + Inverted-Pentagon Cap
    const double playSec = transport.getPosition().inSeconds();
    const float px = timeToX (playSec, gridX, gridW);
    if (px >= gridX && px <= bounds.getWidth())
    {
        // Soft ambient glow halo behind needle
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.18f));
        g.fillRect (px - 2.0f, rulerY + 6.0f, 4.0f, bounds.getHeight() - rulerY - 6.0f);
        // Razor-sharp 1px luminous needle
        g.setColour (TabLogicTheme::kLcdText);
        g.fillRect (px - 0.5f, rulerY + 6.0f, 1.25f, bounds.getHeight() - rulerY - 6.0f);

        // Inverted-pentagon Logic 11 Playhead Cap (machined top bevel + pointed tip)
        juce::Path cap;
        cap.startNewSubPath (px - 6.0f, rulerY);
        cap.lineTo (px + 6.0f, rulerY);
        cap.lineTo (px + 6.0f, rulerY + 6.0f);
        cap.lineTo (px,        rulerY + 12.0f);
        cap.lineTo (px - 6.0f, rulerY + 6.0f);
        cap.closeSubPath();

        juce::ColourGradient capGrad (TabLogicTheme::kLcdText, px, rulerY,
                                      TabLogicTheme::kAmberTape, px, rulerY + 12.0f, false);
        g.setGradientFill (capGrad);
        g.fillPath (cap);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.strokePath (cap, juce::PathStrokeType (0.9f));
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.drawHorizontalLine (static_cast<int> (rulerY + 1.0f), px - 4.5f, px + 4.5f);
    }

    TabLogicTheme::drawConsoleCardFrame (g, bounds, 8.0f);
}

