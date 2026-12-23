#include "MixerView.h"
#include "TabLogicLookAndFeel.h"

#include <cmath>

namespace
{
    juce::String mixerFormatDb (double db)
    {
        if (db <= -59.5) return "-inf";
        return (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB";
    }

    void drawStripEqThumb (juce::Graphics& g, juce::Rectangle<float> area, const RevampEqState& eq)
    {
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (area, 4.0f);
        g.setColour (TabLogicTheme::kGridSub);
        g.drawHorizontalLine (static_cast<int> (area.getCentreY()), area.getX() + 2.0f, area.getRight() - 2.0f);

        juce::Path curve;
        constexpr int steps = 32;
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
                        if (i == 0 && freq < b.frequencyHz) db -= 18.0 * std::log2 (b.frequencyHz / freq);
                        else if (i == 6 && freq > b.frequencyHz) db -= 18.0 * std::log2 (freq / b.frequencyHz);
                    }
                    else
                    {
                        const double dist = std::log2 (freq / b.frequencyHz);
                        db += b.gainDb * std::exp (-dist * dist * 1.6);
                    }
                }
            }
            db = juce::jlimit (-24.0, 24.0, db);
            const float x = area.getX() + 3.0f + norm * (area.getWidth() - 6.0f);
            const float y = area.getCentreY() - static_cast<float> (db / 24.0) * (area.getHeight() * 0.42f);
            if (s == 0) curve.startNewSubPath (x, y);
            else        curve.lineTo (x, y);
        }

        g.setColour (eq.enabled ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream.withAlpha (0.4f));
        g.strokePath (curve, juce::PathStrokeType (1.5f));
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);
    }
}

MixerView::Strip::Strip (te::AudioTrack& t, int index)
    : track (&t),
      trackIndex (index),
      accent (TabLogicTheme::trackColour (index))
{
    nameLabel.setText (t.getName(), juce::dontSendNotification);
    nameLabel.setJustificationType (juce::Justification::centred);
    nameLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
    nameLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
    nameLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (nameLabel);

    juce::String instText = "Audio";
    for (auto* p : t.pluginList)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
        {
            instText = ext->getName();
            break;
        }
    }
    instLabel.setText (instText, juce::dontSendNotification);
    instLabel.setJustificationType (juce::Justification::centred);
    instLabel.setFont (TabLogicTheme::uiFont (9.5f, false));
    instLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    instLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (instLabel);

    auto sends = TrackSendsState::loadFromTrack (t);
    auto setupSend = [this] (juce::Slider& s, int slotIdx, double val)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (-60.0, 6.0, 0.5);
        s.setValue (val, juce::dontSendNotification);
        s.setTooltip (slotIdx == 0 ? "Bus 1 (Reverb)" : "Bus 2 (Delay)");
        s.onValueChange = [this, &s, slotIdx]
        {
            auto st = TrackSendsState::loadFromTrack (*track);
            st.slots[static_cast<size_t> (slotIdx)].gainDb  = s.getValue();
            st.slots[static_cast<size_t> (slotIdx)].enabled = (s.getValue() > -59.5);
            TrackSendsState::saveToTrack (*track, st);
        };
        addAndMakeVisible (s);
    };
    setupSend (send1Knob, 0, sends.slots[0].gainDb);
    setupSend (send2Knob, 1, sends.slots[1].gainDb);

    panKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    panKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    panKnob.setRange (-1.0, 1.0, 0.01);
    panKnob.setDoubleClickReturnValue (true, 0.0);
    if (auto* vp = t.getVolumePlugin())
        panKnob.setValue (vp->getPan(), juce::dontSendNotification);
    panKnob.onValueChange = [this]
    {
        if (auto* vp = track->getVolumePlugin())
            vp->setPan (static_cast<float> (panKnob.getValue()));
        if (onChange) onChange();
    };
    addAndMakeVisible (panKnob);

    fader.setSliderStyle (juce::Slider::LinearVertical);
    fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    fader.setRange (-60.0, 6.0, 0.1);
    fader.setSkewFactorFromMidPoint (-12.0);
    fader.setDoubleClickReturnValue (true, 0.0);
    if (auto* vp = t.getVolumePlugin())
    {
        fader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
        dbLabel.setText (mixerFormatDb (vp->getVolumeDb()), juce::dontSendNotification);
    }
    fader.onValueChange = [this]
    {
        if (auto* vp = track->getVolumePlugin())
            vp->setVolumeDb (static_cast<float> (fader.getValue()));
        dbLabel.setText (mixerFormatDb (fader.getValue()), juce::dontSendNotification);
        if (onChange) onChange();
    };
    addAndMakeVisible (fader);

    if (auto* lm = t.getLevelMeterPlugin())
        meter.setMeasurer (&lm->measurer);
    addAndMakeVisible (meter);

    dbLabel.setJustificationType (juce::Justification::centred);
    dbLabel.setFont (TabLogicTheme::lcdFont (9.5f));
    dbLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
    addAndMakeVisible (dbLabel);

    muteBtn.setClickingTogglesState (true);
    muteBtn.setToggleState (t.isMuted (false), juce::dontSendNotification);
    muteBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.15f));
    muteBtn.onClick = [this] { track->setMute (muteBtn.getToggleState()); if (onChange) onChange(); };
    addAndMakeVisible (muteBtn);

    soloBtn.setClickingTogglesState (true);
    soloBtn.setToggleState (t.isSolo (false), juce::dontSendNotification);
    soloBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kPurplePlay);
    soloBtn.onClick = [this] { track->setSolo (soloBtn.getToggleState()); if (onChange) onChange(); };
    addAndMakeVisible (soloBtn);

    armBtn.setClickingTogglesState (true);
    armBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kRecordRed);
    armBtn.onClick = [this]
    {
        for (auto* input : track->edit.getAllInputDevices())
            input->setRecordingEnabled (track->itemID, armBtn.getToggleState());
        if (onChange) onChange();
    };
    addAndMakeVisible (armBtn);
}

