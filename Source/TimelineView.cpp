#include "TimelineView.h"
#include "TabLogicLookAndFeel.h"
#include "ArrangementMarkers.h"

#include <cmath>

TimelineView::TimelineView (te::Edit& editToUse)
    : edit (editToUse)
{
    addTrackBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
    addTrackBtn.setTooltip ("Add Track (Cmd+N)");
    addTrackBtn.onClick = [this]
    {
        if (onAddTrack) onAddTrack();
    };
    addAndMakeVisible (addTrackBtn);

    autoBtn.setTooltip ("Toggle Track Automation (A)");
    autoBtn.onClick = [this] { toggleAutomation(); };
    addAndMakeVisible (autoBtn);

    autoModeBtn.onClick = [this]
    {
        setAutomationParam (autoParam == AutomationParam::Volume ? AutomationParam::Pan : AutomationParam::Volume);
    };
    addAndMakeVisible (autoModeBtn);

    auto styleSmall = [] (juce::Label& l)
    {
        l.setFont (TabLogicTheme::lcdFont (10.0f));
        l.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        l.setJustificationType (juce::Justification::centredRight);
    };
    styleSmall (hZoomLabel);
    styleSmall (vZoomLabel);
    addAndMakeVisible (hZoomLabel);
    addAndMakeVisible (vZoomLabel);

    hZoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    hZoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    hZoomSlider.setRange (4.0, 32.0, 0.5);
    hZoomSlider.setValue (36.0 - visibleBars, juce::dontSendNotification); // right = zoom in
    hZoomSlider.setTooltip ("Tracks Horizontal Zoom (Cmd + Scroll)");
    hZoomSlider.onValueChange = [this] { setVisibleBars (36.0 - hZoomSlider.getValue()); };
    addAndMakeVisible (hZoomSlider);

    vZoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    vZoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    vZoomSlider.setRange (54.0, 108.0, 1.0);
    vZoomSlider.setValue (trackHeight, juce::dontSendNotification);
    vZoomSlider.setTooltip ("Track Row Height Zoom");
    vZoomSlider.onValueChange = [this] { setTrackHeight (static_cast<float> (vZoomSlider.getValue())); };
    addAndMakeVisible (vZoomSlider);

    zoomLabel.setFont (TabLogicTheme::lcdFont (10.5f));
    zoomLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    zoomLabel.setJustificationType (juce::Justification::centredRight);
    zoomLabel.setText (juce::String (static_cast<int> (visibleBars)) + " Bars", juce::dontSendNotification);
    addAndMakeVisible (zoomLabel);

    startTimerHz (30);
}

TimelineView::~TimelineView()
{
    stopTimer();
}

void TimelineView::setSelectedTrackIndex (int idx)
{
    selectedTrackIdx = juce::jmax (0, idx);
    repaint();
}

void TimelineView::setVisibleBars (double bars)
{
    visibleBars = juce::jlimit (4.0, 32.0, bars);
    hZoomSlider.setValue (36.0 - visibleBars, juce::dontSendNotification);
    zoomLabel.setText (juce::String (static_cast<int> (std::round (visibleBars))) + " Bars", juce::dontSendNotification);
    setScrollSeconds (scrollSec);
    repaint();
}

void TimelineView::setTrackHeight (float h)
{
    trackHeight = juce::jlimit (54.0f, 108.0f, h);
    vZoomSlider.setValue (trackHeight, juce::dontSendNotification);
    repaint();
}

void TimelineView::setScrollSeconds (double sec)
{
    const double maxSongSec = 32.0 * 4.0 * (60.0 / getBpm());
    const double maxScroll  = juce::jmax (0.0, maxSongSec - getViewLengthSec());
    scrollSec = juce::jlimit (0.0, maxScroll, sec);
    repaint();
}

void TimelineView::toggleAutomation()
{
    showAutomation = ! showAutomation;
    autoBtn.setColour (juce::TextButton::buttonColourId,
                       showAutomation ? TabLogicTheme::kAmberTape.darker (0.22f) : TabLogicTheme::kPanelBg);
    autoModeBtn.setVisible (showAutomation);
    if (showAutomation)
        edit.getAutomationRecordManager().setReadingAutomation (true);
    resized();
    repaint();
}

void TimelineView::setAutomationParam (AutomationParam p)
{
    autoParam = p;
    autoModeBtn.setButtonText (p == AutomationParam::Volume ? "Vol" : "Pan");
    repaint();
}

