#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <mutex>
#include <vector>

namespace te = tracktion;

/**
 * Ableton-Style 1-Click MIDI Learn & Controller Mapping Engine for Prosody Studio.
 *  - Ships with Novation Launch Control XL (Faders 1-8 -> Track Vol, Knobs -> Pan & Bus 1-2)
 *    active immediately on startup!
 *  - Click "Learn" on ANY Mixer fader/pan/send/mute/solo/master OR ANY automatable parameter
 *    of ANY loaded AU/VST3 plugin on the selected track, then wiggle a slider or knob on your
 *    Novation Launch Control XL (or any MIDI controller) to bind it instantly.
 *  - Persists automatically to ~/Library/Application Support/ProsodyStudio/studio_midi_mappings.json.
 */
struct StudioMidiMapping
{
    enum class TargetKind
    {
        TrackVol = 0,
        TrackPan,
        TrackSend1,
        TrackSend2,
        TrackMute,
        TrackSolo,
        MasterVol,
        PluginParam
    };

    int cc = -1;            // 0..127
    int channel = 0;        // 0 = omni, 1..16 = specific MIDI channel
    TargetKind kind = TargetKind::TrackVol;
    int trackIdx = 0;       // 0..N
    int pluginIndex = -1;   // index into track->pluginList for PluginParam
    int paramIndex = -1;    // index into plugin->getAutomatableParameters()
    juce::String label;
    float minVal = 0.0f;
    float maxVal = 1.0f;
};

class StudioMidiMapEngine
{
public:
    StudioMidiMapEngine()
    {
        if (! loadFromDisk())
            loadLaunchControlXlMixerPreset();
    }

