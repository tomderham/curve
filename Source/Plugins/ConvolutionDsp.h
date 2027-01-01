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

// The IR Loader's processing, and the Matrix Convolver's engine, with no JUCE, so the tests build it on its own.
//
// Engine: convolution with no latency, at a cost that grows with the IR's length but not with how
// small the host's blocks are, and without the audio thread ever doing a long IR's work at once:
//
//   IR [0, 64)        a direct FIR, sample by sample
//   IR [64, 512)      FFT partitions of 64 (7 of them)
//   IR [512, 4096)    FFT partitions of 512 (7)
//   IR [4096, end)    FFT partitions of 4096, as many as the IR needs
//
// Each FFT stage handles the IR from its own block size on, so a block's result is due the moment
// the block is complete (uniformly partitioned overlap-save, with a frequency-domain delay line).
// At each block boundary a stage does one forward FFT per input and one inverse per output, with
// the newest block's partition; the other partitions' multiply-adds, which use only older blocks,
// are spread evenly over the block before. So a 10 s reverb costs a little in every block, rather
// than everything every 4096 samples.
//
// Player: what's around the engine, on the audio thread. Engines are built elsewhere (a loader
// thread) and handed over without locks; changing the IR crossfades from the old engine to the new
// over 50 ms. Pre-delay (crossfaded when it changes), Width, Low Cut and High Cut, Level, the IR's
// own level match (Auto Level), and Mix. Overload, ahead of the IR, is what a speaker pushed hard adds
// (see SpeakerOverloadDsp.h). With no IR, the input passes through.
//
// Also here: building an engine from a file's channels (mono, stereo or true stereo; trimmed to
// Length with a fade), the level match, and the offline resampler that brings an IR to the
// session's sample rate.

#include <vecLib/vDSP.h>   // just vDSP: Accelerate.h brings in CarbonCore, whose global pi clashes

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iterator>
#include <memory>
#include <vector>
#include "SpeakerOverloadDsp.h"

namespace ConvolutionDsp
{

constexpr double pi = 3.14159265358979323846;

//==============================================================================
/** A real FFT of 2^log2n points, through vDSP, in its packed split format: bin 0's real part is
    DC and its imaginary part Nyquist. A forward then inverse transform scales by 4n. */
class Fft
{
public:
    explicit Fft (int log2Size)
        : log2n (log2Size), n (1 << log2Size), setup (vDSP_create_fftsetup ((vDSP_Length) log2Size, kFFTRadix2)) {}
    ~Fft() { if (setup != nullptr) vDSP_destroy_fftsetup (setup); }
    Fft (const Fft&) = delete;
    Fft& operator= (const Fft&) = delete;

    int size() const noexcept { return n; }

    /** n samples in, n/2 packed bins out. */
    void forward (const float* time, float* re, float* im) const noexcept
    {
        DSPSplitComplex z { re, im };
        vDSP_ctoz (reinterpret_cast<const DSPComplex*> (time), 2, &z, 1, (vDSP_Length) (n / 2));
        vDSP_fft_zrip (setup, &z, 1, (vDSP_Length) log2n, kFFTDirection_Forward);
    }

    /** n/2 packed bins in (overwritten), n samples out. */
    void inverse (float* re, float* im, float* time) const noexcept
    {
        DSPSplitComplex z { re, im };
        vDSP_fft_zrip (setup, &z, 1, (vDSP_Length) log2n, kFFTDirection_Inverse);
        vDSP_ztoc (&z, 1, reinterpret_cast<DSPComplex*> (time), 2, (vDSP_Length) (n / 2));
    }

private:
    int log2n, n;
    FFTSetup setup;
};

/** acc += x * h, over `bins` packed bins (bin 0's two halves are real). */
inline void multiplyAdd (const float* xr, const float* xi, const float* hr, const float* hi,
                         float* ar, float* ai, int bins) noexcept
{
    ar[0] += xr[0] * hr[0];
    ai[0] += xi[0] * hi[0];
    DSPSplitComplex x { const_cast<float*> (xr + 1), const_cast<float*> (xi + 1) };
    DSPSplitComplex h { const_cast<float*> (hr + 1), const_cast<float*> (hi + 1) };
    DSPSplitComplex a { ar + 1, ai + 1 };
    vDSP_zvma (&x, 1, &h, 1, &a, 1, &a, 1, (vDSP_Length) (bins - 1));
}

//==============================================================================
/** The IRs from each input to each output: ir[input][output], empty where there's none. */
using Matrix = std::array<std::array<std::vector<float>, 2>, 2>;

/** One IR of a larger matrix: from an input to an output, both from 0. */
struct Path
{
    int in = 0, out = 0;
    std::vector<float> ir;
};

/** Convolves inputs into outputs, with no latency (see the top of this file): one or two into
    two, or any number of each with a list of paths, those to the same output added together.
    Built off the audio thread; process() and reset() don't allocate. */
class Engine
{
public:
    static constexpr int firSize = 64;
    static constexpr int stageSizes[] = { 64, 512, 4096 };
    static constexpr int stageParts[] = { 7, 7, 0 };   // 0: as many as needed

    /** numInputs 1 or 2. With duplicateOutput, only output 0's IRs are used, and output 1 is a
        copy of it. autoGain is the IR's level match, for the Player to use if asked. An engine
        with no IRs at all is "empty": it means no IR, and the Player passes the input through. */
    Engine (const Matrix& ir, int numInputs, bool duplicateOutput, double sampleRateIn, double autoGainIn)
        : Engine (pathsOf (ir, std::clamp (numInputs, 1, 2), duplicateOutput ? 1 : 2),
                  std::clamp (numInputs, 1, 2), duplicateOutput ? 1 : 2, sampleRateIn, duplicateOutput, autoGainIn) {}

