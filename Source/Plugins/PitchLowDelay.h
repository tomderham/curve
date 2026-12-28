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

#include <vecLib/vDSP.h>   // just vDSP: Accelerate.h brings in CarbonCore, whose global pi clashes

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <tuple>
#include <vector>

namespace PitchDsp
{
/**
    The low-delay spectral pitch shifter, for Shift's Live quality and Bend's Chords engine. Stereo or mono;
    more channels go through further shifters, a pair to each.

    The method is the one Fast Pitch (alvin-wrn/fast_pitch, MIT licence) describes; this is a separate
    implementation:
    - Three spectra follow the sound, with long frames for the low notes and shorter ones for the high
      (crossing over around 520 Hz and 2.6 kHz). Every frame ends at the newest sample, with a window that rises
      slowly and falls quickly, and only a short piece at its end is heard: the frame gives the frequency
      detail, and only the piece adds delay (5, 10 or 20 ms; at 20 ms the frames are twice as long too, for bass).
    - Each peak of the spectrum moves to its new frequency, with its phase carried on from the last frame.

    Curve's additions:
    - The phase is carried per partial, matched by frequency from frame to frame, rather than per bin.
    - Each strong partial is modelled by the window's own spectrum at its frequency, and that whole shape,
      including what spills into the neighbouring bins, moves with the partial's own phase. With a window this
      short at its end the spill is strong (about -27 dB five bins away), and moved with a neighbour's phase it
      makes sidebands at the difference between the two shifts, heard as a warble. A model is kept only when it
      takes out nearly all of what is around its peak; otherwise the region moves as it is. (Fitting partials
      again with the others taken out, without that check, bubbled on real guitar.)
    - At exactly no shift the output is the input, delayed by the same latency, bit-exact; changes to and from
      it crossfade over 20 ms, and no frames are computed while it's exact.

    Nothing is allocated while processing. Weaker than High on bass: at 5 and 10 ms the harmonics of a low E
    are only 3.5 bins apart in the longest frame, and their frequencies, read from the phase, pull on each
    other; at 20 ms they're 7 bins apart.
*/
class LowDelayShifter
{
public:
    enum class Delay { short5, long10, long20 };

    using Complex = std::complex<float>;

    ~LowDelayShifter() { release(); }
    LowDelayShifter() = default;
    LowDelayShifter (const LowDelayShifter&) = delete;
    LowDelayShifter& operator= (const LowDelayShifter&) = delete;

    void prepare (double newRate, int newChannels, Delay newDelay)
    {
        release();
        rate = newRate > 0.0 ? newRate : 48000.0;
        channels = std::clamp (newChannels, 1, 2);
        delay = newDelay;

        // Channels past the first two: a pair (or one) to each further shifter
        pairs.clear();
        for (int first = 2; first < newChannels; first += 2)
        {
            pairs.push_back (std::make_unique<LowDelayShifter>());
            pairs.back()->setRatio (targetRatio);
            pairs.back()->prepare (rate, std::min (2, newChannels - first), newDelay);
        }

        mul = rate > 132000.0 ? 4 : rate > 66000.0 ? 2 : 1;
        longest = (delay == Delay::long20 ? 8192 : 4096) * mul;
        heard = (delay == Delay::short5 ? 256 : delay == Delay::long10 ? 512 : 1024) * mul;
        hop = heard / 4;

        history.assign (2, std::vector<float> ((size_t) longest, 0.0f));
        outRing.assign (2, std::vector<float> ((size_t) (2 * heard + hop), 0.0f));
        dryRing.assign (2, std::vector<float> ((size_t) nextPow2 (heard + 1), 0.0f));

        const double splits[] = { 0.0, 520.0, 2600.0 };
        for (int b = 0; b < numBands; ++b)
            prepareBand (bands[(size_t) b], longest >> b, splits[b], b + 1 < numBands ? splits[b + 1] : rate * 0.5, b);

        reset();
    }

