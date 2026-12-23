#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include "TabLogicLookAndFeel.h"

#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <vector>

namespace te = tracktion;

/**
 * Full Logic Pro-grade Metronome / Click settings:
 *  - Volume (0.0 .. 1.0)
 *  - Subdivision / Rate: Half-Time (1/2), Normal (1/4), Double-Time (1/8), Triplets (1/8T), Quad-Time (1/16)
 *  - Accent Pattern: Bar 1 (Downbeat), 1 & 3, 2 & 4 (Backbeat), All Equal (Flat)
 *  - Accent Level (0.0 .. 1.0) & Subdivision (Off-Beat) Level (0.0 .. 1.0)
 *  - 6 Synthesized Studio Click Tones: Klopfgeist, Woodblock, Rimshot/Stick, Soft Sine, Cowbell, Tight Hi-Hat
 *  - Pitch / Tone Shift (-12 .. +12 semitones)
 *  - Click Only While Recording toggle
 */
struct TabLogicClickSettings
{
    enum class Tone
    {
        Klopfgeist = 0,
        Woodblock,
        Rimshot,
        SoftSine,
        Cowbell,
        HiHat
    };

    enum class Rate
    {
        HalfTime = 0,    // 1/2 (every 2 beats: 1 & 3)
        NormalQuarter,   // 1/4 (1, 2, 3, 4)
        DoubleTimeEighth,// 1/8 (1 & 2 & 3 & 4 &)
        TripletEighth,   // 1/8T (3 per beat)
        QuadSixteenth    // 1/16 (4 per beat)
    };

    enum class AccentPattern
    {
        BarOneOnly = 0,  // Accent on beat 1
        OneAndThree,     // Accent on beats 1 & 3
        Backbeat2And4,   // Accent on beats 2 & 4
        AllEqual         // No accent differentiation
    };

    bool enabled = false;
    bool onlyWhileRecording = false;
    float volume = 0.72f;            // 0..1
    float accentLevel = 1.0f;        // 0..1 relative to volume
    float subLevel = 0.55f;          // 0..1 off-beat / subdivision level
    int pitchSemitones = 0;          // -12..+12
    Tone tone = Tone::Klopfgeist;
    Rate rate = Rate::NormalQuarter;
    AccentPattern accentPattern = AccentPattern::BarOneOnly;

    static const char* toneName (Tone t)
    {
        switch (t)
        {
            case Tone::Klopfgeist: return "Klopfgeist (Logic)";
            case Tone::Woodblock:  return "Classic Woodblock";
            case Tone::Rimshot:    return "Studio Rimshot / Stick";
            case Tone::SoftSine:   return "Soft Sine Beep";
            case Tone::Cowbell:    return "Bright Cowbell";
            case Tone::HiHat:      return "Tight Hi-Hat";
        }
        return "Klopfgeist (Logic)";
    }

    static const char* rateName (Rate r)
    {
        switch (r)
        {
            case Rate::HalfTime:         return "1/2  (Half-Time)";
            case Rate::NormalQuarter:    return "1/4  (Normal)";
            case Rate::DoubleTimeEighth: return "1/8  (Double-Time)";
            case Rate::TripletEighth:    return "1/8T (Triplets)";
            case Rate::QuadSixteenth:    return "1/16 (Quad-Time)";
        }
        return "1/4  (Normal)";
    }

    static const char* accentName (AccentPattern a)
    {
        switch (a)
        {
            case AccentPattern::BarOneOnly:    return "Bar 1 (Downbeat)";
            case AccentPattern::OneAndThree:   return "Beats 1 & 3";
            case AccentPattern::Backbeat2And4: return "Beats 2 & 4 (Backbeat)";
            case AccentPattern::AllEqual:      return "All Beats Equal (Flat)";
        }
        return "Bar 1 (Downbeat)";
    }

    static double ticksPerBeat (Rate r)
    {
        switch (r)
        {
            case Rate::HalfTime:         return 0.5;
            case Rate::NormalQuarter:    return 1.0;
            case Rate::DoubleTimeEighth: return 2.0;
            case Rate::TripletEighth:    return 3.0;
            case Rate::QuadSixteenth:    return 4.0;
        }
        return 1.0;
    }

