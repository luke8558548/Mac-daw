#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"
#include "TrackSends.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

namespace te = tracktion;

//==============================================================================
// 1. Pre-Insert Channel Input Gain Trim (-24..+24 dB) & Phase Invert (Ø) Plugin
//==============================================================================
class ProsodyChannelTrimPlugin : public te::Plugin
{
public:
    static const char* xmlTypeName;

    ProsodyChannelTrimPlugin (te::PluginCreationInfo info) : te::Plugin (info)
    {
        trimDb.referTo      (state, "trimDb",      nullptr, 0.0f);
        phaseInvert.referTo (state, "phaseInvert", nullptr, false);
    }

    ~ProsodyChannelTrimPlugin() override { notifyListenersOfDeletion(); }

    static const char* getPluginName()                { return "Prosody Input Trim"; }
    juce::String getName() const override             { return getPluginName(); }
    juce::String getPluginType() override             { return xmlTypeName; }
    juce::String getSelectableDescription() override  { return getPluginName(); }
    BusLayout getBusses() const override              { return {}; }
    bool takesMidiInput() override                    { return false; }
    bool takesAudioInput() override                   { return true; }
    bool isSynth() override                           { return false; }
    bool producesAudioWhenNoAudioInput() override     { return false; }
    double getTailLength() const override             { return 0.0; }

    void initialise (const te::PluginInitialisationInfo&) override
    {
        smoothedGain = targetLinearGain();
    }
    void deinitialise() override {}
    void restorePluginStateFromValueTree (const juce::ValueTree&) override {}

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
            return;

        const float target = targetLinearGain();
        if (std::abs (target - 1.0f) < 1.0e-5f && std::abs (smoothedGain - 1.0f) < 1.0e-5f)
            return;

        const int numCh = fc.destBuffer->getNumChannels();
        if (std::abs (target - smoothedGain) < 1.0e-5f)
        {
            smoothedGain = target;
            for (int ch = 0; ch < numCh; ++ch)
                fc.destBuffer->applyGain (ch, fc.bufferStartSample, fc.bufferNumSamples, target);
        }
        else
        {
            const float step = (target - smoothedGain) / static_cast<float> (fc.bufferNumSamples);
            for (int ch = 0; ch < numCh; ++ch)
            {
                auto* ptr = fc.destBuffer->getWritePointer (ch, fc.bufferStartSample);
                float g = smoothedGain;
                for (int s = 0; s < fc.bufferNumSamples; ++s)
                {
                    g += step;
                    ptr[s] *= g;
                }
            }
            smoothedGain = target;
        }
    }

    juce::CachedValue<float> trimDb;
    juce::CachedValue<bool>  phaseInvert;

private:
    float targetLinearGain() const noexcept
    {
        const float db = juce::jlimit (-24.0f, 24.0f, trimDb.get());
        const float lin = juce::Decibels::decibelsToGain (db);
        return phaseInvert.get() ? -lin : lin;
    }

    float smoothedGain = 1.0f;
};

inline const char* ProsodyChannelTrimPlugin::xmlTypeName = "ProsodyChannelTrimPlugin";

//==============================================================================
// 2. Master Control Room Plugin (MONO Check + DIM -20 dB Monitor Attenuation)
//==============================================================================
class ProsodyControlRoomPlugin : public te::Plugin
{
public:
    static const char* xmlTypeName;

    ProsodyControlRoomPlugin (te::PluginCreationInfo info) : te::Plugin (info)
    {
        monoSum.referTo (state, "monoSum", nullptr, false);
        dimOn.referTo   (state, "dimOn",   nullptr, false);
    }

    ~ProsodyControlRoomPlugin() override { notifyListenersOfDeletion(); }

    static const char* getPluginName()                { return "Prosody Control Room"; }
    juce::String getName() const override             { return getPluginName(); }
    juce::String getPluginType() override             { return xmlTypeName; }
    juce::String getSelectableDescription() override  { return getPluginName(); }
    BusLayout getBusses() const override              { return {}; }
    bool takesMidiInput() override                    { return false; }
    bool takesAudioInput() override                   { return true; }
    bool isSynth() override                           { return false; }
    bool producesAudioWhenNoAudioInput() override     { return false; }
    double getTailLength() const override             { return 0.0; }

