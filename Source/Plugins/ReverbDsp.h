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
#include <vector>

#include "ReverbPlateDsp.h"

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
    the tank lossless and stops the input.

    Output: eight taps per side across all lanes' delays, then width and mix.

    Character: Modern is the above. Vintage makes it a late-1980s 16-bit rack reverb:
    converters around the tank with steep 15 kHz low-passes, a tank stored in 16-bit fixed point
    (truncated toward zero, so the tail grains as it fades and then stops dead, with no limit
    cycles), and much less diffusion, so the echoes stay apart longer: a sparser, grainier tail.
    Lo-Fi goes further, to a budget unit of the early 1980s: on top of Vintage's tank, converters
    that sample at 20 kHz with gentle 7 kHz filters (so some aliasing gets through) and 10 bits
    behind a 2:1 compander (a gritty noise that follows the level). Modern runs none of this,
    so it is exactly the reverb it was.

    Plate is a studio steel plate, modeled from its vibration modes (ReverbPlateDsp.h) in place
    of the tank: one driver from the input's sum, two pickups. Switching to or from it, the
    other engine takes no more input and rings out its tail.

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
    int character = 0;              // 0 Modern, 1 Vintage, 2 Lo-Fi, 3 Plate
};

enum Character { modern = 0, vintage = 1, loFi = 2, plate = 3 };

constexpr double maxPreDelayMs = 250.0;
constexpr double lowCrossoverHz = 200.0;
constexpr double highCrossoverHz = 4000.0;
constexpr double maxModulationMs = 0.4;      // peak excursion of the modulated allpasses
constexpr double inputFadeSeconds = 0.02;    // the input's fade in after a reset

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
class Reverb
{
public:
    static constexpr int lanes = 8;

    void setControls (const Controls& c) noexcept    { controls = c; }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        const double maxScale = sizeScale (1.0);
        // 8 spare: lengths are whole samples at the target Size, stretched while Size glides, so a
        // jump from the top to the bottom scales a half-sample rounding by 10; the cubic reads 2 more
        const auto samples = [this] (double ms) { return (int) std::ceil (ms * 0.001 * sampleRate) + 8; };
        const int excursion = samples (maxModulationMs);

        for (size_t s = 0; s < 2; ++s)
        {
            preDelay[s].allocate (samples (maxPreDelayMs) + 2);
            for (int i = 0; i < 4; ++i)
                diffusers[s][(size_t) i].allocate (samples ((s == 0 ? Lengths::inputLeft : Lengths::inputRight)[(size_t) i]));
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
                diffusionLengths[s][i] = std::max (1, (int) std::lround ((s == 0 ? Lengths::inputLeft : Lengths::inputRight)[i] * 0.001 * sampleRate));

        plateEngine.prepare (sampleRate);
        plateDelay = (float) plateEngine.delaySamples();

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
        plateLowCut.clear();
        plateHighCut.clear();

        // Jump straight to the controls, with nothing to smooth from
        scale = scaleTarget();
        preDelaySamples = preDelayTarget();
        updateTargets();
        gains = gainTargets;
        injection = injectionTarget;
        modulationSamples = modulationTarget;
        dryGain = dryTarget;
        wetGain = wetTarget;
        width = widthTarget;
        characterAmount = characterAmountTarget;
        loFiAmount = loFiAmountTarget;
        vintageRunning = characterAmountTarget > 0.0f;
        diffusion = vintageRunning ? (float) vintageDiffusion : 1.0f;
        plateInjection = plateInjectionTarget;
        plateEngine.reset();
        plateRunning = plateSelected();
        tankRunning = ! plateRunning;
        plateQuiet = tankQuiet = 0;
        inputFade = 0.0f;     // fades in, unless the next block is silent
        quietSamples = 0;
        asleep = true;
    }

