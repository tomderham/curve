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

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

#include "DuckerDsp.h"
#include "ReverbPlateDsp.h"
#include "ReverbSpringDsp.h"
#include "SaturationDsp.h"

//==============================================================================
/**
    The Reverb node's processing: an algorithmic reverb for everyday use, built for
    synths and other sustained, bright material.

    Input: pre-delay, low and high cut, then four allpasses on each side (left and
    right apart, so a stereo input stays stereo into the tank).

    Tank: eight lanes, each allpass (modulated) -> delay -> three-band decay -> allpass
    -> delay, closed by an 8x8 Hadamard matrix. Each lane's gains are set from its
    own length, so every path decays at the same rate: Decay sets the mids, and
    Low Decay and High Decay set the lows and highs as shares of it. Freeze holds
    the tank lossless and stops the input. With no tail to hold, it lets the input in until
    there is one. Switched to another engine while held, what's held stays, in the engine it's in.

    Level: a small Size or a long Decay builds up in the tank. Size's share of that is taken back out,
    and half of Decay's, so a longer tail is still somewhat louder (see tankBuildUpDb).

    Output: eight taps per side across all lanes' delays, then width and mix.

    Character: Modern is the above. Vintage makes it a late-1980s 16-bit rack reverb:
    converters around the tank with steep 15 kHz low-passes, a tank stored in 16-bit fixed point
    (truncated toward zero, so the tail grains as it fades and then stops dead, with no limit
    cycles), and much less diffusion, so the echoes stay apart longer: a sparser, grainier tail.
    Lo-Fi goes further, to a budget unit of the early 1980s: on top of Vintage's tank, converters
    that sample at 20 kHz with gentle 7 kHz filters (so some aliasing gets through) and 10 bits
    behind a 2:1 compander (a gritty noise that follows the level). Cloud is a vast ambient wash:
    long allpasses after the input's diffusion, so the sound arrives sparse and smears in over about
    a third of a second, peaking late, and three times the modulation, for a moving, chorused tail.
    Modern runs none of this, so it is exactly the reverb it was.

    Plate is a studio steel plate, modeled from its vibration modes (ReverbPlateDsp.h) in place
    of the tank: one driver from the input's sum, two pickups. Switching to or from it, the
    other engine takes no more input and rings out its tail.

    Spring is a guitar amp's tank of two springs, modeled the same way (ReverbSpringDsp.h), after
    a driver that clips softly as Dwell pushes it. It switches as the Plate does.

    Shimmer and Bloom work with every Character. They sit between the pre-delay and the engine that's
    chosen, so the pre-delay stays outside their loops:
    - Shimmer (ShimmerShifter): a pitch shifter on the way in (Input: the input crossfaded with its
      shifted copy by Amount), in the reverb's feedback (Regen: the wet output, filtered, shifted and fed
      back, so each pass climbs another interval; Amount sets the loop gain), or both. A soft limiter in
      the loop keeps it bounded at any Decay. Off, it doesn't run.
    - Bloom (BloomNetwork): long allpasses in series with their own high-passed feedback, so the reverb
      fills in over a set time and peaks late; Bloom Feedback lengthens the tail. Off, it doesn't run.
    Freeze stops the engine's input, so neither changes a held sound: it holds without climbing.

    Sample-rate independent (everything is in ms and Hz), no latency, no
    allocation after prepare(). Sleeps while the input and the tail are silent.

    After prepare() or reset(), what goes into the reverb fades in over 20 ms, unless it
    starts from silence: sound already playing would otherwise start with a jump, a click
    that the tank rings out as a puff of noise.
*/
namespace ReverbDsp
{
constexpr double pi = 3.14159265358979323846;

//==============================================================================
struct Controls
{
    double mix = 0.3;               // 0 dry .. 1 wet, equal power
    double preDelayMs = 10.0;       // 0 .. maxPreDelayMs
    double size = 0.5;              // 0 .. 1
    double decaySeconds = 2.0;      // mid-band RT60
    double lowDecay = 0.6;          // low-band RT60 as a share of decaySeconds
    double highDecay = 0.5;         // high-band RT60 as a share of decaySeconds
    double lowCutHz = 100.0;
    double highCutHz = 12000.0;
    double modulation = 0.3;        // 0 .. 1
    double width = 1.0;             // 0 mono .. 1 full
    bool freeze = false;
    int character = 0;              // 0 Modern, 1 Vintage, 2 Lo-Fi, 3 Plate, 4 Cloud, 5 Spring
    int shimmerMode = 0;            // ShimmerMode
    double shimmerAmount = 0.5;     // 0 .. 1
    int shimmerInterval = 12;       // semitones, one of shimmerIntervals
    int shimmerInterval2 = 0;       // 0: off, else one of shimmerIntervals
    double bloomSeconds = 0.0;      // 0: off, else minBloomSeconds .. maxBloomSeconds, the time to the tail's peak
    double bloomFeedback = 0.0;     // 0 .. 1
    double dwell = 0.3;             // Spring only: 0 .. 1, how hard its driver is pushed
    double duckDb = 0.0;            // how far the reverb is turned down while you play (DuckerDsp)
};

enum Character { modern = 0, vintage = 1, loFi = 2, plate = 3, cloud = 4, spring = 5 };
enum ShimmerMode { shimmerOff = 0, shimmerInput = 1, shimmerRegen = 2, shimmerBoth = 3 };

/** The intervals Shimmer offers, in semitones. */
constexpr std::array<int, 7> shimmerIntervals { -12, -5, 5, 7, 12, 19, 24 };
constexpr double minBloomSeconds = 0.2, maxBloomSeconds = 0.8;

constexpr double maxPreDelayMs = 250.0;
constexpr double lowCrossoverHz = 200.0;
constexpr double highCrossoverHz = 4000.0;
constexpr double maxModulationMs = 0.4;      // peak excursion of the modulated allpasses
constexpr double inputFadeSeconds = 0.02;    // the input's fade in after a reset

/** Shimmer: the loop gain at full Amount and its curve (shimmerLoopGain), the return's filters (a
    low-pass that makes the top octaves fall away faster, a high-pass that ends octaves going down),
    and the soft limit's ceiling. Tuned against the reference's measured octave steps. */
constexpr double shimmerLoopGainScale = 0.74, shimmerLoopGainCurve = 0.5;
constexpr double shimmerReturnLowPassHz = 3000.0, shimmerReturnHighPassHz = 500.0;
constexpr float shimmerCeiling = 1.0f;
constexpr double shimmerInputMakeup = 1.41;
constexpr double shimmerTunedSeconds = 8.0;     // the loop gain comes down past this Decay (see updateStageTargets)

/** Bloom: the allpasses' gain, the network's total length for a Bloom time (the reverb's peak comes
    about that long after the input), the feedback's filters, and how long full Bloom Feedback rings (RT60). */
constexpr float bloomAllpassGain = 0.45f;
constexpr double bloomLengthPerSecond = 1.05, bloomLengthOffsetSeconds = 0.04;
constexpr double bloomFeedbackHighPassHz = 300.0, bloomFeedbackLowPassHz = 8000.0;
constexpr double maxBloomTailSeconds = 45.0;

/** Character: the converters' bandwidths and filters, Lo-Fi's sample rate and word length, the
    tank's word length, and how much less the allpasses diffuse. */
constexpr double vintageBandHz = 15000.0;       // 8th-order filters
constexpr double loFiBandHz = 7000.0;           // 4th-order: gentle, so some aliasing gets through
constexpr double loFiRateHz = 20000.0;
/** The tank's 16-bit word, its full scale 18 dB over the levels the input usually brings (as a
    unit's input control would be set): the grain stays at the end of the tail, and the
    truncation's loss at low levels barely shortens the decay. */
constexpr double tankSteps = 32768.0 * 8.0;
constexpr double loFiSteps = 512.0;            // 10-bit
constexpr double vintageDiffusion = 0.25;      // the allpass gains' share
constexpr double companderReleaseSeconds = 0.03;

/** Cloud: its allpasses after the input's diffusion (ms, each side apart), their gain, and how many
    times the modulation's excursion it has. */
namespace CloudLengths
{
    constexpr std::array<double, 4> left  { 11.7, 19.3, 28.9, 42.7 };
    constexpr std::array<double, 4> right { 12.9, 17.3, 31.7, 40.9 };
}
constexpr float cloudAllpassGain = 0.62f;
constexpr double cloudDiffusion = 0.3;          // the tank's allpass gains' share, so the start stays sparse
constexpr double cloudModulation = 3.0;

/** Spring's driver: Dwell's range, what reaches the springs (the lows cut gently, as by an amp's 500 pF
    into 1M), how lopsided the driver's clipping is, and the peak level at which Dwell leaves the
    level as it was. */
constexpr double minDwellDb = -12.0, maxDwellDb = 27.0;
constexpr double driverLowHz = 318.0, driverHighHz = 6000.0;
constexpr double driverBias = 0.2, dwellReferencePeak = 0.105;

/** The tank's scale for a Size position: 0.15x to 1.5x of the lengths below, exponentially. */
inline double sizeScale (double size) noexcept
{
    return 0.15 * std::pow (10.0, std::clamp (size, 0.0, 1.0));
}

//==============================================================================
/** Lengths in ms at Size scale 1. Logarithmically spread, with no simple ratios between them. */
namespace Lengths
{
    // Input diffusion, left and right (fixed, not scaled by Size)
    constexpr std::array<double, 4> inputLeft  { 4.77, 3.59, 12.73, 9.31 };
    constexpr std::array<double, 4> inputRight { 5.21, 3.17, 11.89, 8.63 };
    constexpr std::array<double, 4> inputGain  { 0.75, 0.75, 0.625, 0.625 };

