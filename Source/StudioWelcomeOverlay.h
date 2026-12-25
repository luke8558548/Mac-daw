#pragma once

#include <JuceHeader.h>
#include "TabLogicLookAndFeel.h"

#include <functional>
#include <vector>

/**
 * Prosody Studio Opening Hub / Welcome Menu:
 *  - Botanical Analog + Oiled Walnut + Champagne Amber launch modal
 *  - Left: Resume Last Session hero card, Recent Sessions list, Open (.lukedaw), Import Logic Pro (.logicx)
 *  - Right: 5 Studio Templates (Empty Project, Worship Keys & Pads, Songwriting Sketch, Full Band, Mastering & Stems)
 *  - Persistent "Show on startup" toggle + Enter/Esc shortcuts + File -> Welcome Hub... reopen!
 */
class StudioWelcomeOverlay : public juce::Component
{
public:
    enum class TemplateId
    {
        Empty = 0,
        WorshipKeysPads = 1,
        SongwritingSketch = 2,
        FullBandMultitrack = 3,
        MasteringSuite = 4,
        ChurchMultitrack8Ch = 5
    };

    static juce::File getPrefsFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("prosody_studio_welcome.xml");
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
        auto xml = std::make_unique<juce::XmlElement> ("ProsodyStudioWelcome");
        xml->setAttribute ("showOnStartup", show);
        xml->writeTo (getPrefsFile());
    }

    std::function<void ()> onContinueSession;
    std::function<void (const juce::File&)> onOpenRecent;
    std::function<void ()> onOpenProject;
    std::function<void ()> onImportLogic;
    std::function<void (TemplateId)> onCreateTemplate;
    std::function<void ()> onOpenStageApp;
    std::function<void ()> onDismiss;

    StudioWelcomeOverlay()
    {
        setWantsKeyboardFocus (true);

        continueBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.18f));
        continueBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff121714));
        continueBtn.onClick = [this] { if (onContinueSession) onContinueSession(); };
        addAndMakeVisible (continueBtn);

        openProjBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        openProjBtn.onClick = [this] { if (onOpenProject) onOpenProject(); };
        addAndMakeVisible (openProjBtn);

        importLogicBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff244752));
        importLogicBtn.onClick = [this] { if (onImportLogic) onImportLogic(); };
        addAndMakeVisible (importLogicBtn);

        launchStageBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff5c2824));
        launchStageBtn.setTooltip ("Switch directly to Prosody Stage (Live Keys & Performance App)");
        launchStageBtn.onClick = [this] { if (onOpenStageApp) onOpenStageApp(); };
        addAndMakeVisible (launchStageBtn);

        skipBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        skipBtn.onClick = [this] { if (onDismiss) onDismiss(); };
        addAndMakeVisible (skipBtn);

        showStartupToggle.setButtonText ("Show Welcome Hub on startup");
        showStartupToggle.setToggleState (shouldShowOnStartup(), juce::dontSendNotification);
        showStartupToggle.setColour (juce::ToggleButton::textColourId, TabLogicTheme::kMutedCream);
        showStartupToggle.setColour (juce::ToggleButton::tickColourId, TabLogicTheme::kAmberTape);
        showStartupToggle.onClick = [this] { setShowOnStartup (showStartupToggle.getToggleState()); };
        addAndMakeVisible (showStartupToggle);
    }

    void refreshData (const juce::String& currentName,
                      double bpm,
                      const juce::String& keyStr,
                      const std::vector<juce::File>& recents,
                      const juce::String& audioInterfaceBadge = {})
    {
        lastSessionName = currentName.replaceCharacter ('_', ' ');
        lastSessionMeta = juce::String (bpm, 1) + " BPM   |   " + keyStr
                          + (audioInterfaceBadge.isNotEmpty() ? ("   |   " + audioInterfaceBadge) : "");
        recentFiles = recents;
        const bool isFreshClean = currentName.equalsIgnoreCase ("Untitled") || currentName.startsWithIgnoreCase ("Untitled_");
        continueBtn.setButtonText (isFreshClean ? "Start Clean Session" : ("Resume: " + lastSessionName));
        if (recentFiles.size() > 6)
            recentFiles.resize (6);
        continueBtn.setButtonText ("Resume:  " + lastSessionName);
        repaint();
    }

    void resized() override
    {
        const int cw = juce::jmin (880, getWidth() - 48);
        const int ch = juce::jmin (560, getHeight() - 48);
        cardBounds = getLocalBounds().withSizeKeepingCentre (cw, ch);

        auto inner = cardBounds.reduced (26, 22);
        inner.removeFromTop (74); // Hero header

        auto footer = inner.removeFromBottom (34);
        showStartupToggle.setBounds (footer.removeFromLeft (230));
        skipBtn.setBounds (footer.removeFromRight (136));
        footer.removeFromRight (8);
        launchStageBtn.setBounds (footer.removeFromRight (162));

        inner.removeFromBottom (10);

        leftColBounds = inner.removeFromLeft (inner.getWidth() * 47 / 100);
        inner.removeFromLeft (20);
        rightColBounds = inner;

        auto lc = leftColBounds;
        continueBtn.setBounds (lc.removeFromTop (44));
        lc.removeFromTop (10);

        auto actRow = lc.removeFromTop (30);
        const int bw = (actRow.getWidth() - 8) / 2;
        openProjBtn.setBounds (actRow.removeFromLeft (bw));
        actRow.removeFromLeft (8);
        importLogicBtn.setBounds (actRow);

        lc.removeFromTop (14);
        recentListBounds = lc;
    }

    void paint (juce::Graphics& g) override
    {
        // Soft frosted studio backdrop
        g.fillAll (juce::Colour (0xdc090d0b));

        auto cb = cardBounds.toFloat();
        // Warm outer ambient glow
        g.setColour (juce::Colours::black.withAlpha (0.62f));
        g.fillRoundedRectangle (cb.expanded (4.0f).translated (0.0f, 8.0f), 16.0f);

        TabLogicTheme::fillConsoleCard (g, cb, 14.0f);

        // Subtle warm champagne-amber radial halo in top-left corner
        juce::ColourGradient halo (TabLogicTheme::kAmberTape.withAlpha (0.12f), cb.getX() + 90.0f, cb.getY() + 40.0f,
                                   juce::Colours::transparentBlack, cb.getX() + 340.0f, cb.getY() + 180.0f, true);
        g.setGradientFill (halo);
        g.fillRoundedRectangle (cb, 14.0f);

        // Top Option A1 Prosody Studio Emblem + Title
        auto hdr = cardBounds.reduced (26, 20).removeFromTop (62);
        auto iconR = hdr.removeFromLeft (48).withSizeKeepingCentre (44, 44).toFloat();
        drawProsodyStudioEmblem (g, iconR);
        hdr.removeFromLeft (14);

        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::uiFont (24.0f, true));
        g.drawText ("Prosody Studio", hdr.removeFromTop (30), juce::Justification::centredLeft);
        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::uiFont (11.5f, false));
        g.drawText ("macOS Production DAW  |  " + lastSessionMeta + "  |  Choose a template or resume",
                    hdr, juce::Justification::centredLeft, true);

        TabLogicTheme::drawTapeThread (g, cb.getX() + 24.0f, cb.getY() + 86.0f, cb.getWidth() - 48.0f);

        // LEFT COLUMN: Recent Sessions Card
        {
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (10.2f, true));
            g.drawText ("RECENT SESSIONS", recentListBounds.getX(), recentListBounds.getY(), 200, 16, juce::Justification::centredLeft);

            auto listBox = recentListBounds.withTrimmedTop (20);
            g.setColour (TabLogicTheme::kForestBg.darker (0.22f));
            g.fillRoundedRectangle (listBox.toFloat(), 8.0f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.75f));
            g.drawRoundedRectangle (listBox.toFloat(), 8.0f, 1.0f);

            recentHitRects.clear();
            if (recentFiles.empty())
            {
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.65f));
                g.setFont (TabLogicTheme::uiFont (11.0f, false));
                g.drawText ("No saved sessions yet - start a new template on the right!", listBox.reduced (12), juce::Justification::centred);
            }
            else
            {
                auto rArea = listBox.reduced (8, 8);
                const int rowH = 38;
                for (int i = 0; i < static_cast<int> (recentFiles.size()); ++i)
                {
                    if (rArea.getHeight() < rowH) break;
                    auto row = rArea.removeFromTop (rowH);
                    rArea.removeFromTop (5);
                    recentHitRects.push_back (row);

                    const bool hov = (i == hoveredRecentIdx);
                    g.setColour (hov ? TabLogicTheme::kMenuActive.brighter (0.08f) : TabLogicTheme::kPanelDark);
                    g.fillRoundedRectangle (row.toFloat(), 6.0f);
                    g.setColour (hov ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge.withAlpha (0.55f));
                    g.drawRoundedRectangle (row.toFloat(), 6.0f, hov ? 1.2f : 0.8f);

                    const auto& f = recentFiles[static_cast<size_t> (i)];
                    g.setColour (hov ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
                    g.setFont (TabLogicTheme::uiFont (11.5f, true));
                    g.drawText (f.getFileNameWithoutExtension().replaceCharacter ('_', ' '),
                                row.reduced (10, 3).withHeight (18), juce::Justification::centredLeft, true);
                    g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.75f));
                    g.setFont (TabLogicTheme::lcdFont (8.6f));
                    g.drawText (f.getLastModificationTime().formatted ("%d %b %Y  %H:%M"),
                                row.reduced (10, 3).withTrimmedTop (18), juce::Justification::centredLeft, true);
                }
            }
        }

        // RIGHT COLUMN: 5 Curated Studio Templates
        {
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (10.2f, true));
            g.drawText ("START FROM A STUDIO TEMPLATE", rightColBounds.getX(), rightColBounds.getY(), 280, 16, juce::Justification::centredLeft);

            struct TplSpec { const char* title; const char* desc; juce::Colour accent; TemplateId id; };
            static const TplSpec kTpls[6] = {
                { "Empty Project",           "Clean Software Keys + Audio track, ready from scratch",               juce::Colour (0xff46b5d8), TemplateId::Empty },
                { "Worship Keys & Pads",     "Grand Piano, Warm Pad, Synth Lead, Vocal + Reverb & Delay Aux Buses", juce::Colour (0xff9b66e0), TemplateId::WorshipKeysPads },
                { "Songwriting Sketch",      "Piano, Acoustic Vocal, Drums, Bass + Intro/Verse/Chorus/Bridge",      TabLogicTheme::kAmberTape, TemplateId::SongwritingSketch },
                { "Full Band & Multitrack",  "Drums, Bass, Keys, Guitars, Vocals, BGV + 4 Pre-wired Buses",         juce::Colour (0xff46c77c), TemplateId::FullBandMultitrack },
                { "Church 8-Ch Live Capture","8 Audio Tracks ascending Ch 1-8 (Behringer 8-Ch / Clarett 8PreX)",    juce::Colour (0xff36c9b8), TemplateId::ChurchMultitrack8Ch },
                { "Mastering & Stem Mix",    "Opens in MASTER Focus: Broadcast LUFS, 31-Band RTA, Ozone & Ref A/B", juce::Colour (0xffd96357), TemplateId::MasteringSuite }
            };

            templateHitRects.clear();
            auto area = rightColBounds.withTrimmedTop (22);
            const int gap = 6;
            const int cardH = (area.getHeight() - 5 * gap) / 6;
            for (int i = 0; i < 6; ++i)
            {
                auto r = area.removeFromTop (cardH);
                if (i < 5) area.removeFromTop (gap);
                templateHitRects.push_back (r);

                const bool hov = (i == hoveredTemplateIdx);
                juce::ColourGradient tg ((hov ? TabLogicTheme::kHeaderBg.brighter (0.12f) : TabLogicTheme::kPanelDark).brighter (0.04f),
                                         static_cast<float> (r.getX()), static_cast<float> (r.getY()),
                                         TabLogicTheme::kForestBg.darker (0.12f),
                                         static_cast<float> (r.getX()), static_cast<float> (r.getBottom()), false);
                g.setGradientFill (tg);
                g.fillRoundedRectangle (r.toFloat(), 7.0f);

                g.setColour (kTpls[i].accent);
                g.fillRoundedRectangle (static_cast<float> (r.getX() + 1), static_cast<float> (r.getY() + 4),
                                        4.0f, static_cast<float> (r.getHeight() - 8), 2.0f);
                g.setColour (hov ? kTpls[i].accent : TabLogicTheme::kWalnutEdge.withAlpha (0.72f));
                g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 7.0f, hov ? 1.4f : 0.9f);

                auto tx = r.reduced (14, 4);
                g.setColour (hov ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (11.8f, true));
                g.drawText (kTpls[i].title, tx.removeFromTop (18), juce::Justification::centredLeft, true);
                g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.82f));
                g.setFont (TabLogicTheme::uiFont (9.6f, false));
                g.drawText (kTpls[i].desc, tx, juce::Justification::centredLeft, true);
            }
        }

        TabLogicTheme::drawConsoleCardFrame (g, cb, 14.0f);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        int newR = -1, newT = -1;
        for (int i = 0; i < static_cast<int> (recentHitRects.size()); ++i)
            if (recentHitRects[static_cast<size_t> (i)].contains (e.getPosition())) { newR = i; break; }
        for (int i = 0; i < static_cast<int> (templateHitRects.size()); ++i)
            if (templateHitRects[static_cast<size_t> (i)].contains (e.getPosition())) { newT = i; break; }
        if (newR != hoveredRecentIdx || newT != hoveredTemplateIdx)
        {
            hoveredRecentIdx = newR;
            hoveredTemplateIdx = newT;
            setMouseCursor ((newR >= 0 || newT >= 0) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < static_cast<int> (recentHitRects.size()); ++i)
            if (recentHitRects[static_cast<size_t> (i)].contains (e.getPosition()) && i < static_cast<int> (recentFiles.size()))
            {
                if (onOpenRecent) onOpenRecent (recentFiles[static_cast<size_t> (i)]);
                return;
            }
        for (int i = 0; i < static_cast<int> (templateHitRects.size()); ++i)
            if (templateHitRects[static_cast<size_t> (i)].contains (e.getPosition()))
            {
                static constexpr TemplateId kOrder[6] = {
                    TemplateId::Empty, TemplateId::WorshipKeysPads, TemplateId::SongwritingSketch,
                    TemplateId::FullBandMultitrack, TemplateId::ChurchMultitrack8Ch, TemplateId::MasteringSuite
                };
                if (onCreateTemplate && i < 6) onCreateTemplate (kOrder[i]);
                return;
            }
        // Clicking outside the modal card dismisses cleanly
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
            if (onContinueSession) onContinueSession();
            return true;
        }
        return false;
    }