    static juce::File getSettingsFile()
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("TabLogicDAW");
        dir.createDirectory();
        return dir.getChildFile ("click_settings.json");
    }

    static TabLogicClickSettings load()
    {
        TabLogicClickSettings s;
        const auto f = getSettingsFile();
        if (! f.existsAsFile()) return s;
        const auto v = juce::JSON::parse (f.loadFileAsString());
        if (auto* obj = v.getDynamicObject())
        {
            s.onlyWhileRecording = static_cast<bool> (obj->getProperty ("onlyWhileRecording"));
            if (obj->hasProperty ("volume"))        s.volume = juce::jlimit (0.0f, 1.0f, static_cast<float> (obj->getProperty ("volume")));
            if (obj->hasProperty ("accentLevel"))   s.accentLevel = juce::jlimit (0.0f, 1.0f, static_cast<float> (obj->getProperty ("accentLevel")));
            if (obj->hasProperty ("subLevel"))      s.subLevel = juce::jlimit (0.0f, 1.0f, static_cast<float> (obj->getProperty ("subLevel")));
            if (obj->hasProperty ("pitchSemitones")) s.pitchSemitones = juce::jlimit (-12, 12, static_cast<int> (obj->getProperty ("pitchSemitones")));
            if (obj->hasProperty ("tone"))          s.tone = static_cast<Tone> (juce::jlimit (0, 5, static_cast<int> (obj->getProperty ("tone"))));
            if (obj->hasProperty ("rate"))          s.rate = static_cast<Rate> (juce::jlimit (0, 4, static_cast<int> (obj->getProperty ("rate"))));
            if (obj->hasProperty ("accentPattern")) s.accentPattern = static_cast<AccentPattern> (juce::jlimit (0, 3, static_cast<int> (obj->getProperty ("accentPattern"))));
        }
        return s;
    }

    void save() const
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("onlyWhileRecording", onlyWhileRecording);
        obj->setProperty ("volume", volume);
        obj->setProperty ("accentLevel", accentLevel);
        obj->setProperty ("subLevel", subLevel);
        obj->setProperty ("pitchSemitones", pitchSemitones);
        obj->setProperty ("tone", static_cast<int> (tone));
        obj->setProperty ("rate", static_cast<int> (rate));
        obj->setProperty ("accentPattern", static_cast<int> (accentPattern));
        getSettingsFile().replaceWithText (juce::JSON::toString (juce::var (obj), true));
    }
};

namespace TabLogicClickSynth
{
    enum class HitKind { Accent = 0, Beat = 1, Subdivision = 2 };