    // Tank lanes. The 16 delays are spread from 27 to 105 ms, longest paired with shortest
    constexpr std::array<double, 8> allpass1 { 8.9, 11.7, 7.3, 13.1, 6.1, 9.7, 12.3, 10.4 };     // modulated
    constexpr std::array<double, 8> delay1   { 104.6, 95.3, 88.1, 79.7, 73.6, 66.5, 61.4, 55.4 };
    constexpr std::array<double, 8> allpass2 { 21.7, 26.3, 18.9, 30.1, 16.7, 24.1, 28.4, 20.3 };
    constexpr std::array<double, 8> delay2   { 27.3, 29.9, 32.1, 35.7, 38.6, 42.9, 46.2, 51.3 };
    constexpr double allpass1Gain = 0.7, allpass2Gain = 0.5;

    // LFO rates (Hz) for the modulated allpasses
    constexpr std::array<double, 8> lfoHz { 0.29, 0.37, 0.43, 0.53, 0.61, 0.71, 0.79, 0.89 };
}

/** An output tap: lane, which delay (0 or 1), position as a fraction of its length, gain (with its sign). */
struct Tap { int lane; int line; double position; float gain; };

// Each side reads every lane once: two taps on one lane would add a signal to a delayed copy
// of itself, a fixed comb. Left reads the first delay of the lanes fed from the left input (the
// even ones), right those fed from the right (the odd ones), so a stereo input keeps its sides
// early on; each reads the other lanes' second delays at half weight.
constexpr std::array<Tap, 8> leftTaps {{
    { 0, 0, 0.113, 1.0f }, { 2, 0, 0.716, -1.0f }, { 4, 0, 0.391, 1.0f }, { 6, 0, 0.877, -1.0f },
    { 1, 1, 0.418, -0.5f }, { 3, 1, 0.582, 0.5f }, { 5, 1, 0.290, 0.5f }, { 7, 1, 0.747, -0.5f } }};

constexpr std::array<Tap, 8> rightTaps {{
    { 1, 0, 0.137, 1.0f }, { 3, 0, 0.659, -1.0f }, { 5, 0, 0.311, 1.0f }, { 7, 0, 0.809, -1.0f },
    { 0, 1, 0.463, -0.5f }, { 2, 1, 0.547, 0.5f }, { 4, 1, 0.330, 0.5f }, { 6, 1, 0.671, -0.5f } }};

//==============================================================================
/** A delay line with a power-of-two buffer, read whole or with a 4-point cubic (Catmull-Rom). */
class DelayLine
{
public:
    void allocate (int maxDelaySamples)
    {
        int size = 4;
        while (size < maxDelaySamples + 4)
            size *= 2;
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;
        writeIndex = 0;
    }

    void clear() noexcept    { std::fill (buffer.begin(), buffer.end(), 0.0f); }

    void write (float x) noexcept
    {
        buffer[(size_t) writeIndex] = x;
        writeIndex = (writeIndex + 1) & mask;
    }

    /** The sample written `delay` samples before the next write (delay >= 1). */
    float read (int delay) const noexcept
    {
        return buffer[(size_t) ((writeIndex - delay) & mask)];
    }

    /** Fractional delay >= 2 (the cubic reads one sample either side). A whole delay reads that sample exactly. */
    float read (float delay) const noexcept
    {
        const int whole = (int) delay;
        const float t = delay - (float) whole;
        const int i = writeIndex - whole;
        const float x0 = buffer[(size_t) ((i + 1) & mask)];     // delay - 1
        const float x1 = buffer[(size_t) (i & mask)];           // delay
        const float x2 = buffer[(size_t) ((i - 1) & mask)];     // delay + 1
        const float x3 = buffer[(size_t) ((i - 2) & mask)];     // delay + 2
        const float c1 = 0.5f * (x2 - x0);
        const float c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
        const float c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
        return ((c3 * t + c2) * t + c1) * t + x1;
    }

private:
    std::vector<float> buffer;
    int mask = 0, writeIndex = 0;
};

/** A Schroeder allpass, (g + z^-M) / (1 + g z^-M), on its own delay line. */
class Allpass
{
public:
    void allocate (int maxDelaySamples)    { line.allocate (maxDelaySamples); }
    void clear() noexcept                   { line.clear(); }

    template <typename Delay>
    float process (float x, Delay delay, float g) noexcept
    {
        const float delayed = line.read (delay);
        const float w = x - g * delayed;
        line.write (w);
        return delayed + g * w;
    }

private:
    DelayLine line;
};

/** A second-order state-variable filter (Simper's), as a high- or low-pass, Butterworth. */
struct Svf
{
    float g = 0.0f, k = (float) std::sqrt (2.0), a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;

    void setCutoff (double hz, double sampleRate, double damping) noexcept
    {
        k = (float) damping;
        setCutoff (hz, sampleRate);
    }

    void setCutoff (double hz, double sampleRate) noexcept
    {
        const double clamped = std::clamp (hz, 5.0, 0.45 * sampleRate);
        g = (float) std::tan (pi * clamped / sampleRate);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void clear() noexcept    { ic1 = ic2 = 0.0f; }

    /** Gives both the low-pass and the high-pass of x. */
    void process (float x, float& low, float& high) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        low = v2;
        high = x - k * v1 - v2;
    }
};

/** A converter's anti-aliasing or reconstruction filter: a Butterworth low-pass, 8th-order (four
    state-variable sections) or 4th-order (the first two). */
struct ConverterFilter
{
    std::array<Svf, 4> sections;
    size_t used = 4;

    void setCutoff (double hz, double sampleRate, bool steep) noexcept
    {
        // 1/Q of the Butterworth's pole pairs
        constexpr std::array<double, 4> eighth { 1.9616, 1.6629, 1.1111, 0.3902 };
        constexpr std::array<double, 2> fourth { 1.8478, 0.7654 };
        // Sections coming back into use start empty, not from what they held when last used
        const size_t wanted = steep ? 4 : 2;
        for (size_t i = used; i < wanted; ++i)
            sections[i].clear();
        used = wanted;
        for (size_t i = 0; i < used; ++i)
            sections[i].setCutoff (hz, sampleRate, steep ? eighth[i] : fourth[i]);
    }

    void clear() noexcept    { for (auto& f : sections) f.clear(); }

    float process (float x) noexcept
    {
        float low, high;
        for (size_t i = 0; i < used; ++i)
        {
            sections[i].process (x, low, high);
            x = low;
        }
        return x;
    }
};

/** A sample stored in a fixed-point word of `steps` per unit, truncated toward zero (no bias, and
    no limit cycles in the loop). */
inline float fixedPoint (float x, double steps) noexcept
{
    const float s = (float) steps;
    return std::trunc (x * s) / s;
}

/** A low-rate converter behind a 2:1 compander: it takes a sample at its own rate (so what it
    can't represent aliases), compressed by the envelope, stored in a short word and expanded
    back, so the rounding noise follows the level. Between its samples it interpolates, one of
    its periods late: holding each would fold its images back down at the host's rate, a grit
    the real units didn't have. */
struct CompandedConverter
{
    float envelope = 0.0f, release = 0.999f, previous = 0.0f, latest = 0.0f, lastInput = 0.0f;
    double phase = 1.0, step = 1.0;     // step: the converter's rate over the sample rate

    void clear() noexcept    { envelope = previous = latest = lastInput = 0.0f; phase = 1.0; }

    float process (float x, double steps) noexcept
    {
        envelope = std::max (std::abs (x), release * envelope);
        phase += step;
        if (phase >= 1.0)
        {
            // Its sample falls between the last input and this one: taken there, on its own even
            // grid (taking this one instead would jitter it by up to a sample)
            phase -= std::floor (phase);
            const float since = (float) (phase / step);     // how far back the instant is, in samples
            const float at = x + since * (lastInput - x);
            previous = latest;
            const float gain = std::sqrt (envelope);     // a level e goes through at sqrt(e)
            const float s = (float) steps;
            latest = envelope < 1.0e-9f ? 0.0f : std::clamp (std::round (at / gain * s) / s, -1.0f, 1.0f) * gain;
        }
        lastInput = x;
        return previous + (float) phase * (latest - previous);
    }
};

/** One-pole low-pass coefficient for a cutoff (matched z). */
inline float onePole (double hz, double sampleRate) noexcept
{
    return (float) std::exp (-2.0 * pi * std::min (hz, 0.45 * sampleRate) / sampleRate);
}

/** Exact equality, which the glides rely on to land on whole samples. */
inline bool same (float a, float b) noexcept    { return ! (a < b || a > b); }

/** The gain per pass for a path of `seconds` to fall 60 dB in `rt60` seconds. */
inline double decayGain (double seconds, double rt60) noexcept
{
    return std::pow (10.0, -3.0 * seconds / std::max (rt60, 1e-3));
}

//==============================================================================
/** Shimmer's pitch shifter: for each interval, two read heads sweep a delay line at the rate the ratio
    sets, half a window apart, each faded by sin² (the two fades sum to 1, so the level holds). Where a
    head jumps back its gain is zero. The splices aren't lined up with the waveform: in a reverb's dense
    tail they're masked, and this is the classic shimmer's sound. Two intervals share the line. */
class ShimmerShifter
{
public:
    static constexpr double windowMs[2] { 47.3, 41.9 };   // unrelated to each other and to common pitches, so splices don't line up