void TimelineView::addMarkerAtPlayhead()
{
    const double bpm = getBpm();
    const double beats = edit.getTransport().getPosition().inSeconds() * (bpm / 60.0);
    const int bar = juce::jmax (1, static_cast<int> (std::floor (beats / 4.0)) + 1);
    ArrangementMarkers::addMarkerAtBar (edit, bar);
    repaint();
}

te::AutomatableParameter* TimelineView::getAutoParamForTrack (te::AudioTrack& track) const
{
    if (auto* vp = track.getVolumePlugin())
        return autoParam == AutomationParam::Volume ? vp->volParam.get() : vp->panParam.get();
    return nullptr;
}

void TimelineView::timerCallback()
{
    repaint();
}

double TimelineView::getBpm() const
{
    return juce::jmax (20.0, edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
}

double TimelineView::getViewLengthSec() const
{
    return visibleBars * 4.0 * (60.0 / getBpm());
}

float TimelineView::timeToX (double seconds, float areaX, float areaW) const
{
    return areaX + static_cast<float> ((seconds - scrollSec) / juce::jmax (1.0, getViewLengthSec())) * areaW;
}

double TimelineView::xToTime (float x, float areaX, float areaW) const
{
    const double ratio = static_cast<double> ((x - areaX) / juce::jmax (10.0f, areaW));
    return juce::jmax (0.0, scrollSec + ratio * getViewLengthSec());
}

te::Clip* TimelineView::findClipAt (juce::Point<float> pos, int& outTrackIdx, bool& onRightEdge) const
{
    outTrackIdx = -1;
    onRightEdge = false;

    const float topY  = kToolBarH + kCycleH + kRulerH;
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);

    if (pos.x < gridX || pos.y < topY)
        return nullptr;

    auto tracks = te::getAudioTracks (edit);
    const int ti = static_cast<int> ((pos.y - topY) / trackHeight);
    if (ti < 0 || ti >= tracks.size())
        return nullptr;

    auto* track = tracks[ti];
    const float y = topY + static_cast<float> (ti) * trackHeight;

    for (int ci = track->getClips().size(); --ci >= 0;)
    {
        auto* clip = track->getClips().getUnchecked (ci);
        const float rx  = timeToX (clip->getPosition().getStart().inSeconds(), gridX, gridW);
        const float rx2 = timeToX (clip->getPosition().getEnd().inSeconds(), gridX, gridW);
        juce::Rectangle<float> r (rx, y + 6.0f, juce::jmax (12.0f, rx2 - rx), trackHeight - 12.0f);
        if (r.expanded (2.0f, 0.0f).contains (pos))
        {
            outTrackIdx = ti;
            const float edgeW = juce::jmin (10.0f, r.getWidth() * 0.3f);
            onRightEdge = (pos.x >= r.getRight() - edgeW);
            return clip;
        }
    }
    return nullptr;
}

