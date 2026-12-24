#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <functional>
#include <mutex>
#include <vector>

/**
 * Ableton Live–inspired MIDI Controller Mapping Engine for Prosody Stage:
 *  - Supports instant MIDI Learn: arm any target (Layer Volume, Layer M/ON, 8 Macros,
 *    6 FX Module ON/OFF, 12 FX Knobs, Scene A/B/A+B, Play/Stop, Drone) and twist ANY knob
 *    or move ANY fader on Nektar / Novation Launch Control XL Mk3 / Roland to bind it!
 *  - Ships with curated presets for Nektar Keys, Novation Launch Control XL Mk3, and Roland.
 *  - Persists user mappings cleanly to ~/Library/Application Support/TabLogicDAW/stage_midi_map.xml.
 */
struct StageMidiMapping
{
    int ccNumber = -1;     // 0..127
    int channel  = 0;      // 0 = Any MIDI channel, 1..16 = specific
    juce::String targetId; // e.g. "macro:0", "lvol:0", "layer:0", "fxon:4", "fxval:10", "scene:2"
    juce::String label;    // Human-readable name, e.g. "Macro: REVERB"
    float minVal = 0.0f;
    float maxVal = 1.0f;
};

class StageMidiMapper
{
public:
    static StageMidiMapper& instance()
    {
        static StageMidiMapper inst;
        return inst;
    }

    StageMidiMapper()
    {
        if (! loadFromDisk())
            loadFactoryPreset (0); // Nektar Keys default
    }

    void setMidiMapMode (bool active) noexcept
    {
        midiMapMode.store (active, std::memory_order_relaxed);
        if (! active) cancelLearn();
    }
    bool isMidiMapMode() const noexcept { return midiMapMode.load (std::memory_order_relaxed); }

    void armLearn (const juce::String& targetId, const juce::String& label)
    {
        std::lock_guard<std::mutex> lk (mtx);
        learningTargetId = targetId;
        learningLabel = label;
    }

    void cancelLearn()
    {
        std::lock_guard<std::mutex> lk (mtx);
        learningTargetId.clear();
        learningLabel.clear();
    }

    juce::String getLearningTargetId() const
    {
        std::lock_guard<std::mutex> lk (mtx);
        return learningTargetId;
    }

    juce::String getLearningLabel() const
    {
        std::lock_guard<std::mutex> lk (mtx);
        return learningLabel;
    }

    /** Called from audio/MIDI thread whenever a hardware CC arrives! Lock-free queue for real-time safety. */
    void pushHardwareCc (int channel, int ccNum, int val0to127) noexcept
    {
        lastCcChannel.store (channel, std::memory_order_relaxed);
        lastCcNumber.store (ccNum, std::memory_order_relaxed);
        lastCcValue.store (val0to127, std::memory_order_relaxed);
        const uint32_t w = fifoWrite.load (std::memory_order_relaxed);
        auto& slot = fifo[w % kFifoSize];
        slot.channel = channel;
        slot.cc = ccNum;
        slot.val = val0to127;
        fifoWrite.store (w + 1, std::memory_order_release);
    }

    struct CcEvent { int channel = 1; int cc = 0; int val = 0; };