    void prepare (double sampleRate)
    {
        rate = sampleRate;
        line.allocate ((int) std::ceil (windowMs[0] * 0.001 * rate) + 8);
        for (size_t v = 0; v < 2; ++v)
            voices[v].window = (float) (windowMs[v] * 0.001 * rate);
        clear();
    }

    void clear() noexcept
    {
        line.clear();
        for (auto& v : voices)
            v.phase = 0.0;
    }

    /** Semitones for each voice (the second's 0 for off, which leaves it silent). */
    void setIntervals (int first, int second) noexcept
    {
        setVoice (voices[0], first);
        setVoice (voices[1], second);
    }

    /** The shifted input: the first voice's, crossfaded with the second's by `secondShare` (0 .. 0.5). */
    float process (float x, float secondShare) noexcept
    {
        line.write (x);
        float out = (1.0f - secondShare) * voice (voices[0]);
        if (secondShare > 0.0f)
            out += secondShare * voice (voices[1]);
        else
            advance (voices[1]);
        return out;
    }

private:
    struct Voice
    {
        double phase = 0.0, step = 0.0;
        float window = 0.0f;
        bool up = true;
    };

    void setVoice (Voice& v, int semitones) noexcept
    {
        const double ratio = std::pow (2.0, semitones / 12.0);
        const bool up = ratio >= 1.0;
        // Turning round: the heads keep their delays, so nothing jumps
        if (up != v.up)
            v.phase = 1.0 - v.phase;
        v.up = up;
        v.step = std::abs (ratio - 1.0) / (double) v.window;
    }

    void advance (Voice& v) noexcept
    {
        v.phase += v.step;
        v.phase -= std::floor (v.phase);
    }

    float voice (Voice& v) noexcept
    {
        // Head A at phase, head B half a window on. Rising, the delay shrinks as the phase grows
        const float p = (float) v.phase;
        const float pb = p < 0.5f ? p + 0.5f : p - 0.5f;
        const auto delayAt = [&v] (float q) { return 2.0f + (v.up ? 1.0f - q : q) * v.window; };
        const float s = std::sin ((float) pi * p);
        const float gainA = s * s, gainB = 1.0f - gainA;
        const float y = gainA * line.read (delayAt (p)) + gainB * line.read (delayAt (pb));
        advance (v);
        return y;
    }

    DelayLine line;
    Voice voices[2];
    double rate = 48000.0;
};

/** Bloom's network length for a Bloom time: the reverb's own build and the allpasses' spread add to the
    network's length, more so at short times. */
inline double bloomLengthSeconds (double bloomSeconds) noexcept
{
    return std::clamp (bloomSeconds, minBloomSeconds, maxBloomSeconds) * bloomLengthPerSecond - bloomLengthOffsetSeconds;
}

/** Shimmer Input's crossfade: how loud the shifted input is against the unshifted, in dB, for Amount.
    -12, -4, +5 and +23 dB at 25, 50, 75 and 100%. Below 25% the shifted part fades out. Returns the two
    gains: equal power, then made up so the reverb stays about as loud at any Amount. */
inline void shimmerInputGains (double amount, float& unshifted, float& shifted) noexcept
{
    const double a = std::clamp (amount, 0.0, 1.0);
    constexpr double points[] { -12.0, -4.0, 5.0, 23.0 };   // at 0.25, 0.5, 0.75, 1
    double db;
    double fade = 1.0;
    if (a <= 0.25)
    {
        db = points[0];
        fade = a / 0.25;
    }
    else
    {
        const double x = (a - 0.25) / 0.25;
        const int i = std::min (2, (int) x);
        db = points[i] + (x - i) * (points[i + 1] - points[i]);
    }
    const double ratio = std::pow (10.0, db / 20.0) * fade;    // shifted over unshifted, as heard
    const double norm = 1.0 / std::sqrt (1.0 + ratio * ratio);
    unshifted = (float) norm;
    // The shifter's splices spread some of its output away from the shifted note, which then sounds
    // about 6 dB quieter than it went in (measured over several notes): made up here
    shifted = (float) (ratio * norm * shimmerInputMakeup);

    // About as loud whatever the Amount: an octave up is where the ear hears more
    constexpr double makeupDb[] { 0.0, -0.5, -1.8, -3.8, -4.5 };    // at each quarter
    const int quarter = std::min (3, (int) (4.0 * a));
    const auto makeup = (float) std::pow (10.0, (makeupDb[quarter] + (4.0 * a - quarter) * (makeupDb[quarter + 1] - makeupDb[quarter])) / 20.0);
    unshifted *= makeup;
    shifted *= makeup;
}

/** Shimmer Regen's loop gain for Amount: what the wet output is fed back at, through the shifter. Set so
    that a steady note's octaves step down about as they do on the reference at a Decay near 3 s
    (-20, -14, -10 and -8 dB from the note to its octave at 25, 50, 75 and 100%). */
inline float shimmerLoopGain (double amount) noexcept
{
    return (float) (shimmerLoopGainScale * std::pow (std::clamp (amount, 0.0, 1.0), shimmerLoopGainCurve));
}

/** A soft limit for the shimmer loop, transparent well below `ceiling`: x / sqrt(1 + (x/ceiling)^2). */
inline float softLimit (float x, float ceiling) noexcept
{
    const float r = x / ceiling;
    return x / std::sqrt (1.0f + r * r);
}

/** Bloom: four long allpasses in series, whose lengths scale with the time set, with a feedback path
    from the last back to the first through a high-pass and a gentle low-pass. Allpasses in series
    spread an impulse over about the sum of their lengths, so what goes into the reverb arrives
    gradually and the tail peaks late. The network is linear and its loop gain is under 1. */
class BloomNetwork
{
public:
    static constexpr std::array<double, 4> shares { 0.157, 0.211, 0.274, 0.358 };   // of the total length

    void prepare (double sampleRate, double maxTotalSeconds, double spread)
    {
        rate = sampleRate;
        stretch = spread;
        for (size_t i = 0; i < 4; ++i)
            allpasses[i].allocate ((int) std::ceil (maxTotalSeconds * shares[i] * spread * rate) + 8);
        highPass = onePole (bloomFeedbackHighPassHz, rate);
        lowPass = onePole (bloomFeedbackLowPassHz, rate);
        clear();
    }

    void clear() noexcept
    {
        for (auto& a : allpasses)
            a.clear();
        feedback = highState = lowState = 0.0f;
    }

    /** totalSamples: the four lengths' sum (gliding); gain: the feedback's. */
    float process (float x, float totalSamples, float gain) noexcept
    {
        float y = x + feedback;
        for (size_t i = 0; i < 4; ++i)
            y = allpasses[i].process (y, std::max (2.0f, totalSamples * (float) (shares[i] * stretch)), bloomAllpassGain);

        // Feedback: high-passed (the lows die sooner), gently low-passed
        highState = y + highPass * (highState - y);
        lowState = (y - highState) + lowPass * (lowState - (y - highState));
        feedback = gain * lowState;
        return y;
    }

private:
    std::array<Allpass, 4> allpasses;
    double rate = 48000.0, stretch = 1.0;
    float highPass = 0.0f, lowPass = 0.0f, highState = 0.0f, lowState = 0.0f, feedback = 0.0f;
};

//==============================================================================
class Reverb
{
public:
    static constexpr int lanes = 8;

    void setControls (const Controls& c) noexcept    { controls = c; }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        ducker.prepare (sampleRate);
        const double maxScale = sizeScale (1.0);
        // 8 spare: lengths are whole samples at the target Size, stretched while Size glides, so a
        // jump from the top to the bottom scales a half-sample rounding by 10; the cubic reads 2 more
        const auto samples = [this] (double ms) { return (int) std::ceil (ms * 0.001 * sampleRate) + 8; };
        const int excursion = samples (maxModulationMs * cloudModulation);

        for (size_t s = 0; s < 2; ++s)
        {
            preDelay[s].allocate (samples (maxPreDelayMs) + 2);
            for (int i = 0; i < 4; ++i)
            {
                diffusers[s][(size_t) i].allocate (samples ((s == 0 ? Lengths::inputLeft : Lengths::inputRight)[(size_t) i]));
                cloudDiffusers[s][(size_t) i].allocate (samples ((s == 0 ? CloudLengths::left : CloudLengths::right)[(size_t) i]));
            }
        }

        for (size_t i = 0; i < lanes; ++i)
        {
            allpass1[i].allocate (samples (Lengths::allpass1[i] * maxScale) + excursion);
            delay1[i].allocate (samples (Lengths::delay1[i] * maxScale));
            allpass2[i].allocate (samples (Lengths::allpass2[i] * maxScale));
            delay2[i].allocate (samples (Lengths::delay2[i] * maxScale));
        }

