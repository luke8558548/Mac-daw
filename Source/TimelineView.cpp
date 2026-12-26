#include "TimelineView.h"
#include "TabLogicLookAndFeel.h"
#include "ArrangementMarkers.h"
#include "TrackSends.h"
#include "AudioTakesAndFades.h"
#include "FlexWarpEngine.h"
#include "TrackFreezeEngine.h"
#include "TrackVersions.h"
#include "AudioStemMidiEngine.h"
#include "MelodyneAraIntegration.h"
#include "StudioProWorkflows.h"
#include "PluginSlotMenu.h"
#include "LogicProjectImporter.h"

#include <cmath>

namespace
{
    bool isSupportedAudioExt (const juce::String& extLow)
    {
        return extLow == ".wav" || extLow == ".aif" || extLow == ".aiff" || extLow == ".caf"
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

    editMenuBtn.setTooltip      ("Tracks Edit Menu (Undo, Split, Duplicate, Loop, Take Folder)");
    functionsMenuBtn.setTooltip ("Tracks Functions (Add Track, Freeze, Track Stack, Reverse, Auto-Crossfade)");
    viewMenuBtn.setTooltip      ("Tracks View Options (Automation, Flex, Global Tempo Track, Snap, Zoom)");
    editMenuBtn.onClick      = [this] { showEditLocalMenu(); };
    functionsMenuBtn.onClick = [this] { showFunctionsLocalMenu(); };
    viewMenuBtn.onClick      = [this] { showViewLocalMenu(); };
    addAndMakeVisible (editMenuBtn);
    addAndMakeVisible (functionsMenuBtn);
    addAndMakeVisible (viewMenuBtn);

    autoIconBtn.onClick   = [this] { toggleAutomation(); };
    flexIconBtn.onClick   = [this] { toggleFlexView(); };
    globalIconBtn.onClick = [this] { toggleTempoTrack(); };
    snapIconBtn.setToggleState (snapToGrid, juce::dontSendNotification);
    snapIconBtn.onClick   = [this] { setSnapToGrid (! snapToGrid); };
    addAndMakeVisible (autoIconBtn);
    addAndMakeVisible (flexIconBtn);
    addAndMakeVisible (globalIconBtn);
    addAndMakeVisible (snapIconBtn);

    dragModeBtn.setTooltip ("Logic Pro Drag Mode: No Overlap (auto-trim overlapped regions) or Overlap");
    dragModeBtn.onClick = [this] { showDragModeMenu(); };
    addAndMakeVisible (dragModeBtn);

    // Keep legacy buttons wired internally (hidden in favor of Logic icon/dropdown toolbar)
    autoBtn.onClick = [this] { toggleAutomation(); };
    addChildComponent (autoBtn);

    autoModeBtn.onClick = [this]
    {
        setAutomationParam (autoParam == AutomationParam::Volume ? AutomationParam::Pan : AutomationParam::Volume);
    };
    addChildComponent (autoModeBtn);

    flexBtn.onClick = [this] { toggleFlexView(); };
    addChildComponent (flexBtn);

    melodyneBtn.onClick = [this] { openMelodyneOnSelectedTrack(); };
    addChildComponent (melodyneBtn);

    tempoBtn.onClick = [this] { toggleTempoTrack(); };
    addChildComponent (tempoBtn);

    snapBtn.onClick = [this] { setSnapToGrid (! snapToGrid); };
    addChildComponent (snapBtn);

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

    addChildComponent (hZoomLabel);
    addChildComponent (vZoomLabel);
    addAndMakeVisible (hZoomIcon);
    addAndMakeVisible (vZoomIcon);

    auto configureSmoothZoom = [] (juce::Slider& s)
    {
        s.setSliderSnapsToMousePosition (false);
        s.setVelocityBasedMode (true);
        s.setVelocityModeParameters (0.48, 1, 0.08, false);
        s.setMouseDragSensitivity (260);
    };

    hZoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    hZoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    hZoomSlider.setRange (4.0, 32.0, 0.5);
    configureSmoothZoom (hZoomSlider);
    hZoomSlider.setValue (36.0 - visibleBars, juce::dontSendNotification);
    hZoomSlider.setTooltip ("Tracks Horizontal Zoom (Cmd + Scroll)");
    hZoomSlider.onValueChange = [this] { setVisibleBars (36.0 - hZoomSlider.getValue()); };
    addAndMakeVisible (hZoomSlider);

    vZoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    vZoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    vZoomSlider.setRange (54.0, 108.0, 1.0);
    configureSmoothZoom (vZoomSlider);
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
    for (auto& kv : headerMeters)
        if (kv.first != nullptr && kv.second.client != nullptr)
            kv.first->removeClient (*kv.second.client);
    headerMeters.clear();
}

std::vector<te::AudioTrack*> TimelineView::getSelectedMusicalTracks() const
{
    std::vector<te::AudioTrack*> res;
    auto all = TrackSendsState::getMusicalTracks (edit);
    for (int idx : selectedTrackIndices)
        if (idx >= 0 && idx < all.size())
            res.push_back (all[idx]);
    if (res.empty() && selectedTrackIdx >= 0 && selectedTrackIdx < all.size())
        res.push_back (all[selectedTrackIdx]);
    return res;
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

void TimelineView::setSnapToGrid (bool enabled)
{
    snapToGrid = enabled;
    snapBtn.setButtonText (snapToGrid ? "Snap" : "Free");
    snapBtn.setColour (juce::TextButton::buttonColourId,
                       snapToGrid ? juce::Colour (0xff275d73) : TabLogicTheme::kPanelBg);
    if (onStatusMessage)
        onStatusMessage (snapToGrid ? "Grid Snap: ON (clips snap to beats/bars - hold Cmd to bypass)"
                                    : "Grid Snap: OFF (free micro-positioning across timeline)");
    repaint();
}

void TimelineView::toggleFlexView()
{
    showFlexView = ! showFlexView;
    flexBtn.setColour (juce::TextButton::buttonColourId,
                       showFlexView ? juce::Colour (0xff36c9b8).darker (0.35f) : TabLogicTheme::kPanelBg);
    if (showFlexView)
    {
        // Auto-enable Signalsmith Flex on audio clips that don't have time-stretch yet so Luke sees instant warp pins!
        for (auto* tr : TrackSendsState::getMusicalTracks (edit))
            for (auto* c : tr->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    if (! TabLogicFlexWarp::isFlexEnabled (*wc))
                        TabLogicFlexWarp::enableFlex (*wc, true);
    }
    repaint();
}

void TimelineView::openMelodyneOnSelectedTrack()
{
    // Pro Tools-style: if an audio clip is selected (or exists on the track), launch Melodyne ARA in its full native window!
    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (selectedClip))
    {
        juce::String msg;
        if (ProsodyMelodyne::openMelodyneOnClip (edit, *wc, &msg, true))
        {
            if (onMixChanged) onMixChanged();
            if (onStatusMessage && msg.isNotEmpty()) onStatusMessage (msg);
            repaint();
            return;
        }
    }

    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (tracks.isEmpty()) return;
    auto* t = tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
    for (auto* c : t->getClips())
    {
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
        {
            juce::String msg;
            if (ProsodyMelodyne::openMelodyneOnClip (edit, *wc, &msg, true))
            {
                if (onMixChanged) onMixChanged();
                if (onStatusMessage && msg.isNotEmpty()) onStatusMessage (msg);
                repaint();
                return;
            }
            break;
        }
    }

    juce::String err;
    if (auto* mel = TabLogicPluginSlots::openOrInsertMelodyne (edit, *t, true, &err))
    {
        if (onMixChanged) onMixChanged();
        if (onStatusMessage)
            onStatusMessage ("Opened " + mel->getName() + " (Slot 1 VST3) on " + t->getName());
    }
    else if (onStatusMessage)
    {
        onStatusMessage (err.isNotEmpty() ? err : "Could not open Melodyne.");
    }
}

void TimelineView::toggleTempoTrack()
{
    showTempoTrack = ! showTempoTrack;
    tempoBtn.setColour (juce::TextButton::buttonColourId,
                        showTempoTrack ? juce::Colour (0xff4e89c9).darker (0.18f) : TabLogicTheme::kPanelBg);
    commitTempoBpmEdit (false);
    repaint();
}

float TimelineView::bpmToTempoLaneY (double bpm) const noexcept
{
    const float top = getTempoLaneY() + 7.0f;
    const float h   = kTempoLaneH - 14.0f;
    const float norm = juce::jlimit (0.0f, 1.0f, static_cast<float> ((bpm - 50.0) / 160.0)); // 50 .. 210 BPM
    return top + (1.0f - norm) * h;
}

double TimelineView::tempoLaneYToBpm (float y) const noexcept
{
    const float top = getTempoLaneY() + 7.0f;
    const float h   = kTempoLaneH - 14.0f;
    const float norm = juce::jlimit (0.0f, 1.0f, 1.0f - (y - top) / juce::jmax (1.0f, h));
    return juce::jlimit (40.0, 240.0, std::round ((50.0 + static_cast<double> (norm) * 160.0) * 2.0) * 0.5);
}

void TimelineView::addTempoPointAtPlayhead (double bpmOverride)
{
    if (! showTempoTrack)
        toggleTempoTrack();

    const auto playPos = edit.getTransport().getPosition();
    double targetBeat = std::round (edit.tempoSequence.toBeats (playPos).inBeats());
    const double curBpm = bpmOverride > 0.0 ? bpmOverride : edit.tempoSequence.getBpmAt (playPos);

    // Avoid overwriting an existing node at the exact same beat: advance +4 beats (1 bar) if occupied
    const auto& tempos = edit.tempoSequence.getTempos();
    bool occupied = false;
    double maxBeat = 0.0;
    for (auto* ts : tempos)
    {
        if (std::abs (ts->getStartBeat().inBeats() - targetBeat) < 0.25) occupied = true;
        maxBeat = juce::jmax (maxBeat, ts->getStartBeat().inBeats());
    }
    if (occupied)
        targetBeat = std::floor (maxBeat / 4.0) * 4.0 + 4.0;

    if (auto inserted = edit.tempoSequence.insertTempo (te::BeatPosition::fromBeats (juce::jmax (0.0, targetBeat)),
                                                        juce::jlimit (40.0, 240.0, curBpm), 1.0f))
    {
        selectedTempoIdx = edit.tempoSequence.indexOfTempo (inserted.get());
        if (onStatusMessage)
            onStatusMessage ("Added Tempo point at Bar " + juce::String (static_cast<int> (targetBeat / 4.0) + 1)
                             + " (" + juce::String (curBpm, 1) + " BPM)");
    }
    repaint();
}

int TimelineView::findTempoNodeAt (juce::Point<float> pos, float gridX, float gridW) const
{
    if (! showTempoTrack) return -1;
    const float ty = getTempoLaneY();
    if (pos.x < gridX - 6.0f || pos.y < ty || pos.y >= ty + kTempoLaneH)
        return -1;

    const auto& tempos = edit.tempoSequence.getTempos();
    for (int i = tempos.size(); --i >= 0;)
    {
        const float nx = timeToX (tempos[i]->getStartTime().inSeconds(), gridX, gridW);
        const float ny = bpmToTempoLaneY (tempos[i]->getBpm());
        if (pos.getDistanceFrom ({ nx, ny }) <= 10.5f)
            return i;
    }
    return -1;
}

void TimelineView::beginEditTempoNodeBpm (int tempoIdx)
{
    commitTempoBpmEdit (false);
    auto* ts = edit.tempoSequence.getTempo (tempoIdx);
    if (ts == nullptr || ! showTempoTrack) return;

    editingTempoIdx = tempoIdx;
    selectedTempoIdx = tempoIdx;
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);
    const float nx = juce::jlimit (gridX + 2.0f, gridX + gridW - 64.0f, timeToX (ts->getStartTime().inSeconds(), gridX, gridW));
    const float ny = juce::jlimit (getTempoLaneY() + 2.0f, getTempoLaneY() + kTempoLaneH - 22.0f, bpmToTempoLaneY (ts->getBpm()) - 10.0f);

    tempoBpmEditor = std::make_unique<juce::TextEditor>();
    tempoBpmEditor->setFont (TabLogicTheme::lcdFont (10.5f));
    tempoBpmEditor->setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg.darker (0.28f));
    tempoBpmEditor->setColour (juce::TextEditor::textColourId, juce::Colour (0xff7ac4ff));
    tempoBpmEditor->setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff4e89c9));
    tempoBpmEditor->setColour (juce::TextEditor::focusedOutlineColourId, TabLogicTheme::kAmberTape);
    tempoBpmEditor->setInputRestrictions (6, "0123456789.");
    tempoBpmEditor->setText (juce::String (ts->getBpm(), 1), false);
    tempoBpmEditor->selectAll();
    tempoBpmEditor->setBounds (static_cast<int> (nx), static_cast<int> (ny), 62, 20);

    tempoBpmEditor->onReturnKey = [this] { commitTempoBpmEdit (true); };
    tempoBpmEditor->onEscapeKey = [this] { commitTempoBpmEdit (false); };
    tempoBpmEditor->onFocusLost = [this] { commitTempoBpmEdit (true); };

    addAndMakeVisible (*tempoBpmEditor);
    tempoBpmEditor->grabKeyboardFocus();
}

void TimelineView::commitTempoBpmEdit (bool applyChange)
{
    if (tempoBpmEditor == nullptr) return;
    const int idx = editingTempoIdx;
    const double val = tempoBpmEditor->getText().getDoubleValue();
    editingTempoIdx = -1;

    tempoBpmEditor->onReturnKey = nullptr;
    tempoBpmEditor->onEscapeKey = nullptr;
    tempoBpmEditor->onFocusLost = nullptr;
    tempoBpmEditor.reset();

    if (applyChange && idx >= 0 && val >= 40.0 && val <= 240.0)
    {
        if (auto* ts = edit.tempoSequence.getTempo (idx))
            ts->setBpm (val);
    }
    repaint();
}

void TimelineView::showTempoContextMenu (int tempoIdx, double clickedSec, double clickedBpm)
{
    juce::PopupMenu m;
    auto* ts = (tempoIdx >= 0) ? edit.tempoSequence.getTempo (tempoIdx) : nullptr;

    if (ts != nullptr)
    {
        const int bar = static_cast<int> (std::floor (ts->getStartBeat().inBeats() / 4.0)) + 1;
        const bool isRamp = (ts->getCurve() < 0.5f);
        m.addSectionHeader ("TEMPO POINT  (Bar " + juce::String (bar) + "  |  " + juce::String (ts->getBpm(), 1) + " BPM)");
        m.addItem (1, "Type Exact BPM...   (Double-Click)");
        m.addSeparator();
        m.addItem (2, "Step Change (Instant)",              true, ! isRamp);
        m.addItem (3, "Smooth Ramp (Accelerando / Ritard)", true, isRamp);
        m.addSeparator();
        m.addItem (4, "+2 BPM  (Subtle Chorus Lift)");
        m.addItem (5, "+5 BPM");
        m.addItem (6, "-5 BPM");
        m.addItem (7, "Half Tempo  (0.5x)");
        m.addItem (8, "Double Tempo  (2.0x)");
        if (tempoIdx > 0)
        {
            m.addSeparator();
            m.addItem (9, "Delete Tempo Point   Backspace");
        }
    }
    else
    {
        const double beat = std::round (edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (clickedSec)).inBeats());
        const int bar = static_cast<int> (std::floor (beat / 4.0)) + 1;
        m.addSectionHeader ("GLOBAL TEMPO TRACK");
        m.addItem (20, "Add Tempo Change at Bar " + juce::String (bar) + " (" + juce::String (clickedBpm, 1) + " BPM)");
        m.addItem (21, "Add +4 BPM Lift at Bar " + juce::String (bar));
        m.addItem (22, "Add Smooth Ramp to " + juce::String (clickedBpm, 1) + " BPM at Bar " + juce::String (bar));
        if (edit.tempoSequence.getNumTempos() > 1)
        {
            m.addSeparator();
            m.addItem (23, "Reset to Single Constant Tempo");
        }
    }

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, tempoIdx, clickedSec, clickedBpm] (int id)
    {
        if (safeThis == nullptr || id == 0) return;
        auto* node = (tempoIdx >= 0) ? safeThis->edit.tempoSequence.getTempo (tempoIdx) : nullptr;

        switch (id)
        {
            case 1: safeThis->beginEditTempoNodeBpm (tempoIdx); break;
            case 2: if (node) node->setCurve (1.0f); break;
            case 3: if (node) node->setCurve (0.0f); break;
            case 4: if (node) node->setBpm (juce::jlimit (40.0, 240.0, node->getBpm() + 2.0)); break;
            case 5: if (node) node->setBpm (juce::jlimit (40.0, 240.0, node->getBpm() + 5.0)); break;
            case 6: if (node) node->setBpm (juce::jlimit (40.0, 240.0, node->getBpm() - 5.0)); break;
            case 7: if (node) node->setBpm (juce::jlimit (40.0, 240.0, node->getBpm() * 0.5)); break;
            case 8: if (node) node->setBpm (juce::jlimit (40.0, 240.0, node->getBpm() * 2.0)); break;
            case 9:
                if (tempoIdx > 0)
                {
                    safeThis->edit.tempoSequence.removeTempo (tempoIdx, false);
                    safeThis->selectedTempoIdx = -1;
                }
                break;
            case 20:
            case 21:
            case 22:
            {
                const double beat = std::round (safeThis->edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (clickedSec)).inBeats());
                const double curBpm = safeThis->edit.tempoSequence.getBpmAt (te::TimePosition::fromSeconds (clickedSec));
                const double newBpm = (id == 21) ? juce::jlimit (40.0, 240.0, curBpm + 4.0) : clickedBpm;
                if (id == 22)
                {
                    const int prevIdx = safeThis->edit.tempoSequence.indexOfTempoAt (te::TimePosition::fromSeconds (clickedSec));
                    if (auto* prev = safeThis->edit.tempoSequence.getTempo (prevIdx))
                        prev->setCurve (0.0f); // smooth ramp into new node!
                }
                safeThis->edit.tempoSequence.insertTempo (te::BeatPosition::fromBeats (juce::jmax (0.0, beat)), newBpm, 1.0f);
                break;
            }
            case 23:
                while (safeThis->edit.tempoSequence.getNumTempos() > 1)
                    safeThis->edit.tempoSequence.removeTempo (safeThis->edit.tempoSequence.getNumTempos() - 1, false);
                safeThis->selectedTempoIdx = -1;
                break;
            default: break;
        }
        safeThis->repaint();
    });
}

te::WaveAudioClip* TimelineView::getExpandedTakeClip (const te::AudioTrack& track) const
{
    for (auto* c : track.getClips())
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
            if (wc->hasAnyTakes() && wc->getNumTakes (false) > 1 && TabLogicAudioRecording::isTakeFolderExpanded (*wc))
                return wc;
    return nullptr;
}

te::WaveAudioClip* TimelineView::findTakeFolderClipOnTrack (const te::AudioTrack& track) const
{
    for (auto* c : track.getClips())
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
            if (wc->hasAnyTakes() && wc->getNumTakes (false) > 1)
                return wc;
    return nullptr;
}

void TimelineView::toggleSignatureTrack()
{
    showSigTrack = ! showSigTrack;
    repaint();
}

void TimelineView::addTimeSigAtPlayhead (int numerator, int denominator)
{
    if (! showSigTrack)
        showSigTrack = true;
    const auto pos = edit.getTransport().getPosition();
    const double curBeats = std::floor (edit.tempoSequence.toBeats (pos).inBeats() / 4.0) * 4.0;
    const auto beatPos = te::BeatPosition::fromBeats (juce::jmax (0.0, curBeats));
    if (auto ts = edit.tempoSequence.insertTimeSig (beatPos))
    {
        ts->numerator = juce::jlimit (1, 16, numerator);
        ts->denominator = juce::jlimit (2, 16, denominator);
        if (onStatusMessage)
            onStatusMessage ("Set Time Signature " + juce::String (numerator) + "/" + juce::String (denominator)
                             + " at Bar " + juce::String (static_cast<int> (curBeats / 4.0) + 1));
    }
    repaint();
}

