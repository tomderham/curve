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

#import <CoreAudio/CoreAudio.h>
#import <Foundation/Foundation.h>
#include <Block.h>
#include <algorithm>
#include <unistd.h>
#include <vector>

#include "IdleReleaseController.h"
#include "AudioResilienceManager.h"
#include "../AudioDiagnostics.h"
#include "../Plugins/LoopbackCapture.h"

juce::PropertiesFile* getUserSettings();

//==============================================================================
namespace
{
    std::vector<AudioObjectID> getObjectList (AudioObjectID object, AudioObjectPropertySelector selector,
                                              AudioObjectPropertyScope scope = kAudioObjectPropertyScopeGlobal)
    {
        AudioObjectPropertyAddress address { selector, scope, kAudioObjectPropertyElementMain };
        UInt32 size = 0;

        if (AudioObjectGetPropertyDataSize (object, &address, 0, nullptr, &size) != noErr || size == 0)
            return {};

        std::vector<AudioObjectID> ids (size / sizeof (AudioObjectID));

        if (AudioObjectGetPropertyData (object, &address, 0, nullptr, &size, ids.data()) != noErr)
            return {};

        ids.resize (size / sizeof (AudioObjectID));
        return ids;
    }

    template <typename T>
    T getValue (AudioObjectID object, AudioObjectPropertySelector selector, T defaultValue)
    {
        AudioObjectPropertyAddress address { selector, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        T value = defaultValue;
        UInt32 size = sizeof (T);
        return AudioObjectGetPropertyData (object, &address, 0, nullptr, &size, &value) == noErr ? value : defaultValue;
    }

    juce::String getName (AudioObjectID object)
    {
        AudioObjectPropertyAddress address { kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        CFStringRef name = nullptr;
        UInt32 size = sizeof (name);

        if (AudioObjectGetPropertyData (object, &address, 0, nullptr, &size, &name) != noErr || name == nullptr)
            return {};

        juce::String result = juce::String::fromCFString (name);
        CFRelease (name);
        return result;
    }

    bool contains (const std::vector<AudioObjectID>& ids, AudioObjectID id)
    {
        return std::find (ids.begin(), ids.end(), id) != ids.end();
    }

    struct RunningSomewhereListener
    {
        RunningSomewhereListener (AudioObjectID deviceIn, std::function<void()> onChange)
            : device (deviceIn)
        {
            block = Block_copy (^(UInt32, const AudioObjectPropertyAddress*) { onChange(); });

            if (AudioObjectAddPropertyListenerBlock (device, &address, queue, block) != noErr)
            {
                Block_release (block);
                block = nullptr;
            }
        }

        ~RunningSomewhereListener()
        {
            if (block != nullptr)
            {
                AudioObjectRemovePropertyListenerBlock (device, &address, queue, block);
                Block_release (block);
            }
        }

        AudioObjectID device;
        AudioObjectPropertyAddress address { kAudioDevicePropertyDeviceIsRunningSomewhere,
                                             kAudioObjectPropertyScopeGlobal,
                                             kAudioObjectPropertyElementMain };
        dispatch_queue_t queue = dispatch_get_global_queue (QOS_CLASS_USER_INITIATED, 0);
        AudioObjectPropertyListenerBlock block = nullptr;
    };
}

namespace IdleReleaseCoreAudio
{
    juce::uint32 findDeviceID (const juce::String& deviceName, Direction direction)
    {
        if (deviceName.isEmpty())
            return 0;

        AudioObjectID firstNamed = 0;

        for (auto device : getObjectList (kAudioObjectSystemObject, kAudioHardwarePropertyDevices))
        {
            if (getName (device) != deviceName)
                continue;

            if (direction == Direction::any)
                return device;

            const auto scope = direction == Direction::output ? kAudioObjectPropertyScopeOutput : kAudioObjectPropertyScopeInput;

            if (! getObjectList (device, kAudioDevicePropertyStreams, scope).empty())
                return device;

            if (firstNamed == 0)
                firstNamed = device;
        }

        // None with streams that way, e.g. while it's reconnecting: the first with its name, as before
        return firstNamed;
    }

    bool isAnotherProcessUsingDevice (juce::uint32 deviceID)
    {
        // Nobody is, Curve included, as while it's released: one question, where the rest asks about
        // every process there is, which takes many times as long
        if (getValue<UInt32> (deviceID, kAudioDevicePropertyDeviceIsRunningSomewhere, 1) == 0)
            return false;

        const auto ownPid = getpid();
        const auto helperPid = LoopbackCaptureHost::getHelperPid(); // captures for Curve, if it's there

        for (auto process : getObjectList (kAudioObjectSystemObject, kAudioHardwarePropertyProcessObjectList))
        {
            const auto pid = getValue<pid_t> (process, kAudioProcessPropertyPID, 0);

            if (pid == ownPid || (helperPid != 0 && pid == helperPid))
                continue;

            const bool runningOutput = getValue<UInt32> (process, kAudioProcessPropertyIsRunningOutput, 0) != 0;
            const bool runningInput  = getValue<UInt32> (process, kAudioProcessPropertyIsRunningInput, 0) != 0;

            if (runningOutput && contains (getObjectList (process, kAudioProcessPropertyDevices, kAudioObjectPropertyScopeOutput), deviceID))
                return true;

            if (runningInput && contains (getObjectList (process, kAudioProcessPropertyDevices, kAudioObjectPropertyScopeInput), deviceID))
                return true;
        }

        return false;
    }

    bool isVirtualDevice (juce::uint32 deviceID)
    {
        return getValue<UInt32> (deviceID, kAudioDevicePropertyTransportType, 0) == kAudioDeviceTransportTypeVirtual;
    }

    std::vector<juce::uint32> getDeviceIDs()
    {
        return getObjectList (kAudioObjectSystemObject, kAudioHardwarePropertyDevices);
    }

    std::shared_ptr<void> addRunningSomewhereListener (juce::uint32 deviceID, std::function<void()> onChange)
    {
        if (deviceID == 0)
            return {};

        return std::make_shared<RunningSomewhereListener> (deviceID, std::move (onChange));
    }
}

// The output interface is watched first, then any separate input
static IdleReleaseCoreAudio::Direction getWakeDirection (int index)
{
    return index == 0 ? IdleReleaseCoreAudio::Direction::output : IdleReleaseCoreAudio::Direction::input;
}


//==============================================================================
IdleReleaseController::IdleReleaseController (juce::AudioDeviceManager& dm, BusyPredicate isHostBusyIn,
                                              BusyPredicate isAudioInputConnectedIn, OutputHold holdOutputIn)
    : deviceManager (dm), isHostBusy (std::move (isHostBusyIn)),
      isAudioInputConnected (std::move (isAudioInputConnectedIn)), holdOutput (std::move (holdOutputIn))
{
    IdleAudioActivity::markActiveNow();
    settingsChanged();

    // The notifier calls back on the message thread, and not once it's destroyed
    defaultOutputNotifier = createMacOSDefaultOutputChangeNotifier ([this] { watchFollowedOutput(); });
    startTimer (1000);
}

IdleReleaseController::~IdleReleaseController()
{
    isAlive->store (false, std::memory_order_release);
    IdleAudioActivity::isMeasuring.store (false, std::memory_order_relaxed);
    stopTimer();
    defaultOutputNotifier.reset();
    wakeListeners.clear();
}

bool IdleReleaseController::isEnabledInSettings()
{
    if (auto* settings = getUserSettings())
        return settings->getBoolValue ("idleReleaseEnabled", false);

    return false;
}

void IdleReleaseController::setEnabledInSettings (bool shouldBeEnabled)
{
    if (auto* settings = getUserSettings())
    {
        settings->setValue ("idleReleaseEnabled", shouldBeEnabled);
        settings->saveIfNeeded();
    }

    if (auto* controller = getIdleReleaseController())
        controller->settingsChanged();
}

void IdleReleaseController::settingsChanged()
{
    enabled = isEnabledInSettings();
    IdleAudioActivity::isMeasuring.store (enabled, std::memory_order_relaxed);

    // Restart the silence countdown so enabling the setting never releases instantly
    IdleAudioActivity::markActiveNow();
    lastBlockingReason = nullptr;
    looksAgainLater = false;

    CURVE_AUDIO_LOG ("[IdleRelease] %s (timeout %d s)", enabled ? "Enabled" : "Disabled", idleSeconds);

    if (! enabled && released)
        resume ("setting disabled");
}

void IdleReleaseController::resumeIfReleased()
{
    if (released)
        resume ("requested");
}

bool IdleReleaseController::noteMidiActivity()
{
    IdleAudioActivity::markActiveNow();

    if (! isReleased())
        return false;

    auto aliveToken = isAlive;

    juce::MessageManager::callAsync ([this, aliveToken]
    {
        if (aliveToken->load (std::memory_order_acquire) && released)
            resume ("MIDI input received");
    });

    return true;
}

void IdleReleaseController::callWhenOpen (std::function<void()> callback)
{
    if (isReleased())
        waitingForOpen.push_back (std::move (callback));
    else
        callback();
}

void IdleReleaseController::graphChanged()
{
    // Audio Input may be connected or not now, which decides whether it can be released
    looksAgainLater = false;

    // The preset started using a live input, which can't wake Curve by itself. The reopened device
    // then fails getReasonNotToRelease(), so this can't turn into a release/wake loop.
    if (released && physicalInputWasActive && isAudioInputConnected != nullptr && isAudioInputConnected())
        resume ("the Audio Input node was connected");
}

const char* IdleReleaseController::getReasonNotToRelease (juce::StringArray& wakeDevicesOut)
{
    wakeDevicesOut.clear();
    looksAgainLater = false;

    auto* rm = getResilienceManager();

    if (rm == nullptr)
        return "no resilience manager";

    if (rm->isSuspendedOrRestarting())
        return "dialog open, preset loading or device restarting";

    auto* device = deviceManager.getCurrentAudioDevice();

    if (device == nullptr || ! device->isPlaying())
        return "audio device not running";

    if (isHostBusy != nullptr && isHostBusy())
        return "a recorder node is recording";

    // From here on macOS is asked
    looksAgainLater = true;

    juce::AudioDeviceManager::AudioDeviceSetup setup;
    deviceManager.getAudioDeviceSetup (setup);

    // Another app starting to use the output interface wakes Curve (this covers the Interface
    // Loopback tap, and a hardware loopback on the interface such as RME TotalMix)
    wakeDevicesOut.add (setup.outputDeviceName);

    if (! device->getActiveInputChannels().isZero() && setup.inputDeviceName.isNotEmpty())
    {
        // An input can only wake Curve if other apps feed it, i.e. a virtual device such as BlackHole.
        // A microphone or line input couldn't, because nothing can hear it once the device is closed.
        const auto inputID = IdleReleaseCoreAudio::findDeviceID (setup.inputDeviceName, IdleReleaseCoreAudio::Direction::input);
        const auto isVirtual = inputID != 0 && IdleReleaseCoreAudio::isVirtualDevice (inputID);

        if (setup.inputDeviceName != setup.outputDeviceName)
        {
            if (! isVirtual)
                return "audio input is a separate physical device, which couldn't wake Curve";

            wakeDevicesOut.add (setup.inputDeviceName);
        }
        else if (! isVirtual && isAudioInputConnected != nullptr && isAudioInputConnected())
        {
            // Other apps can wake the output interface, but a live input routed by the preset can't.
            // Silence doesn't prove it's unused, as it may just be a pause in playing. This includes
            // hardware loopback such as RME TotalMix, which Curve can't tell from a live input.
            return "the Audio Input node is connected to a physical input, which couldn't wake Curve";
        }
    }

    for (int i = 0; i < wakeDevicesOut.size(); ++i)
    {
        const auto deviceID = IdleReleaseCoreAudio::findDeviceID (wakeDevicesOut[i], getWakeDirection (i));

        // Without a device to listen on we couldn't wake up again
        if (deviceID == 0)
            return "audio device not found for wake-up monitoring";

        // Another app (e.g. one routed through a loopback, or paused but still holding the device)
        // keeps it busy anyway; releasing would only cause a release/wake loop
        if (IdleReleaseCoreAudio::isAnotherProcessUsingDevice (deviceID))
            return "another app is using the audio device";
    }

    return nullptr;
}

bool IdleReleaseController::isPhysicalInputActive() const
{
    auto* device = deviceManager.getCurrentAudioDevice();

    if (device == nullptr || device->getActiveInputChannels().isZero())
        return false;

    juce::AudioDeviceManager::AudioDeviceSetup setup;
    deviceManager.getAudioDeviceSetup (setup);

    if (setup.inputDeviceName.isEmpty())
        return false;

    const auto inputID = IdleReleaseCoreAudio::findDeviceID (setup.inputDeviceName, IdleReleaseCoreAudio::Direction::input);
    return inputID == 0 || ! IdleReleaseCoreAudio::isVirtualDevice (inputID);
}

void IdleReleaseController::timerCallback()
{
    if (released)
    {
        // Fallback for missed notifications
        for (auto deviceID : armedDeviceIDs)
        {
            if (deviceID != 0 && IdleReleaseCoreAudio::isAnotherProcessUsingDevice (deviceID))
            {
                resume ("another app is using the audio device");
                return;
            }
        }

        // Only a new list of devices can have given one another ID
        if (auto devices = IdleReleaseCoreAudio::getDeviceIDs(); devices != devicesWhenArmed)
            devicesWhenArmed = std::move (devices);
        else
            return;

        // Re-arm if a device was unplugged/replugged (its ID changes)
        for (int i = 0; i < wakeDeviceNames.size(); ++i)
        {
            if (IdleReleaseCoreAudio::findDeviceID (wakeDeviceNames[i], getWakeDirection (i)) != armedDeviceIDs[(size_t) i])
            {
                armWakeListeners();
                break;
            }
        }

        return;
    }

    if (! enabled)
        return;

    const auto silentMs = juce::Time::getMillisecondCounter()
                        - IdleAudioActivity::lastNonSilentMs.load (std::memory_order_relaxed);

    juce::StringArray devicesToWatch;
    const char* reason = "waiting for the silence timeout";

    if (silentMs < (juce::uint32) idleSeconds * 1000u)
    {
        looksAgainLater = false;
    }
    else
    {
        // What had to be asked of macOS isn't asked again every second, as that holds up the message
        // thread. A little less, as the timer's seconds aren't exact
        const auto now = juce::Time::getMillisecondCounter();

        if (looksAgainLater && now - lastLookMs < lookAgainSeconds * 1000u - 200u)
            return;

        lastLookMs = now;
        reason = getReasonNotToRelease (devicesToWatch);
    }

    // Log only when the blocking reason changes, to keep the diagnostics log readable
    if (reason != lastBlockingReason)
    {
        lastBlockingReason = reason;

        if (reason != nullptr)
            CURVE_AUDIO_LOG ("[IdleRelease] Not releasing: %s", reason);
    }

    if (reason == nullptr)
        release (devicesToWatch);
}

void IdleReleaseController::release (const juce::StringArray& devicesToWatch)
{
    auto* rm = getResilienceManager();

    if (rm == nullptr)
        return;

    wakeDeviceNames = devicesToWatch;
    physicalInputWasActive = isPhysicalInputActive();
    rm->enterIdleRelease();
    released = true;
    isReopening = false;
    armWakeListeners();

    CURVE_AUDIO_LOG ("[IdleRelease] Released after %d s of silence; waking on: %s",
                     idleSeconds, wakeDeviceNames.joinIntoString (", ").toRawUTF8());

    // macOS may have changed output just before, with the switch to it still pending
    watchFollowedOutput();
}

void IdleReleaseController::watchFollowedOutput()
{
    if (! released || wakeDeviceNames.isEmpty() || ! AudioResilienceManager::isFollowingSystemOutput())
        return;

    const auto name = AudioResilienceManager::getFollowedOutputDeviceName();

    if (name.isEmpty() || name == wakeDeviceNames[0])
        return;

    CURVE_AUDIO_LOG ("[IdleRelease] macOS's output changed while released: now waking on '%s'", name.toRawUTF8());

    wakeDeviceNames.set (0, name);
    armWakeListeners();

    // Resuming opens macOS's current output (see AudioResilienceManager::exitIdleRelease())
    if (armedDeviceIDs[0] == 0)
        resume ("macOS's new output can't be watched");
    else if (IdleReleaseCoreAudio::isAnotherProcessUsingDevice (armedDeviceIDs[0]))
        resume ("another app is using macOS's new output");
}

void IdleReleaseController::resume (const char* reason)
{
    juce::ignoreUnused (reason); // only used when audio diagnostics logging is enabled
    wakeListeners.clear();
    armedDeviceIDs.clear();
    isReopening = true;     // first, so that it's never seen as open meanwhile
    released = false;
    lastBlockingReason = nullptr;

    // Give the waking app's audio time to arrive before the silence countdown can run out again
    IdleAudioActivity::markActiveNow();

    CURVE_AUDIO_LOG ("[IdleRelease] Resuming (%s)", reason);

    if (holdOutput != nullptr)
        holdOutput (true);

    // Once the device and tap are running again (or recovery has taken over): fade in. Always called,
    // so a device opened later by recovery doesn't stay silent.
    auto finish = [this, aliveToken = isAlive]
    {
        if (! aliveToken->load (std::memory_order_acquire))
            return;

        isReopening = false;
        IdleAudioActivity::markActiveNow();

        if (holdOutput != nullptr)
            holdOutput (false);

        for (auto& callback : std::exchange (waitingForOpen, {}))
            callback();
    };

    if (auto* rm = getResilienceManager())
        rm->exitIdleRelease (std::move (finish));
    else
        finish();
}

void IdleReleaseController::armWakeListeners()
{
    wakeListeners.clear();
    armedDeviceIDs.clear();
    devicesWhenArmed = IdleReleaseCoreAudio::getDeviceIDs();

    auto aliveToken = isAlive;

    for (int i = 0; i < wakeDeviceNames.size(); ++i)
    {
        const auto deviceID = IdleReleaseCoreAudio::findDeviceID (wakeDeviceNames[i], getWakeDirection (i));
        armedDeviceIDs.push_back (deviceID);

        wakeListeners.push_back (IdleReleaseCoreAudio::addRunningSomewhereListener (deviceID, [this, aliveToken, deviceID]
        {
            // Runs on a CoreAudio queue. Our own device closing also changes this property,
            // so only wake when another process is actually using the device. Not once the
            // controller's gone, e.g. as Curve quits, when the message thread may be too
            if (! aliveToken->load (std::memory_order_acquire) || ! IdleReleaseCoreAudio::isAnotherProcessUsingDevice (deviceID))
                return;

            juce::MessageManager::callAsync ([this, aliveToken]
            {
                if (aliveToken->load (std::memory_order_acquire) && released)
                    resume ("another app started using the audio device");
            });
        }));
    }
}
