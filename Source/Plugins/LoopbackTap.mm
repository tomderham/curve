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

#import <Foundation/Foundation.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreAudio/AudioHardwareTapping.h>
#import <CoreAudio/CATapDescription.h>

#define DONT_SET_USING_JUCE_NAMESPACE 1
#include "LoopbackTap.h"

#include <algorithm>
#include <dlfcn.h>
#include <libproc.h>
#include <limits>
#include <map>
#include <utility>

namespace
{
    AudioObjectPropertyAddress propertyOf (AudioObjectPropertySelector selector,
                                           AudioObjectPropertyScope scope = kAudioObjectPropertyScopeGlobal)
    {
        return { selector, scope, kAudioObjectPropertyElementMain };
    }

    template <typename T>
    bool read (AudioObjectID object, AudioObjectPropertyAddress address, T& value)
    {
        UInt32 size = sizeof (value);
        return AudioObjectGetPropertyData (object, &address, 0, nullptr, &size, &value) == noErr;
    }

    AudioObjectID findDevice (const juce::String& uid)
    {
        auto address = propertyOf (kAudioHardwarePropertyTranslateUIDToDevice);
        CFStringRef name = uid.toCFString();
        AudioObjectID device = kAudioObjectUnknown;
        UInt32 size = sizeof (device);
        const auto error = AudioObjectGetPropertyData (kAudioObjectSystemObject, &address, sizeof (name), &name, &size, &device);
        CFRelease (name);
        return error == noErr ? device : (AudioObjectID) kAudioObjectUnknown;
    }

    // -1 if macOS doesn't say, when nothing's taken for the tap's
    int getNumStreams (AudioObjectID device, AudioObjectPropertyScope scope)
    {
        auto address = propertyOf (kAudioDevicePropertyStreams, scope);
        UInt32 size = 0;
        return AudioObjectGetPropertyDataSize (device, &address, 0, nullptr, &size) == noErr ? (int) (size / sizeof (AudioObjectID)) : -1;
    }

    // Turns an IOProc's streams one way off, up to firstUsed
    OSStatus useStreamsFrom (AudioObjectID device, AudioDeviceIOProcID proc, AudioObjectPropertyScope scope, int firstUsed)
    {
        auto address = propertyOf (kAudioDevicePropertyIOProcStreamUsage, scope);
        UInt32 size = 0;

        if (getNumStreams (device, scope) <= 0)
            return noErr;

        if (const auto error = AudioObjectGetPropertyDataSize (device, &address, 0, nullptr, &size); error != noErr)
            return error;

        juce::HeapBlock<char> storage (juce::jmax ((size_t) size, sizeof (AudioHardwareIOProcStreamUsage)), true);
        auto* usage = reinterpret_cast<AudioHardwareIOProcStreamUsage*> (storage.get());
        usage->mIOProc = (void*) proc;

        if (const auto error = AudioObjectGetPropertyData (device, &address, 0, nullptr, &size, usage); error != noErr)
            return error;

        for (UInt32 i = 0; i < usage->mNumberStreams; ++i)
            usage->mStreamIsOn[i] = (int) i >= firstUsed ? 1 : 0;

        return AudioObjectSetPropertyData (device, &address, 0, nullptr, size, usage);
    }
}

