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
#include "JarvisStudioAgent.h"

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
 * Animated Holographic Blue J.A.R.V.I.S. Arc-Reactor Orb:
 *  - Calm breathing cyan-blue core when idle (click to toggle Floating Jarvis Copilot / AI Studio)
 *  - Bright spinning concentric holographic arc rings + pulse aura when Jarvis is active or listening!
 */
class ProsodyJarvisOrb : public juce::Component,
                         public juce::SettableTooltipClient,
                         private juce::Timer
{
public:
    ProsodyJarvisOrb()
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("J.A.R.V.I.S. AI Copilot Orb — Click to open/close Jarvis (glows & spins when active)");
        startTimerHz (24);
    }

    ~ProsodyJarvisOrb() override { stopTimer(); }

    void setActive (bool isActive, const juce::String& statusTip = {})
    {
        active = isActive;
        if (statusTip.isNotEmpty())
            setTooltip ("J.A.R.V.I.S. ACTIVE: " + statusTip);
        else
            setTooltip (active ? "J.A.R.V.I.S. ACTIVE — Click to view live steps"
                               : "J.A.R.V.I.S. AI Copilot — Click to open Voice & Text Copilot (Cmd+/)");
        repaint();
    }

    bool isActive() const noexcept { return active; }
    std::function<void ()> onClick;

    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hovered = false; repaint(); }
    void mouseUp    (const juce::MouseEvent& e) override
    {
        if (getLocalBounds().contains (e.getPosition()) && onClick)
            onClick();
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const float cx = b.getCentreX();
        const float cy = b.getCentreY();
        const float r  = juce::jmin (b.getWidth(), b.getHeight()) * 0.44f;

        const float breathe = 0.5f + 0.5f * std::sin (phase * (active ? 3.2f : 1.1f));
        const juce::Colour coreCyan (0xff4ce8ff);
        const juce::Colour midBlue  (0xff1496f5);
        const juce::Colour deepBlue (0xff0b3a66);

        // Outer holographic aura
        const float haloAlpha = active ? (0.36f + 0.28f * breathe) : (hovered ? 0.28f : (0.14f + 0.08f * breathe));
        juce::ColourGradient halo (coreCyan.withAlpha (haloAlpha), cx, cy,
                                   midBlue.withAlpha (0.0f), cx + r * 1.25f, cy, true);
        g.setGradientFill (halo);
        g.fillEllipse (cx - r * 1.25f, cy - r * 1.25f, r * 2.5f, r * 2.5f);

        // Dark recessed orb housing
        g.setColour (deepBlue.darker (0.45f));
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);

        // Outer rotating arc segments
        const float outerR = r * 0.90f;
        const float a1 = phase * (active ? 2.4f : 0.45f);
        g.setColour (coreCyan.withAlpha (active ? 0.92f : (hovered ? 0.72f : 0.45f)));
        for (int k = 0; k < 3; ++k)
        {
            const float startA = a1 + static_cast<float> (k) * (juce::MathConstants<float>::twoPi / 3.0f);
            juce::Path arc;
            arc.addCentredArc (cx, cy, outerR, outerR, 0.0f, startA, startA + 1.25f, true);
            g.strokePath (arc, juce::PathStrokeType (active ? 1.8f : 1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Counter-rotating inner ring
        const float innerR = r * 0.62f;
        const float a2 = -phase * (active ? 3.4f : 0.7f);
        g.setColour (midBlue.brighter (0.35f).withAlpha (active ? 0.95f : 0.55f));
        for (int k = 0; k < 2; ++k)
        {
            const float startA = a2 + static_cast<float> (k) * juce::MathConstants<float>::pi;
            juce::Path arc;
            arc.addCentredArc (cx, cy, innerR, innerR, 0.0f, startA, startA + 1.8f, true);
            g.strokePath (arc, juce::PathStrokeType (active ? 1.5f : 1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Glowing Arc-Reactor core
        const float coreR = r * (active ? (0.36f + 0.08f * breathe) : (0.28f + 0.04f * breathe));
        juce::ColourGradient cg (juce::Colours::white.withAlpha (active ? 0.98f : 0.80f), cx, cy,
                                 coreCyan.withAlpha (active ? 0.92f : 0.55f), cx + coreR, cy, true);
        g.setGradientFill (cg);
        g.fillEllipse (cx - coreR, cy - coreR, coreR * 2.0f, coreR * 2.0f);
    }

private:
    void timerCallback() override
    {
        phase += active ? 0.14f : 0.05f;
        if (phase > 628.0f) phase -= 628.0f;
        repaint();
    }

    bool active = false;
    bool hovered = false;
    float phase = 0.0f;
};

/** Clean vector microphone icon button for Studio AI & Jarvis Voice input. */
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
        g.setColour (listening ? juce::Colours::white.withAlpha (0.85f) : TabLogicTheme::kAmberTape.withAlpha (0.45f));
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

/**
 * Clean, Simplified Prosody AI Studio Menu:
 *  - 3 Focused Modes in a crisp top bar: [ Auto Mix ]  [ Auto Master ]  [ Jarvis ]
 *  - Auto Mix: 1-click full-song Auto Mix, multi-track Gain Staging, and quick track polish
 *  - Auto Master: 1-click Ozone 12 mastering with -6 dBFS headroom prep & loudness-matched A/B
 *  - Jarvis (Hands-Free AI Agent): natural-language multi-step studio engineer with
 *      - Background Mode (runs silently off the UI thread so you can keep editing!)
 *      - Watch Live Mode (visibly steps through tracks & smoothly glides faders live!)
 *      - Hands-Free Toggle (voice/text runs automatically without extra clicks)
 *      - 1-Click Undo All across every track & vocal clip Jarvis touched
 */
class AiAssistantView : public juce::Component,
                        private juce::Timer
{
public:
    enum class AiTab { AutoMix, AutoMaster, Jarvis };

    struct ChatMessage
    {
        bool isUser = false;
        juce::String text;
        juce::String badge;
    };

    explicit AiAssistantView (te::Edit& editToUse)
        : edit (editToUse), jarvis (editToUse)
    {
        formatMgr.registerBasicFormats();

        // Top Strip: 3 Simple Mode Pills (Auto Mix | Auto Master | Jarvis)
        auto setupTabBtn = [this] (juce::TextButton& b, AiTab t, const char* tip)
        {
            b.setTooltip (tip);
            b.onClick = [this, t] { setActiveTab (t); };
            addAndMakeVisible (b);
        };
        setupTabBtn (tabAutoMixBtn,    AiTab::AutoMix,    "1-Click Auto Mix, Gain Staging & Quick Track Polish");
        setupTabBtn (tabAutoMasterBtn, AiTab::AutoMaster, "1-Click Auto Master with Ozone 12, Headroom & A/B Compare");
        setupTabBtn (tabJarvisBtn,     AiTab::Jarvis,     "Jarvis Hands-Free Studio Agent: multi-step voice/text editing in Background or Watch Live");

        // Top-Right Compact Controls: Genre Preset + Undo + Gemini API Key
        styleBox.addItem ("Modern Worship / Anthem", 1);
        styleBox.addItem ("CCM Pop / Radio",         2);
        styleBox.addItem ("Acoustic / Folk / Piano", 3);
        styleBox.addItem ("Indie / Alt Rock",        4);
        styleBox.addItem ("Pop / Top 40",            5);
        styleBox.addItem ("Hip-Hop / R&B",           6);
        styleBox.addItem ("Cinematic / Ambient",     7);
        styleBox.addItem ("Church Live / Broadcast", 8);
        styleBox.setSelectedId (1, juce::dontSendNotification);
        styleBox.setTooltip ("Choose target Genre Preset for Auto Mix, Auto Master & Jarvis");
        styleBox.onChange = [this] { repaint(); };
        addAndMakeVisible (styleBox);

        undoBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        undoBtn.setEnabled (false);
        undoBtn.setTooltip ("Undo the last Auto Mix, Auto Master, or Jarvis job across all tracks");
        undoBtn.onClick = [this] { undoLastAiChange(); };
        addAndMakeVisible (undoBtn);

        apiKeyBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        apiKeyBtn.setTooltip ("Optional: add Gemini API key for live cloud AI planning");
        apiKeyBtn.onClick = [this] { showApiKeyDialog(); };
        addAndMakeVisible (apiKeyBtn);

        // =====================================================================
        // TAB 1: AUTO MIX CONTROLS (Clean, Focused 2-Card Layout)
        // =====================================================================
        autoMixRunBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop.darker (0.15f));
        autoMixRunBtn.onClick = [this] { runJarvisPrompt ("Auto mix the whole song", true); };
        addChildComponent (autoMixRunBtn);

        autoGainOnlyBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        autoGainOnlyBtn.onClick = [this] { runJarvisPrompt ("Sort the gain on all tracks", true); };
        addChildComponent (autoGainOnlyBtn);

        diagnoseMixBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2c5d70));
        diagnoseMixBtn.setTooltip ("Scan all stems for clipping, 280 Hz mud clashes, vocal masking & vocal pitch drift, then build a 1-click fix plan");
        diagnoseMixBtn.onClick = [this] { startMixDiagnosis(); };
        addChildComponent (diagnoseMixBtn);

        quickPolishBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        quickPolishBtn.onClick = [this] { runJarvisPrompt ("Polish selected track", true); };
        addChildComponent (quickPolishBtn);

        quickTuneBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff674194));
        quickTuneBtn.onClick = [this] { runJarvisPrompt ("Tune selected vocal 90% on key", true); };
        addChildComponent (quickTuneBtn);

        quickAlignBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        quickAlignBtn.onClick = [this] { runJarvisPrompt ("Match timing of selected track to track 1", true); };
        addChildComponent (quickAlignBtn);

        // =====================================================================
        // TAB 2: AUTO MASTER CONTROLS (Clean Ozone 12 + Headroom + A/B)
        // =====================================================================
        ozoneBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        ozoneBtn.onClick = [this] { insertOrOpenOzoneSuite(); };
        addChildComponent (ozoneBtn);

        ozoneAbBtn.setClickingTogglesState (true);
        ozoneAbBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        ozoneAbBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.2f));
        ozoneAbBtn.setTooltip ("Loudness-matched A/B compare of Ozone 12 on Stereo Out");
        ozoneAbBtn.onClick = [this] { toggleOzoneAbBypass(); };
        addChildComponent (ozoneAbBtn);

        trimBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        trimBtn.setTooltip ("Trim all tracks so Stereo Out feeds Ozone cleanly around -6 dBFS");
        trimBtn.onClick = [this] { applyPreOzoneHeadroomTrim(); };
        addChildComponent (trimBtn);

        openMetersBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        openMetersBtn.onClick = [this] { if (onOpenMasteringMeters) onOpenMasteringMeters(); };
        addChildComponent (openMetersBtn);

        matchRefBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        matchRefBtn.setTooltip ("Pick any commercial reference track (WAV/MP3/AIFF/M4A) and match its 5-band spectral tone & loudness!");
        matchRefBtn.onClick = [this] { pickAndMatchReferenceTrack(); };
        addChildComponent (matchRefBtn);

        // =====================================================================
        // TAB 3: JARVIS HANDS-FREE AGENT CONTROLS
        // =====================================================================
        modeBgBtn.setTooltip ("Run Jarvis silently in the background so you can keep editing uninterrupted");
        modeBgBtn.onClick = [this] { setJarvisMode (JarvisStudioAgent::ExecutionMode::Background); };
        addAndMakeVisible (modeBgBtn);

        modeWatchBtn.setTooltip ("Watch Jarvis work live: focuses tracks, glides faders & narrates every step");
        modeWatchBtn.onClick = [this] { setJarvisMode (JarvisStudioAgent::ExecutionMode::WatchLive); };
        addAndMakeVisible (modeWatchBtn);

        handsFreeBtn.setClickingTogglesState (true);
        handsFreeBtn.setToggleState (true, juce::dontSendNotification);
        handsFreeBtn.setTooltip ("Hands-Free ON: voice & typed commands execute immediately without asking for confirmation");
        handsFreeBtn.onClick = [this] { updateModeButtonStyles(); repaint(); };
        addAndMakeVisible (handsFreeBtn);

        stopJarvisBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.15f));
        stopJarvisBtn.setEnabled (false);
        stopJarvisBtn.onClick = [this]
        {
            jarvis.cancel();
            stopJarvisBtn.setEnabled (false);
            notifyStatus ("Jarvis stopped.");
            if (onJarvisProgress) onJarvisProgress ({}, false, false);
            repaint();
        };
        addAndMakeVisible (stopJarvisBtn);

        static const char* kJarvisPresets[3] = {
            "Diagnose my mix",
            "Tune vocal 90% on key",
            "Tune vocal 90% & sort 3 tracks"
        };
        for (int i = 0; i < 3; ++i)
        {
            auto& b = jarvisPresetBtns[static_cast<size_t> (i)];
            b.setButtonText (kJarvisPresets[i]);
            b.setColour (juce::TextButton::buttonColourId, i == 0 ? juce::Colour (0xff204c5e) : TabLogicTheme::kPanelDark);
            b.onClick = [this, i, q = juce::String (kJarvisPresets[i])]
            {
                if (i == 0) startMixDiagnosis();
                else        handleJarvisPromptInput (q);
            };
            addAndMakeVisible (b);
        }

        // Right Chat Feed + Action Bar + Input Row
        chatViewport.setViewedComponent (&chatFeed, false);
        chatViewport.setScrollBarsShown (true, false);
        addAndMakeVisible (chatViewport);

        applyBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop.darker (0.18f));
        applyBtn.setEnabled (false);
        applyBtn.onClick = [this] { launchPendingPlan(); };
        addAndMakeVisible (applyBtn);

        chatInput.setMultiLine (false);
        chatInput.setFont (TabLogicTheme::uiFont (11.8f, false));
        chatInput.setTextToShowWhenEmpty (
            "Tell Jarvis what to do... e.g. 'Tune vocal 90% on key, sort the gain on these 3 tracks'",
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
                handleJarvisPromptInput (txt);
            }
        };
        addAndMakeVisible (chatInput);

        micBtn.setTooltip ("Tap to speak to Jarvis (Hands-Free voice recognition)");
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
                handleJarvisPromptInput (txt.trim());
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
                handleJarvisPromptInput (txt);
            }
        };
        addAndMakeVisible (sendBtn);

        // Wire Jarvis Studio Agent callbacks
        jarvis.onPlanUpdated = [this] (const JarvisStudioAgent::Plan& plan, int stepIdx, bool isRunning, JarvisStudioAgent::ExecutionMode mode)
        {
            stopJarvisBtn.setEnabled (isRunning);
            undoBtn.setEnabled (jarvis.canUndo());
            if (onJarvisProgress)
            {
                juce::String label;
                if (isRunning && stepIdx >= 0 && stepIdx < static_cast<int> (plan.steps.size()))
                {
                    label = juce::String (mode == JarvisStudioAgent::ExecutionMode::Background ? "Jarvis [BG] " : "Jarvis [LIVE] ")
                          + juce::String (stepIdx + 1) + "/" + juce::String (static_cast<int> (plan.steps.size()))
                          + ": " + plan.steps[static_cast<size_t> (stepIdx)].title;
                }
                else if (! isRunning && plan.isValid())
                {
                    label = "Jarvis Done (" + juce::String (static_cast<int> (plan.steps.size())) + " steps)";
                }
                onJarvisProgress (label, isRunning, mode == JarvisStudioAgent::ExecutionMode::Background);
            }
            repaint();
        };
        jarvis.onWatchFocusTrack = [this] (int trackIdx, const juce::String& paneHint)
        {
            if (onWatchFocusTrack) onWatchFocusTrack (trackIdx, paneHint);
        };
        jarvis.onMixChanged = [this]
        {
            updateStatusUi();
            if (onMixChanged) onMixChanged();
        };
        jarvis.onStatusMessage = [this] (const juce::String& msg) { notifyStatus (msg); };
        jarvis.onFinishedSummary = [this] (const juce::String& summary)
        {
            undoBtn.setEnabled (jarvis.canUndo());
            addChatMessage (false, summary, "JARVIS DONE");
            repaint();
        };

        if (auto* lm = edit.getMasterPluginList().findFirstPluginOfType<te::LevelMeterPlugin>())
        {
            masterMeasurer = &lm->measurer;
            masterMeasurer->addClient (masterMeterClient);
        }

        addChatMessage (false,
            "Jarvis is ready. Pick Background (keep editing while I work) or Watch Live (see faders & tuning happen step by step), "
            "then tap the mic or type multi-step requests like 'Tune vocal 90% on key, sort the gain on these 3 tracks'.",
            "JARVIS");

        setActiveTab (AiTab::Jarvis);
        setJarvisMode (JarvisStudioAgent::ExecutionMode::Background);
        updateStatusUi();
        startTimerHz (10);
    }

    ~AiAssistantView() override
    {
        voiceInput.stopListening();
        jarvis.cancel();
        stopTimer();
        if (masterMeasurer != nullptr)
            masterMeasurer->removeClient (masterMeterClient);
    }

    // =========================================================================
    // PUBLIC API (Used by MainComponent, Cmd+/ Quick Bar & SelfTest!)
    // =========================================================================
    void setActiveTab (AiTab tab)
    {
        activeTab = tab;
        const bool isMix    = (tab == AiTab::AutoMix);
        const bool isMaster = (tab == AiTab::AutoMaster);
        const bool isJarvis = (tab == AiTab::Jarvis);

        autoMixRunBtn.setVisible (isMix);
        autoGainOnlyBtn.setVisible (isMix);
        diagnoseMixBtn.setVisible (isMix);
        quickPolishBtn.setVisible (isMix);
        quickTuneBtn.setVisible (isMix);
        quickAlignBtn.setVisible (isMix);

        ozoneBtn.setVisible (isMaster);
        ozoneAbBtn.setVisible (isMaster);
        trimBtn.setVisible (isMaster);
        openMetersBtn.setVisible (isMaster);
        matchRefBtn.setVisible (isMaster);

        modeBgBtn.setVisible (isJarvis);
        modeWatchBtn.setVisible (isJarvis);
        handsFreeBtn.setVisible (isJarvis);
        stopJarvisBtn.setVisible (isJarvis);
        for (auto& b : jarvisPresetBtns) b.setVisible (isJarvis);
        chatViewport.setVisible (isJarvis);
        applyBtn.setVisible (isJarvis);
        micBtn.setVisible (isJarvis);
        chatInput.setVisible (isJarvis);
        sendBtn.setVisible (isJarvis);

        updateModeButtonStyles();
        resized();
        repaint();
    }

    AiTab getActiveTab() const noexcept { return activeTab; }

    void setJarvisMode (JarvisStudioAgent::ExecutionMode m)
    {
        jarvis.setExecutionMode (m);
        updateModeButtonStyles();
        repaint();
    }

    JarvisStudioAgent::ExecutionMode getJarvisMode() const noexcept { return jarvis.getExecutionMode(); }
    bool isHandsFreeEnabled() const noexcept { return handsFreeBtn.getToggleState(); }
    void setHandsFreeEnabled (bool on) { handsFreeBtn.setToggleState (on, juce::dontSendNotification); updateModeButtonStyles(); repaint(); }
    bool isJarvisRunning() const noexcept { return jarvis.isRunning(); }
    JarvisStudioAgent& getJarvisAgent() noexcept { return jarvis; }

    /** Synchronous 1-call entry point used by Cmd+/ Quick Copilot Bar & SelfTest! */
    juce::String executeQuickPrompt (const juce::String& prompt, bool autoApply = true)
    {
        const auto clean = prompt.trim();
        if (clean.isEmpty()) return {};
        auto plan = jarvis.buildPlanFromPrompt (clean, selectedTrackIdx, songKeyName, styleBox.getText());
        addChatMessage (true, clean);
        if (autoApply && plan.isValid())
        {
            jarvis.runPlan (plan, jarvis.getExecutionMode(), true);
            undoBtn.setEnabled (jarvis.canUndo());
            juce::StringArray notes;
            for (const auto& s : jarvis.getActivePlan().steps)
                if (s.resultNote.isNotEmpty()) notes.add (s.resultNote);
            const juce::String reply = notes.isEmpty() ? plan.summary : notes.joinIntoString (" | ");
            addChatMessage (false, reply, "JARVIS");
            repaint();
            return reply;
        }
        pendingPlan = std::move (plan);
        applyBtn.setEnabled (pendingPlan.isValid());
        addChatMessage (false, "Plan ready: " + pendingPlan.summary, "JARVIS");
        repaint();
        return pendingPlan.summary;
    }

    void runJarvisPrompt (const juce::String& prompt, bool immediate = true)
    {
        const auto clean = prompt.trim();
        if (clean.isEmpty()) return;

        const auto low = clean.toLowerCase();
        if (low.contains ("diagnos") || low.contains ("listen to my mix") || low.contains ("check my mix") || low.contains ("what's wrong"))
        {
            startMixDiagnosis();
            return;
        }
        if (low.contains ("match ref") || low.contains ("reference match") || low.contains ("match tone to"))
        {
            pickAndMatchReferenceTrack();
            return;
        }

        addChatMessage (true, clean);
        const auto apiKey = loadGeminiApiKey();

        auto dispatchPlan = [this, immediate] (JarvisStudioAgent::Plan plan)
        {
            const auto badge = plan.plannedByCloudAi ? "GEMINI 3.8" : "JARVIS";
            if (immediate && plan.isValid())
            {
                pendingPlan = {};
                applyBtn.setEnabled (false);
                const auto mode = jarvis.getExecutionMode();
                const juce::String intro = plan.producerReply.isNotEmpty()
                    ? (plan.producerReply + "\nRunning (" + juce::String (mode == JarvisStudioAgent::ExecutionMode::Background ? "Background" : "Watch Live") + "): " + plan.summary)
                    : (juce::String (mode == JarvisStudioAgent::ExecutionMode::Background ? "Running in Background: " : "Running Live (watch the mix): ") + plan.summary);
                addChatMessage (false, intro, badge);
                jarvis.runPlan (std::move (plan), mode, false);
            }
            else if (plan.isValid())
            {
                pendingPlan = std::move (plan);
                applyBtn.setEnabled (true);
                const juce::String msg = pendingPlan.producerReply.isNotEmpty()
                    ? (pendingPlan.producerReply + "\nClick 'Run Plan' to apply (" + pendingPlan.summary + ").")
                    : ("Ready (" + pendingPlan.summary + "). Click 'Run Plan' to execute!");
                addChatMessage (false, msg, badge);
            }
            repaint();
        };

        if (apiKey.isNotEmpty() && ! immediate)
        {
            sendBtn.setEnabled (false);
            notifyStatus ("Jarvis (Gemini 3.8 Flash) planning your request...");
            juce::Component::SafePointer<AiAssistantView> safeThis (this);
            const auto fallbackClean = clean;
            jarvis.planWithGeminiAsync (clean, selectedTrackIdx, songKeyName, styleBox.getText(), apiKey,
                                        [safeThis, dispatchPlan, fallbackClean] (JarvisStudioAgent::Plan plan) mutable
                                        {
                                            if (safeThis == nullptr) return;
                                            safeThis->sendBtn.setEnabled (true);
                                            if (! plan.isValid())
                                                plan = safeThis->jarvis.buildPlanFromPrompt (fallbackClean, safeThis->selectedTrackIdx,
                                                                                             safeThis->songKeyName, safeThis->styleBox.getText());
                                            dispatchPlan (std::move (plan));
                                        });
        }
        else
        {
            dispatchPlan (jarvis.buildPlanFromPrompt (clean, selectedTrackIdx, songKeyName, styleBox.getText()));
        }
    }

    void pickAndMatchReferenceTrack()
    {
        refChooser = std::make_unique<juce::FileChooser> (
            "Choose Reference Track for Jarvis Tone Match",
            juce::File::getSpecialLocation (juce::File::userMusicDirectory),
            "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.m4a");
        juce::Component::SafePointer<AiAssistantView> safeThis (this);
        refChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                 [safeThis] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr) return;
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            if (safeThis->activeTab != AiTab::Jarvis)
                safeThis->setActiveTab (AiTab::Jarvis);
            safeThis->addChatMessage (true, "Match mix tone to reference: " + f.getFileName());
            safeThis->notifyStatus ("Jarvis measuring 5-band spectral tone & width of '" + f.getFileName() + "'...");
            safeThis->jarvis.analyzeReferenceTrackAsync (f, safeThis->styleBox.getText(),
                [safeThis] (JarvisStudioAgent::ReferenceMatchReport rep) mutable
                {
                    if (safeThis == nullptr) return;
                    safeThis->addChatMessage (false, rep.summaryText, "REF MATCH");
                    if (rep.ok && rep.matchPlan.isValid())
                    {
                        safeThis->pendingPlan = std::move (rep.matchPlan);
                        safeThis->applyBtn.setEnabled (true);
                        safeThis->notifyStatus ("Reference Match ready - click 'Run Plan' to apply!");
                    }
                    safeThis->repaint();
                });
        });
    }

    void startMixDiagnosis()
    {
        if (activeTab != AiTab::Jarvis)
            setActiveTab (AiTab::Jarvis);
        addChatMessage (true, "Listen & diagnose my mix");
        notifyStatus ("Jarvis scanning stems for clipping, frequency clashes & vocal pitch drift...");
        juce::Component::SafePointer<AiAssistantView> safeThis (this);
        jarvis.diagnoseSessionAsync (songKeyName, styleBox.getText(), [safeThis] (JarvisStudioAgent::DiagnosticReport report) mutable
        {
            if (safeThis == nullptr) return;
            safeThis->addChatMessage (false, report.summaryText, "MIX DIAGNOSIS");
            if (report.fixPlan.isValid())
            {
                safeThis->pendingPlan = std::move (report.fixPlan);
                safeThis->applyBtn.setEnabled (true);
                safeThis->notifyStatus ("Diagnosis complete: " + safeThis->pendingPlan.summary + " - click 'Run Plan' to fix!");
            }
            else
            {
                safeThis->pendingPlan = {};
                safeThis->applyBtn.setEnabled (false);
                safeThis->notifyStatus ("Mix diagnosis clean - no issues found!");
            }
            safeThis->repaint();
        });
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

        // Top mode bar subtle divider
        g.setColour (TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (topBarBounds.toFloat(), 6.0f);
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.65f));
        g.drawRoundedRectangle (topBarBounds.toFloat(), 6.0f, 0.85f);

        if (activeTab == AiTab::AutoMix)
        {
            paintAutoMixCards (g);
        }
        else if (activeTab == AiTab::AutoMaster)
        {
            paintAutoMasterCards (g);
        }
        else
        {
            paintJarvisWorkspace (g);
        }

        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (10, 8);

        // Clean Top Mode Bar (32px): [ Auto Mix | Auto Master | Jarvis ] ... [ Genre ] [ Undo ] [ Gemini ]
        topBarBounds = a.removeFromTop (32);
        {
            auto tb = topBarBounds.reduced (6, 4);
            tabAutoMixBtn.setBounds (tb.removeFromLeft (92));
            tb.removeFromLeft (4);
            tabAutoMasterBtn.setBounds (tb.removeFromLeft (102));
            tb.removeFromLeft (4);
            tabJarvisBtn.setBounds (tb.removeFromLeft (88));

            apiKeyBtn.setBounds (tb.removeFromRight (84));
            tb.removeFromRight (6);
            undoBtn.setBounds (tb.removeFromRight (74));
            tb.removeFromRight (6);
            styleBox.setBounds (tb.removeFromRight (juce::jmin (200, juce::jmax (120, tb.getWidth() - 12))));
        }

        a.removeFromTop (8);
        bodyBounds = a;

        if (activeTab == AiTab::AutoMix)
        {
            const int halfW = (a.getWidth() - 10) / 2;
            leftCardBounds  = a.removeFromLeft (halfW);
            a.removeFromLeft (10);
            rightCardBounds = a;

            auto lc = leftCardBounds.reduced (14, 14);
            lc.removeFromTop (52);
            autoMixRunBtn.setBounds (lc.removeFromTop (34));
            lc.removeFromTop (8);
            auto row2L = lc.removeFromTop (28);
            const int hwL = (row2L.getWidth() - 8) / 2;
            autoGainOnlyBtn.setBounds (row2L.removeFromLeft (hwL));
            row2L.removeFromLeft (8);
            diagnoseMixBtn.setBounds (row2L);

            auto rc = rightCardBounds.reduced (14, 14);
            rc.removeFromTop (52);
            quickPolishBtn.setBounds (rc.removeFromTop (30));
            rc.removeFromTop (8);
            const int hw = (rc.getWidth() - 8) / 2;
            auto row2 = rc.removeFromTop (28);
            quickTuneBtn.setBounds (row2.removeFromLeft (hw));
            row2.removeFromLeft (8);
            quickAlignBtn.setBounds (row2);
        }
        else if (activeTab == AiTab::AutoMaster)
        {
            const int halfW = (a.getWidth() - 10) / 2;
            leftCardBounds  = a.removeFromLeft (halfW);
            a.removeFromLeft (10);
            rightCardBounds = a;

            auto lc = leftCardBounds.reduced (14, 14);
            lc.removeFromTop (54);
            ozoneBtn.setBounds (lc.removeFromTop (34));
            lc.removeFromTop (8);
            auto row2 = lc.removeFromTop (28);
            const int hw = (row2.getWidth() - 8) / 2;
            ozoneAbBtn.setBounds (row2.removeFromLeft (hw));
            row2.removeFromLeft (8);
            trimBtn.setBounds (row2);

            auto rc = rightCardBounds.reduced (14, 14);
            auto botRow = rc.removeFromBottom (30);
            const int rw = (botRow.getWidth() - 8) / 2;
            matchRefBtn.setBounds (botRow.removeFromLeft (rw));
            botRow.removeFromLeft (8);
            openMetersBtn.setBounds (botRow);
        }
        else
        {
            // JARVIS TAB: Clean Left Control/Steps Rail (262px) + Right Chat & Voice Bar
            leftRailBounds = a.removeFromLeft (juce::jlimit (244, 286, a.getWidth() * 28 / 100));
            a.removeFromLeft (10);

            {
                auto lr = leftRailBounds.reduced (8, 8);
                lr.removeFromTop (14); // RUN MODE label
                auto modeRow = lr.removeFromTop (24);
                const int mw = (modeRow.getWidth() - 4) / 2;
                modeBgBtn.setBounds (modeRow.removeFromLeft (mw));
                modeRow.removeFromLeft (4);
                modeWatchBtn.setBounds (modeRow);

                lr.removeFromTop (6);
                auto hfRow = lr.removeFromTop (24);
                stopJarvisBtn.setBounds (hfRow.removeFromRight (58));
                hfRow.removeFromRight (5);
                handsFreeBtn.setBounds (hfRow);

                lr.removeFromTop (8);
                quickStartLabelY = lr.getY();
                lr.removeFromTop (14);
                for (int i = 0; i < 3; ++i)
                {
                    jarvisPresetBtns[static_cast<size_t> (i)].setBounds (lr.removeFromTop (22));
                    lr.removeFromTop (3);
                }

                lr.removeFromTop (4);
                stepsBoxBounds = lr;
            }

            // Right Main Area: Chat Feed -> Action Bar -> Voice/Text Input Row
            auto inputRow = a.removeFromBottom (30);
            micBtn.setBounds (inputRow.removeFromLeft (36));
            inputRow.removeFromLeft (6);
            sendBtn.setBounds (inputRow.removeFromRight (72));
            inputRow.removeFromRight (6);
            chatInput.setBounds (inputRow);

            a.removeFromBottom (6);
            actionBarBounds = a.removeFromBottom (26);
            applyBtn.setBounds (actionBarBounds.reduced (3, 2).removeFromRight (116));

            a.removeFromBottom (6);
            chatAreaBounds = a;
            chatViewport.setBounds (chatAreaBounds.reduced (4, 4));
            relayoutChatFeed (false);
        }
    }

    std::function<void ()> onMixChanged;
    std::function<void (const juce::String&)> onStatusMessage;
    std::function<void (const juce::String& label, bool isRunning, bool isBackground)> onJarvisProgress;
    std::function<void (int trackIdx, const juce::String& paneHint)> onWatchFocusTrack;
    std::function<void ()> onOpenMasteringMeters;

