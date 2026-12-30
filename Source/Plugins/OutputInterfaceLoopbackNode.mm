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

#define DONT_SET_USING_JUCE_NAMESPACE 1
#include "OutputInterfaceLoopbackNode.h"
#include "LoopbackCapture.h"
#include "LoopbackTap.h"
#include "TapGuard.h"
#include "../UI/AudioResilienceManager.h"
#include "../AudioDiagnostics.h"
#include "../UI/MicrophonePermission.h"
#include "../UI/AppReplacement.h"
#include "../UI/OutputVolume.h"
#include "../UI/VolumeKeyManager.h"

#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <CoreAudio/CoreAudio.h>
#import <AVFoundation/AVFoundation.h>
#include <unistd.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#elif defined(__SSE2__) || defined(_M_X64) || defined(_M_IX86)
#include <emmintrin.h>
#endif

//==============================================================================
class MacOSSleepWakeNotifier final : public MacOSSleepWakeNotifierBase
{
public:
    explicit MacOSSleepWakeNotifier (std::function<void(bool)> callbackIn)
        : callback (std::make_shared<std::function<void(bool)>> (std::move (callbackIn)))
    {
        NSNotificationCenter* center = [[NSWorkspace sharedWorkspace] notificationCenter];

        // The blocks own a reference to the callback, not this, and the destructor empties it, so a
        // notification already queued on the main queue when this is destroyed does nothing
        auto cb = callback;

        wakeObserver = [center addObserverForName:NSWorkspaceDidWakeNotification
                                           object:nil
                                            queue:[NSOperationQueue mainQueue]
                                       usingBlock:^(NSNotification*) {
            if (*cb)
                (*cb) (true);
        }];

        sleepObserver = [center addObserverForName:NSWorkspaceWillSleepNotification
                                            object:nil
                                             queue:[NSOperationQueue mainQueue]
                                        usingBlock:^(NSNotification*) {
            if (*cb)
                (*cb) (false);
        }];
    }

    ~MacOSSleepWakeNotifier()
    {
        NSNotificationCenter* center = [[NSWorkspace sharedWorkspace] notificationCenter];
        if (wakeObserver != nil)
            [center removeObserver:wakeObserver];
        if (sleepObserver != nil)
            [center removeObserver:sleepObserver];

        *callback = nullptr;
    }

private:
    std::shared_ptr<std::function<void(bool)>> callback;
    id wakeObserver = nil;
    id sleepObserver = nil;
};

std::unique_ptr<MacOSSleepWakeNotifierBase> createMacOSSleepWakeNotifier (std::function<void(bool)> callback)
{
    return std::make_unique<MacOSSleepWakeNotifier> (std::move (callback));
}

//==============================================================================
// Follow mode: macOS's current output device, named the way JUCE names it.
static int getDeviceChannelCount (AudioObjectID devID, bool isInput)
{
    AudioObjectPropertyAddress prop = { kAudioDevicePropertyStreamConfiguration,
                                        isInput ? kAudioDevicePropertyScopeInput : kAudioDevicePropertyScopeOutput,
                                        kAudioObjectPropertyElementMain };
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize (devID, &prop, 0, NULL, &size) != noErr || size == 0)
        return 0;

    std::vector<std::byte> storage (size);
    auto* bufferList = reinterpret_cast<AudioBufferList*> (storage.data());
    if (AudioObjectGetPropertyData (devID, &prop, 0, NULL, &size, bufferList) != noErr)
        return 0;

    int total = 0;
    for (UInt32 i = 0; i < bufferList->mNumberBuffers; ++i)
        total += (int) bufferList->mBuffers[i].mNumberChannels;
    return total;
}

std::vector<MacOSOutputDevice> getMacOSOutputDevices()
{
    std::vector<MacOSOutputDevice> result;

    AudioObjectPropertyAddress defaultProp = { kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    AudioObjectID defaultID = kAudioObjectUnknown;
    UInt32 defaultSize = sizeof (defaultID);
    AudioObjectGetPropertyData (kAudioObjectSystemObject, &defaultProp, 0, NULL, &defaultSize, &defaultID);

    AudioObjectPropertyAddress devicesProp = { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    UInt32 dataSize = 0;
    if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &devicesProp, 0, NULL, &dataSize) != noErr || dataSize == 0)
        return result;

    std::vector<AudioObjectID> devIDs (dataSize / sizeof (AudioObjectID));
    if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &devicesProp, 0, NULL, &dataSize, devIDs.data()) != noErr)
        return result;

    auto getString = [] (AudioObjectID devID, AudioObjectPropertySelector selector, AudioObjectPropertyScope scope) -> juce::String
    {
        AudioObjectPropertyAddress prop = { selector, scope, kAudioObjectPropertyElementMain };
        CFStringRef value = NULL;
        UInt32 size = sizeof (value);
        if (AudioObjectGetPropertyData (devID, &prop, 0, NULL, &size, &value) != noErr || value == NULL)
            return {};
        auto str = juce::String::fromCFString (value);
        CFRelease (value);
        return str;
    };

    // Same list, order and duplicate numbering as JUCE's CoreAudioIODeviceType::scanForDevices(),
    // so two devices with the same name map to the same "Name (2)" JUCE shows
    juce::StringArray names;

    for (auto devID : devIDs)
    {
        if (getDeviceChannelCount (devID, false) <= 0)
            continue;

        auto name = getString (devID, kAudioDevicePropertyDeviceNameCFString, kAudioObjectPropertyScopeWildcard);
        if (name.isEmpty())
            continue;

        names.add (name);
        result.push_back ({ name, getString (devID, kAudioDevicePropertyDeviceUID, kAudioObjectPropertyScopeGlobal), devID == defaultID });
    }

    names.appendNumbersToDuplicates (false, true);
    for (size_t i = 0; i < result.size(); ++i)
        result[i].name = names[(int) i];

    return result;
}

juce::String getMacOSDefaultOutputDeviceName()
{
    for (const auto& device : getMacOSOutputDevices())
        if (device.isDefault)
            return device.name;
    return {};
}

juce::String getMacOSOutputDeviceUID (const juce::String& juceDeviceName)
{
    for (const auto& device : getMacOSOutputDevices())
        if (device.name == juceDeviceName)
            return device.uid;
    return {};
}

class MacOSDefaultOutputChangeNotifier final : public MacOSDefaultOutputChangeNotifierBase
{
public:
    explicit MacOSDefaultOutputChangeNotifier (std::function<void()> callbackIn)
        : callback (std::make_shared<std::function<void()>> (std::move (callbackIn)))
    {
        // The block owns a reference, and the destructor empties it, so a notification already
        // queued when this is destroyed does nothing
        auto cb = callback;
        // Copied explicitly: Curve is built without ARC
        listenerBlock = Block_copy (^(UInt32, const AudioObjectPropertyAddress*) {
            if (*cb)
                (*cb)();
        });

        AudioObjectAddPropertyListenerBlock (kAudioObjectSystemObject, &address, dispatch_get_main_queue(), listenerBlock);
    }