private:
    static void drawProsodyStudioEmblem (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::ColourGradient bg (juce::Colour (0xff23312b), r.getX(), r.getY(),
                                 juce::Colour (0xff121815), r.getX(), r.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (TabLogicTheme::kWalnutHighlight);
        g.drawRoundedRectangle (r.reduced (0.8f), 10.0f, 1.8f);
        // Champagne amber studio audio wave inside emblem
        const float cy = r.getCentreY();
        const float hs[5] = { 6.0f, 13.0f, 19.0f, 12.0f, 7.0f };
        for (int i = 0; i < 5; ++i)
        {
            const float bx = r.getX() + 9.0f + static_cast<float> (i) * 6.0f;
            g.setColour (i == 2 ? TabLogicTheme::kLcdText : TabLogicTheme::kAmberTape);
            g.fillRoundedRectangle (bx, cy - hs[i] * 0.5f, 3.2f, hs[i], 1.6f);
        }
    }

    juce::Rectangle<int> cardBounds, leftColBounds, rightColBounds, recentListBounds;
    std::vector<juce::Rectangle<int>> recentHitRects, templateHitRects;
    std::vector<juce::File> recentFiles;
    juce::String lastSessionName = "Sample Session";
    juce::String lastSessionMeta = "120.0 BPM  |  G major";
    int hoveredRecentIdx = -1, hoveredTemplateIdx = -1;

    juce::TextButton continueBtn    { "Resume Last Session" };
    juce::TextButton openProjBtn    { "Open Project..." };
    juce::TextButton importLogicBtn { "Import Logic Pro (.logicx)..." };
    juce::TextButton launchStageBtn { "Open Prosody Stage" };
    juce::TextButton skipBtn        { "Close  (Esc)" };
    juce::ToggleButton showStartupToggle;
};