    void reset()
    {
        for (auto& h : history) std::fill (h.begin(), h.end(), 0.0f);
        for (auto& o : outRing) std::fill (o.begin(), o.end(), 0.0f);
        for (auto& d : dryRing) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& b : bands) forget (b);
        writePos = 0;
        fill = 0;
        outPos = 0;
        dryWrite = 0;
        ratio = targetRatio;
        dryGain = exactlyUnity() ? 1.0 : 0.0;
        resting = false;
        for (auto& p : pairs)
            p->reset();
    }

    int latencySamples() const noexcept { return heard; }
    Delay getDelay() const noexcept { return delay; }

    /** The ratio; followed per frame with a one-pole of about 30 ms in log frequency, landing exactly. */
    void setRatio (double r) noexcept
    {
        targetRatio = r;
        ratiosGiven = false;
        for (auto& p : pairs)
            p->setRatio (r);
    }

    /** Processes in place or out of place. ratios, if given, holds a ratio per sample (already smoothed) and
        overrides setRatio. */
    void process (const float* const* in, float* const* out, int numChannels, int numSamples, const float* ratios = nullptr)
    {
        // The channels past the first two, a pair to each further shifter
        for (size_t p = 0; p < pairs.size(); ++p)
        {
            const int first = 2 + 2 * (int) p;
            if (first < numChannels)
                pairs[p]->process (in + first, out + first, std::min (2, numChannels - first), numSamples, ratios);
        }

        numChannels = std::clamp (numChannels, 1, channels);
        ratiosGiven = ratios != nullptr;
        const int ringSize = (int) outRing[0].size();
        const int dryMask = (int) dryRing[0].size() - 1;
        const double fadeStep = 1.0 / (0.02 * rate);

        for (int n = 0; n < numSamples; ++n)
        {
            if (ratios != nullptr)
                targetRatio = ratios[n];

            const float l = in[0][n], r = numChannels > 1 ? in[1][n] : l;
            history[0][(size_t) writePos] = l;
            history[1][(size_t) writePos] = r;
            writePos = writePos + 1 == longest ? 0 : writePos + 1;
            dryRing[0][(size_t) (dryWrite & dryMask)] = l;
            dryRing[1][(size_t) (dryWrite & dryMask)] = r;

            const float wetL = outRing[0][(size_t) outPos], wetR = outRing[1][(size_t) outPos];
            outRing[0][(size_t) outPos] = outRing[1][(size_t) outPos] = 0.0f;
            outPos = outPos + 1 == ringSize ? 0 : outPos + 1;

            const bool unity = exactlyUnity();
            dryGain = unity ? std::min (1.0, dryGain + fadeStep) : std::max (0.0, dryGain - fadeStep);
            const int64_t read = dryWrite - heard;
            if (dryGain >= 1.0)
            {
                for (int c = 0; c < numChannels; ++c)
                    out[c][n] = dryRing[(size_t) c][(size_t) (read & dryMask)];
            }
            else
            {
                const auto g = (float) dryGain;
                out[0][n] = g * dryRing[0][(size_t) (read & dryMask)] + (1.0f - g) * wetL;
                if (numChannels > 1)
                    out[1][n] = g * dryRing[1][(size_t) (read & dryMask)] + (1.0f - g) * wetR;
            }
            ++dryWrite;

            if (++fill >= hop)
            {
                fill = 0;
                if (dryGain >= 1.0 && unity)
                {
                    resting = true;     // exactly the input: nothing to compute
                    ratio = 1.0;
                }
                else
                    frame();
            }
        }
    }

private:
    static constexpr int numBands = 3;
    static constexpr int lobeBins = 24, lobeOversampling = 64;
    static constexpr double keepBelow = 0.1;      // a partial's model must take out all but this share around its peak
    static constexpr double matchBins = 1.5;      // how far a partial may move between frames and stay the same one
    static constexpr double twoPi = 6.283185307179586;

    struct Peak
    {
        int pk = 0, start = 0, end = 0;
        double w = 0.0, dw = 0.0, theta = 0.0;   // frequency and shift (radians a sample), phase turned so far
        Complex a[2] {};
        bool modelled = false;
    };