void TimelineView::showSignatureContextMenu (double beatPos, int existingSigIdx)
{
    juce::PopupMenu m;
    m.addSectionHeader ("GLOBAL TIME SIGNATURE");
    struct SigOpt { int id; const char* lbl; int n; int d; };
    static constexpr SigOpt kOpts[] = {
        { 1, "4/4  (Common Time)",      4, 4 },
        { 2, "3/4  (Waltz)",            3, 4 },
        { 3, "6/8  (Worship Compound)", 6, 8 },
        { 4, "2/4  (Turnaround Bar)",   2, 4 },
        { 5, "5/4  (Odd Meter)",        5, 4 },
        { 6, "7/8  (Progressive)",      7, 8 },
        { 7, "12/8 (Slow Ballad)",     12, 8 }
    };
    for (const auto& o : kOpts)
        m.addItem (o.id, o.lbl);

    if (existingSigIdx > 0 && existingSigIdx < edit.tempoSequence.getNumTimeSigs())
    {
        m.addSeparator();
        m.addItem (99, "Delete This Time Signature Change");
    }

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, beatPos, existingSigIdx] (int id)
    {
        if (safeThis == nullptr || id == 0) return;
        if (id == 99 && existingSigIdx > 0 && existingSigIdx < safeThis->edit.tempoSequence.getNumTimeSigs())
        {
            safeThis->edit.tempoSequence.removeTimeSig (existingSigIdx);
            safeThis->repaint();
            return;
        }
        for (const auto& o : kOpts)
        {
            if (o.id == id)
            {
                if (existingSigIdx >= 0 && existingSigIdx < safeThis->edit.tempoSequence.getNumTimeSigs())
                {
                    if (auto* ts = safeThis->edit.tempoSequence.getTimeSig (existingSigIdx))
                    {
                        ts->numerator = o.n;
                        ts->denominator = o.d;
                    }
                }
                else
                {
                    const double barBeat = std::floor (juce::jmax (0.0, beatPos) / 4.0) * 4.0;
                    if (auto ts = safeThis->edit.tempoSequence.insertTimeSig (te::BeatPosition::fromBeats (barBeat)))
                    {
                        ts->numerator = o.n;
                        ts->denominator = o.d;
                    }
                }
                if (safeThis->onStatusMessage)
                    safeThis->onStatusMessage ("Time Signature: " + juce::String (o.n) + "/" + juce::String (o.d));
                safeThis->repaint();
                return;
            }
        }
    });
}

bool TimelineView::isFirstMemberOfStack (const te::AudioTrack& track) const
{
    const int busIdx = ProsodySummingStacks::getMemberStackBusIndex (track);
    if (busIdx < 0) return false;
    for (auto* tr : TrackSendsState::getMusicalTracks (edit))
        if (tr != nullptr && ProsodySummingStacks::getMemberStackBusIndex (*tr) == busIdx)
            return tr == &track;
    return false;
}

float TimelineView::getTrackStackHeaderH (const te::AudioTrack& track) const
{
    return isFirstMemberOfStack (track) ? kStackHdrH : 0.0f;
}

float TimelineView::getTrackRowHeight (const te::AudioTrack& track) const
{
    const int busIdx = ProsodySummingStacks::getMemberStackBusIndex (track);
    if (busIdx >= 0)
    {
        auto* bus = ProsodySummingStacks::findStackBusTrack (edit, busIdx);
        const bool collapsed = (bus != nullptr && ! ProsodySummingStacks::isStackExpanded (*bus));
        const bool first = isFirstMemberOfStack (track);
        if (collapsed)
            return first ? kStackHdrH : 0.0f;
        const float baseH = trackHeight + (showAutomation ? 22.0f : 0.0f);
        float h = (first ? kStackHdrH : 0.0f) + baseH;
        if (auto* wc = getExpandedTakeClip (track))
            h += static_cast<float> (wc->getNumTakes (false)) * kTakeLaneH;
        return h;
    }

    const float baseH = trackHeight + (showAutomation ? 22.0f : 0.0f);
    if (auto* wc = getExpandedTakeClip (track))
        return baseH + static_cast<float> (wc->getNumTakes (false)) * kTakeLaneH;
    return baseH;
}

float TimelineView::getMaxScrollY() const
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    float totalH = 0.0f;
    for (auto* t : tracks)
        totalH += getTrackRowHeight (*t);
    const float viewH = juce::jmax (60.0f, static_cast<float> (getHeight()) - getTracksY());
    return juce::jmax (0.0f, totalH - viewH + 16.0f);
}

void TimelineView::setScrollY (float y)
{
    scrollY = juce::jlimit (0.0f, getMaxScrollY(), y);
    repaint();
}

float TimelineView::getTrackRowY (int trackIdx, const juce::Array<te::AudioTrack*>& tracks) const
{
    float y = getTracksY() - scrollY;
    for (int i = 0; i < trackIdx && i < tracks.size(); ++i)
        y += getTrackRowHeight (*tracks[i]);
    return y;
}

int TimelineView::trackIndexAtY (float y, const juce::Array<te::AudioTrack*>& tracks) const
{
    if (y < getTracksY()) return -1;
    float curY = getTracksY() - scrollY;
    for (int i = 0; i < tracks.size(); ++i)
    {
        const float h = getTrackRowHeight (*tracks[i]);
        if (y >= curY && y < curY + h)
            return i;
        curY += h;
    }
    return -1;
}

const std::vector<double>& TimelineView::getTransientsForFile (const juce::File& file)
{
    static const std::vector<double> kEmpty;
    if (! file.existsAsFile())
        return kEmpty;
    const auto key = file.getFullPathName();
    if (auto it = transientsCache.find (key); it != transientsCache.end())
        return it->second;
    auto detected = TabLogicFlexWarp::detectTransients (file, waveformFormatMgr, 0.58f);
    auto [it, ins] = transientsCache.emplace (key, std::move (detected));
    return it->second;
}

int TimelineView::findWarpMarkerAt (te::WaveAudioClip& wc, juce::Point<float> pos, float gridX, float gridW) const
{
    if (! showFlexView || ! wc.getWarpTime())
        return -1;
    const double startS = wc.getPosition().getStart().inSeconds();
    const auto& markers = wc.getWarpTimeManager().getMarkers();
    for (int i = 1; i < markers.size() - 1; ++i)
    {
        const float mx = timeToX (startS + markers[i]->warpTime.inSeconds(), gridX, gridW);
        if (std::abs (pos.x - mx) <= 9.0f)
            return i;
    }
    return -1;
}

bool TimelineView::importLogicProjectOrFolder (const juce::File& dir, juce::String* outSummary)
{
    auto res = LogicProjectImporter::importIntoEdit (edit, dir, waveformFormatMgr, true);
    if (outSummary != nullptr)
        *outSummary = res.summary;
    if (onStatusMessage && res.summary.isNotEmpty())
        onStatusMessage (res.summary);
    if (res.ok)
    {
        waveformPeaksCache.clear();
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (0.0));
        setScrollSeconds (0.0);
        if (onMixChanged) onMixChanged();
        repaint();
    }
    return res.ok;
}

void TimelineView::showTakeFolderMenu (te::WaveAudioClip& wc, int trackIdx)
{
    juce::PopupMenu m;
    const int numBase = wc.getNumTakes (false);
    const int curTake = wc.getCurrentTake();
    const bool expanded = TabLogicAudioRecording::isTakeFolderExpanded (wc);

    m.addSectionHeader ("LOGIC TAKE FOLDER  (" + juce::String (numBase) + " TAKES)");
    m.addItem (1, expanded ? "v  Hide Take Lanes" : ">  Show All Takes  (Quick-Swipe Comp)");
    m.addSeparator();
    m.addSectionHeader ("TAKES");
    for (int i = 0; i < numBase; ++i)
        m.addItem (100 + i, "Take " + juce::String (i + 1), true, curTake == i);

    const auto& cm = wc.getCompManager();
    m.addSeparator();
    m.addSectionHeader ("COMPS  (QUICK-SWIPE MIX)");
    for (int c = 0; c < cm.getNumComps(); ++c)
    {
        const juce::String compLetter = juce::String::charToString (static_cast<juce::juce_wchar> ('A' + (c % 26)));
        m.addItem (200 + c, "Comp " + compLetter + "  (Quick-Swipe Mix)", true, curTake == (numBase + c));
    }
    if (cm.isCurrentTakeComp())
        m.addItem (5, "Duplicate Active Comp");
    m.addItem (4, "New Comp...");

    m.addSeparator();
    m.addSectionHeader ("FLATTEN & EXPORT");
    m.addItem (2, "Flatten and Merge  (Bounce Down to Single WAV)");
    m.addItem (3, "Unpack Take Folder to New Tracks  (Play Together)");

    juce::Component::SafePointer<TimelineView> safeThis (this);
    auto safeClip = te::WaveAudioClip::Ptr (&wc);
    m.showMenuAsync (juce::PopupMenu::Options().withMinimumWidth (250), [safeThis, safeClip, trackIdx, numBase] (int id)
    {
        if (safeThis == nullptr || safeClip == nullptr || id == 0) return;
        if (id == 1)
        {
            TabLogicAudioRecording::setTakeFolderExpanded (*safeClip, ! TabLogicAudioRecording::isTakeFolderExpanded (*safeClip));
        }
        else if (id == 4)
        {
            TabLogicAudioRecording::createNewCompFromActive (*safeClip);
            if (safeThis->onStatusMessage)
                safeThis->onStatusMessage ("Created new Comp - drag across any take lane below to Quick-Swipe phrases!");
        }
        else if (id == 5)
        {
            TabLogicAudioRecording::duplicateCurrentComp (*safeClip);
            if (safeThis->onStatusMessage)
                safeThis->onStatusMessage ("Duplicated active Comp so you can try alternate takes safely!");
        }
        else if (id == 2)
        {
            juce::String msg;
            if (TabLogicAudioRecording::flattenAndBounceTakeFolder (*safeClip, &msg))
            {
                safeThis->waveformPeaksCache.clear();
                if (safeThis->onMixChanged) safeThis->onMixChanged();
                if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
            }
        }
        else if (id == 3)
        {
            safeClip->unpackTakes (true);
            if (safeThis->onMixChanged) safeThis->onMixChanged();
        }
        else if (id >= 100 && id < 100 + numBase)
        {
            safeClip->setCurrentTake (id - 100);
        }
        else if (id >= 200)
        {
            safeClip->setCurrentTake (numBase + (id - 200));
        }
        juce::ignoreUnused (trackIdx);
        safeThis->repaint();
    });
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

int TimelineView::findMarkerAt (juce::Point<float> pos, float gridX, float gridW, MarkerHitZone* outZone) const
{
    if (outZone != nullptr) *outZone = MarkerHitZone::None;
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
        if (pos.x >= mx1 - 5.0f && pos.x <= rightEdge + 6.0f)
        {
            if (outZone != nullptr)
            {
                const float gripW = juce::jlimit (10.0f, 15.0f, (rightEdge - mx1) * 0.28f);
                if (pos.x >= rightEdge - gripW)
                    *outZone = MarkerHitZone::RightEdge;
                else if (pos.x <= mx1 + gripW)
                    *outZone = MarkerHitZone::LeftEdge;
                else
                    *outZone = MarkerHitZone::Body;
            }
            return i;
        }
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
        juce::PopupMenu lenMenu;
        static constexpr int kLens[5] = { 2, 4, 8, 12, 16 };
        const int curLen = ArrangementMarkers::getSectionEndBar (markers, markerIdx, 4) - mk.bar;
        for (int li = 0; li < 5; ++li)
            lenMenu.addItem (250 + li, juce::String (kLens[li]) + " Bars", true, curLen == kLens[li]);
        m.addSubMenu ("Section Length", lenMenu);

        m.addItem (2, "Loop This Section (Set Cycle)   Opt+Click");
        m.addItem (3, "Add Marker After Section (Bar " + juce::String (ArrangementMarkers::getSectionEndBar (markers, markerIdx, 4)) + ")");
        m.addSeparator();
        m.addItem (5, "Duplicate Section (All Tracks & Push Later)");
        m.addItem (6, "Delete Section & Ripple-Close Gap (All Tracks)");
        m.addSeparator();
        m.addItem (4, "Delete Marker Only   Backspace");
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
        else if (id == 5)
        {
            juce::String msg;
            if (ProsodyArrangementOps::duplicateSection (safeThis->edit, markerIdx, &msg))
            {
                if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
                if (safeThis->onMixChanged) safeThis->onMixChanged();
                safeThis->repaint();
            }
        }
        else if (id == 6)
        {
            juce::String msg;
            if (ProsodyArrangementOps::deleteSectionAndRipple (safeThis->edit, markerIdx, &msg))
            {
                safeThis->selectedMarkerIdx = -1;
                if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
                if (safeThis->onMixChanged) safeThis->onMixChanged();
                safeThis->repaint();
            }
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
        else if (id >= 250 && id < 255)
        {
            static constexpr int kLens[5] = { 2, 4, 8, 12, 16 };
            ArrangementMarkers::resizeMarkerLength (safeThis->edit, markerIdx, kLens[id - 250]);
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

bool TimelineView::applyGridToolAt (GridTool tool, const juce::MouseEvent& e, float gridX, float gridW, float /*tracksY*/)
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
            const double splitSec = (snapToGrid && ! e.mods.isCommandDown())
                                        ? (std::round (clickSec / secPerBeat) * secPerBeat)
                                        : juce::jmax (0.0, clickSec);
            const auto splitPos = te::TimePosition::fromSeconds (splitSec);
            if (clip->getPosition().getStart() < splitPos && clip->getPosition().getEnd() > splitPos)
            {
                if (auto* tr = dynamic_cast<te::AudioTrack*> (clip->getTrack()))
                {
                    tr->splitClip (*clip, splitPos);
                    ProsodyTrackGroups::propagateSplitAtTime (edit, *tr, splitPos);
                    ProsodyAutoCrossfade::applyMicroFadesOnTrack (*tr, 0.008);
                }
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
        if (clip != nullptr)
        {
            selectedClip = clip;
            draggedClip = clip;
            const double midSec = (clip->getPosition().getStart().inSeconds() + clip->getPosition().getEnd().inSeconds()) * 0.5;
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
        const int ti = trackIndexAtY (e.position.y, tracks);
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

const TimelineView::WaveformCacheEntry& TimelineView::getWaveformData (const juce::File& file)
{
    static const WaveformCacheEntry kEmpty;
    if (! file.existsAsFile())
        return kEmpty;

    const auto key = file.getFullPathName();
    if (auto it = waveformPeaksCache.find (key); it != waveformPeaksCache.end())
        return it->second;

    WaveformCacheEntry entry;
    if (auto reader = std::unique_ptr<juce::AudioFormatReader> (waveformFormatMgr.createReaderFor (file)))
    {
        const int64_t totalSamples = reader->lengthInSamples;
        if (totalSamples > 0 && reader->sampleRate > 0.0)
        {
            entry.lengthSec = static_cast<double> (totalSamples) / reader->sampleRate;
            constexpr int kNumBins = 2048;
            entry.peak.assign (static_cast<size_t> (kNumBins), 0.0f);
            entry.rms.assign  (static_cast<size_t> (kNumBins), 0.0f);

            const int numCh = juce::jmin (2, static_cast<int> (reader->numChannels));
            constexpr int kBlockSize = 32768;
            juce::AudioBuffer<float> buf (numCh, kBlockSize);

            std::vector<double> sumSq (static_cast<size_t> (kNumBins), 0.0);
            std::vector<int64_t> counts (static_cast<size_t> (kNumBins), 0);

            // Scan the ENTIRE audio file cleanly (strided only on huge >10min files) so zero transients are ever dropped!
            const int sampleStride = (totalSamples > 24000000) ? 4 : 1;
            int64_t pos = 0;
            while (pos < totalSamples)
            {
                const int toRead = static_cast<int> (juce::jmin<int64_t> (kBlockSize, totalSamples - pos));
                if (! reader->read (&buf, 0, toRead, pos, true, numCh > 1))
                    break;

                const float* ch0 = buf.getReadPointer (0);
                const float* ch1 = (numCh > 1) ? buf.getReadPointer (1) : nullptr;
                for (int i = 0; i < toRead; i += sampleStride)
                {
                    const int b = juce::jlimit (0, kNumBins - 1,
                        static_cast<int> (((pos + i) * kNumBins) / totalSamples));
                    float v = std::abs (ch0[i]);
                    if (ch1 != nullptr) v = juce::jmax (v, std::abs (ch1[i]));
                    auto& pk = entry.peak[static_cast<size_t> (b)];
                    if (v > pk) pk = v;
                    sumSq[static_cast<size_t> (b)] += static_cast<double> (v) * static_cast<double> (v);
                    counts[static_cast<size_t> (b)]++;
                }
                pos += toRead;
            }

            for (int b = 0; b < kNumBins; ++b)
            {
                entry.peak[static_cast<size_t> (b)] = juce::jlimit (0.0f, 1.0f, entry.peak[static_cast<size_t> (b)]);
                if (counts[static_cast<size_t> (b)] > 0)
                    entry.rms[static_cast<size_t> (b)] = juce::jlimit (0.0f, 1.0f,
                        static_cast<float> (std::sqrt (sumSq[static_cast<size_t> (b)] / static_cast<double> (counts[static_cast<size_t> (b)]))));
            }
        }
    }

    auto [it, inserted] = waveformPeaksCache.emplace (key, std::move (entry));
    return it->second;
}

const std::vector<float>& TimelineView::getWaveformPeaks (const juce::File& file)
{
    return getWaveformData (file).peak;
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
        const auto playable = LogicProjectImporter::ensureTracktionPlayableFile (edit, file, waveformFormatMgr);
        double lenSec = 4.0;
        if (auto reader = std::unique_ptr<juce::AudioFormatReader> (waveformFormatMgr.createReaderFor (playable)))
            if (reader->sampleRate > 0.0 && reader->lengthInSamples > 0)
                lenSec = static_cast<double> (reader->lengthInSamples) / reader->sampleRate;

        te::ClipPosition pos {
            te::TimeRange (te::TimePosition::fromSeconds (clampedStart),
                           te::TimePosition::fromSeconds (clampedStart + juce::jmax (0.25, lenSec))),
            {}
        };
        auto clip = te::insertWaveClip (*track, file.getFileNameWithoutExtension(), playable, pos, te::DeleteExistingClips::no);
        if (clip != nullptr)
        {
            clip->setMuted (false);
            track->getOutput().setOutputToDefaultDevice (false);
            edit.getTransport().ensureContextAllocated();
            edit.restartPlayback();
            selectedClip = clip.get();
            getWaveformPeaks (playable);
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
    if (selectedClips.size() > 1)
    {
        std::vector<te::Clip*> src (selectedClips.begin(), selectedClips.end());
        double minS = 1e9, maxE = 0.0;
        for (auto* c : src)
        {
            minS = juce::jmin (minS, c->getPosition().getStart().inSeconds());
            maxE = juce::jmax (maxE, c->getPosition().getEnd().inSeconds());
        }
        const double span = juce::jmax (0.5, maxE - minS);
        selectedClips.clear();
        for (auto* c : src)
            if (auto* dup = duplicateClipOntoTrack (*c, c->getPosition().getStart().inSeconds() + span))
            {
                selectedClips.insert (dup);
                selectedClip = dup;
            }
        repaint();
        return ! selectedClips.empty();
    }
    if (selectedClip == nullptr)
        return false;
    auto* dup = duplicateClipOntoTrack (*selectedClip, selectedClip->getPosition().getEnd().inSeconds());
    if (dup != nullptr)
    {
        selectedClip = dup;
        selectedClips = { dup };
    }
    repaint();
    return dup != nullptr;
}

bool TimelineView::deleteSelectedClip()
{
    if (selectedClips.size() > 1)
    {
        std::vector<te::Clip*> victims (selectedClips.begin(), selectedClips.end());
        const int cnt = static_cast<int> (victims.size());
        selectedClips.clear();
        selectedClip = nullptr;
        draggedClip = nullptr;
        for (auto* v : victims)
            v->removeFromParent();
        if (onClipSelected) onClipSelected (nullptr);
        if (onMixChanged) onMixChanged();
        if (onStatusMessage) onStatusMessage ("Deleted " + juce::String (cnt) + " selected regions");
        repaint();
        return true;
    }
    if (selectedClip == nullptr)
        return false;
    auto* victim = selectedClip;
    const auto clipName = victim->getName();
    selectedClip = nullptr;
    selectedClips.erase (victim);
    if (draggedClip == victim) draggedClip = nullptr;
    victim->removeFromParent();
    if (onClipSelected) onClipSelected (nullptr);
    if (onMixChanged) onMixChanged();
    if (onStatusMessage) onStatusMessage ("Deleted region '" + clipName + "'");
    repaint();
    return true;
}

int TimelineView::selectRegionBox (double startSec, double endSec, int firstTrackIdx, int lastTrackIdx)
{
    selectedClips.clear();
    selectedTrackIndices.clear();
    selectedClip = nullptr;

    auto tracks = TrackSendsState::getMusicalTracks (edit);
    const int t0 = juce::jlimit (0, juce::jmax (0, tracks.size() - 1), juce::jmin (firstTrackIdx, lastTrackIdx));
    const int t1 = juce::jlimit (0, juce::jmax (0, tracks.size() - 1), juce::jmax (firstTrackIdx, lastTrackIdx));
    const double s0 = juce::jmin (startSec, endSec);
    const double s1 = juce::jmax (startSec, endSec);

    for (int ti = t0; ti <= t1 && ti < tracks.size(); ++ti)
    {
        selectedTrackIndices.insert (ti);
        for (auto* c : tracks[ti]->getClips())
        {
            const double cs = c->getPosition().getStart().inSeconds();
            const double ce = c->getPosition().getEnd().inSeconds();
            if (ce >= s0 && cs <= s1)
            {
                selectedClips.insert (c);
                if (selectedClip == nullptr) selectedClip = c;
            }
        }
    }
    if (onClipSelected) onClipSelected (selectedClip);
    repaint();
    return static_cast<int> (selectedClips.size());
}

te::MidiClip* TimelineView::createMidiRegionAtTime (int trackIdx, double startSec, double lengthBars)
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (trackIdx < 0 || trackIdx >= tracks.size())
        return nullptr;

    auto* track = tracks[trackIdx];
    const double secPerBar = 4.0 * (60.0 / getBpm());
    const double snappedStart = snapToGrid
                                    ? juce::jmax (0.0, std::floor (startSec / secPerBar) * secPerBar)
                                    : juce::jmax (0.0, startSec);
    const double lenSec = juce::jmax (secPerBar * 0.25, lengthBars * secPerBar);

    te::TimeRange r (te::TimePosition::fromSeconds (snappedStart),
                     te::TimePosition::fromSeconds (snappedStart + lenSec));
    if (auto mc = track->insertMIDIClip (track->getName() + " MIDI", r, nullptr))
    {
        selectedClip = mc.get();
        setSelectedTrackIndex (trackIdx);
        if (onTrackSelected) onTrackSelected (trackIdx);
        if (onClipSelected)  onClipSelected (selectedClip);
        if (onMixChanged)    onMixChanged();
        if (onStatusMessage)
            onStatusMessage ("Created " + juce::String (lengthBars, lengthBars == std::floor (lengthBars) ? 0 : 1)
                             + "-bar MIDI region on '" + track->getName() + "'");
        repaint();
        return mc.get();
    }
    return nullptr;
}

void TimelineView::pushLiveRecordPeak (float peak01) noexcept
{
    const float clamped = juce::jlimit (0.0f, 1.0f, peak01);
    float cur = pendingLiveRecPeak.load (std::memory_order_relaxed);
    while (clamped > cur && ! pendingLiveRecPeak.compare_exchange_weak (cur, clamped, std::memory_order_relaxed))
    {}
}

void TimelineView::pushLiveMidiEvent (int midiNote, bool isNoteOn, int velocity)
{
    if (! edit.getTransport().isRecording())
        return;

    const double nowSec = edit.getTransport().getPosition().inSeconds();
    if (isNoteOn && velocity > 0)
    {
        // Close any stale open bar of the same pitch first
        for (auto& n : liveRecordMidiNotes)
            if (n.note == midiNote && n.endSec < 0.0)
                n.endSec = juce::jmax (n.startSec + 0.04, nowSec);

        liveRecordMidiNotes.push_back ({ midiNote, juce::jlimit (1, 127, velocity), nowSec, -1.0 });
        if (liveRecordMidiNotes.size() > 512)
            liveRecordMidiNotes.erase (liveRecordMidiNotes.begin());
    }
    else
    {
        for (auto it = liveRecordMidiNotes.rbegin(); it != liveRecordMidiNotes.rend(); ++it)
        {
            if (it->note == midiNote && it->endSec < 0.0)
            {
                it->endSec = juce::jmax (it->startSec + 0.04, nowSec);
                break;
            }
        }
    }
}

void TimelineView::showEmptyGridContextMenu (int trackIdx, double clickSec)
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (trackIdx < 0 || trackIdx >= tracks.size())
        return;

    auto* tr = tracks[trackIdx];
    const bool isAudio = TabLogicPluginSlots::isAudioTrack (*tr);
    const double secPerBar = 4.0 * (60.0 / getBpm());
    const int clickedBar = juce::jmax (1, static_cast<int> (std::floor (clickSec / secPerBar)) + 1);
    const auto loopRange = edit.getTransport().getLoopRange();
    const bool hasCycle = (edit.getTransport().looping.get() && loopRange.getLength().inSeconds() > 0.2);

    juce::PopupMenu m;
    m.addSectionHeader (tr->getName().toUpperCase() + "  (BAR " + juce::String (clickedBar) + ")");

    if (! isAudio)
    {
        m.addItem (1, "Create MIDI Region (1 Bar)   Double-Click");
        m.addItem (2, "Create MIDI Region (4 Bars)");
        m.addItem (3, "Create MIDI Region (8 Bars)");
        if (hasCycle)
            m.addItem (4, "Create MIDI Region (Cycle Range)");
        m.addSeparator();
    }
    else
    {
        m.addItem (10, "Import Audio File Here...");
        m.addItem (11, "Audio Input Source (Clarett / Behringer)...");
        m.addSeparator();
        m.addItem (12, "Pack Overlapping Recordings into Take Folder");
        m.addItem (13, "Layer Overlapping Recordings to Parallel Tracks");
        m.addSeparator();
    }

    m.addItem (20, "Add Arrangement Marker at Bar " + juce::String (clickedBar));
    m.addItem (21, "Add Tempo Change Here");
    m.addSeparator();
    m.addItem (22, "New Track...   Cmd+N");

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, trackIdx, clickSec, clickedBar, secPerBar] (int id)
    {
        if (safeThis == nullptr || id <= 0) return;
        auto trs = TrackSendsState::getMusicalTracks (safeThis->edit);
        if (trackIdx < 0 || trackIdx >= trs.size()) return;
        auto* t = trs[trackIdx];

        if (id == 1)      safeThis->createMidiRegionAtTime (trackIdx, clickSec, 1.0);
        else if (id == 2) safeThis->createMidiRegionAtTime (trackIdx, clickSec, 4.0);
        else if (id == 3) safeThis->createMidiRegionAtTime (trackIdx, clickSec, 8.0);
        else if (id == 4)
        {
            const auto lr = safeThis->edit.getTransport().getLoopRange();
            const double bars = juce::jmax (1.0, lr.getLength().inSeconds() / secPerBar);
            safeThis->createMidiRegionAtTime (trackIdx, lr.getStart().inSeconds(), bars);
        }
        else if (id == 10 && safeThis->onImportAudioAtPosition)
        {
            safeThis->onImportAudioAtPosition (trackIdx, std::floor (clickSec / secPerBar) * secPerBar);
        }
        else if (id == 11)
        {
            TabLogicPluginSlots::showAudioInputMenu (safeThis.getComponent(), safeThis->edit, *t, [safeThis]
            {
                if (safeThis == nullptr) return;
                if (safeThis->onMixChanged) safeThis->onMixChanged();
                safeThis->repaint();
            });
        }
        else if (id == 12)
        {
            if (auto* tf = TabLogicAudioRecording::packOverlappingClipsIntoTakes (*t))
            {
                safeThis->selectedClip = tf;
                if (safeThis->onStatusMessage)
                    safeThis->onStatusMessage ("Packed recordings into Logic Take Folder (" + juce::String (tf->getNumTakes (false)) + " takes)");
            }
            else if (safeThis->onStatusMessage)
                safeThis->onStatusMessage ("No overlapping audio recordings on '" + t->getName() + "' to pack yet.");
            safeThis->repaint();
        }
        else if (id == 13)
        {
            const int layered = TabLogicAudioRecording::layerOverlappingClipsToNewTracks (safeThis->edit, *t);
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            if (safeThis->onStatusMessage)
                safeThis->onStatusMessage (layered > 0 ? ("Layered " + juce::String (layered) + " overlapping take(s) onto parallel tracks!")
                                                       : "No overlapping audio recordings on '" + t->getName() + "' to layer.");
            safeThis->repaint();
        }
        else if (id == 20)
        {
            ArrangementMarkers::addMarkerAtBar (safeThis->edit, clickedBar);
            safeThis->repaint();
        }
        else if (id == 21)
        {
            safeThis->edit.getTransport().setPosition (te::TimePosition::fromSeconds (clickSec));
            safeThis->addTempoPointAtPlayhead();
        }
        else if (id == 22 && safeThis->onAddTrack)
        {
            safeThis->onAddTrack();
        }
    });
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
    m.addSectionHeader ("CYCLE / AUTO-PUNCH RANGE");
    m.addItem (1, transport.looping.get() ? "Disable Cycle   C" : "Enable Cycle   C");
    m.addItem (7, edit.recordingPunchInOut.get() ? "Disable Auto-Punch Recording" : "Enable Auto-Punch Recording (In/Out)",
               true, edit.recordingPunchInOut.get());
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
            case 7:
                safeThis->edit.recordingPunchInOut = ! safeThis->edit.recordingPunchInOut.get();
                break;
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
        const juce::File jf (f);
        if (LogicProjectImporter::isLogicBundleOrStemsFolder (jf))
            return true;
        const auto ext = jf.getFileExtension().toLowerCase();
        if (isSupportedAudioExt (ext) || isSupportedMidiExt (ext))
            return true;
    }
    return false;
}

void TimelineView::fileDragMove (const juce::StringArray&, int x, int y)
{
    const float gridX   = kHeaderW;
    const float gridW   = juce::jmax (10.0f, static_cast<float> (getWidth()) - kHeaderW - 4.0f);
    auto tracks = TrackSendsState::getMusicalTracks (edit);

    isFileDragActive = true;
    const int ti = trackIndexAtY (static_cast<float> (y), tracks);
    fileDragTrackIdx = juce::jlimit (0, juce::jmax (0, tracks.size() - 1), ti >= 0 ? ti : 0);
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
        const juce::File jf (path);
        if (LogicProjectImporter::isLogicBundleOrStemsFolder (jf))
        {
            importLogicProjectOrFolder (jf);
            continue;
        }
        if (importMediaFile (jf, targetTrack, dropSec))
            dropSec += 4.0 * (60.0 / getBpm());
    }
    setSelectedTrackIndex (targetTrack);
    if (onTrackSelected) onTrackSelected (targetTrack);
    repaint();
}

void TimelineView::setTrackAutomationTarget (int trackIdx, const juce::String& targetKey, const juce::String& label)
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (trackIdx < 0 || trackIdx >= tracks.size()) return;
    tracks[trackIdx]->state.setProperty ("autoTargetKey", targetKey, nullptr);
    tracks[trackIdx]->state.setProperty ("autoTargetLabel", label, nullptr);
    repaint();
}

