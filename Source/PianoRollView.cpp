#include "PianoRollView.h"
#include "TabLogicLookAndFeel.h"

#include <algorithm>
#include <vector>

PianoRollView::PianoRollView (te::Edit& editToUse)
    : edit (editToUse)
{
    auto setupLaneBtn = [this] (juce::TextButton& b, LaneMode m)
    {
        b.onClick = [this, m]
        {
            laneMode = m;
            updateLaneButtonColours();
            repaint();
        };
        addAndMakeVisible (b);
    };
    setupLaneBtn (velBtn, LaneMode::Velocity);
    setupLaneBtn (susBtn, LaneMode::Sustain);
    setupLaneBtn (modBtn, LaneMode::Mod);

    ghostBtn.setClickingTogglesState (true);
    ghostBtn.setToggleState (true, juce::dontSendNotification);
    ghostBtn.onClick = [this]
    {
        showGhostNotes = ghostBtn.getToggleState();
        repaint();
    };
    addAndMakeVisible (ghostBtn);

    splitBtn.onClick = [this] { splitAtPlayhead(); };
    glueBtn.onClick  = [this] { glueTrackClips(); };
    addAndMakeVisible (splitBtn);
    addAndMakeVisible (glueBtn);

    updateLaneButtonColours();
    startTimerHz (24);
}

PianoRollView::~PianoRollView()
{
    stopTimer();
}

void PianoRollView::updateLaneButtonColours()
{
    auto mark = [this] (juce::TextButton& b, LaneMode m)
    {
        b.setColour (juce::TextButton::buttonColourId,
                     laneMode == m ? TabLogicTheme::kAmberTape.darker (0.25f)
                                   : TabLogicTheme::kPanelBg);
    };
    mark (velBtn, LaneMode::Velocity);
    mark (susBtn, LaneMode::Sustain);
    mark (modBtn, LaneMode::Mod);
}

void PianoRollView::setTrackIndex (int idx)
{
    selectedTrackIdx = juce::jmax (0, idx);
    repaint();
}

void PianoRollView::timerCallback()
{
    if (isVisible())
        repaint();
}

juce::Rectangle<float> PianoRollView::getGridRect() const
{
    const float w = juce::jmax (20.0f, static_cast<float> (getWidth()) - keyColW);
    const float h = juce::jmax (40.0f, static_cast<float> (getHeight()) - topBarH - laneH);
    return { keyColW, topBarH, w, h };
}

juce::Rectangle<float> PianoRollView::getLaneRect() const
{
    auto grid = getGridRect();
    return { grid.getX(), grid.getBottom(), grid.getWidth(), laneH };
}

double PianoRollView::xToBeat (float x) const
{
    auto grid = getGridRect();
    const double norm = juce::jlimit (0.0, 1.0, static_cast<double> ((x - grid.getX()) / grid.getWidth()));
    return norm * viewBeats;
}

float PianoRollView::beatToX (double beat) const
{
    auto grid = getGridRect();
    return grid.getX() + static_cast<float> (beat / viewBeats) * grid.getWidth();
}

int PianoRollView::yToNoteNumber (float y) const
{
    auto grid = getGridRect();
    const int numRows = highestNote - lowestNote + 1;
    const float rowH = grid.getHeight() / static_cast<float> (numRows);
    const int n = highestNote - static_cast<int> ((y - grid.getY()) / rowH);
    return juce::jlimit (lowestNote, highestNote, n);
}

int PianoRollView::activeControllerNumber() const
{
    return laneMode == LaneMode::Sustain ? 64 : 1;
}

te::AudioTrack* PianoRollView::getSelectedTrack() const
{
    auto tracks = te::getAudioTracks (edit);
    if (tracks.isEmpty()) return nullptr;
    return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
}

te::MidiClip* PianoRollView::getOrCreateMidiClip() const
{
    auto* track = getSelectedTrack();
    if (track == nullptr) return nullptr;
    for (auto* c : track->getClips())
        if (auto* mc = dynamic_cast<te::MidiClip*> (c))
            return mc;

    te::TimeRange range (te::TimePosition::fromSeconds (0.0),
                         edit.tempoSequence.toTime (te::BeatPosition::fromBeats (viewBeats)));
    return track->insertMIDIClip (track->getName() + " MIDI", range, nullptr).get();
}

