#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"

#include <array>
#include <functional>

namespace te = tracktion;

/**
 * Per-track auxiliary bus sends (Bus 1 Reverb, Bus 2 Delay, Bus 3 Chorus, Bus 4 Custom Aux),
 * stored directly on te::AudioTrack::state, wired to REAL Tracktion Engine AuxSendPlugin ->
 * AuxReturnPlugin (+ ReverbPlugin / DelayPlugin / ChorusPlugin) return buses, and exported
 * into lukedaw/1 project.json "sends".
 */
struct TrackSendsState
{
    static constexpr int kNumBuses = 4;

    struct SendSlot
    {
        int busIndex = -1; // -1 = unassigned ("+ Send"), 0..3 = Bus 1..4
        juce::String busName;
        double gainDb = -60.0; // -60 dB = off
        bool enabled = false;
    };

    std::array<SendSlot, 2> slots {{
        { -1, "Bus 1 (Reverb)", -60.0, false },
        { -1, "Bus 2 (Delay)",  -60.0, false }
    }};

    static juce::String defaultBusName (int busIndex)
    {
        switch (busIndex)
        {
            case 0: return "Bus 1 (Reverb)";
            case 1: return "Bus 2 (Delay)";
            case 2: return "Bus 3 (Chorus)";
            case 3: return "Bus 4 (Custom Aux)";
            default: return "Bus " + juce::String (busIndex + 1);
        }
    }

    static juce::String shortBusLabel (int busIndex)
    {
        switch (busIndex)
        {
            case 0: return "B1 Rev";
            case 1: return "B2 Dly";
            case 2: return "B3 Cho";
            case 3: return "B4 Aux";
            default: return "+ Send";
        }
    }

    static juce::String auxTrackTitle (int busIndex)
    {
        switch (busIndex)
        {
            case 0: return "Reverb";
            case 1: return "Delay";
            case 2: return "Chorus";
            case 3: return "Custom Aux";
            default: return "Aux " + juce::String (busIndex + 1);
        }
    }

    static juce::Colour busColour (int busIndex)
    {
        switch (busIndex)
        {
            case 0: return TabLogicTheme::kAmberTape;
            case 1: return juce::Colour (0xff4ea88a);
            case 2: return TabLogicTheme::kPlaySurfaceBdr.brighter (0.28f);
            default: return juce::Colour (0xff7da2b8);
        }
    }

    static bool isAuxBusTrack (const te::AudioTrack& track)
    {
        return static_cast<bool> (track.state.getProperty ("isAuxBus", false));
    }

    static int getAuxBusIndex (const te::AudioTrack& track)
    {
        return static_cast<int> (track.state.getProperty ("auxBusIndex", -1));
    }

    /** Returns only user musical tracks (excluding Bus 1..4 Aux Return tracks). */
    static juce::Array<te::AudioTrack*> getMusicalTracks (te::Edit& edit)
    {
        juce::Array<te::AudioTrack*> res;
        for (auto* t : te::getAudioTracks (edit))
            if (! isAuxBusTrack (*t))
                res.add (t);
        return res;
    }

    /** Returns Aux Return tracks created for live console sends. */
    static juce::Array<te::AudioTrack*> getAuxBusTracks (te::Edit& edit)
    {
        juce::Array<te::AudioTrack*> res;
        for (auto* t : te::getAudioTracks (edit))
            if (isAuxBusTrack (*t))
                res.add (t);
        return res;
    }

    /** Ensures Bus 1 (Reverb), Bus 2 (Delay), Bus 3 (Chorus), or Bus 4 (Custom Aux) return track exists. */
    static te::AudioTrack* ensureAuxBusTrack (te::Edit& edit, int busIndex)
    {
        busIndex = juce::jlimit (0, kNumBuses - 1, busIndex);
        for (auto* t : te::getAudioTracks (edit))
            if (isAuxBusTrack (*t) && getAuxBusIndex (*t) == busIndex)
                return t;

        auto allTracks = te::getAudioTracks (edit);
        te::TrackInsertPoint tip (nullptr, allTracks.isEmpty() ? nullptr : allTracks.getLast());
        auto busTrack = edit.insertNewAudioTrack (tip, nullptr);
        if (busTrack == nullptr)
            return nullptr;

        busTrack->state.setProperty ("isAuxBus", true, nullptr);
        busTrack->state.setProperty ("auxBusIndex", busIndex, nullptr);
        busTrack->setName (auxTrackTitle (busIndex));

        if (auto ret = edit.getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {}))
        {
            if (auto* auxRet = dynamic_cast<te::AuxReturnPlugin*> (ret.get()))
                auxRet->busNumber = busIndex;
            busTrack->pluginList.insertPlugin (*ret, 0, nullptr);
        }

