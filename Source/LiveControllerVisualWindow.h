#pragma once

#include <JuceHeader.h>
#include "TabLogicLookAndFeel.h"
#include "LiveMidiMapper.h"
#include "LiveKeysEngine.h"

#include <array>
#include <functional>
#include <set>
#include <vector>

/**
 * Interactive Hardware MIDI Controller Visual Replica Window for Prosody Stage:
 *  - Tab 1: Novation Launch Control XL 3 (OLED display, 24 endless encoders in 3x8 rows with RGB LEDs,
 *           8 60mm faders, 16 RGB buttons, Novation Components integration + 1-click CC remapping!)
 *  - Tab 2: Roland JUNO-DS88 (Classic black/red chassis, OLED display, 4 Sound Modify knobs with 3 switchable
 *           banks, 4 Level Sliders, 8 Phrase Pads, Sustain/Expr Pedal indicators & 88-key zone bar!)
 *  - Tab 3: Nektar Keys + Pedals (4 Faders, 4 Pots, Sustain & Volume/Expression pedal meters!)
 *
 * Every knob, fader, and button shows its EXACT current Prosody Stage mapping, responds LIVE when you
 * move physical controls (or drag/click with mouse!), and lets you click any control to remap it instantly!
 */
class LiveHardwareControllerMapView : public juce::Component,
                                      private juce::Timer
{
public:
    enum class ControllerTab { LaunchControlXL3 = 0, RolandJunoDS88 = 1, NektarKeys = 2, KorgNanoKontrol2 = 3, ArturiaKeyLab = 4 };

    struct ControlSpec
    {
        enum class Shape { Encoder, Fader, Button };
        Shape shape = Shape::Encoder;
        juce::Rectangle<float> bounds;
        int cc = 0;                 // MIDI CC number (or note number when isNote=true)
        bool isNote = false;
        juce::String hwLabel;       // Physical printed label on hardware (e.g. "ENC 1", "FADER 1", "PAD 1")
        juce::String defaultTarget; // e.g. "macro:0", "lvol:0", "layer:0", "scene:0", "droneFilter"
        juce::String defaultName;   // Human label (e.g. "BRIGHT", "L1 PIANO")
        juce::Colour ledColour = TabLogicTheme::kAmberTape;
    };

    std::function<void (const juce::String& targetId, float norm0to1)> onVirtualControlMoved;
    std::function<void ()> onMappingsChanged;

    LiveHardwareControllerMapView (ControllerTab initialTab = ControllerTab::LaunchControlXL3)
        : activeTab (initialTab)
    {
        auto styleTab = [this] (juce::TextButton& b, ControllerTab t)
        {
            b.onClick = [this, t] { setActiveTab (t); };
            addAndMakeVisible (b);
        };
        styleTab (tabXl3Btn,    ControllerTab::LaunchControlXL3);
        styleTab (tabJunoBtn,   ControllerTab::RolandJunoDS88);
        styleTab (tabNektarBtn, ControllerTab::NektarKeys);
        styleTab (tabNanoBtn,   ControllerTab::KorgNanoKontrol2);
        styleTab (tabKeylabBtn, ControllerTab::ArturiaKeyLab);

        applyPresetBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent.darker (0.15f));
        applyPresetBtn.onClick = [this] { applyCurrentHardwareDefaultsToMapper(); };
        addAndMakeVisible (applyPresetBtn);

        componentsBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        componentsBtn.setTooltip ("Open the Novation Components desktop app (/Applications/Components.app) to edit Launch Control XL 3 Custom Modes & OLED names");
        componentsBtn.onClick = []
        {
            const juce::File candidates[] = {
                juce::File ("/Applications/Components.app"),
                juce::File ("/Applications/Novation Components.app"),
                juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Applications/Components.app")
            };
            for (const auto& app : candidates)
            {
                if (app.exists())
                {
                    juce::ChildProcess proc;
                    if (proc.start (juce::StringArray { "/usr/bin/open", "-a", app.getFullPathName() }))
                        return;
                    if (app.startAsProcess())
                        return;
                }
            }
            juce::URL ("https://components.novationmusic.com/").launchInDefaultBrowser();
        };
        addAndMakeVisible (componentsBtn);

        junoBankBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff8c2d26));
        junoBankBtn.setTooltip ("Cycle Roland JUNO-DS88 4-Knob Bank (Patch / EQ / Assign 1-4)");
        junoBankBtn.onClick = [this]
        {
            junoKnobBank = (junoKnobBank + 1) % 3;
            static const char* kBankTxt[3] = { "Knob Bank: PATCH", "Knob Bank: EQ / FX", "Knob Bank: ASSIGN 1-4" };
            junoBankBtn.setButtonText (kBankTxt[junoKnobBank]);
            rebuildLayout();
            repaint();
        };
        addAndMakeVisible (junoBankBtn);

        setActiveTab (initialTab);
        startTimerHz (24);
        setSize (1040, 620);
    }

    ~LiveHardwareControllerMapView() override { stopTimer(); }

    void setActiveTab (ControllerTab tab)
    {
        activeTab = tab;
        auto mark = [] (juce::TextButton& b, bool on, juce::Colour col)
        {
            b.setColour (juce::TextButton::buttonColourId, on ? col : TabLogicTheme::kPanelDark);
            b.setColour (juce::TextButton::textColourOffId, on ? TabLogicTheme::kLcdText : TabLogicTheme::kMutedCream);
        };
        mark (tabXl3Btn,    tab == ControllerTab::LaunchControlXL3, juce::Colour (0xff275d73));
        mark (tabJunoBtn,   tab == ControllerTab::RolandJunoDS88,   juce::Colour (0xff9c3028));
        mark (tabNektarBtn, tab == ControllerTab::NektarKeys,       TabLogicTheme::kAmberTape.darker (0.25f));
        mark (tabNanoBtn,   tab == ControllerTab::KorgNanoKontrol2, juce::Colour (0xff366e56));
        mark (tabKeylabBtn, tab == ControllerTab::ArturiaKeyLab,    juce::Colour (0xff67468c));

        componentsBtn.setVisible (tab == ControllerTab::LaunchControlXL3);
        junoBankBtn.setVisible   (tab == ControllerTab::RolandJunoDS88);
        applyPresetBtn.setButtonText (tab == ControllerTab::LaunchControlXL3 ? "Apply XL 3 Map"
                                    : (tab == ControllerTab::RolandJunoDS88  ? "Apply JUNO-DS88 Map"
                                    : (tab == ControllerTab::KorgNanoKontrol2 ? "Apply nanoKONTROL2"
                                    : (tab == ControllerTab::ArturiaKeyLab    ? "Apply KeyLab Map"
                                                                              : "Apply Nektar Map"))));
        rebuildLayout();
        repaint();
    }

    /** Call from Prosody Stage whenever live MIDI CC values update so virtual controls mirror hardware! */
    void notifyLiveCc (int cc, float norm0to1)
    {
        if (cc >= 0 && cc < 128)
        {
            ccValues[static_cast<size_t> (cc)] = juce::jlimit (0.0f, 1.0f, norm0to1);
            lastTouchedCc = cc;
            lastTouchedMs = juce::Time::getMillisecondCounter();
            for (const auto& c : controls)
            {
                if (! c.isNote && c.cc == cc)
                {
                    oledLine1 = resolveDisplayLabel (c);
                    oledLine2 = "CC " + juce::String (cc) + "   |   " + juce::String (juce::roundToInt (norm0to1 * 100.0f)) + "%";
                    break;
                }
            }
        }
    }

    void resized() override
    {
        auto top = getLocalBounds().removeFromTop (44).reduced (10, 8);
        tabXl3Btn.setBounds    (top.removeFromLeft (158)); top.removeFromLeft (4);
        tabJunoBtn.setBounds   (top.removeFromLeft (134)); top.removeFromLeft (4);
        tabNektarBtn.setBounds (top.removeFromLeft (98));  top.removeFromLeft (4);
        tabNanoBtn.setBounds   (top.removeFromLeft (124)); top.removeFromLeft (4);
        tabKeylabBtn.setBounds (top.removeFromLeft (120));

        applyPresetBtn.setBounds (top.removeFromRight (146)); top.removeFromRight (5);
        componentsBtn.setBounds  (top.removeFromRight (156));
        junoBankBtn.setBounds    (componentsBtn.getBounds());

        rebuildLayout();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg.darker (0.25f));

        auto chassis = getLocalBounds().withTrimmedTop (48).withTrimmedBottom (24).reduced (14, 4).toFloat();
        if (activeTab == ControllerTab::LaunchControlXL3)
            paintLaunchControlXL3Chassis (g, chassis);
        else if (activeTab == ControllerTab::RolandJunoDS88)
            paintJunoDS88Chassis (g, chassis);
        else if (activeTab == ControllerTab::KorgNanoKontrol2)
            paintNanoKontrol2Chassis (g, chassis);
        else if (activeTab == ControllerTab::ArturiaKeyLab)
            paintArturiaKeyLabChassis (g, chassis);
        else
            paintNektarChassis (g, chassis);

        const uint32_t nowMs = juce::Time::getMillisecondCounter();

        // Paint every hardware control with live value + mapped Prosody Stage label!
        for (int i = 0; i < static_cast<int> (controls.size()); ++i)
        {
            const auto& c = controls[static_cast<size_t> (i)];
            const float val = (! c.isNote && c.cc >= 0 && c.cc < 128) ? ccValues[static_cast<size_t> (c.cc)] : 0.5f;
            const bool isRecent = (! c.isNote && c.cc == lastTouchedCc && (nowMs - lastTouchedMs) < 1600);
            const bool isHov = (i == hoveredIdx);
            const auto mappedName = resolveDisplayLabel (c);
            StageMidiMapping tmpMap;
            const bool hasCustomMap = findMappingForCc (c.cc, tmpMap);

            if (c.shape == ControlSpec::Shape::Encoder)
                paintEncoder (g, c, val, mappedName, isRecent || isHov, hasCustomMap);
            else if (c.shape == ControlSpec::Shape::Fader)
                paintFader (g, c, val, mappedName, isRecent || isHov, hasCustomMap);
            else
                paintHardwareButton (g, c, val >= 0.5f, mappedName, isRecent || isHov, hasCustomMap);
        }

        // Bottom subtle instruction strip
        auto hint = getLocalBounds().removeFromBottom (18).reduced (16, 0);
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.72f));
        g.setFont (TabLogicTheme::uiFont (9.8f, false));
        const juce::String tip = (activeTab == ControllerTab::LaunchControlXL3)
            ? "Drag any knob/fader to test live | Right-click to remap CC (incl. all 12 FX knobs!) | Put XL 3 in Custom Mode 1 (Novation Components)"
            : (activeTab == ControllerTab::RolandJunoDS88
                   ? "Press [DAW CONTROL] on JUNO-DS88 (or Patch/Assign CCs) | Drag sliders/knobs to test | Right-click any control to remap"
            : (activeTab == ControllerTab::KorgNanoKontrol2
                   ? "Korg nanoKONTROL2 Standard CC Mode (Knobs CC16-23, Faders CC0-7, S/M CC32-47) | Drag to test | Right-click to remap"
            : (activeTab == ControllerTab::ArturiaKeyLab
                   ? "Arturia KeyLab Mk3 / Essential User Mode | 9 Encoders mapped to FX Knobs + Drone Filter, 9 Faders to Layers & FX | Right-click to remap"
                   : "Drag any Nektar fader/knob/pedal to test live | Right-click any control to remap to any Stage FX knob, macro, or layer")));
        g.drawText (tip, hint, juce::Justification::centredLeft, true);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int hit = hitTestControl (e.position);
        if (hit != hoveredIdx) { hoveredIdx = hit; repaint(); }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int hit = hitTestControl (e.position);
        if (hit < 0) return;
        const auto& c = controls[static_cast<size_t> (hit)];

        if (e.mods.isPopupMenu())
        {
            openRemapMenu (c);
            return;
        }

        if (c.shape == ControlSpec::Shape::Button)
        {
            const float next = (ccValues[static_cast<size_t> (c.cc)] >= 0.5f) ? 0.0f : 1.0f;
            dispatchVirtualControl (c, next);
            repaint();
            return;
        }

        draggingIdx = hit;
        dragStartY = e.y;
        dragStartVal = ccValues[static_cast<size_t> (c.cc)];
        if (c.shape == ControlSpec::Shape::Fader)
            updateFaderFromY (c, e.position.y);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (draggingIdx < 0 || draggingIdx >= static_cast<int> (controls.size())) return;
        const auto& c = controls[static_cast<size_t> (draggingIdx)];
        if (c.shape == ControlSpec::Shape::Fader)
        {
            updateFaderFromY (c, e.position.y);
        }
        else if (c.shape == ControlSpec::Shape::Encoder)
        {
            const float v = juce::jlimit (0.0f, 1.0f, dragStartVal + static_cast<float> (dragStartY - e.y) * 0.008f);
            dispatchVirtualControl (c, v);
        }
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { draggingIdx = -1; }

