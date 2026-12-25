#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "PluginSlotMenu.h"
#include "TrackSends.h"
#include "EqWindow.h"
#include "ChannelStripPresets.h"
#include "FlexWarpEngine.h"
#include "AudioTakesAndFades.h"
#include "ProsodyVoiceInput.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

namespace te = tracktion;

/**
 * Friendly Conversational AI Studio Co-Producer for TabLogicDAW:
 *  - Clean left Quick-Rail: Mix Style selector, 1-click Ozone 12 Mastering Card (Insert/Open,
 *    Loudness-Matched A/B, Trim -6 dB, Live LUFS/Peak badge), 5 plain-English chat starters,
 *    Undo AI & optional Gemini API key.
 *  - Right Studio Producer Chat: real scrollable chat bubbles where you just tell the DAW what
 *    you want ("Mix this in a warm worship style", "Master with Ozone 12", "Make the piano warmer",
 *    "Tune this vocal in Melodyne", "Write 8-bar chords") and click "Apply to Session" (with 1-click Undo!).
 *  - Works instantly Offline using real spectral/LUFS audio analysis & your installed plugins
 *    (Ozone 12, Pro-Q 4, UADx, Melodyne, Valhalla, Soundtoys) AND upgrades live with Gemini 2.5 Flash!
 */
struct StudioMicIconButton : public juce::Button
{
    bool listening = false;
    StudioMicIconButton() : juce::Button ("Voice Mic") {}

    void setListening (bool isListening)
    {
        if (listening != isListening)
        {
            listening = isListening;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        juce::Colour bg = listening ? TabLogicTheme::kRecordRed : TabLogicTheme::kPanelDark;
        if (down) bg = bg.brighter (0.16f);
        else if (highlighted) bg = bg.brighter (0.09f);
        g.setColour (bg);
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (listening ? juce::Colours::white.withAlpha (0.8f) : TabLogicTheme::kAmberTape.withAlpha (0.45f));
        g.drawRoundedRectangle (b, 6.0f, 1.0f);

        const float cx = b.getCentreX();
        const float cy = b.getCentreY();
        const auto fg = listening ? juce::Colours::white : TabLogicTheme::kCreamText;
        g.setColour (fg);
        g.fillRoundedRectangle (cx - 3.2f, cy - 7.0f, 6.4f, 9.2f, 3.2f);
        juce::Path cradle;
        cradle.addCentredArc (cx, cy - 0.5f, 5.5f, 5.2f, 0.0f,
                              juce::MathConstants<float>::pi * 0.5f,
                              juce::MathConstants<float>::pi * 1.5f, true);
        g.strokePath (cradle, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawLine (cx, cy + 4.7f, cx, cy + 7.5f, 1.4f);
        g.drawLine (cx - 3.8f, cy + 7.5f, cx + 3.8f, cy + 7.5f, 1.4f);
    }
};

class AiAssistantView : public juce::Component,
                        private juce::Timer
{
public:
    struct ChatMessage
    {
        bool isUser = false;
        juce::String text;
        juce::String badge; // e.g. "PRODUCER" or "GEMINI 2.5"
    };

    struct TrackSpectralStats
    {
        int trackIndex = 0;
        juce::String trackName;
        bool hasAudioData = false;
        double rmsDb = -60.0;
        double peakDb = -60.0;
        std::array<float, 5> bands { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
        juce::String roleTag;
    };

    struct PendingAction
    {
        bool valid = false;
        juce::String summaryLabel;

        // Whole-song mix / master actions
        bool runAutoGainStage = false;
        bool runMaskingEq = false;
        bool runStereoSpread = false;
        bool runTrimHeadroom = false;
        bool openOzoneMaster = false;
        juce::StringArray masterPluginQueries;
        bool openMelodyne = false;

        // Selected-track polish / sound design / mix / audio edit actions
        int targetTrackIndex = -1;
        bool setVolDelta = false;
        float volDeltaDb = 0.0f;
        bool setVolExact = false;
        float volExactDb = 0.0f;
        bool setMute = false;
        bool muteVal = false;
        bool setSolo = false;
        bool soloVal = false;
        bool runTimingMatch = false;
        int timingRefTrackIdx = -1;
        bool runNormalizeAudio = false;
        bool runStripSilence = false;
        bool runReverseAudio = false;
        bool runFadeOut = false;
        double fadeOutBars = 2.0;
        bool runFadeIn = false;
        double fadeInBars = 1.0;

        juce::StringArray trackPluginQueries;
        bool hasEq = false;
        RevampEqState eqState;
        bool setBus1 = false;
        double bus1Db = -12.0;
        juce::String bus1Label, bus1Needle;
        bool setBus2 = false;
        double bus2Db = -16.0;
        juce::String bus2Label, bus2Needle;
        bool setPan = false;
        double pan = 0.0;
        bool generateChords = false;
        juce::String chordStyle;
    };

    explicit AiAssistantView (te::Edit& editToUse)
        : edit (editToUse)
    {
        formatMgr.registerBasicFormats();

        // Left Quick-Rail: Assistant Genre Preset picker (synced with Mastering Assistant!)
        styleBox.addItem ("Modern Worship / Anthem", 1);
        styleBox.addItem ("CCM Pop / Radio",         2);
        styleBox.addItem ("Acoustic / Folk / Piano", 3);
        styleBox.addItem ("Indie / Alt Rock",        4);
        styleBox.addItem ("Pop / Top 40",            5);
        styleBox.addItem ("Hip-Hop / R&B",           6);
        styleBox.addItem ("Cinematic / Ambient",     7);
        styleBox.addItem ("Church Live / Broadcast", 8);
        styleBox.setSelectedId (1, juce::dontSendNotification);
        styleBox.setTooltip ("Choose your AI Mix & Mastering Assistant Genre Preset");
        addAndMakeVisible (styleBox);

        // Left Quick-Rail: Ozone 12 Mastering Card
        ozoneBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        ozoneBtn.onClick = [this] { insertOrOpenOzoneSuite(); };
        addAndMakeVisible (ozoneBtn);

        ozoneAbBtn.setClickingTogglesState (true);
        ozoneAbBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        ozoneAbBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.2f));
        ozoneAbBtn.setTooltip ("Loudness-matched A/B compare of Ozone 12 on Stereo Out");
        ozoneAbBtn.onClick = [this] { toggleOzoneAbBypass(); };
        addAndMakeVisible (ozoneAbBtn);

        trimBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        trimBtn.setTooltip ("Trim all tracks so Stereo Out hits Ozone cleanly around -6 dBFS");
        trimBtn.onClick = [this] { applyPreOzoneHeadroomTrim(); };
        addAndMakeVisible (trimBtn);

        // Left Quick-Rail: 5 Friendly Plain-English Chat Starters
        static const char* kStarters[5] = {
            "Mix my whole song",
            "Master with Ozone 12",
            "Polish selected track",
            "Tune vocals (Melodyne)",
            "Write 8-bar chords"
        };
        for (int i = 0; i < 5; ++i)
        {
            auto& b = starterBtns[static_cast<size_t> (i)];
            b.setButtonText (kStarters[i]);
            b.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            b.onClick = [this, q = juce::String (kStarters[i])] { sendUserMessage (q); };
            addAndMakeVisible (b);
        }

        undoBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        undoBtn.setEnabled (false);
        undoBtn.onClick = [this] { undoLastAiChange(); };
        addAndMakeVisible (undoBtn);

        apiKeyBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        apiKeyBtn.setTooltip ("Optional: add Gemini API key for live cloud AI coaching");
        apiKeyBtn.onClick = [this] { showApiKeyDialog(); };
        addAndMakeVisible (apiKeyBtn);

        // Right Main Area: Scrollable Studio Producer Chat
        chatViewport.setViewedComponent (&chatFeed, false);
        chatViewport.setScrollBarsShown (true, false);
        addAndMakeVisible (chatViewport);

        // Action confirmation bar right above chat input
        applyBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop.darker (0.18f));
        applyBtn.setEnabled (false);
        applyBtn.onClick = [this] { applyPendingAction(); };
        addAndMakeVisible (applyBtn);

        // Chat Input Bar
        chatInput.setMultiLine (false);
        chatInput.setFont (TabLogicTheme::uiFont (12.0f, false));
        chatInput.setTextToShowWhenEmpty (
            "Ask your producer anything... e.g. 'Mix this in a warm worship style' or 'Make this piano warmer & wider'",
            TabLogicTheme::kMutedCream.withAlpha (0.50f));
        chatInput.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0f1412));
        chatInput.setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
        chatInput.setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kWalnutRail);
        chatInput.setColour (juce::TextEditor::focusedOutlineColourId, TabLogicTheme::kAmberTape);
        chatInput.onReturnKey = [this]
        {
            const auto txt = chatInput.getText().trim();
            if (txt.isNotEmpty())
            {
                chatInput.clear();
                sendUserMessage (txt);
            }
        };
        addAndMakeVisible (chatInput);

        micBtn.setTooltip ("Tap to speak a voice command (macOS Speech Recognition)");
        micBtn.onClick = [this]
        {
            if (voiceInput.isListening()) voiceInput.stopListening();
            else                          voiceInput.startListening();
        };
        addAndMakeVisible (micBtn);

        voiceInput.onPartialTranscript = [this] (const juce::String& txt) { chatInput.setText (txt, false); };
        voiceInput.onFinalTranscript = [this] (const juce::String& txt)
        {
            chatInput.clear();
            if (txt.trim().isNotEmpty())
                sendUserMessage (txt.trim());
        };
        voiceInput.onStateChanged = [this] (bool listening, const juce::String& msg)
        {
            micBtn.setListening (listening);
            if (msg.isNotEmpty()) notifyStatus (msg);
            repaint();
        };

        sendBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        sendBtn.onClick = [this]
        {
            const auto txt = chatInput.getText().trim();
            if (txt.isNotEmpty())
            {
                chatInput.clear();
                sendUserMessage (txt);
            }
        };
        addAndMakeVisible (sendBtn);

        if (auto* lm = edit.getMasterPluginList().findFirstPluginOfType<te::LevelMeterPlugin>())
        {
            masterMeasurer = &lm->measurer;
            masterMeasurer->addClient (masterMeterClient);
        }

        // Friendly welcome message — unmistakably framed as an Assistant!
        addChatMessage (false,
            "Hey! I'm your Prosody AI Mixing & Mastering Assistant. Pick a Genre Preset on the left or tell me what you're aiming for - "
            "I'll suggest mix/master moves, prep your headroom & Ozone 12, polish tracks with your UADx / FabFilter / Valhalla plugins, "
            "or open Melodyne. Nothing changes until you click 'Apply to Session', and you always have 1-click Undo!",
            "AI ASSISTANT");

        updateStatusUi();
        startTimerHz (10);
    }

    ~AiAssistantView() override
    {
        voiceInput.stopListening();
        stopTimer();
        if (masterMeasurer != nullptr)
            masterMeasurer->removeClient (masterMeterClient);
    }

    /** Public 1-call entry point used by the Floating Quick Copilot Bar (Cmd+/) and SelfTest! */
    juce::String executeQuickPrompt (const juce::String& prompt, bool autoApply = true)
    {
        const auto clean = prompt.trim();
        if (clean.isEmpty()) return {};
        if (! hasRunAnalysis) analyzeSessionQuietly();
        addChatMessage (true, clean);
        pendingAction = {};
        const auto reply = buildConversationalPlan (clean, pendingAction);
        if (autoApply && pendingAction.valid)
        {
            applyPendingAction();
            return reply;
        }
        applyBtn.setEnabled (pendingAction.valid);
        addChatMessage (false, reply, "AI STUDIO");
        repaint();
        return reply;
    }

    void triggerUndoLastAi() { undoLastAiChange(); }

    void setSelectedTrackIndex (int idx) { selectedTrackIdx = juce::jmax (0, idx); repaint(); }
    void setSongKey (const juce::String& keyName) { songKeyName = keyName.isNotEmpty() ? keyName : "G major"; }
    void refreshState() { updateStatusUi(); repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);

        // Left Quick-Rail card backdrop
        if (! leftRailBounds.isEmpty())
        {
            g.setColour (TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (leftRailBounds.toFloat(), 6.5f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.75f));
            g.drawRoundedRectangle (leftRailBounds.toFloat(), 6.5f, 0.9f);

            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (8.8f, true));
            g.drawText ("ASSISTANT GENRE", leftRailBounds.getX() + 10, leftRailBounds.getY() + 8, 140, 12, juce::Justification::centredLeft);

            // Ozone 12 Mini Card inside Left Rail
            if (! ozoneCardBounds.isEmpty())
            {
                auto oc = ozoneCardBounds.toFloat();
                g.setColour (juce::Colour (0xff121b1e));
                g.fillRoundedRectangle (oc, 5.5f);
                g.setColour (juce::Colour (0xff46b5d8).withAlpha (0.55f));
                g.drawRoundedRectangle (oc, 5.5f, 1.0f);

                auto* oz = getMasterOzonePlugin();
                const double pk = juce::jmax (analyzedMasterPeakDb, static_cast<double> (livePeakHoldDb));
                const juce::String statusTxt = (oz != nullptr ? (oz->isEnabled() ? "OZONE ACTIVE" : "OZONE BYPASSED") : "OZONE 12 READY")
                                               + juce::String ("  |  Pk ") + (pk > -58.0 ? juce::String (pk, 1) + "dB" : "-inf");
                g.setColour (oz != nullptr && oz->isEnabled() ? juce::Colour (0xff5cd4f2) : TabLogicTheme::kAmberCenter);
                g.setFont (TabLogicTheme::lcdFont (8.0f));
                g.drawText (statusTxt, ozoneCardBounds.reduced (6, 4).withHeight (12), juce::Justification::centredLeft, true);
            }

            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.72f));
            g.setFont (TabLogicTheme::uiFont (8.6f, true));
            g.drawText ("QUICK REQUESTS", leftRailBounds.getX() + 10, quickStartLabelY, 150, 12, juce::Justification::centredLeft);
        }

        // Right Chat area backdrop + Action bar
        if (! chatAreaBounds.isEmpty())
        {
            g.setColour (juce::Colour (0xff0e1311));
            g.fillRoundedRectangle (chatAreaBounds.toFloat(), 6.5f);
            g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.72f));
            g.drawRoundedRectangle (chatAreaBounds.toFloat(), 6.5f, 1.0f);
        }

        if (! actionBarBounds.isEmpty())
        {
            auto ab = actionBarBounds.toFloat();
            g.setColour (pendingAction.valid ? juce::Colour (0xff1a2b22) : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (ab, 5.0f);
            g.setColour (pendingAction.valid ? TabLogicTheme::kPlayBtnTop.withAlpha (0.70f) : TabLogicTheme::kWalnutEdge.withAlpha (0.55f));
            g.drawRoundedRectangle (ab, 5.0f, 0.9f);

            const juce::String txt = pendingAction.valid
                ? ("Ready to apply: " + pendingAction.summaryLabel)
                : ("Target: " + getSelectedTrackName() + "  |  Style: " + styleBox.getText() + "  |  " + (loadGeminiApiKey().isNotEmpty() ? "Gemini 2.5 Live" : "Offline Studio AI"));
            g.setColour (pendingAction.valid ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.78f));
            g.setFont (TabLogicTheme::uiFont (10.0f, pendingAction.valid));
            g.drawText (txt, actionBarBounds.reduced (8, 0).withTrimmedRight (144), juce::Justification::centredLeft, true);
        }

        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (10, 8);

        // Left Quick-Rail (236px)
        leftRailBounds = a.removeFromLeft (juce::jlimit (216, 250, a.getWidth() * 26 / 100));
        a.removeFromLeft (10);

        {
            auto lr = leftRailBounds.reduced (8, 8);
            lr.removeFromTop (14); // MIX STYLE
            styleBox.setBounds (lr.removeFromTop (22));
            lr.removeFromTop (6);

            // Ozone 12 Mastering Mini Card
            ozoneCardBounds = lr.removeFromTop (66);
            auto oc = ozoneCardBounds.reduced (6, 4);
            oc.removeFromTop (14); // live status line
            ozoneBtn.setBounds (oc.removeFromTop (22));
            oc.removeFromTop (4);
            const int hw = (oc.getWidth() - 4) / 2;
            ozoneAbBtn.setBounds (oc.removeFromLeft (hw));
            oc.removeFromLeft (4);
            trimBtn.setBounds (oc);

            lr.removeFromTop (8);
            quickStartLabelY = lr.getY();
            lr.removeFromTop (14);

            // Bottom utility row (Undo AI + API Key)
            auto botRow = lr.removeFromBottom (22);
            const int uw = (botRow.getWidth() - 4) / 2;
            undoBtn.setBounds (botRow.removeFromLeft (uw));
            botRow.removeFromLeft (4);
            apiKeyBtn.setBounds (botRow);
            lr.removeFromBottom (6);

            // Up to 5 Quick Starter Pills stacked cleanly
            const int availH = lr.getHeight();
            const int bh = juce::jlimit (18, 24, (availH - 12) / 5);
            for (int i = 0; i < 5; ++i)
            {
                const bool fits = (lr.getHeight() >= bh);
                starterBtns[static_cast<size_t> (i)].setVisible (fits);
                if (fits)
                {
                    starterBtns[static_cast<size_t> (i)].setBounds (lr.removeFromTop (bh));
                    lr.removeFromTop (3);
                }
            }
        }

        // Right Main Area: Chat Feed -> Action Bar -> Chat Input (with Voice Mic!)
        auto inputRow = a.removeFromBottom (30);
        micBtn.setBounds (inputRow.removeFromLeft (36));
        inputRow.removeFromLeft (6);
        sendBtn.setBounds (inputRow.removeFromRight (68));
        inputRow.removeFromRight (6);
        chatInput.setBounds (inputRow);

        a.removeFromBottom (6);
        actionBarBounds = a.removeFromBottom (26);
        applyBtn.setBounds (actionBarBounds.reduced (3, 2).removeFromRight (136));

        a.removeFromBottom (6);
        chatAreaBounds = a;
        chatViewport.setBounds (chatAreaBounds.reduced (4, 4));
        relayoutChatFeed (false);
    }

    std::function<void ()> onMixChanged;
    std::function<void (const juce::String&)> onStatusMessage;

