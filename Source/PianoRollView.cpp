#include "PianoRollView.h"
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
    juce::String midiNoteToName (int note)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int pc = ((note % 12) + 12) % 12;
        const int oct = (note / 12) - 1;
        return juce::String (names[pc]) + juce::String (oct);
    }

    // True Logic Pro Velocity Colour Spectrum (1..127):
    //   ppp Indigo Violet -> pp Blue -> mp Cyan/Teal -> mf Green -> f Golden Amber -> ff/fff Vivid Red!
    juce::Colour logicVelocityColour (int velocity)
    {
        const float v = juce::jlimit (1.0f, 127.0f, static_cast<float> (velocity));
        struct Stop { float vel; juce::uint32 col; };
        static constexpr Stop kStops[6] = {
            {   1.0f, 0xff6258cc }, // ppp: Deep Indigo Violet
            {  36.0f, 0xff3588e6 }, // pp-p: Crisp Studio Blue
            {  64.0f, 0xff2cc4b8 }, // mp: Luminous Cyan / Teal
            {  88.0f, 0xff5ec654 }, // mf: Studio Green
            { 108.0f, 0xffebb438 }, // f: Warm Golden Amber
            { 127.0f, 0xffeb403c }  // ff-fff: Vivid Red
        };
        for (int i = 0; i < 5; ++i)
        {
            if (v <= kStops[i + 1].vel)
            {
                const float t = (v - kStops[i].vel) / (kStops[i + 1].vel - kStops[i].vel);
                return juce::Colour (kStops[i].col).interpolatedWith (juce::Colour (kStops[i + 1].col), t);
            }
        }
        return juce::Colour (kStops[5].col);
    }

    uint16_t makeMask (std::initializer_list<int> pcs)
    {
        uint16_t m = 0;
        for (int pc : pcs)
            m |= static_cast<uint16_t> (1u << (((pc % 12) + 12) % 12));
        return m;
    }

    uint16_t exactScaleMask (int scaleId)
    {
        switch (scaleId)
        {
            case 2: return makeMask ({ 7, 9, 11, 0, 2, 4, 6 }); // G Major
            case 3: return makeMask ({ 0, 2, 4, 5, 7, 9, 11 }); // C Major
            case 4: return makeMask ({ 4, 6, 7, 9, 11, 0, 2 }); // E Minor
            case 5: return makeMask ({ 9, 11, 0, 2, 4, 5, 7 }); // A Minor
            case 6: return makeMask ({ 2, 4, 6, 7, 9, 11, 1 }); // D Major
            case 7: return makeMask ({ 7, 9, 11, 2, 4 });       // G Pentatonic
            default: return 0x0FFF;                              // Chromatic
        }
    }
}

PianoRollView::PianoRollView (te::Edit& editToUse)
    : edit (editToUse)
{
    setWantsKeyboardFocus (true);

    editMenuBtn.setTooltip      ("Piano Roll Edit (Undo, Select All, Split, Glue, Transpose)");
    functionsMenuBtn.setTooltip ("MIDI Functions (Quantize, Legato, Humanize, Strum, Fixed Vel, Speed, Reverse, Invert, Melodyne)");
    viewMenuBtn.setTooltip      ("Editor View (Inspector, Velocity/CC Lane, Ghost Notes, Collapse Mode, Catch, Live Write Auto)");
    editMenuBtn.onClick      = [this] { showEditLocalMenu(); };
    functionsMenuBtn.onClick = [this] { showFunctionsLocalMenu(); };
    viewMenuBtn.onClick      = [this] { showViewLocalMenu(); };
    addAndMakeVisible (editMenuBtn);
    addAndMakeVisible (functionsMenuBtn);
    addAndMakeVisible (viewMenuBtn);

    inspIconBtn.onClick = [this]
    {
        showLocalInspector = ! showLocalInspector;
        updateToolbarColours();
        resized();
        repaint();
    };
    laneIconBtn.onClick  = [this] { setControllerLaneVisible (! showControllerLane); };
    catchIconBtn.onClick = [this] { setCatchEnabled (! catchPlayhead); };
    snapIconBtn.onClick  = [this] { setSnapToGrid (! snapToGrid); };
    addAndMakeVisible (inspIconBtn);
    addAndMakeVisible (laneIconBtn);
    addAndMakeVisible (catchIconBtn);
    addAndMakeVisible (snapIconBtn);

    toolbarNoteLcd.setFont (TabLogicTheme::lcdFont (10.5f));
    toolbarNoteLcd.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
    toolbarNoteLcd.setJustificationType (juce::Justification::centred);
    toolbarNoteLcd.setText ("C4   1 1 1", juce::dontSendNotification);
    addAndMakeVisible (toolbarNoteLcd);

    // Keep legacy buttons wired internally (hidden in favor of Logic Edit/Functions/View + Icon toolbar!)
    localInspBtn.onClick = [this]
    {
        showLocalInspector = ! showLocalInspector;
        updateToolbarColours();
        resized();
        repaint();
    };
    addChildComponent (localInspBtn);

    catchBtn.onClick = [this] { setCatchEnabled (! catchPlayhead); };
    addChildComponent (catchBtn);

    snapBtn.onClick = [this] { setSnapToGrid (! snapToGrid); };
    addChildComponent (snapBtn);

    laneToggleBtn.onClick = [this] { setControllerLaneVisible (! showControllerLane); };
    addChildComponent (laneToggleBtn);

    laneModeBox.addItem ("Velocity",        1);
    laneModeBox.addItem ("Sustain (CC64)",  2);
    laneModeBox.addItem ("Mod (CC1)",       3);
    laneModeBox.addSeparator();
    laneModeBox.addItem ("Pan Automation",  4);
    laneModeBox.addItem ("Volume Auto",     5);
    laneModeBox.addItem ("Plugin Param...", 6);
    laneModeBox.setSelectedId (1, juce::dontSendNotification);
    laneModeBox.onChange = [this]
    {
        const int id = laneModeBox.getSelectedId();
        if (id == 6)
        {
            openPluginParamPicker();
            return;
        }
        laneMode = (id == 2) ? LaneMode::Sustain
                 : (id == 3) ? LaneMode::Mod
                 : (id == 4) ? LaneMode::Pan
                 : (id == 5) ? LaneMode::TrackVolume
                             : LaneMode::Velocity;
        if (laneMode == LaneMode::Pan || laneMode == LaneMode::TrackVolume)
            edit.getAutomationRecordManager().setReadingAutomation (true);
        repaint();
    };
    addAndMakeVisible (laneModeBox);

    // Authentic Logic Pro Joined Dual-Slot Tool Selector (Primary | Cmd/Right-Click)
    toolSelector.setOptions ({
        { 1, TabLogicTools::ToolIcon::Pointer,     "Pointer Tool",  "T", false },
        { 2, TabLogicTools::ToolIcon::Pencil,      "Pencil Tool",   "P", false },
        { 3, TabLogicTools::ToolIcon::Brush,       "Brush Tool",    "B", false },
        { 4, TabLogicTools::ToolIcon::Scissors,    "Scissors Tool", "I", false },
        { 5, TabLogicTools::ToolIcon::Velocity,    "Velocity Tool", "V", false },
        { 6, TabLogicTools::ToolIcon::Eraser,      "Eraser Tool",   "E", false },
        { 7, TabLogicTools::ToolIcon::ContextMenu, "Context Menu",  "",  true  }
    });
    auto editorToolFromId = [] (int id) -> EditorTool
    {
        switch (id)
        {
            case 2: return EditorTool::Pencil;
            case 3: return EditorTool::Brush;
            case 4: return EditorTool::Scissors;
            case 5: return EditorTool::Velocity;
            case 6: return EditorTool::Eraser;
            case 7: return EditorTool::ContextMenu;
            default: return EditorTool::Pointer;
        }
    };
    toolSelector.setTools (1, 2); // Logic Pro default: [ Pointer | Pencil ]
    toolSelector.onLeftToolChanged  = [this, editorToolFromId] (int id) { leftTool  = editorToolFromId (id); };
    toolSelector.onRightToolChanged = [this, editorToolFromId] (int id) { rightTool = editorToolFromId (id); };
    addAndMakeVisible (toolSelector);

    ghostBtn.setClickingTogglesState (true);
    ghostBtn.setToggleState (true, juce::dontSendNotification);
    ghostBtn.onClick = [this]
    {
        showGhostNotes = ghostBtn.getToggleState();
        repaint();
    };
    addChildComponent (ghostBtn);

    foldBtn.onClick = [this] { setScaleFoldEnabled (! scaleFoldEnabled); };
    addChildComponent (foldBtn);

    strumBtn.onClick = [this]
    {
        applyStrumSelection (true, 0.045);
        if (onStatusMessage) onStatusMessage ("Applied gentle chord strum!");
    };
    addChildComponent (strumBtn);

    humanBtn.onClick = [this]
    {
        applyHumanizeVelocity();
        if (onStatusMessage) onStatusMessage ("Humanized note velocities for natural feel!");
    };
    addChildComponent (humanBtn);

    // Top-right Horizontal & Vertical Zoom Sliders with crisp Logic Pro arrow icons + slowed weighted drag!
    addChildComponent (hZoomLabel);
    addChildComponent (vZoomLabel);
    addAndMakeVisible (hZoomIcon);
    addAndMakeVisible (vZoomIcon);

    auto configureSmoothSlider = [] (juce::Slider& s)
    {
        s.setSliderSnapsToMousePosition (false);
        s.setVelocityBasedMode (true);
        s.setVelocityModeParameters (0.48, 1, 0.08, false);
        s.setMouseDragSensitivity (260);
    };

    hZoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    hZoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    hZoomSlider.setRange (20.0, 220.0, 1.0);
    hZoomSlider.setSkewFactorFromMidPoint (65.0);
    configureSmoothSlider (hZoomSlider);
    hZoomSlider.setValue (pixelsPerBeat, juce::dontSendNotification);
    hZoomSlider.setTooltip ("Horizontal Zoom (Cmd + Left/Right or Cmd + Scroll)");
    hZoomSlider.onValueChange = [this] { setHorizontalZoom (hZoomSlider.getValue()); };
    addAndMakeVisible (hZoomSlider);

    vZoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    vZoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    vZoomSlider.setRange (10.0, 34.0, 0.5);
    configureSmoothSlider (vZoomSlider);
    vZoomSlider.setValue (rowHeightPx, juce::dontSendNotification);
    vZoomSlider.setTooltip ("Vertical Zoom (Cmd + Up/Down)");
    vZoomSlider.onValueChange = [this] { setVerticalZoom (static_cast<float> (vZoomSlider.getValue())); };
    addAndMakeVisible (vZoomSlider);

    // Left Piano Roll Inspector controls
    auto styleSectionTitle = [] (juce::Label& l)
    {
        l.setFont (TabLogicTheme::uiFont (9.5f, true));
        l.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
    };
    styleSectionTitle (qTitleLabel);
    styleSectionTitle (proToolsTitle);
    addAndMakeVisible (qTitleLabel);
    addAndMakeVisible (proToolsTitle);

    qGridBox.addSectionHeading ("Straight");
    qGridBox.addItem ("1/1 Note (Whole)",  1);
    qGridBox.addItem ("1/2 Note",          2);
    qGridBox.addItem ("1/4 Note",          3);
    qGridBox.addItem ("1/8 Note",          4);
    qGridBox.addItem ("1/16 Note",         5);
    qGridBox.addItem ("1/32 Note",         6);
    qGridBox.addItem ("1/64 Note",         7);
    qGridBox.addSeparator();
    qGridBox.addSectionHeading ("Triplets");
    qGridBox.addItem ("1/4 Triplet (1/4T)",  8);
    qGridBox.addItem ("1/8 Triplet (1/8T)",  9);
    qGridBox.addItem ("1/16 Triplet (1/16T)",10);
    qGridBox.addItem ("1/32 Triplet (1/32T)",11);
    qGridBox.addSeparator();
    qGridBox.addSectionHeading ("Dotted");
    qGridBox.addItem ("1/4 Dotted",        12);
    qGridBox.addItem ("1/8 Dotted",        13);
    qGridBox.addItem ("1/16 Dotted",       14);
    qGridBox.setSelectedId (5, juce::dontSendNotification); // 1/16 Note default
    qGridBox.setTooltip ("Time Quantize & Brush Tool Grid Division (Logic Pro)");
    addAndMakeVisible (qGridBox);

    qStrengthLabel.setFont (TabLogicTheme::uiFont (9.5f, false));
    qStrengthLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (qStrengthLabel);

    qStrengthValLabel.setFont (TabLogicTheme::lcdFont (10.0f));
    qStrengthValLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
    qStrengthValLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (qStrengthValLabel);

    qStrengthSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    qStrengthSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    qStrengthSlider.setRange (0.0, 100.0, 1.0);
    qStrengthSlider.setDoubleClickReturnValue (true, 100.0);
    configureSmoothSlider (qStrengthSlider);
    qStrengthSlider.setValue (100.0, juce::dontSendNotification);
    qStrengthSlider.setTooltip ("Quantize Strength (0-100%, double-click for 100%)");
    qStrengthSlider.onValueChange = [this]
    {
        const int pct = static_cast<int> (std::round (qStrengthSlider.getValue()));
        qStrengthValLabel.setText (juce::String (pct) + "%", juce::dontSendNotification);
    };
    addAndMakeVisible (qStrengthSlider);

    qSwingLabel.setFont (TabLogicTheme::uiFont (9.5f, false));
    qSwingLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (qSwingLabel);

    qSwingValLabel.setFont (TabLogicTheme::lcdFont (10.0f));
    qSwingValLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
    qSwingValLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (qSwingValLabel);

    qSwingSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    qSwingSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    qSwingSlider.setRange (0.0, 100.0, 1.0);
    qSwingSlider.setDoubleClickReturnValue (true, 50.0);
    configureSmoothSlider (qSwingSlider);
    qSwingSlider.setValue (50.0, juce::dontSendNotification);
    qSwingSlider.setTooltip ("Quantize Swing (50% = straight, 66% = triplet feel, double-click for 50%)");
    qSwingSlider.onValueChange = [this]
    {
        const int pct = static_cast<int> (std::round (qSwingSlider.getValue()));
        qSwingValLabel.setText (juce::String (pct) + "%", juce::dontSendNotification);
    };
    addAndMakeVisible (qSwingSlider);

    qApplyBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
    qApplyBtn.onClick = [this] { applyTimeQuantize(); };
    addAndMakeVisible (qApplyBtn);

    // Hidden scaleBox kept solely for API/test compatibility
    scaleBox.addItem ("Chromatic",    1);
    scaleBox.addItem ("G Major",      2);
    scaleBox.addItem ("C Major",      3);
    scaleBox.addItem ("E Minor",      4);
    scaleBox.addItem ("A Minor",      5);
    scaleBox.addItem ("D Major",      6);
    scaleBox.addItem ("G Pentatonic", 7);
    scaleBox.setSelectedId (2, juce::dontSendNotification);
    addChildComponent (scaleBox);

    // Practical Pro Editor Tools (replaces Scale Quantize clutter!)
    legatoBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelBg);
    legatoBtn.setTooltip ("Force Legato: extend each note seamlessly to the next note");
    legatoBtn.onClick = [this] { applyForceLegato(); };
    addAndMakeVisible (legatoBtn);

    humanizeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelBg);
    humanizeBtn.setTooltip ("Subtle natural velocity humanization on notes");
    humanizeBtn.onClick = [this] { applyHumanizeVelocity(); };
    addAndMakeVisible (humanizeBtn);

    autoWriteBtn.setClickingTogglesState (true);
    autoWriteBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelBg);
    autoWriteBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kRecordRed.darker (0.15f));
    autoWriteBtn.setTooltip ("Write Automation live while playing or recording (Pan, Volume, Instrument & FX)");
    autoWriteBtn.onClick = [this]
    {
        const bool writing = autoWriteBtn.getToggleState();
        edit.getAutomationRecordManager().setReadingAutomation (true);
        edit.getAutomationRecordManager().setWritingAutomation (writing);
        if (onStatusMessage)
            onStatusMessage (writing ? "Automation WRITE enabled - move Pan, Fader, or Plugin knobs while recording!"
                                     : "Automation Write OFF (Read mode active)");
    };
    addAndMakeVisible (autoWriteBtn);

    melodyneBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff8a5a26));
    melodyneBtn.setTooltip ("Open Melodyne Pitch Editor on this track (Pro Tools / ARA style inside Editor)");
    melodyneBtn.onClick = [this] { openMelodyneForSelectedTrack(); };
    addAndMakeVisible (melodyneBtn);

    // Logic Pro Left Inspector Velocity Slider (adjusts selected note(s) directly without opening Vel lane!)
    velTitleLabel.setFont (TabLogicTheme::uiFont (9.2f, true));
    velTitleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
    addAndMakeVisible (velTitleLabel);

    velValLabel.setFont (TabLogicTheme::lcdFont (10.2f));
    velValLabel.setColour (juce::Label::textColourId, logicVelocityColour (96));
    velValLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (velValLabel);

    velSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    velSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    velSlider.setRange (1.0, 127.0, 1.0);
    configureSmoothSlider (velSlider);
    velSlider.setDoubleClickReturnValue (true, 96.0);
    velSlider.setValue (96.0, juce::dontSendNotification);
    velSlider.setTooltip ("Selected Note(s) Velocity (1-127) - or Ctrl+Cmd+Drag directly on any note!");
    velSlider.onDragStart = [this]
    {
        velDragOrigins.clear();
        velSliderOriginVal = static_cast<int> (std::round (velSlider.getValue()));
        if (! selectedNotes.empty())
            for (auto* n : selectedNotes)
                velDragOrigins.push_back ({ n, n->getVelocity() });
        else if (selectedNote != nullptr)
            velDragOrigins.push_back ({ selectedNote, selectedNote->getVelocity() });
    };
    velSlider.onValueChange = [this]
    {
        if (isSyncingVelSlider) return;
        const int targetVal = juce::jlimit (1, 127, static_cast<int> (std::round (velSlider.getValue())));
        velValLabel.setText (juce::String (targetVal), juce::dontSendNotification);
        velValLabel.setColour (juce::Label::textColourId, logicVelocityColour (targetVal));

        if (! velDragOrigins.empty())
        {
            const int delta = targetVal - velSliderOriginVal;
            if (velDragOrigins.size() == 1)
                velDragOrigins[0].first->setVelocity (targetVal, nullptr);
            else
                for (const auto& [n, origV] : velDragOrigins)
                    n->setVelocity (juce::jlimit (1, 127, origV + delta), nullptr);
        }
        else if (selectedNote != nullptr)
        {
            selectedNote->setVelocity (targetVal, nullptr);
        }
        repaint();
    };
    velSlider.onDragEnd = [this]
    {
        velDragOrigins.clear();
        if (selectedNote != nullptr)
        {
            auditionNoteOn (selectedNote->getNoteNumber(), selectedNote->getVelocity());
            juce::Component::SafePointer<PianoRollView> safeThis (this);
            const int nNum = selectedNote->getNoteNumber();
            juce::Timer::callAfterDelay (180, [safeThis, nNum] { if (safeThis) safeThis->auditionNoteOff (nNum); });
        }
        updateSelectedNoteReadout();
    };
    addAndMakeVisible (velSlider);

    noteInfoLabel.setFont (TabLogicTheme::lcdFont (9.5f));
    noteInfoLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
    noteInfoLabel.setJustificationType (juce::Justification::topLeft);
    addAndMakeVisible (noteInfoLabel);

    updateToolbarColours();
    updateSelectedNoteReadout();
    startTimerHz (30);
}

