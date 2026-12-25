#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"
#include "PluginSlotMenu.h"
#include "AudioTakesAndFades.h"

#include <functional>

namespace te = tracktion;

/**
 * Logic Pro–style "New Tracks..." specification & modal creation sheet:
 *  - Choose Software Instrument vs Audio Track (large visual cards with vector icons)
 *  - Choose Number of Tracks (1..16 stepper + quick 1 / 2 / 4 / 8 buttons)
 *  - Optional Track Name prefix, Software Instrument preset, Audio Input Monitoring (I),
 *    and 1-click "Load FabFilter Pro-Q 4" option.
 */
struct NewTrackSpec
{
    enum class Kind { SoftwareInstrument, Audio };

    Kind kind = Kind::SoftwareInstrument;
    int count = 1;
    juce::String namePrefix;
    juce::String defaultInstrumentQuery; // empty = no instrument
    bool audioStereo = false;
    bool enableInputMonitoring = false;
    bool autoLoadProQ4 = false;
};

namespace TabLogicTrackFactory
{
    /** Creates N tracks right before any Aux Bus return tracks, returning the first created track index. */
    inline int createTracks (te::Edit& edit, const NewTrackSpec& spec)
    {
        const int count = juce::jlimit (1, 16, spec.count);
        auto musical = TrackSendsState::getMusicalTracks (edit);
        const int firstNewIdx = musical.size();

        const juce::String baseName = spec.namePrefix.trim().isNotEmpty()
            ? spec.namePrefix.trim()
            : (spec.kind == NewTrackSpec::Kind::SoftwareInstrument ? "Instrument" : "Audio");

        te::AudioTrack* insertAfter = musical.isEmpty() ? nullptr : musical.getLast();

        // Pre-resolve optional instrument / Pro-Q 4 once
        juce::PluginDescription instDesc;
        bool hasInstDesc = false;
        if (spec.kind == NewTrackSpec::Kind::SoftwareInstrument && spec.defaultInstrumentQuery.isNotEmpty())
        {
            for (const auto& d : edit.engine.getPluginManager().knownPluginList.getTypes())
            {
                if (d.isInstrument && d.name.containsIgnoreCase (spec.defaultInstrumentQuery)
                    && (d.pluginFormatName == "VST3" || ! hasInstDesc))
                {
                    instDesc = d;
                    hasInstDesc = true;
                    if (d.pluginFormatName == "VST3") break;
                }
            }
        }

        for (int i = 0; i < count; ++i)
        {
            te::TrackInsertPoint tip (nullptr, insertAfter);
            auto created = edit.insertNewAudioTrack (tip, nullptr);
            if (created == nullptr)
                break;

            insertAfter = created.get();
            const juce::String trackName = (count == 1)
                ? (baseName + " " + juce::String (firstNewIdx + 1))
                : (baseName + " " + juce::String (firstNewIdx + 1 + i));
            created->setName (trackName);
            created->state.setProperty ("trackKind",
                                        spec.kind == NewTrackSpec::Kind::SoftwareInstrument ? "software" : "audio",
                                        nullptr);

            if (spec.kind == NewTrackSpec::Kind::Audio)
            {
                created->state.setProperty ("audioChannels", spec.audioStereo ? 2 : 1, nullptr);
                created->state.setProperty ("inputMonitoring", spec.enableInputMonitoring, nullptr);
                // Logic Pro Ascending Input Mapping: creating 2..16 audio tracks maps Ch 1, 2, 3...8+ automatically!
                if (count > 1)
                    TabLogicAudioRecording::assignAudioInputByIndex (edit, *created, i);
                else
                    TabLogicAudioRecording::assignAudioInputToTrack (edit, *created);
            }
            else if (hasInstDesc)
            {
                TabLogicPluginSlots::loadPluginIntoSlot (edit, *created, instDesc,
                                                         TabLogicPluginSlots::SlotKind::Instrument,
                                                         nullptr, false, nullptr);
            }

            if (spec.autoLoadProQ4)
                TabLogicPluginSlots::openOrInsertProQ4 (edit, *created, false, nullptr);
        }

        return firstNewIdx;
    }
}