//==============================================================================
namespace
{
    std::vector<AudioObjectID> getProcesses()
    {
        auto address = propertyOf (kAudioHardwarePropertyProcessObjectList);
        UInt32 size = 0;

        if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &address, 0, nullptr, &size) != noErr)
            return {};

        std::vector<AudioObjectID> processes (size / sizeof (AudioObjectID));

        if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &address, 0, nullptr, &size, processes.data()) != noErr)
            return {};

        processes.resize (size / sizeof (AudioObjectID));
        return processes;
    }

    // The app a program is in: the outermost, as a browser's helpers are apps inside its own
    juce::String getAppContaining (pid_t pid)
    {
        char path[PROC_PIDPATHINFO_MAXSIZE] {};

        if (pid <= 0 || proc_pidpath (pid, path, sizeof (path)) <= 0)
            return {};

        NSString* full = [NSString stringWithUTF8String: path];
        const auto range = [full rangeOfString: @".app/"];

        if (full == nil || range.location == NSNotFound)
            return {};

        NSString* bundleID = [[NSBundle bundleWithPath: [full substringToIndex: range.location + 4]] bundleIdentifier];
        return bundleID != nil ? juce::String::fromUTF8 ([bundleID UTF8String]) : juce::String();
    }

    /*  The apps a process plays for, by bundle ID. Often not its own: browsers play from helpers, and
        Safari and every other app showing web pages from a system program, com.apple.WebKit.GPU, which
        only macOS can tell whose it is. Without that function, those apps just can't be left out.
    */
    juce::StringArray getAppsOf (AudioObjectID process)
    {
        juce::StringArray apps;
        CFStringRef own = nullptr;

        if (read (process, propertyOf (kAudioProcessPropertyBundleID), own) && own != nullptr)
        {
            apps.add (juce::String::fromCFString (own));
            CFRelease (own);
        }

        pid_t pid = 0;

        if (read (process, propertyOf (kAudioProcessPropertyPID), pid) && pid > 0)
        {
            apps.addIfNotAlreadyThere (getAppContaining (pid));

            static const auto getResponsible = (pid_t (*) (pid_t)) dlsym (RTLD_DEFAULT, "responsibility_get_pid_responsible_for_pid");

            if (getResponsible != nullptr)
                if (const auto responsible = getResponsible (pid); responsible > 0 && responsible != pid)
                    apps.addIfNotAlreadyThere (getAppContaining (responsible));
        }

        apps.removeEmptyStrings();
        return apps;
    }

    bool containsAny (const juce::StringArray& list, const juce::StringArray& wanted)
    {
        return std::any_of (wanted.begin(), wanted.end(), [&list] (const auto& s) { return list.contains (s); });
    }
}

std::vector<AudioObjectID> LoopbackTap::findProcessesOf (const juce::StringArray& bundleIDs)
{
    std::vector<AudioObjectID> found;

    if (! bundleIDs.isEmpty())
        @autoreleasepool
        {
            for (const auto process : getProcesses())
                if (containsAny (bundleIDs, getAppsOf (process)))
                    found.push_back (process);
        }

    return found;
}

juce::StringArray LoopbackTap::findAppsPlaying()
{
    juce::StringArray apps;

    @autoreleasepool
    {
        for (const auto process : getProcesses())
            if (UInt32 playing = 0; read (process, propertyOf (kAudioProcessPropertyIsRunningOutput), playing) && playing != 0)
                apps.mergeArray (getAppsOf (process));
    }

    return apps;
}

//==============================================================================
/*  Keeps the processes the tap leaves out up to date, as apps open and quit. macOS takes changes to a
    tap that's being read without a break in it. (From macOS 26 it can look for bundle IDs itself, but
    only a process's own: see getAppsOf().)

    macOS calls on a queue of this one's own, perhaps still once the tap has gone, so it keeps this alive.
*/
struct LoopbackTap::Exclusions : std::enable_shared_from_this<LoopbackTap::Exclusions>
{
    Exclusions (std::vector<AudioObjectID> alwaysOut, const juce::StringArray& apps) : always (std::move (alwaysOut)), bundleIDs (apps) {}
    ~Exclusions() { [description release]; dispatch_release (queue); }

    /** For a new tap's description. */
    NSArray* find()
    {
        const juce::ScopedLock sl (lock);
        current = findNow();
        return toArray (current);
    }

    /** From when it's made. */
    void begin (AudioObjectID madeTap, CATapDescription* itsDescription)
    {
        {
            const juce::ScopedLock sl (lock);
            tap = madeTap;
            description = [itsDescription retain];
        }

        watch();
        update(); // any that opened meanwhile
    }

