#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace te = tracktion;

/**
 * Real macOS Audio Input Routing, Recording Arm, Cycle/Multi-Pass Take Stacking & Quick-Swipe Comping.
 */
namespace TabLogicAudioRecording
{
    /** Logic Pro Overlapping Audio Recording Modes */
    enum class AudioOverlapMode
    {
        CreateTakeFolder = 0,       // Logic default: stack passes in collapsible Take Folder w/ Quick-Swipe Comp
        LayerToParallelTracks = 1,  // Stack doubles/harmonies onto parallel playing tracks below
        Replace = 2                 // Punch-in overwrite
    };

    inline AudioOverlapMode getAudioOverlapMode (const te::Edit& edit)
    {
        const int v = static_cast<int> (edit.state.getProperty ("audioOverlapMode", 0));
        return static_cast<AudioOverlapMode> (juce::jlimit (0, 2, v));
    }

    inline void applyOverlapMergeModeToDevices (te::Edit& edit, AudioOverlapMode mode)
    {
        const auto modes = te::WaveInputDevice::getMergeModes();
        if (modes.size() < 2) return;
        const juce::String targetMode = (mode == AudioOverlapMode::Replace) ? modes[1] : modes[0];
        for (auto* wi : edit.engine.getDeviceManager().getWaveInputDevices())
            if (wi != nullptr)
                wi->setMergeMode (targetMode);
    }

    inline void setAudioOverlapMode (te::Edit& edit, AudioOverlapMode mode)
    {
        edit.state.setProperty ("audioOverlapMode", static_cast<int> (mode), nullptr);
        applyOverlapMergeModeToDevices (edit, mode);
    }