    struct Band
    {
        int n = 0, log2n = 0, k0 = 0, k1 = 0, e0 = 0, e1 = 0;
        FFTSetup setup = nullptr;                   // shared (see windowTables()): not this band's to destroy
        std::vector<float> wa, ws, gw, pw;
        std::vector<float> re, im;                  // FFT work, split complex
        std::vector<Complex> lobe;                  // the window's spectrum at fractional bins
        std::array<std::vector<Complex>, 2> spec, prev, resid, out;
        std::vector<double> binTheta, binDw;
        std::vector<Peak> peaks, prevPeaks;
        std::vector<int> order;
        bool fresh = true;
    };

    double rate = 48000.0;
    int channels = 2, mul = 1, longest = 4096, heard = 512, hop = 128;
    Delay delay = Delay::long10;
    std::vector<std::vector<float>> history, outRing, dryRing;
    std::array<Band, numBands> bands {};
    int writePos = 0, fill = 0, outPos = 0;
    int64_t dryWrite = 0;
    double ratio = 1.0, targetRatio = 1.0, dryGain = 1.0;
    bool resting = false;
    bool ratiosGiven = false;   // a ratio per sample, already smoothed: followed as it is
    std::vector<std::unique_ptr<LowDelayShifter>> pairs;   // the channels past the first two

    static int nextPow2 (int n) { int p = 1; while (p < n) p *= 2; return p; }
    static double wrap (double x) { return x - twoPi * std::floor (x / twoPi + 0.5); }

    // Not until the ratio has landed, so the dry doesn't fade in while the shift is still gliding home
    bool exactlyUnity() const noexcept { return targetRatio == 1.0 && ratio == 1.0; }

    void release()
    {
        for (auto& b : bands)
            b.setup = nullptr;
    }

    // A band's FFT setup and its window's spectrum at fractional bins, which depend only on the window: the
    // same for every shifter at the same rate and latency. Made once each and kept, as making them takes a
    // transform 64 times the frame's length (most of what preparing costs, as each Pitch node has six shifters
    // of three bands). That one's setup takes tens of megabytes, so it's let go again: the frames' own is all
    // that processing uses. A setup is only read once made, so any thread can use it
    struct WindowTables
    {
        FFTSetup setup = nullptr;
        std::vector<Complex> lobe;
    };

    static const WindowTables& windowTables (int n, int log2n, int heard, int fall, const std::vector<float>& wa)
    {
        static std::mutex lock;
        static std::map<std::tuple<int, int, int>, std::unique_ptr<WindowTables>> made;   // by n, heard, fall

        const std::lock_guard<std::mutex> hold (lock);
        auto& tables = made[{ n, heard, fall }];

        if (tables == nullptr)
        {
            tables = std::make_unique<WindowTables>();
            tables->setup = vDSP_create_fftsetup ((vDSP_Length) log2n, kFFTRadix2);

            // With time 0 at the middle of the heard piece (as the frames are), from one long transform of the
            // window, zero-padded
            const int big = n * lobeOversampling;
            std::vector<float> re ((size_t) big, 0.0f), im ((size_t) big, 0.0f);
            const int centre = n - heard / 2;
            for (int i = 0; i < n; ++i)
                re[(size_t) ((i - centre + big) % big)] = wa[(size_t) i];
            DSPSplitComplex z { re.data(), im.data() };
            const auto log2Big = (vDSP_Length) (log2n + 6);
            const FFTSetup bigSetup = vDSP_create_fftsetup (log2Big, kFFTRadix2);
            vDSP_fft_zip (bigSetup, &z, 1, log2Big, kFFTDirection_Forward);
            vDSP_destroy_fftsetup (bigSetup);
            tables->lobe.assign ((size_t) (2 * lobeBins * lobeOversampling + 2), Complex {});
            for (int m = 0; m < (int) tables->lobe.size(); ++m)
            {
                const int k = (m - lobeBins * lobeOversampling + big) % big;
                tables->lobe[(size_t) m] = Complex (re[(size_t) k], im[(size_t) k]);
            }
        }

        return *tables;
    }

