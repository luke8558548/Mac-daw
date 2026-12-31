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
    static constexpr int kNumBuses     = 16;
    static constexpr int kMaxSendSlots = 4;

    struct SendSlot
    {
        int busIndex = -1; // -1 = unassigned ("+ Send"), 0..15 = Bus 1..16
        juce::String busName;
        double gainDb = -60.0; // -60 dB = off
        bool enabled = false;
        bool preFader = false; // true = Pre-Fader (Cue / Parallel), false = Post-Fader (Default)
    };

    std::array<SendSlot, kMaxSendSlots> slots {{
        { -1, "Bus 1", -60.0, false, false },
        { -1, "Bus 2", -60.0, false, false },
        { -1, "Bus 3", -60.0, false, false },
        { -1, "Bus 4", -60.0, false, false }
    }};

    static juce::String defaultBusName (int busIndex)
    {
        return "Bus " + juce::String (busIndex + 1);
    }

    static juce::String shortBusLabel (int busIndex)
    {
        if (busIndex < 0) return "+ Send";
        return "Bus " + juce::String (busIndex + 1);
    }

    static juce::String auxTrackTitle (int busIndex)
    {
        return "Aux " + juce::String (busIndex + 1);
    }

    static juce::Colour busColour (int busIndex)
    {
        static const juce::uint32 kCols[16] = {
            0xff36c9b8, // Bus 1: Luminous Cyan / Teal
            0xffb56ef5, // Bus 2: Vibrant Violet / Orchid
            0xfff27b52, // Bus 3: Warm Coral-Orange
            0xffe5c14b, // Bus 4: Bright Studio Gold
            0xff46a8e8, // Bus 5: Sky Azure
            0xff52d17c, // Bus 6: Emerald Mint
            0xffe86492, // Bus 7: Studio Rose
            0xffd99b43, // Bus 8: Warm Amber
            0xff7b8cf5, // Bus 9: Periwinkle Indigo
            0xff39d99f, // Bus 10: Seafoam Jade
            0xfff29a6b, // Bus 11: Sunset Peach
            0xffc67ef5, // Bus 12: Soft Lavender
            0xff95d94c, // Bus 13: Lime Leaf
            0xff4dd6e8, // Bus 14: Glacier Aqua
            0xffe65c6b, // Bus 15: Crimson Coral
            0xffcfb06b  // Bus 16: Burnished Brass
        };
        const int idx = ((busIndex % 16) + 16) % 16;
        return juce::Colour (kCols[idx]);
    }

    static std::unique_ptr<juce::Drawable> makeBusSwatchIcon (int busIndex, int sz = 10)
    {
        juce::Image img (juce::Image::ARGB, sz * 2, sz * 2, true);
        juce::Graphics ig (img);
        ig.addTransform (juce::AffineTransform::scale (2.0f));
        const auto c = busColour (busIndex);
        ig.setColour (c);
        ig.fillEllipse (1.0f, 1.0f, static_cast<float> (sz) - 2.0f, static_cast<float> (sz) - 2.0f);
        ig.setColour (juce::Colours::white.withAlpha (0.45f));
        ig.drawEllipse (1.0f, 1.0f, static_cast<float> (sz) - 2.0f, static_cast<float> (sz) - 2.0f, 0.8f);
        auto dr = std::make_unique<juce::DrawableImage> (img);
        dr->setBoundingBox (juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (sz), static_cast<float> (sz)));
        return dr;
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

    /** Ensures a clean, EMPTY Aux Bus Return track (Bus 1..4) exists at end of Edit — no auto-loaded stock FX! */
    static te::AudioTrack* ensureAuxBusTrack (te::Edit& edit, int busIndex)
    {
        busIndex = juce::jlimit (0, kNumBuses - 1, busIndex);
        for (auto* t : te::getAudioTracks (edit))
            if (isAuxBusTrack (*t) && getAuxBusIndex (*t) == busIndex)
            {
                t->setSoloIsolate (true);
                return t;
            }

        auto allTracks = te::getAudioTracks (edit);
        te::TrackInsertPoint tip (nullptr, allTracks.isEmpty() ? nullptr : allTracks.getLast());
        auto busTrack = edit.insertNewAudioTrack (tip, nullptr);
        if (busTrack == nullptr)
            return nullptr;

        busTrack->state.setProperty ("isAuxBus", true, nullptr);
        busTrack->state.setProperty ("auxBusIndex", busIndex, nullptr);
        busTrack->setName (auxTrackTitle (busIndex));
        busTrack->setSoloIsolate (true); // Solo-Safe Aux Bus (Logic Pro / Pro Tools standard!)

        if (auto ret = edit.getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {}))
        {
            if (auto* auxRet = dynamic_cast<te::AuxReturnPlugin*> (ret.get()))
                auxRet->busNumber = busIndex;
            busTrack->pluginList.insertPlugin (*ret, 0, nullptr);
        }

        if (auto* vp = busTrack->getVolumePlugin())
            vp->setVolumeDb (0.0f);

        return busTrack.get();
    }

    /** Returns -1 for Stereo Out (default), or 0..3 if routed to Aux Bus 1..4 Submix. */
    static int getTrackOutputBusIndex (const te::AudioTrack& track)
    {
        if (auto* dest = track.getOutput().getDestinationTrack())
            if (isAuxBusTrack (*dest))
                return getAuxBusIndex (*dest);
        return static_cast<int> (track.state.getProperty ("outputBusIndex", -1));
    }

    /** Routes a musical track's main Output to Stereo Out (-1) or Aux Bus 1..4 (0..3) Submix! */
    static void setTrackOutputBus (te::Edit& edit, te::AudioTrack& track, int busIndex)
    {
        if (isAuxBusTrack (track))
            return;

        auto* um = &edit.getUndoManager();
        um->beginNewTransaction ("Change Track Output Bus");

        if (busIndex < 0)
        {
            track.state.setProperty ("outputBusIndex", -1, um);
            track.getOutput().setOutputToDefaultDevice (false);
        }
        else
        {
            const int clamped = juce::jlimit (0, kNumBuses - 1, busIndex);
            if (auto* aux = ensureAuxBusTrack (edit, clamped))
            {
                track.state.setProperty ("outputBusIndex", clamped, um);
                track.getOutput().setOutputToTrack (aux);
            }
        }
        edit.restartPlayback();
    }

    /** Optional Go-To FX Bus Preset: creates/reuses an Aux Bus and loads a real installed VST3/AU reverb or delay! */
    static te::AudioTrack* ensureAuxBusWithPreset (te::Edit& edit,
                                                   int busIndex,
                                                   const juce::String& label,
                                                   const juce::String& pluginNeedle)
    {
        auto* busTrack = ensureAuxBusTrack (edit, busIndex);
        if (busTrack == nullptr)
            return nullptr;

        busTrack->setName (label);

        // Check if matching FX is already loaded on this bus
        for (auto* p : busTrack->pluginList)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                if (ext->getName().containsIgnoreCase (pluginNeedle))
                    return busTrack;

        juce::PluginDescription match;
        bool found = false;
        for (const auto& d : edit.engine.getPluginManager().knownPluginList.getTypes())
        {
            if (d.isInstrument) continue;
            if (! d.name.containsIgnoreCase (pluginNeedle)) continue;
            if (! found || d.pluginFormatName == "VST3")
            {
                match = d;
                found = true;
                if (d.pluginFormatName == "VST3") break;
            }
        }

        if (found)
        {
            if (auto plug = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, match))
            {
                const int volIdx = busTrack->pluginList.indexOf (busTrack->getVolumePlugin());
                const int insertAt = (volIdx >= 0) ? volIdx : busTrack->pluginList.size();
                busTrack->pluginList.insertPlugin (*plug, insertAt, nullptr);
                edit.getTransport().ensureContextAllocated();
                edit.restartPlayback();
            }
        }

        if (auto* vp = busTrack->getVolumePlugin())
            vp->setVolumeDb (-4.0f);

        return busTrack;
    }

    /** Synchronizes real Pre-Fader or Post-Fader te::AuxSendPlugin instances on a track. */
    static void syncTrackAuxSends (te::Edit& edit, te::AudioTrack& track, const TrackSendsState& s)
    {
        if (isAuxBusTrack (track))
            return;

        std::array<bool, kNumBuses> busActive {};
        std::array<bool, kNumBuses> busPreFader {};
        std::array<double, kNumBuses> busGainDb {};
        busGainDb.fill (-60.0);

        for (int i = 0; i < kMaxSendSlots; ++i)
        {
            const auto& slot = s.slots[static_cast<size_t> (i)];
            int targetBus = slot.busIndex;
            if (targetBus < 0 && slot.enabled && slot.gainDb > -59.5)
                targetBus = i;

            if (targetBus >= 0 && targetBus < kNumBuses && slot.enabled && slot.gainDb > -59.5)
            {
                busActive[static_cast<size_t> (targetBus)]   = true;
                busPreFader[static_cast<size_t> (targetBus)] = slot.preFader;
                busGainDb[static_cast<size_t> (targetBus)]   = slot.gainDb;
            }
        }

        bool topologyChanged = false;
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
                const bool wantPre = busPreFader[static_cast<size_t> (busIdx)];

                if (existingSend == nullptr)
                {
                    if (auto created = edit.getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {}))
                    {
                        if (auto* send = dynamic_cast<te::AuxSendPlugin*> (created.get()))
                        {
                            send->busNumber = busIdx;
                            const int volIdx = track.pluginList.indexOf (track.getVolumePlugin());
                            const int insertAt = (volIdx >= 0) ? (wantPre ? volIdx : (volIdx + 1)) : track.pluginList.size();
                            track.pluginList.insertPlugin (*created, insertAt, nullptr);
                            existingSend = send;
                            topologyChanged = true;
                        }
                    }
                }
                else if (auto* vp = track.getVolumePlugin())
                {
                    const int sendIdx = track.pluginList.indexOf (existingSend);
                    const int volIdx  = track.pluginList.indexOf (vp);
                    if (sendIdx >= 0 && volIdx >= 0)
                    {
                        const bool isCurrentlyPre = (sendIdx < volIdx);
                        if (isCurrentlyPre != wantPre)
                        {
                            auto parent = existingSend->state.getParent();
                            const int curTree = parent.indexOf (existingSend->state);
                            const int volTree = parent.indexOf (vp->state);
                            if (parent.isValid() && curTree >= 0 && volTree >= 0)
                            {
                                parent.moveChild (curTree, volTree, nullptr);
                                topologyChanged = true;
                            }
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

        if (topologyChanged)
            edit.restartPlayback();
    }

    static TrackSendsState loadFromTrack (te::AudioTrack& track)
    {
        TrackSendsState s;
        auto tree = track.state.getChildWithName ("TRACK_SENDS");
        if (! tree.isValid())
            return s;

        for (int i = 0; i < kMaxSendSlots; ++i)
        {
            auto child = tree.getChildWithProperty ("index", i);
            if (! child.isValid())
                continue;
            auto& slot = s.slots[static_cast<size_t> (i)];
            slot.busName  = child.getProperty ("bus", slot.busName).toString();
            slot.gainDb   = static_cast<double> (child.getProperty ("gainDb", slot.gainDb));
            slot.enabled  = static_cast<bool> (child.getProperty ("enabled", slot.gainDb > -59.5));
            slot.preFader = static_cast<bool> (child.getProperty ("preFader", false));
            const int defaultIdx = (slot.enabled && slot.gainDb > -59.5) ? i : -1;
            slot.busIndex = static_cast<int> (child.getProperty ("busIndex", defaultIdx));
        }
        return s;
    }

    static void saveToTrack (te::AudioTrack& track, const TrackSendsState& s)
    {
        auto* um = &track.edit.getUndoManager();
        um->beginNewTransaction ("Edit Aux Bus Sends");

        auto tree = track.state.getOrCreateChildWithName ("TRACK_SENDS", um);
        for (int i = 0; i < kMaxSendSlots; ++i)
        {
            auto child = tree.getChildWithProperty ("index", i);
            if (! child.isValid())
            {
                child = juce::ValueTree ("SEND");
                child.setProperty ("index", i, nullptr);
                tree.addChild (child, -1, um);
            }
            auto slot = s.slots[static_cast<size_t> (i)];
            if (slot.busIndex < 0 && slot.enabled && slot.gainDb > -59.5)
                slot.busIndex = i;
            if (slot.busIndex >= 0 && slot.busName.isEmpty())
                slot.busName = defaultBusName (slot.busIndex);

            child.setProperty ("busIndex", slot.busIndex, um);
            child.setProperty ("bus",      slot.busName, um);
            child.setProperty ("gainDb",   slot.gainDb, um);
            child.setProperty ("enabled",  slot.enabled, um);
            child.setProperty ("preFader", slot.preFader, um);
        }

        syncTrackAuxSends (track.edit, track, s);
    }

    juce::var toJson() const
    {
        juce::Array<juce::var> arr;
        for (int i = 0; i < kMaxSendSlots; ++i)
        {
            const auto& slot = slots[static_cast<size_t> (i)];
            auto* obj = new juce::DynamicObject();
            obj->setProperty ("bus", slot.busIndex >= 0 ? defaultBusName (slot.busIndex) : slot.busName);
            obj->setProperty ("busIndex", slot.busIndex);
            obj->setProperty ("gainDb", slot.gainDb);
            obj->setProperty ("enabled", slot.enabled);
            obj->setProperty ("preFader", slot.preFader);
            arr.add (juce::var (obj));
        }
        return juce::var (arr);
    }

    static TrackSendsState fromJson (const juce::var& v)
    {
        TrackSendsState s;
        if (! v.isArray())
            return s;
        for (int i = 0; i < kMaxSendSlots && i < v.size(); ++i)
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
 * Logic Pro–style compact Send Row with a small circular Ring-Arc Send Wheel (18px tall):
 *  - Unassigned: clean "+ Send  v" pill -> pick Bus 1 (Reverb), Bus 2 (Delay), Bus 3 (Chorus), Bus 4 (Custom Aux)
 *  - Assigned:   labeled Bus pill ("Bus 1 Rev", flashing exact dB while dragging) + small 18x18 circular Logic Send Wheel!
 *  - Drag vertically or two-finger scroll on the wheel to dial -inf..+6 dB; double-click wheel for unity/default;
 *    Option-click pill to mute/unmute; click pill to switch bus or remove.
 */
class TabLogicSendSlotRow : public juce::Component
{
public:
    TabLogicSendSlotRow() = default;

    void bind (te::AudioTrack* track, int sendSlotIdx)
    {
        boundTrack = track;
        slotIndex = juce::jlimit (0, 1, sendSlotIdx);
        refreshFromTrack();
    }

    bool isAssigned() const noexcept { return currentBusIdx >= 0; }

    void refreshFromTrack()
    {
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
            currentBusName = sl.busName;
            currentEnabled = sl.enabled;
            currentGainDb  = sl.gainDb;
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const bool assigned = (currentBusIdx >= 0);
        auto pillArea = getPillBounds().toFloat().reduced (0.5f);

        juce::Colour busCol = assigned ? TrackSendsState::busColour (currentBusIdx) : TabLogicTheme::kMutedCream;
        juce::Colour bg = TabLogicTheme::kPanelDark;
        if (assigned && currentEnabled)
            bg = busCol.darker (0.64f);
        else if (assigned)
            bg = TabLogicTheme::kPanelDark.brighter (0.04f);

        if (isHovered && ! isWheelHovered)
            bg = bg.brighter (0.10f);

        g.setColour (bg);
        g.fillRoundedRectangle (pillArea, 4.0f);

        auto txtArea = pillArea.toNearestInt().reduced (4, 0);
        if (assigned)
        {
            g.setColour (currentEnabled ? busCol : TabLogicTheme::kMutedCream.withAlpha (0.35f));
            g.fillEllipse (pillArea.getX() + 4.0f, pillArea.getCentreY() - 2.0f, 4.5f, 4.5f);
            txtArea.removeFromLeft (7);

            const juce::String dbTxt = (currentGainDb <= -59.5 || ! currentEnabled)
                                           ? "Off"
                                           : ((currentGainDb > 0.05 ? "+" : "") + juce::String (currentGainDb, 1) + " dB");
            const juce::String label = (isDraggingWheel || isWheelHovered)
                                           ? dbTxt
                                           : (currentBusName.isNotEmpty() ? currentBusName
                                                                          : TrackSendsState::shortBusLabel (currentBusIdx));

            g.setColour (isDraggingWheel ? TabLogicTheme::kLcdText
                                         : (currentEnabled ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.6f)));
            g.setFont (isDraggingWheel ? TabLogicTheme::lcdFont (8.8f) : TabLogicTheme::uiFont (9.0f, true));
            g.drawText (label, txtArea, juce::Justification::centredLeft, true);
        }
        else
        {
            auto arrowArea = txtArea.removeFromRight (11).toFloat();
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.6f));
            juce::Path chev;
            const float cx = arrowArea.getCentreX(), cy = arrowArea.getCentreY();
            chev.startNewSubPath (cx - 2.6f, cy - 1.2f);
            chev.lineTo (cx, cy + 1.6f);
            chev.lineTo (cx + 2.6f, cy - 1.2f);
            g.strokePath (chev, juce::PathStrokeType (1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour (TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::uiFont (8.8f, false));
            g.drawText ("+ Send", txtArea, juce::Justification::centredLeft, true);
        }

        g.setColour (assigned ? busCol.withAlpha (0.48f) : TabLogicTheme::kWalnutEdge.withAlpha (0.8f));
        g.drawRoundedRectangle (pillArea, 4.0f, 0.85f);

        // Draw compact Logic Pro circular Ring-Arc Send Wheel on the right!
        if (assigned)
        {
            auto wb = getWheelBounds().toFloat().reduced (1.0f);
            const float radius = juce::jmin (wb.getWidth(), wb.getHeight()) * 0.5f;
            const float cx = wb.getCentreX();
            const float cy = wb.getCentreY();

            constexpr float startAng = juce::MathConstants<float>::pi * 1.25f;
            constexpr float endAng   = juce::MathConstants<float>::pi * 2.75f;
            const float norm = juce::jlimit (0.0f, 1.0f, static_cast<float> ((currentGainDb + 60.0) / 66.0));
            const float curAng = startAng + norm * (endAng - startAng);

            // Dark recessed wheel body
            g.setColour (isWheelHovered || isDraggingWheel ? TabLogicTheme::kHeaderBg.brighter (0.14f)
                                                           : TabLogicTheme::kForestBg.darker (0.25f));
            g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

            // Background ring track
            juce::Path trackArc;
            trackArc.addCentredArc (cx, cy, radius - 1.2f, radius - 1.2f, 0.0f, startAng, endAng, true);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.9f));
            g.strokePath (trackArc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Glowing Send Level arc (Logic Pro style!)
            if (currentEnabled && norm > 0.01f)
            {
                juce::Path valArc;
                valArc.addCentredArc (cx, cy, radius - 1.2f, radius - 1.2f, 0.0f, startAng, curAng, true);
                g.setColour (busCol);
                g.strokePath (valArc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            // Crisp pointer needle from center toward arc
            const float px = cx + std::sin (curAng) * (radius - 2.2f);
            const float py = cy - std::cos (curAng) * (radius - 2.2f);
            g.setColour (currentEnabled ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.5f));
            g.drawLine (cx, cy, px, py, 1.4f);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const bool overWheel = (currentBusIdx >= 0 && getWheelBounds().expanded (2).contains (e.getPosition()));
        if (overWheel != isWheelHovered)
        {
            isWheelHovered = overWheel;
            setMouseCursor (overWheel ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::PointingHandCursor);
            repaint();
        }
    }

    void mouseEnter (const juce::MouseEvent& e) override { isHovered = true; mouseMove (e); repaint(); }
    void mouseExit  (const juce::MouseEvent&) override   { isHovered = false; isWheelHovered = false; setMouseCursor (juce::MouseCursor::NormalCursor); repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (boundTrack == nullptr) return;
        if (currentBusIdx >= 0 && getWheelBounds().expanded (2).contains (e.getPosition()))
        {
            isDraggingWheel = true;
            dragStartY = e.y;
            dragStartDb = currentGainDb;
            repaint();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! isDraggingWheel || boundTrack == nullptr || currentBusIdx < 0)
            return;
        const double dy = static_cast<double> (dragStartY - e.y);
        const double sens = e.mods.isShiftDown() ? 0.06 : 0.22;
        applyGainDb (juce::jlimit (-60.0, 6.0, dragStartDb + dy * sens));
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (isDraggingWheel)
        {
            isDraggingWheel = false;
            repaint();
            return;
        }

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

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (boundTrack != nullptr && currentBusIdx >= 0 && getWheelBounds().expanded (2).contains (e.getPosition()))
            applyGainDb (std::abs (currentGainDb - (-10.0)) < 1.0 ? 0.0 : -10.0);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (boundTrack != nullptr && currentBusIdx >= 0 && std::abs (wheel.deltaY) > 0.001f)
        {
            const double step = (wheel.deltaY > 0.0f ? 1.5 : -1.5) * (e.mods.isShiftDown() ? 0.3 : 1.0);
            applyGainDb (juce::jlimit (-60.0, 6.0, currentGainDb + step));
        }
    }

    std::function<void ()> onSendChanged;
    std::function<void ()> onAuxBusCreated;

private:
    void applyGainDb (double newDb)
    {
        if (boundTrack == nullptr || currentBusIdx < 0) return;
        auto st = TrackSendsState::loadFromTrack (*boundTrack);
        auto& sl = st.slots[static_cast<size_t> (slotIndex)];
        sl.busIndex = currentBusIdx;
        sl.busName  = TrackSendsState::defaultBusName (currentBusIdx);
        sl.gainDb   = newDb;
        sl.enabled  = (newDb > -59.5);
        TrackSendsState::saveToTrack (*boundTrack, st);
        currentGainDb  = sl.gainDb;
        currentEnabled = sl.enabled;
        repaint();
        if (onSendChanged) onSendChanged();
    }

    juce::Rectangle<int> getWheelBounds() const
    {
        auto b = getLocalBounds();
        const int sz = juce::jmin (18, b.getHeight());
        return b.removeFromRight (sz).withSizeKeepingCentre (sz, sz);
    }

    juce::Rectangle<int> getPillBounds() const
    {
        auto b = getLocalBounds();
        if (currentBusIdx >= 0)
            b.removeFromRight (juce::jmin (18, b.getHeight()) + 3);
        return b;
    }

    void openBusMenu()
    {
        if (boundTrack == nullptr) return;
        juce::PopupMenu m;
        m.addSectionHeader ("EMPTY AUX BUSES");
        m.addItem (1, "Bus 1  (Empty Aux)", true, currentBusIdx == 0);
        m.addItem (2, "Bus 2  (Empty Aux)", true, currentBusIdx == 1);
        m.addItem (3, "Bus 3  (Empty Aux)", true, currentBusIdx == 2);
        m.addItem (4, "Bus 4  (Empty Aux)", true, currentBusIdx == 3);

        m.addSeparator();
        juce::PopupMenu presets;
        presets.addItem (20, "Bus 1: Valhalla VintageVerb");
        presets.addItem (21, "Bus 1: UADx Capitol Chambers");
        presets.addItem (22, "Bus 1: Arturia Rev PLATE-140");
        presets.addSeparator();
        presets.addItem (23, "Bus 2: Soundtoys EchoBoy Jr");
        presets.addItem (24, "Bus 2: UADx Galaxy Tape Echo");
        m.addSubMenu ("Go-To Reverb / Delay Presets", presets);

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
                if (sl.gainDb <= -55.0) sl.gainDb = -10.0;
                sl.enabled = true;
            }
            else if (id >= 20 && id <= 24)
            {
                struct BusPreset { int bus; const char* shortNm; const char* needle; };
                static const BusPreset kPresets[5] = {
                    { 0, "VintageVerb", "ValhallaVintageVerb" },
                    { 0, "Chambers",    "UADx Capitol Chambers" },
                    { 0, "PLATE-140",   "Rev PLATE-140" },
                    { 1, "EchoBoy Jr",  "EchoBoy Jr" },
                    { 1, "Galaxy Echo", "UADx Galaxy Tape" }
                };
                const auto& pr = kPresets[id - 20];
                TrackSendsState::ensureAuxBusWithPreset (safeTrack->edit, pr.bus, pr.shortNm, pr.needle);
                sl.busIndex = pr.bus;
                sl.busName  = pr.shortNm;
                if (sl.gainDb <= -55.0) sl.gainDb = -10.0;
                sl.enabled = true;
            }
            else if (id == 10)
            {
                sl.enabled = ! sl.enabled;
            }
            else if (id == 11)
            {
                sl.busIndex = -1;
                sl.busName  = {};
                sl.enabled  = false;
                sl.gainDb   = -60.0;
            }

            TrackSendsState::saveToTrack (*safeTrack, st);
            safeThis->refreshFromTrack();
            const bool auxChanged = (TrackSendsState::getAuxBusTracks (safeTrack->edit).size() != prevAuxCount)
                                    || (id >= 20 && id <= 24);
            if (auxChanged && safeThis->onAuxBusCreated)
                safeThis->onAuxBusCreated();
            else if (safeThis->onSendChanged)
                safeThis->onSendChanged();
        });
    }

    te::AudioTrack* boundTrack = nullptr;
    int slotIndex = 0;
    int currentBusIdx = -1;
    juce::String currentBusName;
    bool currentEnabled = false;
    double currentGainDb = -60.0;
    bool isHovered = false;
    bool isWheelHovered = false;
    bool isDraggingWheel = false;
    int dragStartY = 0;
    double dragStartDb = -10.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TabLogicSendSlotRow)
};

