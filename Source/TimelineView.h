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
                     public juce::DragAndDropTarget,
                     private juce::ScrollBar::Listener,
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
    double getVisibleBars() const noexcept { return visibleBars; }
    double getSongLengthBars() const;
    double getSongLengthSeconds() const;
    void setTrackHeight (float h);
    float getTrackHeight() const noexcept { return trackHeight; }
    void setScrollSeconds (double sec);
    double getScrollSeconds() const noexcept { return scrollSec; }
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
    bool importLogicProjectOrFolder (const juce::File& dir,
                                     juce::String* outSummary = nullptr,
                                     const juce::File& companionLogicx = {},
                                     bool autoAttachFx = true);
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
    te::Clip* getSelectedClip() const noexcept { return selectedClip; }
    void selectClip (te::Clip* clip) { selectedClip = clip; if (onClipSelected) onClipSelected (clip); repaint(); }
    bool setCycleToSelectedClip();
    int  getCachedWaveformBinsForFile (const juce::File& file);
    const std::vector<double>& getTransientsForFile (const juce::File& file);

    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    // Internal Sample Browser DragAndDropTarget (drag sample/loop directly onto any track & bar!)
    bool isInterestedInDragSource (const SourceDetails& details) override;
    void itemDragMove (const SourceDetails& details) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped  (const SourceDetails& details) override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override;
    bool keyPressed (const juce::KeyPress& key) override;

    bool isNoOverlapDragEnabled() const noexcept { return noOverlapDrag; }
    void setNoOverlapDragEnabled (bool enabled);
    void toggleSignatureTrack();
    bool isSignatureTrackVisible() const noexcept { return showSigTrack; }
    void addTimeSigAtPlayhead (int numerator = 6, int denominator = 8);
    void toggleChordTrack();
    bool isChordTrackVisible() const noexcept { return showChordTrack; }
    void toggleInlineIoColumns();
    bool isInlineIoColumnsVisible() const noexcept { return showInlineIoColumns; }
    float getEffectiveHeaderW() const noexcept { return showInlineIoColumns ? (kHeaderW + kInlineIoW) : kHeaderW; }
    void setSongKeyForChords (const juce::String& k) { chordTrackKey = k.isNotEmpty() ? k : "G major"; }
    int  autoDetectGlobalChords();

    bool reverseClip (te::Clip& clip);
    std::function<void (int trackIdx)> onTrackSelected;
    std::function<void (te::Clip*)>    onClipSelected;
    std::function<void (int trackIdx)> onOpenClipInEditor;
    std::function<void (int trackIdx, int audioMode)> onOpenAudioPitchEditor; // 1=FlexPitch, 2=MelodyneDock
    std::function<void ()>             onAddTrack;
    std::function<void ()>             onMixChanged;
    std::function<void (int trackIdx, double startSec)> onImportAudioAtPosition;
    std::function<void (te::Clip*)>    onBounceClipInPlace;
    std::function<void (const juce::String&)> onStatusMessage;

