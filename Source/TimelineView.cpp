#include "TimelineView.h"
#include "TabLogicLookAndFeel.h"
#include "ArrangementMarkers.h"
#include "TrackSends.h"

#include <cmath>

namespace
{
    bool isSupportedAudioExt (const juce::String& extLow)
    {
        return extLow == ".wav" || extLow == ".aif" || extLow == ".aiff"
            || extLow == ".mp3" || extLow == ".flac" || extLow == ".m4a" || extLow == ".ogg";
    }

    bool isSupportedMidiExt (const juce::String& extLow)
    {
        return extLow == ".mid" || extLow == ".midi";
    }
}

TimelineView::TimelineView (te::Edit& editToUse)
    : edit (editToUse)
{
    setWantsKeyboardFocus (true);
    waveformFormatMgr.registerBasicFormats();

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

    // Authentic Logic Pro Joined Dual-Slot Tool Selector (Primary | Cmd/Right-Click)
    toolSelector.setOptions ({
        { 1, TabLogicTools::ToolIcon::Pointer,     "Pointer Tool",  "T", false },
        { 2, TabLogicTools::ToolIcon::Pencil,      "Pencil Tool",   "P", false },
        { 3, TabLogicTools::ToolIcon::Scissors,    "Scissors Tool", "I", false },
        { 4, TabLogicTools::ToolIcon::Fade,        "Fade Tool",     "A", false },
        { 5, TabLogicTools::ToolIcon::Eraser,      "Eraser Tool",   "E", false },
        { 6, TabLogicTools::ToolIcon::Loop,        "Loop Tool",     "L", false },
        { 7, TabLogicTools::ToolIcon::ContextMenu, "Context Menu",  "",  true  }
    });
    auto gridToolFromId = [] (int id) -> GridTool
    {
        switch (id)
        {
            case 2: return GridTool::Pencil;
            case 3: return GridTool::Scissors;
            case 4: return GridTool::Fade;
            case 5: return GridTool::Eraser;
            case 6: return GridTool::Loop;
            case 7: return GridTool::ContextMenu;
            default: return GridTool::Pointer;
        }
    };
    toolSelector.setTools (1, 3); // Logic Pro default: [ Pointer | Scissors ]
    toolSelector.onLeftToolChanged  = [this, gridToolFromId] (int id) { leftTool  = gridToolFromId (id); };
    toolSelector.onRightToolChanged = [this, gridToolFromId] (int id) { rightTool = gridToolFromId (id); };
    addAndMakeVisible (toolSelector);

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
    hZoomSlider.setValue (36.0 - visibleBars, juce::dontSendNotification);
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
    int bar = juce::jmax (1, static_cast<int> (std::floor (beats / 4.0)) + 1);

    // If a marker already exists at the exact playhead bar, place the new section 4 bars after the last marker!
    const auto existing = ArrangementMarkers::loadFromEdit (edit);
    bool barOccupied = false;
    int maxBar = 1;
    for (const auto& m : existing)
    {
        if (m.bar == bar) barOccupied = true;
        maxBar = juce::jmax (maxBar, m.bar);
    }
    if (barOccupied && ! existing.empty())
        bar = maxBar + 4;

    ArrangementMarkers::addMarkerAtBar (edit, bar);
    const auto updated = ArrangementMarkers::loadFromEdit (edit);
    for (int i = 0; i < static_cast<int> (updated.size()); ++i)
        if (updated[static_cast<size_t> (i)].bar == bar) { selectedMarkerIdx = i; break; }
    repaint();
}

int TimelineView::findMarkerAt (juce::Point<float> pos, float gridX, float gridW) const
{
    const float markerY = getMarkerLaneY();
    const float tracksY = getTracksY();
    if (pos.x < gridX || pos.y < markerY || pos.y >= tracksY)
        return -1;

    const double secPerBar = 4.0 * (60.0 / getBpm());
    const auto markers = ArrangementMarkers::loadFromEdit (edit);
    for (int i = 0; i < static_cast<int> (markers.size()); ++i)
    {
        const int endBar = ArrangementMarkers::getSectionEndBar (markers, i, 4);
        const float mx1 = timeToX (static_cast<double> (markers[static_cast<size_t> (i)].bar - 1) * secPerBar, gridX, gridW);
        const float mx2 = timeToX (static_cast<double> (endBar - 1) * secPerBar, gridX, gridW);
        const float rightEdge = juce::jmax (mx1 + 42.0f, mx2);
        if (pos.x >= mx1 && pos.x < rightEdge)
            return i;
    }
    return -1;
}

void TimelineView::setCycleToMarkerSection (int markerIdx)
{
    const auto markers = ArrangementMarkers::loadFromEdit (edit);
    if (markerIdx < 0 || markerIdx >= static_cast<int> (markers.size()))
        return;

    const double secPerBar = 4.0 * (60.0 / getBpm());
    const int startBar = markers[static_cast<size_t> (markerIdx)].bar;
    const int endBar   = ArrangementMarkers::getSectionEndBar (markers, markerIdx, 4);
    auto& tr = edit.getTransport();
    tr.setLoopRange ({ te::TimePosition::fromSeconds (static_cast<double> (startBar - 1) * secPerBar),
                       te::TimePosition::fromSeconds (static_cast<double> (endBar - 1) * secPerBar) });
    tr.looping = true;
    tr.setPosition (te::TimePosition::fromSeconds (static_cast<double> (startBar - 1) * secPerBar));
    repaint();
}

void TimelineView::beginRenameMarker (int markerIdx)
{
    commitMarkerRename (false);
    const auto markers = ArrangementMarkers::loadFromEdit (edit);
    if (markerIdx < 0 || markerIdx >= static_cast<int> (markers.size()))
        return;

    renamingMarkerIdx = markerIdx;
    selectedMarkerIdx = markerIdx;
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);
    const double secPerBar = 4.0 * (60.0 / getBpm());
    const int endBar = ArrangementMarkers::getSectionEndBar (markers, markerIdx, 4);
    const float mx1 = juce::jmax (gridX, timeToX (static_cast<double> (markers[static_cast<size_t> (markerIdx)].bar - 1) * secPerBar, gridX, gridW));
    const float mx2 = timeToX (static_cast<double> (endBar - 1) * secPerBar, gridX, gridW);
    const int edW = juce::jlimit (84, 180, static_cast<int> (mx2 - mx1));

    markerRenameEditor = std::make_unique<juce::TextEditor>();
    markerRenameEditor->setFont (TabLogicTheme::uiFont (10.5f, true));
    markerRenameEditor->setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg.darker (0.28f));
    markerRenameEditor->setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
    markerRenameEditor->setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kAmberTape);
    markerRenameEditor->setColour (juce::TextEditor::focusedOutlineColourId, TabLogicTheme::kAmberTape);
    markerRenameEditor->setColour (juce::TextEditor::highlightColourId, TabLogicTheme::kAmberTape.withAlpha (0.35f));
    markerRenameEditor->setJustification (juce::Justification::centredLeft);
    markerRenameEditor->setText (markers[static_cast<size_t> (markerIdx)].name, false);
    markerRenameEditor->selectAll();
    markerRenameEditor->setBounds (static_cast<int> (mx1) + 2, static_cast<int> (getMarkerLaneY()) + 1,
                                   edW, static_cast<int> (kMarkerH) - 2);

    markerRenameEditor->onReturnKey = [this] { commitMarkerRename (true); };
    markerRenameEditor->onEscapeKey = [this] { commitMarkerRename (false); };
    markerRenameEditor->onFocusLost = [this] { commitMarkerRename (true); };

    addAndMakeVisible (*markerRenameEditor);
    markerRenameEditor->grabKeyboardFocus();
}

void TimelineView::commitMarkerRename (bool applyChange)
{
    if (markerRenameEditor == nullptr)
        return;

    const int idx = renamingMarkerIdx;
    const juce::String text = markerRenameEditor->getText();
    renamingMarkerIdx = -1;

    markerRenameEditor->onReturnKey = nullptr;
    markerRenameEditor->onEscapeKey = nullptr;
    markerRenameEditor->onFocusLost = nullptr;
    markerRenameEditor.reset();

    if (applyChange && idx >= 0)
        ArrangementMarkers::renameMarker (edit, idx, text);
    repaint();
}