void PianoRollView::splitAtPlayhead()
{
    auto* track = getSelectedTrack();
    if (track == nullptr) return;
    const auto pos = edit.getTransport().getPosition();
    for (auto* clip : track->getClips())
    {
        if (clip->getPosition().getStart() < pos && clip->getPosition().getEnd() > pos)
        {
            track->splitClip (*clip, pos);
            break;
        }
    }
    repaint();
}

void PianoRollView::glueTrackClips()
{
    auto* track = getSelectedTrack();
    if (track == nullptr) return;
    juce::Array<te::MidiClip*> midiClips;
    for (auto* c : track->getClips())
        if (auto* mc = dynamic_cast<te::MidiClip*> (c))
            midiClips.add (mc);

    if (midiClips.size() < 2) return;
    auto* first = midiClips.getFirst();
    const double bpm = edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm();
    for (int i = 1; i < midiClips.size(); ++i)
    {
        auto* other = midiClips[i];
        const double offsetBeats = (other->getPosition().getStart() - first->getPosition().getStart()).inSeconds()
                                   * (bpm / 60.0);
        for (auto* n : other->getSequence().getNotes())
        {
            first->getSequence().addNote (n->getNoteNumber(),
                                          te::BeatPosition::fromBeats (n->getStartBeat().inBeats() + offsetBeats),
                                          n->getLengthBeats(),
                                          n->getVelocity(),
                                          n->getColour(),
                                          nullptr);
        }
        for (auto* ev : other->getSequence().getControllerEvents())
        {
            first->getSequence().addControllerEvent (
                te::BeatPosition::fromBeats (ev->getBeatPosition().inBeats() + offsetBeats),
                ev->getType(),
                ev->getControllerValue(),
                nullptr);
        }
        other->removeFromParent();
    }
    repaint();
}

te::MidiNote* PianoRollView::findNoteAt (te::MidiClip& mc, juce::Point<float> pos, bool& onRightEdge) const
{
    onRightEdge = false;
    auto grid = getGridRect();
    if (! grid.contains (pos))
        return nullptr;

    const int numRows = highestNote - lowestNote + 1;
    const float rowH = grid.getHeight() / static_cast<float> (numRows);

    for (int i = mc.getSequence().getNotes().size(); --i >= 0;)
    {
        auto* n = mc.getSequence().getNotes().getUnchecked (i);
        const int nn = n->getNoteNumber();
        if (nn < lowestNote || nn > highestNote)
            continue;

        const float nx = beatToX (n->getStartBeat().inBeats());
        const float nw = juce::jmax (8.0f, beatToX (n->getEndBeat().inBeats()) - nx);
        const float ny = grid.getY() + static_cast<float> (highestNote - nn) * rowH + 1.0f;
        const float nh = juce::jmax (4.0f, rowH - 2.0f);

        juce::Rectangle<float> r (nx, ny, nw, nh);
        if (r.expanded (2.0f, 1.0f).contains (pos))
        {
            const float edgeZone = juce::jmin (9.0f, nw * 0.35f);
            onRightEdge = (pos.x >= r.getRight() - edgeZone);
            return n;
        }
    }
    return nullptr;
}

void PianoRollView::applyLaneEditAt (juce::Point<float> pos, bool eraseMode)
{
    auto* mc = getOrCreateMidiClip();
    if (mc == nullptr)
        return;

    auto lane = getLaneRect();
    const float topPad = 8.0f;
    const float botPad = 8.0f;
    const float usableH = juce::jmax (10.0f, lane.getHeight() - topPad - botPad);
    const float normY = juce::jlimit (0.0f, 1.0f, 1.0f - (pos.y - (lane.getY() + topPad)) / usableH);
    const int val7 = juce::jlimit (0, 127, juce::roundToInt (normY * 127.0f));

    if (laneMode == LaneMode::Velocity)
    {
        te::MidiNote* target = draggedNote;
        if (target == nullptr)
        {
            float bestDist = 18.0f;
            for (auto* n : mc->getSequence().getNotes())
            {
                const float nx = beatToX (n->getStartBeat().inBeats());
                const float d = std::abs (pos.x - nx);
                if (d < bestDist)
                {
                    bestDist = d;
                    target = n;
                }
            }
            draggedNote = target;
        }
        if (target != nullptr)
            target->setVelocity (juce::jmax (1, val7), nullptr);
    }
    else
    {
        const int ccNum = activeControllerNumber();
        const double rawBeat = xToBeat (pos.x);
        const double snappedBeat = juce::jlimit (0.0, viewBeats - 0.125, std::round (rawBeat * 4.0) * 0.25);

        // Remove any existing point within +/- 0.12 beats so dragging draws clean curves without duplicates
        mc->getSequence().removeControllersBetween (
            ccNum,
            te::BeatPosition::fromBeats (juce::jmax (0.0, snappedBeat - 0.12)),
            te::BeatPosition::fromBeats (snappedBeat + 0.12),
            nullptr);

        if (! eraseMode)
        {
            // Tracktion MidiControllerEvent stores 7-bit CC values shifted left by 7 (read back as value >> 7)
            mc->getSequence().addControllerEvent (
                te::BeatPosition::fromBeats (snappedBeat),
                ccNum,
                val7 << 7,
                nullptr);
        }
    }

    repaint();
}

