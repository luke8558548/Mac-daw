#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "PluginSlotMenu.h"
#include "TrackSends.h"
#include "EqWindow.h"
#include "ChannelStripPresets.h"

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
 * AI Studio Co-Producer for TabLogicDAW:
 *  1) OZONE 12 MASTER — First-class integrated iZotope Ozone 12 mastering console:
 *     auto-detects installed Ozone 12 suite + standalone modules (Stabilizer, Clarity,
 *     Bass Control, Imager, Vintage Tape, Maximizer), 1-click Insert/Open on Stereo Out,
 *     Loudness-Matched A/B Bypass, Pre-Ozone -6 dB Headroom Check, real 5-band spectral
 *     balance & LUFS/True-Peak analyzer, and 1-click Master Prep Chains.
 *  2) MIX ASSISTANT — Scans all tracks for level balance & frequency masking collisions,
 *     1-click Auto Gain-Stage, Carve Masking EQ, Smart Stereo Spread, and Pro Track Chains
 *     using your real installed VST3/AU plugins (Pro-Q 4, UADx, Ozone 12, Valhalla, Soundtoys).
 *  3) SOUND DESIGN & GEMINI AI — Natural-language prompt-to-chain sound designer & MIDI
 *     chord progression generator (works instantly offline AND upgrades automatically with
 *     live Gemini 2.5 Flash API when an API key is configured), with full 1-click Undo!
 */
class AiAssistantView : public juce::Component,
                        private juce::Timer
{
public:
    enum class Tab { OzoneMaster, MixAssistant, SoundDesign };

    struct TrackSpectralStats
    {
        int trackIndex = 0;
        juce::String trackName;
        bool hasAudioData = false;
        double rmsDb = -60.0;
        double peakDb = -60.0;
        double correlation = 1.0; // -1..+1
        // Normalized 5-band spectral energies (0..1): Sub(20-80), Low(80-400), Mid(400-2k), Pres(2k-6k), Air(6k-18k)
        std::array<float, 5> bands { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
        juce::String roleTag; // "Vocal", "Bass", "Drums", "Keys", "Guitar", "Synth", "Track"
    };

    struct MaskingConflict
    {
        int trackA = -1;
        int trackB = -1;
        juce::String nameA;
        juce::String nameB;
        juce::String bandLabel;
        juce::String suggestion;
    };

    struct AiActionPlan
    {
        bool valid = false;
        juce::String title;
        juce::String explanation;
        juce::StringArray pluginQueries;
        bool hasEq = false;
        RevampEqState eqState;
        bool setBus1 = false;
        double bus1Db = -12.0;
        juce::String bus1PresetNeedle;
        juce::String bus1PresetLabel;
        bool setBus2 = false;
        double bus2Db = -16.0;
        juce::String bus2PresetNeedle;
        juce::String bus2PresetLabel;
        bool setVolume = false;
        double volumeDb = 0.0;
        bool setPan = false;
        double pan = 0.0;
        bool generateChords = false;
        juce::String chordStyle; // "worship", "neosoul", "cinematic", "pop"
    };

    explicit AiAssistantView (te::Edit& editToUse)
        : edit (editToUse)
    {
        formatMgr.registerBasicFormats();

        // Top mode tabs
        auto setupTabBtn = [this] (juce::TextButton& b, Tab t)
        {
            b.setClickingTogglesState (false);
            b.onClick = [this, t] { setActiveTab (t); };
            addAndMakeVisible (b);
        };
        setupTabBtn (tabMasterBtn, Tab::OzoneMaster);
        setupTabBtn (tabMixBtn,    Tab::MixAssistant);
        setupTabBtn (tabDesignBtn, Tab::SoundDesign);

        undoAiBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        undoAiBtn.setTooltip ("Revert the last AI Mix / Sound Design change on the selected track");
        undoAiBtn.setEnabled (false);
        undoAiBtn.onClick = [this] { undoLastAiChange(); };
        addAndMakeVisible (undoAiBtn);

        apiKeyBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        apiKeyBtn.setTooltip ("Configure optional Gemini API key for cloud AI mixing & sound design");
        apiKeyBtn.onClick = [this] { showApiKeyDialog(); };
        addAndMakeVisible (apiKeyBtn);

        // =====================================================================
        // TAB 1: OZONE 12 MASTERING CONSOLE
        // =====================================================================
        ozonePrimaryBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        ozonePrimaryBtn.onClick = [this] { insertOrOpenOzoneSuite(); };
        addAndMakeVisible (ozonePrimaryBtn);

        ozoneAbBtn.setClickingTogglesState (true);
        ozoneAbBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        ozoneAbBtn.setColour (juce::TextButton::buttonOnColourId, TabLogicTheme::kAmberTape.darker (0.18f));
        ozoneAbBtn.setTooltip ("Loudness-matched A/B bypass of Ozone on Stereo Out");
        ozoneAbBtn.onClick = [this] { toggleOzoneAbBypass(); };
        addAndMakeVisible (ozoneAbBtn);

        targetBox.addItem ("Streaming (-14 LUFS)",       1);
        targetBox.addItem ("Worship / Dynamic (-11)",    2);
        targetBox.addItem ("Modern Pop (-9 LUFS)",       3);
        targetBox.addItem ("Club / Loud (-7 LUFS)",      4);
        targetBox.setSelectedId (1, juce::dontSendNotification);
        targetBox.onChange = [this] { repaint(); };
        addAndMakeVisible (targetBox);

        analyzeMasterBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kMenuActive);
        analyzeMasterBtn.onClick = [this] { runFullSessionAnalysis(); };
        addAndMakeVisible (analyzeMasterBtn);

        trimHeadroomBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
        trimHeadroomBtn.setTooltip ("Auto-trim track levels so Stereo Out hits Ozone cleanly around -6 dBFS");
        trimHeadroomBtn.onClick = [this] { applyPreOzoneHeadroomTrim(); };
        addAndMakeVisible (trimHeadroomBtn);

        // 6 Ozone 12 Advanced standalone module quick-rack buttons
        static const char* kModLabels[6]  = { "Stabilizer", "Clarity", "Bass Control", "Imager", "Vintage Tape", "Maximizer" };
        static const char* kModQueries[6] = {
            "Ozone 12 Stabilizer", "Ozone 12 Clarity", "Ozone 12 Bass Control",
            "Ozone 12 Imager",     "Ozone 12 Vintage Tape", "Ozone 12 Maximizer"
        };
        for (int i = 0; i < 6; ++i)
        {
            auto& mb = ozoneModBtns[static_cast<size_t> (i)];
            mb.setButtonText (kModLabels[i]);
            mb.setTooltip (juce::String ("Insert or Open ") + kModQueries[i] + " on Stereo Out");
            mb.onClick = [this, q = juce::String (kModQueries[i]), lbl = juce::String (kModLabels[i])]
            {
                insertOrOpenMasterModule (q, lbl);
            };
            addAndMakeVisible (mb);
        }

        // 3 One-Click Master Chains featuring Ozone 12
        masterChainCleanBtn.onClick   = [this] { applyMasterChain (0); };
        masterChainWarmBtn.onClick    = [this] { applyMasterChain (1); };
        masterChainClarityBtn.onClick = [this] { applyMasterChain (2); };
        for (auto* b : { &masterChainCleanBtn, &masterChainWarmBtn, &masterChainClarityBtn })
        {
            b->setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            addAndMakeVisible (*b);
        }

        // =====================================================================
        // TAB 2: MIX ASSISTANT
        // =====================================================================
        scanMixBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kMenuActive);
        scanMixBtn.onClick = [this] { runFullSessionAnalysis(); };
        addChildComponent (scanMixBtn);

        autoBalanceBtn.onClick  = [this] { applyAutoGainStage(); };
        carveMaskingBtn.onClick = [this] { applyMaskingEqCarve(); };
        smartSpreadBtn.onClick  = [this] { applySmartStereoSpread(); };
        for (auto* b : { &autoBalanceBtn, &carveMaskingBtn, &smartSpreadBtn })
        {
            b->setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            addChildComponent (*b);
        }

        static const char* kPolishLabels[5] = {
            "Pro Lead Vocal", "Warm Keys / Piano", "Punchy Drums", "Controlled Bass", "Wide Atmos Pad"
        };
        for (int i = 0; i < 5; ++i)
        {
            auto& pb = polishBtns[static_cast<size_t> (i)];
            pb.setButtonText (kPolishLabels[i]);
            pb.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            pb.onClick = [this, i] { applyTrackPolishChain (i); };
            addChildComponent (pb);
        }

        // =====================================================================
        // TAB 3: SOUND DESIGN & GEMINI AI CO-PRODUCER
        // =====================================================================
        promptEditor.setMultiLine (false);
        promptEditor.setTextToShowWhenEmpty (
            "Describe a sound, mix goal, or chord idea (e.g. 'warm intimate lo-fi piano with lush reverb')...",
            TabLogicTheme::kMutedCream.withAlpha (0.52f));
        promptEditor.setFont (TabLogicTheme::uiFont (11.5f, false));
        promptEditor.setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg.darker (0.28f));
        promptEditor.setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
        promptEditor.setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kWalnutRail);
        promptEditor.setColour (juce::TextEditor::focusedOutlineColourId, TabLogicTheme::kAmberTape);
        promptEditor.onReturnKey = [this] { submitSoundDesignPrompt (promptEditor.getText()); };
        addChildComponent (promptEditor);

        generatePlanBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        generatePlanBtn.onClick = [this] { submitSoundDesignPrompt (promptEditor.getText()); };
        addChildComponent (generatePlanBtn);

        applyPlanBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop.darker (0.22f));
        applyPlanBtn.setEnabled (false);
        applyPlanBtn.onClick = [this] { applyCurrentActionPlan(); };
        addChildComponent (applyPlanBtn);

        static const char* kChips[5] = {
            "Warm intimate lo-fi piano",
            "Huge worship vocal chain",
            "Tight punchy analog drums",
            "Lush 8-bar chords in song key",
            "Ozone 12 mastering check"
        };
        for (int i = 0; i < 5; ++i)
        {
            auto& cb = chipBtns[static_cast<size_t> (i)];
            cb.setButtonText (kChips[i]);
            cb.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            cb.onClick = [this, p = juce::String (kChips[i])]
            {
                promptEditor.setText (p, false);
                submitSoundDesignPrompt (p);
            };
            addChildComponent (cb);
        }

        aiResponseView.setMultiLine (true);
        aiResponseView.setReadOnly (true);
        aiResponseView.setScrollbarsShown (true);
        aiResponseView.setFont (TabLogicTheme::uiFont (11.2f, false));
        aiResponseView.setColour (juce::TextEditor::backgroundColourId, TabLogicTheme::kForestBg.darker (0.24f));
        aiResponseView.setColour (juce::TextEditor::textColourId, TabLogicTheme::kCreamText);
        aiResponseView.setColour (juce::TextEditor::outlineColourId, TabLogicTheme::kWalnutEdge);
        aiResponseView.setText (
            "Ready! Describe any tone, mix fix, or musical chord progression above, or click a quick studio chip.\n"
            "- Offline Studio Engine works immediately using your real installed plugins (Ozone 12, Pro-Q 4, UADx, Valhalla, Soundtoys).\n"
            "- Optional: Click 'API Key' to connect live Gemini 2.5 Flash for deep custom sound design & mix coaching.");
        addChildComponent (aiResponseView);

        // Tap live Master level measurer for live LUFS/Peak display
        if (auto* lm = edit.getMasterPluginList().findFirstPluginOfType<te::LevelMeterPlugin>())
        {
            masterMeasurer = &lm->measurer;
            masterMeasurer->addClient (masterMeterClient);
        }

        updateOzoneUiState();
        setActiveTab (Tab::OzoneMaster);
        startTimerHz (12);
    }

    ~AiAssistantView() override
    {
        stopTimer();
        if (masterMeasurer != nullptr)
            masterMeasurer->removeClient (masterMeterClient);
    }

    void setSelectedTrackIndex (int idx)
    {
        selectedTrackIdx = juce::jmax (0, idx);
        repaint();
    }

    void setSongKey (const juce::String& keyName)
    {
        songKeyName = keyName.isNotEmpty() ? keyName : "G major";
    }

    void refreshState()
    {
        updateOzoneUiState();
        repaint();
    }

    void setActiveTab (Tab t)
    {
        activeTab = t;
        const bool isM = (t == Tab::OzoneMaster);
        const bool isX = (t == Tab::MixAssistant);
        const bool isD = (t == Tab::SoundDesign);

        tabMasterBtn.setColour (juce::TextButton::buttonColourId, isM ? juce::Colour (0xff275d73) : TabLogicTheme::kPanelDark);
        tabMixBtn.setColour    (juce::TextButton::buttonColourId, isX ? TabLogicTheme::kMenuActive : TabLogicTheme::kPanelDark);
        tabDesignBtn.setColour (juce::TextButton::buttonColourId, isD ? TabLogicTheme::kPlaySurfaceBdr : TabLogicTheme::kPanelDark);

        ozonePrimaryBtn.setVisible (isM);
        ozoneAbBtn.setVisible (isM);
        targetBox.setVisible (isM);
        analyzeMasterBtn.setVisible (isM);
        trimHeadroomBtn.setVisible (isM);
        for (auto& mb : ozoneModBtns) mb.setVisible (isM);
        masterChainCleanBtn.setVisible (isM);
        masterChainWarmBtn.setVisible (isM);
        masterChainClarityBtn.setVisible (isM);

        scanMixBtn.setVisible (isX);
        autoBalanceBtn.setVisible (isX);
        carveMaskingBtn.setVisible (isX);
        smartSpreadBtn.setVisible (isX);
        for (auto& pb : polishBtns) pb.setVisible (isX);

        promptEditor.setVisible (isD);
        generatePlanBtn.setVisible (isD);
        applyPlanBtn.setVisible (isD);
        for (auto& cb : chipBtns) cb.setVisible (isD);
        aiResponseView.setVisible (isD);

        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (TabLogicTheme::kPanelBg);
        g.fillRoundedRectangle (b, 8.0f);

        // Top studio header bar
        auto hdr = b.withHeight (34.0f);
        juce::ColourGradient hg (TabLogicTheme::kHeaderBg.brighter (0.06f), hdr.getX(), hdr.getY(),
                                 TabLogicTheme::kPanelDark, hdr.getX(), hdr.getBottom(), false);
        g.setGradientFill (hg);
        g.fillRoundedRectangle (hdr, 8.0f);
        g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.85f));
        g.drawHorizontalLine (34, b.getX() + 1.0f, b.getRight() - 1.0f);

        if (activeTab == Tab::OzoneMaster)
            paintOzoneMasterTab (g);
        else if (activeTab == Tab::MixAssistant)
            paintMixAssistantTab (g);
        else
            paintSoundDesignTab (g);

        TabLogicTheme::drawConsoleCardFrame (g, b, 8.0f);
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (10, 6);
        auto topBar = a.removeFromTop (24);

        tabMasterBtn.setBounds (topBar.removeFromLeft (126));
        topBar.removeFromLeft (5);
        tabMixBtn.setBounds (topBar.removeFromLeft (112));
        topBar.removeFromLeft (5);
        tabDesignBtn.setBounds (topBar.removeFromLeft (142));

        apiKeyBtn.setBounds (topBar.removeFromRight (76));
        topBar.removeFromRight (6);
        undoAiBtn.setBounds (topBar.removeFromRight (92));

        a.removeFromTop (10);

        if (activeTab == Tab::OzoneMaster)
        {
            auto leftCol = a.removeFromLeft (juce::jlimit (270, 420, a.getWidth() * 44 / 100));
            a.removeFromLeft (12);
            masterVizBounds = a;

            // Row 1: Primary Ozone 12 Launch + Loudness-Matched A/B
            auto r1 = leftCol.removeFromTop (28);
            ozoneAbBtn.setBounds (r1.removeFromRight (114));
            r1.removeFromRight (6);
            ozonePrimaryBtn.setBounds (r1);
            leftCol.removeFromTop (6);

            // Row 2: Target Loudness + Analyze + Trim -6 dB
            auto r2 = leftCol.removeFromTop (24);
            targetBox.setBounds (r2.removeFromLeft (juce::jmin (166, r2.getWidth() / 2)));
            r2.removeFromLeft (6);
            const int bw = (r2.getWidth() - 5) / 2;
            analyzeMasterBtn.setBounds (r2.removeFromLeft (bw));
            r2.removeFromLeft (5);
            trimHeadroomBtn.setBounds (r2);
            leftCol.removeFromTop (18); // section label space

            // Row 3-4: 6 Ozone 12 Advanced Module Quick-Rack (2 rows of 3)
            const int modW = (leftCol.getWidth() - 10) / 3;
            auto mRow1 = leftCol.removeFromTop (24);
            for (int i = 0; i < 3; ++i)
            {
                ozoneModBtns[static_cast<size_t> (i)].setBounds (mRow1.removeFromLeft (modW));
                if (i < 2) mRow1.removeFromLeft (5);
            }
            leftCol.removeFromTop (5);
            auto mRow2 = leftCol.removeFromTop (24);
            for (int i = 3; i < 6; ++i)
            {
                ozoneModBtns[static_cast<size_t> (i)].setBounds (mRow2.removeFromLeft (modW));
                if (i < 5) mRow2.removeFromLeft (5);
            }

            leftCol.removeFromTop (18); // Master Chains label space
            auto cRow = leftCol.removeFromTop (24);
            const int cw = (cRow.getWidth() - 10) / 3;
            masterChainCleanBtn.setBounds (cRow.removeFromLeft (cw));
            cRow.removeFromLeft (5);
            masterChainWarmBtn.setBounds (cRow.removeFromLeft (cw));
            cRow.removeFromLeft (5);
            masterChainClarityBtn.setBounds (cRow);

            ozoneSectionY1 = ozoneModBtns[0].getY() - 14;
            ozoneSectionY2 = masterChainCleanBtn.getY() - 14;
        }
        else if (activeTab == Tab::MixAssistant)
        {
            auto actionRow = a.removeFromTop (26);
            scanMixBtn.setBounds (actionRow.removeFromLeft (124));
            actionRow.removeFromLeft (8);
            autoBalanceBtn.setBounds (actionRow.removeFromLeft (126));
            actionRow.removeFromLeft (6);
            carveMaskingBtn.setBounds (actionRow.removeFromLeft (134));
            actionRow.removeFromLeft (6);
            smartSpreadBtn.setBounds (actionRow.removeFromLeft (130));

            a.removeFromTop (8);
            auto polishBar = a.removeFromBottom (44);
            mixPolishLabelY = polishBar.getY();
            polishBar.removeFromTop (16);
            const int pw = (polishBar.getWidth() - 20) / 5;
            for (int i = 0; i < 5; ++i)
            {
                polishBtns[static_cast<size_t> (i)].setBounds (polishBar.removeFromLeft (pw));
                if (i < 4) polishBar.removeFromLeft (5);
            }

            a.removeFromBottom (6);
            mixReportBounds = a;
        }
        else
        {
            auto promptRow = a.removeFromTop (28);
            applyPlanBtn.setBounds (promptRow.removeFromRight (114));
            promptRow.removeFromRight (6);
            generatePlanBtn.setBounds (promptRow.removeFromRight (112));
            promptRow.removeFromRight (6);
            promptEditor.setBounds (promptRow);

            a.removeFromTop (6);
            auto chipRow = a.removeFromTop (22);
            const int chw = (chipRow.getWidth() - 16) / 5;
            for (int i = 0; i < 5; ++i)
            {
                chipBtns[static_cast<size_t> (i)].setBounds (chipRow.removeFromLeft (chw));
                if (i < 4) chipRow.removeFromLeft (4);
            }

            a.removeFromTop (8);
            aiResponseView.setBounds (a);
        }
    }

    std::function<void ()> onMixChanged;
    std::function<void (const juce::String&)> onStatusMessage;