void TimelineView::showMarkerContextMenu (int markerIdx, int clickedBar)
{
    const auto markers = ArrangementMarkers::loadFromEdit (edit);
    juce::PopupMenu m;

    if (markerIdx >= 0 && markerIdx < static_cast<int> (markers.size()))
    {
        const auto& mk = markers[static_cast<size_t> (markerIdx)];
        m.addSectionHeader ("MARKER: " + mk.name + "  (Bar " + juce::String (mk.bar) + ")");
        m.addItem (1, "Rename Marker...   (Double-Click)");

        juce::PopupMenu quickNames;
        for (int s = 0; s < ArrangementMarkers::kNumQuickSections; ++s)
        {
            juce::PopupMenu::Item item (ArrangementMarkers::quickSectionName (s));
            item.itemID = 100 + s;
            item.isTicked = mk.name.equalsIgnoreCase (ArrangementMarkers::quickSectionName (s));
            item.image = ArrangementMarkers::makeColourSwatchIcon (ArrangementMarkers::defaultColourForSection (s), 10);
            quickNames.addItem (std::move (item));
        }
        m.addSubMenu ("Quick Section Name", quickNames);

        juce::PopupMenu colMenu;
        for (int c = 0; c < ArrangementMarkers::kNumPaletteColours; ++c)
        {
            juce::PopupMenu::Item item (ArrangementMarkers::paletteName (c));
            item.itemID = 200 + c;
            item.isTicked = mk.colourHex.equalsIgnoreCase (ArrangementMarkers::paletteHex (c));
            item.image = ArrangementMarkers::makeColourSwatchIcon (ArrangementMarkers::paletteHex (c), 10);
            colMenu.addItem (std::move (item));
        }
        m.addSubMenu ("Marker Colour", colMenu);

        m.addSeparator();
        m.addItem (2, "Loop This Section (Set Cycle)   Opt+Click");
        m.addItem (3, "Add Marker After Section (Bar " + juce::String (ArrangementMarkers::getSectionEndBar (markers, markerIdx, 4)) + ")");
        m.addSeparator();
        m.addItem (4, "Delete Marker   Backspace");
    }
    else
    {
        const int bar = juce::jmax (1, clickedBar);
        m.addSectionHeader ("ARRANGEMENT MARKERS");
        m.addItem (10, "Add Marker at Bar " + juce::String (bar));

        juce::PopupMenu quickAdd;
        for (int s = 0; s < ArrangementMarkers::kNumQuickSections; ++s)
        {
            juce::PopupMenu::Item item (juce::String (ArrangementMarkers::quickSectionName (s)) + " at Bar " + juce::String (bar));
            item.itemID = 300 + s;
            item.image = ArrangementMarkers::makeColourSwatchIcon (ArrangementMarkers::defaultColourForSection (s), 10);
            quickAdd.addItem (std::move (item));
        }
        m.addSubMenu ("Quick Add Section", quickAdd);
    }

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, markerIdx, clickedBar] (int id)
    {
        if (safeThis == nullptr || id == 0) return;

        if (id == 1)
        {
            safeThis->beginRenameMarker (markerIdx);
        }
        else if (id == 2)
        {
            safeThis->setCycleToMarkerSection (markerIdx);
        }
        else if (id == 3)
        {
            const auto cur = ArrangementMarkers::loadFromEdit (safeThis->edit);
            const int nextBar = ArrangementMarkers::getSectionEndBar (cur, markerIdx, 4);
            ArrangementMarkers::addMarkerAtBar (safeThis->edit, nextBar);
            safeThis->repaint();
        }
        else if (id == 4)
        {
            ArrangementMarkers::deleteMarker (safeThis->edit, markerIdx);
            safeThis->selectedMarkerIdx = -1;
            safeThis->repaint();
        }
        else if (id == 10)
        {
            ArrangementMarkers::addMarkerAtBar (safeThis->edit, clickedBar);
            safeThis->repaint();
        }
        else if (id >= 100 && id < 100 + ArrangementMarkers::kNumQuickSections)
        {
            const int s = id - 100;
            ArrangementMarkers::renameMarker (safeThis->edit, markerIdx, ArrangementMarkers::quickSectionName (s));
            ArrangementMarkers::setMarkerColour (safeThis->edit, markerIdx, ArrangementMarkers::defaultColourForSection (s));
            safeThis->repaint();
        }
        else if (id >= 200 && id < 200 + ArrangementMarkers::kNumPaletteColours)
        {
            ArrangementMarkers::setMarkerColour (safeThis->edit, markerIdx, ArrangementMarkers::paletteHex (id - 200));
            safeThis->repaint();
        }
        else if (id >= 300 && id < 300 + ArrangementMarkers::kNumQuickSections)
        {
            const int s = id - 300;
            ArrangementMarkers::addMarkerAtBar (safeThis->edit, clickedBar,
                                                ArrangementMarkers::quickSectionName (s),
                                                ArrangementMarkers::defaultColourForSection (s));
            safeThis->repaint();
        }
    });
}

namespace
{
    int gridToolToId (TimelineView::GridTool t)
    {
        switch (t)
        {
            case TimelineView::GridTool::Pointer:     return 1;
            case TimelineView::GridTool::Pencil:      return 2;
            case TimelineView::GridTool::Scissors:    return 3;
            case TimelineView::GridTool::Fade:        return 4;
            case TimelineView::GridTool::Eraser:      return 5;
            case TimelineView::GridTool::Loop:        return 6;
            case TimelineView::GridTool::ContextMenu: return 7;
        }
        return 1;
    }
}

void TimelineView::setLeftTool (GridTool t)
{
    leftTool = t;
    toolSelector.setTools (gridToolToId (leftTool), gridToolToId (rightTool));
}

void TimelineView::setRightTool (GridTool t)
{
    rightTool = t;
    toolSelector.setTools (gridToolToId (leftTool), gridToolToId (rightTool));
}

bool TimelineView::applyGridToolAt (GridTool tool, const juce::MouseEvent& e, float gridX, float gridW, float tracksY)
{
    if (tool == GridTool::Pointer || tool == GridTool::ContextMenu)
        return false;

    int hitTrack = -1;
    ClipHitZone zone = ClipHitZone::None;
    auto* clip = findClipAt (e.position, hitTrack, zone);
    const double clickSec = xToTime (e.position.x, gridX, gridW);
    const double secPerBeat = 60.0 / getBpm();

    if (tool == GridTool::Scissors)
    {
        if (clip != nullptr)
        {
            const double snapped = std::round (clickSec / secPerBeat) * secPerBeat;
            const auto splitPos = te::TimePosition::fromSeconds (snapped);
            if (clip->getPosition().getStart() < splitPos && clip->getPosition().getEnd() > splitPos)
            {
                if (auto* tr = dynamic_cast<te::AudioTrack*> (clip->getTrack()))
                    tr->splitClip (*clip, splitPos);
                repaint();
            }
            return true;
        }
        return false;
    }

    if (tool == GridTool::Eraser)
    {
        if (clip != nullptr)
        {
            selectedClip = clip;
            deleteSelectedClip();
            return true;
        }
        return false;
    }

    if (tool == GridTool::Loop)
    {
        if (clip != nullptr)
        {
            selectedClip = clip;
            toggleSelectedClipLoop();
            return true;
        }
        return false;
    }

    if (tool == GridTool::Fade)
    {
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
        {
            selectedClip = wc;
            draggedClip = wc;
            const double midSec = (wc->getPosition().getStart().inSeconds() + wc->getPosition().getEnd().inSeconds()) * 0.5;
            dragMode = (clickSec < midSec) ? DragMode::FadeInClip : DragMode::FadeOutClip;
            return true;
        }
        return false;
    }

    if (tool == GridTool::Pencil)
    {
        if (clip != nullptr)
            return false; // let Pointer move/select existing clip
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int ti = static_cast<int> ((e.position.y - tracksY) / trackHeight);
        if (ti >= 0 && ti < tracks.size())
        {
            const double secPerBar = 4.0 * secPerBeat;
            const double barStart = std::floor (clickSec / secPerBar) * secPerBar;
            te::TimeRange r (te::TimePosition::fromSeconds (barStart),
                             te::TimePosition::fromSeconds (barStart + 4.0 * secPerBar));
            if (auto mc = tracks[ti]->insertMIDIClip (tracks[ti]->getName() + " Region", r, nullptr))
            {
                selectedClip = mc.get();
                setSelectedTrackIndex (ti);
                if (onTrackSelected) onTrackSelected (ti);
                repaint();
                return true;
            }
        }
    }
    return false;
}

const std::vector<float>& TimelineView::getWaveformPeaks (const juce::File& file)
{
    static const std::vector<float> kEmpty;
    if (! file.existsAsFile())
        return kEmpty;

    const auto key = file.getFullPathName();
    if (auto it = waveformPeaksCache.find (key); it != waveformPeaksCache.end())
        return it->second;

    std::vector<float> bins;
    if (auto reader = std::unique_ptr<juce::AudioFormatReader> (waveformFormatMgr.createReaderFor (file)))
    {
        const int64_t totalSamples = reader->lengthInSamples;
        if (totalSamples > 0)
        {
            constexpr int kNumBins = 256;
            bins.resize (static_cast<size_t> (kNumBins), 0.0f);
            const int64_t samplesPerBin = juce::jmax<int64_t> (1, totalSamples / kNumBins);
            const int chunkMax = static_cast<int> (juce::jmin<int64_t> (samplesPerBin, 4096));
            juce::AudioBuffer<float> buf (juce::jmin (2, static_cast<int> (reader->numChannels)), chunkMax);

            for (int b = 0; b < kNumBins; ++b)
            {
                const int64_t startSample = b * samplesPerBin;
                const int toRead = static_cast<int> (juce::jmin<int64_t> (chunkMax, totalSamples - startSample));
                if (toRead <= 0) break;
                reader->read (&buf, 0, toRead, startSample, true, buf.getNumChannels() > 1);
                float pk = 0.0f;
                for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                    pk = juce::jmax (pk, buf.getMagnitude (ch, 0, toRead));
                bins[static_cast<size_t> (b)] = juce::jlimit (0.0f, 1.0f, pk);
            }
        }
    }

    auto [it, inserted] = waveformPeaksCache.emplace (key, std::move (bins));
    return it->second;
}

int TimelineView::getCachedWaveformBinsForFile (const juce::File& file)
{
    return static_cast<int> (getWaveformPeaks (file).size());
}

