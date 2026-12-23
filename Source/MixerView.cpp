#include "MixerView.h"
#include "TabLogicLookAndFeel.h"

MixerView::Strip::Strip (te::AudioTrack& t, int index)
    : track (&t),
      accent (TabLogicTheme::trackColour (index))
{
    nameLabel.setText (t.getName(), juce::dontSendNotification);
    nameLabel.setJustificationType (juce::Justification::centred);
    nameLabel.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    nameLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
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
    instLabel.setFont (juce::FontOptions (10.5f, juce::Font::plain));
    instLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (instLabel);

    for (auto* l : { &gainTitle, &panTitle })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setFont (juce::FontOptions (11.0f, juce::Font::plain));
        l->setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addAndMakeVisible (*l);
    }

    gainKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    gainKnob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
    gainKnob.setRange (-36.0, 6.0, 0.1);
    gainKnob.setTextValueSuffix (" dB");
    if (auto* vp = t.getVolumePlugin())
        gainKnob.setValue (vp->getVolumeDb(), juce::dontSendNotification);
    gainKnob.onValueChange = [this]
    {
        if (auto* vp = track->getVolumePlugin())
            vp->setVolumeDb (static_cast<float> (gainKnob.getValue()));
    };
    addAndMakeVisible (gainKnob);

    panKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    panKnob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
    panKnob.setRange (-1.0, 1.0, 0.01);
    if (auto* vp = t.getVolumePlugin())
        panKnob.setValue (vp->getPan(), juce::dontSendNotification);
    panKnob.onValueChange = [this]
    {
        if (auto* vp = track->getVolumePlugin())
            vp->setPan (static_cast<float> (panKnob.getValue()));
    };
    addAndMakeVisible (panKnob);

    muteBtn.setClickingTogglesState (true);
    muteBtn.setToggleState (t.isMuted (false), juce::dontSendNotification);
    muteBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.15f));
    muteBtn.onClick = [this] { track->setMute (muteBtn.getToggleState()); };
    addAndMakeVisible (muteBtn);

    soloBtn.setClickingTogglesState (true);
    soloBtn.setToggleState (t.isSolo (false), juce::dontSendNotification);
    soloBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kPurplePlay);
    soloBtn.onClick = [this] { track->setSolo (soloBtn.getToggleState()); };
    addAndMakeVisible (soloBtn);

    armBtn.setClickingTogglesState (true);
    armBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kRecordRed);
    armBtn.onClick = [this]
    {
        for (auto* input : track->edit.getAllInputDevices())
        {
            if (armBtn.getToggleState())
                input->setRecordingEnabled (track->itemID, true);
            else
                input->setRecordingEnabled (track->itemID, false);
        }
    };
    addAndMakeVisible (armBtn);
}

void MixerView::Strip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (TabLogicTheme::kPanelBg);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (accent);
    g.fillRoundedRectangle (b.removeFromTop (5.0f), 2.5f);
    g.setColour (TabLogicTheme::kPanelBorder);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 8.0f, 1.0f);
}

void MixerView::Strip::resized()
{
    auto a = getLocalBounds().reduced (10);
    a.removeFromTop (4);
    nameLabel.setBounds (a.removeFromTop (22));
    instLabel.setBounds (a.removeFromTop (18));
    a.removeFromTop (14);

    gainTitle.setBounds (a.removeFromTop (16));
    gainKnob.setBounds (a.removeFromTop (96));
    a.removeFromTop (12);

    panTitle.setBounds (a.removeFromTop (16));
    panKnob.setBounds (a.removeFromTop (96));

    auto btnRow = a.removeFromBottom (32);
    const int bw = (btnRow.getWidth() - 8) / 3;
    muteBtn.setBounds (btnRow.removeFromLeft (bw));
    btnRow.removeFromLeft (4);
    soloBtn.setBounds (btnRow.removeFromLeft (bw));
    btnRow.removeFromLeft (4);
    armBtn.setBounds (btnRow);
}

MixerView::MixerView (te::Edit& editToUse)
    : edit (editToUse)
{
    rebuildStrips();
}

MixerView::~MixerView() = default;

void MixerView::rebuildStrips()
{
    strips.clear();
    auto tracks = te::getAudioTracks (edit);
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* s = new Strip (*tracks[i], i);
        strips.add (s);
        addAndMakeVisible (s);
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
    const int stripW = 152;
    const int gap = 12;
    for (auto* s : strips)
    {
        s->setBounds (a.removeFromLeft (stripW));
        a.removeFromLeft (gap);
    }
}