    /** Before the tap goes. */
    void end()
    {
        {
            const juce::ScopedLock sl (lock);
            tap = 0;
        }

        unwatch();
    }

    void setApps (const juce::StringArray& apps)
    {
        {
            const juce::ScopedLock sl (lock);
            bundleIDs = apps;
        }

        watch();
        update();
    }

    std::atomic<bool> hasFailed { false }; // to change the tap: it has to be made again

private:
    juce::CriticalSection lock;
    AudioObjectID tap = 0;
    CATapDescription* description = nil;
    const std::vector<AudioObjectID> always;
    std::vector<AudioObjectID> current;
    juce::StringArray bundleIDs;
    std::map<AudioObjectID, juce::StringArray> known; // whose the processes are, which takes a while to find
    dispatch_queue_t queue = dispatch_queue_create ("com.thomasderham.curve.left-out-apps", DISPATCH_QUEUE_SERIAL);
    AudioObjectPropertyListenerBlock listener = nil; // only the thread that owns the tap

    static NSArray* toArray (const std::vector<AudioObjectID>& processes)
    {
        NSMutableArray* array = [NSMutableArray array];
        for (const auto process : processes)
            [array addObject: @(process)];
        return array;
    }

    std::vector<AudioObjectID> findNow()
    {
        auto found = always;

        if (bundleIDs.isEmpty())
        {
            known.clear();
            return found;
        }

        std::map<AudioObjectID, juce::StringArray> stillThere;

        for (const auto process : getProcesses())
        {
            const auto it = known.find (process);
            auto apps = it != known.end() ? it->second : getAppsOf (process);

            if (containsAny (bundleIDs, apps) && std::find (always.begin(), always.end(), process) == always.end())
                found.push_back (process);

            if (! apps.isEmpty()) // else asked again
                stillThere.emplace (process, std::move (apps));
        }

        known = std::move (stillThere);
        return found;
    }

    void update()
    {
        @autoreleasepool
        {
            const juce::ScopedLock sl (lock);

            if (tap == 0)
                return;

            auto wanted = findNow();

            if (wanted == current)
                return;

            description.processes = toArray (wanted);
            auto address = propertyOf (kAudioTapPropertyDescription);

            if (AudioObjectSetPropertyData (tap, &address, 0, nullptr, sizeof (description), &description) == noErr)
                current = std::move (wanted);
            else
                hasFailed.store (true);
        }
    }

    // Only while there are apps to look for
    void watch()
    {
        if (bundleIDs.isEmpty())
            return unwatch();

        if (listener != nil)
            return;

        auto self = shared_from_this();
        listener = [^(UInt32, const AudioObjectPropertyAddress*) { self->update(); } copy];
        auto address = propertyOf (kAudioHardwarePropertyProcessObjectList);
        AudioObjectAddPropertyListenerBlock (kAudioObjectSystemObject, &address, queue, listener);
    }

    void unwatch()
    {
        if (listener == nil)
            return;

        auto address = propertyOf (kAudioHardwarePropertyProcessObjectList);
        AudioObjectRemovePropertyListenerBlock (kAudioObjectSystemObject, &address, queue, listener);
        [listener release];
        listener = nil;
    }
};

//==============================================================================
LoopbackTap::LoopbackTap (LoopbackRing& ringToWrite) : ring (ringToWrite) {}
LoopbackTap::~LoopbackTap() { stop(); }

void LoopbackTap::setLeftOut (const juce::StringArray& bundleIDs)
{
    if (exclusions != nullptr)
        exclusions->setApps (bundleIDs);
}

AudioObjectID LoopbackTap::findProcess (pid_t pid)
{
    auto address = propertyOf (kAudioHardwarePropertyTranslatePIDToProcessObject);
    AudioObjectID process = kAudioObjectUnknown;
    UInt32 size = sizeof (process);
    return AudioObjectGetPropertyData (kAudioObjectSystemObject, &address, sizeof (pid), &pid, &size, &process) == noErr
             ? process : (AudioObjectID) kAudioObjectUnknown;
}