private:
    struct ChatFeedComponent : public juce::Component
    {
        std::vector<ChatMessage>* messages = nullptr;

        int computeTotalHeight (int width) const
        {
            if (messages == nullptr) return 40;
            const int maxBubbleW = juce::jmax (180, width * 80 / 100);
            int y = 8;
            for (const auto& m : *messages)
                y += measureBubbleHeight (m, maxBubbleW) + 8;
            return juce::jmax (y + 4, 60);
        }

        static int measureBubbleHeight (const ChatMessage& m, int maxW)
        {
            juce::AttributedString as;
            as.append (m.text, TabLogicTheme::uiFont (11.2f, false), TabLogicTheme::kCreamText);
            as.setLineSpacing (2.4f);
            juce::TextLayout tl;
            tl.createLayout (as, static_cast<float> (maxW - 22));
            const int headerH = m.isUser ? 0 : 14;
            return headerH + static_cast<int> (std::ceil (tl.getHeight())) + 16;
        }

        void paint (juce::Graphics& g) override
        {
            if (messages == nullptr) return;
            const int w = getWidth();
            const int maxBubbleW = juce::jmax (180, w * 80 / 100);
            int y = 8;

            for (const auto& m : *messages)
            {
                juce::AttributedString as;
                as.append (m.text, TabLogicTheme::uiFont (11.2f, false),
                           m.isUser ? TabLogicTheme::kForestBg.darker (0.55f) : TabLogicTheme::kCreamText);
                as.setLineSpacing (2.4f);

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
                    g.drawText (m.badge.isNotEmpty() ? m.badge : "JARVIS",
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

    void paintAutoMixCards (juce::Graphics& g) const
    {
        auto drawCard = [&] (juce::Rectangle<int> r, const juce::String& title, const juce::String& subtitle, juce::Colour accent)
        {
            g.setColour (TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (r.toFloat(), 7.0f);
            g.setColour (accent.withAlpha (0.50f));
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 7.0f, 1.0f);

            g.setColour (accent);
            g.setFont (TabLogicTheme::uiFont (11.2f, true));
            g.drawText (title, r.getX() + 14, r.getY() + 12, r.getWidth() - 28, 16, juce::Justification::centredLeft);
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.78f));
            g.setFont (TabLogicTheme::uiFont (10.0f, false));
            g.drawText (subtitle, r.getX() + 14, r.getY() + 30, r.getWidth() - 28, 16, juce::Justification::centredLeft, true);
        };

        const int numTr = TrackSendsState::getMusicalTracks (edit).size();
        drawCard (leftCardBounds, "AUTO MIX SESSION",
                  juce::String (numTr) + " active tracks  |  Style: " + styleBox.getText(),
                  TabLogicTheme::kPlayBtnTop);

        drawCard (rightCardBounds, "SELECTED TRACK QUICK ACTIONS",
                  "Target: " + getSelectedTrackName() + "  |  Song Key: " + songKeyName,
                  juce::Colour (0xff5cd4f2));
    }

    void paintAutoMasterCards (juce::Graphics& g) const
    {
        auto drawCard = [&] (juce::Rectangle<int> r, const juce::String& title, const juce::String& subtitle, juce::Colour accent)
        {
            g.setColour (TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (r.toFloat(), 7.0f);
            g.setColour (accent.withAlpha (0.50f));
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 7.0f, 1.0f);

            g.setColour (accent);
            g.setFont (TabLogicTheme::uiFont (11.2f, true));
            g.drawText (title, r.getX() + 14, r.getY() + 12, r.getWidth() - 28, 16, juce::Justification::centredLeft);
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.82f));
            g.setFont (TabLogicTheme::lcdFont (9.4f));
            g.drawText (subtitle, r.getX() + 14, r.getY() + 32, r.getWidth() - 28, 16, juce::Justification::centredLeft, true);
        };

        auto* oz = getMasterOzonePlugin();
        const double pk = juce::jmax (analyzedMasterPeakDb, static_cast<double> (livePeakHoldDb));
        const juce::String ozSub = (oz != nullptr ? (oz->isEnabled() ? "OZONE ACTIVE" : "OZONE BYPASSED") : (detectedOzoneName + " READY"))
                                 + "  |  Peak: " + (pk > -58.0 ? juce::String (pk, 1) + " dBFS" : "-inf");
        drawCard (leftCardBounds, "AUTO MASTER (OZONE 12)", ozSub, juce::Colour (0xff5cd4f2));

        const auto style = styleBox.getText();
        const juce::String targetLufs = style.contains ("Worship") ? "-11.0 LUFS  |  -1.0 dBTP (Warm & Dynamic)"
                                      : (style.contains ("Pop") || style.contains ("Rock") ? "-9.5 LUFS  |  -1.0 dBTP (Punchy Modern)"
                                                                                           : "-14.0 LUFS  |  -1.0 dBTP (Streaming Ready)");
        drawCard (rightCardBounds, "TARGET DISTRIBUTION SPEC", style, TabLogicTheme::kAmberTape);
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (10.8f, true));
        g.drawText (targetLufs, rightCardBounds.getX() + 14, rightCardBounds.getY() + 64, rightCardBounds.getWidth() - 28, 22, juce::Justification::centredLeft, true);
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.75f));
        g.setFont (TabLogicTheme::uiFont (9.8f, false));
        g.drawText ("Step 1: Trim headroom around -6 dBFS.\nStep 2: Run Ozone 12 Assistant & compare loudness-matched A/B.",
                    rightCardBounds.getX() + 14, rightCardBounds.getY() + 90, rightCardBounds.getWidth() - 28, 42, juce::Justification::topLeft, true);
    }

    void paintJarvisWorkspace (juce::Graphics& g) const
    {
        // Left Rail: Mode + Hands-Free + 3 Examples + Live Multi-Step Checklist
        if (! leftRailBounds.isEmpty())
        {
            g.setColour (TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (leftRailBounds.toFloat(), 6.5f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.72f));
            g.drawRoundedRectangle (leftRailBounds.toFloat(), 6.5f, 0.9f);

            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (8.6f, true));
            g.drawText ("EXECUTION MODE", leftRailBounds.getX() + 10, leftRailBounds.getY() + 8, 160, 12, juce::Justification::centredLeft);

            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.72f));
            g.setFont (TabLogicTheme::uiFont (8.4f, true));
            g.drawText ("TRY ASKING JARVIS", leftRailBounds.getX() + 10, quickStartLabelY, 160, 12, juce::Justification::centredLeft);

            // Live Step Checklist box
            if (stepsBoxBounds.getHeight() >= 28)
            {
                g.setColour (juce::Colour (0xff0c1110));
                g.fillRoundedRectangle (stepsBoxBounds.toFloat(), 5.0f);
                g.setColour (jarvis.isRunning() ? juce::Colour (0xff46b5d8).withAlpha (0.75f) : TabLogicTheme::kWalnutEdge.withAlpha (0.45f));
                g.drawRoundedRectangle (stepsBoxBounds.toFloat(), 5.0f, 0.9f);

                auto sb = stepsBoxBounds.reduced (7, 5);
                const auto& plan = jarvis.getActivePlan().isValid() ? jarvis.getActivePlan() : pendingPlan;
                if (plan.steps.empty())
                {
                    g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.52f));
                    g.setFont (TabLogicTheme::uiFont (9.0f, false));
                    g.drawFittedText (jarvis.getExecutionMode() == JarvisStudioAgent::ExecutionMode::Background
                                          ? "Background mode: keep editing while Jarvis tunes vocals & balances gain."
                                          : "Watch Live mode: Jarvis steps through tracks & glides faders visibly.",
                                      sb, juce::Justification::topLeft, 3);
                }
                else
                {
                    int y = sb.getY();
                    for (size_t i = 0; i < plan.steps.size() && y + 14 <= sb.getBottom(); ++i)
                    {
                        const auto& st = plan.steps[i];
                        const bool isDone = (st.status == JarvisStudioAgent::StepStatus::Done);
                        const bool isRun  = (st.status == JarvisStudioAgent::StepStatus::Running);
                        const juce::String icon = isDone ? "[OK] " : (isRun ? "[>>] " : "[  ] ");
                        g.setColour (isDone ? TabLogicTheme::kPlayBtnTop
                                   : isRun  ? juce::Colour (0xff5cd4f2)
                                            : TabLogicTheme::kMutedCream.withAlpha (0.72f));
                        g.setFont (TabLogicTheme::uiFont (9.0f, isRun || isDone));
                        g.drawText (icon + st.title, sb.getX(), y, sb.getWidth(), 14, juce::Justification::centredLeft, true);
                        y += 15;
                    }
                }
            }
        }

        // Right Chat Backdrop & Live Action Status Bar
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
            const bool activePlanReady = pendingPlan.isValid();
            const bool running = jarvis.isRunning();
            g.setColour (running ? juce::Colour (0xff162932) : (activePlanReady ? juce::Colour (0xff1a2b22) : TabLogicTheme::kPanelDark));
            g.fillRoundedRectangle (ab, 5.0f);
            g.setColour (running ? juce::Colour (0xff5cd4f2).withAlpha (0.75f)
                                 : (activePlanReady ? TabLogicTheme::kPlayBtnTop.withAlpha (0.70f) : TabLogicTheme::kWalnutEdge.withAlpha (0.55f)));
            g.drawRoundedRectangle (ab, 5.0f, 0.9f);

            const juce::String modeStr = (jarvis.getExecutionMode() == JarvisStudioAgent::ExecutionMode::Background) ? "Background" : "Watch Live";
            juce::String txt;
            if (running)
                txt = "Jarvis (" + modeStr + ") running: " + jarvis.getActivePlan().summary;
            else if (activePlanReady)
                txt = "Plan ready (" + modeStr + "): " + pendingPlan.summary;
            else
                txt = "Target: " + getSelectedTrackName() + "  |  Key: " + songKeyName + "  |  Mode: " + modeStr
                    + (handsFreeBtn.getToggleState() ? " (Hands-Free)" : " (Confirm)");
            g.setColour (running || activePlanReady ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.80f));
            g.setFont (TabLogicTheme::uiFont (9.8f, running || activePlanReady));
            g.drawText (txt, actionBarBounds.reduced (8, 0).withTrimmedRight (122), juce::Justification::centredLeft, true);
        }
    }

    void updateModeButtonStyles()
    {
        auto styleTab = [] (juce::TextButton& b, bool on, juce::Colour onCol)
        {
            b.setColour (juce::TextButton::buttonColourId, on ? onCol : TabLogicTheme::kPanelBg);
            b.setColour (juce::TextButton::textColourOffId, on ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.78f));
        };
        styleTab (tabAutoMixBtn,    activeTab == AiTab::AutoMix,    TabLogicTheme::kPlayBtnTop.darker (0.20f));
        styleTab (tabAutoMasterBtn, activeTab == AiTab::AutoMaster, juce::Colour (0xff275d73));
        styleTab (tabJarvisBtn,     activeTab == AiTab::Jarvis,     juce::Colour (0xff5c3c8a));

        const bool isBg = (jarvis.getExecutionMode() == JarvisStudioAgent::ExecutionMode::Background);
        styleTab (modeBgBtn,    isBg,   juce::Colour (0xff25667e));
        styleTab (modeWatchBtn, ! isBg, TabLogicTheme::kAmberTape.darker (0.24f));

        const bool hf = handsFreeBtn.getToggleState();
        handsFreeBtn.setButtonText (hf ? "Hands-Free: ON" : "Hands-Free: OFF");
        handsFreeBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelBg);
        handsFreeBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kPlayBtnTop.darker (0.26f));
        sendBtn.setButtonText (hf ? "Run" : "Plan");
    }

    void handleJarvisPromptInput (const juce::String& prompt)
    {
        if (handsFreeBtn.getToggleState())
            runJarvisPrompt (prompt, true);
        else
            runJarvisPrompt (prompt, false);
    }

    void launchPendingPlan()
    {
        if (! pendingPlan.isValid()) return;
        auto plan = std::move (pendingPlan);
        pendingPlan = {};
        applyBtn.setEnabled (false);
        jarvis.runPlan (std::move (plan), jarvis.getExecutionMode(), false);
        repaint();
    }

    void addChatMessage (bool isUser, const juce::String& text, const juce::String& badge = "JARVIS")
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
    // OZONE 12 & UNDO HELPERS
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
            ozoneAbBtn.setEnabled (true);
            ozoneAbBtn.setToggleState (! oz->isEnabled(), juce::dontSendNotification);
            ozoneAbBtn.setButtonText (oz->isEnabled() ? "A/B Compare" : "BYPASSED");
        }
        else
        {
            ozoneBtn.setButtonText (hasInst ? ("Auto-Master w/ " + detectedOzoneName) : "Scan for Ozone 12");
            ozoneAbBtn.setEnabled (false);
            ozoneAbBtn.setToggleState (false, juce::dontSendNotification);
            ozoneAbBtn.setButtonText ("A/B Compare");
        }

        const bool hasKey = loadGeminiApiKey().isNotEmpty();
        apiKeyBtn.setButtonText (hasKey ? "Gemini Live" : "Gemini Key");
        apiKeyBtn.setColour (juce::TextButton::buttonColourId, hasKey ? TabLogicTheme::kMenuActive : TabLogicTheme::kPanelDark);
        undoBtn.setEnabled (jarvis.canUndo());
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
            notifyStatus ("Scan AU + VST3 in Plugins menu to load Ozone 12.");
            return;
        }

        juce::String err;
        if (auto* ext = TabLogicPluginSlots::loadMasterPluginIntoSlot (edit, desc, nullptr, true, &err))
        {
            notifyStatus ("Inserted & opened " + ext->getName() + " on Stereo Out!");
            if (onMixChanged) onMixChanged();
            updateStatusUi();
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

    void applyPreOzoneHeadroomTrim()
    {
        runJarvisPrompt ("Sort the gain on all tracks", true);
    }

    void undoLastAiChange()
    {
        juce::String msg;
        if (jarvis.undoLastJob (&msg))
        {
            undoBtn.setEnabled (false);
            addChatMessage (false, msg, "UNDO");
            repaint();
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
                                          "Paste a Gemini API key for live cloud AI planning.\n"
                                          "Jarvis also works 100% offline with built-in YIN vocal pitch tuning & gain staging.",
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
            if (isShowing() && activeTab == AiTab::AutoMaster)
                repaint (leftCardBounds);
        }
    }

    juce::String getSelectedTrackName() const
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return "Track 1";
        return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)]->getName();
    }

    void notifyStatus (const juce::String& msg) { if (onStatusMessage) onStatusMessage (msg); }

    te::Edit& edit;
    JarvisStudioAgent jarvis;
    juce::AudioFormatManager formatMgr;
    te::LevelMeasurer* masterMeasurer = nullptr;
    te::LevelMeasurer::Client masterMeterClient;
    int selectedTrackIdx = 0;
    juce::String songKeyName = "G major";
    juce::String detectedOzoneName = "Ozone 12";
    AiTab activeTab = AiTab::Jarvis;

    // Top Strip
    juce::TextButton tabAutoMixBtn    { "Auto Mix" };
    juce::TextButton tabAutoMasterBtn { "Auto Master" };
    juce::TextButton tabJarvisBtn     { "Jarvis" };
    juce::ComboBox   styleBox;
    juce::TextButton undoBtn          { "Undo" };
    juce::TextButton apiKeyBtn        { "Gemini Key" };

    // Auto Mix Tab Controls
    juce::TextButton autoMixRunBtn    { "Auto-Mix Whole Song" };
    juce::TextButton autoGainOnlyBtn  { "Sort All Gains" };
    juce::TextButton diagnoseMixBtn   { "Diagnose My Mix" };
    juce::TextButton quickPolishBtn   { "Polish Selected Track" };
    juce::TextButton quickTuneBtn     { "Tune Vocal (90%)" };
    juce::TextButton quickAlignBtn    { "Match Timing to T1" };

    // Auto Master Tab Controls
    juce::TextButton ozoneBtn         { "Auto-Master w/ Ozone 12" };
    juce::TextButton ozoneAbBtn       { "A/B Compare" };
    juce::TextButton trimBtn          { "Trim -6 dB Headroom" };
    juce::TextButton matchRefBtn      { "Match Ref Track..." };
    juce::TextButton openMetersBtn    { "Open Full LUFS / RTA Meters" };
    std::unique_ptr<juce::FileChooser> refChooser;

    // Jarvis Tab Controls
    juce::TextButton modeBgBtn        { "Background" };
    juce::TextButton modeWatchBtn     { "Watch Live" };
    juce::TextButton handsFreeBtn     { "Hands-Free: ON" };
    juce::TextButton stopJarvisBtn    { "Stop" };
    std::array<juce::TextButton, 3> jarvisPresetBtns;
    juce::Viewport   chatViewport;
    ChatFeedComponent chatFeed;
    std::vector<ChatMessage> chatMessages;
    juce::TextButton applyBtn         { "Run Plan" };
    StudioMicIconButton micBtn;
    ProsodyVoiceInput voiceInput;
    juce::TextEditor chatInput;
    juce::TextButton sendBtn          { "Run" };

    JarvisStudioAgent::Plan pendingPlan;
    double analyzedMasterPeakDb = -60.0;
    float  livePeakHoldDb = -60.0f;
    float  abSavedMasterDb = 0.0f;
    bool   abGainCompApplied = false;

    juce::Rectangle<int> topBarBounds, bodyBounds, leftCardBounds, rightCardBounds;
    juce::Rectangle<int> leftRailBounds, stepsBoxBounds, chatAreaBounds, actionBarBounds;
    int quickStartLabelY = 100;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AiAssistantView)
};