MixerView::Strip::~Strip()
{
    meter.setMeasurer (nullptr);
}

void MixerView::Strip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (isSelected ? TabLogicTheme::kHeaderBg.brighter (0.04f) : TabLogicTheme::kPanelBg);
    g.fillRoundedRectangle (b, 7.0f);

    g.setColour (accent);
    g.fillRoundedRectangle (b.removeFromTop (4.0f), 2.0f);

    if (! eqThumbBounds.isEmpty() && track != nullptr)
        drawStripEqThumb (g, eqThumbBounds.toFloat(), RevampEqState::loadFromTrack (*track));

    g.setColour (isSelected ? TabLogicTheme::kAmberTape.withAlpha (0.8f) : TabLogicTheme::kWalnutEdge);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 7.0f, isSelected ? 1.5f : 1.0f);
}

void MixerView::Strip::resized()
{
    auto a = getLocalBounds().reduced (6);
    a.removeFromTop (4);
    nameLabel.setBounds (a.removeFromTop (16));
    instLabel.setBounds (a.removeFromTop (14));
    a.removeFromTop (4);

    if (getHeight() >= 230)
    {
        eqThumbBounds = a.removeFromTop (32);
        a.removeFromTop (4);
    }
    else
    {
        eqThumbBounds = {};
    }

    if (getHeight() >= 270)
    {
        auto sendRow = a.removeFromTop (28);
        send1Knob.setBounds (sendRow.removeFromLeft (sendRow.getWidth() / 2).reduced (8, 0));
        send2Knob.setBounds (sendRow.reduced (8, 0));
        a.removeFromTop (3);
    }

    panKnob.setBounds (a.removeFromTop (34).reduced (26, 0));
    a.removeFromTop (2);

    auto btnRow = a.removeFromBottom (22);
    const int bw = (btnRow.getWidth() - 6) / 3;
    muteBtn.setBounds (btnRow.removeFromLeft (bw));
    btnRow.removeFromLeft (3);
    soloBtn.setBounds (btnRow.removeFromLeft (bw));
    btnRow.removeFromLeft (3);
    armBtn.setBounds (btnRow);

    a.removeFromBottom (2);
    dbLabel.setBounds (a.removeFromBottom (14));
    a.removeFromBottom (2);

    meter.setBounds (a.removeFromRight (16).reduced (1, 4));
    fader.setBounds (a);
}

void MixerView::Strip::mouseDown (const juce::MouseEvent& e)
{
    if (onSelect) onSelect (trackIndex);
    if (eqThumbBounds.contains (e.getPosition()) && onOpenEq)
        onOpenEq (trackIndex);
}