void TimelineView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (TabLogicTheme::kForestBg);
    g.fillRoundedRectangle (bounds, 8.0f);

    // Sub-toolbar background
    g.setColour (TabLogicTheme::kHeaderBg);
    g.fillRect (0.0f, 0.0f, bounds.getWidth(), kToolBarH);
    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawHorizontalLine (static_cast<int> (kToolBarH - 1.0f), 0.0f, bounds.getWidth());

    const float cycleY = kToolBarH;
    const float rulerY = kToolBarH + kCycleH;
    const float tracksY = rulerY + kRulerH;
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, bounds.getWidth() - kHeaderW - 4.0f);

    auto tracks = te::getAudioTracks (edit);
    const double bpm = getBpm();
    const double secPerBeat = 60.0 / bpm;

    // Cycle bar + Ruler backgrounds
    g.setColour (TabLogicTheme::kPanelDark);
    g.fillRect (0.0f, cycleY, bounds.getWidth(), kCycleH);
    g.setColour (TabLogicTheme::kPanelBg);
    g.fillRect (0.0f, rulerY, bounds.getWidth(), kRulerH);

    // Header corner label
    g.setColour (TabLogicTheme::kMutedCream);
    g.setFont (TabLogicTheme::uiFont (10.5f, true));
    g.drawText ("TRACKS (" + juce::String (tracks.size()) + ")", 10, static_cast<int> (rulerY),
                static_cast<int> (kHeaderW) - 16, static_cast<int> (kRulerH), juce::Justification::centredLeft);

    // Logic Pro Cycle / Loop Bar
    auto& transport = edit.getTransport();
    const auto loopRange = transport.getLoopRange();
    if (loopRange.getLength().inSeconds() > 0.05)
    {
        const float lx1 = timeToX (loopRange.getStart().inSeconds(), gridX, gridW);
        const float lx2 = timeToX (loopRange.getEnd().inSeconds(), gridX, gridW);
        juce::Rectangle<float> loopRect (lx1, cycleY + 2.0f, juce::jmax (8.0f, lx2 - lx1), kCycleH - 4.0f);
        if (transport.looping)
        {
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.88f));
            g.fillRoundedRectangle (loopRect, 3.0f);
        }
        else
        {
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.28f));
            g.drawRoundedRectangle (loopRect, 3.0f, 1.0f);
        }
    }

    // Crisp white grid lines + bar numbers
    const int firstBeat = juce::jmax (0, static_cast<int> (std::floor (scrollSec / secPerBeat)));
    const int lastBeat  = static_cast<int> (std::ceil ((scrollSec + getViewLengthSec()) / secPerBeat));
    for (int b = firstBeat; b <= lastBeat; ++b)
    {
        const double sec = b * secPerBeat;
        const float x = timeToX (sec, gridX, gridW);
        if (x < gridX - 2.0f || x > bounds.getWidth() + 2.0f) continue;
        const bool isBar = (b % 4 == 0);

        g.setColour (isBar ? TabLogicTheme::kGridBar : TabLogicTheme::kGridSub);
        if (isBar)
            g.fillRect (x, rulerY, 1.5f, bounds.getHeight() - rulerY);
        else
            g.drawVerticalLine (static_cast<int> (x), tracksY, bounds.getHeight());

        if (isBar)
        {
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (10.5f));
            g.drawText (juce::String (b / 4 + 1), static_cast<int> (x) + 4, static_cast<int> (rulerY) + 2,
                        32, static_cast<int> (kRulerH) - 4, juce::Justification::centredLeft);
        }
    }

    // Arrangement Markers strip inside Ruler (Intro, Verse, Chorus, Bridge...)
    {
        const double secPerBar = 4.0 * secPerBeat;
        const auto markers = ArrangementMarkers::loadFromEdit (edit);
        for (const auto& mk : markers)
        {
            const float mx = timeToX (static_cast<double> (mk.bar - 1) * secPerBar, gridX, gridW);
            if (mx < gridX - 40.0f || mx > bounds.getWidth())
                continue;
            const auto col = juce::Colour::fromString ("ff" + mk.colourHex.trimCharactersAtStart ("#"));
            juce::Rectangle<float> pill (mx + 22.0f, rulerY + 3.0f, 56.0f, kRulerH - 6.0f);
            g.setColour (col.withAlpha (0.82f));
            g.fillRoundedRectangle (pill, 3.0f);
            g.setColour (TabLogicTheme::kForestBg.darker (0.35f));
            g.setFont (TabLogicTheme::uiFont (9.0f, true));
            g.drawText (mk.name, pill.toNearestInt().reduced (3, 0), juce::Justification::centredLeft, true);
        }
    }

    // Track rows & Logic Pro headers + saturated regions with MIDI note previews
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* track = tracks[i];
        const float y = tracksY + static_cast<float> (i) * trackHeight;
        const auto tCol = TabLogicTheme::trackColour (i);
        const bool isSel = (i == selectedTrackIdx);

        // Subtle lane zebra shading
        if (isSel)
        {
            g.setColour (TabLogicTheme::kMenuActive.withAlpha (0.14f));
            g.fillRect (gridX, y, gridW, trackHeight - 1.0f);
        }

        // Track header background
        g.setColour (isSel ? TabLogicTheme::kHeaderBg.brighter (0.08f) : TabLogicTheme::kPanelBg);
        g.fillRect (0.0f, y, kHeaderW - 1.0f, trackHeight - 1.0f);

        // Colour accent bar on left edge
        g.setColour (isSel ? TabLogicTheme::kAmberTape : tCol);
        g.fillRect (0.0f, y, isSel ? 5.0f : 4.0f, trackHeight - 1.0f);

        // Track number & Name
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (12.5f, true));
        g.drawText (juce::String (i + 1) + "  " + track->getName(), 10, static_cast<int> (y) + 5,
                    static_cast<int> (kHeaderW) - 18, 18, juce::Justification::centredLeft, true);

        // Visible instrument name beneath track title
        juce::String instLabel = "Audio / MIDI";
        for (auto* p : track->pluginList)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            {
                instLabel = ext->getName();
                break;
            }
        }
        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::uiFont (10.0f, false));
        g.drawText (instLabel, 10, static_cast<int> (y) + 23,
                    static_cast<int> (kHeaderW) - 18, 14, juce::Justification::centredLeft, true);

        // Mini M / S / R buttons + horizontal volume bar inside Track Header
        const float btnY = y + 41.0f;
        const float btnH = 19.0f;
        const float btnW = 22.0f;

        auto drawMiniBtn = [&g] (float bx, float by, float bw, float bh, const char* txt, bool active, juce::Colour onCol)
        {
            juce::Rectangle<float> r (bx, by, bw, bh);
            g.setColour (active ? onCol : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (TabLogicTheme::kCreamText.withAlpha (active ? 0.95f : 0.45f));
            g.drawRoundedRectangle (r, 3.0f, 0.8f);
            g.setFont (TabLogicTheme::uiFont (9.5f, true));
            g.drawText (txt, r.toNearestInt(), juce::Justification::centred);
        };

        bool isArmed = false;
        for (auto* inDev : edit.getAllInputDevices())
            if (inDev->isRecordingEnabled (track->itemID)) { isArmed = true; break; }

        drawMiniBtn (10.0f, btnY, btnW, btnH, "M", track->isMuted (false), TabLogicTheme::kAmberTape.darker (0.2f));
        drawMiniBtn (35.0f, btnY, btnW, btnH, "S", track->isSolo (false),  TabLogicTheme::kPurplePlay);
        drawMiniBtn (60.0f, btnY, btnW, btnH, "R", isArmed,                TabLogicTheme::kRecordRed);

        // Mini horizontal volume bar (x: 90 .. kHeaderW-10)
        const float volX = 90.0f;
        const float volW = kHeaderW - volX - 10.0f;
        juce::Rectangle<float> volRect (volX, btnY + 4.0f, volW, 11.0f);
        g.setColour (TabLogicTheme::kForestBg);
        g.fillRoundedRectangle (volRect, 3.0f);

        double db = 0.0;
        if (auto* vp = track->getVolumePlugin())
            db = vp->getVolumeDb();
        const float volNorm = juce::jlimit (0.0f, 1.0f, static_cast<float> ((db + 60.0) / 66.0));
        g.setColour (tCol.withAlpha (0.85f));
        g.fillRoundedRectangle (volRect.withWidth (volRect.getWidth() * volNorm), 3.0f);
        g.setColour (TabLogicTheme::kCreamText.withAlpha (0.25f));
        g.drawRoundedRectangle (volRect, 3.0f, 0.8f);

        // Horizontal separator
        g.setColour (TabLogicTheme::kGridSub);
        g.drawHorizontalLine (static_cast<int> (y + trackHeight - 1.0f), 0.0f, bounds.getWidth());

        // Regions (clips) with Logic Pro header strip & MIDI note preview (clipped to grid!)
        juce::Graphics::ScopedSaveState clipSs (g);
        g.reduceClipRegion (static_cast<int> (gridX), static_cast<int> (y),
                            static_cast<int> (gridW + 4.0f), static_cast<int> (trackHeight));
        for (auto* clip : track->getClips())
        {
            const float rx  = timeToX (clip->getPosition().getStart().inSeconds(), gridX, gridW);
            const float rx2 = timeToX (clip->getPosition().getEnd().inSeconds(), gridX, gridW);
            const float rw  = juce::jmax (14.0f, rx2 - rx);
            juce::Rectangle<float> r (rx, y + 5.0f, rw, trackHeight - 10.0f);
            const bool isDragged = (clip == draggedClip);

            // Region body
            g.setColour (tCol.withAlpha (isDragged ? 0.95f : 0.78f));
            g.fillRoundedRectangle (r, 5.0f);

            // Darker top title bar inside region
            auto titleStrip = r.withHeight (16.0f);
            g.setColour (tCol.darker (0.45f).withAlpha (0.85f));
            g.fillRoundedRectangle (titleStrip, 5.0f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (10.5f, true));
            g.drawText (clip->getName(), titleStrip.toNearestInt().reduced (5, 0),
                        juce::Justification::centredLeft, true);

            // MIDI note preview silhouettes inside MIDI regions!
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
                    auto body = r.withTrimmedTop (18.0f).reduced (2.0f, 3.0f);

                    g.setColour (TabLogicTheme::kForestBg.withAlpha (0.78f));
                    for (auto* n : notes)
                    {
                        const float nx = body.getX() + static_cast<float> (n->getStartBeat().inBeats() / clipLenBeats) * body.getWidth();
                        const float nw = juce::jmax (2.5f, static_cast<float> (n->getLengthBeats().inBeats() / clipLenBeats) * body.getWidth());
                        const float normPitch = static_cast<float> (n->getNoteNumber() - minNote) / static_cast<float> (span);
                        const float ny = body.getBottom() - normPitch * (body.getHeight() - 3.0f) - 3.0f;
                        if (nx >= body.getX() && nx < body.getRight())
                            g.fillRect (nx, ny, juce::jmin (nw, body.getRight() - nx), 2.5f);
                    }
                }
            }

            g.setColour (isDragged ? TabLogicTheme::kCreamText : TabLogicTheme::kCreamText.withAlpha (0.4f));
            g.drawRoundedRectangle (r, 5.0f, isDragged ? 1.5f : 1.0f);
        }

        // Logic Pro Track Automation Overlay ('A' shortcut): live Volume / Pan curves!
        if (showAutomation)
        {
            g.setColour (TabLogicTheme::kForestBg.withAlpha (0.38f));
            g.fillRect (gridX, y, gridW, trackHeight - 1.0f);

            if (auto* param = getAutoParamForTrack (*track))
            {
                const auto& curve = param->getCurve();
                const auto range = param->getValueRange();
                const float laneTop = y + 6.0f;
                const float laneH   = juce::jmax (12.0f, trackHeight - 12.0f);

                auto valToY = [laneTop, laneH, range] (float v)
                {
                    const float norm = juce::jlimit (0.0f, 1.0f, (v - range.getStart()) / juce::jmax (0.0001f, range.getLength()));
                    return laneTop + (1.0f - norm) * laneH;
                };

                const juce::Colour autoCol = (autoParam == AutomationParam::Volume)
                                                 ? TabLogicTheme::kAmberTape
                                                 : juce::Colour (0xff6fd4b5);

                const int numPts = curve.getNumPoints();
                if (numPts == 0)
                {
                    const float flatY = valToY (param->getCurrentValue());
                    g.setColour (autoCol.withAlpha (0.65f));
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
                        const float px = timeToX (curve.getPointTime (pi).inSeconds(), gridX, gridW);
                        const float py = valToY (curve.getPointValue (pi));
                        p.lineTo (px, py);
                        fill.lineTo (px, py);
                    }

                    const float lastY = valToY (curve.getPointValue (numPts - 1));
                    p.lineTo (gridX + gridW, lastY);
                    fill.lineTo (gridX + gridW, lastY);
                    fill.lineTo (gridX + gridW, laneTop + laneH);
                    fill.closeSubPath();

                    g.setColour (autoCol.withAlpha (0.18f));
                    g.fillPath (fill);
                    g.setColour (autoCol);
                    g.strokePath (p, juce::PathStrokeType (2.0f));

                    for (int pi = 0; pi < numPts; ++pi)
                    {
                        const float px = timeToX (curve.getPointTime (pi).inSeconds(), gridX, gridW);
                        const float py = valToY (curve.getPointValue (pi));
                        g.setColour (TabLogicTheme::kCreamText);
                        g.fillEllipse (px - 4.0f, py - 4.0f, 8.0f, 8.0f);
                        g.setColour (autoCol);
                        g.drawEllipse (px - 4.0f, py - 4.0f, 8.0f, 8.0f, 1.5f);
                    }
                }
            }
        }
    }

    // Header / grid vertical divider
    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawVerticalLine (static_cast<int> (kHeaderW - 1.0f), kToolBarH, bounds.getHeight());

    // Amber tape thread playhead
    const double playSec = transport.getPosition().inSeconds();
    const float px = timeToX (playSec, gridX, gridW);
    if (px >= gridX && px <= bounds.getWidth())
    {
        g.setColour (TabLogicTheme::kAmberTape);
        g.drawVerticalLine (static_cast<int> (px), rulerY, bounds.getHeight());
        juce::Path cap;
        cap.addTriangle (px - 6.0f, rulerY, px + 6.0f, rulerY, px, rulerY + 10.0f);
        g.fillPath (cap);
    }

    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);
}