void TimelineView::setTrackAutomationWriteMode (int trackIdx, int mode)
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (trackIdx < 0 || trackIdx >= tracks.size()) return;
    const int clamped = juce::jlimit (0, 2, mode);
    tracks[trackIdx]->state.setProperty ("autoWriteMode", clamped, nullptr);
    edit.getAutomationRecordManager().setReadingAutomation (true);
    edit.getAutomationRecordManager().setWritingAutomation (clamped > 0);
    repaint();
}

int TimelineView::getAutoWriteModeForTrack (const te::AudioTrack& track) const
{
    return juce::jlimit (0, 2, static_cast<int> (track.state.getProperty ("autoWriteMode", 0)));
}

juce::String TimelineView::getAutoTargetLabelForTrack (const te::AudioTrack& track) const
{
    const auto saved = track.state.getProperty ("autoTargetLabel").toString();
    if (saved.isNotEmpty()) return saved;
    return autoParam == AutomationParam::Volume ? "Volume" : "Pan";
}

te::AutomatableParameter* TimelineView::getAutoParamForTrack (te::AudioTrack& track) const
{
    const auto key = track.state.getProperty ("autoTargetKey").toString();
    if (key.isEmpty() || key == "vol")
    {
        if (auto* vp = track.getVolumePlugin())
            return (key == "vol" || autoParam == AutomationParam::Volume) ? vp->volParam.get() : vp->panParam.get();
        return nullptr;
    }
    if (key == "pan")
    {
        if (auto* vp = track.getVolumePlugin()) return vp->panParam.get();
        return nullptr;
    }
    if (key.startsWith ("send:"))
    {
        const int busIdx = key.fromFirstOccurrenceOf ("send:", false, false).getIntValue();
        for (auto* p : track.pluginList)
            if (auto* aux = dynamic_cast<te::AuxSendPlugin*> (p))
                if (aux->busNumber.get() == busIdx)
                    return aux->gain.get();
    }
    if (key.startsWith ("plugin:"))
    {
        auto toks = juce::StringArray::fromTokens (key, ":", "");
        if (toks.size() >= 3)
        {
            const int plugIdx = toks[1].getIntValue();
            const int paramIdx = toks[2].getIntValue();
            if (plugIdx >= 0 && plugIdx < track.pluginList.size())
            {
                if (auto* p = track.pluginList[plugIdx])
                {
                    const auto params = p->getAutomatableParameters();
                    if (paramIdx >= 0 && paramIdx < params.size())
                        return params[paramIdx];
                }
            }
        }
    }
    if (auto* vp = track.getVolumePlugin())
        return autoParam == AutomationParam::Volume ? vp->volParam.get() : vp->panParam.get();
    return nullptr;
}

void TimelineView::showTrackAutomationMenu (int trackIdx, juce::Rectangle<int> anchorScreen)
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (trackIdx < 0 || trackIdx >= tracks.size()) return;
    auto* track = tracks[trackIdx];

    juce::PopupMenu m;
    const auto curKey = track->state.getProperty ("autoTargetKey").toString();
    m.addSectionHeader ("AUTOMATION PARAMETER  (" + track->getName() + ")");
    m.addItem (1, "Main: Volume", true, curKey.isEmpty() ? (autoParam == AutomationParam::Volume) : (curKey == "vol"));
    m.addItem (2, "Main: Pan",    true, curKey.isEmpty() ? (autoParam == AutomationParam::Pan)    : (curKey == "pan"));

    juce::PopupMenu sendSub;
    bool hasSends = false;
    for (auto* p : track->pluginList)
    {
        if (auto* aux = dynamic_cast<te::AuxSendPlugin*> (p))
        {
            const int bi = aux->busNumber.get();
            sendSub.addItem (100 + bi, "Bus " + juce::String (bi + 1) + " Send Level", true, curKey == ("send:" + juce::String (bi)));
            hasSends = true;
        }
    }
    if (hasSends)
        m.addSubMenu ("Bus Sends", sendSub);

    // Every loaded Instrument / Audio FX plugin's automatable parameters (Pro-Q 4, Valhalla, H-Delay, Modulator, etc.!)
    struct PlugParamRef { int plugIdx; int paramIdx; juce::String label; };
    std::vector<PlugParamRef> plugRefs;
    for (int pi = 0; pi < track->pluginList.size(); ++pi)
    {
        auto* p = track->pluginList[pi];
        if (p == nullptr) continue;
        if (dynamic_cast<te::VolumeAndPanPlugin*> (p) != nullptr
            || dynamic_cast<te::LevelMeterPlugin*> (p) != nullptr
            || dynamic_cast<te::AuxSendPlugin*> (p) != nullptr)
            continue;
        const auto params = p->getAutomatableParameters();
        if (params.isEmpty()) continue;

        juce::PopupMenu pSub;
        const int maxShow = juce::jmin (28, params.size());
        for (int k = 0; k < maxShow; ++k)
        {
            const int itemId = 1000 + static_cast<int> (plugRefs.size());
            const juce::String kStr = "plugin:" + juce::String (pi) + ":" + juce::String (k);
            const juce::String lbl  = p->getName().substring (0, 12) + ": " + params[k]->getParameterName();
            plugRefs.push_back ({ pi, k, lbl });
            pSub.addItem (itemId, params[k]->getParameterName(), true, curKey == kStr);
        }
        m.addSubMenu ("Plugin: " + p->getName(), pSub);
    }

    m.addSeparator();
    m.addItem (900, "Clear Active Automation Curve");

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (anchorScreen),
                     [safeThis, trackIdx, plugRefs] (int res)
                     {
                         if (safeThis == nullptr || res <= 0) return;
                         auto trs = TrackSendsState::getMusicalTracks (safeThis->edit);
                         if (trackIdx < 0 || trackIdx >= trs.size()) return;
                         if (res == 1)      safeThis->setTrackAutomationTarget (trackIdx, "vol", "Volume");
                         else if (res == 2) safeThis->setTrackAutomationTarget (trackIdx, "pan", "Pan");
                         else if (res >= 100 && res < 164)
                         {
                             const int bi = res - 100;
                             safeThis->setTrackAutomationTarget (trackIdx, "send:" + juce::String (bi), "Bus " + juce::String (bi + 1) + " Send");
                         }
                         else if (res >= 1000 && res < 1000 + static_cast<int> (plugRefs.size()))
                         {
                             const auto& r = plugRefs[static_cast<size_t> (res - 1000)];
                             safeThis->setTrackAutomationTarget (trackIdx,
                                                                 "plugin:" + juce::String (r.plugIdx) + ":" + juce::String (r.paramIdx),
                                                                 r.label);
                         }
                         else if (res == 900)
                         {
                             if (auto* ap = safeThis->getAutoParamForTrack (*trs[trackIdx]))
                                 ap->getCurve().clear (&safeThis->edit.getUndoManager());
                             safeThis->repaint();
                         }
                     });
}