        smoothing = (float) (1.0 - std::exp (-1.0 / (0.08 * sampleRate)));     // 80 ms for Size and Pre-delay
        gainSmoothing = (float) (1.0 - std::exp (-1.0 / (0.02 * sampleRate))); // 20 ms for gains
        inputStep = (float) (1.0 / (inputFadeSeconds * sampleRate));
        lowSplit = onePole (lowCrossoverHz, sampleRate);
        highSplit = onePole (highCrossoverHz, sampleRate);
        const float release = (float) std::exp (-1.0 / (companderReleaseSeconds * sampleRate));
        for (auto* converters : { &inputConverters, &outputConverters })
            for (auto& c : *converters)
            {
                c.release = release;
                c.step = std::min (1.0, loFiRateHz / sampleRate);
            }

        for (size_t s = 0; s < 2; ++s)
            for (size_t i = 0; i < 4; ++i)
            {
                diffusionLengths[s][i] = std::max (1, (int) std::lround ((s == 0 ? Lengths::inputLeft : Lengths::inputRight)[i] * 0.001 * sampleRate));
                cloudLengths[s][i] = std::max (1, (int) std::lround ((s == 0 ? CloudLengths::left : CloudLengths::right)[i] * 0.001 * sampleRate));
            }

        plateEngine.bank.prepare (sampleRate, plateModes (sampleRate));
        springEngine.bank.prepare (sampleRate, springModes (sampleRate));
        modalDelay = (float) plateEngine.bank.delaySamples();     // the same for both
        driverSplit = 1.0f - onePole (driverLowHz, sampleRate);
        driverLowPass.setCutoff (driverHighHz, sampleRate);

        for (size_t s = 0; s < 2; ++s)
        {
            shifters[s].prepare (sampleRate);
            // The right side's network a little longer, so the two sides bloom apart
            blooms[s].prepare (sampleRate, bloomLengthSeconds (maxBloomSeconds), s == 0 ? 1.0 : 1.037);
            returnLowPass[s].setCutoff (shimmerReturnLowPassHz, sampleRate, std::sqrt (2.0));
        }
        returnHighPass = onePole (shimmerReturnHighPassHz, sampleRate);

        maxModulation = (float) (maxModulationMs * 0.001 * sampleRate);
        for (size_t i = 0; i < lanes; ++i)
        {
            const double w = 2.0 * pi * Lengths::lfoHz[i] / sampleRate;
            lfoStep[i] = (float) (2.0 * std::sin (0.5 * w));
        }

        reset();
    }

    void reset() noexcept
    {
        for (size_t s = 0; s < 2; ++s)
        {
            preDelay[s].clear();
            lowCut[s].clear();
            highCut[s].clear();
            for (auto& d : diffusers[s])
                d.clear();
        }

        for (size_t i = 0; i < lanes; ++i)
        {
            allpass1[i].clear();
            delay1[i].clear();
            allpass2[i].clear();
            delay2[i].clear();
            lowState[i] = highState[i] = 0.0f;

            // Start the LFOs spread round the circle
            const double phase = 2.0 * pi * (double) i / (double) lanes;
            lfoSin[i] = (float) std::sin (phase);
            lfoCos[i] = (float) std::cos (phase);
        }

        clearConverters();

        // Jump straight to the controls, with nothing to smooth from
        scale = scaleTarget();
        preDelaySamples = preDelayTarget();
        frozen = waitingToFreeze = false;     // nothing to hold yet, if Freeze is on (see updateFreeze())
        tailLevel = 0.0f;
        updateTargets();
        gains = gainTargets;
        injection = injectionTarget;
        modulationSamples = modulationTarget;
        tankLevel = tankLevelTarget;
        dryGain = dryTarget;
        wetGain = wetTarget;
        width = widthTarget;
        characterAmount = characterAmountTarget;
        loFiAmount = loFiAmountTarget;
        vintageRunning = characterAmountTarget > 0.0f;
        diffusion = vintageRunning ? (float) vintageDiffusion : 1.0f;
        cloudAmount = cloudAmountTarget;
        cloudRunning = cloudAmount > 0.0f;
        if (cloudRunning)
            diffusion = (float) cloudDiffusion;
        clearCloud();
        for (auto* e : modalEngines())
            e->reset (selected (*e));
        settleDriver();
        tankRunning = ! modalSelected();
        tankQuiet = 0;
        clearStages();
        settleStages();
        inputFade = 0.0f;     // fades in, unless the next block is silent
        quietSamples = 0;
        ducker.reset();
        asleep = true;
    }

    /** Processes in place. left and right are the output; with monoInput, the input is in left only. */
    void process (float* left, float* right, bool monoInput, int numSamples) noexcept
    {
        updateFreeze (numSamples);
        updateTargets();

        // Asleep: the tail has died away and nothing has come in, so the reverb has nothing to add
        // (frozen too: there's nothing to hold)
        if (asleep && peak (left, right, monoInput, numSamples) < silence)
        {
            settleSmoothing();
            for (int n = 0; n < numSamples; ++n)
            {
                const float l = left[n], r = monoInput ? l : right[n];
                left[n] = dryGain * l;
                right[n] = dryGain * r;
            }
            return;
        }

        asleep = false;
        ducker.setAmount (controls.duckDb);
        float tankPeak = 0.0f, inputPeak = 0.0f;

        // Switched to an engine that had stopped: its tail was cleared when it stopped
        bool modalRunning = false;
        for (auto* e : modalEngines())
            modalRunning = modalRunning || e->running;
        if (! modalRunning)
            settleDriver();
        for (auto* e : modalEngines())
        {
            e->peak = 0.0f;
            if (selected (*e) && ! e->running)
            {
                e->bank.settle();
                e->running = modalRunning = true;
            }
            if (e->running)
            {
                e->bank.updateDecay (numSamples);
                e->bank.setHolding (frozen && same (e->injection, 0.0f));
            }
        }
        if (! modalSelected())
            tankRunning = true;

        for (int n = 0; n < numSamples; ++n)
        {
            smoothControls();

            // A NaN or infinity let in would stay in the tank (and the plate's and springs' modes) for good
            const float inL = std::isfinite (left[n]) ? left[n] : 0.0f;
            const float inR = monoInput ? inL : (std::isfinite (right[n]) ? right[n] : 0.0f);
            inputPeak = std::max (inputPeak, std::max (std::abs (inL), std::abs (inR)));

            // Into the reverb, fading in after a reset (the dry is left alone)
            if (inputFade < 1.0f)
                inputFade = std::min (1.0f, inputFade + inputStep);

            // Input: pre-delay, then Shimmer and Bloom into the chosen engine, then (the tank's) low and
            // high cut and diffusion on each side
            float diffused[2] {}, modalIn[2] {}, delayed[2] {};
            for (size_t s = 0; s < 2; ++s)
            {
                const float x = inputFade * (s == 0 ? inL : inR);
                delayed[s] = preDelay[s].read (preDelaySamples + 2.0f);     // 2 samples more, for the cubic
                if (modalRunning)     // earlier by the modes' own delay, so the engines start together
                    modalIn[s] = preDelay[s].read (std::max (0.0f, preDelaySamples - modalDelay) + 2.0f);
                preDelay[s].write (x);
            }

            // Spring's driver comes first, so Shimmer's return doesn't go through it again
            if (driverAmount > 0.0f || springSelected())
                drive (modalIn);

            if (shimmerRunning || bloomRunning)
            {
                float* into = modalSelected() ? modalIn : delayed;
                for (size_t s = 0; s < 2; ++s)
                    into[s] = stages (s, into[s]);
            }

            for (size_t s = 0; s < 2; ++s)
            {
                if (! tankRunning)
                    continue;

                float low, high, unused;
                lowCut[s].process (delayed[s], unused, high);
                highCut[s].process (high, low, unused);

                float y = low;
                if (vintageRunning)
                    y = inputConverter (s, y);
                for (size_t i = 0; i < 4; ++i)
                    y = diffusers[s][i].process (y, diffusionLengths[s][i], diffusion * (float) Lengths::inputGain[i]);
                if (cloudRunning)
                {
                    // Cloud: the long allpasses, crossfaded in
                    float c = y;
                    for (size_t i = 0; i < 4; ++i)
                        c = cloudDiffusers[s][i].process (c, cloudLengths[s][i], cloudAllpassGain);
                    y += cloudAmount * (c - y);
                }
                diffused[s] = y;
            }

            float wetL = 0.0f, wetR = 0.0f;
            if (tankRunning)
            {
                // Tank: lane outputs, mixed by the 8x8 Hadamard matrix, scaled by 1/sqrt(8) so it's
                // orthogonal (a fast Walsh-Hadamard transform: three stages of butterflies)
                std::array<float, lanes> mixed;
                for (size_t i = 0; i < lanes; ++i)
                    mixed[i] = delay2[i].read (lengths2[i]);

                for (size_t half = 1; half < lanes; half *= 2)
                    for (size_t i = 0; i < lanes; i += 2 * half)
                        for (size_t j = i; j < i + half; ++j)
                        {
                            const float a = mixed[j], b = mixed[j + half];
                            mixed[j] = a + b;
                            mixed[j + half] = a - b;
                        }

                for (auto& m : mixed)
                    m *= hadamardScale;

                const float l = diffused[0], r = diffused[1];
                const std::array<float, lanes> inject { l, r, -l, -r, l, -r, -l, r };

                for (size_t i = 0; i < lanes; ++i)
                {
                    // Modulation: a slow sine per lane, each at its own rate
                    lfoSin[i] += lfoStep[i] * lfoCos[i];
                    lfoCos[i] -= lfoStep[i] * lfoSin[i];
                    const float modulated = std::max (2.0f, lengthsAp1[i] + modulationSamples * lfoSin[i]);

                    const float a = allpass1[i].process (mixed[i] + injection * inject[i], modulated, diffusion * (float) Lengths::allpass1Gain);
                    const float b = delay1[i].read (lengths1[i]);
                    delay1[i].write (stored (a));

                    // Three-band decay: lows below ~200 Hz, highs above ~4 kHz, each with its own gain
                    lowState[i] = b + lowSplit * (lowState[i] - b);
                    highState[i] = b + highSplit * (highState[i] - b);
                    const float damped = gains.low[i] * lowState[i] + gains.mid[i] * (highState[i] - lowState[i])
                                       + gains.high[i] * (b - highState[i]);

                    delay2[i].write (stored (allpass2[i].process (damped, lengthsAp2[i], diffusion * (float) Lengths::allpass2Gain)));
                }

                // Output: taps across the lanes
                wetL = tapSum (leftTaps);
                wetR = tapSum (rightTaps);
                if (vintageRunning)
                {
                    wetL = outputConverter (0, wetL);
                    wetR = outputConverter (1, wetR);
                }
                tankPeak = std::max (tankPeak, std::max (std::abs (wetL), std::abs (wetR)));
            }

            float heardL = tankLevel * wetL, heardR = tankLevel * wetR;

            // Plate and Spring: one driver from the sum of the sides, through each one's own low and high cut
            for (auto* e : modalEngines())
            {
                if (! e->running)
                    continue;
                float low, high, unused, l, r;
                e->lowCut.process (0.5f * (modalIn[0] + modalIn[1]), unused, high);
                e->highCut.process (high, low, unused);
                e->bank.process (e->injection * low, l, r);
                e->peak = std::max (e->peak, std::max (std::abs (l), std::abs (r)));
                wetL += l;
                wetR += r;
                heardL += e->level * l;
                heardR += e->level * r;
            }

            // Shimmer Regen: the wet output, filtered and limited, goes back in through the shifter
            if (shimmerRunning)
                feedShimmer (wetL, wetR);

            // Width and mix
            const float mid = 0.5f * (heardL + heardR), side = 0.5f * width * (heardL - heardR);
            // Duck: last, so the tail goes on as it would without it
            const float wet = wetGain * ducker.next (std::max (std::abs (inL), std::abs (inR)));
            const float outL = (mid + side) * wet, outR = (mid - side) * wet;

            left[n] = dryGain * inL + outL;
            right[n] = dryGain * inR + outR;
        }

        // The engine switched away from stops once its tail has died away
        const int stopAfter = (int) (0.5 * sampleRate);
        float modalPeak = 0.0f;
        for (auto* e : modalEngines())
        {
            modalPeak = std::max (modalPeak, e->peak);
            if (! e->running || selected (*e))
                continue;
            e->quiet = e->peak < silence ? e->quiet + numSamples : 0;
            if (e->quiet > stopAfter)
            {
                e->bank.reset();
                e->lowCut.clear();
                e->highCut.clear();
                e->running = false;
                e->quiet = 0;
            }
        }
        if (tankRunning && modalSelected())
        {
            tankQuiet = tankPeak < silence ? tankQuiet + numSamples : 0;
            if (tankQuiet > stopAfter)
            {
                clearTank();
                tankRunning = false;
                tankQuiet = 0;
            }
        }

        // Fall asleep once the tail has died away and the input has been silent for a while
        // (the engines' own levels, whatever the Mix)
        const float wetPeak = std::max ({ tankPeak, modalPeak, stagePeak });
        tailLevel = std::max ({ tankPeak, modalPeak, tailLevel * (float) std::exp (-numSamples / (0.1 * sampleRate)) });
        stagePeak = 0.0f;
        const bool quiet = wetPeak < silence && inputPeak < silence && ! frozen;
        quietSamples = quiet ? quietSamples + numSamples : 0;
        if (quietSamples > stopAfter)
        {
            reset();     // asleep, at the controls as they are
            inputFade = 1.0f;     // it starts from silence: the next sound goes in whole
        }
    }