PianoRollView::~PianoRollView()
{
    stopTimer();
}

void PianoRollView::updateToolbarColours()
{
    auto mark = [] (juce::TextButton& b, bool active, juce::Colour onCol)
    {
        b.setColour (juce::TextButton::buttonColourId, active ? onCol : TabLogicTheme::kPanelBg);
    };
    mark (localInspBtn,  showLocalInspector, TabLogicTheme::kMenuActive);
    mark (catchBtn,      catchPlayhead,      TabLogicTheme::kAmberTape.darker (0.25f));
    mark (snapBtn,       snapToGrid,         juce::Colour (0xff275d73));
    snapBtn.setButtonText (snapToGrid ? "Snap" : "Free");
    mark (laneToggleBtn, showControllerLane, TabLogicTheme::kForestAccent.darker (0.12f));
    mark (foldBtn,       scaleFoldEnabled,   TabLogicTheme::kForestAccent);

    inspIconBtn.setToggleState  (showLocalInspector, juce::dontSendNotification);
    laneIconBtn.setToggleState  (showControllerLane, juce::dontSendNotification);
    catchIconBtn.setToggleState (catchPlayhead,      juce::dontSendNotification);
    snapIconBtn.setToggleState  (snapToGrid,         juce::dontSendNotification);
}

void PianoRollView::setTrackIndex (int idx)
{
    selectedTrackIdx = juce::jmax (0, idx);
    selectedNote = nullptr;
    draggedNote = nullptr;
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::setHorizontalZoom (double newPxPerBeat)
{
    pixelsPerBeat = juce::jlimit (20.0, 220.0, newPxPerBeat);
    hZoomSlider.setValue (pixelsPerBeat, juce::dontSendNotification);
    setScrollBeats (scrollBeats);
    repaint();
}

void PianoRollView::setVerticalZoom (float newRowHeight)
{
    rowHeightPx = juce::jlimit (10.0f, 34.0f, newRowHeight);
    vZoomSlider.setValue (rowHeightPx, juce::dontSendNotification);
    setScrollTopNote (scrollTopNote);
    repaint();
}

double PianoRollView::getMaxBeats() const
{
    double maxBeat = edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (edit.getLength().inSeconds())).inBeats();
    for (auto* tr : te::getAudioTracks (edit))
        if (tr != nullptr)
            for (auto* c : tr->getClips())
                if (c != nullptr)
                    maxBeat = juce::jmax (maxBeat, edit.tempoSequence.toBeats (c->getPosition().getEnd()).inBeats());
    return juce::jlimit (512.0, 4096.0, std::ceil ((maxBeat + 64.0) / 16.0) * 16.0);
}

void PianoRollView::setScrollBeats (double beat)
{
    const double visibleBeats = getGridRect().getWidth() / juce::jmax (1.0, pixelsPerBeat);
    const double maxStart = juce::jmax (0.0, getMaxBeats() - visibleBeats);
    scrollBeats = juce::jlimit (0.0, maxStart, beat);
    repaint();
}

void PianoRollView::setScrollTopNote (double topNoteFloat)
{
    const double visibleRows = getGridRect().getHeight() / juce::jmax (4.0f, rowHeightPx);
    const double minTop = juce::jmin (static_cast<double> (kMaxNote), static_cast<double> (kMinNote) + visibleRows);
    scrollTopNote = juce::jlimit (minTop, static_cast<double> (kMaxNote), topNoteFloat);
    repaint();
}

void PianoRollView::setCatchEnabled (bool shouldCatch)
{
    catchPlayhead = shouldCatch;
    updateToolbarColours();
    repaint();
}

void PianoRollView::setSnapToGrid (bool enabled)
{
    snapToGrid = enabled;
    updateToolbarColours();
    if (onStatusMessage)
        onStatusMessage (snapToGrid ? "MIDI Editor Snap: ON (notes snap to grid - hold Cmd to bypass)"
                                    : "MIDI Editor Snap: OFF (free unquantized note placement & timing)");
    repaint();
}

void PianoRollView::setControllerLaneVisible (bool show)
{
    showControllerLane = show;
    laneModeBox.setVisible (show);
    updateToolbarColours();
    resized();
    repaint();
}

void PianoRollView::setScaleFoldEnabled (bool fold)
{
    scaleFoldEnabled = fold;
    if (scaleFoldEnabled && scaleBox.getSelectedId() == 1)
        scaleBox.setSelectedId (2, juce::dontSendNotification); // Auto-pick G Major if Chromatic!
    updateToolbarColours();
    repaint();
}

std::vector<int> PianoRollView::getVisiblePitchRows() const
{
    std::vector<int> rows;
    rows.reserve (static_cast<size_t> (kMaxNote - kMinNote + 1));
    if (scaleFoldEnabled)
    {
        // Logic Pro 11.2 Collapse Mode: show ONLY pitches actually played in this track's MIDI clip!
        std::set<int> usedNotes;
        if (auto* t = getSelectedTrack())
            for (auto* c : t->getClips())
                if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                    for (auto* n : mc->getSequence().getNotes())
                        usedNotes.insert (n->getNoteNumber());

        if (! usedNotes.empty())
        {
            for (int n = kMaxNote; n >= kMinNote; --n)
                if (usedNotes.count (n) > 0)
                    rows.push_back (n);
            if (! rows.empty())
                return rows;
        }
    }
    const bool foldActive = scaleFoldEnabled && (scaleBox.getSelectedId() > 1);
    for (int n = kMaxNote; n >= kMinNote; --n)
    {
        if (! foldActive || isNoteInSelectedScale (n))
            rows.push_back (n);
    }
    return rows;
}

void PianoRollView::applyStrumSelection (bool upward, double stepBeats)
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;
    std::vector<te::MidiNote*> notes;
    for (auto* n : mc->getSequence().getNotes())
        if (selectedNotes.empty() || selectedNotes.count (n) > 0)
            notes.push_back (n);
    if (notes.size() < 2) return;

    std::sort (notes.begin(), notes.end(), [upward] (const te::MidiNote* a, const te::MidiNote* b)
    {
        return upward ? (a->getNoteNumber() < b->getNoteNumber())
                      : (a->getNoteNumber() > b->getNoteNumber());
    });

    auto* um = &edit.getUndoManager();
    um->beginNewTransaction ("Strum Notes");
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const double st = notes[i]->getStartBeat().inBeats() + static_cast<double> (i) * stepBeats;
        notes[i]->setStartAndLength (te::BeatPosition::fromBeats (st), notes[i]->getLengthBeats(), um);
    }
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::applyVelocityRamp (int startVel, int endVel)
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;
    std::vector<te::MidiNote*> notes;
    for (auto* n : mc->getSequence().getNotes())
        if (selectedNotes.empty() || selectedNotes.count (n) > 0)
            notes.push_back (n);
    if (notes.size() < 2) return;

    std::sort (notes.begin(), notes.end(), [] (const te::MidiNote* a, const te::MidiNote* b)
    {
        return a->getStartBeat().inBeats() < b->getStartBeat().inBeats();
    });

    auto* um = &edit.getUndoManager();
    um->beginNewTransaction ("Velocity Ramp");
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const double t = static_cast<double> (i) / static_cast<double> (notes.size() - 1);
        const int v = juce::jlimit (1, 127, static_cast<int> (std::round (startVel + (endVel - startVel) * t)));
        notes[i]->setVelocity (v, um);
    }
    updateSelectedNoteReadout();
    repaint();
}

namespace
{
    int editorToolToId (PianoRollView::EditorTool t)
    {
        switch (t)
        {
            case PianoRollView::EditorTool::Pointer:     return 1;
            case PianoRollView::EditorTool::Pencil:      return 2;
            case PianoRollView::EditorTool::Brush:       return 3;
            case PianoRollView::EditorTool::Scissors:    return 4;
            case PianoRollView::EditorTool::Velocity:    return 5;
            case PianoRollView::EditorTool::Eraser:      return 6;
            case PianoRollView::EditorTool::ContextMenu: return 7;
        }
        return 1;
    }
}

void PianoRollView::setLeftTool (EditorTool t)
{
    leftTool = t;
    toolSelector.setTools (editorToolToId (leftTool), editorToolToId (rightTool));
}

void PianoRollView::setRightTool (EditorTool t)
{
    rightTool = t;
    toolSelector.setTools (editorToolToId (leftTool), editorToolToId (rightTool));
}

juce::String PianoRollView::detectSelectedChordName() const
{
    if (selectedNotes.size() < 3) return {};
    std::set<int> pitchClasses;
    int lowestPitch = 128;
    for (auto* n : selectedNotes)
    {
        pitchClasses.insert (((n->getNoteNumber() % 12) + 12) % 12);
        lowestPitch = juce::jmin (lowestPitch, n->getNoteNumber());
    }
    if (pitchClasses.size() < 3) return {};

    static const char* kPcNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    struct ChordDef { const char* suffix; std::initializer_list<int> ivs; };
    static const ChordDef kDefs[] = {
        { "maj9",  { 0, 2, 4, 7, 11 } },
        { "m9",    { 0, 2, 3, 7, 10 } },
        { "9",     { 0, 2, 4, 7, 10 } },
        { "add9",  { 0, 2, 4, 7 } },
        { "maj7",  { 0, 4, 7, 11 } },
        { "m7",    { 0, 3, 7, 10 } },
        { "7",     { 0, 4, 7, 10 } },
        { "m7b5",  { 0, 3, 6, 10 } },
        { "dim7",  { 0, 3, 6, 9 } },
        { "sus4",  { 0, 5, 7 } },
        { "sus2",  { 0, 2, 7 } },
        { "dim",   { 0, 3, 6 } },
        { "aug",   { 0, 4, 8 } },
        { "m",     { 0, 3, 7 } },
        { "",      { 0, 4, 7 } }
    };

    const int bassPc = lowestPitch % 12;
    auto tryRoot = [&] (int rootPc) -> juce::String
    {
        std::set<int> rel;
        for (int pc : pitchClasses)
            rel.insert ((pc - rootPc + 12) % 12);
        for (const auto& def : kDefs)
        {
            if (rel.size() != def.ivs.size()) continue;
            bool match = true;
            for (int iv : def.ivs)
                if (rel.count (iv) == 0) { match = false; break; }
            if (match)
            {
                juce::String name = juce::String (kPcNames[rootPc]) + def.suffix;
                if (rootPc != bassPc)
                    name += "/" + juce::String (kPcNames[bassPc]);
                return name;
            }
        }
        return {};
    };

    if (auto bassMatch = tryRoot (bassPc); bassMatch.isNotEmpty())
        return bassMatch;
    for (int pc : pitchClasses)
        if (pc != bassPc)
            if (auto invMatch = tryRoot (pc); invMatch.isNotEmpty())
                return invMatch;
    return {};
}

void PianoRollView::updateSelectedNoteReadout()
{
    isSyncingVelSlider = true;
    if (selectedNotes.size() > 1)
    {
        int sumV = 0;
        for (auto* n : selectedNotes) sumV += n->getVelocity();
        const int avgV = juce::jlimit (1, 127, sumV / static_cast<int> (selectedNotes.size()));
        velSlider.setValue (avgV, juce::dontSendNotification);
        velValLabel.setText (juce::String (avgV) + " avg", juce::dontSendNotification);
        velValLabel.setColour (juce::Label::textColourId, logicVelocityColour (avgV));
        const auto chord = detectSelectedChordName();
        const juce::String selHdr = chord.isNotEmpty()
            ? (chord + "  (" + juce::String (selectedNotes.size()) + " notes)")
            : (juce::String (selectedNotes.size()) + " notes selected");
        noteInfoLabel.setText (selHdr + "\nOpt+Drag: Copy | Del: Cut", juce::dontSendNotification);
        toolbarNoteLcd.setText (selHdr, juce::dontSendNotification);
    }
    else if (selectedNote != nullptr)
    {
        const int v = selectedNote->getVelocity();
        velSlider.setValue (v, juce::dontSendNotification);
        velValLabel.setText (juce::String (v), juce::dontSendNotification);
        velValLabel.setColour (juce::Label::textColourId, logicVelocityColour (v));
        juce::String s;
        s << midiNoteToName (selectedNote->getNoteNumber())
          << "  Vel " << v << "\n"
          << "Beat " << juce::String (selectedNote->getStartBeat().inBeats() + 1.0, 2)
          << " | Len " << juce::String (selectedNote->getLengthBeats().inBeats(), 2);
        noteInfoLabel.setText (s, juce::dontSendNotification);
        toolbarNoteLcd.setText (midiNoteToName (selectedNote->getNoteNumber()) + "  Vel " + juce::String (v),
                                juce::dontSendNotification);
    }
    else
    {
        velValLabel.setText ("--", juce::dontSendNotification);
        velValLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        noteInfoLabel.setText ("Drag: Box Select\nDbl-Click / Cmd: Draw", juce::dontSendNotification);
    }
    isSyncingVelSlider = false;
}

void PianoRollView::selectNotesInBeatPitchBox (double minBeat, double maxBeat, int lowPitch, int highPitch, bool addToSelection)
{
    if (! addToSelection)
    {
        selectedNotes.clear();
        selectedNote = nullptr;
    }
    if (auto* mc = getExistingMidiClip())
    {
        const double b0 = juce::jmin (minBeat, maxBeat);
        const double b1 = juce::jmax (minBeat, maxBeat);
        const int p0 = juce::jmin (lowPitch, highPitch);
        const int p1 = juce::jmax (lowPitch, highPitch);
        for (auto* n : mc->getSequence().getNotes())
        {
            const double ns = n->getStartBeat().inBeats();
            const double ne = n->getEndBeat().inBeats();
            const int np = n->getNoteNumber();
            if (ne >= b0 && ns <= b1 && np >= p0 && np <= p1)
            {
                selectedNotes.insert (n);
                selectedNote = n;
            }
        }
    }
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::copySelectedNotes()
{
    clipboardNotes.clear();
    std::vector<te::MidiNote*> src (selectedNotes.begin(), selectedNotes.end());
    if (src.empty() && selectedNote != nullptr) src.push_back (selectedNote);
    if (src.empty()) return;

    double minStart = src.front()->getStartBeat().inBeats();
    for (auto* n : src) minStart = juce::jmin (minStart, n->getStartBeat().inBeats());

    for (auto* n : src)
        clipboardNotes.push_back ({ n->getStartBeat().inBeats() - minStart,
                                    n->getLengthBeats().inBeats(),
                                    n->getNoteNumber(),
                                    n->getVelocity(),
                                    n->getColour() });
    if (onStatusMessage)
        onStatusMessage ("Copied " + juce::String (static_cast<int> (clipboardNotes.size())) + " MIDI note(s)");
}

void PianoRollView::deleteSelectedNotes()
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;
    std::vector<te::MidiNote*> toDel (selectedNotes.begin(), selectedNotes.end());
    if (toDel.empty() && selectedNote != nullptr) toDel.push_back (selectedNote);
    if (toDel.empty()) return;

    auto* um = &edit.getUndoManager();
    um->beginNewTransaction ("Delete MIDI Notes");
    selectedNotes.clear();
    selectedNote = nullptr;
    for (auto* n : toDel)
        mc->getSequence().removeNote (*n, um);
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::toggleMuteSelectedNotes()
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;
    std::vector<te::MidiNote*> targets (selectedNotes.begin(), selectedNotes.end());
    if (targets.empty() && selectedNote != nullptr) targets.push_back (selectedNote);
    if (targets.empty()) return;

    bool anyUnmuted = false;
    for (auto* n : targets)
        if (! n->isMute()) { anyUnmuted = true; break; }

    auto* um = &edit.getUndoManager();
    um->beginNewTransaction (anyUnmuted ? "Mute MIDI Notes" : "Unmute MIDI Notes");
    for (auto* n : targets)
        n->setMute (anyUnmuted, um);
    updateSelectedNoteReadout();
    repaint();
    if (onStatusMessage)
        onStatusMessage (juce::String (anyUnmuted ? "Muted " : "Unmuted ") + juce::String (static_cast<int> (targets.size())) + " MIDI note(s)");
}