    /** Processes in place. left and right are the output; with monoInput, the input is in left only. */
    void process (float* left, float* right, bool monoInput, int numSamples) noexcept
    {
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
        float tankPeak = 0.0f, platePeak = 0.0f, inputPeak = 0.0f;

        // Switched to an engine that had stopped: its tail was cleared when it stopped
        if (plateSelected() && ! plateRunning)
        {
            plateEngine.settle();
            plateRunning = true;
        }
        if (! plateSelected())
            tankRunning = true;
        if (plateRunning)
        {
            plateEngine.updateDecay (numSamples);
            plateEngine.setHolding (controls.freeze && plateSelected() && same (plateInjection, 0.0f));
        }

        for (int n = 0; n < numSamples; ++n)
        {
            smoothControls();

            // A NaN or infinity let in would stay in the tank (and the plate's modes) for good
            const float inL = std::isfinite (left[n]) ? left[n] : 0.0f;
            const float inR = monoInput ? inL : (std::isfinite (right[n]) ? right[n] : 0.0f);
            inputPeak = std::max (inputPeak, std::max (std::abs (inL), std::abs (inR)));

            // Into the reverb, fading in after a reset (the dry is left alone)
            if (inputFade < 1.0f)
                inputFade = std::min (1.0f, inputFade + inputStep);

            // Input: pre-delay, low and high cut, then diffusion on each side
            float diffused[2] {}, plateIn[2] {};
            for (size_t s = 0; s < 2; ++s)
            {
                const float x = inputFade * (s == 0 ? inL : inR);
                const float delayed = preDelay[s].read (preDelaySamples + 2.0f);     // 2 samples more, for the cubic
                if (plateRunning)     // earlier by the plate's own delay, so the two start together
                    plateIn[s] = preDelay[s].read (std::max (0.0f, preDelaySamples - plateDelay) + 2.0f);
                preDelay[s].write (x);

                if (! tankRunning)
                    continue;

                float low, high, unused;
                lowCut[s].process (delayed, unused, high);
                highCut[s].process (high, low, unused);

                float y = low;
                if (vintageRunning)
                    y = inputConverter (s, y);
                for (size_t i = 0; i < 4; ++i)
                    y = diffusers[s][i].process (y, diffusionLengths[s][i], diffusion * (float) Lengths::inputGain[i]);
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
                    const float modulated = lengthsAp1[i] + modulationSamples * lfoSin[i];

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

            // Plate: one driver from the sum of the sides, through its own low and high cut
            if (plateRunning)
            {
                float low, high, unused, plateL, plateR;
                plateLowCut.process (0.5f * (plateIn[0] + plateIn[1]), unused, high);
                plateHighCut.process (high, low, unused);
                plateEngine.process (plateInjection * low, plateL, plateR);
                platePeak = std::max (platePeak, std::max (std::abs (plateL), std::abs (plateR)));
                wetL += plateL;
                wetR += plateR;
            }

            // Width and mix
            const float mid = 0.5f * (wetL + wetR), side = 0.5f * width * (wetL - wetR);
            const float outL = (mid + side) * wetGain, outR = (mid - side) * wetGain;

            left[n] = dryGain * inL + outL;
            right[n] = dryGain * inR + outR;
        }

        // The engine switched away from stops once its tail has died away
        const int stopAfter = (int) (0.5 * sampleRate);
        if (plateRunning && ! plateSelected())
        {
            plateQuiet = platePeak < silence ? plateQuiet + numSamples : 0;
            if (plateQuiet > stopAfter)
            {
                plateEngine.reset();
                plateLowCut.clear();
                plateHighCut.clear();
                plateRunning = false;
                plateQuiet = 0;
            }
        }
        if (tankRunning && plateSelected())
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
        const float wetPeak = std::max (tankPeak, platePeak);
        const bool quiet = wetPeak < silence && inputPeak < silence && ! controls.freeze;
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

    struct Gains { std::array<float, lanes> low {}, mid {}, high {}; };

    float scaleTarget() const noexcept         { return (float) sizeScale (controls.size); }
    float preDelayTarget() const noexcept
    {
        // Whole samples, so the settled read is exact
        return (float) std::round (std::clamp (controls.preDelayMs, 0.0, maxPreDelayMs) * 0.001 * sampleRate);
    }

    void updateTargets() noexcept
    {
        // With Plate chosen, the tank takes no input and rings out at the controls' rates (not
        // frozen), as the Character it was
        if (! plateSelected())
            tankCharacter = std::clamp (controls.character, (int) modern, (int) loFi);
        tankFrozen = controls.freeze && ! plateSelected();

        const double x = sizeScale (controls.size);
        const double rt = std::clamp (controls.decaySeconds, 0.05, 100.0);
        for (size_t i = 0; i < lanes; ++i)
        {
            const double seconds = laneSeconds (i, x);
            gainTargets.mid[i]  = tankFrozen ? 1.0f : (float) decayGain (seconds, rt);
            gainTargets.low[i]  = tankFrozen ? 1.0f : (float) decayGain (seconds, rt * std::clamp (controls.lowDecay, 0.05, 2.0));
            gainTargets.high[i] = tankFrozen ? 1.0f : (float) decayGain (seconds, rt * std::clamp (controls.highDecay, 0.05, 2.0));
        }

        injectionTarget = controls.freeze || plateSelected() ? 0.0f : 0.6f;
        plateInjectionTarget = plateSelected() && ! controls.freeze ? 1.0f : 0.0f;
        plateEngine.setDecay (rt, controls.lowDecay, controls.highDecay, controls.freeze && plateSelected());
        const double m = std::clamp (controls.mix, 0.0, 1.0);
        dryTarget = (float) std::cos (0.5 * pi * m);
        wetTarget = (float) std::sin (0.5 * pi * m);
        widthTarget = (float) std::clamp (controls.width, 0.0, 1.0);
        characterAmountTarget = tankCharacter == modern ? 0.0f : 1.0f;
        loFiAmountTarget = tankCharacter == loFi ? 1.0f : 0.0f;
        if (tankCharacter != modern)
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
                                           : (float) (std::clamp (controls.modulation, 0.0, 1.0) * maxModulationMs * 0.001 * sampleRate);

        // Cut filters change per block; the SVF takes coefficient changes smoothly
        const double highCutHz = std::max (controls.highCutHz, controls.lowCutHz);
        for (size_t s = 0; s < 2; ++s)
        {
            lowCut[s].setCutoff (controls.lowCutHz, sampleRate);
            highCut[s].setCutoff (highCutHz, sampleRate);
        }
        plateLowCut.setCutoff (controls.lowCutHz, sampleRate);
        plateHighCut.setCutoff (highCutHz, sampleRate);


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
        glide (plateInjection, plateInjectionTarget);
        glide (modulationSamples, modulationTarget);
        glide (dryGain, dryTarget);
        glide (wetGain, wetTarget);
        glide (width, widthTarget);
        updateCharacter();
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
        diffusion = vintageRunning ? 1.0f - characterAmount * (1.0f - (float) vintageDiffusion) : 1.0f;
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

    bool plateSelected() const noexcept    { return controls.character == plate; }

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
        plateEngine.settle();     // at the Decay set while asleep, rather than gliding to it
        scale = scaleTarget();
        preDelaySamples = preDelayTarget();
        stretchLengths();
        gains = gainTargets;
        injection = injectionTarget;
        plateInjection = plateInjectionTarget;
        modulationSamples = modulationTarget;
        dryGain = dryTarget;
        wetGain = wetTarget;
        width = widthTarget;
        characterAmount = characterAmountTarget;
        loFiAmount = loFiAmountTarget;
        vintageRunning = characterAmountTarget > 0.0f;
        diffusion = vintageRunning ? (float) vintageDiffusion : 1.0f;
        // Asleep, both engines are clear: only the chosen one starts again
        plateRunning = plateSelected();
        tankRunning = ! plateRunning;
        inputFade = 1.0f;     // silence in: nothing to fade in
        asleep = true;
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
    float width = 1.0f, widthTarget = 1.0f, modulationSamples = 0.0f, modulationTarget = 0.0f, maxModulation = 0.0f;
    float smoothing = 0.0f, gainSmoothing = 0.0f;
    float inputFade = 1.0f, inputStep = 0.0f;
    int quietSamples = 0;
    bool asleep = true;

    Plate plateEngine;
    Svf plateLowCut, plateHighCut;
    float plateDelay = 0.0f, plateInjection = 0.0f, plateInjectionTarget = 0.0f;
    int tankCharacter = modern, plateQuiet = 0, tankQuiet = 0;
    bool tankFrozen = false, plateRunning = false, tankRunning = true;
};
} // namespace ReverbDsp
