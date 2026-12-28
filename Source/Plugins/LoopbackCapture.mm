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
#include "LoopbackCapture.h"
#include "../AudioDiagnostics.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char** environ;
juce::PropertiesFile* getUserSettings();

//==============================================================================
/** What to capture, and how. */
struct LoopbackCaptureRequest
{
    juce::String outputUID;      // the output device's
    int bufferSize = 0;          // asked of the aggregate device
    std::vector<pid_t> excluded; // processes left out of the tap: Curve, and what captures for it

    // Runs only the tap's streams, not the output device's own that come with it in the aggregate
    // device, so the process that captures only takes audio in
    bool onlyTapStreams = false;
};

//==============================================================================
/**
    The loopback tap itself: a process tap on the output device, muting it, in a private aggregate
    device that runs on the output device's clock, with no drift compensation, so what's captured is
    bit-perfect. Writes to a LoopbackRing. Not thread-safe: one thread at a time.
*/
class LoopbackCapture
{
public:
    explicit LoopbackCapture (LoopbackRing& ringToWrite) : ring (ringToWrite) {}
    ~LoopbackCapture() { stop(); }

    /** Returns why it couldn't, or an empty string. ring.message says how it's set up. */
    juce::String start (const LoopbackCaptureRequest&);
    void stop();
    bool isActive() const { return procID != nullptr; }

    /** Asks macOS whether the tap and its device are still there, for ring.deviceRunning and tapValid. */
    void updateHealth();

private:
    LoopbackRing& ring;
    AudioObjectID tapID = 0, aggregateID = 0;
    AudioDeviceIOProcID procID = nullptr;

    JUCE_DECLARE_NON_COPYABLE (LoopbackCapture)
};

namespace
{
    constexpr const char* helperArgument = "--curve-loopback-helper";
    constexpr int helperRingFile = 3;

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

