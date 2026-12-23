#include "InspectorView.h"
#include "TabLogicLookAndFeel.h"

#include <cmath>

namespace
{
    void drawMiniEqCurve (juce::Graphics& g, juce::Rectangle<float> area, const RevampEqState& eq)
    {
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (area, 5.0f);

        g.setColour (TabLogicTheme::kGridSub);
        g.drawHorizontalLine (static_cast<int> (area.getCentreY()), area.getX() + 3.0f, area.getRight() - 3.0f);

        juce::Path curve;
        constexpr int steps = 48;
        for (int s = 0; s <= steps; ++s)
        {
            const float norm = static_cast<float> (s) / static_cast<float> (steps);
            const double freq = 20.0 * std::pow (1000.0, norm);
            double db = 0.0;

            if (eq.enabled)
            {
                for (int i = 0; i < 7; ++i)
                {
                    const auto& b = eq.bands[static_cast<size_t> (i)];
                    if (! b.enabled) continue;
                    if (b.isFilter)
                    {
                        if (i == 0 && freq < b.frequencyHz)
                            db -= 18.0 * std::log2 (b.frequencyHz / freq);
                        else if (i == 6 && freq > b.frequencyHz)
                            db -= 18.0 * std::log2 (freq / b.frequencyHz);
                    }
                    else
                    {
                        const double dist = std::log2 (freq / b.frequencyHz);
                        db += b.gainDb * std::exp (-dist * dist * 1.6);
                    }
                }
            }

            db = juce::jlimit (-24.0, 24.0, db);
            const float x = area.getX() + 4.0f + norm * (area.getWidth() - 8.0f);
            const float y = area.getCentreY() - static_cast<float> (db / 24.0) * (area.getHeight() * 0.42f);
            if (s == 0) curve.startNewSubPath (x, y);
            else        curve.lineTo (x, y);
        }

        g.setColour (eq.enabled ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream.withAlpha (0.45f));
        g.strokePath (curve, juce::PathStrokeType (1.8f));

        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::uiFont (9.5f, true));
        g.drawText (eq.enabled ? "EQ  (ON)" : "EQ  (Click)", area.toNearestInt().reduced (6, 2),
                    juce::Justification::topLeft);

        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (area.reduced (0.5f), 5.0f, 1.0f);
    }

    juce::String formatDb (double db)
    {
        if (db <= -59.5) return "-inf";
        return (db > 0.05 ? "+" : "") + juce::String (db, 1);
    }
}

