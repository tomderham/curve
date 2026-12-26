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

// The IR Capture's measurement, with no JUCE, so the tests build it on its own.
//
// An exponential sweep is played through a chain, and what comes back is divided by it, which
// leaves the chain's impulse response (Farina, "Simultaneous measurement of impulse response and
// distortion with a swept-sine technique", AES 108, 2000). What distortion adds lands ahead of the
// response, so it's kept out of it and can be measured. An impulse response can only hold what's
// linear and doesn't change, so the chain is also played again, later and quieter, to see whether
// it is, and the level it's most linear at is used. Last, it's played upside down: half the difference
// leaves out the 2nd harmonic and the other even ones, with the slow shift they give what they come
// from, which dividing by a sweep with nothing that low in it would make far too much of.

#include <vecLib/vDSP.h>   // just vDSP, as in ConvolutionDsp.h
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <vector>

namespace IRCaptureDsp
{
constexpr double pi = 3.14159265358979323846;
constexpr double audibleHz = 20.0;              // what's lower isn't compared
constexpr double sweepSeconds = 10.0, lowestHz = 10.0;
constexpr double longestSeconds = 30.0;         // as the IR Loader plays
constexpr double shortestTail = 1.0;            // listened for after the sweep
constexpr double loudestDb = -18.0, levelStepDb = 12.0;
constexpr int numLevels = 5;

// Below these it's as good as linear, and nothing is said
constexpr double distortsAboveDb = -40.0, changesAboveDb = -40.0;

inline double toDb (double power) noexcept   { return power > 1.0e-30 ? 10.0 * std::log10 (power) : -300.0; }
inline double toGain (double db) noexcept    { return std::pow (10.0, db / 20.0); }

//==============================================================================
/** The sweep, from lowestHz to half the sample rate, at full scale, and dividing by it. */
class Sweep
{
public:
    explicit Sweep (double sampleRate)
        : rate (sampleRate), samples ((size_t) std::llround (sweepSeconds * sampleRate)),
          growth (sweepSeconds / std::log (0.5 * sampleRate / lowestHz))
    {
        for (size_t n = 0; n < samples.size(); ++n)
            samples[n] = (float) std::sin (2.0 * pi * lowestHz * growth * (std::exp ((double) n / rate / growth) - 1.0));

        // Eased in, over half of its first cycle
        const auto fade = (size_t) (0.05 * rate);
        for (size_t n = 0; n < fade; ++n)
            samples[n] *= (float) (0.5 - 0.5 * std::cos (pi * (double) n / (double) fade));
    }

    const std::vector<float>& get() const noexcept { return samples; }

    /** How long before the response the sweep's harmonic lands, in seconds. */
    double harmonicLead (double harmonic) const noexcept { return growth * std::log (harmonic); }

    /** The response of what played the sweep at a gain and gave this back. Its end is what lands
        ahead of time 0: as from a circle, twice as long as the sweep or longer. Then the same with only
        what's audible, for comparing. */
    std::array<std::vector<double>, 2> divide (const std::vector<float>& recorded, double gain)
    {
        int log2n = 1;
        while (((size_t) 1 << log2n) < std::max (recorded.size(), samples.size() * 2))
            ++log2n;
        prepare (log2n);

        auto y = transform (recorded);
        double loudest = 0.0;
        for (size_t k = 1; k < half; ++k)
            loudest = std::max (loudest, re[k] * re[k] + im[k] * im[k]);
        const double least = 1.0e-9 * loudest;   // so it doesn't blow up what the sweep has nothing of

        y.re[0] *= re[0] / (re[0] * re[0] + least);      // DC
        y.im[0] *= im[0] / (im[0] * im[0] + least);      // half the sample rate
        for (size_t k = 1; k < half; ++k)
        {
            const double scale = 1.0 / (re[k] * re[k] + im[k] * im[k] + least);
            const double r = (y.re[k] * re[k] + y.im[k] * im[k]) * scale;
            const double i = (y.im[k] * re[k] - y.re[k] * im[k]) * scale;
            y.re[k] = r;
            y.im[k] = i;
        }

        auto audible = y;
        audible.re[0] = 0.0;
        const double binHz = rate / (double) (half * 2);
        for (size_t k = 1; k < half && (double) k * binHz < audibleHz; ++k)
        {
            const double g = 0.5 - 0.5 * std::cos (pi * std::max (0.0, 2.0 * (double) k * binHz / audibleHz - 1.0));
            audible.re[k] *= g;
            audible.im[k] *= g;
        }
        return { inverse (y, gain), inverse (audible, gain) };
    }

private:
    struct Spectrum { std::vector<double> re, im; };