    AudioObjectID findProcess (pid_t pid)
    {
        auto address = propertyOf (kAudioHardwarePropertyTranslatePIDToProcessObject);
        AudioObjectID process = kAudioObjectUnknown;
        UInt32 size = sizeof (process);
        return AudioObjectGetPropertyData (kAudioObjectSystemObject, &address, sizeof (pid), &pid, &size, &process) == noErr
                 ? process : (AudioObjectID) kAudioObjectUnknown;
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
juce::String LoopbackCapture::start (const LoopbackCaptureRequest& request)
{
    stop();

    @autoreleasepool
    {
        const auto fail = [this] (const juce::String& why) { stop(); return why; };

        // Never tapped unless it's certain Curve is left out: its own output would feed back
        NSMutableArray* excluded = [NSMutableArray array];
        for (const auto pid : request.excluded)
        {
            const auto process = findProcess (pid);
            if (process == kAudioObjectUnknown)
                return fail ("process " + juce::String (pid) + " isn't known to CoreAudio, so it couldn't be left out");
            [excluded addObject: @(process)];
        }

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

void LoopbackCapture::stop()
{
    if (procID != nullptr)
    {
        AudioDeviceStop (aggregateID, procID);
        AudioDeviceDestroyIOProcID (aggregateID, procID);
        procID = nullptr;
    }

    if (aggregateID != 0)
        AudioHardwareDestroyAggregateDevice (std::exchange (aggregateID, 0));

    if (tapID != 0)
        AudioHardwareDestroyProcessTap (std::exchange (tapID, 0));
}

void LoopbackCapture::updateHealth()
{
    UInt32 isRunning = 0;
    const bool deviceThere = aggregateID != 0 && read (aggregateID, propertyOf (kAudioDevicePropertyDeviceIsRunning), isRunning);

    CFTypeRef description = nullptr;
    const bool tapThere = tapID != 0 && read (tapID, propertyOf (kAudioTapPropertyDescription), description) && description != nullptr;
    if (description != nullptr)
        CFRelease (description);

    ring.deviceRunning.store (deviceThere && isRunning != 0, std::memory_order_release);
    ring.tapValid.store (deviceThere && tapThere, std::memory_order_release);
}

//==============================================================================
void LoopbackSwitchMute::begin (std::function<bool()> isDoneIn)
{
    isDone = std::move (isDoneIn);
    startedMs = juce::Time::getMillisecondCounter();
    startTimer (25);

    if (tap != 0)
        return;

    @autoreleasepool
    {
        // As in LoopbackCapture::start(): Curve's own output is never muted
        const auto self = findProcess (getpid());

        if (self == kAudioObjectUnknown)
            return end();

        CATapDescription* description = [[[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses: @[ @(self) ]] autorelease];
        description.UUID = [NSUUID UUID];
        description.muteBehavior = CATapMuted; // for as long as it's there: nothing reads it

        AudioObjectID made = 0;

        if (AudioHardwareCreateProcessTap (description, &made) != noErr || made == 0)
            return end();

        tap = made;
        CURVE_AUDIO_LOG ("[SwitchMute] Other apps muted while Curve follows macOS's output");
    }
}

void LoopbackSwitchMute::end()
{
    stopTimer();
    isDone = nullptr;

    if (tap == 0)
        return;

    AudioHardwareDestroyProcessTap ((AudioObjectID) std::exchange (tap, 0));
    CURVE_AUDIO_LOG ("[SwitchMute] Unmuted after %u ms", (unsigned) (juce::Time::getMillisecondCounter() - startedMs));
}

void LoopbackSwitchMute::timerCallback()
{
    if (isDone == nullptr || isDone() || juce::Time::getMillisecondCounter() - startedMs > limitMs)
        end();
}

//==============================================================================
LoopbackCaptureHost::LoopbackCaptureHost()
{
    // Memory with no file behind it, and no name once it's open: only a helper given it can reach it
    const auto name = "/curve." + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64());
    ringFile = shm_open (name.toRawUTF8(), O_RDWR | O_CREAT | O_EXCL, 0600);

    if (ringFile >= 0)
    {
        shm_unlink (name.toRawUTF8());
        fcntl (ringFile, F_SETFD, FD_CLOEXEC); // not for the plug-in scanner, say

        if (ftruncate (ringFile, (off_t) sizeof (LoopbackRing)) == 0)
            if (auto* memory = mmap (nullptr, sizeof (LoopbackRing), PROT_READ | PROT_WRITE, MAP_SHARED, ringFile, 0); memory != MAP_FAILED)
                ring = static_cast<LoopbackRing*> (memory);
    }

    if (ring == nullptr)
    {
        // Only this process's, so there can be no helper
        if (ringFile >= 0)
            close (std::exchange (ringFile, -1));

        ring = static_cast<LoopbackRing*> (std::calloc (1, sizeof (LoopbackRing)));
    }

    inProcess = std::make_unique<LoopbackCapture> (*ring);
}

// The ring is left for macOS to take back when Curve ends: a node may still be reading it
LoopbackCaptureHost::~LoopbackCaptureHost()
{
    *alive = false;
    stop();
}

bool LoopbackCaptureHost::start (const juce::String& outputUID, int bufferSize)
{
    stop();
    ring->measuring.store (AudioDiagnostics::isRecording());

    if (troubles > 0 && juce::Time::getMillisecondCounter() - lastTroubleMs > troubleForgottenMs)
        troubles = 0;

    auto* settings = getUserSettings();
    const bool wanted = settings == nullptr || settings->getBoolValue ("loopbackInHelper", true);
    LoopbackCaptureRequest request;
    request.outputUID = outputUID;
    request.bufferSize = bufferSize;
    request.excluded = { getpid() };

    if (wanted && ringFile >= 0 && troubles < maxTroubles)
    {
        const auto outcome = startHelper (request);

        // Refused by macOS, it would be here too. Tried again by the health check, as ever
        if (outcome != Outcome::unavailable)
            return outcome == Outcome::capturing;
    }

    request.onlyTapStreams = false;
    ring->beginGeneration();
    const auto error = inProcess->start (request);
    CURVE_AUDIO_LOG ("[LoopbackCapture] In Curve's own process: %s", error.isEmpty() ? ring->message : error.toRawUTF8());
    ring->state.store (error.isEmpty() ? LoopbackRing::running : LoopbackRing::failed);
    return error.isEmpty();
}

LoopbackCaptureHost::Outcome LoopbackCaptureHost::startHelper (const LoopbackCaptureRequest& request)
{
    ring->message[0] = 0;
    ring->state.store (LoopbackRing::starting);
    ring->beginGeneration();

    const auto executable = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    const auto parent = juce::String ((int) getpid());
    const auto bufferSize = juce::String (request.bufferSize);
    const char* arguments[] { executable.toRawUTF8(), helperArgument, parent.toRawUTF8(), bufferSize.toRawUTF8(),
                              request.outputUID.toRawUTF8(), nullptr };

    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init (&files);
    posix_spawn_file_actions_addopen (&files, 0, "/dev/null", O_RDONLY, 0);

    // Copied to its own number, it would still be closed
    if (ringFile == helperRingFile)
        posix_spawn_file_actions_addinherit_np (&files, ringFile);
    else
        posix_spawn_file_actions_adddup2 (&files, ringFile, helperRingFile);

    posix_spawn_file_actions_addinherit_np (&files, 1);
    posix_spawn_file_actions_addinherit_np (&files, 2);

    // Nothing else that's open here, nor this thread's blocked signals
    posix_spawnattr_t attributes;
    posix_spawnattr_init (&attributes);
    sigset_t none, usual;
    sigemptyset (&none);
    sigemptyset (&usual);
    sigaddset (&usual, SIGTERM);
    posix_spawnattr_setsigmask (&attributes, &none);
    posix_spawnattr_setsigdefault (&attributes, &usual);
    posix_spawnattr_setflags (&attributes, (short) (POSIX_SPAWN_CLOEXEC_DEFAULT | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF));

    const auto began = juce::Time::getMillisecondCounter();
    pid_t pid = 0;
    const int error = posix_spawn (&pid, executable.toRawUTF8(), &files, &attributes, const_cast<char* const*> (arguments), environ);
    posix_spawn_file_actions_destroy (&files);
    posix_spawnattr_destroy (&attributes);

    if (error != 0)
    {
        helperTrouble ("couldn't be started");
        return Outcome::unavailable;
    }

    helperPid.store (pid, std::memory_order_release);

    // A moment, usually. The device can take a second or two to start after waking
    const char* trouble = nullptr;
    while (ring->state.load() == LoopbackRing::starting && trouble == nullptr)
    {
        int status = 0;

        if (waitpid (pid, &status, WNOHANG) == pid)
        {
            helperPid.store (0, std::memory_order_release);
            CURVE_AUDIO_LOG ("[LoopbackCapture] The helper process ended as it started, status %d", status);

            if (ring->state.load() == LoopbackRing::starting)
                trouble = "ended before capturing";
        }
        else if (juce::Time::getMillisecondCounter() - began > 5000)
        {
            trouble = "took too long to start";
        }
        else
        {
            juce::Thread::sleep (2);
        }
    }

    const auto elapsed = juce::Time::getMillisecondCounter() - began;

    if (trouble != nullptr)
    {
        stopHelper();
        helperTrouble (trouble);
        return Outcome::unavailable;
    }

    juce::ignoreUnused (elapsed);
    CURVE_AUDIO_LOG ("[LoopbackCapture] In a helper process, %d, after %u ms: %s", (int) pid, (unsigned) elapsed, ring->message);

    if (ring->state.load() != LoopbackRing::running)
    {
        stopHelper();
        return Outcome::refused;
    }

    watchHelper (pid);
    return Outcome::capturing;
}

void LoopbackCaptureHost::helperTrouble (const char* what)
{
    ++troubles;
    lastTroubleMs = juce::Time::getMillisecondCounter();
    juce::ignoreUnused (what);
    CURVE_AUDIO_LOG ("[LoopbackCapture] The helper process %s (%d of %d before capturing in Curve's own)", what, troubles, maxTroubles);
}

void LoopbackCaptureHost::watchHelper (pid_t pid)
{
    exitSource = dispatch_source_create (DISPATCH_SOURCE_TYPE_PROC, (uintptr_t) pid, DISPATCH_PROC_EXIT, dispatch_get_main_queue());

    auto stillAlive = alive;
    dispatch_source_set_event_handler (exitSource, ^{
        // Not if it was stopped meanwhile, or another has taken its place
        if (*stillAlive && (helperPid.load() == pid || foundEnded.load() == pid) && onHelperEnded != nullptr)
            onHelperEnded();
    });
    dispatch_resume (exitSource);
}

void LoopbackCaptureHost::stopHelper()
{
    if (exitSource != nullptr)
    {
        dispatch_source_cancel (exitSource);
        dispatch_release (exitSource);
        exitSource = nullptr;
    }

    const auto pid = helperPid.load();
    if (pid <= 0)
        return;

    // Asked first, so the tap is gone in good order before the interface is closed or reopened. It
    // must be gone before another starts, as both would write to the ring
    kill (pid, SIGTERM);
    const auto began = juce::Time::getMillisecondCounter();
    bool killed = false;

    for (;;)
    {
        int status = 0;
        const auto result = waitpid (pid, &status, WNOHANG);
        if (result == pid || (result < 0 && errno == ECHILD))
            break;

        if (! killed && juce::Time::getMillisecondCounter() - began > 500)
        {
            CURVE_AUDIO_LOG ("[LoopbackCapture] The helper process didn't stop when asked, so it was ended");
            kill (pid, SIGKILL);
            killed = true;
        }

        juce::Thread::sleep (2);
    }

    helperPid.store (0, std::memory_order_release);
}

void LoopbackCaptureHost::stop()
{
    stopHelper();
    inProcess->stop();
    ring->state.store (LoopbackRing::idle);
}

bool LoopbackCaptureHost::isActive()
{
    if (inProcess->isActive())
        return true;

    const auto pid = helperPid.load();
    if (pid <= 0)
        return false;

    int status = 0;
    if (waitpid (pid, &status, WNOHANG) != pid)
        return true;

    // Whoever asked may do nothing about it, so onHelperEnded() is still called (see watchHelper())
    foundEnded.store (pid);
    helperPid.store (0, std::memory_order_release);
    helperTrouble ("ended by itself");
    return false;
}

void LoopbackCaptureHost::updateHealth()
{
    ring->measuring.store (AudioDiagnostics::isRecording(), std::memory_order_relaxed);

    if (inProcess->isActive())
        inProcess->updateHealth();
}

//==============================================================================
void LoopbackCaptureHost::runHelperIfAsked (int argc, char* argv[])
{
    if (argc != 5 || std::strcmp (argv[1], helperArgument) != 0)
        return;

    const auto parent = (pid_t) std::atoi (argv[2]);

    // Ends with Curve, however Curve ends: left running, it would keep other apps muted
    auto* parentEnded = dispatch_source_create (DISPATCH_SOURCE_TYPE_PROC, (uintptr_t) parent, DISPATCH_PROC_EXIT,
                                                dispatch_get_global_queue (QOS_CLASS_USER_INITIATED, 0));
    dispatch_source_set_event_handler (parentEnded, ^{ _exit (0); });
    dispatch_resume (parentEnded);

    if (getppid() != parent)
        _exit (0);

    auto* memory = mmap (nullptr, sizeof (LoopbackRing), PROT_READ | PROT_WRITE, MAP_SHARED, helperRingFile, 0);
    if (memory == MAP_FAILED)
        _exit (1);

    auto& ring = *static_cast<LoopbackRing*> (memory);

    @autoreleasepool
    {
        // Not slowed down for having no windows
        [[[NSProcessInfo processInfo] beginActivityWithOptions: NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical
                                                        reason: @"Capturing audio for Curve"] retain];
    }

    static LoopbackCapture capture (ring);

    signal (SIGTERM, SIG_IGN);
    auto* asked = dispatch_source_create (DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_main_queue());
    dispatch_source_set_event_handler (asked, ^{ capture.stop(); _exit (0); });
    dispatch_resume (asked);

    LoopbackCaptureRequest request;
    request.bufferSize = std::atoi (argv[3]);
    request.outputUID = juce::String::fromUTF8 (argv[4]);
    request.excluded = { parent, getpid() };
    request.onlyTapStreams = true;

    if (const auto error = capture.start (request); error.isNotEmpty())
    {
        error.copyToUTF8 (ring.message, sizeof (ring.message));
        ring.state.store (LoopbackRing::failed);
        _exit (0);
    }

    ring.state.store (LoopbackRing::running);

    auto* health = dispatch_source_create (DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer (health, dispatch_time (DISPATCH_TIME_NOW, NSEC_PER_SEC), 2 * NSEC_PER_SEC, NSEC_PER_SEC / 2);
    dispatch_source_set_event_handler (health, ^{ @autoreleasepool { capture.updateHealth(); } });
    dispatch_resume (health);

    dispatch_main();
}