/**
 * Compact Logic Pro inline Pan/Balance Wheel (20px tall):
 *  - Left label: "PAN  C" / "PAN L42" / "PAN R35"
 *  - Right 20x20 circular center-detent wheel with glowing arc sweeping left/right from 12 o'clock!
 *  - Drag up/down, two-finger scroll, or double-click to center.
 */
class TabLogicPanWheel : public juce::Component,
                         public juce::SettableTooltipClient
{
public:
    TabLogicPanWheel()
    {
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        setTooltip ("Pan / Balance: drag up/down, scroll, or double-click to center");
    }

    void setHorizontalBarMode (bool useBar)
    {
        horizontalBarMode = useBar;
        setMouseCursor (useBar ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
        setTooltip (useBar ? "Pan Bar: drag left/right, scroll, or double-click to center"
                           : "Pan / Balance: drag up/down, scroll, or double-click to center");
        repaint();
    }

    void setPan (float newPan, bool notify = false)
    {
        pan = juce::jlimit (-1.0f, 1.0f, newPan);
        repaint();
        if (notify && onPanChanged)
            onPanChanged (pan);
    }

    float getPan() const noexcept { return pan; }
    bool isDragging() const noexcept { return dragging; }

    void paint (juce::Graphics& g) override
    {
        if (horizontalBarMode)
        {
            auto b = getLocalBounds();
            auto topLbl = b.removeFromTop (10);
            juce::String txt = "C";
            if (std::abs (pan) >= 0.03f)
            {
                const int pct = juce::jlimit (1, 100, juce::roundToInt (std::abs (pan) * 100.0f));
                txt = pan < 0.0f ? ("L" + juce::String (pct)) : ("R" + juce::String (pct));
            }
            g.setColour (dragging ? TabLogicTheme::kAmberTape : TabLogicTheme::kCreamText.withAlpha (0.85f));
            g.setFont (TabLogicTheme::lcdFont (8.2f));
            g.drawText (txt, topLbl, juce::Justification::centred, false);

            auto tr = b.reduced (4, 2).toFloat();
            const float trackH = 5.0f;
            const float cy = tr.getCentreY();
            juce::Rectangle<float> bar (tr.getX(), cy - trackH * 0.5f, tr.getWidth(), trackH);
            g.setColour (juce::Colour (0xff0a0e0c));
            g.fillRoundedRectangle (bar, 2.5f);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.65f));
            g.drawRoundedRectangle (bar, 2.5f, 0.7f);

            const float midX = bar.getCentreX();
            const float curX = midX + juce::jlimit (-1.0f, 1.0f, pan) * (bar.getWidth() * 0.5f);
            // Center tick
            g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.35f));
            g.drawVerticalLine (static_cast<int> (midX), bar.getY() - 1.5f, bar.getBottom() + 1.5f);

            // Glowing fill from center to pan position
            if (std::abs (curX - midX) > 1.0f)
            {
                const float fx1 = juce::jmin (midX, curX);
                const float fx2 = juce::jmax (midX, curX);
                g.setColour (dragging ? TabLogicTheme::kAmberTape : TabLogicTheme::kForestAccent.brighter (0.28f));
                g.fillRoundedRectangle (fx1, bar.getY() + 0.6f, fx2 - fx1, bar.getHeight() - 1.2f, 1.8f);
            }

            // Crisp metallic thumb pip
            g.setColour (hovered || dragging ? TabLogicTheme::kLcdText : TabLogicTheme::kCreamText);
            g.fillRoundedRectangle (curX - 2.2f, bar.getY() - 2.0f, 4.4f, bar.getHeight() + 4.0f, 1.8f);
            return;
        }

        auto b = getLocalBounds();
        const int labelH = 12;
        auto labelArea = b.removeFromBottom (labelH);
        const int dialSz = juce::jlimit (18, 32, juce::jmin (b.getWidth() - 16, b.getHeight()));
        auto wb = b.withSizeKeepingCentre (dialSz, dialSz).toFloat().reduced (0.8f);

        // Centered Logic Pro center-detent Pan Knob directly above the Volume Fader
        const float r = juce::jmin (wb.getWidth(), wb.getHeight()) * 0.5f;
        const float cx = wb.getCentreX();
        const float cy = wb.getCentreY();
        constexpr float centerAng = juce::MathConstants<float>::twoPi;
        constexpr float maxSweep  = juce::MathConstants<float>::pi * 0.72f;
        const float curAng = centerAng + pan * maxSweep;

        // Subtle L / R flanking cues beside the centered dial
        if (b.getWidth() >= dialSz + 22)
        {
            g.setFont (TabLogicTheme::lcdFont (7.6f));
            g.setColour (pan < -0.03f ? TabLogicTheme::kForestAccent.brighter (0.35f)
                                      : TabLogicTheme::kMutedCream.withAlpha (0.45f));
            g.drawText ("L", static_cast<int> (wb.getX()) - 13, static_cast<int> (cy - 5.0f), 10, 10,
                        juce::Justification::centredRight);
            g.setColour (pan > 0.03f ? TabLogicTheme::kForestAccent.brighter (0.35f)
                                     : TabLogicTheme::kMutedCream.withAlpha (0.45f));
            g.drawText ("R", static_cast<int> (wb.getRight()) + 3, static_cast<int> (cy - 5.0f), 10, 10,
                        juce::Justification::centredLeft);
        }

        // Recessed dark collar + 3D machined cap
        juce::ColourGradient capGrad (hovered || dragging ? TabLogicTheme::kHeaderBg.brighter (0.24f)
                                                          : TabLogicTheme::kHeaderBg.brighter (0.10f),
                                      cx, cy - r,
                                      TabLogicTheme::kForestBg.darker (0.36f),
                                      cx, cy + r, false);
        g.setGradientFill (capGrad);
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);

        // 12 o'clock center detent pip
        g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.72f));
        g.fillEllipse (cx - 1.1f, cy - r - 0.8f, 2.2f, 2.2f);

        juce::Path bgArc;
        bgArc.addCentredArc (cx, cy, r - 1.5f, r - 1.5f, 0.0f, centerAng - maxSweep, centerAng + maxSweep, true);
        g.setColour (TabLogicTheme::kWalnutEdge);
        g.strokePath (bgArc, juce::PathStrokeType (2.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (std::abs (pan) >= 0.02f)
        {
            juce::Path valArc;
            valArc.addCentredArc (cx, cy, r - 1.5f, r - 1.5f, 0.0f,
                                  juce::jmin (centerAng, curAng), juce::jmax (centerAng, curAng), true);
            g.setColour (TabLogicTheme::kForestAccent.brighter (0.30f));
            g.strokePath (valArc, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const float px = cx + std::sin (curAng) * (r - 2.8f);
        const float py = cy - std::cos (curAng) * (r - 2.8f);
        g.setColour (TabLogicTheme::kCreamText);
        g.drawLine (cx, cy, px, py, 1.8f);

        // Centered readout directly beneath the Pan Knob ("PAN C" / "PAN L38" / "PAN R24")
        juce::String txt = "PAN C";
        if (std::abs (pan) >= 0.03f)
        {
            const int pct = juce::jlimit (1, 100, juce::roundToInt (std::abs (pan) * 100.0f));
            txt = pan < 0.0f ? ("PAN L" + juce::String (pct)) : ("PAN R" + juce::String (pct));
        }
        g.setColour (dragging ? TabLogicTheme::kAmberTape : TabLogicTheme::kAmberCenter);
        g.setFont (TabLogicTheme::lcdFont (8.0f));
        g.drawText (txt, labelArea, juce::Justification::centred, true);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hovered = false; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = true;
        dragStartX = e.x;
        dragStartY = e.y;
        dragStartPan = pan;
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const float delta = horizontalBarMode ? static_cast<float> (e.x - dragStartX)
                                              : static_cast<float> (dragStartY - e.y);
        const float sens = e.mods.isShiftDown() ? 0.0025f : (horizontalBarMode ? 0.014f : 0.0055f);
        float next = juce::jlimit (-1.0f, 1.0f, dragStartPan + delta * sens);
        if (std::abs (next) < 0.04f) next = 0.0f; // tactile center detent
        setPan (next, true);
    }

    void mouseUp (const juce::MouseEvent&) override { dragging = false; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { setPan (0.0f, true); }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        const float d = (std::abs (wheel.deltaX) > std::abs (wheel.deltaY)) ? -wheel.deltaX : wheel.deltaY;
        if (std::abs (d) > 0.001f)
            setPan (pan + d * (e.mods.isShiftDown() ? 0.04f : 0.12f), true);
    }

    std::function<void (float)> onPanChanged;

private:
    float pan = 0.0f;
    bool horizontalBarMode = false;
    bool hovered = false;
    bool dragging = false;
    int dragStartX = 0;
    int dragStartY = 0;
    float dragStartPan = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TabLogicPanWheel)
};

/**
 * Compact Logic Pro / Pro Tools Output Routing pill ("Out: St Out" or "Out: Bus 1").
 * Routes a track's main output to Stereo Out or into any Aux Bus 1..4 as a real Submix / Group Bus!
 */
class TabLogicOutputRow : public juce::Component
{
public:
    TabLogicOutputRow() = default;

    void bind (te::AudioTrack* track)
    {
        boundTrack = track;
        refreshFromTrack();
    }

    void refreshFromTrack()
    {
        outBusIdx = (boundTrack != nullptr) ? TrackSendsState::getTrackOutputBusIndex (*boundTrack) : -1;
        repaint();
    }

    std::function<void ()> onChanged;
    std::function<void ()> onAuxCreated;

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        const bool toBus = (outBusIdx >= 0);
        const juce::Colour busCol = toBus ? TrackSendsState::busColour (outBusIdx) : TabLogicTheme::kMutedCream;
        juce::Colour bg = toBus ? busCol.darker (0.68f) : TabLogicTheme::kPanelDark;
        if (hovered) bg = bg.brighter (0.10f);

        g.setColour (bg);
        g.fillRoundedRectangle (b, 3.5f);
        g.setColour (toBus ? busCol.withAlpha (0.62f) : TabLogicTheme::kWalnutEdge.withAlpha (0.75f));
        g.drawRoundedRectangle (b, 3.5f, 0.85f);

        const juce::String label = toBus ? ("Out: Bus " + juce::String (outBusIdx + 1)) : "Out: St Out";
        g.setColour (toBus ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.85f));
        g.setFont (TabLogicTheme::uiFont (8.8f, toBus));
        g.drawText (label, b.toNearestInt().reduced (5, 0), juce::Justification::centredLeft, true);

        auto arrowR = b.removeFromRight (12.0f);
        g.setColour (TabLogicTheme::kMutedCream.withAlpha (0.6f));
        juce::Path chev;
        const float cx = arrowR.getCentreX(), cy = arrowR.getCentreY();
        chev.startNewSubPath (cx - 2.6f, cy - 1.2f);
        chev.lineTo (cx, cy + 1.6f);
        chev.lineTo (cx + 2.6f, cy - 1.2f);
        g.strokePath (chev, juce::PathStrokeType (1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hovered = false; repaint(); }

    void mouseDown (const juce::MouseEvent&) override
    {
        if (boundTrack == nullptr || TrackSendsState::isAuxBusTrack (*boundTrack))
            return;

        juce::PopupMenu m;
        m.addSectionHeader ("TRACK OUTPUT ROUTING");
        m.addItem (10, "Stereo Out (Master)", true, outBusIdx < 0);
        m.addSeparator();
        m.addSectionHeader ("SUBMIX BUSES");
        for (int b = 0; b < TrackSendsState::kNumBuses; ++b)
            m.addItem (1 + b, "Bus " + juce::String (b + 1) + " (Submix)", true, outBusIdx == b);

        auto safeTrack = te::AudioTrack::Ptr (boundTrack);
        juce::Component::SafePointer<TabLogicOutputRow> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safeThis, safeTrack] (int id)
        {
            if (safeThis == nullptr || safeTrack == nullptr || id == 0)
                return;
            const int prevAux = TrackSendsState::getAuxBusTracks (safeTrack->edit).size();
            const int targetBus = (id == 10) ? -1 : (id - 1);
            TrackSendsState::setTrackOutputBus (safeTrack->edit, *safeTrack, targetBus);
            safeThis->refreshFromTrack();
            if (safeThis->onChanged) safeThis->onChanged();
            if (TrackSendsState::getAuxBusTracks (safeTrack->edit).size() != prevAux && safeThis->onAuxCreated)
                safeThis->onAuxCreated();
        });
    }

