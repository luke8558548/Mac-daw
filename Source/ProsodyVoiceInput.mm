#if defined(__APPLE__)
#import <Foundation/Foundation.h>
#import <AVFoundation/AVFoundation.h>
#import <Speech/Speech.h>
#endif

#include "ProsodyVoiceInput.h"

#if JUCE_MAC
#include <atomic>

struct ProsodyVoiceInput::Impl
{
    ProsodyVoiceInput* owner = nullptr;
    AVAudioEngine* audioEngine = nil;
    SFSpeechRecognizer* recognizer = nil;
    SFSpeechAudioBufferRecognitionRequest* request = nil;
    SFSpeechRecognitionTask* task = nil;
    std::atomic<bool> listening { false };
    std::atomic<bool> alive { true };
    juce::String latestTranscript;

    void notifyState (bool isOn, const juce::String& msg)
    {
        auto* o = owner;
        auto* flag = &alive;
        juce::MessageManager::callAsync ([o, flag, isOn, msg]
        {
            if (o != nullptr && flag->load() && o->onStateChanged)
                o->onStateChanged (isOn, msg);
        });
    }

    void notifyPartial (const juce::String& txt)
    {
        auto* o = owner;
        auto* flag = &alive;
        juce::MessageManager::callAsync ([o, flag, txt]
        {
            if (o != nullptr && flag->load() && o->onPartialTranscript)
                o->onPartialTranscript (txt);
        });
    }

    void notifyFinal (const juce::String& txt)
    {
        auto* o = owner;
        auto* flag = &alive;
        juce::MessageManager::callAsync ([o, flag, txt]
        {
            if (o != nullptr && flag->load() && o->onFinalTranscript)
                o->onFinalTranscript (txt);
        });
    }

    void beginEngineCapture()
    {
        @autoreleasepool
        {
            if (recognizer == nil)
                recognizer = [[SFSpeechRecognizer alloc] initWithLocale:[NSLocale currentLocale]];

            if (recognizer == nil || ! recognizer.isAvailable)
            {
                listening.store (false);
                notifyState (false, "macOS Speech Recognition unavailable (check System Settings -> Keyboard -> Dictation)");
                return;
            }

            audioEngine = [[AVAudioEngine alloc] init];
            request = [[SFSpeechAudioBufferRecognitionRequest alloc] init];
            request.shouldReportPartialResults = YES;
            if (@available(macOS 10.15, *))
            {
                if (recognizer.supportsOnDeviceRecognition)
                    request.requiresOnDeviceRecognition = NO; // allow best accuracy with fast fallback
            }

            AVAudioInputNode* inputNode = audioEngine.inputNode;
            AVAudioFormat* recFormat = [inputNode outputFormatForBus:0];
            if (recFormat == nil || recFormat.channelCount == 0 || recFormat.sampleRate <= 0.0)
            {
                listening.store (false);
                notifyState (false, "No microphone input detected for Voice Copilot.");
                audioEngine = nil;
                request = nil;
                return;
            }

            SFSpeechAudioBufferRecognitionRequest* reqRef = request;
            [inputNode removeTapOnBus:0];
            [inputNode installTapOnBus:0
                            bufferSize:1024
                                format:recFormat
                                 block:^(AVAudioPCMBuffer* buffer, AVAudioTime* when) {
                                     (void) when;
                                     if (reqRef != nil && buffer != nil)
                                         [reqRef appendAudioPCMBuffer:buffer];
                                 }];

            NSError* err = nil;
            [audioEngine prepare];
            if (! [audioEngine startAndReturnError:&err])
            {
                listening.store (false);
                juce::String errTxt = err ? juce::String::fromUTF8 ([err.localizedDescription UTF8String]) : "Audio engine start failed";
                notifyState (false, "Mic error: " + errTxt);
                [inputNode removeTapOnBus:0];
                audioEngine = nil;
                request = nil;
                return;
            }

            latestTranscript.clear();
            listening.store (true);
            notifyState (true, "Listening... speak your command, then click Mic again (or pause)!");

            Impl* selfPtr = this;
            task = [recognizer recognitionTaskWithRequest:request
                                            resultHandler:^(SFSpeechRecognitionResult* result, NSError* error) {
                if (! selfPtr->alive.load())
                    return;

                if (result != nil)
                {
                    NSString* best = result.bestTranscription.formattedString;
                    const juce::String txt = best ? juce::String::fromUTF8 ([best UTF8String]) : juce::String();
                    selfPtr->latestTranscript = txt;
                    selfPtr->notifyPartial (txt);

                    if (result.isFinal)
                    {
                        selfPtr->stopInternal (false);
                        if (txt.trim().isNotEmpty())
                            selfPtr->notifyFinal (txt.trim());
                    }
                }
                if (error != nil && selfPtr->listening.load())
                {
                    const juce::String captured = selfPtr->latestTranscript.trim();
                    selfPtr->stopInternal (false);
                    if (captured.isNotEmpty())
                        selfPtr->notifyFinal (captured);
                }
            }];
        }
    }