    void forget (Band& b)
    {
        for (int c = 0; c < 2; ++c)
        {
            std::fill (b.spec[(size_t) c].begin(), b.spec[(size_t) c].end(), Complex {});
            std::fill (b.prev[(size_t) c].begin(), b.prev[(size_t) c].end(), Complex {});
        }
        std::fill (b.binTheta.begin(), b.binTheta.end(), 0.0);
        std::fill (b.binDw.begin(), b.binDw.end(), 0.0);
        b.peaks.clear();
        b.prevPeaks.clear();
        b.fresh = true;
    }

    void prepareBand (Band& b, int n, double low, double high, int index)
    {
        b.n = n;
        b.log2n = 0;
        while ((1 << b.log2n) < n) ++b.log2n;
        const int h = n / 2;
        const double bin = rate / n, overlapWidth = 0.3;
        const bool first = index == 0, last = index == numBands - 1;

        // Bins heard: rising k0..e0, full, falling e1..k1; edges in whole bins of the next band, so both sides
        // of a crossing add up to one
        b.k0 = first ? 0 : (int) (low * (1.0 - overlapWidth) / bin);
        b.e0 = first ? 0 : (int) (low * (1.0 + overlapWidth) / bin) + 1;
        b.e1 = last ? h - 2 : (int) (high * (1.0 - overlapWidth) / (2.0 * bin)) * 2;
        b.k1 = last ? h - 2 : ((int) (high * (1.0 + overlapWidth) / (2.0 * bin)) + 1) * 2;
        b.gw.assign ((size_t) h + 1, 0.0f);
        for (int k = b.k0; k <= b.k1; ++k)
        {
            double g = 1.0;
            if (! first && k < b.e0) g = (double) (k - b.k0) / (b.e0 - b.k0);
            else if (! last && k > b.e1) g = (double) (b.k1 - k) / (b.k1 - b.e1);
            b.gw[(size_t) k] = (float) (0.5 - 0.5 * std::cos (0.5 * twoPi * g));
        }

        // Analysis window: a slow quarter-sine rise and a quick fall at the newest sample. Synthesis window over
        // the heard piece, so that the two together are sin^2 there, which the four overlapping frames add up
        // to one; the FFT's 1/n is folded in
        const int fall = std::max (heard / 2, std::min (heard, 256 * mul));
        const int up = n - fall;
        b.wa.assign ((size_t) n, 0.0f);
        for (int i = 0; i < up; ++i)
            b.wa[(size_t) i] = (float) std::sin (0.25 * twoPi * ((i + 0.5) / up));
        for (int i = 0; i < fall; ++i)
            b.wa[(size_t) (up + i)] = (float) std::sin (0.25 * twoPi * (1.0 - (i + 0.5) / fall));
        b.ws.assign ((size_t) heard, 0.0f);
        const double norm = 2.0 * hop / heard / n;
        for (int i = 0; i < heard; ++i)
        {
            const double s = std::sin (0.5 * twoPi * ((i + 0.5) / heard));
            b.ws[(size_t) i] = (float) (s * s / b.wa[(size_t) (n - heard + i)] * norm);
        }

        const auto& tables = windowTables (n, b.log2n, heard, fall, b.wa);
        b.setup = tables.setup;
        b.lobe = tables.lobe;
        b.re.assign ((size_t) n, 0.0f);
        b.im.assign ((size_t) n, 0.0f);

        for (int c = 0; c < 2; ++c)
        {
            b.spec[(size_t) c].assign ((size_t) h + 1, Complex {});
            b.prev[(size_t) c].assign ((size_t) h + 1, Complex {});
            b.resid[(size_t) c].assign ((size_t) h + 1, Complex {});
            b.out[(size_t) c].assign ((size_t) h + 1, Complex {});
        }
        b.pw.assign ((size_t) h + 1, 0.0f);
        b.binTheta.assign ((size_t) h + 1, 0.0);
        b.binDw.assign ((size_t) h + 1, 0.0);
        b.peaks.reserve ((size_t) h + 1);
        b.prevPeaks.reserve ((size_t) h + 1);
        b.order.reserve ((size_t) h + 1);
    }

