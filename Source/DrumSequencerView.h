#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"
#include "NewTrackDialog.h"

#include <array>
#include <functional>

namespace te = tracktion;

/**
 * Logic Pro–style Drum Step Sequencer & Pad Rack:
 *  - 8 drum lanes (Kick, Snare, Clap, Closed Hat, Open Hat, Tom, Perc, Crash) x 16 steps
 *  - Click step to toggle; drag vertically on active step to sculpt per-step Velocity!
 *  - Drag any one-shot sample from the Sample Browser straight onto a lane to assign it!
 *  - Built-in groove presets (Pop/Worship, Rock, Hip-Hop, Four-on-Floor) + Swing + 1/2/4 Bars
 *  - 1-Click "Drop Pattern to Track" creates a crisp swung MIDI Drum clip at the Playhead!
 */
class DrumSequencerDialog : public juce::Component,
                            public juce::DragAndDropTarget
{
public:
    static constexpr int kNumLanes = 8;
    static constexpr int kNumSteps = 16;

    struct Lane
    {
        juce::String name;
        int midiNote = 36;
        juce::Colour colour;
        juce::File customSample;
        std::array<int, kNumSteps> vel {}; // 0 = off, 1..127 = active velocity
    };

    DrumSequencerDialog (te::Edit& editToUse,
                         int targetTrackIdx,
                         std::function<void (const juce::String&)> onDropDoneCb)
        : edit (editToUse), selectedTrackIdx (targetTrackIdx), onDropDone (std::move (onDropDoneCb))
    {
        static const struct { const char* name; int note; juce::uint32 col; } kInit[kNumLanes] = {
            { "Kick",       36, 0xffe86b42 },
            { "Snare",      38, 0xfff2a855 },
            { "Clap / Rim", 39, 0xffe87aa4 },
            { "Closed Hat", 42, 0xffecc660 },
            { "Open Hat",   46, 0xff56b4e8 },
            { "Tom",        45, 0xff9c72f2 },
            { "Perc",       56, 0xff46c77c },
            { "Crash",      49, 0xff4dd0e1 }
        };
        for (int i = 0; i < kNumLanes; ++i)
        {
            lanes[static_cast<size_t> (i)].name = kInit[i].name;
            lanes[static_cast<size_t> (i)].midiNote = kInit[i].note;
            lanes[static_cast<size_t> (i)].colour = juce::Colour (kInit[i].col);
        }

        titleLabel.setText ("PROSODY DRUM STEP SEQUENCER", juce::dontSendNotification);
        titleLabel.setFont (TabLogicTheme::uiFont (13.0f, true));
        titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        addAndMakeVisible (titleLabel);

        presetBox.addItem ("Preset: Pop / Worship", 1);
        presetBox.addItem ("Preset: Driving Rock", 2);
        presetBox.addItem ("Preset: Hip-Hop / 808", 3);
        presetBox.addItem ("Preset: House 4-on-Floor", 4);
        presetBox.addItem ("Clear Pattern", 5);
        presetBox.setSelectedId (1, juce::dontSendNotification);
        presetBox.onChange = [this] { loadPreset (presetBox.getSelectedId()); };
        addAndMakeVisible (presetBox);

        barsBox.addItem ("1 Bar", 1);
        barsBox.addItem ("2 Bars", 2);
        barsBox.addItem ("4 Bars", 4);
        barsBox.setSelectedId (2, juce::dontSendNotification);
        addAndMakeVisible (barsBox);

        swingLabel.setText ("SWING", juce::dontSendNotification);
        swingLabel.setFont (TabLogicTheme::lcdFont (8.8f));
        swingLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addAndMakeVisible (swingLabel);

        swingSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        swingSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 38, 18);
        swingSlider.setRange (50.0, 72.0, 1.0);
        swingSlider.setValue (50.0, juce::dontSendNotification);
        swingSlider.setTextValueSuffix ("%");
        addAndMakeVisible (swingSlider);

        dropBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
        dropBtn.setTooltip ("Drop this drum pattern onto the selected track (or a new Drums track) at the Playhead");
        dropBtn.onClick = [this] { dropPatternToTimeline(); };
        addAndMakeVisible (dropBtn);

        hintLabel.setText ("Click step to toggle  |  Drag step up/down for velocity  |  Drag samples from Sample Browser onto any lane",
                           juce::dontSendNotification);
        hintLabel.setFont (TabLogicTheme::uiFont (9.8f, false));
        hintLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream.withAlpha (0.78f));
        addAndMakeVisible (hintLabel);

        loadPreset (1);
        setSize (760, 390);
    }

    bool isInterestedInDragSource (const SourceDetails& details) override
    {
        return details.description.toString().startsWith ("PROSODY_SAMPLE:");
    }

    void itemDragMove (const SourceDetails& details) override
    {
        dropHoverLane = laneAtY (details.localPosition.y);
        repaint();
    }

    void itemDragExit (const SourceDetails&) override
    {
        dropHoverLane = -1;
        repaint();
    }

    void itemDropped (const SourceDetails& details) override
    {
        const int lane = laneAtY (details.localPosition.y);
        dropHoverLane = -1;
        const auto path = details.description.toString().fromFirstOccurrenceOf ("PROSODY_SAMPLE:", false, false);
        const juce::File f (path);
        if (lane >= 0 && lane < kNumLanes && f.existsAsFile())
        {
            lanes[static_cast<size_t> (lane)].customSample = f;
            lanes[static_cast<size_t> (lane)].name = f.getFileNameWithoutExtension().substring (0, 14);
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kPanelBg);
        TabLogicTheme::drawTapeThread (g, 0.0f, 0.0f, static_cast<float> (getWidth()));

        const int labelW = 112;
        const float rowH = static_cast<float> (gridBounds.getHeight()) / static_cast<float> (kNumLanes);
        const float stepW = static_cast<float> (gridBounds.getWidth() - labelW) / static_cast<float> (kNumSteps);

        for (int r = 0; r < kNumLanes; ++r)
        {
            const auto& L = lanes[static_cast<size_t> (r)];
            const float y = static_cast<float> (gridBounds.getY()) + static_cast<float> (r) * rowH;

            // Lane label card
            juce::Rectangle<float> lblR (static_cast<float> (gridBounds.getX()), y + 2.0f, static_cast<float> (labelW - 6), rowH - 4.0f);
            g.setColour (r == dropHoverLane ? TabLogicTheme::kAmberTape.darker (0.45f) : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (lblR, 4.0f);
            g.setColour (L.colour);
            g.fillRoundedRectangle (lblR.getX() + 1.0f, lblR.getY() + 2.0f, 3.0f, lblR.getHeight() - 4.0f, 1.5f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (10.5f, true));
            g.drawText (L.name, lblR.toNearestInt().withTrimmedLeft (8), juce::Justification::centredLeft, true);

            // 16 step pads
            for (int c = 0; c < kNumSteps; ++c)
            {
                const float x = static_cast<float> (gridBounds.getX() + labelW) + static_cast<float> (c) * stepW;
                juce::Rectangle<float> cell (x + 2.0f, y + 2.0f, stepW - 4.0f, rowH - 4.0f);
                const bool altBeat = ((c / 4) % 2 == 1);
                const int v = L.vel[static_cast<size_t> (c)];

                g.setColour (altBeat ? TabLogicTheme::kForestBg.brighter (0.04f) : TabLogicTheme::kForestBg.darker (0.15f));
                g.fillRoundedRectangle (cell, 4.0f);

                if (v > 0)
                {
                    const float frac = juce::jlimit (0.18f, 1.0f, static_cast<float> (v) / 127.0f);
                    auto fill = cell.withTrimmedTop (cell.getHeight() * (1.0f - frac));
                    juce::ColourGradient grad (L.colour.brighter (0.15f), fill.getX(), fill.getY(),
                                               L.colour.darker (0.18f), fill.getX(), fill.getBottom(), false);
                    g.setGradientFill (grad);
                    g.fillRoundedRectangle (fill, 3.5f);
                }

                g.setColour (v > 0 ? L.colour.brighter (0.25f) : TabLogicTheme::kWalnutEdge.withAlpha (0.55f));
                g.drawRoundedRectangle (cell, 4.0f, v > 0 ? 1.0f : 0.7f);
            }
        }
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (14, 12);
        auto top = a.removeFromTop (28);
        dropBtn.setBounds (top.removeFromRight (168));
        top.removeFromRight (8);
        barsBox.setBounds (top.removeFromRight (74));
        top.removeFromRight (8);
        presetBox.setBounds (top.removeFromRight (180));
        top.removeFromRight (8);
        titleLabel.setBounds (top);

        a.removeFromTop (6);
        auto sub = a.removeFromTop (22);
        swingSlider.setBounds (sub.removeFromRight (150));
        sub.removeFromRight (4);
        swingLabel.setBounds (sub.removeFromRight (46));
        hintLabel.setBounds (sub);

        a.removeFromTop (8);
        gridBounds = a;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        int r = -1, c = -1;
        if (hitTestStep (e.getPosition(), r, c))
        {
            auto& v = lanes[static_cast<size_t> (r)].vel[static_cast<size_t> (c)];
            v = (v > 0) ? 0 : 108;
            dragLane = r;
            dragStep = c;
            dragStartY = e.y;
            dragOrigVel = v;
            repaint();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragLane >= 0 && dragStep >= 0 && dragOrigVel > 0)
        {
            const int dy = dragStartY - e.y;
            if (std::abs (dy) >= 3)
            {
                lanes[static_cast<size_t> (dragLane)].vel[static_cast<size_t> (dragStep)] =
                    juce::jlimit (20, 127, dragOrigVel + dy * 2);
                repaint();
            }
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragLane = -1;
        dragStep = -1;
    }

private:
    int laneAtY (int y) const
    {
        if (y < gridBounds.getY() || y >= gridBounds.getBottom()) return -1;
        const float rowH = static_cast<float> (gridBounds.getHeight()) / static_cast<float> (kNumLanes);
        return juce::jlimit (0, kNumLanes - 1, static_cast<int> (static_cast<float> (y - gridBounds.getY()) / rowH));
    }

    bool hitTestStep (juce::Point<int> pt, int& outR, int& outC) const
    {
        const int labelW = 112;
        if (! gridBounds.contains (pt) || pt.x < gridBounds.getX() + labelW) return false;
        const float rowH = static_cast<float> (gridBounds.getHeight()) / static_cast<float> (kNumLanes);
        const float stepW = static_cast<float> (gridBounds.getWidth() - labelW) / static_cast<float> (kNumSteps);
        outR = juce::jlimit (0, kNumLanes - 1, static_cast<int> (static_cast<float> (pt.y - gridBounds.getY()) / rowH));
        outC = juce::jlimit (0, kNumSteps - 1, static_cast<int> (static_cast<float> (pt.x - (gridBounds.getX() + labelW)) / stepW));
        return true;
    }

    void loadPreset (int id)
    {
        for (auto& L : lanes) L.vel.fill (0);
        if (id == 1) // Pop / Worship
        {
            for (int s : { 0, 6, 8, 10 }) lanes[0].vel[static_cast<size_t> (s)] = 116; // Kick
            for (int s : { 4, 12 })       lanes[1].vel[static_cast<size_t> (s)] = 114; // Snare
            for (int s = 0; s < 16; s += 2) lanes[3].vel[static_cast<size_t> (s)] = (s % 4 == 0 ? 96 : 74); // Closed Hat
            lanes[7].vel[0] = 104; // Crash on 1
        }
        else if (id == 2) // Driving Rock
        {
            for (int s : { 0, 3, 8, 10 }) lanes[0].vel[static_cast<size_t> (s)] = 122;
            for (int s : { 4, 12 })       lanes[1].vel[static_cast<size_t> (s)] = 120;
            for (int s = 0; s < 16; s += 2) lanes[3].vel[static_cast<size_t> (s)] = 102;
            lanes[4].vel[14] = 96;
        }
        else if (id == 3) // Hip-Hop / 808
        {
            for (int s : { 0, 7, 10 })    lanes[0].vel[static_cast<size_t> (s)] = 124;
            for (int s : { 4, 12 })       lanes[1].vel[static_cast<size_t> (s)] = 112;
            for (int s : { 4, 12 })       lanes[2].vel[static_cast<size_t> (s)] = 95;
            for (int s = 0; s < 16; ++s)  lanes[3].vel[static_cast<size_t> (s)] = (s % 2 == 0 ? 92 : 62);
            lanes[4].vel[14] = 88;
        }
        else if (id == 4) // House 4-on-Floor
        {
            for (int s : { 0, 4, 8, 12 }) lanes[0].vel[static_cast<size_t> (s)] = 122;
            for (int s : { 4, 12 })       lanes[2].vel[static_cast<size_t> (s)] = 108;
            for (int s : { 2, 6, 10, 14 }) lanes[4].vel[static_cast<size_t> (s)] = 96;
            for (int s = 0; s < 16; s += 2) lanes[6].vel[static_cast<size_t> (s)] = 70;
        }
        repaint();
    }

    void dropPatternToTimeline()
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        te::AudioTrack* target = nullptr;
        if (selectedTrackIdx >= 0 && selectedTrackIdx < tracks.size()
            && ! TabLogicPluginSlots::isAudioTrack (*tracks[selectedTrackIdx]))
        {
            target = tracks[selectedTrackIdx];
        }
        else
        {
            NewTrackSpec spec;
            spec.kind = NewTrackSpec::Kind::SoftwareInstrument;
            spec.count = 1;
            spec.namePrefix = "Drums";
            const int newIdx = TabLogicTrackFactory::createTracks (edit, spec);
            tracks = TrackSendsState::getMusicalTracks (edit);
            if (newIdx >= 0 && newIdx < tracks.size())
                target = tracks[newIdx];
        }
        if (target == nullptr) return;

        const int numBars = juce::jmax (1, barsBox.getSelectedId());
        const double playSec = edit.getTransport().getPosition().inSeconds();
        const double bpm = juce::jmax (20.0, edit.tempoSequence.getBpmAt ({}));
        const double barSec = (60.0 / bpm) * 4.0;
        const te::TimeRange range { te::TimePosition::fromSeconds (playSec),
                                    te::TimePosition::fromSeconds (playSec + barSec * static_cast<double> (numBars)) };

        if (auto clip = target->insertMIDIClip ("Drum Pattern (" + juce::String (numBars) + " Bars)", range, nullptr))
        {
            auto& seq = clip->getSequence();
            const double swingFrac = juce::jlimit (0.50, 0.72, swingSlider.getValue() / 100.0);
            const double swingShiftBeats = (swingFrac - 0.50) * 0.5; // 16th-note swing offset in beats

            for (int bar = 0; bar < numBars; ++bar)
            {
                for (int r = 0; r < kNumLanes; ++r)
                {
                    const auto& L = lanes[static_cast<size_t> (r)];
                    for (int s = 0; s < kNumSteps; ++s)
                    {
                        const int v = L.vel[static_cast<size_t> (s)];
                        if (v <= 0) continue;
                        double beat = static_cast<double> (bar * 4) + static_cast<double> (s) * 0.25;
                        if (s % 2 == 1) beat += swingShiftBeats;
                        seq.addNote (L.midiNote, te::BeatPosition::fromBeats (beat),
                                     te::BeatDuration::fromBeats (0.20), v, 0, nullptr);
                    }
                }
            }
            if (onDropDone)
                onDropDone ("Dropped " + juce::String (numBars) + "-bar Drum Pattern onto '" + target->getName() + "'!");
        }
    }

    te::Edit& edit;
    int selectedTrackIdx = 0;
    std::function<void (const juce::String&)> onDropDone;

    std::array<Lane, kNumLanes> lanes;
    juce::Label titleLabel, swingLabel, hintLabel;
    juce::ComboBox presetBox, barsBox;
    juce::Slider swingSlider;
    juce::TextButton dropBtn { "+ Drop Pattern to Track" };
    juce::Rectangle<int> gridBounds;

    int dragLane = -1, dragStep = -1, dragStartY = 0, dragOrigVel = 0;
    int dropHoverLane = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumSequencerDialog)
};

namespace ProsodyDrumSequencer
{
    inline void showDialog (juce::Component* parent,
                            te::Edit& edit,
                            int selectedTrackIdx,
                            std::function<void (const juce::String&)> onDropDone)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Prosody Studio — Drum Step Sequencer";
        opts.dialogBackgroundColour = TabLogicTheme::kPanelBg;
        opts.content.setOwned (new DrumSequencerDialog (edit, selectedTrackIdx, std::move (onDropDone)));
        opts.componentToCentreAround = parent;
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar = true;
        opts.resizable = true;
        opts.launchAsync();
    }
}
