#include "PlayView.h"
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"

PlayView::PlayView (te::Edit& editToUse)
    : edit (editToUse)
{
    titleLabel.setText ("PLAY  //  G Major Chord Surface", juce::dontSendNotification);
    titleLabel.setFont (TabLogicTheme::uiFont (16.0f, true));
    titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
    addAndMakeVisible (titleLabel);

    hintLabel.setText ("Tap a pad to stamp a 1-bar chord onto Track 1 at the playhead.", juce::dontSendNotification);
    hintLabel.setFont (TabLogicTheme::uiFont (12.0f, false));
    hintLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
    addAndMakeVisible (hintLabel);

    static const char* labels[8] = { "G", "Am", "Bm", "C", "D", "Em", "F#dim", "G7" };
    for (int i = 0; i < 8; ++i)
    {
        auto* btn = new juce::TextButton (labels[i]);
        btn->setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlaySurfaceTop.brighter (0.08f));
        btn->setColour (juce::TextButton::textColourOffId, TabLogicTheme::kCreamText);
        btn->onClick = [this, i] { triggerChordPad (i); };
        pads.add (btn);
        addAndMakeVisible (btn);
    }
}

PlayView::~PlayView() = default;

void PlayView::setTrackIndex (int idx)
{
    selectedTrackIdx = juce::jmax (0, idx);
    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (! tracks.isEmpty())
    {
        auto* t = tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
        hintLabel.setText ("Tap a pad to stamp a 1-bar chord onto " + t->getName() + " at the playhead.",
                           juce::dontSendNotification);
    }
}

void PlayView::triggerChordPad (int padIndex)
{
    static const int chords[8][3] = {
        { 55, 59, 62 }, // G
        { 57, 60, 64 }, // Am
        { 59, 62, 66 }, // Bm
        { 60, 64, 67 }, // C
        { 62, 66, 69 }, // D
        { 64, 67, 71 }, // Em
        { 66, 69, 72 }, // F#dim
        { 55, 59, 65 }  // G7
    };

    auto tracks = TrackSendsState::getMusicalTracks (edit);
    if (tracks.isEmpty()) return;

    auto* track = tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
    te::MidiClip* mc = nullptr;
    for (auto* c : track->getClips())
        if (auto* m = dynamic_cast<te::MidiClip*> (c)) { mc = m; break; }

    if (mc == nullptr)
    {
        te::TimeRange r (te::TimePosition::fromSeconds (0.0),
                         edit.tempoSequence.toTime (te::BeatPosition::fromBeats (16.0)));
        mc = track->insertMIDIClip ("Captured Chords", r, nullptr).get();
    }

    if (mc != nullptr)
    {
        const double bpm = edit.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (0.0)).getBpm();
        const double playBeat = std::floor (edit.getTransport().getPosition().inSeconds() * (bpm / 60.0));
        auto idx = juce::jlimit (0, 7, padIndex);
        const auto liveId = te::createUniqueMPESourceID();
        for (int n = 0; n < 3; ++n)
        {
            const int noteNum = chords[idx][n];
            mc->getSequence().addNote (noteNum,
                                       te::BeatPosition::fromBeats (playBeat),
                                       te::BeatDuration::fromBeats (3.75),
                                       98, 0, nullptr);
            // Audition live through any loaded VST3/AU instrument on this track
            track->injectLiveMidiMessage (juce::MidiMessage::noteOn (1, noteNum, static_cast<juce::uint8> (98)), liveId);
        }

        juce::Component::SafePointer<PlayView> safeThis (this);
        te::AudioTrack::Ptr safeTrack (track);
        const int n0 = chords[idx][0], n1 = chords[idx][1], n2 = chords[idx][2];
        juce::Timer::callAfterDelay (650, [safeThis, safeTrack, liveId, n0, n1, n2]
        {
            if (safeThis != nullptr && safeTrack != nullptr)
            {
                safeTrack->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, n0), liveId);
                safeTrack->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, n1), liveId);
                safeTrack->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, n2), liveId);
            }
        });

        hintLabel.setText ("Played & stamped " + pads[idx]->getButtonText() + " on " + track->getName()
                           + " at beat " + juce::String (playBeat + 1, 0),
                           juce::dontSendNotification);
    }
}

void PlayView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    juce::ColourGradient grad (TabLogicTheme::kPlaySurfaceTop, 0.0f, 0.0f,
                               TabLogicTheme::kPlaySurfaceBot, 0.0f, bounds.getHeight(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (bounds, 10.0f);

    g.setColour (TabLogicTheme::kPlaySurfaceBdr);
    g.drawRoundedRectangle (bounds.reduced (1.0f), 10.0f, 1.5f);
}

void PlayView::resized()
{
    auto area = getLocalBounds().reduced (28);
    titleLabel.setBounds (area.removeFromTop (28));
    hintLabel.setBounds (area.removeFromTop (22));
    area.removeFromTop (24);

    const int cols = 4;
    const int rows = 2;
    const int gap = 16;
    const int pw = (area.getWidth() - gap * (cols - 1)) / cols;
    const int ph = (area.getHeight() - gap * (rows - 1)) / rows;

    for (int i = 0; i < pads.size(); ++i)
    {
        const int c = i % cols;
        const int r = i / cols;
        pads[i]->setBounds (area.getX() + c * (pw + gap),
                            area.getY() + r * (ph + gap),
                            pw, ph);
    }
}