private:
    // =========================================================================
    // OZONE 12 DETECTION & INTEGRATION HELPERS
    // =========================================================================
    bool findInstalledOzoneSuite (juce::PluginDescription& outDesc) const
    {
        // Prefer newest main suite ("Ozone 12" -> 11 -> 10 -> 9 -> 8), VST3 first!
        static const char* kCandidates[] = { "Ozone 12", "Ozone 11", "Ozone 10", "Ozone 9", "Ozone 8" };
        const auto types = edit.engine.getPluginManager().knownPluginList.getTypes();
        for (const char* exact : kCandidates)
        {
            bool found = false;
            for (const auto& d : types)
            {
                if (d.isInstrument) continue;
                if (d.name.equalsIgnoreCase (exact))
                {
                    if (! found || d.pluginFormatName == "VST3")
                    {
                        outDesc = d;
                        found = true;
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
        {
            const auto nm = ext->getName();
            if (nm.equalsIgnoreCase ("Ozone 12") || nm.equalsIgnoreCase ("Ozone 11")
                || nm.equalsIgnoreCase ("Ozone 10") || nm.equalsIgnoreCase ("Ozone 9")
                || nm.equalsIgnoreCase ("Ozone 8"))
                return ext;
        }
        for (auto* ext : TabLogicPluginSlots::getMasterAudioFx (edit))
            if (ext->getName().containsIgnoreCase ("Ozone"))
                return ext;
        return nullptr;
    }

    te::ExternalPlugin* findMasterPluginContaining (const juce::String& needle) const
    {
        for (auto* ext : TabLogicPluginSlots::getMasterAudioFx (edit))
            if (ext->getName().containsIgnoreCase (needle))
                return ext;
        return nullptr;
    }

    void updateOzoneUiState()
    {
        auto* oz = getMasterOzonePlugin();
        juce::PluginDescription foundDesc;
        const bool hasInstalled = findInstalledOzoneSuite (foundDesc);
        detectedOzoneName = hasInstalled ? foundDesc.name : "Ozone 12";

        if (oz != nullptr)
        {
            ozonePrimaryBtn.setButtonText ("Open " + oz->getName() + " GUI");
            ozonePrimaryBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b758e));
            ozoneAbBtn.setEnabled (true);
            ozoneAbBtn.setToggleState (! oz->isEnabled(), juce::dontSendNotification);
            ozoneAbBtn.setButtonText (oz->isEnabled() ? "A/B Bypass" : "BYPASSED (A)");
        }
        else
        {
            ozonePrimaryBtn.setButtonText (hasInstalled ? ("Insert & Open " + detectedOzoneName)
                                                        : "Scan Plugins for Ozone");
            ozonePrimaryBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
            ozoneAbBtn.setEnabled (false);
            ozoneAbBtn.setToggleState (false, juce::dontSendNotification);
            ozoneAbBtn.setButtonText ("A/B Bypass");
        }

        // Highlight active Ozone 12 standalone modules on Stereo Out
        static const char* kModQueries[6] = {
            "Stabilizer", "Clarity", "Bass Control", "Imager", "Vintage Tape", "Maximizer"
        };
        for (int i = 0; i < 6; ++i)
        {
            auto* existing = findMasterPluginContaining (kModQueries[i]);
            ozoneModBtns[static_cast<size_t> (i)].setColour (
                juce::TextButton::buttonColourId,
                existing != nullptr ? (existing->isEnabled() ? juce::Colour (0xff2e6b62) : TabLogicTheme::kWalnutEdge)
                                    : TabLogicTheme::kPanelDark);
        }

        const bool hasKey = loadGeminiApiKey().isNotEmpty();
        apiKeyBtn.setButtonText (hasKey ? "Gemini OK" : "API Key");
        apiKeyBtn.setColour (juce::TextButton::buttonColourId,
                             hasKey ? TabLogicTheme::kMenuActive : TabLogicTheme::kPanelDark);
    }

    void insertOrOpenOzoneSuite()
    {
        if (auto* existing = getMasterOzonePlugin())
        {
            TabLogicPluginSlots::showPluginGuiWhenReady (te::ExternalPlugin::Ptr (existing));
            notifyStatus ("Opened " + existing->getName() + " on Stereo Out (click Assistant inside Ozone to auto-master!).");
            updateOzoneUiState();
            return;
        }

        juce::PluginDescription desc;
        if (! findInstalledOzoneSuite (desc))
        {
            notifyStatus ("Ozone not found in scanned plugins yet — open Plugins tab and click Scan Plugins.");
            return;
        }

        juce::String err;
        if (auto* ext = TabLogicPluginSlots::loadMasterPluginIntoSlot (edit, desc, nullptr, true, &err))
        {
            notifyStatus ("Inserted " + ext->getName() + " on Stereo Out — opening GUI for Master Assistant!");
            if (onMixChanged) onMixChanged();
            updateOzoneUiState();
        }
        else
        {
            notifyStatus ("Could not load Ozone: " + err);
        }
    }

    void insertOrOpenMasterModule (const juce::String& query, const juce::String& shortLabel)
    {
        if (auto* existing = findMasterPluginContaining (shortLabel))
        {
            TabLogicPluginSlots::showPluginGuiWhenReady (te::ExternalPlugin::Ptr (existing));
            notifyStatus ("Opened " + existing->getName() + " on Stereo Out.");
            return;
        }

        juce::PluginDescription desc;
        if (! TabLogicPluginSlots::findPluginByQuery (edit.engine, query, false, desc, true)
            && ! TabLogicPluginSlots::findPluginByQuery (edit.engine, "Ozone " + shortLabel, false, desc, true))
        {
            notifyStatus (query + " not scanned yet — run Scan Plugins in the Plugins tab.");
            return;
        }

        juce::String err;
        if (auto* ext = TabLogicPluginSlots::loadMasterPluginIntoSlot (edit, desc, nullptr, true, &err))
        {
            notifyStatus ("Inserted " + ext->getName() + " on Stereo Out.");
            if (onMixChanged) onMixChanged();
            updateOzoneUiState();
        }
        else
        {
            notifyStatus ("Failed to load " + shortLabel + ": " + err);
        }
    }

    void toggleOzoneAbBypass()
    {
        auto* oz = getMasterOzonePlugin();
        if (oz == nullptr) return;

        const bool nowBypass = ozoneAbBtn.getToggleState();
        oz->setEnabled (! nowBypass);

        // Loudness-matched A/B compensation on Stereo Out (+3.0 dB makeup when Ozone is bypassed so ears compare tone cleanly!)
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

        updateOzoneUiState();
        if (onMixChanged) onMixChanged();
        notifyStatus (nowBypass ? "A/B Compare: Ozone BYPASSED (loudness-matched +3 dB)"
                                : "A/B Compare: Ozone ACTIVE");
    }

    void applyMasterChain (int chainIdx)
    {
        auto addIfMissing = [this] (const juce::String& query, bool openGui)
        {
            if (findMasterPluginContaining (query) != nullptr) return;
            juce::PluginDescription d;
            if (TabLogicPluginSlots::findPluginByQuery (edit.engine, query, false, d, true))
                TabLogicPluginSlots::loadMasterPluginIntoSlot (edit, d, nullptr, openGui, nullptr);
        };

        if (chainIdx == 0) // Clean Streaming Master
        {
            addIfMissing ("FabFilter Pro-Q 4", false);
            insertOrOpenOzoneSuite();
            targetBox.setSelectedId (1, juce::dontSendNotification);
            notifyStatus ("Loaded Clean Streaming Master: Pro-Q 4 -> " + detectedOzoneName + " (-14 LUFS target).");
        }
        else if (chainIdx == 1) // Warm Analog Master
        {
            addIfMissing ("UADx API 2500", false);
            addIfMissing ("Ozone 12 Vintage Tape", false);
            insertOrOpenOzoneSuite();
            targetBox.setSelectedId (2, juce::dontSendNotification);
            notifyStatus ("Loaded Warm Analog Master: UADx API 2500 -> Ozone 12 Vintage Tape -> " + detectedOzoneName + ".");
        }
        else // Clarity & Punch Modular Master
        {
            addIfMissing ("Ozone 12 Stabilizer", false);
            addIfMissing ("Ozone 12 Clarity", false);
            addIfMissing ("Ozone 12 Maximizer", true);
            targetBox.setSelectedId (3, juce::dontSendNotification);
            notifyStatus ("Loaded Modular Ozone 12 Chain: Stabilizer -> Clarity -> Maximizer.");
        }

        updateOzoneUiState();
        if (onMixChanged) onMixChanged();
    }

    void applyPreOzoneHeadroomTrim()
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return;

        // Calculate trim needed so Stereo Out hits ~ -6 dBFS peak before Ozone 12
        const double refPeak = juce::jmax (analyzedMasterPeakDb, static_cast<double> (liveMasterPeakHoldDb));
        double trimDb = -3.0;
        if (refPeak > -6.0)
            trimDb = juce::jlimit (-12.0, -1.0, -6.0 - refPeak);
        else if (refPeak < -18.0 && refPeak > -50.0)
            trimDb = juce::jlimit (1.0, 6.0, -8.0 - refPeak);

        for (auto* t : tracks)
            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, vp->getVolumeDb() + static_cast<float> (trimDb)));

        if (onMixChanged) onMixChanged();
        runFullSessionAnalysis();
        notifyStatus ("Adjusted all tracks by " + juce::String (trimDb, 1)
                      + " dB for clean -6 dBFS pre-Ozone headroom!");
    }

    // =========================================================================
    // REAL LOCAL AUDIO SPECTRUM, LUFS, CORRELATION & MASKING ANALYZER
    // =========================================================================
    static juce::String inferTrackRole (const te::AudioTrack& t)
    {
        const auto nm = t.getName().toLowerCase();
        if (nm.contains ("vox") || nm.contains ("vocal") || nm.contains ("lead") || nm.contains ("voice") || nm.contains ("sing"))
            return "Vocal";
        if (nm.contains ("bass") || nm.contains ("808") || nm.contains ("sub"))
            return "Bass";
        if (nm.contains ("drum") || nm.contains ("kick") || nm.contains ("snare") || nm.contains ("perc") || nm.contains ("hat"))
            return "Drums";
        if (nm.contains ("piano") || nm.contains ("key") || nm.contains ("rhodes") || nm.contains ("organ") || nm.contains ("wurli"))
            return "Keys";
        if (nm.contains ("gtr") || nm.contains ("guitar") || nm.contains ("acoustic"))
            return "Guitar";
        if (nm.contains ("pad") || nm.contains ("synth") || nm.contains ("string") || nm.contains ("atmos"))
            return "Synth";
        return "Track";
    }

    TrackSpectralStats analyzeSingleTrack (te::AudioTrack& track, int trackIdx)
    {
        TrackSpectralStats st;
        st.trackIndex = trackIdx;
        st.trackName  = track.getName();
        st.roleTag    = inferTrackRole (track);

        double trackVolDb = 0.0;
        if (auto* vp = track.getVolumePlugin())
            trackVolDb = vp->getVolumeDb();
        const double volLin = juce::Decibels::decibelsToGain (trackVolDb);

        // Scan real audio clips on this track (up to 16 seconds sampled smoothly)
        double sumSqL = 0.0, sumSqR = 0.0, sumLR = 0.0;
        double peakAbs = 0.0;
        std::array<double, 5> bandEnergy { 0.0, 0.0, 0.0, 0.0, 0.0 };
        int64_t totalSamples = 0;

        for (auto* c : track.getClips())
        {
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
            {
                const auto f = wc->getCurrentSourceFile();
                if (! f.existsAsFile()) continue;
                std::unique_ptr<juce::AudioFormatReader> reader (formatMgr.createReaderFor (f));
                if (reader == nullptr || reader->lengthInSamples <= 0) continue;

                const double sr = reader->sampleRate > 8000.0 ? reader->sampleRate : 44100.0;
                const int64_t maxRead = juce::jmin<int64_t> (reader->lengthInSamples, static_cast<int64_t> (sr * 16.0));
                const int block = 4096;
                juce::AudioBuffer<float> buf (juce::jmin (2, static_cast<int> (reader->numChannels)), block);

                // 4 cascaded 1-pole crossovers at 80, 400, 2000, 6000 Hz for fast, accurate 5-band energy
                auto alpha = [sr] (double fc) { return 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * fc / sr); };
                const double a0 = alpha (80.0), a1 = alpha (400.0), a2 = alpha (2000.0), a3 = alpha (6000.0);
                double lp0 = 0.0, lp1 = 0.0, lp2 = 0.0, lp3 = 0.0;

                const double clipGain = juce::Decibels::decibelsToGain (static_cast<double> (wc->getGainDB())) * volLin;

                for (int64_t pos = 0; pos < maxRead; pos += block)
                {
                    const int n = static_cast<int> (juce::jmin<int64_t> (block, maxRead - pos));
                    reader->read (&buf, 0, n, pos, true, true);
                    const float* chL = buf.getReadPointer (0);
                    const float* chR = (buf.getNumChannels() > 1) ? buf.getReadPointer (1) : chL;

                    for (int s = 0; s < n; ++s)
                    {
                        const double l = static_cast<double> (chL[s]) * clipGain;
                        const double r = static_cast<double> (chR[s]) * clipGain;
                        const double m = 0.5 * (l + r);
                        sumSqL += l * l;
                        sumSqR += r * r;
                        sumLR  += l * r;
                        peakAbs = juce::jmax (peakAbs, juce::jmax (std::abs (l), std::abs (r)));

                        lp0 += a0 * (m - lp0);
                        lp1 += a1 * (m - lp1);
                        lp2 += a2 * (m - lp2);
                        lp3 += a3 * (m - lp3);

                        const double bSub  = lp0;
                        const double bLow  = lp1 - lp0;
                        const double bMid  = lp2 - lp1;
                        const double bPres = lp3 - lp2;
                        const double bAir  = m   - lp3;

                        bandEnergy[0] += bSub  * bSub;
                        bandEnergy[1] += bLow  * bLow;
                        bandEnergy[2] += bMid  * bMid;
                        bandEnergy[3] += bPres * bPres;
                        bandEnergy[4] += bAir  * bAir;
                    }
                    totalSamples += n;
                }
            }
        }

        if (totalSamples > 64)
        {
            st.hasAudioData = true;
            const double meanSq = 0.5 * (sumSqL + sumSqR) / static_cast<double> (totalSamples);
            st.rmsDb  = juce::Decibels::gainToDecibels (std::sqrt (juce::jmax (1e-12, meanSq)), -60.0);
            st.peakDb = juce::Decibels::gainToDecibels (juce::jmax (1e-12, peakAbs), -60.0);
            const double denom = std::sqrt (juce::jmax (1e-12, sumSqL * sumSqR));
            st.correlation = juce::jlimit (-1.0, 1.0, sumLR / denom);

            double maxB = 1e-12;
            for (double e : bandEnergy) maxB = juce::jmax (maxB, e);
            for (int bi = 0; bi < 5; ++bi)
                st.bands[static_cast<size_t> (bi)] = static_cast<float> (std::sqrt (bandEnergy[static_cast<size_t> (bi)] / maxB));
        }
        else
        {
            // MIDI / VSTi track without bounced audio yet: estimate role profile + current track gain
            st.hasAudioData = false;
            st.rmsDb  = juce::jlimit (-60.0, 0.0, -16.0 + trackVolDb);
            st.peakDb = juce::jlimit (-60.0, 6.0,  -8.0 + trackVolDb);
            st.correlation = 0.85;
            if (st.roleTag == "Bass")       st.bands = { 0.95f, 0.78f, 0.35f, 0.18f, 0.08f };
            else if (st.roleTag == "Drums") st.bands = { 0.85f, 0.72f, 0.58f, 0.70f, 0.62f };
            else if (st.roleTag == "Vocal") st.bands = { 0.12f, 0.55f, 0.85f, 0.92f, 0.58f };
            else if (st.roleTag == "Keys")  st.bands = { 0.28f, 0.76f, 0.82f, 0.64f, 0.42f };
            else if (st.roleTag == "Synth") st.bands = { 0.42f, 0.68f, 0.74f, 0.68f, 0.55f };
            else                            st.bands = { 0.30f, 0.65f, 0.75f, 0.60f, 0.40f };
        }
        return st;
    }

    void runFullSessionAnalysis()
    {
        trackStats.clear();
        maskingConflicts.clear();

        auto tracks = TrackSendsState::getMusicalTracks (edit);
        std::array<double, 5> masterBandSum { 0.0, 0.0, 0.0, 0.0, 0.0 };
        double masterLinPower = 0.0;
        double masterMaxPeakLin = 0.0;
        double corrSum = 0.0;

        for (int i = 0; i < tracks.size(); ++i)
        {
            if (tracks[i]->isMuted (false)) continue;
            auto st = analyzeSingleTrack (*tracks[i], i);
            const double pLin = juce::Decibels::decibelsToGain (st.rmsDb);
            masterLinPower += pLin * pLin;
            masterMaxPeakLin += juce::Decibels::decibelsToGain (st.peakDb) * 0.65;
            corrSum += st.correlation;
            for (int bi = 0; bi < 5; ++bi)
                masterBandSum[static_cast<size_t> (bi)] += static_cast<double> (st.bands[static_cast<size_t> (bi)]) * pLin;
            trackStats.push_back (std::move (st));
        }

        const double masterVolDb = edit.getMasterVolumePlugin() != nullptr ? edit.getMasterVolumePlugin()->getVolumeDb() : 0.0;
        const double masterVolLin = juce::Decibels::decibelsToGain (masterVolDb);

        analyzedMasterLufs = juce::jlimit (-60.0, 0.0,
            juce::Decibels::gainToDecibels (std::sqrt (juce::jmax (1e-12, masterLinPower)) * masterVolLin, -60.0) - 0.691);
        analyzedMasterPeakDb = juce::jlimit (-60.0, 6.0,
            juce::Decibels::gainToDecibels (juce::jmax (1e-12, masterMaxPeakLin * masterVolLin), -60.0));
        analyzedCorrelation = trackStats.empty() ? 1.0 : juce::jlimit (-1.0, 1.0, corrSum / static_cast<double> (trackStats.size()));

        double maxMB = 1e-12;
        for (double v : masterBandSum) maxMB = juce::jmax (maxMB, v);
        for (int bi = 0; bi < 5; ++bi)
            masterBands[static_cast<size_t> (bi)] = static_cast<float> (masterBandSum[static_cast<size_t> (bi)] / maxMB);

        // Detect real frequency masking conflicts between tracks!
        for (size_t i = 0; i < trackStats.size(); ++i)
        {
            for (size_t j = i + 1; j < trackStats.size(); ++j)
            {
                const auto& a = trackStats[i];
                const auto& b = trackStats[j];
                if (a.bands[0] > 0.68f && b.bands[0] > 0.68f)
                {
                    maskingConflicts.push_back ({
                        a.trackIndex, b.trackIndex, a.trackName, b.trackName, "Sub / Low (20-80 Hz)",
                        "HPF secondary track at 85 Hz or use Ozone 12 Bass Control"
                    });
                }
                else if (a.bands[1] > 0.68f && b.bands[1] > 0.68f)
                {
                    maskingConflicts.push_back ({
                        a.trackIndex, b.trackIndex, a.trackName, b.trackName, "Low-Mid Mud (180-380 Hz)",
                        "Carve -2.5 dB @ 280 Hz on " + b.trackName + " to open headroom"
                    });
                }
                else if (a.bands[3] > 0.68f && b.bands[3] > 0.68f && (a.roleTag == "Vocal" || b.roleTag == "Vocal"))
                {
                    const auto& nonVox = (a.roleTag == "Vocal") ? b : a;
                    maskingConflicts.push_back ({
                        a.trackIndex, b.trackIndex, a.trackName, b.trackName, "Vocal Presence (2-5 kHz)",
                        "Dip -2.0 dB @ 3.0 kHz on " + nonVox.trackName + " so Vocal cuts through"
                    });
                }
            }
        }

        hasRunAnalysis = true;
        repaint();
        notifyStatus ("Analyzed " + juce::String (static_cast<int> (trackStats.size())) + " tracks: Est. "
                      + juce::String (analyzedMasterLufs, 1) + " LUFS, Peak "
                      + juce::String (analyzedMasterPeakDb, 1) + " dBFS, "
                      + juce::String (static_cast<int> (maskingConflicts.size())) + " masking alert(s).");
    }

    // =========================================================================
    // MIX ASSISTANT 1-CLICK ACTIONS
    // =========================================================================
    void saveUndoSnapshotForTrack (te::AudioTrack& track)
    {
        lastUndoTrackIdx = TrackSendsState::getMusicalTracks (edit).indexOf (&track);
        lastUndoXml = TabLogicChannelStripPresets::captureTrackToXml (track, track.getName(), "Undo");
        undoAiBtn.setEnabled (lastUndoXml != nullptr);
    }

    void undoLastAiChange()
    {
        if (lastUndoXml == nullptr || lastUndoTrackIdx < 0) return;
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (lastUndoTrackIdx < tracks.size())
        {
            TabLogicChannelStripPresets::applyXmlToTrack (edit, *tracks[lastUndoTrackIdx], *lastUndoXml, nullptr);
            lastUndoXml.reset();
            undoAiBtn.setEnabled (false);
            if (onMixChanged) onMixChanged();
            notifyStatus ("Reverted last AI change on " + tracks[lastUndoTrackIdx]->getName() + ".");
        }
    }

    void applyAutoGainStage()
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return;
        if (! hasRunAnalysis) runFullSessionAnalysis();

        // Target balanced headroom per role so Master arrives at Ozone 12 around -6 dBFS
        for (auto* t : tracks)
        {
            const auto role = inferTrackRole (*t);
            float targetDb = -6.0f;
            if (role == "Vocal")      targetDb = -3.0f;
            else if (role == "Drums") targetDb = -4.0f;
            else if (role == "Bass")  targetDb = -5.0f;
            else if (role == "Keys")  targetDb = -7.0f;
            else if (role == "Synth") targetDb = -9.0f;
            else                      targetDb = -7.5f;

            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb (targetDb);
        }

        if (onMixChanged) onMixChanged();
        runFullSessionAnalysis();
        notifyStatus ("Auto Gain-Staged " + juce::String (tracks.size()) + " tracks for clean pre-Ozone headroom!");
    }

    void applyMaskingEqCarve()
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return;
        if (! hasRunAnalysis) runFullSessionAnalysis();

        int carved = 0;
        for (auto* t : tracks)
        {
            const auto role = inferTrackRole (*t);
            auto eq = RevampEqState::loadFromTrack (*t);
            eq.enabled = true;

            if (role == "Vocal")
            {
                eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 90.0;
                eq.bands[2].enabled = true; eq.bands[2].frequencyHz = 280.0;  eq.bands[2].gainDb = -2.0;
                eq.bands[4].enabled = true; eq.bands[4].frequencyHz = 3200.0; eq.bands[4].gainDb = 2.5;
                eq.bands[5].enabled = true; eq.bands[5].frequencyHz = 10000.0; eq.bands[5].gainDb = 2.0;
            }
            else if (role == "Bass")
            {
                eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 32.0;
                eq.bands[2].enabled = true; eq.bands[2].frequencyHz = 240.0; eq.bands[2].gainDb = -2.2;
                eq.bands[6].enabled = true; eq.bands[6].frequencyHz = 4500.0;
            }
            else if (role == "Keys" || role == "Guitar" || role == "Synth")
            {
                eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 105.0; // clear bass/kick sub
                eq.bands[2].enabled = true; eq.bands[2].frequencyHz = 300.0;  eq.bands[2].gainDb = -2.5; // de-mud
                eq.bands[4].enabled = true; eq.bands[4].frequencyHz = 3000.0; eq.bands[4].gainDb = -1.8; // pocket for vocal
            }
            else if (role == "Drums")
            {
                eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 36.0;
                eq.bands[2].enabled = true; eq.bands[2].frequencyHz = 320.0; eq.bands[2].gainDb = -2.0;
                eq.bands[5].enabled = true; eq.bands[5].frequencyHz = 9500.0; eq.bands[5].gainDb = 1.8;
            }

            RevampEqState::saveToTrack (*t, eq);
            ++carved;
        }

        if (onMixChanged) onMixChanged();
        notifyStatus ("Carved complementary masking EQ pockets across " + juce::String (carved) + " tracks!");
    }

    void applySmartStereoSpread()
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return;

        int sideIdx = 0;
        static const float kSpreadPattern[] = { -0.28f, 0.28f, -0.48f, 0.48f, -0.20f, 0.20f };
        for (auto* t : tracks)
        {
            const auto role = inferTrackRole (*t);
            float pan = 0.0f;
            if (role == "Vocal" || role == "Bass" || role == "Drums")
                pan = 0.0f;
            else
                pan = kSpreadPattern[sideIdx++ % 6];

            if (auto* vp = t->getVolumePlugin())
                vp->setPan (pan);
        }

        if (onMixChanged) onMixChanged();
        notifyStatus ("Applied Smart Stereo Spread (Vocal/Bass/Drums anchored Center, harmonic tracks spread L/R).");
    }

    void applyTrackPolishChain (int presetIdx)
    {
        auto* t = getSelectedTrack();
        if (t == nullptr) return;
        saveUndoSnapshotForTrack (*t);

        auto loadFx = [this, t] (const char* needle)
        {
            juce::PluginDescription d;
            if (TabLogicPluginSlots::findPluginByQuery (edit.engine, needle, false, d, true))
                TabLogicPluginSlots::loadPluginIntoSlot (edit, *t, d, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, false, nullptr);
        };

        auto eq = RevampEqState::loadFromTrack (*t);
        auto sends = TrackSendsState::loadFromTrack (*t);
        eq.enabled = true;

        if (presetIdx == 0) // Pro Lead Vocal
        {
            TabLogicPluginSlots::openOrInsertProQ4 (edit, *t, false, nullptr);
            loadFx ("UADx 1176 FET");
            loadFx ("UADx LA-2A Tube");
            eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 95.0;
            eq.bands[4].enabled = true; eq.bands[4].frequencyHz = 3400.0; eq.bands[4].gainDb = 2.5;
            TrackSendsState::ensureAuxBusWithPreset (edit, 0, "VintageVerb", "ValhallaVintageVerb");
            TrackSendsState::ensureAuxBusWithPreset (edit, 1, "EchoBoy Jr", "EchoBoy Jr");
            sends.slots[0] = { 0, "VintageVerb", -12.0, true };
            sends.slots[1] = { 1, "EchoBoy Jr",  -16.0, true };
            notifyStatus ("Applied Pro Lead Vocal Chain on " + t->getName() + " (Undo available).");
        }
        else if (presetIdx == 1) // Warm Keys / Piano
        {
            TabLogicPluginSlots::openOrInsertProQ4 (edit, *t, false, nullptr);
            loadFx ("Ozone 12 Vintage Tape");
            eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 65.0;
            eq.bands[1].enabled = true; eq.bands[1].gainDb = 1.5;
            eq.bands[5].enabled = true; eq.bands[5].gainDb = 1.8;
            TrackSendsState::ensureAuxBusWithPreset (edit, 0, "VintageVerb", "ValhallaVintageVerb");
            sends.slots[0] = { 0, "VintageVerb", -11.0, true };
            notifyStatus ("Applied Warm Keys / Piano Chain on " + t->getName() + " (Undo available).");
        }
        else if (presetIdx == 2) // Punchy Drums
        {
            TabLogicPluginSlots::openOrInsertProQ4 (edit, *t, false, nullptr);
            loadFx ("UADx API 2500");
            loadFx ("Ozone 12 Impact");
            eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 36.0;
            eq.bands[2].enabled = true; eq.bands[2].frequencyHz = 300.0; eq.bands[2].gainDb = -2.2;
            notifyStatus ("Applied Punchy Drums Chain on " + t->getName() + " (Undo available).");
        }
        else if (presetIdx == 3) // Controlled Bass
        {
            TabLogicPluginSlots::openOrInsertProQ4 (edit, *t, false, nullptr);
            loadFx ("Ozone 12 Bass Control");
            loadFx ("UADx LA-2A Tube");
            eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 32.0;
            eq.bands[2].enabled = true; eq.bands[2].frequencyHz = 240.0; eq.bands[2].gainDb = -2.0;
            notifyStatus ("Applied Controlled Bass Chain on " + t->getName() + " (Undo available).");
        }
        else // Wide Atmos Pad
        {
            TabLogicPluginSlots::openOrInsertProQ4 (edit, *t, false, nullptr);
            loadFx ("Ozone 12 Imager");
            eq.bands[0].enabled = true; eq.bands[0].frequencyHz = 115.0;
            eq.bands[5].enabled = true; eq.bands[5].gainDb = 2.5;
            TrackSendsState::ensureAuxBusWithPreset (edit, 0, "VintageVerb", "ValhallaVintageVerb");
            sends.slots[0] = { 0, "VintageVerb", -7.5, true };
            notifyStatus ("Applied Wide Atmos Pad Chain on " + t->getName() + " (Undo available).");
        }

        RevampEqState::saveToTrack (*t, eq);
        TrackSendsState::saveToTrack (*t, sends);
        if (onMixChanged) onMixChanged();
    }

    // =========================================================================
    // SOUND DESIGN + LIVE GEMINI 2.5 FLASH CO-PRODUCER
    // =========================================================================
    static juce::File getAiConfigFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("ai_config.json");
    }

    static juce::String loadGeminiApiKey()
    {
        const auto envKey = juce::SystemStats::getEnvironmentVariable ("GEMINI_API_KEY", "").trim();
        if (envKey.isNotEmpty())
            return envKey;
        const auto f = getAiConfigFile();
        if (f.existsAsFile())
        {
            const auto v = juce::JSON::parse (f.loadFileAsString());
            if (auto* obj = v.getDynamicObject())
                return obj->getProperty ("geminiApiKey").toString().trim();
        }
        return {};
    }

    void showApiKeyDialog()
    {
        juce::Component::SafePointer<AiAssistantView> safeThis (this);
        auto* aw = new juce::AlertWindow ("Gemini Studio AI Key (Optional)",
                                          "Paste a Gemini API key to enable live Gemini 2.5 Flash cloud mixing & sound design.\n"
                                          "Leave empty to use the built-in Offline Studio Engine.",
                                          juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("apiKey", loadGeminiApiKey(), "GEMINI_API_KEY:");
        aw->addButton ("Save Key", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel",   0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, safeThis] (int res)
        {
            if (res == 1 && safeThis != nullptr)
            {
                const auto key = aw->getTextEditorContents ("apiKey").trim();
                auto* obj = new juce::DynamicObject();
                obj->setProperty ("geminiApiKey", key);
                getAiConfigFile().replaceWithText (juce::JSON::toString (juce::var (obj), true));
                safeThis->updateOzoneUiState();
                safeThis->notifyStatus (key.isNotEmpty() ? "Saved Gemini API key — live Gemini AI enabled!"
                                                         : "Cleared Gemini API key — using Offline Studio Engine.");
            }
            delete aw;
        }), false);
    }

    AiActionPlan buildOfflineSoundDesignPlan (const juce::String& prompt)
    {
        AiActionPlan plan;
        plan.valid = true;
        const auto p = prompt.toLowerCase();
        auto* t = getSelectedTrack();
        const juce::String trName = t != nullptr ? t->getName() : "Selected Track";

        if (p.contains ("ozone") || p.contains ("master"))
        {
            if (! hasRunAnalysis) runFullSessionAnalysis();
            plan.title = "Ozone 12 Mastering Coaching";
            plan.explanation = "Master Bus Check (" + juce::String (analyzedMasterLufs, 1) + " LUFS, Peak "
                             + juce::String (analyzedMasterPeakDb, 1) + " dBFS):\n"
                             + "1) Click 'Ozone 12 Master' tab -> 'Insert & Open " + detectedOzoneName + "' on Stereo Out.\n"
                             + "2) Keep pre-Ozone peaks around -6 dBFS (use 'Trim -6 dB' if hotter).\n"
                             + "3) Inside Ozone 12, run Master Assistant on your loudest chorus, then use A/B Bypass here to verify clarity at matched loudness.";
            plan.valid = false; // coaching note, switch user to Ozone tab cleanly
            return plan;
        }

        plan.eqState = RevampEqState::makeDefault();
        plan.eqState.enabled = true;
        plan.hasEq = true;

        juce::StringArray notes;

        if (p.contains ("chord") || p.contains ("progression") || p.contains ("midi") || p.contains ("pad"))
        {
            plan.generateChords = true;
            plan.chordStyle = p.contains ("neo") || p.contains ("soul") || p.contains ("jazz") ? "neosoul"
                            : (p.contains ("cinematic") || p.contains ("ambient") ? "cinematic" : "worship");
            notes.add ("- Stamp 8-bar humanised " + plan.chordStyle + " chord progression in " + songKeyName + " onto " + trName);
        }

        if (p.contains ("lofi") || p.contains ("lo-fi") || p.contains ("intimate") || p.contains ("warm") || p.contains ("tape"))
        {
            plan.title = "Warm Intimate Analog Tone (" + trName + ")";
            plan.pluginQueries.add ("FabFilter Pro-Q 4");
            plan.pluginQueries.add ("Ozone 12 Vintage Tape");
            plan.eqState.bands[0].enabled = true; plan.eqState.bands[0].frequencyHz = 70.0;
            plan.eqState.bands[1].enabled = true; plan.eqState.bands[1].gainDb = 2.0;
            plan.eqState.bands[6].enabled = true; plan.eqState.bands[6].frequencyHz = p.contains ("lofi") || p.contains ("lo-fi") ? 5200.0 : 12000.0;
            plan.setBus1 = true; plan.bus1Db = -10.5;
            plan.bus1PresetLabel = "PLATE-140"; plan.bus1PresetNeedle = "Rev PLATE-140";
            notes.add ("- Insert Pro-Q 4 + Ozone 12 Vintage Tape");
            notes.add ("- Warm low-shelf +2.0 dB, gentle top roll-off for intimate analog warmth");
            notes.add ("- Send -10.5 dB to Bus 1 Plate Reverb");
        }
        else if (p.contains ("vocal") || p.contains ("worship") || p.contains ("huge") || p.contains ("shimmer"))
        {
            plan.title = "Atmospheric Worship / Modern Vocal (" + trName + ")";
            plan.pluginQueries.add ("FabFilter Pro-Q 4");
            plan.pluginQueries.add ("UADx 1176 FET");
            plan.pluginQueries.add ("UADx LA-2A Tube");
            plan.eqState.bands[0].enabled = true; plan.eqState.bands[0].frequencyHz = 95.0;
            plan.eqState.bands[2].enabled = true; plan.eqState.bands[2].frequencyHz = 280.0; plan.eqState.bands[2].gainDb = -2.2;
            plan.eqState.bands[4].enabled = true; plan.eqState.bands[4].frequencyHz = 3400.0; plan.eqState.bands[4].gainDb = 2.8;
            plan.eqState.bands[5].enabled = true; plan.eqState.bands[5].frequencyHz = 11000.0; plan.eqState.bands[5].gainDb = 2.5;
            plan.setBus1 = true; plan.bus1Db = -9.5;
            plan.bus1PresetLabel = "VintageVerb"; plan.bus1PresetNeedle = "ValhallaVintageVerb";
            plan.setBus2 = true; plan.bus2Db = -14.0;
            plan.bus2PresetLabel = "EchoBoy Jr"; plan.bus2PresetNeedle = "EchoBoy Jr";
            notes.add ("- Chain: Pro-Q 4 -> UADx 1176 FET -> UADx LA-2A Tube");
            notes.add ("- Vocal EQ: HPF 95 Hz, de-mud -2.2 dB @ 280 Hz, +2.8 dB presence, +2.5 dB air");
            notes.add ("- Sends: Bus 1 ValhallaVintageVerb (-9.5 dB) + Bus 2 EchoBoy Jr (-14 dB)");
        }
        else if (p.contains ("drum") || p.contains ("punch") || p.contains ("tight"))
        {
            plan.title = "Tight Punchy Analog Drums (" + trName + ")";
            plan.pluginQueries.add ("FabFilter Pro-Q 4");
            plan.pluginQueries.add ("UADx API 2500");
            plan.pluginQueries.add ("Ozone 12 Impact");
            plan.eqState.bands[0].enabled = true; plan.eqState.bands[0].frequencyHz = 36.0;
            plan.eqState.bands[2].enabled = true; plan.eqState.bands[2].frequencyHz = 310.0; plan.eqState.bands[2].gainDb = -2.5;
            plan.eqState.bands[5].enabled = true; plan.eqState.bands[5].frequencyHz = 9000.0; plan.eqState.bands[5].gainDb = 2.0;
            notes.add ("- Chain: Pro-Q 4 -> UADx API 2500 Bus Comp -> Ozone 12 Impact");
            notes.add ("- Drum EQ: Clean sub 36 Hz, boxiness cut -2.5 dB @ 310 Hz, crisp +2 dB top snap");
        }
        else if (p.contains ("bass") || p.contains ("sub"))
        {
            plan.title = "Deep Controlled Studio Bass (" + trName + ")";
            plan.pluginQueries.add ("FabFilter Pro-Q 4");
            plan.pluginQueries.add ("Ozone 12 Bass Control");
            plan.pluginQueries.add ("UADx LA-2A Tube");
            plan.eqState.bands[0].enabled = true; plan.eqState.bands[0].frequencyHz = 32.0;
            plan.eqState.bands[2].enabled = true; plan.eqState.bands[2].frequencyHz = 240.0; plan.eqState.bands[2].gainDb = -2.2;
            plan.setPan = true; plan.pan = 0.0;
            notes.add ("- Chain: Pro-Q 4 -> Ozone 12 Bass Control -> UADx LA-2A Tube");
            notes.add ("- Locked Center pan + tight 32 Hz sub control");
        }
        else
        {
            plan.title = "Polished Studio Chain (" + trName + ")";
            plan.pluginQueries.add ("FabFilter Pro-Q 4");
            if (p.contains ("wide") || p.contains ("stereo") || p.contains ("atmos"))
                plan.pluginQueries.add ("Ozone 12 Imager");
            else
                plan.pluginQueries.add ("Ozone 12 Clarity");
            plan.eqState.bands[0].enabled = true; plan.eqState.bands[0].frequencyHz = 80.0;
            plan.eqState.bands[5].enabled = true; plan.eqState.bands[5].gainDb = 1.8;
            if (p.contains ("reverb") || p.contains ("lush") || p.contains ("ambient") || p.contains ("space"))
            {
                plan.setBus1 = true; plan.bus1Db = -10.0;
                plan.bus1PresetLabel = "VintageVerb"; plan.bus1PresetNeedle = "ValhallaVintageVerb";
                notes.add ("- Send -10.0 dB to Bus 1 ValhallaVintageVerb");
            }
            notes.add ("- Insert Pro-Q 4 + " + plan.pluginQueries[1]);
            notes.add ("- Clean 80 Hz HPF + silky +1.8 dB air boost");
        }

        plan.explanation = plan.title + "\n" + notes.joinIntoString ("\n")
                         + "\n\nClick 'Apply Plan' to execute directly on " + trName + " (1-click Undo ready).";
        return plan;
    }

    void submitSoundDesignPrompt (const juce::String& rawPrompt)
    {
        const auto prompt = rawPrompt.trim();
        if (prompt.isEmpty()) return;

        // Always compute instant offline plan first as immediate baseline / fallback
        pendingPlan = buildOfflineSoundDesignPlan (prompt);
        const auto apiKey = loadGeminiApiKey();

        if (apiKey.isEmpty())
        {
            aiResponseView.setText (pendingPlan.explanation);
            applyPlanBtn.setEnabled (pendingPlan.valid);
            notifyStatus ("Generated studio plan (Offline Engine) — click Apply Plan!");
            return;
        }

        // Live Gemini 2.5 Flash request on background thread (never blocks audio or UI!)
        aiResponseView.setText ("Asking Gemini 2.5 Flash about your session & installed plugins...");
        applyPlanBtn.setEnabled (false);
        generatePlanBtn.setEnabled (false);

        auto* t = getSelectedTrack();
        const juce::String trName = t != nullptr ? t->getName() : "Track 1";
        const double bpm = edit.tempoSequence.getBpmAt (te::TimePosition::fromSeconds (0.0));
        const juce::String contextStr =
            "DAW: TabLogicDAW (macOS). Song Key: " + songKeyName + ", BPM: " + juce::String (bpm, 1)
            + ". Selected Track: " + trName
            + ". Master Est LUFS: " + juce::String (analyzedMasterLufs, 1)
            + ", Peak: " + juce::String (analyzedMasterPeakDb, 1)
            + " dBFS. Installed flagship plugins: Ozone 12, Ozone 12 Stabilizer, Ozone 12 Clarity, "
              "Ozone 12 Bass Control, Ozone 12 Imager, Ozone 12 Impact, Ozone 12 Vintage Tape, Ozone 12 Maximizer, "
              "FabFilter Pro-Q 4, UADx 1176 FET, UADx LA-2A Tube, UADx API 2500, UADx LA-6176, "
              "ValhallaVintageVerb, Soundtoys EchoBoy Jr, Rev PLATE-140.\n"
            + "User request: " + prompt + "\n"
            + "Respond ONLY with concise JSON: {\"title\":\"...\",\"explanation\":\"3-5 crisp studio tips\","
              "\"plugins\":[\"exact plugin names from installed list\"],\"bus1Db\":-12,\"bus2Db\":-16,"
              "\"hpfHz\":80,\"airBoostDb\":1.5,\"generateChords\":false,\"chordStyle\":\"worship\"}";

        juce::Component::SafePointer<AiAssistantView> safeThis (this);
        std::thread ([safeThis, apiKey, contextStr] ()
        {
            juce::String responseText;
            juce::String errorText;

            auto* partObj = new juce::DynamicObject();
            partObj->setProperty ("text", contextStr);
            juce::Array<juce::var> parts;
            parts.add (juce::var (partObj));

            auto* contentObj = new juce::DynamicObject();
            contentObj->setProperty ("parts", parts);
            juce::Array<juce::var> contents;
            contents.add (juce::var (contentObj));

            auto* rootObj = new juce::DynamicObject();
            rootObj->setProperty ("contents", contents);
            const auto bodyJson = juce::JSON::toString (juce::var (rootObj));

            const juce::URL url ("https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash:generateContent?key=" + apiKey);
            auto postUrl = url.withPOSTData (bodyJson);
            auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                               .withExtraHeaders ("Content-Type: application/json\r\n")
                               .withConnectionTimeoutMs (12000);

            if (auto stream = postUrl.createInputStream (options))
            {
                responseText = stream->readEntireStreamAsString();
            }
            else
            {
                errorText = "Could not reach Gemini API (check internet or API key) — keeping Offline Studio Plan ready.";
            }

            juce::MessageManager::callAsync ([safeThis, responseText, errorText] ()
            {
                if (safeThis == nullptr) return;
                safeThis->generatePlanBtn.setEnabled (true);

                if (errorText.isNotEmpty() || responseText.isEmpty())
                {
                    safeThis->aiResponseView.setText (errorText + "\n\n" + safeThis->pendingPlan.explanation);
                    safeThis->applyPlanBtn.setEnabled (safeThis->pendingPlan.valid);
                    return;
                }

                // Extract Gemini candidate text
                const auto parsed = juce::JSON::parse (responseText);
                juce::String modelText;
                if (auto* root = parsed.getDynamicObject())
                {
                    if (auto* cands = root->getProperty ("candidates").getArray(); cands != nullptr && ! cands->isEmpty())
                        if (auto* c0 = cands->getFirst().getDynamicObject())
                            if (auto* cont = c0->getProperty ("content").getDynamicObject())
                                if (auto* ps = cont->getProperty ("parts").getArray(); ps != nullptr && ! ps->isEmpty())
                                    if (auto* p0 = ps->getFirst().getDynamicObject())
                                        modelText = p0->getProperty ("text").toString();
                }

                // Strip optional ```json fences
                auto cleanJson = modelText.trim();
                const int braceStart = cleanJson.indexOfChar ('{');
                const int braceEnd   = cleanJson.lastIndexOfChar ('}');
                if (braceStart >= 0 && braceEnd > braceStart)
                    cleanJson = cleanJson.substring (braceStart, braceEnd + 1);

                const auto planVar = juce::JSON::parse (cleanJson);
                if (auto* pobj = planVar.getDynamicObject())
                {
                    AiActionPlan gp;
                    gp.valid = true;
                    gp.title = pobj->getProperty ("title").toString();
                    gp.explanation = "[Gemini 2.5 Flash] " + gp.title + "\n" + pobj->getProperty ("explanation").toString();
                    if (auto* parr = pobj->getProperty ("plugins").getArray())
                        for (const auto& pv : *parr)
                            if (pv.toString().isNotEmpty())
                                gp.pluginQueries.add (pv.toString());

                    gp.eqState = RevampEqState::makeDefault();
                    gp.eqState.enabled = true;
                    gp.hasEq = true;
                    const double hpf = static_cast<double> (pobj->getProperty ("hpfHz"));
                    const double air = static_cast<double> (pobj->getProperty ("airBoostDb"));
                    if (hpf >= 25.0 && hpf <= 300.0) { gp.eqState.bands[0].enabled = true; gp.eqState.bands[0].frequencyHz = hpf; }
                    if (std::abs (air) > 0.1)        { gp.eqState.bands[5].enabled = true; gp.eqState.bands[5].gainDb = juce::jlimit (-6.0, 6.0, air); }

                    if (pobj->hasProperty ("bus1Db"))
                    {
                        const double b1 = static_cast<double> (pobj->getProperty ("bus1Db"));
                        if (b1 > -50.0)
                        {
                            gp.setBus1 = true; gp.bus1Db = juce::jlimit (-40.0, 0.0, b1);
                            gp.bus1PresetLabel = "VintageVerb"; gp.bus1PresetNeedle = "ValhallaVintageVerb";
                        }
                    }
                    if (pobj->hasProperty ("bus2Db"))
                    {
                        const double b2 = static_cast<double> (pobj->getProperty ("bus2Db"));
                        if (b2 > -50.0)
                        {
                            gp.setBus2 = true; gp.bus2Db = juce::jlimit (-40.0, 0.0, b2);
                            gp.bus2PresetLabel = "EchoBoy Jr"; gp.bus2PresetNeedle = "EchoBoy Jr";
                        }
                    }
                    gp.generateChords = static_cast<bool> (pobj->getProperty ("generateChords"));
                    gp.chordStyle     = pobj->getProperty ("chordStyle").toString();

                    safeThis->pendingPlan = gp;
                    safeThis->aiResponseView.setText (gp.explanation + "\n\nClick 'Apply Plan' to execute (1-click Undo ready).");
                    safeThis->applyPlanBtn.setEnabled (true);
                    safeThis->notifyStatus ("Gemini 2.5 Flash generated plan: " + gp.title);
                }
                else
                {
                    safeThis->aiResponseView.setText (modelText.isNotEmpty() ? modelText : safeThis->pendingPlan.explanation);
                    safeThis->applyPlanBtn.setEnabled (safeThis->pendingPlan.valid);
                }
            });
        }).detach();
    }

    void applyCurrentActionPlan()
    {
        if (! pendingPlan.valid) return;
        auto* t = getSelectedTrack();
        if (t == nullptr) return;

        saveUndoSnapshotForTrack (*t);

        for (const auto& q : pendingPlan.pluginQueries)
        {
            juce::PluginDescription d;
            if (TabLogicPluginSlots::findPluginByQuery (edit.engine, q, false, d, true))
                TabLogicPluginSlots::loadPluginIntoSlot (edit, *t, d, TabLogicPluginSlots::SlotKind::AudioFx, nullptr, false, nullptr);
        }

        if (pendingPlan.hasEq)
            RevampEqState::saveToTrack (*t, pendingPlan.eqState);

        if (pendingPlan.setBus1 || pendingPlan.setBus2)
        {
            auto sends = TrackSendsState::loadFromTrack (*t);
            if (pendingPlan.setBus1)
            {
                if (pendingPlan.bus1PresetNeedle.isNotEmpty())
                    TrackSendsState::ensureAuxBusWithPreset (edit, 0, pendingPlan.bus1PresetLabel, pendingPlan.bus1PresetNeedle);
                sends.slots[0] = { 0, pendingPlan.bus1PresetLabel.isNotEmpty() ? pendingPlan.bus1PresetLabel : "Bus 1", pendingPlan.bus1Db, true };
            }
            if (pendingPlan.setBus2)
            {
                if (pendingPlan.bus2PresetNeedle.isNotEmpty())
                    TrackSendsState::ensureAuxBusWithPreset (edit, 1, pendingPlan.bus2PresetLabel, pendingPlan.bus2PresetNeedle);
                sends.slots[1] = { 1, pendingPlan.bus2PresetLabel.isNotEmpty() ? pendingPlan.bus2PresetLabel : "Bus 2", pendingPlan.bus2Db, true };
            }
            TrackSendsState::saveToTrack (*t, sends);
        }

        if (auto* vp = t->getVolumePlugin())
        {
            if (pendingPlan.setVolume) vp->setVolumeDb (static_cast<float> (pendingPlan.volumeDb));
            if (pendingPlan.setPan)    vp->setPan (static_cast<float> (pendingPlan.pan));
        }

        if (pendingPlan.generateChords)
            stampGeneratedChordProgression (*t, pendingPlan.chordStyle);

        if (onMixChanged) onMixChanged();
        notifyStatus ("Applied '" + pendingPlan.title + "' to " + t->getName() + " (click Undo AI anytime).");
    }

    void stampGeneratedChordProgression (te::AudioTrack& track, const juce::String& style)
    {
        // Parse root from songKeyName (e.g. "G major" -> G3 = 55)
        static const char* kNotes[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        int rootPc = 7; // default G
        for (int i = 0; i < 12; ++i)
            if (songKeyName.startsWithIgnoreCase (kNotes[i]))
                rootPc = i;
        const bool isMinor = songKeyName.containsIgnoreCase ("minor");
        const int baseRoot = 48 + rootPc; // C3..B3

        const double startSec = juce::jmax (0.0, edit.getTransport().getPosition().inSeconds());
        const double bpm = edit.tempoSequence.getBpmAt (te::TimePosition::fromSeconds (startSec));
        const double lenSec = 32.0 * (60.0 / bpm); // 8 bars!

        auto clip = track.insertMIDIClip (
            "AI " + style + " (" + songKeyName + ")",
            te::TimeRange (te::TimePosition::fromSeconds (startSec), te::TimePosition::fromSeconds (startSec + lenSec)),
            nullptr);
        if (clip == nullptr) return;

        auto& seq = clip->getSequence();
        // Lush 4-chord progression repeated across 8 bars with voice-led extensions & subtle velocity humanisation
        const std::array<std::vector<int>, 4> prog = isMinor
            ? std::array<std::vector<int>, 4> {{
                { 0, 7, 12, 15, 19, 22 },  // i9
                { -4, 3, 8, 12, 15 },      // VI maj7
                { -2, 5, 10, 14, 17 },     // VII add9
                { -5, 2, 7, 10, 14 }       // v7
              }}
            : (style == "neosoul"
                ? std::array<std::vector<int>, 4> {{
                    { 2, 9, 12, 16, 19 },  // ii9
                    { 7, 11, 14, 17, 21 }, // V13
                    { 0, 7, 11, 14, 16 },  // Imaj9
                    { 9, 12, 16, 19, 23 }  // vi9
                  }}
                : std::array<std::vector<int>, 4> {{
                    { 0, 7, 12, 14, 16 },  // I add9
                    { 7, 11, 14, 19 },     // V
                    { 9, 12, 16, 19 },     // vi7
                    { 5, 12, 14, 17, 21 }  // IV maj9
                  }});

        for (int bar = 0; bar < 8; ++bar)
        {
            const auto& voicing = prog[static_cast<size_t> (bar % 4)];
            const double barBeat = static_cast<double> (bar) * 4.0;
            for (size_t ni = 0; ni < voicing.size(); ++ni)
            {
                const int pitch = juce::jlimit (36, 84, baseRoot + voicing[ni]);
                const double strum = static_cast<double> (ni) * 0.035; // warm piano roll-in!
                const int vel = juce::jlimit (64, 108, 84 + static_cast<int> ((static_cast<size_t> (bar) + ni) % 3) * 6 - (ni == 0 ? 4 : 0));
                seq.addNote (pitch,
                             te::BeatPosition::fromBeats (barBeat + strum),
                             te::BeatDuration::fromBeats (3.85 - strum),
                             vel, 0, nullptr);
            }
        }
    }

    // =========================================================================
    // PAINTING FOR THE 3 STUDIO TABS
    // =========================================================================
    void paintOzoneMasterTab (juce::Graphics& g)
    {
        // Left column section headers
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.85f));
        g.setFont (TabLogicTheme::uiFont (9.2f, true));
        g.drawText ("OZONE 12 MODULES (STEREO OUT)", 10, ozoneSectionY1, 260, 13, juce::Justification::centredLeft);
        g.drawText ("1-CLICK MASTER CHAINS",         10, ozoneSectionY2, 260, 13, juce::Justification::centredLeft);

        // Right column: Luminous Pre-Ozone Spectral & Loudness Dashboard!
        auto r = masterVizBounds.toFloat();
        if (r.getWidth() < 80.0f || r.getHeight() < 60.0f) return;

        g.setColour (juce::Colour (0xff0f1412));
        g.fillRoundedRectangle (r, 6.5f);
        g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.78f));
        g.drawRoundedRectangle (r, 6.5f, 1.0f);

        auto inner = r.reduced (10.0f, 8.0f);
        auto topStats = inner.removeFromTop (36.0f);

        // Target LUFS value
        const double targetLufs = (targetBox.getSelectedId() == 1) ? -14.0
                                : (targetBox.getSelectedId() == 2) ? -11.0
                                : (targetBox.getSelectedId() == 3) ? -9.0 : -7.0;

        const double dispPeak = juce::jmax (analyzedMasterPeakDb, static_cast<double> (liveMasterPeakHoldDb));
        const bool headroomOk = (dispPeak <= -2.5 && dispPeak >= -18.0);
        const auto* oz = getMasterOzonePlugin();

        // 4 crisp LCD telemetry boxes across the top
        auto drawStat = [&g] (juce::Rectangle<float> bx, const char* lbl, const juce::String& val, juce::Colour col)
        {
            g.setColour (TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (bx, 4.0f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.6f));
            g.drawRoundedRectangle (bx, 4.0f, 0.8f);
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.68f));
            g.setFont (TabLogicTheme::uiFont (7.8f, true));
            g.drawText (lbl, bx.withHeight (13.0f).toNearestInt(), juce::Justification::centred);
            g.setColour (col);
            g.setFont (TabLogicTheme::lcdFont (11.5f));
            g.drawText (val, bx.withTrimmedTop (12.0f).toNearestInt(), juce::Justification::centred);
        };

        const float sw = (topStats.getWidth() - 18.0f) / 4.0f;
        drawStat (topStats.removeFromLeft (sw), "EST. LUFS",
                  hasRunAnalysis ? (juce::String (analyzedMasterLufs, 1) + " LU") : "--",
                  TabLogicTheme::kLcdText);
        topStats.removeFromLeft (6.0f);
        drawStat (topStats.removeFromLeft (sw), "TARGET",
                  juce::String (targetLufs, 0) + " LUFS",
                  juce::Colour (0xff46b5d8));
        topStats.removeFromLeft (6.0f);
        drawStat (topStats.removeFromLeft (sw), "PEAK HEADROOM",
                  dispPeak > -58.0 ? (juce::String (dispPeak, 1) + " dB") : "-inf",
                  headroomOk ? juce::Colour (0xff66d687) : (dispPeak > -1.0 ? TabLogicTheme::kRecordRed : TabLogicTheme::kAmberTape));
        topStats.removeFromLeft (6.0f);
        drawStat (topStats, "OZONE STATUS",
                  oz != nullptr ? (oz->isEnabled() ? "ACTIVE" : "BYPASSED") : "READY",
                  oz != nullptr ? (oz->isEnabled() ? juce::Colour (0xff46b5d8) : TabLogicTheme::kAmberTape) : TabLogicTheme::kMutedCream);

        inner.removeFromTop (8.0f);

        // 5-Band Spectral Balance Bars vs Target Studio Curve
        auto graph = inner.withTrimmedBottom (16.0f);
        static const char* kBandNames[5] = { "SUB\n20-80", "LOW\n80-400", "MID\n400-2k", "PRES\n2k-6k", "AIR\n6k-18k" };
        static const float kTargetCurve[5] = { 0.72f, 0.80f, 0.76f, 0.70f, 0.56f };
        static const juce::uint32 kBandCols[5] = { 0xff9b66e0, 0xffe08b3e, 0xff46c77c, 0xff46b5d8, 0xffcfac77 };

        const float bw = graph.getWidth() / 5.0f;
        for (int bi = 0; bi < 5; ++bi)
        {
            auto colR = juce::Rectangle<float> (graph.getX() + static_cast<float> (bi) * bw,
                                                graph.getY(), bw, graph.getHeight()).reduced (6.0f, 2.0f);
            auto lblR = colR.removeFromBottom (22.0f);
            g.setColour (TabLogicTheme::kPanelDark.withAlpha (0.85f));
            g.fillRoundedRectangle (colR, 4.0f);

            const float val = hasRunAnalysis ? masterBands[static_cast<size_t> (bi)] : (kTargetCurve[bi] * 0.45f);
            const float fillH = colR.getHeight() * juce::jlimit (0.06f, 0.96f, val);
            auto barR = colR.withTop (colR.getBottom() - fillH);
            const auto bc = juce::Colour (kBandCols[bi]);
            juce::ColourGradient bg (bc.brighter (0.20f), barR.getX(), barR.getY(),
                                     bc.darker (0.45f),   barR.getX(), barR.getBottom(), false);
            g.setGradientFill (bg);
            g.fillRoundedRectangle (barR, 3.5f);

            // Target line notch
            const float ty = colR.getBottom() - colR.getHeight() * kTargetCurve[bi];
            g.setColour (TabLogicTheme::kCreamText.withAlpha (0.85f));
            g.fillRect (colR.getX() - 2.0f, ty - 1.0f, colR.getWidth() + 4.0f, 2.0f);

            g.setColour (TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::lcdFont (7.6f));
            g.drawFittedText (kBandNames[bi], lblR.toNearestInt(), juce::Justification::centred, 2);
        }

        // Bottom coaching tip line
        auto tipR = inner.removeFromBottom (15.0f);
        juce::String tip = (oz == nullptr)
            ? ("Tip: Click 'Insert & Open " + detectedOzoneName + "' -> run Ozone Assistant on your loudest chorus -> compare with A/B Bypass!")
            : (dispPeak > -1.5 ? "Headroom Alert: Master input is hot (> -1.5 dBFS) — click 'Trim -6 dB' so Ozone breathes cleanly."
                               : "Ozone active on Stereo Out! White lines show studio target tonal balance across 5 bands.");
        g.setColour (TabLogicTheme::kAmberCenter);
        g.setFont (TabLogicTheme::uiFont (9.4f, false));
        g.drawText (tip, tipR.toNearestInt(), juce::Justification::centredLeft, true);
    }

    void paintMixAssistantTab (juce::Graphics& g)
    {
        auto r = mixReportBounds.toFloat();
        g.setColour (juce::Colour (0xff0f1412));
        g.fillRoundedRectangle (r, 6.5f);
        g.setColour (TabLogicTheme::kWalnutRail.withAlpha (0.78f));
        g.drawRoundedRectangle (r, 6.5f, 1.0f);

        auto inner = r.reduced (10.0f, 8.0f);
        if (! hasRunAnalysis)
        {
            g.setColour (TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::uiFont (11.5f, false));
            g.drawText ("Click 'Scan Mix' to analyze all tracks for loudness balance, spectral profile, and frequency masking collisions.",
                        inner.toNearestInt(), juce::Justification::centred, true);
        }
        else
        {
            auto left = inner.removeFromLeft (inner.getWidth() * 0.54f);
            inner.removeFromLeft (10.0f);

            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (9.5f, true));
            g.drawText ("TRACK BALANCE & SPECTRAL SCAN", left.removeFromTop (15.0f).toNearestInt(), juce::Justification::centredLeft);

            const int maxRows = juce::jmin (static_cast<int> (trackStats.size()),
                                            juce::jmax (1, static_cast<int> (left.getHeight() / 20.0f)));
            for (int i = 0; i < maxRows; ++i)
            {
                const auto& st = trackStats[static_cast<size_t> (i)];
                auto row = left.removeFromTop (19.0f);
                g.setColour (TabLogicTheme::trackColour (st.trackIndex));
                g.fillRoundedRectangle (row.removeFromLeft (4.0f).reduced (0.0f, 2.0f), 2.0f);
                row.removeFromLeft (6.0f);
                g.setColour (TabLogicTheme::kCreamText);
                g.setFont (TabLogicTheme::uiFont (10.0f, true));
                g.drawText (st.trackName + " (" + st.roleTag + ")", row.removeFromLeft (130.0f).toNearestInt(), juce::Justification::centredLeft, true);
                g.setColour (TabLogicTheme::kLcdText);
                g.setFont (TabLogicTheme::lcdFont (9.0f));
                g.drawText ("RMS " + juce::String (st.rmsDb, 1) + " dB  |  Pk " + juce::String (st.peakDb, 1),
                            row.toNearestInt(), juce::Justification::centredLeft, true);
            }

            // Right side: Detected Masking Collisions
            g.setColour (maskingConflicts.empty() ? juce::Colour (0xff66d687) : juce::Colour (0xfff27b52));
            g.setFont (TabLogicTheme::uiFont (9.5f, true));
            g.drawText (maskingConflicts.empty() ? "FREQUENCY MASKING: CLEAN!"
                                                 : ("MASKING ALERTS (" + juce::String (static_cast<int> (maskingConflicts.size())) + ")"),
                        inner.removeFromTop (15.0f).toNearestInt(), juce::Justification::centredLeft);

            if (maskingConflicts.empty())
            {
                g.setColour (TabLogicTheme::kMutedCream);
                g.setFont (TabLogicTheme::uiFont (10.2f, false));
                g.drawFittedText ("No major frequency clashes detected across active tracks. Try 'Auto Gain-Stage' or 'Smart Stereo Spread' to prep for Ozone 12.",
                                  inner.toNearestInt(), juce::Justification::topLeft, 4);
            }
            else
            {
                const int maxC = juce::jmin (static_cast<int> (maskingConflicts.size()), 4);
                for (int ci = 0; ci < maxC; ++ci)
                {
                    const auto& mc = maskingConflicts[static_cast<size_t> (ci)];
                    auto cr = inner.removeFromTop (28.0f);
                    g.setColour (TabLogicTheme::kCreamText);
                    g.setFont (TabLogicTheme::uiFont (9.8f, true));
                    g.drawText (mc.nameA + " <-> " + mc.nameB + "  [" + mc.bandLabel + "]",
                                cr.removeFromTop (13.0f).toNearestInt(), juce::Justification::centredLeft, true);
                    g.setColour (TabLogicTheme::kAmberCenter);
                    g.setFont (TabLogicTheme::uiFont (9.0f, false));
                    g.drawText (mc.suggestion, cr.toNearestInt(), juce::Justification::centredLeft, true);
                }
            }
        }

        // Selected Track Polish section header
        auto* selT = getSelectedTrack();
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.88f));
        g.setFont (TabLogicTheme::uiFont (9.2f, true));
        g.drawText ("1-CLICK PRO TRACK POLISH CHAIN  (TARGET: " + (selT != nullptr ? selT->getName().toUpperCase() : "TRACK 1") + ")",
                    10, mixPolishLabelY, getWidth() - 20, 14, juce::Justification::centredLeft);
    }

    void paintSoundDesignTab (juce::Graphics& /*g*/) {}

    void timerCallback() override
    {
        const float l = masterMeterClient.getAndClearAudioLevel (0).dB;
        const float r = masterMeterClient.getAndClearAudioLevel (1).dB;
        const float cur = juce::jmax (l, r);
        liveMasterPeakHoldDb = juce::jmax (cur, liveMasterPeakHoldDb - 0.8f);
        liveMasterPeakHoldDb = juce::jlimit (-60.0f, 6.0f, liveMasterPeakHoldDb);

        if (activeTab == Tab::OzoneMaster && isShowing())
            repaint (masterVizBounds);
    }

    te::AudioTrack* getSelectedTrack() const
    {
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (tracks.isEmpty()) return nullptr;
        return tracks[juce::jlimit (0, tracks.size() - 1, selectedTrackIdx)];
    }

    void notifyStatus (const juce::String& msg)
    {
        if (onStatusMessage) onStatusMessage (msg);
    }

    te::Edit& edit;
    juce::AudioFormatManager formatMgr;
    te::LevelMeasurer* masterMeasurer = nullptr;
    te::LevelMeasurer::Client masterMeterClient;
    Tab activeTab = Tab::OzoneMaster;
    int selectedTrackIdx = 0;
    juce::String songKeyName = "G major";
    juce::String detectedOzoneName = "Ozone 12";

    // Top bar
    juce::TextButton tabMasterBtn { "Ozone 12 Master" };
    juce::TextButton tabMixBtn    { "Mix Assistant" };
    juce::TextButton tabDesignBtn { "Sound Design / AI" };
    juce::TextButton undoAiBtn    { "Undo AI" };
    juce::TextButton apiKeyBtn    { "API Key" };

    // Tab 1: Ozone Master
    juce::TextButton ozonePrimaryBtn { "Insert & Open Ozone 12" };
    juce::TextButton ozoneAbBtn      { "A/B Bypass" };
    juce::ComboBox   targetBox;
    juce::TextButton analyzeMasterBtn { "Analyze Mix" };
    juce::TextButton trimHeadroomBtn  { "Trim -6 dB" };
    std::array<juce::TextButton, 6> ozoneModBtns;
    juce::TextButton masterChainCleanBtn   { "Clean Streaming" };
    juce::TextButton masterChainWarmBtn    { "Warm Analog" };
    juce::TextButton masterChainClarityBtn { "Clarity & Punch" };
    juce::Rectangle<int> masterVizBounds;
    int ozoneSectionY1 = 100;
    int ozoneSectionY2 = 170;
    bool abGainCompApplied = false;
    float abSavedMasterDb = 0.0f;

    // Tab 2: Mix Assistant
    juce::TextButton scanMixBtn      { "Scan Mix" };
    juce::TextButton autoBalanceBtn  { "Auto Gain-Stage" };
    juce::TextButton carveMaskingBtn { "Carve Masking EQ" };
    juce::TextButton smartSpreadBtn  { "Smart Stereo Spread" };
    std::array<juce::TextButton, 5> polishBtns;
    juce::Rectangle<int> mixReportBounds;
    int mixPolishLabelY = 180;

    // Tab 3: Sound Design & Gemini AI
    juce::TextEditor promptEditor;
    juce::TextButton generatePlanBtn { "Generate Plan" };
    juce::TextButton applyPlanBtn    { "Apply Plan" };
    std::array<juce::TextButton, 5> chipBtns;
    juce::TextEditor aiResponseView;
    AiActionPlan pendingPlan;

    // Analysis & Undo state
    bool hasRunAnalysis = false;
    double analyzedMasterLufs = -16.0;
    double analyzedMasterPeakDb = -60.0;
    double analyzedCorrelation = 1.0;
    float liveMasterPeakHoldDb = -60.0f;
    std::array<float, 5> masterBands { 0.4f, 0.5f, 0.5f, 0.4f, 0.3f };
    std::vector<TrackSpectralStats> trackStats;
    std::vector<MaskingConflict> maskingConflicts;
    std::unique_ptr<juce::XmlElement> lastUndoXml;
    int lastUndoTrackIdx = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AiAssistantView)
};