void PianoRollView::setScaleHighlightEnabled (bool enabled)
{
    showScaleHighlight = enabled;
    repaint();
}

void PianoRollView::applyVelocityRampBetweenBeats (double beatA, int velA, double beatB, int velB)
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;
    const double minB = juce::jmin (beatA, beatB);
    const double maxB = juce::jmax (beatA, beatB);
    const int vStart = (beatA <= beatB) ? velA : velB;
    const int vEnd   = (beatA <= beatB) ? velB : velA;
    const double span = juce::jmax (1e-4, maxB - minB);

    const bool filterSel = ! selectedNotes.empty();
    for (auto* n : mc->getSequence().getNotes())
    {
        if (filterSel && selectedNotes.count (n) == 0) continue;
        const double b = n->getStartBeat().inBeats();
        if (b >= minB - 0.08 && b <= maxB + 0.08)
        {
            const double t = juce::jlimit (0.0, 1.0, (b - minB) / span);
            const int v = juce::jlimit (1, 127, juce::roundToInt (static_cast<double> (vStart) + t * static_cast<double> (vEnd - vStart)));
            n->setVelocity (v, nullptr);
        }
    }
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::cutSelectedNotes()
{
    copySelectedNotes();
    deleteSelectedNotes();
}

void PianoRollView::pasteNotesAtPlayhead()
{
    if (clipboardNotes.empty()) return;
    auto* mc = getOrCreateMidiClip();
    if (mc == nullptr) return;

    const double bpm = juce::jmax (20.0, edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
    const double pasteBeat = juce::jmax (0.0, edit.getTransport().getPosition().inSeconds() * (bpm / 60.0));
    auto* um = &edit.getUndoManager();
    um->beginNewTransaction ("Paste MIDI Notes");

    selectedNotes.clear();
    selectedNote = nullptr;
    for (const auto& cn : clipboardNotes)
    {
        if (auto* added = mc->getSequence().addNote (cn.pitch,
                                                     te::BeatPosition::fromBeats (pasteBeat + cn.relBeat),
                                                     te::BeatDuration::fromBeats (cn.lengthBeats),
                                                     cn.velocity, cn.colour, um))
        {
            selectedNotes.insert (added);
            selectedNote = added;
        }
    }
    updateSelectedNoteReadout();
    repaint();
    if (onStatusMessage)
        onStatusMessage ("Pasted " + juce::String (static_cast<int> (clipboardNotes.size())) + " note(s) at playhead");
}

void PianoRollView::duplicateSelectedNotes()
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;
    std::vector<te::MidiNote*> src (selectedNotes.begin(), selectedNotes.end());
    if (src.empty() && selectedNote != nullptr) src.push_back (selectedNote);
    if (src.empty()) return;

    double minStart = src.front()->getStartBeat().inBeats();
    double maxEnd   = src.front()->getEndBeat().inBeats();
    for (auto* n : src)
    {
        minStart = juce::jmin (minStart, n->getStartBeat().inBeats());
        maxEnd   = juce::jmax (maxEnd,   n->getEndBeat().inBeats());
    }
    const double span = juce::jmax (getQuantizeGridBeats(), std::ceil ((maxEnd - minStart) / getQuantizeGridBeats()) * getQuantizeGridBeats());

    auto* um = &edit.getUndoManager();
    um->beginNewTransaction ("Duplicate MIDI Notes");
    selectedNotes.clear();
    selectedNote = nullptr;
    for (auto* n : src)
    {
        if (auto* added = mc->getSequence().addNote (n->getNoteNumber(),
                                                     te::BeatPosition::fromBeats (n->getStartBeat().inBeats() + span),
                                                     n->getLengthBeats(),
                                                     n->getVelocity(), n->getColour(), um))
        {
            selectedNotes.insert (added);
            selectedNote = added;
        }
    }
    updateSelectedNoteReadout();
    repaint();
    if (onStatusMessage)
        onStatusMessage ("Duplicated " + juce::String (static_cast<int> (selectedNotes.size())) + " note(s)");
}

void PianoRollView::nudgeSelectionBeats (double deltaBeats)
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr || std::abs (deltaBeats) < 1e-6) return;
    std::vector<te::MidiNote*> targets (selectedNotes.begin(), selectedNotes.end());
    if (targets.empty() && selectedNote != nullptr) targets.push_back (selectedNote);
    if (targets.empty()) return;

    auto* um = &edit.getUndoManager();
    um->beginNewTransaction ("Nudge MIDI Notes");
    const double maxB = getMaxBeats();
    for (auto* n : targets)
    {
        const double len = n->getLengthBeats().inBeats();
        const double nextStart = juce::jlimit (0.0, juce::jmax (0.0, maxB - len), n->getStartBeat().inBeats() + deltaBeats);
        n->setStartAndLength (te::BeatPosition::fromBeats (nextStart), te::BeatDuration::fromBeats (len), um);
    }
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::selectAllNotes()
{
    selectedNotes.clear();
    selectedNote = nullptr;
    if (auto* mc = getExistingMidiClip())
    {
        for (auto* n : mc->getSequence().getNotes())
        {
            selectedNotes.insert (n);
            selectedNote = n;
        }
    }
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::applyForceLegato()
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;

    std::vector<te::MidiNote*> targets;
    for (auto* n : mc->getSequence().getNotes())
        if (selectedNotes.empty() || selectedNotes.count (n) > 0)
            targets.push_back (n);

    std::sort (targets.begin(), targets.end(), [] (te::MidiNote* a, te::MidiNote* b)
    {
        return a->getStartBeat().inBeats() < b->getStartBeat().inBeats();
    });

    for (size_t i = 0; i + 1 < targets.size(); ++i)
    {
        const double startA = targets[i]->getStartBeat().inBeats();
        double nextStart = -1.0;
        for (size_t j = i + 1; j < targets.size(); ++j)
        {
            const double sb = targets[j]->getStartBeat().inBeats();
            if (sb > startA + 0.01)
            {
                nextStart = sb;
                break;
            }
        }
        if (nextStart > startA + 0.05)
        {
            targets[i]->setStartAndLength (te::BeatPosition::fromBeats (startA),
                                           te::BeatDuration::fromBeats (nextStart - startA),
                                           nullptr);
        }
    }
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::applyHumanizeVelocity()
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;

    auto& rng = juce::Random::getSystemRandom();
    for (auto* n : mc->getSequence().getNotes())
    {
        if (selectedNotes.empty() || selectedNotes.count (n) > 0)
        {
            const int delta = rng.nextInt (17) - 8;
            const double timeJitter = (rng.nextDouble() - 0.5) * 0.06; // subtle Logic Humanize feel
            n->setVelocity (juce::jlimit (12, 127, n->getVelocity() + delta), nullptr);
            n->setStartAndLength (te::BeatPosition::fromBeats (juce::jmax (0.0, n->getStartBeat().inBeats() + timeJitter)),
                                  n->getLengthBeats(), nullptr);
        }
    }
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::applyFixedVelocity (int velocity)
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;
    const int v = juce::jlimit (1, 127, velocity);
    for (auto* n : mc->getSequence().getNotes())
        if (selectedNotes.empty() || selectedNotes.count (n) > 0)
            n->setVelocity (v, nullptr);
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::applyScaleSpeed (double factor)
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr || factor <= 0.01) return;

    std::vector<te::MidiNote*> targets;
    for (auto* n : mc->getSequence().getNotes())
        if (selectedNotes.empty() || selectedNotes.count (n) > 0)
            targets.push_back (n);
    if (targets.empty()) return;

    double minStart = targets.front()->getStartBeat().inBeats();
    for (auto* n : targets)
        minStart = juce::jmin (minStart, n->getStartBeat().inBeats());

    for (auto* n : targets)
    {
        const double rel = n->getStartBeat().inBeats() - minStart;
        const double newStart = juce::jmax (0.0, minStart + rel * factor);
        const double newLen   = juce::jmax (0.125, n->getLengthBeats().inBeats() * factor);
        n->setStartAndLength (te::BeatPosition::fromBeats (newStart),
                              te::BeatDuration::fromBeats (newLen), nullptr);
    }
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::applyReverseNotes()
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;

    std::vector<te::MidiNote*> targets;
    for (auto* n : mc->getSequence().getNotes())
        if (selectedNotes.empty() || selectedNotes.count (n) > 0)
            targets.push_back (n);
    if (targets.size() < 2) return;

    double minStart = targets.front()->getStartBeat().inBeats();
    double maxEnd   = targets.front()->getEndBeat().inBeats();
    for (auto* n : targets)
    {
        minStart = juce::jmin (minStart, n->getStartBeat().inBeats());
        maxEnd   = juce::jmax (maxEnd,   n->getEndBeat().inBeats());
    }

    for (auto* n : targets)
    {
        const double len = n->getLengthBeats().inBeats();
        const double mirrored = minStart + (maxEnd - n->getEndBeat().inBeats());
        n->setStartAndLength (te::BeatPosition::fromBeats (juce::jmax (0.0, mirrored)),
                              te::BeatDuration::fromBeats (len), nullptr);
    }
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::applyInvertPitch()
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;

    std::vector<te::MidiNote*> targets;
    for (auto* n : mc->getSequence().getNotes())
        if (selectedNotes.empty() || selectedNotes.count (n) > 0)
            targets.push_back (n);
    if (targets.size() < 2) return;

    int minN = 127, maxN = 0;
    for (auto* n : targets)
    {
        minN = juce::jmin (minN, n->getNoteNumber());
        maxN = juce::jmax (maxN, n->getNoteNumber());
    }
    const int pivotSum = minN + maxN;
    for (auto* n : targets)
        n->setNoteNumber (juce::jlimit (kMinNote, kMaxNote, pivotSum - n->getNoteNumber()), nullptr);
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::setQuantizeStrength (double percent)
{
    const double clamped = juce::jlimit (0.0, 100.0, std::round (percent));
    qStrengthSlider.setValue (clamped, juce::dontSendNotification);
    qStrengthValLabel.setText (juce::String (static_cast<int> (clamped)) + "%", juce::dontSendNotification);
    updateToolbarColours();
    repaint();
}

void PianoRollView::setQuantizeSwing (double percent)
{
    const double clamped = juce::jlimit (0.0, 100.0, std::round (percent));
    qSwingSlider.setValue (clamped, juce::dontSendNotification);
    qSwingValLabel.setText (juce::String (static_cast<int> (clamped)) + "%", juce::dontSendNotification);
    repaint();
}

void PianoRollView::setQuantizeGridId (int id)
{
    qGridBox.setSelectedId (juce::jlimit (1, 14, id), juce::dontSendNotification);
}

double PianoRollView::getQuantizeGridBeats() const
{
    switch (qGridBox.getSelectedId())
    {
        case 1:  return 4.0;         // 1/1 Whole
        case 2:  return 2.0;         // 1/2
        case 3:  return 1.0;         // 1/4
        case 4:  return 0.5;         // 1/8
        case 5:  return 0.25;        // 1/16
        case 6:  return 0.125;       // 1/32
        case 7:  return 0.0625;      // 1/64
        case 8:  return 2.0 / 3.0;   // 1/4T
        case 9:  return 1.0 / 3.0;   // 1/8T
        case 10: return 1.0 / 6.0;   // 1/16T
        case 11: return 1.0 / 12.0;  // 1/32T
        case 12: return 1.5;         // 1/4 Dotted
        case 13: return 0.75;        // 1/8 Dotted
        case 14: return 0.375;       // 1/16 Dotted
        default: return 0.25;
    }
}

void PianoRollView::applyTimeQuantize()
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;

    const double gridBeats = getQuantizeGridBeats();

    const double strength = juce::jlimit (0.0, 1.0, qStrengthSlider.getValue() / 100.0);
    // Logic Pro Q-Swing: 50% = straight, 66.7% = triplet swing on odd subdivisions
    const double swingOffset = ((qSwingSlider.getValue() - 50.0) / 50.0) * (gridBeats * 0.5);
    const bool useSelection = ! selectedNotes.empty();
    auto* um = &edit.getUndoManager();
    um->beginNewTransaction ("Time Quantize");

    for (auto* n : mc->getSequence().getNotes())
    {
        if (useSelection && selectedNotes.count (n) == 0)
            continue;
        const double orig = n->getStartBeat().inBeats();
        const int stepIdx = static_cast<int> (std::round (orig / gridBeats));
        double target = static_cast<double> (stepIdx) * gridBeats;
        if ((stepIdx & 1) != 0)
            target += swingOffset;
        const double finalBeat = juce::jmax (0.0, orig + (target - orig) * strength);
        n->setStartAndLength (te::BeatPosition::fromBeats (finalBeat), n->getLengthBeats(), um);
    }
    updateSelectedNoteReadout();
    repaint();
}

bool PianoRollView::isNoteInSelectedScale (int midiNote) const
{
    const uint16_t mask = exactScaleMask (scaleBox.getSelectedId());
    const int pc = ((midiNote % 12) + 12) % 12;
    return (mask & (1u << pc)) != 0;
}

int PianoRollView::snapNoteToSelectedScale (int midiNote) const
{
    if (isNoteInSelectedScale (midiNote))
        return midiNote;

    for (int offset = 1; offset <= 6; ++offset)
    {
        if (midiNote + offset <= kMaxNote && isNoteInSelectedScale (midiNote + offset))
            return midiNote + offset;
        if (midiNote - offset >= kMinNote && isNoteInSelectedScale (midiNote - offset))
            return midiNote - offset;
    }
    return midiNote;
}