    /** Pure C++ studio click transient synthesizer (zero external samples needed). */
    inline std::vector<float> generateHit (TabLogicClickSettings::Tone tone,
                                           HitKind kind,
                                           int pitchSemitones,
                                           double sampleRate)
    {
        const double sr = sampleRate > 8000.0 ? sampleRate : 48000.0;
        const int numSamples = static_cast<int> (sr * 0.055); // crisp 55 ms click
        std::vector<float> buf (static_cast<size_t> (numSamples), 0.0f);

        const double pitchMul = std::pow (2.0, static_cast<double> (pitchSemitones) / 12.0);
        const double kindMul  = (kind == HitKind::Accent) ? 1.498 // perfect 5th brighter on accent
                              : (kind == HitKind::Beat)   ? 1.000
                                                          : 0.794; // gentler subdivision tick
        uint32_t rng = 0x13579bdfu ^ static_cast<uint32_t> (static_cast<int> (tone) * 97 + static_cast<int> (kind) * 31);
        auto nextNoise = [&rng]() -> double
        {
            rng = rng * 1664525u + 1013904223u;
            return (static_cast<double> (rng) / static_cast<double> (0xffffffffu)) * 2.0 - 1.0;
        };

        double prevNoise = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const double attack = juce::jmin (1.0, t / 0.0008); // 0.8 ms click-free attack
            double sample = 0.0;

            switch (tone)
            {
                case TabLogicClickSettings::Tone::Klopfgeist:
                {
                    const double f0 = 1046.5 * kindMul * pitchMul;
                    const double env = std::exp (-t * 78.0);
                    const double knock = std::exp (-t * 280.0) * std::sin (2.0 * juce::MathConstants<double>::pi * f0 * 2.41 * t);
                    sample = (0.78 * std::sin (2.0 * juce::MathConstants<double>::pi * f0 * t)
                              + 0.28 * std::sin (2.0 * juce::MathConstants<double>::pi * f0 * 1.50 * t) * std::exp (-t * 140.0)
                              + 0.35 * knock) * env;
                    break;
                }
                case TabLogicClickSettings::Tone::Woodblock:
                {
                    const double f0 = 880.0 * kindMul * pitchMul;
                    const double env = std::exp (-t * 62.0);
                    sample = (0.72 * std::sin (2.0 * juce::MathConstants<double>::pi * f0 * t)
                              + 0.36 * std::sin (2.0 * juce::MathConstants<double>::pi * f0 * 2.76 * t) * std::exp (-t * 120.0)
                              + 0.14 * nextNoise() * std::exp (-t * 340.0)) * env;
                    break;
                }
                case TabLogicClickSettings::Tone::Rimshot:
                {
                    const double f0 = 1520.0 * kindMul * pitchMul;
                    const double nz = nextNoise();
                    const double hp = nz - prevNoise * 0.65;
                    prevNoise = nz;
                    const double crack = hp * std::exp (-t * 185.0);
                    const double body  = std::sin (2.0 * juce::MathConstants<double>::pi * f0 * t) * std::exp (-t * 135.0);
                    sample = 0.62 * crack + 0.55 * body;
                    break;
                }
                case TabLogicClickSettings::Tone::SoftSine:
                {
                    const double f0 = 880.0 * kindMul * pitchMul;
                    const double env = std::exp (-t * 54.0);
                    sample = 0.85 * std::sin (2.0 * juce::MathConstants<double>::pi * f0 * t) * env;
                    break;
                }
                case TabLogicClickSettings::Tone::Cowbell:
                {
                    const double f1 = 560.0 * kindMul * pitchMul;
                    const double f2 = 845.0 * kindMul * pitchMul;
                    const double env = std::exp (-t * 48.0);
                    const double s1 = std::tanh (2.2 * std::sin (2.0 * juce::MathConstants<double>::pi * f1 * t));
                    const double s2 = std::tanh (2.2 * std::sin (2.0 * juce::MathConstants<double>::pi * f2 * t));
                    sample = 0.42 * (s1 + s2) * env;
                    break;
                }
                case TabLogicClickSettings::Tone::HiHat:
                {
                    const double nz = nextNoise();
                    const double hp = nz - prevNoise * 0.92;
                    prevNoise = nz;
                    const double fMeta = 4200.0 * kindMul * pitchMul;
                    const double shimmer = std::sin (2.0 * juce::MathConstants<double>::pi * fMeta * t);
                    const double env = std::exp (-t * (kind == HitKind::Accent ? 95.0 : 155.0));
                    sample = (0.68 * hp + 0.25 * shimmer * hp) * env;
                    break;
                }
            }

            buf[static_cast<size_t> (i)] = static_cast<float> (juce::jlimit (-0.95, 0.95, sample * attack * 0.88));
        }
        return buf;
    }

    /** Writes matching Accent & Beat WAVs so Tracktion's built-in 1234 Count-In uses the exact same Click Tone! */
    inline void syncTracktionCountInSamples (te::Engine& engine, const TabLogicClickSettings& s)
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("TabLogicDAW/ClickTones");
        dir.createDirectory();

        auto writeWav = [] (const juce::File& file, const std::vector<float>& mono, double sr)
        {
            juce::WavAudioFormat wav;
            file.deleteFile();
            std::unique_ptr<juce::OutputStream> out (file.createOutputStream());
            if (out != nullptr)
            {
                auto opts = juce::AudioFormatWriterOptions()
                                .withSampleRate (sr)
                                .withNumChannels (1)
                                .withBitsPerSample (16);
                if (auto writer = wav.createWriterFor (out, opts))
                {
                    juce::AudioBuffer<float> ab (1, static_cast<int> (mono.size()));
                    std::copy (mono.begin(), mono.end(), ab.getWritePointer (0));
                    writer->writeFromAudioSampleBuffer (ab, 0, ab.getNumSamples());
                }
            }
        };

        const auto bigFile   = dir.getChildFile ("click_accent.wav");
        const auto smallFile = dir.getChildFile ("click_beat.wav");
        writeWav (bigFile,   generateHit (s.tone, HitKind::Accent, s.pitchSemitones, 48000.0), 48000.0);
        writeWav (smallFile, generateHit (s.tone, HitKind::Beat,   s.pitchSemitones, 48000.0), 48000.0);

        auto& storage = engine.getPropertyStorage();
        storage.setProperty (te::SettingID::clickTrackSampleBig,   bigFile.getFullPathName());
        storage.setProperty (te::SettingID::clickTrackSampleSmall, smallFile.getFullPathName());
    }
}