void TimelineView::resized()
{
    auto bar = getLocalBounds().removeFromTop (static_cast<int> (kToolBarH)).reduced (8, 4);
    addTrackBtn.setBounds (bar.removeFromLeft (28));
    bar.removeFromLeft (6);
    autoBtn.setBounds (bar.removeFromLeft (48));
    bar.removeFromLeft (4);
    autoModeBtn.setVisible (showAutomation);
    if (showAutomation)
        autoModeBtn.setBounds (bar.removeFromLeft (40));

    vZoomSlider.setBounds (bar.removeFromRight (72));
    vZoomLabel.setBounds (bar.removeFromRight (16));
    bar.removeFromRight (8);
    hZoomSlider.setBounds (bar.removeFromRight (88));
    hZoomLabel.setBounds (bar.removeFromRight (16));
    bar.removeFromRight (6);
    zoomLabel.setBounds (bar.removeFromRight (56));
}

void TimelineView::mouseMove (const juce::MouseEvent& e)
{
    int ti = -1;
    bool onRightEdge = false;
    if (findClipAt (e.position, ti, onRightEdge) != nullptr)
    {
        setMouseCursor (onRightEdge ? juce::MouseCursor::LeftRightResizeCursor
                                    : juce::MouseCursor::DraggingHandCursor);
        return;
    }
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void TimelineView::mouseDown (const juce::MouseEvent& e)
{
    dragMode = DragMode::None;
    draggedClip = nullptr;
    draggedTrackIdx = -1;
    cycleHasDragged = false;

    const float cycleY  = kToolBarH;
    const float rulerY  = kToolBarH + kCycleH;
    const float tracksY = rulerY + kRulerH;
    const float gridX   = kHeaderW;
    const float gridW   = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);

    // 1. Cycle bar click/drag
    if (e.position.x >= gridX && e.position.y >= cycleY && e.position.y < rulerY)
    {
        const double secPerBar = 4.0 * (60.0 / getBpm());
        cycleAnchorSec = std::floor (xToTime (e.position.x, gridX, gridW) / secPerBar) * secPerBar;
        dragMode = DragMode::DrawCycle;
        return;
    }

    // 2. Ruler scrub (or right-click to add Arrangement Marker right here!)
    if (e.position.x >= gridX && e.position.y >= rulerY && e.position.y < tracksY)
    {
        const double sec = xToTime (e.position.x, gridX, gridW);
        if (e.mods.isPopupMenu())
        {
            const int bar = juce::jmax (1, static_cast<int> (std::floor ((sec * (getBpm() / 60.0)) / 4.0)) + 1);
            juce::PopupMenu m;
            m.addItem (1, "Add Arrangement Marker at Bar " + juce::String (bar));
            juce::Component::SafePointer<TimelineView> safeThis (this);
            m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, bar] (int id)
            {
                if (safeThis != nullptr && id == 1)
                {
                    ArrangementMarkers::addMarkerAtBar (safeThis->edit, bar);
                    safeThis->repaint();
                }
            });
            return;
        }
        dragMode = DragMode::ScrubPlayhead;
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (sec));
        repaint();
        return;
    }

    // 3. Track Header interaction (Select + M/S/R + mini volume bar)
    if (e.position.x < gridX && e.position.y >= tracksY)
    {
        auto tracks = te::getAudioTracks (edit);
        const int ti = static_cast<int> ((e.position.y - tracksY) / trackHeight);
        if (ti >= 0 && ti < tracks.size())
        {
            setSelectedTrackIndex (ti);
            if (onTrackSelected) onTrackSelected (ti);

            auto* track = tracks[ti];
            const float localY = e.position.y - (tracksY + static_cast<float> (ti) * trackHeight);
            if (localY >= 38.0f && localY <= 64.0f)
            {
                if (e.position.x >= 10.0f && e.position.x <= 32.0f)
                {
                    track->setMute (! track->isMuted (false));
                    if (onMixChanged) onMixChanged();
                    repaint();
                    return;
                }
                if (e.position.x >= 35.0f && e.position.x <= 57.0f)
                {
                    track->setSolo (! track->isSolo (false));
                    if (onMixChanged) onMixChanged();
                    repaint();
                    return;
                }
                if (e.position.x >= 60.0f && e.position.x <= 82.0f)
                {
                    bool armed = false;
                    for (auto* inDev : edit.getAllInputDevices())
                        if (inDev->isRecordingEnabled (track->itemID)) { armed = true; break; }
                    for (auto* inDev : edit.getAllInputDevices())
                        inDev->setRecordingEnabled (track->itemID, ! armed);
                    if (onMixChanged) onMixChanged();
                    repaint();
                    return;
                }
                if (e.position.x >= 90.0f && e.position.x <= kHeaderW - 8.0f)
                {
                    dragMode = DragMode::HeaderVolume;
                    draggedTrackIdx = ti;
                    const float norm = juce::jlimit (0.0f, 1.0f, (e.position.x - 90.0f) / (kHeaderW - 100.0f));
                    if (auto* vp = track->getVolumePlugin())
                        vp->setVolumeDb (-60.0f + norm * 66.0f);
                    if (onMixChanged) onMixChanged();
                    repaint();
                    return;
                }
            }
        }
        return;
    }

    // 3.5. Automation Lane Editing when 'A' mode is active
    if (showAutomation && e.position.x >= gridX && e.position.y >= tracksY)
    {
        auto tracks = te::getAudioTracks (edit);
        const int ti = static_cast<int> ((e.position.y - tracksY) / trackHeight);
        if (ti >= 0 && ti < tracks.size())
        {
            setSelectedTrackIndex (ti);
            if (onTrackSelected) onTrackSelected (ti);

            if (auto* param = getAutoParamForTrack (*tracks[ti]))
            {
                auto& curve = param->getCurve();
                const auto range = param->getValueRange();
                const float yTop = tracksY + static_cast<float> (ti) * trackHeight + 6.0f;
                const float laneH = juce::jmax (12.0f, trackHeight - 12.0f);

                // Hit-test existing node within 10 px
                int hitIdx = -1;
                for (int pi = 0; pi < curve.getNumPoints(); ++pi)
                {
                    const float px = timeToX (curve.getPointTime (pi).inSeconds(), gridX, gridW);
                    const float norm = (curve.getPointValue (pi) - range.getStart()) / juce::jmax (0.0001f, range.getLength());
                    const float py = yTop + (1.0f - norm) * laneH;
                    if (e.position.getDistanceFrom ({ px, py }) <= 10.0f)
                    {
                        hitIdx = pi;
                        break;
                    }
                }

                if (e.mods.isRightButtonDown())
                {
                    if (hitIdx >= 0)
                        curve.removePoint (hitIdx, &edit.getUndoManager());
                    repaint();
                    return;
                }

                const double sec = xToTime (e.position.x, gridX, gridW);
                const float normY = juce::jlimit (0.0f, 1.0f, 1.0f - (e.position.y - yTop) / laneH);
                const float val = range.getStart() + normY * range.getLength();

                if (hitIdx < 0)
                    hitIdx = curve.addPoint (te::TimePosition::fromSeconds (sec), val, 0.0f, &edit.getUndoManager());

                dragMode = DragMode::EditAutomation;
                draggedTrackIdx = ti;
                draggedAutoPointIdx = hitIdx;
                repaint();
                return;
            }
        }
    }

    // 4. Region click / drag-move / drag-resize
    int hitTrack = -1;
    bool onRightEdge = false;
    if (auto* clip = findClipAt (e.position, hitTrack, onRightEdge))
    {
        setSelectedTrackIndex (hitTrack);
        if (onTrackSelected) onTrackSelected (hitTrack);

        draggedClip = clip;
        dragOriginStartSec = clip->getPosition().getStart().inSeconds();
        dragOriginLenSec = clip->getPosition().getLength().inSeconds();
        dragClickOffsetSec = xToTime (e.position.x, gridX, gridW) - dragOriginStartSec;
        dragMode = onRightEdge ? DragMode::ResizeClip : DragMode::MoveClip;
        repaint();
        return;
    }

    // 5. Empty grid click -> seek playhead & select track row
    if (e.position.x >= gridX && e.position.y >= tracksY)
    {
        auto tracks = te::getAudioTracks (edit);
        const int ti = static_cast<int> ((e.position.y - tracksY) / trackHeight);
        if (ti >= 0 && ti < tracks.size())
        {
            setSelectedTrackIndex (ti);
            if (onTrackSelected) onTrackSelected (ti);
        }
        dragMode = DragMode::ScrubPlayhead;
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (xToTime (e.position.x, gridX, gridW)));
        repaint();
    }
}