    /** Drained on UI timer (24-30 Hz) to execute MIDI Learn & dispatch mapped targets safely! */
    void drainEvents (const std::function<void (const StageMidiMapping&, float normVal)>& onTarget,
                      const std::function<void (const StageMidiMapping&)>& onLearned = nullptr)
    {
        uint32_t r = fifoRead.load (std::memory_order_relaxed);
        const uint32_t w = fifoWrite.load (std::memory_order_acquire);
        while (r != w)
        {
            const auto ev = fifo[r % kFifoSize];
            ++r;

            // Check if currently learning a target!
            bool learnedNow = false;
            StageMidiMapping learnedMap;
            {
                std::lock_guard<std::mutex> lk (mtx);
                if (learningTargetId.isNotEmpty() && ev.cc != 64) // never hijack sustain pedal CC64!
                {
                    // Replace existing binding for this targetId or same CC
                    mappings.erase (std::remove_if (mappings.begin(), mappings.end(),
                        [&] (const StageMidiMapping& m)
                        {
                            return m.targetId == learningTargetId || m.ccNumber == ev.cc;
                        }), mappings.end());

                    learnedMap.ccNumber = ev.cc;
                    learnedMap.channel  = 0; // omni for stage reliability
                    learnedMap.targetId = learningTargetId;
                    learnedMap.label    = learningLabel;
                    mappings.push_back (learnedMap);
                    learningTargetId.clear();
                    learningLabel.clear();
                    learnedNow = true;
                }
            }
            if (learnedNow)
            {
                saveToDisk();
                if (onLearned) onLearned (learnedMap);
                continue;
            }

            // Dispatch to any matching mapped target(s)!
            std::vector<StageMidiMapping> hits;
            {
                std::lock_guard<std::mutex> lk (mtx);
                for (const auto& m : mappings)
                    if (m.ccNumber == ev.cc && (m.channel == 0 || m.channel == ev.channel))
                        hits.push_back (m);
            }
            const float norm = juce::jlimit (0.0f, 1.0f, static_cast<float> (ev.val) / 127.0f);
            for (const auto& h : hits)
            {
                const float scaled = h.minVal + norm * (h.maxVal - h.minVal);
                if (onTarget) onTarget (h, scaled);
            }
        }
        fifoRead.store (r, std::memory_order_release);
    }

    juce::String getCcBadgeForTarget (const juce::String& targetId) const
    {
        std::lock_guard<std::mutex> lk (mtx);
        for (const auto& m : mappings)
            if (m.targetId == targetId)
                return "CC" + juce::String (m.ccNumber);
        return {};
    }

    std::vector<StageMidiMapping> getAllMappings() const
    {
        std::lock_guard<std::mutex> lk (mtx);
        return mappings;
    }

    void removeMappingByIndex (int idx)
    {
        {
            std::lock_guard<std::mutex> lk (mtx);
            if (idx >= 0 && idx < static_cast<int> (mappings.size()))
                mappings.erase (mappings.begin() + idx);
        }
        saveToDisk();
    }

    void clearAllMappings()
    {
        {
            std::lock_guard<std::mutex> lk (mtx);
            mappings.clear();
        }
        saveToDisk();
    }

    void setMapping (int ccNum, const juce::String& targetId, const juce::String& label)
    {
        {
            std::lock_guard<std::mutex> lk (mtx);
            mappings.erase (std::remove_if (mappings.begin(), mappings.end(),
                [ccNum] (const StageMidiMapping& m) { return m.ccNumber == ccNum; }), mappings.end());
            mappings.push_back ({ ccNum, 0, targetId, label, 0.0f, 1.0f });
        }
        saveToDisk();
    }

