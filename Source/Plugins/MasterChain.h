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

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>

/*  The master: a second graph, with presets of its own, that runs after the preset's.

    A preset opts in with a Master node, which takes the bus's channels; the master graph's From
    Preset node gives them out again. The master graph sends to the interface itself, so it decides
    which outputs get which correction. A preset without a Master node doesn't run the master at all.

    This is the audio thread's part, without JUCE, so tests/master-chain can check it: the bus
    between the two graphs, and the Chain, which runs the master after the preset, fades it in and
    out, and delays what the preset sends straight to the interface by the master's latency, so the
    two paths stay in time.
*/
namespace Curve::Master
{
inline constexpr int maxBusChannels = 16, defaultBusChannels = 2;

// The longest block the bus carries; longer ones aren't sent through the master
inline constexpr int maxBlockSize = 8192;

//==============================================================================
/** The channels from the preset's Master node to the master graph's From Preset node, written
    and read on the audio thread in turn, within one device callback. */
class Bus
{
public:
    /** How many channels the bus has: a setting, the same for every preset. */
    static int getNumChannels()             { return numChannels().load (std::memory_order_relaxed); }
    static void setNumChannels (int n)      { numChannels().store (std::clamp (n, 1, maxBusChannels), std::memory_order_relaxed); }

    /** Each callback, before the preset's graph runs: nothing's been sent yet. */
    void begin() noexcept                   { numWritten = numChannelsWritten = 0; }

    /** The Master node: what reaches it, this block. */
    void write (const float* const* channels, int numChannelsIn, int numSamples) noexcept
    {
        numSamples = std::clamp (numSamples, 0, maxBlockSize);
        numChannelsIn = std::clamp (numChannelsIn, 0, maxBusChannels);

        for (int ch = 0; ch < numChannelsIn; ++ch)
        {
            if (channels[ch] != nullptr)
                std::memcpy (data[ch], channels[ch], sizeof (float) * (size_t) numSamples);
            else
                std::fill (data[ch], data[ch] + numSamples, 0.0f);
        }

        numWritten = numSamples;
        numChannelsWritten = numChannelsIn;
    }

    /** The From Preset node: what the Master node sent this block, or silence if nothing was. */
    void read (float* const* channels, int numChannelsOut, int numSamples) const noexcept
    {
        for (int ch = 0; ch < numChannelsOut; ++ch)
        {
            if (channels[ch] == nullptr)
                continue;

            const int fromBus = ch < numChannelsWritten ? std::min (numSamples, numWritten) : 0;

            if (fromBus > 0)
                std::memcpy (channels[ch], data[ch], sizeof (float) * (size_t) fromBus);

            std::fill (channels[ch] + fromBus, channels[ch] + numSamples, 0.0f);
        }
    }

    bool wasWritten() const noexcept        { return numWritten > 0; }

    /** The preset's fade, sample by sample, as it's applied to what the preset sends straight out. */
    template <typename NextGain>
    void applyGain (int numSamples, NextGain&& gainForSample) noexcept
    {
        numSamples = std::min (numSamples, numWritten);

        for (int s = 0; s < numSamples; ++s)
        {
            const float g = gainForSample (s);

            for (int ch = 0; ch < numChannelsWritten; ++ch)
                data[ch][s] *= g;
        }
    }

    void applyGain (float gain) noexcept
    {
        for (int ch = 0; ch < numChannelsWritten; ++ch)
            for (int s = 0; s < numWritten; ++s)
                data[ch][s] *= gain;
    }

    /** The one the device's callback uses. */
    static Bus& get()
    {
        static Bus bus;
        return bus;
    }

private:
    static std::atomic<int>& numChannels()
    {
        static std::atomic<int> n { defaultBusChannels };
        return n;
    }

    float data[maxBusChannels][maxBlockSize] {};
    int numWritten = 0, numChannelsWritten = 0;     // this block. Channels past those are silent
};

//==============================================================================
/** A gain that moves in a straight line to its target over a set time, as JUCE's
    LinearSmoothedValue does. */
class Ramp
{
public:
    void reset (double sampleRate, double seconds) noexcept
    {
        steps = std::max (1, (int) std::lround (sampleRate * seconds));
        setCurrentAndTarget (target);
    }

