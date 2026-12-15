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

   Uses Signalsmith Stretch, Copyright (c) 2022 Geraint Luff / Signalsmith
   Audio Ltd., and Signalsmith Linear, Copyright (c) 2025 Signalsmith Audio,
   both MIT: see third_party/signalsmith-stretch/LICENSE.txt and
   third_party/signalsmith-stretch/signalsmith-linear/LICENSE.txt.
==============================================================================
*/

#pragma once

#include "PitchDsp.h"

#if defined(__clang__)
 #pragma clang diagnostic push
 #pragma clang diagnostic ignored "-Wshadow"
 #pragma clang diagnostic ignored "-Wsign-conversion"
 #pragma clang diagnostic ignored "-Wconversion"
 #pragma clang diagnostic ignored "-Wfloat-conversion"
 #pragma clang diagnostic ignored "-Wimplicit-float-conversion"
 #pragma clang diagnostic ignored "-Wshorten-64-to-32"
 #pragma clang diagnostic ignored "-Wunused-parameter"
 #pragma clang diagnostic ignored "-Wextra-semi"
 #pragma clang diagnostic ignored "-Wdeprecated-copy"
 #pragma clang diagnostic ignored "-Wdeprecated-copy-with-user-provided-copy"
 #pragma clang diagnostic ignored "-Wfloat-equal"
#endif
#include "../../third_party/signalsmith-stretch/signalsmith-stretch.h"
#if defined(__clang__)
 #pragma clang diagnostic pop
#endif

namespace PitchDsp
{
/**
    Shift's High quality: Signalsmith Stretch (a phase vocoder with phase locking and a tonality limit), MIT
    licence, vendored in third_party/signalsmith-stretch.

    - Its process() takes separate input and output memory: it doesn't work in place, so this keeps its own
      output buffers, sized in prepare(), and copies back. Nothing is allocated while processing.
    - The work is spread across blocks (splitComputation), at the cost of one more interval of latency, so a
      block that computes a spectrum doesn't spike.
    - At exactly no shift the output is the input delayed by the same latency, bit-exact, crossfaded over
      20 ms to and from the shifter.
*/
struct HighConfig
{
    // Longer than the library's default (120 ms, 30 ms): with 120 ms, the harmonics of a bass's low E (41 Hz) are
    // only 5 bins apart, their peaks blur together and the shifted notes land up to 17 cents off; with 160 ms
    // they're within 0.05 cents. Costs latency (about 200 ms in all) and some smearing of transients
    double blockMs = 160.0, intervalMs = 40.0;
    bool splitComputation = true;
    double tonalityLimitHz = 8000.0;
};

class HighShifter
{
public:
    using Config = HighConfig;

    void prepare (double newRate, int newChannels, int newMaxBlock) { prepare (newRate, newChannels, newMaxBlock, Config {}); }

    void prepare (double newRate, int newChannels, int newMaxBlock, const Config& newConfig)
    {
        rate = newRate;
        channels = std::max (1, newChannels);
        maxBlock = std::max (1, newMaxBlock);
        config = newConfig;

        stretch.configure (channels, (int) std::lround (config.blockMs * 0.001 * rate),
                           (int) std::lround (config.intervalMs * 0.001 * rate), config.splitComputation);
        latency = stretch.inputLatency() + stretch.outputLatency();

        shifted.assign ((size_t) channels, std::vector<float> ((size_t) maxBlock, 0.0f));
        input.assign ((size_t) channels, std::vector<float> ((size_t) maxBlock, 0.0f));
        delaySize = nextPowerOfTwo (latency + maxBlock + 1);
        delay.assign ((size_t) channels, std::vector<float> ((size_t) delaySize, 0.0f));
        reset();
    }

    void reset()
    {
        stretch.reset();
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        written = 0;
        semitones = targetSemitones;
        shifterGain = targetSemitones == 0.0 ? 0.0 : 1.0;
        applyTranspose();
    }

    int latencySamples() const noexcept { return latency; }

    void setSemitones (double s) noexcept { targetSemitones = s; }

    void process (const float* const* in, float* const* out, int numChannels, int numSamples)
    {
        numChannels = std::min (numChannels, channels);
        for (int offset = 0; offset < numSamples; offset += maxBlock)
            processBlock (in, out, numChannels, offset, std::min (maxBlock, numSamples - offset));
    }

private:
    double rate = 48000.0;
    int channels = 1, maxBlock = 512, latency = 0;
    Config config;
    signalsmith::stretch::SignalsmithStretch<float> stretch { 1234 };
    std::vector<std::vector<float>> shifted, input, delay;
    int delaySize = 0;
    int64_t written = 0;
    double semitones = 0.0, targetSemitones = 0.0, shifterGain = 0.0;