class NewTrackSheet : public juce::Component
{
public:
    NewTrackSheet (te::Edit&, std::function<void (const NewTrackSpec&)> onCreateCb)
        : onCreate (std::move (onCreateCb))
    {
        titleLabel.setText ("NEW TRACKS", juce::dontSendNotification);
        titleLabel.setFont (TabLogicTheme::uiFont (13.0f, true));
        titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        addAndMakeVisible (titleLabel);

        subLabel.setText ("Choose a track type and count to add to your arrangement.", juce::dontSendNotification);
        subLabel.setFont (TabLogicTheme::uiFont (11.0f, false));
        subLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addAndMakeVisible (subLabel);

        // Name prefix
        nameLabel.setText ("Track Name", juce::dontSendNotification);
        nameLabel.setFont (TabLogicTheme::uiFont (10.5f, true));
        nameLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addAndMakeVisible (nameLabel);

        nameEditor.setText ("Instrument", false);
        nameEditor.setFont (TabLogicTheme::uiFont (12.0f, false));
        addAndMakeVisible (nameEditor);

        // Instrument preset dropdown (for Software Instrument)
        detailLabel.setText ("Default Instrument", juce::dontSendNotification);
        detailLabel.setFont (TabLogicTheme::uiFont (10.5f, true));
        detailLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addAndMakeVisible (detailLabel);

        instBox.addItem ("Empty (Choose Later)", 1);
        instBox.addItem ("Keyscape", 2);
        instBox.addItem ("UADx Electra 88 Vintage Keys", 3);
        instBox.addItem ("UADx Anthem Synth", 4);
        instBox.addItem ("Analog Lab", 5);
        instBox.setSelectedId (1, juce::dontSendNotification);
        addAndMakeVisible (instBox);

        // Audio input options (for Audio Track)
        audioInputBox.addItem ("Input 1 (Mono)", 1);
        audioInputBox.addItem ("Input 1 + 2 (Stereo)", 2);
        audioInputBox.setSelectedId (1, juce::dontSendNotification);
        addChildComponent (audioInputBox);

        monitorToggle.setButtonText ("Input Monitoring (I)");
        monitorToggle.setColour (juce::ToggleButton::textColourId, TabLogicTheme::kCreamText);
        addChildComponent (monitorToggle);

        proQToggle.setButtonText ("Auto-load FabFilter Pro-Q 4 EQ");
        proQToggle.setColour (juce::ToggleButton::textColourId, TabLogicTheme::kCreamText);
        addAndMakeVisible (proQToggle);

        // Track Count Stepper + Quick Pills (1 | 2 | 4 | 8)
        countLabel.setText ("Number of Tracks", juce::dontSendNotification);
        countLabel.setFont (TabLogicTheme::uiFont (10.5f, true));
        countLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
        addAndMakeVisible (countLabel);

        minusBtn.onClick = [this] { setTrackCount (trackCount - 1); };
        plusBtn.onClick  = [this] { setTrackCount (trackCount + 1); };
        addAndMakeVisible (minusBtn);
        addAndMakeVisible (plusBtn);

        countValueLabel.setJustificationType (juce::Justification::centred);
        countValueLabel.setFont (TabLogicTheme::lcdFont (14.0f));
        countValueLabel.setColour (juce::Label::textColourId, TabLogicTheme::kLcdText);
        countValueLabel.setColour (juce::Label::backgroundColourId, TabLogicTheme::kForestBg);
        addAndMakeVisible (countValueLabel);

        const int quickCounts[4] = { 1, 2, 4, 8 };
        for (int i = 0; i < 4; ++i)
        {
            const int c = quickCounts[i];
            auto* b = new juce::TextButton (juce::String (c));
            b->onClick = [this, c] { setTrackCount (c); };
            quickCountBtns.add (b);
            addAndMakeVisible (b);
        }

        // Bottom Create / Cancel
        cancelBtn.onClick = [this] { closeDialog(); };
        addAndMakeVisible (cancelBtn);

        createBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
        createBtn.onClick = [this] { submit(); };
        addAndMakeVisible (createBtn);

        setTrackCount (1);
        setSelectedKind (NewTrackSpec::Kind::SoftwareInstrument);
        setSize (460, 348);
    }