        if (busIndex == 0)
        {
            if (auto rev = edit.getPluginCache().createNewPlugin (te::ReverbPlugin::xmlTypeName, {}))
            {
                if (auto* rp = dynamic_cast<te::ReverbPlugin*> (rev.get()))
                {
                    rp->setWet (1.0f);
                    rp->setDry (0.0f);
                    rp->setRoomSize (0.72f);
                    rp->setDamp (0.35f);
                    rp->setWidth (0.90f);
                }
                busTrack->pluginList.insertPlugin (*rev, 1, nullptr);
            }
        }
        else if (busIndex == 1)
        {
            if (auto del = edit.getPluginCache().createNewPlugin (te::DelayPlugin::xmlTypeName, {}))
            {
                if (auto* dp = dynamic_cast<te::DelayPlugin*> (del.get()))
                {
                    dp->lengthMs = 375;
                    dp->feedbackValue = -8.0f;
                    dp->mixValue = 1.0f;
                }
                busTrack->pluginList.insertPlugin (*del, 1, nullptr);
            }
        }
        else if (busIndex == 2)
        {
            if (auto cho = edit.getPluginCache().createNewPlugin (te::ChorusPlugin::xmlTypeName, {}))
            {
                if (auto* cp = dynamic_cast<te::ChorusPlugin*> (cho.get()))
                {
                    cp->depthMs = 4.5f;
                    cp->width = 0.85f;
                    cp->mixProportion = 1.0f;
                    cp->speedHz = 0.8f;
                }
                busTrack->pluginList.insertPlugin (*cho, 1, nullptr);
            }
        }

        if (auto* vp = busTrack->getVolumePlugin())
            vp->setVolumeDb (-6.0f);