    void applyTranspose() noexcept
    {
        stretch.setTransposeSemitones ((float) semitones, (float) (config.tonalityLimitHz / rate));
    }

    void processBlock (const float* const* in, float* const* out, int numChannels, int offset, int n)
    {
        // Follow the target with about 30 ms smoothing, block by block, landing exactly
        if (std::abs (semitones - targetSemitones) > 0.0)
        {
            const double k = 1.0 - std::exp (-n / (0.03 * rate));
            semitones += (targetSemitones - semitones) * k;
            if (std::abs (targetSemitones - semitones) < 0.001)
                semitones = targetSemitones;
            applyTranspose();
        }

        // Copied first: the output may be the same memory as the input
        const int dmask = delaySize - 1;
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float x = c < numChannels ? in[c][offset + i] : 0.0f;
                input[(size_t) c][(size_t) i] = x;
                delay[(size_t) c][(size_t) ((written + i) & dmask)] = x;
            }

        std::array<const float*, 16> inPointers {};
        std::array<float*, 16> outPointers {};
        for (int c = 0; c < std::min (channels, 16); ++c)
        {
            inPointers[(size_t) c] = input[(size_t) c].data();
            outPointers[(size_t) c] = shifted[(size_t) c].data();
        }
        stretch.process (inPointers.data(), n, outPointers.data(), n);

        const bool toShifter = targetSemitones != 0.0 || semitones != 0.0;
        const double step = 1.0 / (0.02 * rate);
        for (int i = 0; i < n; ++i)
        {
            shifterGain = toShifter ? std::min (1.0, shifterGain + step) : std::max (0.0, shifterGain - step);
            const int64_t read = written + i - latency;
            for (int c = 0; c < numChannels; ++c)
            {
                const float d = delay[(size_t) c][(size_t) (read & dmask)];
                out[c][offset + i] = shifterGain == 0.0 ? d
                                   : (float) (shifterGain * shifted[(size_t) c][(size_t) i] + (1.0 - shifterGain) * d);
            }
        }
        written += n;
    }
};

//==============================================================================
/** The Shift model: Semitones + Cents through Live (the low-delay spectral shifter, 5, 10 or 20 ms) or High
    (Signalsmith Stretch, about 200 ms). */
class Shift
{
public:
    enum class Quality { live, high };
    using Delay = LowDelayShifter::Delay;

    void prepare (double rate, int channels, int maxBlock)
    {
        liveShort.prepare (rate, channels, Delay::short5);
        liveLong.prepare (rate, channels, Delay::long10);
        liveBass.prepare (rate, channels, Delay::long20);
        high.prepare (rate, channels, maxBlock);
    }

    void reset()
    {
        liveShort.reset();
        liveLong.reset();
        liveBass.reset();
        high.reset();
    }

    void setQuality (Quality q) noexcept
    {
        if (q != quality)
        {
            quality = q;
            reset();
        }
    }

    void setDelay (Delay d) noexcept
    {
        if (d != delay)
        {
            delay = d;
            reset();
        }
    }

    void setShift (double semitones, double cents) noexcept
    {
        const double total = semitones + cents / 100.0;
        const double ratio = total == 0.0 ? 1.0 : semitonesToRatio (total);
        liveShort.setRatio (ratio);
        liveLong.setRatio (ratio);
        liveBass.setRatio (ratio);
        high.setSemitones (total);
    }

    int latencySamples() const noexcept { return latencySamples (quality, delay); }

    int latencySamples (Quality q, Delay d) const noexcept
    {
        if (q == Quality::high)
            return high.latencySamples();
        return live (d).latencySamples();
    }

    void process (const float* const* in, float* const* out, int numChannels, int numSamples)
    {
        if (quality == Quality::high)
            high.process (in, out, numChannels, numSamples);
        else
            live (delay).process (in, out, numChannels, numSamples);
    }

private:
    Quality quality = Quality::live;
    Delay delay = Delay::long10;
    LowDelayShifter liveShort, liveLong, liveBass;
    HighShifter high;

    LowDelayShifter& live (Delay d) noexcept { return d == Delay::short5 ? liveShort : d == Delay::long10 ? liveLong : liveBass; }
    const LowDelayShifter& live (Delay d) const noexcept { return d == Delay::short5 ? liveShort : d == Delay::long10 ? liveLong : liveBass; }
};

} // namespace PitchDsp
