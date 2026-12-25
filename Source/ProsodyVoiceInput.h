#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>

/**
 * Native macOS Speech-to-Text Voice Input (Apple Speech.framework + AVAudioEngine):
 *  - Tap Mic to speak naturally into Prosody Studio or Prosody Stage AI Copilot!
 *  - Streams live partial transcript as you speak and commits the final transcript cleanly
 *    onto the JUCE Message Thread.
 *  - Releases AVAudioEngine immediately when stopped so your Focusrite/Behringer audio I/O stays clean.
 */
class ProsodyVoiceInput
{
public:
    ProsodyVoiceInput();
    ~ProsodyVoiceInput();

    bool startListening();
    void stopListening();
    bool isListening() const noexcept;

    /** Called on JUCE Message Thread with live partial text while speaking. */
    std::function<void (const juce::String&)> onPartialTranscript;
    /** Called on JUCE Message Thread with final committed transcript when stopped or finalized. */
    std::function<void (const juce::String&)> onFinalTranscript;
    /** Called on JUCE Message Thread whenever listening state or status message changes. */
    std::function<void (bool listening, const juce::String& statusMsg)> onStateChanged;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProsodyVoiceInput)
};