    /** Loads curated controller preset: 0=Nektar Keys, 1=Novation Launch Control XL3, 2=Roland Weighted */
    void loadFactoryPreset (int profileIdx)
    {
        {
            std::lock_guard<std::mutex> lk (mtx);
            mappings.clear();
            auto add = [this] (int cc, const char* tid, const char* lbl)
            {
                mappings.push_back ({ cc, 0, tid, lbl, 0.0f, 1.0f });
            };

            if (profileIdx == 1) // Novation Launch Control XL Mk3 & Launchkey Mk3
            {
                add (77, "lvol:0",  "Layer 1: Main Piano Vol");
                add (78, "lvol:1",  "Layer 2: Warm Pad Vol");
                add (79, "lvol:2",  "Layer 3: Synth Lead Vol");
                add (80, "lvol:3",  "Layer 4: Sub / Bass Vol");
                add (81, "macro:4", "Macro: MOD Depth");
                add (82, "macro:5", "Macro: DELAY Mix");
                add (83, "macro:6", "Macro: REVERB Mix");
                add (84, "macro:7", "Macro: DRONE Level");

                static const char* kMacLbls[8] = {
                    "Macro: BRIGHT", "Macro: SWELL", "Macro: WARMTH", "Macro: DRIVE",
                    "Macro: MOD", "Macro: DELAY", "Macro: REVERB", "Macro: DRONE"
                };
                for (int i = 0; i < 8; ++i)
                    add (13 + i, ("macro:" + juce::String (i)).toRawUTF8(), kMacLbls[i]);
                add (11, "macro:1", "Pedal: Pad SWELL");
            }
            else if (profileIdx == 2 || profileIdx == 3) // Roland Weighted
            {
                add (11, "macro:1", "Expression Pedal: Pad SWELL");
                add (1,  "macro:0", "Mod Wheel: BRIGHT / Filter");
            }
            else // Nektar Impact / Panorama Keys
            {
                add (73, "lvol:0",  "Layer 1: Main Piano Vol");
                add (74, "lvol:1",  "Layer 2: Warm Pad Vol");
                add (75, "lvol:2",  "Layer 3: Synth Lead Vol");
                add (76, "lvol:3",  "Layer 4: Sub / Bass Vol");
                add (77, "macro:0", "Macro: BRIGHT");
                add (78, "macro:4", "Macro: MOD Depth");
                add (79, "macro:5", "Macro: DELAY Mix");
                add (80, "macro:6", "Macro: REVERB Mix");
                add (11, "macro:1", "Pedal: Pad SWELL");
                add (7,  "macro:1", "Vol Pedal: Pad SWELL");
            }
        }
        saveToDisk();
    }

    juce::String getLastMidiActivityText() const
    {
        const int cc = lastCcNumber.load (std::memory_order_relaxed);
        if (cc < 0) return "Move any knob or fader on your controller...";
        return "Last MIDI: Ch " + juce::String (lastCcChannel.load (std::memory_order_relaxed))
               + "  CC " + juce::String (cc)
               + "  =  " + juce::String (lastCcValue.load (std::memory_order_relaxed));
    }

    static juce::File getMapFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("stage_midi_map.xml");
    }

    void saveToDisk()
    {
        auto root = std::make_unique<juce::XmlElement> ("ProsodyStageMidiMap");
        {
            std::lock_guard<std::mutex> lk (mtx);
            for (const auto& m : mappings)
            {
                auto* el = root->createNewChildElement ("Map");
                el->setAttribute ("cc", m.ccNumber);
                el->setAttribute ("ch", m.channel);
                el->setAttribute ("target", m.targetId);
                el->setAttribute ("label", m.label);
                el->setAttribute ("min", m.minVal);
                el->setAttribute ("max", m.maxVal);
            }
        }
        root->writeTo (getMapFile());
    }

    bool loadFromDisk()
    {
        const auto f = getMapFile();
        if (! f.existsAsFile()) return false;
        auto xml = juce::XmlDocument::parse (f);
        if (xml == nullptr || ! xml->hasTagName ("ProsodyStageMidiMap")) return false;
        std::lock_guard<std::mutex> lk (mtx);
        mappings.clear();
        for (auto* el : xml->getChildWithTagNameIterator ("Map"))
        {
            StageMidiMapping m;
            m.ccNumber = el->getIntAttribute ("cc", -1);
            m.channel  = el->getIntAttribute ("ch", 0);
            m.targetId = el->getStringAttribute ("target");
            m.label    = el->getStringAttribute ("label");
            m.minVal   = static_cast<float> (el->getDoubleAttribute ("min", 0.0));
            m.maxVal   = static_cast<float> (el->getDoubleAttribute ("max", 1.0));
            if (m.ccNumber >= 0 && m.targetId.isNotEmpty())
                mappings.push_back (m);
        }
        return ! mappings.empty();
    }