void TimelineView::timerCallback()
{
    const bool recNow = edit.getTransport().isRecording();
    const double curSec = edit.getTransport().getPosition().inSeconds();
    if (recNow && ! wasRecording)
    {
        recordStartSec = curSec;
        lastRecPlayheadSec = curSec;
        liveRecordPass = 1;
        liveRecordPeaks.clear();
        liveRecordMidiNotes.clear();
        pendingLiveRecPeak.store (0.0f, std::memory_order_relaxed);
    }
    else if (recNow)
    {
        // Detect Cycle loop wrap-around to increment live pass counter like Logic Pro!
        if (edit.getTransport().looping.get() && curSec + 0.15 < lastRecPlayheadSec)
        {
            ++liveRecordPass;
            recordStartSec = edit.getTransport().getLoopRange().getStart().inSeconds();
            liveRecordPeaks.clear();
            liveRecordMidiNotes.clear();
        }
        lastRecPlayheadSec = curSec;
        const float pk = pendingLiveRecPeak.exchange (0.0f, std::memory_order_relaxed);
        liveRecordPeaks.push_back (pk);
        if (liveRecordPeaks.size() > 1024)
            liveRecordPeaks.erase (liveRecordPeaks.begin());
    }
    else if (wasRecording)
    {
        liveRecordPeaks.clear();
        liveRecordMidiNotes.clear();
        liveRecordPass = 1;
        // Watch for up to 1.8s while Tracktion's async RecordStopper flushes newly recorded WAV clips onto tracks!
        postRecordWatchTicks = 55;
    }
    wasRecording = recNow;

    if (! recNow && postRecordWatchTicks > 0)
    {
        --postRecordWatchTicks;
        const auto mode = TabLogicAudioRecording::getAudioOverlapMode (edit);
        if (mode != TabLogicAudioRecording::AudioOverlapMode::Replace)
        {
            bool changed = false;
            int totalTakes = 0;
            int totalLayered = 0;
            for (auto* tr : TrackSendsState::getMusicalTracks (edit))
            {
                if (! TabLogicAudioRecording::isAudioTrack (*tr))
                    continue;
                if (mode == TabLogicAudioRecording::AudioOverlapMode::CreateTakeFolder)
                {
                    if (auto* tf = TabLogicAudioRecording::packOverlappingClipsIntoTakes (*tr))
                    {
                        if (tf->getNumTakes (false) > 1)
                        {
                            totalTakes = juce::jmax (totalTakes, tf->getNumTakes (false));
                            selectedClip = tf;
                            selectedClips = { tf };
                            changed = true;
                        }
                    }
                }
                else if (mode == TabLogicAudioRecording::AudioOverlapMode::LayerToParallelTracks)
                {
                    const int nL = TabLogicAudioRecording::layerOverlappingClipsToNewTracks (edit, *tr);
                    if (nL > 0) { totalLayered += nL; changed = true; }
                }
            }
            if (changed)
            {
                postRecordWatchTicks = 0;
                waveformPeaksCache.clear();
                if (onMixChanged) onMixChanged();
                if (onStatusMessage)
                {
                    if (totalTakes > 1)
                        onStatusMessage ("Take Folder ready (" + juce::String (totalTakes)
                                         + " takes) - Click any take or drag across lanes to Quick-Swipe Comp, then click Bounce!");
                    else if (totalLayered > 0)
                        onStatusMessage ("Layered " + juce::String (totalLayered) + " overlapping recording(s) to parallel tracks!");
                }
            }
        }
    }

    // Update live stereo track header meters (for translucent Logic-style gain faders!)
    for (auto* tr : TrackSendsState::getMusicalTracks (edit))
    {
        if (tr == nullptr) continue;
        if (auto* lm = tr->getLevelMeterPlugin())
        {
            auto& hm = headerMeters[&lm->measurer];
            if (hm.client == nullptr)
            {
                hm.client = std::make_unique<te::LevelMeasurer::Client>();
                lm->measurer.addClient (*hm.client);
            }
            const float dbL = hm.client->getAndClearAudioLevel (0).dB;
            const float dbR = hm.client->getAndClearAudioLevel (1).dB;
            const float nL = juce::jlimit (0.0f, 1.0f, (dbL + 60.0f) / 66.0f);
            const float nR = juce::jlimit (0.0f, 1.0f, (dbR + 60.0f) / 66.0f);
            hm.normL = juce::jmax (nL, hm.normL - 0.055f);
            hm.normR = juce::jmax (nR, hm.normR - 0.055f);
        }
    }
    autoIconBtn.setToggleState (showAutomation, juce::dontSendNotification);
    flexIconBtn.setToggleState (showFlexView, juce::dontSendNotification);
    globalIconBtn.setToggleState (showTempoTrack, juce::dontSendNotification);
    snapIconBtn.setToggleState (snapToGrid, juce::dontSendNotification);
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
    const int ti = trackIndexAtY (pos.y, tracks);
    if (ti < 0 || ti >= tracks.size())
        return nullptr;

    auto* track = tracks[ti];
    const float y = getTrackRowY (ti, tracks);
    if (pos.y > y + trackHeight)
        return nullptr; // inside expanded take lanes below main row

    const bool trackIsFrozen = TabLogicTrackFreeze::isTrackFrozen (*track);
    for (int ci = track->getClips().size(); --ci >= 0;)
    {
        auto* clip = track->getClips().getUnchecked (ci);
        if (trackIsFrozen && ! TabLogicTrackFreeze::isFreezeClip (*clip))
            continue;
        const float rx  = timeToX (clip->getPosition().getStart().inSeconds(), gridX, gridW);
        const float rx2 = timeToX (clip->getPosition().getEnd().inSeconds(), gridX, gridW);
        juce::Rectangle<float> r (rx, y + 5.0f, juce::jmax (14.0f, rx2 - rx), trackHeight - 10.0f);
        if (r.expanded (2.0f, 0.0f).contains (pos))
        {
            outTrackIdx = ti;

            // Check Logic Pro Take Folder controls anchored on TOP-LEFT (always reachable even on short clips!):
            //   1. Big Disclosure Arrow (30x26) -> unfolds/collapses ALL audio take lanes
            //   2. Big Take Dropdown Pill (106x26) right beside it -> opens full Logic Take Folder Menu
            //   3. Big Green Bounce Pill (70x26) on top-right when clip width >= 216px
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
            {
                if (wc->hasAnyTakes() && wc->getNumTakes (false) > 1)
                {
                    juce::Rectangle<float> discR (r.getX(), r.getY(), 31.0f, 26.0f);
                    if (discR.contains (pos))
                    {
                        outZone = ClipHitZone::TakeDisclosure;
                        return clip;
                    }
                    const float menuW = juce::jmin (106.0f, juce::jmax (44.0f, r.getWidth() - 34.0f));
                    juce::Rectangle<float> takeBadge (r.getX() + 32.0f, r.getY(), menuW, 26.0f);
                    if (takeBadge.contains (pos))
                    {
                        outZone = ClipHitZone::TakeBadge;
                        return clip;
                    }
                    if (r.getWidth() >= 216.0f)
                    {
                        juce::Rectangle<float> bounceR (r.getRight() - 72.0f, r.getY(), 72.0f, 26.0f);
                        if (bounceR.contains (pos))
                        {
                            outZone = ClipHitZone::TakeBounceBtn;
                            return clip;
                        }
                    }
                }
                // Check Flex Warp Marker pins when Flex View is active
                if (showFlexView && wc->getWarpTime() && pos.y >= r.getY() + 14.0f)
                {
                    if (findWarpMarkerAt (*wc, pos, gridX, gridW) >= 0)
                    {
                        outZone = ClipHitZone::WarpMarker;
                        return clip;
                    }
                }
            }

            // Check top-left / top-right Fade handles on BOTH Audio AND MIDI clips!
            const float fadeY = r.getY() + 17.0f;
            if (pos.y >= fadeY - 4.0f && pos.y <= fadeY + 14.0f)
            {
                double fiSec = 0.0, foSec = 0.0;
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
                {
                    fiSec = wc->getFadeIn().inSeconds();
                    foSec = wc->getFadeOut().inSeconds();
                }
                else if (auto* mc = dynamic_cast<te::MidiClip*> (clip))
                {
                    fiSec = TabLogicMidiFades::getFadeInSec (*mc);
                    foSec = TabLogicMidiFades::getFadeOutSec (*mc);
                }

                const float fiX = timeToX (clip->getPosition().getStart().inSeconds() + fiSec, gridX, gridW);
                const float foX = timeToX (clip->getPosition().getEnd().inSeconds() - foSec, gridX, gridW);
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

            const float edgeW = juce::jmin (10.0f, r.getWidth() * 0.3f);
            outZone = (pos.x >= r.getRight() - edgeW) ? ClipHitZone::RightEdge : ClipHitZone::Body;
            return clip;
        }
    }
    return nullptr;
}

bool TimelineView::reverseClip (te::Clip& clip)
{
    if (auto* mc = dynamic_cast<te::MidiClip*> (&clip))
    {
        auto& seq = mc->getSequence();
        const double clipBeats = edit.tempoSequence.toBeats (clip.getPosition().getEnd()).inBeats()
                                 - edit.tempoSequence.toBeats (clip.getPosition().getStart()).inBeats();
        if (clipBeats <= 0.01 || seq.getNotes().isEmpty()) return false;
        struct NoteCopy { int note; double startB; double lenB; int vel; int col; };
        std::vector<NoteCopy> rev;
        for (auto* n : seq.getNotes())
        {
            const double newStart = juce::jmax (0.0, clipBeats - n->getEndBeat().inBeats());
            rev.push_back ({ n->getNoteNumber(), newStart, n->getLengthBeats().inBeats(), n->getVelocity(), n->getColour() });
        }
        seq.clear (nullptr);
        for (const auto& r : rev)
            seq.addNote (r.note, te::BeatPosition::fromBeats (r.startB), te::BeatDuration::fromBeats (r.lenB), r.vel, r.col, nullptr);
        if (onStatusMessage) onStatusMessage ("Reversed MIDI region '" + clip.getName() + "'");
        repaint();
        return true;
    }

    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (&clip))
    {
        const auto srcFile = wc->getCurrentSourceFile();
        if (! srcFile.existsAsFile()) return false;
        std::unique_ptr<juce::AudioFormatReader> reader (waveformFormatMgr.createReaderFor (srcFile));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > 48000LL * 600LL)
            return false;

        const int numCh = juce::jmax (1, static_cast<int> (reader->numChannels));
        const int numSamp = static_cast<int> (reader->lengthInSamples);
        juce::AudioBuffer<float> buf (numCh, numSamp);
        reader->read (&buf, 0, numSamp, 0, true, true);
        for (int ch = 0; ch < numCh; ++ch)
            buf.reverse (ch, 0, numSamp);

        auto revDir = srcFile.getParentDirectory();
        if (! revDir.hasWriteAccess())
            revDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ProsodyStudio_Reversed");
        revDir.createDirectory();
        auto revFile = revDir.getNonexistentChildFile (srcFile.getFileNameWithoutExtension() + "_rev", ".wav", false);

        juce::WavAudioFormat wavFmt;
        std::unique_ptr<juce::OutputStream> os (revFile.createOutputStream());
        if (os == nullptr) return false;
        auto opts = juce::AudioFormatWriterOptions{}
                        .withSampleRate (reader->sampleRate)
                        .withNumChannels (numCh)
                        .withBitsPerSample (32)
                        .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        if (auto writer = wavFmt.createWriterFor (os, opts))
            writer->writeFromAudioSampleBuffer (buf, 0, numSamp);
        else
            return false;

        wc->getSourceFileReference().setToFile (revFile, te::SourceFileReference::PathStyle::chooseBest, false);
        waveformPeaksCache.erase (revFile.getFullPathName());
        if (onStatusMessage) onStatusMessage ("Reversed Audio region '" + clip.getName() + "'");
        repaint();
        return true;
    }
    return false;
}