    static juce::File getStorageFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("ProsodyStudio");
        dir.createDirectory();
        return dir.getChildFile ("studio_midi_mappings.json");
    }

    void loadLaunchControlXlMixerPreset()
    {
        {
            std::lock_guard<std::mutex> lk (mtx);
            mappings.clear();
            for (int i = 0; i < 8; ++i)
            {
                mappings.push_back ({ 77 + i, 0, StudioMidiMapping::TargetKind::TrackVol,   i, -1, -1,
                                      "Track " + juce::String (i + 1) + " Volume", 0.0f, 1.0f });
                mappings.push_back ({ 49 + i, 0, StudioMidiMapping::TargetKind::TrackPan,   i, -1, -1,
                                      "Track " + juce::String (i + 1) + " Pan", 0.0f, 1.0f });
                mappings.push_back ({ 13 + i, 0, StudioMidiMapping::TargetKind::TrackSend1, i, -1, -1,
                                      "Track " + juce::String (i + 1) + " Bus 1 Send", 0.0f, 1.0f });
                mappings.push_back ({ 29 + i, 0, StudioMidiMapping::TargetKind::TrackSend2, i, -1, -1,
                                      "Track " + juce::String (i + 1) + " Bus 2 Send", 0.0f, 1.0f });
            }
        }
        saveToDisk();
    }

    void loadLaunchControlXlPluginPreset (te::Edit& edit, int selectedTrackIdx)
    {
        {
            std::lock_guard<std::mutex> lk (mtx);
            mappings.clear();
            // Keep Faders 1-8 mapped to Track 1-8 Volume
            for (int i = 0; i < 8; ++i)
                mappings.push_back ({ 77 + i, 0, StudioMidiMapping::TargetKind::TrackVol, i, -1, -1,
                                      "Track " + juce::String (i + 1) + " Volume", 0.0f, 1.0f });

            // Map Top Knobs 1-8 (CC 13-20) to first 8 parameters of first external plugin on selected track
            auto tracks = TrackSendsState::getMusicalTracks (edit);
            if (selectedTrackIdx >= 0 && selectedTrackIdx < tracks.size())
            {
                auto* tr = tracks[selectedTrackIdx];
                for (int pi = 0; pi < tr->pluginList.size(); ++pi)
                {
                    if (auto* ext = dynamic_cast<te::ExternalPlugin*> (tr->pluginList[pi]))
                    {
                        auto params = ext->getAutomatableParameters();
                        const int n = juce::jmin (8, params.size());
                        for (int k = 0; k < n; ++k)
                        {
                            mappings.push_back ({ 13 + k, 0, StudioMidiMapping::TargetKind::PluginParam,
                                                  selectedTrackIdx, pi, k,
                                                  ext->getName() + ": " + params[k]->getParameterName(), 0.0f, 1.0f });
                        }
                        break;
                    }
                }
            }
        }
        saveToDisk();
    }

    void clearAll()
    {
        {
            std::lock_guard<std::mutex> lk (mtx);
            mappings.clear();
            learningActive = false;
        }
        saveToDisk();
    }

    void armLearn (const StudioMidiMapping& targetTemplate)
    {
        std::lock_guard<std::mutex> lk (mtx);
        pendingLearnTarget = targetTemplate;
        learningActive = true;
    }

    void cancelLearn()
    {
        std::lock_guard<std::mutex> lk (mtx);
        learningActive = false;
    }

    bool isLearning() const
    {
        std::lock_guard<std::mutex> lk (mtx);
        return learningActive;
    }

    juce::String getLearningLabel() const
    {
        std::lock_guard<std::mutex> lk (mtx);
        return learningActive ? pendingLearnTarget.label : juce::String();
    }

    void removeMappingForTarget (StudioMidiMapping::TargetKind kind, int trackIdx, int pluginIdx = -1, int paramIdx = -1)
    {
        {
            std::lock_guard<std::mutex> lk (mtx);
            mappings.erase (std::remove_if (mappings.begin(), mappings.end(), [&] (const StudioMidiMapping& m)
            {
                return m.kind == kind && m.trackIdx == trackIdx
                    && m.pluginIndex == pluginIdx && m.paramIndex == paramIdx;
            }), mappings.end());
        }
        saveToDisk();
    }

    int findCcForTarget (StudioMidiMapping::TargetKind kind, int trackIdx, int pluginIdx = -1, int paramIdx = -1) const
    {
        std::lock_guard<std::mutex> lk (mtx);
        for (const auto& m : mappings)
            if (m.kind == kind && m.trackIdx == trackIdx
                && m.pluginIndex == pluginIdx && m.paramIndex == paramIdx)
                return m.cc;
        return -1;
    }

    std::vector<StudioMidiMapping> getSnapshot() const
    {
        std::lock_guard<std::mutex> lk (mtx);
        return mappings;
    }

    struct DispatchedEvent
    {
        StudioMidiMapping mapping;
        int rawValue = 0; // 0..127
    };

    /** Called from MIDI callback thread; returns true if CC was consumed by Learn or an active mapping. */
    bool handleIncomingCc (int cc, int channel, int value, bool& learnedNewOut)
    {
        learnedNewOut = false;
        std::lock_guard<std::mutex> lk (mtx);
        if (learningActive)
        {
            // Remove any previous mapping for the same target or same CC so bindings stay 1-to-1 clean
            mappings.erase (std::remove_if (mappings.begin(), mappings.end(), [&] (const StudioMidiMapping& m)
            {
                const bool sameTarget = (m.kind == pendingLearnTarget.kind
                                         && m.trackIdx == pendingLearnTarget.trackIdx
                                         && m.pluginIndex == pendingLearnTarget.pluginIndex
                                         && m.paramIndex == pendingLearnTarget.paramIndex);
                const bool sameCc = (m.cc == cc);
                return sameTarget || sameCc;
            }), mappings.end());

            StudioMidiMapping bound = pendingLearnTarget;
            bound.cc = cc;
            bound.channel = 0; // omni across templates so Launch Control XL works on any template!
            mappings.push_back (bound);
            learningActive = false;
            learnedNewOut = true;
            lastLearnedMessage = "Mapped CC " + juce::String (cc) + " -> " + bound.label;
            pendingEvents.push_back ({ bound, value });
            return true;
        }

        bool matched = false;
        for (const auto& m : mappings)
        {
            if (m.cc == cc && (m.channel == 0 || m.channel == channel))
            {
                pendingEvents.push_back ({ m, value });
                if (pendingEvents.size() > 256)
                    pendingEvents.erase (pendingEvents.begin());
                matched = true;
            }
        }
        return matched;
    }

    std::vector<DispatchedEvent> drainPendingEvents()
    {
        std::lock_guard<std::mutex> lk (mtx);
        std::vector<DispatchedEvent> out;
        out.swap (pendingEvents);
        return out;
    }

    juce::String consumeLastLearnedMessage()
    {
        std::lock_guard<std::mutex> lk (mtx);
        auto s = lastLearnedMessage;
        lastLearnedMessage.clear();
        return s;
    }

    /** Applies a single mapped CC event on the message thread to Edit tracks, Master, or AU/VST3 plugins! */
    static bool applyEventToEdit (te::Edit& edit, const DispatchedEvent& ev)
    {
        const auto& m = ev.mapping;
        const int val = juce::jlimit (0, 127, ev.rawValue);
        const float norm = static_cast<float> (val) / 127.0f;

        if (m.kind == StudioMidiMapping::TargetKind::MasterVol)
        {
            if (auto mv = edit.getMasterVolumePlugin())
            {
                float db = -60.0f;
                if (val <= 0) db = -60.0f;
                else if (val >= 99 && val <= 101) db = 0.0f;
                else if (val < 100) db = -60.0f * (1.0f - std::pow (static_cast<float> (val) / 100.0f, 0.58f));
                else db = 6.0f * (static_cast<float> (val - 100) / 27.0f);
                mv->setVolumeDb (juce::jlimit (-60.0f, 6.0f, db));
                return true;
            }
            return false;
        }

        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (m.trackIdx < 0 || m.trackIdx >= tracks.size())
            return false;
        auto* tr = tracks[m.trackIdx];
        if (tr == nullptr)
            return false;

        switch (m.kind)
        {
            case StudioMidiMapping::TargetKind::TrackVol:
            {
                float db = -60.0f;
                if (val <= 0) db = -60.0f;
                else if (val >= 99 && val <= 101) db = 0.0f;
                else if (val < 100) db = -60.0f * (1.0f - std::pow (static_cast<float> (val) / 100.0f, 0.58f));
                else db = 6.0f * (static_cast<float> (val - 100) / 27.0f);
                if (auto* vp = tr->getVolumePlugin())
                {
                    vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, db));
                    return true;
                }
                break;
            }
            case StudioMidiMapping::TargetKind::TrackPan:
            {
                const float pan = (val >= 62 && val <= 65) ? 0.0f : juce::jlimit (-1.0f, 1.0f, norm * 2.0f - 1.0f);
                if (auto* vp = tr->getVolumePlugin())
                {
                    vp->setPan (pan);
                    return true;
                }
                break;
            }
            case StudioMidiMapping::TargetKind::TrackSend1:
            case StudioMidiMapping::TargetKind::TrackSend2:
            {
                const int busSlot = (m.kind == StudioMidiMapping::TargetKind::TrackSend1) ? 0 : 1;
                const double sDb = (val <= 1) ? -60.0 : (-48.0 + static_cast<double> (norm) * 48.0);
                auto st = TrackSendsState::loadFromTrack (*tr);
                st.slots[static_cast<size_t> (busSlot)].busIndex = busSlot;
                st.slots[static_cast<size_t> (busSlot)].enabled  = (val > 1);
                st.slots[static_cast<size_t> (busSlot)].gainDb   = sDb;
                TrackSendsState::saveToTrack (*tr, st);
                return true;
            }
            case StudioMidiMapping::TargetKind::TrackMute:
                tr->setMute (val >= 64);
                return true;
            case StudioMidiMapping::TargetKind::TrackSolo:
                tr->setSolo (val >= 64);
                return true;
            case StudioMidiMapping::TargetKind::PluginParam:
            {
                if (m.pluginIndex >= 0 && m.pluginIndex < tr->pluginList.size())
                {
                    if (auto* plug = tr->pluginList[m.pluginIndex])
                    {
                        auto params = plug->getAutomatableParameters();
                        if (m.paramIndex >= 0 && m.paramIndex < params.size())
                        {
                            auto* param = params[m.paramIndex];
                            const float scaled = m.minVal + norm * (m.maxVal - m.minVal);
                            param->setNormalisedParameter (juce::jlimit (0.0f, 1.0f, scaled), juce::sendNotification);
                            return true;
                        }
                    }
                }
                break;
            }
            case StudioMidiMapping::TargetKind::MasterVol:
                break;
        }
        return false;
    }

    void saveToDisk() const
    {
        juce::Array<juce::var> arr;
        {
            std::lock_guard<std::mutex> lk (mtx);
            for (const auto& m : mappings)
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("cc", m.cc);
                o->setProperty ("channel", m.channel);
                o->setProperty ("kind", static_cast<int> (m.kind));
                o->setProperty ("trackIdx", m.trackIdx);
                o->setProperty ("pluginIndex", m.pluginIndex);
                o->setProperty ("paramIndex", m.paramIndex);
                o->setProperty ("label", m.label);
                o->setProperty ("minVal", m.minVal);
                o->setProperty ("maxVal", m.maxVal);
                arr.add (juce::var (o));
            }
        }
        getStorageFile().replaceWithText (juce::JSON::toString (juce::var (arr), true));
    }

    bool loadFromDisk()
    {
        auto f = getStorageFile();
        if (! f.existsAsFile()) return false;
        auto parsed = juce::JSON::parse (f);
        if (! parsed.isArray() || parsed.size() == 0) return false;
        std::lock_guard<std::mutex> lk (mtx);
        mappings.clear();
        for (int i = 0; i < parsed.size(); ++i)
        {
            const auto& o = parsed[i];
            StudioMidiMapping m;
            m.cc          = static_cast<int> (o.getProperty ("cc", -1));
            m.channel     = static_cast<int> (o.getProperty ("channel", 0));
            m.kind        = static_cast<StudioMidiMapping::TargetKind> (static_cast<int> (o.getProperty ("kind", 0)));
            m.trackIdx    = static_cast<int> (o.getProperty ("trackIdx", 0));
            m.pluginIndex = static_cast<int> (o.getProperty ("pluginIndex", -1));
            m.paramIndex  = static_cast<int> (o.getProperty ("paramIndex", -1));
            m.label       = o.getProperty ("label", "").toString();
            m.minVal      = static_cast<float> (o.getProperty ("minVal", 0.0));
            m.maxVal      = static_cast<float> (o.getProperty ("maxVal", 1.0));
            if (m.cc >= 0 && m.cc <= 127)
                mappings.push_back (m);
        }
        return ! mappings.empty();
    }