/**
 * Compact Floating Voice + Text Quick Copilot Bar for Prosody Studio (toggle with Cmd+/ or footer AI Mic pill!):
 *  - Speak or type any multi-step Jarvis command without leaving the Timeline ("Tune vocal 90% on key,
 *    sort the gain on these 3 tracks", "Make guitar sound 80s funk", "Match timing of track 2 to track 1").
 *  - Executes immediately via Jarvis with 1-click Undo!
 */
class StudioQuickCopilotBar : public juce::Component
{
public:
    StudioQuickCopilotBar()
    {
        titleLabel.setText ("PROSODY JARVIS QUICK COPILOT  (VOICE OR TYPE)", juce::dontSendNotification);
        titleLabel.setFont (TabLogicTheme::uiFont (10.0f, true));
        titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
        addAndMakeVisible (titleLabel);

        statusLabel.setText ("Try: \"Tune vocal 90% on key, sort the gain on these 3 tracks\", \"Auto mix whole song\", \"Make guitar 80s funk\"",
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

        input.setTextToShowWhenEmpty ("Speak or type a Jarvis Studio command (Enter to run immediately)...",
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

    void startPushToTalk()
    {
        setVisible (true);
        toFront (true);
        input.clear();
        statusLabel.setText ("Listening... (Hold ` key and speak, release to run!)", juce::dontSendNotification);
        if (! voiceInput.isListening())
            voiceInput.startListening();
        repaint();
    }

    void stopPushToTalk()
    {
        const auto spoken = input.getText().trim();
        if (voiceInput.isListening())
            voiceInput.stopListening();
        if (spoken.isNotEmpty())
            submit();
        else
            statusLabel.setText ("Release heard no speech — hold ` again or type a command.", juce::dontSendNotification);
        repaint();
    }

    bool isVoiceListening() const { return voiceInput.isListening(); }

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