/**
 * Sample-accurate Studio Metronome Plugin installed on the Master Plugin List.
 * Tracks edit.tempoSequence seamlessly across tempo changes, ramps, and cycle loops,
 * supporting Half-Time, Normal, Double-Time (1/8), Triplets (1/8T), Quad-Time (1/16),
 * custom accent patterns, subdivision gain, 6 studio click tones, pitch shift, and live Audition!
 */
class TabLogicMetronomePlugin : public te::Plugin
{
public:
    static const char* xmlTypeName;

    TabLogicMetronomePlugin (te::PluginCreationInfo info) : te::Plugin (info)
    {
        applySettings (TabLogicClickSettings::load(), false);
    }

    static const char* getPluginName()                { return "TabLogic Studio Metronome"; }
    juce::String getName() const override             { return getPluginName(); }
    juce::String getPluginType() override             { return xmlTypeName; }
    juce::String getSelectableDescription() override  { return getPluginName(); }
    BusLayout getBusses() const override              { return {}; }
    bool takesMidiInput() override                    { return false; }
    bool takesAudioInput() override                   { return true; }
    bool isSynth() override                           { return false; }
    bool producesAudioWhenNoAudioInput() override     { return true; }
    double getTailLength() const override             { return 0.0; }
    void restorePluginStateFromValueTree (const juce::ValueTree&) override {}

    void initialise (const te::PluginInitialisationInfo& info) override
    {
        currentSampleRate = info.sampleRate > 8000.0 ? info.sampleRate : 48000.0;
        rebuildWaveTables();
    }

    void deinitialise() override {}

    void applySettings (const TabLogicClickSettings& s, bool persistAndSyncCountIn = true)
    {
        const bool needSynthRebuild = (static_cast<int> (s.tone) != toneIdx.load()
                                       || s.pitchSemitones != pitchSt.load());
        enabledFlag.store (s.enabled, std::memory_order_relaxed);
        recOnlyFlag.store (s.onlyWhileRecording, std::memory_order_relaxed);
        volumeVal.store (juce::jlimit (0.0f, 1.0f, s.volume), std::memory_order_relaxed);
        accentVal.store (juce::jlimit (0.0f, 1.0f, s.accentLevel), std::memory_order_relaxed);
        subVal.store    (juce::jlimit (0.0f, 1.0f, s.subLevel), std::memory_order_relaxed);
        toneIdx.store   (static_cast<int> (s.tone), std::memory_order_relaxed);
        rateIdx.store   (static_cast<int> (s.rate), std::memory_order_relaxed);
        accentPatIdx.store (static_cast<int> (s.accentPattern), std::memory_order_relaxed);
        pitchSt.store   (juce::jlimit (-12, 12, s.pitchSemitones), std::memory_order_relaxed);

        if (needSynthRebuild || accentBuf.empty())
            rebuildWaveTables();

        if (persistAndSyncCountIn)
        {
            s.save();
            edit.setClickTrackVolume (juce::jlimit (0.2f, 1.0f, s.volume));
            edit.clickTrackEmphasiseBars = (s.accentPattern != TabLogicClickSettings::AccentPattern::AllEqual);
            TabLogicClickSynth::syncTracktionCountInSamples (edit.engine, s);
        }
    }

    TabLogicClickSettings getSettings() const
    {
        TabLogicClickSettings s;
        s.enabled            = enabledFlag.load (std::memory_order_relaxed);
        s.onlyWhileRecording = recOnlyFlag.load (std::memory_order_relaxed);
        s.volume             = volumeVal.load (std::memory_order_relaxed);
        s.accentLevel        = accentVal.load (std::memory_order_relaxed);
        s.subLevel           = subVal.load (std::memory_order_relaxed);
        s.tone               = static_cast<TabLogicClickSettings::Tone> (toneIdx.load (std::memory_order_relaxed));
        s.rate               = static_cast<TabLogicClickSettings::Rate> (rateIdx.load (std::memory_order_relaxed));
        s.accentPattern      = static_cast<TabLogicClickSettings::AccentPattern> (accentPatIdx.load (std::memory_order_relaxed));
        s.pitchSemitones     = pitchSt.load (std::memory_order_relaxed);
        return s;
    }