bool TimelineView::importMediaFile (const juce::File& file, int trackIdx, double startSec)
{
    if (! file.existsAsFile())
        return false;

    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (tracks.isEmpty())
        return false;

    auto* track = tracks[juce::jlimit (0, tracks.size() - 1, trackIdx)];
    const auto ext = file.getFileExtension().toLowerCase();
    const double clampedStart = juce::jmax (0.0, startSec);

    if (isSupportedAudioExt (ext))
    {
        double lenSec = 4.0;
        if (auto reader = std::unique_ptr<juce::AudioFormatReader> (waveformFormatMgr.createReaderFor (file)))
            if (reader->sampleRate > 0.0 && reader->lengthInSamples > 0)
                lenSec = static_cast<double> (reader->lengthInSamples) / reader->sampleRate;

        te::ClipPosition pos {
            te::TimeRange (te::TimePosition::fromSeconds (clampedStart),
                           te::TimePosition::fromSeconds (clampedStart + juce::jmax (0.25, lenSec))),
            {}
        };
        auto clip = te::insertWaveClip (*track, file.getFileNameWithoutExtension(), file, pos, te::DeleteExistingClips::no);
        if (clip != nullptr)
        {
            selectedClip = clip.get();
            getWaveformPeaks (file);
            repaint();
            return true;
        }
        return false;
    }

    if (isSupportedMidiExt (ext))
    {
        juce::FileInputStream fis (file);
        juce::MidiFile mf;
        if (! fis.openedOk() || ! mf.readFrom (fis))
            return false;

        const double tpq = juce::jmax (1.0, static_cast<double> (mf.getTimeFormat()));
        const double bpm = getBpm();
        double maxBeat = 4.0;
        juce::MidiMessageSequence merged;
        for (int t = 0; t < mf.getNumTracks(); ++t)
            if (auto* seq = mf.getTrack (t))
                merged.addSequence (*seq, 0.0);
        merged.updateMatchedPairs();

        for (int i = 0; i < merged.getNumEvents(); ++i)
            maxBeat = juce::jmax (maxBeat, merged.getEventTime (i) / tpq + 1.0);

        const double lenSec = std::ceil (maxBeat / 4.0) * 4.0 * (60.0 / bpm);
        te::TimeRange r (te::TimePosition::fromSeconds (clampedStart),
                         te::TimePosition::fromSeconds (clampedStart + lenSec));
        auto mc = track->insertMIDIClip (file.getFileNameWithoutExtension(), r, nullptr);
        if (mc == nullptr)
            return false;

        for (int i = 0; i < merged.getNumEvents(); ++i)
        {
            const auto* ev = merged.getEventPointer (i);
            if (ev->message.isNoteOn())
            {
                const double onBeat = ev->message.getTimeStamp() / tpq;
                const double offBeat = (ev->noteOffObject != nullptr)
                                           ? (ev->noteOffObject->message.getTimeStamp() / tpq)
                                           : (onBeat + 0.5);
                mc->getSequence().addNote (ev->message.getNoteNumber(),
                                           te::BeatPosition::fromBeats (onBeat),
                                           te::BeatDuration::fromBeats (juce::jmax (0.125, offBeat - onBeat)),
                                           ev->message.getVelocity(), 0, nullptr);
            }
            else if (ev->message.isController())
            {
                mc->getSequence().addControllerEvent (
                    te::BeatPosition::fromBeats (ev->message.getTimeStamp() / tpq),
                    ev->message.getControllerNumber(),
                    ev->message.getControllerValue() << 7,
                    nullptr);
            }
        }

        selectedClip = mc.get();
        repaint();
        return true;
    }

    return false;
}

te::Clip* TimelineView::duplicateClipOntoTrack (te::Clip& src, double newStartSec)
{
    auto* track = dynamic_cast<te::AudioTrack*> (src.getTrack());
    if (track == nullptr)
        return nullptr;

    const double lenSec = src.getPosition().getLength().inSeconds();
    const double startSec = juce::jmax (0.0, newStartSec);

    if (auto* mc = dynamic_cast<te::MidiClip*> (&src))
    {
        te::TimeRange r (te::TimePosition::fromSeconds (startSec),
                         te::TimePosition::fromSeconds (startSec + lenSec));
        auto dup = track->insertMIDIClip (mc->getName() + " Copy", r, nullptr);
        if (dup == nullptr) return nullptr;
        for (auto* n : mc->getSequence().getNotes())
            dup->getSequence().addNote (n->getNoteNumber(), n->getStartBeat(), n->getLengthBeats(),
                                        n->getVelocity(), n->getColour(), nullptr);
        for (auto* ev : mc->getSequence().getControllerEvents())
            dup->getSequence().addControllerEvent (ev->getBeatPosition(), ev->getType(),
                                                   ev->getControllerValue(), nullptr);
        selectedClip = dup.get();
        return dup.get();
    }

    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (&src))
    {
        te::ClipPosition pos {
            te::TimeRange (te::TimePosition::fromSeconds (startSec),
                           te::TimePosition::fromSeconds (startSec + lenSec)),
            wc->getPosition().getOffset()
        };
        auto dup = te::insertWaveClip (*track, wc->getName() + " Copy", wc->getCurrentSourceFile(), pos, te::DeleteExistingClips::no);
        if (dup == nullptr) return nullptr;
        dup->setFadeIn (wc->getFadeIn());
        dup->setFadeOut (wc->getFadeOut());
        dup->setGainDB (wc->getGainDB());
        selectedClip = dup.get();
        return dup.get();
    }

    return nullptr;
}

bool TimelineView::toggleSelectedClipLoop()
{
    if (selectedClip == nullptr)
        return false;

    if (selectedClip->isLooping())
    {
        selectedClip->disableLooping();
    }
    else
    {
        const double lenSec = juce::jmax (0.25, selectedClip->getPosition().getLength().inSeconds());
        selectedClip->setLoopRange ({ te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (lenSec) });
        selectedClip->setLength (te::TimeDuration::fromSeconds (lenSec * 2.0), true);
    }
    repaint();
    return true;
}

bool TimelineView::duplicateSelectedClip()
{
    if (selectedClip == nullptr)
        return false;
    auto* dup = duplicateClipOntoTrack (*selectedClip, selectedClip->getPosition().getEnd().inSeconds());
    repaint();
    return dup != nullptr;
}

bool TimelineView::deleteSelectedClip()
{
    if (selectedClip == nullptr)
        return false;
    auto* victim = selectedClip;
    selectedClip = nullptr;
    if (draggedClip == victim) draggedClip = nullptr;
    victim->removeFromParent();
    repaint();
    return true;
}

bool TimelineView::setCycleToSelectedClip()
{
    te::Clip* target = selectedClip;
    if (target == nullptr)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (selectedTrackIdx >= 0 && selectedTrackIdx < tracks.size() && ! tracks[selectedTrackIdx]->getClips().isEmpty())
            target = tracks[selectedTrackIdx]->getClips().getFirst();
    }
    if (target == nullptr)
        return false;

    auto& t = edit.getTransport();
    t.setLoopRange ({ target->getPosition().getStart(), target->getPosition().getEnd() });
    t.looping = true;
    repaint();
    return true;
}

TimelineView::CycleHitZone TimelineView::hitTestCycleBar (juce::Point<float> pos, float gridX, float gridW) const
{
    const float cycleY = kToolBarH;
    const float rulerY = kToolBarH + kCycleH;
    if (pos.x < gridX || pos.y < cycleY || pos.y >= rulerY)
        return CycleHitZone::None;

    const auto loopRange = edit.getTransport().getLoopRange();
    if (loopRange.getLength().inSeconds() <= 0.05)
        return CycleHitZone::Empty;

    const float lx1 = timeToX (loopRange.getStart().inSeconds(), gridX, gridW);
    const float lx2 = timeToX (loopRange.getEnd().inSeconds(), gridX, gridW);
    if (pos.x < lx1 - 6.0f || pos.x > lx2 + 6.0f)
        return CycleHitZone::Empty;

    const float edgeW = juce::jmin (10.0f, juce::jmax (6.0f, (lx2 - lx1) * 0.22f));
    if (pos.x <= lx1 + edgeW) return CycleHitZone::LeftEdge;
    if (pos.x >= lx2 - edgeW) return CycleHitZone::RightEdge;
    return CycleHitZone::Body;
}

void TimelineView::showCycleContextMenu()
{
    auto& transport = edit.getTransport();
    juce::PopupMenu m;
    m.addSectionHeader ("CYCLE / LOOP RANGE");
    m.addItem (1, transport.looping.get() ? "Disable Cycle   C" : "Enable Cycle   C");
    m.addItem (2, "Set Locators by Selected Region   Cmd+U");
    m.addSeparator();
    m.addItem (3, "Loop Bars 1-4 (4 Bars)");
    m.addItem (4, "Loop Bars 1-8 (8 Bars)");
    m.addItem (5, "Double Cycle Length");
    m.addItem (6, "Halve Cycle Length");

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safeThis] (int id)
    {
        if (safeThis == nullptr || id == 0) return;
        auto& tr = safeThis->edit.getTransport();
        const double secPerBar = 4.0 * (60.0 / safeThis->getBpm());
        const auto cur = tr.getLoopRange();

        switch (id)
        {
            case 1: tr.looping = ! tr.looping; break;
            case 2: safeThis->setCycleToSelectedClip(); break;
            case 3: tr.setLoopRange ({ te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (4.0 * secPerBar) }); tr.looping = true; break;
            case 4: tr.setLoopRange ({ te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (8.0 * secPerBar) }); tr.looping = true; break;
            case 5:
            {
                const double len = juce::jmax (secPerBar, cur.getLength().inSeconds());
                tr.setLoopRange ({ cur.getStart(), cur.getStart() + te::TimeDuration::fromSeconds (len * 2.0) });
                tr.looping = true;
                break;
            }
            case 6:
            {
                const double len = juce::jmax (secPerBar, cur.getLength().inSeconds() * 0.5);
                tr.setLoopRange ({ cur.getStart(), cur.getStart() + te::TimeDuration::fromSeconds (len) });
                tr.looping = true;
                break;
            }
            default: break;
        }
        safeThis->repaint();
    });
}

//==============================================================================
// FileDragAndDropTarget
bool TimelineView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        const auto ext = juce::File (f).getFileExtension().toLowerCase();
        if (isSupportedAudioExt (ext) || isSupportedMidiExt (ext))
            return true;
    }
    return false;
}

void TimelineView::fileDragMove (const juce::StringArray&, int x, int y)
{
    const float tracksY = getTracksY();
    const float gridX   = kHeaderW;
    const float gridW   = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);
    auto tracks = TrackSendsState::getMusicalTracks (edit);

    isFileDragActive = true;
    fileDragTrackIdx = juce::jlimit (0, juce::jmax (0, tracks.size() - 1),
                                     static_cast<int> ((static_cast<float> (y) - tracksY) / trackHeight));
    const double secPerBeat = 60.0 / getBpm();
    fileDragSec = std::round (xToTime (static_cast<float> (x), gridX, gridW) / secPerBeat) * secPerBeat;
    repaint();
}

void TimelineView::fileDragExit (const juce::StringArray&)
{
    isFileDragActive = false;
    fileDragTrackIdx = -1;
    repaint();
}