void PianoRollView::applyScaleQuantize()
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;

    for (auto* n : mc->getSequence().getNotes())
        n->setNoteNumber (snapNoteToSelectedScale (n->getNoteNumber()), nullptr);

    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::transposeSelection (int semitones)
{
    auto* mc = getExistingMidiClip();
    if (mc == nullptr) return;
    auto* um = &edit.getUndoManager();
    um->beginNewTransaction ("Transpose Notes");

    if (! selectedNotes.empty())
    {
        for (auto* n : selectedNotes)
            n->setNoteNumber (juce::jlimit (kMinNote, kMaxNote, n->getNoteNumber() + semitones), um);
    }
    else if (selectedNote != nullptr)
    {
        selectedNote->setNoteNumber (juce::jlimit (kMinNote, kMaxNote, selectedNote->getNoteNumber() + semitones), um);
    }
    else
    {
        for (auto* n : mc->getSequence().getNotes())
            n->setNoteNumber (juce::jlimit (kMinNote, kMaxNote, n->getNoteNumber() + semitones), um);
    }
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::timerCallback()
{
    if (! isVisible())
        return;

    // Logic Pro Catch Playhead: auto-scroll horizontally to keep playhead visible while playing
    if (catchPlayhead && edit.getTransport().isPlaying())
    {
        const double bpm = juce::jmax (20.0, edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
        const double playBeat = edit.getTransport().getPosition().inSeconds() * (bpm / 60.0);
        const double visibleBeats = getGridRect().getWidth() / juce::jmax (1.0, pixelsPerBeat);
        if (playBeat < scrollBeats || playBeat > scrollBeats + visibleBeats * 0.85)
            setScrollBeats (juce::jmax (0.0, playBeat - visibleBeats * 0.15));
    }

    repaint();
}

float PianoRollView::getLeftOriginX() const
{
    return showLocalInspector ? kLocalInspW : 0.0f;
}

juce::Rectangle<float> PianoRollView::getRulerRect() const
{
    const float x = getLeftOriginX() + kKeyColW;
    const float w = juce::jmax (40.0f, static_cast<float> (getWidth()) - x);
    return { x, kTopBarH, w, kRulerH };
}

juce::Rectangle<float> PianoRollView::getKeyboardRect() const
{
    const float x = getLeftOriginX();
    const float y = kTopBarH + kRulerH;
    const float laneSpace = showControllerLane ? kLaneH : 0.0f;
    const float h = juce::jmax (40.0f, static_cast<float> (getHeight()) - y - laneSpace);
    return { x, y, kKeyColW, h };
}

juce::Rectangle<float> PianoRollView::getGridRect() const
{
    const float x = getLeftOriginX() + kKeyColW;
    const float y = kTopBarH + kRulerH;
    const float w = juce::jmax (40.0f, static_cast<float> (getWidth()) - x);
    const float laneSpace = showControllerLane ? kLaneH : 0.0f;
    const float h = juce::jmax (40.0f, static_cast<float> (getHeight()) - y - laneSpace);
    return { x, y, w, h };
}

juce::Rectangle<float> PianoRollView::getLaneRect() const
{
    auto grid = getGridRect();
    return { grid.getX(), grid.getBottom(), grid.getWidth(), showControllerLane ? kLaneH : 0.0f };
}

double PianoRollView::xToBeat (float x) const
{
    auto grid = getGridRect();
    return juce::jlimit (0.0, getMaxBeats(), scrollBeats + static_cast<double> (x - grid.getX()) / juce::jmax (1.0, pixelsPerBeat));
}

float PianoRollView::beatToX (double beat) const
{
    auto grid = getGridRect();
    return grid.getX() + static_cast<float> ((beat - scrollBeats) * pixelsPerBeat);
}

int PianoRollView::yToNoteNumber (float y) const
{
    auto grid = getGridRect();
    if (scaleFoldEnabled && scaleBox.getSelectedId() > 1)
    {
        const auto rows = getVisiblePitchRows();
        if (! rows.empty())
        {
            const int topIdx = juce::jlimit (0, static_cast<int> (rows.size()) - 1,
                static_cast<int> (std::round ((static_cast<double> (kMaxNote) - scrollTopNote) * (static_cast<double> (rows.size()) / static_cast<double> (kMaxNote - kMinNote + 1)))));
            const int rowIdx = juce::jlimit (0, static_cast<int> (rows.size()) - 1,
                topIdx + static_cast<int> (std::floor (static_cast<double> (y - grid.getY()) / static_cast<double> (rowHeightPx))));
            return rows[static_cast<size_t> (rowIdx)];
        }
    }
    const int n = static_cast<int> (std::floor (scrollTopNote - static_cast<double> (y - grid.getY()) / static_cast<double> (rowHeightPx)));
    return juce::jlimit (kMinNote, kMaxNote, n);
}

float PianoRollView::noteToY (int noteNum) const
{
    auto grid = getGridRect();
    if (scaleFoldEnabled && scaleBox.getSelectedId() > 1)
    {
        const auto rows = getVisiblePitchRows();
        if (! rows.empty())
        {
            const int topIdx = juce::jlimit (0, static_cast<int> (rows.size()) - 1,
                static_cast<int> (std::round ((static_cast<double> (kMaxNote) - scrollTopNote) * (static_cast<double> (rows.size()) / static_cast<double> (kMaxNote - kMinNote + 1)))));
            // Find exact row or closest scale row
            int matchIdx = 0;
            int bestDist = 999;
            for (int i = 0; i < static_cast<int> (rows.size()); ++i)
            {
                const int d = std::abs (rows[static_cast<size_t> (i)] - noteNum);
                if (d < bestDist) { bestDist = d; matchIdx = i; }
            }
            return grid.getY() + static_cast<float> (matchIdx - topIdx) * rowHeightPx;
        }
    }
    return grid.getY() + static_cast<float> ((scrollTopNote - static_cast<double> (noteNum)) * static_cast<double> (rowHeightPx));
}

int PianoRollView::activeControllerNumber() const
{
    return laneMode == LaneMode::Sustain ? 64 : 1;
}

te::AudioTrack* PianoRollView::getSelectedTrack() const
{
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (tracks.isEmpty()) return nullptr;
    return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
}

te::MidiClip* PianoRollView::getExistingMidiClip() const
{
    auto* track = getSelectedTrack();
    if (track == nullptr) return nullptr;
    for (auto* c : track->getClips())
        if (auto* mc = dynamic_cast<te::MidiClip*> (c))
            return mc;
    return nullptr;
}

te::MidiClip* PianoRollView::getOrCreateMidiClip() const
{
    if (auto* existing = getExistingMidiClip())
        return existing;
    auto* track = getSelectedTrack();
    if (track == nullptr) return nullptr;

    te::TimeRange range (te::TimePosition::fromSeconds (0.0),
                         edit.tempoSequence.toTime (te::BeatPosition::fromBeats (16.0)));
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

    for (int i = mc.getSequence().getNotes().size(); --i >= 0;)
    {
        auto* n = mc.getSequence().getNotes().getUnchecked (i);
        const float nx = beatToX (n->getStartBeat().inBeats());
        const float nw = juce::jmax (8.0f, beatToX (n->getEndBeat().inBeats()) - nx);
        const float ny = noteToY (n->getNoteNumber()) + 1.0f;
        const float nh = juce::jmax (5.0f, rowHeightPx - 2.0f);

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

te::AutomatableParameter* PianoRollView::getActiveAutoParam() const
{
    auto* t = getSelectedTrack();
    if (t == nullptr) return nullptr;
    if (laneMode == LaneMode::Pan)
        return t->getVolumePlugin() != nullptr ? t->getVolumePlugin()->panParam.get() : nullptr;
    if (laneMode == LaneMode::TrackVolume)
        return t->getVolumePlugin() != nullptr ? t->getVolumePlugin()->volParam.get() : nullptr;
    if (laneMode == LaneMode::PluginParam)
        return customAutoParam.get();
    return nullptr;
}

void PianoRollView::openPluginParamPicker()
{
    auto* t = getSelectedTrack();
    if (t == nullptr) return;

    juce::PopupMenu m;
    m.addSectionHeader ("AUTOMATE INSTRUMENT / FX PARAMETER");
    std::vector<te::AutomatableParameter::Ptr> flatParams;
    std::vector<juce::String> flatNames;

    int addedPlugs = 0;
    for (auto* p : t->pluginList)
    {
        auto* ext = dynamic_cast<te::ExternalPlugin*> (p);
        if (ext == nullptr) continue;
        juce::PopupMenu sub;
        const auto params = ext->getAutomatableParameters();
        const int cap = juce::jmin (40, params.size());
        for (int i = 0; i < cap; ++i)
        {
            const int id = 100 + static_cast<int> (flatParams.size());
            flatParams.push_back (params[i]);
            flatNames.push_back (ext->getName() + ": " + params[i]->getParameterName());
            sub.addItem (id, params[i]->getParameterName());
        }
        if (cap > 0)
        {
            m.addSubMenu (ext->getName(), sub);
            ++addedPlugs;
        }
    }
    if (addedPlugs == 0)
        m.addItem (9999, "Load an Instrument or FX plugin on this track first", false);

    juce::Component::SafePointer<PianoRollView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&laneModeBox),
                     [safeThis, flatParams, flatNames] (int id)
    {
        if (safeThis == nullptr) return;
        const int idx = id - 100;
        if (idx >= 0 && idx < static_cast<int> (flatParams.size()))
        {
            safeThis->customAutoParam = flatParams[static_cast<size_t> (idx)];
            safeThis->customAutoParamLabel = flatNames[static_cast<size_t> (idx)];
            safeThis->laneMode = LaneMode::PluginParam;
            safeThis->edit.getAutomationRecordManager().setReadingAutomation (true);
            safeThis->repaint();
        }
        else
        {
            safeThis->laneModeBox.setSelectedId (1, juce::dontSendNotification);
            safeThis->laneMode = LaneMode::Velocity;
        }
    });
}

void PianoRollView::openMelodyneForSelectedTrack()
{
    auto* t = getSelectedTrack();
    if (t == nullptr) return;
    juce::String err;
    if (auto* mel = TabLogicPluginSlots::openOrInsertMelodyne (edit, *t, true, &err))
    {
        if (onMixChanged) onMixChanged();
        if (onStatusMessage)
            onStatusMessage ("Opened " + mel->getName() + " Pitch Editor on " + t->getName());
    }
    else if (onStatusMessage)
    {
        onStatusMessage (err.isNotEmpty() ? err : "Melodyne plugin not found.");
    }
}

void PianoRollView::applyLaneEditAt (juce::Point<float> pos, bool eraseMode)
{
    auto lane = getLaneRect();
    const float topPad = 8.0f;
    const float botPad = 8.0f;
    const float usableH = juce::jmax (10.0f, lane.getHeight() - topPad - botPad);
    const float normY = juce::jlimit (0.0f, 1.0f, 1.0f - (pos.y - (lane.getY() + topPad)) / usableH);

    // Track Pan / Volume / Instrument & FX Plugin Parameter Automation Curve Editing!
    if (laneMode == LaneMode::Pan || laneMode == LaneMode::TrackVolume || laneMode == LaneMode::PluginParam)
    {
        auto* param = getActiveAutoParam();
        if (param == nullptr) return;
        const double rawBeat = juce::jmax (0.0, xToBeat (pos.x));
        const double snappedBeat = snapToGrid ? (std::round (rawBeat * 4.0) * 0.25) : rawBeat;
        const auto tPos = edit.tempoSequence.toTime (te::BeatPosition::fromBeats (snappedBeat));
        auto& curve = param->getCurve();
        const auto range = param->getValueRange();
        const float val = range.getStart() + normY * range.getLength();

        // Remove nearby point within ~1/8 beat so dragging updates smoothly
        const double tolSec = 0.08;
        for (int i = curve.getNumPoints(); --i >= 0;)
        {
            if (std::abs (curve.getPointTime (i).inSeconds() - tPos.inSeconds()) < tolSec)
                curve.removePoint (i, nullptr);
        }
        if (! eraseMode)
            curve.addPoint (tPos, val, 0.0f, nullptr);

        edit.getAutomationRecordManager().setReadingAutomation (true);
        repaint();
        return;
    }

    auto* mc = (laneMode == LaneMode::Velocity || eraseMode)
                   ? getExistingMidiClip()
                   : getOrCreateMidiClip();
    if (mc == nullptr)
        return;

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
            selectedNote = target;
        }
        if (target != nullptr)
        {
            target->setVelocity (juce::jmax (1, val7), nullptr);
            updateSelectedNoteReadout();
        }
    }
    else
    {
        const int ccNum = activeControllerNumber();
        const double rawBeat = xToBeat (pos.x);
        const double snappedBeat = juce::jlimit (0.0, getMaxBeats() - 0.125,
                                                 snapToGrid ? (std::round (rawBeat * 4.0) * 0.25) : rawBeat);

        mc->getSequence().removeControllersBetween (
            ccNum,
            te::BeatPosition::fromBeats (juce::jmax (0.0, snappedBeat - 0.12)),
            te::BeatPosition::fromBeats (snappedBeat + 0.12),
            nullptr);

        if (! eraseMode)
        {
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

    // Top local toolbar + amber tape thread
    g.setColour (TabLogicTheme::kPanelBg);
    g.fillRect (0.0f, 0.0f, bounds.getWidth(), kTopBarH);
    TabLogicTheme::drawTapeThread (g, 0.0f, kTopBarH - 2.0f, bounds.getWidth());

    // Optional Left Piano Roll Inspector background + Logic Pro Velocity Spectrum Legend
    if (showLocalInspector)
    {
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRect (0.0f, kTopBarH, kLocalInspW, bounds.getHeight() - kTopBarH);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawVerticalLine (static_cast<int> (kLocalInspW - 1.0f), kTopBarH, bounds.getHeight());

        if (! velLegendBounds.isEmpty())
        {
            juce::ColourGradient spec (logicVelocityColour (1), velLegendBounds.getX(), velLegendBounds.getY(),
                                       logicVelocityColour (127), velLegendBounds.getRight(), velLegendBounds.getY(), false);
            spec.addColour (0.28, logicVelocityColour (36));
            spec.addColour (0.50, logicVelocityColour (64));
            spec.addColour (0.69, logicVelocityColour (88));
            spec.addColour (0.85, logicVelocityColour (108));
            g.setGradientFill (spec);
            g.fillRoundedRectangle (velLegendBounds, 2.5f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawRoundedRectangle (velLegendBounds, 2.5f, 0.7f);
        }
    }

    auto ruler = getRulerRect();
    auto kb    = getKeyboardRect();
    auto grid  = getGridRect();
    auto lane  = getLaneRect();

    const double bpm = juce::jmax (20.0, edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
    const double visibleBeats = grid.getWidth() / juce::jmax (1.0, pixelsPerBeat);
    const double endVisibleBeat = juce::jmin (getMaxBeats(), scrollBeats + visibleBeats + 1.0);

    // 1. Dedicated Piano Roll Bar/Beat Ruler (with Cycle bar highlight!)
    g.setColour (TabLogicTheme::kHeaderBg);
    g.fillRect (getLeftOriginX(), kTopBarH, bounds.getWidth() - getLeftOriginX(), kRulerH);
    g.setColour (TabLogicTheme::kMutedCream);
    g.setFont (TabLogicTheme::uiFont (9.5f, true));
    g.drawText ("PITCH", static_cast<int> (getLeftOriginX()) + 4, static_cast<int> (kTopBarH),
                static_cast<int> (kKeyColW) - 8, static_cast<int> (kRulerH), juce::Justification::centred);

    // Cycle highlight inside Piano Roll Ruler (DarkStudio / Logic Pro glowing bracket + corner flags!)
    auto& transport = edit.getTransport();
    const auto loopRange = transport.getLoopRange();
    float loopCurtainX1 = -1.0f, loopCurtainX2 = -1.0f;
    if (loopRange.getLength().inSeconds() > 0.05)
    {
        const double loopStartBeat = loopRange.getStart().inSeconds() * (bpm / 60.0);
        const double loopEndBeat   = loopRange.getEnd().inSeconds() * (bpm / 60.0);
        const float lx1 = juce::jmax (ruler.getX(), beatToX (loopStartBeat));
        const float lx2 = juce::jmin (ruler.getRight(), beatToX (loopEndBeat));
        if (lx2 > lx1)
        {
            loopCurtainX1 = lx1;
            loopCurtainX2 = lx2;
            g.setColour (transport.looping ? TabLogicTheme::kAmberTape.withAlpha (0.88f)
                                           : TabLogicTheme::kAmberTape.withAlpha (0.24f));
            g.fillRoundedRectangle (lx1, ruler.getY() + 1.0f, lx2 - lx1, 5.5f, 2.0f);
            if (transport.looping)
            {
                juce::Path fl, fr;
                fl.addTriangle (lx1, ruler.getY() + 1.0f, lx1 + 6.0f, ruler.getY() + 1.0f, lx1, ruler.getY() + 9.0f);
                fr.addTriangle (lx2, ruler.getY() + 1.0f, lx2 - 6.0f, ruler.getY() + 1.0f, lx2, ruler.getY() + 9.0f);
                g.setColour (TabLogicTheme::kLcdText);
                g.fillPath (fl);
                g.fillPath (fr);
            }
        }
    }

    // 2. Clipped Piano Keys & Pitch Rows (with Scale Quantize shading!)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (kb.getUnion (grid).toNearestInt());

        const auto pitchRows = getVisiblePitchRows();
        const bool shadeScale = showScaleHighlight && (scaleBox.getSelectedId() > 1);

        for (int n : pitchRows)
        {
            const float y = noteToY (n);
            if (y + rowHeightPx < grid.getY() - 2.0f || y > grid.getBottom() + 2.0f)
                continue;
            const int pc = ((n % 12) + 12) % 12;
            const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
            const bool inScale = isNoteInSelectedScale (n);

            // Grid row background shading (alternating octave tint + black-key vs in-scale shading like Logic Pro 11)
            const bool altOctave = (((n / 12) % 2) == 0);
            if (isBlack)
                g.setColour (TabLogicTheme::kPanelDark.withAlpha (altOctave ? 0.58f : 0.48f));
            else if (shadeScale && inScale)
                g.setColour (TabLogicTheme::kForestAccent.withAlpha (altOctave ? 0.09f : 0.06f));
            else
                g.setColour (altOctave ? TabLogicTheme::kForestBg.brighter (0.035f) : TabLogicTheme::kForestBg);
            g.fillRect (grid.getX(), y, grid.getWidth(), rowHeightPx);
            if (pc == 0)
            {
                g.setColour (TabLogicTheme::kCreamText.withAlpha (0.14f));
                g.drawHorizontalLine (juce::roundToInt (y + rowHeightPx - 0.5f), grid.getX(), grid.getRight());
            }

            // Clean Logic Pro Realistic Piano Keyboard Column (crisp ivory + inset ebony keys + clean C-octave labels!)
            const bool hovered = (n == hoveredKeyNote);
            juce::Rectangle<float> keyRect (kb.getX(), y, kb.getWidth() - 1.0f, rowHeightPx);
            if (hovered)
            {
                g.setColour (TabLogicTheme::kAmberTape);
                g.fillRect (keyRect);
            }
            else if (isBlack)
            {
                // White ivory backing on right third + raised dark ebony black key on left 64% (just like Logic Pro!)
                g.setColour (TabLogicTheme::kCreamText.withAlpha (0.86f));
                g.fillRect (keyRect);
                auto blackKeyR = keyRect.withWidth (keyRect.getWidth() * 0.64f);
                juce::ColourGradient ebGrad (TabLogicTheme::kPanelDark.brighter (0.14f), blackKeyR.getX(), y,
                                             TabLogicTheme::kForestBg.darker (0.35f), blackKeyR.getRight(), y, false);
                g.setGradientFill (ebGrad);
                g.fillRoundedRectangle (blackKeyR.withTrimmedTop (0.5f).withTrimmedBottom (0.5f), 2.0f);
                g.setColour (juce::Colours::black.withAlpha (0.45f));
                g.drawRoundedRectangle (blackKeyR.withTrimmedTop (0.5f).withTrimmedBottom (0.5f), 2.0f, 0.8f);
            }
            else
            {
                // Warm ivory key gradient
                juce::ColourGradient ivGrad (TabLogicTheme::kCreamText.withAlpha (0.95f), keyRect.getX(), y,
                                             TabLogicTheme::kMutedCream.withAlpha (0.88f), keyRect.getRight(), y, false);
                g.setGradientFill (ivGrad);
                g.fillRect (keyRect);
            }

            // Scale dot on piano key if scale quantize active
            if (shadeScale && inScale && rowHeightPx >= 10.0f)
            {
                g.setColour (TabLogicTheme::kForestAccent);
                g.fillEllipse (kb.getX() + 4.0f, y + rowHeightPx * 0.5f - 2.0f, 4.0f, 4.0f);
            }

            g.setColour (TabLogicTheme::kForestBg.withAlpha (pc == 0 || pc == 5 ? 0.55f : 0.25f));
            g.drawHorizontalLine (static_cast<int> (y + rowHeightPx), kb.getX(), grid.getRight());

            // Logic Pro clean octave markers: label ONLY C notes (C2, C3, C4, C5...) or hovered key!
            if (pc == 0 || hovered)
            {
                g.setColour (hovered ? TabLogicTheme::kForestBg : TabLogicTheme::kForestBg.darker (0.2f));
                g.setFont (TabLogicTheme::uiFont (juce::jlimit (8.5f, 10.5f, rowHeightPx * 0.58f), true));
                g.drawText (midiNoteToName (n), static_cast<int> (kb.getX()) + 4, static_cast<int> (y),
                            static_cast<int> (kb.getWidth()) - 8, static_cast<int> (rowHeightPx),
                            juce::Justification::centredRight);
            }
        }
    }

    // 3. Adaptive Vertical Grid & Bar Numbers in Ruler
    const int subDivPerBeat = (pixelsPerBeat >= 72.0) ? 4 : (pixelsPerBeat >= 36.0 ? 2 : 1);
    const int firstSub = juce::jmax (0, static_cast<int> (std::floor (scrollBeats * subDivPerBeat)));
    const int lastSub  = static_cast<int> (std::ceil (endVisibleBeat * subDivPerBeat));
    const int barSubs  = 4 * subDivPerBeat;

    for (int sub = firstSub; sub <= lastSub; ++sub)
    {
        const double beat = static_cast<double> (sub) / static_cast<double> (subDivPerBeat);
        const float x = beatToX (beat);
        if (x < grid.getX() - 2.0f || x > grid.getRight() + 2.0f)
            continue;

        if (sub % barSubs == 0)
        {
            g.setColour (TabLogicTheme::kGridBar);
            g.fillRect (x, ruler.getY() + 4.0f, 1.5f, ruler.getHeight() - 4.0f + grid.getHeight() + lane.getHeight());
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (10.5f));
            g.drawText (juce::String (sub / barSubs + 1), static_cast<int> (x) + 4,
                        static_cast<int> (ruler.getY()) + 5, 36, static_cast<int> (ruler.getHeight()) - 6,
                        juce::Justification::centredLeft);
        }
        else if (sub % subDivPerBeat == 0)
        {
            g.setColour (TabLogicTheme::kGridBeat);
            g.drawVerticalLine (static_cast<int> (x), ruler.getBottom() - 6.0f, grid.getBottom() + lane.getHeight());
        }
        else
        {
            g.setColour (TabLogicTheme::kGridSub);
            g.drawVerticalLine (static_cast<int> (x), grid.getY(), grid.getBottom());
        }
    }

    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawHorizontalLine (static_cast<int> (ruler.getBottom() - 1.0f), getLeftOriginX(), bounds.getWidth());

    // 4. Ghost Notes + Active Track Notes (clipped to grid rect!)
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (grid.toNearestInt());

        if (showGhostNotes)
        {
            for (int ti = 0; ti < tracks.size(); ++ti)
            {
                if (ti == selectedTrackIdx) continue;
                auto gc = TabLogicTheme::trackColour (ti).withAlpha (0.20f);
                for (auto* c : tracks[ti]->getClips())
                {
                    if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                    {
                        for (auto* n : mc->getSequence().getNotes())
                        {
                            const float nx = beatToX (n->getStartBeat().inBeats());
                            const float nw = juce::jmax (4.0f, static_cast<float> (n->getLengthBeats().inBeats() * pixelsPerBeat));
                            if (nx + nw < grid.getX() || nx > grid.getRight()) continue;
                            const float ny = noteToY (n->getNoteNumber()) + 1.0f;
                            g.setColour (gc);
                            g.fillRoundedRectangle (nx, ny, nw, juce::jmax (3.0f, rowHeightPx - 2.0f), 2.0f);
                        }
                    }
                }
            }
        }

        if (auto* mc = getExistingMidiClip())
        {
            // True Logic Pro Velocity Colour System (Violet -> Blue -> Cyan -> Green -> Amber -> Red)!
            for (auto* n : mc->getSequence().getNotes())
            {
                const float nx = beatToX (n->getStartBeat().inBeats());
                const float nw = juce::jmax (6.0f, static_cast<float> (n->getLengthBeats().inBeats() * pixelsPerBeat));
                if (nx + nw < grid.getX() || nx > grid.getRight()) continue;

                const float ny = noteToY (n->getNoteNumber()) + 1.0f;
                const float nh = juce::jmax (4.0f, rowHeightPx - 2.0f);
                const bool isHighlighted = (n == draggedNote || n == selectedNote || selectedNotes.count (n) > 0);
                const bool isMuted = n->isMute();

                // Keep exact Logic Pro velocity colour even when selected (muted notes dim cleanly like Logic Pro!)
                auto noteCol = isMuted
                    ? juce::Colour (0xff58615d).withAlpha (isHighlighted ? 0.85f : 0.62f)
                    : logicVelocityColour (n->getVelocity()).withAlpha (isHighlighted ? 1.0f : 0.94f);
                if (isHighlighted && ! isMuted)
                    noteCol = noteCol.brighter (0.12f);

                juce::ColourGradient nGrad (noteCol.brighter (0.16f), nx, ny,
                                            noteCol.darker (0.18f),   nx, ny + nh, false);
                g.setGradientFill (nGrad);
                g.fillRoundedRectangle (nx, ny, nw, nh, 3.0f);
                g.setColour (juce::Colours::white.withAlpha (isHighlighted ? 0.42f : 0.24f));
                g.drawHorizontalLine (static_cast<int> (ny + 1.0f), nx + 2.5f, nx + nw - 2.5f);
                g.setColour (isHighlighted ? TabLogicTheme::kCreamText : TabLogicTheme::kForestBg.withAlpha (0.72f));
                g.drawRoundedRectangle (nx, ny, nw, nh, 3.0f, isHighlighted ? 1.85f : 1.0f);

                // Subtle diagonal hatch / mute indicator when muted
                if (isMuted)
                {
                    g.setColour (TabLogicTheme::kForestBg.withAlpha (0.55f));
                    g.drawHorizontalLine (static_cast<int> (ny + nh * 0.5f), nx + 3.0f, nx + nw - 3.0f);
                }

                // Logic Pro–style inline horizontal velocity bar inside chunky notes!
                if (nh >= 13.0f && nw >= 14.0f)
                {
                    const float velFrac = juce::jlimit (0.05f, 1.0f, static_cast<float> (n->getVelocity()) / 127.0f);
                    const float barW = (nw - 8.0f) * velFrac;
                    g.setColour (TabLogicTheme::kForestBg.withAlpha (0.48f));
                    g.fillRoundedRectangle (nx + 4.0f, ny + nh - 4.0f, barW, 2.0f, 1.0f);
                }

                // Inline pitch label (+ live velocity readout when zoomed wide!)
                if (nh >= 12.0f && nw >= 24.0f)
                {
                    const bool brightCol = (noteCol.getPerceivedBrightness() > 0.52f);
                    g.setColour (brightCol ? TabLogicTheme::kForestBg.darker (0.55f) : TabLogicTheme::kCreamText);
                    g.setFont (TabLogicTheme::uiFont (juce::jmin (11.5f, nh - 5.0f), true));
                    const juce::String lbl = (nw >= 56.0f)
                        ? (midiNoteToName (n->getNoteNumber()) + "  " + juce::String (n->getVelocity()))
                        : midiNoteToName (n->getNoteNumber());
                    g.drawText (lbl,
                                static_cast<int> (nx) + 4, static_cast<int> (ny),
                                static_cast<int> (nw) - 9, static_cast<int> (nh - 2.0f),
                                juce::Justification::centredLeft, true);
                }

                // Right-edge resize handle
                if (nw >= 10.0f)
                {
                    g.setColour (TabLogicTheme::kCreamText.withAlpha (0.52f));
                    g.fillRect (nx + nw - 3.0f, ny + 2.0f, 1.5f, juce::jmax (2.0f, nh - 4.0f));
                }
            }

            // Live Floating Velocity Pill directly above note during Ctrl+Cmd+Drag or Velocity Tool drag!
            if (dragMode == DragMode::VelocityDrag && draggedNote != nullptr)
            {
                const float nx = beatToX (draggedNote->getStartBeat().inBeats());
                const float ny = noteToY (draggedNote->getNoteNumber());
                const int v = draggedNote->getVelocity();
                const auto vc = logicVelocityColour (v);
                juce::Rectangle<float> pill (juce::jlimit (grid.getX() + 4.0f, grid.getRight() - 62.0f, nx),
                                             juce::jmax (grid.getY() + 2.0f, ny - 22.0f), 58.0f, 18.0f);
                g.setColour (TabLogicTheme::kForestBg.darker (0.35f).withAlpha (0.94f));
                g.fillRoundedRectangle (pill, 4.5f);
                g.setColour (vc);
                g.drawRoundedRectangle (pill, 4.5f, 1.4f);
                g.setFont (TabLogicTheme::lcdFont (10.0f));
                g.drawText ("Vel " + juce::String (v), pill.toNearestInt(), juce::Justification::centred);
            }
        }
        else
        {
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.45f));
            g.setFont (TabLogicTheme::uiFont (11.5f, false));
            g.drawText ("Empty track  -  Double-click or Cmd+Click to draw notes, Drag to box-select, R to record",
                        grid.toNearestInt(), juce::Justification::centred);
        }

        // Marquee multi-note lasso rectangle + live note/chord count pill!
        if (dragMode == DragMode::MarqueeSelect && ! marqueeRect.isEmpty())
        {
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.16f));
            g.fillRoundedRectangle (marqueeRect, 3.0f);
            g.setColour (TabLogicTheme::kAmberTape.brighter (0.15f));
            g.drawRoundedRectangle (marqueeRect, 3.0f, 1.35f);

            if (! selectedNotes.empty())
            {
                const auto chord = detectSelectedChordName();
                const juce::String badge = chord.isNotEmpty()
                    ? (chord + "  |  " + juce::String (selectedNotes.size()) + " notes")
                    : (juce::String (selectedNotes.size()) + (selectedNotes.size() == 1 ? " note" : " notes"));
                auto pill = juce::Rectangle<float> (marqueeRect.getX() + 4.0f,
                                                    juce::jmax (grid.getY() + 2.0f, marqueeRect.getY() - 20.0f),
                                                    juce::jmax (64.0f, static_cast<float> (badge.length()) * 6.8f + 12.0f),
                                                    17.0f);
                g.setColour (juce::Colour (0xee151d1a));
                g.fillRoundedRectangle (pill, 4.0f);
                g.setColour (TabLogicTheme::kAmberTape);
                g.drawRoundedRectangle (pill, 4.0f, 0.9f);
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (9.2f, true));
                g.drawText (badge, pill.toNearestInt(), juce::Justification::centred, false);
            }
        }

        // Full-Height Glowing Loop Curtain Highlight inside Piano Roll grid!
        if (transport.looping && loopCurtainX2 > loopCurtainX1)
        {
            const float curBot = showControllerLane ? lane.getBottom() : grid.getBottom();
            // Subtle dim outside loop so looped bars pop immediately!
            if (loopCurtainX1 > grid.getX())
            {
                g.setColour (juce::Colours::black.withAlpha (0.18f));
                g.fillRect (grid.getX(), grid.getY(), loopCurtainX1 - grid.getX(), curBot - grid.getY());
            }
            if (loopCurtainX2 < grid.getRight())
            {
                g.setColour (juce::Colours::black.withAlpha (0.18f));
                g.fillRect (loopCurtainX2, grid.getY(), grid.getRight() - loopCurtainX2, curBot - grid.getY());
            }
            // Translucent warm amber curtain wash inside active loop
            juce::ColourGradient lWash (TabLogicTheme::kAmberTape.withAlpha (0.11f), loopCurtainX1, grid.getY(),
                                        TabLogicTheme::kAmberTape.withAlpha (0.03f), loopCurtainX1, curBot, false);
            g.setGradientFill (lWash);
            g.fillRect (loopCurtainX1, grid.getY(), loopCurtainX2 - loopCurtainX1, curBot - grid.getY());
            // Crisp vertical boundary lines
            g.setColour (TabLogicTheme::kAmberTape.brighter (0.15f).withAlpha (0.72f));
            g.drawVerticalLine (static_cast<int> (loopCurtainX1), grid.getY(), curBot);
            g.drawVerticalLine (static_cast<int> (loopCurtainX2), grid.getY(), curBot);
        }
    }

    // 5. Bottom Controller Lane (Velocity / CC64 / CC1 — toggleable like Logic Pro Automation button!)
    if (showControllerLane && lane.getHeight() > 4.0f)
    {
    g.setColour (TabLogicTheme::kPanelDark);
    g.fillRect (getLeftOriginX(), lane.getY(), bounds.getWidth() - getLeftOriginX(), kLaneH);
    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawHorizontalLine (static_cast<int> (lane.getY()), getLeftOriginX(), bounds.getWidth());

    g.setColour (TabLogicTheme::kMutedCream);
    g.setFont (TabLogicTheme::uiFont (10.0f, true));
    const juce::String laneTitle = laneMode == LaneMode::Velocity    ? "VEL"
                                 : laneMode == LaneMode::Sustain     ? "CC64"
                                 : laneMode == LaneMode::Mod         ? "CC1"
                                 : laneMode == LaneMode::Pan         ? "PAN"
                                 : laneMode == LaneMode::TrackVolume ? "VOL"
                                                                     : "FX";
    g.drawText (laneTitle, static_cast<int> (getLeftOriginX()) + 6, static_cast<int> (lane.getY()) + 8,
                static_cast<int> (kKeyColW) - 10, 18, juce::Justification::centredLeft);

    if (laneMode == LaneMode::Pan || laneMode == LaneMode::TrackVolume || laneMode == LaneMode::PluginParam)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (lane.toNearestInt());

        const float topPad = 8.0f, botPad = 8.0f;
        const float usableH = kLaneH - topPad - botPad;
        const float baseY = lane.getBottom() - botPad;

        g.setColour (TabLogicTheme::kGridSub);
        g.drawHorizontalLine (static_cast<int> (baseY - 0.5f * usableH), lane.getX(), lane.getRight());

        if (laneMode == LaneMode::PluginParam && customAutoParamLabel.isNotEmpty())
        {
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
            g.setFont (TabLogicTheme::uiFont (9.2f, true));
            g.drawText (customAutoParamLabel, lane.toNearestInt().reduced (6, 2).withHeight (14), juce::Justification::centredLeft, true);
        }

        if (auto* param = getActiveAutoParam())
        {
            const auto& curve = param->getCurve();
            const auto range = param->getValueRange();
            const juce::Colour lineCol = (laneMode == LaneMode::Pan)         ? juce::Colour (0xff36c9b8)
                                       : (laneMode == LaneMode::TrackVolume) ? TabLogicTheme::kAmberTape
                                                                             : juce::Colour (0xffb56ef5);
            auto normToY = [baseY, usableH] (float n) { return baseY - juce::jlimit (0.0f, 1.0f, n) * usableH; };

            auto valToNorm = [&range] (float v)
            {
                const float len = range.getLength();
                return (len > 1e-5f) ? juce::jlimit (0.0f, 1.0f, (v - range.getStart()) / len) : 0.5f;
            };

            if (curve.getNumPoints() > 0)
            {
                juce::Path stroke;
                for (int i = 0; i < curve.getNumPoints(); ++i)
                {
                    const double b = edit.tempoSequence.toBeats (curve.getPointTime (i)).inBeats();
                    const float px = beatToX (b);
                    const float py = normToY (valToNorm (curve.getPointValue (i)));
                    if (i == 0) stroke.startNewSubPath (px, py);
                    else        stroke.lineTo (px, py);
                }
                g.setColour (lineCol);
                g.strokePath (stroke, juce::PathStrokeType (2.0f));
                for (int i = 0; i < curve.getNumPoints(); ++i)
                {
                    const double b = edit.tempoSequence.toBeats (curve.getPointTime (i)).inBeats();
                    const float px = beatToX (b);
                    const float py = normToY (valToNorm (curve.getPointValue (i)));
                    g.setColour (TabLogicTheme::kCreamText);
                    g.fillEllipse (px - 3.5f, py - 3.5f, 7.0f, 7.0f);
                }
            }
            else
            {
                const float yCur = normToY (valToNorm (param->getCurrentValue()));
                g.setColour (lineCol.withAlpha (0.65f));
                g.drawHorizontalLine (static_cast<int> (yCur), lane.getX(), lane.getRight());
            }
        }
    }
    else if (auto* mc = getExistingMidiClip())
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (lane.toNearestInt());

        const float topPad = 8.0f;
        const float botPad = 8.0f;
        const float usableH = kLaneH - topPad - botPad;
        const float baseY = lane.getBottom() - botPad;

        if (laneMode == LaneMode::Velocity)
        {
            for (auto* n : mc->getSequence().getNotes())
            {
                const float nx = beatToX (n->getStartBeat().inBeats());
                if (nx < lane.getX() - 6.0f || nx > lane.getRight() + 6.0f) continue;
                const float barH = (static_cast<float> (n->getVelocity()) / 127.0f) * usableH;
                const float barY = baseY - barH;
                const bool hi = (n == draggedNote || n == selectedNote || selectedNotes.count (n) > 0);
                const auto stemCol = logicVelocityColour (n->getVelocity());

                // Logic Pro 11 velocity-coloured rounded lollipop stem + crisp dot head!
                g.setColour (stemCol.withAlpha (n->isMute() ? 0.10f : (hi ? 0.42f : 0.22f)));
                g.fillEllipse (nx - 4.0f, barY - 5.5f, 11.0f, 11.0f);
                g.setColour (stemCol.withAlpha (n->isMute() ? 0.35f : 0.92f));
                g.fillRoundedRectangle (nx + 0.3f, barY, 2.4f, barH, 1.2f);
                g.setColour (hi ? TabLogicTheme::kCreamText : stemCol.brighter (0.28f));
                g.fillEllipse (nx - 2.0f, barY - 3.5f, 7.0f, 7.0f);
                g.setColour (juce::Colours::white.withAlpha (0.35f));
                g.fillEllipse (nx - 0.7f, barY - 2.3f, 2.4f, 2.4f);
            }

            // Logic Pro Line-Draw Velocity Ramp Guide Line!
            if (dragMode == DragMode::VelocityRampLine)
            {
                g.setColour (TabLogicTheme::kAmberTape.brighter (0.2f));
                g.drawLine (velRampStart.x, velRampStart.y, velRampEnd.x, velRampEnd.y, 1.8f);
                g.fillEllipse (velRampStart.x - 3.5f, velRampStart.y - 3.5f, 7.0f, 7.0f);
                g.fillEllipse (velRampEnd.x - 3.5f, velRampEnd.y - 3.5f, 7.0f, 7.0f);
            }
        }
        else
        {
            const int ccNum = activeControllerNumber();
            g.setColour (TabLogicTheme::kGridSub);
            g.drawHorizontalLine (static_cast<int> (baseY - 0.5f * usableH), lane.getX(), lane.getRight());

            struct CcPt { double beat; int val7; };
            std::vector<CcPt> pts;
            for (auto* ev : mc->getSequence().getControllerEvents())
                if (ev->getType() == ccNum)
                    pts.push_back ({ ev->getBeatPosition().inBeats(), juce::jlimit (0, 127, ev->getControllerValue() >> 7) });
            std::sort (pts.begin(), pts.end(), [] (const CcPt& a, const CcPt& b) { return a.beat < b.beat; });

            if (! pts.empty())
            {
                auto valToY = [baseY, usableH] (int v7) { return baseY - (static_cast<float> (v7) / 127.0f) * usableH; };
                const juce::Colour ccCol = (laneMode == LaneMode::Sustain)
                                               ? TabLogicTheme::kForestAccent.brighter (0.25f)
                                               : TabLogicTheme::kPlaySurfaceBdr.brighter (0.35f);

                juce::Path stroke, fill;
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
                        const float prevY = valToY (pts[i - 1].val7);
                        stroke.lineTo (px, prevY);
                        stroke.lineTo (px, py);
                        fill.lineTo (px, prevY);
                        fill.lineTo (px, py);
                    }
                    else
                    {
                        stroke.lineTo (px, py);
                        fill.lineTo (px, py);
                    }
                }

                const float endX = lane.getRight();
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
    } // end showControllerLane

    // 6. Dedicated Piano Roll Playhead (amber cap in Ruler + full vertical line through Grid & CC Lane!)
    const double playBeat = transport.getPosition().inSeconds() * (bpm / 60.0);
    const float px = beatToX (playBeat);
    if (px >= ruler.getX() && px <= ruler.getRight())
    {
        g.setColour (TabLogicTheme::kAmberTape);
        g.fillRect (px - 0.75f, ruler.getY(), 1.5f, bounds.getHeight() - ruler.getY());

        juce::Path cap;
        cap.addTriangle (px - 6.0f, ruler.getY(), px + 6.0f, ruler.getY(), px, ruler.getY() + 10.0f);
        g.fillPath (cap);
    }

    TabLogicTheme::drawConsoleCardFrame (g, bounds, 8.0f);
}