    void setClickEnabled (bool on)
    {
        enabledFlag.store (on, std::memory_order_relaxed);
    }

    bool isClickEnabled() const noexcept
    {
        return enabledFlag.load (std::memory_order_relaxed);
    }

    /** Plays a quick 1-bar audition of the current tone/rate/accent/volume even when transport is stopped! */
    void triggerAudition()
    {
        auditionSamplesLeft.store (static_cast<int> (currentSampleRate * 1.8), std::memory_order_relaxed);
        auditionSampleCounter.store (0, std::memory_order_relaxed);
    }

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
            return;

        const juce::SpinLock::ScopedTryLockType sl (tableLock);
        if (! sl.isLocked() || accentBuf.empty())
            return;

        const float masterVol = volumeVal.load (std::memory_order_relaxed);
        const float accGain   = accentVal.load (std::memory_order_relaxed);
        const float subGain   = subVal.load (std::memory_order_relaxed);
        const auto  rate      = static_cast<TabLogicClickSettings::Rate> (rateIdx.load (std::memory_order_relaxed));
        const auto  accPat    = static_cast<TabLogicClickSettings::AccentPattern> (accentPatIdx.load (std::memory_order_relaxed));
        const double tpb      = TabLogicClickSettings::ticksPerBeat (rate);
        const int   numSamps  = fc.bufferNumSamples;
        const int   startOff  = fc.bufferStartSample;
        const int   numCh     = fc.destBuffer->getNumChannels();

        // 1) Handle stopped-transport Audition burst cleanly
        int audLeft = auditionSamplesLeft.load (std::memory_order_relaxed);
        if (! fc.isPlaying && audLeft > 0)
        {
            const double bpm = edit.tempoSequence.getBpmAt (te::TimePosition::fromSeconds (0.0));
            const double samplesPerTick = (currentSampleRate * 60.0 / juce::jmax (40.0, bpm)) / tpb;
            int cnt = auditionSampleCounter.load (std::memory_order_relaxed);

            for (int i = 0; i < numSamps && audLeft > 0; ++i, ++cnt, --audLeft)
            {
                const int tickIdx = static_cast<int> (std::floor (static_cast<double> (cnt) / samplesPerTick));
                const int prevTickIdx = (cnt == 0) ? -1 : static_cast<int> (std::floor (static_cast<double> (cnt - 1) / samplesPerTick));
                if (tickIdx != prevTickIdx)
                    spawnVoiceForTick (tickIdx, tpb, accPat, masterVol, accGain, subGain);
                renderActiveVoicesToSample (*fc.destBuffer, startOff + i, numCh);
            }
            auditionSamplesLeft.store (audLeft, std::memory_order_relaxed);
            auditionSampleCounter.store (cnt, std::memory_order_relaxed);
            return;
        }

        // 2) Normal Playback / Recording Click (silenced during Tracktion's built-in Count-In range to avoid double hits)
        const bool isOn = enabledFlag.load (std::memory_order_relaxed);
        const bool recOnly = recOnlyFlag.load (std::memory_order_relaxed);
        const bool inCountIn = ! edit.getClickTrackRange().isEmpty()
                               && edit.getClickTrackRange().contains (fc.editTime.getStart());

        if (isOn && fc.isPlaying && ! inCountIn && (! recOnly || edit.getTransport().isRecording()) && masterVol > 0.001f)
        {
            const double startBeat = edit.tempoSequence.toBeats (fc.editTime.getStart()).inBeats();
            const double endBeat   = edit.tempoSequence.toBeats (fc.editTime.getEnd()).inBeats();

            if (endBeat > startBeat && endBeat - startBeat < 4.0)
            {
                const int firstTick = static_cast<int> (std::ceil (startBeat * tpb - 1e-6));
                const int lastTick  = static_cast<int> (std::floor (endBeat * tpb - 1e-6));
                const double spanBeats = endBeat - startBeat;

                for (int tk = firstTick; tk <= lastTick; ++tk)
                {
                    const double tickBeat = static_cast<double> (tk) / tpb;
                    const double frac = juce::jlimit (0.0, 0.9999, (tickBeat - startBeat) / spanBeats);
                    const int sampleOffset = static_cast<int> (frac * static_cast<double> (numSamps));
                    queueVoiceAtOffset (tk, sampleOffset, tpb, accPat, masterVol, accGain, subGain);
                }
            }
        }