    void setSelectedKind (NewTrackSpec::Kind k)
    {
        selectedKind = k;
        const bool isSoft = (k == NewTrackSpec::Kind::SoftwareInstrument);

        if (nameEditor.getText() == "Instrument" || nameEditor.getText() == "Audio")
            nameEditor.setText (isSoft ? "Instrument" : "Audio", false);

        detailLabel.setText (isSoft ? "Default Instrument" : "Audio Input", juce::dontSendNotification);
        instBox.setVisible (isSoft);
        audioInputBox.setVisible (! isSoft);
        monitorToggle.setVisible (! isSoft);
        repaint();
    }

    void setTrackCount (int n)
    {
        trackCount = juce::jlimit (1, 16, n);
        countValueLabel.setText (juce::String (trackCount), juce::dontSendNotification);
        createBtn.setButtonText (trackCount == 1 ? "Create Track" : ("Create " + juce::String (trackCount) + " Tracks"));
        for (auto* b : quickCountBtns)
        {
            const bool active = (b->getButtonText().getIntValue() == trackCount);
            b->setColour (juce::TextButton::buttonColourId, active ? TabLogicTheme::kMenuActive : TabLogicTheme::kPanelDark);
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kPanelBg);
        TabLogicTheme::drawTapeThread (g, 0.0f, 0.0f, static_cast<float> (getWidth()));

        auto drawTypeCard = [&g] (juce::Rectangle<int> area, bool selected, juce::Colour accent,
                                  const juce::String& title, const juce::String& subtitle, bool isPianoIcon)
        {
            auto r = area.toFloat().reduced (1.0f);
            juce::ColourGradient grad (selected ? accent.darker (0.58f) : TabLogicTheme::kPanelDark, r.getX(), r.getY(),
                                       selected ? accent.darker (0.78f) : TabLogicTheme::kForestBg, r.getX(), r.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (r, 8.0f);

            // Vector icon at top-center
            const float cx = r.getCentreX();
            const float iy = r.getY() + 14.0f;
            if (isPianoIcon)
            {
                juce::Rectangle<float> kb (cx - 18.0f, iy, 36.0f, 22.0f);
                g.setColour (TabLogicTheme::kCreamText.withAlpha (selected ? 0.95f : 0.65f));
                g.fillRoundedRectangle (kb, 3.0f);
                g.setColour (TabLogicTheme::kForestBg);
                for (int k = 1; k < 5; ++k)
                    g.drawVerticalLine (static_cast<int> (kb.getX() + static_cast<float> (k) * 7.2f), kb.getY(), kb.getBottom());
                g.fillRect (kb.getX() + 4.8f,  kb.getY(), 4.5f, 12.5f);
                g.fillRect (kb.getX() + 12.0f, kb.getY(), 4.5f, 12.5f);
                g.fillRect (kb.getX() + 26.4f, kb.getY(), 4.5f, 12.5f);
            }
            else
            {
                // Crisp vector audio waveform icon
                g.setColour (selected ? TabLogicTheme::kAmberTape : TabLogicTheme::kCreamText.withAlpha (0.65f));
                static const float heights[9] = { 4, 10, 18, 12, 22, 14, 19, 9, 4 };
                const float midY = iy + 11.0f;
                for (int k = 0; k < 9; ++k)
                {
                    const float x = cx - 18.0f + static_cast<float> (k) * 4.5f;
                    g.fillRoundedRectangle (x, midY - heights[k] * 0.5f, 2.6f, heights[k], 1.2f);
                }
            }

            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (12.0f, true));
            g.drawText (title, area.withTrimmedTop (42).removeFromTop (18), juce::Justification::centred);

            g.setColour (TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::uiFont (9.8f, false));
            g.drawText (subtitle, area.withTrimmedTop (60).removeFromTop (15), juce::Justification::centred);

            g.setColour (selected ? accent : TabLogicTheme::kWalnutEdge);
            g.drawRoundedRectangle (r, 8.0f, selected ? 1.8f : 1.0f);
        };

        drawTypeCard (softCardBounds, selectedKind == NewTrackSpec::Kind::SoftwareInstrument,
                      TabLogicTheme::kPlaySurfaceBdr.brighter (0.25f),
                      "Software Instrument", "MIDI + Keyscape / Synths / MIDI FX", true);
        drawTypeCard (audioCardBounds, selectedKind == NewTrackSpec::Kind::Audio,
                      TabLogicTheme::kAmberTape,
                      "Audio Track", "Mic / Guitar / Vocals / Audio FX", false);
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (18, 14);
        titleLabel.setBounds (a.removeFromTop (20));
        subLabel.setBounds (a.removeFromTop (18));
        a.removeFromTop (10);

        auto cards = a.removeFromTop (84);
        softCardBounds = cards.removeFromLeft (cards.getWidth() / 2 - 6);
        cards.removeFromLeft (12);
        audioCardBounds = cards;

        a.removeFromTop (14);

        auto row1 = a.removeFromTop (26);
        nameLabel.setBounds (row1.removeFromLeft (124));
        nameEditor.setBounds (row1);

        a.removeFromTop (8);
        auto row2 = a.removeFromTop (26);
        detailLabel.setBounds (row2.removeFromLeft (124));
        instBox.setBounds (row2);
        audioInputBox.setBounds (row2.withWidth (row2.getWidth() - 148));
        monitorToggle.setBounds (row2.removeFromRight (142));

        a.removeFromTop (10);
        auto row3 = a.removeFromTop (26);
        countLabel.setBounds (row3.removeFromLeft (124));
        minusBtn.setBounds (row3.removeFromLeft (28));
        row3.removeFromLeft (4);
        countValueLabel.setBounds (row3.removeFromLeft (40));
        row3.removeFromLeft (4);
        plusBtn.setBounds (row3.removeFromLeft (28));
        row3.removeFromLeft (12);
        for (auto* b : quickCountBtns)
        {
            b->setBounds (row3.removeFromLeft (32));
            row3.removeFromLeft (4);
        }

        a.removeFromTop (10);
        proQToggle.setBounds (a.removeFromTop (24).withTrimmedLeft (124));

        auto foot = a.removeFromBottom (30);
        createBtn.setBounds (foot.removeFromRight (136));
        foot.removeFromRight (8);
        cancelBtn.setBounds (foot.removeFromRight (82));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (softCardBounds.contains (e.getPosition()))
            setSelectedKind (NewTrackSpec::Kind::SoftwareInstrument);
        else if (audioCardBounds.contains (e.getPosition()))
            setSelectedKind (NewTrackSpec::Kind::Audio);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::returnKey) { submit(); return true; }
        if (key == juce::KeyPress::escapeKey) { closeDialog(); return true; }
        return false;
    }