    ~MacOSDefaultOutputChangeNotifier() override
    {
        AudioObjectRemovePropertyListenerBlock (kAudioObjectSystemObject, &address, dispatch_get_main_queue(), listenerBlock);
        Block_release (listenerBlock);
        *callback = nullptr;
    }

private:
    std::shared_ptr<std::function<void()>> callback;
    AudioObjectPropertyListenerBlock listenerBlock = nil;
    AudioObjectPropertyAddress address { kAudioHardwarePropertyDefaultOutputDevice,
                                         kAudioObjectPropertyScopeGlobal,
                                         kAudioObjectPropertyElementMain };
};

std::unique_ptr<MacOSDefaultOutputChangeNotifierBase> createMacOSDefaultOutputChangeNotifier (std::function<void()> callback)
{
    return std::make_unique<MacOSDefaultOutputChangeNotifier> (std::move (callback));
}

using namespace juce;

juce::PropertiesFile* getUserSettings();

static bool hasOutputStreams (AudioObjectID devID)
{
    AudioObjectPropertyAddress streamsProp = { kAudioDevicePropertyStreams, kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain };
    UInt32 streamsSize = 0;
    return AudioObjectGetPropertyDataSize (devID, &streamsProp, 0, NULL, &streamsSize) == noErr && streamsSize > 0;
}

static AudioObjectID findDeviceID (const juce::String& targetNameOrUID)
{
    if (targetNameOrUID.isEmpty())
    {
        AudioObjectPropertyAddress defProp = { kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        AudioObjectID defID = kAudioObjectUnknown;
        UInt32 defSize = sizeof (defID);
        AudioObjectGetPropertyData (kAudioObjectSystemObject, &defProp, 0, NULL, &defSize, &defID);
        return defID;
    }

    AudioObjectPropertyAddress devicesProp = { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    UInt32 dataSize = 0;
    if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &devicesProp, 0, NULL, &dataSize) != noErr || dataSize == 0)
        return kAudioObjectUnknown;

    size_t numDevices = (size_t)(dataSize / sizeof (AudioObjectID));
    std::vector<AudioObjectID> devIDs (numDevices);
    if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &devicesProp, 0, NULL, &dataSize, devIDs.data()) != noErr)
        return kAudioObjectUnknown;

    auto getStringProperty = [] (AudioObjectID devID, AudioObjectPropertySelector selector) -> juce::String
    {
        AudioObjectPropertyAddress prop = { selector, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        CFStringRef value = NULL;
        UInt32 valueSize = sizeof (value);
        if (AudioObjectGetPropertyData (devID, &prop, 0, NULL, &valueSize, &value) != noErr || value == NULL)
            return {};

        juce::String result = juce::String::fromUTF8 ([(__bridge NSString*)value UTF8String]);
        CFRelease (value);
        return result;
    };

    // Pass 1: Exact match on UID (unambiguous, so any device qualifies)
    for (auto devID : devIDs)
        if (getStringProperty (devID, kAudioDevicePropertyDeviceUID).equalsIgnoreCase (targetNameOrUID))
            return devID;

    // Name matching only considers devices with output streams: some hardware (e.g. AirPods)
    // exposes separate input and output devices that share a name.
    std::vector<std::pair<AudioObjectID, juce::String>> outputDevices;
    for (auto devID : devIDs)
    {
        if (! hasOutputStreams (devID))
            continue;

        auto name = getStringProperty (devID, kAudioObjectPropertyName);
        if (name.isNotEmpty())
            outputDevices.emplace_back (devID, name);
    }

    // Pass 2: Exact match on name
    for (auto& [devID, name] : outputDevices)
        if (name.equalsIgnoreCase (targetNameOrUID))
            return devID;

    // Pass 3: JUCE disambiguates same-named devices as "Name (1)", "Name (2)", ... in enumeration order
    if (targetNameOrUID.endsWithChar (')'))
    {
        auto baseName = targetNameOrUID.upToLastOccurrenceOf (" (", false, false);
        auto indexText = targetNameOrUID.fromLastOccurrenceOf (" (", false, false).dropLastCharacters (1);

        if (baseName.isNotEmpty() && indexText.isNotEmpty() && indexText.containsOnly ("0123456789"))
        {
            int remaining = indexText.getIntValue();

            for (auto& [devID, name] : outputDevices)
                if (name.equalsIgnoreCase (baseName) && --remaining == 0)
                    return devID;
        }
    }

    // Pass 4: Prefix match (e.g. CoreAudio device names with appended suffixes)
    for (auto& [devID, name] : outputDevices)
        if (targetNameOrUID.startsWithIgnoreCase (name) || name.startsWithIgnoreCase (targetNameOrUID))
            return devID;

    return kAudioObjectUnknown;
}