void PianoRollView::showEditLocalMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("PIANO ROLL EDIT");
    m.addItem (1, "Undo   Cmd+Z");
    m.addItem (2, "Redo   Cmd+Shift+Z");
    m.addSeparator();
    m.addItem (10, "Cut Selected Notes   Cmd+X");
    m.addItem (11, "Copy Selected Notes   Cmd+C");
    m.addItem (12, "Paste at Playhead   Cmd+V");
    m.addItem (13, "Duplicate Selection   Cmd+D");
    m.addItem (14, "Delete Selected Notes   Backspace");
    m.addSeparator();
    m.addItem (3, "Select All Notes   Cmd+A");
    m.addItem (4, "Split Region at Playhead");
    m.addItem (5, "Glue Track Clips");
    m.addSeparator();
    m.addItem (6, "Transpose +1 Semitone   Up");
    m.addItem (7, "Transpose -1 Semitone   Down");
    m.addItem (8, "Transpose +1 Octave   Shift+Up");
    m.addItem (9, "Transpose -1 Octave   Shift+Down");
    m.addSeparator();
    m.addItem (15, "Nudge Left by Grid   Left");
    m.addItem (16, "Nudge Right by Grid   Right");

    juce::Component::SafePointer<PianoRollView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&editMenuBtn), [safeThis] (int id)
    {
        if (safeThis == nullptr || id == 0) return;
        if      (id == 1)  { safeThis->edit.getUndoManager().undo(); safeThis->repaint(); }
        else if (id == 2)  { safeThis->edit.getUndoManager().redo(); safeThis->repaint(); }
        else if (id == 3)  safeThis->selectAllNotes();
        else if (id == 4)  safeThis->splitAtPlayhead();
        else if (id == 5)  safeThis->glueTrackClips();
        else if (id == 6)  safeThis->transposeSelection (1);
        else if (id == 7)  safeThis->transposeSelection (-1);
        else if (id == 8)  safeThis->transposeSelection (12);
        else if (id == 9)  safeThis->transposeSelection (-12);
        else if (id == 10) safeThis->cutSelectedNotes();
        else if (id == 11) safeThis->copySelectedNotes();
        else if (id == 12) safeThis->pasteNotesAtPlayhead();
        else if (id == 13) safeThis->duplicateSelectedNotes();
        else if (id == 14) safeThis->deleteSelectedNotes();
        else if (id == 15) safeThis->nudgeSelectionBeats (-safeThis->getQuantizeGridBeats());
        else if (id == 16) safeThis->nudgeSelectionBeats ( safeThis->getQuantizeGridBeats());
    });
}