void TimelineView::showClipContextMenu (te::Clip& clip, int trackIdx)
{
    selectedClip = &clip;
    auto* wcCur = dynamic_cast<te::WaveAudioClip*> (&clip);
    auto* mcCur = dynamic_cast<te::MidiClip*> (&clip);
    const bool isWave = (wcCur != nullptr);

    juce::PopupMenu m;
    if (! isWave)
        m.addItem (1, "Open in Editor");
    m.addItem (2, clip.isLooping() ? "Disable Region Loop   L" : "Loop Region   L");
    m.addItem (3, "Duplicate Region   Opt+Drag");
    m.addItem (4, "Split at Playhead   Cmd+T");
    m.addItem (95, isWave ? "Reverse Audio Region" : "Reverse MIDI Region");
    m.addItem (96, "Bounce Region in Place (With FX)   Ctrl+B");

    if (isWave)
    {
        const float curGain = wcCur->getGainDB();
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

        // Rich Audio Fades submenu (including Logic-style Tape Start/Stop Speed Ramps!)
        juce::PopupMenu fm;
        fm.addItem (5,  "Smooth Fade In & Out (0.25s)");
        fm.addItem (30, "Smooth Fade In & Out (0.50s)");
        fm.addItem (31, "1-Bar Fade In & Out");
        fm.addSeparator();
        fm.addItem (32, "Curve: Linear",        true, wcCur->getFadeInType() == te::AudioFadeCurve::linear);
        fm.addItem (33, "Curve: Smooth S-Curve",true, wcCur->getFadeInType() == te::AudioFadeCurve::sCurve);
        fm.addItem (34, "Curve: Fast Convex",   true, wcCur->getFadeInType() == te::AudioFadeCurve::convex);
        fm.addItem (35, "Curve: Slow Concave",  true, wcCur->getFadeInType() == te::AudioFadeCurve::concave);
        fm.addSeparator();
        fm.addItem (36, "Tape Start (Speed-Up Fade In)",  true, wcCur->getFadeInBehaviour()  == te::AudioClipBase::speedRamp);
        fm.addItem (37, "Tape Stop (Slow-Down Fade Out)", true, wcCur->getFadeOutBehaviour() == te::AudioClipBase::speedRamp);
        fm.addItem (38, "Auto-Crossfade Overlaps",        true, wcCur->getAutoCrossfade());
        fm.addItem (39, "Apply Equal-Power Crossfade on Track");
        fm.addSeparator();
        fm.addItem (6,  "Clear Fades");
        m.addSubMenu ("Audio Fades", fm);

        // Ableton-Grade Flex Time & Rhythm (Signalsmith Stretch!)
        juce::PopupMenu flx;
        const bool flexOn = TabLogicFlexWarp::isFlexEnabled (*wcCur);
        flx.addItem (40, flexOn ? "Disable Flex Time" : "Enable Flex Time (Signalsmith Stretch)", true, flexOn);
        flx.addItem (41, "Follow Project Tempo (Auto-Warp)", true, wcCur->getAutoTempo());
        flx.addSeparator();
        flx.addItem (42, "Quantize Audio Rhythm -> 1/8 Grid (85%)");
        flx.addItem (43, "Quantize Audio Rhythm -> 1/16 Grid (85%)");
        flx.addItem (44, "Reset All Warp Markers");
        flx.addSeparator();
        juce::PopupMenu spd;
        const double curSpd = wcCur->getSpeedRatio();
        spd.addItem (50, "0.5x  (Half-Time)",   true, std::abs (curSpd - 0.5)  < 0.03);
        spd.addItem (51, "0.75x (Slower)",      true, std::abs (curSpd - 0.75) < 0.03);
        spd.addItem (52, "1.0x  (Original)",    true, std::abs (curSpd - 1.0)  < 0.03);
        spd.addItem (53, "1.25x (Faster)",      true, std::abs (curSpd - 1.25) < 0.03);
        spd.addItem (54, "1.5x  (1.5x Speed)",  true, std::abs (curSpd - 1.5)  < 0.03);
        spd.addItem (55, "2.0x  (Double-Time)", true, std::abs (curSpd - 2.0)  < 0.03);
        flx.addSubMenu ("Speed / Half-Time / Double-Time", spd);

        juce::PopupMenu algo;
        const auto curAlgo = wcCur->getTimeStretchMode();
       #if TRACKTION_ENABLE_TIMESTRETCH_SIGNALSMITH
        algo.addItem (56, "Signalsmith Studio (Polyphonic)", true, curAlgo == te::TimeStretcher::signalsmithDefault);
        algo.addItem (57, "Signalsmith Fast (Low CPU)",      true, curAlgo == te::TimeStretcher::signalsmithCheaper);
       #endif
       #if TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH
        algo.addItem (58, "SoundTouch (Melodic)",            true, curAlgo == te::TimeStretcher::soundtouchBetter);
       #endif
        flx.addSubMenu ("Stretch Algorithm", algo);

        juce::PopupMenu pit;
        const float curPitch = wcCur->getPitchChange();
        static constexpr int kPitchChoices[9] = { -12, -7, -5, -2, 0, 2, 5, 7, 12 };
        for (int pi = 0; pi < 9; ++pi)
            pit.addItem (60 + pi, (kPitchChoices[pi] > 0 ? "+" : "") + juce::String (kPitchChoices[pi]) + " semitones",
                         true, std::abs (curPitch - static_cast<float> (kPitchChoices[pi])) < 0.2f);
        flx.addSubMenu ("Transpose Audio Pitch", pit);
        m.addSubMenu ("Flex Time & Rhythm (Signalsmith)", flx);
        m.addItem (730, "Edit Timing in Flex Time (Audio Editor)");
        m.addItem (74, "Edit Pitch in Flex Pitch (Blobs & Key Snap)");

        // Pro Tools-style Melodyne (ARA) submenu: full native VST3 window with instant clip sync!
        juce::PopupMenu melSub;
        const bool araOn = ProsodyMelodyne::isClipUsingMelodyneAra (*wcCur);
        melSub.addItem (75,  araOn ? "Open Melodyne Window (ARA Active)" : "Edit in Melodyne (ARA Window)");
        if (araOn)
        {
            melSub.addItem (751, "Extract MIDI from Melodyne (ARA)");
            melSub.addItem (752, "Commit Melodyne to Audio (Render in Place)");
            melSub.addItem (753, "Remove Melodyne from Clip");
        }
        melSub.addSeparator();
        melSub.addItem (754, "Open Melodyne as Track Insert (Slot 1 VST3)");
        m.addSubMenu (araOn ? "Melodyne  [ARA]" : "Melodyne", melSub);

        // Audio-to-MIDI & 4-Stem Splitter (Logic 11.2 / Studio One 7!)
        juce::PopupMenu aiAudio;
        aiAudio.addItem (76, "Extract Melody to MIDI Track");
        aiAudio.addItem (77, "Extract Chords to MIDI Track");
        aiAudio.addSeparator();
        aiAudio.addItem (78, "Split into 4 Stems (Vocals / Drums / Bass / Keys-Other)");
        m.addSubMenu ("Audio-to-MIDI & Stem Splitter", aiAudio);

        // Take Folder & Comping submenu
        juce::PopupMenu tk;
        if (wcCur->hasAnyTakes() && wcCur->getNumTakes (false) > 1)
        {
            const bool exp = TabLogicAudioRecording::isTakeFolderExpanded (*wcCur);
            tk.addItem (70, exp ? "Collapse Take Lanes" : "Expand Take Lanes (Quick-Swipe Comp)");
            tk.addItem (71, "Flatten Active Take / Comp");
            tk.addItem (72, "Unpack Takes to New Tracks");
            tk.addSeparator();
        }
        tk.addItem (73, "Pack Overlapping Clips on Track into Take Folder");
        m.addSubMenu ("Take Folder & Comping", tk);
    }
    else if (mcCur != nullptr)
    {
        // Non-Destructive MIDI Region Fades (beats Logic Pro!)
        const auto curCurve = TabLogicMidiFades::getCurveType (*mcCur);
        juce::PopupMenu mfm;
        mfm.addItem (80, "Smooth MIDI Fade In & Out (0.25s)");
        mfm.addItem (81, "Smooth MIDI Fade In & Out (0.50s)");
        mfm.addItem (82, "1-Bar MIDI Fade In");
        mfm.addItem (83, "1-Bar MIDI Fade Out");
        mfm.addItem (84, "1-Bar MIDI Fade In & Out");
        mfm.addSeparator();
        mfm.addItem (85, "Curve: Linear",         true, curCurve == TabLogicMidiFades::CurveType::Linear);
        mfm.addItem (86, "Curve: Smooth S-Curve", true, curCurve == TabLogicMidiFades::CurveType::SmoothSCurve);
        mfm.addItem (87, "Curve: Fast Convex",    true, curCurve == TabLogicMidiFades::CurveType::FastConvex);
        mfm.addItem (88, "Curve: Slow Concave",   true, curCurve == TabLogicMidiFades::CurveType::SlowConcave);
        mfm.addSeparator();
        mfm.addItem (89, "Clear MIDI Fades (Restore Velocities)");
        m.addSeparator();
        juce::PopupMenu mg;
        mg.addItem (90, "Velocity Gain +20");
        mg.addItem (91, "Velocity Gain +10");
        mg.addItem (92, "Velocity Gain -10");
        mg.addItem (93, "Velocity Gain -20");
        m.addSubMenu ("MIDI Region Gain (Velocity)", mg);
        m.addSubMenu ("MIDI Fades (Velocity + CC11)", mfm);
    }

    m.addSeparator();
    m.addItem (7, "Delete Region   Backspace");

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, trackIdx] (int id)
    {
        if (safeThis == nullptr || safeThis->selectedClip == nullptr) return;
        const double secPerBar = 4.0 * (60.0 / safeThis->getBpm());
        auto* wc = dynamic_cast<te::WaveAudioClip*> (safeThis->selectedClip);
        auto* mc = dynamic_cast<te::MidiClip*> (safeThis->selectedClip);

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
                if (wc != nullptr) { wc->setFadeIn (te::TimeDuration::fromSeconds (0.25)); wc->setFadeOut (te::TimeDuration::fromSeconds (0.25)); safeThis->repaint(); }
                break;
            case 6:
                if (wc != nullptr) { wc->setFadeIn ({}); wc->setFadeOut ({}); wc->setFadeInBehaviour (te::AudioClipBase::gainFade); wc->setFadeOutBehaviour (te::AudioClipBase::gainFade); safeThis->repaint(); }
                break;
            case 7:
                safeThis->deleteSelectedClip();
                break;
            case 90: case 91: case 92: case 93:
                if (mc != nullptr)
                {
                    static constexpr int kDeltas[4] = { 20, 10, -10, -20 };
                    const int d = kDeltas[id - 90];
                    for (auto* n : mc->getSequence().getNotes())
                        n->setVelocity (juce::jlimit (1, 127, n->getVelocity() + d), nullptr);
                    if (safeThis->onStatusMessage)
                        safeThis->onStatusMessage ("Adjusted MIDI region velocity by " + juce::String (d > 0 ? "+" : "") + juce::String (d));
                    safeThis->repaint();
                }
                break;
            case 95:
                safeThis->reverseClip (*safeThis->selectedClip);
                break;
            case 96:
                if (safeThis->onBounceClipInPlace)
                    safeThis->onBounceClipInPlace (safeThis->selectedClip);
                break;
            case 20: case 21: case 22: case 23: case 24: case 25: case 26: case 27:
                if (wc != nullptr)
                {
                    static constexpr float kGains[8] = { 6.0f, 3.0f, 1.5f, 0.0f, -1.5f, -3.0f, -6.0f, -12.0f };
                    wc->setGainDB (kGains[id - 20]);
                    safeThis->repaint();
                }
                break;
            case 30:
                if (wc != nullptr) { wc->setFadeIn (te::TimeDuration::fromSeconds (0.5)); wc->setFadeOut (te::TimeDuration::fromSeconds (0.5)); safeThis->repaint(); }
                break;
            case 31:
                if (wc != nullptr) { wc->setFadeIn (te::TimeDuration::fromSeconds (secPerBar)); wc->setFadeOut (te::TimeDuration::fromSeconds (secPerBar)); safeThis->repaint(); }
                break;
            case 32: if (wc != nullptr) { wc->setFadeInType (te::AudioFadeCurve::linear);  wc->setFadeOutType (te::AudioFadeCurve::linear);  safeThis->repaint(); } break;
            case 33: if (wc != nullptr) { wc->setFadeInType (te::AudioFadeCurve::sCurve);  wc->setFadeOutType (te::AudioFadeCurve::sCurve);  safeThis->repaint(); } break;
            case 34: if (wc != nullptr) { wc->setFadeInType (te::AudioFadeCurve::convex);  wc->setFadeOutType (te::AudioFadeCurve::convex);  safeThis->repaint(); } break;
            case 35: if (wc != nullptr) { wc->setFadeInType (te::AudioFadeCurve::concave); wc->setFadeOutType (te::AudioFadeCurve::concave); safeThis->repaint(); } break;
            case 36:
                if (wc != nullptr)
                {
                    const bool next = (wc->getFadeInBehaviour() != te::AudioClipBase::speedRamp);
                    wc->setFadeInBehaviour (next ? te::AudioClipBase::speedRamp : te::AudioClipBase::gainFade);
                    if (next && wc->getFadeIn().inSeconds() < 0.05) wc->setFadeIn (te::TimeDuration::fromSeconds (0.5));
                    safeThis->repaint();
                }
                break;
            case 37:
                if (wc != nullptr)
                {
                    const bool next = (wc->getFadeOutBehaviour() != te::AudioClipBase::speedRamp);
                    wc->setFadeOutBehaviour (next ? te::AudioClipBase::speedRamp : te::AudioClipBase::gainFade);
                    if (next && wc->getFadeOut().inSeconds() < 0.05) wc->setFadeOut (te::TimeDuration::fromSeconds (0.5));
                    safeThis->repaint();
                }
                break;
            case 38:
                if (wc != nullptr) { wc->setAutoCrossfade (! wc->getAutoCrossfade()); safeThis->repaint(); }
                break;
            case 39:
                if (wc != nullptr)
                {
                    if (auto* tr = dynamic_cast<te::AudioTrack*> (wc->getTrack()))
                    {
                        juce::String msg;
                        ProsodyCrossfadeOps::applyEqualPowerCrossfadesOnTrack (*tr, 0.035, &msg);
                        if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
                        safeThis->repaint();
                    }
                }
                break;
            case 40:
                if (wc != nullptr)
                {
                    const bool enable = ! TabLogicFlexWarp::isFlexEnabled (*wc);
                    TabLogicFlexWarp::enableFlex (*wc, enable);
                    if (enable && ! safeThis->showFlexView) safeThis->toggleFlexView();
                    safeThis->repaint();
                }
                break;
            case 41:
                if (wc != nullptr) { TabLogicFlexWarp::setFollowProjectTempo (*wc, ! wc->getAutoTempo()); safeThis->repaint(); }
                break;
            case 42:
            case 43:
                if (wc != nullptr)
                {
                    const auto& trs = safeThis->getTransientsForFile (wc->getCurrentSourceFile());
                    const int qCount = TabLogicFlexWarp::quantizeTransientsToGrid (*wc, trs, safeThis->getBpm(), id == 42 ? 0.5 : 0.25, 0.85);
                    if (! safeThis->showFlexView) safeThis->toggleFlexView();
                    if (safeThis->onStatusMessage)
                        safeThis->onStatusMessage ("Flex Quantized " + juce::String (qCount) + " audio transients to "
                                                   + (id == 42 ? "1/8" : "1/16") + " grid (Signalsmith Stretch)");
                    safeThis->repaint();
                }
                break;
            case 44:
                if (wc != nullptr) { TabLogicFlexWarp::resetWarpMarkers (*wc); safeThis->repaint(); }
                break;
            case 50: case 51: case 52: case 53: case 54: case 55:
                if (wc != nullptr)
                {
                    static constexpr double kSpeeds[6] = { 0.5, 0.75, 1.0, 1.25, 1.5, 2.0 };
                    TabLogicFlexWarp::setSpeedMultiplier (*wc, kSpeeds[id - 50]);
                    safeThis->repaint();
                }
                break;
           #if TRACKTION_ENABLE_TIMESTRETCH_SIGNALSMITH
            case 56: if (wc != nullptr) { TabLogicFlexWarp::setAlgorithm (*wc, te::TimeStretcher::signalsmithDefault); safeThis->repaint(); } break;
            case 57: if (wc != nullptr) { TabLogicFlexWarp::setAlgorithm (*wc, te::TimeStretcher::signalsmithCheaper); safeThis->repaint(); } break;
           #endif
           #if TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH
            case 58: if (wc != nullptr) { TabLogicFlexWarp::setAlgorithm (*wc, te::TimeStretcher::soundtouchBetter); safeThis->repaint(); } break;
           #endif
            case 60: case 61: case 62: case 63: case 64: case 65: case 66: case 67: case 68:
                if (wc != nullptr)
                {
                    static constexpr int kPitchChoices[9] = { -12, -7, -5, -2, 0, 2, 5, 7, 12 };
                    TabLogicFlexWarp::setPitchSemitones (*wc, static_cast<float> (kPitchChoices[id - 60]));
                    safeThis->repaint();
                }
                break;
            case 70:
                if (wc != nullptr) { TabLogicAudioRecording::setTakeFolderExpanded (*wc, ! TabLogicAudioRecording::isTakeFolderExpanded (*wc)); safeThis->repaint(); }
                break;
            case 71:
                if (wc != nullptr)
                {
                    juce::String msg;
                    if (TabLogicAudioRecording::flattenAndBounceTakeFolder (*wc, &msg))
                    {
                        safeThis->waveformPeaksCache.clear();
                        if (safeThis->onMixChanged) safeThis->onMixChanged();
                        if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
                    }
                    safeThis->repaint();
                }
                break;
            case 72:
                if (wc != nullptr) { wc->unpackTakes (true); if (safeThis->onMixChanged) safeThis->onMixChanged(); safeThis->repaint(); }
                break;
            case 730:
                safeThis->setSelectedTrackIndex (trackIdx);
                if (safeThis->onOpenAudioPitchEditor) safeThis->onOpenAudioPitchEditor (trackIdx, 0);
                break;
            case 74:
                safeThis->setSelectedTrackIndex (trackIdx);
                if (safeThis->onOpenAudioPitchEditor) safeThis->onOpenAudioPitchEditor (trackIdx, 1);
                break;
            case 75:
                if (wc != nullptr)
                {
                    juce::String msg;
                    ProsodyMelodyne::openMelodyneOnClip (safeThis->edit, *wc, &msg, true);
                    if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
                    if (safeThis->onMixChanged) safeThis->onMixChanged();
                    safeThis->repaint();
                }
                else
                    safeThis->openMelodyneOnSelectedTrack();
                break;
            case 751:
                if (wc != nullptr)
                {
                    juce::String msg;
                    ProsodyMelodyne::extractMidiFromMelodyneClip (*wc, &msg);
                    if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
                    if (safeThis->onMixChanged) safeThis->onMixChanged();
                    safeThis->repaint();
                }
                break;
            case 752:
                if (wc != nullptr)
                {
                    juce::String msg;
                    if (ProsodyMelodyne::commitMelodyneClipToAudio (safeThis->edit, *wc, &msg))
                        safeThis->waveformPeaksCache.clear();
                    if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
                    if (safeThis->onMixChanged) safeThis->onMixChanged();
                    safeThis->repaint();
                }
                break;
            case 753:
                if (wc != nullptr)
                {
                    juce::String msg;
                    ProsodyMelodyne::removeMelodyneFromClip (*wc, &msg);
                    if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
                    if (safeThis->onMixChanged) safeThis->onMixChanged();
                    safeThis->repaint();
                }
                break;
            case 754:
                if (auto* tr = dynamic_cast<te::AudioTrack*> (safeThis->selectedClip->getTrack()))
                {
                    juce::String err;
                    if (auto* mel = TabLogicPluginSlots::openOrInsertMelodyne (safeThis->edit, *tr, true, &err))
                    {
                        if (safeThis->onMixChanged) safeThis->onMixChanged();
                        if (safeThis->onStatusMessage)
                            safeThis->onStatusMessage ("Opened " + mel->getName() + " (Slot 1 VST3) on " + tr->getName());
                    }
                    else if (safeThis->onStatusMessage && err.isNotEmpty())
                        safeThis->onStatusMessage (err);
                }
                break;
            case 76:
            case 77:
                if (wc != nullptr)
                {
                    juce::String msg;
                    TabLogicAudioIntelligence::extractMidiFromWaveClip (safeThis->edit, *wc, id == 77, &msg);
                    if (safeThis->onStatusMessage) safeThis->onStatusMessage (msg);
                    if (safeThis->onMixChanged) safeThis->onMixChanged();
                    safeThis->repaint();
                }
                break;
            case 78:
                if (wc != nullptr)
                {
                    juce::String msg;
                    TabLogicAudioIntelligence::splitStemsFromWaveClip (safeThis->edit, *wc, &msg);
                    if (safeThis->onStatusMessage) safeThis->onStatusMessage (msg);
                    if (safeThis->onMixChanged) safeThis->onMixChanged();
                    safeThis->repaint();
                }
                break;
            case 73:
                if (auto* tr = dynamic_cast<te::AudioTrack*> (safeThis->selectedClip->getTrack()))
                {
                    if (auto* tf = TabLogicAudioRecording::packOverlappingClipsIntoTakes (*tr))
                    {
                        safeThis->selectedClip = tf;
                        if (safeThis->onStatusMessage)
                            safeThis->onStatusMessage ("Packed overlapping clips into Take Folder (" + juce::String (tf->getNumTakes (false)) + " takes)");
                    }
                    safeThis->repaint();
                }
                break;
            case 80:
                if (mc != nullptr) { TabLogicMidiFades::applyFades (*mc, 0.25, 0.25, TabLogicMidiFades::getCurveType (*mc)); safeThis->repaint(); }
                break;
            case 81:
                if (mc != nullptr) { TabLogicMidiFades::applyFades (*mc, 0.50, 0.50, TabLogicMidiFades::getCurveType (*mc)); safeThis->repaint(); }
                break;
            case 82:
                if (mc != nullptr) { TabLogicMidiFades::applyFades (*mc, secPerBar, TabLogicMidiFades::getFadeOutSec (*mc), TabLogicMidiFades::getCurveType (*mc)); safeThis->repaint(); }
                break;
            case 83:
                if (mc != nullptr) { TabLogicMidiFades::applyFades (*mc, TabLogicMidiFades::getFadeInSec (*mc), secPerBar, TabLogicMidiFades::getCurveType (*mc)); safeThis->repaint(); }
                break;
            case 84:
                if (mc != nullptr) { TabLogicMidiFades::applyFades (*mc, secPerBar, secPerBar, TabLogicMidiFades::getCurveType (*mc)); safeThis->repaint(); }
                break;
            case 85: case 86: case 87: case 88:
                if (mc != nullptr)
                {
                    const auto ct = static_cast<TabLogicMidiFades::CurveType> (id - 85);
                    double fi = TabLogicMidiFades::getFadeInSec (*mc);
                    double fo = TabLogicMidiFades::getFadeOutSec (*mc);
                    if (fi <= 0.001 && fo <= 0.001) { fi = 0.25; fo = 0.25; }
                    TabLogicMidiFades::applyFades (*mc, fi, fo, ct);
                    safeThis->repaint();
                }
                break;
            case 89:
                if (mc != nullptr) { TabLogicMidiFades::clearFades (*mc); safeThis->repaint(); }
                break;
            default: break;
        }
    });
}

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
    const float gridX = kHeaderW;
    const float gridW = juce::jmax (10.0f, bounds.getWidth() - kHeaderW - 4.0f);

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

    g.setColour (TabLogicTheme::kPanelDark.brighter (0.04f));
    g.fillRect (0.0f, markerY + 1.0f, kHeaderW - 1.0f, kMarkerH - 2.0f);
    g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
    g.setFont (TabLogicTheme::uiFont (9.2f, true));
    g.drawText ("MARKERS", 10, static_cast<int> (markerY), static_cast<int> (kHeaderW) - 42,
                static_cast<int> (kMarkerH), juce::Justification::centredLeft);

    // Crisp 'Bar' / 'Free' Snap Toggle + '+' Add Marker button in the Arrangement Marker header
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

    // Track rows & Logic Pro headers + MIDI/Audio Regions + Expandable Take Folder Lanes (vertically scrollable!)
    {
    juce::Graphics::ScopedSaveState tracksScrollSs (g);
    g.reduceClipRegion (0, static_cast<int> (tracksY), getWidth(), juce::jmax (1, getHeight() - static_cast<int> (tracksY)));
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

        // Track header background
        g.setColour (isSel ? TabLogicTheme::kHeaderBg.brighter (0.08f) : TabLogicTheme::kPanelBg);
        g.fillRect (0.0f, y, kHeaderW - 1.0f, trackHeight - 1.0f);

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
                    96, 18, juce::Justification::centredLeft, true);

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

        // Compact M / S / R / I (Input Monitor) / * (Freeze CPU Saver) + horizontal volume bar
        const float btnY = y + 41.0f;
        const float btnH = 19.0f;
        const float btnW = 18.0f;

        auto drawMiniBtn = [&g] (float bx, float by, float bw, float bh, const char* txt, bool active, juce::Colour onCol)
        {
            juce::Rectangle<float> r (bx, by, bw, bh);
            g.setColour (active ? onCol : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (TabLogicTheme::kCreamText.withAlpha (active ? 0.95f : 0.45f));
            g.drawRoundedRectangle (r, 3.0f, 0.8f);
            g.setFont (TabLogicTheme::uiFont (9.0f, true));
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

        // Authentic Logic Pro Translucent Horizontal Gain Fader WITH Integrated Live Stereo Meter Inside!
        const float volX = 112.0f;
        const float dbW  = 38.0f;
        const float volW = juce::jmax (38.0f, kHeaderW - volX - dbW - 8.0f);
        juce::Rectangle<float> volTrack (volX, btnY + 4.0f, volW, 11.0f);

        // Dark translucent recessed pill capsule
        g.setColour (TabLogicTheme::kForestBg.darker (0.45f).withAlpha (0.86f));
        g.fillRoundedRectangle (volTrack, 5.5f);

        double db = 0.0;
        if (auto* vp = track->getVolumePlugin())
            db = vp->getVolumeDb();
        const float volNorm = juce::jlimit (0.0f, 1.0f, static_cast<float> ((db + 60.0) / 66.0));
        const float unityNorm = static_cast<float> (60.0 / 66.0);
        const float thumbX = volTrack.getX() + volNorm * volTrack.getWidth();

        // Subtle translucent gain fill so volume setting stays legible even when silent
        if (volNorm > 0.01f)
        {
            juce::ColourGradient vg (tCol.withAlpha (0.20f), volTrack.getX(), volTrack.getY(),
                                     TabLogicTheme::kAmberTape.withAlpha (0.28f), thumbX, volTrack.getY(), false);
            g.setGradientFill (vg);
            g.fillRoundedRectangle (volTrack.withWidth (juce::jmax (6.0f, thumbX - volTrack.getX())), 5.5f);
        }

        // Live Stereo Peak Meter glowing RIGHT INSIDE the translucent Logic gain capsule!
        if (auto* lm = track->getLevelMeterPlugin())
        {
            auto itM = headerMeters.find (&lm->measurer);
            if (itM != headerMeters.end())
            {
                const float nL = itM->second.normL;
                const float nR = itM->second.normR;
                auto inner = volTrack.reduced (2.0f, 2.2f);
                const float chH = (inner.getHeight() - 1.2f) * 0.5f;
                auto drawMeterBar = [&g] (juce::Rectangle<float> bar, float norm)
                {
                    if (norm <= 0.015f) return;
                    const float w = bar.getWidth() * juce::jlimit (0.0f, 1.0f, norm);
                    juce::ColourGradient mg (juce::Colour (0xff39d96b), bar.getX(), bar.getY(),
                                             norm > 0.90f ? TabLogicTheme::kRecordRed
                                                          : (norm > 0.74f ? juce::Colour (0xffe8b43e)
                                                                          : juce::Colour (0xff5ef078)),
                                             bar.getX() + w, bar.getY(), false);
                    g.setGradientFill (mg);
                    g.fillRoundedRectangle (bar.withWidth (juce::jmax (2.0f, w)), 1.5f);
                };
                drawMeterBar (inner.withHeight (chH), nL);
                drawMeterBar (inner.withTrimmedTop (chH + 1.2f), nR);
            }
        }

        // Subtle 0 dB unity hairline tick + crisp glass rim
        const float unityX = volTrack.getX() + unityNorm * volTrack.getWidth();
        g.setColour (TabLogicTheme::kCreamText.withAlpha (0.34f));
        g.drawVerticalLine (static_cast<int> (unityX), volTrack.getY() + 1.0f, volTrack.getBottom() - 1.0f);
        g.setColour (TabLogicTheme::kCreamText.withAlpha (0.18f));
        g.drawRoundedRectangle (volTrack, 5.5f, 0.85f);

        // Logic-style Translucent Frosted Circular Thumb Knob (lets the live meter shine through!)
        const float knobD = 12.5f;
        juce::Rectangle<float> knob (thumbX - knobD * 0.5f, volTrack.getCentreY() - knobD * 0.5f, knobD, knobD);
        g.setColour (juce::Colours::black.withAlpha (0.36f));
        g.fillEllipse (knob.translated (0.0f, 1.0f));
        juce::ColourGradient kg (juce::Colours::white.withAlpha (0.62f), knob.getX(), knob.getY(),
                                 TabLogicTheme::kHeaderBg.brighter (0.18f).withAlpha (0.58f), knob.getX(), knob.getBottom(), false);
        g.setGradientFill (kg);
        g.fillEllipse (knob);
        g.setColour (TabLogicTheme::kCreamText.withAlpha (0.85f));
        g.drawEllipse (knob, 1.0f);

        // Crisp live dB count right beside slider (prevent ugly "-0.0dB"!)
        if (std::abs (db) < 0.05) db = 0.0;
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

            // Clean Logic Pro Region Body: rich saturated color bed + subtle darker header strip!
            g.setColour (juce::Colours::black.withAlpha (clip == draggedClip ? 0.45f : 0.24f));
            g.fillRoundedRectangle (r.translated (0.0f, clip == draggedClip ? 3.0f : 1.2f), 5.0f);

            juce::ColourGradient bodyGrad (clipCol.darker (isFrozenStem ? 0.30f : 0.44f).withAlpha (isClipSel ? 0.96f : 0.90f), r.getX(), r.getY() + 16.0f,
                                           clipCol.darker (isFrozenStem ? 0.42f : 0.56f).withAlpha (isClipSel ? 0.98f : 0.92f), r.getX(), r.getBottom(), false);
            g.setGradientFill (bodyGrad);
            g.fillRoundedRectangle (r, 5.0f);

            const bool hasTakeDisc = (dynamic_cast<te::WaveAudioClip*> (clip) != nullptr
                                      && dynamic_cast<te::WaveAudioClip*> (clip)->hasAnyTakes()
                                      && dynamic_cast<te::WaveAudioClip*> (clip)->getNumTakes (false) > 1);
            const float hdrH = hasTakeDisc ? 26.0f : 16.0f;

            // Vibrant saturated top header bar (spacious 26px on Take Folders so Disclosure & Take Dropdown are unmistakable!)
            auto titleStrip = r.withHeight (hdrH);
            {
                juce::Graphics::ScopedSaveState hdrSs (g);
                g.reduceClipRegion (titleStrip.toNearestInt());
                juce::ColourGradient hdrGrad (clipCol.brighter (0.14f), r.getX(), r.getY(),
                                              clipCol.darker (0.08f),   r.getX(), r.getY() + hdrH, false);
                g.setGradientFill (hdrGrad);
                g.fillRoundedRectangle (r, 5.5f);
            }
            // Crisp specular top bevel + hairline under header
            g.setColour (juce::Colours::white.withAlpha (isFrozenStem ? 0.42f : 0.26f));
            g.drawHorizontalLine (static_cast<int> (r.getY() + 1.0f), r.getX() + 4.0f, r.getRight() - 4.0f);
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            g.drawHorizontalLine (static_cast<int> (r.getY() + hdrH), r.getX() + 1.0f, r.getRight() - 1.0f);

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

    // Header / grid vertical divider + soft pro studio drop shadow onto Arrangement grid
    {
        juce::ColourGradient shadow (juce::Colours::black.withAlpha (0.32f), kHeaderW, 0.0f,
                                     juce::Colours::transparentBlack, kHeaderW + 8.0f, 0.0f, false);
        g.setGradientFill (shadow);
        g.fillRect (kHeaderW, kToolBarH, 8.0f, bounds.getHeight() - kToolBarH);
    }
    g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.88f));
    g.drawVerticalLine (static_cast<int> (kHeaderW - 1.0f), kToolBarH, bounds.getHeight());

    // Amber tape thread playhead
    const double playSec = transport.getPosition().inSeconds();
    const float px = timeToX (playSec, gridX, gridW);
    if (px >= gridX && px <= bounds.getWidth())
    {
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.25f));
        g.fillRect (px - 2.0f, rulerY, 4.0f, bounds.getHeight() - rulerY);
        g.setColour (TabLogicTheme::kAmberTape);
        g.drawVerticalLine (static_cast<int> (px), rulerY, bounds.getHeight());
        juce::Path cap;
        cap.addTriangle (px - 6.0f, rulerY, px + 6.0f, rulerY, px, rulerY + 10.0f);
        g.fillPath (cap);
    }

    TabLogicTheme::drawConsoleCardFrame (g, bounds, 8.0f);
}

