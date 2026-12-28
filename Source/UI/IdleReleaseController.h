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

#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

//==============================================================================
/**
    Tracks when Curve last produced audible output. Written from the audio thread
    by FadingAudioProcessorPlayer, read by IdleReleaseController on the message thread.
    Only output is measured: an input the preset doesn't use (e.g. a selected but unrouted
    interface input) carries analogue noise and would otherwise never count as silent, while
    an input the preset does route (e.g. a live microphone) shows up in the output anyway.
*/
namespace IdleAudioActivity
{
    inline std::atomic<juce::uint32> lastNonSilentMs { 0 };

    // Whether anyone wants to know: only while idle release is on
    inline std::atomic<bool> isMeasuring { false };

    // ~ -100 dBFS: below this a block counts as silence
    constexpr float silenceThreshold = 1.0e-5f;

    inline void noteBlock (const float* const* channels, int numChannels, int numSamples) noexcept
    {
        if (! isMeasuring.load (std::memory_order_relaxed))
            return;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            if (channels[ch] == nullptr)
                continue;

            auto range = juce::FloatVectorOperations::findMinAndMax (channels[ch], numSamples);

            if (juce::jmax (-range.getStart(), range.getEnd()) > silenceThreshold)
            {
                lastNonSilentMs.store (juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
                return;
            }
        }
    }

    inline void markActiveNow() noexcept
    {
        lastNonSilentMs.store (juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
    }
}

//==============================================================================
/** CoreAudio queries used by IdleReleaseController (implemented in IdleReleaseController.mm). */
namespace IdleReleaseCoreAudio
{
    enum class Direction { any, input, output };

    /** Returns the AudioObjectID of the device with this name, or 0 if not present. Some hardware,
        e.g. AirPods, has separate input and output devices of the same name, so given a direction,
        one with streams that way is preferred. */
    juce::uint32 findDeviceID (const juce::String& deviceName, Direction = Direction::any);

    /** True if any process other than Curve is running audio input or output on this device. */
    bool isAnotherProcessUsingDevice (juce::uint32 deviceID);

    /** Every audio device there is now. A device gets another ID when it's connected again. */
    std::vector<juce::uint32> getDeviceIDs();

    /** True for virtual devices such as BlackHole or Loopback, which are fed by other apps. */
    bool isVirtualDevice (juce::uint32 deviceID);

    /** Calls onChange (on a CoreAudio queue) whenever kAudioDevicePropertyDeviceIsRunningSomewhere
        changes for this device. The listener is removed when the returned token is destroyed. */
    std::shared_ptr<void> addRunningSomewhereListener (juce::uint32 deviceID, std::function<void()> onChange);
}

//==============================================================================
/**
    Optionally releases the audio interface after a period of silence, so that macOS
    no longer considers the Mac to be using audio (which otherwise blocks AirPods
    automatic switching), and re-opens it as soon as another app starts using the
    configured interface.

    Release only happens when it can be woken again reliably: no physical input is in use (an
    active input is either unconnected in the preset or a virtual device), no other process is
    using those devices, and the host isn't busy (e.g. recording). See docs/airpods-idle-release.md.
*/
class AudioResilienceManager;
struct MacOSDefaultOutputChangeNotifierBase;

class IdleReleaseController : private juce::Timer
{
public:
    using BusyPredicate = std::function<bool()>;
    using OutputHold = std::function<void (bool shouldHold)>;

    /** holdOutput (true) makes the graph output start silent when the device next starts;
        holdOutput (false) fades it in. Used to resume without a click. */
    IdleReleaseController (juce::AudioDeviceManager& dm, BusyPredicate isHostBusyIn,
                           BusyPredicate isAudioInputConnectedIn, OutputHold holdOutputIn);
    ~IdleReleaseController() override;

    /** Re-reads the idleReleaseEnabled setting. Resumes if now disabled. */
    void settingsChanged();

    /** Re-opens the interface immediately if it is currently released. */
    void resumeIfReleased();

    /** True while the interface is closed because Curve was idle, also once it's wanted back, until
        it's open: macOS may have to be asked about the microphone first. */
    bool isReleased() const { return released.load (std::memory_order_acquire) || isReopening.load (std::memory_order_acquire); }

    /** Calls back once the interface is open: now if it is already. Message thread. */
    void callWhenOpen (std::function<void()>);

    /** Call on the message thread when the graph's connections change. Re-opens the interface if
        it is released and the preset now uses a physical input. */
    void graphChanged();

    /** Call from any thread when MIDI destined for the graph arrives. Restarts the silence
        countdown, and wakes the interface if it is released (on the message thread).
        Returns true if it was released, or isn't open yet, in which case the message would be
        lost when the device restarts: the caller must hold it, and forward it from callWhenOpen(),
        called on the message thread from a callback posted after this call (which therefore runs
        after the wake has begun). */
    bool noteMidiActivity();

    static bool isEnabledInSettings();
    static void setEnabledInSettings (bool shouldBeEnabled);

private:
    void timerCallback() override;

    /** Returns why the interface can't be released right now, or nullptr if it can.
        On success, wakeDevicesOut holds the devices whose use by another app should wake Curve. */
    const char* getReasonNotToRelease (juce::StringArray& wakeDevicesOut);
    bool isPhysicalInputActive() const;
    void release (const juce::StringArray& devicesToWatch);
    void resume (const char* reason);
    void armWakeListeners();

    /** While released and following macOS's output: watches the device macOS now outputs to, in
        place of the one Curve released, and resumes if another app is already using it. */
    void watchFollowedOutput();

    juce::AudioDeviceManager& deviceManager;
    BusyPredicate isHostBusy;
    BusyPredicate isAudioInputConnected;
    OutputHold holdOutput;

    static constexpr int idleSeconds = 5;
    static constexpr juce::uint32 lookAgainSeconds = 5;

    bool enabled = false;
    std::atomic<bool> released { false };
    std::atomic<bool> isReopening { false };   // resumed, but the interface isn't open yet
    std::vector<std::function<void()>> waitingForOpen;
    bool physicalInputWasActive = false;
    const char* lastBlockingReason = nullptr;
    bool looksAgainLater = false;   // the last look had to ask macOS, and found it can't be released
    juce::uint32 lastLookMs = 0;

    juce::StringArray wakeDeviceNames;
    std::vector<juce::uint32> armedDeviceIDs, devicesWhenArmed;
    std::vector<std::shared_ptr<void>> wakeListeners;
    std::unique_ptr<MacOSDefaultOutputChangeNotifierBase> defaultOutputNotifier;
    std::shared_ptr<std::atomic<bool>> isAlive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IdleReleaseController)
};

IdleReleaseController* getIdleReleaseController();
