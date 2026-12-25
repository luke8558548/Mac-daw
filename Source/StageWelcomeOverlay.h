#pragma once

#include <JuceHeader.h>
#include "TabLogicLookAndFeel.h"

#include <functional>
#include <vector>

/**
 * Prosody Stage Opening Stage Launcher:
 *  - Tailored for live musicians stepping up to their keys rig before soundcheck or a set!
 *  - Shows Live Rig Readiness Strip (MIDI controllers, MultiTracks Drone pack, Bluetooth BLE Remote)
 *  - Left: Resume Last Live Rig, Jump Straight to PERFORM Mode, Setlist Song quick-picks, Load Rig / Audio Setup
 *  - Right: 4 Quick Live Rig Starters (Sunday Keys 4-Layer, Minimal Piano + Drone, Backing Tracks + IEM, Rig View Hardware Map)
 */
class StageWelcomeOverlay : public juce::Component
{
public:
    enum class StarterMode
    {
        SundayKeys4Layer = 0,
        MinimalPianoDrone = 1,
        BackingTracksIem = 2,
        HardwareRigView = 3
    };

    struct SongSummary
    {
        juce::String title;
        double bpm = 120.0;
        juce::String key = "G major";
        int numPatches = 3;
    };

    static juce::File getPrefsFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("prosody_stage_welcome.xml");
    }

    static bool shouldShowOnStartup()
    {
        const auto f = getPrefsFile();
        if (! f.existsAsFile()) return true;
        if (auto xml = juce::XmlDocument::parse (f))
            return xml->getBoolAttribute ("showOnStartup", true);
        return true;
    }

    static void setShowOnStartup (bool show)
    {
        auto xml = std::make_unique<juce::XmlElement> ("ProsodyStageWelcome");
        xml->setAttribute ("showOnStartup", show);
        xml->writeTo (getPrefsFile());
    }

    std::function<void ()> onResumeBuildMode;
    std::function<void ()> onLaunchPerformMode;
    std::function<void (int songIdx)> onSelectSong;
    std::function<void ()> onLoadRigFile;
    std::function<void ()> onAudioMidiSetup;
    std::function<void (StarterMode)> onStarterChosen;
    std::function<void ()> onDismiss;

    StageWelcomeOverlay()
    {
        setWantsKeyboardFocus (true);

        resumeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.18f));
        resumeBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff121714));
        resumeBtn.onClick = [this] { if (onResumeBuildMode) onResumeBuildMode(); };
        addAndMakeVisible (resumeBtn);

        performBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffb83c32));
        performBtn.onClick = [this] { if (onLaunchPerformMode) onLaunchPerformMode(); };
        addAndMakeVisible (performBtn);

        loadRigBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        loadRigBtn.onClick = [this] { if (onLoadRigFile) onLoadRigFile(); };
        addAndMakeVisible (loadRigBtn);

        audioBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff244752));
        audioBtn.onClick = [this] { if (onAudioMidiSetup) onAudioMidiSetup(); };
        addAndMakeVisible (audioBtn);

        skipBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        skipBtn.onClick = [this] { if (onDismiss) onDismiss(); };
        addAndMakeVisible (skipBtn);

        showStartupToggle.setButtonText ("Show Stage Launcher on startup");
        showStartupToggle.setToggleState (shouldShowOnStartup(), juce::dontSendNotification);
        showStartupToggle.setColour (juce::ToggleButton::textColourId, TabLogicTheme::kMutedCream);
        showStartupToggle.setColour (juce::ToggleButton::tickColourId, TabLogicTheme::kAmberTape);
        showStartupToggle.onClick = [this] { setShowOnStartup (showStartupToggle.getToggleState()); };
        addAndMakeVisible (showStartupToggle);
    }

    void refreshRigInfo (const std::vector<SongSummary>& songsList,
                         int activeSongIdx,
                         int midiInCount,
                         int midiOutCount,
                         int droneCount,
                         bool bleActive,
                         const juce::String& audioInterfaceBadge = {})
    {
        songs = songsList;
        currentSongIdx = activeSongIdx;
        readinessText = (audioInterfaceBadge.isNotEmpty() ? ("Audio: " + audioInterfaceBadge + "  |  ") : "")
                      + "MIDI In: " + juce::String (midiInCount)
                      + "  |  Out: " + juce::String (midiOutCount)
                      + "  |  Drones: " + juce::String (droneCount)
                      + "  |  BLE: " + juce::String (bleActive ? "READY" : "OFF");
        if (activeSongIdx >= 0 && activeSongIdx < static_cast<int> (songs.size()))
            resumeBtn.setButtonText ("Resume Rig:  " + songs[static_cast<size_t> (activeSongIdx)].title);
        repaint();
    }

    void resized() override
    {
        const int cw = juce::jmin (880, getWidth() - 48);
        const int ch = juce::jmin (560, getHeight() - 48);
        cardBounds = getLocalBounds().withSizeKeepingCentre (cw, ch);

        auto inner = cardBounds.reduced (26, 22);
        inner.removeFromTop (96); // Hero header + live readiness pill bar

        auto footer = inner.removeFromBottom (34);
        showStartupToggle.setBounds (footer.removeFromLeft (240));
        skipBtn.setBounds (footer.removeFromRight (136));

        inner.removeFromBottom (10);

        leftColBounds = inner.removeFromLeft (inner.getWidth() * 48 / 100);
        inner.removeFromLeft (20);
        rightColBounds = inner;

        auto lc = leftColBounds;
        auto ctaRow = lc.removeFromTop (44);
        resumeBtn.setBounds (ctaRow.removeFromLeft (ctaRow.getWidth() * 58 / 100));
        ctaRow.removeFromLeft (8);
        performBtn.setBounds (ctaRow);
        lc.removeFromTop (10);

        auto utilRow = lc.removeFromTop (30);
        const int bw = (utilRow.getWidth() - 8) / 2;
        loadRigBtn.setBounds (utilRow.removeFromLeft (bw));
        utilRow.removeFromLeft (8);
        audioBtn.setBounds (utilRow);

        lc.removeFromTop (14);
        songListBounds = lc;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xe0080c0a));

        auto cb = cardBounds.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.fillRoundedRectangle (cb.expanded (4.0f).translated (0.0f, 8.0f), 16.0f);

        TabLogicTheme::fillConsoleCard (g, cb, 14.0f);

        // Subtle crimson-amber Nord Stage glow across top
        juce::ColourGradient halo (juce::Colour (0xffb83c32).withAlpha (0.14f), cb.getX() + 120.0f, cb.getY() + 30.0f,
                                   juce::Colours::transparentBlack, cb.getX() + 380.0f, cb.getY() + 170.0f, true);
        g.setGradientFill (halo);
        g.fillRoundedRectangle (cb, 14.0f);

        auto hdr = cardBounds.reduced (26, 18).removeFromTop (84);
        auto topRow = hdr.removeFromTop (50);
        auto iconR = topRow.removeFromLeft (48).withSizeKeepingCentre (44, 44).toFloat();
        drawProsodyStageEmblem (g, iconR);
        topRow.removeFromLeft (14);

        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::uiFont (24.0f, true));
        g.drawText ("Prosody Stage", topRow.removeFromTop (28), juce::Justification::centredLeft);
        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::uiFont (11.2f, false));
        g.drawText ("Live Keys Stack  |  Nord FX  |  Tonic Drone  |  Hardware Controller & Samsung Remote",
                    topRow, juce::Justification::centredLeft, true);

        hdr.removeFromTop (6);
        auto readyBar = hdr.toFloat();
        g.setColour (juce::Colour (0xff101613));
        g.fillRoundedRectangle (readyBar, 5.5f);
        g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.85f));
        g.drawRoundedRectangle (readyBar, 5.5f, 1.0f);
        g.setColour (juce::Colour (0xff46c77c));
        g.fillEllipse (readyBar.getX() + 10.0f, readyBar.getCentreY() - 3.5f, 7.0f, 7.0f);
        g.setColour (TabLogicTheme::kAmberCenter);
        g.setFont (TabLogicTheme::lcdFont (9.6f));
        g.drawText (readinessText, readyBar.reduced (24.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);

        // LEFT COLUMN: Setlist Songs Quick Picker
        {
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (10.2f, true));
            g.drawText ("YOUR SETLIST SONGS  (CLICK TO JUMP IN)", songListBounds.getX(), songListBounds.getY(), 290, 16, juce::Justification::centredLeft);

            auto listBox = songListBounds.withTrimmedTop (20);
            g.setColour (TabLogicTheme::kForestBg.darker (0.22f));
            g.fillRoundedRectangle (listBox.toFloat(), 8.0f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.75f));
            g.drawRoundedRectangle (listBox.toFloat(), 8.0f, 1.0f);

            songHitRects.clear();
            auto rArea = listBox.reduced (8, 8);
            const int rowH = 38;
            for (int i = 0; i < static_cast<int> (songs.size()); ++i)
            {
                if (rArea.getHeight() < rowH) break;
                auto row = rArea.removeFromTop (rowH);
                rArea.removeFromTop (5);
                songHitRects.push_back (row);

                const bool isCur = (i == currentSongIdx);
                const bool hov = (i == hoveredSongIdx);
                g.setColour (hov ? TabLogicTheme::kMenuActive.brighter (0.10f)
                                 : (isCur ? TabLogicTheme::kHeaderBg.brighter (0.12f) : TabLogicTheme::kPanelDark));
                g.fillRoundedRectangle (row.toFloat(), 6.0f);
                g.setColour (hov || isCur ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge.withAlpha (0.55f));
                g.drawRoundedRectangle (row.toFloat(), 6.0f, (hov || isCur) ? 1.25f : 0.8f);

                const auto& s = songs[static_cast<size_t> (i)];
                g.setColour (hov || isCur ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (11.5f, true));
                g.drawText (juce::String (i + 1) + ".  " + s.title,
                            row.reduced (10, 3).withHeight (18), juce::Justification::centredLeft, true);
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.80f));
                g.setFont (TabLogicTheme::lcdFont (8.6f));
                g.drawText (juce::String (s.bpm, 0) + " BPM   |   " + s.key + "   |   " + juce::String (s.numPatches) + " Patches",
                            row.reduced (10, 3).withTrimmedTop (18), juce::Justification::centredLeft, true);
            }
        }

        // RIGHT COLUMN: 4 Stage Rig Starters
        {
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (10.2f, true));
            g.drawText ("QUICK STAGE START MODES", rightColBounds.getX(), rightColBounds.getY(), 260, 16, juce::Justification::centredLeft);

            struct StartSpec { const char* title; const char* desc; juce::Colour accent; StarterMode mode; };
            static const StartSpec kStarters[4] = {
                { "Sunday Keys 4-Layer Rig",   "Piano + Warm Pad + Lead + Sub, Nord FX Rack & Tonic Drone",    TabLogicTheme::kAmberTape, StarterMode::SundayKeys4Layer },
                { "Minimal Piano + Warm Drone","Clean Main Piano with PADS-Free-Samples Warm Drone armed",      juce::Colour (0xff46b5d8), StarterMode::MinimalPianoDrone },
                { "Backing Tracks & IEM Click","Opens Section Pads & Stems drawer + Click routed to Out 3-4",   juce::Colour (0xff46c77c), StarterMode::BackingTracksIem },
                { "Open Hardware Rig View",    "Launches Stage + Live Visual Map for XL 3 / JUNO-DS88 / Nektar",juce::Colour (0xff9b66e0), StarterMode::HardwareRigView }
            };

            starterHitRects.clear();
            auto area = rightColBounds.withTrimmedTop (22);
            const int gap = 9;
            const int cardH = (area.getHeight() - 3 * gap) / 4;
            for (int i = 0; i < 4; ++i)
            {
                auto r = area.removeFromTop (cardH);
                if (i < 3) area.removeFromTop (gap);
                starterHitRects.push_back (r);

                const bool hov = (i == hoveredStarterIdx);
                juce::ColourGradient tg ((hov ? TabLogicTheme::kHeaderBg.brighter (0.12f) : TabLogicTheme::kPanelDark).brighter (0.04f),
                                         static_cast<float> (r.getX()), static_cast<float> (r.getY()),
                                         TabLogicTheme::kForestBg.darker (0.12f),
                                         static_cast<float> (r.getX()), static_cast<float> (r.getBottom()), false);
                g.setGradientFill (tg);
                g.fillRoundedRectangle (r.toFloat(), 8.0f);

                g.setColour (kStarters[i].accent);
                g.fillRoundedRectangle (static_cast<float> (r.getX() + 1), static_cast<float> (r.getY() + 5),
                                        4.0f, static_cast<float> (r.getHeight() - 10), 2.0f);
                g.setColour (hov ? kStarters[i].accent : TabLogicTheme::kWalnutEdge.withAlpha (0.72f));
                g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, hov ? 1.45f : 0.9f);

                auto tx = r.reduced (16, 10);
                g.setColour (hov ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (13.2f, true));
                g.drawText (kStarters[i].title, tx.removeFromTop (22), juce::Justification::centredLeft, true);
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.84f));
                g.setFont (TabLogicTheme::uiFont (10.5f, false));
                g.drawText (kStarters[i].desc, tx, juce::Justification::centredLeft, true);
            }
        }

        TabLogicTheme::drawConsoleCardFrame (g, cb, 14.0f);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        int newS = -1, newM = -1;
        for (int i = 0; i < static_cast<int> (songHitRects.size()); ++i)
            if (songHitRects[static_cast<size_t> (i)].contains (e.getPosition())) { newS = i; break; }
        for (int i = 0; i < static_cast<int> (starterHitRects.size()); ++i)
            if (starterHitRects[static_cast<size_t> (i)].contains (e.getPosition())) { newM = i; break; }
        if (newS != hoveredSongIdx || newM != hoveredStarterIdx)
        {
            hoveredSongIdx = newS;
            hoveredStarterIdx = newM;
            setMouseCursor ((newS >= 0 || newM >= 0) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < static_cast<int> (songHitRects.size()); ++i)
            if (songHitRects[static_cast<size_t> (i)].contains (e.getPosition()))
            {
                if (onSelectSong) onSelectSong (i);
                return;
            }
        for (int i = 0; i < static_cast<int> (starterHitRects.size()); ++i)
            if (starterHitRects[static_cast<size_t> (i)].contains (e.getPosition()))
            {
                if (onStarterChosen) onStarterChosen (static_cast<StarterMode> (i));
                return;
            }
        if (! cardBounds.contains (e.getPosition()) && onDismiss)
            onDismiss();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            if (onDismiss) onDismiss();
            return true;
        }
        if (key == juce::KeyPress::returnKey)
        {
            if (onResumeBuildMode) onResumeBuildMode();
            return true;
        }
        return false;
    }