    /** Any number of inputs and outputs. One path for each input and output: IRs to be added are
        added first. */
    Engine (const std::vector<Path>& paths, int numInputs, int numOutputs, double sampleRateIn,
            bool duplicateOutput = false, double autoGainIn = 1.0)
        : numIn (std::max (1, numInputs)), numOut (std::max (1, numOutputs)), duplicate (duplicateOutput),
          rate (sampleRateIn), autoGainValue (autoGainIn), history ((size_t) numIn),
          ins ((size_t) numIn), outs ((size_t) (duplicateOutput ? 2 : numOut))
    {
        std::vector<const Path*> used;
        for (const auto& p : paths)
            if (! p.ir.empty() && p.in >= 0 && p.in < numIn && p.out >= 0 && p.out < numOut)
            {
                used.push_back (&p);
                irLength = std::max (irLength, p.ir.size());
            }

        for (auto& h : history)
            h.assign ((size_t) (2 * firSize - 1), 0.0f);
        firScratch.assign ((size_t) firSize, 0.0f);

        for (const auto* p : used)
        {
            // Reversed, for vDSP_conv's correlation
            pairs.push_back ({ p->in, p->out, std::vector<float> ((size_t) firSize, 0.0f) });
            for (size_t m = 0; m < std::min (p->ir.size(), (size_t) firSize); ++m)
                pairs.back().fir[(size_t) firSize - 1 - m] = p->ir[m];
        }

        for (int s = 0; s < 3; ++s)
        {
            const size_t start = (size_t) stageSizes[s];
            if (irLength <= start)
                break;

            // Only the IRs that reach this far
            std::vector<const Path*> longer;
            std::copy_if (used.begin(), used.end(), std::back_inserter (longer), [start] (const Path* p) { return p->ir.size() > start; });

            const size_t end = stageParts[s] > 0 ? std::min (irLength, start + (size_t) stageParts[s] * (size_t) stageSizes[s]) : irLength;
            const int parts = (int) ((end - start + (size_t) stageSizes[s] - 1) / (size_t) stageSizes[s]);
            stages.push_back (std::make_unique<Stage> (stageSizes[s], parts, start, longer, numIn, numOut));
        }
    }

    bool isEmpty() const noexcept         { return pairs.empty(); }
    int numInputs() const noexcept        { return numIn; }
    int numOutputs() const noexcept       { return duplicate ? 2 : numOut; }
    double sampleRate() const noexcept    { return rate; }
    double autoGain() const noexcept      { return autoGainValue; }
    size_t length() const noexcept        { return irLength; }

    /** How many values the IRs' spectra take, which is most of a long engine's memory. */
    size_t spectraSize() const noexcept
    {
        size_t size = 0;
        for (const auto& s : stages)
            size += s->hRe.size() + s->hIm.size();
        return size;
    }

    void reset() noexcept
    {
        for (int i = 0; i < numIn; ++i)
            std::fill (history[(size_t) i].begin(), history[(size_t) i].end(), 0.0f);
        for (auto& s : stages)
            s->reset();
        phase = 0;
    }

    /** Writes numOutputs() outputs, n samples, from numInputs() inputs. Outputs may not be inputs. */
    void process (const float* const* in, float* const* out, int n) noexcept
    {
        if (pairs.empty())
        {
            for (int o = 0; o < numOutputs(); ++o)
                std::fill (out[o], out[o] + n, 0.0f);
            return;
        }

        for (int done = 0; done < n;)
        {
            // Never across a block boundary: every stage's boundaries fall on the FIR's
            const int chunk = std::min (n - done, firSize - phase);
            for (int i = 0; i < numIn; ++i)         ins[(size_t) i] = in[i] + done;
            for (int o = 0; o < numOutputs(); ++o)  outs[(size_t) o] = out[o] + done;

            for (int o = 0; o < numOut; ++o)
                std::fill (outs[(size_t) o], outs[(size_t) o] + chunk, 0.0f);

            // The direct FIR: each input's last 63 samples, then this chunk
            for (int i = 0; i < numIn; ++i)
                std::copy (ins[(size_t) i], ins[(size_t) i] + chunk, history[(size_t) i].data() + firSize - 1);

            for (const auto& p : pairs)
            {
                vDSP_conv (history[(size_t) p.in].data(), 1, p.fir.data(), 1, firScratch.data(), 1,
                           (vDSP_Length) chunk, (vDSP_Length) firSize);
                vDSP_vadd (outs[(size_t) p.out], 1, firScratch.data(), 1, outs[(size_t) p.out], 1, (vDSP_Length) chunk);
            }

            for (int i = 0; i < numIn; ++i)
            {
                auto* h = history[(size_t) i].data();
                std::memmove (h, h + chunk, sizeof (float) * (size_t) (firSize - 1));
            }

            for (auto& s : stages)
                s->process (ins.data(), outs.data(), chunk);

            if (duplicate)
                std::copy (outs[0], outs[0] + chunk, outs[1]);

            phase = (phase + chunk) % firSize;
            done += chunk;
        }
    }

private:
    static std::vector<Path> pathsOf (const Matrix& ir, int inputs, int outputs)
    {
        std::vector<Path> paths;
        for (int i = 0; i < inputs; ++i)
            for (int o = 0; o < outputs; ++o)
                paths.push_back ({ i, o, ir[(size_t) i][(size_t) o] });
        return paths;
    }

    struct Pair
    {
        int in, out;
        std::vector<float> fir;
    };

