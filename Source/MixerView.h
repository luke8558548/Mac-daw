#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "LevelMeterBar.h"
#include "EqWindow.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"
#include "MidiFxPlugin.h"

#include <array>
#include <functional>

namespace te = tracktion;

/**
 * Logic Pro 11–style Console Mixer:
 *  - MacBook trackpad Pinch-to-Zoom (mouseMagnify) & Option/Cmd+Scroll strip width zooming (102..176 px)
 *  - Logic Pro Dynamic Slot Expansion (shows filled FX/Send slots + 1 empty "+" slot) so Volume Faders
 *    ALWAYS stay tall, calibrated, and spacious (>= 135 px fader travel)!
 *  - Compact 18x18 circular Ring-Arc Send Wheels + 20px inline center-detent Pan Wheels
 *  - M / S / R / I (Input Monitor) + Peak-Hold/Clip Stereo Meters
 *  - Dedicated AUX BUSES section + Pinned Stereo Out Master Strip with "+ Aux Bus".
 */
class MixerView : public juce::Component,
                  private juce::Timer
{
public:
    enum class ViewFilter { All, TracksOnly, BusesOnly, AudioOnly, InstOnly, Guitars, Keys, Drums, Vocals };

    explicit MixerView (te::Edit& editToUse);
    ~MixerView() override;

    void setSelectedTrackIndex (int idx);
    void setDetachedMode (bool detached) { isDetachedWindow = detached; popOutBtn.setVisible (! detached); resized(); }
    void setViewFilter (ViewFilter f);
    ViewFilter getViewFilter() const noexcept { return viewFilter; }
    void setStripWidth (int px);
    int  getStripWidth() const noexcept { return stripWidthPx; }
    int  getFirstStripFaderHeight() const noexcept { return strips.isEmpty() ? 0 : strips.getFirst()->fader.getHeight(); }
    void rebuildStrips();
    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    std::function<void (int trackIdx)>                                 onTrackSelected;
    std::function<void (int trackIdx)>                                 onOpenEqForTrack;
    std::function<void (int trackIdx, TabLogicPluginSlots::SlotKind)>  onOpenPluginBrowser;
    std::function<void ()>                                             onMixChanged;
    std::function<void ()>                                             onPopOutMixer;
    std::function<void (int actionId)>                                 onOpenMasteringAssistant;

    bool hasMasterAssistButton() const noexcept { return masterStrip != nullptr && masterStrip->masterAssistBtn.isVisible(); }

private:
    void timerCallback() override;

    struct Strip : public juce::Component
    {
        te::Edit& edit;
        te::AudioTrack* track = nullptr;
        int trackIndex = 0;
        int visibleFxSlots = 1;
        bool isSelected = false;
        bool isAuxBus = false;
        int auxBusIdx = -1;
        juce::Colour accent;

        juce::Label nameLabel;
        juce::Rectangle<int> iconBounds;
        juce::Label auxInputBadge;
        juce::Rectangle<int> eqThumbBounds;
        TabLogicPluginSlots::SlotButton midiFxSlot;
        TabLogicPluginSlots::SlotButton instSlot;
        std::array<TabLogicPluginSlots::SlotButton, 5> fxSlots;

        TabLogicOutputRow   outputRow;

        TabLogicPanWheel panWheel;
        TabLogicBusKnobBank busKnobBank;
        ProsodyVolumeSlider fader;
        LevelMeterBar meter { true };
        juce::Label dbLabel;
        juce::TextButton muteBtn { "M" };
        juce::TextButton soloBtn { "S" };
        juce::TextButton armBtn  { "R" };
        juce::TextButton monBtn  { "I" };

        std::function<void (int)>                                 onSelect;
        std::function<void (int)>                                 onOpenEq;
        std::function<void (int, TabLogicPluginSlots::SlotKind)>  onBrowsePlugins;
        std::function<void ()>                                    onChange;
        std::function<void ()>                                    onRequestRebuild;
        std::function<void (int fxSlotIdx, juce::Point<int> screenPos, bool copyMode)> onExternalFxDrop;

        Strip (te::Edit& e, te::AudioTrack& t, int index);
        ~Strip() override;
        void refreshPluginSlots();
        void paint (juce::Graphics& g) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent& e) override;
    };

    struct AuxDivider : public juce::Component
    {
        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.28f));
            g.drawVerticalLine (static_cast<int> (b.getCentreX()), 6.0f, b.getHeight() - 6.0f);

            g.saveState();
            g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, b.getCentreX(), b.getCentreY()));
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
            g.setFont (TabLogicTheme::uiFont (9.0f, true));
            g.drawText ("AUX BUSES", juce::Rectangle<float> (b.getCentreX() - 48.0f, b.getCentreY() - 8.0f, 96.0f, 16.0f).toNearestInt(),
                        juce::Justification::centred);
            g.restoreState();
        }
    };

    struct MasterStrip : public juce::Component
    {
        te::Edit& edit;
        juce::Label titleLabel { {}, "Stereo Out" };
        juce::Label subLabel   { {}, "Master" };
        juce::TextButton addAuxBtn { "+ Aux Bus" };
        TabLogicRightClickButton masterAssistBtn { "Master Assist" };
        std::array<TabLogicPluginSlots::SlotButton, 2> masterFxSlots;
        ProsodyVolumeSlider fader;
        LevelMeterBar meter { true };
        juce::Label dbLabel;
        juce::TextButton monoBtn { "MONO" };
        juce::TextButton dimBtn  { "DIM" };
        std::function<void ()> onAuxAdded;
        std::function<void ()> onMasterFxChanged;
        std::function<void (int actionId)> onOpenMasteringAssistant;

        explicit MasterStrip (te::Edit& e);
        ~MasterStrip() override;
        void refreshMasterSlots();
        void paint (juce::Graphics& g) override;
        void resized() override;
    };

    te::Edit& edit;
    int selectedTrackIdx = 0;
    int stripWidthPx = 136; // Pinch-to-zoom 102 .. 176 px!
    bool isDetachedWindow = false;
    ViewFilter viewFilter = ViewFilter::All;
    juce::TextButton filterAllBtn     { "All" };
    juce::TextButton filterAudioBtn   { "Audio" };
    juce::TextButton filterInstBtn    { "Inst" };
    juce::TextButton filterTracksBtn  { "Tracks" };
    juce::TextButton filterBusesBtn   { "Buses" };
    juce::TextButton filterGuitarsBtn { "Guitars" };
    juce::TextButton filterKeysBtn    { "Keys" };
    juce::TextButton filterDrumsBtn   { "Drums" };
    juce::TextButton filterVocalsBtn  { "Vocals" };
    juce::TextButton mixSnapABtn      { "Mix A" };
    juce::TextButton mixSnapBBtn      { "Mix B" };
    juce::TextButton mixSnapCBtn      { "Mix C" };
    juce::TextButton popOutBtn        { "Pop Out" };
    void refreshMixSnapshotButtons();
    void handleCrossTrackFxDrop (te::AudioTrack* srcTrack, int fxSlotIdx, juce::Point<int> screenPos, bool copyMode);
    juce::Viewport viewport;
    juce::Component stripContainer;
    juce::OwnedArray<Strip> strips;
    std::unique_ptr<AuxDivider> auxDivider;
    std::unique_ptr<MasterStrip> masterStrip;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerView)
};