private:
    void submit()
    {
        NewTrackSpec spec;
        spec.kind = selectedKind;
        spec.count = trackCount;
        spec.namePrefix = nameEditor.getText().trim();
        spec.audioStereo = (audioInputBox.getSelectedId() == 2);
        spec.enableInputMonitoring = monitorToggle.getToggleState();
        spec.autoLoadProQ4 = proQToggle.getToggleState();

        if (selectedKind == NewTrackSpec::Kind::SoftwareInstrument)
        {
            switch (instBox.getSelectedId())
            {
                case 2: spec.defaultInstrumentQuery = "Keyscape"; break;
                case 3: spec.defaultInstrumentQuery = "Electra 88"; break;
                case 4: spec.defaultInstrumentQuery = "Anthem"; break;
                case 5: spec.defaultInstrumentQuery = "Analog Lab"; break;
                default: break;
            }
        }

        auto cb = onCreate;
        closeDialog();
        if (cb) cb (spec);
    }

    void closeDialog()
    {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState (0);
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->setVisible (false);
    }

    std::function<void (const NewTrackSpec&)> onCreate;

    NewTrackSpec::Kind selectedKind = NewTrackSpec::Kind::SoftwareInstrument;
    int trackCount = 1;

    juce::Label titleLabel, subLabel, nameLabel, detailLabel, countLabel, countValueLabel;
    juce::Rectangle<int> softCardBounds, audioCardBounds;

    juce::TextEditor nameEditor;
    juce::ComboBox instBox;
    juce::ComboBox audioInputBox;
    juce::ToggleButton monitorToggle;
    juce::ToggleButton proQToggle;

    juce::TextButton minusBtn { "-" };
    juce::TextButton plusBtn  { "+" };
    juce::OwnedArray<juce::TextButton> quickCountBtns;

    juce::TextButton cancelBtn { "Cancel" };
    juce::TextButton createBtn { "Create Track" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NewTrackSheet)
};
