#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include <functional>

namespace te = tracktion;

/**
 * Logic Pro–style Tracks Area:
 *  - Tracks sub-toolbar (+ Track, Zoom -/+, bar range indicator)
 *  - Interactive Track Headers (selection highlight, M/S/R buttons, instrument name, mini volume bar)
 *  - Dual-strip Ruler: draggable Amber Cycle/Loop Bar + Bar/Beat Ruler with playhead scrub
 *  - Saturated Regions with live MIDI note preview silhouettes, drag-to-move, right-edge drag-to-resize,
 *    and double-click to open in Piano Roll.
 */
class TimelineView : public juce::Component,
                     private juce::Timer
{
public:
    enum class AutomationParam { Volume, Pan };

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

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    std::function<void (int trackIdx)> onTrackSelected;
    std::function<void (int trackIdx)> onOpenClipInEditor;
    std::function<void ()>             onAddTrack;
    std::function<void ()>             onMixChanged;

private:
    enum class DragMode { None, ScrubPlayhead, DrawCycle, MoveClip, ResizeClip, HeaderVolume, EditAutomation };

    void timerCallback() override;
    double getBpm() const;
    double getViewLengthSec() const;
    float timeToX (double seconds, float areaX, float areaW) const;
    double xToTime (float x, float areaX, float areaW) const;
    te::Clip* findClipAt (juce::Point<float> pos, int& outTrackIdx, bool& onRightEdge) const;
    te::AutomatableParameter* getAutoParamForTrack (te::AudioTrack& track) const;

    te::Edit& edit;
    int selectedTrackIdx = 0;
    double visibleBars = 12.0;
    double scrollSec = 0.0;
    float trackHeight = 68.0f;
    bool showAutomation = false;
    AutomationParam autoParam = AutomationParam::Volume;

    static constexpr float kToolBarH    = 30.0f;
    static constexpr float kCycleH      = 14.0f;
    static constexpr float kRulerH      = 24.0f;
    static constexpr float kHeaderW     = 226.0f;

    juce::TextButton addTrackBtn  { "+ Track" };
    juce::TextButton autoBtn      { "Auto (A)" };
    juce::TextButton autoModeBtn  { "Vol" };
    juce::TextButton addMarkerBtn { "+ Marker" };
    juce::Label  hZoomLabel { {}, "H" };
    juce::Slider hZoomSlider;
    juce::Label  vZoomLabel { {}, "V" };
    juce::Slider vZoomSlider;
    juce::Label  zoomLabel;

    DragMode dragMode = DragMode::None;
    te::Clip* draggedClip = nullptr;
    int draggedTrackIdx = -1;
    int draggedAutoPointIdx = -1;
    double dragOriginStartSec = 0.0;
    double dragOriginLenSec = 0.0;
    double dragClickOffsetSec = 0.0;
    double cycleAnchorSec = 0.0;
    bool cycleHasDragged = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimelineView)
};