        // Render any queued/active voices sample-accurately into the output buffer
        for (int i = 0; i < numSamps; ++i)
        {
            for (auto& v : voices)
            {
                if (v.active && v.delaySamples > 0)
                    --v.delaySamples;
            }
            renderActiveVoicesToSample (*fc.destBuffer, startOff + i, numCh);
        }
    }

private:
    struct ClickVoice
    {
        bool active = false;
        int kind = 0; // 0=Accent, 1=Beat, 2=Sub
        int pos = 0;
        int delaySamples = 0;
        float gain = 0.0f;
    };

    void rebuildWaveTables()
    {
        const auto t = static_cast<TabLogicClickSettings::Tone> (toneIdx.load (std::memory_order_relaxed));
        const int  p = pitchSt.load (std::memory_order_relaxed);
        auto a = TabLogicClickSynth::generateHit (t, TabLogicClickSynth::HitKind::Accent,      p, currentSampleRate);
        auto b = TabLogicClickSynth::generateHit (t, TabLogicClickSynth::HitKind::Beat,        p, currentSampleRate);
        auto s = TabLogicClickSynth::generateHit (t, TabLogicClickSynth::HitKind::Subdivision, p, currentSampleRate);

        const juce::SpinLock::ScopedLockType sl (tableLock);
        accentBuf = std::move (a);
        beatBuf   = std::move (b);
        subBuf    = std::move (s);
    }

    static void classifyTick (int tickIndex,
                              double tpb,
                              TabLogicClickSettings::AccentPattern pat,
                              int& outKind,
                              float& outGainScale,
                              float accGain,
                              float subGain)
    {
        const double beatPos = static_cast<double> (tickIndex) / tpb;
        const double fracBeat = beatPos - std::floor (beatPos + 1e-6);
        const bool isWholeBeat = (std::abs (fracBeat) < 0.02 || std::abs (fracBeat - 1.0) < 0.02);

        if (! isWholeBeat)
        {
            outKind = 2; // Subdivision ("&", triplet, 16th)
            outGainScale = subGain;
            return;
        }

        const int beatInBar = ((static_cast<int> (std::round (beatPos)) % 4) + 4) % 4; // 0, 1, 2, 3
        bool isAccent = false;
        switch (pat)
        {
            case TabLogicClickSettings::AccentPattern::BarOneOnly:    isAccent = (beatInBar == 0); break;
            case TabLogicClickSettings::AccentPattern::OneAndThree:   isAccent = (beatInBar == 0 || beatInBar == 2); break;
            case TabLogicClickSettings::AccentPattern::Backbeat2And4: isAccent = (beatInBar == 1 || beatInBar == 3); break;
            case TabLogicClickSettings::AccentPattern::AllEqual:      isAccent = false; break;
        }

        outKind = isAccent ? 0 : 1;
        outGainScale = isAccent ? accGain : 0.78f;
    }

    void spawnVoiceForTick (int tickIndex, double tpb, TabLogicClickSettings::AccentPattern pat,
                            float masterVol, float accGain, float subGain)
    {
        queueVoiceAtOffset (tickIndex, 0, tpb, pat, masterVol, accGain, subGain);
    }

    void queueVoiceAtOffset (int tickIndex, int delaySamps, double tpb, TabLogicClickSettings::AccentPattern pat,
                             float masterVol, float accGain, float subGain)
    {
        int kind = 1;
        float scale = 0.78f;
        classifyTick (tickIndex, tpb, pat, kind, scale, accGain, subGain);
        const float g = masterVol * scale;
        if (g <= 0.001f) return;

        for (auto& v : voices)
        {
            if (! v.active)
            {
                v = { true, kind, 0, delaySamps, g };
                return;
            }
        }
        // Voice steal oldest slot cleanly
        voices[0] = { true, kind, 0, delaySamps, g };
    }

    void renderActiveVoicesToSample (juce::AudioBuffer<float>& buf, int sampleIdx, int numCh)
    {
        float sum = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active || v.delaySamples > 0) continue;
            const auto& src = (v.kind == 0) ? accentBuf : ((v.kind == 1) ? beatBuf : subBuf);
            if (v.pos >= static_cast<int> (src.size()))
            {
                v.active = false;
                continue;
            }
            sum += src[static_cast<size_t> (v.pos++)] * v.gain;
        }
        if (sum != 0.0f)
        {
            for (int ch = 0; ch < numCh; ++ch)
                buf.addSample (ch, sampleIdx, sum);
        }
    }

    double currentSampleRate = 48000.0;
    std::atomic<bool>  enabledFlag { false };
    std::atomic<bool>  recOnlyFlag { false };
    std::atomic<float> volumeVal   { 0.72f };
    std::atomic<float> accentVal   { 1.0f };
    std::atomic<float> subVal      { 0.55f };
    std::atomic<int>   toneIdx     { 0 };
    std::atomic<int>   rateIdx     { 1 };
    std::atomic<int>   accentPatIdx { 0 };
    std::atomic<int>   pitchSt     { 0 };
    std::atomic<int>   auditionSamplesLeft { 0 };
    std::atomic<int>   auditionSampleCounter { 0 };

    juce::SpinLock tableLock;
    std::vector<float> accentBuf, beatBuf, subBuf;
    std::array<ClickVoice, 6> voices {};
};