void TimelineView::mouseDrag (const juce::MouseEvent& e)
{
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);
    const double secPerBeat = 60.0 / getBpm();

    if (dragMode == DragMode::ScrubPlayhead)
    {
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (xToTime (e.position.x, gridX, gridW)));
        repaint();
    }
    else if (dragMode == DragMode::DrawCycle)
    {
        cycleHasDragged = true;
        const double secPerBar = secPerBeat * 4.0;
        const double curBar = std::ceil (xToTime (e.position.x, gridX, gridW) / secPerBar) * secPerBar;
        const double s = juce::jmin (cycleAnchorSec, curBar);
        const double en = juce::jmax (s + secPerBar, juce::jmax (cycleAnchorSec, curBar));
        edit.getTransport().setLoopRange ({ te::TimePosition::fromSeconds (s), te::TimePosition::fromSeconds (en) });
        edit.getTransport().looping = true;
        repaint();
    }
    else if (dragMode == DragMode::HeaderVolume && draggedTrackIdx >= 0)
    {
        auto tracks = te::getAudioTracks (edit);
        if (draggedTrackIdx < tracks.size())
        {
            const float norm = juce::jlimit (0.0f, 1.0f, (e.position.x - 90.0f) / (kHeaderW - 100.0f));
            if (auto* vp = tracks[draggedTrackIdx]->getVolumePlugin())
                vp->setVolumeDb (-60.0f + norm * 66.0f);
            if (onMixChanged) onMixChanged();
            repaint();
        }
    }
    else if (dragMode == DragMode::EditAutomation && draggedTrackIdx >= 0 && draggedAutoPointIdx >= 0)
    {
        auto tracks = te::getAudioTracks (edit);
        if (draggedTrackIdx < tracks.size())
        {
            if (auto* param = getAutoParamForTrack (*tracks[draggedTrackIdx]))
            {
                auto& curve = param->getCurve();
                const auto range = param->getValueRange();
                const float tracksY = kToolBarH + kCycleH + kRulerH;
                const float yTop = tracksY + static_cast<float> (draggedTrackIdx) * trackHeight + 6.0f;
                const float laneH = juce::jmax (12.0f, trackHeight - 12.0f);
                const double sec = xToTime (e.position.x, gridX, gridW);
                const float normY = juce::jlimit (0.0f, 1.0f, 1.0f - (e.position.y - yTop) / laneH);
                const float val = range.getStart() + normY * range.getLength();
                draggedAutoPointIdx = curve.movePoint (*param, draggedAutoPointIdx,
                                                       te::TimePosition::fromSeconds (sec), val,
                                                       false, &edit.getUndoManager());
                repaint();
            }
        }
    }
    else if (dragMode == DragMode::MoveClip && draggedClip != nullptr)
    {
        const double rawStart = juce::jmax (0.0, xToTime (e.position.x, gridX, gridW) - dragClickOffsetSec);
        const double snappedStart = std::round (rawStart / secPerBeat) * secPerBeat;
        draggedClip->setStart (te::TimePosition::fromSeconds (snappedStart), false, true);
        repaint();
    }
    else if (dragMode == DragMode::ResizeClip && draggedClip != nullptr)
    {
        const double curEnd = xToTime (e.position.x, gridX, gridW);
        const double snappedEnd = std::round (curEnd / secPerBeat) * secPerBeat;
        const double newLen = juce::jmax (secPerBeat * 0.5, snappedEnd - dragOriginStartSec);
        draggedClip->setLength (te::TimeDuration::fromSeconds (newLen), true);
        repaint();
    }
}