private:
    static void drawProsodyStageEmblem (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::ColourGradient bg (juce::Colour (0xff2b1f1c), r.getX(), r.getY(),
                                 juce::Colour (0xff121815), r.getX(), r.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (TabLogicTheme::kWalnutHighlight);
        g.drawRoundedRectangle (r.reduced (0.8f), 10.0f, 1.8f);
        // Ivory & ebony mini keys + crimson accent strip
        g.setColour (juce::Colour (0xffd64a3e));
        g.fillRoundedRectangle (r.getX() + 7.0f, r.getY() + 8.0f, r.getWidth() - 14.0f, 3.5f, 1.5f);
        auto kb = r.reduced (8.0f, 15.0f).translated (0.0f, 4.0f);
        g.setColour (TabLogicTheme::kCreamText);
        g.fillRoundedRectangle (kb, 2.0f);
        g.setColour (juce::Colour (0xff141816));
        for (int k : { 0, 1, 3 })
            g.fillRect (kb.getX() + kb.getWidth() * (static_cast<float> (k) + 0.65f) / 5.0f, kb.getY(), kb.getWidth() * 0.14f, kb.getHeight() * 0.58f);
    }

    juce::Rectangle<int> cardBounds, leftColBounds, rightColBounds, songListBounds;
    std::vector<juce::Rectangle<int>> songHitRects, starterHitRects;
    std::vector<SongSummary> songs;
    int currentSongIdx = 0;
    int hoveredSongIdx = -1, hoveredStarterIdx = -1;
    juce::String readinessText = "MIDI Ready  |  Drone Pads Ready  |  Bluetooth Remote Ready";

    juce::TextButton resumeBtn  { "Resume Last Live Rig" };
    juce::TextButton performBtn { "GO LIVE  (PERFORM)" };
    juce::TextButton loadRigBtn { "Load Rig File (.xml)..." };
    juce::TextButton audioBtn   { "Audio & MIDI Setup..." };
    juce::TextButton skipBtn    { "Close  (Esc)" };
    juce::ToggleButton showStartupToggle;
};