private:
    /** Custom clean chat bubble canvas inside chatViewport. */
    struct ChatFeedComponent : public juce::Component
    {
        std::vector<ChatMessage>* messages = nullptr;

        int computeTotalHeight (int width) const
        {
            if (messages == nullptr) return 40;
            const int maxBubbleW = juce::jmax (180, width * 78 / 100);
            int y = 8;
            for (const auto& m : *messages)
                y += measureBubbleHeight (m, maxBubbleW) + 8;
            return juce::jmax (y + 4, 60);
        }

        static int measureBubbleHeight (const ChatMessage& m, int maxW)
        {
            juce::AttributedString as;
            as.append (m.text, TabLogicTheme::uiFont (11.2f, false), TabLogicTheme::kCreamText);
            as.setLineSpacing (2.5f);
            juce::TextLayout tl;
            tl.createLayout (as, static_cast<float> (maxW - 22));
            const int headerH = m.isUser ? 0 : 14;
            return headerH + static_cast<int> (std::ceil (tl.getHeight())) + 16;
        }

        void paint (juce::Graphics& g) override
        {
            if (messages == nullptr) return;
            const int w = getWidth();
            const int maxBubbleW = juce::jmax (180, w * 78 / 100);
            int y = 8;

            for (const auto& m : *messages)
            {
                juce::AttributedString as;
                as.append (m.text, TabLogicTheme::uiFont (11.2f, false),
                           m.isUser ? TabLogicTheme::kForestBg.darker (0.55f) : TabLogicTheme::kCreamText);
                as.setLineSpacing (2.5f);

                juce::TextLayout tl;
                tl.createLayout (as, static_cast<float> (maxBubbleW - 22));

                float actualTextW = 0.0f;
                for (int li = 0; li < tl.getNumLines(); ++li)
                    actualTextW = juce::jmax (actualTextW, tl.getLine (li).getLineBoundsX().getLength());

                const int bw = juce::jlimit (110, maxBubbleW, static_cast<int> (std::ceil (actualTextW)) + 26);
                const int headerH = m.isUser ? 0 : 14;
                const int bh = headerH + static_cast<int> (std::ceil (tl.getHeight())) + 16;
                const int bx = m.isUser ? (w - bw - 8) : 8;

                juce::Rectangle<float> br (static_cast<float> (bx), static_cast<float> (y),
                                           static_cast<float> (bw), static_cast<float> (bh));
                if (m.isUser)
                {
                    juce::ColourGradient ug (TabLogicTheme::kAmberTape.brighter (0.10f), br.getX(), br.getY(),
                                             TabLogicTheme::kAmberEdge, br.getX(), br.getBottom(), false);
                    g.setGradientFill (ug);
                    g.fillRoundedRectangle (br, 10.0f);
                }
                else
                {
                    g.setColour (TabLogicTheme::kHeaderBg.brighter (0.04f));
                    g.fillRoundedRectangle (br, 10.0f);
                    g.setColour (juce::Colour (0xff46b5d8).withAlpha (0.45f));
                    g.drawRoundedRectangle (br.reduced (0.5f), 10.0f, 1.0f);

                    g.setColour (juce::Colour (0xff5cd4f2));
                    g.setFont (TabLogicTheme::uiFont (8.2f, true));
                    g.drawText (m.badge.isNotEmpty() ? m.badge : "AI STUDIO",
                                bx + 11, y + 6, bw - 20, 12, juce::Justification::centredLeft);
                }

                tl.draw (g, juce::Rectangle<float> (static_cast<float> (bx + 11),
                                                    static_cast<float> (y + 7 + headerH),
                                                    static_cast<float> (bw - 22),
                                                    static_cast<float> (bh - 12 - headerH)));
                y += bh + 8;
            }
        }
    };

    void addChatMessage (bool isUser, const juce::String& text, const juce::String& badge = "AI STUDIO")
    {
        chatMessages.push_back ({ isUser, text, badge });
        chatFeed.messages = &chatMessages;
        relayoutChatFeed (true);
    }

    void relayoutChatFeed (bool scrollToBottom)
    {
        chatFeed.messages = &chatMessages;
        const int vw = juce::jmax (180, chatViewport.getMaximumVisibleWidth());
        const int totalH = chatFeed.computeTotalHeight (vw);
        chatFeed.setSize (vw, juce::jmax (totalH, chatViewport.getHeight()));
        chatFeed.repaint();
        if (scrollToBottom)
            chatViewport.setViewPosition (0, juce::jmax (0, chatFeed.getHeight() - chatViewport.getHeight()));
    }

    // =========================================================================
    // OZONE 12 & AUDIO ANALYSIS HELPERS
    // =========================================================================
    bool findInstalledOzoneSuite (juce::PluginDescription& outDesc) const
    {
        static const char* kCands[] = { "Ozone 12", "Ozone 11", "Ozone 10", "Ozone 9", "Ozone 8" };
        const auto types = edit.engine.getPluginManager().knownPluginList.getTypes();
        for (const char* exact : kCands)
        {
            bool found = false;
            for (const auto& d : types)
            {
                if (d.isInstrument) continue;
                if (d.name.equalsIgnoreCase (exact))
                {
                    if (! found || d.pluginFormatName == "VST3")
                    {
                        outDesc = d; found = true;
                        if (d.pluginFormatName == "VST3") return true;
                    }
                }
            }
            if (found) return true;
        }
        return TabLogicPluginSlots::findPluginByQuery (edit.engine, "Ozone", false, outDesc, true);
    }

    te::ExternalPlugin* getMasterOzonePlugin() const
    {
        for (auto* ext : TabLogicPluginSlots::getMasterAudioFx (edit))
            if (ext->getName().containsIgnoreCase ("Ozone"))
                return ext;
        return nullptr;
    }

    void updateStatusUi()
    {
        auto* oz = getMasterOzonePlugin();
        juce::PluginDescription d;
        const bool hasInst = findInstalledOzoneSuite (d);
        detectedOzoneName = hasInst ? d.name : "Ozone 12";

        if (oz != nullptr)
        {
            ozoneBtn.setButtonText ("Open " + oz->getName());
            ozoneBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b758e));
            ozoneAbBtn.setEnabled (true);
            ozoneAbBtn.setToggleState (! oz->isEnabled(), juce::dontSendNotification);
            ozoneAbBtn.setButtonText (oz->isEnabled() ? "A/B Compare" : "BYPASSED");
        }
        else
        {
            ozoneBtn.setButtonText (hasInst ? ("Master w/ " + detectedOzoneName) : "Scan for Ozone");
            ozoneBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
            ozoneAbBtn.setEnabled (false);
            ozoneAbBtn.setToggleState (false, juce::dontSendNotification);
            ozoneAbBtn.setButtonText ("A/B Compare");
        }

        const bool hasKey = loadGeminiApiKey().isNotEmpty();
        apiKeyBtn.setButtonText (hasKey ? "Gemini Live" : "Gemini Key");
        apiKeyBtn.setColour (juce::TextButton::buttonColourId, hasKey ? TabLogicTheme::kMenuActive : TabLogicTheme::kPanelDark);
    }

    void insertOrOpenOzoneSuite()
    {
        if (auto* existing = getMasterOzonePlugin())
        {
            TabLogicPluginSlots::showPluginGuiWhenReady (te::ExternalPlugin::Ptr (existing));
            notifyStatus ("Opened " + existing->getName() + " on Stereo Out.");
            updateStatusUi();
            return;
        }

        juce::PluginDescription desc;
        if (! findInstalledOzoneSuite (desc))
        {
            addChatMessage (false, "I couldn't find Ozone in your scanned plugins yet - click Plugins -> Scan AU + VST3 first, then click Master w/ Ozone 12 again.");
            return;
        }

        juce::String err;
        if (auto* ext = TabLogicPluginSlots::loadMasterPluginIntoSlot (edit, desc, nullptr, true, &err))
        {
            notifyStatus ("Inserted & opened " + ext->getName() + " on Stereo Out!");
            if (onMixChanged) onMixChanged();
            updateStatusUi();
        }
        else
        {
            addChatMessage (false, "Could not load Ozone: " + err);
        }
    }

    void toggleOzoneAbBypass()
    {
        auto* oz = getMasterOzonePlugin();
        if (oz == nullptr) return;
        const bool nowBypass = ozoneAbBtn.getToggleState();
        oz->setEnabled (! nowBypass);

        if (auto mv = edit.getMasterVolumePlugin())
        {
            if (nowBypass && ! abGainCompApplied)
            {
                abSavedMasterDb = mv->getVolumeDb();
                mv->setVolumeDb (juce::jlimit (-60.0f, 6.0f, abSavedMasterDb + 3.0f));
                abGainCompApplied = true;
            }
            else if (! nowBypass && abGainCompApplied)
            {
                mv->setVolumeDb (abSavedMasterDb);
                abGainCompApplied = false;
            }
        }
        updateStatusUi();
        if (onMixChanged) onMixChanged();
        notifyStatus (nowBypass ? "A/B: Ozone BYPASSED (loudness-matched +3 dB)" : "A/B: Ozone ACTIVE");
    }

    static juce::String inferTrackRole (const te::AudioTrack& t)
    {
        const auto nm = t.getName().toLowerCase();
        if (nm.contains ("vox") || nm.contains ("vocal") || nm.contains ("lead") || nm.contains ("voice")) return "Vocal";
        if (nm.contains ("bass") || nm.contains ("808") || nm.contains ("sub")) return "Bass";
        if (nm.contains ("drum") || nm.contains ("kick") || nm.contains ("snare") || nm.contains ("perc")) return "Drums";
        if (nm.contains ("piano") || nm.contains ("key") || nm.contains ("rhodes") || nm.contains ("organ")) return "Keys";
        if (nm.contains ("gtr") || nm.contains ("guitar") || nm.contains ("acoustic")) return "Guitar";
        if (nm.contains ("pad") || nm.contains ("synth") || nm.contains ("string") || nm.contains ("atmos")) return "Synth";
        return "Track";
    }

    void analyzeSessionQuietly()
    {
        trackStats.clear();
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        double masterLinPower = 0.0;
        double masterMaxPeakLin = 0.0;

        for (int i = 0; i < tracks.size(); ++i)
        {
            if (tracks[i]->isMuted (false)) continue;
            TrackSpectralStats st;
            st.trackIndex = i;
            st.trackName  = tracks[i]->getName();
            st.roleTag    = inferTrackRole (*tracks[i]);
            const double volDb = tracks[i]->getVolumePlugin() != nullptr ? tracks[i]->getVolumePlugin()->getVolumeDb() : 0.0;
            const double volLin = juce::Decibels::decibelsToGain (volDb);

            double sumSq = 0.0, peakAbs = 0.0;
            int64_t totalSamps = 0;
            for (auto* c : tracks[i]->getClips())
            {
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    if (! wc->getCurrentSourceFile().existsAsFile()) continue;
                    std::unique_ptr<juce::AudioFormatReader> r (formatMgr.createReaderFor (wc->getCurrentSourceFile()));
                    if (r == nullptr || r->lengthInSamples <= 0) continue;
                    const int64_t maxR = juce::jmin<int64_t> (r->lengthInSamples, static_cast<int64_t> (juce::jmax (8000.0, r->sampleRate) * 10.0));
                    juce::AudioBuffer<float> buf (juce::jmin (2, static_cast<int> (r->numChannels)), 4096);
                    const double cg = juce::Decibels::decibelsToGain (static_cast<double> (wc->getGainDB())) * volLin;
                    for (int64_t pos = 0; pos < maxR; pos += 4096)
                    {
                        const int n = static_cast<int> (juce::jmin<int64_t> (4096, maxR - pos));
                        r->read (&buf, 0, n, pos, true, true);
                        const float* ch0 = buf.getReadPointer (0);
                        for (int s = 0; s < n; ++s)
                        {
                            const double v = static_cast<double> (ch0[s]) * cg;
                            sumSq += v * v;
                            peakAbs = juce::jmax (peakAbs, std::abs (v));
                        }
                        totalSamps += n;
                    }
                }
            }

            if (totalSamps > 64)
            {
                st.hasAudioData = true;
                st.rmsDb  = juce::Decibels::gainToDecibels (std::sqrt (juce::jmax (1e-12, sumSq / static_cast<double> (totalSamps))), -60.0);
                st.peakDb = juce::Decibels::gainToDecibels (juce::jmax (1e-12, peakAbs), -60.0);
            }
            else
            {
                st.rmsDb  = juce::jlimit (-60.0, 0.0, -16.0 + volDb);
                st.peakDb = juce::jlimit (-60.0, 6.0,  -8.0 + volDb);
            }

            const double pLin = juce::Decibels::decibelsToGain (st.rmsDb);
            masterLinPower += pLin * pLin;
            masterMaxPeakLin += juce::Decibels::decibelsToGain (st.peakDb) * 0.65;
            trackStats.push_back (std::move (st));
        }

        const double mVol = edit.getMasterVolumePlugin() != nullptr ? juce::Decibels::decibelsToGain (static_cast<double> (edit.getMasterVolumePlugin()->getVolumeDb())) : 1.0;
        analyzedMasterLufs = juce::jlimit (-60.0, 0.0, juce::Decibels::gainToDecibels (std::sqrt (juce::jmax (1e-12, masterLinPower)) * mVol, -60.0) - 0.691);
        analyzedMasterPeakDb = juce::jlimit (-60.0, 6.0, juce::Decibels::gainToDecibels (juce::jmax (1e-12, masterMaxPeakLin * mVol), -60.0));
        hasRunAnalysis = true;
    }

    void applyPreOzoneHeadroomTrim()
    {
        analyzeSessionQuietly();
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return;
        const double refPeak = juce::jmax (analyzedMasterPeakDb, static_cast<double> (livePeakHoldDb));
        double trimDb = -3.0;
        if (refPeak > -6.0) trimDb = juce::jlimit (-12.0, -1.0, -6.0 - refPeak);
        else if (refPeak < -18.0 && refPeak > -50.0) trimDb = juce::jlimit (1.0, 6.0, -8.0 - refPeak);

        for (auto* t : tracks)
            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, vp->getVolumeDb() + static_cast<float> (trimDb)));

        analyzeSessionQuietly();
        if (onMixChanged) onMixChanged();
        addChatMessage (false, "Done! I trimmed all tracks by " + juce::String (trimDb, 1)
                        + " dB so Stereo Out feeds Ozone 12 cleanly around -6 dBFS.");
    }

    // =========================================================================
    // CONVERSATIONAL PRODUCER ENGINE (OFFLINE + LIVE GEMINI 2.5 FLASH)
    // =========================================================================
    void sendUserMessage (const juce::String& userMsg)
    {
        addChatMessage (true, userMsg);
        analyzeSessionQuietly();

        PendingAction offlineAct;
        const juce::String offlineReply = buildConversationalPlan (userMsg, offlineAct);
        const auto apiKey = loadGeminiApiKey();

        if (apiKey.isEmpty())
        {
            pendingAction = offlineAct;
            applyBtn.setEnabled (pendingAction.valid);
            addChatMessage (false, offlineReply, "AI STUDIO");
            repaint();
            return;
        }

        // Live Gemini 2.5 Flash conversational producer!
        pendingAction = offlineAct;
        sendBtn.setEnabled (false);
        applyBtn.setEnabled (false);

        const juce::String styleName = styleBox.getText();
        const double bpm = edit.tempoSequence.getBpmAt (te::TimePosition::fromSeconds (0.0));
        juce::String trackSummary;
        for (const auto& s : trackStats)
            trackSummary += s.trackName + "(" + s.roleTag + ", " + juce::String (s.rmsDb, 1) + "dB), ";

        const juce::String sysPrompt =
            "You are a friendly, concise studio mix & mastering producer inside TabLogicDAW (macOS). "
            "Target Mix Style: " + styleName + ". Song Key: " + songKeyName + ", BPM: " + juce::String (bpm, 1)
            + ". Selected Track: " + getSelectedTrackName()
            + ". Tracks: " + trackSummary
            + "Master Est LUFS: " + juce::String (analyzedMasterLufs, 1) + ", Peak: " + juce::String (analyzedMasterPeakDb, 1) + " dBFS. "
            "Installed plugins: Ozone 12, Ozone 12 Stabilizer, Ozone 12 Clarity, Ozone 12 Bass Control, Ozone 12 Imager, "
            "Ozone 12 Impact, Ozone 12 Vintage Tape, Ozone 12 Maximizer, Melodyne, FabFilter Pro-Q 4, UADx 1176 FET, "
            "UADx LA-2A Tube, UADx API 2500, ValhallaVintageVerb, Soundtoys EchoBoy Jr, Rev PLATE-140.\n"
            "User says: \"" + userMsg + "\"\n"
            "Respond ONLY with JSON: {\"reply\":\"friendly 2-4 sentence producer advice telling them what you'll do\","
            "\"summary\":\"short 4-6 word action badge\",\"mixWholeSong\":false,\"masterWithOzone\":false,"
            "\"openMelodyne\":false,\"plugins\":[],\"bus1Db\":-60,\"bus2Db\":-60,\"generateChords\":false,\"chordStyle\":\"worship\"}";

        juce::Component::SafePointer<AiAssistantView> safeThis (this);
        std::thread ([safeThis, apiKey, sysPrompt, offlineReply] ()
        {
            juce::String resp;
            auto* partObj = new juce::DynamicObject(); partObj->setProperty ("text", sysPrompt);
            juce::Array<juce::var> parts; parts.add (juce::var (partObj));
            auto* contObj = new juce::DynamicObject(); contObj->setProperty ("parts", parts);
            juce::Array<juce::var> contents; contents.add (juce::var (contObj));
            auto* rootObj = new juce::DynamicObject(); rootObj->setProperty ("contents", contents);

            const juce::URL url ("https://generativelanguage.googleapis.com/v1beta/models/gemini-3.5-flash-lite:generateContent");
            auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                            .withExtraHeaders ("Content-Type: application/json\r\nx-goog-api-key: " + apiKey + "\r\n")
                            .withConnectionTimeoutMs (12000);
            if (auto stream = url.withPOSTData (juce::JSON::toString (juce::var (rootObj))).createInputStream (opts))
                resp = stream->readEntireStreamAsString();

            juce::MessageManager::callAsync ([safeThis, resp, offlineReply] ()
            {
                if (safeThis == nullptr) return;
                safeThis->sendBtn.setEnabled (true);

                juce::String modelText;
                const auto parsed = juce::JSON::parse (resp);
                if (auto* r = parsed.getDynamicObject())
                    if (auto* cands = r->getProperty ("candidates").getArray(); cands && ! cands->isEmpty())
                        if (auto* c0 = cands->getFirst().getDynamicObject())
                            if (auto* ct = c0->getProperty ("content").getDynamicObject())
                                if (auto* ps = ct->getProperty ("parts").getArray(); ps && ! ps->isEmpty())
                                    if (auto* p0 = ps->getFirst().getDynamicObject())
                                        modelText = p0->getProperty ("text").toString();

                const int b0 = modelText.indexOfChar ('{');
                const int b1 = modelText.lastIndexOfChar ('}');
                if (b0 >= 0 && b1 > b0)
                {
                    const auto jv = juce::JSON::parse (modelText.substring (b0, b1 + 1));
                    if (auto* obj = jv.getDynamicObject())
                    {
                        const auto reply = obj->getProperty ("reply").toString().trim();
                        PendingAction act = safeThis->pendingAction;
                        act.valid = true;
                        const auto sum = obj->getProperty ("summary").toString().trim();
                        if (sum.isNotEmpty()) act.summaryLabel = sum;
                        if (static_cast<bool> (obj->getProperty ("mixWholeSong")))
                        {
                            act.runAutoGainStage = true; act.runMaskingEq = true; act.runStereoSpread = true;
                        }
                        if (static_cast<bool> (obj->getProperty ("masterWithOzone")))
                            act.openOzoneMaster = true;
                        if (static_cast<bool> (obj->getProperty ("openMelodyne")))
                            act.openMelodyne = true;
                        if (auto* parr = obj->getProperty ("plugins").getArray(); parr && ! parr->isEmpty())
                        {
                            act.trackPluginQueries.clear();
                            for (const auto& pv : *parr)
                                if (pv.toString().isNotEmpty()) act.trackPluginQueries.add (pv.toString());
                        }
                        if (obj->hasProperty ("bus1Db") && static_cast<double> (obj->getProperty ("bus1Db")) > -50.0)
                        {
                            act.setBus1 = true; act.bus1Db = juce::jlimit (-40.0, 0.0, static_cast<double> (obj->getProperty ("bus1Db")));
                            act.bus1Label = "VintageVerb"; act.bus1Needle = "ValhallaVintageVerb";
                        }
                        if (obj->hasProperty ("bus2Db") && static_cast<double> (obj->getProperty ("bus2Db")) > -50.0)
                        {
                            act.setBus2 = true; act.bus2Db = juce::jlimit (-40.0, 0.0, static_cast<double> (obj->getProperty ("bus2Db")));
                            act.bus2Label = "EchoBoy Jr"; act.bus2Needle = "EchoBoy Jr";
                        }
                        if (static_cast<bool> (obj->getProperty ("generateChords")))
                        {
                            act.generateChords = true;
                            act.chordStyle = obj->getProperty ("chordStyle").toString();
                        }

                        safeThis->pendingAction = act;
                        safeThis->applyBtn.setEnabled (act.valid);
                        safeThis->addChatMessage (false, reply.isNotEmpty() ? reply : offlineReply, "GEMINI 2.5");
                        safeThis->repaint();
                        return;
                    }
                }

                safeThis->applyBtn.setEnabled (safeThis->pendingAction.valid);
                safeThis->addChatMessage (false, offlineReply, "AI STUDIO");
                safeThis->repaint();
            });
        }).detach();
    }

    static double extractFirstNumber (const juce::String& text, double fallback)
    {
        juce::String num;
        bool seen = false;
        for (int i = 0; i < text.length(); ++i)
        {
            const auto ch = text[i];
            if (juce::CharacterFunctions::isDigit (ch) || (ch == '.' && seen)
                || (ch == '-' && ! seen && i + 1 < text.length() && juce::CharacterFunctions::isDigit (text[i + 1])))
            {
                num += ch;
                if (juce::CharacterFunctions::isDigit (ch)) seen = true;
            }
            else if (seen) break;
        }
        return seen ? num.getDoubleValue() : fallback;
    }

    int findTrackIndexByPrompt (const juce::String& prompt, int fallbackIdx) const
    {
        const auto low = prompt.toLowerCase();
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return -1;

        // 1. Track number match ("track 2", "track 3")
        const int tp = low.indexOf ("track ");
        if (tp >= 0)
        {
            const int n = static_cast<int> (extractFirstNumber (low.substring (tp + 6), -1.0));
            if (n >= 1 && n <= tracks.size())
                return n - 1;
        }

        // 2. Best multi-word match against real track names (so "Backing Vocal" beats "Lead Vocal" even if named "Backing Vocal 1"!)
        int bestIdx = -1;
        int bestScore = 0;
        for (int i = 0; i < tracks.size(); ++i)
        {
            const auto tn = tracks[i]->getName().toLowerCase();
            int score = 0;
            if (tn.length() >= 3 && low.contains (tn))
                score += 10;

            auto words = juce::StringArray::fromTokens (tn, " _-/", "");
            for (const auto& w : words)
            {
                if (w.length() >= 3 && low.contains (w))
                    score += 3;
            }
            if (score > bestScore)
            {
                bestScore = score;
                bestIdx = i;
            }
        }
        if (bestIdx >= 0)
            return bestIdx;

        // 3. Role keyword fallback
        static const std::pair<const char*, const char*> kAliases[] = {
            { "vocal", "vox" }, { "vox", "vocal" }, { "guitar", "gtr" }, { "gtr", "guitar" },
            { "piano", "key" }, { "keys", "piano" }, { "drum", "perc" }, { "bass", "sub" },
            { "pad", "synth" }, { "synth", "pad" }
        };
        for (const auto& [k1, k2] : kAliases)
        {
            if (low.contains (k1))
            {
                for (int i = 0; i < tracks.size(); ++i)
                {
                    const auto tn = tracks[i]->getName().toLowerCase();
                    if (tn.contains (k1) || tn.contains (k2))
                        return i;
                }
            }
        }
        return juce::jlimit (0, tracks.size() - 1, fallbackIdx);
    }

    juce::String buildConversationalPlan (const juce::String& prompt, PendingAction& act)
    {
        const auto p = prompt.toLowerCase();
        const juce::String style = styleBox.getText();
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int targetIdx = findTrackIndexByPrompt (prompt, selectedTrackIdx);
        act.targetTrackIndex = targetIdx;
        const juce::String trName = (targetIdx >= 0 && targetIdx < tracks.size())
                                        ? tracks[targetIdx]->getName() : getSelectedTrackName();

        // 0A. Track Timing Match / Groove Align ("match timing of backing vocal to lead vocal" / "align track 2 to track 1")
        if ((p.contains ("timing") || p.contains ("align") || p.contains ("sync"))
            && (p.contains ("match") || p.contains ("align") || p.contains ("tighten") || p.contains ("to ")))
        {
            int tgtI = targetIdx;
            int refI = -1;
            const int toPos = p.lastIndexOf (" to ");
            if (toPos > 0)
            {
                tgtI = findTrackIndexByPrompt (prompt.substring (0, toPos), selectedTrackIdx);
                refI = findTrackIndexByPrompt (prompt.substring (toPos + 4), 0);
            }
            if (refI < 0 || refI == tgtI)
                refI = (tgtI == 0 && tracks.size() > 1) ? 1 : 0;

            act.valid = true;
            act.targetTrackIndex = tgtI;
            act.runTimingMatch = true;
            act.timingRefTrackIdx = refI;
            const juce::String tgtName = (tgtI >= 0 && tgtI < tracks.size()) ? tracks[tgtI]->getName() : trName;
            const juce::String refName = (refI >= 0 && refI < tracks.size()) ? tracks[refI]->getName() : "Track 1";
            act.summaryLabel = "Match Timing: '" + tgtName + "' -> '" + refName + "' (Signalsmith Flex)";
            return "Got it! I'll detect transients on '" + refName + "' and '" + tgtName
                   + "', enable Signalsmith Flex Time, and lock '" + tgtName + "'s timing smoothly to '" + refName + "'.";
        }

        // 0B. 80s Funk Guitar / 80s Synth Strings Creative Tone Recipes!
        if (p.contains ("80s") && (p.contains ("funk") || p.contains ("guitar") || p.contains ("gtr")))
        {
            act.valid = true;
            act.eqState = RevampEqState::makeDefault();
            act.eqState.enabled = true;
            act.eqState.bands[0].enabled = true; act.eqState.bands[0].frequencyHz = 115.0; // Clean Funk HPF
            act.eqState.bands[2].enabled = true; act.eqState.bands[2].frequencyHz = 380.0;  act.eqState.bands[2].gainDb = -2.6;
            act.eqState.bands[4].enabled = true; act.eqState.bands[4].frequencyHz = 4200.0; act.eqState.bands[4].gainDb = 4.0;
            act.eqState.bands[5].enabled = true; act.eqState.bands[5].frequencyHz = 8500.0; act.eqState.bands[5].gainDb = 2.6;
            act.hasEq = true;
            act.trackPluginQueries = { "UADx 1176 FET", "FabFilter Pro-Q 4", "Chorus" };
            act.setBus1 = true; act.bus1Db = -13.0; act.bus1Label = "80s Plate"; act.bus1Needle = "ValhallaVintageVerb";
            act.setBus2 = true; act.bus2Db = -11.5; act.bus2Label = "Slap Delay"; act.bus2Needle = "H-Delay";
            act.summaryLabel = "80s Funk Guitar Chain on '" + trName + "' (Sparkle EQ + 1176 + Chorus + H-Delay)";
            return "Dialed in an 80s Funk Guitar chain on '" + trName + "': tight 115 Hz high-pass, scooped 380 Hz mids, "
                   "glassy +4 dB 4.2 kHz Nile Rodgers sparkle, snappy 1176 compression, stereo Chorus, and short slapback H-Delay!";
        }

        // 0C. Direct Audio Edits (Strip Silence / Reverse / Normalize / Fade In / Fade Out)
        if (p.contains ("strip silence") || p.contains ("trim silence") || p.contains ("remove silence"))
        {
            act.valid = true;
            act.runStripSilence = true;
            act.summaryLabel = "Strip Silence (-42 dBFS) on '" + trName + "'";
            return "Stripped leading and trailing silence (-42 dBFS) cleanly on '" + trName + "'.";
        }
        if (p.contains ("reverse"))
        {
            act.valid = true;
            act.runReverseAudio = true;
            act.summaryLabel = "Reverse Audio on '" + trName + "'";
            return "Reversed audio clip(s) on '" + trName + "' cleanly!";
        }
        if (p.contains ("normalize") || p.contains ("normalise"))
        {
            act.valid = true;
            act.runNormalizeAudio = true;
            act.summaryLabel = "Normalize Audio on '" + trName + "' to -1.0 dBFS";
            return "I'll normalize the audio clip(s) on '" + trName + "' cleanly to -1.0 dBFS peak.";
        }
        if (p.contains ("fade out") || p.contains ("fade in"))
        {
            act.valid = true;
            const double bars = juce::jlimit (0.25, 8.0, extractFirstNumber (p, 2.0));
            if (p.contains ("fade out")) { act.runFadeOut = true; act.fadeOutBars = bars; }
            if (p.contains ("fade in"))  { act.runFadeIn  = true; act.fadeInBars  = bars; }
            act.summaryLabel = juce::String (act.runFadeOut ? "Fade Out " : "Fade In ") + juce::String (bars, 1) + " bar(s) on '" + trName + "'";
            return "Added a smooth " + juce::String (bars, 1) + "-bar " + (act.runFadeOut ? "fade-out" : "fade-in") + " on '" + trName + "'.";
        }

        // 0D. Direct Mix Controls: Volume / Pan / Mute / Solo / Reverb / Delay Sends
        const bool isVolCmd = p.contains ("volume") || p.contains ("louder") || p.contains ("quieter")
                           || (p.contains ("turn ") && (p.contains ("up") || p.contains ("down")))
                           || p.contains ("db");
        const bool isPanCmd = p.contains ("pan ") || p.contains (" left") || p.contains (" right") || p.contains ("center");
        const bool isMuteSolo = p.contains ("mute") || p.contains ("solo");
        const bool isAddVerbDelay = (p.contains ("add ") || p.contains ("send ")) && (p.contains ("reverb") || p.contains ("delay") || p.contains ("verb"));

        if (isVolCmd || isPanCmd || isMuteSolo || isAddVerbDelay)
        {
            juce::StringArray acts;
            if (isVolCmd)
            {
                const bool down = p.contains ("down") || p.contains ("quieter") || p.contains ("lower") || p.contains ("reduce");
                const double val = extractFirstNumber (p, 2.5);
                if (p.contains ("set ") && p.contains (" to "))
                {
                    act.setVolExact = true;
                    act.volExactDb = static_cast<float> (juce::jlimit (-60.0, 6.0, val));
                    acts.add ("Volume -> " + juce::String (act.volExactDb, 1) + " dB");
                }
                else
                {
                    act.setVolDelta = true;
                    const double mag = (std::abs (val) > 0.05 && std::abs (val) <= 24.0) ? std::abs (val) : 2.5;
                    act.volDeltaDb = static_cast<float> (down ? -mag : mag);
                    acts.add ("Volume " + juce::String (act.volDeltaDb > 0 ? "+" : "") + juce::String (act.volDeltaDb, 1) + " dB");
                }
            }
            if (isPanCmd)
            {
                act.setPan = true;
                double pct = extractFirstNumber (p, 40.0);
                if (pct > 1.0) pct = juce::jlimit (0.0, 100.0, pct) / 100.0;
                if (p.contains ("center") || p.contains ("centre")) act.pan = 0.0;
                else if (p.contains ("left"))  act.pan = -juce::jlimit (0.1, 1.0, pct);
                else if (p.contains ("right")) act.pan =  juce::jlimit (0.1, 1.0, pct);
                acts.add ("Pan -> " + (std::abs (act.pan) < 0.02 ? juce::String ("Center")
                                                                 : ((act.pan < 0 ? "L" : "R") + juce::String (juce::roundToInt (std::abs (act.pan) * 100.0)))));
            }
            if (p.contains ("unmute"))      { act.setMute = true; act.muteVal = false; acts.add ("Unmuted"); }
            else if (p.contains ("mute"))   { act.setMute = true; act.muteVal = true;  acts.add ("Muted"); }
            if (p.contains ("unsolo"))      { act.setSolo = true; act.soloVal = false; acts.add ("Unsoloed"); }
            else if (p.contains ("solo"))   { act.setSolo = true; act.soloVal = true;  acts.add ("Soloed"); }

            if (isAddVerbDelay)
            {
                if (p.contains ("reverb") || p.contains ("verb"))
                {
                    act.setBus1 = true; act.bus1Db = -10.5; act.bus1Label = "Valhalla"; act.bus1Needle = "ValhallaVintageVerb";
                    acts.add ("+ Valhalla Reverb Send (-10.5 dB)");
                }
                if (p.contains ("delay"))
                {
                    act.setBus2 = true; act.bus2Db = -13.0; act.bus2Label = "H-Delay"; act.bus2Needle = "H-Delay";
                    acts.add ("+ H-Delay Send (-13.0 dB)");
                }
            }

            if (! acts.isEmpty())
            {
                act.valid = true;
                act.summaryLabel = trName + ": " + acts.joinIntoString (", ");
                return "Done! Updated '" + trName + "': " + acts.joinIntoString (", ") + ".";
            }
        }

        // 1. Melodyne / Vocal Pitch Editing
        if (p.contains ("melodyne") || p.contains ("tune") || p.contains ("pitch"))
        {
            act.valid = true;
            act.openMelodyne = true;
            act.summaryLabel = "Open Melodyne on " + trName + " (Slot 1)";
            return "Great call - Melodyne works best right at Slot 1 before EQ and compression so it tracks clean raw audio. "
                   "Click 'Apply to Session' and I'll insert & open Melodyne on " + trName + " for you (you can also click the Melodyne button next to Flex anytime!).";
        }

        // 2. Mastering with Ozone 12
        if (p.contains ("master") || p.contains ("ozone") || p.contains ("lufs") || p.contains ("loud"))
        {
            act.valid = true;
            act.openOzoneMaster = true;
            const bool hot = (analyzedMasterPeakDb > -3.0);
            act.runTrimHeadroom = hot;
            if (style.contains ("Warm") || p.contains ("warm") || p.contains ("analog"))
                act.masterPluginQueries.add ("Ozone 12 Vintage Tape");
            else if (style.contains ("Pop") || p.contains ("clarity") || p.contains ("punch"))
                act.masterPluginQueries.add ("Ozone 12 Stabilizer");
            act.summaryLabel = (hot ? "Trim -6 dB + " : "") + juce::String ("Launch ") + detectedOzoneName + " Master";

            const juce::String targetStr = style.contains ("Worship") ? "-11 LUFS (warm & dynamic)"
                                         : (style.contains ("Pop") || style.contains ("Rock") ? "-9 LUFS (punchy & modern)"
                                                                                              : "-14 LUFS (clean streaming)");
            return "For a " + style + " master, I recommend aiming for " + targetStr + " with -1.0 dBTP ceiling. "
                   "Your session is currently sitting around " + juce::String (analyzedMasterLufs, 1) + " LUFS (peak "
                   + juce::String (analyzedMasterPeakDb, 1) + " dBFS). Click 'Apply to Session' and I'll "
                   + (hot ? "trim your tracks for clean -6 dBFS headroom, " : "")
                   + "load & open " + detectedOzoneName + " on Stereo Out so you can run Ozone's Assistant and compare with loudness-matched A/B!";
        }

        // 3. Whole-Song Mixing & Balance
        if (p.contains ("whole") || p.contains ("song") || p.contains ("mix") || p.contains ("balance") || p.contains ("mud") || p.contains ("wider"))
        {
            act.valid = true;
            act.runAutoGainStage = true;
            act.runMaskingEq = true;
            act.runStereoSpread = true;
            act.summaryLabel = style + " Full Mix (Balance + EQ + Spread)";
            return "I scanned all " + juce::String (static_cast<int> (trackStats.size())) + " active tracks for a " + style + " mix:\n"
                   "- Gain-stage tracks so Stereo Out hits Ozone 12 cleanly around -6 dBFS\n"
                   "- Carve low-mid mud (250-320 Hz) and open a 3 kHz pocket so vocals/leads cut through\n"
                   "- Anchor drums, bass & lead vocal dead-center while spreading keys, guitars & pads nicely L/R\n"
                   "Click 'Apply to Session' to apply this mix pass (Undo is always ready!).";
        }

        // 4. Chord Progression Writer
        if (p.contains ("chord") || p.contains ("progression") || p.contains ("write") || p.contains ("midi"))
        {
            act.valid = true;
            act.generateChords = true;
            act.chordStyle = (p.contains ("neo") || p.contains ("soul") || p.contains ("lofi") || style.contains ("Lo-Fi")) ? "neosoul" : "worship";
            act.summaryLabel = "Write 8-bar " + act.chordStyle + " chords (" + songKeyName + ")";
            return "I've put together an 8-bar humanised " + act.chordStyle + " progression in " + songKeyName
                   + " with warm voice-led extensions and gentle piano roll-in timing. Click 'Apply to Session' to stamp it right onto " + trName + "!";
        }

        // 5. Track Polish / Sound Design using Luke's REAL installed plugins
        act.valid = true;
        act.eqState = RevampEqState::makeDefault();
        act.eqState.enabled = true;
        act.hasEq = true;

        const bool wantVocal = p.contains ("vocal") || p.contains ("vox") || trName.containsIgnoreCase ("vox") || trName.containsIgnoreCase ("vocal");
        const bool wantDrums = p.contains ("drum") || p.contains ("punch") || trName.containsIgnoreCase ("drum");
        const bool wantBass  = p.contains ("bass") || p.contains ("sub") || trName.containsIgnoreCase ("bass");
        const bool wantLofi  = p.contains ("lofi") || p.contains ("lo-fi") || p.contains ("intimate") || style.contains ("Lo-Fi");

        if (wantVocal)
        {
            act.trackPluginQueries = { "FabFilter Pro-Q 4", "UADx 1176 FET", "UADx LA-2A Tube" };
            act.eqState.bands[0].enabled = true; act.eqState.bands[0].frequencyHz = 95.0;
            act.eqState.bands[2].enabled = true; act.eqState.bands[2].frequencyHz = 280.0; act.eqState.bands[2].gainDb = -2.2;
            act.eqState.bands[4].enabled = true; act.eqState.bands[4].frequencyHz = 3400.0; act.eqState.bands[4].gainDb = 2.6;
            act.setBus1 = true; act.bus1Db = -10.5; act.bus1Label = "VintageVerb"; act.bus1Needle = "ValhallaVintageVerb";
            act.setBus2 = true; act.bus2Db = -15.0; act.bus2Label = "EchoBoy Jr";  act.bus2Needle = "EchoBoy Jr";
            act.summaryLabel = "Vocal Chain on " + trName + " (Pro-Q 4 + UADx + Verb)";
            return "For a studio " + style + " vocal on " + trName + ", I'll chain Pro-Q 4 -> UADx 1176 FET -> UADx LA-2A Tube, "
                   "clean up sub rumble at 95 Hz + add silky 3.4 kHz presence, and send to ValhallaVintageVerb & EchoBoy Jr. Hit 'Apply to Session'!";
        }
        if (wantDrums)
        {
            act.trackPluginQueries = { "FabFilter Pro-Q 4", "UADx API 2500", "Ozone 12 Impact" };
            act.eqState.bands[0].enabled = true; act.eqState.bands[0].frequencyHz = 36.0;
            act.eqState.bands[2].enabled = true; act.eqState.bands[2].frequencyHz = 300.0; act.eqState.bands[2].gainDb = -2.4;
            act.summaryLabel = "Drum Punch Chain on " + trName;
            return "To make " + trName + " punch cleanly, I'll load Pro-Q 4 -> UADx API 2500 -> Ozone 12 Impact and scoop boxiness around 300 Hz. Hit 'Apply to Session'!";
        }
        if (wantBass)
        {
            act.trackPluginQueries = { "FabFilter Pro-Q 4", "Ozone 12 Bass Control", "UADx LA-2A Tube" };
            act.eqState.bands[0].enabled = true; act.eqState.bands[0].frequencyHz = 32.0;
            act.setPan = true; act.pan = 0.0;
            act.summaryLabel = "Bass Control Chain on " + trName;
            return "For a tight, consistent low end on " + trName + ", I'll load Pro-Q 4 -> Ozone 12 Bass Control -> UADx LA-2A Tube and anchor it dead center. Hit 'Apply to Session'!";
        }

        // Default: Warm Keys / Piano / Pad / Guitar polish
        act.trackPluginQueries = { "FabFilter Pro-Q 4", wantLofi || p.contains ("warm") ? "Ozone 12 Vintage Tape" : "Ozone 12 Imager" };
        act.eqState.bands[0].enabled = true; act.eqState.bands[0].frequencyHz = 75.0;
        act.eqState.bands[1].enabled = true; act.eqState.bands[1].gainDb = 1.6;
        if (wantLofi) { act.eqState.bands[6].enabled = true; act.eqState.bands[6].frequencyHz = 5600.0; }
        else          { act.eqState.bands[5].enabled = true; act.eqState.bands[5].gainDb = 1.8; }
        act.setBus1 = true; act.bus1Db = -10.5; act.bus1Label = "VintageVerb"; act.bus1Needle = "ValhallaVintageVerb";
        act.summaryLabel = style + " Polish on " + trName;
        return "To give " + trName + " a lush " + style + " tone, I'll insert Pro-Q 4 + " + act.trackPluginQueries[1]
               + ", shape a warm EQ curve, and dial in a smooth Bus 1 ValhallaVintageVerb send. Click 'Apply to Session' to hear it!";
    }

    void applyPendingAction()
    {
        if (! pendingAction.valid) return;
        const auto act = pendingAction;
        auto allTracks = TrackSendsState::getMusicalTracks (edit);
        auto* t = (act.targetTrackIndex >= 0 && act.targetTrackIndex < allTracks.size())
                      ? allTracks[act.targetTrackIndex]
                      : getSelectedTrack();
        if (t != nullptr) saveUndoSnapshot (*t);

        if (act.runTrimHeadroom)
            applyPreOzoneHeadroomTrim();

        // Track Timing Match (Signalsmith Flex transient groove-align!)
        if (act.runTimingMatch && t != nullptr
            && act.timingRefTrackIdx >= 0 && act.timingRefTrackIdx < allTracks.size())
        {
            auto* refTr = allTracks[act.timingRefTrackIdx];
            te::WaveAudioClip* refWc = nullptr;
            te::WaveAudioClip* tgtWc = nullptr;
            for (auto* c : refTr->getClips()) if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) { refWc = w; break; }
            for (auto* c : t->getClips())     if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) { tgtWc = w; break; }
            if (refWc != nullptr && tgtWc != nullptr)
            {
                juce::String alignMsg;
                TabLogicFlexWarp::alignClipTimingToReference (*tgtWc, *refWc, formatMgr, 0.90, 0.140, &alignMsg);
                if (alignMsg.isNotEmpty()) notifyStatus (alignMsg);
            }
        }

        if (act.setVolDelta && t != nullptr)
            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, vp->getVolumeDb() + act.volDeltaDb));
        if (act.setVolExact && t != nullptr)
            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, act.volExactDb));
        if (act.setMute && t != nullptr) t->setMute (act.muteVal);
        if (act.setSolo && t != nullptr) t->setSolo (act.soloVal);

        if (act.runStripSilence && t != nullptr)
        {
            for (auto* c : t->getClips())
            {
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    const auto f = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile();
                    if (auto r = std::unique_ptr<juce::AudioFormatReader> (formatMgr.createReaderFor (f)))
                    {
                        const double sr2 = r->sampleRate > 8000.0 ? r->sampleRate : 44100.0;
                        const int totalS = static_cast<int> (juce::jmin<juce::int64> (r->lengthInSamples, static_cast<juce::int64> (sr2 * 120.0)));
                        const int hop = juce::jmax (128, static_cast<int> (sr2 * 0.01));
                        const float thresh = juce::Decibels::decibelsToGain (-42.0f);
                        juce::AudioBuffer<float> chunk (juce::jmin (2, static_cast<int> (r->numChannels)), hop);
                        int firstActive = -1, lastActive = -1;
                        for (int pos = 0; pos < totalS; pos += hop)
                        {
                            const int n = juce::jmin (hop, totalS - pos);
                            r->read (&chunk, 0, n, pos, true, chunk.getNumChannels() > 1);
                            float mag = 0.0f;
                            for (int ch = 0; ch < chunk.getNumChannels(); ++ch) mag = juce::jmax (mag, chunk.getMagnitude (ch, 0, n));
                            if (mag >= thresh)
                            {
                                if (firstActive < 0) firstActive = pos;
                                lastActive = pos + n;
                            }
                        }
                        if (firstActive >= 0 && lastActive > firstActive)
                        {
                            const double trimStartSec = juce::jmax (0.0, static_cast<double> (firstActive) / sr2 - 0.02);
                            const double newLenSec = juce::jmax (0.05, static_cast<double> (lastActive) / sr2 + 0.04 - trimStartSec);
                            wc->setStart (wc->getPosition().getStart() + te::TimeDuration::fromSeconds (trimStartSec), false, true);
                            wc->setOffset (wc->getPosition().getOffset() + te::TimeDuration::fromSeconds (trimStartSec));
                            wc->setLength (te::TimeDuration::fromSeconds (newLenSec), true);
                        }
                    }
                }
            }
        }

        if (act.runReverseAudio && t != nullptr)
        {
            for (auto* c : t->getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    wc->setIsReversed (! wc->getIsReversed());
        }

        if (act.runNormalizeAudio && t != nullptr)
        {
            for (auto* c : t->getClips())
            {
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    const auto f = wc->getCurrentSourceFile().existsAsFile() ? wc->getCurrentSourceFile() : wc->getOriginalFile();
                    if (auto r = std::unique_ptr<juce::AudioFormatReader> (formatMgr.createReaderFor (f)))
                    {
                        float pk = 0.0f;
                        const int n = static_cast<int> (juce::jmin<juce::int64> (r->lengthInSamples, 48000 * 60));
                        juce::AudioBuffer<float> buf (juce::jmin (2, static_cast<int> (r->numChannels)), 4096);
                        for (int pos = 0; pos < n; pos += 4096)
                        {
                            const int chunk = juce::jmin (4096, n - pos);
                            r->read (&buf, 0, chunk, pos, true, buf.getNumChannels() > 1);
                            for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                                pk = juce::jmax (pk, buf.getMagnitude (ch, 0, chunk));
                        }
                        if (pk > 0.0005f)
                            wc->setGainDB (juce::jlimit (-24.0f, 18.0f, -1.0f - juce::Decibels::gainToDecibels (pk)));
                    }
                }
            }
        }

        if ((act.runFadeOut || act.runFadeIn) && t != nullptr)
        {
            const double secPerBar = 4.0 * (60.0 / juce::jmax (20.0, edit.tempoSequence.getBpmAt ({})));
            for (auto* c : t->getClips())
            {
                const double maxF = c->getPosition().getLength().inSeconds() * 0.48;
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    if (act.runFadeIn)  wc->setFadeIn  (te::TimeDuration::fromSeconds (juce::jmin (maxF, act.fadeInBars * secPerBar)));
                    if (act.runFadeOut) wc->setFadeOut (te::TimeDuration::fromSeconds (juce::jmin (maxF, act.fadeOutBars * secPerBar)));
                }
                else if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                {
                    const double fi = act.runFadeIn  ? juce::jmin (maxF, act.fadeInBars * secPerBar)  : TabLogicMidiFades::getFadeInSec (*mc);
                    const double fo = act.runFadeOut ? juce::jmin (maxF, act.fadeOutBars * secPerBar) : TabLogicMidiFades::getFadeOutSec (*mc);
                    TabLogicMidiFades::applyFades (*mc, fi, fo, TabLogicMidiFades::getCurveType (*mc));
                }
            }
        }

        if (act.openMelodyne && t != nullptr)
        {
            juce::String err;
            TabLogicPluginSlots::openOrInsertMelodyne (edit, *t, true, &err);
        }

        if (act.runAutoGainStage)
        {
            for (auto* tr : TrackSendsState::getMusicalTracks (edit))
            {
                const auto role = inferTrackRole (*tr);
                float db = (role == "Vocal") ? -3.0f : (role == "Drums" ? -4.0f : (role == "Bass" ? -5.0f : (role == "Keys" ? -7.0f : -8.5f)));
                if (auto* vp = tr->getVolumePlugin()) vp->setVolumeDb (db);
            }
        }
        if (act.runMaskingEq)
        {
            for (auto* tr : TrackSendsState::getMusicalTracks (edit))
            {
                const auto role = inferTrackRole (*tr);
                auto eq = RevampEqState::loadFromTrack (*tr);
                eq.enabled = true;
                if (role == "Vocal") { eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 90.0; eq.bands[4].enabled = true; eq.bands[4].gainDb = 2.5; }
                else if (role == "Bass") { eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 32.0; eq.bands[2].enabled = true; eq.bands[2].gainDb = -2.0; }
                else { eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 100.0; eq.bands[2].enabled = true; eq.bands[2].gainDb = -2.4; }
                RevampEqState::saveToTrack (*tr, eq);
            }
        }
        if (act.runStereoSpread)
        {
            int si = 0;
            static const float kPans[6] = { -0.28f, 0.28f, -0.46f, 0.46f, -0.20f, 0.20f };
            for (auto* tr : TrackSendsState::getMusicalTracks (edit))
            {
                const auto role = inferTrackRole (*tr);
                const float p = (role == "Vocal" || role == "Bass" || role == "Drums") ? 0.0f : kPans[si++ % 6];
                if (auto* vp = tr->getVolumePlugin()) vp->setPan (p);
            }
        }

        for (const auto& mq : act.masterPluginQueries)
        {
            juce::PluginDescription d;
            if (TabLogicPluginSlots::findPluginByQuery (edit.engine, mq, false, d, true))
                TabLogicPluginSlots::loadMasterPluginIntoSlot (edit, d, nullptr, false, nullptr);
        }
        if (act.openOzoneMaster)
            insertOrOpenOzoneSuite();

        if (t != nullptr)
        {
            for (const auto& tq : act.trackPluginQueries)
            {
                juce::PluginDescription d;
                if (TabLogicPluginSlots::findPluginByQuery (edit.engine, tq, false, d, true))
                    TabLogicPluginSlots::loadPluginIntoSlot (edit, *t, d, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, false, nullptr);
            }
            if (act.hasEq)
                RevampEqState::saveToTrack (*t, act.eqState);
            if (act.setBus1 || act.setBus2)
            {
                auto sends = TrackSendsState::loadFromTrack (*t);
                if (act.setBus1)
                {
                    if (act.bus1Needle.isNotEmpty()) TrackSendsState::ensureAuxBusWithPreset (edit, 0, act.bus1Label, act.bus1Needle);
                    sends.slots[0] = { 0, act.bus1Label.isNotEmpty() ? act.bus1Label : "Bus 1", act.bus1Db, true };
                }
                if (act.setBus2)
                {
                    if (act.bus2Needle.isNotEmpty()) TrackSendsState::ensureAuxBusWithPreset (edit, 1, act.bus2Label, act.bus2Needle);
                    sends.slots[1] = { 1, act.bus2Label.isNotEmpty() ? act.bus2Label : "Bus 2", act.bus2Db, true };
                }
                TrackSendsState::saveToTrack (*t, sends);
            }
            if (act.setPan)
                if (auto* vp = t->getVolumePlugin()) vp->setPan (static_cast<float> (act.pan));
            if (act.generateChords)
                stampChords (*t, act.chordStyle);
        }

        pendingAction.valid = false;
        applyBtn.setEnabled (false);
        updateStatusUi();
        if (onMixChanged) onMixChanged();
        addChatMessage (false, "Applied: " + act.summaryLabel + "! Have a listen - tell me if you want it brighter, warmer, wider, or click Undo AI anytime.", "DONE");
        notifyStatus ("Applied AI action: " + act.summaryLabel);
        repaint();
    }

    void stampChords (te::AudioTrack& track, const juce::String& style)
    {
        static const char* kN[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        int rootPc = 7;
        for (int i = 0; i < 12; ++i)
            if (songKeyName.startsWithIgnoreCase (kN[i])) rootPc = i;
        const bool isMin = songKeyName.containsIgnoreCase ("minor");
        const int baseRoot = 48 + rootPc;

        const double startSec = juce::jmax (0.0, edit.getTransport().getPosition().inSeconds());
        const double bpm = edit.tempoSequence.getBpmAt (te::TimePosition::fromSeconds (startSec));
        auto clip = track.insertMIDIClip ("AI " + style + " (" + songKeyName + ")",
            te::TimeRange (te::TimePosition::fromSeconds (startSec), te::TimePosition::fromSeconds (startSec + 32.0 * (60.0 / bpm))), nullptr);
        if (clip == nullptr) return;

        auto& seq = clip->getSequence();
        const std::array<std::vector<int>, 4> prog = isMin
            ? std::array<std::vector<int>, 4> {{ { 0,7,12,15,19,22 }, { -4,3,8,12,15 }, { -2,5,10,14,17 }, { -5,2,7,10,14 } }}
            : (style == "neosoul"
                ? std::array<std::vector<int>, 4> {{ { 2,9,12,16,19 }, { 7,11,14,17,21 }, { 0,7,11,14,16 }, { 9,12,16,19,23 } }}
                : std::array<std::vector<int>, 4> {{ { 0,7,12,14,16 }, { 7,11,14,19 },   { 9,12,16,19 },   { 5,12,14,17,21 } }});

        for (int bar = 0; bar < 8; ++bar)
        {
            const auto& v = prog[static_cast<size_t> (bar % 4)];
            for (size_t ni = 0; ni < v.size(); ++ni)
            {
                const int pitch = juce::jlimit (36, 84, baseRoot + v[ni]);
                const double strum = static_cast<double> (ni) * 0.035;
                const int vel = juce::jlimit (64, 108, 84 + static_cast<int> ((static_cast<size_t> (bar) + ni) % 3) * 6);
                seq.addNote (pitch, te::BeatPosition::fromBeats (static_cast<double> (bar) * 4.0 + strum),
                             te::BeatDuration::fromBeats (3.85 - strum), vel, 0, nullptr);
            }
        }
    }

    void saveUndoSnapshot (te::AudioTrack& t)
    {
        lastUndoTrackIdx = TrackSendsState::getMusicalTracks (edit).indexOf (&t);
        lastUndoXml = TabLogicChannelStripPresets::captureTrackToXml (t, t.getName(), "Undo");
        undoBtn.setEnabled (lastUndoXml != nullptr);
    }

    void undoLastAiChange()
    {
        if (lastUndoXml == nullptr || lastUndoTrackIdx < 0) return;
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (lastUndoTrackIdx < tracks.size())
        {
            TabLogicChannelStripPresets::applyXmlToTrack (edit, *tracks[lastUndoTrackIdx], *lastUndoXml, nullptr);
            lastUndoXml.reset();
            undoBtn.setEnabled (false);
            if (onMixChanged) onMixChanged();
            addChatMessage (false, "Reverted the last AI change on " + tracks[lastUndoTrackIdx]->getName() + ".", "UNDO");
        }
    }

    static juce::File getAiConfigFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("ai_config.json");
    }

    static juce::String loadGeminiApiKey()
    {
        const auto env = juce::SystemStats::getEnvironmentVariable ("GEMINI_API_KEY", "").trim();
        if (env.isNotEmpty()) return env;
        const auto f = getAiConfigFile();
        if (f.existsAsFile())
            if (auto* obj = juce::JSON::parse (f.loadFileAsString()).getDynamicObject())
                return obj->getProperty ("geminiApiKey").toString().trim();
        return {};
    }

    void showApiKeyDialog()
    {
        juce::Component::SafePointer<AiAssistantView> safeThis (this);
        auto* aw = new juce::AlertWindow ("Gemini Studio AI Key (Optional)",
                                          "Paste a Gemini API key for live Gemini 2.5 Flash mixing & sound design chat.\n"
                                          "Leave empty to use the built-in Offline Studio AI.",
                                          juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("key", loadGeminiApiKey(), "GEMINI_API_KEY:");
        aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, safeThis] (int res)
        {
            if (res == 1 && safeThis != nullptr)
            {
                auto* obj = new juce::DynamicObject();
                obj->setProperty ("geminiApiKey", aw->getTextEditorContents ("key").trim());
                getAiConfigFile().replaceWithText (juce::JSON::toString (juce::var (obj), true));
                safeThis->updateStatusUi();
                safeThis->repaint();
            }
            delete aw;
        }), false);
    }

    void timerCallback() override
    {
        if (masterMeasurer != nullptr)
        {
            const float cur = juce::jmax (masterMeterClient.getAndClearAudioLevel (0).dB,
                                          masterMeterClient.getAndClearAudioLevel (1).dB);
            livePeakHoldDb = juce::jlimit (-60.0f, 6.0f, juce::jmax (cur, livePeakHoldDb - 0.8f));
            if (isShowing()) repaint (ozoneCardBounds);
        }
    }

    te::AudioTrack* getSelectedTrack() const
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return nullptr;
        return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
    }

    juce::String getSelectedTrackName() const
    {
        if (auto* t = getSelectedTrack()) return t->getName();
        return "Track 1";
    }

    void notifyStatus (const juce::String& msg) { if (onStatusMessage) onStatusMessage (msg); }

    te::Edit& edit;
    juce::AudioFormatManager formatMgr;
    te::LevelMeasurer* masterMeasurer = nullptr;
    te::LevelMeasurer::Client masterMeterClient;
    int selectedTrackIdx = 0;
    juce::String songKeyName = "G major";
    juce::String detectedOzoneName = "Ozone 12";

    // Left Quick-Rail
    juce::ComboBox styleBox;
    juce::TextButton ozoneBtn { "Master w/ Ozone 12" };
    juce::TextButton ozoneAbBtn { "A/B Compare" };
    juce::TextButton trimBtn { "Trim -6 dB" };
    std::array<juce::TextButton, 5> starterBtns;
    juce::TextButton undoBtn { "Undo AI" };
    juce::TextButton apiKeyBtn { "Gemini Key" };
    juce::Rectangle<int> leftRailBounds, ozoneCardBounds;
    int quickStartLabelY = 120;

    // Right Producer Chat
    juce::Viewport chatViewport;
    ChatFeedComponent chatFeed;
    std::vector<ChatMessage> chatMessages;
    juce::TextButton applyBtn { "Apply to Session" };
    StudioMicIconButton micBtn;
    ProsodyVoiceInput voiceInput;
    juce::TextEditor chatInput;
    juce::TextButton sendBtn { "Send" };
    juce::Rectangle<int> chatAreaBounds, actionBarBounds;

    PendingAction pendingAction;
    bool hasRunAnalysis = false;
    double analyzedMasterLufs = -16.0;
    double analyzedMasterPeakDb = -60.0;
    float livePeakHoldDb = -60.0f;
    bool abGainCompApplied = false;
    float abSavedMasterDb = 0.0f;
    std::vector<TrackSpectralStats> trackStats;
    std::unique_ptr<juce::XmlElement> lastUndoXml;
    int lastUndoTrackIdx = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AiAssistantView)
};