    void stopInternal (bool emitFinalIfAny)
    {
        const bool wasOn = listening.exchange (false);
        const juce::String captured = latestTranscript.trim();

        @autoreleasepool
        {
            if (audioEngine != nil)
            {
                if (audioEngine.isRunning)
                    [audioEngine stop];
                if (audioEngine.inputNode != nil)
                    [audioEngine.inputNode removeTapOnBus:0];
                audioEngine = nil;
            }
            if (request != nil)
            {
                [request endAudio];
                request = nil;
            }
            if (task != nil)
            {
                [task cancel];
                task = nil;
            }
        }

        if (wasOn)
        {
            notifyState (false, captured.isNotEmpty() ? "Voice captured." : "Voice ready.");
            if (emitFinalIfAny && captured.isNotEmpty())
                notifyFinal (captured);
        }
    }

    bool start()
    {
        if (listening.load())
            return true;

        @autoreleasepool
        {
            const SFSpeechRecognizerAuthorizationStatus st = [SFSpeechRecognizer authorizationStatus];
            if (st == SFSpeechRecognizerAuthorizationStatusAuthorized)
            {
                beginEngineCapture();
                return true;
            }
            if (st == SFSpeechRecognizerAuthorizationStatusDenied || st == SFSpeechRecognizerAuthorizationStatusRestricted)
            {
                notifyState (false, "Enable Speech Recognition for Prosody in macOS System Settings -> Privacy & Security.");
                return false;
            }

            Impl* selfPtr = this;
            notifyState (false, "Requesting macOS Speech Recognition permission...");
            [SFSpeechRecognizer requestAuthorization:^(SFSpeechRecognizerAuthorizationStatus newStatus) {
                if (! selfPtr->alive.load())
                    return;
                juce::MessageManager::callAsync ([selfPtr, newStatus]
                {
                    if (! selfPtr->alive.load()) return;
                    if (newStatus == SFSpeechRecognizerAuthorizationStatusAuthorized)
                        selfPtr->beginEngineCapture();
                    else
                        selfPtr->notifyState (false, "Speech permission denied - you can still type commands anytime.");
                });
            }];
            return true;
        }
    }
};

ProsodyVoiceInput::ProsodyVoiceInput()
    : impl (std::make_unique<Impl>())
{
    impl->owner = this;
}

ProsodyVoiceInput::~ProsodyVoiceInput()
{
    impl->alive.store (false);
    impl->stopInternal (false);
}

bool ProsodyVoiceInput::startListening() { return impl->start(); }
void ProsodyVoiceInput::stopListening()  { impl->stopInternal (true); }
bool ProsodyVoiceInput::isListening() const noexcept { return impl->listening.load(); }

#else
struct ProsodyVoiceInput::Impl {};
ProsodyVoiceInput::ProsodyVoiceInput() : impl (std::make_unique<Impl>()) {}
ProsodyVoiceInput::~ProsodyVoiceInput() = default;
bool ProsodyVoiceInput::startListening() { return false; }
void ProsodyVoiceInput::stopListening() {}
bool ProsodyVoiceInput::isListening() const noexcept { return false; }
#endif