static CFStringRef getDeviceUID (AudioObjectID devID)
{
    AudioObjectPropertyAddress uidProp = { kAudioDevicePropertyDeviceUID, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    CFStringRef devUID = NULL;
    UInt32 uidSize = sizeof (devUID);
    if (AudioObjectGetPropertyData (devID, &uidProp, 0, NULL, &uidSize, &devUID) == noErr && devUID != NULL)
        return devUID;
    return NULL;
}



static std::atomic<int> activeTapCount { 0 };

// How the last attempt to make the tap went, for getTapStatus(): when it began failing (0 while it
// isn't), and whether it had to capture every output, in stereo
static std::atomic<juce::uint32> tapFailingSinceMs { 0 };
static std::atomic<bool> tapCapturesAllOutputs { false };

// The IO buffer size the tap's aggregate device is asked for, to follow Curve's block size
static int tapBufferSizeFor (int samplesPerBlock)
{
    return juce::jlimit (64, 1024, samplesPerBlock > 0 ? samplesPerBlock : Curve::AudioConstants::defaultTapBufferSize);
}

//==============================================================================
// Process-wide Shared Tap Session to maintain persistent CoreAudio client hooks
// across node destructions, preset changes, and graph topology updates.
struct SharedTapSession {
    juce::CriticalSection lock;
    LoopbackCaptureHost capture;
    LoopbackRing& ring { capture.getRing() };
    bool hasTap = false; // it was made, and hasn't been stopped since
    juce::String currentDeviceName;
    double currentSampleRate = 0.0;
    int currentBufferSize = 0;
    int requestedTapBufferSize = 0; // asked of the aggregate device when the tap was built

    juce::SpinLock listenerLock;
    static constexpr size_t maxListeners = 8;
    std::array<OutputInterfaceLoopbackNode*, maxListeners> listeners {};
    size_t numListeners = 0;
    
    std::atomic<juce::uint32> sessionStartTimeMs { 0 };
    std::atomic<juce::uint32> lastRunningTimeMs { 0 };
    std::atomic<juce::uint32> lastResumeTimeMs { 0 };
    bool wasRunningAtLastCheck = false; // guarded by lock

    // FIFO drops and underruns in the listening nodes. When they keep happening, the
    // health check rebuilds the tap, which is what toggling the node by hand would do.
    std::atomic<juce::uint32> fifoTroubleEvents { 0 };
    juce::uint32 troubleEventsAtLastCheck = 0; // guarded by lock
    juce::uint32 missedBlocksAtLastCheck = 0;  // guarded by lock
    juce::uint32 lastTroubleCheckMs = 0;       // guarded by lock
    juce::uint32 lastTroubleRebuildMs = 0;     // guarded by lock

    TapGuard::RebuildPacing restartPacing;         // guarded by lock

    SharedTapSession()
    {
        // The tap went with it, so other apps are heard as they are until it's made again: now,
        // rather than at the next health check
        capture.onHelperEnded = []
        {
            CURVE_AUDIO_LOG ("[SharedTapSession] The helper process ended: making the tap again");
            if (auto* resilience = getResilienceManager())
                resilience->doResilience();
        };
    }
    
    void addListener (OutputInterfaceLoopbackNode* node)
    {
        if (node == nullptr) return;
        const juce::SpinLock::ScopedLockType sl (listenerLock);
        for (size_t i = 0; i < numListeners; ++i)
            if (listeners[i] == node)
                return;

        if (numListeners < maxListeners)
            listeners[numListeners++] = node;
    }
    
    void removeListener (OutputInterfaceLoopbackNode* node)
    {
        if (node == nullptr) return;
        const juce::SpinLock::ScopedLockType sl (listenerLock);
        for (size_t i = 0; i < numListeners; ++i)
        {
            if (listeners[i] == node)
            {
                for (size_t j = i; j < numListeners - 1; ++j)
                    listeners[j] = listeners[j + 1];
                listeners[--numListeners] = nullptr;
                break;
            }
        }
    }
    
    // The tap mutes other apps' own output for as long as it's there
    void updateMuteBehavior (bool shouldBeActive)
    {
        if (! shouldBeActive)
            stopAndDestroy();
    }

    void stopAndDestroy()
    {
        const juce::ScopedLock sl (lock);
        if (! hasTap)
            return;

        CURVE_AUDIO_LOG ("[SharedTapSession] stopAndDestroy executed!");
        hasTap = false;
        currentDeviceName.clear();
        currentSampleRate = 0.0;
        currentBufferSize = 0;
        requestedTapBufferSize = 0;
        lastTroubleCheckMs = 0;
        sessionStartTimeMs.store (0, std::memory_order_relaxed);
        lastRunningTimeMs.store (0, std::memory_order_relaxed);
        lastResumeTimeMs.store (0, std::memory_order_relaxed);
        wasRunningAtLastCheck = false;
        capture.stop();
    }

    bool isTapHealthyInternal (const juce::String& targetDevice, double sampleRate, int bufferSize)
    {
        if (activeTapCount.load (std::memory_order_relaxed) <= 0)
            return false;

        if (! hasTap)
            return false;

        if (! capture.isActive())
        {
            CURVE_AUDIO_LOG ("[TapHealth FAIL] Nothing's capturing any more");
            return false;
        }

        capture.updateHealth();

        if (sampleRate > 0.0 && std::abs (currentSampleRate - sampleRate) >= 1.0)
        {
            CURVE_AUDIO_LOG ("[TapHealth FAIL] SampleRate mismatch: current=%.1f, expected=%.1f",
                             currentSampleRate, sampleRate);
            return false;
        }

        // Curve's block size changed since the tap was built (e.g. another app or the interface's
        // own software changed the device's buffer size, and JUCE followed it)
        if (bufferSize > 0 && tapBufferSizeFor (bufferSize) != requestedTapBufferSize)
        {
            CURVE_AUDIO_LOG ("[TapHealth FAIL] Buffer size mismatch: tap=%d, expected=%d",
                             requestedTapBufferSize, tapBufferSizeFor (bufferSize));
            return false;
        }

        juce::String resolvedName = targetDevice;
        if (resolvedName.isEmpty())
        {
            if (auto* settings = getUserSettings())
                if (auto savedState = settings->getXmlValue ("audioDeviceState"))
                    resolvedName = savedState->getStringAttribute ("audioOutputDeviceName");
        }

        if (resolvedName.isNotEmpty() && currentDeviceName.isNotEmpty() && currentDeviceName != resolvedName)
        {
            CURVE_AUDIO_LOG ("[TapHealth FAIL] Device mismatch: current='%s', resolved='%s'",
                             currentDeviceName.toRawUTF8(), resolvedName.toRawUTF8());
            return false;
        }

        AudioObjectID outputDevID = findDeviceID (resolvedName);
        if (outputDevID == kAudioObjectUnknown)
        {
            CURVE_AUDIO_LOG ("[TapHealth FAIL] Target physical device '%s' not found", resolvedName.toRawUTF8());
            return false;
        }

        // Verify the physical hardware device is alive
        AudioObjectPropertyAddress aliveProp = {
            kAudioDevicePropertyDeviceIsAlive,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };
        UInt32 isAlive = 0;
        UInt32 aliveSize = sizeof (isAlive);
        if (AudioObjectGetPropertyData (outputDevID, &aliveProp, 0, NULL, &aliveSize, &isAlive) != noErr || isAlive == 0)
        {
            CURVE_AUDIO_LOG ("[TapHealth FAIL] Target physical device '%s' is not alive", resolvedName.toRawUTF8());
            return false;
        }

        // Verify physical hardware sample rate matches current tap session
        AudioObjectPropertyAddress rateProp = {
            kAudioDevicePropertyNominalSampleRate,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };
        Float64 actualHardwareRate = 0.0;
        UInt32 rateSize = sizeof (actualHardwareRate);
        if (AudioObjectGetPropertyData (outputDevID, &rateProp, 0, NULL, &rateSize, &actualHardwareRate) == noErr)
        {
            if (actualHardwareRate > 0.0 && currentSampleRate > 0.0 && std::abs (actualHardwareRate - currentSampleRate) >= 1.0)
            {
                CURVE_AUDIO_LOG ("[TapHealth FAIL] Physical hardware rate mismatch: actual=%.1f, tap current=%.1f",
                                 actualHardwareRate, currentSampleRate);
                return false;
            }
        }

        if (const auto unknown = ring.unknownLayouts.exchange (0, std::memory_order_relaxed); unknown > 0)
            CURVE_AUDIO_LOG ("[TapGuard] %u callbacks without the tap's audio where it's expected: kept silent", unknown);

        // The interface restarted under the tap, which has been silent since: made again, unless
        // that keeps happening, when it stays silent for longer first
        if (ring.guard.isBlocked())
        {
            const bool rebuild = restartPacing.shouldRebuild (juce::Time::getMillisecondCounter());
            CURVE_AUDIO_LOG ("[TapGuard] The interface restarted under the loopback, a gap of %u ms. Silenced since, holding back a peak of %.1f dB. %s",
                             ring.guard.getGapMs(), juce::Decibels::gainToDecibels (ring.blockedPeak.load (std::memory_order_relaxed)),
                             rebuild ? "Making the tap again" : "Waiting before making the tap again");
            return ! rebuild;
        }

        const bool isRunning = ring.deviceRunning.load (std::memory_order_acquire);

        auto checkNow = juce::Time::getMillisecondCounter();
        auto started = sessionStartTimeMs.load (std::memory_order_relaxed);

        if (isRunning)
        {
            // Transition from not running (paused) to running: mark resume timestamp
            if (! wasRunningAtLastCheck)
            {
                lastResumeTimeMs.store (checkNow, std::memory_order_release);
            }
            wasRunningAtLastCheck = true;
            lastRunningTimeMs.store (checkNow, std::memory_order_release);
        }
        else
        {
            wasRunningAtLastCheck = false;

            // Not running: device is either spinning up after initialization, or temporarily
            // paused by CoreAudio HAL (e.g. another client paused/resumed IO on the shared hardware interface).
            auto lastRunning = lastRunningTimeMs.load (std::memory_order_relaxed);
            auto lastIo = ring.lastCallbackMs.load (std::memory_order_relaxed);
            auto mostRecentActive = std::max (lastRunning, lastIo);
            if (mostRecentActive == 0)
                mostRecentActive = started;

            auto elapsedNotRunning = (mostRecentActive > 0 && checkNow >= mostRecentActive) ? (checkNow - mostRecentActive) : 0;
            if (elapsedNotRunning > 3000)
            {
                CURVE_AUDIO_LOG ("[TapHealth FAIL] Aggregate device not running for %u ms > 3000 ms", elapsedNotRunning);
                return false;
            }
            // Still within pause/startup grace period: aggregate device is spinning up or paused by HAL, do not fail.
        }

        // Verify tap object is still valid in coreaudiod
        if (! ring.tapValid.load (std::memory_order_acquire))
        {
            CURVE_AUDIO_LOG ("[TapHealth FAIL] macOS no longer has the tap, or its device");
            return false;
        }

        // Frame delivery watchdog: sample "now" right at evaluation to ensure accurate elapsed time.
        // Only evaluate watchdog when the device is actively running and has had time to start/resume.
        // Guards against integer underflow if an audio callback delivered a buffer during the IPC calls above.
        if (isRunning)
        {
            auto watchdogNow = juce::Time::getMillisecondCounter();
            auto resumeTime = lastResumeTimeMs.load (std::memory_order_relaxed);
            if (resumeTime == 0)
                resumeTime = started;

            auto elapsedSinceResume = (resumeTime > 0 && watchdogNow >= resumeTime) ? (watchdogNow - resumeTime) : 0;

            if (elapsedSinceResume > 2500)
            {
                auto lastBuffer = ring.lastDeliveryMs.load (std::memory_order_acquire);
                auto lastIo = ring.lastCallbackMs.load (std::memory_order_acquire);

                // If lastBuffer is in the future relative to watchdogNow (e.g. delivered on audio thread
                // right while checking), elapsed is 0 ms.
                juce::uint32 elapsedBuf = (lastBuffer > 0 && watchdogNow >= lastBuffer) ? (watchdogNow - lastBuffer) : 0;
                juce::uint32 elapsedIo = (lastIo > 0 && watchdogNow >= lastIo) ? (watchdogNow - lastIo) : 0;
                juce::ignoreUnused (elapsedIo);

                if (lastBuffer == 0 || elapsedBuf > 2000)
                {
                    CURVE_AUDIO_LOG ("[TapHealth FAIL] Watchdog triggered! now=%u, started=%u, lastBuffer=%u (elapsedBuf=%u ms > 2000 ms), lastIo=%u (elapsedIo=%u ms)",
                                     watchdogNow, started, lastBuffer, elapsedBuf, lastIo, elapsedIo);
                    return false;
                }
            }
        }

        return ! hasPersistentFifoTrouble();
    }

    // What of isTapHealthyInternal() can be told without asking macOS. Anything here gets it that
    // check, which decides
    bool looksWrong (const juce::String& targetDevice, double sampleRate, int bufferSize)
    {
        const juce::ScopedLock sl (lock);

        if (! hasTap || ! capture.isActive() || ring.guard.isBlocked() || ! ring.tapValid.load (std::memory_order_acquire))
            return true;

        if ((sampleRate > 0.0 && std::abs (currentSampleRate - sampleRate) >= 1.0)
            || (bufferSize > 0 && tapBufferSizeFor (bufferSize) != requestedTapBufferSize)
            || (targetDevice.isNotEmpty() && currentDeviceName.isNotEmpty() && currentDeviceName != targetDevice))
            return true;

        // The audio stopped coming. The last can be just after now
        const auto last = ring.lastDeliveryMs.load (std::memory_order_acquire);
        const auto now = juce::Time::getMillisecondCounter();

        if (last == 0 || (now >= last && now - last > 2000))
            return true;

        return hasFifoTroubleSinceLastCheck();
    }

    // For looksWrong(): begins the next stretch to count over, unless there was trouble in this one,
    // which hasPersistentFifoTrouble() then finds in the full check
    bool hasFifoTroubleSinceLastCheck()
    {
        const auto now = juce::Time::getMillisecondCounter();
        const auto events = fifoTroubleEvents.load (std::memory_order_relaxed);
        const auto missed = OutputInterfaceLoopbackNode::missedBlocks.load (std::memory_order_relaxed);

        if (lastTroubleCheckMs != 0 && now >= lastTroubleCheckMs)
        {
            const auto elapsed = now - lastTroubleCheckMs;

            if (elapsed < 1000)
                return false;

            if (LoopbackFifo::isTapTrouble (events - troubleEventsAtLastCheck, missed - missedBlocksAtLastCheck, elapsed))
                return true;
        }

        lastTroubleCheckMs = now;
        troubleEventsAtLastCheck = events;
        missedBlocksAtLastCheck = missed;
        return false;
    }

    // True when the listening nodes' FIFOs have been dropping or running dry more than a few
    // times a second for at least a second, other than because Curve's own audio thread is
    // overloaded. At most one rebuild every 10 s for this, in case the cause is elsewhere.
    bool hasPersistentFifoTrouble()
    {
        const auto now = juce::Time::getMillisecondCounter();
        const auto events = fifoTroubleEvents.load (std::memory_order_relaxed);
        const auto missed = OutputInterfaceLoopbackNode::missedBlocks.load (std::memory_order_relaxed);

        if (lastTroubleCheckMs == 0 || now < lastTroubleCheckMs)
        {
            lastTroubleCheckMs = now;
            troubleEventsAtLastCheck = events;
            missedBlocksAtLastCheck = missed;
            return false;
        }

        const auto elapsed = now - lastTroubleCheckMs;
        if (elapsed < 1000)
            return false;

        const auto newEvents = events - troubleEventsAtLastCheck;
        lastTroubleCheckMs = now;
        troubleEventsAtLastCheck = events;
        const auto newMissed = missed - missedBlocksAtLastCheck;
        missedBlocksAtLastCheck = missed;

        if (! LoopbackFifo::isTapTrouble (newEvents, newMissed, elapsed) || (lastTroubleRebuildMs != 0 && now - lastTroubleRebuildMs < 10000))
            return false;

        CURVE_AUDIO_LOG ("[TapHealth FAIL] FIFO trouble: %u drops/underruns in %u ms", newEvents, elapsed);
        lastTroubleRebuildMs = now;
        return true;
    }

    bool isTapHealthy (const juce::String& targetDevice, double sampleRate, int bufferSize)
    {
        const juce::ScopedLock sl (lock);
        return isTapHealthyInternal (targetDevice, sampleRate, bufferSize);
    }

    bool ensureInitialized (const juce::String& targetDeviceName, double sampleRate, int samplesPerBlock, bool forceReinit = false)
    {
        const juce::ScopedLock sl (lock);

        heldBack = false;
        const bool made = initialize (targetDeviceName, sampleRate, samplesPerBlock, forceReinit);

        // A failure from when it began, which a later attempt that fails too doesn't move. Waiting
        // for macOS to be answered, or not wanted, isn't one
        if (made || heldBack || activeTapCount.load (std::memory_order_relaxed) <= 0)
            tapFailingSinceMs.store (0);
        else if (tapFailingSinceMs.load() == 0)
            tapFailingSinceMs.store (juce::jmax ((juce::uint32) 1, juce::Time::getMillisecondCounter()));

        return made;
    }

private:
    bool heldBack = false; // the last attempt waited, e.g. for the microphone question to be answered

    bool initialize (const juce::String& targetDeviceName, double sampleRate, int samplesPerBlock, bool forceReinit)
    {

        if (activeTapCount.load (std::memory_order_relaxed) <= 0)
        {
            stopAndDestroy();
            return false;
        }

        currentBufferSize = samplesPerBlock;

        juce::String resolvedName = targetDeviceName;
        if (resolvedName.isEmpty())
        {
            if (auto* settings = getUserSettings())
                if (auto savedState = settings->getXmlValue ("audioDeviceState"))
                    resolvedName = savedState->getStringAttribute ("audioOutputDeviceName");
        }

        CURVE_AUDIO_LOG ("[SharedTapSession] ensureInitialized: target='%s', sr=%.1f, bs=%d, forceReinit=%d",
                         resolvedName.toRawUTF8(), sampleRate, samplesPerBlock, (int)forceReinit);

        if (! forceReinit && isTapHealthyInternal (resolvedName, sampleRate, samplesPerBlock))
        {
            return true;
        }

        // Starting the tap would make macOS ask about the microphone and block this thread, usually
        // the message thread, until it's answered: asked first, and the resilience manager's health
        // check makes the tap once it is (see MicrophonePermission)
        if (MicrophonePermission::askIfUndetermined())
        {
            CURVE_AUDIO_LOG ("[SharedTapSession] ensureInitialized: waiting for microphone permission");
            heldBack = true;
            return false;
        }

        // Likewise when Curve was replaced on disk: macOS would ask again, each time (see AppReplacement)
        if (AppReplacement::holdIfReplaced())
        {
            CURVE_AUDIO_LOG ("[SharedTapSession] ensureInitialized: Curve was replaced on disk, not tapping");
            heldBack = true;
            return false;
        }

        stopAndDestroy();
        [NSThread sleepForTimeInterval:0.040];

        @autoreleasepool 
        {
            AudioObjectID outputDevID = findDeviceID (resolvedName);
            CFStringRef outputUID = getDeviceUID (outputDevID);
            if (outputUID == NULL)
                return false;

            const auto uid = juce::String::fromCFString (outputUID);
            CFRelease (outputUID);

            CURVE_AUDIO_LOG ("[SharedTapSession] Resolved output device: target='%s' -> id=%u, uid='%s'",
                             resolvedName.toRawUTF8(), (unsigned) outputDevID, uid.toRawUTF8());

            // Wait for the physical device to finish switching its hardware PLL sample rate
            AudioObjectPropertyAddress srProp = { kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            if (outputDevID != kAudioObjectUnknown && sampleRate > 0.0)
            {
                Float64 physRate = 0.0;
                UInt32 rateSize = sizeof(physRate);
                for (int retry = 0; retry < 40; ++retry)
                {
                    if (AudioObjectGetPropertyData (outputDevID, &srProp, 0, NULL, &rateSize, &physRate) == noErr)
                    {
                        if (std::abs (physRate - sampleRate) < 1.0)
                            break;
                    }
                    [NSThread sleepForTimeInterval:0.025];
                }
            }

            requestedTapBufferSize = tapBufferSizeFor (samplesPerBlock);

            if (! capture.start (uid, requestedTapBufferSize))
                return false;

            const auto startNow = juce::Time::getMillisecondCounter();
            sessionStartTimeMs.store (startNow, std::memory_order_release);
            lastRunningTimeMs.store (startNow, std::memory_order_release);
            lastResumeTimeMs.store (startNow, std::memory_order_release);
            wasRunningAtLastCheck = true;
            currentDeviceName = resolvedName;
            currentSampleRate = sampleRate;
            hasTap = true;
            tapCapturesAllOutputs.store (ring.capturesAllOutputs.load());
            return true;
        }
    }
};

static SharedTapSession& getSharedTapSession()
{
    static SharedTapSession s_session;
    return s_session;
}

//==============================================================================
OutputInterfaceLoopbackNode::OutputInterfaceLoopbackNode()
    : AudioPluginInstance (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      ringBuffer (maxTapChannels, ringBufferCapacity)
{
    if (auto* settings = getUserSettings())
        if (auto savedState = settings->getXmlValue ("audioDeviceState"))
            targetOutputDeviceName = savedState->getStringAttribute ("audioOutputDeviceName");

    isActiveInGraph.store (false, std::memory_order_release);
}

OutputInterfaceLoopbackNode::~OutputInterfaceLoopbackNode()
{
    getSharedTapSession().removeListener (this);

    if (isActiveInGraph.load (std::memory_order_relaxed))
    {
        activeTapCount.fetch_sub (1, std::memory_order_relaxed);
        juce::MessageManager::callAsync ([]
        {
            if (activeTapCount.load (std::memory_order_relaxed) <= 0)
            {
                getSharedTapSession().updateMuteBehavior (false);
                tapFailingSinceMs.store (0); // nothing wants it: whatever went wrong is over
            }

            VolumeKeyManager::loopbackUsageChanged();
        });
    }
}

void OutputInterfaceLoopbackNode::setTargetOutputDeviceName (const juce::String& name)
{
    if (targetOutputDeviceName != name)
    {
        targetOutputDeviceName = name;
        auto& session = getSharedTapSession();
        bool tappingAnother = false;

        {
            const juce::ScopedLock sl (session.lock);
            tappingAnother = session.currentDeviceName.isNotEmpty() && session.currentDeviceName != name && session.hasTap;
        }

        if (tappingAnother)
        {
            session.stopAndDestroy();
            refreshCapture();
        }
    }
}

void OutputInterfaceLoopbackNode::refreshCapture()
{
    // Not yet prepared by the graph: it will be, with the real rate and block size
    if (isActiveInGraph.load (std::memory_order_acquire) && getSampleRate() > 0.0 && getBlockSize() > 0)
    {
        isCapturing.store (false, std::memory_order_release);
        prepareToPlay (getSampleRate(), getBlockSize());
    }
}

void OutputInterfaceLoopbackNode::setActiveState (bool shouldBeActive)
{
    if (isActiveInGraph.load (std::memory_order_relaxed) == shouldBeActive)
        return;

    isActiveInGraph.store (shouldBeActive, std::memory_order_release);

    if (shouldBeActive)
    {
        activeTapCount.fetch_add (1, std::memory_order_relaxed);
        getSharedTapSession().updateMuteBehavior (true);
    }
    else
    {
        activeTapCount.fetch_sub (1, std::memory_order_relaxed);
        juce::MessageManager::callAsync ([]
        {
            if (activeTapCount.load (std::memory_order_relaxed) <= 0)
            {
                getSharedTapSession().updateMuteBehavior (false);
                tapFailingSinceMs.store (0); // nothing wants it: whatever went wrong is over
            }
        });
    }

    VolumeKeyManager::loopbackUsageChanged();

    if (shouldBeActive)
    {
        // Not yet prepared by the graph: it will be, with the real rate and block size. Building
        // the tap from defaults here would leave it at the wrong buffer size.
        if (getSampleRate() > 0.0 && getBlockSize() > 0)
        {
            isCapturing.store (false, std::memory_order_release);
            prepareToPlay (getSampleRate(), getBlockSize());
        }
    }
    else
    {
        releaseResources();
    }
}

void OutputInterfaceLoopbackNode::updateGlobalMuteBehavior()
{
    getSharedTapSession().updateMuteBehavior (activeTapCount.load (std::memory_order_relaxed) > 0);
}

bool OutputInterfaceLoopbackNode::isAnyTapActiveInGraph()
{
    return activeTapCount.load (std::memory_order_relaxed) > 0;
}

OutputInterfaceLoopbackNode::TapStatus OutputInterfaceLoopbackNode::getTapStatus()
{
    TapStatus status;
    status.wanted = activeTapCount.load (std::memory_order_relaxed) > 0;

    if (! status.wanted)
        return status;

    const auto failingSince = tapFailingSinceMs.load();
    status.failing = failingSince != 0 && juce::Time::getMillisecondCounter() - failingSince > 3000;
    status.capturesAllOutputs = ! status.failing && tapCapturesAllOutputs.load();
    return status;
}

void OutputInterfaceLoopbackNode::warmUpTap (const juce::String& targetDevice, double sampleRate, int bufferSize)
{
    if (activeTapCount.load (std::memory_order_relaxed) > 0)
    {
        auto& session = getSharedTapSession();
        session.ensureInitialized (targetDevice, sampleRate, bufferSize);
        session.updateMuteBehavior (true);
    }
}

bool OutputInterfaceLoopbackNode::ensureTapHealthy (const juce::String& targetDevice, double sampleRate, int bufferSize, bool forceReinit)
{
    if (! isAnyTapActiveInGraph())
        return true;

    auto& session = getSharedTapSession();
    if (forceReinit || ! session.isTapHealthy (targetDevice, sampleRate, bufferSize))
    {
        CURVE_AUDIO_LOG ("[TapHealth] ensureTapHealthy: tap UNHEALTHY/FORCED (force=%d) for '%s' @ %.1f. Calling ensureInitialized(forceReinit=true)...",
                         (int)forceReinit, targetDevice.toRawUTF8(), sampleRate);
        if (session.ensureInitialized (targetDevice, sampleRate, bufferSize, true /* forceReinit */))
        {
            session.updateMuteBehavior (true);

            // Each node's audio thread discards what it had from the old tap, as the FIFO's reader
            const juce::SpinLock::ScopedLockType sl (session.listenerLock);
            for (size_t i = 0; i < session.numListeners; ++i)
            {
                if (auto* node = session.listeners[i])
                {
                    node->discardRequested.store (true, std::memory_order_release);
                    node->isCapturing.store (true, std::memory_order_release);
                }
            }
            return true;
        }
        return false;
    }
    return true;
}

bool OutputInterfaceLoopbackNode::isTapHealthy (const juce::String& targetDevice, double sampleRate, int bufferSize)
{
    return getSharedTapSession().isTapHealthy (targetDevice, sampleRate, bufferSize);
}

bool OutputInterfaceLoopbackNode::doesTapLookWrong (const juce::String& targetDevice, double sampleRate, int bufferSize)
{
    return isAnyTapActiveInGraph() && getSharedTapSession().looksWrong (targetDevice, sampleRate, bufferSize);
}

bool OutputInterfaceLoopbackNode::isCapturingFrom (const juce::String& deviceName)
{
    auto& session = getSharedTapSession();
    const juce::ScopedLock sl (session.lock);

    if (! session.hasTap || session.currentDeviceName != deviceName || ! session.capture.isActive())
        return false;

    // Its device can take a moment to start, longer with Bluetooth
    const auto now = juce::Time::getMillisecondCounter();
    const auto last = session.ring.lastCallbackMs.load();   // can be just after now
    return now - session.sessionStartTimeMs.load() > 100 && (last >= now || now - last < 60);
}

void OutputInterfaceLoopbackNode::updateLeftOutApps()
{
    auto& session = getSharedTapSession();
    const juce::ScopedLock sl (session.lock);
    session.capture.updateLeftOutApps();
}

juce::StringArray OutputInterfaceLoopbackNode::findAppsPlaying()
{
    return LoopbackTap::findAppsPlaying();
}

void OutputInterfaceLoopbackNode::teardownTap()
{
    getSharedTapSession().stopAndDestroy();
}

// What's in the ring buffer past a reset is never read, so it isn't cleared
void OutputInterfaceLoopbackNode::resetBuffers()
{
    juce::ScopedLock lock (getCallbackLock());
    fifo.reset();
    ringReader.reset();
    discardRequested.store (false, std::memory_order_relaxed);
    dropCrossfade.stop();
    isPrimed.store (false, std::memory_order_release);
    hadUnderrunLastBlock.store (false, std::memory_order_release);
}

void OutputInterfaceLoopbackNode::syncSystemOutputDevice (const juce::String& targetDeviceName)
{
    AudioObjectID targetID = findDeviceID (targetDeviceName);
    if (targetID == kAudioObjectUnknown)
    {
        return;
    }

    AudioObjectPropertyAddress defaultOutputAddress = {
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    AudioObjectID currentDefault = kAudioObjectUnknown;
    UInt32 curSize = sizeof (currentDefault);
    if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &defaultOutputAddress, 0, NULL, &curSize, &currentDefault) == noErr)
    {
        if (currentDefault != targetID)
        {
            AudioObjectSetPropertyData (kAudioObjectSystemObject, &defaultOutputAddress, 0, NULL, sizeof (AudioObjectID), &targetID);
        }
    }
}

void OutputInterfaceLoopbackNode::setAudioWorkgroup (const juce::AudioWorkgroup& workgroup)
{
    juce::ignoreUnused (workgroup);
}

bool OutputInterfaceLoopbackNode::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannels() != 0)
        return false;

    auto outputSet = layouts.getMainOutputChannelSet();
    if (outputSet.isDisabled())
        return true;

    int numOuts = outputSet.size();
    return (numOuts >= 1 && numOuts <= 32);
}