void TimelineView::showEditLocalMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("TRACKS EDIT");
    m.addItem (1, "Undo   Cmd+Z");
    m.addItem (2, "Redo   Cmd+Shift+Z");
    m.addSeparator();
    m.addItem (3, "Split Selected Region at Playhead", selectedClip != nullptr);
    m.addItem (4, "Duplicate Selected Region", selectedClip != nullptr);
    m.addItem (5, "Toggle Loop on Selected Region   L", selectedClip != nullptr);
    m.addItem (6, "Delete Selected Region   Backspace", selectedClip != nullptr);
    m.addSeparator();
    m.addItem (7, "Pack Overlapping Audio into Take Folder");

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&editMenuBtn), [safeThis] (int id)
    {
        if (safeThis == nullptr || id == 0) return;
        if      (id == 1) { safeThis->edit.getUndoManager().undo(); safeThis->repaint(); }
        else if (id == 2) { safeThis->edit.getUndoManager().redo(); safeThis->repaint(); }
        else if (id == 3 && safeThis->selectedClip != nullptr)
        {
            if (auto* tr = dynamic_cast<te::AudioTrack*> (safeThis->selectedClip->getTrack()))
            {
                tr->splitClip (*safeThis->selectedClip, safeThis->edit.getTransport().getPosition());
                safeThis->repaint();
            }
        }
        else if (id == 4) { safeThis->duplicateSelectedClip(); }
        else if (id == 5) { safeThis->toggleSelectedClipLoop(); }
        else if (id == 6) { safeThis->deleteSelectedClip(); }
        else if (id == 7)
        {
            auto tracks = TrackSendsState::getMusicalTracks (safeThis->edit);
            if (safeThis->selectedTrackIdx >= 0 && safeThis->selectedTrackIdx < tracks.size())
            {
                TabLogicAudioRecording::packOverlappingClipsIntoTakes (*tracks[safeThis->selectedTrackIdx]);
                safeThis->repaint();
            }
        }
    });
}

void TimelineView::showFunctionsLocalMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("TRACKS FUNCTIONS");
    m.addItem (1, "New Track...   Cmd+N");
    m.addItem (2, "Add Arrangement Marker at Playhead   M");
    m.addItem (3, "Add Tempo Point at Playhead");
    m.addSeparator();
    m.addItem (4, "Reverse Selected Region", selectedClip != nullptr);
    m.addItem (5, "Apply Auto-Crossfade Micro-Fades on Track");
    m.addItem (9, "Apply Equal-Power Crossfades on Track");
    m.addItem (8, "Bounce Selected Track in Place (With FX)   Ctrl+B");
    m.addItem (6, "Freeze / Unfreeze Selected Track (Save CPU)");
    m.addItem (7, "Create Track Stack (Group Bus) from Selected");

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&functionsMenuBtn), [safeThis] (int id)
    {
        if (safeThis == nullptr || id == 0) return;
        auto tracks = TrackSendsState::getMusicalTracks (safeThis->edit);
        auto* tr = (safeThis->selectedTrackIdx >= 0 && safeThis->selectedTrackIdx < tracks.size())
                       ? tracks[safeThis->selectedTrackIdx] : nullptr;
        if      (id == 1 && safeThis->onAddTrack) safeThis->onAddTrack();
        else if (id == 2) safeThis->addMarkerAtPlayhead();
        else if (id == 3) safeThis->addTempoPointAtPlayhead();
        else if (id == 4 && safeThis->selectedClip != nullptr) safeThis->reverseClip (*safeThis->selectedClip);
        else if (id == 5 && tr != nullptr)
        {
            const int cnt = ProsodyAutoCrossfade::applyMicroFadesOnTrack (*tr, 0.008);
            if (safeThis->onStatusMessage)
                safeThis->onStatusMessage ("Applied micro-fades to " + juce::String (cnt) + " clip(s) on " + tr->getName());
            safeThis->repaint();
        }
        else if (id == 6 && tr != nullptr)
        {
            juce::String msg;
            TabLogicTrackFreeze::freezeTrack (safeThis->edit, *tr, &msg);
            if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            safeThis->repaint();
        }
        else if (id == 7)
        {
            auto sel = safeThis->getSelectedMusicalTracks();
            if (! sel.empty())
            {
                ProsodySummingStacks::createSummingStack (safeThis->edit, sel, sel[0]->getName() + " Stack");
                if (safeThis->onMixChanged) safeThis->onMixChanged();
                safeThis->repaint();
            }
        }
        else if (id == 8)
        {
            if (safeThis->onBounceClipInPlace)
                safeThis->onBounceClipInPlace (nullptr);
        }
        else if (id == 9 && tr != nullptr)
        {
            juce::String msg;
            ProsodyCrossfadeOps::applyEqualPowerCrossfadesOnTrack (*tr, 0.035, &msg);
            if (safeThis->onStatusMessage && msg.isNotEmpty()) safeThis->onStatusMessage (msg);
            safeThis->repaint();
        }
    });
}

void TimelineView::showViewLocalMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("TRACKS VIEW (LOGIC PRO)");
    m.addItem (1, "Show Automation   A", true, showAutomation);
    m.addItem (2, "Automation: Volume", showAutomation, autoParam == AutomationParam::Volume);
    m.addItem (3, "Automation: Pan",    showAutomation, autoParam == AutomationParam::Pan);
    m.addSeparator();
    m.addItem (4, "Show Flex Time & Rhythm   Cmd+F", true, showFlexView);
    m.addItem (5, "Show Global Tempo Track   G", true, showTempoTrack);
    m.addItem (10, "Show Global Time Signature Track", true, showSigTrack);
    m.addItem (6, "Snap to Grid   Cmd+Shift+G", true, snapToGrid);
    m.addSeparator();
    m.addItem (7, "Zoom to 8 Bars");
    m.addItem (8, "Zoom to 16 Bars");
    m.addItem (9, "Zoom to 32 Bars");

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&viewMenuBtn), [safeThis] (int id)
    {
        if (safeThis == nullptr || id == 0) return;
        if      (id == 1) safeThis->toggleAutomation();
        else if (id == 2) safeThis->setAutomationParam (AutomationParam::Volume);
        else if (id == 3) safeThis->setAutomationParam (AutomationParam::Pan);
        else if (id == 4) safeThis->toggleFlexView();
        else if (id == 5) safeThis->toggleTempoTrack();
        else if (id == 10) safeThis->toggleSignatureTrack();
        else if (id == 6) safeThis->setSnapToGrid (! safeThis->snapToGrid);
        else if (id == 7) safeThis->setVisibleBars (8.0);
        else if (id == 8) safeThis->setVisibleBars (16.0);
        else if (id == 9) safeThis->setVisibleBars (32.0);
    });
}

void TimelineView::setNoOverlapDragEnabled (bool enabled)
{
    noOverlapDrag = enabled;
    dragModeBtn.setButtonText (noOverlapDrag ? "No Overlap" : "Overlap");
    dragModeBtn.repaint();
}

void TimelineView::showDragModeMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("DRAG MODE (LOGIC PRO)");
    m.addItem (1, "No Overlap  (Auto-trim overlapped regions)", true, noOverlapDrag);
    m.addItem (2, "Overlap  (Allow stacked regions)", true, ! noOverlapDrag);

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&dragModeBtn), [safeThis] (int id)
    {
        if (safeThis == nullptr || id == 0) return;
        safeThis->setNoOverlapDragEnabled (id == 1);
        if (safeThis->onStatusMessage)
            safeThis->onStatusMessage (id == 1 ? "Drag Mode: No Overlap (regions trim cleanly without piling up)"
                                               : "Drag Mode: Overlap");
    });
}

void TimelineView::enforceNoOverlapForClip (te::AudioTrack& track, te::Clip& movedClip)
{
    if (! noOverlapDrag) return;
    const double mStart = movedClip.getPosition().getStart().inSeconds();
    const double mEnd   = movedClip.getPosition().getEnd().inSeconds();
    if (mEnd <= mStart + 0.01) return;

    std::vector<te::Clip*> toDelete;
    for (auto* other : track.getClips())
    {
        if (other == nullptr || other == &movedClip) continue;
        if (TabLogicTrackFreeze::isFreezeClip (*other)) continue;
        const double oStart = other->getPosition().getStart().inSeconds();
        const double oEnd   = other->getPosition().getEnd().inSeconds();
        if (oEnd <= mStart + 0.005 || oStart >= mEnd - 0.005) continue;

        if (oStart >= mStart - 0.005 && oEnd <= mEnd + 0.005)
        {
            toDelete.push_back (other);
        }
        else if (oStart < mStart && oEnd > mStart)
        {
            other->setLength (te::TimeDuration::fromSeconds (juce::jmax (0.05, mStart - oStart)), true);
        }
        else if (oStart < mEnd && oEnd > mEnd)
        {
            const double trimAmt = mEnd - oStart;
            const auto pos = other->getPosition();
            other->setPosition ({ te::TimeRange (te::TimePosition::fromSeconds (mEnd),
                                                 te::TimePosition::fromSeconds (oEnd)),
                                  pos.getOffset() + te::TimeDuration::fromSeconds (trimAmt) });
        }
    }
    for (auto* c : toDelete)
        c->removeFromParent();
}

