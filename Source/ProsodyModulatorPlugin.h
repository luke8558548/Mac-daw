#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>
#include <cmath>

namespace te = tracktion;

/**
 * Cubase 14 / Bitwig-style Drop-In Audio Modulator Plugin (Tempo-Synced Ducker & Breathing LFO):
 *  - Mode 0: 1/4 Sidechain Pump (smooth tempo-locked ducking on every quarter beat)
 *  - Mode 1: Slow Breathe LFO   (lush 2-bar organic swell for ambient pads & reverb buses)
 *  - Mode 2: 1/8 Rhythmic Pulse (clean 8th-note rhythmic movement)
 */
class ProsodyModulatorPlugin : public te::Plugin
{
public:
    static const char* xmlTypeName;

    ProsodyModulatorPlugin (te::PluginCreationInfo info) : te::Plugin (info)
    {
        mode.referTo  (state, "modMode",  nullptr, 0);
        depth.referTo (state, "modDepth", nullptr, 0.55f);
        depthParam = addParam ("depth", "Mod Depth", { 0.0f, 1.0f });
        depthParam->attachToCurrentValue (depth);
    }

    ~ProsodyModulatorPlugin() override { notifyListenersOfDeletion(); }

    static const char* getPluginName()                { return "Prosody Modulator"; }
    juce::String getName() const override             { return getModeDisplayName (mode.get()); }
    juce::String getPluginType() override             { return xmlTypeName; }
    juce::String getSelectableDescription() override  { return getPluginName(); }
    BusLayout getBusses() const override              { return {}; }
    bool takesMidiInput() override                    { return false; }
    bool takesAudioInput() override                   { return true; }
    bool isSynth() override                           { return false; }
    bool producesAudioWhenNoAudioInput() override     { return false; }
    double getTailLength() const override             { return 0.0; }

    static juce::String getModeDisplayName (int m)
    {
        switch (m)
        {
            case 1:  return "Mod: Slow Breathe";
            case 2:  return "Mod: 1/8 Pulse";
            default: return "Mod: 1/4 Duck";
        }
    }

    void initialise (const te::PluginInitialisationInfo& info) override
    {
        sr = info.sampleRate > 8000.0 ? info.sampleRate : 48000.0;
        freePhase = 0.0;
    }
    void deinitialise() override {}
    void restorePluginStateFromValueTree (const juce::ValueTree&) override {}

    void applyToBuffer (const te::PluginRenderContext& fc) override
    {
        if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0) return;

        const float d = juce::jlimit (0.0f, 1.0f, depth.get());
        if (d <= 0.001f) return;

        const int m = mode.get();
        const double bpm = juce::jlimit (40.0, 240.0, edit.tempoSequence.getTempoAt (fc.editTime.getStart()).getBpm());
        const double beatsPerSample = (bpm / 60.0) / sr;
        double beatPos = fc.isPlaying ? edit.tempoSequence.toBeats (fc.editTime.getStart()).inBeats() : freePhase;

        const int numCh = fc.destBuffer->getNumChannels();
        for (int s = 0; s < fc.bufferNumSamples; ++s)
        {
            const double b = beatPos + static_cast<double> (s) * beatsPerSample;
            float env = 1.0f;

            if (m == 0) // 1/4 Sidechain Pump (fast dip on downbeat, musical exponential recovery)
            {
                const double frac = b - std::floor (b);
                const float curve = static_cast<float> (std::pow (juce::jlimit (0.0, 1.0, frac), 0.55));
                env = (1.0f - d) + d * curve;
            }
            else if (m == 1) // 2-Bar Slow Breathe LFO (8 beats per full cycle)
            {
                const double cyc = (b / 8.0) - std::floor (b / 8.0);
                const float lfo = 0.5f + 0.5f * static_cast<float> (std::sin (cyc * juce::MathConstants<double>::twoPi));
                env = (1.0f - d * 0.65f) + (d * 0.65f) * lfo;
            }
            else // 1/8 Rhythmic Pulse
            {
                const double frac = (b * 2.0) - std::floor (b * 2.0);
                const float pulse = 0.5f - 0.5f * static_cast<float> (std::cos (frac * juce::MathConstants<double>::twoPi));
                env = (1.0f - d * 0.85f) + (d * 0.85f) * pulse;
            }

            for (int ch = 0; ch < numCh; ++ch)
                fc.destBuffer->getWritePointer (ch)[fc.bufferStartSample + s] *= env;
        }

        if (! fc.isPlaying)
            freePhase = std::fmod (beatPos + static_cast<double> (fc.bufferNumSamples) * beatsPerSample, 64.0);
    }

    juce::CachedValue<int>   mode;
    juce::CachedValue<float> depth;
    te::AutomatableParameter::Ptr depthParam;

private:
    double sr = 48000.0;
    double freePhase = 0.0;
};

inline const char* ProsodyModulatorPlugin::xmlTypeName = "ProsodyModulatorPlugin";