private:
    te::AudioTrack* boundTrack = nullptr;
    int outBusIdx = -1;
    bool hovered = false;
};

/**
 * Creative Console Bus Send Knob Bank mounted directly BELOW the Pan Wheel on Channel Strips!
 *  - Houses 2 side-by-side colour-coded miniature rotary Send Knobs in a dark recessed hardware bay.
 *  - Each Bus (Bus 1..4) lights up in its own vibrant signature colour (Cyan, Violet, Coral, Gold)
 *    with a glowing 270-degree LED ring arc, metallic knob cap, and clickable Bus badge underneath.
 *  - Interactions:
 *      - Click unassigned knob / click label pill / right-click knob -> pick Empty Aux Bus 1..4 or Reverb/Delay Preset
 *      - Drag vertically or two-finger trackpad scroll on assigned knob -> -inf..+6 dB (flashes exact dB!)
 *      - Double-click assigned knob -> toggle -10.0 dB / 0.0 dB
 *      - Option-click knob or pill -> Mute / Unmute send cleanly
 */
class TabLogicBusKnobBank : public juce::Component,
                            public juce::SettableTooltipClient
{
public:
    TabLogicBusKnobBank()
    {
        setTooltip ("Bus Sends: drag knob for level, click pill or right-click to pick Bus 1-4 / FX Preset, Opt+Click to mute");
    }

    void bind (te::AudioTrack* track)
    {
        boundTrack = track;
        refreshFromTrack();
    }

    void refreshFromTrack()
    {
        if (boundTrack == nullptr)
        {
            state = {};
        }
        else
        {
            state = TrackSendsState::loadFromTrack (*boundTrack);
        }
        repaint();
    }

    bool hasAnyAssigned() const noexcept
    {
        for (const auto& s : state.slots)
            if (s.busIndex >= 0) return true;
        return false;
    }

    int getVisibleSlotCount() const noexcept
    {
        // Show 2 slots initially; expand cleanly to 4 slots (2x2) once 2+ sends are used!
        int used = 0;
        for (int i = 0; i < TrackSendsState::kMaxSendSlots; ++i)
            if (state.slots[static_cast<size_t> (i)].busIndex >= 0)
                used = juce::jmax (used, i + 1);
        return (used >= 2) ? 4 : 2;
    }

    int getPreferredHeight() const noexcept
    {
        return getVisibleSlotCount() > 2 ? 78 : 42;
    }

    std::function<void ()> onSendChanged;
    std::function<void ()> onAuxBusCreated;
    std::function<void (int busIndex)> onBusSelected;

    void setFocusedBusIndex (int busIndex)
    {
        focusedBusIndex = busIndex;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);

        // Recessed dark analog console well
        g.setColour (TabLogicTheme::kForestBg.darker (0.26f));
        g.fillRoundedRectangle (b, 5.0f);
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.65f));
        g.drawRoundedRectangle (b, 5.0f, 0.85f);

        const int visCount = getVisibleSlotCount();
        g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.35f));
        g.drawVerticalLine (static_cast<int> (b.getCentreX()), b.getY() + 4.0f, b.getBottom() - 4.0f);
        if (visCount > 2)
            g.drawHorizontalLine (static_cast<int> (b.getCentreY()), b.getX() + 4.0f, b.getRight() - 4.0f);

        for (int i = 0; i < visCount; ++i)
            paintSlot (g, i);

        // Visual drag-and-drop Bus Swap highlight!
        if (didReorderDrag && reorderingSlot >= 0)
        {
            auto srcR = getCellBounds (reorderingSlot).toFloat().reduced (1.0f);
            g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.35f));
            g.drawRoundedRectangle (srcR, 4.0f, 1.2f);
            if (reorderHoverTarget >= 0 && reorderHoverTarget != reorderingSlot)
            {
                auto dstR = getCellBounds (reorderHoverTarget).toFloat().reduced (1.0f);
                g.setColour (TabLogicTheme::kAmberTape.withAlpha (0.22f));
                g.fillRoundedRectangle (dstR, 4.0f);
                g.setColour (TabLogicTheme::kAmberTape);
                g.drawRoundedRectangle (dstR, 4.0f, 1.8f);
            }
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int prevSlot = hoveredSlot;
        const bool prevOverKnob = hoveredOverKnob;
        const bool prevOverMute = hoveredOverMute;
        hoveredSlot = slotAt (e.getPosition());
        const bool assigned = (hoveredSlot >= 0 && state.slots[static_cast<size_t> (hoveredSlot)].busIndex >= 0);
        hoveredOverMute = (assigned && getMuteDotHitBounds (hoveredSlot).contains (e.getPosition()));
        hoveredOverKnob = (assigned && ! hoveredOverMute && getKnobBounds (hoveredSlot).expanded (3).contains (e.getPosition()));

        if (hoveredOverMute)
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        else if (hoveredOverKnob)
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        else if (hoveredSlot >= 0)
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        else
            setMouseCursor (juce::MouseCursor::NormalCursor);

        if (hoveredSlot != prevSlot || hoveredOverKnob != prevOverKnob || hoveredOverMute != prevOverMute)
            repaint();
    }

    void mouseEnter (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseExit  (const juce::MouseEvent&) override
    {
        hoveredSlot = -1;
        hoveredOverKnob = false;
        hoveredOverMute = false;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (boundTrack == nullptr) return;
        const int idx = slotAt (e.getPosition());
        if (idx < 0) return;

        const auto& sl = state.slots[static_cast<size_t> (idx)];
        const bool assigned = (sl.busIndex >= 0);

        if (e.mods.isPopupMenu())
        {
            openBusMenu (idx);
            return;
        }

        // 1-Click instant Bus Send Mute/Unmute via top-left power LED dot (or Option+Click anywhere on slot!)
        if (assigned && (e.mods.isAltDown() || getMuteDotHitBounds (idx).contains (e.getPosition())))
        {
            auto st = TrackSendsState::loadFromTrack (*boundTrack);
            auto& target = st.slots[static_cast<size_t> (idx)];
            target.enabled = ! target.enabled;
            TrackSendsState::saveToTrack (*boundTrack, st);
            refreshFromTrack();
            if (onSendChanged) onSendChanged();
            return;
        }

        if (assigned && getKnobBounds (idx).expanded (3).contains (e.getPosition()))
        {
            draggingSlot = idx;
            dragStartY = e.y;
            dragStartDb = sl.gainDb;
            hasDragged = false;
            if (onBusSelected) onBusSelected (sl.busIndex);
            repaint();
            return;
        }

        if (assigned)
        {
            // Click to open Bus Menu, or Drag onto another send slot to swap their order on the chain!
            reorderingSlot = idx;
            reorderDragStart = e.getPosition();
            didReorderDrag = false;
            reorderHoverTarget = -1;
            return;
        }

        openBusMenu (idx);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (reorderingSlot >= 0 && boundTrack != nullptr)
        {
            if (! didReorderDrag && e.getPosition().getDistanceFrom (reorderDragStart) >= 6)
                didReorderDrag = true;
            if (didReorderDrag)
            {
                const int target = slotAt (e.getPosition());
                if (target != reorderHoverTarget)
                {
                    reorderHoverTarget = target;
                    setMouseCursor (target >= 0 && target != reorderingSlot
                                        ? juce::MouseCursor::DraggingHandCursor
                                        : juce::MouseCursor::NormalCursor);
                    repaint();
                }
            }
            return;
        }

        if (draggingSlot < 0 || boundTrack == nullptr) return;
        const int dy = dragStartY - e.y;
        if (std::abs (dy) >= 2) hasDragged = true;
        const double sens = e.mods.isShiftDown() ? 0.06 : 0.22;
        applyGainDb (draggingSlot, juce::jlimit (-60.0, 6.0, dragStartDb + static_cast<double> (dy) * sens));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (reorderingSlot >= 0)
        {
            const int src = reorderingSlot;
            const int dst = reorderHoverTarget;
            const bool dragged = didReorderDrag;
            reorderingSlot = -1;
            reorderHoverTarget = -1;
            didReorderDrag = false;
            setMouseCursor (juce::MouseCursor::NormalCursor);

            if (dragged && boundTrack != nullptr && dst >= 0 && dst != src
                && dst < TrackSendsState::kMaxSendSlots && src < TrackSendsState::kMaxSendSlots)
            {
                auto st = TrackSendsState::loadFromTrack (*boundTrack);
                std::swap (st.slots[static_cast<size_t> (src)], st.slots[static_cast<size_t> (dst)]);
                TrackSendsState::saveToTrack (*boundTrack, st);
                refreshFromTrack();
                if (onSendChanged) onSendChanged();
            }
            else if (! dragged)
            {
                openBusMenu (src);
            }
            repaint();
            return;
        }

        if (draggingSlot >= 0)
        {
            draggingSlot = -1;
            hasDragged = false;
            repaint();
        }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (boundTrack == nullptr) return;
        const int idx = slotAt (e.getPosition());
        if (idx < 0) return;
        const auto& sl = state.slots[static_cast<size_t> (idx)];
        if (sl.busIndex >= 0 && getKnobBounds (idx).expanded (3).contains (e.getPosition()))
            applyGainDb (idx, std::abs (sl.gainDb - (-10.0)) < 1.0 ? 0.0 : -10.0);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (boundTrack == nullptr || std::abs (wheel.deltaY) <= 0.001f) return;
        const int idx = slotAt (e.getPosition());
        if (idx < 0) return;
        const auto& sl = state.slots[static_cast<size_t> (idx)];
        if (sl.busIndex >= 0)
        {
            const double step = (wheel.deltaY > 0.0f ? 1.5 : -1.5) * (e.mods.isShiftDown() ? 0.3 : 1.0);
            applyGainDb (idx, juce::jlimit (-60.0, 6.0, sl.gainDb + step));
        }
    }

private:
    juce::Rectangle<int> getCellBounds (int idx) const
    {
        auto b = getLocalBounds().reduced (2, 2);
        const int halfW = b.getWidth() / 2;
        if (getVisibleSlotCount() <= 2)
            return (idx == 0) ? b.withWidth (halfW) : b.withTrimmedLeft (halfW);

        const int halfH = b.getHeight() / 2;
        const int col = idx % 2;
        const int row = idx / 2;
        return { b.getX() + col * halfW, b.getY() + row * halfH,
                 col == 0 ? halfW : (b.getWidth() - halfW),
                 row == 0 ? halfH : (b.getHeight() - halfH) };
    }

    juce::Rectangle<int> getKnobBounds (int idx) const
    {
        auto cell = getCellBounds (idx);
        auto topArea = cell.withTrimmedBottom (13);
        const int sz = juce::jlimit (15, 22, juce::jmin (topArea.getWidth() - 4, topArea.getHeight()));
        return topArea.withSizeKeepingCentre (sz, sz);
    }

    juce::Rectangle<int> getMuteDotBounds (int idx) const
    {
        auto cell = getCellBounds (idx);
        return { cell.getX() + 2, cell.getY() + 1, 9, 9 };
    }

    juce::Rectangle<int> getMuteDotHitBounds (int idx) const
    {
        return getMuteDotBounds (idx).expanded (3, 3);
    }

    juce::Rectangle<int> getLabelBounds (int idx) const
    {
        return getCellBounds (idx).removeFromBottom (13).reduced (2, 0);
    }

    int slotAt (juce::Point<int> p) const
    {
        const int n = getVisibleSlotCount();
        for (int i = 0; i < n; ++i)
            if (getCellBounds (i).contains (p))
                return i;
        return -1;
    }

    void paintSlot (juce::Graphics& g, int idx) const
    {
        const auto& sl = state.slots[static_cast<size_t> (idx)];
        const bool assigned = (sl.busIndex >= 0);
        const bool isDrag = (draggingSlot == idx);
        const bool isHov = (hoveredSlot == idx);
        const juce::Colour busCol = assigned ? TrackSendsState::busColour (sl.busIndex) : TabLogicTheme::kMutedCream;

        auto kb = getKnobBounds (idx).toFloat();
        const float r  = juce::jmin (kb.getWidth(), kb.getHeight()) * 0.5f;
        const float cx = kb.getCentreX();
        const float cy = kb.getCentreY();

        constexpr float startAng = juce::MathConstants<float>::pi * 1.25f;
        constexpr float endAng   = juce::MathConstants<float>::pi * 2.75f;

        if (assigned)
        {
            const float norm = juce::jlimit (0.0f, 1.0f, static_cast<float> ((sl.gainDb + 60.0) / 66.0));
            const float curAng = startAng + norm * (endAng - startAng);
            const bool isFocused = (focusedBusIndex == sl.busIndex);

            // Soft colour aura behind active Bus knob (brighter when inspecting this Bus!)
            if ((sl.enabled && norm > 0.01f) || isFocused)
            {
                g.setColour (busCol.withAlpha (isFocused ? 0.34f : (isDrag ? 0.28f : 0.14f)));
                g.fillEllipse (cx - r - 1.8f, cy - r - 1.8f, (r + 1.8f) * 2.0f, (r + 1.8f) * 2.0f);
            }

            // Machined dark metallic knob body
            juce::ColourGradient capGrad (
                (isDrag || (isHov && hoveredOverKnob)) ? TabLogicTheme::kHeaderBg.brighter (0.22f)
                                                       : TabLogicTheme::kPanelBg.brighter (0.10f),
                cx, cy - r, TabLogicTheme::kForestBg.darker (0.4f), cx, cy + r, false);
            g.setGradientFill (capGrad);
            g.fillEllipse (cx - r + 1.5f, cy - r + 1.5f, (r - 1.5f) * 2.0f, (r - 1.5f) * 2.0f);

            // Background 270-degree LED track
            juce::Path trackArc;
            trackArc.addCentredArc (cx, cy, r - 1.0f, r - 1.0f, 0.0f, startAng, endAng, true);
            g.setColour (TabLogicTheme::kWalnutEdge.withAlpha (0.85f));
            g.strokePath (trackArc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Glowing bus-colour level ring!
            if (sl.enabled && norm > 0.01f)
            {
                juce::Path valArc;
                valArc.addCentredArc (cx, cy, r - 1.0f, r - 1.0f, 0.0f, startAng, curAng, true);
                g.setColour (busCol.withAlpha (0.32f));
                g.strokePath (valArc, juce::PathStrokeType (4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (busCol);
                g.strokePath (valArc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            // Crisp pointer needle + center dot
            const float px = cx + std::sin (curAng) * (r - 3.0f);
            const float py = cy - std::cos (curAng) * (r - 3.0f);
            g.setColour (sl.enabled ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.45f));
            g.drawLine (cx, cy, px, py, 1.5f);
            g.setColour (sl.enabled ? busCol : TabLogicTheme::kMutedCream.withAlpha (0.4f));
            g.fillEllipse (cx - 1.5f, cy - 1.5f, 3.0f, 3.0f);

            // Crisp Pre-Fader 'P' micro-badge in top-right corner when Pre-Fader send is active!
            if (sl.preFader && sl.enabled)
            {
                auto pBadge = juce::Rectangle<float> (kb.getRight() - 11.0f, kb.getY(), 11.0f, 10.0f);
                g.setColour (juce::Colour (0xff2ea86f));
                g.fillRoundedRectangle (pBadge, 2.5f);
                g.setColour (juce::Colours::white);
                g.setFont (TabLogicTheme::lcdFont (7.2f));
                g.drawText ("P", pBadge.toNearestInt(), juce::Justification::centred);
            }

            // 1-Click Mute / Power LED button in top-left corner of each assigned Bus knob!
            auto md = getMuteDotBounds (idx).toFloat();
            const bool muteHov = (isHov && hoveredOverMute);
            if (sl.enabled)
            {
                g.setColour (busCol.withAlpha (muteHov ? 0.55f : 0.28f));
                g.fillEllipse (md.expanded (1.5f));
                g.setColour (muteHov ? TabLogicTheme::kCreamText : busCol);
                g.fillEllipse (md.reduced (1.0f));
            }
            else
            {
                g.setColour (muteHov ? TabLogicTheme::kHeaderBg.brighter (0.18f) : TabLogicTheme::kPanelDark);
                g.fillEllipse (md.reduced (0.6f));
                g.setColour (muteHov ? TabLogicTheme::kAmberTape : TabLogicTheme::kMutedCream.withAlpha (0.55f));
                g.drawEllipse (md.reduced (0.8f), 1.0f);
            }
        }
        else
        {
            // Subtle empty analog socket ready to add a coloured Bus knob!
            g.setColour (isHov ? TabLogicTheme::kPanelBg.brighter (0.08f) : TabLogicTheme::kPanelDark.withAlpha (0.75f));
            g.fillEllipse (cx - r + 1.0f, cy - r + 1.0f, (r - 1.0f) * 2.0f, (r - 1.0f) * 2.0f);

            g.setColour (isHov ? TabLogicTheme::kAmberTape.withAlpha (0.65f) : TabLogicTheme::kWalnutEdge.withAlpha (0.7f));
            g.drawEllipse (cx - r + 1.2f, cy - r + 1.2f, (r - 1.2f) * 2.0f, (r - 1.2f) * 2.0f, 1.0f);

            // Crisp '+' inside empty dial
            g.setColour (isHov ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.55f));
            g.drawLine (cx - 3.2f, cy, cx + 3.2f, cy, 1.2f);
            g.drawLine (cx, cy - 3.2f, cx, cy + 3.2f, 1.2f);
        }

        // Bottom clickable coloured Bus badge / live dB readout pill
        auto lb = getLabelBounds (idx).toFloat();
        if (assigned)
        {
            g.setColour (sl.enabled ? busCol.darker (0.62f).withAlpha (isHov ? 0.95f : 0.85f)
                                    : TabLogicTheme::kPanelDark);
            g.fillRoundedRectangle (lb, 3.0f);
            g.setColour (sl.enabled ? busCol.withAlpha (0.75f) : TabLogicTheme::kWalnutEdge.withAlpha (0.65f));
            g.drawRoundedRectangle (lb, 3.0f, 0.75f);

            juce::String txt;
            if (! sl.enabled)
            {
                txt = (lb.getWidth() >= 44.0f) ? ("B" + juce::String (sl.busIndex + 1) + " OFF") : "OFF";
            }
            else if (isDrag || (isHov && hoveredOverKnob))
            {
                txt = (sl.gainDb <= -59.5)
                          ? "Off"
                          : ((sl.gainDb > 0.05 ? "+" : "") + juce::String (sl.gainDb, 1));
            }
            else
            {
                const juce::String shortTag = "B" + juce::String (sl.busIndex + 1);
                if (sl.busName.isNotEmpty() && ! sl.busName.startsWithIgnoreCase ("Bus ") && lb.getWidth() >= 42.0f)
                    txt = shortTag + " " + sl.busName.substring (0, 4);
                else
                    txt = (lb.getWidth() >= 44.0f) ? ("Bus " + juce::String (sl.busIndex + 1)) : shortTag;
            }

            g.setColour (isDrag ? TabLogicTheme::kLcdText
                                : (sl.enabled ? TabLogicTheme::kCreamText : TabLogicTheme::kMutedCream.withAlpha (0.5f)));
            g.setFont (isDrag ? TabLogicTheme::lcdFont (8.2f) : TabLogicTheme::uiFont (8.4f, true));
            g.drawText (txt, lb.toNearestInt().reduced (2, 0), juce::Justification::centred, true);
        }
        else
        {
            g.setColour (isHov ? TabLogicTheme::kCreamText.withAlpha (0.85f) : TabLogicTheme::kMutedCream.withAlpha (0.55f));
            g.setFont (TabLogicTheme::uiFont (8.0f, false));
            g.drawText (idx == 0 ? "+ Bus" : "+ Bus", lb.toNearestInt(), juce::Justification::centred, true);
        }
    }

    void applyGainDb (int idx, double newDb)
    {
        if (boundTrack == nullptr || idx < 0 || idx >= TrackSendsState::kMaxSendSlots) return;
        auto st = TrackSendsState::loadFromTrack (*boundTrack);
        auto& sl = st.slots[static_cast<size_t> (idx)];
        if (sl.busIndex < 0) return;
        if (sl.busName.isEmpty()) sl.busName = TrackSendsState::defaultBusName (sl.busIndex);
        sl.gainDb  = newDb;
        sl.enabled = (newDb > -59.5);
        TrackSendsState::saveToTrack (*boundTrack, st);
        state = st;
        repaint();
        if (onSendChanged) onSendChanged();
    }

    void openBusMenu (int idx)
    {
        if (boundTrack == nullptr) return;
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        if (lastMenuClosedSlot == idx && (nowMs - lastMenuClosedMs) < 300.0)
        {
            lastMenuClosedSlot = -1;
            return;
        }
        const auto& cur = state.slots[static_cast<size_t> (idx)];
        const int curBus = cur.busIndex;

        juce::PopupMenu m;
        m.addSectionHeader ("SEND " + juce::String (idx + 1) + " - AUX BUSES (1 - 16)");
        for (int b = 0; b < 8; ++b)
        {
            juce::PopupMenu::Item item ("Bus " + juce::String (b + 1));
            item.itemID = 1 + b;
            item.isTicked = (curBus == b);
            item.image = TrackSendsState::makeBusSwatchIcon (b, 10);
            m.addItem (std::move (item));
        }

        juce::PopupMenu moreBuses;
        for (int b = 8; b < TrackSendsState::kNumBuses; ++b)
        {
            juce::PopupMenu::Item item ("Bus " + juce::String (b + 1));
            item.itemID = 1 + b;
            item.isTicked = (curBus == b);
            item.image = TrackSendsState::makeBusSwatchIcon (b, 10);
            moreBuses.addItem (std::move (item));
        }
        m.addSubMenu ("Bus 9 - 16...", moreBuses);

        m.addSeparator();
        juce::PopupMenu presets;
        auto addPreset = [&presets] (int id, int busIdx, const char* title)
        {
            juce::PopupMenu::Item item (title);
            item.itemID = id;
            item.image = TrackSendsState::makeBusSwatchIcon (busIdx, 10);
            presets.addItem (std::move (item));
        };
        addPreset (120, 0, "Bus 1: Valhalla VintageVerb");
        addPreset (121, 0, "Bus 1: UADx Capitol Chambers");
        addPreset (122, 0, "Bus 1: Arturia Rev PLATE-140");
        presets.addSeparator();
        addPreset (123, 1, "Bus 2: Soundtoys EchoBoy Jr");
        addPreset (124, 1, "Bus 2: UADx Galaxy Tape Echo");
        m.addSubMenu ("Go-To Reverb / Delay Presets", presets);

        if (curBus >= 0)
        {
            m.addSeparator();
            m.addSectionHeader ("SEND TAP POINT");
            m.addItem (112, "Post-Fader (Default)", true, ! cur.preFader);
            m.addItem (113, "Pre-Fader (Cue / Parallel)", true, cur.preFader);
            m.addSeparator();
            m.addItem (110, cur.enabled ? "Mute Send" : "Enable Send");
            m.addItem (111, "No Send (Remove)");
        }

        auto safeTrack = te::AudioTrack::Ptr (boundTrack);
        juce::Component::SafePointer<TabLogicBusKnobBank> safeThis (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safeThis, safeTrack, idx] (int id)
        {
            if (safeThis != nullptr)
            {
                safeThis->lastMenuClosedSlot = idx;
                safeThis->lastMenuClosedMs = juce::Time::getMillisecondCounterHiRes();
            }
            if (safeThis == nullptr || safeTrack == nullptr || id == 0) return;
            const int prevAuxCount = TrackSendsState::getAuxBusTracks (safeTrack->edit).size();
            auto st = TrackSendsState::loadFromTrack (*safeTrack);
            auto& sl = st.slots[static_cast<size_t> (idx)];

            if (id >= 1 && id <= TrackSendsState::kNumBuses)
            {
                const int newBus = id - 1;
                sl.busIndex = newBus;
                sl.busName  = TrackSendsState::defaultBusName (newBus);
                if (sl.gainDb <= -55.0) sl.gainDb = -10.0;
                sl.enabled = true;
            }
            else if (id >= 120 && id <= 124)
            {
                struct BusPreset { int bus; const char* shortNm; const char* needle; };
                static const BusPreset kPresets[5] = {
                    { 0, "VintageVerb", "ValhallaVintageVerb" },
                    { 0, "Chambers",    "UADx Capitol Chambers" },
                    { 0, "PLATE-140",   "Rev PLATE-140" },
                    { 1, "EchoBoy Jr",  "EchoBoy Jr" },
                    { 1, "Galaxy Echo", "UADx Galaxy Tape" }
                };
                const auto& pr = kPresets[id - 120];
                TrackSendsState::ensureAuxBusWithPreset (safeTrack->edit, pr.bus, pr.shortNm, pr.needle);
                sl.busIndex = pr.bus;
                sl.busName  = pr.shortNm;
                if (sl.gainDb <= -55.0) sl.gainDb = -10.0;
                sl.enabled = true;
            }
            else if (id == 112)
            {
                sl.preFader = false;
            }
            else if (id == 113)
            {
                sl.preFader = true;
            }
            else if (id == 110)
            {
                sl.enabled = ! sl.enabled;
            }
            else if (id == 111)
            {
                sl.busIndex = -1;
                sl.busName  = {};
                sl.enabled  = false;
                sl.gainDb   = -60.0;
            }

            TrackSendsState::saveToTrack (*safeTrack, st);
            safeThis->refreshFromTrack();
            if (safeThis->onBusSelected)
                safeThis->onBusSelected (sl.busIndex);
            const bool auxChanged = (TrackSendsState::getAuxBusTracks (safeTrack->edit).size() != prevAuxCount)
                                    || (id >= 120 && id <= 124);
            if (auxChanged && safeThis->onAuxBusCreated)
                safeThis->onAuxBusCreated();
            else if (safeThis->onSendChanged)
                safeThis->onSendChanged();
        });
    }

    te::AudioTrack* boundTrack = nullptr;
    TrackSendsState state;
    int focusedBusIndex = -1;
    int hoveredSlot = -1;
    bool hoveredOverKnob = false;
    bool hoveredOverMute = false;
    int draggingSlot = -1;
    int dragStartY = 0;
    double dragStartDb = -10.0;
    bool hasDragged = false;
    int reorderingSlot = -1;
    int reorderHoverTarget = -1;
    juce::Point<int> reorderDragStart;
    bool didReorderDrag = false;
    int lastMenuClosedSlot = -1;
    double lastMenuClosedMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TabLogicBusKnobBank)
};