    bool isAsleep() const noexcept    { return asleep; }

    /** Each lane's loop length in seconds at Size scale x. */
    static double laneSeconds (size_t i, double x) noexcept
    {
        return 0.001 * x * (Lengths::allpass1[i] + Lengths::delay1[i] + Lengths::allpass2[i] + Lengths::delay2[i]);
    }

private:
    static constexpr float silence = 1.0e-5f;     // -100 dBFS
    static constexpr float audible = 1.0e-3f;     // -60 dBFS: enough of a tail to be worth holding

    struct Gains { std::array<float, lanes> low {}, mid {}, high {}; };

    float scaleTarget() const noexcept         { return (float) sizeScale (controls.size); }
    float preDelayTarget() const noexcept
    {
        // Whole samples, so the settled read is exact
        return (float) std::round (std::clamp (controls.preDelayMs, 0.0, maxPreDelayMs) * 0.001 * sampleRate);
    }

    /** What builds up in the tank from a steady sound, in dB, at a Size and Decay. */
    static double tankBuildUpDb (double size, double rt60) noexcept
    {
        double sum = 0.0;
        for (size_t i = 0; i < lanes; ++i)
        {
            const double g = decayGain (laneSeconds (i, sizeScale (size)), rt60);
            sum += 1.0 / (1.0 - g * g);
        }
        return 10.0 * std::log10 (sum / (double) lanes);
    }

    /** Freeze holds the tail there is. With none, it waits for one: the input stays on until what's
        played has rung for half a second, or longer for what takes longer to build up. */
    void updateFreeze (int numSamples) noexcept
    {
        if (! controls.freeze)
        {
            frozen = waitingToFreeze = false;
        }
        else if (! frozen)
        {
            const bool tail = tailLevel > audible;
            if (! waitingToFreeze)
            {
                frozen = tail;
                waitingToFreeze = ! tail;
                freezeCountdown = (int) (sampleRate * (0.5 + controls.bloomSeconds + (controls.character == cloud ? 0.3 : 0.0)));
            }
            else if (tail)
            {
                freezeCountdown -= numSamples;
                frozen = freezeCountdown <= 0;
            }
        }
    }

    void updateTargets() noexcept
    {
        // With Plate or Spring chosen, the tank takes no input and rings out at the controls' rates (or, frozen,
        // holds), as the Character it was
        if (! modalSelected())
            tankCharacter = controls.character == cloud ? (int) cloud : std::clamp (controls.character, (int) modern, (int) loFi);
        tankFrozen = frozen;

        const double x = sizeScale (controls.size);
        const double rt = std::clamp (controls.decaySeconds, 0.05, 100.0);
        for (size_t i = 0; i < lanes; ++i)
        {
            const double seconds = laneSeconds (i, x);
            gainTargets.mid[i]  = tankFrozen ? 1.0f : (float) decayGain (seconds, rt);
            gainTargets.low[i]  = tankFrozen ? 1.0f : (float) decayGain (seconds, rt * std::clamp (controls.lowDecay, 0.05, 2.0));
            gainTargets.high[i] = tankFrozen ? 1.0f : (float) decayGain (seconds, rt * std::clamp (controls.highDecay, 0.05, 2.0));
        }

        injectionTarget = frozen || modalSelected() ? 0.0f : 0.6f;
        for (auto* e : modalEngines())
        {
            e->injectionTarget = selected (*e) && ! frozen ? 1.0f : 0.0f;
            e->bank.setDecay (rt, controls.lowDecay, controls.highDecay, frozen);
        }
        driverAmountTarget = springSelected() ? 1.0f : 0.0f;
        setDwell (controls.dwell);
        // Held, the level stays put as Size and Decay move
        if (! frozen)
        {
            const double usual = tankBuildUpDb (0.5, rt);
            tankLevelTarget = (float) std::pow (10.0, (usual - tankBuildUpDb (controls.size, rt)
                                                       - 0.5 * (usual - tankBuildUpDb (0.5, 2.0))) / 20.0);
            for (auto* e : modalEngines())
                e->levelTarget = (float) std::pow (rt / 2.0, -0.25);     // the modes' power goes about with Decay
        }
        const double m = std::clamp (controls.mix, 0.0, 1.0);
        dryTarget = (float) std::cos (0.5 * pi * m);
        wetTarget = (float) std::sin (0.5 * pi * m);
        widthTarget = (float) std::clamp (controls.width, 0.0, 1.0);
        characterAmountTarget = tankCharacter == vintage || tankCharacter == loFi ? 1.0f : 0.0f;
        cloudAmountTarget = tankCharacter == cloud ? 1.0f : 0.0f;
        loFiAmountTarget = tankCharacter == loFi ? 1.0f : 0.0f;
        if (tankCharacter == vintage || tankCharacter == loFi)
        {
            const bool steep = tankCharacter != loFi;
            const double band = steep ? vintageBandHz : loFiBandHz;
            for (size_t s = 0; s < 2; ++s)
            {
                inputFilters[s].setCutoff (band, sampleRate, steep);
                outputFilters[s].setCutoff (band, sampleRate, steep);
            }
        }
        // Frozen, the modulation fades out: its fractional reads lose a little treble on each pass
        modulationTarget = tankFrozen ? 0.0f
                                           : (float) (std::clamp (controls.modulation, 0.0, 1.0) * maxModulationMs * 0.001 * sampleRate
                                                      * (tankCharacter == cloud ? cloudModulation : 1.0));

        // Cut filters change per block; the SVF takes coefficient changes smoothly
        const double highCutHz = std::max (controls.highCutHz, controls.lowCutHz);
        for (size_t s = 0; s < 2; ++s)
        {
            lowCut[s].setCutoff (controls.lowCutHz, sampleRate);
            highCut[s].setCutoff (highCutHz, sampleRate);
        }
        for (auto* e : modalEngines())
        {
            e->lowCut.setCutoff (controls.lowCutHz, sampleRate);
            e->highCut.setCutoff (highCutHz, sampleRate);
        }

        updateStageTargets();

        setLengths (x);
    }