juce::String LoopbackTap::start (const LoopbackCaptureRequest& request)
{
    stop();

    @autoreleasepool
    {
        const auto fail = [this] (const juce::String& why) { stop(); return why; };

        // Never tapped unless it's certain Curve is left out: its own output would feed back
        std::vector<AudioObjectID> always;
        for (const auto pid : request.excluded)
        {
            const auto process = findProcess (pid);
            if (process == kAudioObjectUnknown)
                return fail ("process " + juce::String (pid) + " isn't known to CoreAudio, so it couldn't be left out");
            always.push_back (process);
        }

        // Not so for the apps left out: one that isn't open is left out once it is
        auto leftOut = std::make_shared<Exclusions> (std::move (always), request.leftOut);
        NSArray* excluded = leftOut->find();

        const auto outputDevice = findDevice (request.outputUID);
        if (outputDevice == kAudioObjectUnknown)
            return fail ("no output device with UID " + request.outputUID);

        NSString* outputUID = [NSString stringWithUTF8String: request.outputUID.toRawUTF8()];

        // Prefer a tap of only this device's first stream: it captures only what's headed for the
        // interface, runs on its clock (so no drift compensation is needed), keeps its channels, and
        // mutes only it. Some virtual devices don't offer one: then every output, mixed to stereo,
        // which relies on syncSystemOutputDevice to have macOS play to this device
        CATapDescription* description = [[[CATapDescription alloc] initExcludingProcesses: excluded
                                                                             andDeviceUID: outputUID
                                                                               withStream: 0] autorelease];
        ring.capturesAllOutputs.store (description == nil);

        if (description == nil)
            description = [[[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses: excluded] autorelease];

        if (description == nil)
            return fail ("couldn't describe the tap");

        description.UUID = [NSUUID UUID];
        description.muteBehavior = CATapMutedWhenTapped;

        if (const auto error = AudioHardwareCreateProcessTap (description, &tapID); error != noErr || tapID == 0)
        {
            tapID = 0;
            return fail ("couldn't make the tap, error " + juce::String ((int) error));
        }

        exclusions = std::move (leftOut);
        exclusions->begin (tapID, description);

        // The output device is there as the clock
        NSDictionary* aggregate = @{
            @(kAudioAggregateDeviceNameKey): @"Curve Loopback Tap",
            @(kAudioAggregateDeviceUIDKey): [[NSUUID UUID] UUIDString],
            @(kAudioAggregateDeviceTapListKey): @[ @{
                @(kAudioSubTapUIDKey): description.UUID.UUIDString,
                @(kAudioSubTapDriftCompensationKey): @NO
            } ],
            @(kAudioAggregateDeviceIsPrivateKey): @YES,
            @(kAudioAggregateDeviceSubDeviceListKey): @[ @{ @(kAudioSubDeviceUIDKey): outputUID } ],
            @(kAudioAggregateDeviceMainSubDeviceKey): outputUID
        };

        if (const auto error = AudioHardwareCreateAggregateDevice ((CFDictionaryRef) aggregate, &aggregateID); error != noErr)
        {
            aggregateID = 0;
            return fail ("couldn't make the aggregate device, error " + juce::String ((int) error));
        }

        auto mainDevice = propertyOf (kAudioAggregateDevicePropertyMainSubDevice);
        CFStringRef mainUID = (CFStringRef) outputUID;
        AudioObjectSetPropertyData (aggregateID, &mainDevice, 0, nullptr, sizeof (mainUID), &mainUID);

        // Its sample rate isn't set: it takes the output device's, and setting it disconnects the tap

        auto bufferSize = propertyOf (kAudioDevicePropertyBufferFrameSize);
        UInt32 frames = (UInt32) request.bufferSize, applied = 0;
        const auto bufferError = AudioObjectSetPropertyData (aggregateID, &bufferSize, 0, nullptr, sizeof (frames), &frames);
        read (aggregateID, bufferSize, applied);

        const int interfaceInputs = getNumStreams (outputDevice, kAudioObjectPropertyScopeInput);
        AudioStreamBasicDescription format {};
        read (tapID, propertyOf (kAudioTapPropertyFormat), format);
        const int tapChannels = (int) format.mChannelsPerFrame; // 0 if macOS doesn't say

        auto* out = &ring;
        __block juce::int64 lastTicks = 0;

        AudioDeviceIOBlock block = ^(const AudioTimeStamp*, const AudioBufferList* input, const AudioTimeStamp*, AudioBufferList* output, const AudioTimeStamp*)
        {
            // Left as they are, an aggregate's outputs are silent, but nothing here is worth the risk
            if (output != nullptr)
                for (UInt32 b = 0; b < output->mNumberBuffers; ++b)
                    if (output->mBuffers[b].mData != nullptr)
                        std::memset (output->mBuffers[b].mData, 0, output->mBuffers[b].mDataByteSize);

            const auto now = juce::Time::getMillisecondCounter();
            out->lastCallbackMs.store (now, std::memory_order_release);

            const int numBuffers = input != nullptr ? (int) input->mNumberBuffers : 0;
            if (numBuffers == 0)
            {
                out->emptyCallbacks.fetch_add (1, std::memory_order_relaxed);
                return;
            }

            // Only the tap's own buffers, never the interface's inputs (see TapGuard)
            const int firstBuffer = TapGuard::firstTapBuffer (numBuffers, interfaceInputs, tapChannels,
                                                              [input] (int i) { return (int) input->mBuffers[i].mNumberChannels; });
            if (firstBuffer < 0)
            {
                out->unknownLayouts.fetch_add (1, std::memory_order_relaxed);
                out->emptyCallbacks.fetch_add (1, std::memory_order_relaxed);
                return;
            }

            // Silent after a restart until the health check has made the tap again
            const bool allowed = out->guard.allows (now);
            const bool measuring = out->measuring.load (std::memory_order_relaxed);

            if (! allowed || measuring)
            {
                float peak = 0.0f;
                for (int b = firstBuffer; b < numBuffers; ++b)
                    if (const auto* samples = static_cast<const float*> (input->mBuffers[b].mData))
                    {
                        const auto range = juce::FloatVectorOperations::findMinAndMax (samples, (int) (input->mBuffers[b].mDataByteSize / sizeof (float)));
                        peak = juce::jmax (peak, -range.getStart(), range.getEnd());
                    }

                auto& highest = allowed ? out->peak : out->blockedPeak;
                if (peak > highest.load (std::memory_order_relaxed))
                    highest.store (peak, std::memory_order_relaxed);
            }

            if (! allowed)
                return;

            // One interleaved buffer, or one for each channel
            const auto& first = input->mBuffers[firstBuffer];
            const bool interleaved = first.mNumberChannels > 1;
            const int stride = (int) first.mNumberChannels;
            const int channels = interleaved ? stride : numBuffers - firstBuffer;
            const int numFrames = stride > 0 ? (int) (first.mDataByteSize / (sizeof (float) * (size_t) stride)) : 0;

            if (first.mData == nullptr || numFrames <= 0)
            {
                out->emptyCallbacks.fetch_add (1, std::memory_order_relaxed);
                return;
            }

            out->write ([&] (int ch) -> const float*
            {
                if (interleaved)
                    return static_cast<const float*> (first.mData) + ch;

                const auto& buffer = input->mBuffers[firstBuffer + ch];
                return buffer.mDataByteSize >= first.mDataByteSize ? static_cast<const float*> (buffer.mData) : nullptr;
            },
            stride, channels, numFrames);

            out->lastDeliveryMs.store (now, std::memory_order_release);

            if (measuring)
            {
                out->deliveries.fetch_add (1, std::memory_order_relaxed);
                const auto ticks = juce::Time::getHighResolutionTicks();
                const auto gap = lastTicks != 0 ? juce::Time::highResolutionTicksToSeconds (ticks - lastTicks) : 0.0;
                lastTicks = ticks;

                // Longer, and the tap was stopped, which is logged where it's done
                if (const auto us = (std::uint32_t) (gap * 1.0e6); gap < 5.0 && us > out->longestGapUs.load (std::memory_order_relaxed))
                    out->longestGapUs.store (us, std::memory_order_relaxed);
            }
            else
            {
                lastTicks = 0;
            }
        };

        if (const auto error = AudioDeviceCreateIOProcIDWithBlock (&procID, aggregateID, nullptr, block); error != noErr || procID == nullptr)
        {
            procID = nullptr;
            return fail ("couldn't make the IOProc, error " + juce::String ((int) error));
        }

        OSStatus streamError = noErr;
        if (request.onlyTapStreams)
        {
            streamError = useStreamsFrom (aggregateID, procID, kAudioObjectPropertyScopeOutput, std::numeric_limits<int>::max());

            if (const auto error = useStreamsFrom (aggregateID, procID, kAudioObjectPropertyScopeInput, juce::jmax (0, interfaceInputs)); error != noErr)
                streamError = error;
        }

        // From now, so none of it looks overdue while the device starts
        const auto now = juce::Time::getMillisecondCounter();
        ring.lastCallbackMs.store (now);
        ring.lastDeliveryMs.store (now);
        ring.deviceRunning.store (true);
        ring.tapValid.store (true);

        OSStatus startError = noErr;
        for (int attempt = 0; attempt < 5; ++attempt)
        {
            if (attempt > 0)
                [NSThread sleepForTimeInterval: 0.040];

            startError = AudioDeviceStart (aggregateID, procID);
            if (startError == noErr)
                break;
        }

        if (startError != noErr)
            return fail ("couldn't start, error " + juce::String ((int) startError)); // the tap goes too: it mutes the output

        // The nodes cope with other chunk sizes (LoopbackFifo), but it's worth knowing
        const auto message = juce::String (tapChannels) + " channels after " + juce::String (interfaceInputs) + " input streams of the interface's, buffer "
                           + juce::String ((int) applied) + " of " + juce::String ((int) frames) + " asked"
                           + (bufferError != noErr ? " (error " + juce::String ((int) bufferError) + ")" : juce::String())
                           + (streamError != noErr ? ", couldn't turn the interface's own streams off (error " + juce::String ((int) streamError) + ")" : juce::String());
        message.copyToUTF8 (ring.message, sizeof (ring.message));
        return {};
    }
}

void LoopbackTap::stop()
{
    if (procID != nullptr)
    {
        AudioDeviceStop (aggregateID, procID);
        AudioDeviceDestroyIOProcID (aggregateID, procID);
        procID = nullptr;
    }

    if (aggregateID != 0)
        AudioHardwareDestroyAggregateDevice (std::exchange (aggregateID, 0));

    if (exclusions != nullptr)
        std::exchange (exclusions, nullptr)->end();

    if (tapID != 0)
        AudioHardwareDestroyProcessTap (std::exchange (tapID, 0));
}

void LoopbackTap::updateHealth()
{
    UInt32 isRunning = 0;
    const bool deviceThere = aggregateID != 0 && read (aggregateID, propertyOf (kAudioDevicePropertyDeviceIsRunning), isRunning);

    CFTypeRef description = nullptr;
    const bool tapThere = tapID != 0 && read (tapID, propertyOf (kAudioTapPropertyDescription), description) && description != nullptr;
    if (description != nullptr)
        CFRelease (description);

    ring.deviceRunning.store (deviceThere && isRunning != 0, std::memory_order_release);
    ring.tapValid.store (deviceThere && tapThere && ! (exclusions != nullptr && exclusions->hasFailed.load()), std::memory_order_release);
}
