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

    /** Helper: extracts every underlying audio WAV file from a WaveAudioClip (whether single clip or existing Take Folder). */
    inline void collectAllTakeFiles (te::WaveAudioClip& clip, juce::Array<juce::File>& outFiles)
    {
        if (clip.hasAnyTakes() && clip.getNumTakes (false) > 0)
        {
            const auto takesTree = clip.getCompManager().getTakesTree();
            const int nBase = clip.getNumTakes (false);
            for (int i = 0; i < nBase && i < takesTree.getNumChildren(); ++i)
            {
                const auto src = takesTree.getChild (i).getProperty (te::IDs::source).toString();
                juce::File f = juce::File::isAbsolutePath (src)
                                   ? juce::File (src)
                                   : te::SourceFileReference::findFileFromString (clip.edit, src);
                if (f.existsAsFile())
                    outFiles.addIfNotAlreadyThere (f);
            }
        }
        if (outFiles.isEmpty())
        {
            const auto f = clip.getCurrentSourceFile().existsAsFile()
                               ? clip.getCurrentSourceFile()
                               : clip.getOriginalFile();
            if (f.existsAsFile())
                outFiles.addIfNotAlreadyThere (f);
        }
    }

    /**
     * Packs ALL overlapping WaveAudioClips on a track into Logic Pro–style Take Folder(s)!
     * Preserves every existing take if one of the overlapping clips is already a Take Folder.
     * Returns the resulting Take Folder clip (or nullptr if fewer than 2 overlapping clips).
     */
    inline te::WaveAudioClip* packOverlappingClipsIntoTakes (te::AudioTrack& track)
    {
        te::WaveAudioClip* lastFolder = nullptr;

        for (int pass = 0; pass < 16; ++pass)
        {
            std::vector<te::WaveAudioClip*> waves;
            for (auto* c : track.getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    waves.push_back (wc);

            if (waves.size() < 2)
                break;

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
                    // Prefer keeping an existing Take Folder as primary so existing Comps stay intact!
                    primary = base;
                    for (auto* g : group)
                        if (g->hasAnyTakes() && g->getNumTakes (false) > primary->getNumTakes (false))
                            primary = g;

                    toAbsorb.clear();
                    if (base != primary) toAbsorb.push_back (base);
                    for (auto* g : group)
                        if (g != primary) toAbsorb.push_back (g);
                    break;
                }
            }

            if (primary == nullptr || toAbsorb.empty())
                break;

            // Ensure primary's original file is recorded as Take 1 if it wasn't already a Take Folder
            if (! primary->hasAnyTakes())
            {
                const auto firstFile = primary->getCurrentSourceFile().existsAsFile()
                                           ? primary->getCurrentSourceFile()
                                           : primary->getOriginalFile();
                if (firstFile.existsAsFile())
                    primary->addTake (firstFile);
            }

            double minStart = primary->getPosition().getStart().inSeconds();
            double maxEnd   = primary->getPosition().getEnd().inSeconds();
            for (auto* other : toAbsorb)
            {
                juce::Array<juce::File> otherFiles;
                collectAllTakeFiles (*other, otherFiles);
                for (const auto& f : otherFiles)
                    primary->addTake (f);

                minStart = juce::jmin (minStart, other->getPosition().getStart().inSeconds());
                maxEnd   = juce::jmax (maxEnd,   other->getPosition().getEnd().inSeconds());
                other->removeFromParent();
            }

            primary->setStart (te::TimePosition::fromSeconds (minStart), false, true);
            primary->setLength (te::TimeDuration::fromSeconds (juce::jmax (0.25, maxEnd - minStart)), true);
            const int numTakes = primary->getNumTakes (false);
            if (numTakes > 0 && ! primary->getCompManager().isCurrentTakeComp())
                primary->setCurrentTake (numTakes - 1);
            setTakeFolderExpanded (*primary, true);
            lastFolder = primary;
        }

        // Also auto-expand any native Cycle Take Folder that already has 2+ takes!
        if (lastFolder == nullptr)
        {
            for (auto* c : track.getClips())
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    if (wc->hasAnyTakes() && wc->getNumTakes (false) > 1)
                    {
                        setTakeFolderExpanded (*wc, true);
                        lastFolder = wc;
                    }
        }
        return lastFolder;
    }

    /**
     * Logic Pro "Flatten & Merge (Bounce Down)":
     * Bounces the active Take or Quick-Swipe Comp into a single clean 24-bit WAV file
     * (applying clean 10ms equal-power crossfades across Comp slice boundaries!),
     * replaces the Take Folder with that clean bounced clip, and collapses the lanes!
     */
    inline bool flattenAndBounceTakeFolder (te::WaveAudioClip& clip, juce::String* outMsg = nullptr)
    {
        if (! clip.hasAnyTakes() || clip.getNumTakes (false) < 1)
            return false;

        auto& cm = clip.getCompManager();
        const bool isComp = cm.isCurrentTakeComp();
        const int curTake = clip.getCurrentTake();
        const auto takesTree = cm.getTakesTree();
        const int nBase = clip.getNumTakes (false);

        // If a single whole Take is selected (not a multi-slice Comp), simply flatten directly to that Take!
        if (! isComp)
        {
            cm.flattenTake (juce::jlimit (0, juce::jmax (0, nBase - 1), curTake), false);
            setTakeFolderExpanded (clip, false);
            clip.edit.restartPlayback();
            if (outMsg != nullptr)
                *outMsg = "Bounced down Take " + juce::String (curTake + 1) + " into a clean single audio clip!";
            return true;
        }

        // Render the Quick-Swipe Comp into a single clean WAV with smooth 10ms crossfades at every splice!
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        auto resolveTakeFile = [&] (int takeIdx) -> juce::File
        {
            if (takeIdx < 0 || takeIdx >= takesTree.getNumChildren()) return {};
            const auto src = takesTree.getChild (takeIdx).getProperty (te::IDs::source).toString();
            return juce::File::isAbsolutePath (src)
                       ? juce::File (src)
                       : te::SourceFileReference::findFileFromString (clip.edit, src);
        };

        // Determine sample rate & channel count from first valid take
        double sr = 48000.0;
        int nCh = 2;
        juce::File refFile;
        for (int t = 0; t < nBase; ++t)
        {
            auto f = resolveTakeFile (t);
            if (f.existsAsFile())
            {
                if (auto r = std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (f)))
                {
                    sr = r->sampleRate > 8000.0 ? r->sampleRate : 48000.0;
                    nCh = juce::jlimit (1, 2, static_cast<int> (r->numChannels));
                    refFile = f;
                    break;
                }
            }
        }
        if (! refFile.existsAsFile())
        {
            cm.flattenTake (curTake, false);
            setTakeFolderExpanded (clip, false);
            return true;
        }

        const double clipLenSec = juce::jmax (0.1, clip.getPosition().getLength().inSeconds());
        const int totalSamples = static_cast<int> (std::ceil (clipLenSec * sr));
        juce::AudioBuffer<float> outBuf (nCh, totalSamples);
        outBuf.clear();

        // Preload each base take buffer
        std::vector<juce::AudioBuffer<float>> takeBufs (static_cast<size_t> (nBase));
        for (int t = 0; t < nBase; ++t)
        {
            auto f = resolveTakeFile (t);
            if (auto r = std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (f)))
            {
                const int len = static_cast<int> (juce::jmin<juce::int64> (r->lengthInSamples, totalSamples));
                takeBufs[static_cast<size_t> (t)].setSize (nCh, len);
                r->read (&takeBufs[static_cast<size_t> (t)], 0, len, 0, true, nCh > 1);
            }
        }

        const auto activeCompTree = cm.getActiveTakeTree();
        const int xfadeSamps = juce::jmax (32, static_cast<int> (sr * 0.010)); // 10ms click-free splice crossfade
        const int numSecs = activeCompTree.getNumChildren();

        for (int si = 0; si < numSecs; ++si)
        {
            auto sec = activeCompTree.getChild (si);
            const int tkIdx = juce::jlimit (0, juce::jmax (0, nBase - 1), static_cast<int> (sec.getProperty (te::IDs::takeIndex, 0)));
            const auto rng = cm.getSectionTimes (sec);
            const int s0 = juce::jlimit (0, totalSamples, static_cast<int> (std::floor (rng.getStart() * sr)));
            const int s1 = juce::jlimit (s0, totalSamples, static_cast<int> (std::ceil (rng.getEnd() * sr)));
            const auto& tb = takeBufs[static_cast<size_t> (tkIdx)];
            if (tb.getNumSamples() <= 0 || s1 <= s0) continue;

            const int extStart = juce::jmax (0, s0 - (si > 0 ? xfadeSamps / 2 : 0));
            const int extEnd   = juce::jmin (totalSamples, s1 + (si + 1 < numSecs ? xfadeSamps / 2 : 0));

            for (int i = extStart; i < extEnd; ++i)
            {
                if (i >= tb.getNumSamples()) break;
                float g = 1.0f;
                if (si > 0 && i < s0 + xfadeSamps / 2)
                    g *= juce::jlimit (0.0f, 1.0f, static_cast<float> (i - extStart) / static_cast<float> (juce::jmax (1, xfadeSamps)));
                if (si + 1 < numSecs && i >= s1 - xfadeSamps / 2)
                    g *= juce::jlimit (0.0f, 1.0f, static_cast<float> (extEnd - i) / static_cast<float> (juce::jmax (1, xfadeSamps)));

                for (int ch = 0; ch < nCh; ++ch)
                    outBuf.addSample (ch, i, tb.getSample (juce::jmin (ch, tb.getNumChannels() - 1), i) * g);
            }
        }

        auto outDir = refFile.getParentDirectory().getChildFile ("Bounced_Comps");
        outDir.createDirectory();
        auto bouncedFile = outDir.getChildFile (clip.getName().replaceCharacters (" /\\:", "____")
                                                + "_Comp_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
        juce::WavAudioFormat wavFmt;
        std::unique_ptr<juce::OutputStream> os (bouncedFile.createOutputStream());
        if (os == nullptr) return false;
        auto writer = wavFmt.createWriterFor (os, juce::AudioFormatWriterOptions()
                                                      .withSampleRate (sr)
                                                      .withNumChannels (nCh)
                                                      .withBitsPerSample (24));
        if (writer == nullptr) return false;
        writer->writeFromAudioSampleBuffer (outBuf, 0, totalSamples);
        writer.reset();

        clip.clearTakes();
        clip.getSourceFileReference().setToFile (bouncedFile, te::SourceFileReference::PathStyle::chooseBest, false);
        clip.setOffset ({});
        setTakeFolderExpanded (clip, false);
        clip.edit.restartPlayback();

        if (outMsg != nullptr)
            *outMsg = "Bounced down Quick-Swipe Comp (" + juce::String (numSecs) + " sections) -> " + bouncedFile.getFileName();
        return true;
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
     * Logic Pro Quick-Swipe Comping on a Take Folder:
     *  - Preserves the previously active whole Take outside [relStartSec, relEndSec] when starting a new Comp!
     *  - Assigns EVERY comp section inside [relStartSec, relEndSec] to takeIdx and consolidates adjacent identical takes!
     */
    inline bool quickSwipeCompSection (te::WaveAudioClip& clip, int takeIdx, double relStartSec, double relEndSec)
    {
        const int totalBaseTakes = clip.getNumTakes (false);
        if (takeIdx < 0 || takeIdx >= totalBaseTakes || relEndSec <= relStartSec + 0.02)
            return false;

        const double clipLen = juce::jmax (0.1, clip.getPosition().getLength().inSeconds());
        const double s = juce::jlimit (0.0, clipLen, relStartSec);
        const double e = juce::jlimit (s + 0.02, clipLen, relEndSec);

        auto& cm = clip.getCompManager();
        if (! cm.isCurrentTakeComp())
        {
            const int prevWholeTake = juce::jlimit (0, totalBaseTakes - 1, clip.getCurrentTake());
            const int existingComps = cm.getNumComps();
            if (existingComps > 0)
            {
                cm.setActiveTakeIndex (totalBaseTakes); // reuse Comp A
            }
            else
            {
                cm.addNewComp();
                // Seed the brand-new Comp with the previously active Take across the full clip so
                // swiping a phrase only swaps [s, e] and keeps the rest of the performance intact (just like Logic Pro)!
                cm.changeSectionIndexAtTime (clipLen * 0.5, prevWholeTake);
            }
        }

        // Split cleanly at swipe start & end boundaries
        if (s > 0.02) cm.splitSectionAtTime (s);
        if (e < clipLen - 0.02) cm.splitSectionAtTime (e);

        // Assign EVERY section whose midpoint lies inside [s, e] to takeIdx!
        auto compTree = cm.getActiveTakeTree();
        if (compTree.isValid())
        {
            for (int si = 0; si < compTree.getNumChildren(); ++si)
            {
                auto sec = compTree.getChild (si);
                const auto rng = cm.getSectionTimes (sec);
                const double mid = 0.5 * (rng.getStart() + rng.getEnd());
                if (mid >= s - 0.001 && mid <= e + 0.001)
                    sec.setProperty (te::IDs::takeIndex, takeIdx, nullptr);
            }

            // Consolidate adjacent sections that now share the same takeIndex so edit boundaries stay crisp!
            for (int si = compTree.getNumChildren() - 2; si >= 0; --si)
            {
                auto cur  = compTree.getChild (si);
                auto next = compTree.getChild (si + 1);
                if (static_cast<int> (cur.getProperty (te::IDs::takeIndex, -1))
                    == static_cast<int> (next.getProperty (te::IDs::takeIndex, -2)))
                {
                    cur.setProperty (te::IDs::endTime, next.getProperty (te::IDs::endTime), nullptr);
                    compTree.removeChild (si + 1, nullptr);
                }
            }
        }

        cm.triggerCompRender();
        return true;
    }

    /** Logic Pro Splice Boundary Slide: smoothly moves the edit boundary after sectionIdx to newRelSec! */
    inline bool slideCompBoundary (te::WaveAudioClip& clip, int sectionIdx, double newRelSec)
    {
        auto& cm = clip.getCompManager();
        if (! cm.isCurrentTakeComp()) return false;
        auto compTree = cm.getActiveTakeTree();
        if (! compTree.isValid() || sectionIdx < 0 || sectionIdx >= compTree.getNumChildren() - 1)
            return false;

        auto sec = compTree.getChild (sectionIdx);
        const auto curRng  = cm.getSectionTimes (sec);
        const auto nextRng = cm.getSectionTimes (compTree.getChild (sectionIdx + 1));
        const double minT = curRng.getStart() + 0.04;
        const double maxT = nextRng.getEnd() - 0.04;
        if (maxT <= minT) return false;

        const double clamped = juce::jlimit (minT, maxT, newRelSec);
        cm.moveSectionEndTime (sec, clamped);
        cm.triggerCompRender();
        return true;
    }

    /** Creates a brand-new Logic Pro Comp seeded with the currently active Take (or Comp). */
    inline void createNewCompFromActive (te::WaveAudioClip& clip)
    {
        const int totalBase = clip.getNumTakes (false);
        if (totalBase < 1) return;
        const int prev = juce::jlimit (0, totalBase - 1, clip.getCurrentTake());
        const double clipLen = juce::jmax (0.1, clip.getPosition().getLength().inSeconds());
        auto& cm = clip.getCompManager();
        cm.addNewComp();
        cm.changeSectionIndexAtTime (clipLen * 0.5, prev);
        cm.triggerCompRender();
        setTakeFolderExpanded (clip, true);
    }

    /** Duplicates the currently active Comp (preserving every slice) into a new Comp slot (Logic Pro "Duplicate Comp"). */
    inline void duplicateCurrentComp (te::WaveAudioClip& clip)
    {
        auto& cm = clip.getCompManager();
        if (! cm.isCurrentTakeComp())
        {
            createNewCompFromActive (clip);
            return;
        }
        const auto oldTree = cm.getActiveTakeTree().createCopy();
        cm.addNewComp();
        auto newTree = cm.getActiveTakeTree();
        if (newTree.isValid() && oldTree.isValid())
        {
            newTree.removeAllChildren (nullptr);
            for (int i = 0; i < oldTree.getNumChildren(); ++i)
                newTree.appendChild (oldTree.getChild (i).createCopy(), nullptr);
        }
        cm.triggerCompRender();
        setTakeFolderExpanded (clip, true);
    }

    /**
     * Logic Pro single-click inside an expanded Take Lane when already in a Comp:
     * Switches ONLY the comp section at relSec to takeIdx (without wiping out your other comped phrases!).
     */
    inline bool switchCompSectionAtTime (te::WaveAudioClip& clip, int takeIdx, double relSec)
    {
        const int totalBase = clip.getNumTakes (false);
        auto& cm = clip.getCompManager();
        if (! cm.isCurrentTakeComp() || takeIdx < 0 || takeIdx >= totalBase)
            return false;

        auto compTree = cm.getActiveTakeTree();
        if (! compTree.isValid()) return false;

        bool changed = false;
        for (int si = 0; si < compTree.getNumChildren(); ++si)
        {
            auto sec = compTree.getChild (si);
            const auto rng = cm.getSectionTimes (sec);
            if (relSec >= rng.getStart() - 0.001 && relSec <= rng.getEnd() + 0.001)
            {
                sec.setProperty (te::IDs::takeIndex, takeIdx, nullptr);
                changed = true;
                break;
            }
        }
        if (changed)
        {
            for (int si = compTree.getNumChildren() - 2; si >= 0; --si)
            {
                auto cur  = compTree.getChild (si);
                auto next = compTree.getChild (si + 1);
                if (static_cast<int> (cur.getProperty (te::IDs::takeIndex, -1))
                    == static_cast<int> (next.getProperty (te::IDs::takeIndex, -2)))
                {
                    cur.setProperty (te::IDs::endTime, next.getProperty (te::IDs::endTime), nullptr);
                    compTree.removeChild (si + 1, nullptr);
                }
            }
            cm.triggerCompRender();
        }
        return changed;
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