    //==============================================================================
    void frame()
    {
        if (resting)
        {
            // Back from no shift: the spectra start again, so phases aren't carried from long ago
            for (auto& b : bands) forget (b);
            resting = false;
        }

        // The ratio, followed in log frequency; about 30 ms. A ratio per sample is already smoothed
        if (ratiosGiven)
            ratio = targetRatio;
        else if (std::abs (ratio - targetRatio) > 0.0)
        {
            const double k = 1.0 - std::exp (-hop / (0.03 * rate));
            const double l = std::log2 (ratio), t = std::log2 (targetRatio);
            const double next = l + (t - l) * k;
            ratio = std::abs (t - next) < 1.0e-4 ? targetRatio : std::exp2 (next);
        }

        for (int b = 0; b < numBands; ++b) analyse (b);
        for (int b = 0; b < numBands; ++b) synthesise (bands[(size_t) b]);
    }

    Complex lobeAt (const Band& b, double offset) const noexcept
    {
        const double x = (offset + lobeBins) * lobeOversampling;
        if (x < 0.0 || x >= (double) (2 * lobeBins * lobeOversampling)) return {};
        const auto i = (size_t) x;
        const auto f = (float) (x - (double) i);
        return b.lobe[i] + f * (b.lobe[i + 1] - b.lobe[i]);
    }

    void analyse (int index)
    {
        auto& b = bands[(size_t) index];
        const int n = b.n, h = n / 2, centre = n - heard / 2;

        // Left in the real part and right in the imaginary; time 0 is the middle of the heard piece
        for (int i = 0; i < n; ++i)
        {
            int src = writePos - n + i;
            if (src < 0) src += longest;
            const int to = (i - centre + n) & (n - 1);
            b.re[(size_t) to] = history[0][(size_t) src] * b.wa[(size_t) i];
            b.im[(size_t) to] = history[1][(size_t) src] * b.wa[(size_t) i];
        }
        DSPSplitComplex z { b.re.data(), b.im.data() };
        vDSP_fft_zip (b.setup, &z, 1, (vDSP_Length) b.log2n, kFFTDirection_Forward);

        std::swap (b.spec, b.prev);
        for (int k = 0; k <= h; ++k)
        {
            const int m = (n - k) & (n - 1);
            const Complex zk (b.re[(size_t) k], b.im[(size_t) k]), zm (b.re[(size_t) m], -b.im[(size_t) m]);
            const Complex l = 0.5f * (zk + zm), r = Complex (0.0f, -0.5f) * (zk - zm);
            b.spec[0][(size_t) k] = l;
            b.spec[1][(size_t) k] = r;
            b.pw[(size_t) k] = std::norm (l) + std::norm (r) + 1.0e-20f;
        }

        std::swap (b.peaks, b.prevPeaks);
        b.peaks.clear();
        const double H = hop;
        int start = b.k0, k = b.k0;
        while (k < b.k1)
        {
            // The next peak and the valley after it
            while (k < b.k1 - 1 && b.pw[(size_t) k + 1] >= b.pw[(size_t) k]) ++k;
            const int pk = k;
            while (k < b.k1 - 1 && b.pw[(size_t) k + 1] < b.pw[(size_t) k]) ++k;
            int end = k >= b.k1 - 1 ? b.k1 : k;
            if (end <= start) end = start + 1;

            // Its frequency, from the turn of the lobe since the last frame
            std::complex<double> turn;
            for (int t = std::max (0, pk - 1); t <= std::min (h, pk + 1); ++t)
                for (int c = 0; c < 2; ++c)
                    turn += std::complex<double> (b.spec[(size_t) c][(size_t) t]) * std::conj (std::complex<double> (b.prev[(size_t) c][(size_t) t]));
            const double w0 = twoPi * pk / n, limit = 6.0 * twoPi / n;
            const double w = w0 + (b.fresh ? 0.0 : std::clamp (wrap (std::arg (turn) - w0 * H) / H, -limit, limit));

            Peak p;
            p.pk = pk; p.start = start; p.end = end;
            p.w = w;
            p.dw = (ratio - 1.0) * w;

            // Its phase goes on from the same partial in the last frame, or else from the bin it's in
            const Peak* same = nullptr;
            double nearest = matchBins * twoPi / n;
            for (const auto& q : b.prevPeaks)
                if (std::abs (q.w - p.w) < nearest) { nearest = std::abs (q.w - p.w); same = &q; }
            p.theta = same != nullptr ? wrap (same->theta + 0.5 * (p.dw + same->dw) * H)
                                      : wrap (b.binTheta[(size_t) pk] + 0.5 * (p.dw + b.binDw[(size_t) pk]) * H);

            // Where two bands cross, the finer one gives the phase, so the halves add
            if (index > 0 && pk < b.e0)
            {
                const auto& finer = bands[(size_t) index - 1];
                const Peak* match = nullptr;
                double best = 1.5 * twoPi / n;
                for (const auto& q : finer.peaks)
                    if (std::abs (q.w - p.w) < best) { best = std::abs (q.w - p.w); match = &q; }
                p.theta = match != nullptr ? match->theta : finer.binTheta[(size_t) std::min (2 * pk, finer.n / 2)];
            }

            b.peaks.push_back (p);
            start = end;
            if (k < end) k = end;
        }

        for (const auto& p : b.peaks)
            for (int q = p.start; q < p.end; ++q)
            {
                b.binTheta[(size_t) q] = p.theta;
                b.binDw[(size_t) q] = p.dw;
            }

        model (b);
        b.fresh = false;
    }