void TimelineView::filesDropped (const juce::StringArray& files, int x, int y)
{
    fileDragMove (files, x, y);
    const int targetTrack = juce::jmax (0, fileDragTrackIdx);
    double dropSec = juce::jmax (0.0, fileDragSec);

    isFileDragActive = false;
    fileDragTrackIdx = -1;

    for (const auto& path : files)
    {
        if (importMediaFile (juce::File (path), targetTrack, dropSec))
            dropSec += 4.0 * (60.0 / getBpm());
    }
    setSelectedTrackIndex (targetTrack);
    if (onTrackSelected) onTrackSelected (targetTrack);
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
    const bool recNow = edit.getTransport().isRecording();
    if (recNow && ! wasRecording)
        recordStartSec = edit.getTransport().getPosition().inSeconds();
    wasRecording = recNow;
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

te::Clip* TimelineView::findClipAt (juce::Point<float> pos, int& outTrackIdx, ClipHitZone& outZone) const
{
    outTrackIdx = -1;
    outZone = ClipHitZone::None;

    const float topY  = getTracksY();
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);

    if (pos.x < gridX || pos.y < topY)
        return nullptr;

    auto tracks = TrackSendsState::getMusicalTracks (edit);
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
        juce::Rectangle<float> r (rx, y + 5.0f, juce::jmax (14.0f, rx2 - rx), trackHeight - 10.0f);
        if (r.expanded (2.0f, 0.0f).contains (pos))
        {
            outTrackIdx = ti;

            // Check top-left / top-right Audio Fade handles (right below 16px title strip)
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
            {
                const float fadeY = r.getY() + 17.0f;
                if (pos.y >= fadeY - 4.0f && pos.y <= fadeY + 14.0f)
                {
                    const float fiX = timeToX (clip->getPosition().getStart().inSeconds() + wc->getFadeIn().inSeconds(), gridX, gridW);
                    const float foX = timeToX (clip->getPosition().getEnd().inSeconds() - wc->getFadeOut().inSeconds(), gridX, gridW);
                    if (std::abs (pos.x - juce::jlimit (r.getX(), r.getCentreX(), fiX)) <= 10.0f)
                    {
                        outZone = ClipHitZone::FadeInHandle;
                        return clip;
                    }
                    if (std::abs (pos.x - juce::jlimit (r.getCentreX(), r.getRight(), foX)) <= 10.0f)
                    {
                        outZone = ClipHitZone::FadeOutHandle;
                        return clip;
                    }
                }
            }

            const float edgeW = juce::jmin (10.0f, r.getWidth() * 0.3f);
            outZone = (pos.x >= r.getRight() - edgeW) ? ClipHitZone::RightEdge : ClipHitZone::Body;
            return clip;
        }
    }
    return nullptr;
}