    void prepare (int log2n)
    {
        if (log2n == preparedLog2)
            return;
        preparedLog2 = log2n;
        half = (size_t) 1 << (log2n - 1);
        setup.reset (vDSP_create_fftsetupD ((vDSP_Length) log2n, kFFTRadix2));
        auto s = transform (samples);
        re = std::move (s.re);
        im = std::move (s.im);
    }

    Spectrum transform (const std::vector<float>& in) const
    {
        Spectrum s { std::vector<double> (half), std::vector<double> (half) };
        for (size_t n = 0; n < in.size(); ++n)
            (n % 2 == 0 ? s.re : s.im)[n / 2] = in[n];
        DSPDoubleSplitComplex z { s.re.data(), s.im.data() };
        vDSP_fft_zripD (setup.get(), &z, 1, (vDSP_Length) preparedLog2, kFFTDirection_Forward);
        return s;
    }

    std::vector<double> inverse (Spectrum& s, double gain) const
    {
        std::vector<double> result (half * 2);
        DSPDoubleSplitComplex z { s.re.data(), s.im.data() };
        vDSP_fft_zripD (setup.get(), &z, 1, (vDSP_Length) preparedLog2, kFFTDirection_Inverse);
        vDSP_ztocD (&z, 1, reinterpret_cast<DSPDoubleComplex*> (result.data()), 2, (vDSP_Length) half);
        const double scale = 1.0 / ((double) result.size() * gain);
        for (auto& v : result)
            v *= scale;
        return result;
    }

    double rate;
    std::vector<float> samples;
    double growth;
    int preparedLog2 = 0;
    size_t half = 0;
    std::vector<double> re, im;
    std::unique_ptr<OpaqueFFTSetupD, void (*) (FFTSetupD)> setup { nullptr, vDSP_destroy_fftsetupD };
};

//==============================================================================
/** What's measured: something with two inputs and two outputs, run as fast as it goes. */
struct Chain
{
    virtual ~Chain() = default;

    /** From a fresh start, then with this much silence. */
    virtual void restart (double silenceSeconds) = 0;

    /** In place, up to blockSize samples. */
    virtual void process (float* const* twoChannels, int numSamples) = 0;

    virtual bool shouldStop() const           { return false; }
    virtual void setProgress (double)         {}
};

enum class Mode
{
    mono,           // both inputs are given the sweep, and the left output is kept
    monoToStereo,   // both inputs are given the sweep, and both outputs are kept
    stereo          // each input is given the sweep in turn
};

struct Result
{
    enum class Status { ok, stopped, silent, broken };   // broken: it gave back something that isn't a number
    Status status = Status::stopped;

    // 1 channel; 2, left and right; or 4: left to left, left to right, right to left, right to right
    std::vector<std::vector<float>> ir;

    double levelDb = 0.0;               // the sweep's
    double distortionDb = -300.0;       // against the response
    double levelChangeDb = -300.0;      // how different it is 12 dB quieter
    double loudDistortionDb = -300.0, loudLevelChangeDb = -300.0;   // the same at loudestDb
    double timeChangeDb = -300.0;       // and played later, at the sweep's level
    double earlySeconds = 0.0;          // how long it starts before the latency it reports is up
    bool cut = false;                   // it was still ringing after longestSeconds

    bool changesOverTime() const noexcept    { return timeChangeDb > changesAboveDb; }
    bool distorts() const noexcept           { return ! changesOverTime() && distortionDb > distortsAboveDb; }
    bool isQuieterOnly() const noexcept      { return levelDb < loudestDb && std::max (loudDistortionDb, loudLevelChangeDb) > distortsAboveDb; }
    bool changesWithLevel() const noexcept   { return ! changesOverTime() && ! distorts() && levelChangeDb > changesAboveDb; }
};

//==============================================================================
/** Measures a chain that reports this much latency, which is left off the response unless there's
    sound in it (as a linear-phase EQ has ahead of its peak). */
class Measurement
{
public:
    Measurement (Chain& c, double sampleRate, int latencySamples, int maxBlockSize)
        : chain (c), rate (sampleRate), latency ((size_t) std::max (0, latencySamples)),
          blockSize (std::max (1, maxBlockSize)), sweep (sampleRate) {}