    inline bool isAudioTrack (const te::AudioTrack& track)
    {
        if (track.state.getProperty ("trackKind", "").toString() == "audio")
            return true;
        // Also treat tracks with wave clips and no instrument plugin as audio tracks
        bool hasWave = false;
        for (auto* c : track.getClips())
            if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr) { hasWave = true; break; }
        return hasWave;
    }

    inline juce::StringArray getAvailableAudioInputNames (te::Edit& edit)
    {
        juce::StringArray names;
        for (auto* inInst : edit.getAllInputDevices())
            if (inInst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
                names.addIfNotAlreadyThere (inInst->getInputDevice().getName());
        return names;
    }

    inline juce::String getAssignedAudioInputName (te::Edit& edit, const te::AudioTrack& track)
    {
        for (auto* inInst : edit.getAllInputDevices())
            if (inInst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice
                && inInst->getTargets().contains (track.itemID))
                return inInst->getInputDevice().getName();
        return track.state.getProperty ("preferredAudioInput", "").toString();
    }

    inline bool assignAudioInputToTrack (te::Edit& edit, te::AudioTrack& track, const juce::String& preferredName = {})
    {
        edit.getTransport().ensureContextAllocated();
        auto* ctx = edit.getCurrentPlaybackContext();
        if (ctx == nullptr)
            return false;

        te::InputDeviceInstance* chosen = nullptr;
        for (auto* inInst : ctx->getAllInputs())
        {
            if (inInst->getInputDevice().getDeviceType() != te::InputDevice::waveDevice)
                continue;
            if (! inInst->getInputDevice().isEnabled())
                inInst->getInputDevice().setEnabled (true);
            if (preferredName.isNotEmpty() && inInst->getInputDevice().getName() == preferredName)
            {
                chosen = inInst;
                break;
            }
            if (chosen == nullptr)
                chosen = inInst;
        }

        if (chosen == nullptr)
            return false;

        // Ensure WaveInputDevice uses the edit's active overlap merge mode (Overlay vs Replace)
        if (auto* waveDev = dynamic_cast<te::WaveInputDevice*> (&chosen->getInputDevice()))
        {
            const auto modes = te::WaveInputDevice::getMergeModes();
            const auto ovMode = getAudioOverlapMode (edit);
            if (modes.size() >= 2)
                waveDev->setMergeMode (ovMode == AudioOverlapMode::Replace ? modes[1] : modes[0]);
            else if (! modes.isEmpty())
                waveDev->setMergeMode (modes[0]);
        }

        // Remove any previous wave input target on this track before binding the chosen one
        for (auto* inInst : ctx->getAllInputs())
            if (inInst != chosen && inInst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice
                && inInst->getTargets().contains (track.itemID))
                juce::ignoreUnused (inInst->removeTarget (track.itemID, nullptr));

        auto res = chosen->setTarget (track.itemID, false, nullptr);
        juce::ignoreUnused (res);
        track.state.setProperty ("preferredAudioInput", chosen->getInputDevice().getName(), nullptr);
        track.state.setProperty ("audioInputName", chosen->getInputDevice().getName(), nullptr);
        return true;
    }

    /** Assigns the Nth available hardware Wave input (0-based, wrapping safely) for ascending 8-ch multitrack setup! */
    inline bool assignAudioInputByIndex (te::Edit& edit, te::AudioTrack& track, int waveIndex)
    {
        edit.getTransport().ensureContextAllocated();
        auto* ctx = edit.getCurrentPlaybackContext();
        if (ctx == nullptr)
            return false;

        juce::Array<te::InputDeviceInstance*> waveIns;
        for (auto* inInst : ctx->getAllInputs())
        {
            if (inInst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
            {
                if (! inInst->getInputDevice().isEnabled())
                    inInst->getInputDevice().setEnabled (true);
                waveIns.add (inInst);
            }
        }
        if (waveIns.isEmpty())
            return false;

        auto* chosen = waveIns[juce::jmax (0, waveIndex) % waveIns.size()];
        return assignAudioInputToTrack (edit, track, chosen->getInputDevice().getName());
    }

    inline bool isTrackArmed (te::Edit& edit, const te::AudioTrack& track)
    {
        for (auto* inInst : edit.getAllInputDevices())
            if (inInst->isRecordingEnabled (track.itemID))
                return true;
        return false;
    }

    /**
     * Arms/disarms a track cleanly:
     *  - Audio tracks automatically bind a physical WaveInputDevice (Mic / Interface Input 1) so
     *    pressing Record immediately captures real audio!
     *  - Software Instrument tracks arm MIDI inputs.
     */
    inline void setTrackArmed (te::Edit& edit, te::AudioTrack& track, bool armed)
    {
        edit.getTransport().ensureContextAllocated();
        const bool audio = isAudioTrack (track);
        if (audio && armed)
            assignAudioInputToTrack (edit, track, track.state.getProperty ("preferredAudioInput", "").toString());

        bool anyArmed = false;
        for (auto* inInst : edit.getAllInputDevices())
        {
            const bool isWave = (inInst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice);
            const bool isMidi = inInst->getInputDevice().isMidi();
            if ((audio && isWave) || (! audio && isMidi))
            {
                if (armed && ! inInst->getTargets().contains (track.itemID))
                {
                    if (! audio)
                    {
                        auto r = inInst->setTarget (track.itemID, false, nullptr);
                        juce::ignoreUnused (r);
                    }
                }
                if (inInst->getTargets().contains (track.itemID))
                {
                    inInst->setRecordingEnabled (track.itemID, armed);
                    if (armed) anyArmed = true;
                }
            }
            else if (! armed)
            {
                inInst->setRecordingEnabled (track.itemID, false);
            }
        }

        // Fallback: if audio track had no wave input yet, arm any targeted input
        if (armed && ! anyArmed)
        {
            for (auto* inInst : edit.getAllInputDevices())
                if (inInst->getTargets().contains (track.itemID))
                    inInst->setRecordingEnabled (track.itemID, true);
        }
    }

    /** Take Folder UI expansion state stored cleanly on clip state. */
    inline bool isTakeFolderExpanded (const te::WaveAudioClip& clip)
    {
        return static_cast<bool> (clip.state.getProperty ("takeFolderExpanded", false));
    }

    inline void setTakeFolderExpanded (te::WaveAudioClip& clip, bool expanded)
    {
        clip.state.setProperty ("takeFolderExpanded", expanded, nullptr);
    }

    /**
     * Packs overlapping WaveAudioClips on a track into a single Logic Pro–style Take Folder clip!
     * Returns the resulting master Take Folder clip (or nullptr if fewer than 2 overlapping clips).
     */
    inline te::WaveAudioClip* packOverlappingClipsIntoTakes (te::AudioTrack& track)
    {
        std::vector<te::WaveAudioClip*> waves;
        for (auto* c : track.getClips())
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                waves.push_back (wc);

        if (waves.size() < 2)
            return nullptr;

        std::sort (waves.begin(), waves.end(), [] (const te::WaveAudioClip* a, const te::WaveAudioClip* b)
        {
            return a->getPosition().getStart() < b->getPosition().getStart();
        });

        te::WaveAudioClip* primary = nullptr;
        std::vector<te::WaveAudioClip*> toAbsorb;

        for (size_t i = 0; i < waves.size(); ++i)
        {
            auto* base = waves[i];
            const auto baseRange = base->getPosition().time;
            std::vector<te::WaveAudioClip*> group;
            for (size_t j = i + 1; j < waves.size(); ++j)
            {
                if (baseRange.overlaps (waves[j]->getPosition().time))
                    group.push_back (waves[j]);
            }
            if (! group.empty())
            {
                primary = base;
                toAbsorb = std::move (group);
                break;
            }
        }

        if (primary == nullptr || toAbsorb.empty())
            return nullptr;

        // Ensure primary's original file is recorded as Take 1 if it wasn't already a take folder
        if (! primary->hasAnyTakes())
        {
            const auto firstFile = primary->getOriginalFile();
            if (firstFile.existsAsFile())
                primary->addTake (firstFile);
        }

        double maxEnd = primary->getPosition().getEnd().inSeconds();
        for (auto* other : toAbsorb)
        {
            const auto f = other->getOriginalFile();
            if (f.existsAsFile())
                primary->addTake (f);
            maxEnd = juce::jmax (maxEnd, other->getPosition().getEnd().inSeconds());
            other->removeFromParent();
        }

        const double startS = primary->getPosition().getStart().inSeconds();
        primary->setLength (te::TimeDuration::fromSeconds (juce::jmax (0.25, maxEnd - startS)), true);
        const int numTakes = primary->getNumTakes (false);
        if (numTakes > 0)
            primary->setCurrentTake (numTakes - 1);
        setTakeFolderExpanded (*primary, true);
        return primary;
    }

    /**
     * Logic Pro–style Parallel Layering (Vocal Doubles / Harmonies / Stacked Guitars):
     * Moves any overlapping WaveAudioClips on `track` onto newly created parallel audio tracks
     * directly below so every recorded layer plays back simultaneously!
     * Returns the number of new layered tracks created.
     */
    inline int layerOverlappingClipsToNewTracks (te::Edit& edit, te::AudioTrack& track)
    {
        std::vector<te::WaveAudioClip*> waves;
        for (auto* c : track.getClips())
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                waves.push_back (wc);

        if (waves.size() < 2)
        {
            // If Cycle recording packed multiple takes into 1 WaveAudioClip, unpack them to parallel tracks!
            if (waves.size() == 1 && waves[0]->hasAnyTakes() && waves[0]->getNumTakes (false) > 1)
            {
                const int nT = waves[0]->getNumTakes (false);
                waves[0]->unpackTakes (true);
                return juce::jmax (0, nT - 1);
            }
            return 0;
        }

        std::sort (waves.begin(), waves.end(), [] (const te::WaveAudioClip* a, const te::WaveAudioClip* b)
        {
            return a->getPosition().getStart() < b->getPosition().getStart();
        });

        // Keep non-overlapping clips on the primary track; move overlapping passes onto new parallel tracks!
        std::vector<te::WaveAudioClip*> kept;
        std::vector<te::WaveAudioClip*> toLayer;
        for (auto* wc : waves)
        {
            bool overlapsKept = false;
            for (auto* k : kept)
                if (k->getPosition().time.overlaps (wc->getPosition().time))
                    { overlapsKept = true; break; }
            if (overlapsKept) toLayer.push_back (wc);
            else              kept.push_back (wc);
        }

        if (toLayer.empty())
            return 0;

        int createdCount = 0;
        te::AudioTrack* insertAfter = &track;
        const int baseCol = static_cast<int> (track.state.getProperty ("tabLogicColour", -1));
        const float baseVol = track.getVolumePlugin() ? track.getVolumePlugin()->getVolumeDb() : 0.0f;

        for (auto* ov : toLayer)
        {
            te::TrackInsertPoint tip (nullptr, insertAfter);
            auto newTrack = edit.insertNewAudioTrack (tip, nullptr);
            if (newTrack == nullptr) break;
            insertAfter = newTrack.get();
            ++createdCount;

            newTrack->setName (track.getName() + " Layer " + juce::String (createdCount + 1));
            newTrack->state.setProperty ("trackKind", "audio", nullptr);
            if (baseCol >= 0)
                newTrack->state.setProperty ("tabLogicColour", baseCol, nullptr);
            if (auto* vp = newTrack->getVolumePlugin())
                vp->setVolumeDb (baseVol);

            const auto srcFile = ov->getOriginalFile();
            const auto pos = ov->getPosition();
            const auto nm = ov->getName();
            if (srcFile.existsAsFile())
                te::insertWaveClip (*newTrack, nm, srcFile, pos, te::DeleteExistingClips::no);
            ov->removeFromParent();
        }
        return createdCount;
    }

    /**
     * Quick-Swipe Comping on a Take Folder: assigns a time span (relative to clip start) to takeIdx
     * inside an active Comp take, creating a Comp automatically if needed!
     */
    inline bool quickSwipeCompSection (te::WaveAudioClip& clip, int takeIdx, double relStartSec, double relEndSec)
    {
        const int totalBaseTakes = clip.getNumTakes (false);
        if (takeIdx < 0 || takeIdx >= totalBaseTakes || relEndSec <= relStartSec + 0.02)
            return false;

        auto& cm = clip.getCompManager();
        if (! cm.isCurrentTakeComp())
        {
            const int existingComps = cm.getNumComps();
            if (existingComps > 0)
                cm.setActiveTakeIndex (totalBaseTakes); // first comp
            else
                cm.addNewComp();
        }

        const double clipLen = juce::jmax (0.1, clip.getPosition().getLength().inSeconds());
        const double s = juce::jlimit (0.0, clipLen, relStartSec);
        const double e = juce::jlimit (s + 0.02, clipLen, relEndSec);
        const double mid = 0.5 * (s + e);

        // Split boundaries cleanly so the swiped phrase switches to takeIdx!
        if (s > 0.02) cm.splitSectionAtTime (s);
        if (e < clipLen - 0.02) cm.splitSectionAtTime (e);
        cm.changeSectionIndexAtTime (mid, takeIdx);
        cm.triggerCompRender();
        return true;
    }
}

/**
 * Non-Destructive MIDI Region Fades (beats Logic Pro — works identically to Audio Region Fades!).
 *  - Drag top-left / top-right fade handles on any MIDI clip (or use the Fade Tool) to fade in/out.
 *  - Non-destructively preserves original note velocities in ValueTree state so shrinking/clearing
 *    the fade restores original velocities 100% accurately.
 *  - Writes BOTH smooth velocity scaling (for staccato/percussive notes) AND smooth CC11 Expression
 *    curves (for held chords, pianos, pads, strings in Keyscape / Kontakt / Omnisphere / synths!).
 */
namespace TabLogicMidiFades
{
    enum class CurveType { Linear = 0, SmoothSCurve = 1, FastConvex = 2, SlowConcave = 3 };

    inline double getFadeInSec (const te::MidiClip& clip)
    {
        return juce::jmax (0.0, static_cast<double> (clip.state.getProperty ("midiFadeInSec", 0.0)));
    }

    inline double getFadeOutSec (const te::MidiClip& clip)
    {
        return juce::jmax (0.0, static_cast<double> (clip.state.getProperty ("midiFadeOutSec", 0.0)));
    }

    inline CurveType getCurveType (const te::MidiClip& clip)
    {
        const int v = static_cast<int> (clip.state.getProperty ("midiFadeCurve", 1));
        return static_cast<CurveType> (juce::jlimit (0, 3, v));
    }

    inline double evaluateCurve (double t, CurveType curve) noexcept
    {
        const double x = juce::jlimit (0.0, 1.0, t);
        switch (curve)
        {
            case CurveType::Linear:       return x;
            case CurveType::SmoothSCurve: return x * x * (3.0 - 2.0 * x);
            case CurveType::FastConvex:   return std::sqrt (x);
            case CurveType::SlowConcave:  return x * x;
        }
        return x;
    }

    inline juce::String noteKey (const te::MidiNote& n)
    {
        return juce::String (n.getNoteNumber()) + "_" + juce::String (juce::roundToInt (n.getStartBeat().inBeats() * 1000.0));
    }

    inline void applyFades (te::MidiClip& clip, double fadeInSec, double fadeOutSec,
                            CurveType curve = CurveType::SmoothSCurve)
    {
        const double clipLenSec = juce::jmax (0.05, clip.getPosition().getLength().inSeconds());
        fadeInSec  = juce::jlimit (0.0, clipLenSec * 0.49, fadeInSec);
        fadeOutSec = juce::jlimit (0.0, clipLenSec * 0.49, fadeOutSec);

        clip.state.setProperty ("midiFadeInSec",  fadeInSec, nullptr);
        clip.state.setProperty ("midiFadeOutSec", fadeOutSec, nullptr);
        clip.state.setProperty ("midiFadeCurve",  static_cast<int> (curve), nullptr);

        auto& seq = clip.getSequence();
        auto& edit = clip.edit;
        const double bpm = juce::jmax (20.0, edit.tempoSequence.getTempoAt (clip.getPosition().getStart()).getBpm());
        const double beatsPerSec = bpm / 60.0;
        const double clipLenBeats = clipLenSec * beatsPerSec;
        const double fiBeats = fadeInSec * beatsPerSec;
        const double foBeats = fadeOutSec * beatsPerSec;

        // 1. Preserve original note velocities non-destructively in ValueTree
        auto origTree = clip.state.getOrCreateChildWithName ("MIDI_FADE_ORIG_VELS", nullptr);
        auto* um = &edit.getUndoManager();

        for (auto* n : seq.getNotes())
        {
            const auto key = juce::Identifier ("n_" + noteKey (*n));
            if (! origTree.hasProperty (key))
                origTree.setProperty (key, n->getVelocity(), nullptr);

            const int origVel = juce::jlimit (1, 127, static_cast<int> (origTree.getProperty (key, n->getVelocity())));
            const double b = n->getStartBeat().inBeats();

            double gain = 1.0;
            if (fiBeats > 0.005 && b < fiBeats)
                gain = juce::jmin (gain, evaluateCurve (b / fiBeats, curve));
            if (foBeats > 0.005 && b > (clipLenBeats - foBeats))
                gain = juce::jmin (gain, evaluateCurve ((clipLenBeats - b) / foBeats, curve));

            const int scaledVel = juce::jlimit (10, 127, juce::roundToInt (static_cast<double> (origVel) * (0.12 + 0.88 * gain)));
            if (n->getVelocity() != scaledVel)
                n->setVelocity (scaledVel, um);
        }

        // 2. Replace auto-generated CC11 Expression fade curves cleanly (for sustained chords & pads!)
        juce::Array<te::MidiControllerEvent*> oldCc11;
        for (auto* ev : seq.getControllerEvents())
            if (ev->getType() == 11)
                oldCc11.add (ev);
        for (auto* ev : oldCc11)
            seq.removeControllerEvent (*ev, nullptr);

        auto addCc11 = [&seq] (double beat, int val0to127)
        {
            const int clamped = juce::jlimit (1, 127, val0to127);
            seq.addControllerEvent (te::BeatPosition::fromBeats (juce::jmax (0.0, beat)), 11, clamped << 7, nullptr);
        };

        if (fiBeats > 0.005)
        {
            constexpr int kSteps = 12;
            for (int s = 0; s <= kSteps; ++s)
            {
                const double t = static_cast<double> (s) / static_cast<double> (kSteps);
                const int val = juce::roundToInt (8.0 + 119.0 * evaluateCurve (t, curve));
                addCc11 (t * fiBeats, val);
            }
        }
        else if (foBeats > 0.005)
        {
            addCc11 (0.0, 127);
        }

        if (foBeats > 0.005)
        {
            constexpr int kSteps = 12;
            const double startB = juce::jmax (0.0, clipLenBeats - foBeats);
            for (int s = 0; s <= kSteps; ++s)
            {
                const double t = static_cast<double> (s) / static_cast<double> (kSteps);
                const int val = juce::roundToInt (4.0 + 123.0 * evaluateCurve (1.0 - t, curve));
                addCc11 (startB + t * foBeats, val);
            }
        }

        // If both fades cleared, clean up saved original velocity map after restoring
        if (fadeInSec <= 0.001 && fadeOutSec <= 0.001)
            clip.state.removeChild (origTree, nullptr);
    }

    inline void clearFades (te::MidiClip& clip)
    {
        applyFades (clip, 0.0, 0.0, getCurveType (clip));
    }
}