private:
    static constexpr size_t kFifoSize = 128;
    std::array<CcEvent, kFifoSize> fifo {};
    std::atomic<uint32_t> fifoWrite { 0 };
    std::atomic<uint32_t> fifoRead  { 0 };
    std::atomic<bool> midiMapMode { false };
    std::atomic<int> lastCcChannel { 1 };
    std::atomic<int> lastCcNumber  { -1 };
    std::atomic<int> lastCcValue   { 0 };

    mutable std::mutex mtx;
    std::vector<StageMidiMapping> mappings;
    juce::String learningTargetId;
    juce::String learningLabel;
};

/**
 * Ableton Live–inspired MIDI Controller Mapping Panel for Prosody Stage:
 * Pick a controller preset (Nektar / Novation Launch Control XL Mk3 / Roland),
 * click any parameter -> move any hardware knob or fader to map it immediately!
 */
class StageMidiMapPanel : public juce::Component,
                          private juce::Timer
{
public:
    explicit StageMidiMapPanel (std::function<void ()> onChangedCb)
        : onChanged (std::move (onChangedCb))
    {
        presetBox.addItem ("Preset: Nektar Keys (Faders + Knobs + Pedal)", 1);
        presetBox.addItem ("Preset: Novation Launch Control XL Mk3",       2);
        presetBox.addItem ("Preset: Roland Weighted (Pedal + Mod)",        3);
        presetBox.setSelectedId (1, juce::dontSendNotification);
        addAndMakeVisible (presetBox);

        loadPresetBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff275d73));
        loadPresetBtn.onClick = [this]
        {
            StageMidiMapper::instance().loadFactoryPreset (presetBox.getSelectedId() - 1);
            rebuildRows();
            if (onChanged) onChanged();
        };
        addAndMakeVisible (loadPresetBtn);

        clearAllBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff7d2b25));
        clearAllBtn.onClick = [this]
        {
            StageMidiMapper::instance().clearAllMappings();
            rebuildRows();
            if (onChanged) onChanged();
        };
        addAndMakeVisible (clearAllBtn);

        activityLabel.setFont (juce::Font (juce::FontOptions ("SF Mono", 11.0f, juce::Font::plain)));
        activityLabel.setColour (juce::Label::textColourId, juce::Colour (0xff5cd4f2));
        addAndMakeVisible (activityLabel);

        learnStatusLabel.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
        learnStatusLabel.setColour (juce::Label::textColourId, juce::Colour (0xffcfac77));
        addAndMakeVisible (learnStatusLabel);

        // Quick 1-click Learn targets (Ableton style: click target -> twist hardware knob/fader!)
        struct TargetDef { const char* id; const char* lbl; };
        static const TargetDef kTargets[] = {
            { "lvol:0",  "1. Piano Vol" },   { "lvol:1",  "2. Pad Vol" },
            { "lvol:2",  "3. Lead Vol" },    { "lvol:3",  "4. Bass Vol" },
            { "layer:0", "1. Piano M/ON" },  { "layer:1", "2. Pad M/ON" },
            { "layer:2", "3. Lead M/ON" },   { "layer:3", "4. Bass M/ON" },
            { "macro:0", "Macro: BRIGHT" },  { "macro:1", "Macro: SWELL" },
            { "macro:2", "Macro: WARMTH" },  { "macro:3", "Macro: DRIVE" },
            { "macro:4", "Macro: MOD" },     { "macro:5", "Macro: DELAY" },
            { "macro:6", "Macro: REVERB" },  { "macro:7", "Macro: DRONE" },
            { "fxon:0",  "FX: Mod ON/OFF" }, { "fxon:1",  "FX: Drive ON/OFF" },
            { "fxon:3",  "FX: Delay ON/OFF"},{ "fxon:4",  "FX: Reverb ON/OFF" },
            { "fxval:0", "FX: Mod Rate" },   { "fxval:1", "FX: Mod Depth" },
            { "fxval:2", "FX: Amp Drive" },  { "fxval:3", "FX: Amp Tone" },
            { "fxval:4", "FX: EQ Low" },     { "fxval:5", "FX: EQ Mid" },
            { "fxval:6", "FX: EQ High" },    { "fxval:7", "FX: Delay Fdbk" },
            { "fxval:8", "FX: Delay Mix" },  { "fxval:9", "FX: Reverb Decay" },
            { "fxval:10","FX: Reverb Mix" }, { "fxval:11","FX: Comp Amt" },
            { "scene:0", "Scene A" },        { "scene:2", "BOTH A + B" },
            { "scene:1", "Scene B" },        { "droneToggle", "Drone ON/OFF" },
            { "droneFilter", "Drone Filter"},{ "droneVol", "Drone Vol" }
        };

        for (const auto& td : kTargets)
        {
            auto* b = learnBtns.add (new juce::TextButton (td.lbl));
            const juce::String tid (td.id);
            const juce::String lbl (td.lbl);
            b->getProperties().set ("tid", tid);
            b->getProperties().set ("baseLbl", lbl);
            b->onClick = [this, tid, lbl]
            {
                auto& mm = StageMidiMapper::instance();
                if (mm.getLearningTargetId() == tid) mm.cancelLearn();
                else                                 mm.armLearn (tid, lbl);
                refreshLearnButtonStates();
            };
            addAndMakeVisible (b);
        }

        rebuildRows();
        setSize (720, 640);
        startTimerHz (15);
    }

    ~StageMidiMapPanel() override
    {
        stopTimer();
        StageMidiMapper::instance().cancelLearn();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff151c19));
        g.setColour (juce::Colour (0xffcfac77));
        g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
        g.drawText ("CLICK ANY STAGE CONTROL BELOW -> MOVE ANY KNOB OR FADER ON YOUR CONTROLLER TO MAP IT",
                    12, 74, getWidth() - 24, 18, juce::Justification::centredLeft);

        if (! listBounds.isEmpty())
        {
            g.setColour (juce::Colour (0xff101513));
            g.fillRoundedRectangle (listBounds.toFloat(), 6.0f);
            g.setColour (juce::Colour (0xff56412e));
            g.drawRoundedRectangle (listBounds.toFloat(), 6.0f, 1.0f);

            const auto maps = StageMidiMapper::instance().getAllMappings();
            int y = listBounds.getY() + 6;
            g.setFont (juce::Font (juce::FontOptions ("SF Mono", 10.5f, juce::Font::plain)));
            for (int i = 0; i < static_cast<int> (maps.size()); ++i)
            {
                if (y + 20 > listBounds.getBottom() - 4) break;
                const auto& m = maps[static_cast<size_t> (i)];
                g.setColour (juce::Colour (0xff5cd4f2));
                g.drawText ("CC " + juce::String (m.ccNumber).paddedLeft ('0', 2), listBounds.getX() + 10, y, 54, 18, juce::Justification::centredLeft);
                g.setColour (juce::Colour (0xffebe5d5));
                g.drawText (m.label + "   (" + m.targetId + ")", listBounds.getX() + 72, y, listBounds.getWidth() - 120, 18, juce::Justification::centredLeft, true);
                y += 21;
            }
            if (maps.empty())
            {
                g.setColour (juce::Colour (0xff9b9585));
                g.drawText ("No MIDI mappings yet. Pick a Controller Preset above or click a target to MIDI Learn!",
                            listBounds.reduced (10), juce::Justification::centred);
            }
        }
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (12);
        auto top = a.removeFromTop (28);
        clearAllBtn.setBounds (top.removeFromRight (80));
        top.removeFromRight (6);
        loadPresetBtn.setBounds (top.removeFromRight (100));
        top.removeFromRight (6);
        presetBox.setBounds (top);

        a.removeFromTop (6);
        auto statusRow = a.removeFromTop (24);
        activityLabel.setBounds (statusRow.removeFromLeft (statusRow.getWidth() / 2));
        learnStatusLabel.setBounds (statusRow);

        a.removeFromTop (24); // section title space
        const int cols = 4;
        const int rows = (learnBtns.size() + cols - 1) / cols;
        const int bh = 23;
        const int gap = 4;
        const int bw = (a.getWidth() - (cols - 1) * gap) / cols;
        for (int r = 0; r < rows; ++r)
        {
            auto row = a.removeFromTop (bh);
            a.removeFromTop (gap);
            for (int c = 0; c < cols; ++c)
            {
                const int idx = r * cols + c;
                if (idx < learnBtns.size())
                    learnBtns[idx]->setBounds (row.removeFromLeft (bw));
                if (c + 1 < cols) row.removeFromLeft (gap);
            }
        }

        a.removeFromTop (6);
        listBounds = a;
        layoutDeleteButtons();
    }

