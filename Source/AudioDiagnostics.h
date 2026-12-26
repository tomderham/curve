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
#include "AudioDiagnosticsCore.h"
#include <atomic>
#include <functional>
#include <memory>

/*  A log of how the audio's running, for finding what's behind clicks, dropouts and latency. Off
    unless it's turned on in Preferences, and then for a day, over restarts too.

    While it's off, each place that measures only reads a flag. While it's on, the audio threads
    count, and pass records of what went wrong to the message thread, without locking or allocating;
    it writes them, with a line of figures every 10 seconds, or each second something goes wrong.
    The log stays on this Mac.
*/
class AudioDiagnostics final
{
public:
    static AudioDiagnostics& getInstance();

    /** Any thread. */
    static bool isRecording() noexcept   { return recording.load (std::memory_order_relaxed); }

    //==============================================================================
    // The message thread's

    /** When Curve opens, once its settings are there: carries on if it was on and its day isn't over. */
    void startFromSettings();

    /** From Preferences. */
    void setRecording (bool shouldRecord);

    /** When Curve quits. It carries on the next time it's opened. */
    void shutdown();

    static juce::File getLogFile();

    /** What it asks for, all on the message thread. Each can be left empty. */
    struct Sources
    {
        // The device, settings, latency and preset, as lines: written at first and when they change
        std::function<juce::String()> describeSetup;
        // Each node's load and what the workers did, in a line
        std::function<juce::String()> describeLoad;
        // A node of the preset's graph (0) or the master's (1)
        std::function<juce::String (int graph, juce::uint32 nodeID)> describeNode;
        // The dropouts the device has counted, or -1 if it doesn't
        std::function<int()> getDeviceDropouts;
    };

    void setSources (Sources);

    //==============================================================================
    // The audio thread's

    struct Callback
    {
        juce::int64 startTicks = 0;     // 0 while it's off
        juce::uint64 startCpuNs = 0;
        double blockUs = 0.0;
        int numSamples = 0;
    };

    /** At the start of the device's callback, and at its end, with the graphs it rendered. */
    static Callback beginCallback (int numSamples, double sampleRate) noexcept
    {
        return isRecording() ? getInstance().begin (numSamples, sampleRate) : Callback {};
    }

    static void endCallback (const Callback& c, const juce::AudioProcessorGraph* preset,
                             const juce::AudioProcessorGraph* master) noexcept
    {
        if (c.startTicks != 0)
            getInstance().end (c, preset, master);
    }

    /** The device is starting: the gap before its first callback isn't a late one. */
    static void deviceStarting() noexcept                              { if (isRecording()) getInstance().restartTiming(); }

    // The loopback's, from the audio thread and the tap's
    static void recordFifoUnderrun (int needed, int ready) noexcept    { if (isRecording()) getInstance().fifoUnderrun (needed, ready); }
    static void recordFifoDrop (int ready, int most, int dropped) noexcept { if (isRecording()) getInstance().fifoDrop (ready, most, dropped); }
    static void recordFifoLevel (int ready) noexcept                   { if (isRecording()) getInstance().fifoLevel (ready); }
    /** What the loopback tap did since the last call: how many deliveries, of how many samples, the
        longest apart, the peak, and how many times it had nothing. */
    static void recordTap (juce::uint32 deliveries, int samplesEach, juce::uint32 longestGapUs, float peak, juce::uint32 empty) noexcept
                                                                       { if (isRecording()) getInstance().tap (deliveries, samplesEach, longestGapUs, peak, empty); }

    /** What the output guard did, from the audio thread (see OutputGuard::Event), with levels in dBFS. */
    static void recordOutputGuard (int event, double level, double before) noexcept { if (isRecording()) getInstance().outputGuard (event, level, before); }

    //==============================================================================
    /** Writes a line at once, so not for the audio threads. Any other. See CURVE_AUDIO_LOG. */
    void log (const char* format, ...) __attribute__ ((format (printf, 2, 3)));

private:
    struct Impl;
    AudioDiagnostics();
    ~AudioDiagnostics() = delete;   // never destroyed, as audio threads can use it to the last

    Callback begin (int numSamples, double sampleRate) noexcept;
    void end (const Callback&, const juce::AudioProcessorGraph*, const juce::AudioProcessorGraph*) noexcept;
    void restartTiming() noexcept;
    void fifoUnderrun (int needed, int ready) noexcept;
    void fifoDrop (int ready, int most, int dropped) noexcept;
    void fifoLevel (int ready) noexcept;
    void tap (juce::uint32 deliveries, int samplesEach, juce::uint32 longestGapUs, float peak, juce::uint32 empty) noexcept;
    void outputGuard (int event, double level, double before) noexcept;

    inline static std::atomic<bool> recording { false };
    std::unique_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE (AudioDiagnostics)
};

#define CURVE_AUDIO_LOG(...) \
    do { if (AudioDiagnostics::isRecording()) AudioDiagnostics::getInstance().log (__VA_ARGS__); } while (0)