    Result run (Mode mode)
    {
        Result result;
        const bool stereo = mode == Mode::stereo;
        numOutputs = mode == Mode::mono ? 1 : 2;
        const auto first = stereo ? Inputs::left : Inputs::both;
        expectedPasses = stereo ? 6 : 4;

        // Twice as loud as it goes, the second time from another moment, then 12 dB quieter, and
        // quieter again while that still makes a difference
        double level = loudestDb;
        auto current = play (first, level, 0.1);
        if (! check (current, result))
            return result;
        {
            const auto later = play (first, level, 0.473);
            if (! check (later, result))
                return result;
            result.timeChangeDb = difference (current, later);
        }

        Pass best;
        double bestScore = std::numeric_limits<double>::max();
        for (int step = 1; step < numLevels; ++step)
        {
            auto quieter = play (first, level - levelStepDb, 0.1);
            if (! check (quieter, result, true))
                return result;

            const double change = difference (current, quieter), distortion = harmonics (current);
            const double score = std::max (change, distortion), passed = current.passed;
            if (step == 1)
            {
                result.loudDistortionDb = distortion;
                result.loudLevelChangeDb = change;
            }
            if (score < bestScore)
            {
                bestScore = score;
                result.levelDb = level;
                result.levelChangeDb = change;
                result.distortionDb = distortion;
                best = std::move (current);
            }
            // As good as linear, or changing as much by itself, which no level will help. Or it
            // passes less of what's quieter, as a gate does: closed, it's linear, but not what's wanted
            if (bestScore < goodEnoughDb || change < result.timeChangeDb + 6.0 || quieter.passed < 0.25 * passed)
                break;

            current = std::move (quieter);
            level -= levelStepDb;
            if (step + 1 < numLevels)
                ++expectedPasses;
        }

        // One that distorts can start each time a little differently, where it's loud. At the level
        // that's used, then
        if (result.changesOverTime() && result.levelDb < loudestDb)
        {
            ++expectedPasses;
            const auto later = play (first, result.levelDb, 0.473);
            if (! check (later, result))
                return result;
            result.timeChangeDb = difference (best, later);
        }

        std::vector<Pass> kept;
        kept.push_back (std::move (best));
        if (stereo)
        {
            kept.push_back (play (Inputs::right, result.levelDb, 0.1));
            // Silent is fine: it's not connected on that side, say
            if (! check (kept.back(), result, true))
                return result;
        }

        // One that changes would be a mix of two moments
        if (! result.changesOverTime())
            for (size_t i = 0; i < kept.size(); ++i)
                if (! kept[i].silent)
                {
                    const auto inverted = play (i == 0 ? first : Inputs::right, result.levelDb, 0.1, true);
                    if (! check (inverted, result, true))
                        return result;
                    kept[i] = withoutEvenHarmonics (kept[i], inverted);
                }

        for (const auto& p : kept)
            result.cut = result.cut || p.cut;
        finish (kept, result);
        result.status = Result::Status::ok;
        return result;
    }

private:
    enum class Inputs { left, right, both };
    static constexpr double goodEnoughDb = -60.0;

    struct Pass
    {
        std::array<std::vector<float>, 2> recorded;
        std::array<std::vector<double>, 2> response, audible;   // the second for comparing
        size_t length = 0;      // from time 0, to where the harmonics are
        size_t heard = 0;       // to where only its noise is left
        double passed = 0.0;    // the power of what came back, against the sweep's
        double gain = 1.0;
        bool cut = false, noisy = false, silent = true, broken = false, stopped = false;
    };