    /** One uniformly partitioned stage: block size S, the IR from `offset` (= S) on. */
    struct Stage
    {
        Stage (int blockSize, int numParts, size_t offset, const std::vector<const Path*>& paths, int inputs, int outputs)
            : S (blockSize), P (numParts), numIn (inputs), numOut (outputs), fft (log2 (2 * blockSize)),
              input ((size_t) inputs), fdlRe ((size_t) inputs), fdlIm ((size_t) inputs),
              accRe ((size_t) outputs), accIm ((size_t) outputs), output ((size_t) outputs)
        {
            // As many partitions as each IR needs, so one long IR doesn't make the short ones long too
            const size_t bins = (size_t) S;
            size_t total = 0;
            for (const auto* p : paths)
            {
                const auto needed = (int) std::min ((size_t) P, (p->ir.size() - offset + bins - 1) / bins);
                pairs.push_back ({ p->in, p->out, needed, total * bins });
                total += (size_t) needed;
            }

            // The older partitions' multiply-adds, the newest blocks' first
            for (int part = 1; part < P; ++part)
                for (size_t k = 0; k < pairs.size(); ++k)
                    if (part < pairs[k].parts)
                        units.push_back ({ (int) k, part });

            hRe.assign (total * bins, 0.0f);
            hIm.assign (hRe.size(), 0.0f);

            // Each partition zero-padded to 2S, its spectrum scaled for the round trip
            std::vector<float> time ((size_t) (2 * S));
            const float scale = 1.0f / (4.0f * (float) (2 * S));
            for (size_t k = 0; k < pairs.size(); ++k)
            {
                const auto& h = paths[k]->ir;
                for (int part = 0; part < pairs[k].parts; ++part)
                {
                    std::fill (time.begin(), time.end(), 0.0f);
                    const size_t from = offset + (size_t) part * (size_t) S;
                    for (size_t m = 0; m < (size_t) S && from + m < h.size(); ++m)
                        time[m] = h[from + m] * scale;
                    const size_t at = pairs[k].spectra + (size_t) part * bins;
                    fft.forward (time.data(), hRe.data() + at, hIm.data() + at);
                }
            }

            for (int i = 0; i < numIn; ++i)
            {
                input[(size_t) i].assign ((size_t) (2 * S), 0.0f);
                fdlRe[(size_t) i].assign ((size_t) P * bins, 0.0f);
                fdlIm[(size_t) i].assign ((size_t) P * bins, 0.0f);
            }
            for (int o = 0; o < numOut; ++o)
            {
                accRe[(size_t) o].assign (bins, 0.0f);
                accIm[(size_t) o].assign (bins, 0.0f);
                output[(size_t) o].assign (bins, 0.0f);
            }
            scratch.assign ((size_t) (2 * S), 0.0f);
        }

        static int log2 (int n) { int l = 0; while ((1 << l) < n) ++l; return l; }

        /** Cheap, for the audio thread: the delay line's blocks aren't cleared, only marked as
            not holding any yet, so a long IR's megabytes aren't written at once. */
        void reset() noexcept
        {
            for (int i = 0; i < numIn; ++i)
                std::fill (input[(size_t) i].begin(), input[(size_t) i].end(), 0.0f);
            for (int o = 0; o < numOut; ++o)
            {
                std::fill (accRe[(size_t) o].begin(), accRe[(size_t) o].end(), 0.0f);
                std::fill (accIm[(size_t) o].begin(), accIm[(size_t) o].end(), 0.0f);
                std::fill (output[(size_t) o].begin(), output[(size_t) o].end(), 0.0f);
            }
            pos = 0;
            head = 0;
            done = 0;
            filled = 0;
        }

        /** n samples, which never cross this stage's block boundary. */
        void process (const float* const* in, float* const* out, int n) noexcept
        {
            for (int i = 0; i < numIn; ++i)
                std::copy (in[i], in[i] + n, input[(size_t) i].data() + S + pos);
            for (int o = 0; o < numOut; ++o)
                vDSP_vadd (out[o], 1, output[(size_t) o].data() + pos, 1, out[o], 1, (vDSP_Length) n);

            pos += n;

            // The older partitions' share of the work, in proportion to how far into the block
            // this is; all of it by the boundary
            const int all = (int) units.size();
            work (pos >= S ? all : (int) ((long long) all * pos / S));

            if (pos >= S)
                boundary();
        }

        void work (int target) noexcept
        {
            const size_t bins = (size_t) S;
            for (; done < target; ++done)
            {
                // For the next boundary's block: partition p meets the block p-1 before the newest,
                // if the delay line holds one that old since the last reset
                const int part = units[(size_t) done].part;
                if (part > filled)
                {
                    done = target - 1;
                    continue;
                }
                const auto& pair = pairs[(size_t) units[(size_t) done].pair];
                const size_t slot = (size_t) ((head + 1 - part + P) % P) * bins;
                const size_t h = pair.spectra + (size_t) part * bins;
                multiplyAdd (fdlRe[(size_t) pair.in].data() + slot, fdlIm[(size_t) pair.in].data() + slot,
                             hRe.data() + h, hIm.data() + h,
                             accRe[(size_t) pair.out].data(), accIm[(size_t) pair.out].data(), S);
            }
        }

        void boundary() noexcept
        {
            const size_t bins = (size_t) S;
            head = (head + 1) % P;
            filled = std::min (P, filled + 1);
            for (int i = 0; i < numIn; ++i)
            {
                auto& x = input[(size_t) i];
                fft.forward (x.data(), fdlRe[(size_t) i].data() + (size_t) head * bins, fdlIm[(size_t) i].data() + (size_t) head * bins);
                std::copy (x.begin() + S, x.end(), x.begin());
            }

            for (const auto& pair : pairs)
            {
                const size_t slot = (size_t) head * bins;
                const size_t h = pair.spectra;
                multiplyAdd (fdlRe[(size_t) pair.in].data() + slot, fdlIm[(size_t) pair.in].data() + slot,
                             hRe.data() + h, hIm.data() + h,
                             accRe[(size_t) pair.out].data(), accIm[(size_t) pair.out].data(), S);
            }

            // Overlap-save: the second half is this block's result
            for (int o = 0; o < numOut; ++o)
            {
                fft.inverse (accRe[(size_t) o].data(), accIm[(size_t) o].data(), scratch.data());
                std::copy (scratch.begin() + S, scratch.end(), output[(size_t) o].begin());
                std::fill (accRe[(size_t) o].begin(), accRe[(size_t) o].end(), 0.0f);
                std::fill (accIm[(size_t) o].begin(), accIm[(size_t) o].end(), 0.0f);
            }

            pos = 0;
            done = 0;
        }