void TimelineView::resized()
{
    auto bar = getLocalBounds().removeFromTop (static_cast<int> (kToolBarH)).reduced (8, 4);

    // Clean Logic Pro Tracks Local Menu Bar: + | Edit | Functions | View | [Auto] [Flex] [Global]
    addTrackBtn.setBounds (bar.removeFromLeft (26));
    bar.removeFromLeft (6);
    editMenuBtn.setBounds (bar.removeFromLeft (46));
    bar.removeFromLeft (4);
    functionsMenuBtn.setBounds (bar.removeFromLeft (76));
    bar.removeFromLeft (4);
    viewMenuBtn.setBounds (bar.removeFromLeft (48));
    bar.removeFromLeft (8);

    autoIconBtn.setBounds (bar.removeFromLeft (26));
    bar.removeFromLeft (4);
    flexIconBtn.setBounds (bar.removeFromLeft (26));
    bar.removeFromLeft (4);
    globalIconBtn.setBounds (bar.removeFromLeft (26));

    // Centered Logic Pro Joined Dual-Slot Tool Capsule (84 x 22 px)
    const int toolW = 84;
    const int toolX = juce::jmax (bar.getX() + 10, (getWidth() - toolW) / 2 - 20);
    toolSelector.setBounds (toolX, bar.getY(), toolW, bar.getHeight());

    // Right side: Snap icon | Drag Mode | Bars readout | V-Zoom | H-Zoom
    hZoomSlider.setBounds (bar.removeFromRight (72));
    hZoomIcon.setBounds   (bar.removeFromRight (18));
    bar.removeFromRight (6);
    vZoomSlider.setBounds (bar.removeFromRight (62));
    vZoomIcon.setBounds   (bar.removeFromRight (16));
    bar.removeFromRight (6);
    zoomLabel.setBounds (bar.removeFromRight (46));
    bar.removeFromRight (6);
    dragModeBtn.setBounds (bar.removeFromRight (84));
    bar.removeFromRight (4);
    snapIconBtn.setBounds (bar.removeFromRight (28));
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
    MarkerHitZone mkZone = MarkerHitZone::None;
    const int hovMk = findMarkerAt (e.position, gridX, gridW, &mkZone);
    if (overAddMk != addMarkerBtnHovered || hovMk != hoveredMarkerIdx || mkZone != hoveredMarkerZone)
    {
        addMarkerBtnHovered = overAddMk;
        hoveredMarkerIdx = hovMk;
        hoveredMarkerZone = mkZone;
        repaint();
    }
    if (overAddMk)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        return;
    }
    if (hovMk >= 0)
    {
        setMouseCursor ((mkZone == MarkerHitZone::LeftEdge || mkZone == MarkerHitZone::RightEdge)
                            ? juce::MouseCursor::LeftRightResizeCursor
                            : juce::MouseCursor::DraggingHandCursor);
        return;
    }

    const float tracksY = getTracksY();
    if (showTempoTrack)
    {
        const bool overAddTp = getAddTempoBtnBounds().contains (e.position);
        const int hovTp = findTempoNodeAt (e.position, gridX, gridW);
        if (overAddTp != addTempoBtnHovered || hovTp != hoveredTempoIdx)
        {
            addTempoBtnHovered = overAddTp;
            hoveredTempoIdx = hovTp;
            repaint();
        }
        if (overAddTp)
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            return;
        }
        if (hovTp >= 0)
        {
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
            return;
        }
        if (e.position.x >= gridX && e.position.y >= getTempoLaneY() && e.position.y < tracksY)
        {
            setMouseCursor (juce::MouseCursor::CrosshairCursor);
            return;
        }
    }
    if (e.position.x < gridX && e.position.y >= tracksY)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int ti = trackIndexAtY (e.position.y, tracks);
        if (ti >= 0 && ti < tracks.size())
        {
            const float rowY = getTrackRowY (ti, tracks);
            if (getHeaderPanKnobBounds (rowY).expanded (3.0f).contains (e.position))
            {
                setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
                return;
            }
        }
    }
    if (e.position.x >= gridX && e.position.y >= tracksY)
    {
        // Check hover over Logic Pro Take Lane Comp splice boundaries -> LeftRightResizeCursor!
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int hovTi = trackIndexAtY (e.position.y, tracks);
        if (hovTi >= 0 && hovTi < tracks.size())
        {
            const float rowY = getTrackRowY (hovTi, tracks);
            if (e.position.y >= rowY + trackHeight)
            {
                if (auto* expClip = getExpandedTakeClip (*tracks[hovTi]))
                {
                    auto& cm = expClip->getCompManager();
                    if (cm.isCurrentTakeComp())
                    {
                        const double cStart = expClip->getPosition().getStart().inSeconds();
                        const auto compTree = cm.getActiveTakeTree();
                        for (int si = 0; si + 1 < compTree.getNumChildren(); ++si)
                        {
                            const float bx = timeToX (cStart + cm.getSectionTimes (compTree.getChild (si)).getEnd(), gridX, gridW);
                            if (std::abs (e.position.x - bx) <= 7.0f)
                            {
                                setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
                                return;
                            }
                        }
                    }
                    setMouseCursor (juce::MouseCursor::IBeamCursor);
                    return;
                }
            }
        }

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
        if (zone == ClipHitZone::TakeDisclosure || zone == ClipHitZone::TakeBadge || zone == ClipHitZone::TakeBounceBtn)
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        else if (zone == ClipHitZone::RightEdge || zone == ClipHitZone::FadeInHandle
                 || zone == ClipHitZone::FadeOutHandle || zone == ClipHitZone::WarpMarker)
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

    // 0. 'Bar'/'Free' Marker Snap toggle + '+' Add Marker button + '+' Add Tempo button + Global Time Signature lane
    if (showSigTrack && e.position.y >= getSigLaneY() && e.position.y < getSigLaneY() + kSigLaneH)
    {
        if (getAddSigBtnBounds().expanded (2.0f).contains (e.position))
        {
            const double playB = edit.tempoSequence.toBeats (edit.getTransport().getPosition()).inBeats();
            showSignatureContextMenu (playB, -1);
            return;
        }
        if (e.position.x >= gridX)
        {
            const double clickSec = xToTime (e.position.x, gridX, gridW);
            const double clickBeat = edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (clickSec)).inBeats();
            int hitSig = -1;
            const auto& sigs = edit.tempoSequence.getTimeSigs();
            for (int si = 0; si < sigs.size(); ++si)
            {
                const float sx = timeToX (edit.tempoSequence.toTime (sigs[si]->getStartBeat()).inSeconds(), gridX, gridW);
                if (e.position.x >= sx - 4.0f && e.position.x <= sx + 38.0f) { hitSig = si; break; }
            }
            showSignatureContextMenu (clickBeat, hitSig);
            return;
        }
        return;
    }

    if (getMarkerSnapBtnBounds().contains (e.position))
    {
        markerSnapToBar = ! markerSnapToBar;
        if (onStatusMessage)
            onStatusMessage (markerSnapToBar ? "Arrangement Markers: Snap to Bar lines"
                                             : "Arrangement Markers: Free positioning enabled");
        repaint();
        return;
    }
    if (getAddMarkerBtnBounds().contains (e.position))
    {
        addMarkerAtPlayhead();
        return;
    }
    if (showTempoTrack && getAddTempoBtnBounds().contains (e.position))
    {
        addTempoPointAtPlayhead();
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

    // 2.5. Dedicated Arrangement Markers Lane: Click to jump, Alt+Click to loop section, Drag body smoothly, Drag left/right edges to resize!
    if (e.position.x >= gridX && e.position.y >= markerY && e.position.y < getTempoLaneY())
    {
        const double sec = xToTime (e.position.x, gridX, gridW);
        const double secPerBar = 4.0 * (60.0 / getBpm());
        const double clickBarFloat = (sec / secPerBar) + 1.0;
        const int clickedBar = juce::jmax (1, static_cast<int> (std::floor (clickBarFloat)));
        MarkerHitZone mkZone = MarkerHitZone::None;
        const int hitMk = findMarkerAt (e.position, gridX, gridW, &mkZone);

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
                const auto& mk = markers[static_cast<size_t> (hitMk)];
                const double endBar = ArrangementMarkers::getSectionEndBarExact (markers, hitMk, 4.0);
                draggedMarkerIdx = hitMk;
                draggedMarkerOrigBar = mk.getStartBar();
                draggedMarkerOrigLen = juce::jmax (0.25, endBar - mk.getStartBar());
                draggedMarkerPreviewBar = draggedMarkerOrigBar;
                draggedMarkerPreviewLen = draggedMarkerOrigLen;
                draggedMarkerClickOffsetBars = clickBarFloat - mk.getStartBar();
                markerHasDragged = false;

                if (mkZone == MarkerHitZone::RightEdge)
                {
                    dragMode = DragMode::ResizeMarkerRight;
                }
                else if (mkZone == MarkerHitZone::LeftEdge)
                {
                    dragMode = DragMode::ResizeMarkerLeft;
                }
                else
                {
                    dragMode = DragMode::MoveMarker;
                    edit.getTransport().setPosition (
                        te::TimePosition::fromSeconds ((mk.getStartBar() - 1.0) * secPerBar));
                }
            }
            repaint();
            return;
        }

        selectedMarkerIdx = -1;
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (sec));
        repaint();
        return;
    }

    // 2.8. Global Tempo Track Lane: click to insert/drag node, right-click for Step/Ramp & BPM presets!
    if (showTempoTrack && e.position.x >= gridX && e.position.y >= getTempoLaneY() && e.position.y < tracksY)
    {
        const double clickSec = xToTime (e.position.x, gridX, gridW);
        const double clickBpm = tempoLaneYToBpm (e.position.y);
        const int hitTp = findTempoNodeAt (e.position, gridX, gridW);

        if (e.mods.isPopupMenu())
        {
            selectedTempoIdx = hitTp;
            showTempoContextMenu (hitTp, clickSec, clickBpm);
            repaint();
            return;
        }

        if (hitTp >= 0)
        {
            auto* ts = edit.tempoSequence.getTempo (hitTp);
            selectedTempoIdx = hitTp;
            selectedClip = nullptr;
            selectedMarkerIdx = -1;
            draggedTempoIdx = hitTp;
            draggedTempoOrigBpm = ts != nullptr ? ts->getBpm() : 120.0;
            draggedTempoOrigBeat = ts != nullptr ? ts->getStartBeat().inBeats() : 0.0;
            draggedTempoStartY = e.y;
            dragMode = DragMode::EditTempoNode;
            repaint();
            return;
        }

        // Click anywhere on the Tempo Lane -> drop a new Tempo Node snapped to nearest beat & drag immediately!
        const double snappedBeat = juce::jmax (0.0, std::round (edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (clickSec)).inBeats()));
        if (auto inserted = edit.tempoSequence.insertTempo (te::BeatPosition::fromBeats (snappedBeat), clickBpm, 1.0f))
        {
            const int newIdx = edit.tempoSequence.indexOfTempo (inserted.get());
            selectedTempoIdx = newIdx;
            draggedTempoIdx = newIdx;
            draggedTempoOrigBpm = clickBpm;
            draggedTempoOrigBeat = snappedBeat;
            draggedTempoStartY = e.y;
            dragMode = DragMode::EditTempoNode;
            repaint();
        }
        return;
    }

    // 3. Track Header & Expanded Take Lane Header interaction
    if (e.position.x < gridX && e.position.y >= tracksY)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int ti = trackIndexAtY (e.position.y, tracks);
        if (ti >= 0 && ti < tracks.size())
        {
            setSelectedTrackIndex (ti);
            if (onTrackSelected) onTrackSelected (ti);

            auto* track = tracks[ti];
            const float rowY = getTrackRowY (ti, tracks);
            float localY = e.position.y - rowY;

            // Click on an expanded Take Lane header selects that take immediately!
            if (localY >= trackHeight)
            {
                if (auto* expClip = getExpandedTakeClip (*track))
                {
                    const int tkIdx = static_cast<int> ((localY - trackHeight) / kTakeLaneH);
                    if (tkIdx >= 0 && tkIdx < expClip->getNumTakes (false))
                    {
                        expClip->setCurrentTake (tkIdx);
                        repaint();
                    }
                }
                return;
            }

            if (e.mods.isPopupMenu())
            {
                showTrackHeaderContextMenu (ti);
                return;
            }

            const float stackHdrH = getTrackStackHeaderH (*track);
            if (stackHdrH > 0.5f && localY < stackHdrH)
            {
                const int sBus = ProsodySummingStacks::getMemberStackBusIndex (*track);
                auto* busTr = ProsodySummingStacks::findStackBusTrack (edit, sBus);
                if (e.position.x >= kHeaderW - 46.0f && e.position.x <= kHeaderW - 26.0f && busTr != nullptr)
                {
                    busTr->setMute (! busTr->isMuted (false));
                    if (onMixChanged) onMixChanged();
                    repaint();
                    return;
                }
                if (e.position.x >= kHeaderW - 25.0f && e.position.x <= kHeaderW - 4.0f && busTr != nullptr)
                {
                    busTr->setSolo (! busTr->isSolo (false));
                    if (onMixChanged) onMixChanged();
                    repaint();
                    return;
                }
                ProsodySummingStacks::toggleStackExpanded (edit, sBus);
                repaint();
                return;
            }
            localY -= stackHdrH;

            // 1-Click Track-Header Take Folder Expand/Collapse pill ('v 3 Takes' / '> 3 Takes')
            if (localY >= 20.0f && localY <= 39.0f && e.position.x >= 94.0f && e.position.x <= 162.0f)
            {
                if (auto* tf = findTakeFolderClipOnTrack (*track))
                {
                    TabLogicAudioRecording::setTakeFolderExpanded (*tf, ! TabLogicAudioRecording::isTakeFolderExpanded (*tf));
                    repaint();
                    return;
                }
            }

            // Track Version pill click (Cubase 14 / Pro Tools Playlists: v1 / v2 / Duplicate / New Empty)
            if (localY >= 4.0f && localY <= 22.0f && e.position.x >= 126.0f && e.position.x <= 160.0f)
            {
                juce::PopupMenu m;
                const int vCount = TabLogicTrackVersions::getVersionCount (*track);
                const int vCur   = TabLogicTrackVersions::getActiveVersionIndex (*track);
                m.addSectionHeader (track->getName() + "  TRACK VERSIONS");
                for (int vi = 0; vi < vCount; ++vi)
                    m.addItem (100 + vi, TabLogicTrackVersions::getVersionName (*track, vi)
                                         + (vi == vCur ? "  (Active)" : ""), true, vi == vCur);
                m.addSeparator();
                m.addItem (1, "New Empty Version (v" + juce::String (vCount + 1) + ")");
                m.addItem (2, "Duplicate Current Version (v" + juce::String (vCount + 1) + ")");
                if (vCount > 1)
                {
                    m.addSeparator();
                    m.addItem (3, "Delete Active Version");
                }
                juce::Component::SafePointer<TimelineView> safeThis (this);
                m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, track] (int res)
                {
                    if (safeThis == nullptr || res <= 0) return;
                    if (res >= 100)
                    {
                        const int target = res - 100;
                        TabLogicTrackVersions::switchToVersion (*track, target);
                        if (safeThis->onStatusMessage)
                            safeThis->onStatusMessage ("Switched '" + track->getName() + "' to "
                                                       + TabLogicTrackVersions::getVersionName (*track, target));
                    }
                    else if (res == 1 || res == 2)
                    {
                        const int ni = TabLogicTrackVersions::createNewVersion (*track, res == 2);
                        if (safeThis->onStatusMessage)
                            safeThis->onStatusMessage ("Created " + TabLogicTrackVersions::getVersionName (*track, ni)
                                                       + " on '" + track->getName() + "'");
                    }
                    else if (res == 3)
                    {
                        TabLogicTrackVersions::deleteActiveVersion (*track);
                        if (safeThis->onStatusMessage)
                            safeThis->onStatusMessage ("Deleted version on '" + track->getName() + "'");
                    }
                    if (safeThis->onMixChanged) safeThis->onMixChanged();
                    safeThis->repaint();
                });
                return;
            }

            // Per-Track Automation Mode (READ/TOUCH/LATCH) & Parameter Picker Pill click when Automation is ON!
            if (showAutomation && localY >= trackHeight && localY <= trackHeight + 22.0f)
            {
                if (e.position.x >= 10.0f && e.position.x <= 58.0f)
                {
                    const int nextMode = (getAutoWriteModeForTrack (*track) + 1) % 3;
                    setTrackAutomationWriteMode (ti, nextMode);
                    static const char* kModeNames[3] = { "Read", "Touch", "Latch" };
                    if (onStatusMessage)
                        onStatusMessage ("Automation on '" + track->getName() + "' set to " + kModeNames[nextMode]);
                    return;
                }
                if (e.position.x >= 60.0f && e.position.x <= kHeaderW - 8.0f)
                {
                    const auto scr = localAreaToGlobal (juce::Rectangle<int> (62, static_cast<int> (rowY + trackHeight + 1),
                                                                              static_cast<int> (kHeaderW - 72), 18));
                    showTrackAutomationMenu (ti, scr);
                    return;
                }
            }

            // Grid Track Header Pan Knob drag (right above Volume slider!)
            if (getHeaderPanKnobBounds (rowY).expanded (4.0f, 3.0f).contains (e.position)
                || (localY >= 4.0f && localY < 38.0f && e.position.x >= 164.0f))
            {
                dragMode = DragMode::HeaderPan;
                draggedTrackIdx = ti;
                headerPanStartY = e.y;
                headerPanStartX = e.x;
                headerPanOrig = (track->getVolumePlugin() != nullptr) ? track->getVolumePlugin()->getPan() : 0.0f;
                repaint();
                return;
            }

            // Per-Track Flex Toggle pill click on Audio Tracks when Flex view is ON!
            if (showFlexView && TabLogicPluginSlots::isAudioTrack (*track)
                && localY >= 20.0f && localY <= 38.0f && e.position.x >= 112.0f && e.position.x <= 160.0f)
            {
                bool anyOn = false;
                for (auto* c : track->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        if (TabLogicFlexWarp::isFlexEnabled (*wc)) { anyOn = true; break; }
                const bool next = ! anyOn;
                for (auto* c : track->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        TabLogicFlexWarp::enableFlex (*wc, next);
                if (onStatusMessage)
                    onStatusMessage (next ? ("Enabled Flex Rhythm on '" + track->getName() + "'")
                                          : ("Disabled Flex Rhythm on '" + track->getName() + "'"));
                repaint();
                return;
            }

            if (localY >= 38.0f && localY <= 64.0f)
            {
                if (e.position.x >= 10.0f && e.position.x <= 28.0f)
                {
                    const bool nextM = ! track->isMuted (false);
                    track->setMute (nextM);
                    ProsodyTrackGroups::propagateMute (edit, *track, nextM);
                    if (onMixChanged) onMixChanged();
                    repaint();
                    return;
                }
                if (e.position.x >= 30.0f && e.position.x <= 48.0f)
                {
                    const bool nextS = ! track->isSolo (false);
                    track->setSolo (nextS);
                    ProsodyTrackGroups::propagateSolo (edit, *track, nextS);
                    if (onMixChanged) onMixChanged();
                    repaint();
                    return;
                }
                if (e.position.x >= 50.0f && e.position.x <= 68.0f)
                {
                    const bool armed = TabLogicAudioRecording::isTrackArmed (edit, *track);
                    TabLogicAudioRecording::setTrackArmed (edit, *track, ! armed);
                    if (onMixChanged) onMixChanged();
                    repaint();
                    return;
                }
                if (e.position.x >= 70.0f && e.position.x <= 88.0f)
                {
                    const bool nextMon = ! ProsodyInputMonitor::isEnabled (edit, *track);
                    ProsodyInputMonitor::setEnabled (edit, *track, nextMon);
                    track->state.setProperty ("inputMonitoring", nextMon, nullptr);
                    if (onStatusMessage)
                        onStatusMessage (nextMon ? ("Input Monitoring (I) ON for '" + track->getName() + "' (hear wet FX live without recording)")
                                                 : ("Input Monitoring (I) OFF for '" + track->getName() + "'"));
                    if (onMixChanged) onMixChanged();
                    repaint();
                    return;
                }
                if (e.position.x >= 90.0f && e.position.x <= 108.0f)
                {
                    juce::String fmsg;
                    TabLogicTrackFreeze::freezeTrack (edit, *track, &fmsg);
                    if (onMixChanged) onMixChanged();
                    if (onStatusMessage && fmsg.isNotEmpty()) onStatusMessage (fmsg);
                    repaint();
                    return;
                }
                const float volX = 112.0f;
                const float volW = juce::jmax (38.0f, kHeaderW - volX - 46.0f);
                if (e.position.x >= volX - 4.0f && e.position.x <= volX + volW + 6.0f)
                {
                    // Start smooth relative weighted drag (no sudden volume jump on click!)
                    dragMode = DragMode::HeaderVolume;
                    draggedTrackIdx = ti;
                    headerVolStartX = e.position.x;
                    headerVolOrigDb = (track->getVolumePlugin() != nullptr) ? track->getVolumePlugin()->getVolumeDb() : 0.0f;
                    repaint();
                    return;
                }
            }
        }
        return;
    }

    // 3.2. Expanded Take Folder Lanes (right side):
    //      - Right-click opens full Logic Pro Take Folder Menu
    //      - Drag any vertical Comp splice line to slide crossfade boundary between takes!
    //      - Drag horizontally across any take lane to Quick-Swipe Comp that phrase!
    //      - Single-click selects that entire take cleanly!
    if (e.position.x >= gridX && e.position.y >= tracksY)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int ti = trackIndexAtY (e.position.y, tracks);
        if (ti >= 0 && ti < tracks.size())
        {
            const float rowY = getTrackRowY (ti, tracks);
            float localY = e.position.y - rowY;
            if (localY >= trackHeight)
            {
                if (auto* expClip = getExpandedTakeClip (*tracks[ti]))
                {
                    if (e.mods.isPopupMenu())
                    {
                        showTakeFolderMenu (*expClip, ti);
                        return;
                    }

                    const double cStart = expClip->getPosition().getStart().inSeconds();
                    auto& cm = expClip->getCompManager();
                    if (cm.isCurrentTakeComp())
                    {
                        const auto compTree = cm.getActiveTakeTree();
                        for (int si = 0; si + 1 < compTree.getNumChildren(); ++si)
                        {
                            const float bx = timeToX (cStart + cm.getSectionTimes (compTree.getChild (si)).getEnd(), gridX, gridW);
                            if (std::abs (e.position.x - bx) <= 7.0f)
                            {
                                swipedTakeClip = expClip;
                                draggedCompSectionIdx = si;
                                dragMode = DragMode::SlideCompBoundary;
                                selectedClip = expClip;
                                repaint();
                                return;
                            }
                        }
                    }

                    const int tkIdx = static_cast<int> ((localY - trackHeight) / kTakeLaneH);
                    if (tkIdx >= 0 && tkIdx < expClip->getNumTakes (false))
                    {
                        const double relSec = juce::jmax (0.0, xToTime (e.position.x, gridX, gridW) - cStart);
                        swipedTakeClip = expClip;
                        swipedTakeIdx  = tkIdx;
                        swipeStartRelSec = relSec;
                        swipeCurRelSec   = relSec;
                        dragMode = DragMode::QuickSwipeTake;
                        selectedClip = expClip;
                        repaint();
                        return;
                    }
                }
            }
        }
    }

    // 3.5. Automation Lane Editing when 'A' mode is active (Node add/drag/delete + Option+Drag curve bend!)
    if (showAutomation && e.position.x >= gridX && e.position.y >= tracksY)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int ti = trackIndexAtY (e.position.y, tracks);
        if (ti >= 0 && ti < tracks.size())
        {
            setSelectedTrackIndex (ti);
            if (onTrackSelected) onTrackSelected (ti);

            if (auto* param = getAutoParamForTrack (*tracks[ti]))
            {
                auto& curve = param->getCurve();
                const auto range = param->getValueRange();
                const float laneTotalH = trackHeight + 21.0f;
                const float yTop = getTrackRowY (ti, tracks) + 7.0f;
                const float laneH = juce::jmax (16.0f, laneTotalH - 14.0f);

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

                // Option (Alt) + Drag on a segment between 2 points bends the Logic Pro curve tension!
                const double sec = xToTime (e.position.x, gridX, gridW);
                if (e.mods.isAltDown() && hitIdx < 0 && curve.getNumPoints() >= 2)
                {
                    for (int pi = 0; pi + 1 < curve.getNumPoints(); ++pi)
                    {
                        if (sec >= curve.getPointTime (pi).inSeconds() && sec <= curve.getPointTime (pi + 1).inSeconds())
                        {
                            dragMode = DragMode::BendAutomationCurve;
                            draggedTrackIdx = ti;
                            draggedAutoPointIdx = pi;
                            draggedAutoCurveOrig = curve.getPointCurve (pi);
                            draggedAutoCurveStartY = e.y;
                            return;
                        }
                    }
                }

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
        if (e.mods.isShiftDown())
        {
            if (selectedClips.count (clip) > 0) selectedClips.erase (clip);
            else                                selectedClips.insert (clip);
            selectedClip = selectedClips.empty() ? nullptr : clip;
        }
        else if (selectedClips.count (clip) == 0)
        {
            selectedClips.clear();
            selectedClips.insert (clip);
            selectedTrackIndices = { hitTrack };
            selectedClip = clip;
        }
        else
        {
            selectedClip = clip;
        }
        if (onClipSelected) onClipSelected (selectedClip);

        if (e.mods.isPopupMenu())
        {
            showClipContextMenu (*clip, hitTrack);
            repaint();
            return;
        }

        if (TabLogicTrackFreeze::isFreezeClip (*clip))
        {
            if (onStatusMessage)
                onStatusMessage ("Track is frozen - click the Frost icon on the track header to unfreeze & edit.");
            repaint();
            return;
        }

        if (zone == ClipHitZone::TakeDisclosure)
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
            {
                TabLogicAudioRecording::setTakeFolderExpanded (*wc, ! TabLogicAudioRecording::isTakeFolderExpanded (*wc));
                repaint();
            }
            return;
        }

        if (zone == ClipHitZone::TakeBounceBtn)
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
            {
                juce::String msg;
                if (TabLogicAudioRecording::flattenAndBounceTakeFolder (*wc, &msg))
                {
                    waveformPeaksCache.clear();
                    if (onMixChanged) onMixChanged();
                    if (onStatusMessage && msg.isNotEmpty()) onStatusMessage (msg);
                }
                repaint();
            }
            return;
        }

        if (zone == ClipHitZone::TakeBadge)
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
                showTakeFolderMenu (*wc, hitTrack);
            return;
        }

        if (zone == ClipHitZone::WarpMarker)
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
            {
                const int wmIdx = findWarpMarkerAt (*wc, e.position, gridX, gridW);
                if (wmIdx > 0)
                {
                    draggedWarpClip = wc;
                    draggedWarpMarkerIdx = wmIdx;
                    dragMode = DragMode::MoveWarpMarker;
                    repaint();
                    return;
                }
            }
        }

        // In Flex View, clicking the lower waveform body of an Audio Clip inserts & drags a Warp Marker!
        if (showFlexView && zone == ClipHitZone::Body && ! e.mods.isAltDown())
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
            {
                auto tracks = TrackSendsState::getMusicalTracks (edit);
                const float clipTop = getTrackRowY (hitTrack, tracks) + 5.0f;
                if (e.position.y >= clipTop + 17.0f)
                {
                    const double startS = wc->getPosition().getStart().inSeconds();
                    double relSec = juce::jmax (0.04, xToTime (e.position.x, gridX, gridW) - startS);

                    // Magnetically snap to nearby detected transient within 25px!
                    const auto& transients = getTransientsForFile (wc->getCurrentSourceFile());
                    float bestPxDist = 25.0f;
                    for (double trSec : transients)
                    {
                        double wSec = wc->getWarpTime()
                                          ? wc->getWarpTimeManager().sourceTimeToWarpTime (te::TimePosition::fromSeconds (trSec)).inSeconds()
                                          : trSec;
                        const float dist = std::abs (timeToX (startS + wSec, gridX, gridW) - e.position.x);
                        if (dist < bestPxDist) { bestPxDist = dist; relSec = wSec; }
                    }

                    const int idx = TabLogicFlexWarp::insertWarpMarkerAtWarpSec (*wc, relSec);
                    if (idx > 0 && idx < wc->getWarpTimeManager().getMarkers().size() - 1)
                    {
                        draggedWarpClip = wc;
                        draggedWarpMarkerIdx = idx;
                        dragMode = DragMode::MoveWarpMarker;
                        repaint();
                        return;
                    }
                }
            }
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
        multiDragOrigins.clear();
        if (selectedClips.size() > 1 && selectedClips.count (clip) > 0)
            for (auto* sc : selectedClips)
                multiDragOrigins.push_back ({ sc, sc->getPosition().getStart().inSeconds() });
        dragMode = (zone == ClipHitZone::RightEdge) ? DragMode::ResizeClip : DragMode::MoveClip;
        repaint();
        return;
    }

    // 5. Empty grid click -> Right-click Grid Menu OR Click-and-Drag Marquee Selection across tracks/regions!
    selectedClip = nullptr;
    selectedClips.clear();
    selectedTrackIndices.clear();
    if (onClipSelected) onClipSelected (nullptr);
    if (e.position.x >= gridX && e.position.y >= tracksY)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int ti = trackIndexAtY (e.position.y, tracks);
        if (ti >= 0 && ti < tracks.size())
        {
            setSelectedTrackIndex (ti);
            selectedTrackIndices.insert (ti);
            if (onTrackSelected) onTrackSelected (ti);
        }
        const double clickSec = xToTime (e.position.x, gridX, gridW);
        if (e.mods.isPopupMenu() && ti >= 0 && ti < tracks.size())
        {
            showEmptyGridContextMenu (ti, clickSec);
            repaint();
            return;
        }
        marqueeStartPos = e.position;
        marqueeRect = {};
        dragMode = DragMode::MarqueeSelect;
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (clickSec));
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
    else if (dragMode == DragMode::MarqueeSelect)
    {
        if (e.position.getDistanceFrom (marqueeStartPos) > 4.0f)
        {
            marqueeRect = juce::Rectangle<float>::leftTopRightBottom (
                juce::jmax (gridX, juce::jmin (marqueeStartPos.x, e.position.x)),
                juce::jmax (getTracksY(), juce::jmin (marqueeStartPos.y, e.position.y)),
                juce::jmin (static_cast<float> (getWidth()), juce::jmax (marqueeStartPos.x, e.position.x)),
                juce::jmin (static_cast<float> (getHeight()), juce::jmax (marqueeStartPos.y, e.position.y)));

            selectedClips.clear();
            selectedTrackIndices.clear();
            selectedClip = nullptr;
            auto tracks = TrackSendsState::getMusicalTracks (edit);
            for (int ti = 0; ti < tracks.size(); ++ti)
            {
                const float ty = getTrackRowY (ti, tracks);
                juce::Rectangle<float> rowR (gridX, ty, gridW, trackHeight);
                if (marqueeRect.intersects (rowR))
                {
                    selectedTrackIndices.insert (ti);
                    for (auto* c : tracks[ti]->getClips())
                    {
                        const float rx1 = timeToX (c->getPosition().getStart().inSeconds(), gridX, gridW);
                        const float rx2 = timeToX (c->getPosition().getEnd().inSeconds(), gridX, gridW);
                        juce::Rectangle<float> cr (rx1, ty + 5.0f, juce::jmax (14.0f, rx2 - rx1), trackHeight - 10.0f);
                        if (marqueeRect.intersects (cr))
                        {
                            selectedClips.insert (c);
                            if (selectedClip == nullptr) selectedClip = c;
                        }
                    }
                }
            }
            if (onClipSelected) onClipSelected (selectedClip);
        }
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
        const double curBarFloat = (xToTime (e.position.x, gridX, gridW) / secPerBar) + 1.0;
        const double rawTarget = juce::jmax (1.0, curBarFloat - draggedMarkerClickOffsetBars);
        const double targetBar = markerSnapToBar ? std::round (rawTarget) : (std::round (rawTarget * 16.0) / 16.0);
        if (std::abs (targetBar - draggedMarkerPreviewBar) > 0.005)
        {
            markerHasDragged = true;
            draggedMarkerPreviewBar = targetBar;
            repaint();
        }
    }
    else if (dragMode == DragMode::ResizeMarkerRight && draggedMarkerIdx >= 0)
    {
        const double secPerBar = secPerBeat * 4.0;
        const auto markers = ArrangementMarkers::loadFromEdit (edit);
        double maxLen = 128.0;
        if (draggedMarkerIdx + 1 < static_cast<int> (markers.size()))
            maxLen = juce::jmax (0.25, markers[static_cast<size_t> (draggedMarkerIdx + 1)].getStartBar() - draggedMarkerOrigBar);
        const double rawEnd = (xToTime (e.position.x, gridX, gridW) / secPerBar) + 1.0;
        const double targetEndBar = markerSnapToBar ? juce::jmax (draggedMarkerOrigBar + 1.0, std::round (rawEnd))
                                                    : juce::jmax (draggedMarkerOrigBar + 0.25, std::round (rawEnd * 16.0) / 16.0);
        const double newLen = juce::jlimit (markerSnapToBar ? 1.0 : 0.25, maxLen, targetEndBar - draggedMarkerOrigBar);
        if (std::abs (newLen - draggedMarkerPreviewLen) > 0.005)
        {
            markerHasDragged = true;
            draggedMarkerPreviewLen = newLen;
            repaint();
        }
    }
    else if (dragMode == DragMode::ResizeMarkerLeft && draggedMarkerIdx >= 0)
    {
        const double secPerBar = secPerBeat * 4.0;
        const auto markers = ArrangementMarkers::loadFromEdit (edit);
        const double origEndBar = draggedMarkerOrigBar + draggedMarkerOrigLen;
        const double minBar = (draggedMarkerIdx > 0)
                                  ? ArrangementMarkers::getSectionEndBarExact (markers, draggedMarkerIdx - 1, 1.0)
                                  : 1.0;
        const double rawStart = (xToTime (e.position.x, gridX, gridW) / secPerBar) + 1.0;
        const double snapped = markerSnapToBar ? std::round (rawStart) : (std::round (rawStart * 16.0) / 16.0);
        const double minStep = markerSnapToBar ? 1.0 : 0.25;
        const double targetStart = juce::jlimit (minBar, juce::jmax (minBar, origEndBar - minStep), snapped);
        if (std::abs (targetStart - draggedMarkerPreviewBar) > 0.005)
        {
            markerHasDragged = true;
            draggedMarkerPreviewBar = targetStart;
            draggedMarkerPreviewLen = juce::jmax (minStep, origEndBar - targetStart);
            repaint();
        }
    }
    else if (dragMode == DragMode::EditTempoNode && draggedTempoIdx >= 0)
    {
        if (auto* ts = edit.tempoSequence.getTempo (draggedTempoIdx))
        {
            const double newBpm = e.mods.isShiftDown()
                                      ? juce::jlimit (40.0, 240.0, draggedTempoOrigBpm + static_cast<double> (draggedTempoStartY - e.y) * 0.2)
                                      : tempoLaneYToBpm (e.position.y);
            ts->setBpm (newBpm);

            if (draggedTempoIdx > 0)
            {
                const double curBeat = std::round (edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (xToTime (e.position.x, gridX, gridW))).inBeats());
                const double minBeat = (draggedTempoIdx > 0 && edit.tempoSequence.getTempo (draggedTempoIdx - 1) != nullptr)
                                           ? (edit.tempoSequence.getTempo (draggedTempoIdx - 1)->getStartBeat().inBeats() + 1.0)
                                           : 1.0;
                const double targetBeat = juce::jmax (minBeat, curBeat);
                const double delta = targetBeat - ts->getStartBeat().inBeats();
                if (std::abs (delta) >= 0.5)
                    edit.tempoSequence.moveTempoStart (draggedTempoIdx, te::BeatDuration::fromBeats (delta), true);
            }
            repaint();
        }
    }
    else if (dragMode == DragMode::MoveWarpMarker && draggedWarpClip != nullptr && draggedWarpMarkerIdx > 0)
    {
        const double startS = draggedWarpClip->getPosition().getStart().inSeconds();
        double targetRel = juce::jmax (0.02, xToTime (e.position.x, gridX, gridW) - startS);
        if (! e.mods.isShiftDown())
        {
            // Snap gently to 1/16 grid unless Shift is held for free micro-timing!
            const double sixteenth = secPerBeat * 0.25;
            const double snapped = std::round (targetRel / sixteenth) * sixteenth;
            if (std::abs (snapped - targetRel) < sixteenth * 0.30)
                targetRel = snapped;
        }
        TabLogicFlexWarp::moveWarpMarker (*draggedWarpClip, draggedWarpMarkerIdx, targetRel);
        repaint();
    }
    else if (dragMode == DragMode::SlideCompBoundary && swipedTakeClip != nullptr && draggedCompSectionIdx >= 0)
    {
        const double startS = swipedTakeClip->getPosition().getStart().inSeconds();
        const double relSec = xToTime (e.position.x, gridX, gridW) - startS;
        TabLogicAudioRecording::slideCompBoundary (*swipedTakeClip, draggedCompSectionIdx, relSec);
        repaint();
    }
    else if (dragMode == DragMode::QuickSwipeTake && swipedTakeClip != nullptr && swipedTakeIdx >= 0)
    {
        const double startS = swipedTakeClip->getPosition().getStart().inSeconds();
        const double lenS   = swipedTakeClip->getPosition().getLength().inSeconds();
        swipeCurRelSec = juce::jlimit (0.0, lenS, xToTime (e.position.x, gridX, gridW) - startS);
        repaint();
    }
    else if (dragMode == DragMode::HeaderPan && draggedTrackIdx >= 0)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (draggedTrackIdx < tracks.size())
        {
            const float delta = static_cast<float> ((headerPanStartY - e.y) + (e.x - headerPanStartX));
            const float sens = e.mods.isShiftDown() ? 0.0018f : 0.0052f;
            float next = juce::jlimit (-1.0f, 1.0f, headerPanOrig + delta * sens);
            if (std::abs (next) < 0.04f) next = 0.0f;
            if (auto* vp = tracks[draggedTrackIdx]->getVolumePlugin())
            {
                vp->setPan (next);
                // Live Touch / Latch automation writing when transport is playing!
                if (getAutoWriteModeForTrack (*tracks[draggedTrackIdx]) > 0 && edit.getTransport().isPlaying() && vp->panParam != nullptr)
                    vp->panParam->getCurve().addPoint (edit.getTransport().getPosition(), vp->panParam->getCurrentValue(), 0.0f, nullptr);
            }
            if (onMixChanged) onMixChanged();
            repaint();
        }
    }
    else if (dragMode == DragMode::HeaderVolume && draggedTrackIdx >= 0)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (draggedTrackIdx < tracks.size())
        {
            // Slowed, weighted relative horizontal drag (0.22 dB/px normal, 0.06 dB/px Shift + magnetic 0 dB detent!)
            const float dx = e.position.x - headerVolStartX;
            const double sens = e.mods.isShiftDown() ? 0.06 : 0.22;
            const double rawDb = juce::jlimit (-60.0, 6.0, static_cast<double> (headerVolOrigDb) + static_cast<double> (dx) * sens);
            if (auto* vp = tracks[draggedTrackIdx]->getVolumePlugin())
            {
                const float prevDb = vp->getVolumeDb();
                const float db = static_cast<float> (TabLogicFaderDetent::applyUnityDetent (rawDb, e.mods.isShiftDown()));
                vp->setVolumeDb (db);
                ProsodyTrackGroups::propagateVolumeDelta (edit, *tracks[draggedTrackIdx], db - prevDb);
                if (getAutoWriteModeForTrack (*tracks[draggedTrackIdx]) > 0 && edit.getTransport().isPlaying() && vp->volParam != nullptr)
                    vp->volParam->getCurve().addPoint (edit.getTransport().getPosition(), vp->volParam->getCurrentValue(), 0.0f, nullptr);
            }
            if (onMixChanged) onMixChanged();
            repaint();
        }
    }
    else if (dragMode == DragMode::BendAutomationCurve && draggedTrackIdx >= 0 && draggedAutoPointIdx >= 0)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (draggedTrackIdx < tracks.size())
        {
            if (auto* param = getAutoParamForTrack (*tracks[draggedTrackIdx]))
            {
                const float nextCurve = juce::jlimit (-0.95f, 0.95f,
                                                      draggedAutoCurveOrig + static_cast<float> (draggedAutoCurveStartY - e.y) * 0.015f);
                param->getCurve().setCurveValue (draggedAutoPointIdx, nextCurve, &edit.getUndoManager());
                repaint();
            }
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
                const float laneTotalH = trackHeight + 21.0f;
                const float yTop = getTrackRowY (draggedTrackIdx, tracks) + 7.0f;
                const float laneH = juce::jmax (16.0f, laneTotalH - 14.0f);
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
        const bool doSnap = snapToGrid && ! e.mods.isCommandDown();
        const double targetStart = doSnap ? (std::round (rawStart / secPerBeat) * secPerBeat) : rawStart;
        if (multiDragOrigins.size() > 1)
        {
            const double deltaSec = targetStart - dragOriginStartSec;
            for (const auto& [sc, origS] : multiDragOrigins)
                sc->setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, origS + deltaSec)), false, true);
        }
        else
        {
            draggedClip->setStart (te::TimePosition::fromSeconds (targetStart), false, true);
        }
        repaint();
    }
    else if (dragMode == DragMode::ResizeClip && draggedClip != nullptr)
    {
        const double curEnd = xToTime (e.position.x, gridX, gridW);
        const bool doSnap = snapToGrid && ! e.mods.isCommandDown();
        const double targetEnd = doSnap ? (std::round (curEnd / secPerBeat) * secPerBeat) : curEnd;
        const double minLen = doSnap ? (secPerBeat * 0.5) : 0.05;
        const double newLen = juce::jmax (minLen, targetEnd - dragOriginStartSec);
        draggedClip->setLength (te::TimeDuration::fromSeconds (newLen), true);
        repaint();
    }
    else if (dragMode == DragMode::FadeInClip && draggedClip != nullptr)
    {
        const double curT = xToTime (e.position.x, gridX, gridW);
        const double maxFade = draggedClip->getPosition().getLength().inSeconds() * 0.48;
        const double fadeLen = juce::jlimit (0.0, maxFade, curT - draggedClip->getPosition().getStart().inSeconds());
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (draggedClip))
            wc->setFadeIn (te::TimeDuration::fromSeconds (fadeLen));
        else if (auto* mc = dynamic_cast<te::MidiClip*> (draggedClip))
            TabLogicMidiFades::applyFades (*mc, fadeLen, TabLogicMidiFades::getFadeOutSec (*mc), TabLogicMidiFades::getCurveType (*mc));
        repaint();
    }
    else if (dragMode == DragMode::FadeOutClip && draggedClip != nullptr)
    {
        const double curT = xToTime (e.position.x, gridX, gridW);
        const double maxFade = draggedClip->getPosition().getLength().inSeconds() * 0.48;
        const double fadeLen = juce::jlimit (0.0, maxFade, draggedClip->getPosition().getEnd().inSeconds() - curT);
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (draggedClip))
            wc->setFadeOut (te::TimeDuration::fromSeconds (fadeLen));
        else if (auto* mc = dynamic_cast<te::MidiClip*> (draggedClip))
            TabLogicMidiFades::applyFades (*mc, TabLogicMidiFades::getFadeInSec (*mc), fadeLen, TabLogicMidiFades::getCurveType (*mc));
        repaint();
    }
}