void OutputInterfaceLoopbackNode::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    getSharedTapSession().removeListener (this);

    {
        // Lock only around buffer reset so hot-swapping does not block the audio thread
        juce::ScopedLock lock (getCallbackLock());
        volumeGain.reset (sampleRate > 0.0 ? sampleRate : Curve::AudioConstants::defaultSampleRate, 0.05);
        const auto volume = OutputVolume::setting.load (std::memory_order_relaxed);
        volumeGain.setCurrentAndTargetValue (volume.loopbackGain());
        seenTargetSwitches = OutputVolume::blockTargetSwitches.load (std::memory_order_relaxed);
        restartFade.reset (sampleRate > 0.0 ? sampleRate : Curve::AudioConstants::defaultSampleRate, 0.3);
        restartFade.setCurrentAndTargetValue (1.0f);
    }

    if (isActiveInGraph.load (std::memory_order_acquire))
        preparedChannels.prepare (juce::jmin (maxTapChannels, getTotalNumOutputChannels()), [this] (int ch)
        {
            juce::FloatVectorOperations::clear (ringBuffer.getWritePointer (ch), ringBufferCapacity);
            juce::FloatVectorOperations::clear (dropFadeBuffer.getWritePointer (ch), maxDropFade);
        });

    resetBuffers();

    if (! isActiveInGraph.load (std::memory_order_acquire))
        return;

    // The tap made for this rate and device first, so none is taken from one left from before
    auto& session = getSharedTapSession();
    session.ensureInitialized (targetOutputDeviceName, sampleRate, samplesPerBlock);
    session.addListener (this);
    session.updateMuteBehavior (true);
    isCapturing.store (true, std::memory_order_release);
}