void TimelineView::showClipContextMenu (te::Clip& clip, int trackIdx)
{
    selectedClip = &clip;
    const bool isWave = (dynamic_cast<te::WaveAudioClip*> (&clip) != nullptr);

    juce::PopupMenu m;
    if (! isWave)
        m.addItem (1, "Open in Piano Roll");
    m.addItem (2, clip.isLooping() ? "Disable Region Loop   L" : "Loop Region   L");
    m.addItem (3, "Duplicate Region   Opt+Drag");
    m.addItem (4, "Split at Playhead   Cmd+T");
    if (isWave)
    {
        auto* wcCur = dynamic_cast<te::WaveAudioClip*> (&clip);
        const float curGain = wcCur != nullptr ? wcCur->getGainDB() : 0.0f;
        juce::PopupMenu cg;
        cg.addItem (20, "+6.0 dB",         true, std::abs (curGain - 6.0f) < 0.2f);
        cg.addItem (21, "+3.0 dB",         true, std::abs (curGain - 3.0f) < 0.2f);
        cg.addItem (22, "+1.5 dB",         true, std::abs (curGain - 1.5f) < 0.2f);
        cg.addItem (23, "0.0 dB (Unity)",  true, std::abs (curGain) < 0.2f);
        cg.addItem (24, "-1.5 dB",         true, std::abs (curGain + 1.5f) < 0.2f);
        cg.addItem (25, "-3.0 dB",         true, std::abs (curGain + 3.0f) < 0.2f);
        cg.addItem (26, "-6.0 dB",         true, std::abs (curGain + 6.0f) < 0.2f);
        cg.addItem (27, "-12.0 dB",        true, std::abs (curGain + 12.0f) < 0.2f);
        m.addSeparator();
        m.addSubMenu ("Clip Gain (Pre-FX)", cg);
        m.addItem (5, "Apply Smooth Fade In / Out (0.25s)");
        m.addItem (6, "Clear Fades");
    }
    m.addSeparator();
    m.addItem (7, "Delete Region   Backspace");

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, trackIdx] (int id)
    {
        if (safeThis == nullptr || safeThis->selectedClip == nullptr) return;
        switch (id)
        {
            case 1:
                if (safeThis->onOpenClipInEditor) safeThis->onOpenClipInEditor (trackIdx);
                break;
            case 2:
                safeThis->toggleSelectedClipLoop();
                break;
            case 3:
                safeThis->duplicateSelectedClip();
                break;
            case 4:
                if (auto* tr = dynamic_cast<te::AudioTrack*> (safeThis->selectedClip->getTrack()))
                {
                    const auto pos = safeThis->edit.getTransport().getPosition();
                    if (safeThis->selectedClip->getPosition().getStart() < pos
                        && safeThis->selectedClip->getPosition().getEnd() > pos)
                        tr->splitClip (*safeThis->selectedClip, pos);
                }
                safeThis->repaint();
                break;
            case 5:
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (safeThis->selectedClip))
                {
                    wc->setFadeIn (te::TimeDuration::fromSeconds (0.25));
                    wc->setFadeOut (te::TimeDuration::fromSeconds (0.25));
                    safeThis->repaint();
                }
                break;
            case 6:
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (safeThis->selectedClip))
                {
                    wc->setFadeIn ({});
                    wc->setFadeOut ({});
                    safeThis->repaint();
                }
                break;
            case 7:
                safeThis->deleteSelectedClip();
                break;
            case 20: case 21: case 22: case 23: case 24: case 25: case 26: case 27:
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (safeThis->selectedClip))
                {
                    static constexpr float kGains[8] = { 6.0f, 3.0f, 1.5f, 0.0f, -1.5f, -3.0f, -6.0f, -12.0f };
                    wc->setGainDB (kGains[id - 20]);
                    safeThis->repaint();
                }
                break;
            default: break;
        }
    });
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

    const float cycleY  = kToolBarH;
    const float rulerY  = kToolBarH + kCycleH;
    const float markerY = getMarkerLaneY();
    const float tracksY = getTracksY();
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, bounds.getWidth() - kHeaderW - 4.0f);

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

    g.setColour (TabLogicTheme::kPanelDark.brighter (0.04f));
    g.fillRect (0.0f, markerY + 1.0f, kHeaderW - 1.0f, kMarkerH - 2.0f);
    g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
    g.setFont (TabLogicTheme::uiFont (9.2f, true));
    g.drawText ("MARKERS", 10, static_cast<int> (markerY), static_cast<int> (kHeaderW) - 42,
                static_cast<int> (kMarkerH), juce::Justification::centredLeft);

    // Crisp '+' Add Marker button in the Arrangement Marker header
    {
        const auto plusR = getAddMarkerBtnBounds();
        g.setColour (addMarkerBtnHovered ? TabLogicTheme::kForestAccent.brighter (0.15f)
                                         : TabLogicTheme::kForestAccent.darker (0.15f));
        g.fillRoundedRectangle (plusR, 3.5f);
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (11.5f, true));
        g.drawText ("+", plusR.toNearestInt(), juce::Justification::centred);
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
            juce::ColourGradient cg (TabLogicTheme::kAmberTape.brighter (0.12f), loopRect.getX(), loopRect.getY(),
                                     TabLogicTheme::kAmberEdge.darker (0.10f),   loopRect.getX(), loopRect.getBottom(), false);
            g.setGradientFill (cg);
            g.fillRoundedRectangle (loopRect, 3.5f);

            // Crisp left/right trim edge grabbers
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

    // Dedicated Logic Pro Arrangement Markers Lane (interactive section blocks: click, drag, double-click, right-click!)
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
            const int displayBar = (dragMode == DragMode::MoveMarker && draggedMarkerIdx == mi && draggedMarkerPreviewBar >= 1)
                                       ? draggedMarkerPreviewBar
                                       : mk.bar;
            const int endBar = ArrangementMarkers::getSectionEndBar (markers, mi, 4);
            const float mx1 = timeToX (static_cast<double> (displayBar - 1) * secPerBar, gridX, gridW);
            const float mx2 = (dragMode == DragMode::MoveMarker && draggedMarkerIdx == mi)
                                  ? (mx1 + juce::jmax (56.0f, timeToX (static_cast<double> (endBar - 1) * secPerBar, gridX, gridW)
                                                              - timeToX (static_cast<double> (mk.bar - 1) * secPerBar, gridX, gridW)))
                                  : timeToX (static_cast<double> (endBar - 1) * secPerBar, gridX, gridW);
            const float blockW = juce::jmax (38.0f, mx2 - mx1);
            if (mx1 + blockW < gridX || mx1 > bounds.getWidth())
                continue;

            const auto col = ArrangementMarkers::colourFromHex (mk.colourHex);
            const bool isSel = (mi == selectedMarkerIdx);
            const bool isHov = (mi == hoveredMarkerIdx);
            const bool isDrg = (dragMode == DragMode::MoveMarker && mi == draggedMarkerIdx);

            // Subtle vertical section guide line down through the Arrangement grid
            g.setColour (col.withAlpha (isDrg ? 0.85f : 0.24f));
            g.drawVerticalLine (static_cast<int> (mx1), tracksY, bounds.getHeight());

            juce::Rectangle<float> block (mx1 + 1.0f, markerY + 2.0f, blockW - 2.0f, kMarkerH - 4.0f);
            g.setColour (col.withAlpha (isDrg ? 0.56f : (isSel ? 0.44f : (isHov ? 0.38f : 0.26f))));
            g.fillRoundedRectangle (block, 3.5f);

            // Crisp top accent bar + left start flag
            g.setColour (col.withAlpha (0.95f));
            g.fillRoundedRectangle (block.withHeight (2.5f), 1.5f);
            g.fillRect (block.getX(), block.getY(), 2.5f, block.getHeight());

            g.setColour (isSel || isDrg ? TabLogicTheme::kAmberTape : col.withAlpha (0.62f));
            g.drawRoundedRectangle (block, 3.5f, (isSel || isDrg) ? 1.2f : 0.75f);

            // Marker title + bar index badge
            auto txtArea = block.toNearestInt().reduced (6, 0);
            if (block.getWidth() >= 76.0f)
            {
                auto barBadge = txtArea.removeFromRight (24);
                g.setColour (TabLogicTheme::kCreamText.withAlpha (0.58f));
                g.setFont (TabLogicTheme::lcdFont (8.2f));
                g.drawText ("B" + juce::String (displayBar), barBadge, juce::Justification::centredRight);
            }
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (9.8f, true));
            g.drawText (mk.name, txtArea, juce::Justification::centredLeft, true);
        }
    }

    // Track rows & Logic Pro headers + MIDI/Audio Regions
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* track = tracks[i];
        const float y = tracksY + static_cast<float> (i) * trackHeight;
        const auto tCol = TabLogicTheme::colourForTrack (*track, i);
        const bool isSel = (i == selectedTrackIdx);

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

        // Track header background
        g.setColour (isSel ? TabLogicTheme::kHeaderBg.brighter (0.08f) : TabLogicTheme::kPanelBg);
        g.fillRect (0.0f, y, kHeaderW - 1.0f, trackHeight - 1.0f);

        g.setColour (isSel ? TabLogicTheme::kAmberTape : tCol);
        g.fillRect (0.0f, y, isSel ? 5.0f : 4.0f, trackHeight - 1.0f);

        // Crisp Track Type Icon badge (Piano keys for Software/MIDI, Waveform for Audio)
        const bool isAudioTrack = (track->state.getProperty ("trackKind", "").toString() == "audio");
        {
            juce::Rectangle<float> iconR (10.0f, y + 7.0f, 16.0f, 14.0f);
            g.setColour (TabLogicTheme::kForestBg);
            g.fillRoundedRectangle (iconR, 3.0f);
            if (isAudioTrack)
            {
                g.setColour (tCol);
                static const float hs[5] = { 4, 9, 11, 7, 4 };
                for (int k = 0; k < 5; ++k)
                    g.fillRect (iconR.getX() + 2.5f + static_cast<float> (k) * 2.5f, iconR.getCentreY() - hs[k] * 0.5f, 1.5f, hs[k]);
            }
            else
            {
                g.setColour (TabLogicTheme::kCreamText.withAlpha (0.85f));
                g.fillRoundedRectangle (iconR.reduced (2.0f), 1.5f);
                g.setColour (TabLogicTheme::kForestBg);
                g.fillRect (iconR.getX() + 5.0f, iconR.getY() + 2.0f, 2.2f, 6.0f);
                g.fillRect (iconR.getX() + 9.5f, iconR.getY() + 2.0f, 2.2f, 6.0f);
            }
        }

        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (12.0f, true));
        g.drawText (juce::String (i + 1) + "  " + track->getName(), 30, static_cast<int> (y) + 5,
                    static_cast<int> (kHeaderW) - 38, 18, juce::Justification::centredLeft, true);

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
        g.drawText (instLabel, 30, static_cast<int> (y) + 23,
                    static_cast<int> (kHeaderW) - 38, 14, juce::Justification::centredLeft, true);

        // Mini M / S / R buttons + horizontal volume bar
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

        // Pro Logic-style Horizontal Track Volume Fader + Sculpted Thumb + Live dB Readout!
        const float volX = 88.0f;
        const float dbW  = 42.0f;
        const float volW = juce::jmax (44.0f, kHeaderW - volX - dbW - 10.0f);
        juce::Rectangle<float> volTrack (volX, btnY + 5.5f, volW, 8.0f);

        // Recessed dark trough
        g.setColour (TabLogicTheme::kForestBg.darker (0.35f));
        g.fillRoundedRectangle (volTrack, 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawRoundedRectangle (volTrack, 4.0f, 0.8f);

        double db = 0.0;
        if (auto* vp = track->getVolumePlugin())
            db = vp->getVolumeDb();
        const float volNorm = juce::jlimit (0.0f, 1.0f, static_cast<float> ((db + 60.0) / 66.0));
        const float unityNorm = static_cast<float> (60.0 / 66.0);
        const float thumbX = volTrack.getX() + volNorm * volTrack.getWidth();

        // Subtle unity 0 dB tick mark
        const float unityX = volTrack.getX() + unityNorm * volTrack.getWidth();
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.55f));
        g.drawVerticalLine (static_cast<int> (unityX), volTrack.getY() - 2.0f, volTrack.getBottom() + 2.0f);

        // Filled active level bar
        if (volNorm > 0.01f)
        {
            juce::ColourGradient vg (tCol.darker (0.2f), volTrack.getX(), volTrack.getY(),
                                     TabLogicTheme::kAmberTape, thumbX, volTrack.getY(), false);
            g.setGradientFill (vg);
            g.fillRoundedRectangle (volTrack.withWidth (juce::jmax (4.0f, thumbX - volTrack.getX())), 4.0f);
        }

        // Sculpted Logic-style vertical thumb handle
        juce::Rectangle<float> cap (thumbX - 4.0f, btnY + 2.0f, 8.0f, 15.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (cap.translated (0.0f, 1.2f), 2.5f);
        juce::ColourGradient cg (TabLogicTheme::kHeaderBg.brighter (0.35f), cap.getX(), cap.getY(),
                                 TabLogicTheme::kPanelDark, cap.getX(), cap.getBottom(), false);
        g.setGradientFill (cg);
        g.fillRoundedRectangle (cap, 2.5f);
        g.setColour (TabLogicTheme::kAmberEdge.withAlpha (0.85f));
        g.drawRoundedRectangle (cap, 2.5f, 0.8f);
        g.setColour (TabLogicTheme::kCreamText);
        g.fillRect (cap.getCentreX() - 0.6f, cap.getY() + 3.0f, 1.2f, cap.getHeight() - 6.0f);

        // Crisp live dB count right beside slider!
        const juce::String dbTxt = (db <= -59.5) ? "-inf"
                                                 : ((db > 0.05 ? "+" : "") + juce::String (db, 1));
        g.setColour (db > 0.05 ? TabLogicTheme::kAmberTape : TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::lcdFont (9.0f));
        g.drawText (dbTxt + "dB", static_cast<int> (volTrack.getRight()) + 4, static_cast<int> (btnY),
                    static_cast<int> (dbW), static_cast<int> (btnH), juce::Justification::centredRight);

        g.setColour (TabLogicTheme::kGridSub);
        g.drawHorizontalLine (static_cast<int> (y + trackHeight - 1.0f), 0.0f, bounds.getWidth());

        // Regions (clips) clipped cleanly to grid area
        juce::Graphics::ScopedSaveState clipSs (g);
        g.reduceClipRegion (static_cast<int> (gridX), static_cast<int> (y),
                            static_cast<int> (gridW + 4.0f), static_cast<int> (trackHeight));

        for (auto* clip : track->getClips())
        {
            const double startS = clip->getPosition().getStart().inSeconds();
            const double endS   = clip->getPosition().getEnd().inSeconds();
            const float rx  = timeToX (startS, gridX, gridW);
            const float rx2 = timeToX (endS, gridX, gridW);
            const float rw  = juce::jmax (14.0f, rx2 - rx);
            juce::Rectangle<float> r (rx, y + 5.0f, rw, trackHeight - 10.0f);
            const bool isClipSel = (clip == draggedClip || clip == selectedClip);

            // Matte-gradient studio Region with subtle top specular highlight
            if (clip == draggedClip)
            {
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.fillRoundedRectangle (r.translated (0.0f, 3.0f), 5.0f);
            }
            juce::ColourGradient regGrad (tCol.brighter (0.08f).withAlpha (isClipSel ? 0.96f : 0.84f), r.getX(), r.getY(),
                                          tCol.darker (0.14f).withAlpha (isClipSel ? 0.94f : 0.80f),   r.getX(), r.getBottom(), false);
            g.setGradientFill (regGrad);
            g.fillRoundedRectangle (r, 5.0f);

            // Title bar strip
            auto titleStrip = r.withHeight (16.0f);
            g.setColour (tCol.darker (0.48f).withAlpha (0.90f));
            g.fillRoundedRectangle (titleStrip, 5.0f);
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawHorizontalLine (static_cast<int> (r.getY() + 1.0f), r.getX() + 4.0f, r.getRight() - 4.0f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (10.2f, true));
            const juce::String clipTitle = clip->getName() + (clip->isLooping() ? " [Loop]" : "");
            g.drawText (clipTitle, titleStrip.toNearestInt().reduced (6, 0),
                        juce::Justification::centredLeft, true);

            auto body = r.withTrimmedTop (17.0f).reduced (2.0f, 2.0f);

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
            else if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
            {
                // Draw cached Audio Waveform peaks!
                const auto& peaks = getWaveformPeaks (wc->getCurrentSourceFile());
                const float midY = body.getCentreY();
                const float halfH = body.getHeight() * 0.46f;

                g.setColour (TabLogicTheme::kForestBg.withAlpha (0.28f));
                g.drawHorizontalLine (static_cast<int> (midY), body.getX(), body.getRight());

                if (! peaks.empty())
                {
                    const float gainLin = juce::Decibels::decibelsToGain (wc->getGainDB());
                    g.setColour (TabLogicTheme::kForestBg.withAlpha (0.82f));
                    const int numCols = juce::jmax (1, static_cast<int> (body.getWidth()));
                    for (int col = 0; col < numCols; ++col)
                    {
                        const size_t idx = juce::jmin (peaks.size() - 1,
                                                       static_cast<size_t> ((static_cast<double> (col) / static_cast<double> (numCols))
                                                                            * static_cast<double> (peaks.size())));
                        const float scaled = juce::jlimit (0.04f, 1.0f, peaks[idx] * gainLin);
                        const float amp = scaled * halfH;
                        g.fillRect (body.getX() + static_cast<float> (col), midY - amp, 1.2f, amp * 2.0f);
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

                // Interactive Logic Pro Fade In / Fade Out curves + corner handles
                const double fiSec = wc->getFadeIn().inSeconds();
                const double foSec = wc->getFadeOut().inSeconds();
                const float fiX = juce::jlimit (r.getX(), r.getCentreX(), timeToX (startS + fiSec, gridX, gridW));
                const float foX = juce::jlimit (r.getCentreX(), r.getRight(), timeToX (endS - foSec, gridX, gridW));

                if (fiSec > 0.01)
                {
                    juce::Path fp;
                    fp.startNewSubPath (r.getX(), body.getBottom());
                    fp.lineTo (r.getX(), body.getY());
                    fp.lineTo (fiX, body.getY());
                    fp.closeSubPath();
                    g.setColour (TabLogicTheme::kForestBg.withAlpha (0.45f));
                    g.fillPath (fp);
                    g.setColour (TabLogicTheme::kAmberTape);
                    g.drawLine (r.getX(), body.getBottom(), fiX, body.getY(), 1.6f);
                }

                if (foSec > 0.01)
                {
                    juce::Path fp;
                    fp.startNewSubPath (r.getRight(), body.getBottom());
                    fp.lineTo (r.getRight(), body.getY());
                    fp.lineTo (foX, body.getY());
                    fp.closeSubPath();
                    g.setColour (TabLogicTheme::kForestBg.withAlpha (0.45f));
                    g.fillPath (fp);
                    g.setColour (TabLogicTheme::kAmberTape);
                    g.drawLine (foX, body.getY(), r.getRight(), body.getBottom(), 1.6f);
                }

                // Subtle amber Fade In / Out grab triangles
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.9f));
                juce::Path triL, triR;
                triL.addTriangle (fiX, body.getY(), fiX + 7.0f, body.getY(), fiX, body.getY() + 7.0f);
                triR.addTriangle (foX, body.getY(), foX - 7.0f, body.getY(), foX, body.getY() + 7.0f);
                g.fillPath (triL);
                g.fillPath (triR);
            }

            // Loop repeat seam notches (Logic Pro style!)
            if (clip->isLooping())
            {
                const double loopLen = clip->getLoopLength().inSeconds();
                if (loopLen > 0.1)
                {
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (0.45f));
                    for (double t = startS + loopLen; t < endS - 0.05; t += loopLen)
                    {
                        const float lx = timeToX (t, gridX, gridW);
                        g.drawDashedLine ({ lx, r.getY() + 16.0f, lx, r.getBottom() },
                                          std::array<float, 2> { 3.0f, 3.0f }.data(), 2, 1.0f);
                    }
                }
            }

            g.setColour (isClipSel ? TabLogicTheme::kAmberTape : TabLogicTheme::kCreamText.withAlpha (0.4f));
            g.drawRoundedRectangle (r, 5.0f, isClipSel ? 1.8f : 1.0f);
        }

        // Live Red Recording Region while transport.isRecording() on armed tracks!
        if (transport.isRecording() && isArmed)
        {
            const double curSec = transport.getPosition().inSeconds();
            if (curSec > recordStartSec)
            {
                const float rx1 = timeToX (recordStartSec, gridX, gridW);
                const float rx2 = timeToX (curSec, gridX, gridW);
                juce::Rectangle<float> recRect (rx1, y + 5.0f, juce::jmax (6.0f, rx2 - rx1), trackHeight - 10.0f);
                g.setColour (TabLogicTheme::kRecordRed.withAlpha (0.68f));
                g.fillRoundedRectangle (recRect, 5.0f);
                g.setColour (TabLogicTheme::kCreamText);
                g.drawRoundedRectangle (recRect, 5.0f, 1.4f);
                g.setFont (TabLogicTheme::uiFont (10.0f, true));
                g.drawText ("REC...", recRect.toNearestInt().reduced (6, 3), juce::Justification::topLeft);
            }
        }

        // Logic Pro Track Automation Overlay ('A' shortcut)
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

    // Header / grid vertical divider + soft pro studio drop shadow onto Arrangement grid
    {
        juce::ColourGradient shadow (juce::Colours::black.withAlpha (0.32f), kHeaderW, 0.0f,
                                     juce::Colours::transparentBlack, kHeaderW + 8.0f, 0.0f, false);
        g.setGradientFill (shadow);
        g.fillRect (kHeaderW, kToolBarH, 8.0f, bounds.getHeight() - kToolBarH);
    }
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
    autoBtn.setBounds (bar.removeFromLeft (46));
    bar.removeFromLeft (4);
    autoModeBtn.setVisible (showAutomation);
    if (showAutomation)
    {
        autoModeBtn.setBounds (bar.removeFromLeft (38));
        bar.removeFromLeft (6);
    }

    // Centered Logic Pro Joined Dual-Slot Tool Capsule (84 x 22 px)
    const int toolW = 84;
    const int toolX = juce::jmax (bar.getX() + 8, (getWidth() - toolW) / 2);
    toolSelector.setBounds (toolX, bar.getY(), toolW, bar.getHeight());

    vZoomSlider.setBounds (bar.removeFromRight (70));
    vZoomLabel.setBounds (bar.removeFromRight (16));
    bar.removeFromRight (8);
    hZoomSlider.setBounds (bar.removeFromRight (84));
    hZoomLabel.setBounds (bar.removeFromRight (16));
    bar.removeFromRight (6);
    zoomLabel.setBounds (bar.removeFromRight (54));
}