/**
 * Compact Floating Voice + Text Quick Copilot Bar for Prosody Studio (toggle with Cmd+/ or footer AI Mic pill!):
 *  - Speak or type any mix/edit command without leaving the Timeline ("Turn vocals up 2 dB",
 *    "Make guitar sound 80s funk", "Match timing of backing vocal to lead vocal", "Add Valhalla reverb").
 *  - Executes immediately via AiAssistantView::executeQuickPrompt() with 1-click Undo AI!
 */
class StudioQuickCopilotBar : public juce::Component
{
public:
    StudioQuickCopilotBar()
    {
        titleLabel.setText ("PROSODY STUDIO AI COPILOT  (VOICE OR TYPE)", juce::dontSendNotification);
        titleLabel.setFont (TabLogicTheme::uiFont (10.0f, true));
        titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        addAndMakeVisible (titleLabel);

        statusLabel.setText ("Try: \"Turn vocals up 2 dB\", \"Make guitar sound 80s funk\", \"Match timing of track 2 to track 1\", \"Add Valhalla reverb\"",
                             juce::dontSendNotification);
        statusLabel.setFont (TabLogicTheme::uiFont (9.6f, false));
        statusLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
        addAndMakeVisible (statusLabel);

        micBtn.setTooltip ("Tap to speak a Studio command (macOS Speech Recognition)");
        micBtn.onClick = [this]
        {
            if (voiceInput.isListening()) voiceInput.stopListening();
            else                          voiceInput.startListening();
        };
        addAndMakeVisible (micBtn);

        input.setTextToShowWhenEmpty ("Speak or type a Studio command (Enter to run immediately)...",
                                      TabLogicTheme::kMutedCream.withAlpha (0.55f));
        input.setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg.darker (0.28f));
        input.setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
        input.setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kWalnutEdge);
        input.setColour (juce::TextEditor::focusedOutlineColourId, TabLogicTheme::kAmberTape);
        input.onReturnKey = [this] { submit(); };
        addAndMakeVisible (input);

        runBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent);
        runBtn.onClick = [this] { submit(); };
        addAndMakeVisible (runBtn);

        undoBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        undoBtn.onClick = [this] { if (onUndoRequested) onUndoRequested(); };
        addAndMakeVisible (undoBtn);

        closeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        closeBtn.onClick = [this]
        {
            voiceInput.stopListening();
            setVisible (false);
        };
        addAndMakeVisible (closeBtn);

        voiceInput.onPartialTranscript = [this] (const juce::String& txt)
        {
            input.setText (txt, false);
            statusLabel.setText ("Listening: \"" + txt + "\"", juce::dontSendNotification);
        };
        voiceInput.onFinalTranscript = [this] (const juce::String& txt)
        {
            input.setText (txt, false);
            submit();
        };
        voiceInput.onStateChanged = [this] (bool listening, const juce::String& msg)
        {
            micBtn.setListening (listening);
            if (msg.isNotEmpty()) statusLabel.setText (msg, juce::dontSendNotification);
            repaint();
        };
    }

    ~StudioQuickCopilotBar() override { voiceInput.stopListening(); }

    void openAndFocus()
    {
        setVisible (true);
        toFront (true);
        input.grabKeyboardFocus();
    }

    void setReply (const juce::String& txt) { statusLabel.setText (txt, juce::dontSendNotification); repaint(); }

    std::function<juce::String (const juce::String&)> onExecutePrompt;
    std::function<void ()> onUndoRequested;

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (TabLogicTheme::kHeaderBg.darker (0.20f).withAlpha (0.97f));
        g.fillRoundedRectangle (b, 10.0f);
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
        g.drawRoundedRectangle (b.reduced (0.8f), 10.0f, 1.4f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (12, 8);
        auto top = b.removeFromTop (18);
        closeBtn.setBounds (top.removeFromRight (24));
        top.removeFromRight (6);
        undoBtn.setBounds  (top.removeFromRight (66));
        top.removeFromRight (8);
        titleLabel.setBounds (top);

        b.removeFromTop (5);
        auto row = b.removeFromTop (28);
        micBtn.setBounds (row.removeFromLeft (38));
        row.removeFromLeft (6);
        runBtn.setBounds (row.removeFromRight (62));
        row.removeFromRight (6);
        input.setBounds (row);

        b.removeFromTop (5);
        statusLabel.setBounds (b);
    }

private:
    void submit()
    {
        const auto txt = input.getText().trim();
        if (txt.isEmpty()) return;
        if (voiceInput.isListening()) voiceInput.stopListening();
        if (onExecutePrompt)
        {
            const auto reply = onExecutePrompt (txt);
            if (reply.isNotEmpty()) statusLabel.setText (reply, juce::dontSendNotification);
        }
        input.clear();
    }

    ProsodyVoiceInput voiceInput;
    juce::Label titleLabel, statusLabel;
    StudioMicIconButton micBtn;
    juce::TextButton runBtn { "Run" }, undoBtn { "Undo AI" }, closeBtn { "X" };
    juce::TextEditor input;
};