        struct Route { int in, out, parts; size_t spectra; };     // its partitions, and where they start
        struct Unit { int pair, part; };

        const int S, P, numIn, numOut;
        Fft fft;
        std::vector<Route> pairs;
        std::vector<Unit> units;                           // in the order they're worked through
        std::vector<float> hRe, hIm;                       // [pair][partition][bin]
        std::vector<std::vector<float>> input;             // the last two blocks, per input
        std::vector<std::vector<float>> fdlRe, fdlIm;      // [partition][bin], per input
        std::vector<std::vector<float>> accRe, accIm, output;   // per output
        std::vector<float> scratch;
        int pos = 0, head = 0, done = 0;
        int filled = 0;   // how many of the delay line's blocks are real, since the last reset
    };

    const int numIn, numOut;
    const bool duplicate;
    const double rate, autoGainValue;
    size_t irLength = 0;
    std::vector<Pair> pairs;
    std::vector<std::vector<float>> history;
    std::vector<const float*> ins;   // process()'s, moved along its blocks
    std::vector<float*> outs;
    std::vector<float> firScratch;
    std::vector<std::unique_ptr<Stage>> stages;
    int phase = 0;
};

//==============================================================================
/** How a file's channels are heard: 1 mono, 2 stereo (left to left, right to right), 4 true
    stereo (left to left, left to right, right to left, right to right). 3, or more than 4: the
    first two, as stereo. */
enum class Layout { mono, stereo, trueStereo };

inline Layout layoutFor (int numChannels) noexcept
{
    return numChannels >= 4 ? Layout::trueStereo : numChannels >= 2 ? Layout::stereo : Layout::mono;
}

/** The level match: a gain that brings the IR's average power gain, over the outputs, to 1 (0 dB
    for noise). 1 if the IR is silent. */
inline double levelMatch (const Matrix& ir, int numInputs, int numOutputs)
{
    double total = 0.0;
    for (int o = 0; o < numOutputs; ++o)
        for (int i = 0; i < numInputs; ++i)
            for (float v : ir[(size_t) i][(size_t) o])
                total += (double) v * v;
    total /= std::max (1, numOutputs);
    return total > 1.0e-12 ? 1.0 / std::sqrt (total) : 1.0;
}

/** Builds an engine from a file's channels, already at the session's sample rate, for numInputs
    (1 or 2). Length is the share of the IR kept, from its start (0 to 1); below 1 the kept part
    fades out over its last fifth. Trailing silence (below -120 dB of the peak) is left off.
    The level match is the whole IR's, so Length doesn't change the level. No channels: an empty
    engine. */
inline std::unique_ptr<Engine> makeEngine (const std::vector<std::vector<float>>& channels, double sampleRate,
                                           int numInputs, double lengthShare)
{
    Matrix m;
    numInputs = std::clamp (numInputs, 1, 2);
    bool duplicate = false;

    if (! channels.empty() && ! channels[0].empty())
    {
        const auto layout = layoutFor ((int) channels.size());
        const auto add = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            std::vector<float> sum (std::max (a.size(), b.size()), 0.0f);
            for (size_t n = 0; n < a.size(); ++n) sum[n] += a[n];
            for (size_t n = 0; n < b.size(); ++n) sum[n] += b[n];
            return sum;
        };

        if (layout == Layout::mono)
        {
            if (numInputs == 1) { m[0][0] = channels[0]; duplicate = true; }
            else                { m[0][0] = channels[0]; m[1][1] = channels[0]; }
        }
        else if (layout == Layout::stereo)
        {
            if (numInputs == 1) { m[0][0] = channels[0]; m[0][1] = channels[1]; }
            else                { m[0][0] = channels[0]; m[1][1] = channels[1]; }
        }
        else
        {
            if (numInputs == 1)
            {
                // A mono input feeds both of the IR's inputs
                m[0][0] = add (channels[0], channels[2]);
                m[0][1] = add (channels[1], channels[3]);
            }
            else
            {
                m[0][0] = channels[0];
                m[0][1] = channels[1];
                m[1][0] = channels[2];
                m[1][1] = channels[3];
            }
        }
    }

    const int numOutputs = duplicate ? 1 : 2;
    const double gain = levelMatch (m, numInputs, numOutputs);

    // The end: where every IR has fallen below -120 dB of the loudest
    float peak = 0.0f;
    size_t length = 0;
    for (auto& row : m)
        for (auto& h : row)
            for (float v : h)
                peak = std::max (peak, std::abs (v));
    const float floor = peak * 1.0e-6f;
    for (auto& row : m)
        for (auto& h : row)
            for (size_t n = h.size(); n > length; --n)
                if (std::abs (h[n - 1]) > floor)
                {
                    length = n;
                    break;
                }

    const double share = std::clamp (lengthShare, 0.0, 1.0);
    const size_t kept = std::max<size_t> (1, (size_t) std::llround ((double) length * share));
    const size_t fade = share < 1.0 ? kept / 5 : 0;

    bool any = false;
    for (auto& row : m)
        for (auto& h : row)
        {
            if (h.empty())
                continue;
            h.resize (std::min (h.size(), kept), 0.0f);
            for (size_t n = 0; n < fade && n < h.size(); ++n)
            {
                const size_t at = kept - fade + n;
                if (at < h.size())
                    h[at] *= (float) (0.5 * (1.0 + std::cos (pi * (double) (n + 1) / (double) (fade + 1))));
            }
            any = true;
        }