        return busTrack.get();
    }

    /** Synchronizes real post-fader te::AuxSendPlugin instances on a track. */
    static void syncTrackAuxSends (te::Edit& edit, te::AudioTrack& track, const TrackSendsState& s)
    {
        if (isAuxBusTrack (track))
            return;

        // Determine desired active gain per busIndex (0..3)
        std::array<bool, kNumBuses> busActive {};
        std::array<double, kNumBuses> busGainDb {};
        busGainDb.fill (-60.0);

        for (int i = 0; i < 2; ++i)
        {
            const auto& slot = s.slots[static_cast<size_t> (i)];
            int targetBus = slot.busIndex;
            // Backward compatibility: legacy code setting enabled/gainDb without busIndex maps slot 0->Bus 1, slot 1->Bus 2
            if (targetBus < 0 && slot.enabled && slot.gainDb > -59.5)
                targetBus = i;

            if (targetBus >= 0 && targetBus < kNumBuses && slot.enabled && slot.gainDb > -59.5)
            {
                busActive[static_cast<size_t> (targetBus)] = true;
                busGainDb[static_cast<size_t> (targetBus)] = slot.gainDb;
            }
        }

        bool addedNewNode = false;
        for (int busIdx = 0; busIdx < kNumBuses; ++busIdx)
        {
            te::AuxSendPlugin* existingSend = nullptr;
            for (auto* p : track.pluginList)
                if (auto* send = dynamic_cast<te::AuxSendPlugin*> (p))
                    if (send->getBusNumber() == busIdx)
                    {
                        existingSend = send;
                        break;
                    }

            if (busActive[static_cast<size_t> (busIdx)])
            {
                ensureAuxBusTrack (edit, busIdx);

                if (existingSend == nullptr)
                {
                    if (auto created = edit.getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {}))
                    {
                        if (auto* send = dynamic_cast<te::AuxSendPlugin*> (created.get()))
                        {
                            send->busNumber = busIdx;
                            const int volIdx = track.pluginList.indexOf (track.getVolumePlugin());
                            const int insertAt = (volIdx >= 0) ? (volIdx + 1) : track.pluginList.size();
                            track.pluginList.insertPlugin (*created, insertAt, nullptr);
                            existingSend = send;
                            addedNewNode = true;
                        }
                    }
                }

                if (existingSend != nullptr)
                {
                    existingSend->setMute (false);
                    existingSend->setGainDb (static_cast<float> (juce::jlimit (-60.0, 6.0, busGainDb[static_cast<size_t> (busIdx)])));
                }
            }
            else if (existingSend != nullptr)
            {
                existingSend->setMute (true);
                existingSend->setGainDb (-60.0f);
            }
        }

        if (addedNewNode)
            edit.restartPlayback();
    }

    static TrackSendsState loadFromTrack (te::AudioTrack& track)
    {
        TrackSendsState s;
        auto tree = track.state.getChildWithName ("TRACK_SENDS");
        if (! tree.isValid())
            return s;

        for (int i = 0; i < 2; ++i)
        {
            auto child = tree.getChildWithProperty ("index", i);
            if (! child.isValid())
                continue;
            auto& slot = s.slots[static_cast<size_t> (i)];
            slot.busName  = child.getProperty ("bus", slot.busName).toString();
            slot.gainDb   = static_cast<double> (child.getProperty ("gainDb", slot.gainDb));
            slot.enabled  = static_cast<bool> (child.getProperty ("enabled", slot.gainDb > -59.5));
            const int defaultIdx = (slot.enabled && slot.gainDb > -59.5) ? i : -1;
            slot.busIndex = static_cast<int> (child.getProperty ("busIndex", defaultIdx));
        }
        return s;
    }

    static void saveToTrack (te::AudioTrack& track, const TrackSendsState& s)
    {
        auto tree = track.state.getOrCreateChildWithName ("TRACK_SENDS", nullptr);
        for (int i = 0; i < 2; ++i)
        {
            auto child = tree.getChildWithProperty ("index", i);
            if (! child.isValid())
            {
                child = juce::ValueTree ("SEND");
                child.setProperty ("index", i, nullptr);
                tree.addChild (child, -1, nullptr);
            }
            auto slot = s.slots[static_cast<size_t> (i)];
            if (slot.busIndex < 0 && slot.enabled && slot.gainDb > -59.5)
                slot.busIndex = i;
            if (slot.busIndex >= 0 && slot.busName.isEmpty())
                slot.busName = defaultBusName (slot.busIndex);

            child.setProperty ("busIndex", slot.busIndex, nullptr);
            child.setProperty ("bus",      slot.busName, nullptr);
            child.setProperty ("gainDb",   slot.gainDb, nullptr);
            child.setProperty ("enabled",  slot.enabled, nullptr);
        }

        syncTrackAuxSends (track.edit, track, s);
    }

    juce::var toJson() const
    {
        juce::Array<juce::var> arr;
        for (int i = 0; i < 2; ++i)
        {
            const auto& slot = slots[static_cast<size_t> (i)];
            auto* obj = new juce::DynamicObject();
            obj->setProperty ("bus", slot.busIndex >= 0 ? defaultBusName (slot.busIndex) : slot.busName);
            obj->setProperty ("busIndex", slot.busIndex);
            obj->setProperty ("gainDb", slot.gainDb);
            obj->setProperty ("enabled", slot.enabled);
            arr.add (juce::var (obj));
        }
        return juce::var (arr);
    }

    static TrackSendsState fromJson (const juce::var& v)
    {
        TrackSendsState s;
        if (! v.isArray())
            return s;
        for (int i = 0; i < 2 && i < v.size(); ++i)
        {
            if (! v[i].isObject()) continue;
            auto& slot = s.slots[static_cast<size_t> (i)];
            slot.busName  = v[i].getProperty ("bus", slot.busName).toString();
            slot.gainDb   = static_cast<double> (v[i].getProperty ("gainDb", slot.gainDb));
            slot.enabled  = static_cast<bool> (v[i].getProperty ("enabled", slot.gainDb > -59.5));
            const int fallbackIdx = (slot.enabled && slot.gainDb > -59.5) ? i : -1;
            slot.busIndex = static_cast<int> (v[i].getProperty ("busIndex", fallbackIdx));
        }
        return s;
    }
};

/**
 * Logic Pro–style "+ Send" slot row (used in BOTH InspectorView & MixerView):
 *  - Unassigned: clean "+ Send  v" pill -> pick Bus 1 (Reverb), Bus 2 (Delay), Bus 3 (Chorus), Bus 4 (Custom Aux)
 *  - Assigned:   labeled Bus pill ("B1 Rev -10dB") + compact rotary Send Level knob right beside it!
 *  - Option-click pill to bypass/mute send; click pill to switch bus or remove.
 */