void TimelineView::mouseMove (const juce::MouseEvent& e)
{
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);

    const auto cycZone = hitTestCycleBar (e.position, gridX, gridW);
    if (cycZone == CycleHitZone::LeftEdge || cycZone == CycleHitZone::RightEdge)
    {
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        return;
    }
    if (cycZone == CycleHitZone::Body)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    const bool overAddMk = getAddMarkerBtnBounds().contains (e.position);
    const int hovMk = findMarkerAt (e.position, gridX, gridW);
    if (overAddMk != addMarkerBtnHovered || hovMk != hoveredMarkerIdx)
    {
        addMarkerBtnHovered = overAddMk;
        hoveredMarkerIdx = hovMk;
        repaint();
    }
    if (overAddMk)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        return;
    }
    if (hovMk >= 0)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    const float tracksY = getTracksY();
    if (e.position.x >= gridX && e.position.y >= tracksY)
    {
        const GridTool previewTool = e.mods.isCommandDown()
                                         ? (rightTool == GridTool::ContextMenu ? GridTool::Scissors : rightTool)
                                         : leftTool;
        if (previewTool != GridTool::Pointer && previewTool != GridTool::ContextMenu)
        {
            setMouseCursor (TabLogicTools::cursorForTool (toolSelector.getIconForId (gridToolToId (previewTool))));
            return;
        }
    }

    int ti = -1;
    ClipHitZone zone = ClipHitZone::None;
    if (findClipAt (e.position, ti, zone) != nullptr)
    {
        if (zone == ClipHitZone::RightEdge || zone == ClipHitZone::FadeInHandle || zone == ClipHitZone::FadeOutHandle)
            setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        else
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void TimelineView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    dragMode = DragMode::None;
    draggedClip = nullptr;
    draggedTrackIdx = -1;
    cycleHasDragged = false;

    const float cycleY  = kToolBarH;
    const float rulerY  = kToolBarH + kCycleH;
    const float markerY = getMarkerLaneY();
    const float tracksY = getTracksY();
    const float gridX   = kHeaderW;
    const float gridW   = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);

    // 0. '+' Add Marker button in Arrangement Markers header
    if (getAddMarkerBtnBounds().contains (e.position))
    {
        addMarkerAtPlayhead();
        return;
    }

    // 1. Cycle bar: right-click presets, drag left/right edge to trim, drag body to slide, drag empty to draw, click to toggle!
    if (e.position.x >= gridX && e.position.y >= cycleY && e.position.y < rulerY)
    {
        if (e.mods.isPopupMenu())
        {
            showCycleContextMenu();
            return;
        }

        const auto loopRange = edit.getTransport().getLoopRange();
        cycleOrigStartSec = loopRange.getStart().inSeconds();
        cycleOrigEndSec   = loopRange.getEnd().inSeconds();
        const double secPerBar = 4.0 * (60.0 / getBpm());
        const double clickSec = xToTime (e.position.x, gridX, gridW);
        cycleAnchorSec = std::floor (clickSec / secPerBar) * secPerBar;

        const auto zone = hitTestCycleBar (e.position, gridX, gridW);
        if (zone == CycleHitZone::LeftEdge)       dragMode = DragMode::TrimCycleLeft;
        else if (zone == CycleHitZone::RightEdge) dragMode = DragMode::TrimCycleRight;
        else if (zone == CycleHitZone::Body)      { dragMode = DragMode::MoveCycle; dragClickOffsetSec = clickSec - cycleOrigStartSec; }
        else                                      dragMode = DragMode::DrawCycle;
        return;
    }

    // 2. Bar Ruler scrub (or right-click to add marker)
    if (e.position.x >= gridX && e.position.y >= rulerY && e.position.y < markerY)
    {
        const double sec = xToTime (e.position.x, gridX, gridW);
        if (e.mods.isPopupMenu())
        {
            const int bar = juce::jmax (1, static_cast<int> (std::floor ((sec * (getBpm() / 60.0)) / 4.0)) + 1);
            showMarkerContextMenu (-1, bar);
            return;
        }
        dragMode = DragMode::ScrubPlayhead;
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (sec));
        repaint();
        return;
    }

    // 2.5. Dedicated Arrangement Markers Lane: Click to jump, Alt+Click to loop section, Drag to move, Right-Click full menu!
    if (e.position.x >= gridX && e.position.y >= markerY && e.position.y < tracksY)
    {
        const double sec = xToTime (e.position.x, gridX, gridW);
        const int clickedBar = juce::jmax (1, static_cast<int> (std::floor ((sec * (getBpm() / 60.0)) / 4.0)) + 1);
        const int hitMk = findMarkerAt (e.position, gridX, gridW);

        if (e.mods.isPopupMenu())
        {
            selectedMarkerIdx = hitMk;
            showMarkerContextMenu (hitMk, clickedBar);
            repaint();
            return;
        }

        if (hitMk >= 0)
        {
            selectedMarkerIdx = hitMk;
            selectedClip = nullptr;
            if (e.mods.isAltDown())
            {
                setCycleToMarkerSection (hitMk);
                return;
            }
            const auto markers = ArrangementMarkers::loadFromEdit (edit);
            if (hitMk < static_cast<int> (markers.size()))
            {
                const double secPerBar = 4.0 * (60.0 / getBpm());
                edit.getTransport().setPosition (
                    te::TimePosition::fromSeconds (static_cast<double> (markers[static_cast<size_t> (hitMk)].bar - 1) * secPerBar));
                dragMode = DragMode::MoveMarker;
                draggedMarkerIdx = hitMk;
                draggedMarkerPreviewBar = markers[static_cast<size_t> (hitMk)].bar;
                markerHasDragged = false;
            }
            repaint();
            return;
        }

        selectedMarkerIdx = -1;
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (sec));
        repaint();
        return;
    }

    // 3. Track Header interaction
    if (e.position.x < gridX && e.position.y >= tracksY)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int ti = static_cast<int> ((e.position.y - tracksY) / trackHeight);
        if (ti >= 0 && ti < tracks.size())
        {
            setSelectedTrackIndex (ti);
            if (onTrackSelected) onTrackSelected (ti);

            if (e.mods.isPopupMenu())
            {
                showTrackHeaderContextMenu (ti);
                return;
            }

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
                const float volX = 88.0f;
                const float volW = juce::jmax (44.0f, kHeaderW - volX - 52.0f);
                if (e.position.x >= volX - 4.0f && e.position.x <= volX + volW + 6.0f)
                {
                    dragMode = DragMode::HeaderVolume;
                    draggedTrackIdx = ti;
                    const float norm = juce::jlimit (0.0f, 1.0f, (e.position.x - volX) / volW);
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
        auto tracks = TrackSendsState::getMusicalTracks (edit);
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

    // 4. Logic Pro Primary (Left-Click) & Secondary (Cmd-Click / Right-Click) Tool dispatch!
    if (e.position.x >= gridX && e.position.y >= tracksY)
    {
        GridTool activeTool = leftTool;
        if (e.mods.isCommandDown())
            activeTool = (rightTool == GridTool::ContextMenu) ? GridTool::Scissors : rightTool;
        else if (e.mods.isPopupMenu())
            activeTool = rightTool;

        if (applyGridToolAt (activeTool, e, gridX, gridW, tracksY))
            return;
    }

    // 4.5. Region click / Right-click menu / Fade handles / Option+Drag Duplicate / Move / Resize
    int hitTrack = -1;
    ClipHitZone zone = ClipHitZone::None;
    if (auto* clip = findClipAt (e.position, hitTrack, zone))
    {
        setSelectedTrackIndex (hitTrack);
        if (onTrackSelected) onTrackSelected (hitTrack);
        selectedClip = clip;

        if (e.mods.isPopupMenu())
        {
            showClipContextMenu (*clip, hitTrack);
            repaint();
            return;
        }

        if (zone == ClipHitZone::FadeInHandle)
        {
            draggedClip = clip;
            dragMode = DragMode::FadeInClip;
            repaint();
            return;
        }
        if (zone == ClipHitZone::FadeOutHandle)
        {
            draggedClip = clip;
            dragMode = DragMode::FadeOutClip;
            repaint();
            return;
        }

        // Option+Drag duplicates clip cleanly like Logic Pro!
        if (zone == ClipHitZone::Body && e.mods.isAltDown())
        {
            if (auto* dup = duplicateClipOntoTrack (*clip, clip->getPosition().getStart().inSeconds()))
                clip = dup;
        }

        draggedClip = clip;
        dragOriginStartSec = clip->getPosition().getStart().inSeconds();
        dragOriginLenSec = clip->getPosition().getLength().inSeconds();
        dragClickOffsetSec = xToTime (e.position.x, gridX, gridW) - dragOriginStartSec;
        dragMode = (zone == ClipHitZone::RightEdge) ? DragMode::ResizeClip : DragMode::MoveClip;
        repaint();
        return;
    }

    // 5. Empty grid click -> deselect clip, seek playhead & select track row
    selectedClip = nullptr;
    if (e.position.x >= gridX && e.position.y >= tracksY)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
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
    else if (dragMode == DragMode::MoveCycle)
    {
        cycleHasDragged = true;
        const double secPerBar = secPerBeat * 4.0;
        const double len = juce::jmax (secPerBar, cycleOrigEndSec - cycleOrigStartSec);
        const double rawStart = juce::jmax (0.0, xToTime (e.position.x, gridX, gridW) - dragClickOffsetSec);
        const double snappedStart = std::round (rawStart / secPerBar) * secPerBar;
        edit.getTransport().setLoopRange ({ te::TimePosition::fromSeconds (snappedStart),
                                            te::TimePosition::fromSeconds (snappedStart + len) });
        edit.getTransport().looping = true;
        repaint();
    }
    else if (dragMode == DragMode::TrimCycleLeft)
    {
        cycleHasDragged = true;
        const double secPerBar = secPerBeat * 4.0;
        const double snapped = std::round (xToTime (e.position.x, gridX, gridW) / secPerBar) * secPerBar;
        const double newStart = juce::jlimit (0.0, juce::jmax (0.0, cycleOrigEndSec - secPerBar), snapped);
        edit.getTransport().setLoopRange ({ te::TimePosition::fromSeconds (newStart),
                                            te::TimePosition::fromSeconds (cycleOrigEndSec) });
        edit.getTransport().looping = true;
        repaint();
    }
    else if (dragMode == DragMode::TrimCycleRight)
    {
        cycleHasDragged = true;
        const double secPerBar = secPerBeat * 4.0;
        const double snapped = std::round (xToTime (e.position.x, gridX, gridW) / secPerBar) * secPerBar;
        const double newEnd = juce::jmax (cycleOrigStartSec + secPerBar, snapped);
        edit.getTransport().setLoopRange ({ te::TimePosition::fromSeconds (cycleOrigStartSec),
                                            te::TimePosition::fromSeconds (newEnd) });
        edit.getTransport().looping = true;
        repaint();
    }
    else if (dragMode == DragMode::MoveMarker && draggedMarkerIdx >= 0)
    {
        const double secPerBar = secPerBeat * 4.0;
        const int targetBar = juce::jmax (1, static_cast<int> (std::round (xToTime (e.position.x, gridX, gridW) / secPerBar)) + 1);
        if (targetBar != draggedMarkerPreviewBar)
        {
            markerHasDragged = true;
            draggedMarkerPreviewBar = targetBar;
            repaint();
        }
    }
    else if (dragMode == DragMode::HeaderVolume && draggedTrackIdx >= 0)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (draggedTrackIdx < tracks.size())
        {
            const float volX = 88.0f;
            const float volW = juce::jmax (44.0f, kHeaderW - volX - 52.0f);
            const float norm = juce::jlimit (0.0f, 1.0f, (e.position.x - volX) / volW);
            if (auto* vp = tracks[draggedTrackIdx]->getVolumePlugin())
                vp->setVolumeDb (-60.0f + norm * 66.0f);
            if (onMixChanged) onMixChanged();
            repaint();
        }
    }
    else if (dragMode == DragMode::EditAutomation && draggedTrackIdx >= 0 && draggedAutoPointIdx >= 0)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (draggedTrackIdx < tracks.size())
        {
            if (auto* param = getAutoParamForTrack (*tracks[draggedTrackIdx]))
            {
                auto& curve = param->getCurve();
                const auto range = param->getValueRange();
                const float tracksY = getTracksY();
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
    else if (dragMode == DragMode::FadeInClip && draggedClip != nullptr)
    {
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (draggedClip))
        {
            const double curT = xToTime (e.position.x, gridX, gridW);
            const double maxFade = wc->getPosition().getLength().inSeconds() * 0.48;
            const double fadeLen = juce::jlimit (0.0, maxFade, curT - wc->getPosition().getStart().inSeconds());
            wc->setFadeIn (te::TimeDuration::fromSeconds (fadeLen));
            repaint();
        }
    }
    else if (dragMode == DragMode::FadeOutClip && draggedClip != nullptr)
    {
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (draggedClip))
        {
            const double curT = xToTime (e.position.x, gridX, gridW);
            const double maxFade = wc->getPosition().getLength().inSeconds() * 0.48;
            const double fadeLen = juce::jlimit (0.0, maxFade, wc->getPosition().getEnd().inSeconds() - curT);
            wc->setFadeOut (te::TimeDuration::fromSeconds (fadeLen));
            repaint();
        }
    }
}