void TimelineView::mouseUp (const juce::MouseEvent&)
{
    if (dragMode == DragMode::DrawCycle && ! cycleHasDragged)
    {
        auto& t = edit.getTransport();
        if (t.getLoopRange().getLength().inSeconds() < 0.1)
        {
            const double fourBars = 16.0 * (60.0 / getBpm());
            t.setLoopRange ({ te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (fourBars) });
        }
        t.looping = ! t.looping;
    }

    dragMode = DragMode::None;
    draggedClip = nullptr;
    draggedTrackIdx = -1;
    draggedAutoPointIdx = -1;
    repaint();
}

void TimelineView::mouseDoubleClick (const juce::MouseEvent& e)
{
    int hitTrack = -1;
    bool onRightEdge = false;
    if (findClipAt (e.position, hitTrack, onRightEdge) != nullptr && hitTrack >= 0)
    {
        setSelectedTrackIndex (hitTrack);
        if (onOpenClipInEditor)
            onOpenClipInEditor (hitTrack);
    }
}

void TimelineView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (e.mods.isCommandDown() || e.mods.isAltDown())
    {
        if (e.mods.isShiftDown())
            setTrackHeight (trackHeight * (1.0f + wheel.deltaY * 0.5f));
        else
            setVisibleBars (visibleBars * (1.0 - static_cast<double> (wheel.deltaY) * 0.5));
        return;
    }

    if (std::abs (wheel.deltaX) > 0.001f)
        setScrollSeconds (scrollSec - static_cast<double> (wheel.deltaX) * (getViewLengthSec() * 0.35));
}
