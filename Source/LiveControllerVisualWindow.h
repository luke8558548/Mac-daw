#pragma once

#include <JuceHeader.h>
#include "TabLogicLookAndFeel.h"
#include "LiveMidiMapper.h"
#include "LiveKeysEngine.h"

#include <array>
#include <functional>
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
    enum class ControllerTab { LaunchControlXL3 = 0, RolandJunoDS88 = 1, NektarKeys = 2 };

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

        applyPresetBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kForestAccent.darker (0.15f));
        applyPresetBtn.onClick = [this] { applyCurrentHardwareDefaultsToMapper(); };
        addAndMakeVisible (applyPresetBtn);

        componentsBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        componentsBtn.setTooltip ("Open Novation Components (web/app) to edit Launch Control XL 3 Custom Modes & OLED names");
        componentsBtn.onClick = [] { juce::URL ("https://components.novationmusic.com/").launchInDefaultBrowser(); };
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

        componentsBtn.setVisible (tab == ControllerTab::LaunchControlXL3);
        junoBankBtn.setVisible   (tab == ControllerTab::RolandJunoDS88);
        applyPresetBtn.setButtonText (tab == ControllerTab::LaunchControlXL3 ? "Apply XL 3 Stage Map"
                                    : (tab == ControllerTab::RolandJunoDS88  ? "Apply JUNO-DS88 Map"
                                                                             : "Apply Nektar Map"));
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
        auto top = getLocalBounds().removeFromTop (44).reduced (12, 8);
        tabXl3Btn.setBounds    (top.removeFromLeft (206)); top.removeFromLeft (6);
        tabJunoBtn.setBounds   (top.removeFromLeft (180)); top.removeFromLeft (6);
        tabNektarBtn.setBounds (top.removeFromLeft (130));

        applyPresetBtn.setBounds (top.removeFromRight (166)); top.removeFromRight (6);
        componentsBtn.setBounds  (top.removeFromRight (172));
        junoBankBtn.setBounds    (componentsBtn.getBounds());

        rebuildLayout();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg.darker (0.25f));

        auto chassis = getLocalBounds().withTrimmedTop (48).reduced (14, 10).toFloat();
        if (activeTab == ControllerTab::LaunchControlXL3)
            paintLaunchControlXL3Chassis (g, chassis);
        else if (activeTab == ControllerTab::RolandJunoDS88)
            paintJunoDS88Chassis (g, chassis);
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
            ? "Drag any knob/fader to test live | Right-click (or click any label) to remap CC | Put XL 3 in Custom Mode 1 (Novation Components)"
            : (activeTab == ControllerTab::RolandJunoDS88
                   ? "Press [DAW CONTROL] on JUNO-DS88 (or use Patch/Assign CCs) | Drag sliders/knobs to test | Right-click any control to remap"
                   : "Drag faders/pots to test live | Right-click any control to remap to any Prosody Stage target");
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
        StageMidiMapping m;
        if (findMappingForCc (c.cc, m))
            return m.label;
        return c.defaultName;
    }

    juce::String resolveTargetId (const ControlSpec& c) const
    {
        StageMidiMapping m;
        if (findMappingForCc (c.cc, m))
            return m.targetId;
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
        for (const auto& c : controls)
            if (c.defaultTarget.isNotEmpty() && c.cc > 0)
                mm.setMapping (c.cc, c.defaultTarget, c.defaultName);
        oledLine1 = "APPLIED " + (activeTab == ControllerTab::LaunchControlXL3 ? juce::String ("XL 3 MAP")
                                 : (activeTab == ControllerTab::RolandJunoDS88 ? juce::String ("JUNO-DS88 MAP")
                                                                               : juce::String ("NEKTAR MAP")));
        oledLine2 = juce::String (static_cast<int> (mm.getAllMappings().size())) + " CONTROLS MAPPED LIVE";
        if (onMappingsChanged) onMappingsChanged();
        repaint();
    }

    void openRemapMenu (const ControlSpec& c)
    {
        struct Opt { const char* target; const char* label; bool toggle; };
        static const Opt kTargets[] = {
            { "lvol:0", "L1 Piano Vol", false }, { "lvol:1", "L2 Pad Vol", false },
            { "lvol:2", "L3 Lead Vol",  false }, { "lvol:3", "L4 Bass Vol", false },
            { "macro:0", "Macro 1: Bright", false }, { "macro:1", "Macro 2: Swell", false },
            { "macro:2", "Macro 3: Warmth", false }, { "macro:3", "Macro 4: Drive", false },
            { "macro:4", "Macro 5: Mod",    false }, { "macro:5", "Macro 6: Delay", false },
            { "macro:6", "Macro 7: Reverb", false }, { "macro:7", "Macro 8: Drone", false },
            { "droneFilter", "Drone Filter Cutoff", false }, { "droneVol", "Drone Volume", false },
            { "layer:0", "L1 Piano ON/M", true }, { "layer:1", "L2 Pad ON/M", true },
            { "layer:2", "L3 Lead ON/M",  true }, { "layer:3", "L4 Bass ON/M", true },
            { "scene:0", "Scene A", true }, { "scene:2", "BOTH A + B", true }, { "scene:1", "Scene B", true },
            { "droneToggle", "Drone ON/OFF", true },
            { "fxon:0", "Mod FX ON", true }, { "fxon:1", "Drive FX ON", true },
            { "fxon:3", "Delay FX ON", true }, { "fxon:4", "Reverb FX ON", true }
        };

        juce::PopupMenu m;
        m.addSectionHeader ("REMAP " + c.hwLabel + "  (CC " + juce::String (c.cc) + ")");
        const auto curT = resolveTargetId (c);
        int idx = 1;
        for (const auto& opt : kTargets)
            m.addItem (idx++, opt.label, true, curT == opt.target);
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
            const int numT = static_cast<int> (sizeof (kTargets) / sizeof (kTargets[0]));
            if (ti >= 0 && ti < numT)
            {
                StageMidiMapper::instance().setMapping (ccNum, kTargets[ti].target, kTargets[ti].label);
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
        auto chassis = getLocalBounds().withTrimmedTop (48).reduced (14, 10).toFloat();
        if (chassis.getWidth() < 200.0f || chassis.getHeight() < 200.0f) return;

        if (activeTab == ControllerTab::LaunchControlXL3)
        {
            // Authentic Novation Launch Control XL 3 Layout:
            // Top bar: Logo + OLED Display | Left/Main 8 columns: 3x8 Endless Encoders + 8x 60mm Faders + 2x8 RGB Buttons!
            auto inner = chassis.reduced (18.0f, 14.0f);
            inner.removeFromTop (44.0f); // OLED + Novation header area

            auto mainGrid = inner.withTrimmedRight (126.0f);
            const float colW = mainGrid.getWidth() / 8.0f;

            // 3 Rows of 8 Endless Encoders (24 total!)
            static const char* kRow1Names[8] = { "BRIGHT", "SWELL", "WARMTH", "DRIVE", "MOD", "DELAY", "REVERB", "DRONE" };
            static const char* kRow2Names[8] = { "MOD RT", "MOD DP", "AMP DRV", "EQ LOW", "EQ MID", "EQ HI", "DLY MIX", "DRN FLT" };
            static const char* kRow3Names[8] = { "REV DCY", "REV MIX", "COMP", "DLY FB", "TONE", "DRN VOL", "L1 PAN", "L2 PAN" };
            static const char* kRow2Tgts[8]  = { "macro:4", "macro:4", "macro:3", "macro:2", "macro:0", "macro:0", "macro:5", "droneFilter" };
            static const char* kRow3Tgts[8]  = { "macro:6", "macro:6", "macro:3", "macro:5", "macro:2", "droneVol", "macro:0", "macro:1" };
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
                { "macro:0", "macro:2", "macro:1", "macro:6" },
                { "macro:2", "macro:0", "macro:0", "macro:3" },
                { "macro:4", "macro:5", "droneFilter", "droneVol" }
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
        else // Nektar Keys + Pedals
        {
            auto inner = chassis.reduced (24.0f, 20.0f);
            inner.removeFromTop (48.0f);
            auto faderArea = inner.removeFromLeft (inner.getWidth() * 0.50f);
            inner.removeFromLeft (20.0f);
            const float fw = faderArea.getWidth() / 4.0f;
            static const char* kNf[4] = { "L1 PIANO", "L2 PAD", "L3 LEAD", "L4 BASS" };
            static const juce::uint32 kNc[4] = { 0xff46b5d8, 0xff9b66e0, 0xffe08b3e, 0xff46c77c };
            for (int i = 0; i < 4; ++i)
                controls.push_back ({ ControlSpec::Shape::Fader, faderArea.removeFromLeft (fw).reduced (10.0f, 8.0f),
                                      73 + i, false, "FADER " + juce::String (i + 1), "lvol:" + juce::String (i), kNf[i], juce::Colour (kNc[i]) });

            auto potRow = inner.removeFromTop (115.0f);
            const float pw = potRow.getWidth() / 4.0f;
            static const char* kNp[4] = { "BRIGHT", "SWELL", "WARMTH", "REVERB" };
            static const char* kNt[4] = { "macro:0", "macro:1", "macro:2", "macro:6" };
            for (int i = 0; i < 4; ++i)
                controls.push_back ({ ControlSpec::Shape::Encoder, potRow.removeFromLeft (pw).reduced (6.0f, 6.0f),
                                      77 + i, false, "POT " + juce::String (i + 1), kNt[i], kNp[i], TabLogicTheme::kAmberTape });

            inner.removeFromTop (14.0f);
            auto pedRow = inner.removeFromTop (110.0f);
            controls.push_back ({ ControlSpec::Shape::Fader, pedRow.removeFromLeft (pedRow.getWidth() * 0.5f).reduced (16.0f, 4.0f),
                                  11, false, "EXPR PEDAL", "macro:1", "PAD SWELL", juce::Colour (0xff9b66e0) });
            controls.push_back ({ ControlSpec::Shape::Button, pedRow.reduced (16.0f, 20.0f),
                                  64, false, "SUSTAIN", "sustain", "HOLD (SPILLOVER)", juce::Colour (0xff46c77c) });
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
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.68f));
        g.setFont (TabLogicTheme::lcdFont (7.6f));
        g.drawText ("CC" + juce::String (c.cc), topLbl.toNearestInt(), juce::Justification::centred);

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
    int junoKnobBank = 0; // 0=Patch, 1=EQ/FX, 2=Assign 1-4
    juce::TextButton tabXl3Btn    { "Novation Launch Control XL 3" };
    juce::TextButton tabJunoBtn   { "Roland JUNO-DS88" };
    juce::TextButton tabNektarBtn { "Nektar Keys" };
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