    void initialise (const te::PluginInitialisationInfo&) override
    {
        smoothedDimGain = dimOn.get() ? 0.1f : 1.0f;
    }
    void deinitialise() override {}
    void restorePluginStateFromValueTree (const juce::ValueTree&) override {}

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
            return;

        const int numCh = fc.destBuffer->getNumChannels();
        if (monoSum.get() && numCh >= 2)
        {
            auto* l = fc.destBuffer->getWritePointer (0, fc.bufferStartSample);
            auto* r = fc.destBuffer->getWritePointer (1, fc.bufferStartSample);
            for (int s = 0; s < fc.bufferNumSamples; ++s)
            {
                const float m = 0.5f * (l[s] + r[s]);
                l[s] = m;
                r[s] = m;
            }
        }

        const float targetGain = dimOn.get() ? 0.1f : 1.0f; // -20.0 dB exact
        if (std::abs (targetGain - smoothedDimGain) < 1.0e-5f)
        {
            smoothedDimGain = targetGain;
            if (targetGain < 0.999f)
                for (int ch = 0; ch < numCh; ++ch)
                    fc.destBuffer->applyGain (ch, fc.bufferStartSample, fc.bufferNumSamples, targetGain);
        }
        else
        {
            const float step = (targetGain - smoothedDimGain) / static_cast<float> (fc.bufferNumSamples);
            for (int ch = 0; ch < numCh; ++ch)
            {
                auto* ptr = fc.destBuffer->getWritePointer (ch, fc.bufferStartSample);
                float g = smoothedDimGain;
                for (int s = 0; s < fc.bufferNumSamples; ++s)
                {
                    g += step;
                    ptr[s] *= g;
                }
            }
            smoothedDimGain = targetGain;
        }
    }

    juce::CachedValue<bool> monoSum;
    juce::CachedValue<bool> dimOn;

private:
    float smoothedDimGain = 1.0f;
};

inline const char* ProsodyControlRoomPlugin::xmlTypeName = "ProsodyControlRoomPlugin";

//==============================================================================
// Helpers for Channel Trim / Phase Invert & Master Control Room
//==============================================================================
namespace ProsodyProStudio
{
    inline void registerBuiltInPlugins (te::Engine& engine)
    {
        engine.getPluginManager().createBuiltInType<ProsodyChannelTrimPlugin>();
        engine.getPluginManager().createBuiltInType<ProsodyControlRoomPlugin>();
    }

    // --- Channel Input Trim & Phase Invert (Ø) ---
    inline ProsodyChannelTrimPlugin* findTrimPlugin (const te::AudioTrack& track)
    {
        return track.pluginList.findFirstPluginOfType<ProsodyChannelTrimPlugin>();
    }

    inline ProsodyChannelTrimPlugin* ensureTrimPlugin (te::Edit& edit, te::AudioTrack& track)
    {
        if (auto* existing = findTrimPlugin (track))
            return existing;
        if (auto p = edit.getPluginCache().createNewPlugin (ProsodyChannelTrimPlugin::xmlTypeName, {}))
        {
            // Insert at slot 0 (pre-EQ / pre-FX / pre-fader, just like a console preamp trim!)
            track.pluginList.insertPlugin (p, 0, nullptr);
            return dynamic_cast<ProsodyChannelTrimPlugin*> (p.get());
        }
        return nullptr;
    }

    inline float getTrimDb (const te::AudioTrack& track)
    {
        if (auto* tp = findTrimPlugin (track))
            return juce::jlimit (-24.0f, 24.0f, tp->trimDb.get());
        return static_cast<float> (track.state.getProperty ("inputTrimDb", 0.0));
    }

    inline bool isPhaseInverted (const te::AudioTrack& track)
    {
        if (auto* tp = findTrimPlugin (track))
            return tp->phaseInvert.get();
        return static_cast<bool> (track.state.getProperty ("phaseInvert", false));
    }

    inline void setTrimDb (te::Edit& edit, te::AudioTrack& track, float db)
    {
        const float clamped = juce::jlimit (-24.0f, 24.0f, db);
        track.state.setProperty ("inputTrimDb", clamped, nullptr);
        if (auto* tp = ensureTrimPlugin (edit, track))
            tp->trimDb = clamped;
    }