class TabLogicSendSlotRow : public juce::Component
{
public:
    TabLogicSendSlotRow()
    {
        levelKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        levelKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        levelKnob.setRange (-60.0, 6.0, 0.5);
        levelKnob.setDoubleClickReturnValue (true, -10.0);
        levelKnob.setTooltip ("Drag up/down to adjust Send Level (dB)");
        levelKnob.onValueChange = [this]
        {
            if (isSyncing || boundTrack == nullptr || currentBusIdx < 0)
                return;
            auto st = TrackSendsState::loadFromTrack (*boundTrack);
            auto& sl = st.slots[static_cast<size_t> (slotIndex)];
            sl.busIndex = currentBusIdx;
            sl.busName  = TrackSendsState::defaultBusName (currentBusIdx);
            sl.gainDb   = levelKnob.getValue();
            sl.enabled  = (sl.gainDb > -59.5);
            TrackSendsState::saveToTrack (*boundTrack, st);
            currentGainDb = sl.gainDb;
            currentEnabled = sl.enabled;
            repaint();
            if (onSendChanged) onSendChanged();
        };
        addAndMakeVisible (levelKnob);
    }

    void bind (te::AudioTrack* track, int sendSlotIdx)
    {
        boundTrack = track;
        slotIndex = juce::jlimit (0, 1, sendSlotIdx);
        refreshFromTrack();
    }

