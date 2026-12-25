#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "LogicToolSelector.h"

#include <functional>
#include <map>
#include <set>
#include <vector>

namespace te = tracktion;

/**
 * Logic Pro–style Tracks Area:
 *  - Minimal Tracks sub-toolbar (+ Track, Automation toggle, H/V Zoom sliders)
 *  - Interactive Track Headers (selection highlight, M/S/R buttons, instrument name, mini volume bar)
 *  - Dual-strip Ruler: draggable Amber Cycle/Loop Bar + Bar/Beat Ruler with Arrangement Markers
 *  - Saturated Regions with:
 *      - Live MIDI note preview silhouettes
 *      - Cached Audio Waveform peaks + interactive Fade In / Fade Out corner handles & curves
 *      - Drag-to-move, Option+Drag duplicate, right-edge resize, Loop Region (L), Delete, Right-click menu
 *      - Live crimson Recording preview region while transport.isRecording()
 *      - FileDragAndDropTarget for .wav/.aif/.mp3/.flac/.m4a/.mid import right onto tracks!
 */
class TimelineView : public juce::Component,
                     public juce::FileDragAndDropTarget,
                     private juce::Timer
{
public:
    enum class AutomationParam { Volume, Pan };
    enum class GridTool { Pointer, Pencil, Scissors, Fade, Eraser, Loop, ContextMenu };

    explicit TimelineView (te::Edit& editToUse);
    ~TimelineView() override;

    void setSelectedTrackIndex (int idx);
    int getSelectedTrackIndex() const noexcept { return selectedTrackIdx; }
    void setVisibleBars (double bars);
    void setTrackHeight (float h);
    void setScrollSeconds (double sec);
    void toggleAutomation();
    bool isAutomationVisible() const noexcept { return showAutomation; }
    void setAutomationParam (AutomationParam p);
    void setTrackAutomationTarget (int trackIdx, const juce::String& targetKey, const juce::String& label);
    void setTrackAutomationWriteMode (int trackIdx, int mode); // 0=Read, 1=Touch, 2=Latch
    te::AutomatableParameter* getAutoParamForTrack (te::AudioTrack& track) const;
    void toggleFlexView();
    bool isFlexViewEnabled() const noexcept { return showFlexView; }
    void openMelodyneOnSelectedTrack();
    void toggleTempoTrack();
    bool isTempoTrackVisible() const noexcept { return showTempoTrack; }
    void addTempoPointAtPlayhead (double bpmOverride = -1.0);
    void addMarkerAtPlayhead();
    void setLeftTool (GridTool t);
    void setRightTool (GridTool t);
    GridTool getLeftTool() const noexcept  { return leftTool; }
    GridTool getRightTool() const noexcept { return rightTool; }

    // Media import & clip helpers (also used by native File menu & SelfTest)
    void beginRenameTrack (int trackIdx);
    bool renameTrack (int trackIdx, const juce::String& newName);
    bool importMediaFile (const juce::File& file, int trackIdx, double startSec);
    bool importLogicProjectOrFolder (const juce::File& dir, juce::String* outSummary = nullptr);
    bool toggleSelectedClipLoop();
    bool duplicateSelectedClip();
    bool deleteSelectedClip();
    int  getSelectedClipCount() const noexcept { return static_cast<int> (selectedClips.size()); }
    int  getSelectedTrackCount() const noexcept { return static_cast<int> (selectedTrackIndices.size()); }
    std::vector<te::AudioTrack*> getSelectedMusicalTracks() const;
    int  selectRegionBox (double startSec, double endSec, int firstTrackIdx, int lastTrackIdx);
    te::MidiClip* createMidiRegionAtTime (int trackIdx, double startSec, double lengthBars = 1.0);
    bool isSnapToGridEnabled() const noexcept { return snapToGrid; }
    void setSnapToGrid (bool enabled);
    void pushLiveRecordPeak (float peak01) noexcept;
    void pushLiveMidiEvent (int midiNote, bool isNoteOn, int velocity);
    void selectClip (te::Clip* clip) { selectedClip = clip; if (onClipSelected) onClipSelected (clip); repaint(); }
    bool setCycleToSelectedClip();
    int  getCachedWaveformBinsForFile (const juce::File& file);
    const std::vector<double>& getTransientsForFile (const juce::File& file);

    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override;
    bool keyPressed (const juce::KeyPress& key) override;

    bool reverseClip (te::Clip& clip);
    std::function<void (int trackIdx)> onTrackSelected;
    std::function<void (te::Clip*)>    onClipSelected;
    std::function<void (int trackIdx)> onOpenClipInEditor;
    std::function<void (int trackIdx, int audioMode)> onOpenAudioPitchEditor; // 1=FlexPitch, 2=MelodyneDock
    std::function<void ()>             onAddTrack;
    std::function<void ()>             onMixChanged;
    std::function<void (int trackIdx, double startSec)> onImportAudioAtPosition;
    std::function<void (const juce::String&)> onStatusMessage;

private:
    enum class DragMode { None, ScrubPlayhead, MarqueeSelect, DrawCycle, MoveCycle, TrimCycleLeft, TrimCycleRight,
                          MoveMarker, ResizeMarkerLeft, ResizeMarkerRight, EditTempoNode, MoveWarpMarker, QuickSwipeTake, SlideCompBoundary,
                          MoveClip, ResizeClip, FadeInClip, FadeOutClip, HeaderVolume, HeaderPan, EditAutomation, BendAutomationCurve };
    enum class ClipHitZone { None, Body, RightEdge, FadeInHandle, FadeOutHandle, TakeDisclosure, TakeBadge, TakeBounceBtn, WarpMarker };
    enum class CycleHitZone { None, Empty, LeftEdge, RightEdge, Body };
    enum class MarkerHitZone { None, Body, LeftEdge, RightEdge };

    static constexpr float kTakeLaneH = 58.0f;
    float getTrackRowHeight (const te::AudioTrack& track) const;
    float getTrackRowY (int trackIdx, const juce::Array<te::AudioTrack*>& tracks) const;
    int   trackIndexAtY (float y, const juce::Array<te::AudioTrack*>& tracks) const;
    float getMaxScrollY() const;
    void  setScrollY (float y);
    te::WaveAudioClip* getExpandedTakeClip (const te::AudioTrack& track) const;
    te::WaveAudioClip* findTakeFolderClipOnTrack (const te::AudioTrack& track) const;
    int   findWarpMarkerAt (te::WaveAudioClip& wc, juce::Point<float> pos, float gridX, float gridW) const;
    void  showTakeFolderMenu (te::WaveAudioClip& wc, int trackIdx);

    float getMarkerLaneY() const noexcept { return kToolBarH + kCycleH + kRulerH; }
    float getTempoLaneY()  const noexcept { return kToolBarH + kCycleH + kRulerH + kMarkerH; }
    float getTracksY()     const noexcept { return kToolBarH + kCycleH + kRulerH + kMarkerH + (showTempoTrack ? kTempoLaneH : 0.0f); }
    juce::Rectangle<float> getAddMarkerBtnBounds() const noexcept
    {
        return { kHeaderW - 26.0f, getMarkerLaneY() + 3.0f, 18.0f, kMarkerH - 6.0f };
    }
    juce::Rectangle<float> getMarkerSnapBtnBounds() const noexcept
    {
        return { kHeaderW - 66.0f, getMarkerLaneY() + 3.0f, 36.0f, kMarkerH - 6.0f };
    }
    juce::Rectangle<float> getAddTempoBtnBounds() const noexcept
    {
        return { kHeaderW - 26.0f, getTempoLaneY() + 5.0f, 18.0f, 16.0f };
    }
    float  bpmToTempoLaneY (double bpm) const noexcept;
    double tempoLaneYToBpm (float y) const noexcept;
    int    findTempoNodeAt (juce::Point<float> pos, float gridX, float gridW) const;
    void   beginEditTempoNodeBpm (int tempoIdx);
    void   commitTempoBpmEdit (bool applyChange);
    void   showTempoContextMenu (int tempoIdx, double clickedSec, double clickedBpm);
    int findMarkerAt (juce::Point<float> pos, float gridX, float gridW, MarkerHitZone* outZone = nullptr) const;
    juce::Rectangle<float> getHeaderPanKnobBounds (float rowY) const noexcept
    {
        return { 166.0f, rowY + 7.0f, 28.0f, 28.0f };
    }
    void beginRenameMarker (int markerIdx);
    void commitMarkerRename (bool applyChange);
    void setCycleToMarkerSection (int markerIdx);
    void showMarkerContextMenu (int markerIdx, int clickedBar);

    CycleHitZone hitTestCycleBar (juce::Point<float> pos, float gridX, float gridW) const;
    void showCycleContextMenu();
    bool applyGridToolAt (GridTool tool, const juce::MouseEvent& e, float gridX, float gridW, float tracksY);
    void commitInlineRename (bool applyChange);
    void showTrackHeaderContextMenu (int trackIdx);

    void timerCallback() override;
    double getBpm() const;
    double getViewLengthSec() const;
    float timeToX (double seconds, float areaX, float areaW) const;
    double xToTime (float x, float areaX, float areaW) const;
    void showTrackAutomationMenu (int trackIdx, juce::Rectangle<int> anchorScreen);
    juce::String getAutoTargetLabelForTrack (const te::AudioTrack& track) const;
    int getAutoWriteModeForTrack (const te::AudioTrack& track) const;
    te::Clip* findClipAt (juce::Point<float> pos, int& outTrackIdx, ClipHitZone& outZone) const;
    const std::vector<float>& getWaveformPeaks (const juce::File& file);
    te::Clip* duplicateClipOntoTrack (te::Clip& src, double newStartSec);
    void showClipContextMenu (te::Clip& clip, int trackIdx);
    void showEmptyGridContextMenu (int trackIdx, double clickSec);

    te::Edit& edit;
    int selectedTrackIdx = 0;
    double visibleBars = 12.0;
    double scrollSec = 0.0;
    float scrollY = 0.0f;
    float trackHeight = 68.0f;
    bool showAutomation = false;
    bool showFlexView = false;
    bool showTempoTrack = false;
    bool snapToGrid = true;
    AutomationParam autoParam = AutomationParam::Volume;

    static constexpr float kToolBarH    = 30.0f;
    static constexpr float kCycleH      = 18.0f;
    static constexpr float kRulerH      = 22.0f;
    static constexpr float kMarkerH     = 22.0f;
    static constexpr float kTempoLaneH  = 54.0f;
    static constexpr float kHeaderW     = 258.0f;

    GridTool leftTool  = GridTool::Pointer;
    GridTool rightTool = GridTool::Scissors;

    juce::TextButton  addTrackBtn  { "+" };
    juce::TextButton  autoBtn      { "Auto" };
    juce::TextButton  autoModeBtn  { "Vol" };
    juce::TextButton  flexBtn      { "Flex" };
    juce::TextButton  melodyneBtn  { "Melodyne" };
    juce::TextButton  tempoBtn     { "Tempo" };
    juce::TextButton  snapBtn      { "Snap" };
    LogicToolSelector toolSelector;
    juce::Label       hZoomLabel   { {}, "H" };
    juce::Slider hZoomSlider;
    juce::Label  vZoomLabel { {}, "V" };
    juce::Slider vZoomSlider;
    juce::Label  zoomLabel;

    DragMode dragMode = DragMode::None;
    te::Clip* draggedClip = nullptr;
    te::Clip* selectedClip = nullptr;
    std::set<te::Clip*> selectedClips;
    std::set<int>       selectedTrackIndices;
    juce::Point<float>  marqueeStartPos;
    juce::Rectangle<float> marqueeRect;
    std::vector<std::pair<te::Clip*, double>> multiDragOrigins;
    int postRecordWatchTicks = 0;
    int draggedTrackIdx = -1;
    int draggedAutoPointIdx = -1;
    float draggedAutoCurveOrig = 0.0f;
    int draggedAutoCurveStartY = 0;
    double dragOriginStartSec = 0.0;
    double dragOriginLenSec = 0.0;
    double dragClickOffsetSec = 0.0;
    double cycleAnchorSec = 0.0;
    double cycleOrigStartSec = 0.0;
    double cycleOrigEndSec = 0.0;
    bool cycleHasDragged = false;

    // Live recording preview tracking (scrolling real-time waveform + Cycle pass counter!)
    bool wasRecording = false;
    double recordStartSec = 0.0;
    struct LiveRecordedMidiNote
    {
        int note = 60;
        int velocity = 100;
        double startSec = 0.0;
        double endSec = -1.0; // < 0 means key is currently held down!
    };

    double lastRecPlayheadSec = 0.0;
    int liveRecordPass = 1;
    std::atomic<float> pendingLiveRecPeak { 0.0f };
    std::vector<float> liveRecordPeaks;
    std::vector<LiveRecordedMidiNote> liveRecordMidiNotes;

    // Drag-and-drop highlight state
    bool isFileDragActive = false;
    int fileDragTrackIdx = -1;
    double fileDragSec = 0.0;

    // Fast cached peak bins (256 bins) & detected audio transients per audio file
    juce::AudioFormatManager waveformFormatMgr;
    std::map<juce::String, std::vector<float>> waveformPeaksCache;
    std::map<juce::String, std::vector<double>> transientsCache;

    // Flex Warp Marker drag & Quick-Swipe Comp drag state
    te::WaveAudioClip* draggedWarpClip = nullptr;
    int draggedWarpMarkerIdx = -1;
    te::WaveAudioClip* swipedTakeClip = nullptr;
    int swipedTakeIdx = -1;
    int draggedCompSectionIdx = -1;
    double swipeStartRelSec = 0.0;
    double swipeCurRelSec = 0.0;

    // Inline track & marker rename editors
    std::unique_ptr<juce::TextEditor> renameEditor;
    int renamingTrackIdx = -1;
    std::unique_ptr<juce::TextEditor> markerRenameEditor;
    int renamingMarkerIdx = -1;
    std::unique_ptr<juce::TextEditor> tempoBpmEditor;
    int editingTempoIdx = -1;
    int selectedTempoIdx = -1;
    int hoveredTempoIdx = -1;
    int draggedTempoIdx = -1;
    double draggedTempoOrigBpm = 120.0;
    double draggedTempoOrigBeat = 0.0;
    int draggedTempoStartY = 0;
    bool addTempoBtnHovered = false;
    int selectedMarkerIdx = -1;
    int hoveredMarkerIdx = -1;
    MarkerHitZone hoveredMarkerZone = MarkerHitZone::None;
    int draggedMarkerIdx = -1;
    double draggedMarkerOrigBar = 1.0;
    double draggedMarkerOrigLen = 4.0;
    double draggedMarkerPreviewBar = -1.0;
    double draggedMarkerPreviewLen = -1.0;
    double draggedMarkerClickOffsetBars = 0.0;
    bool markerHasDragged = false;
    bool markerSnapToBar = true;
    bool addMarkerBtnHovered = false;
    int headerPanStartY = 0;
    int headerPanStartX = 0;
    float headerPanOrig = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimelineView)
};