void TimelineView::mouseUp (const juce::MouseEvent&)
{
    if ((dragMode == DragMode::MoveClip || dragMode == DragMode::ResizeClip) && draggedClip != nullptr)
    {
        if (auto* tr = dynamic_cast<te::AudioTrack*> (draggedClip->getTrack()))
        {
            if (dragMode == DragMode::MoveClip)
            {
                const double movedDelta = draggedClip->getPosition().getStart().inSeconds() - dragOriginStartSec;
                ProsodyTrackGroups::propagateMoveDelta (edit, *tr, dragOriginStartSec, movedDelta);
                enforceNoOverlapForClip (*tr, *draggedClip);
            }
            else if (dragMode == DragMode::ResizeClip)
            {
                ProsodyTrackGroups::propagateResizeEnd (edit, *tr, dragOriginStartSec + dragOriginLenSec,
                                                        draggedClip->getPosition().getEnd().inSeconds());
            }
            ProsodyAutoCrossfade::applyMicroFadesOnTrack (*tr, 0.008);
        }
    }

    if (dragMode == DragMode::SlideCompBoundary)
    {
        swipedTakeClip = nullptr;
        draggedCompSectionIdx = -1;
    }
    if (dragMode == DragMode::QuickSwipeTake && swipedTakeClip != nullptr && swipedTakeIdx >= 0)
    {
        const double s1 = juce::jmin (swipeStartRelSec, swipeCurRelSec);
        const double s2 = juce::jmax (swipeStartRelSec, swipeCurRelSec);
        if (s2 - s1 >= 0.05)
        {
            TabLogicAudioRecording::quickSwipeCompSection (*swipedTakeClip, swipedTakeIdx, s1, s2);
            if (onStatusMessage)
                onStatusMessage ("Quick-Swipe Comp: Assigned phrase to Take " + juce::String (swipedTakeIdx + 1)
                                 + " (drag vertical edit lines to slide splice, or click Bounce to merge)");
        }
        else if (swipedTakeClip->getCompManager().isCurrentTakeComp())
        {
            // Authentic Logic Pro: single-clicking inside an existing Comp switches ONLY that slice to the clicked Take!
            TabLogicAudioRecording::switchCompSectionAtTime (*swipedTakeClip, swipedTakeIdx, s1);
            if (onStatusMessage)
                onStatusMessage ("Quick-Swipe Comp: Switched phrase to Take " + juce::String (swipedTakeIdx + 1));
        }
        else
        {
            swipedTakeClip->setCurrentTake (swipedTakeIdx);
        }
        swipedTakeClip = nullptr;
        swipedTakeIdx = -1;
    }

    draggedWarpClip = nullptr;
    draggedWarpMarkerIdx = -1;
    draggedTempoIdx = -1;

    if ((dragMode == DragMode::MoveMarker || dragMode == DragMode::ResizeMarkerLeft || dragMode == DragMode::ResizeMarkerRight)
        && draggedMarkerIdx >= 0)
    {
        if (markerHasDragged)
        {
            if (dragMode == DragMode::MoveMarker && draggedMarkerPreviewBar >= 1.0)
                selectedMarkerIdx = ArrangementMarkers::moveMarkerExact (edit, draggedMarkerIdx, draggedMarkerPreviewBar);
            else if (dragMode == DragMode::ResizeMarkerRight && draggedMarkerPreviewLen >= 0.25)
                ArrangementMarkers::resizeMarkerLengthExact (edit, draggedMarkerIdx, draggedMarkerPreviewLen);
            else if (dragMode == DragMode::ResizeMarkerLeft && draggedMarkerPreviewBar >= 1.0)
                selectedMarkerIdx = ArrangementMarkers::trimMarkerStartExact (edit, draggedMarkerIdx, draggedMarkerPreviewBar);
        }
        draggedMarkerIdx = -1;
        draggedMarkerPreviewBar = -1.0;
        draggedMarkerPreviewLen = -1.0;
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
    marqueeRect = {};
    multiDragOrigins.clear();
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
    const float rowY = getTrackRowY (trackIdx, tracks);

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

    const auto audioInputs = TabLogicAudioRecording::getAvailableAudioInputNames (edit);
    if (! audioInputs.isEmpty())
    {
        const auto curIn = TabLogicAudioRecording::getAssignedAudioInputName (edit, *track);
        juce::PopupMenu inMenu;
        for (int ii = 0; ii < audioInputs.size(); ++ii)
            inMenu.addItem (200 + ii, audioInputs[ii], true, audioInputs[ii] == curIn);
        m.addSubMenu ("Audio Input Device", inMenu);
    }
    m.addItem (6, "Pack Overlapping Audio Clips into Take Folder");

    m.addSeparator();
    m.addItem (3, track->isMuted (false) ? "Unmute Track" : "Mute Track");
    m.addItem (4, track->isSolo (false)  ? "Unsolo Track" : "Solo Track");
    if (tracks.size() > 1)
    {
        m.addSeparator();
        m.addItem (5, "Delete Track");
    }

    juce::Component::SafePointer<TimelineView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, trackIdx, audioInputs] (int id)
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
        else if (id == 6)
        {
            if (auto* tf = TabLogicAudioRecording::packOverlappingClipsIntoTakes (*tr))
            {
                safeThis->selectedClip = tf;
                if (safeThis->onStatusMessage)
                    safeThis->onStatusMessage ("Packed overlapping clips on " + tr->getName() + " into Take Folder (" + juce::String (tf->getNumTakes (false)) + " takes)");
            }
            safeThis->repaint();
        }
        else if (id >= 100 && id <= 110)
        {
            tr->state.setProperty ("tabLogicColour", id == 100 ? -1 : (id - 101), nullptr);
            if (safeThis->onMixChanged) safeThis->onMixChanged();
            safeThis->repaint();
        }
        else if (id >= 200 && id < 200 + audioInputs.size())
        {
            tr->state.setProperty ("trackKind", "audio", nullptr);
            TabLogicAudioRecording::assignAudioInputToTrack (safeThis->edit, *tr, audioInputs[id - 200]);
            if (safeThis->onStatusMessage)
                safeThis->onStatusMessage (tr->getName() + " Audio Input -> " + audioInputs[id - 200]);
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
    if (e.position.x >= gridX && e.position.y >= markerY && e.position.y < getTempoLaneY())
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

    // Double-click Tempo Node -> type exact BPM inline!
    if (showTempoTrack && e.position.x >= gridX && e.position.y >= getTempoLaneY() && e.position.y < tracksY)
    {
        const int hitTp = findTempoNodeAt (e.position, gridX, gridW);
        if (hitTp >= 0)
            beginEditTempoNodeBpm (hitTp);
        return;
    }

    if (e.position.x < kHeaderW && e.position.y >= tracksY)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int ti = trackIndexAtY (e.position.y, tracks);
        if (ti >= 0 && ti < tracks.size())
        {
            const float localY = e.position.y - getTrackRowY (ti, tracks);
            if (localY >= trackHeight)
                return;
            // Pan Knob double-click -> snap cleanly to Center (0.0)!
            if (getHeaderPanKnobBounds (getTrackRowY (ti, tracks)).expanded (4.0f, 3.0f).contains (e.position)
                || (localY >= 4.0f && localY < 38.0f && e.position.x >= 164.0f))
            {
                if (auto* vp = tracks[ti]->getVolumePlugin())
                    vp->setPan (0.0f);
                if (onMixChanged) onMixChanged();
                repaint();
                return;
            }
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
    if (auto* clip = findClipAt (e.position, hitTrack, zone); clip != nullptr && hitTrack >= 0)
    {
        // Double-click a Flex Warp Marker pin -> delete that warp marker cleanly!
        if (zone == ClipHitZone::WarpMarker)
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clip))
            {
                const int wmIdx = findWarpMarkerAt (*wc, e.position, gridX, gridW);
                if (wmIdx > 0)
                {
                    TabLogicFlexWarp::removeWarpMarker (*wc, wmIdx);
                    repaint();
                    return;
                }
            }
        }
        setSelectedTrackIndex (hitTrack);
        if (onOpenClipInEditor)
            onOpenClipInEditor (hitTrack);
        return;
    }

    // Double-click empty grid on a Software Instrument track -> Logic Pro Create MIDI Region & open Editor!
    if (e.position.x >= gridX && e.position.y >= tracksY)
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int ti = trackIndexAtY (e.position.y, tracks);
        if (ti >= 0 && ti < tracks.size() && ! TabLogicPluginSlots::isAudioTrack (*tracks[ti]))
        {
            const double secPerBar = 4.0 * (60.0 / getBpm());
            double clickSec = xToTime (e.position.x, gridX, gridW);
            double bars = 1.0;
            const auto lr = edit.getTransport().getLoopRange();
            if (edit.getTransport().looping.get() && lr.getLength().inSeconds() > 0.2
                && clickSec >= lr.getStart().inSeconds() && clickSec <= lr.getEnd().inSeconds())
            {
                clickSec = lr.getStart().inSeconds();
                bars = juce::jmax (1.0, lr.getLength().inSeconds() / secPerBar);
            }
            if (createMidiRegionAtTime (ti, clickSec, bars) != nullptr && onOpenClipInEditor)
                onOpenClipInEditor (ti);
        }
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

    // Two-finger trackpad horizontal pan & vertical track/take-folder scroll!
    if (std::abs (wheel.deltaX) > 0.001f)
        setScrollSeconds (scrollSec - static_cast<double> (wheel.deltaX) * (getViewLengthSec() * 0.42));
    if (std::abs (wheel.deltaY) > 0.001f)
        setScrollY (scrollY - wheel.deltaY * 180.0f);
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
        if (selectedTempoIdx > 0 && selectedTempoIdx < edit.tempoSequence.getNumTempos())
        {
            edit.tempoSequence.removeTempo (selectedTempoIdx, false);
            selectedTempoIdx = -1;
            repaint();
            return true;
        }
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