void TimelineView::mouseUp (const juce::MouseEvent&)
{
    if (dragMode == DragMode::MoveMarker && draggedMarkerIdx >= 0)
    {
        if (markerHasDragged && draggedMarkerPreviewBar >= 1)
            selectedMarkerIdx = ArrangementMarkers::moveMarkerToBar (edit, draggedMarkerIdx, draggedMarkerPreviewBar);
        draggedMarkerIdx = -1;
        draggedMarkerPreviewBar = -1;
        markerHasDragged = false;
    }

    if ((dragMode == DragMode::DrawCycle || dragMode == DragMode::MoveCycle
         || dragMode == DragMode::TrimCycleLeft || dragMode == DragMode::TrimCycleRight)
        && ! cycleHasDragged)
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

bool TimelineView::renameTrack (int trackIdx, const juce::String& newName)
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (trackIdx < 0 || trackIdx >= tracks.size())
        return false;

    const auto cleaned = newName.trim();
    if (cleaned.isEmpty())
        return false;

    tracks[trackIdx]->setName (cleaned);
    if (onMixChanged)
        onMixChanged();
    repaint();
    return true;
}

void TimelineView::beginRenameTrack (int trackIdx)
{
    commitInlineRename (false);
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (trackIdx < 0 || trackIdx >= tracks.size())
        return;

    renamingTrackIdx = trackIdx;
    const float tracksY = getTracksY();
    const float rowY = tracksY + static_cast<float> (trackIdx) * trackHeight;

    renameEditor = std::make_unique<juce::TextEditor>();
    renameEditor->setFont (TabLogicTheme::uiFont (12.0f, true));
    renameEditor->setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg.darker (0.25f));
    renameEditor->setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
    renameEditor->setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kAmberTape);
    renameEditor->setColour (juce::TextEditor::focusedOutlineColourId, TabLogicTheme::kAmberTape);
    renameEditor->setColour (juce::TextEditor::highlightColourId, TabLogicTheme::kAmberTape.withAlpha (0.35f));
    renameEditor->setJustification (juce::Justification::centredLeft);
    renameEditor->setText (tracks[trackIdx]->getName(), false);
    renameEditor->selectAll();
    renameEditor->setBounds (28, static_cast<int> (rowY) + 4, static_cast<int> (kHeaderW) - 36, 22);

    renameEditor->onReturnKey = [this] { commitInlineRename (true); };
    renameEditor->onEscapeKey = [this] { commitInlineRename (false); };
    renameEditor->onFocusLost = [this] { commitInlineRename (true); };

    addAndMakeVisible (*renameEditor);
    renameEditor->grabKeyboardFocus();
}

