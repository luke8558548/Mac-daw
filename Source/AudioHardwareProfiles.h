#pragma once

#include <JuceHeader.h>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
 * Multi-Channel CoreAudio Hardware Profiles for Prosody Studio & Prosody Stage:
 *  - Home Studio: Focusrite Clarett 8PreX (8 mic/line preamps + ADAT, up to 18in/18out)
 *  - Church Live / Multitrack: Behringer 8-Ch Unit (UMC1820 / XR18 / X32 / X-USB / WING)
 *  - Portable: MacBook Built-In Audio
 *
 * Unlocks full 8-18 channel I/O (instead of Tracktion's default 2-channel stereo cap),
 * enables individual mono preamps (Ch 1..8+) for simultaneous multitrack recording, and
 * keeps multi-output Stage buses (FOH 1-2 / IEM 3-4 / Stems 5-6 / Aux 7-8) live!
 */
namespace ProsodyAudioHardware
{
    enum class RigProfile
    {
        Auto = 0,
        HomeFocusriteClarett8PreX,
        ChurchBehringer8Ch,
        PortableBuiltIn
    };

    struct InterfaceSummary
    {
        juce::String deviceName { "Built-In Audio" };
        RigProfile   detectedRig { RigProfile::PortableBuiltIn };
        juce::String rigBadge   { "MacBook Built-In" };
        int          numInputs  { 0 };
        int          numOutputs { 0 };
        double       sampleRate { 48000.0 };
        int          bufferSize { 256 };

        juce::String toShortBadge() const
        {
            return rigBadge + " (" + juce::String (numInputs) + "in/" + juce::String (numOutputs) + "out)";
        }
    };

    inline RigProfile detectRigFromName (const juce::String& name)
    {
        const auto lo = name.toLowerCase();
        if (lo.contains ("clarett") || lo.contains ("focusrite") || lo.contains ("8pre"))
            return RigProfile::HomeFocusriteClarett8PreX;
        if (lo.contains ("behringer") || lo.contains ("umc") || lo.contains ("x32")
            || lo.contains ("x-usb") || lo.contains ("xr18") || lo.contains ("xr16")
            || lo.contains ("x18") || lo.contains ("wing") || lo.contains ("u-phoria")
            || lo.contains ("m32"))
            return RigProfile::ChurchBehringer8Ch;
        return RigProfile::PortableBuiltIn;
    }

    inline juce::String rigProfileDisplayName (RigProfile p)
    {
        switch (p)
        {
            case RigProfile::HomeFocusriteClarett8PreX: return "Home: Focusrite Clarett 8PreX";
            case RigProfile::ChurchBehringer8Ch:        return "Church: Behringer 8-Ch";
            case RigProfile::PortableBuiltIn:           return "MacBook Built-In";
            case RigProfile::Auto:                      return "Auto-Detected Audio Interface";
        }
        return "Audio Interface";
    }

    inline InterfaceSummary getActiveInterfaceSummary (te::Engine& engine)
    {
        InterfaceSummary s;
        if (auto* dev = engine.getDeviceManager().deviceManager.getCurrentAudioDevice())
        {
            s.deviceName = dev->getName();
            s.detectedRig = detectRigFromName (s.deviceName);
            if (s.detectedRig == RigProfile::HomeFocusriteClarett8PreX)
                s.rigBadge = "Home: Clarett 8PreX";
            else if (s.detectedRig == RigProfile::ChurchBehringer8Ch)
                s.rigBadge = "Church: Behringer 8-Ch";
            else if (dev->getActiveInputChannels().countNumberOfSetBits() >= 4
                     || dev->getActiveOutputChannels().countNumberOfSetBits() >= 4)
                s.rigBadge = s.deviceName.substring (0, 22);
            else
                s.rigBadge = "Built-In Audio";

            s.numInputs  = dev->getActiveInputChannels().countNumberOfSetBits();
            s.numOutputs = dev->getActiveOutputChannels().countNumberOfSetBits();
            s.sampleRate = dev->getCurrentSampleRate();
            s.bufferSize = dev->getCurrentBufferSizeSamples();
        }
        return s;
    }

    /** Enables all wave inputs & outputs, keeps outputs as Stereo Pairs (Out 1+2...), and sets mono preamps when >= 4 inputs exist. */
    inline void configureWaveChannelsForCurrentDevice (te::Engine& engine, bool forceMonoPreamps = false)
    {
        auto& dm = engine.getDeviceManager();

        // Guard against a multi-channel interface (e.g. Clarett 8PreX) having only Output 1 (Left) active!
        if (auto* dev = dm.deviceManager.getCurrentAudioDevice())
        {
            const int availOut  = dev->getOutputChannelNames().size();
            const int activeOut = dev->getActiveOutputChannels().countNumberOfSetBits();
            if (availOut >= 2 && (activeOut < 2 || ! dev->getActiveOutputChannels()[0] || ! dev->getActiveOutputChannels()[1]))
            {
                auto setup = dm.deviceManager.getAudioDeviceSetup();
                setup.useDefaultOutputChannels = false;
                setup.outputChannels.setBit (0, true);
                setup.outputChannels.setBit (1, true);
                dm.deviceManager.setAudioDeviceSetup (setup, true);
            }
        }

        dm.rescanWaveDeviceList();

        int activeInCount = 0;
        int activeOutCount = 0;
        if (auto* dev = dm.deviceManager.getCurrentAudioDevice())
        {
            activeInCount  = dev->getActiveInputChannels().countNumberOfSetBits();
            activeOutCount = dev->getActiveOutputChannels().countNumberOfSetBits();
        }

        if (forceMonoPreamps || activeInCount >= 4)
            dm.setAllWaveInputsToNumChannels (1); // Individual mono preamps: In 1, In 2, ... In 8+

        // CRITICAL: Always pair hardware outputs as Stereo Pairs (Out 1+2, Out 3+4...) so audio NEVER plays Left-ear-only!
        if (activeOutCount >= 2)
            dm.setAllWaveOutputsToNumChannels (2);

        for (auto* wi : dm.getWaveInputDevices())
            if (wi != nullptr)
            {
                dm.setDeviceEnabled (*wi, true);
                // Default to Overlay merge mode so recording over existing audio NEVER deletes earlier takes!
                const auto modes = te::WaveInputDevice::getMergeModes();
                if (! modes.isEmpty())
                    wi->setMergeMode (modes[0]);
            }

        te::WaveOutputDevice* mainStereoOut = nullptr;
        for (auto* wo : dm.getWaveOutputDevices())
        {
            if (wo == nullptr) continue;
            dm.setDeviceEnabled (*wo, true);
            const auto chs = wo->getChannels();
            if (chs.size() == 2 && chs[0].indexInDevice == 0 && chs[1].indexInDevice == 1)
                mainStereoOut = wo;
            else if (mainStereoOut == nullptr && chs.size() == 2)
                mainStereoOut = wo;
        }

        if (mainStereoOut != nullptr && dm.getDefaultWaveOutDeviceID() != mainStereoOut->getDeviceID())
            dm.setDefaultWaveOutDevice (mainStereoOut->getDeviceID());
    }

    /** Safe runtime guard called when an audio device starts/switches (e.g. plugging in Focusrite Clarett). */
    inline void ensureStereoOutputActive (te::Engine& engine, te::Edit* edit = nullptr)
    {
        auto& dm = engine.getDeviceManager();
        auto* dev = dm.deviceManager.getCurrentAudioDevice();
        if (dev == nullptr) return;

        const int availOut  = dev->getOutputChannelNames().size();
        const int activeOut = dev->getActiveOutputChannels().countNumberOfSetBits();
        auto* curDefOut = dm.getDefaultWaveOutDevice();
        const bool needsStereoFix = (availOut >= 2)
            && (activeOut < 2
                || ! dev->getActiveOutputChannels()[0]
                || ! dev->getActiveOutputChannels()[1]
                || curDefOut == nullptr
                || ! curDefOut->isEnabled()
                || curDefOut->getChannels().size() != 2);

        if (needsStereoFix)
        {
            configureWaveChannelsForCurrentDevice (engine, false);
            if (edit != nullptr)
                edit->restartPlayback();
        }
    }

    /** Initializes Tracktion DeviceManager with up to 18in / 18out (safely clamped on smaller interfaces). */
    inline InterfaceSummary initialiseMultiChannelAudio (te::Engine& engine, int maxChannels = 18)
    {
        auto& dm = engine.getDeviceManager();
        dm.initialise (maxChannels, maxChannels);

        // Ensure all available input & output channels (up to maxChannels) are active on multi-ch hardware
        if (auto* dev = dm.deviceManager.getCurrentAudioDevice())
        {
            const int availIn  = juce::jmin (maxChannels, dev->getInputChannelNames().size());
            const int availOut = juce::jmin (maxChannels, dev->getOutputChannelNames().size());
            const int activeIn = dev->getActiveInputChannels().countNumberOfSetBits();
            const int activeOut = dev->getActiveOutputChannels().countNumberOfSetBits();

            if ((availIn > activeIn && availIn >= 4) || (availOut > activeOut && availOut >= 4))
            {
                auto setup = dm.deviceManager.getAudioDeviceSetup();
                setup.useDefaultInputChannels = false;
                setup.useDefaultOutputChannels = false;
                setup.inputChannels.clear();
                setup.outputChannels.clear();
                setup.inputChannels.setRange (0, availIn, true);
                setup.outputChannels.setRange (0, availOut, true);
                dm.deviceManager.setAudioDeviceSetup (setup, true);
            }
        }

        configureWaveChannelsForCurrentDevice (engine, false);
        return getActiveInterfaceSummary (engine);
    }

    /** Switches inputs between Individual Mono Preamps (Ch 1-8+) and Stereo Pairs (1-2, 3-4...). */
    inline void setInputChannelGrouping (te::Engine& engine, bool monoPreamps, juce::String* outStatus = nullptr)
    {
        auto& dm = engine.getDeviceManager();
        dm.setAllWaveInputsToNumChannels (monoPreamps ? 1u : 2u);
        for (auto* wi : dm.getWaveInputDevices())
            if (wi != nullptr)
            {
                dm.setDeviceEnabled (*wi, true);
                // Default to Overlay merge mode so recording over existing audio NEVER deletes earlier takes!
                const auto modes = te::WaveInputDevice::getMergeModes();
                if (! modes.isEmpty())
                    wi->setMergeMode (modes[0]);
            }
        if (outStatus != nullptr)
            *outStatus = monoPreamps
                ? ("Audio Inputs set to Individual Mono Preamps (" + juce::String (dm.getNumWaveInDevices()) + " channels)")
                : ("Audio Inputs set to Stereo Pairs (" + juce::String (dm.getNumWaveInDevices()) + " pairs)");
    }

    /**
     * Switches CoreAudio to Luke's Home Studio (Focusrite Clarett 8PreX),
     * Church (Behringer 8-Ch), or MacBook Built-In interface with full multi-channel I/O enabled.
     */
    inline bool switchToRigProfile (te::Engine& engine, RigProfile target, juce::String* outStatus = nullptr)
    {
        auto& dm = engine.getDeviceManager();
        auto* devType = dm.deviceManager.getCurrentDeviceTypeObject();
        if (devType == nullptr)
        {
            if (outStatus != nullptr) *outStatus = "No CoreAudio device driver available.";
            return false;
        }
        devType->scanForDevices();
        const auto inDevs  = devType->getDeviceNames (true);
        const auto outDevs = devType->getDeviceNames (false);

        auto matchesProfile = [target] (const juce::String& name) -> bool
        {
            const auto detected = detectRigFromName (name);
            if (target == RigProfile::HomeFocusriteClarett8PreX)
                return detected == RigProfile::HomeFocusriteClarett8PreX;
            if (target == RigProfile::ChurchBehringer8Ch)
                return detected == RigProfile::ChurchBehringer8Ch;
            if (target == RigProfile::PortableBuiltIn)
                return name.containsIgnoreCase ("MacBook") || name.containsIgnoreCase ("Built-in")
                       || name.containsIgnoreCase ("Speakers") || name.containsIgnoreCase ("Microphone");
            return false;
        };

        if (target == RigProfile::Auto)
        {
            // Prefer Focusrite Clarett 8PreX or Behringer 8-Ch if plugged in!
            if (switchToRigProfile (engine, RigProfile::HomeFocusriteClarett8PreX, outStatus)) return true;
            if (switchToRigProfile (engine, RigProfile::ChurchBehringer8Ch, outStatus))        return true;
            configureWaveChannelsForCurrentDevice (engine, false);
            if (outStatus != nullptr)
                *outStatus = "Active Interface: " + getActiveInterfaceSummary (engine).toShortBadge();
            return true;
        }

        juce::String chosenIn, chosenOut;
        for (const auto& d : inDevs)  if (matchesProfile (d)) { chosenIn  = d; break; }
        for (const auto& d : outDevs) if (matchesProfile (d)) { chosenOut = d; break; }

        if (chosenIn.isEmpty() && chosenOut.isEmpty())
        {
            if (outStatus != nullptr)
                *outStatus = rigProfileDisplayName (target) + " not currently connected via USB/Thunderbolt.";
            return false;
        }

        auto setup = dm.deviceManager.getAudioDeviceSetup();
        if (chosenIn.isNotEmpty())  setup.inputDeviceName  = chosenIn;
        if (chosenOut.isNotEmpty()) setup.outputDeviceName = chosenOut;
        setup.sampleRate = 48000.0;
        setup.bufferSize = (target == RigProfile::PortableBuiltIn) ? 256 : 128;
        setup.useDefaultInputChannels = false;
        setup.useDefaultOutputChannels = false;
        setup.inputChannels.clear();
        setup.outputChannels.clear();
        const int chCount = (target == RigProfile::PortableBuiltIn) ? 2 : 18;
        setup.inputChannels.setRange (0, chCount, true);
        setup.outputChannels.setRange (0, chCount, true);

        const auto err = dm.deviceManager.setAudioDeviceSetup (setup, true);
        if (err.isNotEmpty())
        {
            if (outStatus != nullptr) *outStatus = "Could not switch audio interface: " + err;
            return false;
        }

        configureWaveChannelsForCurrentDevice (engine, target != RigProfile::PortableBuiltIn);
        const auto sum = getActiveInterfaceSummary (engine);
        if (outStatus != nullptr)
            *outStatus = "Switched to " + sum.toShortBadge() + " @ "
                         + juce::String (static_cast<int> (sum.sampleRate / 1000.0)) + "kHz / "
                         + juce::String (sum.bufferSize) + " buf";
        return true;
    }

    /** Records the active audio interface rig into the Edit so moving Home <-> Church detects rig changes! */
    inline void recordSessionRigProfile (te::Engine& engine, te::Edit& edit)
    {
        const auto sum = getActiveInterfaceSummary (engine);
        edit.state.setProperty ("savedRigProfile", static_cast<int> (sum.detectedRig), nullptr);
        edit.state.setProperty ("savedRigName", sum.rigBadge, nullptr);
    }

    /** Returns true if this session was last saved on a different hardware rig (e.g. Clarett 8PreX vs Behringer 8-Ch). */
    inline bool checkRigMismatch (te::Engine& engine, te::Edit& edit, juce::String* outWarning = nullptr)
    {
        if (! edit.state.hasProperty ("savedRigProfile"))
            return false;
        const auto savedRig = static_cast<RigProfile> (static_cast<int> (edit.state.getProperty ("savedRigProfile", 0)));
        const auto savedName = edit.state.getProperty ("savedRigName", "").toString();
        const auto active = getActiveInterfaceSummary (engine);
        if (savedRig == RigProfile::Auto || savedRig == active.detectedRig)
            return false;
        if (outWarning != nullptr)
            *outWarning = "Session saved on " + (savedName.isNotEmpty() ? savedName : rigProfileDisplayName (savedRig))
                          + " -> active interface is " + active.rigBadge
                          + " (File -> Audio Interface Rig -> Auto-Remap Inputs Ch 1-8).";
        return true;
    }

    /**
     * 1-Click Hardware Input Auto-Remap (Home Focusrite Clarett 8PreX <-> Church Behringer 8-Ch <-> Built-In):
     * Assigns each Audio track's live input device cleanly across the currently connected WaveInputDevices (Ch 1..8+).
     */
    inline int remapAudioInputsToActiveRig (te::Engine& engine, te::Edit& edit, juce::String* outSummary = nullptr)
    {
        configureWaveChannelsForCurrentDevice (engine, false);
        edit.getTransport().ensureContextAllocated();

        juce::Array<te::InputDeviceInstance*> waveIns;
        if (auto* ctx = edit.getCurrentPlaybackContext())
            for (auto* inst : ctx->getAllInputs())
                if (inst != nullptr && inst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
                    waveIns.add (inst);

        if (waveIns.isEmpty())
        {
            for (auto* inst : edit.getAllInputDevices())
                if (inst != nullptr && inst->getInputDevice().getDeviceType() == te::InputDevice::waveDevice)
                    waveIns.add (inst);
        }

        int mappedCount = 0;
        int audioSlotIdx = 0;
        for (auto* tr : te::getAudioTracks (edit))
        {
            if (tr == nullptr) continue;
            if (static_cast<bool> (tr->state.getProperty ("isAuxBus", false))) continue;
            if (tr->state.getProperty ("trackKind").toString() != "audio") continue;

            const int prefCh = static_cast<int> (tr->state.getProperty ("preferredInputCh", audioSlotIdx));
            tr->state.setProperty ("preferredInputCh", prefCh, nullptr);
            ++audioSlotIdx;

            if (! waveIns.isEmpty())
            {
                auto* targetIn = waveIns[prefCh % waveIns.size()];
                const auto res = targetIn->setTarget (tr->itemID, true, &edit.getUndoManager(), 0);
                juce::ignoreUnused (res);
                ++mappedCount;
            }
        }

        recordSessionRigProfile (engine, edit);
        const auto sum = getActiveInterfaceSummary (engine);
        if (outSummary != nullptr)
            *outSummary = "Auto-remapped " + juce::String (mappedCount) + " audio track(s) to "
                          + sum.toShortBadge() + " (" + juce::String (waveIns.size()) + " live input(s))";
        return mappedCount;
    }
}