private:
    enum class DragMode { None, ScrubPlayhead, MarqueeSelect, DrawCycle, MoveCycle, TrimCycleLeft, TrimCycleRight,
                          MoveMarker, ResizeMarkerLeft, ResizeMarkerRight, EditTempoNode, MoveWarpMarker, QuickSwipeTake, SlideCompBoundary,
                          MoveClip, ResizeClip, FadeInClip, FadeOutClip, ClipGainLine, ReorderTrack, ResizeTrackHeight, HeaderVolume, HeaderPan, EditAutomation, BendAutomationCurve };
    enum class ClipHitZone { None, Body, RightEdge, FadeInHandle, FadeOutHandle, TakeDisclosure, TakeBadge, TakeBounceBtn, WarpMarker };
    enum class CycleHitZone { None, Empty, LeftEdge, RightEdge, Body };
    enum class MarkerHitZone { None, Body, LeftEdge, RightEdge };

    static constexpr float kTakeLaneH   = 58.0f;
    static constexpr float kStackHdrH   = 26.0f;
    bool  isFirstMemberOfStack (const te::AudioTrack& track) const;
    float getTrackStackHeaderH (const te::AudioTrack& track) const;
    float getTrackRowHeight (const te::AudioTrack& track) const;
    float getTrackRowY (int trackIdx, const juce::Array<te::AudioTrack*>& tracks) const;
    int   trackIndexAtY (float y, const juce::Array<te::AudioTrack*>& tracks) const;
    void  showSignatureContextMenu (double beatPos, int existingSigIdx);
    float getMaxScrollY() const;
    void  setScrollY (float y);
    te::WaveAudioClip* getExpandedTakeClip (const te::AudioTrack& track) const;
    te::WaveAudioClip* findTakeFolderClipOnTrack (const te::AudioTrack& track) const;
    int   findWarpMarkerAt (te::WaveAudioClip& wc, juce::Point<float> pos, float gridX, float gridW) const;
    void  showTakeFolderMenu (te::WaveAudioClip& wc, int trackIdx);

    float getMarkerLaneY() const noexcept { return kToolBarH + kCycleH + kRulerH; }
    float getTempoLaneY()  const noexcept { return kToolBarH + kCycleH + kRulerH + kMarkerH; }
    float getSigLaneY()    const noexcept { return getTempoLaneY() + (showTempoTrack ? kTempoLaneH : 0.0f); }
    float getChordLaneY()  const noexcept { return getSigLaneY() + (showSigTrack ? kSigLaneH : 0.0f); }
    float getTracksY()     const noexcept { return getChordLaneY() + (showChordTrack ? kChordLaneH : 0.0f); }
    juce::Rectangle<float> getAutoChordBtnBounds() const noexcept
    {
        return { kHeaderW - 72.0f, getChordLaneY() + 3.0f, 42.0f, kChordLaneH - 6.0f };
    }
    juce::Rectangle<float> getAddChordBtnBounds() const noexcept
    {
        return { kHeaderW - 26.0f, getChordLaneY() + 3.0f, 18.0f, kChordLaneH - 6.0f };
    }
    void showChordContextMenu (int bar);
    juce::Rectangle<float> getAddSigBtnBounds() const noexcept
    {
        return { kHeaderW - 26.0f, getSigLaneY() + 3.0f, 18.0f, kSigLaneH - 6.0f };
    }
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
    void showGlobalTracksMenu (juce::Rectangle<int> anchorScreen);

    void timerCallback() override;
    void scrollBarMoved (juce::ScrollBar* sb, double newRangeStart) override;
    void syncHorizontalScrollBar();
    double getBpm() const;
    double getSecPerBar() const;
    double getViewLengthSec() const;
    float timeToX (double seconds, float areaX, float areaW) const;
    double xToTime (float x, float areaX, float areaW) const;
    void showTrackAutomationMenu (int trackIdx, juce::Rectangle<int> anchorScreen);
    juce::String getAutoTargetLabelForTrack (const te::AudioTrack& track) const;
    int getAutoWriteModeForTrack (const te::AudioTrack& track) const;
    te::Clip* findClipAt (juce::Point<float> pos, int& outTrackIdx, ClipHitZone& outZone) const;
    struct WaveformCacheEntry
    {
        std::vector<float> peak;
        std::vector<float> rms;
        double lengthSec = 0.0;
    };
    const WaveformCacheEntry& getWaveformData (const juce::File& file);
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
    bool showMarkerTrack = true;
    bool markerEditUnlocked = false;
    bool showSigTrack = false;
    bool showChordTrack = false;
    bool showInlineIoColumns = false;
    juce::String chordTrackKey = "G major";
    bool snapToGrid = true;
    bool noOverlapDrag = true;
    AutomationParam autoParam = AutomationParam::Volume;

    static constexpr float kToolBarH    = 30.0f;
    static constexpr float kCycleH      = 18.0f;
    static constexpr float kRulerH      = 22.0f;
    static constexpr float kMarkerH     = 22.0f;
    static constexpr float kTempoLaneH  = 54.0f;
    static constexpr float kSigLaneH    = 22.0f;
    static constexpr float kChordLaneH  = 22.0f;
    static constexpr float kHeaderW     = 258.0f;
    static constexpr float kInlineIoW   = 216.0f;

    GridTool leftTool  = GridTool::Pointer;
    GridTool rightTool = GridTool::Scissors;

    void showEditLocalMenu();
    void showFunctionsLocalMenu();
    void showViewLocalMenu();
    void showDragModeMenu();
    void enforceNoOverlapForClip (te::AudioTrack& track, te::Clip& movedClip);

    struct MiniIconToggle : public juce::Button
    {
        enum class Kind { Automation, Flex, GlobalTracks, Snap };
        Kind kind;
        juce::Colour onCol;

        MiniIconToggle (const juce::String& name, Kind k, juce::Colour c)
            : juce::Button (name), kind (k), onCol (c)
        {
            setTooltip (name);
        }

        void paintButton (juce::Graphics& g, bool hl, bool down) override
        {
            auto b = getLocalBounds().toFloat().reduced (0.5f);
            const bool active = getToggleState();
            juce::Colour bg = active ? onCol : TabLogicTheme::kPanelDark;
            if (down) bg = bg.brighter (0.14f);
            else if (hl) bg = bg.brighter (0.07f);

            g.setColour (bg);
            g.fillRoundedRectangle (b, 4.5f);
            g.setColour (active ? onCol.brighter (0.35f) : TabLogicTheme::kCreamText.withAlpha (0.16f));
            g.drawRoundedRectangle (b, 4.5f, 0.85f);

            const float cx = b.getCentreX(), cy = b.getCentreY();
            const juce::Colour fg = active ? juce::Colours::white : TabLogicTheme::kCreamText.withAlpha (0.78f);
            g.setColour (fg);

            if (kind == Kind::Automation)
            {
                // Logic automation curve (2 dots connected by diagonal line)
                g.drawLine (cx - 5.5f, cy + 3.5f, cx + 5.5f, cy - 3.5f, 1.4f);
                g.fillEllipse (cx - 7.0f, cy + 2.0f, 3.6f, 3.6f);
                g.fillEllipse (cx + 3.4f, cy - 5.2f, 3.6f, 3.6f);
            }
            else if (kind == Kind::Flex)
            {
                // Logic Flex Time bowtie icon
                juce::Path p;
                p.startNewSubPath (cx - 5.5f, cy - 4.0f);
                p.lineTo (cx - 5.5f, cy + 4.0f);
                p.lineTo (cx, cy);
                p.closeSubPath();
                p.startNewSubPath (cx + 5.5f, cy - 4.0f);
                p.lineTo (cx + 5.5f, cy + 4.0f);
                p.lineTo (cx, cy);
                p.closeSubPath();
                g.strokePath (p, juce::PathStrokeType (1.25f));
            }
            else if (kind == Kind::GlobalTracks)
            {
                // Logic Global Tracks disclosure icon (box + up arrow)
                g.drawRoundedRectangle (cx - 6.0f, cy - 5.0f, 12.0f, 10.0f, 2.0f, 1.15f);
                juce::Path arr;
                arr.addTriangle (cx, cy - 2.6f, cx - 3.2f, cy + 2.2f, cx + 3.2f, cy + 2.2f);
                g.fillPath (arr);
            }
            else if (kind == Kind::Snap)
            {
                // Unmistakable Horseshoe Snap Magnet (arch at TOP, twin poles pointing DOWN!)
                juce::Path u;
                u.addCentredArc (cx, cy - 0.8f, 4.2f, 4.2f, 0.0f,
                                 -juce::MathConstants<float>::halfPi,
                                  juce::MathConstants<float>::halfPi, true);
                g.strokePath (u, juce::PathStrokeType (1.7f));
                g.drawLine (cx - 4.2f, cy - 0.8f, cx - 4.2f, cy + 4.4f, 1.7f);
                g.drawLine (cx + 4.2f, cy - 0.8f, cx + 4.2f, cy + 4.4f, 1.7f);
                g.setColour (TabLogicTheme::kAmberTape);
                g.fillRect (cx - 5.1f, cy + 2.8f, 1.8f, 2.0f);
                g.fillRect (cx + 3.3f, cy + 2.8f, 1.8f, 2.0f);
            }
        }
    };

    struct TrackHeaderMeter
    {
        std::unique_ptr<te::LevelMeasurer::Client> client;
        float normL = 0.0f;
        float normR = 0.0f;
        float peakHold = 0.0f;
        int   peakHoldTicks = 0;
        bool  clipped = false;
        float midiActivity = 0.0f;
    };

    /** Console logarithmic dB taper for Grid View volume sliders (0.0 dB sits at 76%). */
    static float headerVolDbToNorm (double db) noexcept
    {
        if (db <= -60.0) return 0.0f;
        if (db <= 0.0)
            return 0.76f * std::pow (static_cast<float> ((db + 60.0) / 60.0), 1.75f);
        return juce::jlimit (0.76f, 1.0f, 0.76f + 0.24f * static_cast<float> (db / 6.0));
    }

    juce::TextButton    addTrackBtn      { "+" };
    LogicDropdownButton editMenuBtn      { "Edit" };
    LogicDropdownButton functionsMenuBtn { "Functions" };
    LogicDropdownButton viewMenuBtn      { "View" };
    MiniIconToggle      autoIconBtn      { "Track Automation (A)", MiniIconToggle::Kind::Automation, TabLogicTheme::kAmberTape.darker (0.22f) };
    MiniIconToggle      flexIconBtn      { "Flex Time & Rhythm (Cmd+F)", MiniIconToggle::Kind::Flex, juce::Colour (0xff277d75) };
    MiniIconToggle      globalIconBtn    { "Global Tempo Track (G)", MiniIconToggle::Kind::GlobalTracks, juce::Colour (0xff3c6ea8) };
    juce::TextButton    ioColsBtn        { "I/O" };
    MiniIconToggle      snapIconBtn      { "Snap to Grid (Cmd+Shift+G)", MiniIconToggle::Kind::Snap, juce::Colour (0xff275d73) };
    LogicDropdownButton dragModeBtn      { "No Overlap" };
    juce::TextButton  autoBtn      { "Auto" };
    juce::TextButton  autoModeBtn  { "Vol" };
    juce::TextButton  flexBtn      { "Flex" };
    juce::TextButton  melodyneBtn  { "Melodyne" };
    juce::TextButton  tempoBtn     { "Tempo" };
    juce::TextButton  snapBtn      { "Snap" };
    std::map<te::LevelMeasurer*, TrackHeaderMeter> headerMeters;
    LogicToolSelector toolSelector;
    LogicZoomIcon     hZoomIcon    { true };
    LogicZoomIcon     vZoomIcon    { false };
    juce::Label       hZoomLabel   { {}, "H" };
    juce::Slider hZoomSlider;
    juce::Label  vZoomLabel { {}, "V" };
    juce::Slider vZoomSlider;
    juce::Label  zoomLabel;
    juce::ScrollBar hScrollBar { false };
    bool suppressHScrollCallback = false;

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

    // High-resolution 2048-bin Peak+RMS waveform cache & detected audio transients per audio file
    juce::AudioFormatManager waveformFormatMgr;
    std::map<juce::String, WaveformCacheEntry> waveformPeaksCache;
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
    float headerVolStartX = 0.0f;
    float headerVolOrigDb = 0.0f;
    float clipGainDragStartY = 0.0f;
    float clipGainDragOrigDb = 0.0f;
    int   reorderTrackSrcIdx = -1;
    int   reorderTrackDstIdx = -1;
    float reorderTrackStartY = 0.0f;
    int   hoveredTrackIdx = -1;
    float resizeTrackStartY = 0.0f;
    float resizeTrackOrigH  = 68.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimelineView)
};