    /** The tank's lengths are whole samples at the target scale, stretched while Size slews to it. */
    void setLengths (double targetScale) noexcept
    {
        const auto whole = [this, targetScale] (double ms) { return std::max (2.0, std::round (ms * 0.001 * targetScale * sampleRate)); };
        for (size_t i = 0; i < lanes; ++i)
        {
            targetAp1[i] = (float) whole (Lengths::allpass1[i]);
            target1[i] = (float) whole (Lengths::delay1[i]);
            targetAp2[i] = (float) whole (Lengths::allpass2[i]);
            target2[i] = (float) whole (Lengths::delay2[i]);
        }
        stretchLengths();
    }

    void stretchLengths() noexcept
    {
        const float target = scaleTarget();
        const float ratio = same (scale, target) ? 1.0f : scale / target;
        for (size_t i = 0; i < lanes; ++i)
        {
            lengthsAp1[i] = std::max (2.0f + maxModulation, targetAp1[i] * ratio);   // room for the modulation
            lengths1[i] = std::max (2.0f, target1[i] * ratio);
            lengthsAp2[i] = std::max (2.0f, targetAp2[i] * ratio);
            lengths2[i] = std::max (2.0f, target2[i] * ratio);
        }
    }

    void smoothControls() noexcept
    {
        // Size and Pre-delay glide, then land exactly, so settled reads are whole samples
        const float target = scaleTarget();
        if (! same (scale, target))
        {
            scale += smoothing * (target - scale);
            if (std::abs (scale - target) < 1.0e-5f * target)
                scale = target;
            stretchLengths();
        }

        const float pre = preDelayTarget();
        if (! same (preDelaySamples, pre))
        {
            preDelaySamples += smoothing * (pre - preDelaySamples);
            if (std::abs (preDelaySamples - pre) < 1.0e-3f)
                preDelaySamples = pre;
        }

        // Each lands exactly on its target: in float a one-pole step stalls just short of it, which
        // would leave Freeze's gains a hair under 1 (a slow fade) and Mix 0 not quite dry
        for (size_t i = 0; i < lanes; ++i)
        {
            glide (gains.low[i], gainTargets.low[i]);
            glide (gains.mid[i], gainTargets.mid[i]);
            glide (gains.high[i], gainTargets.high[i]);
        }

        glide (injection, injectionTarget);
        glide (modulationSamples, modulationTarget);
        glide (tankLevel, tankLevelTarget);
        for (auto* e : modalEngines())
        {
            glide (e->injection, e->injectionTarget);
            glide (e->level, e->levelTarget);
        }
        glide (driverAmount, driverAmountTarget);
        glide (driverGain, driverGainTarget);
        glide (driverMakeup, driverMakeupTarget);
        glide (dryGain, dryTarget);
        glide (wetGain, wetTarget);
        glide (width, widthTarget);
        updateCharacter();
        updateStages();
    }

    /** Character's crossfade: the converters and the fixed-point tank fade in and out over 20 ms.
        At Modern, settled, none of it runs. */
    void updateCharacter() noexcept
    {
        if (! vintageRunning && characterAmountTarget > 0.0f)
        {
            clearConverters();     // starting afresh
            vintageRunning = true;
        }
        glide (characterAmount, characterAmountTarget);
        glide (loFiAmount, loFiAmountTarget);
        if (vintageRunning && characterAmount <= 0.0f && characterAmountTarget <= 0.0f)
            vintageRunning = false;

        if (! cloudRunning && cloudAmountTarget > 0.0f)
        {
            clearCloud();
            cloudRunning = true;
        }
        glide (cloudAmount, cloudAmountTarget);
        if (cloudRunning && cloudAmount <= 0.0f && cloudAmountTarget <= 0.0f)
            cloudRunning = false;

        diffusion = vintageRunning || cloudRunning ? 1.0f - characterAmount * (1.0f - (float) vintageDiffusion)
                                                        - cloudAmount * (1.0f - (float) cloudDiffusion)
                                                   : 1.0f;
    }

    void clearCloud() noexcept
    {
        for (auto& side : cloudDiffusers)
            for (auto& a : side)
                a.clear();
    }

    void clearConverters() noexcept
    {
        for (size_t s = 0; s < 2; ++s)
        {
            inputFilters[s].clear();
            outputFilters[s].clear();
            inputConverters[s].clear();
            outputConverters[s].clear();
        }
    }

    /** The tank, its input filters and converters cleared: it has stopped. */
    void clearTank() noexcept
    {
        for (size_t s = 0; s < 2; ++s)
        {
            lowCut[s].clear();
            highCut[s].clear();
            for (auto& d : diffusers[s])
                d.clear();
        }
        clearCloud();
        for (size_t i = 0; i < lanes; ++i)
        {
            allpass1[i].clear();
            delay1[i].clear();
            allpass2[i].clear();
            delay2[i].clear();
            lowState[i] = highState[i] = 0.0f;
        }
        clearConverters();
    }

    /** An engine made of modes: the Plate or the Spring. */
    struct ModalEngine
    {
        int character;
        ModalBank bank {};
        Svf lowCut {}, highCut {};
        float injection = 0.0f, injectionTarget = 0.0f, level = 1.0f, levelTarget = 1.0f, peak = 0.0f;
        int quiet = 0;
        bool running = false;

        void settle() noexcept
        {
            injection = injectionTarget;
            level = levelTarget;
        }

        void reset (bool isSelected) noexcept
        {
            lowCut.clear();
            highCut.clear();
            settle();
            bank.reset();
            running = isSelected;
            quiet = 0;
        }
    };

    std::array<ModalEngine*, 2> modalEngines() noexcept    { return { &plateEngine, &springEngine }; }
    bool selected (const ModalEngine& e) const noexcept    { return controls.character == e.character; }
    bool springSelected() const noexcept                   { return selected (springEngine); }
    bool modalSelected() const noexcept                    { return selected (plateEngine) || springSelected(); }

    //==============================================================================
    // Spring's driver

    /** Dwell's gain into the driver, and out of it, so a reference level comes out as it went in. */
    void setDwell (double dwell) noexcept
    {
        if (dwell >= shownDwell && dwell <= shownDwell)
            return;
        shownDwell = dwell;
        const double gain = std::pow (10.0, (minDwellDb + std::clamp (dwell, 0.0, 1.0) * (maxDwellDb - minDwellDb)) / 20.0);
        driverGainTarget = (float) gain;
        driverMakeupTarget = (float) (dwellReferencePeak / std::tanh (dwellReferencePeak * gain));
    }

    /** The driver clips softly, a little lopsided; 1 for small signals. */
    static double clipped (double x) noexcept
    {
        static const double rest = std::tanh (driverBias);
        return (std::tanh (x + driverBias) - rest) / (1.0 - rest * rest);
    }

    /** The sides' average, through the driver, into both; faded in and out as Spring is switched. */
    void drive (float (&sides)[2]) noexcept
    {
        float low, unused;
        const float in = 0.5f * (sides[0] + sides[1]);
        driverLows += driverSplit * (in - driverLows);
        driverLowPass.process (in - driverLows, low, unused);
        double up[2];
        driverSampler.up ((double) (low * driverGain), up);
        for (auto& x : up)
            x = clipped (x);
        const float driven = (float) driverSampler.down (up) * driverMakeup;
        for (auto& x : sides)
            x += driverAmount * (driven - x);
    }

    void settleDriver() noexcept
    {
        driverLows = 0.0f;
        driverLowPass.clear();
        driverSampler.reset();
        driverAmount = driverAmountTarget;
        driverGain = driverGainTarget;
        driverMakeup = driverMakeupTarget;
    }

    /** The input's converter: the anti-aliasing filter, then Lo-Fi's sampling, crossfaded in. */
    float inputConverter (size_t side, float x) noexcept
    {
        const float band = inputFilters[side].process (x);
        const float sampled = inputConverters[side].process (band, loFiSteps);
        const float y = band + loFiAmount * (sampled - band);
        return x + characterAmount * (y - x);
    }

    /** The output's: Lo-Fi's sampling, crossfaded in, then the reconstruction filter. */
    float outputConverter (size_t side, float x) noexcept
    {
        const float sampled = outputConverters[side].process (x, loFiSteps);
        const float y = outputFilters[side].process (x + loFiAmount * (sampled - x));
        return x + characterAmount * (y - x);
    }