    inline void setPhaseInverted (te::Edit& edit, te::AudioTrack& track, bool inverted)
    {
        track.state.setProperty ("phaseInvert", inverted, nullptr);
        if (auto* tp = ensureTrimPlugin (edit, track))
            tp->phaseInvert = inverted;
    }

    // --- Master Control Room (MONO / DIM -20 dB) ---
    /** Ensures a post-fader Stereo LevelMeterPlugin is always present on the Master Bus so Stereo Out meters stay live! */
    inline te::LevelMeterPlugin* ensureMasterLevelMeter (te::Edit& edit)
    {
        if (auto* existing = edit.getMasterPluginList().findFirstPluginOfType<te::LevelMeterPlugin>())
            return existing;

        if (auto p = edit.getPluginCache().createNewPlugin (te::LevelMeterPlugin::xmlTypeName, {}))
        {
            edit.getMasterPluginList().insertPlugin (p, edit.getMasterPluginList().size(), nullptr);
            return dynamic_cast<te::LevelMeterPlugin*> (p.get());
        }
        return nullptr;
    }

    inline ProsodyControlRoomPlugin* findControlRoom (te::Edit& edit)
    {
        return edit.getMasterPluginList().findFirstPluginOfType<ProsodyControlRoomPlugin>();
    }

    inline ProsodyControlRoomPlugin* ensureControlRoom (te::Edit& edit)
    {
        if (auto* existing = findControlRoom (edit))
            return existing;
        if (auto p = edit.getPluginCache().createNewPlugin (ProsodyControlRoomPlugin::xmlTypeName, {}))
        {
            // Place at the very end of the Master chain (after Stereo Out fader & mastering FX)
            edit.getMasterPluginList().insertPlugin (p, edit.getMasterPluginList().size(), nullptr);
            return dynamic_cast<ProsodyControlRoomPlugin*> (p.get());
        }
        return nullptr;
    }

    inline bool isMasterMono (te::Edit& edit)
    {
        if (auto* cr = findControlRoom (edit))
            return cr->monoSum.get();
        return false;
    }

    inline bool isMasterDim (te::Edit& edit)
    {
        if (auto* cr = findControlRoom (edit))
            return cr->dimOn.get();
        return false;
    }

    inline void setMasterMono (te::Edit& edit, bool mono)
    {
        if (auto* cr = ensureControlRoom (edit))
            cr->monoSum = mono;
    }

    inline void setMasterDim (te::Edit& edit, bool dim)
    {
        if (auto* cr = ensureControlRoom (edit))
            cr->dimOn = dim;
    }

    //==========================================================================
    // 3. MIDI Chase (Trigger sustained notes when starting playback mid-note)
    //==========================================================================
    inline int chaseMidiNotesAtPosition (te::Edit& edit, double playheadSec)
    {
        int chasedCount = 0;
        const auto pos = te::TimePosition::fromSeconds (juce::jmax (0.0, playheadSec));
        const double curBeat = edit.tempoSequence.toBeats (pos).inBeats();
        auto tracks = TrackSendsState::getMusicalTracks (edit);

        for (auto* tr : tracks)
        {
            if (tr == nullptr || tr->isMuted (false))
                continue;

            bool hasMidi = false;
            for (auto* c : tr->getClips())
            {
                auto* mc = dynamic_cast<te::MidiClip*> (c);
                if (mc == nullptr) continue;

                const double clipStartSec = mc->getPosition().getStart().inSeconds();
                const double clipEndSec   = mc->getPosition().getEnd().inSeconds();
                if (playheadSec <= clipStartSec + 0.005 || playheadSec >= clipEndSec - 0.005)
                    continue;

                const double clipStartBeat = edit.tempoSequence.toBeats (mc->getPosition().getStart()).inBeats();
                const double localBeat = curBeat - clipStartBeat;
                const int midiCh = juce::jlimit (1, 16, mc->getMidiChannel().getChannelNumber());

                for (auto* n : mc->getSequence().getNotes())
                {
                    const double ns = n->getStartBeat().inBeats();
                    const double ne = ns + n->getLengthBeats().inBeats();
                    // Only chase notes that started BEFORE playhead and are STILL held past playhead
                    if (ns < localBeat - 0.01 && ne > localBeat + 0.05)
                    {
                        const int pitch = juce::jlimit (0, 127, n->getNoteNumber());
                        const juce::uint8 vel = static_cast<juce::uint8> (juce::jlimit (1, 127, n->getVelocity()));
                        tr->injectLiveMidiMessage (juce::MidiMessage::noteOn (midiCh, pitch, vel),
                                                   te::MPESourceID{});
                        hasMidi = true;
                        ++chasedCount;
                    }
                }
            }
            (void) hasMidi;
        }
        return chasedCount;
    }