    if (! any)
        m = {};

    return std::make_unique<Engine> (m, numInputs, duplicate, sampleRate, gain);
}

//==============================================================================
/** Resamples an IR, offline: a Kaiser-windowed sinc, 32 zero crossings each side, cut off at 96%
    of the lower Nyquist. The level is kept as a response: scaled by from/to, so the IR's frequency
    response is the same at the new rate. shouldStop() is asked now and then; once it's true, what's
    returned is empty. */
template <typename ShouldStop>
inline std::vector<float> resample (const std::vector<float>& in, double fromRate, double toRate, ShouldStop&& shouldStop)
{
    if (in.empty() || fromRate <= 0.0 || toRate <= 0.0 || std::abs (fromRate - toRate) < 1.0e-6)
        return in;

    constexpr int zeroCrossings = 32;
    constexpr int resolution = 512;   // table points per zero crossing
    constexpr double beta = 9.0;

    const auto besselI0 = [] (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 50; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
            if (term < 1.0e-12 * sum)
                break;
        }
        return sum;
    };

    // sinc(x) * window(x / zeroCrossings), for x in zero crossings from 0
    std::vector<double> table ((size_t) (zeroCrossings * resolution + 2));
    const double i0Beta = besselI0 (beta);
    for (size_t k = 0; k < table.size(); ++k)
    {
        const double x = (double) k / resolution;
        const double r = x / zeroCrossings;
        const double window = r < 1.0 ? besselI0 (beta * std::sqrt (1.0 - r * r)) / i0Beta : 0.0;
        table[k] = (x == 0.0 ? 1.0 : std::sin (pi * x) / (pi * x)) * window;
    }

    const double ratio = toRate / fromRate;
    const double cutoff = std::min (1.0, ratio) * 0.96;   // of the input's Nyquist
    const double halfWidth = zeroCrossings / cutoff;       // in input samples
    const size_t outLength = (size_t) std::ceil ((double) in.size() * ratio);
    const double levelScale = fromRate / toRate;

    std::vector<float> out (outLength, 0.0f);
    for (size_t j = 0; j < outLength; ++j)
    {
        if ((j & 4095) == 0 && shouldStop())
            return {};

        const double t = (double) j / ratio;
        const long first = std::max (0L, (long) std::ceil (t - halfWidth));
        const long last = std::min ((long) in.size() - 1, (long) std::floor (t + halfWidth));
        double sum = 0.0;
        for (long i = first; i <= last; ++i)
        {
            const double x = std::abs (t - (double) i) * cutoff * resolution;
            const size_t k = (size_t) x;
            if (k + 1 >= table.size())
                continue;
            const double frac = x - (double) k;
            sum += (double) in[(size_t) i] * (table[k] + frac * (table[k + 1] - table[k]));
        }
        out[j] = (float) (sum * cutoff * levelScale);
    }
    return out;
}

inline std::vector<float> resample (const std::vector<float>& in, double fromRate, double toRate)
{
    return resample (in, fromRate, toRate, [] { return false; });
}

/** The IR's level over time, for a picture: the loudest of its channels in each of `points`
    stretches, in dB of the loudest sample (at most 0, at least floorDb). */
inline std::vector<float> envelopeDb (const std::vector<std::vector<float>>& channels, int points, float floorDb = -72.0f)
{
    std::vector<float> result ((size_t) std::max (0, points), floorDb);
    size_t length = 0;
    float peak = 0.0f;
    for (const auto& c : channels)
    {
        length = std::max (length, c.size());
        for (float v : c)
            peak = std::max (peak, std::abs (v));
    }
    if (length == 0 || peak <= 0.0f || points <= 0)
        return result;

    for (int p = 0; p < points; ++p)
    {
        const size_t from = length * (size_t) p / (size_t) points;
        const size_t to = std::max (from + 1, length * (size_t) (p + 1) / (size_t) points);
        float loudest = 0.0f;
        for (const auto& c : channels)
            for (size_t n = from; n < to && n < c.size(); ++n)
                loudest = std::max (loudest, std::abs (c[n]));
        result[(size_t) p] = loudest > 0.0f ? std::max (floorDb, 20.0f * std::log10 (loudest / peak)) : floorDb;
    }
    return result;
}

/** When the last sample within `db` of the loudest comes, in seconds: how long the IR rings on at a level
    that's heard, whatever silence or noise follows. A cabinet's is over in some tens of milliseconds, a
    room's or a plate's isn't. */
inline double ringSeconds (const std::vector<std::vector<float>>& channels, double sampleRate, double db = 40.0)
{
    float peak = 0.0f;
    for (const auto& c : channels)
        for (float v : c)
            peak = std::max (peak, std::abs (v));
    const auto floor = (float) (peak * std::pow (10.0, -db / 20.0));
    size_t last = 0;
    if (peak > 0.0f)
        for (const auto& c : channels)
            for (size_t n = c.size(); n > last; --n)
                if (std::abs (c[n - 1]) >= floor)
                {
                    last = n;
                    break;
                }
    return sampleRate > 0.0 ? (double) last / sampleRate : 0.0;
}

/** For a picture of a short IR: its response, as the power of its channels together, in `points` bands a
    sixth of an octave wide, spaced evenly in log frequency from lowHz to highHz, in dB of the loudest band;
    -120 past half the sample rate. With Length as makeEngine() has it: the share kept, faded out over its
    last fifth. Only the first 65536 samples count. */
