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
 * Logic Pro–style Console Mixer:
 *  - Horizontally scrollable channel strips with MacBook trackpad Pinch-to-Zoom (mouseMagnify)
 *    & Option/Cmd+Scroll strip width zooming (98..172 px) + smooth two-finger horizontal swipe!
 *  - Every Musical Channel Strip shows:
 *      - Colour bar + Track Name
 *      - Clickable 7-band Revamp EQ thumbnail
 *      - Green MIDI FX slot (Arpeggiator, Chord Trigger, Transposer, Velocity)
 *      - Purple Instrument slot + 3 Audio FX insert slots
 *      - Clear SENDS rows ("+ Send 1", "+ Send 2" -> Bus 1 Reverb, Bus 2 Delay, Bus 3 Chorus, Bus 4 Aux)
 *      - Explicitly labeled PAN knob (with live C / L / R readout)
 *      - Long Vertical Fader + Live Stereo LevelMeterBar + dB readout + M / S / R
 *  - Dedicated AUX BUSES section (Bus 1 Reverb, Bus 2 Delay, Bus 3 Chorus, Bus 4 Custom Aux)
 *  - Pinned Stereo Out Master Strip on the right.
 */
class MixerView : public juce::Component
{
public:
    explicit MixerView (te::Edit& editToUse);
    ~MixerView() override;

    void setSelectedTrackIndex (int idx);
    void setStripWidth (int px);
    int  getStripWidth() const noexcept { return stripWidthPx; }
    void rebuildStrips();
    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    std::function<void (int trackIdx)>                                 onTrackSelected;
    std::function<void (int trackIdx)>                                 onOpenEqForTrack;
    std::function<void (int trackIdx, TabLogicPluginSlots::SlotKind)>  onOpenPluginBrowser;
    std::function<void ()>                                             onMixChanged;

private:
    struct Strip : public juce::Component
    {
        te::Edit& edit;
        te::AudioTrack* track = nullptr;
        int trackIndex = 0;
        bool isSelected = false;
        bool isAuxBus = false;
        int auxBusIdx = -1;
        juce::Colour accent;

        juce::Label nameLabel;
        juce::Label auxInputBadge;
        juce::Rectangle<int> eqThumbBounds;
        TabLogicPluginSlots::SlotButton midiFxSlot;
        TabLogicPluginSlots::SlotButton instSlot;
        std::array<TabLogicPluginSlots::SlotButton, 3> fxSlots;

        juce::Label sendsHeader { {}, "SENDS" };
        TabLogicSendSlotRow sendRow1;
        TabLogicSendSlotRow sendRow2;

        juce::Label panLabel { {}, "PAN C" };
        juce::Slider panKnob;
        juce::Slider fader;
        LevelMeterBar meter { true };
        juce::Label dbLabel;
        juce::TextButton muteBtn { "M" };
        juce::TextButton soloBtn { "S" };
        juce::TextButton armBtn  { "R" };

        std::function<void (int)>                                 onSelect;
        std::function<void (int)>                                 onOpenEq;
        std::function<void (int, TabLogicPluginSlots::SlotKind)>  onBrowsePlugins;
        std::function<void ()>                                    onChange;
        std::function<void ()>                                    onRequestRebuild;

        Strip (te::Edit& e, te::AudioTrack& t, int index);
        ~Strip() override;
        void refreshPluginSlots();
        void updatePanLabel (float pan);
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
        juce::Slider fader;
        LevelMeterBar meter { true };
        juce::Label dbLabel;
        std::function<void ()> onAuxAdded;

        explicit MasterStrip (te::Edit& e);
        ~MasterStrip() override;
        void paint (juce::Graphics& g) override;
        void resized() override;
    };

    te::Edit& edit;
    int selectedTrackIdx = 0;
    int stripWidthPx = 136; // Pinch-to-zoom 98 .. 176 px!
    juce::Viewport viewport;
    juce::Component stripContainer;
    juce::OwnedArray<Strip> strips;
    std::unique_ptr<AuxDivider> auxDivider;
    std::unique_ptr<MasterStrip> masterStrip;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerView)
};