void PianoRollView::showFunctionsLocalMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("MIDI FUNCTIONS & TRANSFORM");
    m.addItem (1, "Quantize Timing   Q");
    m.addItem (2, "Force Legato");
    m.addItem (3, "Humanize Velocity & Feel");
    m.addItem (4, "Chord Strum (Gentle Roll)");
    m.addSeparator();
    m.addItem (5, "Fixed Velocity (100)");
    m.addItem (6, "Half Speed (0.5x)");
    m.addItem (7, "Double Speed (2x)");
    m.addItem (8, "Reverse Notes");
    m.addItem (9, "Invert Pitch");
    m.addSeparator();
    m.addItem (10, "Open Melodyne Pitch Editor (ARA)...");

    juce::Component::SafePointer<PianoRollView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&functionsMenuBtn), [safeThis] (int id)
    {
        if (safeThis == nullptr || id == 0) return;
        if      (id == 1) safeThis->applyTimeQuantize();
        else if (id == 2) safeThis->applyForceLegato();
        else if (id == 3) safeThis->applyHumanizeVelocity();
        else if (id == 4) safeThis->applyStrumSelection (true, 0.045);
        else if (id == 5) safeThis->applyFixedVelocity (100);
        else if (id == 6) safeThis->applyScaleSpeed (2.0);
        else if (id == 7) safeThis->applyScaleSpeed (0.5);
        else if (id == 8) safeThis->applyReverseNotes();
        else if (id == 9) safeThis->applyInvertPitch();
        else if (id == 10) safeThis->openMelodyneForSelectedTrack();
    });
}

void PianoRollView::showViewLocalMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("PIANO ROLL VIEW (LOGIC PRO)");
    m.addItem (1, "Show Editor Inspector", true, showLocalInspector);
    m.addItem (2, "Show Velocity & CC Lane", true, showControllerLane);
    m.addSeparator();
    m.addItem (3, "Show Ghost Notes from Other Tracks", true, showGhostNotes);
    m.addItem (8, "Scale Highlight Shading (In-Key Rows)", true, showScaleHighlight);
    m.addItem (4, "Collapse Mode (Hide Unused Pitch Rows)", true, scaleFoldEnabled);
    m.addItem (5, "Catch Playhead", true, catchPlayhead);
    m.addItem (6, "Snap to Grid", true, snapToGrid);
    m.addSeparator();
    m.addItem (7, "Live Automation Write", true, edit.getAutomationRecordManager().isWritingAutomation());
    m.addSeparator();
    juce::PopupMenu laneSub;
    laneSub.addItem (10, "Velocity",        true, laneMode == LaneMode::Velocity);
    laneSub.addItem (11, "Sustain (CC64)",  true, laneMode == LaneMode::Sustain);
    laneSub.addItem (12, "Mod Wheel (CC1)", true, laneMode == LaneMode::Mod);
    laneSub.addItem (13, "Pan Automation",  true, laneMode == LaneMode::Pan);
    laneSub.addItem (14, "Volume Auto",     true, laneMode == LaneMode::TrackVolume);
    laneSub.addItem (15, "Plugin Parameter...");
    m.addSubMenu ("Controller Lane Parameter", laneSub);

    juce::Component::SafePointer<PianoRollView> safeThis (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&viewMenuBtn), [safeThis] (int id)
    {
        if (safeThis == nullptr || id == 0) return;
        if      (id == 1) { safeThis->showLocalInspector = ! safeThis->showLocalInspector; safeThis->updateToolbarColours(); safeThis->resized(); safeThis->repaint(); }
        else if (id == 2) safeThis->setControllerLaneVisible (! safeThis->showControllerLane);
        else if (id == 3) { safeThis->showGhostNotes = ! safeThis->showGhostNotes; safeThis->ghostBtn.setToggleState (safeThis->showGhostNotes, juce::dontSendNotification); safeThis->repaint(); }
        else if (id == 8) safeThis->setScaleHighlightEnabled (! safeThis->showScaleHighlight);
        else if (id == 4) safeThis->setScaleFoldEnabled (! safeThis->scaleFoldEnabled);
        else if (id == 5) safeThis->setCatchEnabled (! safeThis->catchPlayhead);
        else if (id == 6) safeThis->setSnapToGrid (! safeThis->snapToGrid);
        else if (id == 7)
        {
            const bool next = ! safeThis->edit.getAutomationRecordManager().isWritingAutomation();
            safeThis->edit.getAutomationRecordManager().setWritingAutomation (next);
            safeThis->autoWriteBtn.setToggleState (next, juce::dontSendNotification);
            safeThis->repaint();
        }
        else if (id >= 10 && id <= 15)
        {
            safeThis->setControllerLaneVisible (true);
            safeThis->laneModeBox.setSelectedId (id - 9, juce::sendNotificationSync);
        }
    });
}

void PianoRollView::resized()
{
    auto bar = getLocalBounds().removeFromTop (static_cast<int> (kTopBarH)).reduced (8, 6);

    // Clean Logic Pro Piano Roll Local Menu Bar: Edit v | Functions v | View v | [Insp] [Lane] [Catch] [Snap]
    editMenuBtn.setBounds (bar.removeFromLeft (50));
    bar.removeFromLeft (4);
    functionsMenuBtn.setBounds (bar.removeFromLeft (78));
    bar.removeFromLeft (4);
    viewMenuBtn.setBounds (bar.removeFromLeft (52));
    bar.removeFromLeft (8);

    inspIconBtn.setBounds (bar.removeFromLeft (26));
    bar.removeFromLeft (4);
    laneIconBtn.setBounds (bar.removeFromLeft (26));
    bar.removeFromLeft (4);
    catchIconBtn.setBounds (bar.removeFromLeft (26));
    bar.removeFromLeft (4);
    snapIconBtn.setBounds (bar.removeFromLeft (26));
    bar.removeFromLeft (6);

    laneModeBox.setVisible (showControllerLane);
    if (showControllerLane)
    {
        laneModeBox.setBounds (bar.removeFromLeft (98));
        bar.removeFromLeft (6);
    }

    // Centered Logic Pro Joined Dual-Slot Tool Capsule (84 x 22 px) + Note/Pos LCD right beside it!
    const int toolW = 84;
    const int toolX = juce::jmax (bar.getX() + 6, (getWidth() - toolW) / 2 - 42);
    toolSelector.setBounds (toolX, bar.getY(), toolW, bar.getHeight());
    toolbarNoteLcd.setBounds (toolX + toolW + 8, bar.getY(), 92, bar.getHeight());

    // Top-right Logic Pro H & V Zoom pill sliders with crisp double-headed arrow icons
    hZoomSlider.setBounds (bar.removeFromRight (76));
    hZoomIcon.setBounds   (bar.removeFromRight (18));
    bar.removeFromRight (6);
    vZoomSlider.setBounds (bar.removeFromRight (68));
    vZoomIcon.setBounds   (bar.removeFromRight (16));

    // Left Editor Inspector: Calm & Logic-Clean (Time Quantize + Direct Velocity; advanced tools live in Functions v!)
    for (auto* c : std::initializer_list<juce::Component*> {
             &qTitleLabel, &qGridBox, &qStrengthLabel, &qStrengthValLabel, &qStrengthSlider,
             &qSwingLabel, &qSwingValLabel, &qSwingSlider, &qApplyBtn,
             &velTitleLabel, &velValLabel, &velSlider, &noteInfoLabel })
    {
        c->setVisible (showLocalInspector);
    }
    for (auto* hidden : std::initializer_list<juce::Component*> {
             &proToolsTitle, &legatoBtn, &humanizeBtn, &autoWriteBtn, &melodyneBtn })
    {
        hidden->setVisible (false);
    }

    velLegendBounds = {};
    if (showLocalInspector)
    {
        auto insp = getLocalBounds().withTrimmedTop (static_cast<int> (kTopBarH))
                                    .removeFromLeft (static_cast<int> (kLocalInspW))
                                    .reduced (9, 8);

        qTitleLabel.setBounds (insp.removeFromTop (14));
        insp.removeFromTop (4);
        auto qRow = insp.removeFromTop (22);
        qApplyBtn.setButtonText ("Q");
        qApplyBtn.setBounds (qRow.removeFromRight (28));
        qRow.removeFromRight (4);
        qGridBox.setBounds (qRow);
        insp.removeFromTop (8);

        auto strHdr = insp.removeFromTop (14);
        qStrengthLabel.setBounds (strHdr.removeFromLeft (68));
        qStrengthValLabel.setBounds (strHdr);
        qStrengthSlider.setBounds (insp.removeFromTop (18));
        insp.removeFromTop (8);

        auto swgHdr = insp.removeFromTop (14);
        qSwingLabel.setBounds (swgHdr.removeFromLeft (68));
        qSwingValLabel.setBounds (swgHdr);
        qSwingSlider.setBounds (insp.removeFromTop (18));

        // Direct Logic Pro Velocity Slider + Colour Spectrum Legend Bar!
        insp.removeFromTop (14);
        auto velHdr = insp.removeFromTop (14);
        velTitleLabel.setBounds (velHdr.removeFromLeft (68));
        velValLabel.setBounds (velHdr);
        velSlider.setBounds (insp.removeFromTop (18));
        insp.removeFromTop (3);
        velLegendBounds = insp.removeFromTop (6).toFloat();
        insp.removeFromTop (8);
        noteInfoLabel.setBounds (insp);
    }
}

void PianoRollView::mouseMove (const juce::MouseEvent& e)
{
    int prevHover = hoveredKeyNote;
    if (getKeyboardRect().contains (e.position))
        hoveredKeyNote = yToNoteNumber (e.position.y);
    else
        hoveredKeyNote = -1;
    if (hoveredKeyNote != prevHover)
        repaint (getKeyboardRect().toNearestInt());

    if (getGridRect().contains (e.position))
    {
        const int hovNote = yToNoteNumber (e.position.y);
        const double hovBeat = juce::jmax (0.0, xToBeat (e.position.x));
        const int barNum  = static_cast<int> (hovBeat / 4.0) + 1;
        const int beatNum = (static_cast<int> (hovBeat) % 4) + 1;
        const int divNum  = (static_cast<int> (hovBeat * 4.0) % 4) + 1;
        toolbarNoteLcd.setText (midiNoteToName (hovNote) + "  " + juce::String (barNum) + " " + juce::String (beatNum) + " " + juce::String (divNum),
                                juce::dontSendNotification);
    }

    if (getRulerRect().contains (e.position))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        return;
    }

    if (getGridRect().contains (e.position))
    {
        const EditorTool previewTool = e.mods.isCommandDown()
                                           ? (rightTool == EditorTool::ContextMenu ? EditorTool::Pencil : rightTool)
                                           : leftTool;
        if (previewTool != EditorTool::Pointer && previewTool != EditorTool::ContextMenu)
        {
            setMouseCursor (TabLogicTools::cursorForTool (toolSelector.getIconForId (editorToolToId (previewTool))));
            return;
        }
    }

    auto* mc = getExistingMidiClip();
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