    Pass play (Inputs inputs, double levelDb, double silenceSeconds, bool inverted = false)
    {
        Pass pass;
        const auto& signal = sweep.get();
        const double gain = inverted ? -toGain (levelDb) : toGain (levelDb);
        const auto longest = signal.size() + (size_t) (longestSeconds * rate) + latency;
        const auto window = (size_t) (0.5 * rate);

        chain.restart (silenceSeconds);

        std::array<std::vector<float>, 2> block;
        auto& recorded = pass.recorded;
        for (auto& r : recorded)
            r.reserve (signal.size() + (size_t) (3.0 * rate));
        for (auto& b : block)
            b.resize ((size_t) blockSize);

        double loudest = 0.0, sum = 0.0;                // the mean square of each half second
        double total = 0.0;
        std::vector<double> tail;
        size_t inWindow = 0;

        while (recorded[0].size() < longest)
        {
            if (chain.shouldStop())
            {
                pass.stopped = true;
                return pass;
            }

            const auto at = recorded[0].size();
            const auto count = std::min ((size_t) blockSize, longest - at);
            for (size_t ch = 0; ch < 2; ++ch)
            {
                const bool plays = inputs == Inputs::both || (inputs == Inputs::left) == (ch == 0);
                for (size_t n = 0; n < count; ++n)
                    block[ch][n] = plays && at + n < signal.size() ? (float) (gain * signal[at + n]) : 0.0f;
            }

            float* pointers[] = { block[0].data(), block[1].data() };
            chain.process (pointers, (int) count);

            for (size_t n = 0; n < count; ++n)
            {
                for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
                {
                    const double v = block[ch][n];
                    if (! std::isfinite (v))
                    {
                        pass.broken = true;
                        return pass;
                    }
                    sum += v * v;
                    total += v * v;
                }
                if (++inWindow == window)
                {
                    sum /= (double) window;
                    loudest = std::max (loudest, sum);
                    if (at + n >= signal.size() + latency)
                        tail.push_back (sum);
                    sum = 0.0;
                    inWindow = 0;
                }
            }
            for (size_t ch = 0; ch < 2; ++ch)
                recorded[ch].insert (recorded[ch].end(), block[ch].begin(), block[ch].begin() + (std::ptrdiff_t) count);

            chain.setProgress (std::min (1.0, ((double) passesDone + std::min (1.0, (double) at / ((double) signal.size() * 1.2))) / expectedPasses));

            // Over once it's died away, or only its own noise is left, which doesn't
            if ((double) tail.size() * 0.5 >= shortestTail && inWindow < count)
            {
                const auto size = tail.size();
                const double last = tail.back();
                const bool isGone = last <= loudest * 1.0e-10;
                pass.noisy = ! isGone && size >= 5 && last < loudest * 1.0e-5
                                  && std::abs (toDb (last) - toDb (tail[size - 3])) < 0.5
                                  && std::abs (toDb (last) - toDb (tail[size - 5])) < 0.5;
                if (isGone || pass.noisy)
                    break;
            }
        }

        ++passesDone;
        pass.cut = recorded[0].size() >= longest;
        pass.silent = loudest < 1.0e-18;
        pass.passed = total / (gain * gain);
        pass.gain = gain;
        analyze (pass);
        return pass;
    }

    void analyze (Pass& pass)
    {
        const auto length = pass.recorded[0].size();
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
        {
            auto both = sweep.divide (pass.recorded[ch], pass.gain);
            pass.response[ch] = std::move (both[0]);
            pass.audible[ch] = std::move (both[1]);
        }

        // Lows are known for longer than was listened for after the sweep, as it had them first
        pass.length = std::min (length, pass.response[0].size() - (size_t) (sweep.harmonicLead (11.0) * rate));
        pass.heard = pass.noisy ? untilNoise (pass, length - sweep.get().size()) : pass.length;
    }

    /** Half the difference of a pass and the same upside down. */
    Pass withoutEvenHarmonics (const Pass& a, const Pass& inverted)
    {
        auto pass = a;
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
        {
            auto& to = pass.recorded[ch];
            const auto& from = inverted.recorded[ch];
            to.resize (std::max (to.size(), from.size()), 0.0f);
            for (size_t n = 0; n < to.size(); ++n)
                to[n] = 0.5f * (to[n] - (n < from.size() ? from[n] : 0.0f));
        }
        pass.recorded[1].resize (pass.recorded[0].size(), 0.0f);
        pass.noisy = a.noisy || inverted.noisy;
        pass.cut = a.cut || inverted.cut;
        analyze (pass);
        return pass;
    }

    static bool check (const Pass& pass, Result& result, bool canBeSilent = false)
    {
        result.status = pass.stopped ? Result::Status::stopped
                      : pass.broken  ? Result::Status::broken
                      : pass.silent && ! canBeSilent ? Result::Status::silent
                                     : Result::Status::ok;
        return result.status == Result::Status::ok;
    }