inline std::vector<float> responseDb (const std::vector<std::vector<float>>& channels, double sampleRate, double lengthShare,
                                      int points, double lowHz, double highHz)
{
    constexpr double emptyDb = -120.0;
    std::vector<float> result ((size_t) std::max (0, points), (float) emptyDb);
    size_t whole = 0;
    for (const auto& c : channels)
        whole = std::max (whole, c.size());
    if (whole == 0 || points <= 0 || ! (sampleRate > 0.0))
        return result;

    const double share = std::clamp (lengthShare, 0.0, 1.0);
    const size_t kept = std::clamp ((size_t) std::lround (share * (double) whole), (size_t) 1, whole);
    const size_t fade = share < 1.0 ? kept / 5 : 0;
    constexpr int log2n = 16;
    constexpr size_t size = (size_t) 1 << log2n;

    std::vector<double> power (size / 2 + 1, 0.0);
    std::vector<float> re (size), im (size);
    std::unique_ptr<OpaqueFFTSetup, void (*) (FFTSetup)> setup (vDSP_create_fftsetup (log2n, kFFTRadix2), vDSP_destroy_fftsetup);
    if (setup == nullptr)
        return result;
    for (const auto& c : channels)
    {
        std::fill (re.begin(), re.end(), 0.0f);
        std::fill (im.begin(), im.end(), 0.0f);
        for (size_t n = 0; n < std::min ({ c.size(), kept, size }); ++n)
        {
            const double gain = n >= kept - fade ? 0.5 + 0.5 * std::cos (pi * (double) (n + 1 - (kept - fade)) / (double) (fade + 1)) : 1.0;
            re[n] = (float) (gain * c[n]);
        }
        DSPSplitComplex z { re.data(), im.data() };
        vDSP_fft_zip (setup.get(), &z, 1, log2n, kFFTDirection_Forward);
        for (size_t k = 0; k < power.size(); ++k)
            power[k] += (double) re[k] * re[k] + (double) im[k] * im[k];
    }

    // Each band's average, between bins at the bottom, where a band is narrower than one
    const double binHz = sampleRate / (double) size, octaves = std::log2 (highHz / lowHz);
    double loudest = -1.0e9;
    std::vector<double> db (result.size(), emptyDb);
    for (size_t i = 0; i < db.size(); ++i)
    {
        const double centre = lowHz * std::pow (2.0, octaves * ((double) i + 0.5) / points);
        const double from = centre * std::pow (2.0, -1.0 / 12.0) / binHz, to = centre * std::pow (2.0, 1.0 / 12.0) / binHz;
        if (centre > 0.5 * sampleRate)
            continue;
        double sum = 0.0;
        int count = 0;
        for (auto k = (size_t) std::ceil (from); k <= (size_t) std::floor (to) && k < power.size(); ++k, ++count)
            sum += power[k];
        if (count == 0)
        {
            sum = power[std::min (power.size() - 1, (size_t) std::lround (centre / binHz))];
            count = 1;
        }
        db[i] = 10.0 * std::log10 (sum / count + 1.0e-30);
        loudest = std::max (loudest, db[i]);
    }
    for (size_t i = 0; i < db.size(); ++i)
        if (db[i] > emptyDb)
            result[i] = (float) std::max (emptyDb + 1.0, db[i] - loudest);
    return result;
}

//==============================================================================
/** A 12 dB/octave Butterworth high- or low-pass, or none (passes through). */
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    void setNone() noexcept { b0 = 1; b1 = b2 = a1 = a2 = 0; }

    void set (bool highPass, double hz, double sampleRate) noexcept
    {
        const double w = 2.0 * pi * std::clamp (hz, 1.0, 0.45 * sampleRate) / sampleRate;
        const double cosw = std::cos (w), alpha = std::sin (w) / (2.0 * std::sqrt (0.5));
        const double a0 = 1.0 + alpha;
        if (highPass)
        {
            b0 = (1.0 + cosw) / 2.0 / a0;
            b1 = -(1.0 + cosw) / a0;
        }
        else
        {
            b0 = (1.0 - cosw) / 2.0 / a0;
            b1 = (1.0 - cosw) / a0;
        }
        b2 = b0;
        a1 = -2.0 * cosw / a0;
        a2 = (1.0 - alpha) / a0;
    }

    float process (float x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }

    void reset() noexcept { z1 = z2 = 0; }

    /** Its gain at a frequency, in dB. */
    double gainDb (double hz, double sampleRate) const noexcept
    {
        const double c = std::cos (2.0 * pi * hz / sampleRate), c2 = std::cos (4.0 * pi * hz / sampleRate);
        const double above = b0 * b0 + b1 * b1 + b2 * b2 + 2.0 * (b0 * b1 + b1 * b2) * c + 2.0 * b0 * b2 * c2;
        const double below = 1.0 + a1 * a1 + a2 * a2 + 2.0 * (a1 + a1 * a2) * c + 2.0 * a2 * c2;
        return 10.0 * std::log10 (std::max (1.0e-15, above) / std::max (1.0e-30, below));
    }
};

//==============================================================================
struct Settings
{
    double mix = 1.0;              // 0 dry, 1 all IR
    double preDelayMs = 0.0;       // 0 to maxPreDelayMs
    double lowCutHz = 20.0;        // at or below 20: off
    double highCutHz = 20000.0;    // at or above 20 kHz: off
    double width = 1.0;            // 0 mono, 1 as the IR has it, 2 twice as wide
    double levelDb = 0.0;
    double overload = 0.0;         // 0 off, to 1
    bool autoLevel = true;
};

constexpr double maxPreDelayMs = 250.0;
constexpr double lowCutOffHz = 20.0, highCutOffHz = 20000.0;

/** The convolver and what's around it (see the top of this file). Engines are offered from any
    thread and taken up by process(); the ones it has finished with wait in a slot for the loader
    to delete, so the audio thread never frees memory. */
class Player
{
public:
    static constexpr double fadeSeconds = 0.05;

