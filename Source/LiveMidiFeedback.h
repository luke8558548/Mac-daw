#pragma once

#include <JuceHeader.h>
#include "LiveMidiMapper.h"

#include <array>
#include <memory>
#include <vector>

/**
 * Bidirectional Hardware MIDI Output Feedback for Prosody Stage:
 *  - Opens connected hardware MIDI Outputs (Novation Launch Control XL 3, Roland JUNO-DS88,
 *    Nektar, Korg nanoKONTROL2, Arturia KeyLab) automatically.
 *  - Mirrors live Stage state (Layers ON/M, Scenes A/A+B/B, Drone ON/OFF, Macros, FX Knobs)
 *    back to hardware encoder LED rings & RGB buttons over MIDI CC!
 *  - Generates clean Novation Launch Control XL 3 SysEx OLED header/status packets.
 */
class LiveHardwareMidiFeedback
{
public:
    static LiveHardwareMidiFeedback& instance()
    {
        static LiveHardwareMidiFeedback inst;
        return inst;
    }

    void refreshDevices()
    {
        outputs.clear();
        connectedNames.clear();
        const auto devs = juce::MidiOutput::getAvailableDevices();
        for (const auto& d : devs)
        {
            const auto low = d.name.toLowerCase();
            if (low.contains ("novation") || low.contains ("launch control") || low.contains ("xl 3")
                || low.contains ("juno") || low.contains ("roland") || low.contains ("nektar")
                || low.contains ("nanokontrol") || low.contains ("keylab") || low.contains ("arturia"))
            {
                if (auto out = juce::MidiOutput::openDevice (d.identifier))
                {
                    connectedNames.add (d.name);
                    outputs.push_back (std::move (out));
                }
            }
        }
    }

    int getConnectedOutputCount() const noexcept { return static_cast<int> (outputs.size()); }
    juce::StringArray getConnectedDeviceNames() const { return connectedNames; }

    /** Builds a clean Novation Launch Control XL 3 SysEx text packet (also verifiable in SelfTest!). */
    static juce::MidiMessage buildLaunchControlOledSysEx (const juce::String& line1, const juce::String& line2)
    {
        juce::MemoryBlock mb;
        // Novation Manufacturer ID (00 20 29) + Launch Control XL 3 Device Family (02 15) + OLED Display Command (06)
        const uint8_t hdr[] = { 0x00, 0x20, 0x29, 0x02, 0x15, 0x06, 0x01 };
        mb.append (hdr, sizeof (hdr));
        const auto s1 = line1.substring (0, 20).toRawUTF8();
        mb.append (s1, std::strlen (s1));
        const uint8_t sep = 0x00;
        mb.append (&sep, 1);
        const auto s2 = line2.substring (0, 20).toRawUTF8();
        mb.append (s2, std::strlen (s2));
        mb.append (&sep, 1);
        return juce::MidiMessage::createSysExMessage (mb.getData(), static_cast<int> (mb.getSize()));
    }

    void sendCc (int cc, float norm0to1, int channel = 1)
    {
        if (cc < 0 || cc > 127) return;
        const int val = juce::jlimit (0, 127, juce::roundToInt (norm0to1 * 127.0f));
        if (lastSentCc[static_cast<size_t> (cc)] == val) return;
        lastSentCc[static_cast<size_t> (cc)] = val;

        if (outputs.empty()) return;
        const auto msg = juce::MidiMessage::controllerEvent (juce::jlimit (1, 16, channel), cc, val);
        for (auto& out : outputs)
            if (out != nullptr)
                out->sendMessageNow (msg);
    }

    void sendTargetFeedback (const juce::String& targetId, float norm0to1)
    {
        const auto maps = StageMidiMapper::instance().getAllMappings();
        for (const auto& m : maps)
            if (m.targetId == targetId)
                sendCc (m.ccNumber, norm0to1, m.channel > 0 ? m.channel : 1);
    }

    void sendOledUpdate (const juce::String& title, const juce::String& subtitle)
    {
        if (outputs.empty()) return;
        const auto sysex = buildLaunchControlOledSysEx (title, subtitle);
        for (size_t i = 0; i < outputs.size(); ++i)
        {
            if (outputs[i] != nullptr && i < static_cast<size_t> (connectedNames.size())
                && (connectedNames[static_cast<int> (i)].containsIgnoreCase ("novation")
                    || connectedNames[static_cast<int> (i)].containsIgnoreCase ("launch control")))
            {
                outputs[i]->sendMessageNow (sysex);
            }
        }
    }

    void resetCache()
    {
        lastSentCc.fill (-1);
    }

private:
    LiveHardwareMidiFeedback() { lastSentCc.fill (-1); }

    std::vector<std::unique_ptr<juce::MidiOutput>> outputs;
    juce::StringArray connectedNames;
    std::array<int, 128> lastSentCc {};
};