    /** What the tank stores: the fixed-point word, crossfaded in (not while frozen: truncation
        toward zero would let a held tail fade). */
    float stored (float x) const noexcept
    {
        if (! vintageRunning || tankFrozen)
            return x;
        return x + characterAmount * (fixedPoint (x, tankSteps) - x);
    }

    void glide (float& value, float target) const noexcept
    {
        value += gainSmoothing * (target - value);
        if (std::abs (value - target) < 1.0e-4f)
            value = target;
    }

    /** While asleep nothing glides: the next sound starts at the controls as they are. */
    void settleSmoothing() noexcept
    {
        for (auto* e : modalEngines())
        {
            e->bank.settle();     // at the Decay set while asleep, rather than gliding to it
            e->settle();
            e->running = selected (*e);
        }
        settleDriver();
        scale = scaleTarget();
        preDelaySamples = preDelayTarget();
        stretchLengths();
        gains = gainTargets;
        injection = injectionTarget;
        modulationSamples = modulationTarget;
        tankLevel = tankLevelTarget;
        dryGain = dryTarget;
        wetGain = wetTarget;
        width = widthTarget;
        characterAmount = characterAmountTarget;
        loFiAmount = loFiAmountTarget;
        vintageRunning = characterAmountTarget > 0.0f;
        diffusion = vintageRunning ? (float) vintageDiffusion : 1.0f;
        cloudAmount = cloudAmountTarget;
        cloudRunning = cloudAmount > 0.0f;
        if (cloudRunning)
            diffusion = (float) cloudDiffusion;
        // Asleep, every engine is clear: only the chosen one starts again (the modes' above)
        tankRunning = ! modalSelected();
        settleStages();
        inputFade = 1.0f;     // silence in: nothing to fade in
        asleep = true;
    }

    //==============================================================================
    // Shimmer and Bloom

    /** What goes into the chosen engine from side s's pre-delayed input. */
    float stages (size_t s, float x) noexcept
    {
        float y = x;
        if (shimmerRunning)
        {
            // Into the shifter: the input's share (Input) and the loop's return (Regen)
            const float shifted = shifters[s].process (shimmerIn * x + shimmerReturn[s], secondShare);
            y = shimmerUnshifted * x + shimmerOut * shifted;
            stagePeak = std::max (stagePeak, std::abs (shifted));
        }
        if (bloomRunning)
        {
            const float b = blooms[s].process (y, bloomLength, bloomGain);
            y += bloomMix * (b - y);
            stagePeak = std::max (stagePeak, std::abs (b));
        }
        return y;
    }

    /** Regen's return for the next sample: the wet output high- and low-passed, limited, at the loop gain. */
    void feedShimmer (float wetL, float wetR) noexcept
    {
        const float wet[2] { wetL, wetR };
        for (size_t s = 0; s < 2; ++s)
        {
            const float x = wet[s];
            returnHighState[s] = x + returnHighPass * (returnHighState[s] - x);
            float low, unused;
            returnLowPass[s].process (x - returnHighState[s], low, unused);
            shimmerReturn[s] = shimmerLoop * softLimit (low, shimmerCeiling);
        }
    }

    void updateStageTargets() noexcept
    {
        const int mode = std::clamp (controls.shimmerMode, (int) shimmerOff, (int) shimmerBoth);
        const bool input = mode == shimmerInput || mode == shimmerBoth;
        const bool regen = mode == shimmerRegen || mode == shimmerBoth;
        float unshifted = 1.0f, shifted = 0.0f;
        if (input)
            shimmerInputGains (controls.shimmerAmount, unshifted, shifted);
        shimmerUnshiftedTarget = unshifted;
        shimmerInTarget = shifted;
        shimmerOutTarget = mode != shimmerOff ? 1.0f : 0.0f;
        shimmerLoopTarget = regen ? shimmerLoopGain (controls.shimmerAmount) : 0.0f;

        const auto known = [] (int semitones)
        {
            return std::find (shimmerIntervals.begin(), shimmerIntervals.end(), semitones) != shimmerIntervals.end();
        };
        const int first = known (controls.shimmerInterval) ? controls.shimmerInterval : 12;
        const int second = known (controls.shimmerInterval2) ? controls.shimmerInterval2 : 0;
        for (auto& shifter : shifters)
            shifter.setIntervals (first, second);
        secondShareTarget = second != 0 ? 0.5f : 0.0f;

        const bool bloom = controls.bloomSeconds > 0.0;
        bloomMixTarget = bloom ? 1.0f : 0.0f;
        if (bloom)     // off, it keeps the length it had, to fade out at
            bloomLengthTarget = (float) (bloomLengthSeconds (controls.bloomSeconds) * sampleRate);
        // Full Bloom Feedback rings for about the same time whatever the Bloom time: the gain per pass
        // comes from the network's length. Squared, so the first half of the control adds little
        const double feedback = std::clamp (controls.bloomFeedback, 0.0, 1.0);
        bloomGainTarget = (float) (feedback * feedback * decayGain (bloomLengthTarget / sampleRate, maxBloomTailSeconds));

        // A longer tail holds more of what's fed back, so past the Decays it was tuned at the loop
        // gain comes down with it (the tail's energy grows with its length), and with Bloom Feedback
        // (which sustains what goes into the reverb by about 1 / (1 - g^2)): the loop always dies away
        const double longest = std::clamp (controls.decaySeconds, 0.05, 100.0)
                             * std::max ({ 1.0, controls.lowDecay, controls.highDecay });
        const double bloomSustain = bloom ? 1.0 - (double) bloomGainTarget * bloomGainTarget : 1.0;
        shimmerLoopTarget *= (float) std::sqrt (std::min (1.0, shimmerTunedSeconds / longest) * bloomSustain);
    }

    /** Per sample: the stages' gains glide; each starts afresh when turned on and stops once faded out. */
    void updateStages() noexcept
    {
        if (! shimmerRunning && shimmerOutTarget > 0.0f)
        {
            for (auto& shifter : shifters)
                shifter.clear();
            clearShimmerReturn();
            shimmerRunning = true;
        }
        if (shimmerRunning)
        {
            glide (shimmerUnshifted, shimmerUnshiftedTarget);
            glide (shimmerIn, shimmerInTarget);
            glide (shimmerOut, shimmerOutTarget);
            glide (shimmerLoop, shimmerLoopTarget);
            glide (secondShare, secondShareTarget);
            if (shimmerOut <= 0.0f && shimmerOutTarget <= 0.0f && same (shimmerUnshifted, 1.0f))
            {
                shimmerRunning = false;
                shimmerIn = shimmerLoop = 0.0f;
            }
        }

        if (! bloomRunning && bloomMixTarget > 0.0f)
        {
            for (auto& b : blooms)
                b.clear();
            bloomLength = bloomLengthTarget;
            bloomGain = bloomGainTarget;
            bloomRunning = true;
        }
        if (bloomRunning)
        {
            glide (bloomMix, bloomMixTarget);
            glide (bloomGain, bloomGainTarget);
            if (! same (bloomLength, bloomLengthTarget))
            {
                bloomLength += smoothing * (bloomLengthTarget - bloomLength);
                if (std::abs (bloomLength - bloomLengthTarget) < 1.0e-3f)
                    bloomLength = bloomLengthTarget;
            }
            if (bloomMix <= 0.0f && bloomMixTarget <= 0.0f)
                bloomRunning = false;
        }
    }

    /** At the targets, nothing gliding: after a reset, or asleep. */
    void settleStages() noexcept
    {
        shimmerUnshifted = shimmerUnshiftedTarget;
        shimmerIn = shimmerInTarget;
        shimmerOut = shimmerOutTarget;
        shimmerLoop = shimmerLoopTarget;
        secondShare = secondShareTarget;
        shimmerRunning = shimmerOutTarget > 0.0f;
        bloomMix = bloomMixTarget;
        bloomGain = bloomGainTarget;
        bloomLength = bloomLengthTarget;
        bloomRunning = bloomMixTarget > 0.0f;
    }

    void clearShimmerReturn() noexcept
    {
        for (size_t s = 0; s < 2; ++s)
        {
            shimmerReturn[s] = returnHighState[s] = 0.0f;
            returnLowPass[s].clear();
        }
    }

    void clearStages() noexcept
    {
        for (size_t s = 0; s < 2; ++s)
        {
            shifters[s].clear();
            blooms[s].clear();
        }
        clearShimmerReturn();
        stagePeak = 0.0f;
    }

    static float peak (const float* left, const float* right, bool monoInput, int numSamples) noexcept
    {
        float p = 0.0f;
        for (int n = 0; n < numSamples; ++n)
            p = std::max (p, std::abs (left[n]));
        if (! monoInput)
            for (int n = 0; n < numSamples; ++n)
                p = std::max (p, std::abs (right[n]));
        return p;
    }

    float tapSum (const std::array<Tap, 8>& taps) const noexcept
    {
        float sum = 0.0f;
        for (const auto& t : taps)
        {
            const auto lane = (size_t) t.lane;
            const auto& line = t.line == 0 ? delay1[lane] : delay2[lane];
            const float length = t.line == 0 ? lengths1[lane] : lengths2[lane];
            const float target = t.line == 0 ? target1[lane] : target2[lane];

            // A whole sample once settled, stretched with the line while Size slews
            const float position = std::max (2.0f, std::round ((float) t.position * target) * (length / target));
            sum += t.gain * line.read (position);
        }
        return sum * tapGain;
    }