    Player() = default;
    ~Player()
    {
        delete current;
        delete previous;
        delete incoming.exchange (nullptr);
        delete retired.exchange (nullptr);
    }
    Player (const Player&) = delete;
    Player& operator= (const Player&) = delete;

    /** Off the audio thread, while it isn't running. Engines for another rate or input count are
        dropped here; the caller offers new ones. */
    void prepare (double sampleRate, int numInputs, int maxBlock)
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        inputs = std::clamp (numInputs, 1, 2);
        blockSize = std::max (1, maxBlock);

        const auto unsuitable = [this] (Engine* e) { return e != nullptr && (std::abs (e->sampleRate() - rate) > 0.01 || e->numInputs() != inputs); };
        if (unsuitable (current)) { delete current; current = nullptr; lastLength.store (0); }
        delete previous;
        previous = nullptr;

        const size_t delaySize = (size_t) std::ceil (maxPreDelayMs * 0.001 * rate) + (size_t) blockSize + 2;
        for (auto& d : delay)
            d.assign (delaySize, 0.0f);
        for (auto* set : { &dry, &delayed, &wet, &wetOld })
            for (auto& b : *set)
                b.assign ((size_t) blockSize, 0.0f);
        for (auto& s : speakers)
            s.prepare (rate);

        reset();
    }

    void reset() noexcept
    {
        for (auto& d : delay)
            std::fill (d.begin(), d.end(), 0.0f);
        writePos = 0;
        for (auto& s : speakers)
        {
            s.setAmount (settings.overload);
            s.reset();
        }
        for (auto& f : lowCut)  f.reset();
        for (auto& f : highCut) f.reset();
        if (current != nullptr)
            current->reset();
        if (previous != nullptr)
            previous->reset();
        fade = 1.0;
        delayFade = 1.0;
        delaySamples = targetDelaySamples();
        nextDelaySamples = delaySamples;
        mixNow = settings.mix;
        levelNow = gainFor (settings.levelDb);
        autoNow = settings.autoLevel ? 1.0 : 0.0;
        presenceNow = presenceTarget();
        filtersFor = {};
        updateFilters();
    }

    /** From the audio thread, before process(). */
    void setSettings (const Settings& s) noexcept { settings = s; }

    /** Rendering to a file, before process(): an engine offered while nothing plays is heard from the
        first sample, rather than fading in. One that replaces another still crossfades. */
    void settle() noexcept
    {
        const auto* before = current;
        takeIncoming();
        if (current != before && previous == nullptr)
        {
            fade = 1.0;
            presenceNow = presenceTarget();
        }
    }

    /** Hands an engine over, from any thread; one offered before it was taken is deleted here. An
        empty engine means no IR. */
    void offer (std::unique_ptr<Engine> engine)
    {
        delete incoming.exchange (engine.release(), std::memory_order_acq_rel);
    }

    /** An engine the audio thread has finished with, for the caller to delete. */
    std::unique_ptr<Engine> takeRetired() noexcept
    {
        return std::unique_ptr<Engine> (retired.exchange (nullptr, std::memory_order_acq_rel));
    }

    /** While an IR is being loaded with none yet to play, the IR's share of Mix is silent rather
        than the input passing through. Any thread. */
    void setExpecting (bool shouldExpect) noexcept { expecting.store (shouldExpect); }

    /** Whether an IR is playing (not empty), from the audio thread or while it's stopped. */
    bool hasIr() const noexcept { return current != nullptr && ! current->isEmpty(); }

    /** The playing IR's length, in seconds (without Pre-delay). Any thread. */
    double irSeconds() const noexcept
    {
        return (double) lastLength.load() / rate;
    }

    /** Left and right in place. With monoInput, only left holds the input. Any length. */
    void process (float* left, float* right, bool monoInput, int numSamples) noexcept
    {
        if (dry[0].empty())    // not prepared
            return;

        takeIncoming();
        updateFilters();

        for (int start = 0; start < numSamples; start += blockSize)
            processChunk (left + start, right + start, monoInput, std::min (blockSize, numSamples - start));
    }