private:
    mutable std::mutex mtx;
    std::vector<StudioMidiMapping> mappings;
    std::vector<DispatchedEvent> pendingEvents;
    bool learningActive = false;
    StudioMidiMapping pendingLearnTarget;
    juce::String lastLearnedMessage;
};

//==============================================================================
// Ableton-Style 1-Click MIDI Learn & Controller Mapping Dialog for Prosody Studio
//==============================================================================
class StudioMidiMapperPanel : public juce::Component,
                              private juce::Timer
{
public:
    StudioMidiMapperPanel (StudioMidiMapEngine& mapEngine,
                           te::Edit& editRef,
                           int initialTrackIdx)
        : engine (mapEngine), edit (editRef), activeTrackIdx (initialTrackIdx)
    {
        presetBox.addItem ("Preset: Novation Launch Control XL (Mixer 1-8)", 1);
        presetBox.addItem ("Preset: Launch Control XL (Track Vol + Active Plugin Knobs 1-8)", 2);
        presetBox.setSelectedId (1, juce::dontSendNotification);
        presetBox.onChange = [this]
        {
            if (presetBox.getSelectedId() == 1)
                engine.loadLaunchControlXlMixerPreset();
            else if (presetBox.getSelectedId() == 2)
                engine.loadLaunchControlXlPluginPreset (edit, activeTrackIdx);
            rebuildRows();
        };
        addAndMakeVisible (presetBox);

        clearAllBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.45f));
        clearAllBtn.onClick = [this] { engine.clearAll(); rebuildRows(); };
        addAndMakeVisible (clearAllBtn);

        cancelLearnBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kAmberTape.darker (0.25f));
        cancelLearnBtn.onClick = [this] { engine.cancelLearn(); repaint(); };
        addAndMakeVisible (cancelLearnBtn);

        paramSearchBox.setTextToShowWhenEmpty ("Filter plugin knobs (e.g. Cutoff, Wah, Reverb, Drive)...", TabLogicTheme::kMutedCream.withAlpha (0.55f));
        paramSearchBox.onTextChange = [this] { rebuildPluginRows(); };
        addAndMakeVisible (paramSearchBox);

        mixerViewport.setViewedComponent (&mixerListComp, false);
        mixerViewport.setScrollBarsShown (true, false);
        addAndMakeVisible (mixerViewport);

        pluginViewport.setViewedComponent (&pluginListComp, false);
        pluginViewport.setScrollBarsShown (true, false);
        addAndMakeVisible (pluginViewport);

        rebuildRows();
        setSize (860, 560);
        startTimerHz (12);
    }

    ~StudioMidiMapperPanel() override
    {
        stopTimer();
        engine.cancelLearn();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (TabLogicTheme::kForestBg);
        auto r = getLocalBounds().reduced (14, 10);

        g.setColour (TabLogicTheme::kLcdText);
        g.setFont (TabLogicTheme::uiFont (15.5f, true));
        g.drawText ("MIDI CONTROLLER & ABLETON-STYLE 1-CLICK LEARN (NOVATION LAUNCH CONTROL XL)",
                    r.removeFromTop (24), juce::Justification::centredLeft);

        auto statusR = r.removeFromTop (24);
        const bool learning = engine.isLearning();
        g.setColour (learning ? TabLogicTheme::kAmberTape.withAlpha (0.22f) : TabLogicTheme::kPanelDark);
        g.fillRoundedRectangle (statusR.toFloat(), 5.0f);
        g.setColour (learning ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge);
        g.drawRoundedRectangle (statusR.toFloat(), 5.0f, 1.0f);
        g.setColour (learning ? TabLogicTheme::kLcdText : TabLogicTheme::kMutedCream);
        g.setFont (TabLogicTheme::uiFont (11.5f, learning));
        g.drawText (learning
                        ? ("LEARNING -> Wiggle any slider or knob on your Novation Launch Control XL for: " + engine.getLearningLabel())
                        : "Click 'Learn' on any Mixer control or Plugin knob below, then move any slider/knob on your controller.",
                    statusR.reduced (10, 0), juce::Justification::centredLeft);

        // Column headers
        const int colTop = 104;
        const int halfW = (getWidth() - 38) / 2;
        g.setColour (TabLogicTheme::kAmberTape);
        g.setFont (TabLogicTheme::uiFont (11.5f, true));
        g.drawText ("MIXER & CONSOLE TARGETS", 14, colTop, halfW, 18, juce::Justification::centredLeft);
        g.drawText ("SELECTED TRACK PLUG-IN KNOBS (AU / VST3)", 24 + halfW, colTop, halfW, 18, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 10);
        r.removeFromTop (56);

        auto ctrlRow = r.removeFromTop (28);
        presetBox.setBounds (ctrlRow.removeFromLeft (370));
        ctrlRow.removeFromLeft (8);
        cancelLearnBtn.setBounds (ctrlRow.removeFromLeft (118));
        clearAllBtn.setBounds (ctrlRow.removeFromRight (96));

        r.removeFromTop (28); // column titles
        const int halfW = (r.getWidth() - 10) / 2;
        auto leftCol = r.removeFromLeft (halfW);
        r.removeFromLeft (10);
        auto rightCol = r;

        mixerViewport.setBounds (leftCol);
        paramSearchBox.setBounds (rightCol.removeFromTop (26));
        rightCol.removeFromTop (6);
        pluginViewport.setBounds (rightCol);

        layoutList (mixerListComp, mixerRows, leftCol.getWidth() - 14);
        layoutList (pluginListComp, pluginRows, rightCol.getWidth() - 14);
    }