inline const char* TabLogicMetronomePlugin::xmlTypeName = "TabLogicStudioMetronome";

namespace TabLogicClick
{
    inline TabLogicMetronomePlugin* getOrCreateMetronome (te::Edit& edit)
    {
        auto& master = edit.getMasterPluginList();
        if (auto* existing = master.findFirstPluginOfType<TabLogicMetronomePlugin>())
            return existing;

        if (auto created = edit.getPluginCache().createNewPlugin (TabLogicMetronomePlugin::xmlTypeName, {}))
        {
            // Insert at the very end of the Master chain so Master EQ/Ozone/Fader don't color the click!
            master.insertPlugin (*created, master.size(), nullptr);
            return dynamic_cast<TabLogicMetronomePlugin*> (created.get());
        }
        return nullptr;
    }

    /** Clean Botanical Analog Metronome / Click Settings dialog window (opened from Transport menu or right-click Click button). */
    class SettingsComponent : public juce::Component
    {
    public:
        explicit SettingsComponent (te::Edit& editToUse, std::function<void ()> onChangedCb = {})
            : edit (editToUse), onChanged (std::move (onChangedCb))
        {
            auto* metro = getOrCreateMetronome (edit);
            const auto s = metro != nullptr ? metro->getSettings() : TabLogicClickSettings::load();

            auto setupSlider = [this] (juce::Slider& sl, double minV, double maxV, double step, double val)
            {
                sl.setSliderStyle (juce::Slider::LinearHorizontal);
                sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
                sl.setRange (minV, maxV, step);
                sl.setValue (val, juce::dontSendNotification);
                sl.onValueChange = [this] { pushSettings(); };
                addAndMakeVisible (sl);
            };

            setupSlider (volSlider,    0.0, 100.0, 1.0, s.volume * 100.0);
            volSlider.setTextValueSuffix ("%");
            setupSlider (accentSlider, 0.0, 100.0, 1.0, s.accentLevel * 100.0);
            accentSlider.setTextValueSuffix ("%");
            setupSlider (subSlider,    0.0, 100.0, 1.0, s.subLevel * 100.0);
            subSlider.setTextValueSuffix ("%");
            setupSlider (pitchSlider, -12.0, 12.0, 1.0, static_cast<double> (s.pitchSemitones));
            pitchSlider.setTextValueSuffix (" st");

            for (int i = 0; i < 5; ++i)
                rateBox.addItem (TabLogicClickSettings::rateName (static_cast<TabLogicClickSettings::Rate> (i)), i + 1);
            rateBox.setSelectedId (static_cast<int> (s.rate) + 1, juce::dontSendNotification);
            rateBox.onChange = [this] { pushSettings(); };
            addAndMakeVisible (rateBox);

            for (int i = 0; i < 4; ++i)
                accentBox.addItem (TabLogicClickSettings::accentName (static_cast<TabLogicClickSettings::AccentPattern> (i)), i + 1);
            accentBox.setSelectedId (static_cast<int> (s.accentPattern) + 1, juce::dontSendNotification);
            accentBox.onChange = [this] { pushSettings(); };
            addAndMakeVisible (accentBox);

            for (int i = 0; i < 6; ++i)
                toneBox.addItem (TabLogicClickSettings::toneName (static_cast<TabLogicClickSettings::Tone> (i)), i + 1);
            toneBox.setSelectedId (static_cast<int> (s.tone) + 1, juce::dontSendNotification);
            toneBox.onChange = [this]
            {
                pushSettings();
                if (auto* m = getOrCreateMetronome (edit))
                    m->triggerAudition();
            };
            addAndMakeVisible (toneBox);

            recOnlyBtn.setButtonText ("Click Only While Recording");
            recOnlyBtn.setToggleState (s.onlyWhileRecording, juce::dontSendNotification);
            recOnlyBtn.onClick = [this] { pushSettings(); };
            addAndMakeVisible (recOnlyBtn);

            auditionBtn.setColour (juce::TextButton::buttonColourId, TabLogicTheme::kMenuActive);
            auditionBtn.onClick = [this]
            {
                pushSettings();
                if (auto* m = getOrCreateMetronome (edit))
                    m->triggerAudition();
            };
            addAndMakeVisible (auditionBtn);

            setSize (400, 326);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (TabLogicTheme::kPanelBg);
            g.setColour (TabLogicTheme::kAmberTape);
            g.setFont (TabLogicTheme::uiFont (11.5f, true));
            g.drawText ("METRONOME / CLICK SETTINGS", 14, 10, getWidth() - 28, 18, juce::Justification::centredLeft);

            g.setColour (TabLogicTheme::kMutedCream);
            g.setFont (TabLogicTheme::uiFont (10.5f, true));
            static const char* kLabels[7] = {
                "Click Volume", "Click Rate", "Accent Pattern", "Accent Level",
                "Subdivision Vol", "Click Tone", "Pitch Shift"
            };
            for (int i = 0; i < 7; ++i)
                g.drawText (kLabels[i], 14, 40 + i * 32, 114, 24, juce::Justification::centredLeft);
        }