private:
    void timerCallback() override
    {
        activityLabel.setText (StageMidiMapper::instance().getLastMidiActivityText(), juce::dontSendNotification);
        const auto curLearn = StageMidiMapper::instance().getLearningLabel();
        if (curLearn.isNotEmpty())
            learnStatusLabel.setText ("LISTENING -> Move knob/fader for: " + curLearn, juce::dontSendNotification);
        else
            learnStatusLabel.setText ("MIDI Learn Ready (Ableton Mode)", juce::dontSendNotification);

        const auto curCount = StageMidiMapper::instance().getAllMappings().size();
        if (curCount != lastMapCount)
            rebuildRows();
        refreshLearnButtonStates();
    }

    void refreshLearnButtonStates()
    {
        auto& mm = StageMidiMapper::instance();
        const auto curLearn = mm.getLearningTargetId();
        for (auto* b : learnBtns)
        {
            const auto tid = b->getProperties()["tid"].toString();
            const auto base = b->getProperties()["baseLbl"].toString();
            const auto badge = mm.getCcBadgeForTarget (tid);
            const bool isLearning = (curLearn == tid);
            b->setButtonText (isLearning ? ("WAIT... " + base) : (badge.isNotEmpty() ? (base + " [" + badge + "]") : base));
            b->setColour (juce::TextButton::buttonColourId,
                          isLearning ? juce::Colour (0xffb83c32)
                                     : (badge.isNotEmpty() ? juce::Colour (0xff342a5c) : juce::Colour (0xff1d2522)));
        }
    }

    void rebuildRows()
    {
        delBtns.clear();
        const auto maps = StageMidiMapper::instance().getAllMappings();
        lastMapCount = maps.size();
        for (int i = 0; i < static_cast<int> (maps.size()); ++i)
        {
            auto* db = delBtns.add (new juce::TextButton ("x"));
            db->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a2220));
            db->onClick = [this, i]
            {
                StageMidiMapper::instance().removeMappingByIndex (i);
                rebuildRows();
                if (onChanged) onChanged();
            };
            addAndMakeVisible (db);
        }
        layoutDeleteButtons();
        refreshLearnButtonStates();
        repaint();
    }

    void layoutDeleteButtons()
    {
        if (listBounds.isEmpty()) return;
        int y = listBounds.getY() + 6;
        for (int i = 0; i < delBtns.size(); ++i)
        {
            const bool fit = (y + 20 <= listBounds.getBottom() - 4);
            delBtns[i]->setVisible (fit);
            if (fit)
                delBtns[i]->setBounds (listBounds.getRight() - 32, y, 24, 18);
            y += 21;
        }
    }

    std::function<void ()> onChanged;
    juce::ComboBox presetBox;
    juce::TextButton loadPresetBtn { "Load Preset" };
    juce::TextButton clearAllBtn   { "Clear All" };
    juce::Label activityLabel, learnStatusLabel;
    juce::OwnedArray<juce::TextButton> learnBtns;
    juce::OwnedArray<juce::TextButton> delBtns;
    juce::Rectangle<int> listBounds;
    size_t lastMapCount = 0;
};
