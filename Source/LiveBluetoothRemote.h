#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <functional>
#include <memory>

/**
 * Native macOS CoreBluetooth Low Energy (BLE GATT) Stage Remote Server.
 * Allows Samsung Fold / Samsung Tab Ultra (or any BLE remote app) to connect
 * directly to TabLogic Live over Bluetooth with ZERO Wi-Fi required!
 *
 * GATT Profile:
 *  - Service UUID: 7A810001-4C55-4B45-4441-574C49564500 ("TabLogic Live")
 *  - Command Char: 7A810002-4C55-4B45-4441-574C49564500 (Write / WriteWithoutResponse)
 *                  UTF-8 payload: "cmd:arg1:arg2" (newline-separated batches supported)
 *  - State Char:   7A810003-4C55-4B45-4441-574C49564500 (Read / Notify)
 *                  Framed UTF-8 JSON: 0x02 + JSON bytes + 0x03, auto-chunked to MTU
 */
class LiveBluetoothRemote
{
public:
    LiveBluetoothRemote();
    ~LiveBluetoothRemote();

    void startAdvertising();
    void stopAdvertising();

    bool isAdvertising() const noexcept;
    int getConnectedClientCount() const noexcept;
    juce::String getStatusText() const;

    /** Push latest compact JSON state snapshot to subscribed Bluetooth tablets. */
    void updateStateJson (const juce::String& json, bool forceNotify = false);

    /** Dispatched safely on the JUCE Message Thread whenever the tablet sends a command. */
    std::function<void (const juce::String& cmd, const juce::String& arg1, const juce::String& arg2)> onCommand;

    struct Impl;

private:
    std::unique_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveBluetoothRemote)
};
