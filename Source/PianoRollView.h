#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "LogicToolSelector.h"

#include <set>

namespace te = tracktion;

/**
 * Logic Pro–style Piano Roll Editor:
 *  - Dedicated Bar/Beat Ruler with Cycle highlight & draggable Amber Playhead
 *  - Independent Horizontal & Vertical Zoom sliders + Cmd+Wheel / Cmd+Arrows + smooth scrolling
 *  - Catch Playhead auto-scroll toggle
 *  - Collapsible Left Editor Inspector: Time Quantize (1/4, 1/8, 1/16, 1/8T + Strength),
 *    Scale Quantize (Chromatic / G Major / C Major / E Minor / A Minor / D Major / G Pentatonic),
 *    Octave Transpose (-12/+12), and Selected Note readout
 *  - Velocity-tinted note bars with inline pitch labels, right-edge drag resizing, drag moving,
 *    Ghost Notes, Split/Glue, and Velocity / Sustain (CC64) / Mod (CC1) editing lanes.
 */
class PianoRollView : public juce::Component,
                      private juce::Timer
{
public:
    enum class EditorTool { Pointer, Pencil, Brush, Scissors, Velocity, Eraser, ContextMenu };

    explicit PianoRollView (te::Edit& editToUse);
    ~PianoRollView() override;

    void setTrackIndex (int idx);

    // Zoom & View API (also verified by SelfTest)
    void setHorizontalZoom (double pixelsPerBeat);
    void setVerticalZoom (float rowHeightPx);
    void setScrollBeats (double beat);
    void setScrollTopNote (double topNoteFloat);
    double getPixelsPerBeat() const noexcept { return pixelsPerBeat; }
    float  getRowHeight() const noexcept     { return rowHeightPx; }
    bool   isCatchEnabled() const noexcept          { return catchPlayhead; }
    void   setCatchEnabled (bool shouldCatch);
    bool   isSnapToGridEnabled() const noexcept     { return snapToGrid; }
    void   setSnapToGrid (bool enabled);
    bool   isControllerLaneVisible() const noexcept { return showControllerLane; }
    void   setControllerLaneVisible (bool show);
    bool   isScaleFoldEnabled() const noexcept      { return scaleFoldEnabled; }
    void   setScaleFoldEnabled (bool fold);
    void   applyStrumSelection (bool upward = true, double stepBeats = 0.0625);
    void   applyVelocityRamp (int startVel = 64, int endVel = 118);
    void   setLeftTool (EditorTool t);
    void   setRightTool (EditorTool t);
    EditorTool getLeftTool() const noexcept  { return leftTool; }
    EditorTool getRightTool() const noexcept { return rightTool; }
    void   applyTimeQuantize();
    void   setQuantizeGridId (int id);
    double getQuantizeGridBeats() const;
    void   setQuantizeStrength (double percent);
    double getQuantizeStrength() const noexcept { return qStrengthSlider.getValue(); }
    void   setQuantizeSwing (double percent);
    double getQuantizeSwing() const noexcept    { return qSwingSlider.getValue(); }
    void   applyScaleQuantize();
    void   applyForceLegato();
    void   applyHumanizeVelocity();
    void   applyFixedVelocity (int velocity = 100);
    void   applyScaleSpeed (double factor); // 2.0 = half speed, 0.5 = double speed
    void   applyReverseNotes();
    void   applyInvertPitch();
    void   selectAllNotes();
    void   transposeSelection (int semitones);
    void   splitAtPlayhead();
    void   glueTrackClips();
    int    getSelectedNoteCount() const noexcept { return static_cast<int> (selectedNotes.size()); }
    void   auditionNoteOn (int midiNote, int velocity = 100);
    void   auditionNoteOff (int midiNote);

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override;
    bool keyPressed (const juce::KeyPress& key) override;
    te::MidiClip* getExistingMidiClip() const;
    bool hasSelectedNotes() const noexcept { return ! selectedNotes.empty() || selectedNote != nullptr; }

    std::function<void ()> onMixChanged;
    std::function<void (const juce::String&)> onStatusMessage;

private:
    enum class LaneMode { Velocity, Sustain, Mod, Pan, TrackVolume, PluginParam };
    enum class DragMode { None, ScrubPlayhead, PlayKey, MoveNote, ResizeNote, BrushDraw, VelocityDrag, EraseDrag, MarqueeSelect, EditVelocity, EditCC };

    void timerCallback() override;
    void updateToolbarColours();
    void updateSelectedNoteReadout();
    te::AudioTrack* getSelectedTrack() const;
    te::MidiClip* getOrCreateMidiClip() const;
    te::AutomatableParameter* getActiveAutoParam() const;
    void openPluginParamPicker();
    void openMelodyneForSelectedTrack();
    bool isNoteInSelectedScale (int midiNote) const;
    int  snapNoteToSelectedScale (int midiNote) const;
    std::vector<int> getVisiblePitchRows() const;

    // Geometry + coordinate conversion
    float getLeftOriginX() const;
    juce::Rectangle<float> getRulerRect() const;
    juce::Rectangle<float> getKeyboardRect() const;
    juce::Rectangle<float> getGridRect() const;
    juce::Rectangle<float> getLaneRect() const;
    double xToBeat (float x) const;
    float  beatToX (double beat) const;
    int    yToNoteNumber (float y) const;
    float  noteToY (int noteNum) const;
    int    activeControllerNumber() const;
    te::MidiNote* findNoteAt (te::MidiClip& mc, juce::Point<float> pos, bool& onRightEdge) const;
    void   applyLaneEditAt (juce::Point<float> pos, bool eraseMode);

    te::Edit& edit;
    int selectedTrackIdx = 0;
    bool showGhostNotes = true;
    bool showLocalInspector = true;
    bool showControllerLane = true;
    bool scaleFoldEnabled = false;
    bool catchPlayhead = true;
    bool snapToGrid = true;
    LaneMode laneMode = LaneMode::Velocity;
    EditorTool leftTool  = EditorTool::Pointer;
    EditorTool rightTool = EditorTool::Pencil;

    // Chunkier Logic Pro default note size on first open! (full 7-octave range C1..C7)
    static constexpr int    kMinNote   = 24;   // C1
    static constexpr int    kMaxNote   = 108;  // C7
    static constexpr double kMaxBeats  = 128.0; // 32 bars
    double pixelsPerBeat = 76.0; // 20 .. 220 px/beat
    float  rowHeightPx   = 20.0f; // 10 .. 34 px/row (chunky default!)
    double scrollBeats   = 0.0;
    double scrollTopNote = 76.0; // E5 at top -> C3..E5 visible right away!

    // Active drag / selection state
    DragMode dragMode = DragMode::None;
    te::MidiNote* draggedNote = nullptr;
    te::MidiNote* selectedNote = nullptr;
    std::set<te::MidiNote*> selectedNotes;
    juce::Rectangle<float> marqueeRect;
    double dragOriginBeat = 0.0;
    double dragOriginLength = 1.0;
    double dragClickOffsetBeats = 0.0;
    int dragOriginNote = 60;
    int dragOriginVelocity = 96;
    std::vector<std::pair<te::MidiNote*, int>> velDragOrigins;
    int velSliderOriginVal = 96;
    bool isSyncingVelSlider = false;
    juce::Rectangle<float> velLegendBounds;
    int lastBrushNote = -1;
    double lastBrushBeat = -1.0;
    int hoveredKeyNote = -1;
    int auditioningNote = -1;
    bool midiOutAudition = true;
    te::MPESourceID liveMidiSourceId = te::createUniqueMPESourceID();
    juce::Point<float> dragStartPos;
    bool dragHasMoved = false;
    bool createdNoteOnDown = false;

    static constexpr float kTopBarH      = 36.0f;
    static constexpr float kRulerH       = 24.0f;
    static constexpr float kLocalInspW   = 142.0f;
    static constexpr float kKeyColW      = 50.0f;
    static constexpr float kLaneH        = 82.0f;

    // Logic Pro local toolbar: Insp | Catch | Vel/CC hide toggle | Lane box | Ghost | Centered Dual-Tool Capsule
    juce::TextButton  localInspBtn  { "Insp" };
    juce::TextButton  catchBtn      { "Catch" };
    juce::TextButton  snapBtn       { "Snap" };
    juce::TextButton  laneToggleBtn { "Vel/CC" };
    juce::ComboBox    laneModeBox;
    LogicToolSelector toolSelector;
    juce::TextButton  ghostBtn      { "Ghost" };
    juce::TextButton  foldBtn       { "Collapse" };
    juce::TextButton  strumBtn      { "Strum" };
    juce::TextButton  humanBtn      { "Human" };

    // Dedicated Horizontal & Vertical Zoom controls (Logic Pro top-right)
    juce::Label  hZoomLabel { {}, "H" };
    juce::Slider hZoomSlider;
    juce::Label  vZoomLabel { {}, "V" };
    juce::Slider vZoomSlider;

    // Left Editor Inspector controls (Time Quantize + Strength/Swing %, Practical Pro Tools, Live Write, Melodyne, Velocity)
    juce::Label      qTitleLabel       { {}, "TIME QUANTIZE" };
    juce::ComboBox   qGridBox;
    juce::Label      qStrengthLabel    { {}, "Strength" };
    juce::Label      qStrengthValLabel { {}, "100%" };
    juce::Slider     qStrengthSlider;
    juce::Label      qSwingLabel       { {}, "Swing" };
    juce::Label      qSwingValLabel    { {}, "50%" };
    juce::Slider     qSwingSlider;
    juce::TextButton qApplyBtn         { "Quantize (Q)" };

    // Practical Pro Editor Tools (replaces Scale Quantize clutter!)
    juce::Label      proToolsTitle     { {}, "EDITOR TOOLS" };
    juce::TextButton legatoBtn         { "Legato" };
    juce::TextButton humanizeBtn       { "Humanize" };
    juce::TextButton autoWriteBtn      { "Write Auto" };
    juce::TextButton melodyneBtn       { "Melodyne Pitch" };
    juce::ComboBox   scaleBox; // kept hidden internally for API/test compatibility

    te::AutomatableParameter::Ptr customAutoParam;
    juce::String customAutoParamLabel;

    // Logic Pro Direct Velocity Slider & Live Colour Readout (no need to open Velocity lane!)
    juce::Label      velTitleLabel   { {}, "VELOCITY" };
    juce::Label      velValLabel     { {}, "96" };
    juce::Slider     velSlider;

    juce::Label      noteInfoLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRollView)
};