    //==============================================================================
    double localEnergy (const Band& b, int pk) const noexcept
    {
        double e = 0.0;
        for (int k = std::max (0, pk - 2); k <= std::min (b.n / 2, pk + 2); ++k)
            e += (double) std::norm (b.resid[0][(size_t) k]) + (double) std::norm (b.resid[1][(size_t) k]);
        return e;
    }

    void addLobe (Band& b, const Peak& p, float sign) noexcept
    {
        const double kappa = p.w * b.n / twoPi;
        const int from = std::max (0, (int) std::ceil (kappa - lobeBins)), to = std::min (b.n / 2, (int) std::floor (kappa + lobeBins));
        for (int k = from; k <= to; ++k)
        {
            const Complex w = sign * lobeAt (b, k - kappa);
            b.resid[0][(size_t) k] += p.a[0] * w;
            b.resid[1][(size_t) k] += p.a[1] * w;
        }
    }

    /** Each peak's partial, strongest first: its amplitude from the bins around it, then its whole lobe taken
        out of what's left, if that takes out nearly all of it. */
    void model (Band& b)
    {
        const int h = b.n / 2;
        b.resid = b.spec;
        b.order.clear();
        for (int i = 0; i < (int) b.peaks.size(); ++i) b.order.push_back (i);
        std::sort (b.order.begin(), b.order.end(), [&b] (int x, int y)
                   { return b.pw[(size_t) b.peaks[(size_t) x].pk] > b.pw[(size_t) b.peaks[(size_t) y].pk]; });

        for (const int i : b.order)
        {
            auto& p = b.peaks[(size_t) i];
            const double kappa = p.w * b.n / twoPi;
            double den = 0.0;
            Complex num[2] {};
            for (int k = std::max (0, p.pk - 2); k <= std::min (h, p.pk + 2); ++k)
            {
                const Complex w = lobeAt (b, k - kappa);
                den += (double) std::norm (w);
                num[0] += b.resid[0][(size_t) k] * std::conj (w);
                num[1] += b.resid[1][(size_t) k] * std::conj (w);
            }
            if (den < 1.0e-20)
                continue;
            p.a[0] = num[0] / (float) den;
            p.a[1] = num[1] / (float) den;

            const double before = localEnergy (b, p.pk);
            addLobe (b, p, -1.0f);
            if (localEnergy (b, p.pk) > keepBelow * before)
                addLobe (b, p, 1.0f);
            else
                p.modelled = true;
        }
    }

