/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#import <AVFoundation/AVFoundation.h>
#import <AppKit/AppKit.h>
#include <CoreAudio/CoreAudio.h>
#include <dlfcn.h>
#include <mutex>
#include <vector>

#include "MicrophonePermission.h"
#include "../AudioDiagnostics.h"
#include "IdleReleaseController.h"

namespace MicrophonePermission
{
    namespace
    {
        // AVCaptureDevice doesn't notice an answer given to the question CoreAudio asks, nor, it
        // seems, one taken away while Curve runs, so macOS's own record is read instead: 0 allowed,
        // 1 denied, 2 not asked. AVCaptureDevice is the fallback if that's ever unavailable.
        using PreflightFunction = int (*) (CFStringRef service, CFDictionaryRef options);

        PreflightFunction getPreflight()
        {
            static const PreflightFunction preflight = []() -> PreflightFunction
            {
                if (void* tcc = dlopen ("/System/Library/PrivateFrameworks/TCC.framework/TCC", RTLD_LAZY))
                    return (PreflightFunction) dlsym (tcc, "TCCAccessPreflight");

                return nullptr;
            }();

            return preflight;
        }

        std::mutex mutex;
        bool asking = false;
        bool gaveUp = false; // answered, yet still reads as not asked: nothing more to wait for
        std::vector<std::function<void()>> waiting;

        bool readsAsUndetermined()
        {
            if (auto* preflight = getPreflight())
                return preflight (CFSTR ("kTCCServiceMicrophone"), nullptr) == 2;

            return [AVCaptureDevice authorizationStatusForMediaType: AVMediaTypeAudio] == AVAuthorizationStatusNotDetermined;
        }

        // The Mac's own microphone, if it has one: always there, unlike an interface just after wake
        AudioObjectID findBuiltInInput()
        {
            AudioObjectPropertyAddress address { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            UInt32 size = 0;

            if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &address, 0, nullptr, &size) != noErr || size == 0)
                return 0;

            std::vector<AudioObjectID> devices (size / sizeof (AudioObjectID));