    //==========================================================================
    // 4. Tab-to-Transient & Non-Destructive Clip Peak Normalize (-1.0 dB)
    //==========================================================================
    inline double findNextTransientOnTrack (te::AudioTrack& track, double currentSec, bool backwards)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        struct Candidate { te::WaveAudioClip* clip; double startSec; double endSec; };
        std::vector<Candidate> clips;
        for (auto* c : track.getClips())
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                clips.push_back ({ wc, wc->getPosition().getStart().inSeconds(), wc->getPosition().getEnd().inSeconds() });

        std::sort (clips.begin(), clips.end(), [] (const Candidate& a, const Candidate& b) { return a.startSec < b.startSec; });
        if (backwards)
            std::reverse (clips.begin(), clips.end());

        constexpr double kEps = 0.025; // 25 ms guard so repeated Tab advances cleanly

        for (const auto& cand : clips)
        {
            if (! backwards && cand.endSec <= currentSec + kEps) continue;
            if (backwards && cand.startSec >= currentSec - kEps) continue;

            const auto file = cand.clip->getCurrentSourceFile().existsAsFile()
                                ? cand.clip->getCurrentSourceFile()
                                : cand.clip->getOriginalFile();
            if (! file.existsAsFile()) continue;

            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
            if (reader == nullptr || reader->sampleRate <= 0.0) continue;

            const double sr = reader->sampleRate;
            const double offsetSec = cand.clip->getPosition().getOffset().inSeconds();
            const int hopSamples = juce::jmax (64, static_cast<int> (sr * 0.010)); // 10 ms analysis window
            const juce::int64 totalFrames = reader->lengthInSamples;

            // Compute start/end sample range inside source file
            const double clipDur = cand.endSec - cand.startSec;
            const juce::int64 sStart = juce::jlimit<juce::int64> (0, totalFrames, static_cast<juce::int64> (offsetSec * sr));
            const juce::int64 sEnd   = juce::jlimit<juce::int64> (sStart, totalFrames, static_cast<juce::int64> ((offsetSec + clipDur) * sr));
            if (sEnd - sStart < hopSamples * 2) continue;

            // Scan RMS envelope in 10ms hops (capped to 60s window around playhead for instant UI response)
            const double searchFromLocal = backwards
                ? juce::jmax (0.0, juce::jmin (clipDur, currentSec - cand.startSec - kEps) - 30.0)
                : juce::jmax (0.0, currentSec - cand.startSec + kEps);
            const double searchToLocal = backwards
                ? juce::jmin (clipDur, currentSec - cand.startSec - kEps)
                : juce::jmin (clipDur, searchFromLocal + 30.0);

            if (searchToLocal <= searchFromLocal + 0.01) continue;

            const juce::int64 readStart = juce::jlimit<juce::int64> (sStart, sEnd, sStart + static_cast<juce::int64> (searchFromLocal * sr));
            const juce::int64 readEnd   = juce::jlimit<juce::int64> (readStart, sEnd, sStart + static_cast<juce::int64> (searchToLocal * sr));
            const int numSamples = static_cast<int> (juce::jmin<juce::int64> (readEnd - readStart, static_cast<juce::int64> (sr * 30.0)));
            if (numSamples < hopSamples * 2) continue;

            juce::AudioBuffer<float> buf (1, numSamples);
            reader->read (&buf, 0, numSamples, readStart, true, false);
            const float* data = buf.getReadPointer (0);

            const int numHops = numSamples / hopSamples;
            std::vector<float> rms (static_cast<size_t> (numHops), 0.0f);
            float maxRms = 1.0e-5f;
            for (int h = 0; h < numHops; ++h)
            {
                float sumSq = 0.0f;
                const int base = h * hopSamples;
                for (int s = 0; s < hopSamples; ++s)
                    sumSq += data[base + s] * data[base + s];
                rms[static_cast<size_t> (h)] = std::sqrt (sumSq / static_cast<float> (hopSamples));
                maxRms = juce::jmax (maxRms, rms[static_cast<size_t> (h)]);
            }

            const float floorThresh = juce::jmax (0.015f, maxRms * 0.14f);
            if (! backwards)
            {
                for (int h = 1; h < numHops; ++h)
                {
                    const float prev = rms[static_cast<size_t> (h - 1)];
                    const float cur  = rms[static_cast<size_t> (h)];
                    if (cur >= floorThresh && (cur - prev) > juce::jmax (0.012f, prev * 0.85f))
                    {
                        const double hitSec = cand.startSec + searchFromLocal + (static_cast<double> (h * hopSamples) / sr);
                        if (hitSec > currentSec + kEps)
                            return hitSec;
                    }
                }
            }
            else
            {
                for (int h = numHops - 1; h >= 1; --h)
                {
                    const float prev = rms[static_cast<size_t> (h - 1)];
                    const float cur  = rms[static_cast<size_t> (h)];
                    if (cur >= floorThresh && (cur - prev) > juce::jmax (0.012f, prev * 0.85f))
                    {
                        const double hitSec = cand.startSec + searchFromLocal + (static_cast<double> (h * hopSamples) / sr);
                        if (hitSec < currentSec - kEps)
                            return hitSec;
                    }
                }
            }
        }
        return -1.0;
    }

    /** Non-destructively normalizes a WaveAudioClip's clip gain so its peak hits targetPeakDb (default -1.0 dB). */
    inline bool normalizeAudioClipPeak (te::WaveAudioClip& clip, float targetPeakDb, juce::String& outMsg)
    {
        const auto file = clip.getCurrentSourceFile().existsAsFile()
                            ? clip.getCurrentSourceFile()
                            : clip.getOriginalFile();
        if (! file.existsAsFile())
        {
            outMsg = "Clip source audio file not found.";
            return false;
        }

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples <= 0)
        {
            outMsg = "Could not read audio file for normalization.";
            return false;
        }

        const double sr = reader->sampleRate > 0.0 ? reader->sampleRate : 48000.0;
        const juce::int64 sStart = juce::jlimit<juce::int64> (0, reader->lengthInSamples,
            static_cast<juce::int64> (clip.getPosition().getOffset().inSeconds() * sr));
        const juce::int64 sLen = juce::jlimit<juce::int64> (0, reader->lengthInSamples - sStart,
            static_cast<juce::int64> (clip.getPosition().getLength().inSeconds() * sr));
        if (sLen <= 0)
        {
            outMsg = "Clip has zero audio length.";
            return false;
        }

        float maxPeak = 0.0f;
        const int chunk = 65536;
        juce::AudioBuffer<float> buf (static_cast<int> (juce::jmin<unsigned int> (2u, reader->numChannels)), chunk);
        for (juce::int64 pos = 0; pos < sLen; pos += chunk)
        {
            const int n = static_cast<int> (juce::jmin<juce::int64> (chunk, sLen - pos));
            reader->read (&buf, 0, n, sStart + pos, true, reader->numChannels > 1);
            for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                maxPeak = juce::jmax (maxPeak, buf.getMagnitude (ch, 0, n));
        }

        if (maxPeak < 1.0e-5f)
        {
            outMsg = "Clip is silent — skipped normalize.";
            return false;
        }

        const float curPeakDb = juce::Decibels::gainToDecibels (maxPeak);
        const float neededGainDb = juce::jlimit (-24.0f, 24.0f, targetPeakDb - curPeakDb);
        clip.setGainDB (neededGainDb);
        outMsg = "Normalized '" + clip.getName() + "' to " + juce::String (targetPeakDb, 1)
               + " dB peak (Clip Gain " + (neededGainDb >= 0.0f ? "+" : "") + juce::String (neededGainDb, 1) + " dB)";
        return true;
    }

    //==========================================================================
    // 5. Dedicated Artist Cue / Headphone Mix Setup (Pre-Fader Bus)
    //==========================================================================
    inline juce::String setupArtistCueMix (te::Edit& edit)
    {
        // Use Bus 3 (index 2, "Artist Cue") as a dedicated Pre-Fader Headphone Cue Bus
        constexpr int kCueBusIdx = 2;
        auto* cueBus = TrackSendsState::ensureAuxBusTrack (edit, kCueBusIdx);
        if (cueBus == nullptr)
            return "Could not create Artist Cue bus.";

        cueBus->setName ("Artist Cue");
        cueBus->state.setProperty ("trackIcon", "podcast", nullptr);

        int wired = 0;
        for (auto* tr : TrackSendsState::getMusicalTracks (edit))
        {
            if (tr == nullptr) continue;
            auto st = TrackSendsState::loadFromTrack (*tr);
            // Wire send slot 2 (index 2 -> Bus 3) as Pre-Fader at -6.0 dB so headphone mix is independent of faders!
            st.slots[2].busIndex = kCueBusIdx;
            st.slots[2].enabled  = true;
            st.slots[2].preFader = true;
            if (st.slots[2].gainDb <= -59.0)
                st.slots[2].gainDb = -6.0;
            TrackSendsState::saveToTrack (*tr, st);
            ++wired;
        }

        return "Artist Cue Mix ready: Bus 3 ('Artist Cue') wired Pre-Fader (-6 dB) from "
             + juce::String (wired) + " tracks (adjust individual headphone levels in Sends)!";
    }

    //==========================================================================
    // 6. Studio Project & Track Notes Dialog
    //==========================================================================
    class StudioNotesDialog : public juce::Component
    {
    public:
        StudioNotesDialog (te::Edit& e, te::AudioTrack* activeTrack, std::function<void ()> onSavedCb)
            : edit (e), track (activeTrack), onSaved (std::move (onSavedCb))
        {
            titleLabel.setText ("STUDIO SESSION & TRACK NOTES", juce::dontSendNotification);
            titleLabel.setFont (TabLogicTheme::uiFont (13.0f, true));
            titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
            addAndMakeVisible (titleLabel);

            projLabel.setText ("Project Notes (Session Tempo/Key, Recall, Client Mix Notes)", juce::dontSendNotification);
            projLabel.setFont (TabLogicTheme::uiFont (10.5f, true));
            projLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
            addAndMakeVisible (projLabel);

            projEditor.setMultiLine (true, true);
            projEditor.setReturnKeyStartsNewLine (true);
            projEditor.setFont (TabLogicTheme::uiFont (12.0f, false));
            projEditor.setText (edit.state.getProperty ("projectNotes", "").toString(), false);
            addAndMakeVisible (projEditor);

            const juce::String trName = (track != nullptr ? track->getName() : "No Track Selected");
            trackLabel.setText ("Track Notes — " + trName + " (Mic, Preamp Gain, Guitar Tuning/Capo, Pedalboard)", juce::dontSendNotification);
            trackLabel.setFont (TabLogicTheme::uiFont (10.5f, true));
            trackLabel.setColour (juce::Label::textColourId, TabLogicTheme::kCreamText);
            addAndMakeVisible (trackLabel);

            trackEditor.setMultiLine (true, true);
            trackEditor.setReturnKeyStartsNewLine (true);
            trackEditor.setFont (TabLogicTheme::uiFont (12.0f, false));
            trackEditor.setEnabled (track != nullptr);
            if (track != nullptr)
                trackEditor.setText (track->state.getProperty ("trackNotes", "").toString(), false);
            addAndMakeVisible (trackEditor);

            saveBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kPlayBtnTop);
            saveBtn.onClick = [this]
            {
                edit.state.setProperty ("projectNotes", projEditor.getText(), nullptr);
                if (track != nullptr)
                    track->state.setProperty ("trackNotes", trackEditor.getText(), nullptr);
                if (onSaved) onSaved();
                closeDialog();
            };
            addAndMakeVisible (saveBtn);

            cancelBtn.onClick = [this] { closeDialog(); };
            addAndMakeVisible (cancelBtn);

            setSize (520, 420);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (TabLogicTheme::kPanelBg);
            TabLogicTheme::drawTapeThread (g, 0.0f, 0.0f, static_cast<float> (getWidth()));
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (16, 14);
            titleLabel.setBounds (a.removeFromTop (22));
            a.removeFromTop (8);
            projLabel.setBounds (a.removeFromTop (18));
            a.removeFromTop (3);
            projEditor.setBounds (a.removeFromTop (140));
            a.removeFromTop (12);
            trackLabel.setBounds (a.removeFromTop (18));
            a.removeFromTop (3);
            auto foot = a.removeFromBottom (30);
            a.removeFromBottom (10);
            trackEditor.setBounds (a);

            saveBtn.setBounds (foot.removeFromRight (110));
            foot.removeFromRight (8);
            cancelBtn.setBounds (foot.removeFromRight (80));
        }

    private:
        void closeDialog()
        {
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);
        }

        te::Edit& edit;
        te::AudioTrack* track = nullptr;
        std::function<void ()> onSaved;
        juce::Label titleLabel, projLabel, trackLabel;
        juce::TextEditor projEditor, trackEditor;
        juce::TextButton saveBtn { "Save Notes" };
        juce::TextButton cancelBtn { "Cancel" };
    };

    inline void showStudioNotesDialog (juce::Component* parent,
                                       te::Edit& edit,
                                       te::AudioTrack* activeTrack,
                                       std::function<void ()> onSaved)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Studio Session & Track Notes";
        opts.dialogBackgroundColour = TabLogicTheme::kPanelBg;
        opts.content.setOwned (new StudioNotesDialog (edit, activeTrack, std::move (onSaved)));
        opts.componentToCentreAround = parent;
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar = true;
        opts.resizable = true;
        opts.launchAsync();
    }

    //==========================================================================
    // 7. Audio Pool & Unused Media Cleanup Dialog
    //==========================================================================
    class AudioPoolDialog : public juce::Component, private juce::ListBoxModel
    {
    public:
        struct PoolEntry
        {
            juce::File file;
            bool inUse = false;
            juce::int64 bytes = 0;
        };

        AudioPoolDialog (te::Edit& e, juce::File projectDirToScan, std::function<void (const juce::String&)> onStatusCb)
            : edit (e), projectDir (std::move (projectDirToScan)), onStatus (std::move (onStatusCb))
        {
            titleLabel.setText ("AUDIO POOL & UNUSED MEDIA CLEANUP", juce::dontSendNotification);
            titleLabel.setFont (TabLogicTheme::uiFont (13.0f, true));
            titleLabel.setColour (juce::Label::textColourId, TabLogicTheme::kAmberTape);
            addAndMakeVisible (titleLabel);

            summaryLabel.setFont (TabLogicTheme::uiFont (10.5f, false));
            summaryLabel.setColour (juce::Label::textColourId, TabLogicTheme::kMutedCream);
            addAndMakeVisible (summaryLabel);

            listBox.setModel (this);
            listBox.setRowHeight (24);
            addAndMakeVisible (listBox);

            trashUnusedBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kRecordRed.darker (0.35f));
            trashUnusedBtn.onClick = [this] { trashUnusedFiles(); };
            addAndMakeVisible (trashUnusedBtn);

            closeBtn.onClick = [this]
            {
                if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
            };
            addAndMakeVisible (closeBtn);

            rescan();
            setSize (580, 420);
        }

        int getNumRows() override { return static_cast<int> (entries.size()); }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (row < 0 || row >= static_cast<int> (entries.size())) return;
            const auto& e = entries[static_cast<size_t> (row)];

            g.fillAll (selected ? TabLogicTheme::kMenuActive
                                : (row % 2 == 0 ? TabLogicTheme::kPanelDark : TabLogicTheme::kForestBg));

            const auto badgeR = juce::Rectangle<float> (8.0f, 4.0f, 54.0f, static_cast<float> (h) - 8.0f);
            g.setColour (e.inUse ? juce::Colour (0xff277d55) : juce::Colour (0xff7d3a2c));
            g.fillRoundedRectangle (badgeR, 3.0f);
            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::lcdFont (8.2f));
            g.drawText (e.inUse ? "IN USE" : "UNUSED", badgeR.toNearestInt(), juce::Justification::centred);

            g.setColour (TabLogicTheme::kCreamText);
            g.setFont (TabLogicTheme::uiFont (11.0f, false));
            g.drawText (e.file.getFileName(), 70, 0, w - 150, h, juce::Justification::centredLeft, true);

            const double mb = static_cast<double> (e.bytes) / (1024.0 * 1024.0);
            g.setColour (TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::lcdFont (9.5f));
            g.drawText (juce::String (mb, 2) + " MB", w - 76, 0, 68, h, juce::Justification::centredRight);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (TabLogicTheme::kPanelBg);
            TabLogicTheme::drawTapeThread (g, 0.0f, 0.0f, static_cast<float> (getWidth()));
        }

        void resized() override
        {
            auto a = getLocalBounds().reduced (16, 14);
            titleLabel.setBounds (a.removeFromTop (22));
            summaryLabel.setBounds (a.removeFromTop (18));
            a.removeFromTop (8);
            auto foot = a.removeFromBottom (30);
            a.removeFromBottom (10);
            listBox.setBounds (a);

            closeBtn.setBounds (foot.removeFromRight (84));
            foot.removeFromRight (8);
            trashUnusedBtn.setBounds (foot.removeFromRight (210));
        }

    private:
        void rescan()
        {
            entries.clear();
            std::set<juce::String> usedPaths;
            for (auto* tr : TrackSendsState::getMusicalTracks (edit))
            {
                if (tr == nullptr) continue;
                for (auto* c : tr->getClips())
                {
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    {
                        if (wc->getOriginalFile().existsAsFile())
                            usedPaths.insert (wc->getOriginalFile().getFullPathName());
                        if (wc->getCurrentSourceFile().existsAsFile())
                            usedPaths.insert (wc->getCurrentSourceFile().getFullPathName());
                    }
                }
            }

            std::set<juce::String> seen;
            auto addFile = [&] (const juce::File& f)
            {
                const auto p = f.getFullPathName();
                if (seen.count (p) > 0 || ! f.existsAsFile()) return;
                seen.insert (p);
                entries.push_back ({ f, usedPaths.count (p) > 0, f.getSize() });
            };

            for (const auto& up : usedPaths)
                addFile (juce::File (up));

            if (projectDir.isDirectory())
            {
                for (const auto& f : projectDir.findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.caf"))
                    addFile (f);
            }

            std::sort (entries.begin(), entries.end(), [] (const PoolEntry& a, const PoolEntry& b)
            {
                if (a.inUse != b.inUse) return ! a.inUse; // Show UNUSED at top so cleanup is obvious!
                return a.bytes > b.bytes;
            });

            int unusedCount = 0;
            juce::int64 unusedBytes = 0;
            for (const auto& e : entries)
                if (! e.inUse) { ++unusedCount; unusedBytes += e.bytes; }

            const double unusedMb = static_cast<double> (unusedBytes) / (1024.0 * 1024.0);
            summaryLabel.setText (juce::String (entries.size()) + " audio files total  |  "
                                  + juce::String (unusedCount) + " unused (" + juce::String (unusedMb, 2) + " MB reclaimable)",
                                  juce::dontSendNotification);
            trashUnusedBtn.setEnabled (unusedCount > 0);
            listBox.updateContent();
            repaint();
        }

        void trashUnusedFiles()
        {
            int moved = 0;
            juce::int64 reclaimed = 0;
            for (const auto& e : entries)
            {
                if (! e.inUse && e.file.existsAsFile())
                {
                    const auto sz = e.bytes;
                    if (e.file.moveToTrash())
                    {
                        ++moved;
                        reclaimed += sz;
                    }
                }
            }
            const double mb = static_cast<double> (reclaimed) / (1024.0 * 1024.0);
            if (onStatus)
                onStatus ("Moved " + juce::String (moved) + " unused audio file(s) to Trash (" + juce::String (mb, 2) + " MB freed).");
            rescan();
        }

        te::Edit& edit;
        juce::File projectDir;
        std::function<void (const juce::String&)> onStatus;
        std::vector<PoolEntry> entries;

        juce::Label titleLabel, summaryLabel;
        juce::ListBox listBox;
        juce::TextButton trashUnusedBtn { "Move Unused Files to Trash" };
        juce::TextButton closeBtn { "Close" };
    };

    inline void showAudioPoolDialog (juce::Component* parent,
                                     te::Edit& edit,
                                     const juce::File& projectDir,
                                     std::function<void (const juce::String&)> onStatus)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Audio Pool & Unused Media Cleanup";
        opts.dialogBackgroundColour = TabLogicTheme::kPanelBg;
        opts.content.setOwned (new AudioPoolDialog (edit, projectDir, std::move (onStatus)));
        opts.componentToCentreAround = parent;
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar = true;
        opts.resizable = true;
        opts.launchAsync();
    }
}