    static constexpr float tapGain = 0.447f;    // 1/sqrt(4 + 4/4), for four full and four half taps
    static constexpr float hadamardScale = 0.35355339f;     // 1/sqrt(8)

    Controls controls;
    double sampleRate = 48000.0;

    std::array<DelayLine, 2> preDelay;
    std::array<Svf, 2> lowCut, highCut;
    std::array<std::array<Allpass, 4>, 2> diffusers;
    std::array<ConverterFilter, 2> inputFilters, outputFilters;
    std::array<CompandedConverter, 2> inputConverters, outputConverters;
    float characterAmount = 0.0f, characterAmountTarget = 0.0f, loFiAmount = 0.0f, loFiAmountTarget = 0.0f, diffusion = 1.0f;
    bool vintageRunning = false;
    std::array<std::array<int, 4>, 2> diffusionLengths {};
    std::array<std::array<Allpass, 4>, 2> cloudDiffusers;
    std::array<std::array<int, 4>, 2> cloudLengths {};
    float cloudAmount = 0.0f, cloudAmountTarget = 0.0f;
    bool cloudRunning = false;

    std::array<Allpass, lanes> allpass1, allpass2;
    std::array<DelayLine, lanes> delay1, delay2;
    std::array<float, lanes> targetAp1 {}, target1 {}, targetAp2 {}, target2 {};
    std::array<float, lanes> lengthsAp1 {}, lengths1 {}, lengthsAp2 {}, lengths2 {};
    std::array<float, lanes> lowState {}, highState {};
    std::array<float, lanes> lfoSin {}, lfoCos {}, lfoStep {};
    float lowSplit = 0.0f, highSplit = 0.0f;

    Gains gains, gainTargets;
    float scale = 1.0f, preDelaySamples = 0.0f;
    float injection = 0.0f, injectionTarget = 0.0f;
    float dryGain = 1.0f, dryTarget = 1.0f, wetGain = 0.0f, wetTarget = 0.0f;
    DuckerDsp::Ducker ducker;
    float width = 1.0f, widthTarget = 1.0f, modulationSamples = 0.0f, modulationTarget = 0.0f, maxModulation = 0.0f;
    float smoothing = 0.0f, gainSmoothing = 0.0f;
    float inputFade = 1.0f, inputStep = 0.0f;
    int quietSamples = 0;
    bool asleep = true;

    ModalEngine plateEngine { plate }, springEngine { spring };
    float modalDelay = 0.0f;
    Svf driverLowPass;
    float driverSplit = 0.0f, driverLows = 0.0f;
    SaturationDsp::Oversampler<2> driverSampler;
    double shownDwell = -1.0;
    float driverAmount = 0.0f, driverAmountTarget = 0.0f, driverGain = 1.0f, driverGainTarget = 1.0f, driverMakeup = 1.0f, driverMakeupTarget = 1.0f;
    int tankCharacter = modern, tankQuiet = 0;
    float tankLevel = 1.0f, tankLevelTarget = 1.0f, tailLevel = 0.0f;
    bool frozen = false, waitingToFreeze = false;     // Freeze in effect, or waiting for a tail
    int freezeCountdown = 0;
    bool tankFrozen = false, tankRunning = true;

    std::array<ShimmerShifter, 2> shifters;
    std::array<Svf, 2> returnLowPass;
    std::array<float, 2> shimmerReturn {}, returnHighState {};
    float returnHighPass = 0.0f;
    float shimmerUnshifted = 1.0f, shimmerUnshiftedTarget = 1.0f, shimmerIn = 0.0f, shimmerInTarget = 0.0f;
    float shimmerOut = 0.0f, shimmerOutTarget = 0.0f, shimmerLoop = 0.0f, shimmerLoopTarget = 0.0f;
    float secondShare = 0.0f, secondShareTarget = 0.0f;
    bool shimmerRunning = false;

    std::array<BloomNetwork, 2> blooms;
    float bloomMix = 0.0f, bloomMixTarget = 0.0f, bloomGain = 0.0f, bloomGainTarget = 0.0f;
    float bloomLength = 0.0f, bloomLengthTarget = 0.0f;
    bool bloomRunning = false;
    float stagePeak = 0.0f;
};

//==============================================================================
/** For the editor's picture: a short burst played at 0, and the reverb after it, over seconds, as Mix
    sets them. Levels are the RMS over equal slices, a little smoothed, re the burst's at Mix 0; bright
    goes from 0, 3 octaves duller than the burst, to 1, an octave brighter (as with Shimmer). */
struct Tail
{
    double seconds = 1.0;
    float played = 0.0f;
    std::vector<float> left, right, bright;
};

/** How long a picture shows a reverb well: 1 to 32 s, doubling. */
inline double pictureSeconds (const Controls& c) noexcept
{
    double longest = c.decaySeconds * std::max (1.0, 0.5 + 0.5 * c.lowDecay);
    if (c.bloomSeconds > 0.0)
    {
        const double gain = c.bloomFeedback * c.bloomFeedback * decayGain (bloomLengthSeconds (c.bloomSeconds), maxBloomTailSeconds);
        if (gain > 0.01)
            longest = std::max (longest, -3.0 * bloomLengthSeconds (c.bloomSeconds) / std::log10 (gain));
        longest += c.bloomSeconds;
    }
    longest = 0.8 * longest + 0.001 * c.preDelayMs;
    double seconds = 1.0;
    while (seconds < longest && seconds < 32.0)
        seconds *= 2.0;
    return seconds;
}

/** The reverb as set after a 50 ms burst of noise, as dull as a guitar, at -12 dBFS. Frozen, it holds
    the burst's tail. A long one takes a while: shouldStop, asked now and then, gives up on it, for an
    empty picture. */
inline Tail previewTail (Controls controls, int points, const std::function<bool()>& shouldStop = {})
{
    Tail tail;
    tail.seconds = pictureSeconds (controls);
    const double rate = tail.seconds > 8.0 ? 24000.0 : 32000.0;
    const double mix = std::clamp (controls.mix, 0.0, 1.0);
    tail.played = (float) std::cos (0.5 * pi * mix);
    const double wet = std::sin (0.5 * pi * mix);
    controls.mix = 1.0;
    controls.duckDb = 0.0;      // the burst alone, as it would be with nothing played after it

    const int length = (int) std::lround (tail.seconds * rate), burst = (int) std::lround (0.05 * rate);
    std::vector<float> left ((size_t) length, 0.0f);
    std::uint32_t noise = 0x12345678u;
    const double pole = std::exp (-2.0 * pi * 600.0 / rate);
    double dull = 0.0, power = 0.0, slope = 0.0;
    for (int n = 0; n < burst; ++n)
    {
        noise = noise * 1664525u + 1013904223u;
        const double before = dull;
        dull = pole * dull + (1.0 - pole) * ((double) (noise >> 8) / 8388608.0 - 1.0);
        left[(size_t) n] = (float) dull;
        power += dull * dull;
        slope += (dull - before) * (dull - before);
    }
    // The mean square of the slope over that of the signal goes with frequency squared
    const double reference = 0.5 * std::log2 (slope / power), rms = std::sqrt (power / burst), scale = 0.125 / rms;
    for (int n = 0; n < burst; ++n)
        left[(size_t) n] *= (float) scale;
    auto right = left;

    Reverb reverb;
    reverb.setControls (controls);
    reverb.prepare (rate);
    constexpr int block = 256;
    for (int at = 0; at < length; at += block)
    {
        if (shouldStop && shouldStop())
            return {};
        reverb.process (left.data() + at, right.data() + at, false, std::min (block, length - at));
    }

    const auto count = (size_t) std::max (1, points);
    std::array<std::vector<double>, 3> sums;      // the sides' power, and both's slope
    for (auto& v : sums)
        v.assign (count, 0.0);
    for (int n = 1; n < length; ++n)
    {
        const auto k = (size_t) ((long long) n * (long long) count / length), at = (size_t) n;
        const double l = left[at], r = right[at], dl = l - left[at - 1], dr = r - right[at - 1];
        sums[0][k] += l * l;
        sums[1][k] += r * r;
        sums[2][k] += dl * dl + dr * dr;
    }
    // Smoothed over a few slices, back in time not at all, so the start stays where it is
    for (auto& v : sums)
    {
        const auto raw = v;
        for (size_t k = 0; k < count; ++k)
            v[k] = (raw[k] + raw[std::max<size_t> (k, 1) - 1] + raw[std::max<size_t> (k, 2) - 2]) / 3.0;
    }
    const double perSlice = (double) length / (double) count * 0.125 * 0.125;
    for (size_t k = 0; k < count; ++k)
    {
        const double both = sums[0][k] + sums[1][k];
        tail.left.push_back ((float) (wet * std::sqrt (sums[0][k] / perSlice)));
        tail.right.push_back ((float) (wet * std::sqrt (sums[1][k] / perSlice)));
        const double octaves = both > 1.0e-14 ? 0.5 * std::log2 (sums[2][k] / both + 1.0e-12) - reference : -3.0;
        tail.bright.push_back ((float) std::clamp (0.75 + 0.25 * octaves, 0.0, 1.0));
    }
    return tail;
}
} // namespace ReverbDsp