            if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &address, 0, nullptr, &size, devices.data()) != noErr)
                return 0;

            for (const auto device : devices)
            {
                UInt32 transport = 0, transportSize = sizeof (transport);
                AudioObjectPropertyAddress transportAddress { kAudioDevicePropertyTransportType, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };

                if (AudioObjectGetPropertyData (device, &transportAddress, 0, nullptr, &transportSize, &transport) != noErr
                    || transport != kAudioDeviceTransportTypeBuiltIn)
                    continue;

                AudioObjectPropertyAddress streamsAddress { kAudioDevicePropertyStreams, kAudioObjectPropertyScopeInput, kAudioObjectPropertyElementMain };
                UInt32 streamsSize = 0;

                if (AudioObjectGetPropertyDataSize (device, &streamsAddress, 0, nullptr, &streamsSize) == noErr && streamsSize > 0)
                    return device;
            }

            return 0;
        }

        void answered ([[maybe_unused]] bool granted)
        {
            const bool stillUndetermined = readsAsUndetermined();

            CURVE_AUDIO_LOG ("[MicrophonePermission] answered: granted=%d%s", (int) granted,
                             stillUndetermined ? " (still reads as not asked: no longer waited for)" : "");

            std::vector<std::function<void()>> toCall;
            {
                const std::lock_guard<std::mutex> lockHeld (mutex);
                asking = false;
                gaveUp = gaveUp || stillUndetermined; // else everything waiting would ask again at once, forever
                toCall.swap (waiting);
            }

            for (auto& callback : toCall)
                if (callback != nullptr)
                    callback();
        }
    }

    bool isUndetermined()
    {
        {
            const std::lock_guard<std::mutex> lockHeld (mutex);

            if (gaveUp)
                return false;
        }

        return readsAsUndetermined();
    }

    bool isDenied()
    {
        if (auto* preflight = getPreflight())
            return preflight (CFSTR ("kTCCServiceMicrophone"), nullptr) == 1;

        const auto status = [AVCaptureDevice authorizationStatusForMediaType: AVMediaTypeAudio];
        return status == AVAuthorizationStatusDenied || status == AVAuthorizationStatusRestricted;
    }

    void openSettings()
    {
        if (NSURL* url = [NSURL URLWithString: @"x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone"])
            [[NSWorkspace sharedWorkspace] openURL: url];
    }

    bool askIfUndetermined (std::function<void()> onAnswered)
    {
        if (! isUndetermined())
            return false;

        {
            const std::lock_guard<std::mutex> lockHeld (mutex);

            if (gaveUp)    // since isUndetermined(), on another thread
                return false;

            waiting.push_back (std::move (onAnswered));

            if (asking)
                return true;

            asking = true;
        }

        CURVE_AUDIO_LOG ("[MicrophonePermission] not yet asked: asking before opening an input");

        [AVCaptureDevice requestAccessForMediaType: AVMediaTypeAudio completionHandler: ^(BOOL granted)
        {
            juce::MessageManager::callAsync ([granted] { answered (granted); });
        }];

        return true;
    }

    void checkInAnotherProcess (const juce::String& fallbackInput, std::function<void()> onDone)
    {
        auto done = std::make_shared<std::function<void()>> (std::move (onDone));
        const auto executable = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
        const juce::String input (fallbackInput); // a block keeps a reference as one, not what it refers to

        dispatch_async (dispatch_get_global_queue (QOS_CLASS_USER_INITIATED, 0), ^{
            const auto started = juce::Time::getMillisecondCounter();

            // For as long as the question is up: nothing waits on this but what's held up for the answer
            juce::ChildProcess check;
            const bool ran = check.start (juce::StringArray { executable, checkArgument, input }, 0);

            while (ran && check.isRunning())
                juce::Thread::sleep (20);

            [[maybe_unused]] const auto elapsed = juce::Time::getMillisecondCounter() - started;
            CURVE_AUDIO_LOG ("[MicrophonePermission] checked in another process: %s, exit code %u, %u ms%s",
                             ran ? "ran" : "couldn't run", ran ? (unsigned) check.getExitCode() : 0u, (unsigned) elapsed,
                             elapsed > 3000 ? " (macOS asked)" : "");

            juce::MessageManager::callAsync ([done] { if (*done != nullptr) (*done)(); });
        });
    }

    bool runCheckIfAsked (const juce::String& commandLine)
    {
        auto arguments = juce::StringArray::fromTokens (commandLine, true);
        const auto index = arguments.indexOf (checkArgument);

        if (index < 0)
            return false;

        const auto fallbackInput = arguments[index + 1].unquoted();

        AudioObjectID deviceID = findBuiltInInput();

        if (deviceID == 0 && fallbackInput.isNotEmpty())
            deviceID = (AudioObjectID) IdleReleaseCoreAudio::findDeviceID (fallbackInput, IdleReleaseCoreAudio::Direction::input);

        if (deviceID == 0)
            return true;

        // Creating the IOProc is where CoreAudio checks with macOS, and waits while macOS asks
        AudioDeviceIOProcID procID = nullptr;
        const auto ioProc = [] (AudioObjectID, const AudioTimeStamp*, const AudioBufferList*, const AudioTimeStamp*,
                                AudioBufferList*, const AudioTimeStamp*, void*) -> OSStatus { return noErr; };

        if (AudioDeviceCreateIOProcID (deviceID, ioProc, nullptr, &procID) == noErr && procID != nullptr)
            AudioDeviceDestroyIOProcID (deviceID, procID);

        return true;
    }
}

namespace SystemAudioPermission
{
    bool isDenied()
    {
        // Only a plain no counts: an older macOS, or one that doesn't answer for this, isn't one
        if (auto* preflight = MicrophonePermission::getPreflight())
            return preflight (CFSTR ("kTCCServiceAudioCapture"), nullptr) == 1;

        return false;
    }

    void openSettings()
    {
        // System Audio Recording Only is listed in the Screen & System Audio Recording pane
        if (NSURL* url = [NSURL URLWithString: @"x-apple.systempreferences:com.apple.preference.security?Privacy_ScreenCapture"])
            [[NSWorkspace sharedWorkspace] openURL: url];
    }
}