    void setCurrentAndTarget (float value) noexcept  { current = target = value; remaining = 0; }

    void setTarget (float value) noexcept
    {
        if (std::abs (value - target) < 1.0e-7f)
            return;

        target = value;
        remaining = steps;
        step = (target - current) / (float) steps;
    }

    float next() noexcept
    {
        if (remaining <= 0)
            return current;

        current = --remaining > 0 ? current + step : target;
        return current;
    }

    bool isMoving() const noexcept  { return remaining > 0; }
    float getCurrent() const noexcept { return current; }
    float getTarget() const noexcept  { return target; }

private:
    float current = 0.0f, target = 0.0f, step = 0.0f;
    int steps = 1, remaining = 0;
};

//==============================================================================
/** Runs the master after the preset, in the device's callback.

    Whether it runs is asked for from the message thread (setWanted()), as the loaded preset
    has a Master node or not. It fades in as it starts, and out before it stops, so its own tails
    and inputs don't cut off. Switching master presets fades it out too, while its graph is
    replaced (startSwitch(), endSwitch()).
*/
class Chain
{
public:
    static constexpr double fadeSeconds = 0.02;

    // The longest master latency the direct path can be delayed by, per output
    static constexpr int maxDelaySamples = 1 << 17;

    /** Before the device starts, on its thread or the message thread: allocates. */
    void prepare (double sampleRate, int numOutputs, int maxBlock)
    {
        gain.reset (sampleRate, fadeSeconds);
        gain.setCurrentAndTarget (0.0f);
        running = false;
        runningForUI.store (false);
        fadedOut.store (true);

        numOuts = std::max (0, numOutputs);
        blockCapacity = std::max (1, maxBlock);
        scratch.assign ((size_t) numOuts * (size_t) blockCapacity, 0.0f);
        scratchPointers.resize ((size_t) numOuts);

        for (int ch = 0; ch < numOuts; ++ch)
            scratchPointers[(size_t) ch] = scratch.data() + (size_t) ch * (size_t) blockCapacity;

        delay.assign ((size_t) numOuts * (size_t) maxDelaySamples, 0.0f);
        delayWrite = 0;
        fromDelay = toDelay = 0;
        crossfadeSteps = std::max (1, (int) std::lround (sampleRate * fadeSeconds));
        crossfadeLeft = 0;
    }

    // Message thread
    void setWanted (bool shouldRun) noexcept   { wanted.store (shouldRun); }
    bool isWanted() const noexcept             { return wanted.load(); }
    bool isSwitching() const noexcept          { return switching.load(); }
    void startSwitch() noexcept                { switching.store (true); fadedOut.store (! runningForUI.load()); }
    void endSwitch() noexcept                  { switching.store (false); }

    /** Faded out (or not running): its graph can be replaced. */
    bool isFadedOut() const noexcept           { return fadedOut.load(); }

    /** Whether it's running, as of the last block. */
    bool isRunning() const noexcept            { return runningForUI.load(); }