    /** How far a noisy response goes before there's only the noise. Most of the noise, its highs,
        ends as much after time 0 as was listened to after the sweep, so it's measured before then. */
    size_t untilNoise (const Pass& p, size_t listened) const
    {
        const auto step = (size_t) (0.02 * rate);
        std::vector<double> power (p.length / step, 0.0);
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
            for (size_t n = 0; n < power.size() * step; ++n)
                power[n / step] += p.response[ch][n] * p.response[ch][n];

        const auto to = std::min (power.size(), listened / step), from = to * 6 / 10;
        double noise = 0.0;
        for (size_t k = from; k < to; ++k)
            noise += power[k] / (double) (to - from);

        size_t last = power.size();
        while (last > 1 && power[last - 1] <= 2.0 * noise)
            --last;
        return std::min (p.length, (last + 1) * step);
    }

    double energy (const Pass& p) const
    {
        double sum = 0.0;
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
            for (size_t n = 0; n < p.heard; ++n)
                sum += p.audible[ch][n] * p.audible[ch][n];
        return sum;
    }

    /** How far apart two responses are, against the stronger. */
    double difference (const Pass& a, const Pass& b) const
    {
        double sum = 0.0;
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
            for (size_t n = 0; n < std::min (std::max (a.heard, b.heard), std::min (a.length, b.length)); ++n)
            {
                const double d = a.audible[ch][n] - b.audible[ch][n];
                sum += d * d;
            }
        return toDb (sum / std::max (1.0e-30, std::max (energy (a), energy (b))));
    }

    /** What's where the 2nd to the 10th harmonics land, against the response. */
    double harmonics (const Pass& p) const
    {
        double sum = 0.0;
        const auto size = p.audible[0].size();
        const auto late = (size_t) std::max (0.0, 0.6 * sweep.harmonicLead (2.0) * rate - (double) latency);
        const auto early = std::min (size - p.length, (size_t) (sweep.harmonicLead (10.5) * rate));
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
            for (size_t n = late; n < early; ++n)
                sum += p.audible[ch][size - 1 - n] * p.audible[ch][size - 1 - n];
        return toDb (sum / std::max (1.0e-30, energy (p)));
    }

    /** The passes' responses as one IR's channels, without what's silent at either end. */
    void finish (std::vector<Pass>& passes, Result& result) const
    {
        std::vector<const std::vector<double>*> channels;
        size_t length = 0;
        for (const auto& p : passes)
            length = std::max (length, p.heard);
        for (auto& p : passes)
        {
            // One heard for less long is silent from there
            for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
            {
                p.response[ch].resize (p.heard);
                p.response[ch].resize (length, 0.0);
            }
            for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
                channels.push_back (&p.response[ch]);
        }

        // Nothing crosses over: just left and right
        if (channels.size() == 4)
        {
            const auto power = [&] (size_t c) { double s = 0.0; for (size_t n = 0; n < length; ++n) s += (*channels[c])[n] * (*channels[c])[n]; return s; };
            if (power (1) + power (2) < 1.0e-8 * (power (0) + power (3)))
                channels = { channels[0], channels[3] };
        }

        std::vector<double> power (length, 0.0);
        double total = 0.0;
        for (const auto* c : channels)
            for (size_t n = 0; n < length; ++n)
                power[n] += (*c)[n] * (*c)[n];
        for (double p : power)
            total += p;

        size_t start = 0, end = length;
        for (double sum = 0.0; start < std::min (latency, length - 1); ++start)
            if ((sum += power[start]) > 1.0e-8 * total)
                break;
        for (double sum = 0.0; end > start + 1; --end)
            if ((sum += power[end - 1]) > 1.0e-8 * total)
                break;
        result.earlySeconds = (double) (latency - std::min (latency, start)) / rate;

        // Eased out past there
        const auto fade = std::min (length - end, (size_t) (0.02 * rate));
        const auto kept = std::min (end + fade - start, (size_t) (longestSeconds * rate));
        for (const auto* c : channels)
        {
            std::vector<float> out (kept);
            for (size_t n = 0; n < kept; ++n)
            {
                const auto at = start + n;
                const double g = at < end ? 1.0 : 0.5 + 0.5 * std::cos (pi * (double) (at + 1 - end) / (double) (fade + 1));
                out[n] = (float) (g * (*c)[at]);
            }
            result.ir.push_back (std::move (out));
        }
    }

    Chain& chain;
    double rate;
    size_t latency;
    int blockSize, numOutputs = 2, passesDone = 0, expectedPasses = 3;
    Sweep sweep;
};
}
