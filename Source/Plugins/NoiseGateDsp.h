/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   SPDX-License-Identifier: MIT

   This file doesn't depend on JUCE, so unlike the rest of Curve (AGPLv3) it
   is licensed under the MIT license:

   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to
   deal in the Software without restriction, including without limitation the
   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
   sell copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
   FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
   IN THE SOFTWARE.
==============================================================================
*/

#pragma once

// The Noise Gate's processing, with no JUCE, so the tests build it on its own.
//
// One engine, a downward expander whose extreme setting is a gate:
//
//   key (the main input, or the Key input) -> key filter
//       -> open path: the instantaneous peak, against the open threshold: opens at once
//       -> close path: a 16 ms sliding peak, in dB, through a smoother that follows big changes fast
//          and smooths small ones (ripple, the noise floor's wobble) slowly, so it doesn't chatter
//       -> state (hysteresis, hold) and the expansion curve -> the gain, which closes at a constant
//          dB per second and opens along a linear ramp
//   main (delayed by the lookahead, when it's on) -> x gain -> out
//
// A finite ratio makes the gain follow a decaying note down, so its tail fades with it instead of
// being cut at a fixed speed. Calibrate measures the noise and the softest playing, and places the
// thresholds between them (calibrate()).

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace NoiseGateDsp
{
constexpr double pi = 3.14159265358979323846;

/** The gain at and below which the output is muted. */
constexpr double muteDb = -100.0;
/** A ratio at or above this is a gate (∞:1). */
constexpr double gateRatio = 100.0;
/** The close path's sliding window: half a period of a 31 Hz note (a 7-string's low B). */
constexpr double windowMs = 16.0;
/** The longest lookahead; the latency when Lookahead is on, whatever its amount. */
constexpr double maxLookaheadMs = 5.0;
/** The Guitar model's lookahead amount. */
constexpr double guitarLookaheadMs = 2.0;
/** The fewest samples an opening takes, so no setting makes a step. */
constexpr double minimumRampMs = 0.05;

inline int latencySamples (double sampleRate, bool lookahead)
{
    return lookahead ? (int) std::lround (maxLookaheadMs * 0.001 * sampleRate) : 0;
}

inline double toDb (double gain)
{
    return gain > 1.0e-6 ? 20.0 * std::log10 (gain) : -120.0;
}

inline double fromDb (double db)
{
    return db <= muteDb ? 0.0 : std::pow (10.0, db / 20.0);
}

/** The fade from open to mute below the close threshold, in dB of the key's fall: Range / (1 - R). */
inline double fadeDepthDb (double ratio, double rangeDb)
{
    if (ratio >= gateRatio)
        return 0.0;
    return std::max (muteDb, rangeDb) / (1.0 - std::max (1.0001, ratio));
}

/** The ratio that fades from open to mute (-100 dB) over the given depth. */
inline double ratioForFade (double fadeDb)
{
    return fadeDb <= 0.0 ? gateRatio : 1.0 - muteDb / fadeDb;
}

//==============================================================================
/** A topology-preserving state-variable filter, Butterworth sections for the key filter. */
struct Svf
{
    double g = 0.0, k = 1.414, a1 = 0.0, a2 = 0.0, a3 = 0.0;
    double s1 = 0.0, s2 = 0.0;

    void set (double hz, double q, double sampleRate)
    {
        hz = std::min (hz, 0.45 * sampleRate);
        g = std::tan (pi * hz / sampleRate);
        k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void reset() { s1 = s2 = 0.0; }

    /** Returns the low-pass; the high-pass is x - k*band - low. */
    double process (double x, double& high)
    {
        const double v3 = x - s2;
        const double v1 = a1 * s1 + a2 * v3;
        const double v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        high = x - k * v1 - v2;
        return v2;
    }
};

/** The key filter: high-pass and low-pass, 12 or 24 dB/oct, each off when its frequency is 0. */
struct KeyFilter
{
    std::array<Svf, 2> high, low;
    int sections = 1;
    bool highOn = false, lowOn = false;

    void set (double highHz, double lowHz, bool steep, double sampleRate)
    {
        sections = steep ? 2 : 1;
        highOn = highHz > 0.0;
        lowOn = lowHz > 0.0;
        // Butterworth: Q 0.7071 for one section; 0.5412 and 1.3066 for two
        const double q1 = steep ? 0.5412 : 0.7071, q2 = 1.3066;
        if (highOn)
        {
            high[0].set (highHz, q1, sampleRate);
            high[1].set (highHz, q2, sampleRate);
        }
        if (lowOn)
        {
            low[0].set (lowHz, q1, sampleRate);
            low[1].set (lowHz, q2, sampleRate);
        }
    }

    void reset()
    {
        for (auto& f : high) f.reset();
        for (auto& f : low)  f.reset();
    }

    double process (double x)
    {
        double h = 0.0;
        if (highOn)
            for (int i = 0; i < sections; ++i)
            {
                high[(size_t) i].process (x, h);
                x = h;
            }
        if (lowOn)
            for (int i = 0; i < sections; ++i)
                x = low[(size_t) i].process (x, h);
        return x;
    }
};

//==============================================================================
/** The largest value over the last `size` samples, in O(1) per sample (a monotonic deque). */
class SlidingMax
{
public:
    void prepare (int windowSamples)
    {
        size = std::max (1, windowSamples);
        values.assign ((size_t) size + 1, 0.0f);
        indices.assign ((size_t) size + 1, 0);
        reset();
    }

    void reset()
    {
        head = tail = 0;
        count = 0;
        index = 0;
    }

    float push (float v)
    {
        const int capacity = (int) values.size();
        // Drop the smaller values at the back: they can never be the largest again
        while (count > 0)
        {
            const int back = (tail - 1 + capacity) % capacity;
            if (values[(size_t) back] > v)
                break;
            tail = back;
            --count;
        }
        values[(size_t) tail] = v;
        indices[(size_t) tail] = index;
        tail = (tail + 1) % capacity;
        ++count;
        // Drop the front once it has left the window
        while (indices[(size_t) head] <= index - size)
        {
            head = (head + 1) % capacity;
            --count;
        }
        ++index;
        return values[(size_t) head];
    }

private:
    std::vector<float> values;
    std::vector<std::int64_t> indices;
    int size = 1, head = 0, tail = 0, count = 0;
    std::int64_t index = 0;
};

//==============================================================================
/** What the gate does: the node maps each model's controls onto these. */
struct Controls
{
    double thresholdDb = -60.0;     // the open threshold
    double hysteresisDb = 4.0;      // closes this far below it
    double ratio = 16.0;            // >= gateRatio: a gate
    double rangeDb = muteDb;        // the most it turns down; <= muteDb mutes
    double kneeDb = 0.0;
    double attackMs = 0.25;         // the opening ramp, mute to open
    double holdMs = 10.0;
    double releaseMs = 120.0;       // the time to fall 60 dB
    double keyHighPassHz = 30.0;    // 0: off
    double keyLowPassHz = 0.0;      // 0: off
    bool steepKeyFilter = false;    // 24 dB/oct, rather than 12
    bool link = true;
    bool keyListen = false;         // the output is the filtered key
    bool lookahead = false;
    double lookaheadMs = guitarLookaheadMs;   // up to maxLookaheadMs
};

/** The gate's state, for the light: open (or holding), fading (tracking a decay or closing), closed. */
enum class State { closed = 0, fading = 1, open = 2 };

/** One millisecond of the detector, for Calibrate: the close path's level and the largest
    instantaneous peak, both in dBFS. */
struct Frame
{
    float levelDb = -120.0f;
    float peakDb = -120.0f;
};

/** Collects frames from the audio thread for the message thread, with no locks: the reader starts
    and stops it, and reads the frames written so far. */
class FrameRecorder
{
public:
    explicit FrameRecorder (size_t capacity = 20000) : frames (capacity) {}

    /** Message thread. A new recording: the audio thread starts it over at its next push(), so
        written is only ever stored there, even by a push() still running from the last. */
    void start()
    {
        generation.fetch_add (1, std::memory_order_acq_rel);
        recording.store (true, std::memory_order_release);
    }

    void stop()                         { recording.store (false, std::memory_order_release); }
    bool isRecording() const noexcept   { return recording.load (std::memory_order_acquire); }

    /** The frames recorded since start(): none until the audio thread has started over. */
    size_t size() const noexcept
    {
        const auto wanted = generation.load (std::memory_order_acquire);
        return started.load (std::memory_order_acquire) == wanted ? written.load (std::memory_order_acquire) : 0;
    }

    /** The frames written so far; only those up to size() are complete. */
    std::vector<Frame> copy() const
    {
        const auto n = size();
        return std::vector<Frame> (frames.begin(), frames.begin() + (std::ptrdiff_t) n);
    }

    /** Audio thread. */
    void push (Frame f) noexcept
    {
        if (! recording.load (std::memory_order_acquire))
            return;
        if (const auto wanted = generation.load (std::memory_order_acquire); started.load (std::memory_order_relaxed) != wanted)
        {
            written.store (0, std::memory_order_release);
            started.store (wanted, std::memory_order_release);
        }
        const auto n = written.load (std::memory_order_relaxed);
        if (n >= frames.size())
            return;
        frames[n] = f;
        written.store (n + 1, std::memory_order_release);
    }

private:
    std::vector<Frame> frames;
    std::atomic<size_t> written { 0 };
    std::atomic<unsigned> generation { 0 }, started { 0 };   // start()s asked for, and the one written to
    std::atomic<bool> recording { false };
};

//==============================================================================
/** The gate. prepare(), then setControls() and process() per block. */
class Gate
{
public:
    static constexpr int maxChannels = 8;

    void prepare (double sampleRate, int channels)
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        numChannels = std::max (1, std::min (maxChannels, channels));
        windowSamples = std::max (1, (int) std::lround (windowMs * 0.001 * rate));
        maxDelay = latencySamples (rate, true);
        for (auto& lane : lanes)
            lane.window.prepare (windowSamples);
        for (auto& ring : mainRings)
            ring.assign ((size_t) maxDelay + 1, 0.0f);
        for (auto& ring : keyRings)
            ring.assign ((size_t) maxDelay + 1, 0.0f);
        frameLength = std::max (1, (int) std::lround (0.001 * rate));
        fastCoefficient = 1.0 - std::exp (-1.0 / (0.001 * rate));
        slowCoefficient = 1.0 - std::exp (-1.0 / (0.030 * rate));
        prepared = true;
        setControls (controls);
        reset();
    }

    void setControls (const Controls& c)
    {
        const auto differs = [] (double a, double b) { return std::abs (a - b) > 1.0e-9; };
        const bool filterChanged = differs (c.keyHighPassHz, controls.keyHighPassHz) || differs (c.keyLowPassHz, controls.keyLowPassHz)
                                    || c.steepKeyFilter != controls.steepKeyFilter;
        controls = c;
        if (! prepared)
            return;

        if (filterChanged || ! filtersSet)
        {
            for (auto& f : keyFilters)
                f.set (c.keyHighPassHz, c.keyLowPassHz, c.steepKeyFilter, rate);
            filtersSet = true;
        }

        openLinear = (float) std::pow (10.0, c.thresholdDb / 20.0);
        holdLinear = (float) std::pow (10.0, (c.thresholdDb - std::max (0.0, c.hysteresisDb)) / 20.0);
        holdSamples = (int) std::lround (std::max (0.0, c.holdMs) * 0.001 * rate);
        releaseStepDb = 60.0 / std::max (1.0, std::max (0.1, c.releaseMs) * 0.001 * rate);
        attackStep = 1.0 / std::max (minimumRampMs * 0.001 * rate, std::max (0.0, c.attackMs) * 0.001 * rate);
        // The last smoothing rounds the ramp's corners
        const double smoothMs = std::max (minimumRampMs, c.attackMs / 6.0);
        smoothCoefficient = 1.0 - std::exp (-1.0 / (smoothMs * 0.001 * rate));
        latency = latencySamples (rate, c.lookahead);
        keyDelay = c.lookahead ? latency - (int) std::lround (std::clamp (c.lookaheadMs, 0.0, maxLookaheadMs) * 0.001 * rate) : 0;
        keyDelay = std::clamp (keyDelay, 0, latency);
    }

    const Controls& getControls() const noexcept { return controls; }
    int getLatency() const noexcept { return latency; }

    void reset()
    {
        for (auto& lane : lanes)
        {
            lane.window.reset();
            lane.level = -120.0;
            lane.open = false;
            lane.holdLeft = 0;
            lane.gainDb = controls.rangeDb <= muteDb ? -120.0 : controls.rangeDb;
            lane.slewed = fromDb (lane.gainDb);
            lane.smoothed = lane.slewed;
            lane.smoothed2 = lane.slewed;
        }
        for (auto& f : keyFilters)
            f.reset();
        for (auto& ring : mainRings)
            std::fill (ring.begin(), ring.end(), 0.0f);
        for (auto& ring : keyRings)
            std::fill (ring.begin(), ring.end(), 0.0f);
        ringPosition = 0;
        keyZeroRun = 0;
        mainSeenDuringRun = false;
        fallback = false;
        frameCount = 0;
        frame = {};
        blockLevelDb = blockPeakDb = -120.0;
        blockGainDb = 0.0;
    }

    /** Gates data in place. key, when given (the Key input), is what the gate listens to; when
        null, it listens to data. Allocates nothing. */
    void process (float* const* data, int channels, int numSamples, const float* const* key = nullptr, int keyChannels = 0)
    {
        if (! prepared || numSamples <= 0)
            return;

        // A NaN or infinity let in would stay in the filters for good: silence instead
        for (int c = 0; c < channels; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (! std::isfinite (data[c][n]))
                    data[c][n] = 0.0f;

        channels = std::max (0, std::min (channels, numChannels));
        keyChannels = std::max (0, std::min (keyChannels, maxChannels));
        if (channels == 0)
            return;

        noteKeySilence (data, channels, numSamples, key, keyChannels);
        const bool useKey = key != nullptr && keyChannels > 0 && ! fallback;
        const float* const* source = useKey ? key : data;
        const int sourceChannels = useKey ? keyChannels : channels;
        const bool link = controls.link;
        const int laneCount = link ? 1 : channels;
        const int ringSize = maxDelay + 1;

        blockLevelDb = -120.0;
        blockPeakDb = -120.0;
        blockGainDb = 0.0;

        for (int n = 0; n < numSamples; ++n)
        {
            // The filtered key, per key channel, delayed by the key's part of the lookahead
            std::array<float, maxChannels> filtered {};
            const int readKey = (ringPosition - keyDelay + ringSize) % ringSize;
            for (int c = 0; c < sourceChannels; ++c)
            {
                const float in = source[c][n];   // the Key input's too, which isn't ours to change
                const float x = (float) keyFilters[(size_t) c].process (std::isfinite (in) ? (double) in : 0.0);
                auto& ring = keyRings[(size_t) c];
                ring[(size_t) ringPosition] = x;
                filtered[(size_t) c] = keyDelay > 0 ? ring[(size_t) readKey] : x;
            }

            for (int l = 0; l < laneCount; ++l)
            {
                float peak = 0.0f;
                if (link)
                {
                    for (int c = 0; c < sourceChannels; ++c)
                        peak = std::max (peak, std::abs (filtered[(size_t) c]));
                }
                else
                {
                    peak = std::abs (filtered[(size_t) std::min (l, sourceChannels - 1)]);
                }
                stepLane (lanes[(size_t) l], peak);
            }

            // The main signal, delayed by the lookahead, times its lane's gain
            const int readMain = (ringPosition - latency + ringSize) % ringSize;
            for (int c = 0; c < channels; ++c)
            {
                float x = data[c][n];
                if (latency > 0)
                {
                    auto& ring = mainRings[(size_t) c];
                    ring[(size_t) ringPosition] = x;
                    x = ring[(size_t) readMain];
                }

                if (controls.keyListen)
                {
                    data[c][n] = filtered[(size_t) std::min (c, sourceChannels - 1)];
                    continue;
                }

                const auto& lane = lanes[(size_t) (link ? 0 : c)];
                data[c][n] = (float) (x * lane.smoothed2);
            }
            ringPosition = (ringPosition + 1) % ringSize;

            // Calibrate's frames, and the meter's readings
            for (int l = 0; l < laneCount; ++l)
            {
                const auto& lane = lanes[(size_t) l];
                frame.levelDb = std::max (frame.levelDb, (float) lane.level);
                frame.peakDb = std::max (frame.peakDb, (float) lane.lastPeakDb);
                blockPeakDb = std::max (blockPeakDb, lane.lastPeakDb);
            }
            if (++frameCount >= frameLength)
            {
                if (recorder != nullptr)
                    recorder->push (frame);
                frameCount = 0;
                frame = {};
            }
        }

        // Open if any lane is fully open; closed if every lane is; fading otherwise
        int closedLanes = 0, openLanes = 0;
        for (int l = 0; l < laneCount; ++l)
        {
            const auto& lane = lanes[(size_t) l];
            blockLevelDb = std::max (blockLevelDb, lane.level);
            blockGainDb = std::min (blockGainDb, toDb (lane.smoothed2));
            if (lane.gainDb > -0.05)
                ++openLanes;
            else if (! lane.open && lane.gainDb <= floorDb() + 0.01)
                ++closedLanes;
        }
        state = openLanes > 0 ? State::open : closedLanes == laneCount ? State::closed : State::fading;
    }

    /** Where Calibrate's frames go (or nullptr). Set before processing starts. */
    void setRecorder (FrameRecorder* r) noexcept { recorder = r; }

    // Readings after process(), for the meter
    double getLevelDb() const noexcept      { return blockLevelDb; }
    double getPeakDb() const noexcept       { return blockPeakDb; }
    double getGainDb() const noexcept       { return blockGainDb; }
    State getState() const noexcept         { return state; }
    /** The Key input has been silent (all zeros) for 0.5 s while the main input wasn't: the gate is
        listening to the main input instead. */
    bool isKeyFallback() const noexcept     { return fallback; }

private:
    struct Lane
    {
        SlidingMax window;
        double level = -120.0;      // the close path's level, dB
        double lastPeakDb = -120.0;
        bool open = false;          // opened, and not yet fully closed: closes at threshold - hysteresis
        int holdLeft = 0;
        double gainDb = -120.0;     // the target-following gain, dB (slewing down)
        double slewed = 0.0;        // the same, linear (ramping up)
        double smoothed = 0.0, smoothed2 = 0.0;   // after the last smoothing
    };

    double floorDb() const noexcept { return controls.rangeDb <= muteDb ? muteDb : controls.rangeDb; }

    /** The expansion curve: the gain for level L (dB) below threshold t. */
    double curve (double level, double threshold) const noexcept
    {
        const double range = floorDb();
        if (controls.ratio >= gateRatio)
            return level < threshold ? range : 0.0;

        const double slope = controls.ratio - 1.0;
        const double x = level - threshold;
        const double k = std::max (0.0, controls.kneeDb);
        double g;
        if (k > 0.0 && std::abs (x) < 0.5 * k)
            g = -slope * (x - 0.5 * k) * (x - 0.5 * k) / (2.0 * k);
        else
            g = x < 0.0 ? slope * x : 0.0;
        return std::max (range, std::min (0.0, g));
    }

    void stepLane (Lane& lane, float peak)
    {
        // Close path: the sliding peak, in dB, through the non-linear smoother: big changes fast,
        // small ones (within about 4 dB) slowly, blended over 2 dB so it has no step
        const double windowed = toDb ((double) lane.window.push (peak));
        const double difference = std::abs (windowed - lane.level);
        const double blend = std::clamp ((difference - 3.0) / 2.0, 0.0, 1.0);
        lane.level += (windowed - lane.level) * (slowCoefficient + blend * (fastCoefficient - slowCoefficient));
        lane.lastPeakDb = toDb ((double) peak);

        // Open path: any sample above the threshold opens at once; above the close threshold, it
        // holds open
        if (peak > openLinear || (lane.open && peak > holdLinear))
        {
            lane.open = true;
            lane.holdLeft = holdSamples + 1;
        }

        double target;
        if (lane.holdLeft > 0)
        {
            --lane.holdLeft;
            target = 0.0;
        }
        else
        {
            const double threshold = lane.open ? controls.thresholdDb - std::max (0.0, controls.hysteresisDb) : controls.thresholdDb;
            target = curve (lane.level, threshold);
        }

        // The gain: down at a constant dB per second; up along a linear ramp in amplitude
        const double range = floorDb();
        if (target < lane.gainDb)
        {
            lane.gainDb = std::max (target, lane.gainDb - releaseStepDb);
            lane.slewed = fromDb (lane.gainDb);
        }
        else if (target > lane.gainDb)
        {
            const double goal = fromDb (target);
            lane.slewed = std::min (goal, lane.slewed + attackStep);
            lane.gainDb = lane.slewed >= goal ? target : toDb (lane.slewed);
        }

        if (lane.open && lane.holdLeft == 0 && lane.gainDb <= range + 0.01)
            lane.open = false;   // fully closed: the open threshold applies again

        // Two one-poles round the ramp's corners
        lane.smoothed += (lane.slewed - lane.smoothed) * smoothCoefficient;
        lane.smoothed2 += (lane.smoothed - lane.smoothed2) * smoothCoefficient;
        if (lane.smoothed2 < 1.0e-6 && lane.slewed == 0.0)
            lane.smoothed = lane.smoothed2 = 0.0;
    }

    /** An unconnected Key input is all zeros: after 0.5 s of that, while the main input isn't, the
        gate listens to the main input instead; any sound on the Key input switches it back. */
    void noteKeySilence (float* const* data, int channels, int numSamples, const float* const* key, int keyChannels)
    {
        if (key == nullptr || keyChannels == 0)
        {
            fallback = false;
            keyZeroRun = 0;
            mainSeenDuringRun = false;
            return;
        }

        bool keyHasSound = false;
        for (int c = 0; c < keyChannels && ! keyHasSound; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (key[c][n] != 0.0f)
                {
                    keyHasSound = true;
                    break;
                }

        if (keyHasSound)
        {
            fallback = false;
            keyZeroRun = 0;
            mainSeenDuringRun = false;
            return;
        }

        for (int c = 0; c < channels && ! mainSeenDuringRun; ++c)
            for (int n = 0; n < numSamples; ++n)
                if (data[c][n] != 0.0f)
                {
                    mainSeenDuringRun = true;
                    break;
                }

        keyZeroRun += numSamples;
        if (keyZeroRun >= (std::int64_t) std::lround (0.5 * rate) && mainSeenDuringRun)
            fallback = true;
    }

    Controls controls;
    double rate = 48000.0;
    int numChannels = 2;
    bool prepared = false, filtersSet = false;
    int windowSamples = 768;
    float openLinear = 0.001f, holdLinear = 0.0006f;
    int holdSamples = 0;
    double releaseStepDb = 0.01, attackStep = 0.1, smoothCoefficient = 1.0;
    double fastCoefficient = 0.02, slowCoefficient = 0.0007;
    int latency = 0, keyDelay = 0, maxDelay = 240, ringPosition = 0;

    std::array<Lane, maxChannels> lanes;
    std::array<KeyFilter, maxChannels> keyFilters;
    std::array<std::vector<float>, maxChannels> mainRings, keyRings;

    std::int64_t keyZeroRun = 0;
    bool mainSeenDuringRun = false, fallback = false;

    FrameRecorder* recorder = nullptr;
    int frameLength = 48, frameCount = 0;
    Frame frame;
    double blockLevelDb = -120.0, blockPeakDb = -120.0, blockGainDb = 0.0;
    State state = State::closed;
};

//==============================================================================
// Calibrate: from a few seconds of silence and a few of the softest playing, the thresholds.

/** The gate's levels, from the top: the softest note's pick attack; a margin, so a slightly softer
    pick still opens it; the open threshold; the hysteresis; the close threshold, where the fade
    starts; the fade; fully closed; a margin; the noise floor. */
struct Margins
{
    double belowSoftest = 6.0, aboveFloor = 3.0;
    double minBelowSoftest = 3.0, minAboveFloor = 2.0, minHysteresis = 2.0, minFade = 2.0;
};

enum class CalibrationStatus
{
    roomToSpare,    // the gate sits as low as it safely can
    tight,          // the spans were narrowed to fit: tails are shorter than usual
    tooClose,       // the noise and the softest playing can't be told apart reliably
    silenceOnly,    // no playing measured (Skip)
    notQuiet,       // refused: the silence was too loud, or was played over
    noNotes         // refused: no notes in the playing
};

struct CalibrationResult
{
    CalibrationStatus status = CalibrationStatus::notQuiet;
    double floorDb = -120.0;        // the noise floor
    double softestDb = -120.0;      // the softest note's pick attack
    double gapDb = 0.0;
    int notes = 0;
    double thresholdDb = -60.0;     // the open threshold
    double hysteresisDb = 4.0;
    double fadeDb = 0.0;            // the fade, which the Guitar model sets through its ratio
    double ringSeconds = 0.0;       // how long the softest note rings before the gate has faded it

    bool canApply() const noexcept { return status != CalibrationStatus::notQuiet && status != CalibrationStatus::noNotes; }
};

namespace detail
{
inline double percentile (std::vector<float> values, double fraction)
{
    if (values.empty())
        return -120.0;
    const auto k = (size_t) std::clamp ((double) (values.size() - 1) * fraction, 0.0, (double) (values.size() - 1));
    std::nth_element (values.begin(), values.begin() + (std::ptrdiff_t) k, values.end());
    return values[k];
}
}

/** Notes in the playing frames: each starts when the peak rises above floor + 6 dB within 20 frames
    of the end of at least 100 frames (100 ms) below floor + 3 dB; its level is its largest peak in the next 50 frames.
    Playing closer to the floor than that is taken for noise. */
struct Note
{
    size_t start = 0;
    double peakDb = -120.0;
};

inline std::vector<Note> findNotes (const std::vector<Frame>& frames, double floorDb)
{
    // A pick's attack passes floor + 3 dB before the waveform's first peaks pass floor + 6 dB, up to
    // a period of a low note later, so a note may start up to 20 frames after the quiet ends
    std::vector<Note> notes;
    int quiet = 0;
    long armedUntil = 20;   // the recording may start with a note
    for (size_t i = 0; i < frames.size(); ++i)
    {
        const double p = frames[i].peakDb;
        if (p < floorDb + 3.0)
        {
            if (++quiet >= 100)
                armedUntil = (long) i + 20;
        }
        else
        {
            quiet = 0;
        }

        if (p > floorDb + 6.0 && (long) i <= armedUntil)
        {
            Note note;
            note.start = i;
            for (size_t j = i; j < std::min (frames.size(), i + 50); ++j)
                note.peakDb = std::max (note.peakDb, (double) frames[j].peakDb);
            notes.push_back (note);
            armedUntil = -1;
        }
    }
    return notes;
}

/** Places the thresholds. hysteresisDb and fadeDb are the model's own; when adjustFade, the fade
    may narrow too (the Guitar model sets it through its ratio); otherwise it's the user's (Studio:
    Ratio and Range). playing may be empty (Skip). */
inline CalibrationResult calibrate (const std::vector<Frame>& silence, const std::vector<Frame>& playing,
                                    double hysteresisDb, double fadeDb, bool adjustFade, const Margins& m = {})
{
    CalibrationResult r;
    r.hysteresisDb = hysteresisDb;
    r.fadeDb = fadeDb;

    // The floor: neither opening on the noise's peaks nor staying open on its level
    std::vector<float> levels, peaks;
    levels.reserve (silence.size());
    peaks.reserve (silence.size());
    for (const auto& f : silence)
    {
        levels.push_back (f.levelDb);
        peaks.push_back (f.peakDb);
    }
    const double levelFloor = detail::percentile (levels, 0.99);
    const double peakFloor = detail::percentile (peaks, 0.999);
    r.floorDb = std::max (levelFloor, peakFloor);
    const double spread = detail::percentile (levels, 0.999) - detail::percentile (levels, 0.01);

    if (silence.size() < 500 || r.floorDb > -30.0 || spread > 20.0)
    {
        r.status = CalibrationStatus::notQuiet;
        return r;
    }

    // From the top of the floor's margin: fully closed, the fade, the hysteresis, the open threshold
    const auto placeFromFloor = [&] (double aboveFloor, double fade, double hysteresis)
    {
        return r.floorDb + aboveFloor + fade + hysteresis;
    };

    if (playing.empty())
    {
        r.status = CalibrationStatus::silenceOnly;
        r.thresholdDb = placeFromFloor (m.aboveFloor, fadeDb, hysteresisDb);
        return r;
    }

    const auto notes = findNotes (playing, r.floorDb);
    r.notes = (int) notes.size();
    if (notes.empty())
    {
        r.status = CalibrationStatus::noNotes;
        return r;
    }

    size_t softest = 0;
    for (size_t i = 1; i < notes.size(); ++i)
        if (notes[i].peakDb < notes[softest].peakDb)
            softest = i;
    r.softestDb = notes[softest].peakDb;
    r.gapDb = r.softestDb - r.floorDb;

    const double full = m.belowSoftest + hysteresisDb + fadeDb + m.aboveFloor;
    const double fadeFloor = adjustFade ? std::min (fadeDb, m.minFade) : fadeDb;
    const double least = m.minBelowSoftest + std::min (hysteresisDb, m.minHysteresis) + fadeFloor + m.minAboveFloor;

    if (r.gapDb >= full)
    {
        r.status = CalibrationStatus::roomToSpare;
        r.thresholdDb = placeFromFloor (m.aboveFloor, fadeDb, hysteresisDb);
    }
    else if (r.gapDb >= std::max (9.0, least))
    {
        // Each span shrinks in proportion between its full width and its minimum
        r.status = CalibrationStatus::tight;
        const double t = (r.gapDb - least) / std::max (1.0e-9, full - least);
        const auto between = [t] (double low, double high) { return low + t * (high - low); };
        const double aboveFloor = between (m.minAboveFloor, m.aboveFloor);
        r.hysteresisDb = between (std::min (hysteresisDb, m.minHysteresis), hysteresisDb);
        r.fadeDb = between (fadeFloor, fadeDb);
        r.thresholdDb = placeFromFloor (aboveFloor, r.fadeDb, r.hysteresisDb);
    }
    else
    {
        // Midway, as narrow as it goes, if the user applies it anyway
        r.status = CalibrationStatus::tooClose;
        r.hysteresisDb = std::min (hysteresisDb, m.minHysteresis);
        r.fadeDb = fadeFloor;
        r.thresholdDb = r.floorDb + 0.5 * r.gapDb;
    }

    // How long the softest note's level stays above where the gate has faded it out
    const double closedAt = r.thresholdDb - r.hysteresisDb - r.fadeDb;
    const size_t end = softest + 1 < notes.size() ? notes[softest + 1].start : playing.size();
    size_t last = notes[softest].start;
    for (size_t i = notes[softest].start; i < end; ++i)
        if (playing[i].levelDb > closedAt)
            last = i;
    r.ringSeconds = (double) (last - notes[softest].start) * 0.001;
    return r;
}
}