        void resized() override
        {
            const int x = 132;
            const int w = getWidth() - x - 14;
            volSlider.setBounds    (x, 40,  w, 24);
            rateBox.setBounds      (x, 72,  w, 24);
            accentBox.setBounds    (x, 104, w, 24);
            accentSlider.setBounds (x, 136, w, 24);
            subSlider.setBounds    (x, 168, w, 24);
            toneBox.setBounds      (x, 200, w, 24);
            pitchSlider.setBounds  (x, 232, w, 24);

            recOnlyBtn.setBounds  (14, 276, 210, 26);
            auditionBtn.setBounds (getWidth() - 124, 276, 110, 26);
        }

    private:
        void pushSettings()
        {
            auto* metro = getOrCreateMetronome (edit);
            if (metro == nullptr) return;
            auto s = metro->getSettings();
            s.volume             = static_cast<float> (volSlider.getValue() / 100.0);
            s.rate               = static_cast<TabLogicClickSettings::Rate> (juce::jmax (0, rateBox.getSelectedId() - 1));
            s.accentPattern      = static_cast<TabLogicClickSettings::AccentPattern> (juce::jmax (0, accentBox.getSelectedId() - 1));
            s.accentLevel        = static_cast<float> (accentSlider.getValue() / 100.0);
            s.subLevel           = static_cast<float> (subSlider.getValue() / 100.0);
            s.tone               = static_cast<TabLogicClickSettings::Tone> (juce::jmax (0, toneBox.getSelectedId() - 1));
            s.pitchSemitones     = juce::roundToInt (pitchSlider.getValue());
            s.onlyWhileRecording = recOnlyBtn.getToggleState();
            metro->applySettings (s, true);
            if (onChanged) onChanged();
        }

        te::Edit& edit;
        std::function<void ()> onChanged;
        juce::Slider volSlider, accentSlider, subSlider, pitchSlider;
        juce::ComboBox rateBox, accentBox, toneBox;
        juce::ToggleButton recOnlyBtn;
        juce::TextButton auditionBtn { "Audition Click" };
    };

    inline void openSettingsDialog (te::Edit& edit, std::function<void ()> onChanged = {})
    {
        auto* comp = new SettingsComponent (edit, std::move (onChanged));
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (comp);
        o.dialogTitle = "Metronome / Click Settings";
        o.dialogBackgroundColour = TabLogicTheme::kPanelBg;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }
}