InspectorView::InspectorView (te::Edit& editToUse)
    : edit (editToUse)
{
    headerTitle.setFont (TabLogicTheme::uiFont (13.0f, true));
    headerTitle.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
    addAndMakeVisible (headerTitle);

    addTrackBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
    addTrackBtn.onClick = [this]
    {
        if (onAddTrack) onAddTrack();
    };
    addAndMakeVisible (addTrackBtn);

    instSlotBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlaySurfaceTop);
    instSlotBtn.onClick = [this]
    {
        if (auto* t = getSelectedTrack())
        {
            if (auto* inst = getFirstInstrument (*t))
            {
                inst->showWindowExplicitly();
                return;
            }
        }
        if (onOpenPluginBrowser) onOpenPluginBrowser (selectedTrackIdx);
    };
    addAndMakeVisible (instSlotBtn);

    fxSlotBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
    fxSlotBtn.onClick = [this]
    {
        if (onOpenPluginBrowser) onOpenPluginBrowser (selectedTrackIdx);
    };
    addAndMakeVisible (fxSlotBtn);

    auto styleSmallLabel = [] (juce::Label& l)
    {
        l.setJustificationType (juce::Justification::centred);
        l.setFont (TabLogicTheme::uiFont (10.0f, false));
        l.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    };
    styleSmallLabel (send1Label);
    styleSmallLabel (send2Label);
    styleSmallLabel (trackStripTitle);
    styleSmallLabel (masterStripTitle);
    addAndMakeVisible (send1Label);
    addAndMakeVisible (send2Label);
    addAndMakeVisible (trackStripTitle);
    addAndMakeVisible (masterStripTitle);

    auto setupSendKnob = [this] (juce::Slider& s, int slotIndex)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (-60.0, 6.0, 0.5);
        s.setValue (-60.0, juce::dontSendNotification);
        s.setTooltip (slotIndex == 0 ? "Bus 1 (Reverb) Send Level" : "Bus 2 (Delay) Send Level");
        s.onValueChange = [this, &s, slotIndex]
        {
            if (isSyncingControls) return;
            if (auto* t = getSelectedTrack())
            {
                auto sends = TrackSendsState::loadFromTrack (*t);
                sends.slots[static_cast<size_t> (slotIndex)].gainDb  = s.getValue();
                sends.slots[static_cast<size_t> (slotIndex)].enabled = (s.getValue() > -59.5);
                TrackSendsState::saveToTrack (*t, sends);
            }
        };
        addAndMakeVisible (s);
    };
    setupSendKnob (send1Knob, 0);
    setupSendKnob (send2Knob, 1);

    trackPanKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    trackPanKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    trackPanKnob.setRange (-1.0, 1.0, 0.01);
    trackPanKnob.setDoubleClickReturnValue (true, 0.0);
    trackPanKnob.onValueChange = [this]
    {
        if (isSyncingControls) return;
        if (auto* t = getSelectedTrack())
            if (auto* vp = t->getVolumePlugin())
                vp->setPan (static_cast<float> (trackPanKnob.getValue()));
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (trackPanKnob);

    auto setupFader = [] (juce::Slider& f)
    {
        f.setSliderStyle (juce::Slider::LinearVertical);
        f.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        f.setRange (-60.0, 6.0, 0.1);
        f.setSkewFactorFromMidPoint (-12.0);
        f.setDoubleClickReturnValue (true, 0.0);
    };
    setupFader (trackFader);
    trackFader.onValueChange = [this]
    {
        if (isSyncingControls) return;
        if (auto* t = getSelectedTrack())
            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb (static_cast<float> (trackFader.getValue()));
        trackDbLabel.setText (formatDb (trackFader.getValue()), juce::dontSendNotification);
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (trackFader);
    addAndMakeVisible (trackMeter);

    setupFader (masterFader);
    masterFader.onValueChange = [this]
    {
        if (isSyncingControls) return;
        if (auto mp = edit.getMasterVolumePlugin())
            mp->setVolumeDb (static_cast<float> (masterFader.getValue()));
        masterDbLabel.setText (formatDb (masterFader.getValue()), juce::dontSendNotification);
    };
    addAndMakeVisible (masterFader);
    addAndMakeVisible (masterMeter);

    for (auto* l : { &trackDbLabel, &masterDbLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setFont (TabLogicTheme::lcdFont (10.0f));
        l->setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
        addAndMakeVisible (*l);
    }

    muteBtn.setClickingTogglesState (true);
    muteBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.15f));
    muteBtn.onClick = [this]
    {
        if (auto* t = getSelectedTrack()) t->setMute (muteBtn.getToggleState());
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (muteBtn);

    soloBtn.setClickingTogglesState (true);
    soloBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kPurplePlay);
    soloBtn.onClick = [this]
    {
        if (auto* t = getSelectedTrack()) t->setSolo (soloBtn.getToggleState());
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (soloBtn);

    armBtn.setClickingTogglesState (true);
    armBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kRecordRed);
    armBtn.onClick = [this]
    {
        if (auto* t = getSelectedTrack())
        {
            for (auto* input : edit.getAllInputDevices())
                input->setRecordingEnabled (t->itemID, armBtn.getToggleState());
        }
        if (onMixChanged) onMixChanged();
    };
    addAndMakeVisible (armBtn);

    if (auto* masterLm = edit.getMasterPluginList().findFirstPluginOfType<te::LevelMeterPlugin>())
        masterMeter.setMeasurer (&masterLm->measurer);

    refreshFromEdit();
    startTimerHz (8);
}