void PianoRollView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (TabLogicTheme::kForestBg);
    g.fillRoundedRectangle (bounds, 8.0f);

    // Top toolbar bg + amber tape thread
    g.setColour (TabLogicTheme::kPanelBg);
    g.fillRect (0.0f, 0.0f, bounds.getWidth(), topBarH);
    TabLogicTheme::drawTapeThread (g, 0.0f, topBarH - 2.0f, bounds.getWidth());

    auto grid = getGridRect();
    auto lane = getLaneRect();
    const float gridX = grid.getX();
    const float gridY = grid.getY();
    const float gridW = grid.getWidth();
    const float gridH = grid.getHeight();
    const int numRows = highestNote - lowestNote + 1;
    const float rowH = gridH / static_cast<float> (numRows);

    // Piano keys column
    for (int n = lowestNote; n <= highestNote; ++n)
    {
        const float y = gridY + static_cast<float> (highestNote - n) * rowH;
        const int pc = n % 12;
        const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
        g.setColour (isBlack ? TabLogicTheme::kPanelDark : TabLogicTheme::kCreamText.withAlpha (0.85f));
        g.fillRect (0.0f, y, keyColW - 1.0f, rowH);
        g.setColour (TabLogicTheme::kForestBg.withAlpha (0.35f));
        g.drawHorizontalLine (static_cast<int> (y + rowH), 0.0f, bounds.getWidth());

        if (pc == 0) // Label C notes
        {
            g.setColour (TabLogicTheme::kForestBg);
            g.setFont (TabLogicTheme::uiFont (9.5f, true));
            g.drawText ("C" + juce::String (n / 12 - 1), 4, static_cast<int> (y),
                        static_cast<int> (keyColW) - 8, static_cast<int> (rowH),
                        juce::Justification::centredRight);
        }
    }

    // White vertical grid (exact tablet alphas: bar 55% 2px, beat 30%, sub 16%)
    for (int sub = 0; sub <= static_cast<int> (viewBeats * 4); ++sub)
    {
        const double beat = sub * 0.25;
        const float x = gridX + static_cast<float> (beat / viewBeats) * gridW;
        if (sub % 16 == 0)
        {
            g.setColour (TabLogicTheme::kGridBar);
            g.fillRect (x, gridY, 2.0f, gridH + laneH);
        }
        else if (sub % 4 == 0)
        {
            g.setColour (TabLogicTheme::kGridBeat);
            g.drawVerticalLine (static_cast<int> (x), gridY, gridY + gridH + laneH);
        }
        else
        {
            g.setColour (TabLogicTheme::kGridSub);
            g.drawVerticalLine (static_cast<int> (x), gridY, gridY + gridH);
        }
    }

    auto tracks = te::getAudioTracks (edit);

    // Ghost notes from other tracks
    if (showGhostNotes)
    {
        for (int ti = 0; ti < tracks.size(); ++ti)
        {
            if (ti == selectedTrackIdx) continue;
            auto gc = TabLogicTheme::trackColour (ti).withAlpha (0.22f);
            for (auto* c : tracks[ti]->getClips())
            {
                if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                {
                    for (auto* n : mc->getSequence().getNotes())
                    {
                        const int nn = n->getNoteNumber();
                        if (nn < lowestNote || nn > highestNote) continue;
                        const float nx = beatToX (n->getStartBeat().inBeats());
                        const float nw = juce::jmax (4.0f, static_cast<float> (n->getLengthBeats().inBeats() / viewBeats) * gridW);
                        const float ny = gridY + static_cast<float> (highestNote - nn) * rowH + 1.0f;
                        g.setColour (gc);
                        g.fillRoundedRectangle (nx, ny, nw, juce::jmax (3.0f, rowH - 2.0f), 2.0f);
                    }
                }
            }
        }
    }

    // Bottom controller lane background + header
    const float laneY = lane.getY();
    g.setColour (TabLogicTheme::kPanelDark);
    g.fillRect (0.0f, laneY, bounds.getWidth(), laneH);
    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawHorizontalLine (static_cast<int> (laneY), 0.0f, bounds.getWidth());

    g.setColour (TabLogicTheme::kMutedCream);
    g.setFont (TabLogicTheme::uiFont (11.0f, true));
    const char* laneTitle = laneMode == LaneMode::Velocity ? "VEL"
                           : laneMode == LaneMode::Sustain ? "CC64"
                                                           : "CC1";
    g.drawText (laneTitle, 8, static_cast<int> (laneY) + 8, static_cast<int> (keyColW) - 12, 20,
                juce::Justification::centredLeft);

    g.setFont (TabLogicTheme::uiFont (9.0f, false));
    g.drawText (laneMode == LaneMode::Velocity ? "drag" : "draw / r-clk",
                6, static_cast<int> (laneY) + 28, static_cast<int> (keyColW) - 10, 26,
                juce::Justification::topLeft, true);

    if (auto* mc = getOrCreateMidiClip())
    {
        auto activeCol = TabLogicTheme::trackColour (selectedTrackIdx);
        for (auto* n : mc->getSequence().getNotes())
        {
            const int nn = n->getNoteNumber();
            const float nx = beatToX (n->getStartBeat().inBeats());
            const float nw = juce::jmax (6.0f, static_cast<float> (n->getLengthBeats().inBeats() / viewBeats) * gridW);

            if (nn >= lowestNote && nn <= highestNote)
            {
                const float ny = gridY + static_cast<float> (highestNote - nn) * rowH + 1.0f;
                const float nh = juce::jmax (4.0f, rowH - 2.0f);
                const bool isDragged = (n == draggedNote);

                g.setColour (isDragged ? TabLogicTheme::kAmberTape : activeCol.withAlpha (0.92f));
                g.fillRoundedRectangle (nx, ny, nw, nh, 2.5f);
                g.setColour (TabLogicTheme::kCreamText.withAlpha (isDragged ? 0.9f : 0.5f));
                g.drawRoundedRectangle (nx, ny, nw, nh, 2.5f, 1.0f);

                // Subtle right-edge resize handle bar
                if (nw >= 10.0f)
                {
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (0.45f));
                    g.fillRect (nx + nw - 3.0f, ny + 2.0f, 1.5f, juce::jmax (2.0f, nh - 4.0f));
                }
            }

            if (laneMode == LaneMode::Velocity)
            {
                const float usableH = laneH - 16.0f;
                const float barH = (static_cast<float> (n->getVelocity()) / 127.0f) * usableH;
                const float barY = laneY + laneH - 8.0f - barH;
                const bool isDragged = (n == draggedNote);
                g.setColour (isDragged ? TabLogicTheme::kCreamText : TabLogicTheme::kAmberTape);
                g.fillRect (nx, barY, 4.0f, barH);
                g.fillEllipse (nx - 1.5f, barY - 3.0f, 7.0f, 7.0f);
            }
        }

        // Sustain (CC64) & Mod (CC1) curve rendering
        if (laneMode == LaneMode::Sustain || laneMode == LaneMode::Mod)
        {
            const float topPad = 8.0f;
            const float botPad = 8.0f;
            const float usableH = laneH - topPad - botPad;
            const float baseY = laneY + laneH - botPad;
            const int ccNum = activeControllerNumber();

            // Midline guide (64 threshold for Sustain, 50% for Mod)
            const float midY = baseY - 0.5f * usableH;
            g.setColour (TabLogicTheme::kGridSub);
            g.drawHorizontalLine (static_cast<int> (midY), gridX, gridX + gridW);

            struct CcPt { double beat; int val7; };
            std::vector<CcPt> pts;
            for (auto* ev : mc->getSequence().getControllerEvents())
            {
                if (ev->getType() == ccNum)
                {
                    const int v7 = juce::jlimit (0, 127, ev->getControllerValue() >> 7);
                    pts.push_back ({ ev->getBeatPosition().inBeats(), v7 });
                }
            }
            std::sort (pts.begin(), pts.end(), [] (const CcPt& a, const CcPt& b) { return a.beat < b.beat; });

            if (! pts.empty())
            {
                auto valToY = [baseY, usableH] (int v7)
                {
                    return baseY - (static_cast<float> (v7) / 127.0f) * usableH;
                };

                const juce::Colour ccCol = (laneMode == LaneMode::Sustain)
                                               ? TabLogicTheme::kForestAccent.brighter (0.25f)
                                               : TabLogicTheme::kPlaySurfaceBdr.brighter (0.35f);

                juce::Path stroke;
                juce::Path fill;
                const float x0 = beatToX (pts.front().beat);
                const float y0 = valToY (pts.front().val7);
                stroke.startNewSubPath (x0, y0);
                fill.startNewSubPath (x0, baseY);
                fill.lineTo (x0, y0);

                for (size_t i = 1; i < pts.size(); ++i)
                {
                    const float px = beatToX (pts[i].beat);
                    const float py = valToY (pts[i].val7);
                    if (laneMode == LaneMode::Sustain)
                    {
                        // Stepped pedal hold curve for CC64
                        const float prevY = valToY (pts[i - 1].val7);
                        stroke.lineTo (px, prevY);
                        stroke.lineTo (px, py);
                        fill.lineTo (px, prevY);
                        fill.lineTo (px, py);
                    }
                    else
                    {
                        // Smooth linear modulation curve for CC1
                        stroke.lineTo (px, py);
                        fill.lineTo (px, py);
                    }
                }

                // Extend flat tail to end of grid
                const float endX = gridX + gridW;
                const float lastY = valToY (pts.back().val7);
                stroke.lineTo (endX, lastY);
                fill.lineTo (endX, lastY);
                fill.lineTo (endX, baseY);
                fill.closeSubPath();

                g.setColour (ccCol.withAlpha (0.24f));
                g.fillPath (fill);
                g.setColour (ccCol);
                g.strokePath (stroke, juce::PathStrokeType (2.0f));

                for (const auto& p : pts)
                {
                    const float px = beatToX (p.beat);
                    const float py = valToY (p.val7);
                    g.setColour (TabLogicTheme::kCreamText);
                    g.fillEllipse (px - 3.5f, py - 3.5f, 7.0f, 7.0f);
                }
            }
        }
    }

    // Amber playhead line
    const double bpm = edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm();
    const double playBeat = edit.getTransport().getPosition().inSeconds() * (bpm / 60.0);
    const float px = beatToX (playBeat);
    if (px >= gridX && px <= bounds.getWidth())
    {
        g.setColour (TabLogicTheme::kAmberTape);
        g.drawVerticalLine (static_cast<int> (px), gridY, bounds.getHeight());
    }

    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);
}