    //==============================================================================
    void synthesise (Band& b)
    {
        const int n = b.n, h = n / 2;
        for (auto& o : b.out) std::fill (o.begin(), o.end(), Complex {});

        // The modelled partials, whole, at their new frequencies
        for (const auto& p : b.peaks)
        {
            if (! p.modelled) continue;
            const double kappa = p.w * n / twoPi, to = kappa * ratio;
            const float g = b.gw[(size_t) std::clamp ((int) std::lround (kappa), 0, h)];
            const Complex turn ((float) std::cos (p.theta), (float) std::sin (p.theta));
            const int from = std::max (0, (int) std::ceil (to - lobeBins)), last = std::min (h, (int) std::floor (to + lobeBins));
            for (int j = from; j <= last; ++j)
            {
                const Complex w = g * lobeAt (b, j - to) * turn;
                b.out[0][(size_t) j] += p.a[0] * w;
                b.out[1][(size_t) j] += p.a[1] * w;
            }
        }

        // What's left, a peak's region at a time, moved by the fraction of a bin with cubic interpolation
        const auto& resL = b.resid[0];
        const auto& resR = b.resid[1];
        const auto at = [h] (const std::vector<Complex>& v, int k) -> Complex
        {
            if (k < 0) return std::conj (v[(size_t) std::min (-k, h)]);
            return k <= h ? v[(size_t) k] : Complex {};
        };
        for (const auto& p : b.peaks)
        {
            const double shift = p.dw * n / twoPi;
            const int whole = (int) std::floor (shift);
            const double x = 1.0 - (shift - whole);
            const auto c0 = (float) (-x * (x - 1) * (x - 2) / 6), c1 = (float) ((x + 1) * (x - 1) * (x - 2) / 2);
            const auto c2 = (float) (-(x + 1) * x * (x - 2) / 2), c3 = (float) ((x + 1) * x * (x - 1) / 6);
            const Complex turn ((float) std::cos (p.theta), (float) std::sin (p.theta));
            const int j0 = std::max (0, (int) std::ceil (p.start + shift)), j1 = std::min (h, (int) std::ceil (p.end + shift));
            for (int j = j0; j < j1; ++j)
            {
                const int q = j - whole - 1;
                const float g = b.gw[(size_t) std::clamp ((int) std::lround (j - shift), 0, h)];
                const Complex l = c0 * at (resL, q - 1) + c1 * at (resL, q) + c2 * at (resL, q + 1) + c3 * at (resL, q + 2);
                const Complex r = c0 * at (resR, q - 1) + c1 * at (resR, q) + c2 * at (resR, q + 1) + c3 * at (resR, q + 2);
                b.out[0][(size_t) j] += g * l * turn;
                b.out[1][(size_t) j] += g * r * turn;
            }
        }

        // Back to time, left + i right
        for (int k = 0; k <= h; ++k)
        {
            const Complex l = b.out[0][(size_t) k], r = b.out[1][(size_t) k];
            const Complex z = l + Complex (0.0f, 1.0f) * r;
            b.re[(size_t) k] = z.real();
            b.im[(size_t) k] = z.imag();
            if (k > 0 && k < h)
            {
                const Complex m = std::conj (l) + Complex (0.0f, 1.0f) * std::conj (r);
                b.re[(size_t) (n - k)] = m.real();
                b.im[(size_t) (n - k)] = m.imag();
            }
        }
        b.re[0] = b.out[0][0].real();
        b.im[0] = b.out[1][0].real();
        b.re[(size_t) h] = b.im[(size_t) h] = 0.0f;
        DSPSplitComplex z { b.re.data(), b.im.data() };
        vDSP_fft_zip (b.setup, &z, 1, (vDSP_Length) b.log2n, kFFTDirection_Inverse);

        const int ringSize = (int) outRing[0].size();
        for (int i = 0; i < heard; ++i)
        {
            const int t = (i - heard / 2 + n) & (n - 1);    // the heard piece is centred on time 0
            const float w = b.ws[(size_t) i];
            int o = outPos + i;
            if (o >= ringSize) o -= ringSize;
            outRing[0][(size_t) o] += w * b.re[(size_t) t];
            outRing[1][(size_t) o] += w * b.im[(size_t) t];
        }
    }
};

} // namespace PitchDsp