private:
    struct MapRow : public juce::Component
    {
        StudioMidiMapping target;
        int assignedCc = -1;
        bool isArmed = false;
        juce::TextButton learnBtn { "Learn" };
        juce::TextButton clearBtn { "x" };
        std::function<void ()> onLearn;
        std::function<void ()> onClear;

        MapRow (const StudioMidiMapping& t, int cc, bool armed)
            : target (t), assignedCc (cc), isArmed (armed)
        {
            learnBtn.setButtonText (armed ? "Wiggle..." : (cc >= 0 ? ("CC " + juce::String (cc)) : "Learn"));
            learnBtn.setColour (juce::TextButton::buttonColourId,
                                armed ? TabLogicTheme::kAmberTape.darker (0.15f)
                                      : (cc >= 0 ? TabLogicTheme::kForestAccent.darker (0.25f) : TabLogicTheme::kPanelBg));
            learnBtn.onClick = [this] { if (onLearn) onLearn(); };
            addAndMakeVisible (learnBtn);

            clearBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPanelDark);
            clearBtn.setVisible (cc >= 0);
            clearBtn.onClick = [this] { if (onClear) onClear(); };
            addAndMakeVisible (clearBtn);
        }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat().reduced (0.0f, 1.0f);
            g.setColour (isArmed ? TabLogicTheme::kAmberTape.withAlpha (0.18f) : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (b, 4.0f);
            g.setColour (isArmed ? TabLogicTheme::kAmberTape : TabLogicTheme::kWalnutEdge.withAlpha (0.45f));
            g.drawRoundedRectangle (b, 4.0f, 0.8f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (11.0f, assignedCc >= 0));
            g.drawText (target.label, getLocalBounds().withTrimmedLeft (8).withTrimmedRight (104),
                        juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (4, 3);
            clearBtn.setBounds (r.removeFromRight (22));
            r.removeFromRight (4);
            learnBtn.setBounds (r.removeFromRight (74));
        }
    };

    void timerCallback() override
    {
        const auto learned = engine.consumeLastLearnedMessage();
        if (learned.isNotEmpty())
        {
            engine.saveToDisk();
            rebuildRows();
            repaint();
        }
    }

    void layoutList (juce::Component& container, juce::OwnedArray<MapRow>& rows, int width)
    {
        const int rowH = 28;
        container.setSize (juce::jmax (200, width), juce::jmax (100, rows.size() * rowH + 6));
        for (int i = 0; i < rows.size(); ++i)
            rows[i]->setBounds (2, i * rowH + 2, container.getWidth() - 4, rowH - 2);
    }

    void addRow (juce::Component& parent, juce::OwnedArray<MapRow>& arr, const StudioMidiMapping& tmpl)
    {
        const int cc = engine.findCcForTarget (tmpl.kind, tmpl.trackIdx, tmpl.pluginIndex, tmpl.paramIndex);
        const bool armed = engine.isLearning() && engine.getLearningLabel() == tmpl.label;
        auto* row = arr.add (new MapRow (tmpl, cc, armed));
        row->onLearn = [this, tmpl] { engine.armLearn (tmpl); rebuildRows(); repaint(); };
        row->onClear = [this, tmpl]
        {
            engine.removeMappingForTarget (tmpl.kind, tmpl.trackIdx, tmpl.pluginIndex, tmpl.paramIndex);
            rebuildRows();
            repaint();
        };
        parent.addAndMakeVisible (row);
    }

    void rebuildRows()
    {
        mixerRows.clear();
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        const int nTr = juce::jmax (8, tracks.size());

        addRow (mixerListComp, mixerRows, { -1, 0, StudioMidiMapping::TargetKind::MasterVol, 0, -1, -1, "Master Stereo Out Volume", 0.0f, 1.0f });
        for (int i = 0; i < juce::jmin (16, nTr); ++i)
        {
            const juce::String trName = (i < tracks.size() && tracks[i] != nullptr)
                                            ? ("T" + juce::String (i + 1) + " " + tracks[i]->getName())
                                            : ("Track " + juce::String (i + 1));
            addRow (mixerListComp, mixerRows, { -1, 0, StudioMidiMapping::TargetKind::TrackVol,   i, -1, -1, trName + " — Volume",     0.0f, 1.0f });
            addRow (mixerListComp, mixerRows, { -1, 0, StudioMidiMapping::TargetKind::TrackPan,   i, -1, -1, trName + " — Pan",        0.0f, 1.0f });
            addRow (mixerListComp, mixerRows, { -1, 0, StudioMidiMapping::TargetKind::TrackSend1, i, -1, -1, trName + " — Bus 1 Send", 0.0f, 1.0f });
            addRow (mixerListComp, mixerRows, { -1, 0, StudioMidiMapping::TargetKind::TrackSend2, i, -1, -1, trName + " — Bus 2 Send", 0.0f, 1.0f });
            addRow (mixerListComp, mixerRows, { -1, 0, StudioMidiMapping::TargetKind::TrackMute,  i, -1, -1, trName + " — Mute",       0.0f, 1.0f });
            addRow (mixerListComp, mixerRows, { -1, 0, StudioMidiMapping::TargetKind::TrackSolo,  i, -1, -1, trName + " — Solo",       0.0f, 1.0f });
        }

        rebuildPluginRows();
        layoutList (mixerListComp, mixerRows, juce::jmax (300, mixerViewport.getWidth() - 14));
    }

    void rebuildPluginRows()
    {
        pluginRows.clear();
        const auto filter = paramSearchBox.getText().trim().toLowerCase();
        auto tracks = TrackSendsState::getMusicalTracks (edit);
        if (activeTrackIdx >= 0 && activeTrackIdx < tracks.size())
        {
            auto* tr = tracks[activeTrackIdx];
            if (tr != nullptr)
            {
                for (int pi = 0; pi < tr->pluginList.size(); ++pi)
                {
                    if (auto* ext = dynamic_cast<te::ExternalPlugin*> (tr->pluginList[pi]))
                    {
                        auto params = ext->getAutomatableParameters();
                        int added = 0;
                        for (int k = 0; k < params.size() && added < 64; ++k)
                        {
                            const auto pName = params[k]->getParameterName();
                            const auto fullLbl = ext->getName() + ": " + pName;
                            if (filter.isNotEmpty() && ! fullLbl.toLowerCase().contains (filter))
                                continue;
                            addRow (pluginListComp, pluginRows, {
                                -1, 0, StudioMidiMapping::TargetKind::PluginParam,
                                activeTrackIdx, pi, k, fullLbl, 0.0f, 1.0f
                            });
                            ++added;
                        }
                    }
                }
            }
        }
        layoutList (pluginListComp, pluginRows, juce::jmax (300, pluginViewport.getWidth() - 14));
    }

    StudioMidiMapEngine& engine;
    te::Edit& edit;
    int activeTrackIdx = 0;
    juce::ComboBox presetBox;
    juce::TextButton cancelLearnBtn { "Cancel Learn" };
    juce::TextButton clearAllBtn { "Clear All" };
    juce::TextEditor paramSearchBox;
    juce::Viewport mixerViewport, pluginViewport;
    juce::Component mixerListComp, pluginListComp;
    juce::OwnedArray<MapRow> mixerRows, pluginRows;
};