void PianoRollView::auditionNoteOn (int midiNote, int velocity)
{
    if (! midiOutAudition)
        return;
    if (auto* track = getSelectedTrack())
    {
        if (auditioningNote >= 0 && auditioningNote != midiNote)
            track->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, auditioningNote), liveMidiSourceId);
        auditioningNote = juce::jlimit (0, 127, midiNote);
        const auto vel = static_cast<juce::uint8> (juce::jlimit (1, 127, velocity));
        track->injectLiveMidiMessage (juce::MidiMessage::noteOn (1, auditioningNote, vel), liveMidiSourceId);
    }
}

void PianoRollView::auditionNoteOff (int midiNote)
{
    if (midiNote < 0)
        return;
    if (auto* track = getSelectedTrack())
        track->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, midiNote), liveMidiSourceId);
    if (auditioningNote == midiNote)
        auditioningNote = -1;
}

void PianoRollView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    dragMode = DragMode::None;
    draggedNote = nullptr;
    dragHasMoved = false;
    createdNoteOnDown = false;
    dragStartPos = e.position;

    // 0. Left Piano Keyboard column -> live VST3/AU auditioning!
    if (getKeyboardRect().contains (e.position))
    {
        dragMode = DragMode::PlayKey;
        const int note = yToNoteNumber (e.position.y);
        hoveredKeyNote = note;
        auditionNoteOn (note, 104);
        repaint (getKeyboardRect().toNearestInt());
        return;
    }

    // 1. Piano Roll Ruler -> scrub dedicated playhead!
    if (getRulerRect().contains (e.position))
    {
        dragMode = DragMode::ScrubPlayhead;
        const double bpm = juce::jmax (20.0, edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
        const double sec = xToBeat (e.position.x) * (60.0 / bpm);
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (sec));
        repaint();
        return;
    }

    // 2. Bottom Controller Lane -> Velocity (single stalk OR Logic Pro Line-Draw Ramp!) / CC64 / CC1 edit
    if (showControllerLane && getLaneRect().contains (e.position))
    {
        if (laneMode == LaneMode::Velocity)
        {
            // Check if clicking directly near an existing stalk (unless Shift held for forced ramp line!)
            bool hitStalk = false;
            if (! e.mods.isShiftDown())
            {
                if (auto* mc2 = getExistingMidiClip())
                    for (auto* n : mc2->getSequence().getNotes())
                        if (std::abs (e.position.x - beatToX (n->getStartBeat().inBeats())) < 10.0f)
                            { hitStalk = true; break; }
            }
            if (! hitStalk || e.mods.isShiftDown())
            {
                dragMode = DragMode::VelocityRampLine;
                velRampStart = e.position;
                velRampEnd   = e.position;
                repaint();
                return;
            }
            dragMode = DragMode::EditVelocity;
            applyLaneEditAt (e.position, e.mods.isRightButtonDown());
            return;
        }
        dragMode = DragMode::EditCC;
        applyLaneEditAt (e.position, e.mods.isRightButtonDown());
        return;
    }

    if (! getGridRect().contains (e.position))
        return;

    auto* mc = getExistingMidiClip();

    // 2.5. Dispatch active Logic Pro Primary (Left-Click) or Secondary (Cmd-Click / Right-Click) Tool!
    EditorTool activeTool = leftTool;
    if (e.mods.isCommandDown())
        activeTool = (rightTool == EditorTool::ContextMenu) ? EditorTool::Pencil : rightTool;
    else if (e.mods.isPopupMenu())
        activeTool = rightTool;
    bool onRightEdge = false;
    auto* hit = (mc != nullptr) ? findNoteAt (*mc, e.position, onRightEdge) : nullptr;

    if (activeTool == EditorTool::Eraser)
    {
        if (mc != nullptr && hit != nullptr)
        {
            if (selectedNote == hit) selectedNote = nullptr;
            selectedNotes.erase (hit);
            mc->getSequence().removeNote (*hit, nullptr);
            updateSelectedNoteReadout();
            repaint();
        }
        dragMode = DragMode::EraseDrag;
        return;
    }

    if (activeTool == EditorTool::Scissors && mc != nullptr && hit != nullptr)
    {
        const double cutBeat = std::round (xToBeat (e.position.x) * 4.0) * 0.25;
        const double st = hit->getStartBeat().inBeats();
        const double en = hit->getEndBeat().inBeats();
        if (cutBeat > st + 0.12 && cutBeat < en - 0.12)
        {
            const int noteNum = hit->getNoteNumber();
            const int vel = hit->getVelocity();
            const int col = hit->getColour();
            hit->setStartAndLength (te::BeatPosition::fromBeats (st), te::BeatDuration::fromBeats (cutBeat - st), nullptr);
            mc->getSequence().addNote (noteNum, te::BeatPosition::fromBeats (cutBeat),
                                       te::BeatDuration::fromBeats (en - cutBeat), vel, col, nullptr);
            updateSelectedNoteReadout();
            repaint();
        }
        return;
    }

    // Direct Velocity Dragging: Logic Pro Ctrl+Cmd+Drag on ANY note OR Velocity Tool (V)!
    const bool directVelShortcut = (e.mods.isCtrlDown() && e.mods.isCommandDown());
    if ((activeTool == EditorTool::Velocity || directVelShortcut) && hit != nullptr)
    {
        if (selectedNotes.count (hit) == 0)
        {
            selectedNotes.clear();
            selectedNotes.insert (hit);
        }
        selectedNote = hit;
        draggedNote = hit;
        dragOriginVelocity = hit->getVelocity();
        velDragOrigins.clear();
        for (auto* sn : selectedNotes)
            velDragOrigins.push_back ({ sn, sn->getVelocity() });
        dragMode = DragMode::VelocityDrag;
        auditionNoteOn (hit->getNoteNumber(), hit->getVelocity());
        updateSelectedNoteReadout();
        repaint();
        return;
    }

    if (activeTool == EditorTool::Brush)
    {
        if (mc == nullptr) mc = getOrCreateMidiClip();
        if (mc == nullptr) return;
        const int clickedNote = yToNoteNumber (e.position.y);
        const double snap = getQuantizeGridBeats();
        const double clickedBeat = std::floor (xToBeat (e.position.x) / snap) * snap;
        if (hit == nullptr)
        {
            if (auto* added = mc->getSequence().addNote (clickedNote, te::BeatPosition::fromBeats (clickedBeat),
                                                         te::BeatDuration::fromBeats (snap), 96, 0, nullptr))
            {
                selectedNote = added;
                auditionNoteOn (clickedNote, 96);
            }
        }
        lastBrushNote = clickedNote;
        lastBrushBeat = clickedBeat;
        dragMode = DragMode::BrushDraw;
        updateSelectedNoteReadout();
        repaint();
        return;
    }

    // 3. Existing note click -> Edge resize, Body move (multi-note!), or Option+Drag duplicate!
    if (hit != nullptr)
    {
        // Right-clicking a note opens the Logic Pro Note Context Menu (including Transpose!)
        // unless the user explicitly assigned an action tool (Eraser/Scissors/Velocity/Brush) to secondary.
        if (e.mods.isPopupMenu()
            && (activeTool == EditorTool::ContextMenu || activeTool == EditorTool::Pointer || activeTool == EditorTool::Pencil))
        {
            if (selectedNotes.count (hit) == 0)
            {
                selectedNotes.clear();
                selectedNotes.insert (hit);
            }
            selectedNote = hit;
            updateSelectedNoteReadout();
            repaint();
            // Fall through to note context menu below!
        }
        else
        {
            if (e.mods.isShiftDown())
            {
                if (selectedNotes.count (hit) > 0) selectedNotes.erase (hit);
                else                               selectedNotes.insert (hit);
            }
            else if (selectedNotes.count (hit) == 0)
            {
                selectedNotes.clear();
                selectedNotes.insert (hit);
            }
            selectedNote = hit;
            draggedNote = hit;
            dragOriginBeat = hit->getStartBeat().inBeats();
            dragOriginLength = hit->getLengthBeats().inBeats();
            dragOriginNote = hit->getNoteNumber();
            dragClickOffsetBeats = xToBeat (e.position.x) - dragOriginBeat;
            altDuplicatePending = e.mods.isAltDown() && ! onRightEdge;

            // Capture ALL selected notes so dragging or resizing moves/resizes the entire selection together!
            multiDragOrigins.clear();
            for (auto* sn : selectedNotes)
                multiDragOrigins.push_back ({ sn, sn->getStartBeat().inBeats(), sn->getLengthBeats().inBeats(),
                                              sn->getNoteNumber(), sn->getVelocity() });
            if (multiDragOrigins.empty())
                multiDragOrigins.push_back ({ hit, dragOriginBeat, dragOriginLength, dragOriginNote, hit->getVelocity() });

            dragMode = onRightEdge ? DragMode::ResizeNote : DragMode::MoveNote;
            auditionNoteOn (hit->getNoteNumber(), hit->getVelocity());
            updateSelectedNoteReadout();
            repaint();
            return;
        }
    }

    // 4. Right-click on note or grid -> Logic Pro Piano Roll Context Menu (with Transpose!)
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        if (hit != nullptr)
        {
            const int cnt = juce::jmax (1, static_cast<int> (selectedNotes.size()));
            m.addSectionHeader (cnt > 1 ? (juce::String (cnt) + " Selected Notes")
                                        : ("Note " + midiNoteToName (hit->getNoteNumber())));
        }

        // Dedicated Logic Pro Transpose submenu + direct Octave actions
        juce::PopupMenu transpMenu;
        transpMenu.addItem (6,  "Up +1 Octave (+12)   Cmd+Shift+Up");
        transpMenu.addItem (7,  "Down -1 Octave (-12)   Cmd+Shift+Down");
        transpMenu.addSeparator();
        transpMenu.addItem (9,  "Up +1 Semitone   Opt+Up");
        transpMenu.addItem (10, "Down -1 Semitone   Opt+Down");
        transpMenu.addSeparator();
        transpMenu.addItem (11, "Up +7 Semitones (Fifth)");
        transpMenu.addItem (12, "Down -7 Semitones (Fifth)");
        transpMenu.addItem (13, "Up +5 Semitones (Fourth)");
        transpMenu.addItem (14, "Down -5 Semitones (Fourth)");
        transpMenu.addSeparator();
        transpMenu.addItem (3,  "Snap to Scale");

        m.addSubMenu ("Transpose", transpMenu);
        m.addItem (6, "Transpose +1 Octave   Cmd+Shift+Up");
        m.addItem (7, "Transpose -1 Octave   Cmd+Shift+Down");
        m.addSeparator();
        m.addItem (2, "Quantize Timing   Q");
        m.addItem (3, "Snap to Scale");
        m.addItem (4, "Force Legato");
        m.addItem (5, "Humanize Velocity");

        juce::PopupMenu creativeMenu;
        creativeMenu.addItem (15, "Strum Chord (Up)");
        creativeMenu.addItem (16, "Strum Chord (Down)");
        creativeMenu.addSeparator();
        creativeMenu.addItem (17, "Velocity Crescendo (Soft -> Loud)");
        creativeMenu.addItem (18, "Velocity Decrescendo (Loud -> Soft)");
        m.addSubMenu ("MIDI Creative (Strum / Ramp)", creativeMenu);
        m.addSeparator();
        m.addItem (1, "Select All Notes   Cmd+A");
        if (! selectedNotes.empty() || selectedNote != nullptr)
        {
            m.addSeparator();
            m.addItem (8, "Delete Selected Notes   Backspace");
        }

        juce::Component::SafePointer<PianoRollView> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safeThis] (int id)
        {
            if (safeThis == nullptr) return;
            switch (id)
            {
                case 1:  safeThis->selectAllNotes(); break;
                case 2:  safeThis->applyTimeQuantize(); break;
                case 3:  safeThis->applyScaleQuantize(); break;
                case 4:  safeThis->applyForceLegato(); break;
                case 5:  safeThis->applyHumanizeVelocity(); break;
                case 6:  safeThis->transposeSelection (12); break;
                case 7:  safeThis->transposeSelection (-12); break;
                case 9:  safeThis->transposeSelection (1); break;
                case 10: safeThis->transposeSelection (-1); break;
                case 11: safeThis->transposeSelection (7); break;
                case 12: safeThis->transposeSelection (-7); break;
                case 13: safeThis->transposeSelection (5); break;
                case 14: safeThis->transposeSelection (-5); break;
                case 15: safeThis->applyStrumSelection (true); break;
                case 16: safeThis->applyStrumSelection (false); break;
                case 17: safeThis->applyVelocityRamp (56, 118); break;
                case 18: safeThis->applyVelocityRamp (118, 56); break;
                case 8:
                    if (auto* clip = safeThis->getExistingMidiClip())
                    {
                        auto* um = &safeThis->edit.getUndoManager();
                        um->beginNewTransaction ("Delete Notes");
                        std::vector<te::MidiNote*> toDel (safeThis->selectedNotes.begin(), safeThis->selectedNotes.end());
                        if (toDel.empty() && safeThis->selectedNote != nullptr)
                            toDel.push_back (safeThis->selectedNote);
                        safeThis->selectedNotes.clear();
                        safeThis->selectedNote = nullptr;
                        for (auto* n : toDel)
                            clip->getSequence().removeNote (*n, um);
                        safeThis->updateSelectedNoteReadout();
                        safeThis->repaint();
                    }
                    break;
                default: break;
            }
        });
        return;
    }

    // 4.5. Direct Click-and-Drag Marquee Lasso Selection in Pointer Mode (Logic Pro standard!)
    //      Hold Shift to ADD to existing selection. Use Double-Click, Cmd+Click, or Pencil Tool (P) to draw notes!
    if (activeTool == EditorTool::Pointer)
    {
        marqueeAdditive = e.mods.isShiftDown();
        if (marqueeAdditive)
            marqueeBaseSelection = selectedNotes;
        else
        {
            marqueeBaseSelection.clear();
            selectedNotes.clear();
            selectedNote = nullptr;
        }
        dragMode = DragMode::MarqueeSelect;
        marqueeRect = { e.position.x, e.position.y, 1.0f, 1.0f };
        updateSelectedNoteReadout();
        repaint();
        return;
    }

    // 5. Pencil Tool / Cmd+Click on empty cell -> draw new note & allow immediate length drag (with real Cmd+Z Undo!)
    if (mc == nullptr) mc = getOrCreateMidiClip();
    if (mc == nullptr) return;
    selectedNotes.clear();
    const int clickedNote = yToNoteNumber (e.position.y);
    const double snap = getQuantizeGridBeats();
    const double rawBeat = juce::jmax (0.0, xToBeat (e.position.x));
    const double clickedBeat = snapToGrid ? (std::floor (rawBeat / snap) * snap) : rawBeat;
    const double initLen = juce::jlimit (0.125, 8.0, lastInsertedNoteLen);
    auto* um = &edit.getUndoManager();
    um->beginNewTransaction ("Add MIDI Note");
    if (auto* added = mc->getSequence().addNote (clickedNote,
                                                 te::BeatPosition::fromBeats (clickedBeat),
                                                 te::BeatDuration::fromBeats (initLen),
                                                 96, 0, um))
    {
        selectedNote = added;
        selectedNotes.insert (added);
        draggedNote = added;
        dragOriginBeat = clickedBeat;
        dragOriginLength = initLen;
        dragOriginNote = clickedNote;
        multiDragOrigins.clear();
        multiDragOrigins.push_back ({ added, clickedBeat, initLen, clickedNote, 96 });
        createdNoteOnDown = true;
        dragMode = DragMode::ResizeNote;
        auditionNoteOn (clickedNote, 96);
        updateSelectedNoteReadout();
    }
    repaint();
}

void PianoRollView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! getGridRect().contains (e.position) || e.mods.isPopupMenu())
        return;

    auto* mc = getExistingMidiClip();
    bool onRightEdge = false;
    auto* hit = (mc != nullptr) ? findNoteAt (*mc, e.position, onRightEdge) : nullptr;
    if (hit != nullptr)
        return;

    // Logic Pro muscle memory: Double-click empty grid in Pointer mode inserts a note cleanly!
    if (mc == nullptr) mc = getOrCreateMidiClip();
    if (mc == nullptr) return;

    const int clickedNote = yToNoteNumber (e.position.y);
    const double snap = getQuantizeGridBeats();
    const double rawBeat = juce::jmax (0.0, xToBeat (e.position.x));
    const double clickedBeat = snapToGrid ? (std::floor (rawBeat / snap) * snap) : rawBeat;
    const double initLen = juce::jlimit (0.125, 8.0, lastInsertedNoteLen);

    auto* um = &edit.getUndoManager();
    um->beginNewTransaction ("Add MIDI Note");
    if (auto* added = mc->getSequence().addNote (clickedNote,
                                                 te::BeatPosition::fromBeats (clickedBeat),
                                                 te::BeatDuration::fromBeats (initLen),
                                                 96, 0, um))
    {
        selectedNotes.clear();
        selectedNotes.insert (added);
        selectedNote = added;
        auditionNoteOn (clickedNote, 96);
        juce::Component::SafePointer<PianoRollView> safeThis (this);
        juce::Timer::callAfterDelay (160, [safeThis, clickedNote] { if (safeThis) safeThis->auditionNoteOff (clickedNote); });
        updateSelectedNoteReadout();
        repaint();
    }
}