private:
    static double gainFor (double db) noexcept { return std::pow (10.0, db / 20.0); }

    int targetDelaySamples() const noexcept
    {
        return (int) std::lround (std::clamp (settings.preDelayMs, 0.0, maxPreDelayMs) * 0.001 * rate);
    }

    double presenceTarget() const noexcept { return hasIr() || expecting.load() ? 1.0 : 0.0; }

    void takeIncoming() noexcept
    {
        // One change at a time: the last must have finished fading, and its engine been collected
        if (previous != nullptr || retired.load (std::memory_order_acquire) != nullptr)
            return;

        Engine* e = incoming.exchange (nullptr, std::memory_order_acq_rel);
        if (e == nullptr)
            return;

        if (std::abs (e->sampleRate() - rate) > 0.01 || e->numInputs() != inputs)
        {
            retired.store (e, std::memory_order_release);   // made for another setup
            return;
        }

        previous = current;
        current = e;
        fade = 0.0;
        lastLength.store (e->length());
    }

    void updateFilters() noexcept
    {
        const std::array<double, 2> wanted { settings.lowCutHz, settings.highCutHz };
        if (wanted == filtersFor)
            return;
        filtersFor = wanted;
        for (auto& f : lowCut)
        {
            if (wanted[0] <= lowCutOffHz + 0.01) f.setNone();
            else                                 f.set (true, wanted[0], rate);
        }
        for (auto& f : highCut)
        {
            if (wanted[1] >= highCutOffHz - 0.01) f.setNone();
            else                                  f.set (false, wanted[1], rate);
        }
    }

    float readDelay (int channel, int position, int delaySamplesToRead) const noexcept
    {
        const auto& d = delay[(size_t) channel];
        const int size = (int) d.size();
        int at = position - delaySamplesToRead;
        if (at < 0)
            at += size;
        return d[(size_t) at];
    }

    void processChunk (float* left, float* right, bool monoInput, int n) noexcept
    {
        // One that isn't a number would stay in the filters for good, and is heard whatever the Mix
        const auto finite = [] (float x) { return std::isfinite (x) ? x : 0.0f; };
        std::transform (left, left + n, dry[0].begin(), finite);
        std::transform (monoInput ? left : right, (monoInput ? left : right) + n, dry[1].begin(), finite);

        // Pre-delay, crossfading to a new time over 30 ms. The engine has one input (a stereo
        // input summed into it) or two
        const int size = (int) delay[0].size();
        const double delayStep = 1.0 / (0.03 * rate);
        for (auto& s : speakers)
            s.setAmount (settings.overload);
        for (int k = 0; k < n; ++k)
        {
            if (delayFade >= 1.0 && targetDelaySamples() != delaySamples)
            {
                nextDelaySamples = targetDelaySamples();
                delayFade = 0.0;
            }

            for (int c = 0; c < inputs; ++c)
            {
                float x = dry[(size_t) c][(size_t) k];
                if (inputs == 1 && ! monoInput)
                    x = 0.5f * (dry[0][(size_t) k] + dry[1][(size_t) k]);
                delay[(size_t) c][(size_t) writePos] = speakers[(size_t) c].process (x);
            }

            for (int c = 0; c < inputs; ++c)
            {
                float y = readDelay (c, writePos, delaySamples);
                if (delayFade < 1.0)
                {
                    const float z = readDelay (c, writePos, nextDelaySamples);
                    y += (float) delayFade * (z - y);
                }
                delayed[(size_t) c][(size_t) k] = y;
            }

            if (delayFade < 1.0)
            {
                delayFade = std::min (1.0, delayFade + delayStep);
                if (delayFade >= 1.0)
                    delaySamples = nextDelaySamples;
            }

            if (++writePos >= size)
                writePos = 0;
        }

        const float* ins[2] = { delayed[0].data(), delayed[1].data() };
        float* outs[2] = { wet[0].data(), wet[1].data() };
        float* oldOuts[2] = { wetOld[0].data(), wetOld[1].data() };

        if (current != nullptr) current->process (ins, outs, n);
        else                    { std::fill (wet[0].begin(), wet[0].begin() + n, 0.0f); std::fill (wet[1].begin(), wet[1].begin() + n, 0.0f); }

        const bool fading = fade < 1.0;
        if (fading && previous != nullptr)
            previous->process (ins, oldOuts, n);

        const double fadeStep = 1.0 / (fadeSeconds * rate);
        const double smooth = 1.0 - std::exp (-1.0 / (0.02 * rate));
        const double autoTarget = settings.autoLevel ? 1.0 : 0.0;
        const double levelTarget = gainFor (settings.levelDb);
        const double presenceStep = 1.0 / (fadeSeconds * rate);
        const double newGain = current != nullptr ? current->autoGain() : 1.0;
        const double oldGain = previous != nullptr ? previous->autoGain() : 1.0;
        const float width = (float) std::clamp (settings.width, 0.0, 2.0);
        const double presenceWanted = presenceTarget();

        for (int k = 0; k < n; ++k)
        {
            autoNow += (autoTarget - autoNow) * smooth;
            levelNow += (levelTarget - levelNow) * smooth;
            mixNow += (settings.mix - mixNow) * smooth;
            presenceNow = presenceWanted > presenceNow ? std::min (presenceWanted, presenceNow + presenceStep)
                                                       : std::max (presenceWanted, presenceNow - presenceStep);

            const double gNew = 1.0 + autoNow * (newGain - 1.0);
            float l = (float) gNew * wet[0][(size_t) k];
            float r = (float) gNew * wet[1][(size_t) k];

            if (fade < 1.0)
            {
                const double gOld = 1.0 + autoNow * (oldGain - 1.0);
                const float f = (float) fade;
                const float lOld = previous != nullptr ? (float) gOld * wetOld[0][(size_t) k] : 0.0f;
                const float rOld = previous != nullptr ? (float) gOld * wetOld[1][(size_t) k] : 0.0f;
                l = lOld + f * (l - lOld);
                r = rOld + f * (r - rOld);
                fade = std::min (1.0, fade + fadeStep);
            }

            const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * width;
            l = lowCut[0].process (highCut[0].process (mid + side));
            r = lowCut[1].process (highCut[1].process (mid - side));

            const float wetGain = (float) (levelNow * mixNow * presenceNow);
            const float dryGain = (float) (1.0 - mixNow * presenceNow);
            left[k]  = dryGain * dry[0][(size_t) k] + wetGain * l;
            right[k] = dryGain * dry[1][(size_t) k] + wetGain * r;
        }

        // Faded: the old engine goes to the slot, for the loader to delete
        if (fade >= 1.0 && previous != nullptr)
        {
            retired.store (previous, std::memory_order_release);
            previous = nullptr;
        }
    }

    Settings settings;
    double rate = 48000.0;
    int inputs = 2, blockSize = 512;

    Engine* current = nullptr;
    Engine* previous = nullptr;   // fading out
    std::atomic<Engine*> incoming { nullptr }, retired { nullptr };
    std::atomic<bool> expecting { false };
    std::atomic<size_t> lastLength { 0 };

    std::array<std::vector<float>, 2> delay, dry, delayed, wet, wetOld;
    int writePos = 0, delaySamples = 0, nextDelaySamples = 0;
    double delayFade = 1.0, fade = 1.0;
    double mixNow = 1.0, levelNow = 1.0, autoNow = 1.0, presenceNow = 0.0;
    std::array<SpeakerOverloadDsp::Speaker, 2> speakers;
    std::array<Biquad, 2> lowCut, highCut;
    std::array<double, 2> filtersFor {};
};

} // namespace ConvolutionDsp