void OutputInterfaceLoopbackNode::releaseResources()
{
    // Off the list first, as ensureTapHealthy() sets it for each node on it
    getSharedTapSession().removeListener (this);
    isCapturing.store (false, std::memory_order_release);

    // Reset buffer tracking without destroying the underlying OS CoreAudio tap stream.
    resetBuffers();
}

void OutputInterfaceLoopbackNode::pushCaptured (const float* const* channelData, int numChannels, int numSamples)
{
    if (numChannels <= 0 || numSamples <= 0 || channelData == nullptr) return;

    int start1, size1, start2, size2;
    fifo.prepareToWrite (numSamples, start1, size1, start2, size2);

    int totalSpace = size1 + size2;
    if (totalSpace < numSamples)
    {
        // Can't happen with the tap's chunks and Curve's blocks up to 4096: the node leaves less than
        // half the FIFO filled, and the ring gives half of it at most (see tests/loopback-fifo)
        return;
    }

    // Only what the node gives out: the tap can have more channels, and the FIFO always does. It's
    // emptied when the node's channels change, as it's prepared again
    int destChannels = juce::jmin (preparedChannels.get(), getTotalNumOutputChannels());
    int copyChannels = juce::jmin (destChannels, numChannels);

    for (int ch = 0; ch < copyChannels; ++ch)
    {
        const float* src = channelData[ch];
        if (src != nullptr)
        {
            if (size1 > 0)
                ringBuffer.copyFrom (ch, start1, src, size1);
            if (size2 > 0)
                ringBuffer.copyFrom (ch, start2, src + size1, size2);
        }
        else
        {
            if (size1 > 0)
                ringBuffer.clear (ch, start1, size1);
            if (size2 > 0)
                ringBuffer.clear (ch, start2, size2);
        }
    }

    for (int ch = copyChannels; ch < destChannels; ++ch)
    {
        if (size1 > 0)
            ringBuffer.clear (ch, start1, size1);
        if (size2 > 0)
            ringBuffer.clear (ch, start2, size2);
    }

    fifo.finishedWrite (size1 + size2);
}