    void refreshFromTrack()
    {
        isSyncing = true;
        if (boundTrack == nullptr)
        {
            currentBusIdx = -1;
            currentEnabled = false;
            currentGainDb = -60.0;
        }
        else
        {
            const auto st = TrackSendsState::loadFromTrack (*boundTrack);
            const auto& sl = st.slots[static_cast<size_t> (slotIndex)];
            currentBusIdx  = sl.busIndex;
            currentEnabled = sl.enabled;
            currentGainDb  = sl.gainDb;
        }

        const bool assigned = (currentBusIdx >= 0);
        levelKnob.setVisible (assigned);
        if (assigned)
            levelKnob.setValue (currentGainDb, juce::dontSendNotification);
        isSyncing = false;
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const bool assigned = (currentBusIdx >= 0);
        auto pillArea = getPillBounds().toFloat().reduced (0.5f);

        juce::Colour bg = TabLogicTheme::kPanelDark;
        if (assigned && currentEnabled)
            bg = TrackSendsState::busColour (currentBusIdx).darker (0.62f);
        else if (assigned)
            bg = TabLogicTheme::kPanelDark.brighter (0.04f);

        if (isHovered)
            bg = bg.brighter (0.10f);

        g.setColour (bg);
        g.fillRoundedRectangle (pillArea, 4.0f);

        auto txtArea = pillArea.toNearestInt().reduced (4, 0);
        if (assigned)
        {
            g.setColour (currentEnabled ? TrackSendsState::busColour (currentBusIdx)
                                        : TabLogicTheme::kMutedCream.withAlpha (0.35f));
            g.fillEllipse (pillArea.getX() + 4.0f, pillArea.getCentreY() - 2.5f, 5.0f, 5.0f);
            txtArea.removeFromLeft (8);

            const juce::String dbTxt = (currentGainDb <= -59.5 || ! currentEnabled)
                                           ? "Off"
                                           : juce::String (juce::roundToInt (currentGainDb)) + "dB";
            auto dbRect = txtArea.removeFromRight (28);
            g.setColour (TabLogicTheme::kLcdText.withAlpha (currentEnabled ? 0.92f : 0.45f));
            g.setFont (TabLogicTheme::lcdFont (8.2f));
            g.drawText (dbTxt, dbRect, juce::Justification::centredRight);

            g.setColour (currentEnabled ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.6f));
            g.setFont (TabLogicTheme::uiFont (9.0f, true));
            g.drawText (TrackSendsState::shortBusLabel (currentBusIdx), txtArea, juce::Justification::centredLeft, true);
        }
        else
        {
            auto arrowArea = txtArea.removeFromRight (12);
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.65f));
            g.setFont (TabLogicTheme::uiFont (8.0f, true));
            g.drawText ("v", arrowArea, juce::Justification::centred);

            g.setColour (TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::uiFont (9.0f, false));
            g.drawText ("+ Send " + juce::String (slotIndex + 1), txtArea, juce::Justification::centredLeft, true);
        }

        g.setColour (assigned ? TrackSendsState::busColour (currentBusIdx).withAlpha (0.45f)
                              : TabLogicTheme::kWalnutEdge.withAlpha (0.85f));
        g.drawRoundedRectangle (pillArea, 4.0f, 0.9f);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        if (currentBusIdx >= 0)
        {
            const int knobW = juce::jmin (22, b.getHeight());
            levelKnob.setBounds (b.removeFromRight (knobW));
        }
    }

    void mouseEnter (const juce::MouseEvent&) override { isHovered = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { isHovered = false; repaint(); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (boundTrack == nullptr || ! getPillBounds().contains (e.getPosition()))
            return;

        if (currentBusIdx >= 0 && e.mods.isAltDown())
        {
            auto st = TrackSendsState::loadFromTrack (*boundTrack);
            auto& sl = st.slots[static_cast<size_t> (slotIndex)];
            sl.enabled = ! sl.enabled;
            TrackSendsState::saveToTrack (*boundTrack, st);
            refreshFromTrack();
            if (onSendChanged) onSendChanged();
            return;
        }

        openBusMenu();
    }

    std::function<void ()> onSendChanged;
    std::function<void ()> onAuxBusCreated;

private:
    juce::Rectangle<int> getPillBounds() const
    {
        auto b = getLocalBounds();
        if (currentBusIdx >= 0)
            b.removeFromRight (juce::jmin (22, b.getHeight()) + 2);
        return b;
    }

    void openBusMenu()
    {
        if (boundTrack == nullptr) return;
        juce::PopupMenu m;
        m.addSectionHeader ("SEND TO AUX BUS");
        m.addItem (1, "Bus 1 — Reverb (Hall)",  true, currentBusIdx == 0);
        m.addItem (2, "Bus 2 — Delay (Stereo)", true, currentBusIdx == 1);
        m.addItem (3, "Bus 3 — Chorus / Mod",   true, currentBusIdx == 2);
        m.addItem (4, "Bus 4 — Custom Aux FX",  true, currentBusIdx == 3);
        if (currentBusIdx >= 0)
        {
            m.addSeparator();
            m.addItem (10, currentEnabled ? "Mute Send" : "Enable Send");
            m.addItem (11, "No Send (Remove)");
        }

        auto safeTrack = te::AudioTrack::Ptr (boundTrack);
        juce::Component::SafePointer<TabLogicSendSlotRow> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safeThis, safeTrack] (int id)
        {
            if (safeThis == nullptr || safeTrack == nullptr || id == 0) return;
            const int prevAuxCount = TrackSendsState::getAuxBusTracks (safeTrack->edit).size();
            auto st = TrackSendsState::loadFromTrack (*safeTrack);
            auto& sl = st.slots[static_cast<size_t> (safeThis->slotIndex)];

            if (id >= 1 && id <= TrackSendsState::kNumBuses)
            {
                const int newBus = id - 1;
                sl.busIndex = newBus;
                sl.busName  = TrackSendsState::defaultBusName (newBus);
                if (sl.gainDb <= -55.0) sl.gainDb = -10.0; // Musical default so you hear Reverb/Delay immediately!
                sl.enabled = true;
            }
            else if (id == 10)
            {
                sl.enabled = ! sl.enabled;
            }
            else if (id == 11)
            {
                sl.busIndex = -1;
                sl.enabled  = false;
                sl.gainDb   = -60.0;
            }

            TrackSendsState::saveToTrack (*safeTrack, st);
            safeThis->refreshFromTrack();
            const bool auxChanged = (TrackSendsState::getAuxBusTracks (safeTrack->edit).size() != prevAuxCount);
            if (auxChanged && safeThis->onAuxBusCreated)
                safeThis->onAuxBusCreated();
            else if (safeThis->onSendChanged)
                safeThis->onSendChanged();
        });
    }

    te::AudioTrack* boundTrack = nullptr;
    int slotIndex = 0;
    int currentBusIdx = -1;
    bool currentEnabled = false;
    double currentGainDb = -60.0;
    bool isHovered = false;
    bool isSyncing = false;

    juce::Slider levelKnob;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TabLogicSendSlotRow)
};
