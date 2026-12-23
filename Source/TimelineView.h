#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"

#include <functional>
#include <map>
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
    void addMarkerAtPlayhead();
    void setLeftTool (GridTool t);
    void setRightTool (GridTool t);
    GridTool getLeftTool() const noexcept  { return leftTool; }
    GridTool getRightTool() const noexcept { return rightTool; }

    // Media import & clip helpers (also used by native File menu & SelfTest)
    void beginRenameTrack (int trackIdx);
    bool renameTrack (int trackIdx, const juce::String& newName);
    bool importMediaFile (const juce::File& file, int trackIdx, double startSec);
    bool toggleSelectedClipLoop();
    bool duplicateSelectedClip();
    bool deleteSelectedClip();
    bool setCycleToSelectedClip();
    int  getCachedWaveformBinsForFile (const juce::File& file);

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

    std::function<void (int trackIdx)> onTrackSelected;
    std::function<void (int trackIdx)> onOpenClipInEditor;
    std::function<void ()>             onAddTrack;
    std::function<void ()>             onMixChanged;

private:
    enum class DragMode { None, ScrubPlayhead, DrawCycle, MoveCycle, TrimCycleLeft, TrimCycleRight,
                          MoveClip, ResizeClip, FadeInClip, FadeOutClip, HeaderVolume, EditAutomation };
    enum class ClipHitZone { None, Body, RightEdge, FadeInHandle, FadeOutHandle };
    enum class CycleHitZone { None, Empty, LeftEdge, RightEdge, Body };

    CycleHitZone hitTestCycleBar (juce::Point<float> pos, float gridX, float gridW) const;
    void showCycleContextMenu();
    void showToolPickerMenu (bool forRightClick, juce::Component* anchor);
    bool applyGridToolAt (GridTool tool, const juce::MouseEvent& e, float gridX, float gridW, float tracksY);
    void commitInlineRename (bool applyChange);
    void showTrackHeaderContextMenu (int trackIdx);

    void timerCallback() override;
    double getBpm() const;
    double getViewLengthSec() const;
    float timeToX (double seconds, float areaX, float areaW) const;
    double xToTime (float x, float areaX, float areaW) const;
    te::Clip* findClipAt (juce::Point<float> pos, int& outTrackIdx, ClipHitZone& outZone) const;
    te::AutomatableParameter* getAutoParamForTrack (te::AudioTrack& track) const;
    const std::vector<float>& getWaveformPeaks (const juce::File& file);
    te::Clip* duplicateClipOntoTrack (te::Clip& src, double newStartSec);
    void showClipContextMenu (te::Clip& clip, int trackIdx);

    te::Edit& edit;
    int selectedTrackIdx = 0;
    double visibleBars = 12.0;
    double scrollSec = 0.0;
    float trackHeight = 68.0f;
    bool showAutomation = false;
    AutomationParam autoParam = AutomationParam::Volume;

    static constexpr float kToolBarH    = 30.0f;
    static constexpr float kCycleH      = 18.0f;
    static constexpr float kRulerH      = 24.0f;
    static constexpr float kHeaderW     = 242.0f;

    /** Crisp Logic Pro Tool Selector Pill (Left-click or Right-click tool with vector icon!). */
    struct ToolPillButton : public juce::Button
    {
        bool isRightSlot = false;
        GridTool tool = GridTool::Pointer;

        explicit ToolPillButton (bool rightSlot)
            : juce::Button (rightSlot ? "Right-Click Tool" : "Left-Click Tool"), isRightSlot (rightSlot)
        {
            setTooltip (rightSlot ? "Right-Click / Secondary Tool (Logic Pro)"
                                  : "Left-Click / Primary Tool (press T for quick menu)");
        }

        static juce::String toolName (GridTool t)
        {
            switch (t)
            {
                case GridTool::Pointer:     return "Pointer";
                case GridTool::Pencil:      return "Pencil";
                case GridTool::Scissors:    return "Scissors";
                case GridTool::Fade:        return "Fade";
                case GridTool::Eraser:      return "Eraser";
                case GridTool::Loop:        return "Loop";
                case GridTool::ContextMenu: return "Menu";
            }
            return "Pointer";
        }

        void paintButton (juce::Graphics& g, bool hi, bool down) override
        {
            auto b = getLocalBounds().toFloat().reduced (0.5f);
            juce::Colour bg = isRightSlot ? TabLogicTheme::kPanelDark : TabLogicTheme::kPanelBg;
            if (down) bg = bg.brighter (0.16f);
            else if (hi) bg = bg.brighter (0.09f);

            g.setColour (bg);
            g.fillRoundedRectangle (b, 4.5f);
            g.setColour (isRightSlot ? TabLogicTheme::kAmberTape.withAlpha (0.45f)
                                     : TabLogicTheme::kCreamText.withAlpha (0.24f));
            g.drawRoundedRectangle (b, 4.5f, 0.9f);

            // Tiny L / R badge on left
            auto r = getLocalBounds().reduced (4, 0);
            auto badge = r.removeFromLeft (12);
            g.setColour (isRightSlot ? TabLogicTheme::kAmberTape : TabLogicTheme::kForestAccent.brighter (0.25f));
            g.setFont (TabLogicTheme::lcdFont (8.5f));
            g.drawText (isRightSlot ? "R" : "L", badge, juce::Justification::centred);

            // Crisp vector tool icon
            auto ic = r.removeFromLeft (16).toFloat();
            const float cx = ic.getCentreX();
            const float cy = ic.getCentreY();
            g.setColour (TabLogicTheme::kCreamText);
            switch (tool)
            {
                case GridTool::Pointer:
                {
                    juce::Path p;
                    p.startNewSubPath (cx - 3.5f, cy - 5.0f);
                    p.lineTo (cx - 3.5f, cy + 4.5f);
                    p.lineTo (cx - 0.5f, cy + 2.2f);
                    p.lineTo (cx + 3.5f, cy + 2.0f);
                    p.closeSubPath();
                    g.fillPath (p);
                    break;
                }
                case GridTool::Pencil:
                {
                    g.drawLine (cx - 4.0f, cy + 4.0f, cx + 3.5f, cy - 3.5f, 2.0f);
                    g.fillEllipse (cx - 5.0f, cy + 3.0f, 2.5f, 2.5f);
                    break;
                }
                case GridTool::Scissors:
                {
                    g.drawLine (cx - 4.0f, cy - 4.0f, cx + 4.0f, cy + 3.5f, 1.4f);
                    g.drawLine (cx + 4.0f, cy - 4.0f, cx - 4.0f, cy + 3.5f, 1.4f);
                    g.drawEllipse (cx - 5.0f, cy + 2.0f, 3.5f, 3.5f, 1.1f);
                    g.drawEllipse (cx + 1.5f, cy + 2.0f, 3.5f, 3.5f, 1.1f);
                    break;
                }
                case GridTool::Fade:
                {
                    juce::Path tri;
                    tri.addTriangle (cx - 4.5f, cy + 4.0f, cx + 4.5f, cy - 4.0f, cx + 4.5f, cy + 4.0f);
                    g.strokePath (tri, juce::PathStrokeType (1.3f));
                    break;
                }
                case GridTool::Eraser:
                {
                    g.drawRoundedRectangle (cx - 4.5f, cy - 3.0f, 9.0f, 6.0f, 1.2f, 1.3f);
                    g.fillRect (cx - 4.5f, cy - 3.0f, 4.0f, 6.0f);
                    break;
                }
                case GridTool::Loop:
                {
                    g.drawRoundedRectangle (cx - 4.5f, cy - 2.5f, 9.0f, 5.0f, 2.0f, 1.3f);
                    break;
                }
                case GridTool::ContextMenu:
                {
                    for (int k = -1; k <= 1; ++k)
                        g.drawHorizontalLine (static_cast<int> (cy + static_cast<float> (k) * 3.0f), cx - 4.0f, cx + 4.0f);
                    break;
                }
            }

            r.removeFromLeft (2);
            auto arr = r.removeFromRight (10);
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.7f));
            g.setFont (TabLogicTheme::uiFont (7.5f, true));
            g.drawText ("v", arr, juce::Justification::centred);

            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (9.2f, true));
            g.drawText (toolName (tool), r, juce::Justification::centredLeft, true);
        }
    };

    GridTool leftTool  = GridTool::Pointer;
    GridTool rightTool = GridTool::ContextMenu;

    juce::TextButton addTrackBtn  { "+" };
    juce::TextButton autoBtn      { "Auto" };
    juce::TextButton autoModeBtn  { "Vol" };
    ToolPillButton   leftToolBtn  { false };
    ToolPillButton   rightToolBtn { true };
    juce::Label  hZoomLabel { {}, "H" };
    juce::Slider hZoomSlider;
    juce::Label  vZoomLabel { {}, "V" };
    juce::Slider vZoomSlider;
    juce::Label  zoomLabel;

    DragMode dragMode = DragMode::None;
    te::Clip* draggedClip = nullptr;
    te::Clip* selectedClip = nullptr;
    int draggedTrackIdx = -1;
    int draggedAutoPointIdx = -1;
    double dragOriginStartSec = 0.0;
    double dragOriginLenSec = 0.0;
    double dragClickOffsetSec = 0.0;
    double cycleAnchorSec = 0.0;
    double cycleOrigStartSec = 0.0;
    double cycleOrigEndSec = 0.0;
    bool cycleHasDragged = false;

    // Live recording preview tracking
    bool wasRecording = false;
    double recordStartSec = 0.0;

    // Drag-and-drop highlight state
    bool isFileDragActive = false;
    int fileDragTrackIdx = -1;
    double fileDragSec = 0.0;

    // Fast cached peak bins per audio file (256 bins per file)
    juce::AudioFormatManager waveformFormatMgr;
    std::map<juce::String, std::vector<float>> waveformPeaksCache;

    // Inline track rename editor (Logic Pro double-click or Shift+Return)
    std::unique_ptr<juce::TextEditor> renameEditor;
    int renamingTrackIdx = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimelineView)
};