void OutputInterfaceLoopbackNode::takeCapturedAudio (LoopbackRing& ring)
{
    const bool unbroken = ringReader.pull (ring, [this] (const float* const* channels, int numChannels, int numFrames)
    {
        pushCaptured (channels, numChannels, numFrames);
    });

    lastTapChunk.store (ring.chunk.load (std::memory_order_relaxed), std::memory_order_relaxed);

    // What's in the FIFO is from before a gap: primes afresh
    if (! unbroken)
    {
        fifo.finishedRead (fifo.getNumReady());
        dropCrossfade.stop();
        isPrimed.store (false, std::memory_order_release);
    }

    // Whichever node comes first passes on what the log wants to know
    if (AudioDiagnostics::isRecording())
        AudioDiagnostics::recordTap (ring.deliveries.exchange (0, std::memory_order_relaxed),
                                     ring.chunk.load (std::memory_order_relaxed),
                                     ring.longestGapUs.exchange (0, std::memory_order_relaxed),
                                     ring.peak.exchange (0.0f, std::memory_order_relaxed),
                                     ring.emptyCallbacks.exchange (0, std::memory_order_relaxed));
}

void OutputInterfaceLoopbackNode::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    readCapturedAudio (buffer);

    if (restartFade.isSmoothing() && isPrimed.load (std::memory_order_relaxed))
        restartFade.applyGain (buffer, buffer.getNumSamples());

    // The volume keys, when they control the loopback volume. Left untouched at full volume,
    // so the audio stays bit-perfect.
    // When the volume moves to or from Curve's output, jump with the output player in the same
    // callback, rather than ramping against it
    const auto gain = OutputVolume::blockLoopbackGain.load (std::memory_order_relaxed);
    const auto switches = OutputVolume::blockTargetSwitches.load (std::memory_order_relaxed);

    if (switches != seenTargetSwitches)
    {
        seenTargetSwitches = switches;
        volumeGain.setCurrentAndTargetValue (gain);
    }
    else
    {
        volumeGain.setTargetValue (gain);
    }

    if (volumeGain.isSmoothing())
    {
        volumeGain.applyGain (buffer, buffer.getNumSamples());
    }
    else if (volumeGain.getCurrentValue() <= 0.0f)
    {
        buffer.clear();
    }
    else if (volumeGain.getCurrentValue() != 1.0f)
    {
        buffer.applyGain (volumeGain.getCurrentValue());
    }
}