InspectorView::~InspectorView()
{
    stopTimer();
    trackMeter.setMeasurer (nullptr);
    masterMeter.setMeasurer (nullptr);
}

te::AudioTrack* InspectorView::getSelectedTrack() const
{
    auto tracks = te::getAudioTracks (edit);
    if (tracks.isEmpty()) return nullptr;
    return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
}

te::ExternalPlugin* InspectorView::getFirstInstrument (te::AudioTrack& track) const
{
    for (auto* p : track.pluginList)
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            if (ext->desc.isInstrument)
                return ext;
    return nullptr;
}

void InspectorView::setSelectedTrackIndex (int idx)
{
    selectedTrackIdx = juce::jmax (0, idx);
    refreshFromEdit();
}

void InspectorView::timerCallback()
{
    // Keep EQ thumbnail & live mix values synced if changed from Mixer or EqPanel
    if (isVisible())
    {
        if (auto* t = getSelectedTrack())
        {
            if (auto* vp = t->getVolumePlugin())
            {
                if (! trackFader.isMouseButtonDown())
                {
                    isSyncingControls = true;
                    trackFader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
                    trackDbLabel.setText (formatDb (vp->getVolumeDb()), juce::dontSendNotification);
                    isSyncingControls = false;
                }
                if (! trackPanKnob.isMouseButtonDown())
                {
                    isSyncingControls = true;
                    trackPanKnob.setValue (vp->getPan(), juce::dontSendNotification);
                    isSyncingControls = false;
                }
            }
            muteBtn.setToggleState (t->isMuted (false), juce::dontSendNotification);
            soloBtn.setToggleState (t->isSolo (false), juce::dontSendNotification);
        }
        repaint (eqThumbBounds);
    }
}

void InspectorView::refreshFromEdit()
{
    isSyncingControls = true;

    auto* t = getSelectedTrack();
    if (t != nullptr)
    {
        headerTitle.setText ("T" + juce::String (selectedTrackIdx + 1) + "  " + t->getName(),
                             juce::dontSendNotification);
        trackStripTitle.setText (t->getName(), juce::dontSendNotification);

        if (auto* inst = getFirstInstrument (*t))
            instSlotBtn.setButtonText (inst->getName());
        else
            instSlotBtn.setButtonText ("+ Instrument...");

        juce::StringArray fxNames;
        for (auto* p : t->pluginList)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                if (! ext->desc.isInstrument)
                    fxNames.add (ext->getName());

        fxSlotBtn.setButtonText (fxNames.isEmpty() ? "+ Audio FX..." : fxNames.joinIntoString (", "));

        auto sends = TrackSendsState::loadFromTrack (*t);
        send1Knob.setValue (sends.slots[0].gainDb, juce::dontSendNotification);
        send2Knob.setValue (sends.slots[1].gainDb, juce::dontSendNotification);

        if (auto* vp = t->getVolumePlugin())
        {
            trackPanKnob.setValue (vp->getPan(), juce::dontSendNotification);
            trackFader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
            trackDbLabel.setText (formatDb (vp->getVolumeDb()), juce::dontSendNotification);
        }
        muteBtn.setToggleState (t->isMuted (false), juce::dontSendNotification);
        soloBtn.setToggleState (t->isSolo (false), juce::dontSendNotification);

        if (auto* lm = t->getLevelMeterPlugin())
            trackMeter.setMeasurer (&lm->measurer);
        else
            trackMeter.setMeasurer (nullptr);
    }

    if (auto mp = edit.getMasterVolumePlugin())
    {
        masterFader.setValue (mp->getVolumeDb(), juce::dontSendNotification);
        masterDbLabel.setText (formatDb (mp->getVolumeDb()), juce::dontSendNotification);
    }

    isSyncingControls = false;
    repaint();
}

