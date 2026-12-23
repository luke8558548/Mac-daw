#include "PianoRollView.h"
#include "TabLogicLookAndFeel.h"

PianoRollView::PianoRollView (te::Edit& editToUse)
    : edit (editToUse)
{
    auto setupLaneBtn = [this] (juce::TextButton& b, LaneMode m)
    {
        b.onClick = [this, m]
        {
            laneMode = m;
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

    startTimerHz (24);
}

PianoRollView::~PianoRollView()
{
    stopTimer();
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
    for (int i = 1; i < midiClips.size(); ++i)
    {
        auto* other = midiClips[i];
        const double offsetBeats = (other->getPosition().getStart() - first->getPosition().getStart()).inSeconds()
                                   * (edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm() / 60.0);
        for (auto* n : other->getSequence().getNotes())
        {
            first->getSequence().addNote (n->getNoteNumber(),
                                          te::BeatPosition::fromBeats (n->getStartBeat().inBeats() + offsetBeats),
                                          n->getLengthBeats(),
                                          n->getVelocity(),
                                          n->getColour(),
                                          nullptr);
        }
        other->removeFromParent();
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

    const float gridX = keyColW;
    const float gridY = topBarH;
    const float gridW = juce::jmax (20.0f, bounds.getWidth() - keyColW);
    const float gridH = juce::jmax (40.0f, bounds.getHeight() - topBarH - laneH);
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
                        const float nx = gridX + static_cast<float> (n->getStartBeat().inBeats() / viewBeats) * gridW;
                        const float nw = juce::jmax (4.0f, static_cast<float> (n->getLengthBeats().inBeats() / viewBeats) * gridW);
                        const float ny = gridY + static_cast<float> (highestNote - nn) * rowH + 1.0f;
                        g.setColour (gc);
                        g.fillRoundedRectangle (nx, ny, nw, juce::jmax (3.0f, rowH - 2.0f), 2.0f);
                    }
                }
            }
        }
    }

    // Active track notes + bottom controller lane
    const float laneY = gridY + gridH;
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

    if (auto* mc = getOrCreateMidiClip())
    {
        auto activeCol = TabLogicTheme::trackColour (selectedTrackIdx);
        for (auto* n : mc->getSequence().getNotes())
        {
            const int nn = n->getNoteNumber();
            const float nx = gridX + static_cast<float> (n->getStartBeat().inBeats() / viewBeats) * gridW;
            const float nw = juce::jmax (5.0f, static_cast<float> (n->getLengthBeats().inBeats() / viewBeats) * gridW);

            if (nn >= lowestNote && nn <= highestNote)
            {
                const float ny = gridY + static_cast<float> (highestNote - nn) * rowH + 1.0f;
                g.setColour (activeCol.withAlpha (0.92f));
                g.fillRoundedRectangle (nx, ny, nw, juce::jmax (4.0f, rowH - 2.0f), 2.5f);
                g.setColour (TabLogicTheme::kCreamText.withAlpha (0.5f));
                g.drawRoundedRectangle (nx, ny, nw, juce::jmax (4.0f, rowH - 2.0f), 2.5f, 1.0f);
            }

            if (laneMode == LaneMode::Velocity)
            {
                const float barH = (static_cast<float> (n->getVelocity()) / 127.0f) * (laneH - 16.0f);
                g.setColour (TabLogicTheme::kAmberTape);
                g.fillRect (nx, laneY + laneH - 8.0f - barH, 4.0f, barH);
            }
        }
    }

    // Amber playhead line
    const double bpm = edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm();
    const double playBeat = edit.getTransport().getPosition().inSeconds() * (bpm / 60.0);
    const float px = gridX + static_cast<float> (playBeat / viewBeats) * gridW;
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

void PianoRollView::mouseDown (const juce::MouseEvent& e)
{
    const float gridX = keyColW;
    const float gridY = topBarH;
    const float gridW = juce::jmax (20.0f, static_cast<float> (getWidth()) - keyColW);
    const float gridH = juce::jmax (40.0f, static_cast<float> (getHeight()) - topBarH - laneH);

    if (e.position.x < gridX || e.position.y < gridY || e.position.y > gridY + gridH)
        return;

    auto* mc = getOrCreateMidiClip();
    if (mc == nullptr) return;

    const int numRows = highestNote - lowestNote + 1;
    const float rowH = gridH / static_cast<float> (numRows);
    const int clickedNote = highestNote - static_cast<int> ((e.position.y - gridY) / rowH);
    const double clickedBeat = std::floor (((e.position.x - gridX) / gridW) * viewBeats * 2.0) * 0.5;

    // Toggle off if clicking an existing note at that pitch/beat
    for (auto* n : mc->getSequence().getNotes())
    {
        if (n->getNoteNumber() == clickedNote
            && clickedBeat >= n->getStartBeat().inBeats()
            && clickedBeat < n->getEndBeat().inBeats())
        {
            mc->getSequence().removeNote (*n, nullptr);
            repaint();
            return;
        }
    }

    mc->getSequence().addNote (clickedNote,
                               te::BeatPosition::fromBeats (clickedBeat),
                               te::BeatDuration::fromBeats (1.0),
                               96, 0, nullptr);
    repaint();
}