void OutputInterfaceLoopbackNode::readCapturedAudio (juce::AudioBuffer<float>& buffer)
{
    buffer.clear();
    if (! isCapturing.load (std::memory_order_acquire))
        return;
    
    double sr = getSampleRate();
    if (sr <= 0.0) sr = Curve::AudioConstants::defaultSampleRate;

    auto& session = getSharedTapSession();
    takeCapturedAudio (session.ring);

    // The tap was made again: what came from the old one is dropped, and it primes afresh
    if (discardRequested.exchange (false, std::memory_order_acq_rel))
    {
        fifo.finishedRead (fifo.getNumReady());
        dropCrossfade.stop();
        isPrimed.store (false, std::memory_order_release);
        hadUnderrunLastBlock.store (false, std::memory_order_release);
        restartFade.setCurrentAndTargetValue (0.0f);
        restartFade.setTargetValue (1.0f);
    }

    const int numSamplesNeeded = buffer.getNumSamples();

    // Nothing asked for isn't an underrun
    if (numSamplesNeeded == 0)
        return;

    const int currentReady = fifo.getNumReady();
    const bool wasPrimed = isPrimed.load (std::memory_order_relaxed);

    // Levels follow the larger of Curve's block and the tap's chunks: bound the latency, and on
    // initial start, sample-rate switch, or after starvation, wait for a margin before resuming
    const int tapChunk = lastTapChunk.load (std::memory_order_relaxed);
    const int minCushion = (int) std::ceil (sr * 0.005); // room for a few missed callbacks at small blocks
    const auto plan = LoopbackFifo::plan (currentReady, wasPrimed, numSamplesNeeded, tapChunk, ringBufferCapacity, minCushion);
    AudioDiagnostics::recordFifoLevel (currentReady);

    if (plan.drop > 0)
    {
        AudioDiagnostics::recordFifoDrop (currentReady,
                                          LoopbackFifo::levels (numSamplesNeeded, tapChunk, ringBufferCapacity, minCushion).maxCushion,
                                          plan.drop);
        session.fifoTroubleEvents.fetch_add (1, std::memory_order_relaxed);
        int start1, size1, start2, size2;
        fifo.prepareToRead (plan.drop, start1, size1, start2, size2);

        // While playing, blend over the jump instead of cutting (a new drop mid-fade restarts it),
        // from a copy of what it skips, taken before the tap can write over it
        if (wasPrimed)
        {
            const int fadeLength = juce::jmin (maxDropFade, (int) std::ceil (sr * 0.002));
            const int channels = juce::jmin (buffer.getNumChannels(), preparedChannels.get());

            for (int ch = 0; ch < channels; ++ch)
            {
                const auto* ring = ringBuffer.getReadPointer (ch);
                auto* copy = dropFadeBuffer.getWritePointer (ch);

                for (int i = 0; i < fadeLength; ++i)
                    copy[i] = ring[(start1 + i) % ringBufferCapacity];
            }

            dropCrossfade.start (0, fadeLength);
        }

        fifo.finishedRead (size1 + size2);
    }

    if (! wasPrimed)
    {
        if (! plan.primed && ! plan.underrun)
            return;

        // Resuming after a gap (start, tap rebuild, starvation): fade in below, not a hard start
        hadUnderrunLastBlock.store (true, std::memory_order_relaxed);
    }

    isPrimed.store (plan.primed, std::memory_order_relaxed);
    if (plan.underrun)
        session.fifoTroubleEvents.fetch_add (1, std::memory_order_relaxed);

    // Read available frames
    int numSamplesToRead = plan.read;
    if (numSamplesToRead > 0)
    {
        int start1, size1, start2, size2;
        fifo.prepareToRead (numSamplesToRead, start1, size1, start2, size2);
        
        if (size1 + size2 > 0)
        {
            const int channels = juce::jmin (buffer.getNumChannels(), preparedChannels.get());

            for (int ch = 0; ch < channels; ++ch)
            {
                if (size1 > 0)
                    buffer.copyFrom (ch, 0, ringBuffer.getReadPointer(ch, start1), size1);
                if (size2 > 0)
                    buffer.copyFrom (ch, size1, ringBuffer.getReadPointer(ch, start2), size2);
            }
            fifo.finishedRead (size1 + size2);

            if (dropCrossfade.isActive())
            {
                for (int ch = 0; ch < channels; ++ch)
                    dropCrossfade.apply (buffer.getWritePointer (ch), dropFadeBuffer.getReadPointer (ch), maxDropFade, numSamplesToRead);
                dropCrossfade.advance (numSamplesToRead);
            }

            bool wasUnderrun = hadUnderrunLastBlock.load (std::memory_order_relaxed);
            bool willUnderrun = (numSamplesToRead < numSamplesNeeded);
            int fadeSamples = juce::jmin (numSamplesToRead, juce::jmax (32, (int) std::ceil (sr * 0.002)));

            if (wasUnderrun)
            {
                int fade = juce::jmin (fadeSamples, numSamplesToRead);
                for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                    buffer.applyGainRamp (ch, 0, fade, 0.0f, 1.0f);
                hadUnderrunLastBlock.store (false, std::memory_order_relaxed);
            }

            if (willUnderrun)
            {
                AudioDiagnostics::recordFifoUnderrun (numSamplesNeeded, numSamplesToRead);
                int fade = juce::jmin (fadeSamples, numSamplesToRead);
                for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                    buffer.applyGainRamp (ch, numSamplesToRead - fade, fade, 1.0f, 0.0f);
                hadUnderrunLastBlock.store (true, std::memory_order_relaxed);
                isPrimed.store (false, std::memory_order_relaxed); // Re-arm hysteresis on starvation
                dropCrossfade.stop();
            }
        }
    }
    else
    {
        AudioDiagnostics::recordFifoUnderrun (numSamplesNeeded, 0);
        hadUnderrunLastBlock.store (true, std::memory_order_relaxed);
        isPrimed.store (false, std::memory_order_relaxed); // Re-arm hysteresis on starvation
        dropCrossfade.stop();
    }
}

void OutputInterfaceLoopbackNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = getName();
    description.pluginFormatName = Curve::AudioConstants::internalPluginFormat;
    description.category = "Audio I/O";
    description.fileOrIdentifier = Curve::AudioConstants::loopbackIdentifier;
    description.uniqueId = Curve::AudioConstants::loopbackUniqueId;
    description.isInstrument = false;
    description.numInputChannels = 0;
    description.numOutputChannels = getMainBusNumOutputChannels();
}