void InspectorView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (TabLogicTheme::kPanelBg);
    g.fillRoundedRectangle (b, 8.0f);

    // Selected track color strip along top edge
    g.setColour (TabLogicTheme::trackColour (selectedTrackIdx));
    g.fillRoundedRectangle (b.removeFromTop (4.0f), 2.0f);

    // Live clickable 7-band Revamp EQ thumbnail
    if (! eqThumbBounds.isEmpty())
    {
        auto* t = getSelectedTrack();
        const auto eq = t != nullptr ? RevampEqState::loadFromTrack (*t) : RevampEqState::makeDefault();
        drawMiniEqCurve (g, eqThumbBounds.toFloat(), eq);
    }

    // Subtle divider between track channel strip & Stereo Out master strip
    const int divX = getWidth() / 2 + 12;
    g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.6f));
    g.drawVerticalLine (divX, static_cast<float> (trackStripTitle.getY()), static_cast<float> (getHeight() - 10));

    g.setColour (TabLogicTheme::kWalnutEdge);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 8.0f, 1.0f);
}

void InspectorView::resized()
{
    auto a = getLocalBounds().reduced (10);
    a.removeFromTop (4);

    auto topRow = a.removeFromTop (24);
    addTrackBtn.setBounds (topRow.removeFromRight (64));
    topRow.removeFromRight (4);
    headerTitle.setBounds (topRow);

    a.removeFromTop (8);
    eqThumbBounds = a.removeFromTop (52);

    a.removeFromTop (8);
    instSlotBtn.setBounds (a.removeFromTop (24));
    a.removeFromTop (4);
    fxSlotBtn.setBounds (a.removeFromTop (24));

    a.removeFromTop (8);
    auto sendsRow = a.removeFromTop (50);
    auto s1 = sendsRow.removeFromLeft (sendsRow.getWidth() / 2);
    auto s2 = sendsRow;
    send1Label.setBounds (s1.removeFromTop (14));
    send1Knob.setBounds (s1.reduced (16, 0));
    send2Label.setBounds (s2.removeFromTop (14));
    send2Knob.setBounds (s2.reduced (16, 0));

    a.removeFromTop (8);

    // Dual side-by-side channel strips (Selected Track | Stereo Out)
    auto leftStrip = a.removeFromLeft (a.getWidth() / 2 + 6);
    a.removeFromLeft (8);
    auto rightStrip = a;

    trackStripTitle.setBounds (leftStrip.removeFromTop (16));
    trackPanKnob.setBounds (leftStrip.removeFromTop (40).reduced (22, 0));
    auto msrRow = leftStrip.removeFromBottom (24);
    const int bw = (msrRow.getWidth() - 6) / 3;
    muteBtn.setBounds (msrRow.removeFromLeft (bw));
    msrRow.removeFromLeft (3);
    soloBtn.setBounds (msrRow.removeFromLeft (bw));
    msrRow.removeFromLeft (3);
    armBtn.setBounds (msrRow);
    leftStrip.removeFromBottom (4);
    trackDbLabel.setBounds (leftStrip.removeFromBottom (16));
    leftStrip.removeFromBottom (2);
    trackMeter.setBounds (leftStrip.removeFromRight (16).reduced (1, 4));
    trackFader.setBounds (leftStrip);

    masterStripTitle.setBounds (rightStrip.removeFromTop (16));
    rightStrip.removeFromTop (40); // align with Pan row
    rightStrip.removeFromBottom (28); // align with M/S/R row
    masterDbLabel.setBounds (rightStrip.removeFromBottom (16));
    rightStrip.removeFromBottom (2);
    masterMeter.setBounds (rightStrip.removeFromRight (16).reduced (1, 4));
    masterFader.setBounds (rightStrip);
}

void InspectorView::mouseDown (const juce::MouseEvent& e)
{
    if (eqThumbBounds.contains (e.getPosition()))
    {
        if (onOpenEqForTrack)
            onOpenEqForTrack (selectedTrackIdx);
    }
}