void TimelineView::commitInlineRename (bool applyChange)
{
    if (renameEditor == nullptr)
        return;

    const int idx = renamingTrackIdx;
    const juce::String text = renameEditor->getText();
    renamingTrackIdx = -1;

    // Detach callbacks before destroying so focus loss doesn't re-enter
    renameEditor->onReturnKey = nullptr;
    renameEditor->onEscapeKey = nullptr;
    renameEditor->onFocusLost = nullptr;
    renameEditor.reset();

    if (applyChange && idx >= 0)
        renameTrack (idx, text);
    else
        repaint();
}

void TimelineView::showTrackHeaderContextMenu (int trackIdx)
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (trackIdx < 0 || trackIdx >= tracks.size())
        return;

    auto* track = tracks[trackIdx];
    juce::PopupMenu m;
    m.addSectionHeader (track->getName());
    m.addItem (1, "Rename Track...   Shift+Return");
    m.addItem (2, "Reset Volume to 0.0 dB");

    juce::PopupMenu colMenu;
    const int curColIdx = static_cast<int> (track->state.getProperty ("tabLogicColour", -1));
    colMenu.addItem (100, "Default Colour", true, curColIdx < 0);
    colMenu.addSeparator();
    for (int ci = 0; ci < 10; ++ci)
        colMenu.addItem (101 + ci, TabLogicTheme::trackPaletteName (ci), true, curColIdx == ci);
    m.addSubMenu ("Track Colour", colMenu);

    m.addSeparator();
    m.addItem (3, track->isMuted (false) ? "Unmute Track" : "Mute Track");
    m.addItem (4, track->isSolo (false)  ? "Unsolo Track" : "Solo Track");
    if (tracks.size() > 1)
    {
        m.addSeparator();
        m.addItem (5, "Delete Track");
    }

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, trackIdx] (int id)
    {
        if (safeThis == nullptr || id == 0)
            return;
        auto curTracks = TrackSendsState::getMusicalTracks (safeThis->edit);
        if (trackIdx < 0 || trackIdx >= curTracks.size())
            return;
        auto* tr = curTracks[trackIdx];

        if (id == 1)
        {
            safeThis->beginRenameTrack (trackIdx);
        }
        else if (id == 2)
        {
            if (auto* vp = tr->getVolumePlugin())
                vp->setVolumeDb (0.0f);
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            safeThis->repaint();
        }
        else if (id == 3)
        {
            tr->setMute (! tr->isMuted (false));
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            safeThis->repaint();
        }
        else if (id == 4)
        {
            tr->setSolo (! tr->isSolo (false));
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            safeThis->repaint();
        }
        else if (id >= 100 && id <= 110)
        {
            tr->state.setProperty ("tabLogicColour", id == 100 ? -1 : (id - 101), nullptr);
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            safeThis->repaint();
        }
        else if (id == 5 && curTracks.size() > 1)
        {
            safeThis->edit.deleteTrack (tr);
            const int nextIdx = juce::jlimit (0, TrackSendsState::getMusicalTracks (safeThis->edit).size() - 1, trackIdx);
            safeThis->setSelectedTrackIndex (nextIdx);
            if (safeThis->onTrackSelected) safeThis->onTrackSelected (nextIdx);
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            safeThis->repaint();
        }
    });
}

void TimelineView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const float markerY = getMarkerLaneY();
    const float tracksY = getTracksY();
    const float gridX   = kHeaderW;
    const float gridW   = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);

    // Double-click Arrangement Marker -> inline rename; double-click empty marker lane -> add new marker at bar!
    if (e.position.x >= gridX && e.position.y >= markerY && e.position.y < tracksY)
    {
        const int hitMk = findMarkerAt (e.position, gridX, gridW);
        if (hitMk >= 0)
        {
            beginRenameMarker (hitMk);
            return;
        }
        const double sec = xToTime (e.position.x, gridX, gridW);
        const int bar = juce::jmax (1, static_cast<int> (std::floor ((sec * (getBpm() / 60.0)) / 4.0)) + 1);
        ArrangementMarkers::addMarkerAtBar (edit, bar);
        const auto markers = ArrangementMarkers::loadFromEdit (edit);
        for (int i = 0; i < static_cast<int> (markers.size()); ++i)
            if (markers[static_cast<size_t> (i)].bar == bar) { selectedMarkerIdx = i; break; }
        repaint();
        return;
    }

    if (e.position.x < kHeaderW && e.position.y >= tracksY)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int ti = static_cast<int> ((e.position.y - tracksY) / trackHeight);
        if (ti >= 0 && ti < tracks.size())
        {
            const float localY = e.position.y - (tracksY + static_cast<float> (ti) * trackHeight);
            // Upper half of Track Header -> inline Logic Pro Track Rename!
            if (localY < 38.0f)
            {
                beginRenameTrack (ti);
                return;
            }
            // Lower half over volume slider -> snap cleanly to 0.0 dB unity!
            if (e.position.x >= 84.0f)
            {
                if (auto* vp = tracks[ti]->getVolumePlugin())
                    vp->setVolumeDb (0.0f);
                if (onMixChanged) onMixChanged();
                repaint();
                return;
            }
        }
    }

    int hitTrack = -1;
    ClipHitZone zone = ClipHitZone::None;
    if (findClipAt (e.position, hitTrack, zone) != nullptr && hitTrack >= 0)
    {
        setSelectedTrackIndex (hitTrack);
        if (onOpenClipInEditor)
            onOpenClipInEditor (hitTrack);
    }
}

void TimelineView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);

    if (e.mods.isAltDown() || e.mods.isCommandDown())
    {
        // Logic Pro trackpad gestures:
        //  - Option+Horizontal scroll (or Cmd+Scroll) -> horizontal time zoom anchored around pointer
        //  - Option+Vertical scroll (or Shift+Cmd+Scroll) -> vertical track height zoom
        const bool verticalZoom = e.mods.isShiftDown()
                                  || (e.mods.isAltDown() && ! e.mods.isCommandDown()
                                      && std::abs (wheel.deltaY) > std::abs (wheel.deltaX) * 1.25f);
        if (verticalZoom)
        {
            setTrackHeight (trackHeight * (1.0f + wheel.deltaY * 0.55f));
        }
        else
        {
            const float zoomDelta = (std::abs (wheel.deltaX) > std::abs (wheel.deltaY)) ? -wheel.deltaX : wheel.deltaY;
            const double anchorTime = xToTime (e.position.x, gridX, gridW);
            const double ratio = juce::jlimit (0.0, 1.0, static_cast<double> ((e.position.x - gridX) / gridW));
            setVisibleBars (visibleBars * (1.0 - static_cast<double> (zoomDelta) * 0.55));
            setScrollSeconds (anchorTime - ratio * getViewLengthSec());
        }
        return;
    }

    // Two-finger trackpad horizontal pan
    if (std::abs (wheel.deltaX) > 0.001f)
        setScrollSeconds (scrollSec - static_cast<double> (wheel.deltaX) * (getViewLengthSec() * 0.42));
}

void TimelineView::mouseMagnify (const juce::MouseEvent& e, float scaleFactor)
{
    if (scaleFactor <= 0.01f) return;
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);
    const double anchorTime = xToTime (e.position.x, gridX, gridW);
    const double ratio = juce::jlimit (0.0, 1.0, static_cast<double> ((e.position.x - gridX) / gridW));
    setVisibleBars (visibleBars / static_cast<double> (scaleFactor));
    setScrollSeconds (anchorTime - ratio * getViewLengthSec());
}

bool TimelineView::keyPressed (const juce::KeyPress& key)
{
    const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
    if (c == 't' && ! key.getModifiers().isCommandDown())
    {
        toolSelector.showToolMenu (false, true);
        return true;
    }
    if (c == 'm' && ! key.getModifiers().isCommandDown() && ! key.getModifiers().isAltDown())
    {
        addMarkerAtPlayhead();
        return true;
    }
    if (c == 'l' && selectedClip != nullptr)
        return toggleSelectedClipLoop();

    if (key.getKeyCode() == juce::KeyPress::deleteKey || key.getKeyCode() == juce::KeyPress::backspaceKey)
    {
        if (selectedClip != nullptr)
            return deleteSelectedClip();
        if (selectedMarkerIdx >= 0)
        {
            ArrangementMarkers::deleteMarker (edit, selectedMarkerIdx);
            selectedMarkerIdx = -1;
            repaint();
            return true;
        }
    }

    return false;
}