void PianoRollView::resized()
{
    auto bar = getLocalBounds().removeFromTop (static_cast<int> (topBarH)).reduced (10, 7);
    velBtn.setBounds (bar.removeFromLeft (80));
    bar.removeFromLeft (6);
    susBtn.setBounds (bar.removeFromLeft (78));
    bar.removeFromLeft (6);
    modBtn.setBounds (bar.removeFromLeft (60));
    bar.removeFromLeft (14);
    ghostBtn.setBounds (bar.removeFromLeft (100));

    glueBtn.setBounds (bar.removeFromRight (70));
    bar.removeFromRight (6);
    splitBtn.setBounds (bar.removeFromRight (70));
}

void PianoRollView::mouseMove (const juce::MouseEvent& e)
{
    auto* mc = getOrCreateMidiClip();
    if (mc != nullptr && getGridRect().contains (e.position))
    {
        bool onRightEdge = false;
        if (findNoteAt (*mc, e.position, onRightEdge) != nullptr)
        {
            setMouseCursor (onRightEdge ? juce::MouseCursor::LeftRightResizeCursor
                                        : juce::MouseCursor::DraggingHandCursor);
            return;
        }
    }
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void PianoRollView::mouseDown (const juce::MouseEvent& e)
{
    dragMode = DragMode::None;
    draggedNote = nullptr;
    dragHasMoved = false;
    createdNoteOnDown = false;
    dragStartPos = e.position;

    if (getLaneRect().contains (e.position))
    {
        dragMode = (laneMode == LaneMode::Velocity) ? DragMode::EditVelocity : DragMode::EditCC;
        applyLaneEditAt (e.position, e.mods.isRightButtonDown());
        return;
    }

    if (! getGridRect().contains (e.position))
        return;

    auto* mc = getOrCreateMidiClip();
    if (mc == nullptr)
        return;

    bool onRightEdge = false;
    if (auto* hit = findNoteAt (*mc, e.position, onRightEdge))
    {
        if (e.mods.isRightButtonDown() || e.mods.isAltDown())
        {
            mc->getSequence().removeNote (*hit, nullptr);
            repaint();
            return;
        }

        draggedNote = hit;
        dragOriginBeat = hit->getStartBeat().inBeats();
        dragOriginLength = hit->getLengthBeats().inBeats();
        dragOriginNote = hit->getNoteNumber();
        dragClickOffsetBeats = xToBeat (e.position.x) - dragOriginBeat;
        dragMode = onRightEdge ? DragMode::ResizeNote : DragMode::MoveNote;
        repaint();
        return;
    }

    // Empty cell click -> add new note and immediately allow dragging its length
    const int clickedNote = yToNoteNumber (e.position.y);
    const double clickedBeat = std::floor (xToBeat (e.position.x) * 2.0) * 0.5;
    if (auto* added = mc->getSequence().addNote (clickedNote,
                                                 te::BeatPosition::fromBeats (clickedBeat),
                                                 te::BeatDuration::fromBeats (1.0),
                                                 96, 0, nullptr))
    {
        draggedNote = added;
        dragOriginBeat = clickedBeat;
        dragOriginLength = 1.0;
        dragOriginNote = clickedNote;
        createdNoteOnDown = true;
        dragMode = DragMode::ResizeNote;
    }
    repaint();
}

void PianoRollView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMode == DragMode::EditVelocity || dragMode == DragMode::EditCC)
    {
        applyLaneEditAt (e.position, e.mods.isRightButtonDown());
        return;
    }

    if (draggedNote == nullptr)
        return;

    if (e.position.getDistanceFrom (dragStartPos) > 4.0f)
        dragHasMoved = true;

    if (dragMode == DragMode::ResizeNote)
    {
        const double cursorBeat = xToBeat (e.position.x);
        const double snappedEnd = std::round (cursorBeat * 4.0) * 0.25;
        const double newLen = juce::jlimit (0.25, viewBeats - dragOriginBeat, snappedEnd - dragOriginBeat);
        draggedNote->setStartAndLength (te::BeatPosition::fromBeats (dragOriginBeat),
                                        te::BeatDuration::fromBeats (newLen),
                                        nullptr);
        repaint();
    }
    else if (dragMode == DragMode::MoveNote && dragHasMoved)
    {
        const int newNote = yToNoteNumber (e.position.y);
        const double rawStart = xToBeat (e.position.x) - dragClickOffsetBeats;
        const double snappedStart = juce::jlimit (0.0, viewBeats - dragOriginLength,
                                                  std::round (rawStart * 4.0) * 0.25);
        draggedNote->setNoteNumber (newNote, nullptr);
        draggedNote->setStartAndLength (te::BeatPosition::fromBeats (snappedStart),
                                        te::BeatDuration::fromBeats (dragOriginLength),
                                        nullptr);
        repaint();
    }
}

void PianoRollView::mouseUp (const juce::MouseEvent&)
{
    // Preserve quick click-to-toggle deletion when clicking an existing note body without dragging
    if (dragMode == DragMode::MoveNote && ! dragHasMoved && ! createdNoteOnDown && draggedNote != nullptr)
    {
        if (auto* mc = getOrCreateMidiClip())
            mc->getSequence().removeNote (*draggedNote, nullptr);
    }

    dragMode = DragMode::None;
    draggedNote = nullptr;
    dragHasMoved = false;
    createdNoteOnDown = false;
    repaint();
}