void PianoRollView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMode == DragMode::PlayKey)
    {
        const int note = yToNoteNumber (e.position.y);
        if (note != auditioningNote)
        {
            hoveredKeyNote = note;
            auditionNoteOn (note, 104);
            repaint (getKeyboardRect().toNearestInt());
        }
        return;
    }

    if (dragMode == DragMode::ScrubPlayhead)
    {
        const double bpm = juce::jmax (20.0, edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm());
        const double sec = xToBeat (e.position.x) * (60.0 / bpm);
        edit.getTransport().setPosition (te::TimePosition::fromSeconds (sec));
        repaint();
        return;
    }

    if (dragMode == DragMode::VelocityRampLine)
    {
        velRampEnd = e.position;
        auto lane = getLaneRect();
        const float topPad = 8.0f, botPad = 8.0f;
        const float usableH = juce::jmax (10.0f, lane.getHeight() - topPad - botPad);
        auto yToVel = [&] (float y) -> int
        {
            const float norm = juce::jlimit (0.0f, 1.0f, 1.0f - (y - (lane.getY() + topPad)) / usableH);
            return juce::jlimit (1, 127, juce::roundToInt (norm * 127.0f));
        };
        applyVelocityRampBetweenBeats (xToBeat (velRampStart.x), yToVel (velRampStart.y),
                                       xToBeat (velRampEnd.x),   yToVel (velRampEnd.y));
        return;
    }

    if (dragMode == DragMode::EditVelocity || dragMode == DragMode::EditCC)
    {
        applyLaneEditAt (e.position, e.mods.isRightButtonDown());
        return;
    }

    if (dragMode == DragMode::VelocityDrag && draggedNote != nullptr)
    {
        const int dy = juce::roundToInt (dragStartPos.y - e.position.y);
        if (! velDragOrigins.empty())
        {
            for (const auto& [sn, origV] : velDragOrigins)
                sn->setVelocity (juce::jlimit (1, 127, origV + dy), nullptr);
        }
        else
        {
            const int newVel = juce::jlimit (1, 127, dragOriginVelocity + dy);
            draggedNote->setVelocity (newVel, nullptr);
        }
        updateSelectedNoteReadout();
        repaint();
        return;
    }

    if (dragMode == DragMode::EraseDrag)
    {
        if (auto* mc = getExistingMidiClip())
        {
            bool dummyEdge = false;
            if (auto* victim = findNoteAt (*mc, e.position, dummyEdge))
            {
                if (selectedNote == victim) selectedNote = nullptr;
                selectedNotes.erase (victim);
                mc->getSequence().removeNote (*victim, nullptr);
                updateSelectedNoteReadout();
                repaint();
            }
        }
        return;
    }

    if (dragMode == DragMode::BrushDraw)
    {
        if (auto* mc = getOrCreateMidiClip())
        {
            const int note = yToNoteNumber (e.position.y);
            const double snap = getQuantizeGridBeats();
            const double beat = std::floor (xToBeat (e.position.x) / snap) * snap;
            if (note != lastBrushNote || std::abs (beat - lastBrushBeat) > 0.01)
            {
                lastBrushNote = note;
                lastBrushBeat = beat;
                bool dummyEdge = false;
                if (findNoteAt (*mc, e.position, dummyEdge) == nullptr)
                {
                    mc->getSequence().addNote (note, te::BeatPosition::fromBeats (beat),
                                               te::BeatDuration::fromBeats (snap), 96, 0, nullptr);
                    auditionNoteOn (note, 96);
                    repaint();
                }
            }
        }
        return;
    }

    if (dragMode == DragMode::MarqueeSelect)
    {
        marqueeRect = juce::Rectangle<float>::leftTopRightBottom (
            juce::jmin (dragStartPos.x, e.position.x),
            juce::jmin (dragStartPos.y, e.position.y),
            juce::jmax (dragStartPos.x, e.position.x),
            juce::jmax (dragStartPos.y, e.position.y));
        selectedNotes = marqueeAdditive ? marqueeBaseSelection : std::set<te::MidiNote*>();
        selectedNote = selectedNotes.empty() ? nullptr : *selectedNotes.rbegin();
        if (auto* mc = getExistingMidiClip())
        {
            for (auto* n : mc->getSequence().getNotes())
            {
                const float nx = beatToX (n->getStartBeat().inBeats());
                const float nw = juce::jmax (6.0f, static_cast<float> (n->getLengthBeats().inBeats() * pixelsPerBeat));
                const float ny = noteToY (n->getNoteNumber()) + 1.0f;
                const float nh = juce::jmax (4.0f, rowHeightPx - 2.0f);
                if (marqueeRect.intersects (juce::Rectangle<float> (nx, ny, nw, nh)))
                {
                    selectedNotes.insert (n);
                    selectedNote = n;
                }
            }
        }
        updateSelectedNoteReadout();
        repaint();
        return;
    }

    if (draggedNote == nullptr)
        return;

    if (! dragHasMoved && e.position.getDistanceFrom (dragStartPos) > 4.0f)
    {
        dragHasMoved = true;

        // Option+Drag on selected note(s) -> Logic Pro instant group duplicate!
        if (altDuplicatePending && dragMode == DragMode::MoveNote)
        {
            altDuplicatePending = false;
            if (auto* mc = getExistingMidiClip())
            {
                auto* um = &edit.getUndoManager();
                um->beginNewTransaction ("Option-Drag Duplicate MIDI Notes");
                std::vector<NoteDragOrigin> dupOrigins;
                selectedNotes.clear();
                te::MidiNote* newLeader = nullptr;
                for (const auto& orig : multiDragOrigins)
                {
                    if (auto* dup = mc->getSequence().addNote (orig.pitch,
                                                               te::BeatPosition::fromBeats (orig.startBeat),
                                                               te::BeatDuration::fromBeats (orig.lengthBeats),
                                                               orig.velocity,
                                                               orig.note != nullptr ? orig.note->getColour() : 0,
                                                               um))
                    {
                        selectedNotes.insert (dup);
                        dupOrigins.push_back ({ dup, orig.startBeat, orig.lengthBeats, orig.pitch, orig.velocity });
                        if (orig.note == draggedNote) newLeader = dup;
                    }
                }
                if (! dupOrigins.empty())
                {
                    multiDragOrigins = std::move (dupOrigins);
                    draggedNote = (newLeader != nullptr) ? newLeader : multiDragOrigins.front().note;
                    selectedNote = draggedNote;
                }
            }
        }
    }

    if (dragMode == DragMode::ResizeNote)
    {
        const double cursorBeat = xToBeat (e.position.x);
        const bool doSnap = snapToGrid && ! e.mods.isCommandDown();
        const double snap = getQuantizeGridBeats();
        const double targetEnd = doSnap ? (std::round (cursorBeat / snap) * snap) : cursorBeat;
        const double minLen = doSnap ? juce::jmin (0.25, snap) : 0.04;
        const double newLeaderLen = juce::jlimit (minLen, getMaxBeats() - dragOriginBeat, targetEnd - dragOriginBeat);
        const double deltaLen = newLeaderLen - dragOriginLength;
        lastInsertedNoteLen = newLeaderLen;

        if (multiDragOrigins.size() > 1 && ! createdNoteOnDown)
        {
            for (const auto& orig : multiDragOrigins)
            {
                if (orig.note == nullptr) continue;
                const double nl = juce::jlimit (minLen, juce::jmax (minLen, getMaxBeats() - orig.startBeat), orig.lengthBeats + deltaLen);
                orig.note->setStartAndLength (te::BeatPosition::fromBeats (orig.startBeat),
                                              te::BeatDuration::fromBeats (nl),
                                              nullptr);
            }
        }
        else
        {
            draggedNote->setStartAndLength (te::BeatPosition::fromBeats (dragOriginBeat),
                                            te::BeatDuration::fromBeats (newLeaderLen),
                                            nullptr);
        }
        updateSelectedNoteReadout();
        repaint();
    }
    else if (dragMode == DragMode::MoveNote && dragHasMoved)
    {
        const int newLeaderNote = yToNoteNumber (e.position.y);
        if (newLeaderNote != draggedNote->getNoteNumber())
            auditionNoteOn (newLeaderNote, draggedNote->getVelocity());

        const double rawStart = xToBeat (e.position.x) - dragClickOffsetBeats;
        const bool doSnap = snapToGrid && ! e.mods.isCommandDown();
        const double snap = getQuantizeGridBeats();
        const double targetLeaderStart = doSnap ? (std::round (rawStart / snap) * snap) : rawStart;

        int deltaPitch = newLeaderNote - dragOriginNote;
        double deltaBeats = targetLeaderStart - dragOriginBeat;

        // Clamp group deltas cleanly so multi-note chords preserve exact internal spacing!
        if (! multiDragOrigins.empty())
        {
            int minP = 127, maxP = 0;
            double minB = 1e9, maxEnd = 0.0;
            for (const auto& o : multiDragOrigins)
            {
                minP = juce::jmin (minP, o.pitch);
                maxP = juce::jmax (maxP, o.pitch);
                minB = juce::jmin (minB, o.startBeat);
                maxEnd = juce::jmax (maxEnd, o.startBeat + o.lengthBeats);
            }
            deltaPitch = juce::jlimit (kMinNote - minP, kMaxNote - maxP, deltaPitch);
            deltaBeats = juce::jlimit (-minB, juce::jmax (0.0, getMaxBeats() - maxEnd), deltaBeats);

            for (const auto& o : multiDragOrigins)
            {
                if (o.note == nullptr) continue;
                o.note->setNoteNumber (juce::jlimit (kMinNote, kMaxNote, o.pitch + deltaPitch), nullptr);
                o.note->setStartAndLength (te::BeatPosition::fromBeats (juce::jmax (0.0, o.startBeat + deltaBeats)),
                                           te::BeatDuration::fromBeats (o.lengthBeats),
                                           nullptr);
            }
        }
        updateSelectedNoteReadout();
        repaint();
    }
}

void PianoRollView::mouseUp (const juce::MouseEvent&)
{
    if (dragMode == DragMode::VelocityDrag && draggedNote != nullptr)
    {
        auditionNoteOn (draggedNote->getNoteNumber(), draggedNote->getVelocity());
        const int nNum = draggedNote->getNoteNumber();
        juce::Component::SafePointer<PianoRollView> safeThis (this);
        juce::Timer::callAfterDelay (180, [safeThis, nNum] { if (safeThis) safeThis->auditionNoteOff (nNum); });
    }
    else if (auditioningNote >= 0)
    {
        auditionNoteOff (auditioningNote);
    }

    velDragOrigins.clear();
    multiDragOrigins.clear();
    marqueeBaseSelection.clear();
    marqueeAdditive = false;
    altDuplicatePending = false;
    dragMode = DragMode::None;
    marqueeRect = {};
    draggedNote = nullptr;
    dragHasMoved = false;
    createdNoteOnDown = false;
    updateSelectedNoteReadout();
    repaint();
}

void PianoRollView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (e.mods.isCommandDown() || e.mods.isAltDown())
    {
        // Logic Pro trackpad zoom ergonomics:
        //  - Option + Vertical scroll (or Cmd+Shift+Scroll) -> vertical pitch zoom
        //  - Option + Horizontal scroll (or Cmd + Scroll)   -> horizontal time zoom anchored at pointer
        const bool verticalZoom = e.mods.isShiftDown()
                                  || (e.mods.isAltDown() && ! e.mods.isCommandDown()
                                      && std::abs (wheel.deltaY) > std::abs (wheel.deltaX) * 1.25f);
        if (verticalZoom)
        {
            setVerticalZoom (rowHeightPx * (1.0f + wheel.deltaY * 0.65f));
        }
        else
        {
            const double zoomDelta = static_cast<double> ((std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
                                                              ? -wheel.deltaX : wheel.deltaY);
            const double anchorBeat = xToBeat (e.position.x);
            const double newPpb = juce::jlimit (20.0, 220.0, pixelsPerBeat * (1.0 + zoomDelta * 0.65));
            pixelsPerBeat = newPpb;
            hZoomSlider.setValue (pixelsPerBeat, juce::dontSendNotification);
            const double offsetPx = static_cast<double> (e.position.x - getGridRect().getX());
            setScrollBeats (anchorBeat - offsetPx / pixelsPerBeat);
        }
        return;
    }

    // Two-finger trackpad pan: deltaX scrolls beats, deltaY scrolls pitch smoothly
    if (std::abs (wheel.deltaX) > 0.001f)
        setScrollBeats (scrollBeats - static_cast<double> (wheel.deltaX) * (180.0 / pixelsPerBeat));
    if (std::abs (wheel.deltaY) > 0.001f)
        setScrollTopNote (scrollTopNote + static_cast<double> (wheel.deltaY) * 6.5);
}

void PianoRollView::mouseMagnify (const juce::MouseEvent& e, float scaleFactor)
{
    if (scaleFactor <= 0.01f) return;
    const double anchorBeat = xToBeat (e.position.x);
    const double newPpb = juce::jlimit (20.0, 220.0, pixelsPerBeat * static_cast<double> (scaleFactor));
    pixelsPerBeat = newPpb;
    hZoomSlider.setValue (pixelsPerBeat, juce::dontSendNotification);
    const double offsetPx = static_cast<double> (e.position.x - getGridRect().getX());
    setScrollBeats (anchorBeat - offsetPx / pixelsPerBeat);
}

bool PianoRollView::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const int kc = key.getKeyCode();

    // Logic Pro Transpose Shortcuts:
    //  - Cmd+Shift+Up/Down (or Option+Shift+Up/Down) -> Transpose +/-1 Octave (+/-12)
    //  - Option+Up/Down                              -> Transpose +/-1 Semitone (+/-1)
    if ((mods.isCommandDown() || mods.isAltDown()) && mods.isShiftDown())
    {
        if (kc == juce::KeyPress::upKey)   { transposeSelection (12);  return true; }
        if (kc == juce::KeyPress::downKey) { transposeSelection (-12); return true; }
    }
    if (mods.isAltDown() && ! mods.isCommandDown() && ! mods.isShiftDown())
    {
        if (kc == juce::KeyPress::upKey)   { transposeSelection (1);  return true; }
        if (kc == juce::KeyPress::downKey) { transposeSelection (-1); return true; }
    }

    if (mods.isCommandDown())
    {
        const auto ch = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
        if (ch == 'a') { selectAllNotes(); return true; }
        if (ch == 'c') { copySelectedNotes(); return true; }
        if (ch == 'x') { cutSelectedNotes(); return true; }
        if (ch == 'v') { pasteNotesAtPlayhead(); return true; }
        if (ch == 'd') { duplicateSelectedNotes(); return true; }
        if (ch == 'z')
        {
            if (mods.isShiftDown()) edit.getUndoManager().redo();
            else                    edit.getUndoManager().undo();
            selectedNotes.clear();
            selectedNote = nullptr;
            updateSelectedNoteReadout();
            repaint();
            return true;
        }
        if (kc == juce::KeyPress::rightKey) { setHorizontalZoom (pixelsPerBeat * 1.25); return true; }
        if (kc == juce::KeyPress::leftKey)  { setHorizontalZoom (pixelsPerBeat / 1.25); return true; }
        if (kc == juce::KeyPress::upKey)    { setVerticalZoom (rowHeightPx + 2.0f);     return true; }
        if (kc == juce::KeyPress::downKey)  { setVerticalZoom (rowHeightPx - 2.0f);     return true; }
    }

    // Arrow keys on selected notes -> Transpose Up/Down & Nudge Left/Right!
    if (hasSelectedNotes() && ! mods.isCommandDown())
    {
        if (kc == juce::KeyPress::upKey)   { transposeSelection (mods.isShiftDown() ? 12 : 1);   return true; }
        if (kc == juce::KeyPress::downKey) { transposeSelection (mods.isShiftDown() ? -12 : -1); return true; }
        if (kc == juce::KeyPress::leftKey)
        {
            nudgeSelectionBeats (mods.isAltDown() ? -0.125 : -getQuantizeGridBeats());
            return true;
        }
        if (kc == juce::KeyPress::rightKey)
        {
            nudgeSelectionBeats (mods.isAltDown() ? 0.125 : getQuantizeGridBeats());
            return true;
        }
    }

    if (key == juce::KeyPress::escapeKey)
    {
        if (leftTool != EditorTool::Pointer) { setLeftTool (EditorTool::Pointer); return true; }
        if (hasSelectedNotes()) { selectedNotes.clear(); selectedNote = nullptr; updateSelectedNoteReadout(); repaint(); return true; }
    }

    const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
    if (! mods.isCommandDown() && ! mods.isAltDown())
    {
        if (c == 't') { toolSelector.showToolMenu (false, true); return true; }
        if (c == 'p') { setLeftTool (EditorTool::Pencil);   return true; }
        if (c == 'b') { setLeftTool (EditorTool::Brush);    return true; }
        if (c == 'i') { setLeftTool (EditorTool::Scissors); return true; }
        if (c == 'v') { setLeftTool (EditorTool::Velocity); return true; }
        if (c == 'e') { setLeftTool (EditorTool::Eraser);   return true; }
        if (c == 'm') { toggleMuteSelectedNotes();          return true; }
        if (c == 'q') { applyTimeQuantize();                return true; }
    }

    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        && hasSelectedNotes())
    {
        deleteSelectedNotes();
        return true;
    }

    return false;
}