    /** Audio thread: after the preset's graph has filled outs. runMaster (float* const* outputs,
        int numOutputs, int numSamples) runs the master graph, into the outputs it's given, and
        drainMaster (int numSamples) is called instead while it isn't running, so MIDI waiting for
        it doesn't pile up. latency is the master graph's. */
    template <typename RunMaster, typename DrainMaster>
    void process (float* const* outs, int numOutputs, int numSamples, int latency,
                  RunMaster&& runMaster, DrainMaster&& drainMaster) noexcept
    {
        const bool wantNow = wanted.load();
        const float targetGain = wantNow && ! switching.load() ? 1.0f : 0.0f;

        if (wantNow && ! running)
        {
            running = true;
            gain.setCurrentAndTarget (0.0f);
        }

        if (running)
            gain.setTarget (targetGain);

        // Faded out, and not wanted: stops, until it's wanted again
        if (running && ! wantNow && ! gain.isMoving() && gain.getCurrent() <= 0.0f)
            running = false;

        runningForUI.store (running);

        // Delayed only while the master runs: as it starts and stops, the direct path moves to
        // its new delay
        const bool runsNow = running && numSamples <= blockCapacity && numOutputs <= numOuts;
        delayDirect (outs, numOutputs, numSamples, runsNow ? latency : 0);

        if (! runsNow)
        {
            fadedOut.store (true);
            drainMaster (numSamples);
            return;
        }

        runMaster (scratchPointers.data(), numOutputs, numSamples);

        if (! gain.isMoving() && gain.getCurrent() >= 1.0f)
        {
            for (int ch = 0; ch < numOutputs; ++ch)
                if (auto* out = outs[ch])
                    for (int s = 0; s < numSamples; ++s)
                        out[s] += scratchPointers[(size_t) ch][s];
        }
        else
        {
            for (int s = 0; s < numSamples; ++s)
            {
                const float g = gain.next();

                for (int ch = 0; ch < numOutputs; ++ch)
                    if (auto* out = outs[ch])
                        out[s] += g * scratchPointers[(size_t) ch][s];
            }
        }

        fadedOut.store (! gain.isMoving() && gain.getCurrent() <= 0.0f);
    }

private:
    Ramp gain;
    bool running = false;
    std::atomic<bool> wanted { false }, switching { false }, fadedOut { true }, runningForUI { false };

    int numOuts = 0, blockCapacity = 0;
    std::vector<float> scratch;
    std::vector<float*> scratchPointers;

    std::vector<float> delay;   // numOuts lines of maxDelaySamples
    int delayWrite = 0;

    // The direct path's delay, and while it moves to another, the one it's leaving: crossfaded,
    // as the master fades, so it neither cuts out nor skips with a click
    int fromDelay = 0, toDelay = 0, crossfadeSteps = 1, crossfadeLeft = 0;

    // What the preset sends straight out, delayed by the master's latency, so it lines up with
    // what goes through the master. Written to the line even while undelayed, so that when the
    // master starts, the delayed path has what was sent before it
    void delayDirect (float* const* outs, int numOutputs, int numSamples, int latency) noexcept
    {
        latency = std::clamp (latency, 0, maxDelaySamples - 1);
        numOutputs = std::min (numOutputs, numOuts);
        constexpr int mask = maxDelaySamples - 1;

        // Longer than the line: can't be delayed, and isn't
        if (numSamples <= 0 || numSamples > maxDelaySamples / 2)
            return;

        if (latency != toDelay)
        {
            // Another change while one is crossfading: from where that one was heading, with a
            // step, as this one's left out
            fromDelay = toDelay;
            toDelay = latency;
            crossfadeLeft = crossfadeSteps;
        }

        const bool undelayed = toDelay == 0 && crossfadeLeft <= 0;

        for (int ch = 0; ch < numOutputs; ++ch)
        {
            auto* out = outs[ch];
            if (out == nullptr)
                continue;

            float* line = delay.data() + (size_t) ch * (size_t) maxDelaySamples;
            int w = delayWrite;

            if (undelayed)
            {
                const int first = std::min (numSamples, maxDelaySamples - w);
                std::copy (out, out + first, line + w);
                std::copy (out + first, out + numSamples, line);
                continue;
            }

            int left = crossfadeLeft;

            for (int s = 0; s < numSamples; ++s)
            {
                line[w] = out[s];
                float y = line[(w - toDelay) & mask];

                if (left > 0)
                {
                    const float t = (float) (crossfadeSteps - left + 1) / (float) crossfadeSteps;
                    y = t * y + (1.0f - t) * line[(w - fromDelay) & mask];
                    --left;
                }

                out[s] = y;
                w = (w + 1) & mask;
            }
        }

        crossfadeLeft = std::max (0, crossfadeLeft - numSamples);
        delayWrite = (delayWrite + numSamples) & mask;
    }
};
}