//==============================================================================
MixerView::MasterStrip::MasterStrip (te::Edit& e)
    : edit (e)
{
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (TabLogicTheme::uiFont (11.5f, true));
    titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
    addAndMakeVisible (titleLabel);

    subLabel.setJustificationType (juce::Justification::centred);
    subLabel.setFont (TabLogicTheme::uiFont (9.5f, false));
    subLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (subLabel);

    fader.setSliderStyle (juce::Slider::LinearVertical);
    fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    fader.setRange (-60.0, 6.0, 0.1);
    fader.setSkewFactorFromMidPoint (-12.0);
    fader.setDoubleClickReturnValue (true, 0.0);
    if (auto mp = edit.getMasterVolumePlugin())
    {
        fader.setValue (mp->getVolumeDb(), juce::dontSendNotification);
        dbLabel.setText (mixerFormatDb (mp->getVolumeDb()), juce::dontSendNotification);
    }
    fader.onValueChange = [this]
    {
        if (auto mp = edit.getMasterVolumePlugin())
            mp->setVolumeDb (static_cast<float> (fader.getValue()));
        dbLabel.setText (mixerFormatDb (fader.getValue()), juce::dontSendNotification);
    };
    addAndMakeVisible (fader);

    if (auto* lm = edit.getMasterPluginList().findFirstPluginOfType<te::LevelMeterPlugin>())
        meter.setMeasurer (&lm->measurer);
    addAndMakeVisible (meter);

    dbLabel.setJustificationType (juce::Justification::centred);
    dbLabel.setFont (TabLogicTheme::lcdFont (9.5f));
    dbLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
    addAndMakeVisible (dbLabel);
}

MixerView::MasterStrip::~MasterStrip()
{
    meter.setMeasurer (nullptr);
}

void MixerView::MasterStrip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (TabLogicTheme::kPanelDark);
    g.fillRoundedRectangle (b, 7.0f);
    g.setColour (TabLogicTheme::kAmberTape);
    g.fillRoundedRectangle (b.removeFromTop (4.0f), 2.0f);
    g.setColour (TabLogicTheme::kAmberEdge.withAlpha (0.7f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 7.0f, 1.2f);
}

void MixerView::MasterStrip::resized()
{
    auto a = getLocalBounds().reduced (6);
    a.removeFromTop (4);
    titleLabel.setBounds (a.removeFromTop (16));
    subLabel.setBounds (a.removeFromTop (14));
    a.removeFromTop (8);
    a.removeFromBottom (24);
    dbLabel.setBounds (a.removeFromBottom (14));
    a.removeFromBottom (2);
    meter.setBounds (a.removeFromRight (18).reduced (1, 4));
    fader.setBounds (a);
}

//==============================================================================
MixerView::MixerView (te::Edit& editToUse)
    : edit (editToUse)
{
    viewport.setViewedComponent (&stripContainer, false);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);

    masterStrip = std::make_unique<MasterStrip> (edit);
    addAndMakeVisible (*masterStrip);

    rebuildStrips();
}

MixerView::~MixerView()
{
    strips.clear();
    masterStrip.reset();
}

void MixerView::setSelectedTrackIndex (int idx)
{
    selectedTrackIdx = juce::jmax (0, idx);
    for (int i = 0; i < strips.size(); ++i)
    {
        strips[i]->isSelected = (i == selectedTrackIdx);
        strips[i]->repaint();
    }
}

void MixerView::rebuildStrips()
{
    strips.clear();
    auto tracks = te::getAudioTracks (edit);
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* s = new Strip (*tracks[i], i);
        s->isSelected = (i == selectedTrackIdx);
        s->onSelect = [this] (int idx)
        {
            setSelectedTrackIndex (idx);
            if (onTrackSelected) onTrackSelected (idx);
        };
        s->onOpenEq = [this] (int idx)
        {
            if (onOpenEqForTrack) onOpenEqForTrack (idx);
        };
        s->onChange = [this]
        {
            if (onMixChanged) onMixChanged();
        };
        strips.add (s);
        stripContainer.addAndMakeVisible (s);
    }
    resized();
}

void MixerView::paint (juce::Graphics& g)
{
    g.fillAll (TabLogicTheme::kForestBg);
}

void MixerView::resized()
{
    auto a = getLocalBounds();
    masterStrip->setBounds (a.removeFromRight (116));
    a.removeFromRight (8);
    viewport.setBounds (a);

    const int stripW = 114;
    const int gap = 8;
    const int totalW = juce::jmax (a.getWidth(), strips.size() * (stripW + gap));
    const int stripH = juce::jmax (160, a.getHeight() - (totalW > a.getWidth() ? 10 : 0));
    stripContainer.setSize (totalW, stripH);

    int x = 0;
    for (auto* s : strips)
    {
        s->setBounds (x, 0, stripW, stripH);
        x += stripW + gap;
    }
}