private:
    void timerCallback() override
    {
        // Keep Sustain/Expression pedal & OLED chord/activity live!
        repaint();
    }

    int hitTestControl (juce::Point<float> p) const
    {
        for (int i = 0; i < static_cast<int> (controls.size()); ++i)
            if (controls[static_cast<size_t> (i)].bounds.expanded (2.0f).contains (p))
                return i;
        return -1;
    }

    void updateFaderFromY (const ControlSpec& c, float py)
    {
        const float top = c.bounds.getY() + 14.0f;
        const float bot = c.bounds.getBottom() - 26.0f;
        const float norm = juce::jlimit (0.0f, 1.0f, 1.0f - (py - top) / juce::jmax (10.0f, bot - top));
        dispatchVirtualControl (c, norm);
    }

    bool findMappingForCc (int cc, StageMidiMapping& outMap) const
    {
        const auto maps = StageMidiMapper::instance().getAllMappings();
        for (const auto& m : maps)
        {
            if (m.ccNumber == cc)
            {
                outMap = m;
                return true;
            }
        }
        return false;
    }

    juce::String resolveDisplayLabel (const ControlSpec& c) const
    {
        if (c.defaultTarget == "sustain")
            return c.defaultName;
        if (activeTab == appliedHardwareTab || customRemappedCcs.count (c.cc) > 0)
        {
            StageMidiMapping m;
            if (findMappingForCc (c.cc, m))
                return m.label;
        }
        return c.defaultName;
    }

    juce::String resolveTargetId (const ControlSpec& c) const
    {
        if (activeTab == appliedHardwareTab || customRemappedCcs.count (c.cc) > 0)
        {
            StageMidiMapping m;
            if (findMappingForCc (c.cc, m))
                return m.targetId;
        }
        return c.defaultTarget;
    }

    void dispatchVirtualControl (const ControlSpec& c, float norm)
    {
        if (c.cc >= 0 && c.cc < 128)
            ccValues[static_cast<size_t> (c.cc)] = norm;
        lastTouchedCc = c.cc;
        lastTouchedMs = juce::Time::getMillisecondCounter();
        oledLine1 = resolveDisplayLabel (c);
        oledLine2 = "CC " + juce::String (c.cc) + "   |   " + juce::String (juce::roundToInt (norm * 100.0f)) + "%";
        if (onVirtualControlMoved)
            onVirtualControlMoved (resolveTargetId (c), norm);
    }

    void applyCurrentHardwareDefaultsToMapper()
    {
        auto& mm = StageMidiMapper::instance();
        mm.clearAllMappings();
        appliedHardwareTab = activeTab;
        customRemappedCcs.clear();
        for (const auto& c : controls)
            if (c.defaultTarget.isNotEmpty() && c.cc > 0)
                mm.setMapping (c.cc, c.defaultTarget, c.defaultName);
        oledLine1 = "APPLIED " + (activeTab == ControllerTab::LaunchControlXL3 ? juce::String ("XL 3 MAP")
                                 : (activeTab == ControllerTab::RolandJunoDS88 ? juce::String ("JUNO-DS88 MAP")
                                 : (activeTab == ControllerTab::KorgNanoKontrol2 ? juce::String ("nanoKONTROL2 MAP")
                                 : (activeTab == ControllerTab::ArturiaKeyLab    ? juce::String ("ARTURIA KEYLAB MAP")
                                                                                 : juce::String ("NEKTAR MAP")))));
        oledLine2 = juce::String (static_cast<int> (mm.getAllMappings().size())) + " CONTROLS MAPPED LIVE";
        if (onMappingsChanged) onMappingsChanged();
        repaint();
    }

    void openRemapMenu (const ControlSpec& c)
    {
        struct Opt { const char* target; const char* label; int group; };
        // group: 0=Layers/Scenes, 1=Macros/Drone, 2=FX Knobs (all 12!), 3=FX ON/OFF Switches
        static const Opt kTargets[] = {
            { "lvol:0", "L1 Piano Vol", 0 }, { "lvol:1", "L2 Pad Vol", 0 },
            { "lvol:2", "L3 Lead Vol",  0 }, { "lvol:3", "L4 Bass Vol", 0 },
            { "layer:0", "L1 Piano ON/M", 0 }, { "layer:1", "L2 Pad ON/M", 0 },
            { "layer:2", "L3 Lead ON/M",  0 }, { "layer:3", "L4 Bass ON/M", 0 },
            { "scene:0", "Scene A", 0 }, { "scene:2", "BOTH A + B", 0 }, { "scene:1", "Scene B", 0 },
            { "macro:0", "Macro 1: Bright", 1 }, { "macro:1", "Macro 2: Swell", 1 },
            { "macro:2", "Macro 3: Warmth", 1 }, { "macro:3", "Macro 4: Drive", 1 },
            { "macro:4", "Macro 5: Mod",    1 }, { "macro:5", "Macro 6: Delay", 1 },
            { "macro:6", "Macro 7: Reverb", 1 }, { "macro:7", "Macro 8: Drone", 1 },
            { "droneToggle", "Drone ON/OFF", 1 }, { "droneFilter", "Drone Filter Cutoff", 1 }, { "droneVol", "Drone Volume", 1 },
            { "fxval:0",  "FX: Mod Rate", 2 },     { "fxval:1",  "FX: Mod Depth", 2 },
            { "fxval:2",  "FX: Amp Drive", 2 },    { "fxval:3",  "FX: Amp Tone", 2 },
            { "fxval:4",  "FX: EQ Low", 2 },       { "fxval:5",  "FX: EQ Mid", 2 },
            { "fxval:6",  "FX: EQ High", 2 },      { "fxval:7",  "FX: Delay Feedback", 2 },
            { "fxval:8",  "FX: Delay Mix", 2 },    { "fxval:9",  "FX: Reverb Decay", 2 },
            { "fxval:10", "FX: Reverb Mix", 2 },   { "fxval:11", "FX: Comp Amount", 2 },
            { "fxon:0", "Mod FX ON/OFF", 3 },      { "fxon:1", "Drive FX ON/OFF", 3 },
            { "fxon:2", "Stage EQ ON/OFF", 3 },    { "fxon:3", "Delay FX ON/OFF", 3 },
            { "fxon:4", "Reverb FX ON/OFF", 3 },   { "fxon:5", "Comp FX ON/OFF", 3 }
        };

        juce::PopupMenu m, subLayers, subMacros, subFxKnobs, subFxOn;
        m.addSectionHeader ("REMAP " + c.hwLabel + "  (CC " + juce::String (c.cc) + ")");
        const auto curT = resolveTargetId (c);
        const int numT = static_cast<int> (sizeof (kTargets) / sizeof (kTargets[0]));
        for (int i = 0; i < numT; ++i)
        {
            auto& dst = (kTargets[i].group == 0) ? subLayers
                      : (kTargets[i].group == 1) ? subMacros
                      : (kTargets[i].group == 2) ? subFxKnobs : subFxOn;
            dst.addItem (i + 1, kTargets[i].label, true, curT == kTargets[i].target);
        }
        m.addSubMenu ("FX Knobs (Mod / Drive / EQ / Delay / Reverb / Comp)", subFxKnobs);
        m.addSubMenu ("Macros & Tonic Drone", subMacros);
        m.addSubMenu ("Layers & Nord Scenes", subLayers);
        m.addSubMenu ("FX Power Switches (ON/OFF)", subFxOn);
        m.addSeparator();
        m.addItem (900, "MIDI Learn Physical CC for '" + resolveDisplayLabel (c) + "'...");

        juce::Component::SafePointer<LiveHardwareControllerMapView> safeThis (this);
        const int ccNum = c.cc;
        const auto curTarget = curT;
        const auto curLabel = resolveDisplayLabel (c);
        m.showMenuAsync (juce::PopupMenu::Options(), [safeThis, ccNum, curTarget, curLabel] (int res)
        {
            if (safeThis == nullptr || res <= 0) return;
            if (res == 900)
            {
                StageMidiMapper::instance().armLearn (curTarget, curLabel);
                safeThis->oledLine1 = "MIDI LEARN: MOVE KNOB";
                safeThis->oledLine2 = "Target: " + curLabel;
                safeThis->repaint();
                return;
            }
            const int ti = res - 1;
            if (ti >= 0 && ti < numT)
            {
                StageMidiMapper::instance().setMapping (ccNum, kTargets[ti].target, kTargets[ti].label);
                safeThis->customRemappedCcs.insert (ccNum);
                safeThis->oledLine1 = "MAPPED CC " + juce::String (ccNum);
                safeThis->oledLine2 = kTargets[ti].label;
                if (safeThis->onMappingsChanged) safeThis->onMappingsChanged();
                safeThis->repaint();
            }
        });
    }

    void rebuildLayout()
    {
        controls.clear();
        auto chassis = getLocalBounds().withTrimmedTop (48).withTrimmedBottom (24).reduced (14, 4).toFloat();
        if (chassis.getWidth() < 200.0f || chassis.getHeight() < 200.0f) return;

        if (activeTab == ControllerTab::LaunchControlXL3)
        {
            // Authentic Novation Launch Control XL 3 Layout:
            // Top bar: Logo + OLED Display | Left/Main 8 columns: 3x8 Endless Encoders + 8x 60mm Faders + 2x8 RGB Buttons!
            auto inner = chassis.reduced (18.0f, 14.0f);
            inner.removeFromTop (44.0f); // OLED + Novation header area

            auto mainGrid = inner.withTrimmedRight (126.0f);
            const float colW = mainGrid.getWidth() / 8.0f;

            // 3 Rows of 8 Endless Encoders (24 total: Row 1 = 8 Macros, Row 2 & 3 = ALL 12 Direct FX Knobs + Drone!)
            static const char* kRow1Names[8] = { "BRIGHT", "SWELL", "WARMTH", "DRIVE", "MOD", "DELAY", "REVERB", "DRONE" };
            static const char* kRow2Names[8] = { "MOD RT", "MOD DP", "AMP DRV", "EQ LOW", "EQ MID", "EQ HI", "DLY MIX", "DRN FLT" };
            static const char* kRow3Names[8] = { "REV DCY", "REV MIX", "COMP", "DLY FB", "TONE", "DRN VOL", "SWELL", "BRIGHT" };
            static const char* kRow2Tgts[8]  = { "fxval:0", "fxval:1", "fxval:2", "fxval:4", "fxval:5", "fxval:6", "fxval:8", "droneFilter" };
            static const char* kRow3Tgts[8]  = { "fxval:9", "fxval:10", "fxval:11", "fxval:7", "fxval:3", "droneVol", "macro:1", "macro:0" };
            static const juce::uint32 kRowCols[3] = { 0xffcfac77, 0xff46b5d8, 0xff9b66e0 };

            const float encRowH = 66.0f;
            for (int r = 0; r < 3; ++r)
            {
                auto rowR = mainGrid.removeFromTop (encRowH);
                for (int c = 0; c < 8; ++c)
                {
                    auto cell = rowR.removeFromLeft (colW).reduced (4.0f, 2.0f);
                    const int cc = (r == 0 ? 13 : (r == 1 ? 29 : 49)) + c;
                    const juce::String tgt = (r == 0) ? ("macro:" + juce::String (c))
                                           : (r == 1 ? kRow2Tgts[c] : kRow3Tgts[c]);
                    const juce::String nm  = (r == 0 ? kRow1Names[c] : (r == 1 ? kRow2Names[c] : kRow3Names[c]));
                    controls.push_back ({ ControlSpec::Shape::Encoder, cell, cc, false,
                                          "ENC " + juce::String (r * 8 + c + 1), tgt, nm, juce::Colour (kRowCols[r]) });
                }
            }

            mainGrid.removeFromTop (8.0f);

            // 8 Precision 60mm Faders (CC 77..84)
            const float faderH = juce::jmax (115.0f, mainGrid.getHeight() - 88.0f);
            auto faderRow = mainGrid.removeFromTop (faderH);
            static const char* kFaderNames[8] = { "L1 PIANO", "L2 PAD", "L3 LEAD", "L4 BASS", "MOD FX", "DELAY", "REVERB", "DRONE" };
            static const char* kFaderTgts[8]  = { "lvol:0", "lvol:1", "lvol:2", "lvol:3", "macro:4", "macro:5", "macro:6", "droneVol" };
            static const juce::uint32 kFaderCols[8] = { 0xff46b5d8, 0xff9b66e0, 0xffe08b3e, 0xff46c77c, 0xff46b5d8, 0xff46c77c, 0xffb56ef5, 0xff36c9b8 };
            for (int c = 0; c < 8; ++c)
            {
                auto cell = faderRow.removeFromLeft (colW).reduced (5.0f, 2.0f);
                controls.push_back ({ ControlSpec::Shape::Fader, cell, 77 + c, false,
                                      "FADER " + juce::String (c + 1), kFaderTgts[c], kFaderNames[c], juce::Colour (kFaderCols[c]) });
            }

            mainGrid.removeFromTop (6.0f);

            // 2 Rows of 8 Illuminated RGB Buttons (16 total!)
            static const char* kBtn1Names[8] = { "L1 ON/M", "L2 ON/M", "L3 ON/M", "L4 ON/M", "SCENE A", "A + B", "SCENE B", "DRONE" };
            static const char* kBtn1Tgts[8]  = { "layer:0", "layer:1", "layer:2", "layer:3", "scene:0", "scene:2", "scene:1", "droneToggle" };
            static const char* kBtn2Names[8] = { "MOD FX", "DRIVE", "EQ", "DELAY", "REVERB", "COMP", "CLICK", "PLAY" };
            static const char* kBtn2Tgts[8]  = { "fxon:0", "fxon:1", "fxon:2", "fxon:3", "fxon:4", "fxon:5", "click", "play" };
            for (int br = 0; br < 2; ++br)
            {
                auto bRow = mainGrid.removeFromTop (36.0f);
                for (int c = 0; c < 8; ++c)
                {
                    auto cell = bRow.removeFromLeft (colW).reduced (4.0f, 3.0f);
                    controls.push_back ({ ControlSpec::Shape::Button, cell, (br == 0 ? 41 : 57) + c, false,
                                          "BTN " + juce::String (br * 8 + c + 1),
                                          br == 0 ? kBtn1Tgts[c] : kBtn2Tgts[c],
                                          br == 0 ? kBtn1Names[c] : kBtn2Names[c],
                                          br == 0 ? juce::Colour (0xff46b5d8) : TabLogicTheme::kAmberTape });
                }
            }
        }
        else if (activeTab == ControllerTab::RolandJunoDS88)
        {
            // Authentic Roland JUNO-DS88 Front-Panel Layout!
            auto inner = chassis.reduced (20.0f, 16.0f);
            inner.removeFromTop (52.0f); // Roland logo + center amber LCD display
            auto panel = inner.withTrimmedBottom (64.0f); // reserve bottom for 88-key split bar & pedals

            // Left Section: 4 Sound Modify Knobs (2x2 or 1x4 row) + 4 Level Sliders (Lower, Upper, Mic/Ext, Phrase)
            auto leftSec = panel.removeFromLeft (panel.getWidth() * 0.56f);
            panel.removeFromLeft (18.0f);

            // 4 Knobs across top of left section (switches across Patch / EQ / Assign 1-4 banks!)
            auto knobRow = leftSec.removeFromTop (96.0f);
            const float kw = knobRow.getWidth() / 4.0f;
            static const int kJunoCcs[3][4] = {
                { 74, 71, 73, 72 }, // Bank 0: Patch (Cutoff, Reso, Attack, Release)
                { 16, 17, 18, 19 }, // Bank 1: EQ / FX
                { 60, 61, 62, 63 }  // Bank 2: Assign 1..4
            };
            static const char* kJunoNames[3][4] = {
                { "BRIGHT", "WARMTH", "SWELL", "REVERB" },
                { "EQ LOW", "EQ MID", "EQ HI", "DRIVE" },
                { "MOD",    "DELAY",  "DRN FLT", "DRN VOL" }
            };
            static const char* kJunoTgts[3][4] = {
                { "macro:0", "macro:2", "macro:1", "fxval:10" },
                { "fxval:4", "fxval:5", "fxval:6", "fxval:2" },
                { "fxval:1", "fxval:8", "droneFilter", "droneVol" }
            };
            static const char* kJunoHw[4] = { "KNOB 1", "KNOB 2", "KNOB 3", "KNOB 4" };
            for (int i = 0; i < 4; ++i)
            {
                auto cell = knobRow.removeFromLeft (kw).reduced (6.0f, 4.0f);
                controls.push_back ({ ControlSpec::Shape::Encoder, cell, kJunoCcs[junoKnobBank][i], false,
                                      kJunoHw[i], kJunoTgts[junoKnobBank][i], kJunoNames[junoKnobBank][i],
                                      juce::Colour (0xffe05b4b) });
            }

            leftSec.removeFromTop (12.0f);

            // 4 JUNO-DS88 Physical Level Sliders (LOWER, UPPER, MIC/EXT, PHRASE)
            auto sliderRow = leftSec;
            const float sw = sliderRow.getWidth() / 4.0f;
            static const char* kSlHw[4]   = { "LOWER", "UPPER", "MIC / EXT", "PHRASE" };
            static const char* kSlName[4] = { "L1 PIANO", "L2 PAD", "L3 LEAD", "DRONE VOL" };
            static const char* kSlTgt[4]  = { "lvol:0", "lvol:1", "lvol:2", "droneVol" };
            static const int   kSlCc[4]   = { 7, 11, 12, 13 };
            static const juce::uint32 kSlCol[4] = { 0xff46b5d8, 0xff9b66e0, 0xffe08b3e, 0xff36c9b8 };
            for (int i = 0; i < 4; ++i)
            {
                auto cell = sliderRow.removeFromLeft (sw).reduced (12.0f, 4.0f);
                controls.push_back ({ ControlSpec::Shape::Fader, cell, kSlCc[i], false,
                                      kSlHw[i], kSlTgt[i], kSlName[i], juce::Colour (kSlCol[i]) });
            }

            // Right Section: 8 Illuminated JUNO-DS88 Phrase Pads (2 rows x 4 pads!)
            auto padGrid = panel.reduced (4.0f, 12.0f);
            static const char* kPadNames[8] = { "SCENE A", "BOTH A+B", "SCENE B", "DRONE ON", "L1 ON/M", "L2 ON/M", "L3 ON/M", "L4 ON/M" };
            static const char* kPadTgts[8]  = { "scene:0", "scene:2", "scene:1", "droneToggle", "layer:0", "layer:1", "layer:2", "layer:3" };
            static const juce::uint32 kPadCols[8] = { 0xff46b5d8, 0xffcfac77, 0xffe05b4b, 0xff36c9b8, 0xff46b5d8, 0xff9b66e0, 0xffe08b3e, 0xff46c77c };
            const float pw = padGrid.getWidth() / 4.0f;
            const float ph = padGrid.getHeight() / 2.0f;
            for (int r = 0; r < 2; ++r)
            {
                auto rowR = padGrid.removeFromTop (ph);
                for (int c = 0; c < 4; ++c)
                {
                    const int pi = r * 4 + c;
                    auto cell = rowR.removeFromLeft (pw).reduced (6.0f, 8.0f);
                    controls.push_back ({ ControlSpec::Shape::Button, cell, 80 + pi, false,
                                          "PAD " + juce::String (pi + 1), kPadTgts[pi], kPadNames[pi],
                                          juce::Colour (kPadCols[pi]) });
                }
            }
        }
        else if (activeTab == ControllerTab::KorgNanoKontrol2)
        {
            // Authentic Korg nanoKONTROL2 Slim Live Worship/Stage Mixer!
            auto inner = chassis.reduced (18.0f, 16.0f);
            inner.removeFromTop (44.0f);

            // Left Transport & Scene Strip
            auto leftCol = inner.removeFromLeft (158.0f);
            inner.removeFromLeft (12.0f);
            static const char* kTrNames[6] = { "SCENE A", "A + B", "SCENE B", "DRONE ON", "CLICK", "PLAY" };
            static const char* kTrTgts[6]  = { "scene:0", "scene:2", "scene:1", "droneToggle", "click", "play" };
            static const int   kTrCcs[6]   = { 58, 59, 60, 61, 46, 41 };
            static const juce::uint32 kTrCols[6] = { 0xff46b5d8, 0xffcfac77, 0xffe05b4b, 0xff36c9b8, 0xff46c77c, 0xff60ae29 };
            const float th = leftCol.getHeight() / 6.0f;
            for (int t = 0; t < 6; ++t)
                controls.push_back ({ ControlSpec::Shape::Button, leftCol.removeFromTop (th).reduced (4.0f, 5.0f),
                                      kTrCcs[t], false, "TR " + juce::String (t + 1), kTrTgts[t], kTrNames[t], juce::Colour (kTrCols[t]) });

            // 8 Channel Strips: Top 8 Knobs (CC 16..23 -> FX Knobs!) + 8 Faders (CC 0..7) + 2x8 S/M Buttons (CC 32..47)
            const float cw = inner.getWidth() / 8.0f;
            static const char* kNkKnobs[8]  = { "MOD DP", "DRIVE", "EQ LOW", "EQ HI", "DLY MIX", "REV DCY", "REV MIX", "DRN FLT" };
            static const char* kNkKTgts[8]  = { "fxval:1", "fxval:2", "fxval:4", "fxval:6", "fxval:8", "fxval:9", "fxval:10", "droneFilter" };
            static const char* kNkFaders[8] = { "L1 PIANO", "L2 PAD", "L3 LEAD", "L4 BASS", "MOD FX", "DELAY", "REVERB", "DRONE" };
            static const char* kNkFTgts[8]  = { "lvol:0", "lvol:1", "lvol:2", "lvol:3", "fxval:1", "fxval:8", "fxval:10", "droneVol" };
            static const juce::uint32 kNkCols[8] = { 0xff46b5d8, 0xff9b66e0, 0xffe08b3e, 0xff46c77c, 0xff46b5d8, 0xff46c77c, 0xffb56ef5, 0xff36c9b8 };

            auto knobRow = inner.removeFromTop (80.0f);
            inner.removeFromTop (8.0f);
            auto faderRow = inner.removeFromTop (juce::jmax (140.0f, inner.getHeight() - 88.0f));
            inner.removeFromTop (8.0f);
            auto btnRow1 = inner.removeFromTop (36.0f);
            auto btnRow2 = inner.removeFromTop (36.0f);

            for (int c = 0; c < 8; ++c)
            {
                controls.push_back ({ ControlSpec::Shape::Encoder, knobRow.removeFromLeft (cw).reduced (4.0f, 2.0f),
                                      16 + c, false, "KNOB " + juce::String (c + 1), kNkKTgts[c], kNkKnobs[c], TabLogicTheme::kAmberTape });
                controls.push_back ({ ControlSpec::Shape::Fader, faderRow.removeFromLeft (cw).reduced (6.0f, 2.0f),
                                      c, false, "FADER " + juce::String (c + 1), kNkFTgts[c], kNkFaders[c], juce::Colour (kNkCols[c]) });
                controls.push_back ({ ControlSpec::Shape::Button, btnRow1.removeFromLeft (cw).reduced (5.0f, 3.0f),
                                      32 + c, false, "S " + juce::String (c + 1),
                                      c < 4 ? ("layer:" + juce::String (c)) : ("fxon:" + juce::String (c - 4)),
                                      c < 4 ? ("L" + juce::String (c + 1) + " ON") : ("FX" + juce::String (c - 3)),
                                      juce::Colour (kNkCols[c]) });
                controls.push_back ({ ControlSpec::Shape::Button, btnRow2.removeFromLeft (cw).reduced (5.0f, 3.0f),
                                      48 + c, false, "M " + juce::String (c + 1),
                                      c < 4 ? ("layer:" + juce::String (c)) : ("fxon:" + juce::String (c - 2)),
                                      c < 4 ? ("L" + juce::String (c + 1) + " MUTE") : (c == 4 ? "EQ ON" : (c == 5 ? "DLY ON" : (c == 6 ? "REV ON" : "CMP ON"))),
                                      TabLogicTheme::kAmberTape });
            }
        }
        else if (activeTab == ControllerTab::ArturiaKeyLab)
        {
            // Authentic Arturia KeyLab Mk3 / Essential Stage Deck (9 Encoders + 9 Faders + 8 RGB Pads!)
            auto inner = chassis.reduced (18.0f, 16.0f);
            inner.removeFromTop (48.0f);

            // Left: 8 RGB Performance Pads (2x4)
            auto padArea = inner.removeFromLeft (inner.getWidth() * 0.30f);
            inner.removeFromLeft (14.0f);
            static const char* kKlPads[8] = { "SCENE A", "BOTH A+B", "SCENE B", "DRONE", "L1 ON/M", "L2 ON/M", "L3 ON/M", "L4 ON/M" };
            static const char* kKlPTgt[8] = { "scene:0", "scene:2", "scene:1", "droneToggle", "layer:0", "layer:1", "layer:2", "layer:3" };
            static const juce::uint32 kKlPCol[8] = { 0xff46b5d8, 0xffcfac77, 0xffe05b4b, 0xff36c9b8, 0xff46b5d8, 0xff9b66e0, 0xffe08b3e, 0xff46c77c };
            const float pw = padArea.getWidth() / 2.0f;
            const float ph = padArea.getHeight() / 4.0f;
            for (int r = 0; r < 4; ++r)
            {
                auto rr = padArea.removeFromTop (ph);
                for (int c = 0; c < 2; ++c)
                {
                    const int pi = r * 2 + c;
                    controls.push_back ({ ControlSpec::Shape::Button, rr.removeFromLeft (pw).reduced (5.0f, 6.0f),
                                          20 + pi, false, "PAD " + juce::String (pi + 1), kKlPTgt[pi], kKlPads[pi], juce::Colour (kKlPCol[pi]) });
                }
            }

            // Right: 9 Endless Encoders (top) + 9 Faders (bottom)!
            const float cw = inner.getWidth() / 9.0f;
            auto encRow = inner.removeFromTop (96.0f);
            inner.removeFromTop (14.0f);
            auto fadRow = inner;
            static const char* kKlEnc[9]  = { "MOD RT", "MOD DP", "DRIVE", "EQ LOW", "EQ MID", "EQ HI", "DLY FB", "REV DCY", "DRN FLT" };
            static const char* kKlETgt[9] = { "fxval:0", "fxval:1", "fxval:2", "fxval:4", "fxval:5", "fxval:6", "fxval:7", "fxval:9", "droneFilter" };
            static const char* kKlFad[9]  = { "L1 PIANO", "L2 PAD", "L3 LEAD", "L4 BASS", "MOD", "DELAY", "REVERB", "COMP", "DRONE" };
            static const char* kKlFTgt[9] = { "lvol:0", "lvol:1", "lvol:2", "lvol:3", "fxval:1", "fxval:8", "fxval:10", "fxval:11", "droneVol" };
            static const int   kKlECc[9]  = { 74, 71, 76, 77, 93, 18, 19, 16, 17 };
            static const int   kKlFCc[9]  = { 73, 75, 79, 72, 80, 81, 82, 83, 85 };
            static const juce::uint32 kKlFCol[9] = { 0xff46b5d8, 0xff9b66e0, 0xffe08b3e, 0xff46c77c, 0xff46b5d8, 0xff46c77c, 0xffb56ef5, 0xffe5c14b, 0xff36c9b8 };
            for (int c = 0; c < 9; ++c)
            {
                controls.push_back ({ ControlSpec::Shape::Encoder, encRow.removeFromLeft (cw).reduced (3.0f, 4.0f),
                                      kKlECc[c], false, "ENC " + juce::String (c + 1), kKlETgt[c], kKlEnc[c], TabLogicTheme::kAmberTape });
                controls.push_back ({ ControlSpec::Shape::Fader, fadRow.removeFromLeft (cw).reduced (4.0f, 4.0f),
                                      kKlFCc[c], false, "FADER " + juce::String (c + 1), kKlFTgt[c], kKlFad[c], juce::Colour (kKlFCol[c]) });
            }
        }
        else // Nektar Impact LX88+ / Panorama P6 Full Hardware Console + Pedals
        {
            auto inner = chassis.reduced (20.0f, 18.0f);
            inner.removeFromTop (44.0f);

            // Top Row: 8 Nektar Rotary Encoders (CC 21..28 -> Macros & FX!)
            auto encRow = inner.removeFromTop (88.0f);
            const float ew = encRow.getWidth() / 8.0f;
            static const char* kNe[8] = { "BRIGHT", "SWELL", "WARMTH", "DRIVE", "MOD", "DELAY", "REVERB", "DRONE" };
            static const juce::uint32 kNec[8] = { 0xffcfac77, 0xff9b66e0, 0xffe08b3e, 0xffd96357, 0xff46b5d8, 0xff36c9b8, 0xffb56ef5, 0xff46c77c };
            for (int i = 0; i < 8; ++i)
                controls.push_back ({ ControlSpec::Shape::Encoder, encRow.removeFromLeft (ew).reduced (4.0f, 3.0f),
                                      21 + i, false, "POT " + juce::String (i + 1), "macro:" + juce::String (i), kNe[i], juce::Colour (kNec[i]) });

            inner.removeFromTop (10.0f);
            auto botRow = inner;

            // Left: 8 Nektar Mixer Faders (CC 85..92 - zero conflict with XL3 Encoders, Faders or Buttons!)
            auto faderArea = botRow.removeFromLeft (botRow.getWidth() * 0.72f);
            const float fw = faderArea.getWidth() / 8.0f;
            static const int kNfCc[8] = { 85, 86, 87, 88, 89, 90, 91, 92 };
            static const char* kNf[8] = { "L1 PIANO", "L2 PAD", "L3 LEAD", "L4 BASS", "MOD", "DELAY", "REVERB", "DRONE" };
            static const char* kNfT[8] = { "lvol:0", "lvol:1", "lvol:2", "lvol:3", "macro:4", "macro:5", "macro:6", "droneVol" };
            static const juce::uint32 kNc[8] = { 0xff46b5d8, 0xff9b66e0, 0xffe08b3e, 0xff46c77c, 0xff5cd4f2, 0xff36c9b8, 0xffb56ef5, 0xffcfac77 };
            for (int i = 0; i < 8; ++i)
                controls.push_back ({ ControlSpec::Shape::Fader, faderArea.removeFromLeft (fw).reduced (4.0f, 4.0f),
                                      kNfCc[i], false, "FADER " + juce::String (i + 1), kNfT[i], kNf[i], juce::Colour (kNc[i]) });

            botRow.removeFromLeft (12.0f);

            // Right: Nektar Transport Strip (Prev/Next Patch, Scene A/B) + Expression & Sustain Pedals!
            auto transRow = botRow.removeFromTop (44.0f);
            const float tw = transRow.getWidth() / 2.0f;
            controls.push_back ({ ControlSpec::Shape::Button, transRow.removeFromLeft (tw).reduced (3.0f, 3.0f),
                                  104, false, "PATCH -", "patchPrev", "PREV PATCH", juce::Colour (0xff46b5d8) });
            controls.push_back ({ ControlSpec::Shape::Button, transRow.reduced (3.0f, 3.0f),
                                  105, false, "PATCH +", "patchNext", "NEXT PATCH", juce::Colour (0xff46c77c) });

            botRow.removeFromTop (6.0f);
            auto pedRow = botRow;
            controls.push_back ({ ControlSpec::Shape::Fader, pedRow.removeFromLeft (pedRow.getWidth() * 0.52f).reduced (6.0f, 4.0f),
                                  11, false, "EXPR PEDAL", "macro:1", "PAD SWELL", juce::Colour (0xff9b66e0) });
            controls.push_back ({ ControlSpec::Shape::Button, pedRow.reduced (6.0f, 24.0f),
                                  64, false, "SUSTAIN", "sustain", "SUSTAIN", juce::Colour (0xff46c77c) });
        }
    }

    void paintLaunchControlXL3Chassis (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::ColourGradient cg (juce::Colour (0xff232729), r.getX(), r.getY(),
                                 juce::Colour (0xff121516), r.getX(), r.getBottom(), false);
        g.setGradientFill (cg);
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (juce::Colour (0xff3f474a));
        g.drawRoundedRectangle (r, 12.0f, 1.5f);

        // Top Header + Genuine XL 3 OLED Display!
        auto hdr = r.reduced (18.0f, 12.0f).removeFromTop (36.0f);
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (14.0f, true));
        g.drawText ("NOVATION  LAUNCH CONTROL XL 3", hdr.removeFromLeft (280.0f).toNearestInt(), juce::Justification::centredLeft);

        auto oled = hdr.removeFromLeft (280.0f).reduced (0.0f, 1.0f);
        g.setColour (juce::Colour (0xff070a0c));
        g.fillRoundedRectangle (oled, 5.0f);
        g.setColour (juce::Colour (0xff46b5d8).withAlpha (0.75f));
        g.drawRoundedRectangle (oled, 5.0f, 1.1f);
        g.setColour (juce::Colour (0xff8cf0ff));
        g.setFont (TabLogicTheme::lcdFont (10.5f));
        g.drawText (oledLine1, oled.removeFromTop (17.0f).reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::lcdFont (9.2f));
        g.drawText (oledLine2, oled.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);

        // Right-side XL 3 Transport / Custom Mode Legend Column
        auto side = r.reduced (18.0f, 14.0f).withTrimmedTop (48.0f).removeFromRight (114.0f);
        g.setColour (juce::Colour (0xff191d1f));
        g.fillRoundedRectangle (side, 8.0f);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (side, 8.0f, 1.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (9.5f, true));
        g.drawText ("XL 3 MODES", side.removeFromTop (24.0f).toNearestInt(), juce::Justification::centred);
        g.setColour (TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::uiFont (9.0f, false));
        g.drawFittedText ("Custom Mode 1:\nProsody Stage\n\n- 24 Endless\n  Encoders\n- 8x 60mm\n  Faders\n- 16 RGB Pads\n- OLED Sync\n\nUse Novation\nComponents to\nsave template\nto hardware.",
                          side.reduced (8.0f, 4.0f).toNearestInt(), juce::Justification::topLeft, 16);
    }

    void paintJunoDS88Chassis (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::ColourGradient cg (juce::Colour (0xff1d1c1d), r.getX(), r.getY(),
                                 juce::Colour (0xff101011), r.getX(), r.getBottom(), false);
        g.setGradientFill (cg);
        g.fillRoundedRectangle (r, 12.0f);
        // Classic Roland JUNO red top pinstripe!
        g.setColour (juce::Colour (0xffc93b32));
        g.fillRect (r.getX() + 14.0f, r.getY() + 10.0f, r.getWidth() - 28.0f, 3.0f);
        g.setColour (juce::Colour (0xff423f40));
        g.drawRoundedRectangle (r, 12.0f, 1.5f);

        auto hdr = r.reduced (20.0f, 16.0f).removeFromTop (38.0f);
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (15.5f, true));
        g.drawText ("Roland  JUNO-DS88", hdr.removeFromLeft (230.0f).toNearestInt(), juce::Justification::centredLeft);

        // Classic JUNO-DS Backlit Amber LCD
        auto lcd = hdr.removeFromLeft (310.0f).reduced (0.0f, 2.0f);
        g.setColour (juce::Colour (0xff1c1409));
        g.fillRoundedRectangle (lcd, 5.0f);
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.8f));
        g.drawRoundedRectangle (lcd, 5.0f, 1.1f);
        const auto chord = LiveMidiActivityTracker::instance().detectHeldChordName();
        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::lcdFont (11.0f));
        g.drawText (chord.isNotEmpty() ? ("LIVE CHORD: " + chord) : oledLine1,
                    lcd.removeFromTop (18.0f).reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);
        g.setColour (TabLogicTheme::kAmberCenter);
        g.setFont (TabLogicTheme::lcdFont (9.2f));
        g.drawText (oledLine2, lcd.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);

        // Bottom 88-Key Weighted Ivory Keybed Strip + Pedal Indicators!
        auto bot = r.reduced (20.0f, 14.0f).removeFromBottom (52.0f);
        auto pedBox = bot.removeFromLeft (210.0f);
        g.setColour (juce::Colour (0xff151917));
        g.fillRoundedRectangle (pedBox, 6.0f);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (pedBox, 6.0f, 1.0f);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::lcdFont (9.2f));
        g.drawText ("HOLD PEDAL (CC64): SPILLOVER ON", pedBox.removeFromTop (26.0f).reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff46b5d8));
        g.drawText ("EXPR PEDAL (CC11): " + juce::String (juce::roundToInt (ccValues[11] * 100.0f)) + "%",
                    pedBox.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft);

        bot.removeFromLeft (12.0f);
        // Live mini 88-key graphic!
        const float noteW = bot.getWidth() / 88.0f;
        auto& trk = LiveMidiActivityTracker::instance();
        for (int n = 21; n <= 108; ++n)
        {
            const int pc = n % 12;
            const bool isBlk = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
            const float x = bot.getX() + static_cast<float> (n - 21) * noteW;
            const bool held = trk.isNoteHeld (n);
            if (! isBlk)
            {
                g.setColour (held ? TabLogicTheme::kAmberTape : juce::Colour (0xffeae4d5));
                g.fillRect (x, bot.getY(), juce::jmax (1.5f, noteW * 1.45f), bot.getHeight());
            }
        }
        for (int n = 21; n <= 108; ++n)
        {
            const int pc = n % 12;
            const bool isBlk = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
            if (! isBlk) continue;
            const float x = bot.getX() + static_cast<float> (n - 21) * noteW;
            g.setColour (trk.isNoteHeld (n) ? juce::Colour (0xff5cd4f2) : juce::Colour (0xff141716));
            g.fillRect (x, bot.getY(), juce::jmax (1.5f, noteW * 0.92f), bot.getHeight() * 0.62f);
        }
    }

    void paintNanoKontrol2Chassis (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::ColourGradient cg (juce::Colour (0xff1d2221), r.getX(), r.getY(),
                                 juce::Colour (0xff101413), r.getX(), r.getBottom(), false);
        g.setGradientFill (cg);
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (juce::Colour (0xff46c77c).withAlpha (0.72f));
        g.fillRect (r.getX() + 14.0f, r.getY() + 10.0f, r.getWidth() - 28.0f, 2.5f);
        g.setColour (TabLogicTheme::kWalnutRail);
        g.drawRoundedRectangle (r, 12.0f, 1.5f);

        auto hdr = r.reduced (20.0f, 14.0f).removeFromTop (34.0f);
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (14.5f, true));
        g.drawText ("KORG  nanoKONTROL2   (8-CHANNEL STAGE MIXER)", hdr.removeFromLeft (420.0f).toNearestInt(), juce::Justification::centredLeft);
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::lcdFont (10.0f));
        g.drawText (oledLine1 + "  |  " + oledLine2, hdr.toNearestInt(), juce::Justification::centredRight, true);
    }

    void paintArturiaKeyLabChassis (juce::Graphics& g, juce::Rectangle<float> r)
    {
        // Boutique Arturia brushed titanium-slate chassis with signature oiled walnut wood end-cheeks!
        juce::ColourGradient cg (juce::Colour (0xff272b2d), r.getX(), r.getY(),
                                 juce::Colour (0xff171a1c), r.getX(), r.getBottom(), false);
        g.setGradientFill (cg);
        g.fillRoundedRectangle (r, 12.0f);
        // Oiled Walnut end-cheeks
        g.setColour (TabLogicTheme::kWalnutRail);
        g.fillRoundedRectangle (r.getX(), r.getY(), 11.0f, r.getHeight(), 6.0f);
        g.fillRoundedRectangle (r.getRight() - 11.0f, r.getY(), 11.0f, r.getHeight(), 6.0f);
        g.setColour (TabLogicTheme::kWalnutHighlight.withAlpha (0.65f));
        g.drawRoundedRectangle (r, 12.0f, 1.4f);

        auto hdr = r.reduced (22.0f, 14.0f).removeFromTop (36.0f);
        g.setColour (TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (14.5f, true));
        g.drawText ("ARTURIA  KEYLAB  Mk3 / ESSENTIAL", hdr.removeFromLeft (310.0f).toNearestInt(), juce::Justification::centredLeft);

        auto oled = hdr.removeFromLeft (300.0f).reduced (0.0f, 1.0f);
        g.setColour (juce::Colour (0xff0b0e12));
        g.fillRoundedRectangle (oled, 5.0f);
        g.setColour (juce::Colour (0xff9b66e0).withAlpha (0.80f));
        g.drawRoundedRectangle (oled, 5.0f, 1.1f);
        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::lcdFont (10.2f));
        g.drawText (oledLine1, oled.removeFromTop (17.0f).reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);
        g.setColour (juce::Colour (0xffb99cf5));
        g.setFont (TabLogicTheme::lcdFont (9.0f));
        g.drawText (oledLine2, oled.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);
    }

    void paintNektarChassis (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff1c2120));
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (TabLogicTheme::kWalnutRail);
        g.drawRoundedRectangle (r, 12.0f, 1.5f);
        auto hdr = r.reduced (22.0f, 16.0f).removeFromTop (34.0f);
        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::uiFont (14.5f, true));
        g.drawText ("NEKTAR KEYBOARD  +  SUSTAIN & EXPRESSION PEDALS", hdr.toNearestInt(), juce::Justification::centredLeft);
    }

    void paintEncoder (juce::Graphics& g, const ControlSpec& c, float val, const juce::String& name, bool hi, bool customMapped)
    {
        auto b = c.bounds;
        g.setColour (hi ? juce::Colour (0xff2c3834) : juce::Colour (0xff171c1b));
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (hi ? TabLogicTheme::kAmberTape : (customMapped ? c.ledColour.withAlpha (0.55f) : juce::Colour (0xff2e3635)));
        g.drawRoundedRectangle (b, 6.0f, hi ? 1.4f : 0.9f);

        auto topLbl = b.removeFromTop (12.0f);
        auto botLbl = b.removeFromBottom (14.0f);
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.72f));
        g.setFont (TabLogicTheme::lcdFont (7.6f));
        g.drawText ("CC" + juce::String (c.cc) + " " + juce::String (juce::roundToInt (val * 100.0f)) + "%",
                    topLbl.toNearestInt(), juce::Justification::centred);

        const float sz = juce::jlimit (22.0f, 34.0f, juce::jmin (b.getWidth(), b.getHeight()) - 2.0f);
        auto kr = b.withSizeKeepingCentre (sz, sz);
        const float r = sz * 0.5f;
        const float cx = kr.getCentreX(), cy = kr.getCentreY();
        constexpr float a0 = juce::MathConstants<float>::pi * 1.25f;
        constexpr float a1 = juce::MathConstants<float>::pi * 2.75f;
        const float ca = a0 + val * (a1 - a0);

        g.setColour (juce::Colour (0xff0e1211));
        g.fillEllipse (cx - r + 2.0f, cy - r + 2.0f, (r - 2.0f) * 2.0f, (r - 2.0f) * 2.0f);

        juce::Path bgA, valA;
        bgA.addCentredArc (cx, cy, r - 1.0f, r - 1.0f, 0.0f, a0, a1, true);
        valA.addCentredArc (cx, cy, r - 1.0f, r - 1.0f, 0.0f, a0, ca, true);
        g.setColour (juce::Colour (0xff2c3331));
        g.strokePath (bgA, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (hi ? TabLogicTheme::kLcdText : c.ledColour);
        g.strokePath (valA, juce::PathStrokeType (2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (TabLogicTheme::kCreamText);
        g.drawLine (cx, cy, cx + std::sin (ca) * (r - 3.5f), cy - std::cos (ca) * (r - 3.5f), 1.8f);

        g.setColour (hi ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (8.6f, true));
        g.drawText (name, botLbl.toNearestInt(), juce::Justification::centred, true);
    }

    void paintFader (juce::Graphics& g, const ControlSpec& c, float val, const juce::String& name, bool hi, bool customMapped)
    {
        auto b = c.bounds;
        g.setColour (hi ? juce::Colour (0xff27322e) : juce::Colour (0xff151a19));
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (hi ? TabLogicTheme::kAmberTape : (customMapped ? c.ledColour.withAlpha (0.55f) : juce::Colour (0xff2b3332)));
        g.drawRoundedRectangle (b, 6.0f, hi ? 1.4f : 0.9f);

        auto topLbl = b.removeFromTop (13.0f);
        auto botLbl = b.removeFromBottom (22.0f);
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.72f));
        g.setFont (TabLogicTheme::lcdFont (7.8f));
        g.drawText ("CC" + juce::String (c.cc), topLbl.toNearestInt(), juce::Justification::centred);

        auto slotArea = b.reduced (8.0f, 4.0f);
        const float cx = slotArea.getCentreX();
        g.setColour (juce::Colour (0xff0a0d0c));
        g.fillRoundedRectangle (cx - 3.0f, slotArea.getY(), 6.0f, slotArea.getHeight(), 3.0f);

        const float knobY = slotArea.getBottom() - val * slotArea.getHeight();
        g.setColour (c.ledColour.withAlpha (0.85f));
        g.fillRoundedRectangle (cx - 2.2f, knobY, 4.4f, slotArea.getBottom() - knobY, 2.0f);

        // Sculpted 60mm hardware fader cap
        juce::Rectangle<float> cap (cx - 14.0f, knobY - 7.5f, 28.0f, 15.0f);
        g.setColour (hi ? TabLogicTheme::kCreamText : juce::Colour (0xff3c4643));
        g.fillRoundedRectangle (cap, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.drawHorizontalLine (static_cast<int> (cap.getCentreY()), cap.getX() + 3.0f, cap.getRight() - 3.0f);
        g.setColour (c.ledColour);
        g.drawRoundedRectangle (cap, 3.0f, 1.0f);

        g.setColour (hi ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (8.8f, true));
        g.drawText (name, botLbl.removeFromTop (12.0f).toNearestInt(), juce::Justification::centred, true);
        g.setColour (c.ledColour.brighter (0.15f));
        g.setFont (TabLogicTheme::lcdFont (7.8f));
        g.drawText (juce::String (juce::roundToInt (val * 100.0f)) + "%", botLbl.toNearestInt(), juce::Justification::centred);
    }

    void paintHardwareButton (juce::Graphics& g, const ControlSpec& c, bool on, const juce::String& name, bool hi, bool)
    {
        auto b = c.bounds;
        g.setColour (on ? c.ledColour.withAlpha (0.78f) : (hi ? juce::Colour (0xff2b3633) : juce::Colour (0xff191f1e)));
        g.fillRoundedRectangle (b, 5.5f);
        g.setColour (on ? juce::Colours::white.withAlpha (0.85f) : (hi ? TabLogicTheme::kAmberTape : c.ledColour.withAlpha (0.55f)));
        g.drawRoundedRectangle (b, 5.5f, on || hi ? 1.4f : 1.0f);

        g.setColour (on ? juce::Colours::black : TabLogicTheme::kCreamText);
        g.setFont (TabLogicTheme::uiFont (8.8f, true));
        g.drawText (name, b.reduced (3.0f, 1.0f).toNearestInt(), juce::Justification::centred, true);
    }

    ControllerTab activeTab = ControllerTab::LaunchControlXL3;
    ControllerTab appliedHardwareTab = ControllerTab::LaunchControlXL3;
    std::set<int> customRemappedCcs;
    int junoKnobBank = 0; // 0=Patch, 1=EQ/FX, 2=Assign 1-4
    juce::TextButton tabXl3Btn    { "Launch Control XL 3" };
    juce::TextButton tabJunoBtn   { "Roland JUNO-DS88" };
    juce::TextButton tabNektarBtn { "Nektar Keys" };
    juce::TextButton tabNanoBtn   { "Korg nanoKONTROL2" };
    juce::TextButton tabKeylabBtn { "Arturia KeyLab" };
    juce::TextButton componentsBtn  { "Novation Components..." };
    juce::TextButton junoBankBtn    { "Knob Bank: PATCH" };
    juce::TextButton applyPresetBtn { "Apply XL 3 Stage Map" };

    std::vector<ControlSpec> controls;
    std::array<float, 128> ccValues = [] { std::array<float, 128> a; a.fill (0.5f); return a; }();
    int hoveredIdx = -1, draggingIdx = -1, dragStartY = 0;
    float dragStartVal = 0.5f;
    int lastTouchedCc = -1;
    uint32_t lastTouchedMs = 0;
    juce::String oledLine1 = "PROSODY STAGE - CUSTOM MODE 1";
    juce::String oledLine2 = "Twist any knob/fader or right-click to remap";
};
